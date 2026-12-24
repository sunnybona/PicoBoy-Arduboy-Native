// Arduino.h — 极薄兼容层（PicoBoy / RP2040 原生跑 Arduboy 游戏用）
// 只提供 Arduboy2 生态里真正用到的那部分 Arduino API。
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

typedef uint8_t byte;
typedef bool boolean;
typedef uint16_t word;

// F("...") 在 AVR 上放进 flash 并标成这个类型；ARM 上就是普通 const char*，
// 但这个类型名必须存在（很多游戏库的 print/printEx 重载签名里写着它）。
class __FlashStringHelper;

#ifndef HIGH
#define HIGH 1
#endif
#ifndef LOW
#define LOW 0
#endif
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3

// ---- PROGMEM 在 ARM 上是空壳 ----
#define PROGMEM
#define PGM_P const char *
#define PSTR(s) (s)
#define F(s) (reinterpret_cast<const __FlashStringHelper *>(s))
#define FPSTR(p) (reinterpret_cast<const __FlashStringHelper *>(p))
#define pgm_read_byte(addr)      (*(const uint8_t *)(addr))
#define pgm_read_word(addr)      (*(const uint16_t *)(addr))
#define pgm_read_dword(addr)     (*(const uint32_t *)(addr))
#define pgm_read_float(addr)     (*(const float *)(addr))
#define pgm_read_ptr(addr)       (*(void *const *)(addr))
#define pgm_read_byte_near(a)    pgm_read_byte(a)
#define pgm_read_word_near(a)    pgm_read_word(a)
#define memcpy_P   memcpy
#define memcmp_P   memcmp
#define strcpy_P   strcpy
#define strncpy_P  strncpy
#define strcat_P   strcat
#define strcmp_P   strcmp
#define strlen_P   strlen
#define sprintf_P  sprintf
#define snprintf_P snprintf
#define vsnprintf_P vsnprintf
#define PROGMEM_readAnything(dst, src) memcpy((dst), (src), sizeof(*(dst)))

#define bit(b) (1UL << (b))
#ifndef _BV
#define _BV(b) (1UL << (b))
#endif
#define bitRead(v, b)      (((v) >> (b)) & 0x01)
#define bitSet(v, b)       ((v) |= (1UL << (b)))
#define bitClear(v, b)     ((v) &= ~(1UL << (b)))
#define bitWrite(v, b, x)  ((x) ? bitSet(v, b) : bitClear(v, b))

#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef abs
#define abs(x) ((x) > 0 ? (x) : -(x))
#endif

long map(long x, long in_min, long in_max, long out_min, long out_max);

// AVR libc 的整数转字符串（newlib 只给了 utoa）
char *itoa(int val, char *s, int radix);
char *ltoa(long val, char *s, int radix);
char *ultoa(unsigned long val, char *s, int radix);

#include "binary.h"   // B00000000 这类二进制常量

#define lowByte(w)  ((uint8_t)((w) & 0xff))
#define highByte(w) ((uint8_t)((w) >> 8))
#define word(h, l)  ((uint16_t)(((uint16_t)(h) << 8) | (l)))
#define lsb(x) ((uint8_t)((x) & 0xFF))
#define msb(x) ((uint8_t)(((x) >> 8) & 0xFF))

#ifndef constrain
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#endif
#ifndef sq
#define sq(x) ((x) * (x))
#endif
#ifndef radians
#define radians(deg) ((deg) * DEG_TO_RAD)
#endif
#ifndef degrees
#define degrees(rad) ((rad) * RAD_TO_DEG)
#endif
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define RAD_TO_DEG 57.295779513082320876798154814105

#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
#define HALF_PI 1.5707963267948966192313216916398
#define TWO_PI 6.283185307179586476925286766559
#define EULER 2.718281828459045235360287471352
#define SQRT2 1.4142135623730950488016887242097

// 中断开关（Cortex-M0+）
static inline void interrupts(void) { __asm volatile("cpsie i" ::: "memory"); }
static inline void noInterrupts(void) { __asm volatile("cpsid i" ::: "memory"); }

inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t, uint8_t) {}
inline int digitalRead(uint8_t) { return 0; }
inline int analogRead(uint8_t) { return 0; }
inline void analogWrite(uint8_t, int) {}

#ifdef __cplusplus
extern "C" {
#endif

uint32_t millis(void);
uint32_t micros(void);
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
extern uint32_t clockCyclesPerMicrosecond;
uint32_t clockCycles(void);

#ifdef __cplusplus
}

// 这几个是 C++ 重载，不能挂 C 链接（会和 newlib 的 random(void) 撞）
long random(long howbig);
long random(long howsmall, long howbig);
void randomSeed(unsigned long seed);

// 扬声器（pin5 = 通道 A，pin13 = 通道 B），由 lib/audio_pb.cpp 实现
void tone(uint8_t pin, uint32_t frequency);
void tone(uint8_t pin, uint32_t frequency, uint32_t duration_ms);
void noTone(uint8_t pin);
void playtune_note(uint8_t chan, uint32_t freq);
#endif

#include "Print.h"
#include "WString.h"

// Serial：直接走 USB CDC（stdio）
class HardwareSerial : public Print
{
  public:
    void begin(unsigned long) {}
    void begin(unsigned long, uint8_t) {}
    void end() {}
    int available() { return 0; }
    int read() { return -1; }
    void flush() { fflush(stdout); }
    operator bool() const { return true; }
    using Print::write;
    virtual size_t write(uint8_t c) override { return fputc((int)c, stdout) == EOF ? 0 : 1; }
};

extern HardwareSerial Serial;
