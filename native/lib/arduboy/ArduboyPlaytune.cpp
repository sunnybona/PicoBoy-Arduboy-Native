// ArduboyPlaytune.cpp — PicoBoy(RP2040) 实现
//
// 参考 ESPboy_Playtune（ESPboy / ESP8266 上跑 ArduboyPlaytune 的成熟移植）改写：
//   1) 乐谱 wait 是 **2 字节大端 15 位毫秒数**，不是单字节累加（原 AVR 库的语义）；
//   2) 时间基准落在**音频采样**上（不是 10ms 轮询），由 lib/audio_pb.cpp 每块样本驱动，
//      所以换音在采样级准确，不会因为帧率抖动跑调；
//   3) MIDI 音高用标准 128 项频率表。
// 原库靠 AVR 定时器 ISR 出声，这里没有定时器：音频混音器就是我们的"定时器"。
#include <Arduino.h>
#include "ArduboyPlaytune.h"

/* 由 lib/audio_pb.cpp 提供：把某个通道设成指定频率的方波（freq=0 表示关） */
extern void playtune_note(uint8_t chan, uint32_t freq);
extern "C" void arduboy_playtune_advance(int n);

#define PT_RATE      44100u
#define PT_CHANNELS  2
#define PT_INF       0xFFFFFFFFu   /* 持续到显式 stopNote */

namespace {

boolean (*volatile outEnFn)() = nullptr;

/* MIDI 0..127 -> Hz（midi2tones / ArduboyPlaytune 标准表） */
const uint16_t midi_hz[128] = {
    16, 17, 18, 19, 21, 22, 23, 24, 26, 28, 29, 31,
    33, 35, 37, 39, 41, 44, 46, 49, 52, 55, 58, 62, 65,
    69, 73, 78, 82, 87, 92, 98, 104, 110, 117, 123, 131,
    139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247, 262,
    277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494, 523,
    554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988, 1047,
    1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976, 2093,
    2217, 2349, 2489, 2637, 2794, 2960, 3136, 3322, 3520, 3729, 3951, 4186,
    4435, 4699, 4978, 5274, 5588, 5920, 6272, 6645, 7040, 7459, 7902, 8372,
    8870, 9397, 9956, 10548, 11175, 11840, 12544, 13290, 14080, 14917,
    15804, 16744, 17740, 18795, 19912, 21096, 22351, 23680, 25088
};

/* 每个混音通道还剩多少采样就自动静音（0=静音，PT_INF=一直响） */
uint32_t chn_dur[PT_CHANNELS];

const uint8_t *song_data = nullptr;
const uint8_t *song_ptr  = nullptr;
uint32_t       song_wait = 0;       /* 距离下一个乐谱命令的采样数 */
uint8_t        song_repeat = 0;
bool           song_playing = false;
bool           tone_mutes_score = false;

inline void note_on(uint8_t chan, uint8_t note)
{
    if (chan >= PT_CHANNELS) return;
    if (outEnFn && !outEnFn()) { playtune_note(chan, 0); chn_dur[chan] = PT_INF; return; }
    playtune_note(chan, midi_hz[note & 0x7F]);
    chn_dur[chan] = PT_INF;
}

inline void note_off(uint8_t chan)
{
    if (chan >= PT_CHANNELS) return;
    playtune_note(chan, 0);
    chn_dur[chan] = 0;
}

/* 解析乐谱直到遇到 wait（把 wait 换算成采样数）或结束 */
void step_song()
{
    for (;;) {
        uint8_t cmd  = *song_ptr++;
        uint8_t op   = cmd & 0xF0;
        uint8_t chan = cmd & 0x0F;

        if (op == TUNE_OP_PLAYNOTE) {
            note_on(chan, *song_ptr++);
        } else if (op == TUNE_OP_STOPNOTE) {
            note_off(chan);
        } else if (cmd < 0x80) {                 /* wait：2 字节大端毫秒 */
            uint16_t ms = ((uint16_t)cmd << 8) | *song_ptr++;
            song_wait = (uint32_t)PT_RATE * ms / 1000u;
            return;
        } else if (op == TUNE_OP_RESTART) {
            if (chan == 0 || song_repeat < chan) song_ptr = song_data;
            song_repeat++;
        } else if (op == TUNE_OP_STOP) {
            for (uint8_t i = 0; i < PT_CHANNELS; i++) note_off(i);
            song_playing = false;
            return;
        } else {
            return;                              /* 未知命令：停在原地防跑飞 */
        }
    }
}

} // namespace

ArduboyPlaytune::ArduboyPlaytune(boolean (*outEn)())
{
    outEnFn = outEn;
    for (uint8_t i = 0; i < PT_CHANNELS; i++) chn_dur[i] = 0;
    song_data = song_ptr = nullptr;
    song_wait = 0;
    song_repeat = 0;
    song_playing = false;
    tone_mutes_score = false;
}

void ArduboyPlaytune::initChannel(byte pin) { (void)pin; }

void ArduboyPlaytune::playScore(const byte *score)
{
    song_data = song_ptr = score;
    song_repeat = 0;
    song_wait = 0;
    if (score) step_song();
    song_playing = (score != nullptr);
}

void ArduboyPlaytune::stopScore()
{
    for (uint8_t i = 0; i + 1 < PT_CHANNELS; i++) note_off(i);  /* 保留最后一路给 tone() */
    song_playing = false;
}

void ArduboyPlaytune::closeChannels()
{
    stopScore();
    for (uint8_t i = 0; i < PT_CHANNELS; i++) note_off(i);
}

boolean ArduboyPlaytune::playing() { return song_playing; }

void ArduboyPlaytune::tone(unsigned int frequency, unsigned long duration)
{
    uint8_t chan = PT_CHANNELS - 1;              /* tone 固定走最后一路 */
    playtune_note(chan, frequency);
    chn_dur[chan] = duration ? (uint32_t)((uint64_t)PT_RATE * duration / 1000u) : PT_INF;
}

void ArduboyPlaytune::toneMutesScore(boolean mute) { tone_mutes_score = mute; }

void ArduboyPlaytune::playNote(byte chan, byte note) { note_on(chan, note); }
void ArduboyPlaytune::stopNote(byte chan) { note_off(chan); }

void ArduboyPlaytune::step() { arduboy_playtune_advance(1); }

/* ---- 给 lib/audio_pb.cpp 用的采样级接口 ---- */

/* 距离下一个乐谱命令还有多少采样（0=无事件，1=下一采样就要换音） */
extern "C" int arduboy_playtune_waitsamples(void)
{
    if (!song_playing) return 0;
    return (int)(song_wait ? song_wait : 1u);
}

extern "C" void arduboy_playtune_advance(int n)
{
    if (n <= 0) return;
    uint32_t un = (uint32_t)n;

    /* tone() 的时长（以及任何有界音符）按采样倒计时 */
    for (uint8_t i = 0; i < PT_CHANNELS; i++) {
        if (chn_dur[i] && chn_dur[i] != PT_INF) {
            if (chn_dur[i] <= un) { chn_dur[i] = 0; playtune_note(i, 0); }
            else chn_dur[i] -= un;
        }
    }

    if (!song_playing) return;
    if (song_wait > un) { song_wait -= un; return; }
    song_wait = 0;
    step_song();
}

extern "C" void arduboy_playtune_poll(void) { /* 已改为采样驱动，保留空桩 */ }
