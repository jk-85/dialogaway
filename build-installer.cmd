@echo off
setlocal
cd /d "%~dp0"
if not exist "DialogAway.exe" (
  echo DialogAway.exe is missing.
  exit /b 1
)
set "NSIS=makensis.exe"
where makensis.exe >nul 2>nul
if errorlevel 1 (
  if exist "%ProgramFiles(x86)%\NSIS\makensis.exe" (
    set "NSIS=%ProgramFiles(x86)%\NSIS\makensis.exe"
  ) else if exist "%ProgramFiles%\NSIS\makensis.exe" (
    set "NSIS=%ProgramFiles%\NSIS\makensis.exe"
  ) else (
    echo Install NSIS 3.x from https://nsis.sourceforge.io/Download first.
    pause
    exit /b 1
  )
)
"%NSIS%" /V3 "DialogAway.nsi"
if errorlevel 1 (
  echo NSIS compilation failed.
  pause
  exit /b 1
)
echo Created DialogAway-1.3-Setup.exe
pause
