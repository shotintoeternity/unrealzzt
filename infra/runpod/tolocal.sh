#!/bin/bash
# Copy the project and the engine's caches from the network volume to the
# container's local disk, and link the old paths to the local copies. The
# network copies stay beside them (*.net), because the local disk is wiped
# when the pod stops.
set -u
L=/local
# After a pod restart the local copies are gone: put the network ones back first.
for d in /home/user/work/unrealzzt /home/user/.config/Epic; do
	if [ -L $d ] && [ ! -e $d ]; then rm $d && mv $d.net $d; fi
done
sudo mkdir -p $L && sudo chown user:user $L || { echo "COPY FAILED"; exit 1; }
for p in $(pgrep -x UnrealEditor) $(pgrep -f zenserver); do kill $p; done; sleep 5
for p in $(pgrep -x UnrealEditor) $(pgrep -f zenserver); do kill -9 $p; done
echo "copy start $(date -u +%T)"
[ -L /home/user/work/unrealzzt ] || { rm -rf $L/unrealzzt; cp -a /home/user/work/unrealzzt $L/unrealzzt || { echo "COPY FAILED"; exit 1; }; }
[ -L /home/user/.config/Epic ] || { rm -rf $L/Epic; cp -a /home/user/.config/Epic $L/Epic || { echo "COPY FAILED"; exit 1; }; }
echo "copy done $(date -u +%T)"
[ -L /home/user/work/unrealzzt ] || { mv /home/user/work/unrealzzt /home/user/work/unrealzzt.net && ln -s $L/unrealzzt /home/user/work/unrealzzt; }
[ -L /home/user/.config/Epic ] || { mv /home/user/.config/Epic /home/user/.config/Epic.net && ln -s $L/Epic /home/user/.config/Epic; }
echo "LOCAL $(date -u +%T)"
