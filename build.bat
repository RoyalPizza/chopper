@echo off
setlocal

rem Builds bin\chopper.exe. "build.bat" for debug, "build.bat release" for optimized.

cd /d "%~dp0"

where cl >nul 2>nul
if not errorlevel 1 goto have_cl

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto no_msvc
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_PATH=%%i"
if not defined VS_PATH goto no_msvc
rem vcvars64.bat calls vswhere itself and expects it on PATH.
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul
if errorlevel 1 goto no_msvc

:have_cl
if not exist bin mkdir bin
if not exist obj mkdir obj
del /q obj\*.obj obj\*.res 2>nul

rem /external: Windows SDK headers are not ours, so their warnings can't fail the build.
rem /we4062, for our own code: a switch on an enum must handle every member.
rem _CRT_SECURE_NO_WARNINGS: portable code uses fopen, not MSVC's _s versions.
set DEFINES=/DWIN32_LEAN_AND_MEAN /DNOMINMAX /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS
set COMMON=/nologo /std:c++20 /utf-8 /MP4 /EHsc /external:anglebrackets /external:W0 /Isrc /external:Ithird-party\mado\src %DEFINES% /Fo:obj\ /Fd:obj\
set MODE=/Zi /Od /MTd /FS
set LINK_FLAGS=/nologo /WX /DEBUG
if "%1"=="release" set MODE=/O2 /DNDEBUG /MT
if "%1"=="release" set LINK_FLAGS=/nologo /WX

rem Mado is compiled into the app. Its warnings are its own.
set MADO_DIR=third-party\mado\src
if not exist %MADO_DIR%\mado.hpp goto no_mado
set MADO=%MADO_DIR%\mado.cpp %MADO_DIR%\mado_damage.cpp %MADO_DIR%\mado_theme.cpp %MADO_DIR%\mado_widgets.cpp %MADO_DIR%\mado_render_d2d.cpp
set LIBS=user32.lib gdi32.lib ole32.lib d2d1.lib dwrite.lib windowscodecs.lib dwmapi.lib advapi32.lib iphlpapi.lib setupapi.lib

rc /nologo /fo obj\app.res src\app.rc
if errorlevel 1 exit /b 1
cl /c %COMMON% %MODE% /W0 %MADO%
if errorlevel 1 exit /b 1
cl /c %COMMON% %MODE% /W4 /WX /we4062 src\*.cpp
if errorlevel 1 exit /b 1
link %LINK_FLAGS% /SUBSYSTEM:WINDOWS /MANIFEST:NO /OUT:bin\chopper.exe obj\*.obj obj\app.res %LIBS%
if errorlevel 1 exit /b 1
echo Built bin\chopper.exe
exit /b 0

:no_mado
echo error: third-party\mado is empty. Run: git submodule update --init
exit /b 1

:no_msvc
echo error: MSVC not found. Install Visual Studio with the C++ workload.
exit /b 1
