// audio_pb.cpp — Arduboy 方波音频 -> PicoBoy PWM DAC（44.1kHz，2 通道软件混音）
//
// Arduboy 的两个喇叭脚（pin5 = 通道 A，pin13 = 通道 B）都是"定时器比较翻转"出声，
// 这里换成相位累加器方波：每次 paintScreen（一帧）按经过的时间生成对应样本数，
// 一次性塞进 pb_audio 的环形缓冲。
#include <stdint.h>
#include <string.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "pico/time.h"
#include "hardware/sync.h"
#include "picoboy/board.h"
#include "picoboy/pb_audio.h"
#include "picoboy/pb_display.h"
#include "pb_common.h"

#define AUD_RATE     44100u
/* 单通道幅度。注意必须是 32 位变量接（见 Chan::amp 的注释）。
 * 双通道混音是两路相加后 >>1 求平均，所以单音实际摆幅是 AUD_AMP/2，
 * 两音同时响最多也才 AUD_AMP，永远不会削顶。
 * 26000 时单音 40% 调制、双音 79%。之前从 30000 一路降到 16000 都"破音"，
 * 说明根本不是电平问题（真因是 pb_audio_submit 每批重置写指针，实测已修），
 * 所以这里恢复到够响又留余量的 26000。 */
#define AUD_AMP      26000

/* 缓冲目标水位（样本数）：1024 ≈ 23ms，够吸收 60fps 的帧抖动 */
#define AUD_TARGET   1024
/* 一帧最多补多少（30fps 时 elapsed 本身就有 1470，这里给够余量） */
#define AUD_MAXCHUNK 3600

/* ArduboyTones 的 10ms tick（由 lib/arduboy/ArduboyTones.cpp 提供，可为空） */
extern "C" void arduboy_tones_poll(void) __attribute__((weak));
extern "C" int  arduboy_playtune_waitsamples(void) __attribute__((weak));
extern "C" void arduboy_playtune_advance(int n) __attribute__((weak));

namespace {

struct Chan {
    uint32_t inc;       /* 相位步进 */
    uint32_t phase;
    uint8_t  on;
    int32_t  amp;       /* 幅度必须是 32 位：AUD_AMP=30000 存进 uint8_t 会被截成 48，
                         * 所有经 ch_set 出来的声音（游戏音效、泵里的测试音）就只剩
                         * ±48 的幅度、PWM 上只有 ±2 个计数，听感等于完全没声。
                         * 启动器的自检阶梯不经过 ch_set、直接填 ±30000 的缓冲，
                         * 所以才出现"启动器能响、游戏内无声"的分裂现象。 */
    int64_t  stop_us;   /* 0 = 不自动停 */
};

Chan ch[2];

int64_t now_us64()
{
    return (int64_t)time_us_64();
}

inline void ch_set(int i, uint32_t hz, int32_t amp)
{
    if (hz == 0 || hz > 20000u) { ch[i].on = 0; ch[i].inc = 0; return; }
    ch[i].inc = (uint32_t)(((uint64_t)hz << 32) / AUD_RATE);
    ch[i].amp = amp;
    ch[i].on = 1;
}

int ch_of_pin(uint8_t pin)
{
    if (pin == 13) return 1;
    return 0;          /* 兜底：未知/历史引脚号（曾把 PIN_SPEAKER_* 写成 0）一律走通道 0，
                        * 宁可音色错也不要整批丢音效——之前就是这么静音的。 */
}

int16_t  sbuf[256];
uint32_t last_us;
uint32_t tick_acc_us;

void render_chunk(int16_t *out, int n)
{
    int32_t a0 = ch[0].on ? ch[0].amp : 0;
    int32_t a1 = ch[1].on ? ch[1].amp : 0;
    uint32_t p0 = ch[0].phase, i0 = ch[0].inc;
    uint32_t p1 = ch[1].phase, i1 = ch[1].inc;
    for (int i = 0; i < n; i++) {
        int32_t s = 0;
        if (a0) s += (p0 & 0x80000000u) ? a0 : -a0;
        if (a1) s += (p1 & 0x80000000u) ? a1 : -a1;
        p0 += i0;
        p1 += i1;
        out[i] = (int16_t)(s >> 1);   /* 两路求平均：相加后直接输出会在双音时削顶破音 */
    }
    ch[0].phase = p0;
    ch[1].phase = p1;
}

} // namespace

/* ---- 定时器泵：音频生成与画面帧率彻底解耦 ----
 * 原来是每帧（paintScreen）生成一次，一帧的样本数 = 这一帧耗掉的时间。
 * 只要帧时间抖动（换音效、精灵多、读存档），缓冲就欠载，欠载重同步往里塞静音，
 * 听感就是"声音很小、发飘"。现在改成 5ms 硬定时器：不管游戏跑多少帧，
 * 送样本的节奏恒定，缓冲水位由 AUD_TARGET 兜住。 */
extern "C" {
static void aud_pump(void);

static repeating_timer_t s_pump_timer;
static int64_t s_pump_last_us;
static bool s_pump_started;

static bool aud_pump_cb(repeating_timer_t *t)
{
    (void)t;
    aud_pump();
    return true;
}

static void aud_pump(void)
{
    int64_t now = now_us64();
    int64_t dt = now - s_pump_last_us;
    s_pump_last_us = now;
    if (dt <= 0) return;
    if (dt > 60000) dt = 60000;

    if (ch[0].stop_us && now >= ch[0].stop_us) { ch[0].on = 0; ch[0].stop_us = 0; }
    if (ch[1].stop_us && now >= ch[1].stop_us) { ch[1].on = 0; ch[1].stop_us = 0; }

    /* 只按"真实经过的时间"供数：不查读指针、不补水。
     * 之前按 pb_audio_pending() 补水，一旦读指针统计出现偏差，就会整批
     * 被判成"缓冲已满"丢掉（静音），或者反复重同步往环里灌静音中点。
     * 时钟是单调的，dt 本身就足够准，不需要靠读指针兜水位。 */
    int total = (int)((uint64_t)dt * AUD_RATE / 1000000u);
    if (total > AUD_MAXCHUNK) total = AUD_MAXCHUNK;

    while (total > 0) {
        int n = total > 128 ? 128 : total;
        if (arduboy_playtune_waitsamples) {
            int lim = arduboy_playtune_waitsamples();
            if (lim > 0 && lim < n) n = lim;
        }
        render_chunk(sbuf, n);
        pb_audio_submit(sbuf, (size_t)n);
        if (arduboy_playtune_advance) arduboy_playtune_advance(n);
        total -= n;
    }

    tick_acc_us += (uint32_t)dt;
    while (tick_acc_us >= 10000u) {
        tick_acc_us -= 10000u;
        if (arduboy_tones_poll) arduboy_tones_poll();
    }
}

void pb_aud_reset(void)
{
    uint32_t save = save_and_disable_interrupts();
    memset(ch, 0, sizeof(ch));
    s_pump_last_us = now_us64();
    tick_acc_us = 0;
    restore_interrupts(save);
}

/* 启动定时器泵（幂等） */
void pb_aud_start(void)
{
    if (s_pump_started) return;
    s_pump_started = true;
    s_pump_last_us = now_us64();
    add_repeating_timer_us(-5000, aud_pump_cb, NULL, &s_pump_timer);
}

} // extern "C"

/* ---- 以下是 C++ 重载（与 newlib 的 random(void) 之类不冲突） ----
 * 通道状态会被 5ms 定时器中断读取，主循环改写时要短暂关中断，避免读到半新半旧 */
void tone(uint8_t pin, uint32_t frequency)
{
    int i = ch_of_pin(pin);
    uint32_t save = save_and_disable_interrupts();
    ch_set(i, frequency, AUD_AMP);
    ch[i].stop_us = 0;
    restore_interrupts(save);
}

void tone(uint8_t pin, uint32_t frequency, uint32_t duration_ms)
{
    int i = ch_of_pin(pin);
    uint32_t save = save_and_disable_interrupts();
    ch_set(i, frequency, AUD_AMP);
    ch[i].stop_us = duration_ms ? now_us64() + (int64_t)duration_ms * 1000 : 0;
    restore_interrupts(save);
}

void noTone(uint8_t pin)
{
    int i = ch_of_pin(pin);
    uint32_t save = save_and_disable_interrupts();
    ch[i].on = 0;
    ch[i].inc = 0;
    ch[i].stop_us = 0;
    restore_interrupts(save);
}

/* 供 ArduboyPlaytune / 自定义音源直接按 Hz 指定通道 */
void playtune_note(uint8_t chan, uint32_t freq)
{
    if (chan > 1) return;
    uint32_t save = save_and_disable_interrupts();
    if (freq == 0) { ch[chan].on = 0; ch[chan].inc = 0; }
    else ch_set(chan, freq, AUD_AMP);
    restore_interrupts(save);
}

/* ---- Arduboy2Beep 的两个喇叭（count 是 AVR 定时器比较值，这里换算成 Hz） ---- */
#include <Arduboy2Beep.h>

uint8_t BeepPin1::duration = 0;
uint8_t BeepPin2::duration = 0;

// Timer3：prescale 8，toggle -> f = F_CPU / (2 * 8 * (count + 1))
// Timer4：prescale 128，toggle -> f = F_CPU / (2 * 128 * (count + 1))
static uint32_t count_to_hz(uint16_t count, uint32_t denom)
{
    return (uint32_t)((16000000u / denom) / ((uint32_t)count + 1u));
}

void BeepPin1::begin() {}
/* 无限时长音：必须显式指定逻辑引脚 5。
 * 原来写的 tone(count, 0) 会被重载解析成 tone(引脚=count, 频率=0)，
 * 等于什么都没干 —— BeepPin1 驱动的音效（ArduBreakout 等）全被吞掉。 */
void BeepPin1::tone(uint16_t count) { ::tone(5, count_to_hz(count, 16u)); }
void BeepPin1::tone(uint16_t count, uint8_t dur)
{
    duration = dur;
    ::tone(5, count_to_hz(count, 16u), (uint32_t)dur * 10u);
}
void BeepPin1::timer() { }
void BeepPin1::noTone() { duration = 0; ::noTone(5); }

void BeepPin2::begin() {}
void BeepPin2::tone(uint16_t count) { ::tone(13, count_to_hz(count, 256u)); }
void BeepPin2::tone(uint16_t count, uint8_t dur)
{
    duration = dur;
    ::tone(13, count_to_hz(count, 256u), (uint32_t)dur * 10u);
}
void BeepPin2::timer() { }
void BeepPin2::noTone() { duration = 0; ::noTone(13); }
