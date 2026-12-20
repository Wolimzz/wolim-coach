@echo off
title Wolim Coach Guncelleyici - by Wolimz
cd /d "%~dp0"
setlocal EnableDelayedExpansion

set "REPO=Wolimzz/wolim-coach"
set "APP_DIR=%~dp0"
if "%APP_DIR:~-1%"=="\" set "APP_DIR=%APP_DIR:~0,-1%"

echo ==================================================
echo   Wolim Coach Guncelleyici (GitHub Releases)
echo   Depo: https://github.com/%REPO%
echo ==================================================
echo.
echo [1/3] En son surum kontrol ediliyor...

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$ErrorActionPreference = 'Stop';" ^
  "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12;" ^
  "$headers = @{ 'User-Agent' = 'WolimCoach-Updater' };" ^
  "$repo = '%REPO%';" ^
  "$appDir = '%APP_DIR%';" ^
  "try {" ^
  "  $rel = Invoke-RestMethod -Uri \"https://api.github.com/repos/$repo/releases/latest\" -Headers $headers -TimeoutSec 20;" ^
  "} catch {" ^
  "  Write-Host '[HATA] GitHub release bilgisi alinamadi. Internet baglantinizi veya yayinlanmis release olup olmadigini kontrol edin.' -ForegroundColor Red;" ^
  "  exit 2;" ^
  "}" ^
  "$tag = $rel.tag_name;" ^
  "$title = $rel.name;" ^
  "Write-Host \"[BILGI] Bulunan son surum: $tag ($title)\" -ForegroundColor Cyan;" ^
  "$exeAsset = $rel.assets | Where-Object { $_.name -ieq 'ChessCoach.exe' } | Select-Object -First 1;" ^
  "$setupAsset = $rel.assets | Where-Object { $_.name -ieq 'setup.exe' } | Select-Object -First 1;" ^
  "if ($exeAsset) {" ^
  "  Write-Host '[2/3] ChessCoach.exe indiriliyor (hizli guncelleme)...' -ForegroundColor Yellow;" ^
  "  $tmpExe = Join-Path $env:TEMP 'ChessCoach_update_new.exe';" ^
  "  Invoke-WebRequest -Uri $exeAsset.browser_download_url -OutFile $tmpExe -Headers $headers -UseBasicParsing;" ^
  "  if (-not (Test-Path $tmpExe) -or (Get-Item $tmpExe).Length -lt 100000) {" ^
  "    Write-Host '[HATA] Indirilen dosya gecersiz veya eksik!' -ForegroundColor Red;" ^
  "    exit 3;" ^
  "  }" ^
  "  Write-Host '[3/3] Mevcut uygulama kapatilip guncelleniyor...' -ForegroundColor Yellow;" ^
  "  Get-Process -Name 'ChessCoach' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue;" ^
  "  Start-Sleep -Seconds 1;" ^
  "  $target = Join-Path $appDir 'ChessCoach.exe';" ^
  "  $backup = Join-Path $appDir 'ChessCoach.exe.bak';" ^
  "  if (Test-Path $target) { Copy-Item -Path $target -Destination $backup -Force; }" ^
  "  Move-Item -Path $tmpExe -Destination $target -Force;" ^
  "  if (Test-Path $backup) { Remove-Item -Path $backup -Force -ErrorAction SilentlyContinue; }" ^
  "  Write-Host \"[TAMAM] Wolim Coach $tag surumune guncellendi! Baslatiliyor...\" -ForegroundColor Green;" ^
  "  Start-Process -FilePath $target -WorkingDirectory $appDir;" ^
  "  exit 0;" ^
  "} elseif ($setupAsset) {" ^
  "  Write-Host '[2/3] setup.exe indiriliyor (tam paket guncelleme)...' -ForegroundColor Yellow;" ^
  "  $tmpSetup = Join-Path $env:TEMP 'WolimCoach_setup_update.exe';" ^
  "  Invoke-WebRequest -Uri $setupAsset.browser_download_url -OutFile $tmpSetup -Headers $headers -UseBasicParsing;" ^
  "  if (-not (Test-Path $tmpSetup) -or (Get-Item $tmpSetup).Length -lt 1000000) {" ^
  "    Write-Host '[HATA] Indirilen setup.exe gecersiz veya eksik!' -ForegroundColor Red;" ^
  "    exit 3;" ^
  "  }" ^
  "  Write-Host '[3/3] Kurulum sihirbazi baslatiliyor...' -ForegroundColor Yellow;" ^
  "  Get-Process -Name 'ChessCoach' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue;" ^
  "  Start-Sleep -Seconds 1;" ^
  "  Start-Process -FilePath $tmpSetup;" ^
  "  Write-Host \"[TAMAM] Kurulum sihirbazi acildi ($tag). Kurulumu tamamlayin.\" -ForegroundColor Green;" ^
  "  exit 0;" ^
  "} else {" ^
  "  Write-Host '[HATA] Son release icinde ChessCoach.exe veya setup.exe bulunamadi.' -ForegroundColor Red;" ^
  "  exit 4;" ^
  "}"

if errorlevel 1 (
    echo.
    echo [HATA] Guncelleme tamamlanamadi. Mevcut ChessCoach.exe korundu.
    pause
    exit /b 1
)

echo.
timeout /t 2 /nobreak >nul
exit /b 0