#!/bin/sh
# Push the source, unpack it over C:\work\unrealzzt on the workstation (so
# Intermediate and Binaries survive and builds stay incremental), build the
# editor target, then run the UnrealZZT automation tests headless.
# Usage: infra/remote-build.sh [--no-tests]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/settings.sh"
UNREALZZT_PUSH=source "$here/push.sh"
tests=1; [ "${1:-}" = --no-tests ] && tests=0
# Presigned links work on either cloud; only the AWS box has bucket credentials.
src=$(aws s3 presign s3://$UNREALZZT_BUCKET/src/unrealzzt.zip --expires-in 3600)
REMOTE_TIMEOUT=5400 "$here/remote.sh" "
\$ErrorActionPreference = 'Stop'
\$aws = 'C:\Program Files\Amazon\AWSCLIV2\aws.exe'
\$ue = 'C:\Users\Administrator\Epic Games\UE_5.9', 'C:\Program Files\Epic Games\UE_5.9' | Where-Object { Test-Path \$_ } | Select-Object -First 1
\$bucket = 's3://$UNREALZZT_BUCKET'
if (-not \$ue) { Write-Output 'UE 5.9 is not installed yet (Epic Games Launcher)'; exit 3 }
Invoke-WebRequest -UseBasicParsing -Uri '$src' -OutFile C:\setup\unrealzzt.zip
Expand-Archive -Force C:\setup\unrealzzt.zip C:\work\unrealzzt
\$project = 'C:\work\unrealzzt\UnrealZZT\UnrealZZT.uproject'
\$ErrorActionPreference = 'Continue'
& \"\$ue\Engine\Build\BatchFiles\Build.bat\" UnrealZZTEditor Win64 Development \"-Project=\$project\" -WaitMutex -NoHotReloadFromIDE *> C:\work\build.log
\$built = \$LASTEXITCODE
if (Test-Path \$aws) { & \$aws s3 cp --quiet C:\work\build.log \"\$bucket/out/build.log\" }
Select-String -Path C:\work\build.log -Pattern ': (fatal )?error|: warning' | Select-Object -First 60 | ForEach-Object { \$_.Line }
Get-Content C:\work\build.log -Tail 8
if (\$built -ne 0) { Write-Output \"build failed (\$built)\"; exit \$built }
if ($tests -eq 0) { exit 0 }
& \"\$ue\Engine\Binaries\Win64\UnrealEditor-Cmd.exe\" \$project -ExecCmds='Automation RunTests UnrealZZT;Quit' -unattended -nullrhi -nosplash -nopause -stdout -FullStdOutLogOutput *> C:\work\tests.log
if (Test-Path \$aws) { & \$aws s3 cp --quiet C:\work\tests.log \"\$bucket/out/tests.log\" }
\$results = Select-String -Path C:\work\tests.log -Pattern 'Test Completed\. Result=\{(\w+)\}.*Name=\{([^}]*)\}'
\$results | ForEach-Object { \$_.Line.Trim() }
Select-String -Path C:\work\tests.log -Pattern 'LogAutomationController: Error' | ForEach-Object { \$_.Line.Trim() }
if (-not \$results) { Write-Output 'no test results found; see out/tests.log'; exit 4 }
if (\$results | Where-Object { \$_.Matches[0].Groups[1].Value -ne 'Success' }) { exit 1 }
"
