// Kong —— 由 tools/add_games.py 生成：等价于 Arduino IDE 的一个编译单元
#include <Arduino.h>
#include <Arduboy2.h>
#include "src/Game.h"
#include "src/utils/Arduboy2Ext.h"

#ifdef NO_USB
//ARDUBOY_NO_USB 
#endif


// ===== 自动生成的原型（代替 Arduino IDE 的自动原型）=====
boolean outEn();
void setup();
void loop();
// ===== 原型结束 =====

Game game;

boolean outEn() {return true;}
ArduboyTones sound(outEn);

void setup() {
	game.setup();
}

void loop() {
	game.loop();
}


