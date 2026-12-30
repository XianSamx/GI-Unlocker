@echo off
setlocal
rem Run from the project root after vcvars64.bat. Packages.proj uses these pins.
set "WinUIVersion=1.8.251105000"
set "FoundationVersion=1.8.251104000"
set "InteractiveVersion=1.8.251104001"
set "WebViewVersion=1.0.3595.46"
if not defined NUGET_PACKAGES set "NUGET_PACKAGES=%USERPROFILE%\.nuget\packages"
set "UI=%NUGET_PACKAGES%\microsoft.windowsappsdk.winui\%WinUIVersion%"
set "FOUNDATION=%NUGET_PACKAGES%\microsoft.windowsappsdk.foundation\%FoundationVersion%"
set "IX=%NUGET_PACKAGES%\microsoft.windowsappsdk.interactiveexperiences\%InteractiveVersion%"
set "WEB=%NUGET_PACKAGES%\microsoft.web.webview2\%WebViewVersion%"
set "OUT=build\WinUI"
set "BOOT=Microsoft.WindowsAppRuntime.Bootstrap"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1

for %%P in ("%UI%" "%FOUNDATION%" "%IX%" "%WEB%") do if not exist "%%~P\.nupkg.metadata" goto restore
goto prepare

:restore
dotnet restore src\WinUI\Packages.proj --packages "%NUGET_PACKAGES%" -p:BaseIntermediateOutputPath="%CD%\%OUT%\restore/"
if errorlevel 1 exit /b 1

:prepare
cppwinrt.exe -reference sdk -output "%OUT%\Generated" ^
    -input "%UI%\metadata" -input "%FOUNDATION%\metadata" ^
    -input "%IX%\metadata\10.0.18362.0" -input "%WEB%\lib\Microsoft.Web.WebView2.Core.winmd"
if errorlevel 1 exit /b 1
copy /y "%FOUNDATION%\runtimes\win-x64\native\%BOOT%.dll" "build\%BOOT%.dll" >nul || exit /b 1
copy /y "%FOUNDATION%\lib\native\x64\%BOOT%.lib" "%OUT%\%BOOT%.lib" >nul || exit /b 1
rc /nologo /i src\WinUI /fo "%OUT%\Settings.res" src\WinUI\Settings.rc
if errorlevel 1 exit /b 1
if /i "%~1"=="--dry-run" exit /b 0

cl /nologo /std:c++20 /EHsc /utf-8 /bigobj /permissive- /Zc:__cplusplus /MT /O2 /W3 /DUNICODE /D_UNICODE ^
    /I"%OUT%\Generated" /I"%FOUNDATION%\include" /I"%UI%\include" ^
    /c src\WinUI\SettingsWindow.cpp /Fo"%OUT%\SettingsWindow.obj"
exit /b %errorlevel%
