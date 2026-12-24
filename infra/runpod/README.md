# RunPod Linux GPU pod (fallback)

For when neither cloud grants GPU quota. RunPod has no quota step; a pod runs
in minutes. It is Linux: Unreal runs there from Epic's Linux build, and the
editor is used through a GPU-accelerated desktop in the browser.

## Shape

- Template "Ubuntu - Desktop" (`oe4oawlkai`, image
  `massedcompute/nvidia-glx-desktop`): an NVIDIA GLX desktop served to the
  browser (noVNC enabled), port 8080.
- GPU: RTX 4090 (24 GB) on community cloud, or an RTX A6000 (48 GB);
  read stock and price again just before creating.
- Add port `8081/http` for the ZZT browser client (the server listens on
  `0.0.0.0:8081` there) and a persistent volume of about 150 GB at
  `/home/user` for the engine, the project and its derived data.

## What the template needs on these hosts

Found on the first pod (`00slw5qm8dnzub`, RTX 4090, EU-RO-1):

- The image's `/etc/entrypoint.sh` stops at `chown /home/user`: the
  persistent volume is a network filesystem that refuses ownership changes.
- It then reads the driver version from `/proc/driver/nvidia/version` by
  word position, which the open kernel module's wording breaks (it fetches
  `NVIDIA-Linux-x86_64-for.run`).
- Past both, Xorg still cannot start: the host refuses modesetting to the
  container ("Failed to acquire modesetting permission").

So the desktop runs on Xvfb instead (`xvfb-entrypoint.sh`, installed over
`/etc/entrypoint.sh` after `apt-get install xvfb`, then supervisord reloaded
with HUP). Vulkan still renders on the GPU and presents into it: `vkcube`
draws there. The replacement lives on the container disk, so a pod restart
needs it put back; a copy is kept in `/home/user/xvfb-entrypoint.sh`.

## Steps

1. Create the pod (stock and price read first; the create waits for a go).
2. `infra/runpod/urls.sh` prints two presigned links; run
   `bash pod-setup.sh <source-url> <server-url>` in the pod. It checks Vulkan
   and NVENC, unpacks the source and the Linux server, and starts the server.
3. Unreal: sign in at https://www.unrealengine.com/linux, start the download
   of the UE 5.5 Linux build, copy its link, and download it in the pod into
   `$HOME/UE_5.5` (about 25 GB, unpacked about 50 GB).
4. Build: `$HOME/UE_5.5/Engine/Build/BatchFiles/Linux/Build.sh UnrealZZTEditor Linux Development -Project=$HOME/work/unrealzzt/UnrealZZT/UnrealZZT.uproject`
5. Open the desktop in the browser and run
   `$HOME/UE_5.5/Engine/Binaries/Linux/UnrealEditor $HOME/work/unrealzzt/UnrealZZT/UnrealZZT.uproject`.
   The first open compiles shaders for a while.

The ZZT browser client is at the pod's proxy URL for port 8081.

Stopping the pod keeps the volume (billed while stopped), but a stopped pod
resumes only on its own machine, which may have no free GPU then.

## Sound

The remote desktop carries no audio. The game plays through SDL into the
pod's PulseAudio, and the relay on 8081 streams that as MP3: open
`https://<pod>-8081.proxy.runpod.net/unreal-listen` in another tab and press
Play. It runs about a second behind the picture; Pixel Streaming (U0.4) is
the low-latency way.
