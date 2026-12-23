#!/bin/sh
# Build a Windows ZZTMMO server for the workstation from zztmmo's
# unreal-protocol branch (the only branch that sends the semantic fields).
# Uses a temporary git worktree, so the zztmmo checkout is left alone.
#
#   infra/build-server-bundle.sh [path-to-zztmmo] [branch]
#   UNREALZZT_OS=linux infra/build-server-bundle.sh    for a Linux GPU pod
#
# Output: dist/zzt-server-windows/ with zzt-server.exe, the worlds, the help
# files, the browser client and run-server.cmd; or dist/zzt-server-linux/
# with zzt-server and run-server.sh. push.sh carries either to the box.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
zztmmo=${1:-$HOME/ai/zztmmo}
branch=${2:-unreal-protocol}
os=${UNREALZZT_OS:-windows}
out="$here/dist/zzt-server-$os"
tree=$(mktemp -d "${TMPDIR:-/tmp}/zzt-bundle.XXXXXX")

cleanup() {
	git -C "$zztmmo" worktree remove --force "$tree" >/dev/null 2>&1 || true
	rm -rf "$tree"
}
trap cleanup EXIT

git -C "$zztmmo" worktree add --detach "$tree" "$branch" >/dev/null
commit=$(git -C "$tree" rev-parse --short HEAD)

rm -rf "$out"
mkdir -p "$out/help" "$out/web"
exe=zzt-server; [ "$os" = windows ] && exe=zzt-server.exe
(cd "$tree/engine" && GOOS=$os GOARCH=amd64 CGO_ENABLED=0 go build -o "$out/$exe" ./cmd/zzt-server)
# Worlds, help files and the built browser client are not tracked in git, so
# they come from the zztmmo checkout (the branch changes none of them). The
# server loads its starting world from the working directory, so the worlds
# sit at the top of the bundle, as on the production host.
cp "$zztmmo"/engine/*.ZZT "$out/"
cp "$zztmmo"/engine/*.HLP "$out/help/"
if [ -d "$zztmmo/engine/web/dist" ]; then
	cp -R "$zztmmo/engine/web/dist/." "$out/web/"
fi

if [ "$os" = linux ]; then
	cat > "$out/run-server.sh" <<EOF
#!/bin/sh
# ZZTMMO server from branch $branch at $commit, for the UnrealZZT client.
cd "\$(dirname "\$0")"
exec ./zzt-server -addr "\${ZZT_ADDR:-127.0.0.1:8080}" -world TOWN -worlds . -help help -web web -saves "" -autosave 0
EOF
	chmod +x "$out/run-server.sh" "$out/zzt-server"
else
cat > "$out/run-server.cmd" <<EOF
@echo off
rem ZZTMMO server from branch $branch at $commit, for the UnrealZZT client.
cd /d %~dp0
zzt-server.exe -addr 127.0.0.1:8080 -world TOWN -worlds . -help help -web web -saves "" -autosave 0
EOF
fi

echo "$out (branch $branch at $commit)"
