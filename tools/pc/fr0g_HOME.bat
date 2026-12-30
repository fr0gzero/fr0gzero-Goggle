@echo off
title fr0g HOME
color 0A
echo.
echo   Opening fr0g HOME, a few seconds...
start "" /min conhost.exe powershell.exe -NoProfile -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File "%~dp0goggles\home.ps1"
ping -n 4 127.0.0.1 >nul
