cmake_minimum_required(VERSION 3.13)

include(../bsp/pico_sdk_import.cmake)

project(arduboy_native C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)   # Arduboy 生态里的 Rect r(x,y,w,h) 是 C++20 聚合圆括号初始化

pico_sdk_init()

set(BSP_DIR    ${CMAKE_CURRENT_LIST_DIR}/../bsp)
set(NAT_DIR    ${CMAKE_CURRENT_LIST_DIR})
set(GAMES_SRC  ${NAT_DIR}/games_src)

# 240x120 视口（Arduboy 128x64 放大 1.875 倍垂直播放在 240x240 面板正中）
add_compile_definitions(
    PB_FB_W=240
    PB_FB_H=120
    PB_FB_X=0
    PB_FB_Y=60
    PB_SCREEN_MODE=0
    PB_LCD_ROTATE=0
    PB_LCD_INVERT=1
    PICO_FLASH_SIZE_BYTES=16777216
    PICOBOY=1
    F_CPU=16000000
)

# ---------------- PicoBoy BSP ----------------
add_library(picoboy_bsp STATIC
    ${BSP_DIR}/src/pb_display.cpp
    ${BSP_DIR}/src/pb_audio.cpp
    ${BSP_DIR}/src/pb_input.cpp
    ${BSP_DIR}/src/pb_flash_rom.cpp
)
target_include_directories(picoboy_bsp PUBLIC ${BSP_DIR}/include)
target_compile_options(picoboy_bsp PRIVATE -O2)
target_link_libraries(picoboy_bsp PUBLIC
    pico_stdlib pico_multicore hardware_pio hardware_pwm hardware_dma
    hardware_clocks hardware_flash hardware_sync
)
pico_generate_pio_header(picoboy_bsp ${BSP_DIR}/src/st7789_lcd.pio)

# ---------------- Arduino 兼容层 + 板级公共层 ----------------
add_library(pbnative STATIC
    ${NAT_DIR}/shim/src/Arduino.cpp
    ${NAT_DIR}/shim/src/Print.cpp
    ${NAT_DIR}/shim/src/WString.cpp
    ${NAT_DIR}/shim/src/EEPROM.cpp
    ${NAT_DIR}/lib/pb_common.c
    ${NAT_DIR}/lib/audio_pb.cpp
)
target_include_directories(pbnative PUBLIC
    ${NAT_DIR}/shim/include
    ${NAT_DIR}/lib
    ${NAT_DIR}/lib/arduboy
)
target_compile_options(pbnative PRIVATE -O2)
target_link_libraries(pbnative PUBLIC
    picoboy_bsp pico_stdlib pico_bootrom pico_rand hardware_clocks
    hardware_flash hardware_sync hardware_vreg
)

# ---------------- Arduboy2 库（不含 Core / Beep 实现，那两个由 lib/ 提供） ----------------
add_library(arduboy2 STATIC
    ${NAT_DIR}/lib/arduboy/Arduboy2.cpp
    ${NAT_DIR}/lib/arduboy/Arduboy2Audio.cpp
    ${NAT_DIR}/lib/arduboy/Arduboy2Core.cpp
    ${NAT_DIR}/lib/arduboy/ArduboyTones.cpp
    ${NAT_DIR}/lib/arduboy/ArduboyPlaytune.cpp
    ${NAT_DIR}/lib/arduboy/Sprites.cpp
    ${NAT_DIR}/lib/arduboy/SpritesB.cpp
    ${NAT_DIR}/lib/arduboy/glcdfont.c
    ${NAT_DIR}/lib/arduboy/ab_logo.c
)
target_include_directories(arduboy2 PUBLIC
    ${NAT_DIR}/lib/arduboy
    ${NAT_DIR}/lib/fixedpoints   # FixedPointsArduino（Astarok / Nineteen43 用）
)
target_compile_options(arduboy2 PRIVATE -O2)
target_link_libraries(arduboy2 PUBLIC pbnative)

# ---------------- 启动器（0x10000000） ----------------
add_executable(launcher ${NAT_DIR}/launcher/main.c)
target_link_libraries(launcher PRIVATE pbnative hardware_watchdog)
pico_enable_stdio_usb(launcher 1)
pico_enable_stdio_uart(launcher 0)
pico_add_extra_outputs(launcher)

# ---------------- 启动链路诊断固件（刷到 0x10000000，会覆盖 launcher） ----------------
add_executable(probe ${NAT_DIR}/launcher/probe.c)
target_link_libraries(probe PRIVATE pbnative)
pico_enable_stdio_usb(probe 1)
pico_enable_stdio_uart(probe 0)
pico_add_extra_outputs(probe)

# ---------------- 单个游戏 -> 槽位固件 ----------------
# add_game(<名字> <槽位号>)   源文件与头文件由 games_src/<名字> 自动收集
function(add_game NAME SLOT)
    math(EXPR _slot_base "0x10040000 + ${SLOT} * 0x80000")
    set(SLOT_BASE ${_slot_base})
    set(_ld "${CMAKE_CURRENT_BINARY_DIR}/slot_${NAME}.ld")
    configure_file(${NAT_DIR}/cmake/slot.ld.in ${_ld} @ONLY)

    # 源文件清单由 tools/add_games.py 生成（被 #include 的 .cpp 已剔除，避免重复定义）
    include(${NAT_DIR}/games/${NAME}_sources.cmake)
    add_executable(g_${NAME}
        ${NAT_DIR}/games/${NAME}.cpp
        ${NAT_DIR}/lib/game_main.cpp
        ${GAME_SRCS}
    )
    target_compile_definitions(g_${NAME} PRIVATE GAME_SLOT=${SLOT})
    target_include_directories(g_${NAME} PRIVATE
        ${GAMES_SRC}/${NAME}
        ${NAT_DIR}/lib/arduboy
    )
    # 游戏自己的子目录（src/entities、src/states 之类）全部加进头文件搜索路径
    file(GLOB_RECURSE _gdirs LIST_DIRECTORIES true ${GAMES_SRC}/${NAME}/*)
    foreach(d ${_gdirs})
        if(IS_DIRECTORY "${d}")
            target_include_directories(g_${NAME} PRIVATE "${d}")
        endif()
    endforeach()
    target_link_libraries(g_${NAME} PRIVATE arduboy2 pbnative)
    pico_set_linker_script(g_${NAME} ${_ld})
    pico_enable_stdio_usb(g_${NAME} 1)
    pico_enable_stdio_uart(g_${NAME} 0)
    pico_add_extra_outputs(g_${NAME})
    message(STATUS "game ${NAME} -> slot ${SLOT} @ ${SLOT_BASE}")
endfunction()

add_game(ArduBreakout           0)
add_game(Astarok                1)
add_game(Bomberboy              2)
add_game(CastleBoy              3)
add_game(Factor_9_5_02          4)
add_game(Kong                   5)
add_game(MYBL_AB                6)
add_game(Nineteen43             7)
add_game(OBN-Y01_Hollow_Seeker  8)
add_game(OBN-Y02_Hopper         9)
add_game(sansan                10)
add_game(SHRUN_AB              11)
add_game(SRN_AB                12)
add_game(UAPsMD2_13            13)
add_game(VLQP_AB               14)
