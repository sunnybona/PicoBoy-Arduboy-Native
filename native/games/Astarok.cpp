// Astarok —— 由 tools/add_games.py 生成：等价于 Arduino IDE 的一个编译单元
#include <Arduino.h>
#include <Arduboy2.h>
//#include <EEPROM.h>
#include <SPI.h>

#include "AstarokGame.h"
#include "src/images/Images.h"
#include "src/utils/Arduboy2Ext.h"
#include "src/utils/Constants.h"
#include "src/utils/Enums.h"
#include "src/utils/Structs.h"
#include "src/font/Font4x6.h"
//#include <ArduboyPlaytune.h>
#include <ArduboyPlaytune.h>


// ===== 自动生成的原型（代替 Arduino IDE 的自动原型）=====
boolean outEn();
void setup();
void loop();
void initEEPROM(bool forceOverwrite);
void checkHighScoreSlot(uint16_t score);
void writeHighScoreEntry(HighScoreVars &highScoreVars);
void highScores();
void introText_Init();
void introText();
void seed_Init();
void seed();
void splashScreen_Init();
void splashScreen();
void drawBackground();
void titleScreen();
// ===== 原型结束 =====

Arduboy2Ext arduboy;
boolean outEn() {return true;}
ArduboyPlaytune tunes(outEn);
//ArduboyPlaytune tunes(arduboy.audio.enabled);
AstarokGame game(&arduboy, &tunes);
GameState gameState = GameState::SplashScreen_Init;

TitleScreenVars titleScreenVars;
HighScoreVars highScoreVars;
IntroTextVars introTextVars;
SeedVars seedVars;

#ifndef DEBUG
 //   ARDUBOY_NO_USB 
#endif

void setup() {

    arduboy.boot();
    arduboy.setFrameRate(30);
//	arduboy.flashlight();
//	arduboy.systemButtons();

    #ifndef DEBUG
    arduboy.audio.begin();
    tunes.initChannel(PIN_SPEAKER_1);
    tunes.initChannel(PIN_SPEAKER_2);    
    #endif

    initEEPROM(false);

}

void loop() {

    if (!arduboy.nextFrame()) return;
    arduboy.pollButtons();

    switch (gameState) {

        case GameState::SplashScreen_Init:

            splashScreen_Init();
            splashScreen();
            arduboy.display(false);
            break;

        case GameState::SplashScreen:

            splashScreen();
            arduboy.display(false);
            break;

        case GameState::Title_Init:

            tunes.playScore(Sounds::Theme);
            gameState = GameState::Title;
            titleScreen();
            arduboy.display(true);
            break;

        case GameState::Title:

            titleScreen();
            arduboy.display(true);
            break;

        case GameState::IntroText_Init:

            introText_Init();
            introText();
            arduboy.display(true);
            break;

        case GameState::IntroText:

            introText();
            arduboy.display(true);
            break;

        case GameState::Seed_Init:

            seed_Init();
            seed();
            arduboy.display(true);
            break;

        case GameState::Seed:

            seed();
            arduboy.display(true);
            break;

        case GameState::Game_Init:

            game.newGame();
            gameState = GameState::Game_Play;
            game.cycle(gameState);
            game.draw();

            if (game.event == EventType::Death) {
                game.drawScorePanel();
            }

            arduboy.displayWithBackground(game.mapNumber % 2 ? MapLevel::AboveGround : MapLevel::BelowGround);
            break;

        case GameState::Game_Play:

            game.cycle(gameState);
            game.draw();

            if (game.event == EventType::Death) {
                game.drawScorePanel();
            }

            arduboy.displayWithBackground(game.mapNumber % 2 ? MapLevel::AboveGround : MapLevel::BelowGround);
            break;

        case GameState::Game_Mini:

            game.draw();
            game.playMiniGame(gameState);
            arduboy.displayWithBackground(game.mapNumber % 2 ? MapLevel::AboveGround : MapLevel::BelowGround);
            break;

        case GameState::HighScore_Check:

            highScoreVars.reset();
            checkHighScoreSlot(game.score + game.player.x / Constants::TileSize);

            if (highScoreVars.slot != Constants::EEPROM_No_Slot) {
                game.arduboy->resetFrameCount();
                gameState = GameState::HighScore_Flash;
            } 
            else {
                gameState = GameState::HighScore_NoFlash;
            }

            highScores();
            arduboy.display(true);
            break;

        case GameState::HighScore_Flash:
        case GameState::HighScore_NoFlash:

            highScores();
            arduboy.display(true);
            break;

    }

}

// ---- Astarok_HighScores.ino ----
#include "src/utils/Arduboy2Ext.h"
//#include <EEPROM.h>

void initEEPROM(bool forceOverwrite) {

    uint8_t c1 = EEPROM.read(Constants::EEPROM_Start_C1);
    uint8_t c2 = EEPROM.read(Constants::EEPROM_Start_C2);

    if (c1 != 'A' || c2 != 'T' || forceOverwrite) {

        EEPROM.write(Constants::EEPROM_Start_C1, 'A');
        EEPROM.write(Constants::EEPROM_Start_C2, 'T');  

        uint16_t score = 30;
        uint8_t sounds = 1;

        EEPROM.put(Constants::EEPROM_Sounds, sounds);

        for (uint8_t i = 0; i < 5; i++) {
            EEPROM.write(Constants::EEPROM_Seeds + i, 0);
        }

        for (uint8_t i = 0; i < Constants::NumberOfScores; i++) {

            EEPROM.put(Constants::EEPROM_Scores + (7 * i), score = score - 10);
            EEPROM.write(Constants::EEPROM_Scores + (7 * i) + 2, 0);
            EEPROM.write(Constants::EEPROM_Scores + (7 * i) + 3, 0);
            EEPROM.write(Constants::EEPROM_Scores + (7 * i) + 4, 0);
            EEPROM.write(Constants::EEPROM_Scores + (7 * i) + 5, 0);
            EEPROM.write(Constants::EEPROM_Scores + (7 * i) + 6, 0);

        }

    } 
 //   EEPROM.commit();
}


// Returns the new slot the provided high score should occupy ..
void checkHighScoreSlot(uint16_t score) {

    uint16_t tmpScore = 0;

    for (uint8_t i = 0; i < Constants::NumberOfScores; i++) {

        EEPROM.get(Constants::EEPROM_Scores + (7 * i), tmpScore);

        if (tmpScore < score) {
            
            highScoreVars.slot = i;
            highScoreVars.score = game.score + game.player.x / Constants::TileSize;

            for (uint8_t i = 0; i < 5; i++) {
                highScoreVars.seeds[i] = seedVars.seed[i];
            }
            
            writeHighScoreEntry(highScoreVars);
            return;

        }

    }

    highScoreVars.slot = Constants::EEPROM_No_Slot;

}

void writeHighScoreEntry(HighScoreVars &highScoreVars) {


    // Move the scores down one ..

    for (uint8_t j = Constants::NumberOfScores - 1; j > highScoreVars.slot; j--) {          

        for (uint8_t k = 0; k < 7; k++) {

            EEPROM.write(Constants::EEPROM_Scores + (7 * j) + k, (char)EEPROM.read(Constants::EEPROM_Scores + (7 * (j - 1)) + k));

        }

    }


    // Write score and initials to the nominated slot ..

    EEPROM.put(Constants::EEPROM_Scores + (7 * highScoreVars.slot), game.score + game.player.x / Constants::TileSize);

    for (uint8_t i = 0; i < 5; i++) {

        EEPROM.write(Constants::EEPROM_Scores + (7 * highScoreVars.slot) + 2 + i, highScoreVars.seeds[i]);

    }
// EEPROM.commit();
}

void highScores() {

    uint16_t score;

    // Rnadomly spin a rune ..

    if (gameState == GameState::HighScore_NoFlash && highScoreVars.spinCountdown == 0) {

        highScoreVars.index = hash(game.seed) % 14;
        highScoreVars.spinIndex = 16;
        highScoreVars.spinCountdown = 100;

    }


    // Render screen ..

    Sprites::drawOverwrite(1, 0, Images::Underground_Chain, 0);
    Sprites::drawOverwrite(9, 1, Images::TopThree, 0);
    Sprites::drawOverwrite(65, 0, Images::Underground_Chain, 0);

    for (uint8_t x = 74; x < 128; x = x + 4) {

        Sprites::drawOverwrite(x, 1, Images::HighScore_Pattern, 0);

    }

    for (uint8_t i = 0; i < Constants::NumberOfScores; i++) {

        // If we are not editing this slot, the render it normally ..
        
        if (gameState == GameState::HighScore_NoFlash || i != highScoreVars.slot || arduboy.getFrameCountHalf(32)) {

            EEPROM.get(Constants::EEPROM_Scores + (7 * i), score);

            for (uint8_t j = 0; j < 5; j++) {

                if ((i * 5) + j == highScoreVars.index && highScoreVars.spinIndex > 0) {
                    Sprites::drawOverwrite(1 + (j * 14), 15 + (i * 17), Images::Rune_Frame, 16 - highScoreVars.spinIndex);
                }
                else {
                    Sprites::drawOverwrite(1 + (j * 14), 15 + (i * 17), Images::Rune_Frame, 0);
                    Sprites::drawOverwrite(4 + (j * 14), 15 + (i * 17) + 4, Images::Runes, EEPROM.read(Constants::EEPROM_Scores + (7 * i) + 2 + j));
                }

            }

            // Render score always ..

            uint8_t digits[6] = {};
            extractDigits(digits, score);
            
            for (uint8_t j = 0; j < 6; j++) {
                Sprites::drawSelfMasked(69 + ((6 - j) * 5), 15 + (i * 17) + 4, Images::Numbers, digits[j]);
            }

        }

    }

    Sprites::drawOverwrite(105, 16, Images::Outside_Exit_00, 0);
    Sprites::drawOverwrite(108, 53, Images::HighScore_Pattern_2, 0);


    // Handle player input ..

    uint8_t justPressed = arduboy.justPressedButtons();
    uint8_t pressed = arduboy.pressedButtons();

    if ((pressed & LEFT_BUTTON) && (pressed & RIGHT_BUTTON)) {
        
        highScoreVars.resetCounter++;

        if (highScoreVars.resetCounter == 64) {
            initEEPROM(true);
            highScoreVars.resetCounter = 0;
        }

    }
    else if ((justPressed & A_BUTTON) || (justPressed & B_BUTTON)) {

        gameState = GameState::Title_Init;
        highScoreVars.resetCounter = 0;

    }
    else {

        highScoreVars.resetCounter = 0;

    }

    if (arduboy.frameCount >= 126 && gameState == GameState::HighScore_Flash) gameState = GameState::HighScore_NoFlash;
    highScoreVars.decSpinIndex();

}

// ---- Astarok_IntroText.ino ----
#include "src/utils/Arduboy2Ext.h"
#include "src/utils/Constants.h"
#include "src/images/Images.h"


const uint8_t textLengths[] = { 90, 84, 87 };

const uint8_t PROGMEM IntroText_00[] = { 3,'E','a','c','h',' ','y','e','a','r',' ','t','h','e',' ','p','e','o','p','l','e',' ','o','f','~','t','h','e',' ','v','i','l','l','a','g','e', 
                            ' ','c','h','o','o','s','e',' ','a',' ','n','e','w','~',12,'c','h','a','m','p','i','o','n',' ','t','o',' ','p','r','o','t','e','c','t','~',15,'t',
                            'h','e','m',' ','f','r','o','m',' ','A','s','t','a','r','o','k','.' };

const uint8_t PROGMEM IntroText_01[] = { 7, 'C','o','m','p','e','t','e',' ','i','n',' ','t','h','e',' ','t','r','i','a','l','s','~',6,'t','o',' ','s','e','e',' ','h','o','w',' ','f','a',
                            'r',' ','y','o','u',' ','c','a','n','~',11,'g','e','t',' ','a','n','d',' ','y','o','u',' ','c','o','u','l','d',' ','b','e','~',25,'t','h','a','t',' ','c','h','a','m','p','i','o','n','!' };


const uint8_t PROGMEM IntroText_02[] = { 10,'Y','o','u','r',' ','c','h','o','i','c','e',' ','o','f',' ','r','u','n','e','s','~',7,'w','i','l','l',' ','s','e','l','e','c','t',' ',
                            'd','i','f','f','e','r','e','n','t','~',12,'c','o','u','r','s','e','s',' ','.','.',' ','s','o','m','e',' ','a','r','e','~',13,'e','a','s','i','e','r',
                            ' ','t','h','a','n',' ','o','t','h','e','r','s','!' };

const uint8_t * const IntroTexts[] = { IntroText_00, IntroText_01, IntroText_02 }; 

void introText_Init() {

    introTextVars.reset();
    gameState = GameState::IntroText;

}

void introText() {

    uint8_t line = 0;
    uint8_t x = 0;
    
    Sprites::drawSelfMasked(1, 1, Images::EnterRunes_00, 0);
    Sprites::drawSelfMasked(1, 54, Images::EnterRunes_02, 0);
    Sprites::drawSelfMasked(120, 1, Images::EnterRunes_01, 0);
    Sprites::drawSelfMasked(120, 54, Images::EnterRunes_03, 0);

    arduboy.drawFastHLine(1, 1, 125);
    arduboy.drawFastHLine(1, 61, 125);
    arduboy.drawFastHLine(3, 63, 122);


    for (uint8_t i = 0; i < introTextVars.index; i++) {

        uint8_t c = pgm_read_byte(&IntroTexts[introTextVars.panel][i]);

        switch (c) {

            case '~':
                line++;
                x = 0;
                break;

            case 0 ... 31:
                x = x + c;
                break;

            case ' ':
                x = x + 4;
                break;
            
            default:
                Sprites::drawSelfMasked(6 + x, 13 + (line * 10), Font::Images, Font::getIndex(c));
                x = x + 5;
                break;

        }
        
    }


    if (introTextVars.index < textLengths[introTextVars.panel] && arduboy.getFrameCount(2)) {

        introTextVars.index++;

    }


    uint8_t justPressed = arduboy.justPressedButtons();

    if (justPressed & A_BUTTON || justPressed & B_BUTTON) {
        
        if (introTextVars.index == textLengths[introTextVars.panel] && introTextVars.skipTypewriter == false) {
            introTextVars.panel++;
            introTextVars.index = 0;
        }
        else {
            if (introTextVars.skipTypewriter) introTextVars.panel++;
            introTextVars.skipTypewriter = true;
            introTextVars.index = textLengths[introTextVars.panel];
        }

        if (introTextVars.panel == 3) {
            tunes.stopScore();
            gameState = GameState::Seed_Init;
        }

    }

}


// ---- Astarok_Seed.ino ----
#include "src/utils/Arduboy2Ext.h"
#include "src/utils/Constants.h"
#include "src/images/Images.h"

void seed_Init() {

    seedVars.reset();
    gameState = GameState::Seed;

}

void seed() {

    drawBackground();
    
    Sprites::drawSelfMasked(34, 8, Images::EnterRunes_Text, 0);
    Sprites::drawSelfMasked(24, 21, Images::EnterRunes_00, 0);
    Sprites::drawSelfMasked(24, 47, Images::EnterRunes_02, 0);
    Sprites::drawSelfMasked(96, 21, Images::EnterRunes_01, 0);
    Sprites::drawSelfMasked(96, 47, Images::EnterRunes_03, 0);

    arduboy.drawFastHLine(24, 21, 72);
    arduboy.drawFastHLine(24, 54, 72);
    arduboy.drawFastHLine(26, 56, 75);

    for (uint8_t i = 0; i < 5; i++) {

        if (i == seedVars.index && seedVars.spinIndex > 0) {
            Sprites::drawOverwrite(30 + (i* 14), 31, Images::Rune_Frame, 16 - seedVars.spinIndex);
        }
        else {
            Sprites::drawOverwrite(30 + (i* 14), 31, Images::Rune_Frame, 0);
            Sprites::drawOverwrite(33 + (i* 14), 35, Images::Runes, seedVars.seed[i]);
        }

    }

    Sprites::drawSelfMasked(33 + (seedVars.index * 14), 26, Images::ArrowUp, 0);
    Sprites::drawSelfMasked(33 + (seedVars.index* 14), 47, Images::ArrowDown, 0);

    uint8_t justPressed = arduboy.justPressedButtons();

    if (seedVars.spinIndex == 0) {

        if (justPressed & UP_BUTTON) {
            seedVars.incValue();
            tunes.playScore(Sounds::ButtonPress);
        }

        if (justPressed & DOWN_BUTTON) { 
            seedVars.decValue();
            tunes.playScore(Sounds::ButtonPress);
        }

        if (justPressed & LEFT_BUTTON) { 
            if (seedVars.decIndex()) tunes.playScore(Sounds::ButtonPress);
        }

        if (justPressed & RIGHT_BUTTON) { 
            if (seedVars.incIndex()) tunes.playScore(Sounds::ButtonPress);
        }

        if ((justPressed & A_BUTTON) || (justPressed & B_BUTTON)) {

            game.seed = seedVars.getSeedValue();
            for (uint8_t a = 0; a < Constants::GameSeeds; a++ ) {
                game.seeds[a] = hash(game.seed);
            }

            tunes.playScore(Sounds::ButtonPress);
            gameState = GameState::Game_Init;

        }

    }

    seedVars.decSpinIndex();

}


// ---- Astarok_SplashScreen.ino ----
#include "src/utils/Arduboy2Ext.h"

// ----------------------------------------------------------------------------
//  Initialise state ..
//
void splashScreen_Init() {

    gameState = GameState::SplashScreen;

}


// ----------------------------------------------------------------------------
//  Handle state updates .. 
//
void splashScreen() { 

    auto justPressed = arduboy.justPressedButtons();

    if (justPressed > 0) {
        
        gameState = GameState::Title_Init; 

    }


    Sprites::drawOverwrite(32, 17, Images::PPOT, 0);

    uint8_t y = 17; // Default pixel position 1 is hidden in the top line of the image
    switch (arduboy.getFrameCount(48)) {

        case 12 ... 23:
            y = 30; // Move pixel down to position 2
            /*-fallthrough*/
        case 0 ... 11:
            Sprites::drawOverwrite(91, 25, Images::PPOT_Arrow, 0); // Flash 'Play' arrow
            break;

        case 24 ... 35:
            y = 31; // Move pixel down to position 3
            break;

        default: // 36 ... 47:
            y = 32; // Move pixel down to position 4
            break;

    }

    arduboy.drawPixel(52, y, WHITE); // Falling pixel represents the tape spooling
    if (y % 2 == 0) { // On even steps of pixel movement, update the spindle image
        Sprites::drawOverwrite(45, 28, Images::PPOT_Spindle, 0);
    }

}

// ---- Astarok_Title.ino ----
#include "src/utils/Arduboy2Ext.h"

void drawBackground() {


    Sprites::drawOverwrite(4, 12, Images::Underground_Brick, 0);
    Sprites::drawOverwrite(105, 12, Images::Underground_Brick, 0);

    Sprites::drawOverwrite(-10, 27, Images::Underground_Brick, 0);
    Sprites::drawOverwrite(119, 27, Images::Underground_Brick, 0);

    Sprites::drawOverwrite(4, 41, Images::Underground_Brick, 0);
    Sprites::drawOverwrite(105, 41, Images::Underground_Brick, 0);

    Sprites::drawOverwrite(11, 27, Images::Torch, arduboy.getFrameCount(16) / 4);
    Sprites::drawOverwrite(111, 27, Images::Torch, arduboy.getFrameCount(16) / 4);

}

void titleScreen() {

    uint8_t justPressed = arduboy.justPressedButtons();

    Sprites::drawOverwrite(24, 4, Images::Title, 0);
    Sprites::drawSelfMasked(35, 0, Images::Underground_Chain, 0);
    Sprites::drawSelfMasked(90, 0, Images::Underground_Chain, 0);    
    drawBackground();

    Sprites::drawOverwrite(titleScreenVars.index == TitleScreenMode::Play ? 35 : 65, 59, Images::Title_Highlight, 0);

    if (arduboy.audio.enabled()) {
        Sprites::drawExternalMask(119, 56, Images::Sound_On, Images::Sound_Mask, 0, 0);
    }
    else {
        Sprites::drawExternalMask(119, 56, Images::Sound_Off, Images::Sound_Mask, 0, 0);
    }

    if ((justPressed & A_BUTTON) || (justPressed & B_BUTTON)) {

        switch (titleScreenVars.index) {

            case TitleScreenMode::Play:
                gameState = GameState::IntroText_Init;
                break;

            case TitleScreenMode::HighScore:
                gameState = GameState::HighScore_NoFlash;
                break;

        }

    }

    if ((justPressed & UP_BUTTON) || (justPressed & DOWN_BUTTON)) {
        
        if (arduboy.audio.enabled()) {

            arduboy.audio.off(); 
            arduboy.audio.saveOnOff();

        }
        else {

            arduboy.audio.on(); 
            arduboy.audio.saveOnOff();

        }

    }

    if (justPressed & LEFT_BUTTON) {

        titleScreenVars.index = TitleScreenMode::Play;

    }

    if (justPressed & RIGHT_BUTTON) {

        titleScreenVars.index = TitleScreenMode::HighScore;

    }

}


