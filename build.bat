@echo off
chcp 65001 >nul
cd /d "%~dp0"

echo [1/2] 编译中...
gcc -std=c11 -O2 -Wall -Wextra main.c game.c level.c platform_win32.c -o game.exe -lgdi32 -lwinmm
if errorlevel 1 (
    echo.
    echo 编译失败，请检查是否已安装 gcc（命令行输入 gcc --version 试试）
    pause
    exit /b 1
)

echo [2/2] 编译成功：game.exe
echo.
echo   直接运行：game.exe
echo   自检模式：game.exe --selftest
echo.
pause
