@echo off
REM Configure + build NierFramework (x64, Visual Studio 2022).
REM Usage: build_vs2022.bat [Release|RelWithDebInfo|Debug] [extra cmake -D args...]
setlocal
set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=RelWithDebInfo

cmake -S . -B build -G "Visual Studio 17 2022" -A x64 %2 %3 %4 %5 %6
if errorlevel 1 exit /b 1

cmake --build build --config %CONFIG% --parallel
if errorlevel 1 exit /b 1

echo.
echo Built: build\src\%CONFIG%\dinput8.dll
endlocal
