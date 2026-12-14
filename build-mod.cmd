@echo off
REM Build SteadyRein.asi (x64, static CRT, no extra dependencies)
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 ( echo vcvars64 failed & exit /b 1 )
pushd "%~dp0"
if not exist out mkdir out
cl /nologo /LD /O2 /EHsc /MT /std:c++17 /DNDEBUG /W3 "src\steadyrein.cpp" /Fe:"out\RDR.SteadyRein.asi" /link /SUBSYSTEM:WINDOWS user32.lib
if errorlevel 1 ( popd & echo BUILD FAILED & exit /b 1 )
popd
echo.
echo built: out\RDR.SteadyRein.asi
