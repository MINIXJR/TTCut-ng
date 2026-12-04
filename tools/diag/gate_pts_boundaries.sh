#!/bin/bash
# gate_pts_boundaries.sh - ttcut-pts-analyze --boundaries on generated
# recordings split the way VDR's size split does (no material needed).
# Split points inside an audio PES come from ts_split_points.py, a walk of
# its own. Cases:
#   split  3 parts, both cuts inside an audio PES      -> both join=1
#   trunc  as split, the PES tail cut away at cut 2    -> 1 join, 2 split
#   video  a TS without audio, cut in the middle       -> join=0, nothing judged
#   ps     an MPEG program stream (old VDR .vdr files) -> join=0, exit 0
#   one    a single file                               -> exit 2
#   help   --help names the mode
#   usage: tools/diag/gate_pts_boundaries.sh
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PTS="$ROOT/tools/ttcut-pts-analyze/ttcut-pts-analyze"
SPLIT="$ROOT/tools/diag/ts_split_points.py"
WORK="${W:-/usr/local/src/CLAUDE_TMP/TTCut-ng/pts-boundaries}/b"
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK" || exit 1
export XDG_CACHE_HOME="$WORK/xdg"
PASS=0; FAIL=0
ok()  { echo "PASS: $1"; PASS=$((PASS+1)); }
bad() { echo "FAIL: $1"; FAIL=$((FAIL+1)); }
[ -x "$PTS" ] || { echo "FAIL: ttcut-pts-analyze not built (cmake --build build --target ttcut-pts-analyze)"; exit 1; }

ffmpeg -v error -y -f lavfi -i testsrc2=s=320x240:r=25 -f lavfi -i sine=f=440:r=48000 -t 2 \
    -c:v libx264 -g 25 -c:a mp2 -b:a 192k -f mpegts a.ts || { echo "FAIL: encode a.ts"; exit 1; }
ffmpeg -v error -y -f lavfi -i testsrc2=s=320x240:r=25 -t 2 -c:v libx264 -g 25 -an -f mpegts v.ts \
    || { echo "FAIL: encode v.ts"; exit 1; }
ffmpeg -v error -y -f lavfi -i testsrc2=s=320x240:r=25 -f lavfi -i sine=f=440:r=48000 -t 2 \
    -c:v mpeg2video -c:a mp2 -f mpeg ps.mpg || { echo "FAIL: encode ps.mpg"; exit 1; }

# part FILE FROM_PKT TO_PKT OUT: packets [FROM, TO) of FILE (TO empty = to the end)
part() {
    if [ -n "$3" ]; then tail -c +$(( $2 * 188 + 1 )) "$1" | head -c $(( ($3 - $2) * 188 )) > "$4"
    else tail -c +$(( $2 * 188 + 1 )) "$1" > "$4"; fi
}
line() { grep "^boundary=$2 " "$1"; }   # LOG N

# split
read -r K1 PID1 K2 PID2 < <("$SPLIT" points a.ts 0.33 0.66 | tr '\n' ' ')
mkdir -p split; part a.ts 0 "$K1" split/00001.ts; part a.ts "$K1" "$K2" split/00002.ts; part a.ts "$K2" "" split/00003.ts
cat split/0000?.ts | cmp -s - a.ts || bad "split: parts do not add up to a.ts"
rc=0; "$PTS" --boundaries split/00001.ts split/00002.ts split/00003.ts > split.out 2> split.err || rc=$?
if [ "$rc" = 0 ] && line split.out 1 | grep -q 'join=1 continued=[1-9][0-9]* mismatch=0' \
                 && line split.out 2 | grep -q 'join=1 continued=[1-9][0-9]* mismatch=0'; then
    ok "split: both boundaries joined ($(tr '\n' ' ' < split.out))"
else bad "split: rc=$rc $(tr '\n' ' ' < split.out) $(head -2 split.err)"; fi

# trunc: the third part loses the tail of the PES split at cut 2
mkdir -p trunc; cp split/00001.ts split/00002.ts trunc/
"$SPLIT" trunc split/00003.ts trunc/00003.ts "$PID2"
rc=0; "$PTS" --boundaries trunc/00001.ts trunc/00002.ts trunc/00003.ts > trunc.out 2> trunc.err || rc=$?
if [ "$rc" = 0 ] && line trunc.out 1 | grep -q 'join=1' && line trunc.out 2 | grep -q 'join=0 continued=[0-9]* mismatch=[1-9]'; then
    ok "trunc: cut PES keeps boundary 2 split ($(tr '\n' ' ' < trunc.out))"
else bad "trunc: rc=$rc $(tr '\n' ' ' < trunc.out) $(head -2 trunc.err)"; fi

# video
N=$(( $(stat -c %s v.ts) / 188 / 2 ))
mkdir -p video; part v.ts 0 "$N" video/00001.ts; part v.ts "$N" "" video/00002.ts
rc=0; "$PTS" --boundaries video/00001.ts video/00002.ts > video.out 2> video.err || rc=$?
[ "$rc" = 0 ] && line video.out 1 | grep -q 'join=0 continued=0 mismatch=0' \
    && ok "video: nothing judged, split ($(cat video.out))" || bad "video: rc=$rc $(cat video.out) $(head -2 video.err)"

# ps
H=$(( $(stat -c %s ps.mpg) / 2 ))
head -c "$H" ps.mpg > 001.vdr; tail -c +$(( H + 1 )) ps.mpg > 002.vdr
rc=0; "$PTS" --boundaries 001.vdr 002.vdr > ps.out 2> ps.err || rc=$?
[ "$rc" = 0 ] && line ps.out 1 | grep -q 'join=0' \
    && ok "ps: program stream stays split, exit 0 ($(cat ps.out))" || bad "ps: rc=$rc $(cat ps.out) $(head -2 ps.err)"

# one
rc=0; "$PTS" --boundaries a.ts > one.out 2> one.err || rc=$?
[ "$rc" = 2 ] && ok "one: a single file is exit 2" || bad "one: rc=$rc $(cat one.out)"

# help
"$PTS" --help 2>&1 | grep -q -- '--boundaries' && ok "help: --boundaries documented" || bad "help: --boundaries missing"

echo "---- $PASS PASS, $FAIL FAIL"
[ "$FAIL" = 0 ]
