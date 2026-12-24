// EEPROM.cpp — 模拟 EEPROM 的读写接口，实际落在槽位末尾 flash 扇区
#include <Arduino.h>
#include <EEPROM.h>
#include "pb_common.h"

extern "C" uint8_t *pb_eeprom_buffer(void);

EEPROMClass EEPROM;

uint8_t EEPROMClass::read(int idx)
{
    if (idx < 0 || idx >= PB_EEPROM_SIZE) return 0xFF;
    return pb_eeprom_buffer()[idx];
}

void EEPROMClass::write(int idx, uint8_t val)
{
    if (idx < 0 || idx >= PB_EEPROM_SIZE) return;
    uint8_t *b = pb_eeprom_buffer();
    if (b[idx] == val) return;
    b[idx] = val;
    pb_eeprom_mark_dirty();
}

void EEPROMClass::update(int idx, uint8_t val) { write(idx, val); }
