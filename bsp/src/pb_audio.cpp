/*
 * pb_audio.cpp — 单 GPIO PWM 音频驱动（DMA 连续环形 + 可选音调/短音效）
 *
 * 连续音频：PWM 固定高载波（12bit → 约 61kHz），DMA 工作在「读地址 ring」模式，
 *           由 PWM 的 DREQ 驱动，读指针走到环形缓冲末尾时硬件自动折回开头，
 *           传输计数给一个极大值，所以 DMA 永不停止、也不需要 ISR 重挂——
 *           没有块边界，也就没有重挂间隙造成的周期性咔哒声。
 *           CPU 只在 pb_audio_submit 时写样本，并通过读地址寄存器判断积压。
 * 音调：把 PWM 载波频率直接设成目标频率，硬件持续发声。
 *
 * 两套模式共用同一个 PWM slice，必须显式互斥：
 *   - 进音调（pb_tone_start / pb_audio_play_sample）：先停 slice、摘掉 DMA，再改 wrap/clkdiv。
 *   - 出音调（pb_tone_stop）：把 DAC 的 wrap/clkdiv 还原、环形缓冲填静音中点、重挂 DMA。
 * 不这么做的话，DMA 会在下一个 wrap 把 cc 覆盖回环形缓冲里的值：音调永远停不下来，
 * 而且 DAC 的 wrap 一直是音调的，之后 pb_audio_submit 的样本会被按错误频率抽出来。
 */
#include "picoboy/pb_audio.h"
#include "picoboy/board.h"

#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"

#define RING_MASK (PB_AUDIO_RING - 1u)

/* PWM DAC 的 wrap 不是编译期常数：RP2040 上 12bit PWM 想跑 44.1kHz 需要
 * 4096*44100 = 180MHz 载波，133MHz 根本给不出来（旧代码算出的分频 <1 被钳成 1，
 * 实际载波只有 32.5kHz，比采样率低，环形缓冲一直满、音高还整体偏高）。
 * 正确做法：分频固定 1，wrap = f_clk / f_sample - 1（133MHz/44.1k ≈ 3015），
 * 载波正好等于采样率，分辨率 ≈11.6 bit，够用。 */
static uint16_t s_wrap = 4095;
static uint16_t s_mid  = 2047;

/* 固定延迟：写指针始终领先 DMA 读指针这么多样本（512 ≈ 11.6ms）。
 * 不能太小：定时器泵是中断上下文，遇到一帧刷屏/DMA 抢占稍长就会欠载，
 * 欠载表现为"沙沙"或断续（听感上也算破音）。11.6ms 对音效起播延迟无感。 */
#define LOOKAHEAD   512u
/* 启动时的预载量（环先填满静音中点，写指针从这里往前推） */
#define PRELOAD     16u

/* 环形缓冲字节数对应的地址位数（DMA 读 ring 按 2^n 字节边界折回） */
static constexpr uint8_t ring_addr_bits(uint32_t bytes)
{
    return bytes <= 1u ? 0u : (uint8_t)(1u + ring_addr_bits(bytes >> 1));
}
#define RING_ADDR_BITS ring_addr_bits((uint32_t)PB_AUDIO_RING * 2u)

/* ring 折回要求缓冲按其字节大小对齐 */
static uint16_t s_ring[PB_AUDIO_RING]
    __attribute__((aligned(PB_AUDIO_RING * 2u)));

static uint32_t s_wp;                    /* 写位置（环内索引附近，仅诊断用） */
static uint8_t  s_dma_ch;
static uint  s_slice;
static uint8_t  s_volume = 10;

/* 模式状态（见文件头说明） */
static uint8_t s_inited;                 /* pb_audio_init 已跑过 */
static volatile uint8_t s_stream_on;     /* DMA 流式正在跑 */
static uint8_t s_in_tone;                /* 正在发声调 */
static uint8_t s_dac_div_i;              /* DAC 载波分频，恢复时要用 */
static uint8_t s_dac_div_f;

static_assert((PB_AUDIO_RING & RING_MASK) == 0u,
              "PB_AUDIO_RING must be a power of two");

/* PWM CC 中属于音频引脚的那个 16 位半字地址（A=低半字，B=高半字） */
static inline volatile void *pwm_cc_target(void)
{
    volatile uint16_t *cc16 = (volatile uint16_t *)&pwm_hw->slice[s_slice].cc;
    uint chan = pwm_gpio_to_channel(PB_PIN_AUDIO);
    return (volatile void *)(cc16 + (chan ? 1 : 0));
}

void pb_audio_set_volume(uint8_t vol)
{
    s_volume = vol > 10 ? 10 : vol;
}

/* 环里还积压多少样本（近似值，仅供参考/诊断） */
static uint32_t read_position(void);

uint32_t pb_audio_pending(void)
{
    if(!s_inited || !s_stream_on) return 0;
    return (s_wp - read_position()) & RING_MASK;
}

/* 统计量：诊断"声音小"到底是被丢了还是欠载了 */
static uint32_t s_st_sub, s_st_drop, s_st_under;
static int16_t  s_st_last;   /* 最近一次被接受的样本值（诊断"送的是不是静音"） */

void pb_audio_stats(uint32_t *sub, uint32_t *drop, uint32_t *under)
{
    if(sub)   *sub   = s_st_sub;
    if(drop)  *drop  = s_st_drop;
    if(under) *under = s_st_under;
}

/* 硬件 DMA 已完成传输次数：用它算真实采样率（每秒被 DAC 吃掉的样本数）。
 * 采样率若与 pb_audio_submit 的认知不符，音高和音符时长就会整体缩放。 */
uint32_t pb_audio_transfers(void)
{
    if(!s_inited) return 0;
    return 0xFFFFFFFFu - dma_channel_hw_addr(s_dma_ch)->transfer_count;
}

uint32_t pb_audio_wrap(void)   { return s_wrap; }
uint32_t pb_audio_ring_samples(void) { return PB_AUDIO_RING; }

/* 寄存器巡检：把"软件以为的状态"和"硬件真实状态"一起打出来 */
void pb_audio_dump_regs(void)
{
    if(!s_inited) { printf("[pw] not inited\n"); return; }
    volatile pwm_hw_t *ph = pwm_hw;
    uint32_t csr  = ph->slice[s_slice].csr;
    uint32_t div  = ph->slice[s_slice].div;
    uint32_t wrap = ph->slice[s_slice].top;
    uint32_t cc   = ph->slice[s_slice].cc;
    volatile dma_hw_t *dh = dma_hw;
    uint32_t dctrl = dh->ch[s_dma_ch].ctrl_trig;
    uint32_t drad  = dh->ch[s_dma_ch].read_addr;
    uint32_t dwad  = dh->ch[s_dma_ch].write_addr;
    uint32_t dtr   = dh->ch[s_dma_ch].transfer_count;
    uint32_t i0 = (s_wp - 4u) & RING_MASK;
    printf("[pw] slice=%u en=%u div=(%u,%u) top=%u cc=%u (A=%u B=%u) | dma ch=%u ctrl=%08lx rad=%08lx wad=%08lx tr=%u | wp=%u rpos=%u mid=%u | ring@wp-4=%u,%u,%u,%u cca=%08lx\n",
           (unsigned)s_slice, (unsigned)(csr & 1u),
           (unsigned)(div >> 16), (unsigned)(div & 0xFFFu),
           (unsigned)wrap, (unsigned)cc,
           (unsigned)(cc & 0xFFFFu), (unsigned)(cc >> 16),
           (unsigned)s_dma_ch, (unsigned long)dctrl, (unsigned long)drad,
           (unsigned long)dwad, (unsigned)dtr,
           (unsigned)s_wp, (unsigned)read_position(), (unsigned)s_mid,
           (unsigned)s_ring[i0], (unsigned)s_ring[(i0+1u) & RING_MASK],
           (unsigned)s_ring[(i0+2u) & RING_MASK], (unsigned)s_ring[(i0+3u) & RING_MASK],
           (unsigned long)(uintptr_t)&ph->slice[s_slice].cc);
    printf("[pw] last_submitted_sample=%d\n", (int)s_st_last);
}

/* 当前读指针在环内的位置（只取硬件读地址，不做任何折回累计）。
 * 早期版本用 s_read_total 累加折回次数，但这条路径在游戏里有两个并发调用者
 * （定时器中断里的音频泵 + 主循环的诊断打印），共享静态量被并发算大之后
 * "积压量"恒为环长，pb_audio_submit 会把每一批样本都当成"缓冲满"丢掉，
 * 表现就是游戏内完全无声、而单调用者的启动器自检正常。现在只用瞬时索引。 */
static uint32_t read_position(void)
{
    uint32_t addr = dma_channel_hw_addr(s_dma_ch)->read_addr;
    return ((addr - (uint32_t)(uintptr_t)s_ring) >> 1) & RING_MASK;
}

/* 停掉流式：关 slice（断掉 DREQ）→ 中止 DMA → GPIO 拉低。 */
static void audio_stream_stop(void)
{
    if(!s_stream_on) return;
    s_stream_on = 0;

    pwm_set_enabled(s_slice, false);
    dma_channel_abort(s_dma_ch);
    while(dma_channel_is_busy(s_dma_ch))
        tight_loop_contents();
    pwm_set_gpio_level(PB_PIN_AUDIO, 0);
}

/* 装回流式：还原 DAC 的 wrap/clkdiv、环形缓冲填静音中点、重挂连续 ring DMA */
static void audio_stream_start(void)
{
    for(uint32_t i = 0; i < PB_AUDIO_RING; i++)
        s_ring[i] = s_mid;

    s_wp = PRELOAD;
    pwm_set_clkdiv_int_frac(s_slice, s_dac_div_i, s_dac_div_f);
    pwm_set_wrap(s_slice, s_wrap);
    pwm_set_gpio_level(PB_PIN_AUDIO, s_mid);
    pwm_set_enabled(s_slice, true);

    s_in_tone = 0;
    s_stream_on = 1;
    /* 极大传输计数 + 读 ring：硬件自动折回，永不停止，无需 ISR */
    dma_channel_transfer_from_buffer_now(s_dma_ch, s_ring, 0xFFFFFFFFu);
}

void pb_audio_init(void)
{
    /* 先把 DAC 的 wrap/分频算出来（分频固定 1，周期由采样率决定） */
    uint32_t fclk = clock_get_hz(clk_sys);
    uint32_t wrap = fclk / (uint32_t)PB_AUDIO_SAMPLE_RATE;
    if(wrap > 65536u) wrap = 65536u;
    if(wrap < 256u)   wrap = 256u;
    s_wrap = (uint16_t)(wrap - 1u);
    s_mid  = (uint16_t)(wrap / 2u);
    s_dac_div_i = 1;
    s_dac_div_f = 0;

    for(uint32_t i = 0; i < PB_AUDIO_RING; i++)
        s_ring[i] = s_mid;

    gpio_set_function(PB_PIN_AUDIO, GPIO_FUNC_PWM);
    s_slice = pwm_gpio_to_slice_num(PB_PIN_AUDIO);

    pwm_config cfg = pwm_get_default_config();
    pwm_config_set_wrap(&cfg, s_wrap);
    pwm_config_set_clkdiv_int_frac(&cfg, s_dac_div_i, s_dac_div_f);

    pwm_init(s_slice, &cfg, true);
    pwm_set_gpio_level(PB_PIN_AUDIO, s_mid);

    s_dma_ch = (uint8_t)dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(s_dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_16);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pwm_get_dreq(s_slice));
    channel_config_set_ring(&c, false, RING_ADDR_BITS);
    /* 关键：PWM 的 CC 寄存器里 A 通道在低 16 位、B 通道在高 16 位。
     * 16 位 DMA 写如果直接指向 &cc，只会写进 A 通道；GPIO11 是 B 通道，
     * 结果就是"数据传输一直在跑、引脚却始终停在静音中点"。必须按引脚通道
     * 把写目标偏到对应半字上。 */
    dma_channel_configure(s_dma_ch, &c,
                          pwm_cc_target(),
                          s_ring, 0, false);

    s_inited = 1;
    audio_stream_start();
}

/* int16 ±32768 → PWM 比较值（中点偏置 + 音量 + 钳位，按运行时 s_mid 归一化） */
static inline uint16_t to_level(int16_t v)
{
    int32_t scaled = ((int32_t)v * s_volume) / 10;
    scaled = (scaled * (int32_t)s_mid) >> 15;      /* 满量程 ±32768 -> ±s_mid */
    if(scaled >  (int32_t)s_mid) scaled =  (int32_t)s_mid;
    if(scaled < -(int32_t)s_mid) scaled = -(int32_t)s_mid;
    return (uint16_t)((int32_t)s_mid + scaled);
}

void pb_audio_submit(const int16_t *mono, size_t count)
{
    if(!s_inited) return;
    /* 兜底：如果流式被停掉（例如某次音调没收尾），这里直接把 DAC 装回来 */
    if(!s_stream_on && !s_in_tone) audio_stream_start();
    if(!s_stream_on) return;                           /* 正在发声调，丢掉这一批 */

    /* 定时器泵（中断上下文）和游戏主循环都会调进来，写环必须互斥 */
    uint32_t irq = save_and_disable_interrupts();

    /* 固定延迟写，但写指针必须**单调前进**（曾经每批都重置成 read+LOOKAHEAD）。
     * 定时器泵一次要供 220 个样本，是分 128+92 两批调进来的；如果每批都把
     * wp 重算成 read+LOOKAHEAD，第二批会覆盖掉第一批刚写的位置，环里存的
     * 就是"后半段 + 前半段"这种被打乱的样本流 —— 音高还对、但每 5ms 就插进
     * 一段错位的数据，听感正是"全部破音/发炸"。启动器自检每次只 submit 一批
     * 且中间 sleep，所以自检一直正常，游戏内才破音。
     * 现在：只有当写指针落后于 (read+LOOKAHEAD) 时才把它拉上来（欠载兜底），
     * 否则接着上次的位置继续写。 */
    uint32_t rp   = read_position();
    uint32_t wp   = s_wp;
    uint32_t lead = (wp - rp) & RING_MASK;
    if(lead < LOOKAHEAD || lead > PB_AUDIO_RING / 2u)
    {
        wp = (rp + LOOKAHEAD) & RING_MASK;          /* 欠载 / 积压异常：重新对齐 */
        s_st_under++;
    }
    /* 可写空间：wp 前方到读指针之间的空闲样本数，再留 LOOKAHEAD 余量 */
    uint32_t room = (rp - wp) & RING_MASK;
    if(room > LOOKAHEAD) room -= LOOKAHEAD;
    else                 room = 0;
    if(count > (size_t)room)
    {
        s_st_drop += (uint32_t)(count - (size_t)room);
        count = (size_t)room;
    }
    for(size_t i = 0; i < count; i++)
    {
        s_ring[wp & RING_MASK] = to_level(mono[i]);
        wp++;
    }
    s_wp = wp;
    s_st_sub += (uint32_t)count;
    if(count) s_st_last = mono[count - 1u];

    restore_interrupts(irq);
}

/* ---- 音调（UI 用：会把 slice 切成「载波=目标频率」，DMA 必须先摘掉） ---- */
void pb_tone_start(uint32_t freq_hz)
{
    if(!s_inited) return;                 /* 没初始化就别动 slice，免得踩到别的外设 */
    if(freq_hz == 0) { pb_tone_stop(); return; }

    audio_stream_stop();                  /* 关键：先让 DMA 松手 */

    uint32_t fclk = clock_get_hz(clk_sys);
    uint32_t period_cycles = fclk / freq_hz;

    uint16_t div_int = 1;
    uint32_t cnt;
    if(period_cycles <= 65536u)
        cnt = period_cycles;
    else
    {
        div_int = (uint16_t)((period_cycles + 65535u) / 65536u);
        cnt = period_cycles / div_int;
    }
    if(cnt < 2) cnt = 2;

    pwm_set_clkdiv_int_frac(s_slice, div_int, 0);
    pwm_set_wrap(s_slice, (uint16_t)(cnt - 1u));
    pwm_set_gpio_level(PB_PIN_AUDIO, (uint16_t)((cnt * s_volume) / 20u));
    pwm_set_enabled(s_slice, true);
    s_in_tone = 1;
}

void pb_tone_stop(void)
{
    if(!s_inited) { pwm_set_gpio_level(PB_PIN_AUDIO, 0); return; }

    pwm_set_gpio_level(PB_PIN_AUDIO, 0);
    if(s_in_tone)
        audio_stream_start();             /* 还原 DAC 载波 + 重挂 DMA，音调不会自己再响 */
}

void pb_beep(uint32_t freq_hz, uint32_t duration_ms)
{
    pb_tone_start(freq_hz);
    sleep_ms(duration_ms);
    pb_tone_stop();
}

void pb_audio_play_sample(const int16_t *samples, size_t count, uint32_t sample_rate)
{
    if(!s_inited) return;

    audio_stream_stop();                  /* 同一套规矩：先摘 DMA 再改 wrap */

    pwm_set_clkdiv_int_frac(s_slice, 1, 0);
    pwm_set_wrap(s_slice, s_wrap);

    uint64_t period_us = 1000000ull / sample_rate;
    for(size_t i = 0; i < count; i++)
    {
        pwm_set_gpio_level(PB_PIN_AUDIO, to_level(samples[i]));
        busy_wait_us(period_us);
    }

    pwm_set_gpio_level(PB_PIN_AUDIO, 0);
    audio_stream_start();                 /* 播放完把 DAC 交还给流式 */
}
