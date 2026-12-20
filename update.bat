@echo off
title ChessCoach Guncelleyici - by wolimz
cd /d "%~dp0"
echo [ChessCoach] Guncelleme baslatiliyor...
timeout /t 1 /nobreak >nul
taskkill /f /im ChessCoach.exe >nul 2>&1
timeout /t 1 /nobreak >nul

echo [ChessCoach] Kaynak kodlar derleniyor...
g++ -std=c++17 -O2 -mwindows -static -Wall -Wextra -Wno-unused-parameter main.cpp -o ChessCoach_new.exe -lgdiplus -lgdi32 -luser32 -lcomctl32 -ldwmapi -lole32 -lshell32
if errorlevel 1 (
    echo [HATA] Derleme basarisiz! Mevcut ChessCoach.exe korundu.
    pause
    exit /b 1
)

move /y ChessCoach_new.exe ChessCoach.exe >nul
echo [ChessCoach] Guncelleme tamamlandi! Baslatiliyor...
start "" ChessCoach.exe
exit /b 0
