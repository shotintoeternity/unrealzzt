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
| `ZztBoardModel` | The screen and visible stats merged frame by frame, with what each frame added, moved, restyled and removed; no actors, so it is tested on its own |
| `ZztBoard` | One block per text cell, shaped by element and colored with the 16 DOS colors; one mesh per stat, keyed by stat identity and tweened over the 110 ms tick |
| `ZztBlockShapes` | How a text cell stands up as a block: shape and color by element, fog, and the glyph check that keeps message text from drawing as the walls beneath |
| `ZztScroll` | The scroll queue: which scrolls are yours, the line markup, and the reply each close owes the server (a scroll left unanswered freezes you) |
| `ZztHud` | Draws the open scroll; Up/Down move, Enter or Shift or Space select or close, Backspace or Escape close |
| `ZztPawn` | Chase camera on your own stat; arrows or WASD to move, Shift or Space to shoot, T to light a torch, mouse wheel to zoom. A tap is held for at least 130 ms, since the server reads the keys once per 110 ms tick |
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

## Tests

`Private/Tests/ZztProtocolTests.cpp` parses frames recorded from a real
server (`Tests/Frames`, written by `tools/capture_frames.py`) and merges them
through `FZztBoardModel`: a snapshot, three steps west, and a walk through a
passage to a new board, plus hand-built deltas. `ZztScrollTests.cpp` does the
same for scrolls, on TOWN's welcome scroll (`tools/capture_scroll.py`) and
hand-built hyperlinks. `ZztDarkRoomTests.cpp` replays ALLIEBRD's dark
starting board (`tools/capture_dark.py`): fog everywhere but the player, a
passage and the torches, then a torch picked up, lit and carried, checking
no tracked stat or event sits in the fog and the pickup message is not drawn
as walls. Headless:

```
UnrealEditor-Cmd.exe UnrealZZT.uproject -ExecCmds="Automation RunTests UnrealZZT;Quit" -unattended -nullrhi
```

`infra/remote-build.sh` builds and runs them on the workstation from the Mac.
Re-record the frames when the protocol changes; the tests name the recorded
positions (start at 27,19 on TOWN, walking west).

## Likely first-compile fixes

- `ZztBoard.cpp`: `BasicShapeMaterial` is assumed to take a `Color` vector
  parameter. If blocks are all gray, the parameter name differs; make a
  simple material with a `Color` parameter instead.
- `ZztGameMode.cpp`: `USkyLightComponent::bRealTimeCapture` is set directly;
  if it is not public in 5.5, use its setter.
- `ZztPawn.cpp`: keys are bound with `FInputKeyBinding` on the legacy input
  component. If 5.5 rejects that, move to Enhanced Input.
- `ZztProtocolTests.cpp`: `EAutomationTestFlags` became an enum class in
  recent engine versions; if the flags macro does not compile, use
  `EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter`
  or the older `EAutomationTestFlags::ApplicationContextMask`.
