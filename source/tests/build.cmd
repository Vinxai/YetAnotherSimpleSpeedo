@echo off
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1
cd /d "%~dp0..\.."
if not exist build\tests\data\title mkdir build\tests\data\title
for %%t in (menutest hdrtest loadtest evtest hidetest cardtest ridetest) do cl /nologo /MT /O2 /EHsc /std:c++17 /I source\plugin /Fo:build\tests\ /Fe:build\tests\%%t.exe source\tests\%%t.cpp user32.lib gdi32.lib || exit /b 1
