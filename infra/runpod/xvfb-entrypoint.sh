#!/bin/bash
# Desktop on a virtual X server: this host refuses modesetting to a
# container, so a real Xorg on the GPU cannot start. Unreal renders with
# Vulkan straight to the GPU and presents into this display; noVNC serves it
# to the browser on 8080.
echo "user:$PASSWD" | sudo chpasswd 2>/dev/null || true
sudo /etc/init.d/dbus start 2>/dev/null || true
export DISPLAY=":0"
export __GL_SYNC_TO_VBLANK="0"
sudo rm -f /tmp/.X0-lock /tmp/.X11-unix/X0
Xvfb :0 -screen 0 "${SIZEW:-1920}x${SIZEH:-1080}x24" -dpi "${DPI:-96}" +extension GLX +extension RANDR +extension RENDER +extension MIT-SHM -nolisten tcp &
until [ -S /tmp/.X11-unix/X0 ]; do sleep 1; done
echo "X socket is ready"
sudo x11vnc -display :0 -passwd "${BASIC_AUTH_PASSWORD:-$PASSWD}" -shared -forever -repeat -xkb -rfbport 5900 -quiet &
/opt/noVNC/utils/novnc_proxy --vnc localhost:5900 --listen 8080 --heartbeat 10 &
xfce4-session &
echo "Session Running"
wait
