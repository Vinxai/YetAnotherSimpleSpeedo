@echo off
rem Builds compiled\plugins\yass.asi. Started by build.ps1, which makes build\art.bin first. Needs Visual Studio or its Build Tools, with C++.
set "vs="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
if not defined vs echo Visual Studio with C++ was not found. & exit /b 1
call "%vs%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1
cd /d "%~dp0..\.."
if not exist build\obj mkdir build\obj
if not exist compiled\plugins mkdir compiled\plugins
rc /nologo /fo build\obj\speedo.res source\plugin\speedo.rc || exit /b 1
cl /nologo /LD /MT /O2 /EHsc /std:c++17 /W4 /Fo:build\obj\ /Fe:compiled\plugins\yass.asi source\plugin\speedo.cpp build\obj\speedo.res user32.lib /link /IMPLIB:build\obj\yass.lib || exit /b 1
