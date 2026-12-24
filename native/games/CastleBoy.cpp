// CastleBoy —— 由 tools/add_games.py 生成：等价于 Arduino IDE 的一个编译单元
#include <Arduino.h>
#include <Arduboy2.h>


#include "global.h"

#include "menu.h"
#include "game.h"
#include "assets.h"


// ===== 自动生成的原型（代替 Arduino IDE 的自动原型）=====
void setup();
void loop();
// ===== 原型结束 =====

uint8_t bootCounter = 0;

void setup(){

  ab.begin();
  ab.setFrameRate(FPS);

  Menu::showTitle();
}

void loop()
{
  if (!ab.nextFrame())
  {
    return;
  }

  ab.clear();
  
  if(bootCounter < 120)
  {
    bootCounter++;
    sprites.drawOverwrite(49, 14, logo, 0);
    ab.display();
    return;
  }

  ab.pollButtons();
  Menu::loop();

#ifdef DEBUG_LOG
  drawDebugLog();
#endif

#ifdef DEBUG_CPU
  drawDebugCpu();
#endif

#ifdef DEBUG_RAM
  drawDebugRam();
#endif

  if (flashCounter > 0)
  {
    ab.fillRect(0, 0, 128, 64, WHITE);
    flashCounter--;
  }
  ab.display();
}


