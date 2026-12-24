/*
 * PicoBoy 启动器（Arduboy 原生移植版，烧在 0x10000000）
 *
 * - 15 个游戏槽在 0x10040000 + i*0x80000（每槽 512KB，槽尾 4KB 是存档）
 * - 大字号菜单：行高 20，一屏 9 项，2 倍字
 * - A = 进入 / UP·DOWN = 选择 / X = 软进 USB BOOTSEL
 * - 跳槽前把主频降到 125MHz，避免 VTOR/MSP 切换时超频不稳
 */
#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"

#include "picoboy/board.h"
#include "picoboy/pb_display.h"
#include "picoboy/pb_input.h"
#include "picoboy/pb_audio.h"

#include "pb_common.h"

typedef struct { const char *name; } game_t;

static const game_t GAMES[] = {
    { "ARDU BREAKOUT" },
    { "ASTAROK" },
    { "BOMBERBOY" },
    { "CASTLEBOY" },
    { "FACTOR 9.5" },
    { "KONG" },
    { "MYBL" },
    { "NINETEEN43" },
    { "HOLLOW SEEKER" },
    { "HOPPER" },
    { "SANSAN" },
    { "SHRUN" },
    { "SRN" },
    { "UAPSMD2" },
    { "VLQP" },
};
#define NGAMES ((int)(sizeof(GAMES) / sizeof(GAMES[0])))

/* 3x5 点阵字：scale=2 -> 每字 8x10，scale=3 -> 每字 12x15。
 * 视口只有 240x120，行距必须按实际像素算，否则最后一行会被切在屏幕外：
 *   标题 2x(y=0..9) / 副标题 1x(y=11..15) / 6 行 2x 菜单(y=18 起，行距 14，
 *   末行结束于 98) / 底栏 2x(y=106..115)。 */
#define ROW_H     14
#define ROWS_VIS  6
#define LIST_Y    18
#define ITEM_SC   2

static const uint16_t C_DIM = PB_RGB(110, 110, 110);
static const uint16_t C_SEL = PB_RGB(0, 190, 255);

static void draw_menu(int sel)
{
    pb_clear(PB_BLACK);

    pb_text_center(0, "PICOBOY ARDUBOY", 2, PB_WHITE, PB_BLACK);
    pb_text_center(11, "NATIVE GAMES", 1, PB_CYAN, PB_BLACK);

    int first = sel - ROWS_VIS / 2;
    if (first > NGAMES - ROWS_VIS) first = NGAMES - ROWS_VIS;
    if (first < 0) first = 0;

    for (int r = 0; r < ROWS_VIS && first + r < NGAMES; r++) {
        int idx = first + r;
        int y = LIST_Y + r * ROW_H;
        int ok = pb_slot_valid((uint32_t)idx);
        if (idx == sel) {
            pb_fill_rect(4, y - 1, PB_FB_W - 8, ROW_H - 1, C_SEL);
            pb_text_scaled(12, y, GAMES[idx].name, ITEM_SC, PB_BLACK, C_SEL);
        } else {
            pb_text_scaled(12, y, GAMES[idx].name, ITEM_SC,
                           ok ? PB_WHITE : C_DIM, PB_BLACK);
        }
        if (!ok) pb_text_scaled(PB_FB_W - 20, y, "-", ITEM_SC, C_DIM, PB_BLACK);
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "%d/%d", sel + 1, NGAMES);
    pb_text_scaled(6, PB_FB_H - 14, "A=PLAY X=USB", 2, PB_YELLOW, PB_BLACK);
    pb_text_scaled(PB_FB_W - 6 - pb_text_width(buf, 2), PB_FB_H - 14, buf, 2,
                   PB_CYAN, PB_BLACK);

    pb_display_flush();
}

int main(void)
{
    /* USB 先初始化：保持 USB 串行设备在线，1200 波特打开即可软进 BOOTSEL 刷写 */
    stdio_init_all();

    vreg_set_voltage(VREG_VOLTAGE_1_30);
    sleep_ms(5);
    pb_backlight(0xC0);

    pb_display_init();

    pb_set_clk(PB_CLK_KHZ);
    pb_input_init();

    pb_audio_init();
    pb_audio_set_volume(8);

    sleep_ms(300);

    /* 开机时按住 A 直接进 BOOTSEL（免拆、免手按 BOOTSEL 键） */
    if (pb_input_read() & PB_BTN_A) {
        uint32_t t0 = to_ms_since_boot(get_absolute_time());
        bool still = true;
        while (to_ms_since_boot(get_absolute_time()) - t0 < 250) {
            if (!(pb_input_read() & PB_BTN_A)) { still = false; break; }
        }
        if (still) pb_enter_bootsel();
    }

    int sel = 0;
    for (int i = 0; i < NGAMES; i++) if (pb_slot_valid((uint32_t)i)) { sel = i; break; }

    draw_menu(sel);
    uint8_t prev = pb_input_read();

    while (1) {
        uint8_t raw = pb_input_read();
        bool dirty = false;
        if ((raw & PB_BTN_DOWN) && !(prev & PB_BTN_DOWN)) { sel = (sel + 1) % NGAMES; dirty = true; }
        if ((raw & PB_BTN_UP) && !(prev & PB_BTN_UP)) { sel = (sel + NGAMES - 1) % NGAMES; dirty = true; }
        if ((raw & PB_BTN_X) && !(prev & PB_BTN_X)) pb_enter_bootsel();
        if ((raw & PB_BTN_A) && !(prev & PB_BTN_A)) {
            if (pb_slot_valid((uint32_t)sel)) pb_jump_to_slot((uint32_t)sel);
        }
        if (dirty) draw_menu(sel);
        prev = raw;
        sleep_ms(16);
    }
}
