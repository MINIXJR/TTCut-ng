#!/bin/bash
# dev-links.sh - creates the links of this source tree (or worktree) to the
# places tools/paths.sh and ~/.ttcut-ng define:
#   build             -> $TTCUT_WORK/build-<name of the tree>
#   docs/superpowers  -> ~/.ttcut-ng/docs/superpowers   (when that exists)
#   docs/plans        -> ~/.ttcut-ng/docs/plans         (when that exists)
# Run it once per tree, and again after "rm -rf build". It never replaces
# anything: a directory, a file or a link to another place is reported and the
# exit code is 1.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# shellcheck source=tools/paths.sh
. "$ROOT/tools/paths.sh"
rc=0

# link <name below the tree> <target>
link() {
  local name="$ROOT/$1" target=$2
  if [ -L "$name" ] && [ "$(readlink "$name")" = "$target" ]; then return 0; fi
  if [ -L "$name" ] || [ -e "$name" ]; then
    echo "dev-links: $name is in the way (wanted: a link to $target); nothing changed" >&2
    rc=1; return 1
  fi
  ln -s "$target" "$name" && echo "dev-links: $1 -> $target" || { rc=1; return 1; }
}

if [ -z "$TTCUT_WORK" ]; then
  echo "dev-links: TTCUT_WORK is not set ($TTCUT_DEV_ENV), build stays in the tree"
else
  target="$TTCUT_WORK/build-$(basename "$ROOT")"
  if link build "$target"; then mkdir -p "$target" || rc=1; fi
fi
for d in superpowers plans; do
  [ -d "$HOME/.ttcut-ng/docs/$d" ] && link "docs/$d" "$HOME/.ttcut-ng/docs/$d"
done
exit $rc
