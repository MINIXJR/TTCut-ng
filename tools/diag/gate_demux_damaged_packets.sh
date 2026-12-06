#!/bin/bash
# gate_demux_damaged_packets.sh - ttcut-demux reports damaged audio packets
# inside the recording and keeps their whole frame (finding B, 2026-12-04).
# Generated material, no corpus. Cases:
#   fn     damage_inside_groups drops the first and last packet of a group
#   probe  the damaged TS has one MP2 packet of frame + 300 bytes, packet
#          count unchanged (precondition of the next case)
#   junk   tracks and video byte-identical to the clean demux, the MP2 track
#          gets audio_N_corrupt_ranges at the packet's picture, the AC3 track
#          none, one warn line "frame kept"
#   head   junk in front of the first MP2 frame behind the first picture (the
#          first frame kept): the start offset is still verified and equal to
#          the clean demux (a rescued first frame lost it, ServusTV corpus
#          recording 2026-12-04)
#   edges  the clean TS cut inside an audio PES at both ends: no field
#   trunc  three files, boundary 2 not read through: no field
#   sync   a broken MP2 and AC3 sync word: every frame on its clean slot, one
#          silence slot each, start offsets equal (finding C)
#   loss   two lost TS packets of the MP2 PID: silence only for the lost
#          frames, every other frame on its clean slot - except the frame
#          the loss cuts behind its intact header (see the case)
#   old-audiofix  a ttcut-audiofix without the g op is refused at the start
#   usage: tools/diag/gate_demux_damaged_packets.sh
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
DEMUX="$ROOT/tools/ttcut-demux/ttcut-demux"
AUDIOFIX="$ROOT/tools/ttcut-audiofix/ttcut-audiofix"
SPLIT="$ROOT/tools/diag/ts_split_points.py"
JUNK="$ROOT/tools/diag/ts_pes_junk.py"
WORK="${W:-/usr/local/src/CLAUDE_TMP/TTCut-ng/demux-damaged-packets}/d"
rm -rf "$WORK"; mkdir -p "$WORK"; cd "$WORK" || exit 1
export XDG_CACHE_HOME="$WORK/xdg"
REPO_PATH="$ROOT/tools/ttcut-pts-analyze:$ROOT/tools/ttcut-audiofix:$ROOT/tools/ttcut-ac3fix:$PATH"
PASS=0; FAIL=0
ok()  { echo "PASS: $1"; PASS=$((PASS+1)); }
bad() { echo "FAIL: $1"; FAIL=$((FAIL+1)); }
for t in "$AUDIOFIX" "$ROOT/tools/ttcut-pts-analyze/ttcut-pts-analyze"; do
    [ -x "$t" ] || { echo "FAIL: $t not built (cmake --build build)"; exit 1; }
done

# fn
extract_fn() { awk -v fn="$1" '$0 == fn"() {" {infn=1} infn {print} infn && /^}/ {exit}' "$DEMUX"; }
extract_fn damage_inside_groups > fns.sh
if grep -q '^damage_inside_groups() {' fns.sh; then
    # shellcheck source=/dev/null
    source fns.sh
    printf '0\n10\n' > groups
    got=$(damage_inside_groups "0@0:5,7@168:100,9@216:9,10@240:4,19@456:3" groups 20)
    [ "$got" = "7@168:100" ] && ok "fn: group edges 0, 9, 10, 19 dropped" || bad "fn: got '$got', want '7@168:100'"
    got=$(damage_inside_groups "" groups 20)
    [ -z "$got" ] && ok "fn: empty list stays empty" || bad "fn: empty list gave '$got'"
else bad "fn: damage_inside_groups not found in $DEMUX"; fi

NOISE="anoisesrc=r=48000:c=pink:a=0.3"
ffmpeg -v error -y -f lavfi -i "testsrc2=r=50:s=320x180" -f lavfi -i "$NOISE:seed=4" -f lavfi -i "$NOISE:seed=5" \
    -map 0:v -map 1:a -map 2:a -c:v libx264 -preset ultrafast -g 50 -bf 2 -b:v 2M \
    -c:a:0 mp2 -b:a:0 192k -c:a:1 ac3 -b:a:1 192k -ac 2 -t 12 -f mpegts clean.ts \
    || { echo "FAIL: ffmpeg could not build the recording"; exit 1; }
MP2PID=$(ffprobe -v error -select_streams a:0 -show_entries stream=id -of csv=p=0 clean.ts)
"$JUNK" clean.ts junk.ts "$MP2PID" 0.5 300 > junk.pes || { echo "FAIL: ts_pes_junk.py"; exit 1; }

# probe
apkts() { ffprobe -v error -select_streams a:0 -show_entries packet=pts_time,size -of csv=p=0 "$1" | tr -d ' ' | sed 's/,$//'; }
apkts clean.ts > clean.apkt; apkts junk.ts > junk.apkt
DMG=$(awk -F, '$2 != 576 { print NR - 1 ":" $1 ":" $2 }' junk.apkt)
if [ "$(wc -l < clean.apkt)" = "$(wc -l < junk.apkt)" ] && [ "$(echo "$DMG" | wc -l)" = 1 ] && [ "${DMG##*:}" = 876 ]; then
    ok "probe: one MP2 packet of 576 + 300 bytes ($DMG), packet count unchanged"
else bad "probe: packets clean $(wc -l < clean.apkt), damaged $(wc -l < junk.apkt); packets not 576 bytes: $(echo "$DMG" | head -3 | tr '\n' ' ')"; fi
DMG_PTS=$(echo "$DMG" | cut -d: -f2)

demux() {   # NAME INPUT: rc in $RC
    local name=$1 in=$2; RC=0
    env PATH="$REPO_PATH" "$DEMUX" -e --no-subs -n t "$in" "out-$name/" > "demux-$name.log" 2>&1 || RC=$?
}
track_of() { grep -oP "^audio_\K[0-9]+(?=_codec=$2$)" "out-$1/t.info"; }   # NAME CODEC -> index
field()    { grep -oP "^audio_$2_corrupt_ranges=\K.*" "out-$1/t.info"; }      # NAME INDEX -> ranges

# junk
demux clean clean.ts; RC_CLEAN=$RC
demux junk junk.ts
if [ "$RC_CLEAN" = 0 ] && [ "$RC" = 0 ]; then
    same=0; n=0
    for f in out-clean/t.264 out-clean/t_*.mp2 out-clean/t_*.ac3; do
        n=$((n+1)); cmp -s "$f" "out-junk/$(basename "$f")" && same=$((same+1))
    done
    [ "$n" = 3 ] && [ "$same" = 3 ] && ok "junk: video, MP2 and AC3 byte-identical to the clean demux" \
        || bad "junk: $same of $n outputs identical to the clean demux"
    IM=$(track_of junk mp2); IA=$(track_of junk ac3)
    V0=$(ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 clean.ts | tr -d ',' | sort -g | head -1)
    WANT=$(awk -v p="$DMG_PTS" -v v="$V0" 'BEGIN { printf "%d", (p - v) * 50 + 0.5 }')
    CR=$(field junk "$IM")
    S=${CR%%-*}; E=${CR##*-}
    if [ -n "$CR" ] && [ "$S" = "$E" ] && [ $(( S - WANT )) -ge -1 ] && [ $(( S - WANT )) -le 1 ]; then
        ok "junk: audio_${IM}_corrupt_ranges=$CR (packet PTS ${DMG_PTS}s -> picture $WANT)"
    else bad "junk: audio_${IM}_corrupt_ranges='$CR', want one picture within 1 of $WANT"; fi
    [ -z "$(field junk "$IA")" ] && ok "junk: AC3 track without corrupt_ranges" || bad "junk: AC3 track has '$(field junk "$IA")'"
    W=$(grep -c 'damaged packet' demux-junk.log)
    [ "$W" = 1 ] && grep 'damaged packet' demux-junk.log | grep -q 'mp2.*frame kept' \
        && ok "junk: one warn line: $(grep 'damaged packet' demux-junk.log | sed 's/^ *//')" \
        || bad "junk: $W 'damaged packet' line(s): $(grep 'damaged packet' demux-junk.log | head -2 | tr '\n' ' ')"
    [ -z "$(field clean "$(track_of clean mp2)")$(field clean "$(track_of clean ac3)")" ] \
        && ok "junk: the clean demux has no corrupt_ranges" || bad "junk: the clean demux has corrupt_ranges"
else bad "junk: demux exit clean $RC_CLEAN, damaged $RC: $(tail -1 demux-junk.log)"; fi

# head
# junk behind the first frame of the first PES = in front of packet 1, the
# first packet behind the first picture (packet 0 is cut as head)
"$JUNK" clean.ts head.ts "$MP2PID" 0 30 > /dev/null || { echo "FAIL: ts_pes_junk.py head"; exit 1; }
demux head head.ts
if [ "$RC" = 0 ] && [ "$RC_CLEAN" = 0 ]; then
    IM=$(track_of head mp2)
    P1=$(apkts head.ts | sed -n 2p)
    grep -q 'mp2: .* head -1 ' demux-head.log && [ "${P1#*,}" = 606 ] \
        || bad "head: precondition, packet 1 '$P1' (want 576 + 30 bytes) and one head packet: $(grep 'mp2: ' demux-head.log | sed 's/^ *//')"
    grep -q 'first copied frame does not match' demux-head.log \
        && bad "head: $(grep 'first copied frame does not match' demux-head.log | sed 's/^ *//')" \
        || ok "head: no 'first copied frame does not match' line"
    want=$(grep -E '^(av_offset_ms|audio_[0-9]+_start_offset_ms)=' out-clean/t.info | sort)
    got=$(grep -E '^(av_offset_ms|audio_[0-9]+_start_offset_ms)=' out-head/t.info | sort)
    [ "$got" = "$want" ] && grep -q "^audio_${IM}_start_offset_ms=" out-head/t.info \
        && ok "head: start and A/V offsets equal to the clean demux ($(echo "$got" | tr '\n' ' '))" \
        || bad "head: offsets '$(echo "$got" | tr '\n' ' ')', clean '$(echo "$want" | tr '\n' ' ')'"
else bad "head: demux exit clean $RC_CLEAN, head $RC: $(tail -1 demux-head.log)"; fi

# edges
read -r K1 _ K2 _ < <("$SPLIT" points clean.ts 0.1 0.9 | tr '\n' ' ')
tail -c +$(( K1 * 188 + 1 )) clean.ts | head -c $(( (K2 - K1) * 188 )) > edges.ts
demux edges edges.ts
if [ "$RC" = 0 ]; then
    grep -q 'corrupt_ranges' out-edges/t.info && bad "edges: $(grep corrupt_ranges out-edges/t.info | tr '\n' ' ')" \
        || ok "edges: cut inside an audio PES at both ends, no corrupt_ranges"
    grep -q 'damaged packet' demux-edges.log && bad "edges: $(grep 'damaged packet' demux-edges.log | head -1)" \
        || ok "edges: no damaged-packet line"
else bad "edges: demux exit $RC: $(tail -1 demux-edges.log)"; fi

# trunc: three files cut inside an audio PES, the tail of the PES behind cut 2 removed
read -r T1 _ T2 PID2 < <("$SPLIT" points clean.ts 0.33 0.66 | tr '\n' ' ')
mkdir -p rec
head -c $(( T1 * 188 )) clean.ts > rec/00001.ts
tail -c +$(( T1 * 188 + 1 )) clean.ts | head -c $(( (T2 - T1) * 188 )) > rec/00002.ts
tail -c +$(( T2 * 188 + 1 )) clean.ts > rec/00003.full
"$SPLIT" trunc rec/00003.full rec/00003.ts "$PID2"; rm -f rec/00003.full
demux trunc rec/00001.ts
if [ "$RC" = 0 ]; then
    grep -q '1 of 2 file boundaries read through' demux-trunc.log || bad "trunc: precondition, no '1 of 2' line"
    grep -q 'corrupt_ranges' out-trunc/t.info && bad "trunc: $(grep corrupt_ranges out-trunc/t.info | tr '\n' ' ')" \
        || ok "trunc: boundary 2 stays split, its partial packets not reported"
else bad "trunc: demux exit $RC: $(tail -1 demux-trunc.log)"; fi

# sync / loss: damage that costs time (finding C, 2026-12-05). The parser
# merges a frame with a broken sync word into its neighbour, and the PTS
# ffmpeg guesses behind it run one frame early until the next real one;
# lost TS packets leave junk + a whole frame. ttcut-demux takes the real
# PTS (-fflags +nofillin) and anchors the guessed ones back from the next
# real PTS; every frame must stay on its clean slot, silence only where
# data is gone.
# tsdmg MODE IN OUT PID FS: sync = XOR 0x55 on the first byte of the frame
# at 50 % of the PID's ES; loss = the two TS packets (no PES start) of the
# PID that carry the ES byte at 50 % and the next one become null packets.
tsdmg() {
    python3 - "$@" <<'EOF'
import sys
mode, src, dst, pid, fs = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4], 0), int(sys.argv[5])
d = bytearray(open(src, 'rb').read())
m = []; pk = []                      # ES byte -> file offset; per TS packet: (offset, pusi, es start)
for o in range(0, len(d) - 187, 188):
    p = d[o:o + 188]
    if ((p[1] & 0x1f) << 8 | p[2]) != pid or not (p[3] >> 4) & 1: continue
    i = 4 + ((1 + p[4]) if (p[3] >> 4) & 2 else 0)
    if p[1] & 0x40: i += 9 + p[i + 8]
    pk.append((o, bool(p[1] & 0x40), len(m))); m += range(o + i, o + 188)
n = len(m) // fs; mid = (n // 2) * fs
if mode == 'sync':
    d[m[mid]] ^= 0x55
else:
    k = max(j for j, x in enumerate(pk) if x[2] <= mid)
    while pk[k][1] or pk[k + 1][1]: k += 1
    for j in (k, k + 1):
        o = pk[j][0]; d[o:o + 188] = b'\x47\x1f\xff\x10' + b'\xff' * 184
open(dst, 'wb').write(d)
EOF
}
# frames FILE FS -> per-slot md5 list; silent FILE FS SLOT -> exit 0 when that frame decodes to silence
frames() { python3 -c "import sys,hashlib; d=open(sys.argv[1],'rb').read(); fs=int(sys.argv[2]); [print(hashlib.md5(d[i:i+fs]).hexdigest()) for i in range(0, len(d) - fs + 1, fs)]" "$1" "$2"; }
silent() {
    # the frame twice: libav skips the first MP2 frame of a file
    tail -c +$(( $3 * $2 + 1 )) "$1" | head -c "$2" > slot1.bin; cat slot1.bin slot1.bin > slot.bin
    local mv; mv=$(ffmpeg -nostdin -v info -f "${4/mp2/mp3}" -i slot.bin -af volumedetect -f null - 2>&1 | grep -oP 'max_volume: \K[-0-9.inf]+')
    [ "$mv" = "-inf" ] || awk -v v="$mv" 'BEGIN { exit !(v != "" && v <= -80) }'
}
# compare NAME TRACKFILE FS FMT -> "frames_clean frames_dmg differing silent_differing
# non_silent_differing first_silent_slot non_silent_slots" (slots comma-separated, - = none)
compare() {
    frames "out-clean/$2" "$3" > c.md5; frames "out-$1/$2" "$3" > d.md5
    local nd=0 ns=0 nn=0 i=0 fs=- nl=
    while read -r a b; do
        if [ "$a" != "$b" ]; then
            nd=$((nd+1))
            if silent "out-$1/$2" "$3" "$i" "$4"; then ns=$((ns+1)); [ "$fs" = - ] && fs=$i
            else nn=$((nn+1)); nl="$nl${nl:+,}$i"; fi
        fi
        i=$((i+1))
    done < <(paste -d' ' c.md5 d.md5)
    echo "$(wc -l < c.md5) $(wc -l < d.md5) $nd $ns $nn $fs ${nl:--}"
}
# samehdr NAME TRACKFILE FS SLOT -> exit 0 when the slot's 4 header bytes equal the clean demux's
samehdr() { cmp -s <(tail -c +$(( $4 * $3 + 1 )) "out-clean/$2" | head -c 4) <(tail -c +$(( $4 * $3 + 1 )) "out-$1/$2" | head -c 4); }
offsets() { grep -E '^audio_[0-9]+_start_offset_ms=' "out-$1/t.info" | sort | tr '\n' ' '; }
MP2F=$(basename "$(ls out-clean/t_*.mp2)"); AC3F=$(basename "$(ls out-clean/t_*.ac3)")
AC3PID=$(ffprobe -v error -select_streams a:1 -show_entries stream=id -of csv=p=0 clean.ts)

# sync
tsdmg sync clean.ts sync1.ts "$MP2PID" 576 && tsdmg sync sync1.ts sync.ts "$AC3PID" 768
SP=$(ffprobe -v error -fflags +nofillin -select_streams a:0 -show_entries packet=pts_time,size -of csv=p=0 sync.ts | tr -d ' ' | sed 's/,$//')
SPI=$(echo "$SP" | grep -n ',1152$' | cut -d: -f1)
if [ -n "$SPI" ] && [ "$(echo "$SPI" | wc -l)" = 1 ] && echo "$SP" | sed -n "$((SPI + 1))p" | grep -q '^N/A,'; then
    demux sync sync.ts
    if [ "$RC" = 0 ]; then
        for t in "$MP2F 576 mp2" "$AC3F 768 ac3"; do
            set -- $t; read -r nc ndm nd ns nn _ _ < <(compare sync "$1" "$2" "$3")
            [ "$nc" = "$ndm" ] && [ "$nd" = 1 ] && [ "$ns" = 1 ] \
                && ok "sync ($3): $nc frames, exactly one slot differs and it is silence" \
                || bad "sync ($3): frames clean $nc damaged $ndm, differing $nd (silent $ns, not silent $nn)"
        done
        [ "$(offsets sync)" = "$(offsets clean)" ] && ok "sync: start offsets equal to the clean demux ($(offsets sync))" \
            || bad "sync: start offsets '$(offsets sync)', clean '$(offsets clean)'"
    else bad "sync: demux exit $RC: $(tail -1 demux-sync.log)"; fi
else bad "sync: precondition, want one MP2 packet of 1152 bytes with N/A behind it: $(echo "$SP" | grep -v ',576$' | head -3 | tr '\n' ' ')"; fi

# loss
tsdmg loss clean.ts loss.ts "$MP2PID" 576
LP=$(ffprobe -v error -fflags +nofillin -select_streams a:0 -show_entries packet=pts_time,size -of csv=p=0 loss.ts | tr -d ' ' | sed 's/,$//')
L=$(echo "$LP" | awk -F, '$1 != "N/A" { if (have) { e = int(($1 - pp) / 0.024 + 0.5) - (NR - pn); if (e > 0) s += e } ; pp = $1; pn = NR; have = 1 } END { print s + 0 }')
if [ "$L" -ge 1 ]; then
    demux loss loss.ts
    if [ "$RC" = 0 ]; then
        # The lost bytes can begin inside the frame in front of the damaged
        # packet: its header and size survive, its body is cut (measured
        # 2026-12-05 on this material: slot 250 = header of frame 250, body
        # mixed; the packet behind it = 208 bytes junk + whole frame 252).
        # Without a CRC (this MP2 has none) nothing can tell that frame from
        # a good one - it may differ, directly in front of the silence, with
        # the clean header. Every other slot must equal the clean demux.
        read -r nc ndm nd ns nn fsil nsl < <(compare loss "$MP2F" 576 mp2)
        CUT_OK=0
        if [ "$nn" = 0 ]; then CUT_OK=1
        elif [ "$nn" = 1 ] && [ "$fsil" != - ] && [ "$nsl" = $((fsil - 1)) ] && samehdr loss "$MP2F" 576 "$nsl"; then CUT_OK=1; fi
        [ "$nc" = "$ndm" ] && [ "$CUT_OK" = 1 ] && { [ "$ns" = "$L" ] || [ "$ns" = $((L + 1)) ]; } \
            && ok "loss: $L frame(s) lost, $ns silence slot(s) from slot $fsil, cut frame in front: ${nsl/-/none}, every other frame on its clean slot" \
            || bad "loss: $L lost; frames clean $nc damaged $ndm, differing $nd (silent $ns from slot $fsil, not silent $nn: $nsl)"
        [ "$(offsets loss)" = "$(offsets clean)" ] && ok "loss: start offsets equal to the clean demux" \
            || bad "loss: start offsets '$(offsets loss)', clean '$(offsets clean)'"
    else bad "loss: demux exit $RC: $(tail -1 demux-loss.log)"; fi
else bad "loss: precondition, no frame time lost behind the removed packets: $(echo "$LP" | grep -v ',576$' | head -3 | tr '\n' ' ')"; fi

# old-audiofix: a ttcut-audiofix that knows -p but not the g op
mkdir -p stub
printf '#!/bin/sh\necho "usage: ttcut-audiofix -p <plan> -s <silence> <in> <out>  Assemble from a slot plan (k/d/s ops)"\nexit 1\n' > stub/ttcut-audiofix
chmod +x stub/ttcut-audiofix
RC=0; env PATH="$WORK/stub:$REPO_PATH" "$DEMUX" -e --no-subs -n t clean.ts out-old/ > demux-old.log 2>&1 || RC=$?
[ "$RC" != 0 ] && [ ! -e out-old/t.info ] && grep -q 'ttcut-audiofix' demux-old.log \
    && ok "old-audiofix: refused before any work: $(grep 'ttcut-audiofix' demux-old.log | head -1 | sed 's/^ *//' | cut -c1-120)" \
    || bad "old-audiofix: exit $RC, t.info $([ -e out-old/t.info ] && echo written || echo absent): $(tail -1 demux-old.log)"

echo "---- $PASS PASS, $FAIL FAIL"
[ "$FAIL" = 0 ]
