#!/bin/sh
# Put the source tree (committed files plus uncommitted edits to tracked
# files) and the Windows server bundle in the handoff bucket, where the
# workstation's first boot and remote-build.sh pick them up.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
bucket=s3://unrealzzt-handoff-EXAMPLE
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$root"
tree=$(git stash create || true)
git archive --format=zip -o "$tmp/unrealzzt.zip" "${tree:-HEAD}"
aws s3 cp --quiet "$tmp/unrealzzt.zip" "$bucket/src/unrealzzt.zip"
echo "pushed source ($(git rev-parse --short HEAD)$( [ -n "$tree" ] && echo ' + uncommitted edits'))"
if [ -d dist/zzt-server-windows ]; then
  (cd dist/zzt-server-windows && zip -qr "$tmp/server.zip" .)
  aws s3 cp --quiet "$tmp/server.zip" "$bucket/src/zzt-server-windows.zip"
  echo "pushed server bundle"
fi
