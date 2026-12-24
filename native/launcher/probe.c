/*
 * probe.c — 启动链路诊断固件（往 0x10000000 刷，覆盖 launcher 用）
 * 先开 USB 再逐步初始化，每一步都往串口打一行；卡在哪一步串口就停在哪一行。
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

int main(void)
{
    /* 第一件事就把 USB 拉起来，后面所有步骤才能被看到 */
    stdio_init_all();
    printf("\n\n=== probe start (us=%u) ===\n", (unsigned)time_us_32());
    fflush(stdout);

    printf("P0 clk=%u kHz, usb=%u\n",
           (unsigned)clock_get_hz(clk_sys), (unsigned)clock_get_hz(clk_usb));
    fflush(stdout);

    vreg_set_voltage(VREG_VOLTAGE_1_30);
    sleep_ms(10);
    printf("P1 vreg 1.30 ok\n"); fflush(stdout);

    pb_backlight(0xC0);
    printf("P2 backlight ok\n"); fflush(stdout);

    pb_display_init();
    printf("P3 display_init ok\n"); fflush(stdout);

    pb_clear(PB_RGB(255, 0, 255));
    pb_display_flush();
    printf("P4 flush magenta ok\n"); fflush(stdout);

    pb_set_clk(PB_CLK_KHZ);
    printf("P5 set_clk -> %u kHz\n", (unsigned)(clock_get_hz(clk_sys) / 1000u));
    fflush(stdout);

    pb_input_init();
    printf("P6 input ok, raw=%02X\n", (unsigned)pb_input_read()); fflush(stdout);

    pb_audio_init();
    printf("P7 audio ok\n"); fflush(stdout);

    uint32_t t = 0;
    while (1) {
        printf("P8 alive %us raw=%02X\n", (unsigned)t, (unsigned)pb_input_read());
        fflush(stdout);
        t++;
        sleep_ms(1000);
    }
}
