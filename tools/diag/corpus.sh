# shellcheck shell=bash
# Sourced by the gate scripts that read the recording corpus: a local mirror
# of the NAS corpus, synced one way (NAS -> mirror) when a gate uses it.
# The NAS is an HDD over NFS; demux of a 7.5 GB recording took 124.6 s from
# it and 29.9 s from a local copy (2026-11-21).
#
#   corpus_sync          sync once per shell (call it in the gate's own shell,
#                        not inside $(...), or the result is not kept)
#   corpus_path <path>   the mirror path for a path under CORPUS_NAS when the
#                        sync succeeded and the mirror has it, else <path>
#
# Corpus lists and gates keep NAS paths; only corpus_path maps them.
CORPUS_NAS="${CORPUS_NAS:-/net/nase2021/Video/Sonstiges/TTCut-ng-Test-Files}"
CORPUS_MIRROR="${CORPUS_MIRROR:-/media/Daten/Video_Tmp/TTCut-ng-Test-Files}"
_corpus_state=""   # "" not synced yet, "mirror" read the mirror, "nas" read the NAS

# nas_up <path> - false when <path> lies on an autofs host (/net/<host>/...)
# that does not answer on the NFS port. The mounts are hard: touching the path
# of a host that is off would block.
nas_up() {
  local host
  case "$1" in
    /net/*/*) host=${1#/net/}; host=${host%%/*}
              timeout 2 bash -c ': < "/dev/tcp/$1/2049"' _ "$host" 2>/dev/null ;;
    *) return 0 ;;
  esac
}

# mirror_sync <nas> <mirror> <keep|delete> <label> - one-way sync, NAS to mirror.
# delete: the mirror becomes equal to the NAS. keep: nothing is deleted and a
# file that is newer in the mirror stays.
# Returns 0 done, 1 the mirror's parent is missing, 2 the NAS is not reachable
# or empty, 3 rsync failed (MIRROR_ERROR says how).
mirror_sync() {
  local nas=${1%/} mirror=${2%/} label=$4 plan out rc n lock opts=(-rlt --delete)
  [ "$3" = keep ] && opts=(-rlt -u -O)   # -O: generated files change directory times
  MIRROR_ERROR=""
  # Without the mirror's parent (disk not mounted) rsync would create the
  # mirror on whatever filesystem holds that path.
  [ -d "$(dirname "$mirror")" ] || return 1
  # An unmounted or empty source together with --delete would wipe the mirror.
  nas_up "$nas" && [ -n "$(find "$nas/" -type f -print -quit 2>/dev/null)" ] || return 2
  # One sync at a time: gates may run in parallel.
  exec {lock}>"$mirror.lock"
  flock "$lock"
  plan=$(rsync "${opts[@]}" -n -i "$nas/" "$mirror/" 2>&1) && rc=0 || rc=$?
  if [ "$rc" = 0 ]; then
    if [ -z "$plan" ]; then
      echo "$label: mirror in sync" >&2
    else
      # files to copy or delete; directory-only lines (times) are not counted
      n=$(printf '%s\n' "$plan" | grep -cE '^(\*deleting .*[^/]$|.f)') || true
      echo "$label: syncing $n file(s) from the NAS ..." >&2
      out=$(rsync "${opts[@]}" "$nas/" "$mirror/" 2>&1) || rc=$?
      [ "$rc" = 0 ] && echo "$label: mirror synced, $n file(s) changed" >&2
    fi
  else
    out=$plan
  fi
  flock -u "$lock"; exec {lock}>&-
  [ "$rc" = 0 ] && return 0
  MIRROR_ERROR="rsync exit $rc: $(printf '%s' "$out" | tail -1)"
  return 3
}

corpus_sync() {
  [ -n "$_corpus_state" ] && return 0
  _corpus_state=nas
  mirror_sync "$CORPUS_NAS" "$CORPUS_MIRROR" delete corpus
  case $? in
    0) _corpus_state=mirror ;;
    1) echo "corpus: $(dirname "${CORPUS_MIRROR%/}") missing, reading the NAS" >&2 ;;
    2) if [ -d "${CORPUS_MIRROR%/}" ]; then
         echo "corpus: NAS not reachable, mirror used as is" >&2; _corpus_state=mirror
       else
         echo "corpus: neither NAS nor mirror found" >&2
       fi ;;
    *) echo "corpus: sync failed ($MIRROR_ERROR), reading the NAS" >&2 ;;
  esac
  return 0
}

corpus_path() {
  local p=$1 nas=${CORPUS_NAS%/} rel
  corpus_sync
  case "$p" in
    "$nas"/*) rel=${p#"$nas"/} ;;
    *) printf '%s\n' "$p"; return 0 ;;
  esac
  if [ "$_corpus_state" = mirror ] && [ -e "${CORPUS_MIRROR%/}/$rel" ]; then
    printf '%s\n' "${CORPUS_MIRROR%/}/$rel"
  else
    printf '%s\n' "$p"
  fi
}
