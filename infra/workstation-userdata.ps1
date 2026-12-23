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

Write-Output "setup complete, rebooting"
Stop-Transcript
Restart-Computer -Force
</powershell>
