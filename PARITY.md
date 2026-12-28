# What this client has of the zztmmo protocol

One row for every message, event, route and field in the server's contract
(`UnrealZZT/Tests/Contract/contract.json`), and whether this client has it:

- `yes`: the source reads or sends it.
- `not yet`: the browser client, or a player, would miss it here.
- `not needed`: there is a reason for this client to leave it alone.

`python3 tools/parity.py check` fails when the contract has a name with no row
here, and when a row and the source disagree. It matches names, so a `yes`
means the client handles the name, not that it looks or plays the same as the
browser. Some field names are shared by several messages, and one use counts
for all of them.

When zztmmo's protocol changes: `python3 tools/parity.py sync`, then
`python3 tools/parity.py check`, then give each new name a row.

## Messages

| Kind | Name | This client | Note |
|---|---|---|---|
| message | `announce` | not yet | The warning before a server restart is never shown |
| message | `challengeError` | not yet | Challenges |
| message | `challengeResult` | not yet | Challenges |
| message | `follow` | not yet | Following players; needs sign-in |
| message | `followResult` | not yet | Following players; needs sign-in |
| message | `moderate` | not yet | Moderator actions and notices; needs sign-in |
| message | `moderateResult` | not yet | Moderator actions and notices; needs sign-in |
| message | `moderationNotice` | not yet | Moderator actions and notices; needs sign-in |
| message | `profileRequest` | not yet | Player profiles; needs sign-in |
| message | `profileResult` | not yet | Player profiles; needs sign-in |
| message | `replayControl` | not yet | Watching replays |
| message | `replayError` | not yet | Watching replays |
| message | `workbench` | not yet | The scripted-run workbench |
| message | `workbenchError` | not yet | The scripted-run workbench |
| message | `workbenchScript` | not yet | The scripted-run workbench |
| message | `workbenchStatus` | not yet | The scripted-run workbench |
| message | `workbenchSubmitResult` | not yet | The scripted-run workbench |
| message | `block` | yes |  |
| message | `blockResult` | yes |  |
| message | `boardChange` | yes |  |
| message | `chat` | yes |  |
| message | `debugCommand` | yes |  |
| message | `diff` | yes |  |
| message | `editorBoard` | yes |  |
| message | `editorBoardData` | yes |  |
| message | `editorDiff` | yes |  |
| message | `editorEdit` | yes |  |
| message | `editorEnter` | yes |  |
| message | `editorExit` | yes |  |
| message | `editorInspect` | yes |  |
| message | `editorLease` | yes |  |
| message | `editorPresence` | yes |  |
| message | `editorProgram` | yes |  |
| message | `editorProgramSave` | yes |  |
| message | `editorProgramText` | yes |  |
| message | `editorProperties` | yes |  |
| message | `editorProperty` | yes |  |
| message | `editorSaveResult` | yes |  |
| message | `editorSnapshot` | yes |  |
| message | `editorStat` | yes |  |
| message | `editorStatSettings` | yes |  |
| message | `editorTestPlay` | yes |  |
| message | `editorWorld` | yes |  |
| message | `editorWorldData` | yes |  |
| message | `event` | yes |  |
| message | `highScoreName` | yes |  |
| message | `input` | yes |  |
| message | `join` | yes |  |
| message | `privateMessage` | yes |  |
| message | `privateMessageResult` | yes |  |
| message | `quitReply` | yes |  |
| message | `saveFilename` | yes |  |
| message | `scrollReply` | yes |  |
| message | `snapshot` | yes |  |

## UI events

| Kind | Name | This client | Note |
|---|---|---|---|
| event | `respawn` | not needed | The diff carries the new position; the browser only logs this |
| event | `transfer` | not needed | The boardChange message carries the arrival; the browser only logs this |
| event | `death` | yes |  |
| event | `debugPrompt` | yes |  |
| event | `help` | yes |  |
| event | `highScoreEntry` | yes |  |
| event | `highScores` | yes |  |
| event | `pause` | yes |  |
| event | `quit` | yes |  |
| event | `quitPrompt` | yes |  |
| event | `savePrompt` | yes |  |
| event | `saveResult` | yes |  |
| event | `scroll` | yes |  |
| event | `sound` | yes |  |
| event | `walkClick` | yes |  |

## World events

| Kind | Name | This client | Note |
|---|---|---|---|
| world event | `destroy` | not yet | Parsed, not acted on; meant for motion and effects |
| world event | `explode` | not yet | Parsed, not acted on: the view works out explosions from the squares |
| world event | `move` | not yet | Parsed, not acted on; meant for motion and effects |
| world event | `push` | not yet | Parsed, not acted on; meant for motion and effects |
| world event | `shoot` | not yet | Parsed, not acted on; meant for motion and effects |
| world event | `transport` | not yet | Parsed, not acted on; meant for motion and effects |

## Routes

| Kind | Name | This client | Note |
|---|---|---|---|
| route | `/api/account/delete` | not yet | Sign-in and accounts |
| route | `/api/account/export` | not yet | Sign-in and accounts |
| route | `/api/auth/google/callback` | not yet | Sign-in and accounts |
| route | `/api/auth/google/start` | not yet | Sign-in and accounts |
| route | `/api/auth/logout` | not yet | Sign-in and accounts |
| route | `/api/auth/me` | not yet | Sign-in and accounts |
| route | `/api/challenge` | not yet | Challenges |
| route | `/api/challenge/` | not yet | Challenges |
| route | `/api/museum/play` | not yet | Museum of ZZT search and play |
| route | `/api/museum/search` | not yet | Museum of ZZT search and play |
| route | `/api/names/reserved` | not yet | Sign-in and accounts |
| route | `/api/preferences` | not yet | Sign-in and accounts |
| route | `/api/watch/live` | not yet | Watching a live game |
| route | `/api/health` | not needed | For whoever runs the server |
| route | `/api/loadworld` | not needed | For whoever runs the server |
| route | `/api/metrics` | not needed | For whoever runs the server |
| route | `/api/moderation/audit` | not needed | For whoever runs the server |
| route | `/api/moderation/refusals` | not needed | For whoever runs the server |
| route | `/api/moderation/refusals/lift` | not needed | For whoever runs the server |
| route | `/api/generate` | yes |  |
| route | `/api/help` | yes |  |
| route | `/api/highscores` | yes |  |
| route | `/api/restore` | yes |  |
| route | `/api/saves` | yes |  |
| route | `/api/title` | yes |  |
| route | `/api/title/stream` | yes |  |
| route | `/api/worlds` | yes |  |
| route | `/ws` | yes |  |

## Fields

| Kind | Name | This client | Note |
|---|---|---|---|
| field | `diff.watchers` | not yet | Watching a live game |
| field | `join.resumeToken` | not yet | A dropped connection starts a new run instead of taking up the old one |
| field | `join.spectate` | not yet | Watching a live game |
| field | `snapshot.blockedPlayers` | not yet | Blocks made earlier are not marked on arrival |
| field | `snapshot.challenge` | not yet | Challenges |
| field | `snapshot.challengeRun` | not yet | Challenges |
| field | `snapshot.followedPlayers` | not yet | Needs sign-in |
| field | `snapshot.operator` | not yet | Needs sign-in |
| field | `snapshot.replayDivision` | not yet | Watching replays |
| field | `snapshot.resumeToken` | not yet | A dropped connection starts a new run instead of taking up the old one |
| field | `snapshot.spectator` | not yet | Watching a live game |
| field | `snapshot.watchers` | not yet | Watching a live game |
| field | `uiEvent.listPos` | not yet | The place reached on the high score list |
| field | `diff.hash` | not needed | For checking replays |
| field | `hud.boardTimeHsec` | not needed | The sidebar counts whole seconds |
| field | `join.board` | not needed | 0, the world's own start, is what a player wants |
| field | `snapshot.hash` | not needed | For checking replays |
| field | `snapshot.seed` | not needed | For checking replays |
| field | `uiEvent.entryX` | not needed | Belongs to the transfer event |
| field | `uiEvent.entryY` | not needed | Belongs to the transfer event |
| field | `uiEvent.toBoard` | not needed | Belongs to the transfer event |
| field | `boardChange.snapshot` | yes |  |
| field | `boardChange.type` | yes |  |
| field | `cell.ch` | yes |  |
| field | `cell.color` | yes |  |
| field | `cell.element` | yes |  |
| field | `cell.x` | yes |  |
| field | `cell.y` | yes |  |
| field | `diff.boardId` | yes |  |
| field | `diff.cells` | yes |  |
| field | `diff.events` | yes |  |
| field | `diff.hud` | yes |  |
| field | `diff.players` | yes |  |
| field | `diff.stats` | yes |  |
| field | `diff.statsFull` | yes |  |
| field | `diff.statsGone` | yes |  |
| field | `diff.tick` | yes |  |
| field | `diff.type` | yes |  |
| field | `diff.world` | yes |  |
| field | `event.boardId` | yes |  |
| field | `event.event` | yes |  |
| field | `event.tick` | yes |  |
| field | `event.type` | yes |  |
| field | `hud.ammo` | yes |  |
| field | `hud.boardTimeSec` | yes |  |
| field | `hud.energizerTicks` | yes |  |
| field | `hud.gems` | yes |  |
| field | `hud.health` | yes |  |
| field | `hud.keys` | yes |  |
| field | `hud.score` | yes |  |
| field | `hud.soundEnabled` | yes |  |
| field | `hud.timeLimitSec` | yes |  |
| field | `hud.torchTicks` | yes |  |
| field | `hud.torches` | yes |  |
| field | `input.dx` | yes |  |
| field | `input.dy` | yes |  |
| field | `input.key` | yes |  |
| field | `input.keymask` | yes |  |
| field | `input.playerId` | yes |  |
| field | `input.seq` | yes |  |
| field | `input.shift` | yes |  |
| field | `input.type` | yes |  |
| field | `join.color` | yes |  |
| field | `join.name` | yes |  |
| field | `join.semantic` | yes |  |
| field | `join.type` | yes |  |
| field | `join.world` | yes |  |
| field | `player.color` | yes |  |
| field | `player.handle` | yes |  |
| field | `player.hasProfile` | yes |  |
| field | `player.health` | yes |  |
| field | `player.id` | yes |  |
| field | `player.name` | yes |  |
| field | `player.statId` | yes |  |
| field | `player.statIdentity` | yes |  |
| field | `player.x` | yes |  |
| field | `player.y` | yes |  |
| field | `snapshot.boardId` | yes |  |
| field | `snapshot.dark` | yes |  |
| field | `snapshot.events` | yes |  |
| field | `snapshot.hud` | yes |  |
| field | `snapshot.players` | yes |  |
| field | `snapshot.protocol` | yes |  |
| field | `snapshot.screen` | yes |  |
| field | `snapshot.stats` | yes |  |
| field | `snapshot.tick` | yes |  |
| field | `snapshot.type` | yes |  |
| field | `snapshot.world` | yes |  |
| field | `snapshot.you` | yes |  |
| field | `stat.element` | yes |  |
| field | `stat.id` | yes |  |
| field | `stat.x` | yes |  |
| field | `stat.y` | yes |  |
| field | `uiEvent.error` | yes |  |
| field | `uiEvent.filename` | yes |  |
| field | `uiEvent.freqHz` | yes |  |
| field | `uiEvent.lines` | yes |  |
| field | `uiEvent.notes` | yes |  |
| field | `uiEvent.paused` | yes |  |
| field | `uiEvent.playerStatId` | yes |  |
| field | `uiEvent.priority` | yes |  |
| field | `uiEvent.score` | yes |  |
| field | `uiEvent.statId` | yes |  |
| field | `uiEvent.title` | yes |  |
| field | `uiEvent.type` | yes |  |
| field | `uiEvent.x` | yes |  |
| field | `uiEvent.y` | yes |  |
| field | `worldEvent.element` | yes |  |
| field | `worldEvent.fromX` | yes |  |
| field | `worldEvent.fromY` | yes |  |
| field | `worldEvent.id` | yes |  |
| field | `worldEvent.type` | yes |  |
| field | `worldEvent.x` | yes |  |
| field | `worldEvent.y` | yes |  |
