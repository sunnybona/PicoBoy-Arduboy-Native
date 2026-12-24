// SRN_AB —— 由 tools/add_games.py 生成：等价于 Arduino IDE 的一个编译单元
#include <Arduino.h>
#include <Arduboy2.h>
/*
  SIRÈNE: http://www.team-arg.org/srn-manual.html

  Arduboy version 1.2.2:  http://www.team-arg.org/srn-downloads.html

  MADE by TEAM a.r.g. : http://www.team-arg.org/more-about.html

  2016 - JO3RI - JUSTIN_CYR

  License: MIT : https://opensource.org/licenses/MIT

*/

//determine the game
#define GAME_ID 42

#ifdef EPS8266
#include <ESP8266WiFi.h>
#endif

#include "globals.h"
#include "menu.h"
#include "game.h"
#include "inputs.h"
#include "player.h"
#include "enemies.h"
#include "elements.h"
#include "stages.h"


// ===== 自动生成的原型（代替 Arduino IDE 的自动原型）=====
void setup();
void loop();
// ===== 原型结束 =====

typedef void (*FunctionPointer) ();

const FunctionPointer PROGMEM  mainGameLoop[] = {
  stateMenuIntro,
  stateMenuMain,
  stateMenuHelp,
  stateMenuPlay,
  stateMenuInfo,
  stateMenuSoundfx,
  stateGameNextStage,
  stateGamePlaying,
  stateGamePause,
  stateGameOver,
  stateGameEnded,
};


void setup() {
#ifdef EPS8266
  WiFi.mode(WIFI_OFF);
#endif
  arduboy.begin();
  arduboy.setFrameRate(60);                                 // set the frame rate of the game at 60 fps
}


void loop() {
  if (!(arduboy.nextFrame())) return;
  arduboy.pollButtons();
  arduboy.clear();
  ((FunctionPointer) pgm_read_dword (&mainGameLoop[gameState]))();
  arduboy.display();
}


