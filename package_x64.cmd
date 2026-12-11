@echo off
rem SPDX-License-Identifier: GPL-3.0-or-later
setlocal
rem Use the default module paths for Windows PowerShell even when launched from PowerShell 7.
set "PSModulePath="
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0modern\package_x64.ps1"
set "package_status=%errorlevel%"
if /i not "%~1"=="--no-pause" pause
exit /b %package_status%
