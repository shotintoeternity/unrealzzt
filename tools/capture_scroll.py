"""Record a scroll for the UnrealZZT tests, and check the freeze it causes.

    python3 tools/capture_scroll.py [ws://host:port/ws?world=TOWN] [outdir]

Joins as the Unreal client does, walks up to the nearest object and bumps
into it, and saves the message carrying the scroll that opens as scroll.json.
Then checks what the client has to get right: while the scroll is open the
player does not move, and after a scrollReply with an empty label (a plain
dismiss) it moves again.
"""
import asyncio, json, os, sys, websockets
from capture_frames import OUT, STEP, URL, W, route, save

OBJECT = 36


def scroll_events(msg):
    if msg.get("type") == "event":
        return [msg["event"]] if msg.get("event", {}).get("type") == "scroll" else []
    return [e for e in msg.get("events", []) or [] if e.get("type") == "scroll"]


async def main():
    ws = await websockets.connect(URL, max_size=None, origin=None)
    await ws.send(json.dumps({"type": "join", "name": "Unreal", "semantic": True}))
    while True:
        snap = json.loads(await ws.recv())
        if snap.get("type") == "snapshot":
            break
    you = snap["you"]
    my_stat = you["statId"]
    ident = you["statIdentity"]
    grid = {(c["x"] + 1, c["y"] + 1): c.get("element", 0) for c in snap["screen"] if c["x"] < W}
    at = (you["x"], you["y"])
    # route() never steps onto a goal square, so its path ends on the object.
    walkable = __import__("capture_frames").WALKABLE
    walkable.add(OBJECT)
    path = route(grid, at, OBJECT)
    walkable.discard(OBJECT)
    if not path:
        sys.exit("no route to an object")
    print("route to object: %d steps" % len(path))
    seq = 0

    async def hold(mask):
        nonlocal seq
        seq += 1
        await ws.send(json.dumps({"type": "input", "playerId": you["id"], "seq": seq,
                                  "dx": 0, "dy": 0, "shift": False, "key": 0, "keymask": mask}))

    for nxt in path:
        await hold(STEP[(nxt[0] - at[0], nxt[1] - at[1])])
        for _ in range(10):
            raw = await ws.recv()
            msg = json.loads(raw)
            for ev in scroll_events(msg):
                if ev.get("playerStatId") == my_stat:
                    await hold(0)
                    save("scroll.json", raw)
                    back = STEP[(at[0] - nxt[0], at[1] - nxt[1])]
                    return await after_scroll(ws, you, ident, ev, hold, back)
            if msg.get("type") != "diff":
                continue
            for p in msg.get("players", []) or []:
                if p["id"] == you["id"]:
                    my_stat = p["statId"]
            mine = [e for e in msg.get("world", []) if e.get("id") == ident and e["type"] == "move"]
            if mine:
                at = (mine[-1]["x"], mine[-1]["y"])
                break
    sys.exit("bumped the object but no scroll of mine arrived")


async def after_scroll(ws, you, ident, ev, hold, back):
    print("scroll from stat %d: %r, %d lines" % (ev["statId"], ev.get("title"), len(ev.get("lines", []))))

    async def moved_within(ticks):
        for _ in range(ticks):
            msg = json.loads(await ws.recv())
            for again in scroll_events(msg):
                print("  scroll arrived: stat %s for player stat %s" % (again["statId"], again.get("playerStatId")))
            if msg.get("type") == "diff" and any(
                    e.get("id") == ident and e["type"] == "move" for e in msg.get("world", [])):
                return True
        return False

    # Try every direction while the scroll is open: none may move us, and
    # pressing toward the object must not bump it again.
    for mask in (1, 2, 4, 8):
        await hold(mask)
        if await moved_within(3):
            sys.exit("moved while the scroll was open")
    await hold(0)
    print("frozen while the scroll is open: yes")

    await ws.send(json.dumps({"type": "scrollReply", "playerId": you["id"],
                              "statId": ev["statId"], "label": ""}))
    # Step back the way we came: pressing toward the object would bump it
    # and open the scroll again, which is ZZT behaving as it should.
    await hold(back)
    if await moved_within(3):
        await hold(0)
        print("moves again after the dismiss reply: yes")
        return
    sys.exit("still frozen after the dismiss reply")


if __name__ == "__main__":
    asyncio.run(main())
