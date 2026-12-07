@echo off
rem Keep ESP32 packages on the project drive because the C drive ran out of space.
set "PLATFORMIO_CORE_DIR=%~dp0.platformio"
pushd "%~dp0"
set "WOKWI_BUILD_EPOCH="
for /f %%T in ('powershell -NoProfile -Command "[DateTimeOffset]::UtcNow.ToUnixTimeSeconds()"') do set "WOKWI_BUILD_EPOCH=%%T"
if not defined WOKWI_BUILD_EPOCH (
  echo Could not read UTC build time.
  popd
  exit /b 1
)
> "include\build_epoch.h" echo #pragma once
>> "include\build_epoch.h" echo #define WOKWI_BUILD_EPOCH %WOKWI_BUILD_EPOCH%
"%USERPROFILE%\.platformio\penv\Scripts\pio.exe" run
set "BUILD_EXIT=%errorlevel%"
popd
exit /b %BUILD_EXIT%
