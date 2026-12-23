# Stream the game to a browser with Pixel Streaming: Epic's signalling server
# (C:\work\PixelStreamingInfrastructure, branch UE5.5) serves the web player
# on port 80, and the game, run from the editor build with -game, renders
# offscreen and streams to it.
#   powershell -ExecutionPolicy Bypass -File stream.ps1 start|stop|status
# Run it in the desktop session of the signed-in user (a desktop shortcut,
# or remote-stream.sh, which starts it there): rendering needs that session.
# Logs: C:\work\signalling.log and C:\work\stream-game.log.
param([string]$Action = "status")

$ue = "C:\Program Files\Epic Games\UE_5.5"
$project = "C:\work\unrealzzt\UnrealZZT\UnrealZZT.uproject"
$signalling = "C:\work\PixelStreamingInfrastructure\SignallingWebServer\platform_scripts\cmd\start_with_stun.bat"

# Windows PowerShell's Get-Process has no command line, so processes are
# picked by theirs through CIM.
function Find-Process($exe, $pattern) {
    Get-CimInstance Win32_Process -Filter "Name = '$exe'" | Where-Object { $_.CommandLine -match $pattern }
}

function Stop-Stream {
    Find-Process "UnrealEditor.exe" "PixelStreamingURL" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
    Find-Process "node.exe" "SignallingWebServer" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
}

switch ($Action) {
    "start" {
        if (-not (Test-Path $signalling)) { Write-Output "no signalling server at $signalling"; exit 2 }
        if (-not (Test-Path "$ue\Engine\Binaries\Win64\UnrealEditor.exe")) { Write-Output "UE 5.5 is not installed"; exit 3 }
        Stop-Stream
        # The first start installs Node.js and builds the web player, which
        # takes a few minutes; later starts are quick.
        Start-Process cmd.exe -ArgumentList "/c `"$signalling`" > C:\work\signalling.log 2>&1" -WindowStyle Minimized
        for ($i = 0; $i -lt 120; $i++) {
            if (Get-NetTCPConnection -LocalPort 8888 -State Listen -ErrorAction SilentlyContinue) { break }
            Start-Sleep -Seconds 5
        }
        if (-not (Get-NetTCPConnection -LocalPort 8888 -State Listen -ErrorAction SilentlyContinue)) {
            Write-Output "signalling server did not start; see C:\work\signalling.log"; exit 1
        }
        Start-Process "$ue\Engine\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$project`" -game -PixelStreamingURL=ws://127.0.0.1:8888 -RenderOffscreen -ResX=1600 -ResY=900 -ForceRes -log=stream-game.log"
        Write-Output "streaming: open http://<public ip> on the Mac"
    }
    "stop" { Stop-Stream; Write-Output "stopped" }
    "status" {
        $player = [bool](Get-NetTCPConnection -LocalPort 80 -State Listen -ErrorAction SilentlyContinue)
        $streamer = [bool](Get-NetTCPConnection -LocalPort 8888 -State Listen -ErrorAction SilentlyContinue)
        $game = [bool](Find-Process "UnrealEditor.exe" "PixelStreamingURL")
        Write-Output "web player on 80: $player; streamer port 8888: $streamer; game running: $game"
        if (Test-Path C:\work\signalling.log) { Write-Output "--- signalling"; Get-Content C:\work\signalling.log -Tail 8 }
    }
    default { Write-Output "unknown action $Action"; exit 2 }
}
