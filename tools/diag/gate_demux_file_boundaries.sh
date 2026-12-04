#!/bin/bash
# gate_demux_file_boundaries.sh - ttcut-demux on a generated recording split
# into VDR files (00001.ts, ...) the way VDR's size split does: inside an
# audio PES. Split points come from ts_split_points.py, a walk of its own.
#   whole  the unsplit TS - the reference
#   split  3 files, both cuts inside an audio PES: both boundaries read
#          through, every audio track byte-identical to whole, no gap entry
#   trunc  as split, the tail of the PES cut away at cut 2 (a VDR cut
#          joint): that boundary stays split, no track carries junk
#   wrap   a recording whose PTS wraps (2^33) between the two cuts, split
#          like split: read through, tracks byte-identical to its unsplit run
#   old    a ttcut-pts-analyze without --boundaries in PATH: the run stops
#   usage: tools/diag/gate_demux_file_boundaries.sh
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEMUX="$ROOT/tools/ttcut-demux/ttcut-demux"
SPLIT="$ROOT/tools/diag/ts_split_points.py"
AUDIOFIX="$ROOT/tools/ttcut-audiofix/ttcut-audiofix"
WORK="${W:-/usr/local/src/CLAUDE_TMP/TTCut-ng/demux-file-boundaries}/fb"
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK" || exit 1
export XDG_CACHE_HOME="$WORK/xdg"
REPO_PATH="$ROOT/tools/ttcut-pts-analyze:$ROOT/tools/ttcut-audiofix:$ROOT/tools/ttcut-ac3fix:$PATH"
PASS=0; FAIL=0
ok()  { echo "PASS: $1"; PASS=$((PASS+1)); }
bad() { echo "FAIL: $1"; FAIL=$((FAIL+1)); }
for t in "$AUDIOFIX" "$ROOT/tools/ttcut-pts-analyze/ttcut-pts-analyze"; do
    [ -x "$t" ] || { echo "FAIL: $t not built (cmake --build build)"; exit 1; }
done

NOISE="anoisesrc=r=48000:c=pink:a=0.3"
ffmpeg -v error -y -f lavfi -i "testsrc2=r=50:s=320x180" -f lavfi -i "$NOISE:seed=4" -f lavfi -i "$NOISE:seed=5" \
    -map 0:v -map 1:a -map 2:a -c:v libx264 -preset ultrafast -g 50 -bf 2 -b:v 2M \
    -c:a:0 ac3 -b:a:0 192k -c:a:1 mp2 -b:a:1 192k -ac 2 -t 12 -f mpegts whole.ts \
    || { echo "FAIL: ffmpeg could not build the recording"; exit 1; }

# The PTS wraps 6 s in (2^33 ticks = 95443.718 s); ffmpeg writes it modulo 2^33.
ffmpeg -v error -y -f lavfi -i "testsrc2=r=50:s=320x180" -f lavfi -i "$NOISE:seed=6" \
    -map 0:v -map 1:a -c:v libx264 -preset ultrafast -g 50 -bf 2 -b:v 2M \
    -c:a mp2 -b:a 192k -ac 2 -t 12 -output_ts_offset 95437.7 -f mpegts wrap.ts \
    || { echo "FAIL: ffmpeg could not build the wrapping recording"; exit 1; }

split3() {   # SRC DIR: three files cut inside an audio PES at 1/3 and 2/3; PID of cut 2 in $PID2
    local k1 k2
    read -r k1 _ k2 PID2 < <("$SPLIT" points "$1" 0.33 0.66 | tr '\n' ' ')
    mkdir -p "$2"
    head -c $(( k1 * 188 )) "$1" > "$2/00001.ts"
    tail -c +$(( k1 * 188 + 1 )) "$1" | head -c $(( (k2 - k1) * 188 )) > "$2/00002.ts"
    tail -c +$(( k2 * 188 + 1 )) "$1" > "$2/00003.ts"
    cat "$2"/0000?.ts | cmp -s - "$1" || { echo "FAIL: parts do not add up to $1"; exit 1; }
}
split3 wrap.ts rec-wrap
split3 whole.ts rec
mkdir -p rec-trunc; cp rec/00001.ts rec/00002.ts rec-trunc/; "$SPLIT" trunc rec/00003.ts rec-trunc/00003.ts "$PID2"

demux() {   # NAME INPUT [env assignments]: rc in $RC
    local name=$1 in=$2; shift 2; RC=0
    env PATH="$REPO_PATH" "$@" "$DEMUX" -e --no-subs -n t "$in" "out-$name/" > "demux-$name.log" 2>&1 || RC=$?
}
tracks() { ls "out-$1"/t_*.ac3 "out-$1"/t_*.mp2 2>/dev/null; }

demux whole whole.ts
[ "$RC" = 0 ] && ok "whole: demux exit 0" || { bad "whole: exit $RC: $(tail -1 demux-whole.log)"; echo "---- $PASS PASS, $FAIL FAIL"; exit 1; }

demux split rec/00001.ts
if [ "$RC" = 0 ]; then
    grep -q '2 of 2 file boundaries read through' demux-split.log && ok "split: both boundaries read through" \
        || bad "split: no '2 of 2' line: $(grep -i 'boundar' demux-split.log | head -3)"
    same=0; n=0
    for f in $(tracks whole); do n=$((n+1)); cmp -s "$f" "out-split/$(basename "$f")" && same=$((same+1)); done
    [ "$n" -gt 0 ] && [ "$same" = "$n" ] && ok "split: $n audio tracks byte-identical to whole" \
        || bad "split: $same of $n audio tracks identical to whole"
    grep -q '^audio_gap_frames=' out-split/t.info && bad "split: $(grep '^audio_gap_frames=' out-split/t.info)" \
        || ok "split: no audio_gap_frames"
else bad "split: exit $RC: $(tail -1 demux-split.log)"; fi

demux trunc rec-trunc/00001.ts
if [ "$RC" = 0 ]; then
    grep -q '1 of 2 file boundaries read through' demux-trunc.log && ok "trunc: only boundary 1 read through" \
        || bad "trunc: no '1 of 2' line: $(grep -i 'boundar' demux-trunc.log | head -3)"
    junk=""
    for f in $(tracks trunc); do
        out=$("$AUDIOFIX" -a "$f" 2>&1)
        grep -qx 'junk_regions=' <<< "$out" && grep -qx 'edge_junk_bytes=0' <<< "$out" && grep -qx 'dropped_frames=0' <<< "$out" \
            || junk="$junk $(basename "$f"): $(grep -E '^(junk_regions|edge_junk_bytes|dropped_frames)=' <<< "$out" | tr '\n' ' ')"
    done
    [ -z "$junk" ] && ok "trunc: no track carries junk" || bad "trunc:$junk"
else bad "trunc: exit $RC: $(tail -1 demux-trunc.log)"; fi

demux wrap-whole wrap.ts; RC1=$RC
demux wrap rec-wrap/00001.ts
if [ "$RC1" = 0 ] && [ "$RC" = 0 ]; then
    grep -q '2 of 2 file boundaries read through' demux-wrap.log && ok "wrap: both boundaries read through" \
        || bad "wrap: no '2 of 2' line: $(grep -i 'boundar' demux-wrap.log | head -3)"
    same=0; n=0
    for f in $(tracks wrap-whole); do n=$((n+1)); cmp -s "$f" "out-wrap/$(basename "$f")" && same=$((same+1)); done
    [ "$n" -gt 0 ] && [ "$same" = "$n" ] && ok "wrap: $n audio track(s) byte-identical to the unsplit run" \
        || bad "wrap: $same of $n audio tracks identical to the unsplit run"
else bad "wrap: exit $RC1 / $RC: $(tail -1 demux-wrap.log)"; fi

mkdir -p oldbin
cat > oldbin/ttcut-pts-analyze <<'EOF'
#!/bin/bash
echo "Usage: $0 [--verbose] <file.ts>" >&2
exit 2
EOF
chmod +x oldbin/ttcut-pts-analyze
RC=0; PATH="$WORK/oldbin:$REPO_PATH" "$DEMUX" -e --no-subs -n t rec/00001.ts out-old/ > demux-old.log 2>&1 || RC=$?
[ "$RC" != 0 ] && grep -q 'ttcut-pts-analyze' demux-old.log && [ ! -e out-old/t.info ] \
    && ok "old: run stops without --boundaries ($(grep -o 'ttcut-pts-analyze.*' demux-old.log | head -1 | cut -c1-70))" \
    || bad "old: exit $RC, .info $( [ -e out-old/t.info ] && echo written || echo absent )"

echo "---- $PASS PASS, $FAIL FAIL"
[ "$FAIL" = 0 ]
