@echo off
rem Start the WinUI launcher relative to this project directory.
if not exist "%~dp0output\windows\RSE.exe" (
    echo RSE.exe is missing. Run build.cmd first.
    pause
    exit /b 1
)
start "" /D "%~dp0output\windows" "%~dp0output\windows\RSE.exe" %*
