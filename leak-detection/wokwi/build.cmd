@echo off
rem Keep ESP32 packages on the project drive because the C drive ran out of space.
set "PLATFORMIO_CORE_DIR=%~dp0.platformio"
pushd "%~dp0"
"%USERPROFILE%\.platformio\penv\Scripts\pio.exe" run
set "BUILD_EXIT=%errorlevel%"
popd
exit /b %BUILD_EXIT%
