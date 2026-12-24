@echo off
set SDKROOT=D:\Program Files\Raspberry Pi\Pico SDK v1.5.1
set PICO_SDK_PATH=%SDKROOT%\pico-sdk
set PATH=%SDKROOT%\gcc-arm-none-eabi\bin;%SDKROOT%\cmake\bin;%SDKROOT%\ninja;%SDKROOT%\picotool;%PATH%
cd /d %~dp0native
if not exist build mkdir build
cd build
if not exist CMakeCache.txt cmake -G Ninja -DPICO_BOARD=pico .. > cm.log 2>&1
echo CMAKE=%ERRORLEVEL%
ninja %1 > nj.log 2>&1
echo NINJA=%ERRORLEVEL%
findstr /n /c:"error" /c:"Error" /c:"undefined reference" nj.log
