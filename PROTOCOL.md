# What a renderer receives from the ZZTMMO server

Checked against zztmmo branch `unreal-protocol` at commit `c222957`. File and
line references are to `~/ai/zztmmo/engine/` at that commit. The stat list,
stat identities and world events exist only on that branch; a server built
from `dev` sends none of them. The server is authoritative: a
client draws what it is told and sends input. Nothing here lets a client
change the game except input.

## Connection

- WebSocket at `/ws?world=<name>` (`cmd/zzt-server/main.go:201`, client
  `web/src/main.ts` `wsURL`). JSON text frames, one message per frame.
- The server accepts compression (permessage-deflate) from Chromium and Gecko
  User-Agents only; any other client is sent uncompressed frames.
- Origins are checked against the server's allowed hosts
  (`websocket_server.go`, `AcceptOptions.OriginPatterns`). A native client
  that sends no `Origin` header is accepted: `tools/probe_server.py` joins
  that way against a server built from `c222957`.

## Version and contract

A snapshot sent to a client that asked for the semantic fields carries
`protocol`, the server's `ProtocolVersion`. It goes up when a change would
break a client. This client compares it with `Zzt::ProtocolVersion` on joining
and says so when they differ; a server that sends none is older than both.

The full list of names is zztmmo's `fixtures/protocol/contract.json`, copied to
`UnrealZZT/Tests/Contract` with sample frames. `PARITY.md` says which of them
this client has, and `tools/parity.py check` holds the two together.

## Timing

One simulation tick every 110 ms, about 9.1 per second
(`ServerTickDuration`, `websocket_server.go:41`). Every tick the server sends
each player one `diff`. Movement is discrete: a renderer tweens a change over
the 110 ms until the next diff.

## Client to server

First message, `join` (`JoinMessage`, `protocol.go:399`):

```json
{"type": "join", "name": "Kevin", "world": "TOWN", "board": 0, "color": "#2040c0", "semantic": true}
```

`semantic: true` is required for this client: without it the server strips
`stats`, `statsGone`, `statsFull`, `world` (the event list) and
`statIdentity` from every frame (`semantic_fields.go`), so browsers pay
nothing for them. `board` 0 means the world's default. `spectate: true` watches instead of
playing (no stat, no input).

Then, whenever input changes, `input` (`InputMessage`, `protocol.go:766`):

```json
{"type": "input", "playerId": 7, "seq": 12, "keymask": 1}
```

`keymask` bits (`protocol.go:389`): 1 up, 2 down, 4 left, 8 right, 16 shift,
32 shoot. One direction is used per tick, in that priority order; shift or
shoot with a direction fires that way (`inputMessageToPlayerInput`,
`websocket_server.go:1617`). Other keys (torch `T`, and so on) use the `key`
field without a keymask.

## Server to client

| type | when | carries |
|---|---|---|
| `snapshot` | join, resume | the whole state: screen, players, HUD, stats |
| `diff` | every tick | what changed: cells, players, HUD, stats delta, world events, UI events |
| `boardChange` | the player went to another board | a full `snapshot` of the new board |
| `event` | a single UI event outside the tick | scroll, sound, prompt |

### Screen cells (`ScreenCell`, `protocol.go`)

The 2D text screen, 60x25 board area, as CP437 byte `ch` and DOS attribute
`color`, plus `element`: the element the screen shows there, or 0 where the
board hides it. A snapshot has every cell; a diff has the changed ones.
Screen coordinates are 0-based.

### Stats (`StatView`, `stat_identity.go`)

Every stat the screen discloses, as `{id, element, x, y}`, in board
coordinates (1-based, so screen x = board x - 1).

- `id` is the stat identity. It stays with a creature when other stats die
  and the engine renumbers them. Unique within one board's room; a board
  change brings a new snapshot and new ids. Key a creature's actor by `id`.
- `snapshot.stats` is the full list.
- `diff.stats` lists entries new or changed since the last diff, and
  `diff.statsGone` the ids no longer visible. Merge by id. When
  `diff.statsFull` is true, `diff.stats` is the whole list: replace yours.
- Each entry of `players` has `statIdentity`, the `id` of that player's stat,
  for the name and color.

### World events (`WorldEvent`, `world_events.go`)

`diff.world` lists what happened on the board this tick, in order:
`{type, id, element, fromX, fromY, x, y}`, board coordinates. `id` is the
stat identity, or absent for a tile without a stat (a boulder).

| type | meaning | engine source |
|---|---|---|
| `move` | a stat stepped from `from` to `x,y` | `MoveStat` (GAME.PAS:1006) |
| `push` | a pushable tile was shoved one square | `ElementPushablePush` (ELEMENTS.PAS:894) |
| `transport` | something went through a transporter | `ElementTransporterMove` (ELEMENTS.PAS:596) |
| `shoot` | a projectile was placed; `from` is the shooter | `BoardShoot` (GAME.PAS:1246) |
| `destroy` | a tile or creature was destroyed at `x,y` (never a player) | `BoardDamageTile` (GAME.PAS:1211) |
| `explode` | a bomb went off at `x,y` | `ElementBombTick` (ELEMENTS.PAS:555) |

An event is sent when the square it ended on is in plain sight, an empty one
included. Servers without `protocol` in their snapshots left out events ending
on an empty square, such as most broken walls.

A push or transport that moves a stat also sends that stat's `move`. Use the
push or transport for the animation style and the move for the destination.
A bomb blast's destroyed tiles arrive as `destroy` events after `explode`.

## Scrolls: every one must be answered

A scroll arrives as a `scroll` UI event, in a diff's `events` or a lone
`event` message: `statId` is the object that showed it, `playerStatId` the
player who touched it (-1 for an object talking to the whole board), and
`title` and `lines` the text, as Unicode.

Show a scroll when `playerStatId` is -1 or your own stat id. Your stat id is
`you.statId` on a snapshot, then your row's `statId` in each diff's
`players`; it changes when stats renumber, so it is not your `statIdentity`.

A touch freezes the reader server-side (`roomPlayer.scrollOpen`,
`room_manager.go`): their input is ignored until the client answers with

```json
{"type": "scrollReply", "playerId": 1, "statId": 3, "label": ""}
```

An empty `label` is a plain dismiss; a hyperlink sends its label. Answer
every scroll you show exactly once, in the order shown
(`roomPlayer.takeOpenScroll` refuses a label the scroll did not offer). A
client that never replies leaves its player frozen. A board change drops the
open scrolls; do not answer them on the new board.

Line markup, from `TXTWIND.PAS` `TextWindowDrawLine` and `TextWindowSelect`:
`!label;text` is a hyperlink drawn with an arrow, `:label;text` shows only
its text in white, `$text` is centered in white. With no `;`, the whole line
shows. Enter or Shift on a hyperlink selects it; anywhere else, or Escape,
closes with no label. `!-FILE;text` opens a help file in vanilla.

Checked by `tools/capture_scroll.py` against a server built from
`unreal-protocol`: TOWN's first object froze the player in all four
directions until the dismiss reply, then let them walk away. Pressing toward
the object again opens the scroll again, as in vanilla.

## What the board hides, and a renderer must not reveal

Every field above follows one rule, `disclosedElement` (`protocol.go`): a
client is told only what the text screen shows.

- Dark rooms: an unlit square is drawn as fog (byte 0xB0, color 0x07). Its
  cell has `element` 0, no stat on it is listed, and no world event that ends
  there is sent. Draw fog, not darkness with something in it. Only the
  player, passages and torches show in the dark.
- Invisible walls draw as a blank until touched; until then the cell has
  `element` 0.
- Fake walls (`E_FAKE`, 27) are walkable but draw exactly like a normal wall
  (`E_NORMAL`, 22). The cell's `element` says 27, so a renderer could tell
  them apart. It must not: draw a fake wall as a normal wall, and let the
  player discover it by walking through. That is how ZZT plays.

- Board messages ("Torch - used for lighting in the underground.") are
  written over the bottom row in plain text, and each covered cell keeps the
  `element` of the tile beneath it (`disclosedElement` only withholds it for
  fog and blanks). Treat a cell as its element only when its `ch` is the
  glyph that element draws (`ELEMENTS.PAS` `ElementDefs[].Character`;
  blink walls and lines draw box characters above 0x7F); otherwise it shows
  text. Seen in `tools/capture_dark.py`: 38 message cells on ALLIEBRD's
  dark board carry element 22 under ASCII letters. The same rule lets a
  stat on the bottom row of a dark board be listed while a message covers
  it.

## Not on the wire

- Per-player torch darkness: the screen is drawn once per room, so the fog
  is the room's, not each player's.
- Sounds arrive as `sound` UI events (notes and priority), not world events.
- Passages arrive as the `transfer` UI event and a `boardChange`.
