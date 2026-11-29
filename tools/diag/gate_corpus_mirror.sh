#!/bin/bash
# gate_corpus_mirror.sh - tools/diag/corpus.sh, the one-way sync of the NAS
# corpus into its local mirror, and tools/diag/fixtures.sh, the sync of the
# test videos and samples, on throwaway directories (no NAS needed):
# first sync, no change, a changed and a removed file, path mapping; the
# guards: an empty or missing source leaves the mirror untouched (with
# --delete it would wipe it), a missing mirror disk creates nothing, a failed
# rsync reads the NAS; two syncs at once are serialized.
#   usage: tools/diag/gate_corpus_mirror.sh [workdir]
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/tools/diag/corpus.sh"
T="${1:-${W:-/usr/local/src/CLAUDE_TMP/TTCut-ng/corpus-mirror-gate}}/t"
P=0; F=0
ok()  { echo "PASS: $1"; P=$((P+1)); }
bad() { echo "FAIL: $1"; F=$((F+1)); }
fresh() { chmod -R u+w "${T:?}" 2>/dev/null; rm -rf "${T:?}"; mkdir -p "$T/nas/HD/rec" "$T/disk"; echo a > "$T/nas/HD/rec/00001.ts"; echo b > "$T/nas/x.txt"; }
run() { # $1 = commands after sourcing; prints stderr+stdout
  ( CORPUS_NAS="$NAS" CORPUS_MIRROR="$MIR"; . "$H"; eval "$1" ) 2>&1; }

fresh; NAS=$T/nas MIR=$T/disk/m
o=$(run 'corpus_sync; corpus_sync'); [ "$o" = "corpus: syncing 2 file(s) from the NAS ...
corpus: mirror synced, 2 file(s) changed" ] && cmp -s "$T/nas/x.txt" "$MIR/x.txt" && ok "first sync copies, second call silent" || bad "first sync: $o"
o=$(run 'corpus_sync'); [ "$o" = "corpus: mirror in sync" ] && ok "unchanged -> in sync" || bad "unchanged: $o"
echo changed > "$T/nas/x.txt"; touch -d '2020-01-01' "$T/nas/x.txt"
o=$(run 'corpus_sync'); [ "$(cat "$MIR/x.txt")" = changed ] && [[ "$o" == *"mirror synced"* ]] && ok "changed file synced" || bad "changed: $o"
rm "$T/nas/x.txt"; o=$(run 'corpus_sync'); [ ! -e "$MIR/x.txt" ] && [[ "$o" == *"mirror synced, 1 file(s)"* ]] && ok "file removed on NAS removed in mirror" || bad "delete: $o"
o=$(run 'corpus_path "$CORPUS_NAS/HD/rec/00001.ts"; corpus_path "$CORPUS_NAS/HD/missing.ts"; corpus_path /elsewhere/f.ts')
[ "$o" = "corpus: mirror in sync
$MIR/HD/rec/00001.ts
$NAS/HD/missing.ts
/elsewhere/f.ts" ] && ok "corpus_path mapping" || bad "mapping: $o"
o=$(run 'corpus_path "$CORPUS_NAS/HD/rec/"'); [[ "$o" == *"$MIR/HD/rec/" ]] && ok "directory path with slash mapped" || bad "dir: $o"

# empty source: mirror must stay
mv "$T/nas" "$T/nas.away"; mkdir "$T/nas"
o=$(run 'corpus_path "$CORPUS_NAS/HD/rec/00001.ts"'); [ -s "$MIR/HD/rec/00001.ts" ] && [ "$o" = "corpus: NAS not reachable, mirror used as is
$MIR/HD/rec/00001.ts" ] && ok "empty source: mirror untouched and used" || bad "empty source: $o"
rmdir "$T/nas"
o=$(run 'corpus_sync'); [ -s "$MIR/HD/rec/00001.ts" ] && [ "$o" = "corpus: NAS not reachable, mirror used as is" ] && ok "missing source: mirror untouched" || bad "missing source: $o"
mv "$T/nas.away" "$T/nas"

# mirror parent missing: no sync, NAS path, nothing created
MIR=$T/nodisk/m
o=$(run 'corpus_path "$CORPUS_NAS/HD/rec/00001.ts"'); [ ! -e "$T/nodisk" ] && [ "$o" = "corpus: $T/nodisk missing, reading the NAS
$NAS/HD/rec/00001.ts" ] && ok "missing parent: NAS path, nothing created" || bad "missing parent: $o"

# neither NAS nor mirror
MIR=$T/disk/none; mv "$T/nas" "$T/nas.away"
o=$(run 'corpus_path "$CORPUS_NAS/HD/rec/00001.ts"'); [ "$o" = "corpus: neither NAS nor mirror found
$NAS/HD/rec/00001.ts" ] && ok "neither: NAS path" || bad "neither: $o"
mv "$T/nas.away" "$T/nas"

# rsync fails (a source file unreadable, exit 23): NAS path
MIR=$T/disk/m; echo new > "$T/nas/new.txt"; chmod 000 "$T/nas/new.txt"
o=$(run 'corpus_path "$CORPUS_NAS/HD/rec/00001.ts"'); chmod 644 "$T/nas/new.txt"
[[ "$o" == *"sync failed (rsync exit "* ]] && [[ "$o" == *"
$NAS/HD/rec/00001.ts" ]] && ok "rsync failure: NAS path" || bad "rsync failure: $o"

# parallel: two syncs at once both succeed, mirror complete
dd if=/dev/urandom of="$T/nas/big.bin" bs=1M count=100 status=none
( run 'corpus_sync' > "$T/p1" ) & ( run 'corpus_sync' > "$T/p2" ) & wait
cmp -s "$T/nas/big.bin" "$MIR/big.bin" && ! grep -q failed "$T/p1" "$T/p2" && grep -q "in sync" "$T/p1" "$T/p2" && ok "parallel syncs serialized" || bad "parallel: $(cat "$T/p1" "$T/p2")"

# ---- tools/diag/fixtures.sh: local files are generated, so the sync keeps them
X="$ROOT/tools/diag/fixtures.sh"
# fx <commands> - after sourcing; N and L are the NAS and the local place
N="$T/fnas"; L="$T/disk/f x"   # the space is deliberate
fx() { env TTCUT_DEV_ENV=/dev/null TTCUT_FIXTURES="$L" TTCUT_FIXTURES_NAS="$N" bash -c '. "$1" || exit 9; eval "$2"' _ "$X" "$1" 2>&1; }
ffresh() { fresh; mkdir -p "$N/videos" "$N/samples"; echo v > "$N/videos/a.264"; echo s > "$N/samples/b.ac3"; }

ffresh; o=$(fx 'fixtures_sync'); rc=$?
[ $rc = 0 ] && [ "$(cat "$L/videos/a.264")" = v ] && [ "$(cat "$L/samples/b.ac3")" = s ] && [[ "$o" == *"fixtures: "*"2 file(s) changed"* ]] \
  && ok "fixtures: first sync copies" || bad "fixtures first sync (rc $rc): $o"
echo n > "$N/videos/new.264"; o=$(fx 'fixtures_sync'); [ "$(cat "$L/videos/new.264")" = n ] && ok "keep mode copies new files" || bad "keep new: $o"
echo "local and longer" > "$L/videos/a.264"; touch -d '+1 hour' "$L/videos/a.264"; echo mine > "$L/videos/own.264"
o=$(fx 'fixtures_sync'); [ "$(cat "$L/videos/a.264")" = "local and longer" ] && ok "newer local file survives" || bad "newer local: $o"
[ "$(cat "$L/videos/own.264")" = mine ] && ok "keep mode deletes nothing" || bad "keep deletes: $o"
echo "regenerated, NAS newer" > "$N/samples/b.ac3"; touch -d '+2 hours' "$N/samples/b.ac3"
o=$(fx 'fixtures_sync'); [ "$(cat "$L/samples/b.ac3")" = "regenerated, NAS newer" ] && ok "a newer NAS file replaces the local one" || bad "NAS newer: $o"

ffresh; fx 'fixtures_sync' > /dev/null; echo mine > "$L/videos/own.264"; echo "changed here" > "$L/samples/b.ac3"; touch "$L/videos/a.264"
o=$(fx 'fixtures_pending'); [ "$o" = "samples/b.ac3
videos/own.264" ] && ok "pending lists a missing and a changed file, not one with only another mtime" || bad "pending: $o"
echo "same size!!!" > "$L/samples/b.ac3"; echo "SAME SIZE!!!" > "$N/samples/b.ac3"; touch -d '2020-01-01' "$N/samples/b.ac3"
o=$(fx 'fixtures_pending'); [[ "$o" == *samples/b.ac3* ]] && ok "pending compares the content, not only the size" || bad "pending same size: $o"
o=$(fx 'fixtures_publish'); rc=$?
[ $rc = 0 ] && [ "$(cat "$N/videos/own.264")" = mine ] && [ "$(cat "$N/samples/b.ac3")" = "same size!!!" ] && [[ "$o" == *"videos/own.264"* ]] \
  && ok "publish copies what is pending" || bad "publish (rc $rc): $o"
o=$(fx 'fixtures_publish; fixtures_pending'); [ -z "$o" ] && ok "second publish is silent" || bad "second publish: $o"
echo newer > "$N/videos/own.264"; touch -d '+1 hour' "$N/videos/own.264"; o=$(fx 'fixtures_publish')
[ "$(cat "$N/videos/own.264")" = newer ] && ok "publish does not overwrite a newer NAS file" || bad "publish over newer: $o"
rm "$N/videos/a.264"; rm -f "$L/videos/own.264"; o=$(fx 'fixtures_publish'); [ -e "$N/videos/own.264" ] && [ -e "$N/videos/a.264" ] \
  && ok "publish deletes nothing on the NAS" || bad "publish deletes: $o"

# A generated file is out of date when its recipe changed, not when a checkout
# gave the recipe a new time: worktrees share the files.
echo out > "$L/videos/g.264"; G="$L/videos/g.264"
st() { fx "fixture_stale '$G' $1 && echo stale || echo current"; }
rm -f "$G"; [ "$(st r1)" = stale ] && ok "recipe: a missing file is out of date" || bad "recipe missing"
echo out > "$G"; [ "$(st r1)" = current ] && [ "$(st r1)" = current ] && ok "recipe: an existing file without a record is taken as current" || bad "recipe adopt"
[ "$(st r2)" = stale ] && [ "$(st r2)" = stale ] && [ "$(st r1)" = current ] && ok "recipe: another recipe makes it out of date, asking does not change that" || bad "recipe changed"
fx "fixture_made '$G' r2" > /dev/null; [ "$(st r2)" = current ] && [ "$(st r1)" = stale ] && ok "recipe: recorded after generating" || bad "recipe recorded"
: > "$G"; [ "$(st r2)" = stale ] && ok "recipe: an empty file is out of date" || bad "recipe empty"
echo out > "$G"; o=$(fx fixtures_pending); [[ "$o" == *"videos/.made-from/g.264"* ]] && ok "recipe: the record goes to the NAS with the file" || bad "recipe pending: $o"
touch "$L/videos/.made-from/g.264"; rm -rf "$L/videos/.made-from" "$G"

# the NAS share is mounted but the folder is empty or gone
echo k > "$L/videos/k.264"; mv "$N" "$N.away"
o=$(fx 'fixtures_sync; echo "rc $?"; fixtures_pending; echo "rc $?"'); [ -s "$L/videos/k.264" ] && [[ "$o" == *"fixtures: NAS not reachable"* ]] && ok "missing NAS folder: local files stay" || bad "missing NAS folder: $o"
find "$L" -type f -exec touch -d '-1 hour' {} +; now=$(date +%s); echo w > "$L/videos/written.264"; o=$(fx 'fixtures_publish '"$now"); rc=$?
[ $rc = 0 ] && [ "$o" = "fixtures: NAS not reachable, not copied:
  videos/written.264" ] && [ ! -e "$N" ] && ok "publish without NAS names what was written and creates nothing" || bad "publish without NAS (rc $rc): $o"
mv "$N.away" "$N"
NN=$N; N=""; o=$(fx 'fixtures_sync; fixtures_pending; fixtures_publish'); rc=$?; N=$NN
[ $rc = 0 ] && [ -z "$o" ] && ok "without TTCUT_FIXTURES_NAS nothing happens" || bad "NAS unset (rc $rc): $o"
LL=$L; L="$T/nodisk/f"; o=$(fx 'fixtures_sync'); rc=$?; [ $rc = 0 ] && [ ! -e "$T/nodisk" ] && [ -n "$o" ] && ok "missing disk: reported, nothing created" || bad "missing disk (rc $rc): $o"; L=$LL
# 192.0.2.1 is a test address nobody answers on; a hard NFS mount would hang
N=/net/192.0.2.1/x; t0=$SECONDS; o=$(timeout 30 env TTCUT_DEV_ENV=/dev/null TTCUT_FIXTURES="$L" TTCUT_FIXTURES_NAS="$N" bash -c '. "$1"; fixtures_sync; fixtures_pending; fixtures_publish' _ "$X" 2>&1); rc=$?
[ $rc = 0 ] && [ $((SECONDS-t0)) -le 10 ] && [[ "$o" == *"fixtures: NAS not reachable"*"not copied:"* ]] && ok "dead NAS host: reported within seconds" || bad "dead host (rc $rc, $((SECONDS-t0)) s): $o"
N=$NN; NAS=/net/192.0.2.1/x MIR=$T/disk/none; t0=$SECONDS; o=$(run 'corpus_sync')
[ $((SECONDS-t0)) -le 5 ] && [ "$o" = "corpus: neither NAS nor mirror found" ] && ok "dead NAS host: the corpus sync goes on too" || bad "corpus dead host ($((SECONDS-t0)) s): $o"

chmod -R u+w "${T:?}"; rm -rf "${T:?}"
echo "RESULT: $P passed, $F failed"; [ "$F" = 0 ]
