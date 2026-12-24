// SPI.h — 空壳。Astarok 的 .ino 里 include 了它，但 Arduboy 上并没有真的用 SPI
// （屏幕是并行/自定义总线）。RP2040 这边显示走 BSP，给个空头让它编过即可。
#pragma once

#include <stdint.h>

#define SPI_MODE0 0
#define SPI_MODE1 1
#define SPI_MODE2 2
#define SPI_MODE3 3
#define MSBFIRST 1
#define LSBFIRST 0

class SPISettings
{
  public:
    SPISettings() {}
    SPISettings(uint32_t, uint8_t, uint8_t) {}
};

class SPIClass
{
  public:
    void begin() {}
    void end() {}
    void beginTransaction(SPISettings) {}
    void endTransaction() {}
    void setBitOrder(uint8_t) {}
    void setDataMode(uint8_t) {}
    void setClockDivider(uint8_t) {}
    uint8_t transfer(uint8_t v) { return v; }
    uint16_t transfer16(uint16_t v) { return v; }
    void transfer(void *, size_t) {}
};

extern SPIClass SPI;
