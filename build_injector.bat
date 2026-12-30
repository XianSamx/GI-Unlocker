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
if not exist build\UnlockerIsland.dll (
    echo build\UnlockerIsland.dll not found, building DLL first...
    call "%~dp0build.bat"
    if errorlevel 1 exit /b 1
)
call "%~dp0build_winui.bat"
if errorlevel 1 exit /b 1
del /q build\UnlockerIslandInjector.exe.manifest 2>nul

rem ===========================================================================
rem Lite single-file exe:
rem   embeds UnlockerIsland.dll (ID 100) and
rem   Microsoft.WindowsAppRuntime.Bootstrap.dll (ID 101, loaded via delay-load).
rem   Requires Windows App Runtime 1.8 x64 + VC++ x64 runtime to be installed.
rem ===========================================================================
rc /nologo /i build /fo build\Injector.res src\Injector.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /EHsc /MT /O2 /W3 /utf-8 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
   /Fe:build\UnlockerIslandInjector.exe /Fo:build\ ^
   src\Injector.cpp build\Injector.res build\WinUI\SettingsWindow.obj build\WinUI\Settings.res ^
   build\WinUI\Microsoft.WindowsAppRuntime.Bootstrap.lib delayimp.lib windowsapp.lib ole32.lib ^
   /link /SUBSYSTEM:WINDOWS /OUT:build\UnlockerIslandInjector.exe ^
   /DELAYLOAD:Microsoft.WindowsAppRuntime.Bootstrap.dll ^
   /MANIFEST:EMBED /MANIFESTINPUT:src\WinUI\app.manifest /MANIFESTUAC:"level='requireAdministrator' uiAccess='false'" ^
   user32.lib gdi32.lib psapi.lib comctl32.lib comdlg32.lib advapi32.lib
if errorlevel 1 exit /b 1
echo Build succeeded: build\UnlockerIslandInjector.exe (lite, single exe)

rem ===========================================================================
rem Full single-file exe:
rem   embeds the two resources above plus vc_redist.x64.exe (ID 102) and
rem   WindowsAppRuntimeInstall-x64.exe (ID 103); they are run silently on first
rem   launch when the Windows App Runtime is missing.
rem ===========================================================================
if not exist runtime\vc_redist.x64.exe goto no_runtime
if not exist runtime\WindowsAppRuntimeInstall-x64.exe goto no_runtime
rc /nologo /i build /i runtime /fo build\InjectorFull.res src\InjectorFull.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /EHsc /MT /O2 /W3 /utf-8 /DUNICODE /D_UNICODE /DINJECTOR_WITH_RUNTIME /D_CRT_SECURE_NO_WARNINGS ^
   /Fe:build\UnlockerIslandInjector-Full.exe /Fo:build\ ^
   src\Injector.cpp build\InjectorFull.res build\WinUI\SettingsWindow.obj build\WinUI\Settings.res ^
   build\WinUI\Microsoft.WindowsAppRuntime.Bootstrap.lib delayimp.lib windowsapp.lib ole32.lib ^
   /link /SUBSYSTEM:WINDOWS /OUT:build\UnlockerIslandInjector-Full.exe ^
   /DELAYLOAD:Microsoft.WindowsAppRuntime.Bootstrap.dll ^
   /MANIFEST:EMBED /MANIFESTINPUT:src\WinUI\app.manifest /MANIFESTUAC:"level='requireAdministrator' uiAccess='false'" ^
   user32.lib gdi32.lib psapi.lib comctl32.lib comdlg32.lib advapi32.lib
if errorlevel 1 exit /b 1
echo Build succeeded: build\UnlockerIslandInjector-Full.exe (full, single exe)
goto done

:no_runtime
echo Skipped full build: runtime\vc_redist.x64.exe or runtime\WindowsAppRuntimeInstall-x64.exe not found.

:done
