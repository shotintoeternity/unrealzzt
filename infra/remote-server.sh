#!/bin/sh
# Manage the ZZTMMO server on the workstation from the Mac.
#   infra/remote-server.sh update   rebuild nothing; push dist/zzt-server-windows and
#                                   the source, unpack both, (re)install the task
#   infra/remote-server.sh start|stop|status
#   infra/remote-server.sh probe    run tools/probe_server.py on the box against it
# Rebuild the bundle first with infra/build-server-bundle.sh when the zztmmo
# branch changes.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/settings.sh"
task='powershell -ExecutionPolicy Bypass -File C:\work\unrealzzt\infra\server-task.ps1'
case "${1:-status}" in
update)
	[ -d "$here/../dist/zzt-server-windows" ] || { echo "no bundle: run infra/build-server-bundle.sh" >&2; exit 2; }
	"$here/push.sh"
	src=$(aws s3 presign s3://$UNREALZZT_BUCKET/src/unrealzzt.zip --expires-in 3600)
	srv=$(aws s3 presign s3://$UNREALZZT_BUCKET/src/zzt-server-windows.zip --expires-in 3600)
	"$here/remote.sh" "
Invoke-WebRequest -UseBasicParsing -Uri '$src' -OutFile C:\setup\unrealzzt.zip
Expand-Archive -Force C:\setup\unrealzzt.zip C:\work\unrealzzt
Invoke-WebRequest -UseBasicParsing -Uri '$srv' -OutFile C:\setup\server.zip
Get-Process zzt-server -ErrorAction SilentlyContinue | Stop-Process -Force
Expand-Archive -Force C:\setup\server.zip C:\work\zzt-server
$task install
Start-Sleep -Seconds 3
$task status
exit \$LASTEXITCODE
"
	;;
start | stop | status)
	"$here/remote.sh" "$task $1; exit \$LASTEXITCODE"
	;;
probe)
	"$here/remote.sh" "& 'C:\Program Files\Python312\python.exe' C:\work\unrealzzt\tools\probe_server.py 'ws://127.0.0.1:8080/ws?world=TOWN'; exit \$LASTEXITCODE"
	;;
*)
	echo "usage: $0 update|start|stop|status|probe" >&2
	exit 2
	;;
esac
