#!/bin/bash
# Fetch the free nature models and surface textures of the true photoreal
# look (Poly Haven, CC0; see CREDITS.md), and import them into /Game/Free,
# where the game finds them. They are not kept in git.
#
# Models come as glTF, often several variants side by side; each variant used
# is named asset:node, and Blender joins its meshes and writes it as FBX;
# their textures are imported beside it, and a leaf material's colour and its
# separate alpha map are joined into one PNG first, since the glTF's JPEG
# colour has no alpha.
set -eu
REPO=${1:-$HOME/work/unrealzzt}
P=$REPO/UnrealZZT
F=$HOME/work/free
mkdir -p $F/src $F/out
API=https://api.polyhaven.com

VARIANTS="shrub_02:shrub_02_a fir_sapling:fir_sapling_a fir_sapling:fir_sapling_b fir_sapling:fir_sapling_c
	boulder_01:boulder_01 rock_07:rock_07 stone_01:stone_01 pine_sapling_small:pine_sapling_small_a"
MODELS=$(for v in $VARIANTS; do echo ${v%%:*}; done | sort -u)
TEXTURES="castle_brick_02_white castle_brick_07 castle_wall_varriation castle_wall_slates cobblestone_floor_08 floor_tiles_02 leafy_grass brown_planks_05 metal_plate"

fetch() { [ -s "$2" ] || curl -sfL -o "$2" "$1"; }

for t in $TEXTURES; do
	mkdir -p $F/out/textures
	curl -sf $API/files/$t > $F/src/$t.json
	for map in Diffuse nor_dx arm; do
		url=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))[sys.argv[2]]["2k"]["jpg"]["url"])' $F/src/$t.json $map)
		fetch "$url" "$F/out/textures/$(basename "$url")"
	done
done

for m in $MODELS; do
	d=$F/src/$m
	mkdir -p $d/textures
	curl -sf $API/files/$m > $d/files.json
	python3 - "$d" "$m" <<'PYEOF'
import json, os, sys, urllib.request
d, asset = sys.argv[1], sys.argv[2]
files = json.load(open(os.path.join(d, "files.json")))
g = files["gltf"]["1k"]["gltf"]
def get(url, path):
    if not os.path.exists(path) or os.path.getsize(path) == 0:
        urllib.request.urlretrieve(url, path)
get(g["url"], os.path.join(d, asset + ".gltf"))
for rel, inc in g["include"].items():
    get(inc["url"], os.path.join(d, rel))
# The alpha maps of the leaf materials: "Alpha" for a model of one material,
# "<part>_alpha" for a part of one with several.
for key, sizes in files.items():
    if key == "Alpha" or key.endswith("_alpha"):
        part = "" if key == "Alpha" else key[: -len("_alpha")]
        get(sizes["1k"]["png"]["url"], os.path.join(d, "textures", "%s_%salpha.png" % (asset, part + "_" if part else "")))
PYEOF
done

# Each model's materials, with the textures each uses, for the importer.
python3 - "$F" $MODELS <<'PYEOF'
import json, os, shutil, sys
from PIL import Image
F, models = sys.argv[1], sys.argv[2:]
out = {}
for asset in models:
    d = os.path.join(F, "src", asset)
    g = json.load(open(os.path.join(d, asset + ".gltf")))
    dest = os.path.join(F, "out", "models", asset)
    os.makedirs(dest, exist_ok=True)
    def image(index):
        return os.path.join(d, g["images"][g["textures"][index]["source"]]["uri"])
    mats = {}
    for m in g["materials"]:
        name = m["name"]
        pbr = m.get("pbrMetallicRoughness", {})
        base = image(pbr["baseColorTexture"]["index"])
        entry = {"normal_gl": None, "arm": None, "masked": False}
        part = name[len(asset) + 1:] if name.startswith(asset + "_") else ""
        alpha = os.path.join(d, "textures", "%s_%salpha.png" % (asset, part + "_" if part else ""))
        # A material with an alpha map is cut out by it, whatever the glTF's
        # alphaMode says: some leaf materials are marked opaque.
        if os.path.exists(alpha):
            entry["masked"] = True
            rgba = Image.open(base).convert("RGB")
            a = Image.open(alpha).convert("L").resize(rgba.size)
            rgba.putalpha(a)
            target = os.path.join(dest, name + "_diff.png")
            rgba.save(target)
            entry["base"] = target
        else:
            entry["base"] = shutil.copy(base, os.path.join(dest, name + "_diff" + os.path.splitext(base)[1]))
        if "normalTexture" in m:
            entry["normal_gl"] = shutil.copy(image(m["normalTexture"]["index"]), os.path.join(dest, name + "_nor_gl.jpg"))
        if "metallicRoughnessTexture" in pbr:
            entry["arm"] = shutil.copy(image(pbr["metallicRoughnessTexture"]["index"]), os.path.join(dest, name + "_arm.jpg"))
        mats[name] = entry
    out[asset] = mats
json.dump(out, open(os.path.join(F, "out", "models.json"), "w"), indent=1)
PYEOF

# One mesh per model, its parts joined, written as FBX.
B=$HOME/work/models/blender/blender
if [ ! -x $B ]; then
	curl -sfL -o /tmp/blender.tar.xz https://download.blender.org/release/Blender4.2/blender-4.2.3-linux-x64.tar.xz
	mkdir -p $HOME/work/models/blender && tar -xJf /tmp/blender.tar.xz -C $HOME/work/models/blender --strip-components=1
fi
for v in $VARIANTS; do
	m=${v%%:*}; n=${v#*:}
	[ -s $F/out/models/$m/$n.fbx ] || $B -b --python $REPO/tools/gltf_to_fbx.py -- "$F/src/$m/$m.gltf" "$F/out/models/$m/$n.fbx" $n > $F/out/$n-blender.log 2>&1
done

$HOME/UE_5.5/Engine/Binaries/Linux/UnrealEditor-Cmd $P/UnrealZZT.uproject -run=pythonscript \
	-script="$REPO/tools/import_free.py $F/out" -unattended -nullrhi -nosplash -stdout > $F/import.log 2>&1 || true
grep -E "ZZT:|Error" $F/import.log | tail -40
ls $P/Content/Free/Models $P/Content/Free/Textures | head -80
