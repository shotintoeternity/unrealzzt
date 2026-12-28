"""Compare this client with the protocol of the zztmmo server.

    python3 tools/parity.py check                     this repo against its copy of the contract
    python3 tools/parity.py check --live [REF]        and the copy against zztmmo's own
    python3 tools/parity.py sync [REF]                copy the contract from zztmmo at REF

REF is a zztmmo commit or branch, dev by default. zztmmo is found at
$ZZTMMO, or beside this repository.

zztmmo writes its protocol to fixtures/protocol: contract.json lists every
message, event, field and route, and the other files are sample frames. The
copy is UnrealZZT/Tests/Contract, which the UnrealZZT.Contract automation
tests parse. PARITY.md says, for each name in the contract, whether this
client has it. The check fails when the contract has a name PARITY.md does
not list, or when PARITY.md and the source disagree. It needs no Unreal.
"""
import json, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COPY = os.path.join(ROOT, "UnrealZZT", "Tests", "Contract")
SOURCE = os.path.join(ROOT, "UnrealZZT", "Source", "UnrealZZT")
ZZTMMO = os.environ.get("ZZTMMO", os.path.join(os.path.dirname(ROOT), "zztmmo"))
FIXTURES = "fixtures/protocol"
STATUSES = ("yes", "not yet", "not needed")


def git(*args):
    return subprocess.run(["git", "-C", ZZTMMO, *args], check=True, stdout=subprocess.PIPE).stdout


def theirs(ref):
    names = git("ls-tree", "--name-only", ref, FIXTURES + "/").decode().split()
    if not names:
        sys.exit("zztmmo at %s has no %s" % (ref, FIXTURES))
    return {os.path.basename(n): git("show", "%s:%s" % (ref, n)) for n in names}


def ours():
    out = {}
    for name in os.listdir(COPY):
        if name.endswith(".json"):
            with open(os.path.join(COPY, name), "rb") as f:
                out[name] = f.read()
    return out


def sync(ref):
    files = theirs(ref)
    os.makedirs(COPY, exist_ok=True)
    for name in ours():
        if name not in files:
            os.remove(os.path.join(COPY, name))
    for name, data in files.items():
        with open(os.path.join(COPY, name), "wb") as f:
            f.write(data)
    commit = git("rev-parse", "--short", ref).decode().strip()
    with open(os.path.join(COPY, "SOURCE"), "w") as f:
        f.write("zztmmo %s\n" % commit)
    print("copied %d files from zztmmo %s" % (len(files), commit))


def read(*parts):
    with open(os.path.join(SOURCE, *parts), encoding="utf-8") as f:
        return f.read()


def contract_names(contract):
    """(kind, name) for everything PARITY.md must list."""
    for kind, key in (("message", "messages"), ("event", "events"), ("world event", "worldEvents"), ("route", "routes")):
        for name in contract[key]:
            yield kind, name
    for group, names in sorted(contract["fields"].items()):
        for name in names:
            yield "field", group + "." + name


def listed():
    rows = {}
    with open(os.path.join(ROOT, "PARITY.md"), encoding="utf-8") as f:
        for line in f:
            cells = [c.strip().strip("`") for c in line.strip().strip("|").split("|")]
            if line.startswith("| ") and len(cells) == 4 and cells[2] in STATUSES:
                rows[(cells[0], cells[1])] = (cells[2], cells[3])
    return rows


def present(kind, name, code, protocol):
    """Whether the source names it. A field is looked for in the parser only,
    where its name is a string literal; short names shared by several
    messages can hide a missing one, which the automation tests cover."""
    if kind == "field":
        return '"%s"' % name.split(".")[1] in protocol
    if kind == "route":
        return re.search(re.escape(name.rstrip("/")) + r'(?![a-z/])', code) is not None
    return '"%s"' % name in code


def check(live):
    problems = []
    copy = ours()
    contract = json.loads(copy["contract.json"])
    if live:
        now = theirs(live)
        for name in sorted(set(now) | set(copy)):
            if now.get(name) != copy.get(name):
                problems.append("%s differs from zztmmo %s: run tools/parity.py sync" % (name, live))
        contract = json.loads(now["contract.json"])

    code = ""
    for folder in ("Private", "Public"):
        for name in sorted(os.listdir(os.path.join(SOURCE, folder))):
            if name.endswith((".cpp", ".h")):
                text = read(folder, name)
                # A name in a comment is not support for it.
                code += re.sub(r"^\s*//.*$", "", text, flags=re.M)
    protocol = re.sub(r"^\s*//.*$", "", read("Private", "ZztProtocol.cpp"), flags=re.M)
    header = read("Public", "ZztProtocol.h")

    rows = listed()
    names = list(contract_names(contract))
    for key in names:
        if key not in rows:
            problems.append("%s %s is not in PARITY.md" % key)
            continue
        status, has = rows[key][0], present(*key, code, protocol)
        if status == "yes" and not has:
            problems.append("PARITY.md says yes to %s %s, but the source never names it" % key)
        if status == "not yet" and has and key[0] != "field":
            problems.append("PARITY.md says not yet to %s %s, but the source names it" % key)
    for key in rows:
        if key not in names:
            problems.append("PARITY.md lists %s %s, which the contract does not have" % key)

    def constant(name):
        found = re.search(r"constexpr \w+ %s = ([0-9.]+)f?;" % name, header)
        return float(found.group(1)) if found else None

    for name, want in (("ProtocolVersion", contract["protocolVersion"]), ("BoardWidth", contract["boardWidth"]),
                       ("BoardHeight", contract["boardHeight"]), ("TickSeconds", contract["tickMs"] / 1000)):
        if constant(name) != want:
            problems.append("%s is %s, the server's is %s" % (name, constant(name), want))
    elements = {k[2:].replace("_", "").lower(): v for k, v in contract["elements"].items()}
    body = re.search(r"enum EElement : uint8\s*{(.*?)}", header, re.S).group(1)
    for name, value in re.findall(r"(\w+) = (\d+)", body):
        if elements.get(name.lower()) != int(value):
            problems.append("element %s is %s, the server's is %s" % (name, value, elements.get(name.lower())))
    masks = {n.lower(): 1 << int(b) for n, b in re.findall(r"Mask(\w+) = 1 << (\d)", header)}
    if masks != contract["keymask"]:
        problems.append("the keymask is %s, the server's is %s" % (masks, contract["keymask"]))

    for problem in problems:
        print("PROBLEM " + problem)
    count = {s: sum(1 for key in names if rows.get(key, ("",))[0] == s) for s in STATUSES}
    print("%d names in the contract: %s" % (len(names), ", ".join("%d %s" % (count[s], s) for s in STATUSES)))
    return 1 if problems else 0


if __name__ == "__main__":
    args = sys.argv[1:]
    if args[:1] == ["sync"] and len(args) <= 2:
        sync(args[1] if len(args) > 1 else "dev")
    elif args[:1] == ["check"] and (len(args) == 1 or args[1] == "--live" and len(args) <= 3):
        sys.exit(check(None if len(args) == 1 else args[2] if len(args) > 2 else "dev"))
    else:
        sys.exit(__doc__)
