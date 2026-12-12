@echo off
chcp 65001 >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\converter_mp3_para_wav.ps1" %*
echo.
pause
