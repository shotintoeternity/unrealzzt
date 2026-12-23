<powershell>
# First-boot setup for the Windows GPU workstation (g5.2xlarge, Windows Server
# 2022). Runs once as EC2 user data. Progress is logged to C:\setup\setup.log.
# Unreal Engine itself is installed by hand through the Epic Games Launcher,
# which needs an Epic account sign-in.

$ErrorActionPreference = "Continue"
$ProgressPreference = "SilentlyContinue"
New-Item -ItemType Directory -Force -Path C:\setup | Out-Null
Start-Transcript -Path C:\setup\setup.log -Append

function Fetch($url, $out) {
    Write-Output "downloading $url"
    Invoke-WebRequest -Uri $url -OutFile $out -UseBasicParsing
}

# NVIDIA GRID driver for EC2 G5 (A10G), from the AWS driver bucket.
Fetch "https://ec2-windows-nvidia-drivers.s3.amazonaws.com/latest/621.40_grid_win10_win11_server2022_server2025_dch_64bit_international_aws_swl.exe" C:\setup\nvidia.exe
Start-Process C:\setup\nvidia.exe -ArgumentList "-s", "-noreboot" -Wait
Write-Output "nvidia driver installer exited"

# NICE DCV server, with an automatic console session owned by Administrator.
Fetch "https://d1uj6qtbmh3dt5.cloudfront.net/nice-dcv-server-x64-Release.msi" C:\setup\dcv.msi
Start-Process msiexec.exe -ArgumentList "/i", "C:\setup\dcv.msi", "ADDLOCAL=ALL", "AUTOMATIC_SESSION_OWNER=Administrator", "/quiet", "/norestart", "/l*v", "C:\setup\dcv.log" -Wait
Write-Output "dcv installer exited"

# Epic Games Launcher (sign in and install UE 5.5 from it).
Fetch "https://launcher-public-service-prod06.ol.epicgames.com/launcher/api/installer/download/EpicGamesLauncherInstaller.msi" C:\setup\epic.msi
Start-Process msiexec.exe -ArgumentList "/i", "C:\setup\epic.msi", "/quiet", "/norestart" -Wait
Write-Output "epic launcher installer exited"

# Visual Studio 2022 Community with the C++ game and desktop workloads that
# Unreal C++ projects build with.
Fetch "https://aka.ms/vs/17/release/vs_community.exe" C:\setup\vs_community.exe
Start-Process C:\setup\vs_community.exe -ArgumentList "--quiet", "--wait", "--norestart", "--nocache",
    "--add", "Microsoft.VisualStudio.Workload.NativeGame",
    "--add", "Microsoft.VisualStudio.Workload.NativeDesktop",
    "--add", "Microsoft.VisualStudio.Workload.ManagedDesktop",
    "--includeRecommended" -Wait
Write-Output "visual studio installer exited"

# Git (with Git LFS), Python for the protocol probe, and the AWS CLI for the
# handoff bucket that carries source and builds between the Mac and this box.
Fetch "https://github.com/git-for-windows/git/releases/download/v2.56.1.windows.2/Git-2.56.1.2-64-bit.exe" C:\setup\git.exe
Start-Process C:\setup\git.exe -ArgumentList "/VERYSILENT", "/NORESTART", "/SUPPRESSMSGBOXES" -Wait
Write-Output "git installer exited"

Fetch "https://www.python.org/ftp/python/3.12.8/python-3.12.8-amd64.exe" C:\setup\python.exe
Start-Process C:\setup\python.exe -ArgumentList "/quiet", "InstallAllUsers=1", "PrependPath=1" -Wait
& "C:\Program Files\Python312\python.exe" -m pip install --quiet websockets
Write-Output "python installed"

Start-Process msiexec.exe -ArgumentList "/i", "https://awscli.amazonaws.com/AWSCLIV2.msi", "/quiet", "/norestart" -Wait
Write-Output "aws cli installer exited"

# The source tree and the Windows server bundle, if the Mac has pushed them.
$aws = "C:\Program Files\Amazon\AWSCLIV2\aws.exe"
New-Item -ItemType Directory -Force -Path C:\work | Out-Null
& $aws s3 cp s3://unrealzzt-handoff-EXAMPLE/src/unrealzzt.zip C:\setup\unrealzzt.zip
if (Test-Path C:\setup\unrealzzt.zip) { Expand-Archive -Force C:\setup\unrealzzt.zip C:\work\unrealzzt }
& $aws s3 cp s3://unrealzzt-handoff-EXAMPLE/src/zzt-server-windows.zip C:\setup\server.zip
if (Test-Path C:\setup\server.zip) { Expand-Archive -Force C:\setup\server.zip C:\work\zzt-server }
Write-Output "handoff files fetched"

# The server as a scheduled task, so it is up after the reboot below and
# after every later boot.
if ((Test-Path C:\work\unrealzzt\infra\server-task.ps1) -and (Test-Path C:\work\zzt-server\run-server.cmd)) {
    powershell -ExecutionPolicy Bypass -File C:\work\unrealzzt\infra\server-task.ps1 install
}

Write-Output "setup complete, rebooting"
Stop-Transcript
Restart-Computer -Force
</powershell>
