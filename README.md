# PicoBoy Arduboy Native

把 Arduboy 游戏**源码原生移植**到 RP2040（PicoBoy 掌机）上运行的工程：一个启动器 + 15 款游戏，
每款游戏编成一个独立的 `.uf2`，烧在 flash 的不同槽位里，启动器菜单直接跳转。

不是模拟器——每款游戏都是原版 C++ 源码 + Arduboy2 兼容层，跑在 133MHz 的 RP2040 上，
128x64 的单色帧缓冲放大到 240x120 显示，44.1kHz PWM 音频双通道混音。

## 硬件

| 项目 | 引脚 / 参数 |
|---|---|
| 屏幕 | ST7789 240x240 SPI：SCK=GPIO6、MOSI=GPIO7、CS=5、DC=9、RST=4、背光=12 |
| 视口 | 240x120，居中放在 240x240 面板上（`PB_FB_Y=60`），Arduboy 128x64 按 1.875 倍最近邻放大 |
| 按键 | 8 键（方向 + A/B + X/Y），低有效，`bsp/src/pb_input.cpp` |
| 音频 | GPIO11 PWM → 蜂鸣器（蜂鸣器正极接 3.3V，负极接 GPIO11），44.1kHz 采样、12bit PWM |
| Flash | 16MB（`PICO_FLASH_SIZE_BYTES=16777216`） |
| 主频 | 133MHz（`PB_CLK_KHZ`），跳槽前降到 125MHz 保证切换稳定 |

## 分区表

| 区域 | 地址 | 大小 | 说明 |
|---|---|---|---|
| 启动器 | `0x10000000` | 256KB | 保留 boot2，向量表在 +0x100 |
| 游戏槽 i | `0x10040000 + i*0x80000` | 512KB/槽 | 删掉 .boot2，向量表正好在槽基址 |
| 存档 | 槽基址 + `0x7F000` | 4KB | 每个游戏独立的 EEPROM 模拟区 |

15 个槽共 7.5MB，16MB flash 余量充足。

## 目录结构

```
bsp/               板级支持包（显示 / 音频 / 按键 / flash）
  src/pb_display.cpp   ST7789 PIO 驱动 + 帧缓冲 + 3x5 点阵字
  src/pb_audio.cpp     单 GPIO PWM DAC（DMA 环形 + 5ms 定时器泵）
native/
  launcher/main.c      启动器：大字号菜单 + 槽位扫描 + 跳转
  lib/                 Arduino 兼容层、Arduboy2Core 后端、音频引擎、游戏入口
  games/<Game>.cpp     每款游戏的 .ino 包装（setup/loop）
  games_src/<Game>/    游戏原始源码（来自 py32-arduboy-games 工程）
  cmake/slot.ld.in     槽位链接脚本模板
  tools/add_games.py   扫描 games_src 生成源文件清单
_n_build.bat         一键构建（内部 cmake + ninja）
```

## 构建

需要 pico-sdk 1.5.1、arm-none-eabi-gcc、ninja、cmake。
`_n_build.bat` 顶部三个路径按自己机器改：

```bat
set SDKROOT=D:\Program Files\Raspberry Pi\Pico SDK v1.5.1
```

然后工程根目录执行：

```bat
_n_build.bat
```

产物在 `native/build/`：`launcher.uf2` + 15 个 `g_<Game>.uf2`。

## 刷写

16 个镜像都要刷（槽位是独立的，只刷 launcher 不会影响已有游戏）：

1. 按住 BOOTSEL 插 USB，或运行态串口用 1200 波特打开一次（固件里开了 `stdio_init_all`）；
2. `picotool load launcher.uf2`，再依次 `picotool load g_*.uf2`；
3. `picotool reboot`。

也可以直接用 `picotool load -t uf2` 之外的方式：把 uf2 拖进 `RPI-RP2` 盘即可，但 16 个要逐个拖，
用 picotool 连刷更快。菜单里按 X 可随时软进 BOOTSEL，开机按住 A 也能进。

## 操作

- 菜单：UP/DOWN 选择，A 进入，X 进 BOOTSEL（USB 刷写模式）
- 游戏内：长按 X 约 0.7 秒退出回菜单（会自动存盘）
- 存档：游戏写 EEPROM 时先进内存缓冲，每 300 帧或退出时落 flash

## 音频实现（踩过的坑都在这里）

Arduboy 的两个喇叭脚（pin5 / pin13）是"定时器比较翻转"出声的，这里换成**软件相位累加器方波**：
5ms 定时器中断按真实经过时间生成样本，推进 `pb_audio` 的 DMA 环形缓冲；PWM 载波固定 44.1kHz，
DMA 用 ring 模式连续读，没有块边界也就没有周期咔哒声。

两个曾导致"游戏内声音很小 / 全部破音"的根因，供后来者避坑：

1. **幅度被窄类型截断**：`Chan::amp` 原本是 `uint8_t`，`AUD_AMP=30000` 被截成 `48`，
   经 `to_level()` 后 PWM 只摆动 ±2 个计数 —— 听感等于完全没声。改 `int32_t`。
2. **写指针每批重置**：`pb_audio_submit()` 原来每批都算 `wp = read + LOOKAHEAD`，
   而定时器泵一次 220 个样本是分 128+92 两批调进来的，第二批会覆盖第一批的位置，
   环里存的就是"后半段+前半段"的错位样本流 —— 音高还对，但每 5ms 插一段错位数据，听感就是全部破音。
   改成**写指针单调前进**（只在落后于 `read+LOOKAHEAD` 时拉齐），破音立刻消失。

另外：`PIN_SPEAKER_1/2` 必须显式定义（曾写成 0，整批丢音效）；`BeepPin1::tone(count)`
要显式传逻辑引脚，否则重载解析会把 count 当引脚号。

当前参数：`AUD_RATE=44100`、`AUD_AMP=26000`（单音 40%、双音 79% 调制，不削顶）、
`LOOKAHEAD=512`（约 11.6ms 缓冲延迟）。

## 游戏支持

| 槽 | 游戏 | 音频路径 |
|---|---|---|
| 0 | ArduBreakout | Arduboy2Beep |
| 1 | Astarok | ArduboyPlaytune |
| 2 | Bomberboy | ArduboyTones |
| 3 | CastleBoy | ArduboyTones |
| 4 | Factor 9.5 | ArduboyTones |
| 5 | Kong | ArduboyTones |
| 6 | MYBL | ArduboyTones |
| 7 | Nineteen43 | ArduboyTones |
| 8 | Hollow Seeker (OBN-Y01) | ArduboyPlaytune |
| 9 | Hopper (OBN-Y02) | ArduboyPlaytune |
| 10 | sansan | ArduboyTones |
| 11 | SHRUN | ArduboyTones |
| 12 | SRN | ArduboyTones |
| 13 | UAPsMD2 | ArduboyTones |
| 14 | VLQP | ArduboyTones |

## 致谢

- [Arduboy2](https://github.com/MLXXXp/Arduboy2) 库（Arduboy2Core 后端与 Beep 由本工程按 PicoBoy 重写）
- [ArduboyTones](https://github.com/MLXXXp/ArduboyTones) / [ArduboyPlaytune](https://github.com/MLXXXp/ArduboyPlaytune)
- [FixedPointsArduino](https://github.com/Pharap/FixedPointsArduino)（Astarok / Nineteen43 用）
- 各款游戏原作者；移植思路参考了 [ESPboy_Playtune](https://github.com/ESPboy-edu/ESPboy_Playtune)、
  [Arduboy2ESP](https://github.com/edgarborja/Arduboy2ESP)
