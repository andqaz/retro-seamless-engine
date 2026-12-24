@echo off
rem Build x86 compatibility modules and the x64 WinUI launcher in separate MSVC environments.
setlocal
pushd "%~dp0" || exit /b 1
set "VSROOT="
for /f "usebackq tokens=*" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
if not defined VSROOT (
    echo MSVC x86 and x64 build tools are required.
    popd
    exit /b 1
)
set "RSE_FLAGS=-Portable"
if /i "%~1"=="dev" set "RSE_FLAGS="
call :modules
if errorlevel 1 goto failed
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 goto failed
powershell.exe -NoProfile -ExecutionPolicy Bypass -File compat\launcher\build.ps1 %RSE_FLAGS%
if errorlevel 1 goto failed
if defined RSE_FLAGS python -m compat.tools.ironwail
if errorlevel 1 goto failed
if defined RSE_FLAGS python -m compat.tools.portable
if errorlevel 1 goto failed
popd
exit /b 0

:modules
setlocal
call "%VSROOT%\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b 1
for %%F in (compat\build.ps1 compat\build7.ps1 compat\tests\probe.ps1) do (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%%F"
    if errorlevel 1 exit /b 1
)
exit /b 0

:failed
popd
exit /b 1
