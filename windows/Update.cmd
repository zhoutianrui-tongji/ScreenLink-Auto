@echo off
setlocal
pushd "%~dp0"
set "DST=%LOCALAPPDATA%\ScreenLinkAuto"
if not exist "%DST%\pair.key" goto missing
if not exist "%DST%\mac.txt" goto missing
if not exist "ScreenLinkAuto.exe" goto missing
echo ScreenLink 3.1.0 - direct only
echo Keep UU open. Pairing and video settings are preserved.
tasklist /FI "IMAGENAME eq ScreenLinkAuto.exe" | find /I "ScreenLinkAuto.exe" >nul
if not errorlevel 1 (
 echo Exit ScreenLink Auto from its tray menu, then press Enter.
 pause
)
if exist "%DST%\ScreenLinkAuto.exe" (
 copy /y "%DST%\ScreenLinkAuto.exe" "%DST%\ScreenLinkAuto.previous" >nul
 if errorlevel 1 goto fail
)
copy /y "ScreenLinkAuto.exe" "%DST%\ScreenLinkAuto.exe" >nul
if errorlevel 1 goto fail
start "" "%DST%\ScreenLinkAuto.exe"
echo ScreenLink Auto 3.1.0 installed. Your previous window selection is preserved.
pause
popd
exit /b
:fail
echo Update failed. Exit the old tool and retry from an extracted folder.
pause
exit /b 1
:missing
echo Extract both files before running Update.cmd. Existing installation required.
pause
exit /b 1
