@echo off
setlocal
cd /d "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\verify_step13.ps1" -Launch
if errorlevel 1 (
  echo Setup failed. See the error above and README.md.
  pause
  exit /b 1
)
