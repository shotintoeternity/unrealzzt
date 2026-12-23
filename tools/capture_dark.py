"""Record a dark board for the UnrealZZT tests: in the dark, then torch-lit.

    python3 tools/capture_dark.py [ws://host:port/ws?world=ALLIEBRD] [outdir]

ALLIEBRD.ZZT starts on a dark board ("Bank 2 of ZZT") with torches beside the
player. Saves the first snapshot (dark_snapshot.json), steps east onto a
torch (dark_pickup.json, the diff with the move), presses T to light it
(dark_lit.json, the diff where the lit circle appears), and keeps the
diffs of a few steps under the torch (dark_walk_N.json). Checks on the way
that nothing is listed or reported on a fogged square.
"""
import asyncio, json, os, sys, websockets
from capture_frames import OUT, save

URL = sys.argv[1] if len(sys.argv) > 1 else "ws://127.0.0.1:8080/ws?world=ALLIEBRD"
FOG = (0xB0, 0x07)
TORCH = 6


def fogged(cell):
    return (cell["ch"], cell["color"]) == FOG and not cell.get("element")


class Board:
    """The client's screen, enough to check disclosure on every frame."""

    def __init__(self):
        self.cells = {}

    def apply(self, cells):
        for c in cells or []:
            self.cells[(c["x"] + 1, c["y"] + 1)] = c

    def fog_count(self):
        return sum(1 for c in self.cells.values() if fogged(c))

    def check(self, msg, name):
        for s in msg.get("stats", []) or []:
            if fogged(self.cells[(s["x"], s["y"])]):
                sys.exit("%s lists stat %s on a fogged square" % (name, s))
        # A snapshot's "world" is the world's name; a diff's is its events.
        for e in (msg.get("world") or []) if msg.get("type") == "diff" else []:
            if fogged(self.cells[(e["x"], e["y"])]):
                sys.exit("%s reports %s on a fogged square" % (name, e))


async def main():
    ws = await websockets.connect(URL, max_size=None, origin=None)
    await ws.send(json.dumps({"type": "join", "name": "Unreal", "semantic": True}))
    while True:
        raw = await ws.recv()
        snap = json.loads(raw)
        if snap.get("type") == "snapshot":
            break
    board = Board()
    board.apply(snap["screen"])
    board.check(snap, "snapshot")
    save("dark_snapshot.json", raw)
    you = snap["you"]
    ident = you["statIdentity"]
    print("dark snapshot: %d fogged squares, %d stats listed" % (board.fog_count(), len(snap.get("stats", []))))
    east = board.cells[(you["x"] + 1, you["y"])]
    if east.get("element") != TORCH:
        sys.exit("expected a torch east of the player, found %s" % east)
    seq = 0

    async def send(keymask=0, key=0):
        nonlocal seq
        seq += 1
        await ws.send(json.dumps({"type": "input", "playerId": you["id"], "seq": seq,
                                  "dx": 0, "dy": 0, "shift": False, "key": key, "keymask": keymask}))

    async def next_diff(name):
        while True:
            raw = await ws.recv()
            msg = json.loads(raw)
            if msg.get("type") == "diff":
                board.apply(msg.get("cells"))
                board.check(msg, name)
                return raw, msg

    async def step(mask, name):
        await send(keymask=mask)
        for _ in range(10):
            raw, msg = await next_diff(name)
            if any(e.get("id") == ident and e["type"] == "move" for e in msg.get("world", []) or []):
                await send()
                return raw
        return None

    raw = await step(8, "pickup")
    if not raw:
        sys.exit("could not step onto the torch")
    save("dark_pickup.json", raw)

    # T lights a torch (GAME.PAS, the 'T' key in GamePlayerKeyHandler). The
    # key is held until a diff shows the lit circle, then released: the server
    # reads the latest input once a tick, so a release in the same tick would
    # swallow the press.
    before = board.fog_count()
    await send(key=ord("T"))
    for _ in range(10):
        raw, msg = await next_diff("lit")
        if board.fog_count() < before:
            break
    else:
        sys.exit("the torch never lit")
    await send()
    save("dark_lit.json", raw)
    print("torch lit: fogged squares %d -> %d, stats listed in that diff: %d" % (
        before, board.fog_count(), len(msg.get("stats", []) or [])))

    walked = 0
    for mask in (2, 2, 8, 8, 1, 1):
        raw = await step(mask, "walk")
        if raw:
            walked += 1
            save("dark_walk_%d.json" % walked, raw)
        if walked == 3:
            break
    print("walked %d steps under the torch; nothing listed or reported on fog" % walked)


if __name__ == "__main__":
    asyncio.run(main())
