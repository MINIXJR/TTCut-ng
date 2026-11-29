# shellcheck shell=bash
# Sourced. Test videos and samples: the working copy is $TTCUT_FIXTURES, the
# original $TTCUT_FIXTURES_NAS (tools/paths.sh). Unlike the corpus they are
# generated here, so the sync deletes nothing and keeps newer local files, and
# what was generated has to be published to the NAS. Without
# TTCUT_FIXTURES_NAS all three functions do nothing. None of them fails: a NAS
# that is off must not stop a test run.
#
#   fixtures_sync             NAS -> working copy
#   fixtures_pending          the files the NAS lacks or has in an older version
#   fixtures_publish [since]  working copy -> NAS, exactly the pending files;
#                             when the NAS is off it names the files (only
#                             those written since the epoch second <since>,
#                             when given)
#   fixture_stale <file> <recipe>  true when <file> is missing, empty or was
#                             made by another recipe (any text, usually a
#                             checksum of what generates it)
#   fixture_made <file> <recipe>   records the recipe after generating
# Not by time: every worktree shares the files, and a checkout gives a script
# a new time without changing it. A file without a record counts as current.
_fixtures_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=../paths.sh
. "$_fixtures_dir/../paths.sh"
# shellcheck source=corpus.sh
. "$_fixtures_dir/corpus.sh"

_fixtures_on() { [ -n "$TTCUT_FIXTURES" ] && [ -n "$TTCUT_FIXTURES_NAS" ]; }
_fixtures_up() { nas_up "$TTCUT_FIXTURES_NAS" && [ -d "$TTCUT_FIXTURES_NAS" ]; }

_fixture_record() { printf '%s/.made-from/%s\n' "$(dirname "$1")" "$(basename "$1")"; }
fixture_made() {
  local r; r=$(_fixture_record "$1")
  mkdir -p "$(dirname "$r")" && printf '%s\n' "$2" > "$r"
}
fixture_stale() {
  local r; r=$(_fixture_record "$1")
  [ -s "$1" ] || return 0
  if [ ! -e "$r" ]; then fixture_made "$1" "$2"; return 1; fi
  [ "$(cat "$r")" != "$2" ]
}

fixtures_sync() {
  local rc=0
  _fixtures_on || return 0
  mirror_sync "$TTCUT_FIXTURES_NAS" "$TTCUT_FIXTURES" keep fixtures || rc=$?
  case $rc in
    1) echo "fixtures: $(dirname "${TTCUT_FIXTURES%/}") missing, not synced" >&2 ;;
    2) echo "fixtures: NAS not reachable, not synced" >&2 ;;
    3) echo "fixtures: sync failed ($MIRROR_ERROR)" >&2 ;;
  esac
  return 0
}

fixtures_pending() {
  local rel size time n
  _fixtures_on && [ -d "$TTCUT_FIXTURES" ] && _fixtures_up || return 0
  while IFS=$'\t' read -r rel size time; do
    n="${TTCUT_FIXTURES_NAS%/}/$rel"
    if [ ! -e "$n" ]; then
      printf '%s\n' "$rel"
    elif [ "$(stat -c '%s %Y' "$n")" != "$size ${time%.*}" ] && [ "${time%.*}" -ge "$(stat -c %Y "$n")" ]; then
      cmp -s "$TTCUT_FIXTURES/$rel" "$n" || printf '%s\n' "$rel"
    fi
  done < <(find "$TTCUT_FIXTURES/" -type f -printf '%P\t%s\t%T@\n' | LC_ALL=C sort)
}

fixtures_publish() {
  local list out rc=0
  _fixtures_on && [ -d "$TTCUT_FIXTURES" ] || return 0
  if ! _fixtures_up; then
    echo "fixtures: NAS not reachable, not copied:"
    find "$TTCUT_FIXTURES/" -type f ${1:+-newermt "@$1"} -printf '  %P\n' | LC_ALL=C sort
    return 0
  fi
  list=$(fixtures_pending)
  [ -n "$list" ] || return 0
  out=$(printf '%s\n' "$list" | rsync -ltu -O --files-from=- "$TTCUT_FIXTURES/" "$TTCUT_FIXTURES_NAS/" 2>&1) || rc=$?
  if [ "$rc" = 0 ]; then
    echo "fixtures: copied to the NAS:"
  else
    echo "fixtures: copying to the NAS failed (rsync exit $rc: $(printf '%s' "$out" | tail -1)), files:"
  fi
  printf '%s\n' "$list" | sed 's/^/  /'
}
