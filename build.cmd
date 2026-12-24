@echo off
setlocal
pushd "%~dp0"
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
)
if not defined VSCMD_VER call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist build mkdir build
set "FLAGS=/std:c++17 /nologo /utf-8 /EHsc /W4 /O2 /MT /permissive- /Zc:__cplusplus /DWINVER=0x0A00 /Fo.\build\ /I."
set "LIBS=user32.lib gdi32.lib gdiplus.lib ole32.lib oleaut32.lib uiautomationcore.lib advapi32.lib shell32.lib dwmapi.lib shcore.lib"
set "LINKS=/link /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /OPT:REF /OPT:ICF"
if /i "%~1"=="integration" (
    cl %FLAGS% tests\integration.cpp bridge.cpp paint.cpp /Fe:build\integration.exe %LIBS% %LINKS% /SUBSYSTEM:CONSOLE
    goto result
)
if /i "%~1"=="test" (
    cl %FLAGS% tests\unit.cpp paint.cpp /Fe:build\test.exe %LIBS% %LINKS% /SUBSYSTEM:CONSOLE
    if errorlevel 1 exit /b 1
    build\test.exe
    if errorlevel 1 exit /b 1
    cl %FLAGS% tests\chats.cpp paint.cpp sessions.cpp projects.cpp /Fe:build\chats.exe %LIBS% %LINKS% /SUBSYSTEM:CONSOLE
    if errorlevel 1 exit /b 1
    build\chats.exe
    goto result
)
cl %FLAGS% tests\icon.cpp paint.cpp /Fe:build\icon.exe %LIBS% %LINKS% /SUBSYSTEM:CONSOLE
if errorlevel 1 exit /b 1
build\icon.exe
if errorlevel 1 exit /b 1
rc /nologo /fo build\kedu.res kedu.rc
if errorlevel 1 exit /b 1
cl %FLAGS% main.cpp bridge.cpp paint.cpp sessions.cpp projects.cpp switcher.cpp build\kedu.res /Fe:build\Kedu.exe %LIBS% %LINKS% /SUBSYSTEM:WINDOWS /MANIFEST:EMBED /MANIFESTINPUT:Kedu.manifest
:result
set "res=%ERRORLEVEL%"
popd
exit /b %res%
