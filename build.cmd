@echo off
setlocal
cd /d "%~dp0"
if defined VSCMD_VER goto ready
set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%vswhere%" for /f "usebackq tokens=*" %%i in (`"%vswhere%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT set "VSROOT=%ProgramFiles(x86)%\Microsoft Visual Studio\2019\BuildTools"
if not exist "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" (
    echo Start an x64 Native Tools Command Prompt with C++ and the Windows SDK.
    exit /b 1
)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
:ready
if not exist build mkdir build
set "TEMP=%CD%\build"
set "TMP=%TEMP%"
pushd build
set "flags=/nologo /std:c++17 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX /W4 /EHsc /Os /O1 /MT /guard:cf /permissive-"
set "libs=user32.lib kernel32.lib ole32.lib shell32.lib gdi32.lib gdiplus.lib comdlg32.lib uuid.lib advapi32.lib"
rc /nologo /i ..\src /fo DeskGlade.res ..\src\DeskGlade.rc || exit /b 1
cl %flags% ..\src\main.cpp DeskGlade.res %libs% /Fe:DeskGlade.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /DYNAMICBASE /NXCOMPAT /guard:cf /OPT:REF /OPT:ICF || exit /b 1
if /i "%~1"=="test" (
    cl %flags% ..\tests\smoke.cpp DeskGlade.res %libs% /Fe:smoke.exe /link /SUBSYSTEM:CONSOLE /MANIFEST:NO /guard:cf || exit /b 1
    smoke.exe || exit /b 1
    cl %flags% ..\tests\desktops.cpp %libs% /Fe:desktops.exe /link /SUBSYSTEM:CONSOLE /guard:cf || exit /b 1
)
popd
endlocal
