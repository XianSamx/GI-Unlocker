@echo off
setlocal
set "VS_ENV=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VS_ENV%" (
    echo vcvars64.bat not found at "%VS_ENV%"
    exit /b 1
)
call "%VS_ENV%" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
cl /nologo /std:c++20 /EHsc /LD /O2 /W3 /D_CRT_SECURE_NO_WARNINGS ^
   /Fe:build\UnlockerIsland.dll /Fo:build\ ^
   src\Main.cpp src\Resolver.cpp src\HookLib.cpp src\CoreHooks.cpp src\Features.cpp ^
   /link /DLL /OUT:build\UnlockerIsland.dll user32.lib psapi.lib
if errorlevel 1 exit /b 1
echo Build succeeded: build\UnlockerIsland.dll
