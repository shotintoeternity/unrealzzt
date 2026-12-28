# The ZZTMMO server on the workstation, run as a scheduled task so it starts
# at every boot and survives the command that started it.
#   powershell -ExecutionPolicy Bypass -File server-task.ps1 install|start|stop|status
# The bundle lives in C:\work\zzt-server (built by build-server-bundle.sh,
# carried by push.sh); output goes to C:\work\zzt-server.log.
param([string]$Action = "status")

$name = "ZztServer"
$dir = "C:\work\zzt-server"
$log = "C:\work\zzt-server.log"
# Where it listens: localhost unless C:\work\server-addr.txt says otherwise
# (the Azure box sets 0.0.0.0:8080, behind a security group open to one IP).
$addr = "127.0.0.1:8080"
if (Test-Path C:\work\server-addr.txt) { $addr = (Get-Content C:\work\server-addr.txt -TotalCount 1).Trim() }

function Stop-Server {
    Stop-ScheduledTask -TaskName $name -ErrorAction SilentlyContinue
    # The task runs cmd.exe, which can leave the server itself behind.
    Get-Process zzt-server -ErrorAction SilentlyContinue | Stop-Process -Force
}

switch ($Action) {
    "install" {
        if (-not (Test-Path "$dir\run-server.cmd")) { Write-Output "no server bundle in $dir"; exit 2 }
        Stop-Server
        Unregister-ScheduledTask -TaskName $name -Confirm:$false -ErrorAction SilentlyContinue
        # The flags of run-server.cmd, with the address above.
        $command = "zzt-server.exe -addr $addr -world TOWN -worlds . -help help -web web -saves `"`" -autosave 0 > $log 2>&1"
        # Not $action: names ignore case, so that would be the parameter above.
        $run = New-ScheduledTaskAction -Execute "cmd.exe" -Argument "/c $command" -WorkingDirectory $dir
        $trigger = New-ScheduledTaskTrigger -AtStartup
        $principal = New-ScheduledTaskPrincipal -UserId "SYSTEM" -LogonType ServiceAccount -RunLevel Highest
        $settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 5 -RestartInterval (New-TimeSpan -Minutes 1) -AllowStartIfOnBatteries
        Register-ScheduledTask -TaskName $name -Action $run -Trigger $trigger -Principal $principal -Settings $settings | Out-Null
        Start-ScheduledTask -TaskName $name
        Write-Output "installed and started $name on $addr"
    }
    "start" { Start-ScheduledTask -TaskName $name; Write-Output "started $name" }
    "stop" { Stop-Server; Write-Output "stopped $name" }
    "status" {
        $task = Get-ScheduledTask -TaskName $name -ErrorAction SilentlyContinue
        if (-not $task) { Write-Output "$name is not installed"; exit 3 }
        $listening = Get-NetTCPConnection -LocalPort 8080 -State Listen -ErrorAction SilentlyContinue
        Write-Output ("task: {0}; listening on 8080: {1}" -f $task.State, [bool]$listening)
        if (Test-Path "$dir\run-server.cmd") { Select-String -Path "$dir\run-server.cmd" -Pattern "^rem " | ForEach-Object { $_.Line } }
        if (Test-Path $log) { Write-Output "--- last lines of $log"; Get-Content $log -Tail 15 }
        if (-not $listening) { exit 1 }
    }
    default { Write-Output "unknown action $Action"; exit 2 }
}
