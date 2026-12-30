@echo off
setlocal
set "shell=pwsh.exe"
where.exe pwsh.exe >nul 2>&1
if errorlevel 1 set "shell=C:\Program Files\WindowsApps\OpenAI.CodexPrimaryRuntime.v26-1123-915-0_26.1123.915.0_x64__3k8sg7r9htsxt\dependencies\native\powershell\pwsh.exe"
if /i "%~1"=="check" goto verify
"%shell%" -NoProfile -File "%~dp0transfer\goggles.ps1"
if errorlevel 1 pause
exit /b
:verify
"%shell%" -NoProfile -File "%~dp0transfer\goggles.ps1" -Do check
exit /b %errorlevel%
