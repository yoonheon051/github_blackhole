@echo off
rem Black hole moving wallpaper launcher (quit: Ctrl+Alt+Q)
rem numpy in _lib is built for Python 3.13, so use 3.13.
cd /d "%~dp0"

set "PYW=%LOCALAPPDATA%\Programs\Python\Python313\pythonw.exe"
if exist "%PYW%" (
    start "" "%PYW%" "%~dp0blackhole.py" %*
    exit /b
)

where pyw >nul 2>nul
if not errorlevel 1 (
    start "" pyw -3.13 "%~dp0blackhole.py" %*
    exit /b
)

echo Python 3.13 was not found on this PC.
pause
