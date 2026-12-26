#!/bin/bash
# The reverse of tolocal.sh, run before stopping the pod: copy the local
# project, the engine's caches and the last package back to the network
# volume, and put the network copies back at their usual paths. The local
# disk is wiped when the pod stops, and the links tolocal.sh leaves would
# then point at nothing (and tolocal.sh would skip its copy next boot).
set -u
L=/local
W=/home/user/work
C=/home/user/.config
command -v rsync >/dev/null || sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq rsync >/dev/null 2>&1
for p in $(pgrep -x UnrealEditor) $(pgrep -f zenserver); do kill $p; done; sleep 5
echo "sync start $(date -u +%T)"
if [ -L $W/unrealzzt ]; then
	rsync -a --delete $L/unrealzzt/ $W/unrealzzt.net/ || { echo "SYNC FAILED: project"; exit 1; }
	rm $W/unrealzzt && mv $W/unrealzzt.net $W/unrealzzt
fi
if [ -L $C/Epic ]; then
	rsync -a --delete $L/Epic/ $C/Epic.net/ || { echo "SYNC FAILED: Epic"; exit 1; }
	rm $C/Epic && mv $C/Epic.net $C/Epic
fi
if [ -d $L/package ]; then
	rsync -a --delete $L/package/ $W/package/ || { echo "SYNC FAILED: package"; exit 1; }
fi
echo "NETWORK $(date -u +%T): safe to stop"
