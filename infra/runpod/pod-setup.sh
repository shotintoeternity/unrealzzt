#!/bin/bash
# Prepare a RunPod Linux GPU pod (the "Ubuntu - Desktop" template,
# massedcompute/nvidia-glx-desktop: an NVIDIA-accelerated desktop reached in
# the browser) for UnrealZZT. Run inside the pod:
#   bash pod-setup.sh <source-zip-url> <linux-server-zip-url>
# Both URLs are presigned links to the handoff bucket (infra/runpod/urls.sh).
# Checks the GPU can render (Vulkan) and encode (NVENC), unpacks the source
# and the server under $HOME/work, and starts the server on 0.0.0.0:8081 for
# the ZZT browser client. Unreal itself is a separate step: Epic's Linux
# build is behind an Epic sign-in (see infra/runpod/README.md).
set -u
src_url=${1:?source zip url}
srv_url=${2:?server zip url}
work=$HOME/work
mkdir -p "$work"
log() { echo "== $*"; }

log "GPU"
nvidia-smi --query-gpu=name,memory.total,driver_version --format=csv,noheader || { echo "no GPU visible"; exit 1; }

log "Vulkan (Unreal renders with it on Linux)"
command -v vulkaninfo >/dev/null 2>&1 || { sudo apt-get update -qq && sudo apt-get install -y -qq vulkan-tools >/dev/null; }
# Full output, not --summary: Ubuntu 20.04's vulkaninfo has no --summary.
if vulkaninfo 2>/dev/null | grep -q "deviceName.*NVIDIA"; then
	vulkaninfo 2>/dev/null | grep -E "deviceName|apiVersion" | sort -u | head -4
else
	echo "VULKAN NOT AVAILABLE: Unreal cannot render on this pod"; exit 2
fi

log "NVENC (Pixel Streaming encodes with it)"
if ls /usr/lib/x86_64-linux-gnu/libnvidia-encode.so* >/dev/null 2>&1; then echo "libnvidia-encode present"; else echo "NVENC library missing: the desktop works, Pixel Streaming would not"; fi

log "source and server"
command -v unzip >/dev/null 2>&1 || sudo apt-get install -y -qq unzip >/dev/null
curl -fsSL "$src_url" -o /tmp/unrealzzt.zip && unzip -oq /tmp/unrealzzt.zip -d "$work/unrealzzt"
curl -fsSL "$srv_url" -o /tmp/server.zip && unzip -oq /tmp/server.zip -d "$work/zzt-server"
chmod +x "$work/zzt-server/zzt-server" "$work/zzt-server/run-server.sh"
pkill -f "zzt-server -addr" 2>/dev/null || true
ZZT_ADDR=0.0.0.0:8081 nohup "$work/zzt-server/run-server.sh" > "$work/zzt-server.log" 2>&1 &
sleep 2
if curl -fsS -o /dev/null http://127.0.0.1:8081/; then echo "ZZT server up on 8081"; else echo "ZZT server did not start; see $work/zzt-server.log"; exit 3; fi

log "free space"
df -h "$HOME" | tail -1
echo "ready for Unreal: put Epic's Linux build in $HOME/UE_5.5 (README)"
