@echo off
chcp 65001 >nul
title Wolim Coach — Rust + Slint Builder (by Wolimz)
cd /d "%~dp0"

set "MINGW_BIN=C:\Users\Wolimz\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin"
if exist "%MINGW_BIN%\gcc.exe" set "PATH=%MINGW_BIN%;%PATH%"

where cargo >nul 2>nul
if errorlevel 1 (
    if exist "%USERPROFILE%\.cargo\bin\cargo.exe" (
        set "PATH=%USERPROFILE%\.cargo\bin;%PATH%"
    ) else (
        echo [Wolim Coach] Rust kurulu degil. GNU toolchain ile kuruluyor...
        curl.exe -fsSL https://win.rustup.rs/x86_64 -o "%TEMP%\rustup-init.exe"
        if errorlevel 1 (
            echo [HATA] rustup-init.exe indirilemedi. Internet baglantinizi kontrol edin.
            pause
            exit /b 1
        )
        "%TEMP%\rustup-init.exe" -y --default-host x86_64-pc-windows-gnu --default-toolchain stable-x86_64-pc-windows-gnu --profile minimal
        if errorlevel 1 (
            echo [HATA] Rust kurulumu basarisiz oldu.
            pause
            exit /b 1
        )
        set "PATH=%USERPROFILE%\.cargo\bin;%PATH%"
    )
)

rustup default stable-x86_64-pc-windows-gnu >nul 2>nul
echo [Wolim Coach] Release surumu derleniyor (ilk derleme 1-3 dk surebilir)...
cargo build --release --target x86_64-pc-windows-gnu
if errorlevel 1 (
    echo [HATA] Derleme basarisiz oldu.
    pause
    exit /b 1
)

if exist "target\x86_64-pc-windows-gnu\release\wolim-coach.exe" (
    copy /Y "target\x86_64-pc-windows-gnu\release\wolim-coach.exe" "..\WolimCoach.exe" >nul
) else (
    copy /Y "target\release\wolim-coach.exe" "..\WolimCoach.exe" >nul
)
echo [OK] ..\WolimCoach.exe hazir!
start "" "..\WolimCoach.exe"
