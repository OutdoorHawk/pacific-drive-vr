@echo off
title Pacific Drive VR - install
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\Install.ps1" %*
pause
