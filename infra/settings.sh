# Account settings for the scripts here, read from infra/local.env, which is
# not tracked. Copy infra/local.env.example to make one. The caller sets $here
# to any directory inside the repository.
settings_file=$(git -C "$here" rev-parse --show-toplevel)/infra/local.env
[ -f "$settings_file" ] || { echo "missing $settings_file: copy infra/local.env.example and fill it in" >&2; exit 2; }
. "$settings_file"
