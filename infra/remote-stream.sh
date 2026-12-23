#!/bin/sh
# Start or stop the Pixel Streaming session on the workstation from the Mac.
#   infra/remote-stream.sh start|stop|status
# The game has to render in the signed-in user's desktop session, not the
# service session remote commands run in, so start goes through a scheduled
# task that runs only in that session: sign in over RDP once after each boot
# (closing the RDP window afterwards leaves the session running).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/azure/env.sh"
script='C:\work\unrealzzt\infra\stream.ps1'
case "${1:-status}" in
start | stop)
	"$here/remote.sh" "
schtasks /create /f /tn ZztStream /sc once /st 00:00 /it /ru $AZ_ADMIN /tr \"powershell -ExecutionPolicy Bypass -WindowStyle Minimized -File $script $1\" | Out-Null
schtasks /run /tn ZztStream
Start-Sleep -Seconds 20
powershell -ExecutionPolicy Bypass -File $script status
"
	;;
status) "$here/remote.sh" "powershell -ExecutionPolicy Bypass -File $script status" ;;
*) echo "usage: $0 start|stop|status" >&2; exit 2 ;;
esac
