#!/bin/bash
# Bring the RunPod desktop pod back after a start or a reset: the container
# disk is wiped each time, while /home/user (the persistent volume) keeps the
# engine zip, the project, the server bundle and the relay.
#   bash ~/work/unrealzzt/infra/runpod/boot.sh   (log: ~/work/boot.log)
#
# 1. The desktop on Xvfb (the host refuses Xorg modesetting; see README).
# 2. The ZZT server on 127.0.0.1:8083 behind the Origin-stripping relay on
#    0.0.0.0:8081.
# 3. The engine unpacked onto the container's local disk at /opt/UE_5.5, with
#    ~/UE_5.5 pointing at it: on the network volume every one of its 233,000
#    small files is a slow read, and a launch reads thousands of them.
set -u
log() { echo "== $(date -u +%T) $*"; }

log "desktop"
{ command -v Xvfb && command -v unzip && command -v ffmpeg; } >/dev/null || { sudo apt-get update -qq && sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq xvfb xdotool unzip ffmpeg; } >/dev/null 2>&1
if ! cmp -s "$HOME/xvfb-entrypoint.sh" /etc/entrypoint.sh; then
	sudo cp -n /etc/entrypoint.sh /etc/entrypoint.orig.sh
	sudo cp "$HOME/xvfb-entrypoint.sh" /etc/entrypoint.sh
	for p in $(pgrep -f '^/bin/bash -e /etc/entrypoint.sh'); do sudo kill -9 "$p"; done
	sudo kill -HUP "$(cat /tmp/supervisord.pid)"
fi

# An idle sink is suspended, and its monitor then yields nothing at all, which
# stalls the sound stream; keep it running.
pactl unload-module module-suspend-on-idle >/dev/null 2>&1 || true

log "zzt server and relay"
for p in $(pgrep -x zzt-server) $(pgrep -x originless); do kill "$p"; done
sleep 1
(cd "$HOME/work/zzt-server" && ZZT_ADDR=127.0.0.1:8083 nohup ./run-server.sh > "$HOME/work/zzt-server.log" 2>&1 &)
sleep 1
nohup "$HOME/work/originless" -listen 0.0.0.0:8081 -to 127.0.0.1:8083 > "$HOME/work/originless.log" 2>&1 &

log "engine to local disk"
Z=$(ls -t "$HOME"/Downloads/Linux_Unreal_Engine_5.5*.zip | head -1)
if [ ! -x /opt/UE_5.5/Engine/Binaries/Linux/UnrealEditor ]; then
	sudo mkdir -p /opt/UE_5.5 && sudo chown "$(id -u):$(id -g)" /opt/UE_5.5
	unzip -Z1 "$Z" | grep -v '/$' | sed 's/\([][*?]\)/[\1]/g' > /tmp/zfiles.txt
	tr '\n' '\0' < /tmp/zfiles.txt | xargs -0 -n 2000 -P 16 unzip -q -n "$Z" -d /opt/UE_5.5
fi
# The network copy, if any, stays as ~/UE_5.5-network; ~/UE_5.5 is the local one.
if [ -d "$HOME/UE_5.5" ] && [ ! -L "$HOME/UE_5.5" ]; then
	mv "$HOME/UE_5.5" "$HOME/UE_5.5-network"
fi
ln -sfn /opt/UE_5.5 "$HOME/UE_5.5"
ls "$HOME/UE_5.5/Engine/Binaries/Linux/UnrealEditor" >/dev/null && log "BOOT DONE" || log "BOOT FAILED: no engine"
