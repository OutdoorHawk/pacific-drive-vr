@echo off
title Pacific Drive VR
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\Start-VR.ps1" %*
if errorlevel 1 pause
