// pb_common.c — 启动器 / 游戏固件共用的板级底层
#include <string.h>
#include <stdio.h>

#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/sync.h"
#include "hardware/structs/ssi.h"
#include "hardware/flash.h"
#include "hardware/watchdog.h"

#include "picoboy/board.h"
#include "picoboy/pb_display.h"
#include "picoboy/pb_audio.h"
#include "picoboy/pb_input.h"

#include "pb_common.h"

/* ---------------- flash 分频 ----------------
 * 历史坑（务必保留这段注释）：原来这里用 bootrom 的
 *   connect_internal_flash() -> flash_exit_xip() -> 写 ssi_hw->baudr -> enter_cmd_xip()
 * 在超频后重算 SSI 分频。但这套流程**只能在 RAM 里执行的固件上用**：
 * flash_exit_xip() 之后 XIP 就停了，CPU 再也取不到 flash 里的下一条指令，原地挂死
 * （表现就是启动到这一步黑屏 + USB 不枚举）。之前模拟器固件是 copy_to_ram，280MHz 也没暴露。
 *
 * 133MHz 不需要动分频：boot2 已把 SSI DIV 设成 2，133MHz 下 flash 约 44MHz，余量足够。
 * 将来真要上 250MHz+ 再启用，必须用 __not_in_flash_func 把整段搬到 RAM，且调用者也在 RAM。
 */
static void apply_flash_div(void) { /* 故意留空：XIP 固件不能在这里关 XIP */ }
void pb_set_clk(uint32_t khz)
{
    if (!set_sys_clock_khz(khz, true)) set_sys_clock_khz(PB_CLK_SAFE_KHZ, true);
    apply_flash_div();
}

void pb_init_all(void)
{
    vreg_set_voltage(VREG_VOLTAGE_1_30);
    sleep_ms(10);
    pb_set_clk(PB_CLK_KHZ);

    stdio_init_all();

    pb_input_init();
    pb_display_init();
    pb_backlight(0xC0);
    pb_clear(PB_BLACK);
    pb_display_flush();

    pb_audio_init();
    pb_audio_set_volume(10);
}

/* ---------------- 存档（每槽末尾 4KB 扇区） ---------------- */
#define EE_MAGIC 0x50424545u   /* 'PBEE' */

static uint8_t  s_ee[PB_EEPROM_SIZE];
static uint32_t s_ee_addr;
static bool     s_ee_ready;
static bool     s_ee_dirty;

static uint32_t crc32_buf(const uint8_t *b, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < n; i++) {
        c ^= b[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

void pb_eeprom_load(uint32_t slot_index)
{
    s_ee_addr = PB_SLOT_ADDR(slot_index) + PB_SLOT_SAVE_OFF;
    s_ee_dirty = false;
    s_ee_ready = true;
    memset(s_ee, 0xFF, sizeof(s_ee));   /* 模拟 AVR 擦除态 */

    if (s_ee_addr == 0u) return;
    const uint8_t *p = (const uint8_t *)s_ee_addr;
    uint32_t magic;
    uint32_t crc;
    memcpy(&magic, p, 4);
    memcpy(&crc, p + 4, 4);
    if (magic == EE_MAGIC && crc == crc32_buf(p + 8, PB_EEPROM_SIZE))
        memcpy(s_ee, p + 8, PB_EEPROM_SIZE);
}

static void flash_write_sector(uint32_t xip_addr, const uint8_t *buf)
{
    uint32_t hz = clock_get_hz(clk_sys);
    bool slow = hz > 150000000u;
    if (slow) set_sys_clock_khz(PB_CLK_SAFE_KHZ, true);   /* 写 flash 时降频，最稳 */

    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(xip_addr - XIP_BASE, FLASH_SECTOR_SIZE);
    flash_range_program(xip_addr - XIP_BASE, buf, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);

    if (slow) { set_sys_clock_khz(hz / 1000u, true); apply_flash_div(); }
}

void pb_eeprom_flush_if_dirty(void)
{
    if (!s_ee_ready || !s_ee_dirty || s_ee_addr == 0u) return;
    static uint8_t sec[FLASH_SECTOR_SIZE];
    memset(sec, 0xFF, sizeof(sec));
    uint32_t magic = EE_MAGIC;
    uint32_t crc = crc32_buf(s_ee, PB_EEPROM_SIZE);
    memcpy(sec, &magic, 4);
    memcpy(sec + 4, &crc, 4);
    memcpy(sec + 8, s_ee, PB_EEPROM_SIZE);
    flash_write_sector(s_ee_addr, sec);
    /* 读回校验 */
    const uint8_t *p = (const uint8_t *)s_ee_addr;
    uint32_t magic2, crc2;
    memcpy(&magic2, p, 4);
    memcpy(&crc2, p + 4, 4);
    if (magic2 == EE_MAGIC && crc2 == crc32_buf(p + 8, PB_EEPROM_SIZE)
        && memcmp(p + 8, s_ee, PB_EEPROM_SIZE) == 0)
        s_ee_dirty = false;
    else
        printf("EEPROM write verify FAILED\n");
}

void pb_eeprom_mark_dirty(void) { s_ee_dirty = true; }

uint8_t *pb_eeprom_buffer(void) { return s_ee; }

/* ---------------- 槽位 ---------------- */
bool pb_slot_valid(uint32_t slot_index)
{
    if (slot_index >= PB_SLOT_COUNT) return false;
    uint32_t base = PB_SLOT_ADDR(slot_index);
    const uint32_t *vec = (const uint32_t *)base;
    uint32_t sp = vec[0];
    uint32_t pc = vec[1];
    if (sp < 0x20000000u || sp > 0x20042000u) return false;
    if (pc < base || pc >= base + PB_SLOT_SIZE) return false;
    if ((pc & 1u) == 0u) return false;
    return true;
}

void pb_jump_to_slot(uint32_t slot_index)
{
    if (!pb_slot_valid(slot_index)) return;

    uint32_t base = PB_SLOT_ADDR(slot_index);
    const uint32_t *vec = (const uint32_t *)base;
    uint32_t sp = vec[0];
    uint32_t pc = vec[1];

    /* 交棒前把时钟降回 125MHz、屏幕清黑，让子固件的 crt0 从干净状态启动 */
    pb_clear(PB_BLACK);
    pb_display_flush();
    set_sys_clock_khz(PB_CLK_SAFE_KHZ, true);

    /* cpsid i -> msp -> vtor -> cpsie i -> bx（PRIMASK 必须重新使能） */
    __asm volatile(
        "cpsid i            \n"
        "msr   msp, %0      \n"
        "ldr   r1, =0xE000ED08 \n"
        "str   %2, [r1]     \n"
        "cpsie i            \n"
        "bx    %1           \n"
        :
        : "r"(sp), "r"(pc), "r"(base)
        : "r1", "memory");
    while (1) tight_loop_contents();
}

void pb_reboot_to_launcher(void)
{
    pb_clear(PB_BLACK);
    pb_display_flush();
    watchdog_reboot(0, 0, 20);
    while (1) tight_loop_contents();
}

void pb_enter_bootsel(void)
{
    pb_clear(PB_BLACK);
    pb_display_flush();
    sleep_ms(80);
    reset_usb_boot(0, 0);
    while (1) tight_loop_contents();
}

int pb_console_poll(void)
{
    int c = getchar_timeout_us(0);
    if (c == 'Z' || c == 'z') pb_enter_bootsel();
    return c;
}
