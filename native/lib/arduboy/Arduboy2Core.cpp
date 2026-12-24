// Arduboy2Core.cpp — PicoBoy(RP2040) 后端：128x64 单色帧缓冲 -> ST7789 240x120
#include <Arduino.h>
#include <Arduboy2Core.h>

#include "picoboy/board.h"
#include "picoboy/pb_display.h"
#include "picoboy/pb_input.h"
#include "picoboy/pb_audio.h"
#include "pb_common.h"
#include "pico/stdlib.h"

extern "C" void pb_aud_reset(void);
extern "C" void pb_aud_start(void);

/* 128x64 -> 240x120 的最近邻映射表（一次算好） */
static uint8_t s_xmap[PB_FB_W];
static uint8_t s_ymap[PB_FB_H];
static bool    s_maps_ready = false;
static bool    s_inverted   = false;   /* arduboy.invert() */
static bool    s_all_on     = false;   /* arduboy.allPixelsOn() */
static bool    s_flip_v     = false;   /* arduboy.flipVertical() */
static bool    s_flip_h     = false;   /* arduboy.flipHorizontal() */

static void build_maps(void)
{
    if (s_maps_ready) return;
    for (int x = 0; x < PB_FB_W; x++) s_xmap[x] = (uint8_t)(x * 128 / PB_FB_W);
    for (int y = 0; y < PB_FB_H; y++) s_ymap[y] = (uint8_t)(y * 64 / PB_FB_H);
    if (s_flip_h) for (int x = 0; x < PB_FB_W / 2; x++) {
        uint8_t t = s_xmap[x]; s_xmap[x] = s_xmap[PB_FB_W - 1 - x]; s_xmap[PB_FB_W - 1 - x] = t;
    }
    if (s_flip_v) for (int y = 0; y < PB_FB_H / 2; y++) {
        uint8_t t = s_ymap[y]; s_ymap[y] = s_ymap[PB_FB_H - 1 - y]; s_ymap[PB_FB_H - 1 - y] = t;
    }
    s_maps_ready = true;
}

/* 长按 X 回启动器；顺带喂音频 */
static void frame_service(void)
{
    static uint32_t x_ms = 0;
    static bool aud_on = false;
    if (!aud_on) { aud_on = true; pb_aud_start(); }   /* 5ms 定时器泵，与帧率解耦 */
    if (pb_input_read() & PB_BTN_X) {
        x_ms += 16;
        if (x_ms > 700u) {
            pb_eeprom_flush_if_dirty();
            pb_reboot_to_launcher();
        }
    } else {
        x_ms = 0;
    }
    /* 每 ~5 秒把脏存档落一次 flash（多数游戏死亡时会写分） */
    static uint32_t frames = 0;
    if ((++frames % 300u) == 0u) pb_eeprom_flush_if_dirty();
}

Arduboy2Core::Arduboy2Core() { build_maps(); }


void Arduboy2Core::boot() {}

void Arduboy2Core::idle() {}
void Arduboy2Core::LCDDataMode() {}
void Arduboy2Core::LCDCommandMode() {}
void Arduboy2Core::SPItransfer(uint8_t) {}

void Arduboy2Core::displayOff() { pb_clear(PB_BLACK); pb_display_flush(); }
void Arduboy2Core::displayOn() {}

uint8_t Arduboy2Core::width() { return WIDTH; }
uint8_t Arduboy2Core::height() { return HEIGHT; }

uint8_t Arduboy2Core::buttonsState()
{
    uint8_t b = pb_input_read();
    uint8_t m = 0;
    if (b & PB_BTN_A)     m |= A_BUTTON;
    if (b & PB_BTN_B)     m |= B_BUTTON;
    if (b & PB_BTN_Y)     m |= B_BUTTON;
    if (b & PB_BTN_LEFT)  m |= LEFT_BUTTON;
    if (b & PB_BTN_RIGHT) m |= RIGHT_BUTTON;
    if (b & PB_BTN_UP)    m |= UP_BUTTON;
    if (b & PB_BTN_DOWN)  m |= DOWN_BUTTON;
    return m;
}

void Arduboy2Core::paint8Pixels(uint8_t) {}

/* 核心：1024B 1bpp（8 page x 128）-> 240x120 RGB565 -> 上屏 */
void Arduboy2Core::paintScreen(const uint8_t *image)
{
    build_maps();
    const uint16_t c_on  = s_inverted ? PB_BLACK : PB_WHITE;
    const uint16_t c_off = s_inverted ? PB_WHITE : PB_BLACK;
    for (int y = 0; y < PB_FB_H; y++) {
        uint16_t *dst = &pb_fb[y * PB_FB_W];
        if (s_all_on) { for (int x = 0; x < PB_FB_W; x++) dst[x] = PB_WHITE; continue; }
        uint8_t sy = s_ymap[y];
        const uint8_t *row = image + ((sy >> 3) * 128);
        uint8_t bit = (uint8_t)(1u << (sy & 7));
        for (int x = 0; x < PB_FB_W; x++)
            dst[x] = (row[s_xmap[x]] & bit) ? c_on : c_off;
    }
    pb_display_flush();
    frame_service();
}

void Arduboy2Core::paintScreen(uint8_t image[], bool clear)
{
    paintScreen((const uint8_t *)image);
    if (clear) memset(image, 0, 1024);
}

void Arduboy2Core::blank()
{
    pb_clear(PB_BLACK);
    pb_display_flush();
}

void Arduboy2Core::invert(bool inverse) { s_inverted = inverse; }
void Arduboy2Core::allPixelsOn(bool on) { s_all_on = on; }
void Arduboy2Core::flipVertical(bool flipped) { s_flip_v = flipped; s_maps_ready = false; }
void Arduboy2Core::flipHorizontal(bool flipped) { s_flip_h = flipped; s_maps_ready = false; }
void Arduboy2Core::sendLCDCommand(uint8_t) {}

void Arduboy2Core::setRGBled(uint8_t, uint8_t, uint8_t) {}
void Arduboy2Core::setRGBled(uint8_t, uint8_t) {}
void Arduboy2Core::freeRGBled() {}
void Arduboy2Core::digitalWriteRGB(uint8_t, uint8_t, uint8_t) {}
void Arduboy2Core::digitalWriteRGB(uint8_t, uint8_t) {}

void Arduboy2Core::safeMode() {}

void Arduboy2Core::delayShort(uint16_t ms) { delay(ms); }

void Arduboy2Core::exitToBootloader() { pb_enter_bootsel(); }

void Arduboy2Core::mainNoUSB() {}

void Arduboy2Core::setCPUSpeed8MHz() {}
void Arduboy2Core::bootSPI() {}
void Arduboy2Core::bootOLED() {}
void Arduboy2Core::bootPins() {}
void Arduboy2Core::bootPowerSaving() {}
