#!/bin/sh
# Put the source tree (committed files plus uncommitted edits to tracked
# files) and the Windows server bundle in the handoff bucket, where the
# workstation's first boot and remote-build.sh pick them up.
# UNREALZZT_PUSH=source leaves the server bundles out.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
here=$root/infra
. "$here/settings.sh"
bucket=s3://$UNREALZZT_BUCKET
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$root"
tree=$(git stash create || true)
git archive --format=zip -o "$tmp/unrealzzt.zip" "${tree:-HEAD}"
aws s3 cp --quiet "$tmp/unrealzzt.zip" "$bucket/src/unrealzzt.zip"
echo "pushed source ($(git rev-parse --short HEAD)$( [ -n "$tree" ] && echo ' + uncommitted edits'))"
[ "${UNREALZZT_PUSH:-all}" = source ] && exit 0
for os in windows linux; do
  [ -d "dist/zzt-server-$os" ] || continue
  rm -f "$tmp/server.zip"
  (cd "dist/zzt-server-$os" && zip -qr "$tmp/server.zip" .)
  aws s3 cp --quiet "$tmp/server.zip" "$bucket/src/zzt-server-$os.zip"
  echo "pushed $os server bundle"
done
