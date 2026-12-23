# UnrealZZT (UE 5.5, Windows)

The U0 spike: connect to a ZZTMMO server, draw the board as gray boxes, walk
around with the arrow keys.

This code has not been compiled yet: it was written before the Windows
workstation existed. Expect a round of compile fixes on the first build; the
places most likely to need one are listed at the end.

## What is here

| File | Does |
|---|---|
| `ZztProtocol` | Parses snapshot, diff and boardChange messages; builds join and input |
| `ZztConnection` | The WebSocket: joins with `semantic: true`, sends the keymask when it changes |
| `ZztBoard` | One block per text cell, shaped by element and colored with the 16 DOS colors; one mesh per stat, keyed by stat identity and tweened over the 110 ms tick |
| `ZztPawn` | Chase camera on your own stat; arrows or WASD to move, Shift or Space to shoot, mouse wheel to zoom |
| `ZztGameMode` | Spawns sun, sky atmosphere and sky light if the level has none, places the board, connects |

## First run on the workstation

1. Install Git LFS (`git lfs install`) before the first commit that adds
   assets; `.gitattributes` already routes `.uasset` and `.umap` to it.
2. Start a local server: copy `dist/zzt-server-windows/` (built on the Mac by
   `infra/build-server-bundle.sh`) and run `run-server.cmd`. It listens on
   `127.0.0.1:8080` and serves TOWN. Optionally check it with
   `python tools/probe_server.py`.
3. Right-click `UnrealZZT.uproject` and choose Generate Visual Studio project
   files, then open the project (it builds the module on first open).
4. In the editor: File > New Level > Empty Level, save it as `Main`, press
   Play. The game mode is set in `Config/DefaultEngine.ini`, so any level
   uses it.
5. Another server: run with `-ZztServer=ws://host:port/ws?world=NAME`, or
   change `DefaultServerUrl` in `Config/DefaultGame.ini`.

The server must be built from zztmmo's `unreal-protocol` branch. A server
from `dev` sends no stats or world events, and the board draws without
creatures.

## Likely first-compile fixes

- `ZztBoard.cpp`: `BasicShapeMaterial` is assumed to take a `Color` vector
  parameter. If blocks are all gray, the parameter name differs; make a
  simple material with a `Color` parameter instead.
- `ZztGameMode.cpp`: `USkyLightComponent::bRealTimeCapture` is set directly;
  if it is not public in 5.5, use its setter.
- `ZztPawn.cpp`: keys are bound with `FInputKeyBinding` on the legacy input
  component. If 5.5 rejects that, move to Enhanced Input.
