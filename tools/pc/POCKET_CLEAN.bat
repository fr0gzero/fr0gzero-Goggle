@echo off
title Pocket clean up
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0goggles\clean_pocket.ps1"
pause
