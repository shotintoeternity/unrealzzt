#!/bin/sh
# Push the source and server bundles, then print presigned links (valid one
# day) for pod-setup.sh.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
. "$here/settings.sh"
"$here/push.sh" >&2
b=s3://$UNREALZZT_BUCKET/src
echo "$(aws s3 presign $b/unrealzzt.zip --expires-in 86400)"
echo "$(aws s3 presign $b/zzt-server-linux.zip --expires-in 86400)"
