# First-boot setup for the Azure Windows GPU workstation, run once by
# launch-workstation.sh as an asynchronous run command (as SYSTEM). The NVIDIA
# driver comes from the NvidiaGpuDriverWindows extension, not from here.
# Unreal Engine itself is installed by hand through the Epic Games Launcher,
# which needs an Epic account sign-in. Log: C:\setup\setup.log.
param([string]$SrcUrl = "", [string]$ServerUrl = "")

$ErrorActionPreference = "Continue"
$ProgressPreference = "SilentlyContinue"
New-Item -ItemType Directory -Force -Path C:\setup, C:\work | Out-Null
Start-Transcript -Path C:\setup\setup.log -Append

function Fetch($url, $out) {
    Write-Output "downloading $out"
    Invoke-WebRequest -Uri $url -OutFile $out -UseBasicParsing
}

# The source tree and the Windows server bundle, from presigned links to the
# handoff bucket, first so the server can come up before the long installs.
if ($SrcUrl) { Fetch $SrcUrl C:\setup\unrealzzt.zip; Expand-Archive -Force C:\setup\unrealzzt.zip C:\work\unrealzzt }
if ($ServerUrl) { Fetch $ServerUrl C:\setup\server.zip; Expand-Archive -Force C:\setup\server.zip C:\work\zzt-server }

# The ZZT server listens beyond localhost here so the browser client on the
# Mac can reach it; the network security group admits only the Mac's IP.
Set-Content -Path C:\work\server-addr.txt -Value "0.0.0.0:8080"
New-NetFirewallRule -DisplayName "ZZT server 8080" -Direction Inbound -Protocol TCP -LocalPort 8080 -Action Allow | Out-Null
New-NetFirewallRule -DisplayName "Pixel Streaming player 80" -Direction Inbound -Protocol TCP -LocalPort 80 -Action Allow | Out-Null
New-NetFirewallRule -DisplayName "Pixel Streaming media" -Direction Inbound -Protocol UDP -Action Allow | Out-Null
if (Test-Path C:\work\unrealzzt\infra\server-task.ps1) {
    powershell -ExecutionPolicy Bypass -File C:\work\unrealzzt\infra\server-task.ps1 install
}

# Git (with Git LFS) and Python for the protocol probe.
Fetch "https://github.com/git-for-windows/git/releases/download/v2.56.1.windows.2/Git-2.56.1.2-64-bit.exe" C:\setup\git.exe
Start-Process C:\setup\git.exe -ArgumentList "/VERYSILENT", "/NORESTART", "/SUPPRESSMSGBOXES" -Wait
Fetch "https://www.python.org/ftp/python/3.12.8/python-3.12.8-amd64.exe" C:\setup\python.exe
Start-Process C:\setup\python.exe -ArgumentList "/quiet", "InstallAllUsers=1", "PrependPath=1" -Wait
& "C:\Program Files\Python312\python.exe" -m pip install --quiet websockets
Write-Output "git and python installed"

# Epic's Pixel Streaming signalling server and web player for UE 5.5. Its own
# setup script fetches the Node.js it runs on the first time it starts.
& "C:\Program Files\Git\cmd\git.exe" clone --depth 1 --branch UE5.5 https://github.com/EpicGamesExt/PixelStreamingInfrastructure.git C:\work\PixelStreamingInfrastructure
Write-Output "pixel streaming infrastructure cloned"

# Epic Games Launcher (sign in and install UE 5.5 from it).
Fetch "https://launcher-public-service-prod06.ol.epicgames.com/launcher/api/installer/download/EpicGamesLauncherInstaller.msi" C:\setup\epic.msi
Start-Process msiexec.exe -ArgumentList "/i", "C:\setup\epic.msi", "/quiet", "/norestart" -Wait
Write-Output "epic launcher installer exited"

# Visual Studio 2022 Community with the C++ game and desktop workloads.
Fetch "https://aka.ms/vs/17/release/vs_community.exe" C:\setup\vs_community.exe
Start-Process C:\setup\vs_community.exe -ArgumentList "--quiet", "--wait", "--norestart", "--nocache",
    "--add", "Microsoft.VisualStudio.Workload.NativeGame",
    "--add", "Microsoft.VisualStudio.Workload.NativeDesktop",
    "--add", "Microsoft.VisualStudio.Workload.ManagedDesktop",
    "--includeRecommended" -Wait
Write-Output "visual studio installer exited"

Set-Content -Path C:\setup\done.txt -Value (Get-Date -Format o)
Write-Output "setup complete, rebooting in one minute"
Stop-Transcript
# A minute's grace so this run command can report before the reboot.
shutdown /r /t 60 /c "UnrealZZT first-boot setup complete"
