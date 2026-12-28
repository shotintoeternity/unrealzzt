# Where the asset scripts find things, on the Linux pod or on Windows under
# Git Bash. Sets ASSETS (downloads and converted files), REPO, P (the
# project), EDITOR_CMD, BLENDER (fetched when missing), PY, and un7z.
# REPO and ASSETS can be set by the caller.
BLENDER_VERSION=4.2.3
case "$(uname -s)" in
MINGW* | MSYS*)
	REPO=${REPO:-C:/work/unrealzzt}
	ASSETS=${ASSETS:-C:/work/assets}
	PY="C:/Program Files/Python312/python.exe"
	for ue in "C:/Users/Administrator/Epic Games/UE_5.9" "C:/Program Files/Epic Games/UE_5.9"; do
		[ -d "$ue" ] && break
	done
	EDITOR_CMD="$ue/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
	BLENDER=$ASSETS/blender/blender.exe
	# Git Bash has no unzip; the scripts call it as unzip -oq FILE -d DIR.
	unzip() { "$PY" -c 'import sys,zipfile; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])' "$2" "$4"; }
	mkdir -p "$ASSETS"
	if [ ! -x "$BLENDER" ]; then
		# download.blender.org refuses some cloud addresses: a zip already put
		# here is used as it is.
		[ -s "$ASSETS/blender.zip" ] || curl -sfL -o "$ASSETS/blender.zip" https://download.blender.org/release/Blender4.2/blender-$BLENDER_VERSION-windows-x64.zip
		unzip -oq "$ASSETS/blender.zip" -d "$ASSETS"
		rm -rf "$ASSETS/blender"
		mv "$ASSETS/blender-$BLENDER_VERSION-windows-x64" "$ASSETS/blender"
	fi
	"$PY" -c 'import PIL, py7zr' 2>/dev/null || "$PY" -m pip install -q pillow py7zr
	un7z() { "$PY" -c 'import py7zr,sys; py7zr.SevenZipFile(sys.argv[1]).extractall(sys.argv[2])' "$1" "$2"; }
	;;
*)
	REPO=${REPO:-$HOME/work/unrealzzt}
	ASSETS=${ASSETS:-$HOME/work}
	PY=python3
	EDITOR_CMD=$HOME/UE_5.5/Engine/Binaries/Linux/UnrealEditor-Cmd
	BLENDER=$ASSETS/models/blender/blender
	if [ ! -x "$BLENDER" ]; then
		curl -sfL -o /tmp/blender.tar.xz https://download.blender.org/release/Blender4.2/blender-$BLENDER_VERSION-linux-x64.tar.xz
		mkdir -p "$ASSETS/models/blender" && tar -xJf /tmp/blender.tar.xz -C "$ASSETS/models/blender" --strip-components=1
	fi
	un7z() { 7z x -y -o"$2" "$1" > /dev/null; }
	;;
esac
P=$REPO/UnrealZZT
