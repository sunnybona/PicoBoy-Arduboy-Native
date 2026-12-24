// EEPROM.h — 1024B 模拟 EEPROM（RAM 影子 + 每槽末尾 flash 扇区）
#pragma once

#include <stdint.h>
#include <string.h>

class EEPROMClass
{
  public:
    uint8_t read(int idx);
    void write(int idx, uint8_t val);
    void update(int idx, uint8_t val);
    uint16_t length() { return 1024; }

    template <typename T> T &get(int idx, T &t)
    {
        uint8_t *p = (uint8_t *)&t;
        for (unsigned i = 0; i < sizeof(T); i++) p[i] = read(idx + (int)i);
        return t;
    }

    template <typename T> const T &put(int idx, const T &t)
    {
        const uint8_t *p = (const uint8_t *)&t;
        for (unsigned i = 0; i < sizeof(T); i++) update(idx + (int)i, p[i]);
        return t;
    }
};

extern EEPROMClass EEPROM;

// ---- avr/eeprom.h 那套按字节的裸接口（OBN 系列游戏直接用） ----
// 注意：只提供 byte 版。word 版和 eeprom_busy_wait 由游戏自己实现（OBN 的 title.cpp
// 里有同名定义，我们在这里再写会撞车）。
#define EEMEM
inline uint8_t eeprom_read_byte(const uint8_t *p) { return EEPROM.read((int)(uintptr_t)p); }
inline void eeprom_write_byte(uint8_t *p, uint8_t v) { EEPROM.update((int)(uintptr_t)p, v); }
inline void eeprom_update_byte(uint8_t *p, uint8_t v) { EEPROM.update((int)(uintptr_t)p, v); }
// 有些游戏把地址直接当整数传（eeprom_read_byte(eepAddr++)）
inline uint8_t eeprom_read_byte(uint16_t addr) { return EEPROM.read((int)addr); }
inline void eeprom_write_byte(uint16_t addr, uint8_t v) { EEPROM.update((int)addr, v); }
inline void eeprom_update_byte(uint16_t addr, uint8_t v) { EEPROM.update((int)addr, v); }
