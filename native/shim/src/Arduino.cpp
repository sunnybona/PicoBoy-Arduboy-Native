// Arduino.cpp — millis/micros/delay/random/Serial 的 RP2040 实现
#include <Arduino.h>
#include "pico/stdlib.h"
#include "pico/rand.h"

HardwareSerial Serial;

uint32_t clockCyclesPerMicrosecond = 280;

uint32_t millis(void) { return to_ms_since_boot(get_absolute_time()); }
uint32_t micros(void) { return time_us_32(); }
uint32_t clockCycles(void) { return time_us_32() * 280u; }

void delay(uint32_t ms) { sleep_ms(ms); }
void delayMicroseconds(uint32_t us) { if (us >= 1000) sleep_us(us); else busy_wait_us_32(us); }

static uint32_t s_rand = 1;

long random(long howbig)
{
    if (howbig <= 0) return 0;
    s_rand = s_rand * 1664525u + 1013904223u;
    return (long)((s_rand >> 1) % (uint32_t)howbig);
}

long random(long howsmall, long howbig)
{
    if (howsmall >= howbig) return howsmall;
    return howsmall + random(howbig - howsmall);
}

void randomSeed(unsigned long seed) { s_rand = seed ? (uint32_t)seed : 1u; }

long map(long x, long in_min, long in_max, long out_min, long out_max)
{
    if (in_max == in_min) return out_min;
    return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

/* 启动时用芯片硬件随机数播种（每次上电不同，避免"每次开局一样"） */
extern "C" void arduino_auto_seed(void)
{
    s_rand = get_rand_32() | 1u;
}

/* ---- AVR libc 风格的整数转字符串 ---- */
static char *pb_itoa_impl(unsigned long val, char *s, int radix, bool neg)
{
    char tmp[34];
    int i = 0;
    if (radix < 2 || radix > 36) { s[0] = '\0'; return s; }
    if (val == 0) tmp[i++] = '0';
    while (val) {
        unsigned long d = val % (unsigned long)radix;
        tmp[i++] = (char)(d < 10 ? '0' + d : 'a' + (d - 10));
        val /= (unsigned long)radix;
    }
    char *p = s;
    if (neg) *p++ = '-';
    while (i) *p++ = tmp[--i];
    *p = '\0';
    return s;
}

char *itoa(int val, char *s, int radix)
{
    if (radix == 10 && val < 0) return pb_itoa_impl((unsigned long)(-(long)val), s, radix, true);
    return pb_itoa_impl((unsigned long)(unsigned)val, s, radix, false);
}

char *ltoa(long val, char *s, int radix)
{
    if (radix == 10 && val < 0) return pb_itoa_impl((unsigned long)(-val), s, radix, true);
    return pb_itoa_impl((unsigned long)val, s, radix, false);
}

char *ultoa(unsigned long val, char *s, int radix)
{
    return pb_itoa_impl(val, s, radix, false);
}

// SPI 空实例（Astarok include 了 SPI.h）
#include <SPI.h>
SPIClass SPI;

