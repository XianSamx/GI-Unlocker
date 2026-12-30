@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
call build_winui.bat
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /EHsc /utf-8 /bigobj /permissive- /Zc:__cplusplus /MT /W3 /DUNICODE /D_UNICODE ^
    /Ibuild\WinUI\Generated tests\WinUiSmoke.cpp /Fobuild\WinUI\WinUiSmoke.obj ^
    build\WinUI\SettingsWindow.obj build\WinUI\Settings.res build\WinUI\Microsoft.WindowsAppRuntime.Bootstrap.lib ^
    /Febuild\WinUiSmoke.exe /link /MANIFEST:EMBED /MANIFESTINPUT:src\WinUI\app.manifest windowsapp.lib user32.lib ole32.lib
if errorlevel 1 exit /b 1
if /i "%~1"=="--build-only" exit /b 0
build\WinUiSmoke.exe
exit /b %errorlevel%
