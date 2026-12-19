@echo off
setlocal
tasklist /FI "IMAGENAME eq ScreenLinkAuto.exe" | find /I "ScreenLinkAuto.exe" >nul
if not errorlevel 1 (
 echo Please press Ctrl+Alt+9 to exit ScreenLink Auto first, then retry.
 pause
 exit /b 1
)
powershell.exe -NoLogo -NoProfile -Command "Remove-Item -LiteralPath (Join-Path ([Environment]::GetFolderPath('Startup')) 'ScreenLinkAuto.lnk') -ErrorAction SilentlyContinue"
for %%f in (ScreenLinkAuto.exe pair.key mac.txt) do if exist "%LOCALAPPDATA%\ScreenLinkAuto\%%f" del "%LOCALAPPDATA%\ScreenLinkAuto\%%f"
echo Removed ScreenLink Auto startup shortcut, executable and pairing key.
pause
