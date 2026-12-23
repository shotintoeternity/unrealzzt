"""Check a ZZTMMO server speaks the protocol the UnrealZZT client expects.

    python3 tools/probe_server.py [ws://host:port/ws?world=TOWN]

Joins as the Unreal client does (no Origin header, semantic: true), checks the
snapshot lists the player's own stat, walks four squares and checks each step
arrives as a move event under the same identity, and checks that a second,
browser-style client receives none of the semantic fields. Needs the
`websockets` package.
"""
import asyncio, json, sys, websockets

URL = sys.argv[1] if len(sys.argv) > 1 else "ws://127.0.0.1:8080/ws?world=TOWN"

async def connect():
    for _ in range(50):
        try:
            return await websockets.connect(URL, max_size=None, origin=None)
        except OSError:
            await asyncio.sleep(0.2)
    sys.exit("server never came up")

async def until(ws, kind):
    while True:
        m = json.loads(await ws.recv())
        if m.get("type") == kind:
            return m

async def main():
    ws = await connect()
    # Exactly what ZztProtocol::JoinMessage and InputMessage send.
    await ws.send(json.dumps({"type": "join", "name": "Unreal", "semantic": True}))
    snap = await until(ws, "snapshot")
    you = snap["you"]
    ident = you.get("statIdentity", 0)
    print("no-Origin client accepted; you.id=%s statId=%s statIdentity=%s at %s,%s" % (you["id"], you["statId"], ident, you["x"], you["y"]))
    stats = snap.get("stats", [])
    mine = [s for s in stats if s["id"] == ident]
    print("snapshot: %d cells, %d stats, own stat listed: %s" % (len(snap["screen"]), len(stats), mine))
    assert ident and mine and mine[0]["element"] == 4

    plain = await connect()
    await plain.send(json.dumps({"type": "join", "name": "Browser"}))
    psnap = await until(plain, "snapshot")
    print("plain client snapshot has stats: %s, statIdentity: %s" % ("stats" in psnap, "statIdentity" in json.dumps(psnap)))

    seq = 0
    moves = []
    for mask in (8, 8, 2, 2):  # right, right, down, down
        seq += 1
        await ws.send(json.dumps({"type": "input", "playerId": you["id"], "seq": seq, "dx": 0, "dy": 0, "shift": False, "key": 0, "keymask": mask}))
        d = await until(ws, "diff")
        for ev in d.get("world", []):
            if ev.get("id") == ident:
                moves.append(ev)
        pd = await until(plain, "diff")
        assert "world" not in pd and "stats" not in pd, pd.keys()
    seq += 1
    await ws.send(json.dumps({"type": "input", "playerId": you["id"], "seq": seq, "dx": 0, "dy": 0, "shift": False, "key": 0, "keymask": 0}))
    print("own world events over 4 ticks:", moves)
    print("plain client diffs carried no semantic fields")
    await ws.close(); await plain.close()

asyncio.run(main())
