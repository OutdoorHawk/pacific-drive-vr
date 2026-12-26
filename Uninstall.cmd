@echo off
title Pacific Drive VR - uninstall
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\Uninstall.ps1" %*
pause
