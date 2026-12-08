@echo off
chcp 65001 >nul
title D82 Air for Cardputer - fordító
echo.
echo   .D82  AIR  for Cardputer  -  firmware fordító
echo   (c) 2026 Dudik László / .D82lab
echo.
cd /d "%~dp0"

where python >nul 2>nul
if errorlevel 1 (
  echo [!] Nincs Python a gépen. Telepítsd: https://www.python.org/downloads/
  echo     ^(a telepítőben pipáld be: "Add python.exe to PATH"^)
  pause
  exit /b 1
)

echo [1/3] PlatformIO telepítése / frissítése...
python -m pip install -U platformio "esptool<5" >nul
if errorlevel 1 ( echo [!] A PlatformIO telepítése nem sikerült. & pause & exit /b 1 )

echo [2/3] Fordítás (első alkalommal pár perc, mert letölti az ESP32 eszközöket)...
python -m platformio run -e cardputer
if errorlevel 1 ( echo [!] A fordítás hibával leállt - küldd el a fenti hibaüzenetet. & pause & exit /b 1 )

echo [3/3] Kész fájlok másolása a "kesz" mappába...
if not exist kesz mkdir kesz
copy /y ".pio\build\cardputer\firmware.bin" "kesz\D82Air-Cardputer-app.bin" >nul

echo.
echo   KÉSZ:  kesz\D82Air-Cardputer-app.bin
echo   Másold az SD-kártyára, majd M5Launcher: SD - D82Air-Cardputer-app.bin - Install
echo.
set /p SDD="Ha be van dugva az SD-kártya, írd be a betűjelét (pl. E), vagy csak Enter: "
if not "%SDD%"=="" (
  copy /y "kesz\D82Air-Cardputer-app.bin" "%SDD%:\D82Air-Cardputer-app.bin" >nul && echo   Felmásolva: %SDD%:\D82Air-Cardputer-app.bin
)
explorer kesz
pause
