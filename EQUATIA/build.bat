@echo off
setlocal
cd /d "%~dp0"
where gcc >nul 2>nul
if errorlevel 1 (
    echo gcc was not found. Install MinGW-w64 or MSYS2 and add its bin folder to PATH.
    exit /b 1
)
gcc -std=gnu11 -O2 -Wall -Wextra -o equatia.exe ^
    src\main.c src\app.c src\plot.c src\presets.c src\console.c src\expr.c src\numeric.c ^
    src\gfx.c src\font_data.c src\typeset.c src\ui.c src\sidebar.c src\modal.c src\platform_win32.c ^
    -lgdi32 -luser32 -lm -mwindows
if errorlevel 1 (
    echo build failed
    exit /b 1
)
echo built equatia.exe
endlocal
