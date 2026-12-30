@echo off
title fr0gOS 10.3 - Goggle 2
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0goggles\goggles.ps1"
if errorlevel 1 pause
