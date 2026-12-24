// game_main.cpp — 每个游戏固件的入口：板级初始化 + 存档装载 + setup()/loop()
#include <Arduino.h>

#include "pb_common.h"
#include "picoboy/pb_audio.h"
#include "pico/stdlib.h"

#ifndef GAME_SLOT
#define GAME_SLOT 0
#endif

#ifdef __cplusplus
extern "C" {
#endif
void arduino_auto_seed(void);
#ifdef __cplusplus
}
#endif

/* 由 sketch（.ino / .cpp）提供 */
void setup(void);
void loop(void);

int main(void)
{
    pb_init_all();
    arduino_auto_seed();
    pb_eeprom_load(GAME_SLOT);

    setup();
    while (1) loop();
    return 0;
}
