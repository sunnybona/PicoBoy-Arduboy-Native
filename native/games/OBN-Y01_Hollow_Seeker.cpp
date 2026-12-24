// OBN-Y01_Hollow_Seeker —— 由 tools/add_games.py 生成：等价于 Arduino IDE 的一个编译单元
#include <Arduino.h>
#include <Arduboy2.h>
#include "common.h"

//#if ARDUBOY_LIB_VER != 10101
//#error
//#endif // It may work even if you use other version.

/*  Defines  */


// ===== 自动生成的原型（代替 Arduino IDE 的自动原型）=====
boolean outEn();
void setup();
void loop();
// ===== 原型结束 =====

enum MODE {
    LOGO_MODE = 0,
    TITLE_MODE,
    GAME_MODE
};

/*  Typedefs  */


typedef struct {
    void(*initFunc)(void);
    bool(*updateFunc)(void);
    void(*drawFunc)(void);
} MODULE_FUNCS;

/*  Global Variables  */

boolean outEn() {return true;}
MyArduboy arduboy;
ArduboyPlaytune pTunes(outEn);

/*  Local Variables  */

static const MODULE_FUNCS moduleTable[] = {
    { initLogo,  updateLogo,  drawLogo  }, 
    { initTitle, updateTitle, drawTitle }, 
    { initGame,  updateGame,  drawGame  }, 
};

static MODE mode = LOGO_MODE;

/*---------------------------------------------------------------------------*/

void setup()
{
    arduboy.begin();
    arduboy.setFrameRate(60);
    pTunes.initChannel(0);
    moduleTable[LOGO_MODE].initFunc();
}

void loop()
{
    if (!(arduboy.nextFrame())) return;
    bool isDone = moduleTable[mode].updateFunc();
    moduleTable[mode].drawFunc();
    arduboy.display();
    if (isDone) {
        mode = (mode == TITLE_MODE) ? GAME_MODE : TITLE_MODE;
        moduleTable[mode].initFunc();
    }
}


