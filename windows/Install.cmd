@echo off
setlocal
pushd "%~dp0"
set "TS=%ProgramFiles%\Tailscale\tailscale.exe"
if not exist "%TS%" (
 echo Install and sign in to Tailscale first: https://tailscale.com/download/windows
 pause
 exit /b 1
)
if not exist "pair.key" goto missing
if not exist "ScreenLinkAuto.exe" goto missing
powershell.exe -NoLogo -NoProfile -Command "$ErrorActionPreference='Stop'; $d=(& $env:TS status --json | Out-String | ConvertFrom-Json); if($d.BackendState -ne 'Running'){throw 'Sign in to Tailscale on Windows first.'}; $peers=@($d.Peer.PSObject.Properties.Value | Where-Object {$_.OS -in 'macOS','darwin','mac' -and $_.Online}); if(!$peers.Count){throw 'No online Mac. Sign in to the SAME Tailscale account on both devices.'}; $i=0; foreach($p in $peers){$i++; Write-Host $i $p.HostName $p.TailscaleIPs[0]}; $choice=1; if($peers.Count -gt 1){$choice=[int](Read-Host 'Choose your work Mac number')}; if($choice -lt 1 -or $choice -gt $peers.Count){throw 'Invalid selection'}; $addr=($peers[$choice-1].TailscaleIPs | Where-Object {$_ -match '^100[.]'} | Select-Object -First 1); if(!$addr){throw 'No Tailscale IPv4 address'}; if((Get-Item 'pair.key').Length -ne 32){throw 'Invalid pairing file'}; $dir=Join-Path $env:LOCALAPPDATA 'ScreenLinkAuto'; $null=New-Item $dir -ItemType Directory -Force; $exe=Join-Path $dir 'ScreenLinkAuto.exe'; if(Get-Process ScreenLinkAuto -ErrorAction SilentlyContinue){throw 'Press Ctrl+Alt+9 to exit the previous version first.'}; Copy-Item -Path 'ScreenLinkAuto.exe','pair.key','Uninstall.cmd' -Destination $dir -Force; Set-Content -Path (Join-Path $dir 'mac.txt') -Value $addr -Encoding ASCII; $shortcut=Join-Path ([Environment]::GetFolderPath('Startup')) 'ScreenLinkAuto.lnk'; $link=(New-Object -ComObject WScript.Shell).CreateShortcut($shortcut); $link.TargetPath=$exe; $link.WorkingDirectory=$dir; $link.Save(); Start-Process -FilePath $exe; Write-Host 'Installed. Allow this Windows PC from the SL menu on the Mac:' $d.Self.HostName $d.TailscaleIPs[0] -ForegroundColor Green"
if errorlevel 1 echo Setup failed. Check the message above and retry.
pause
popd
exit /b
:missing
echo Extract the entire ZIP file before starting Install.cmd.
pause
