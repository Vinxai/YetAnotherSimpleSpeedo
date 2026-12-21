@echo off
rem Builds compiled\plugins\yass.asi (needs Visual Studio 2022 Build Tools with C++). Normally started by build.ps1.
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1
cd /d "%~dp0..\.."
if not exist build\obj mkdir build\obj
if not exist compiled\plugins mkdir compiled\plugins
cl /nologo /LD /MT /O2 /EHsc /std:c++17 /W4 /Fo:build\obj\ /Fe:compiled\plugins\yass.asi source\plugin\speedo.cpp user32.lib /link /IMPLIB:build\obj\yass.lib || exit /b 1
