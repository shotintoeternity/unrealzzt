"""Record real server frames for the UnrealZZT automation tests.

    python3 tools/capture_frames.py [ws://host:port/ws?world=TOWN] [outdir]

Joins as the Unreal client does (semantic: true), saves the first snapshot,
walks the player a few squares and saves the diffs that carry its move
events, then walks to the nearest passage and saves the boardChange that
follows. The server must be built from zztmmo's unreal-protocol branch and
serve TOWN. Needs the `websockets` package.
"""
import asyncio, collections, json, os, re, sys, websockets

URL = sys.argv[1] if len(sys.argv) > 1 else "ws://127.0.0.1:8080/ws?world=TOWN"
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
    os.path.dirname(__file__), "..", "UnrealZZT", "Tests", "Frames")

W, H = 60, 25
PASSAGE = 11
# Elements the player walks onto or through without a fight.
WALKABLE = {0, 5, 6, 7, 8, 14, 20, 27, PASSAGE}
STEP = {(1, 0): 8, (-1, 0): 4, (0, 1): 2, (0, -1): 1}


def save(name, raw):
    # A resume token reattaches whoever holds it to the recorded player, so a
    # recording keeps the field but never the live value.
    raw = re.sub(r'"resumeToken":"[^"]*"', '"resumeToken":"recorded-token"', raw)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, name), "w") as f:
        f.write(raw)
    print("saved", name, len(raw), "bytes")


def route(grid, start, goal_element):
    """Shortest path in board squares (1-based) to a square of goal_element."""
    prev = {start: None}
    queue = collections.deque([start])
    while queue:
        x, y = queue.popleft()
        if grid.get((x, y)) == goal_element and (x, y) != start:
            path = []
            at = (x, y)
            while prev[at] is not None:
                path.append(at)
                at = prev[at]
            return path[::-1]
        for dx, dy in STEP:
            nxt = (x + dx, y + dy)
            if nxt in prev or not (1 <= nxt[0] <= W and 1 <= nxt[1] <= H):
                continue
            if grid.get(nxt, 0) in WALKABLE:
                prev[nxt] = (x, y)
                queue.append(nxt)
    return None


async def main():
    ws = await websockets.connect(URL, max_size=None, origin=None)
    await ws.send(json.dumps({"type": "join", "name": "Unreal", "semantic": True}))
    while True:
        raw = await ws.recv()
        snap = json.loads(raw)
        if snap.get("type") == "snapshot":
            break
    save("snapshot.json", raw)
    you = snap["you"]
    ident = you["statIdentity"]
    # Screen cells are 0-based; board squares are 1-based.
    grid = {(c["x"] + 1, c["y"] + 1): c.get("element", 0) for c in snap["screen"] if c["x"] < W}
    at = (you["x"], you["y"])
    path = route(grid, at, PASSAGE)
    if not path:
        sys.exit("no walkable route to a passage from %s" % (at,))
    print("route to passage: %d steps" % len(path))

    seq = 0
    saved_moves = 0
    for nxt in path:
        mask = STEP[(nxt[0] - at[0], nxt[1] - at[1])]
        seq += 1
        await ws.send(json.dumps({"type": "input", "playerId": you["id"], "seq": seq,
                                  "dx": 0, "dy": 0, "shift": False, "key": 0, "keymask": mask}))
        # The server applies the latest keymask each tick, so a direction is
        # held until its move arrives and the next one replaces it.
        for _ in range(10):
            raw = await ws.recv()
            msg = json.loads(raw)
            if msg.get("type") == "boardChange":
                save("board_change.json", raw)
                return
            if msg.get("type") != "diff":
                continue
            mine = [e for e in msg.get("world", []) if e.get("id") == ident and e["type"] == "move"]
            if mine:
                if saved_moves < 3:
                    saved_moves += 1
                    save("diff_move_%d.json" % saved_moves, raw)
                at = (mine[-1]["x"], mine[-1]["y"])
                break
        if at != nxt:
            sys.exit("expected to reach %s, at %s" % (nxt, at))
    seq += 1
    await ws.send(json.dumps({"type": "input", "playerId": you["id"], "seq": seq,
                              "dx": 0, "dy": 0, "shift": False, "key": 0, "keymask": 0}))
    # On the passage square the next tick moves the player to the new board.
    for _ in range(20):
        raw = await ws.recv()
        if json.loads(raw).get("type") == "boardChange":
            save("board_change.json", raw)
            return
    sys.exit("stood on the passage but no boardChange arrived")


if __name__ == "__main__":
    asyncio.run(main())
