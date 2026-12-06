#!/usr/bin/env bash
# Gate: ttcut-audiofix -p assembles an ES from a slot plan.
#   k SIZE  copy one frame of SIZE bytes (silence frame if those bytes are no frame)
#   d SIZE  skip SIZE bytes (one op per dropped frame; the stats count ops)
#   s N     write N silence frames
# Built from a generated MP2: 100 frames of a sine, a 1 s silence master.
# For MP2 the silence frame is built from the header of the neighbouring
# real frame (all allocation zero), so it is no foreign frame in the track:
# libav skips the first MP2 frame of a file whose header differs from the
# second one's (mode, copyright, original, emphasis) - measured 2026-10-08
# on a recording that got ONE leading silence frame from the encoder master.
# Usage: gate_audiofix_assemble.sh <ttcut-audiofix-bin>
set -u
BIN="${1:?usage: gate_audiofix_assemble.sh <bin>}"
WORK=/usr/local/src/CLAUDE_TMP/TTCut-ng/audiofix_assemble; mkdir -p "$WORK"
PASS=0; FAIL=0
ok()  { echo "PASS: $1"; PASS=$((PASS+1)); }
bad() { echo "FAIL: $1"; FAIL=$((FAIL+1)); }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing (cmake --build build --target ttcut-audiofix)"; exit 1; }

ffmpeg -v error -y -f lavfi -i "sine=f=440:r=48000" -t 2.4 -ac 2 -c:a mp2 -b:a 192k "$WORK/src.mp2" || { echo "FAIL: ffmpeg"; exit 1; }
ffmpeg -v error -y -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 1 -c:a mp2 -b:a 192k "$WORK/sil.mp2" || { echo "FAIL: ffmpeg"; exit 1; }
FS=576   # MP2 192 kbit/s @ 48 kHz
N=$(( $(stat -c %s "$WORK/src.mp2") / FS ))
[ "$N" -ge 100 ] || { echo "FAIL: source has $N frames, want >= 100"; exit 1; }

# Plan: keep 10 (frames 0-9), drop 2 (10-11), keep 5 (12-16), silence 3,
# keep the rest (17..N-1).
{ for i in $(seq 1 10); do echo "k $FS"; done
  echo "d $FS"; echo "d $FS"
  for i in $(seq 1 5); do echo "k $FS"; done
  echo "s 3"
  for i in $(seq 17 $((N - 1))); do echo "k $FS"; done; } > "$WORK/plan.txt"
"$BIN" -p "$WORK/plan.txt" -s "$WORK/sil.mp2" "$WORK/src.mp2" "$WORK/out.mp2" > "$WORK/stats.txt" 2>&1; RC=$?
[ "$RC" = 0 ] && ok "exit 0" || bad "exit $RC: $(head -1 "$WORK/stats.txt")"
grep -q "^kept=$((N - 2)) dropped=2 silence=3 replaced=0 short=0 tail_bytes=0 first_copy_packet=0 first_copy_offset=0 rescued=0 rescued_packets= silenced_packets=$" "$WORK/stats.txt" \
  && ok "stats: $(cat "$WORK/stats.txt")" || bad "stats: $(head -1 "$WORK/stats.txt")"

python3 - "$WORK" "$FS" "$N" <<'EOF' && ok "frame placement" || bad "frame placement"
import sys
w, fs, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
src = open(f"{w}/src.mp2", "rb").read(); out = open(f"{w}/out.mp2", "rb").read()
f = lambda d, i: d[i*fs:(i+1)*fs]
hdr = lambda fr: bytes([fr[0], fr[1], fr[2] & ~0x02, fr[3]])      # header without the padding bit
sil = hdr(f(src, 17)) + bytes(fs - 4)                              # header of the next real frame, nothing allocated
assert len(out) == (n - 2 + 3) * fs, len(out)
assert all(f(out, i) == f(src, i) for i in range(10))             # keep 10
assert all(f(out, 10 + i) == f(src, 12 + i) for i in range(5))    # drop 2, keep 5
assert all(f(out, 15 + i) == sil for i in range(3)), f(out, 15)[:8].hex()   # 3 silence frames
assert all(f(out, 18 + i) == f(src, 17 + i) for i in range(n - 17))
EOF
ERRS=$(ffmpeg -nostdin -v error -y -i "$WORK/out.mp2" -f s16le -ac 2 "$WORK/out.pcm" 2>&1 | wc -l)
python3 - "$WORK" <<'EOF' && [ "$ERRS" = 0 ] && ok "silence frames decode without error to digital silence" || bad "silence frames: $ERRS decoder error line(s) or samples not silent"
import sys, array
pcm = array.array("h"); pcm.frombytes(open(sys.argv[1] + "/out.pcm", "rb").read())
lo, hi = (16 * 1152 + 600) * 2, (17 * 1152) * 2                    # inside the second of the three silence frames
assert max(abs(x) for x in pcm[lo:hi]) <= 1, max(abs(x) for x in pcm[lo:hi])
EOF

# Damaged keep: break the sync word of frame 20 -> that slot becomes silence.
python3 - "$WORK" "$FS" <<'EOF'
import sys
w, fs = sys.argv[1], int(sys.argv[2])
d = bytearray(open(f"{w}/src.mp2", "rb").read()); d[20*fs] = 0x00; open(f"{w}/dmg.mp2", "wb").write(d)
EOF
"$BIN" -p "$WORK/plan.txt" -s "$WORK/sil.mp2" "$WORK/dmg.mp2" "$WORK/out2.mp2" > "$WORK/stats2.txt" 2>&1
grep -q " replaced=1 .* rescued=0 rescued_packets= silenced_packets=20@504:576$" "$WORK/stats2.txt" && ok "damaged keep replaced, listed as packet 20 at 504 ms" || bad "damaged keep: $(head -1 "$WORK/stats2.txt")"
python3 - "$WORK" "$FS" <<'EOF' && ok "damaged slot holds a silence frame, following frames unshifted" || bad "damaged slot"
import sys
w, fs = sys.argv[1], int(sys.argv[2])
src = open(f"{w}/src.mp2", "rb").read(); out = open(f"{w}/out2.mp2", "rb").read()
f = lambda d, i: d[i*fs:(i+1)*fs]
assert f(out, 21)[4:] == bytes(fs - 4) and f(out, 21)[:2] == b"\xff\xfd"   # input frame 20 -> output slot 21 (3 silence - 2 dropped)
assert f(out, 22) == f(src, 21)
EOF

# Plan running past the input: the k ops beyond EOF become silence, counted as short.
{ for i in $(seq 1 $((N + 2))); do echo "k $FS"; done; } > "$WORK/plan3.txt"
"$BIN" -p "$WORK/plan3.txt" -s "$WORK/sil.mp2" "$WORK/src.mp2" "$WORK/out3.mp2" > "$WORK/stats3.txt" 2>&1
grep -q "^kept=$N dropped=0 silence=0 replaced=0 short=2 tail_bytes=0 first_copy_packet=0 first_copy_offset=0 rescued=0 rescued_packets= silenced_packets=$" "$WORK/stats3.txt" \
  && ok "short keeps become silence" || bad "short: $(head -1 "$WORK/stats3.txt")"

# Where the first COPIED frame comes from and where it went: packet index
# (k and d ops before it) and byte offset in the output. ttcut-demux proves
# its start offset on that frame. Here: 2 packets dropped, 3 silence frames,
# then a damaged packet (replaced), so packet 3 is the first copy, behind 4
# silence frames.
python3 - "$WORK" "$FS" <<'EOF'
import sys
w, fs = sys.argv[1], int(sys.argv[2])
d = bytearray(open(f"{w}/src.mp2", "rb").read()); d[2*fs] = 0x00; open(f"{w}/dmg2.mp2", "wb").write(d)
EOF
{ echo "d $FS"; echo "d $FS"; echo "s 3"; for i in $(seq 1 10); do echo "k $FS"; done; } > "$WORK/plan6.txt"
"$BIN" -p "$WORK/plan6.txt" -s "$WORK/sil.mp2" "$WORK/dmg2.mp2" "$WORK/out6.mp2" > "$WORK/stats6.txt" 2>&1
grep -q " replaced=1 .* first_copy_packet=3 first_copy_offset=$((4 * FS)) rescued=0 " "$WORK/stats6.txt" \
  && cmp -s <(tail -c +$((4 * FS + 1)) "$WORK/out6.mp2" | head -c "$FS") <(tail -c +$((3 * FS + 1)) "$WORK/dmg2.mp2" | head -c "$FS") \
  && ok "first copied frame reported: packet 3 at byte $((4 * FS))" || bad "first copy: $(head -1 "$WORK/stats6.txt")"

# One leading silence frame in front of frames whose header differs from the
# encoder master's (original bit off, as a broadcaster sends it): libav must
# see the first packet at byte 0 and every frame of the file.
python3 - "$WORK" "$FS" <<'EOF'
import sys
w, fs = sys.argv[1], int(sys.argv[2])
d = bytearray(open(f"{w}/src.mp2", "rb").read())
for i in range(0, len(d) - 3, fs): d[i + 3] &= ~0x04
open(f"{w}/bc.mp2", "wb").write(d)
EOF
{ echo "s 1"; for i in $(seq 1 "$N"); do echo "k $FS"; done; } > "$WORK/plan4.txt"
"$BIN" -p "$WORK/plan4.txt" -s "$WORK/sil.mp2" "$WORK/bc.mp2" "$WORK/out4.mp2" > "$WORK/stats4.txt" 2>&1
first_pos() { ffprobe -v error -select_streams a:0 -show_entries packet=pos -of csv=p=0 "$1" 2>/dev/null | head -1 | tr -d ','; }
n_packets() { ffprobe -v error -select_streams a:0 -count_packets -show_entries stream=nb_read_packets -of csv=p=0 "$1" 2>/dev/null | tr -d ','; }
[ "$(first_pos "$WORK/out4.mp2")" = 0 ] && [ "$(n_packets "$WORK/out4.mp2")" = $((N + 1)) ] \
  && ok "one leading silence frame: libav reads all $((N + 1)) frames from byte 0" \
  || bad "one leading silence frame: libav starts at byte $(first_pos "$WORK/out4.mp2"), $(n_packets "$WORK/out4.mp2") of $((N + 1)) packets"

# Damaged packets that hold one whole frame (measured 2026-12-04 on the
# corpus: junk in front of the frame, or the frame followed by junk): the
# frame goes to the slot, the junk is dropped, the packet is listed as
# PKT@MS:BYTES (BYTES = bytes not written). A packet without a whole frame
# becomes silence and is listed too. Every later slot stays where it was.
# mkdmg NAME PKT KIND NJUNK: input NAME.mp2 and plan NAME.plan, all frames of
# src.mp2, packet PKT changed: front = NJUNK bytes 0x55 + frame, back = frame
# + NJUNK bytes, bytes = NJUNK bytes 0x55 instead of the frame, cut = the
# first NJUNK bytes of the frame instead of the frame.
mkdmg() {
    python3 - "$WORK" "$FS" "$N" "$@" <<'EOF'
import sys
w, fs, n, name, pkt, kind, nj = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4], int(sys.argv[5]), sys.argv[6], int(sys.argv[7])
src = open(f"{w}/src.mp2", "rb").read()
fr = [src[i*fs:(i+1)*fs] for i in range(n)]
junk = b"\x55" * nj
p = {"front": junk + fr[pkt], "back": fr[pkt] + junk, "bytes": junk, "cut": fr[pkt][:nj]}[kind]
pk = fr[:pkt] + [p] + fr[pkt+1:]
open(f"{w}/{name}.mp2", "wb").write(b"".join(pk))
open(f"{w}/{name}.plan", "w").write("".join(f"k {len(x)}\n" for x in pk))
EOF
}
for kind in front back; do
    mkdmg "j$kind" 30 "$kind" 100
    "$BIN" -p "$WORK/j$kind.plan" -s "$WORK/sil.mp2" "$WORK/j$kind.mp2" "$WORK/oj$kind.mp2" > "$WORK/sj$kind.txt" 2>&1
    grep -q "^kept=$((N - 1)) dropped=0 silence=0 replaced=0 short=0 tail_bytes=0 .* rescued=1 rescued_packets=30@720:100 silenced_packets=$" "$WORK/sj$kind.txt" \
      && cmp -s "$WORK/oj$kind.mp2" "$WORK/src.mp2" \
      && ok "junk $kind of a frame: frame kept in its slot, packet 30 listed (720 ms, 100 bytes)" \
      || bad "junk $kind: $(head -1 "$WORK/sj$kind.txt"); output equal to source: $(cmp -s "$WORK/oj$kind.mp2" "$WORK/src.mp2" && echo yes || echo no)"
done
# The first packet rescued: first_copy_* must name the first packet copied
# whole (packet 1 at byte FS) - ttcut-demux proves the start offset on that
# frame against its source packet, which a rescued frame (junk dropped) can
# never match (ServusTV corpus recording, 2026-12-04: offset lost).
mkdmg jfirst 0 front 30
"$BIN" -p "$WORK/jfirst.plan" -s "$WORK/sil.mp2" "$WORK/jfirst.mp2" "$WORK/ojfirst.mp2" > "$WORK/sjfirst.txt" 2>&1
grep -q " first_copy_packet=1 first_copy_offset=$FS rescued=1 rescued_packets=0@0:30 " "$WORK/sjfirst.txt" \
  && ok "first packet rescued: first_copy names packet 1 at byte $FS" || bad "first packet rescued: $(head -1 "$WORK/sjfirst.txt")"
for spec in "bytes 3" "cut 300"; do
    set -- $spec
    mkdmg "n$1" 30 "$1" "$2"
    "$BIN" -p "$WORK/n$1.plan" -s "$WORK/sil.mp2" "$WORK/n$1.mp2" "$WORK/on$1.mp2" > "$WORK/sn$1.txt" 2>&1
    python3 - "$WORK" "$FS" "$N" "$1" <<'EOF' && grep -q " replaced=1 .* rescued=0 rescued_packets= silenced_packets=30@720:$2$" "$WORK/sn$1.txt" \
      && ok "no whole frame ($1, $2 bytes): silence in slot 30, listed, later slots unshifted" || bad "no whole frame ($1): $(head -1 "$WORK/sn$1.txt")"
import sys
w, fs, n, k = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
src = open(f"{w}/src.mp2", "rb").read(); out = open(f"{w}/on{k}.mp2", "rb").read()
f = lambda d, i: d[i*fs:(i+1)*fs]
assert len(out) == n * fs, len(out)
assert out[:30*fs] == src[:30*fs]
assert f(out, 30)[4:] == bytes(fs - 4) and f(out, 30)[:2] == b"\xff\xfd", f(out, 30)[:8].hex()
assert out[31*fs:] == src[31*fs:]
EOF
done

# g N: N silence frames in the gap directly behind a damaged packet. A frame
# rescued from behind junk (junk only in front of it) belongs at the end of
# that gap - the junk stands for the lost time (corpus 2026-12-05, sender
# PTS as truth: 110 of 133). It is written after the silence; every other
# case is plain s. The report keeps MS of the packet's own slot.
for kind in front back; do
    mkdmg "g$kind" 30 "$kind" 100
    sed -i '31a g 2' "$WORK/g$kind.plan"
    "$BIN" -p "$WORK/g$kind.plan" -s "$WORK/sil.mp2" "$WORK/g$kind.mp2" "$WORK/og$kind.mp2" > "$WORK/sg$kind.txt" 2>&1
    python3 - "$WORK" "$FS" "$N" "$kind" <<'EOF' && grep -q " silence=2 .* rescued=1 rescued_packets=30@720:100 silenced_packets=$" "$WORK/sg$kind.txt" \
      && ok "g 2 behind junk $kind of a frame: frame $([ "$kind" = front ] && echo 'behind' || echo 'in front of') the gap, packet 30 listed at 720 ms" \
      || bad "g 2, junk $kind: $(head -1 "$WORK/sg$kind.txt")"
import sys
w, fs, n, kind = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
src = open(f"{w}/src.mp2", "rb").read(); out = open(f"{w}/og{kind}.mp2", "rb").read()
f = lambda d, i: d[i*fs:(i+1)*fs]
sil = lambda fr: fr[:2] == b"\xff\xfd" and fr[4:] == bytes(fs - 4)
assert len(out) == (n + 2) * fs, len(out)
assert out[:30*fs] == src[:30*fs]
if kind == "front":
    assert sil(f(out, 30)) and sil(f(out, 31)) and f(out, 32) == f(src, 30), f(out, 30)[:8].hex()
else:
    assert f(out, 30) == f(src, 30) and sil(f(out, 31)) and sil(f(out, 32)), f(out, 30)[:8].hex()
assert out[33*fs:] == src[31*fs:]
EOF
done
{ for i in $(seq 1 31); do echo "k $FS"; done; echo "g 2"; for i in $(seq 32 "$N"); do echo "k $FS"; done; } > "$WORK/gvalid.plan"
sed 's/^g 2$/s 2/' "$WORK/gvalid.plan" > "$WORK/svalid.plan"
"$BIN" -p "$WORK/gvalid.plan" -s "$WORK/sil.mp2" "$WORK/src.mp2" "$WORK/ogvalid.mp2" > "$WORK/sgvalid.txt" 2>&1; GRC=$?
"$BIN" -p "$WORK/svalid.plan" -s "$WORK/sil.mp2" "$WORK/src.mp2" "$WORK/osvalid.mp2" > /dev/null 2>&1
[ "$GRC" = 0 ] && cmp -s "$WORK/ogvalid.mp2" "$WORK/osvalid.mp2" && ok "g behind a valid packet = s" || bad "g behind a valid packet: rc $GRC, $(head -1 "$WORK/sgvalid.txt")"
"$BIN" 2>&1 | grep -q 'k/d/s/g' && ok "usage names the k/d/s/g ops" || bad "usage does not name k/d/s/g"

# Which frame of a damaged packet is rescued (design part 4). Lost TS packets
# inside a frame leave its intact header and first bytes, then the whole next
# frame: the header at the start claims a size that runs into that frame. The
# frame ending at the packet end (bounded by two syncs) is the whole one.
# Sync damage (a whole frame, then one with a broken sync word) has none
# ending there and keeps the frame at the start.
# mkpair NAME EXT FS N PKT KIND: packet PKT = trunc: first 208 bytes of
# frame PKT + frame PKT+1, sync: frame PKT + frame PKT+1 with byte 0 ^ 0x55;
# frame PKT+1 is gone as a packet of its own; plan: k per packet, g 1 behind PKT.
mkpair() {
    python3 - "$WORK" "$@" <<'EOF'
import sys
w, name, ext, fs, n, pkt, kind = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5]), int(sys.argv[6]), sys.argv[7]
src = open(f"{w}/src.{ext}", "rb").read()
fr = [src[i*fs:(i+1)*fs] for i in range(n)]
nxt = bytearray(fr[pkt + 1])
if kind == "sync": nxt[0] ^= 0x55
p = (fr[pkt][:208] if kind == "trunc" else fr[pkt]) + bytes(nxt)
pk = fr[:pkt] + [p] + fr[pkt+2:]
open(f"{w}/{name}.{ext}", "wb").write(b"".join(pk))
open(f"{w}/{name}.plan", "w").write("".join(f"k {len(x)}\n" + ("g 1\n" if i == pkt else "") for i, x in enumerate(pk)))
EOF
}
# slots NAME EXT FS SILFILE A B: output slot A holds the silence (MP2: built,
# all allocation zero; AC3: the first frame of SILFILE), slot B the source frame B
slots() {
    python3 - "$WORK" "$@" <<'EOF'
import sys
w, name, ext, fs, silf, a, b = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5], int(sys.argv[6]), int(sys.argv[7])
src = open(f"{w}/src.{ext}", "rb").read(); out = open(f"{w}/o{name}.{ext}", "rb").read()
f = lambda d, i: d[i*fs:(i+1)*fs]
sil = (lambda x: x[:2] == b"\xff\xfd" and x[4:] == bytes(fs - 4)) if ext == "mp2" else (lambda x: x == open(silf, "rb").read()[:fs])
assert len(out) == len(src), (len(out), len(src))
assert out[:min(a, b)*fs] == src[:min(a, b)*fs]
assert sil(f(out, a)), ("slot", a, f(out, a)[:8].hex())
assert f(out, b) == f(src, b), ("slot", b, f(out, b)[:8].hex())
assert out[(max(a, b) + 1)*fs:] == src[(max(a, b) + 1)*fs:]
EOF
}
mkpair ptrunc mp2 "$FS" "$N" 30 trunc
"$BIN" -p "$WORK/ptrunc.plan" -s "$WORK/sil.mp2" "$WORK/ptrunc.mp2" "$WORK/optrunc.mp2" > "$WORK/sptrunc.txt" 2>&1
slots ptrunc mp2 "$FS" "$WORK/sil.mp2" 30 31 && grep -q " silence=1 .* rescued=1 rescued_packets=30@720:208 " "$WORK/sptrunc.txt" \
  && ok "MP2 truncated frame + whole frame, g 1: silence, then the whole frame" || bad "MP2 truncated + whole: $(head -1 "$WORK/sptrunc.txt")"
mkpair psync mp2 "$FS" "$N" 30 sync
"$BIN" -p "$WORK/psync.plan" -s "$WORK/sil.mp2" "$WORK/psync.mp2" "$WORK/opsync.mp2" > "$WORK/spsync.txt" 2>&1
slots psync mp2 "$FS" "$WORK/sil.mp2" 31 30 && grep -q " silence=1 .* rescued=1 rescued_packets=30@720:$FS " "$WORK/spsync.txt" \
  && ok "MP2 frame + frame with a broken sync word, g 1: the first frame, then silence" || bad "MP2 frame + broken sync: $(head -1 "$WORK/spsync.txt")"

# AC3: the frame comes first, then junk, and the frame body is damaged (the
# shape of 225 corpus packets). -p copies it without a CRC check; the
# sanitizer that runs on the placed track reports it.
FA=768   # AC3 192 kbit/s @ 48 kHz
ffmpeg -v error -y -f lavfi -i "sine=f=440:r=48000" -t 2.4 -ac 2 -c:a ac3 -b:a 192k "$WORK/src.ac3" || { echo "FAIL: ffmpeg ac3"; exit 1; }
ffmpeg -v error -y -f lavfi -i "anullsrc=r=48000:cl=stereo" -t 1 -c:a ac3 -b:a 192k "$WORK/sil.ac3" || { echo "FAIL: ffmpeg ac3"; exit 1; }
NA=$(( $(stat -c %s "$WORK/src.ac3") / FA ))
python3 - "$WORK" "$FA" "$NA" <<'EOF'
import sys
w, fs, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
src = open(f"{w}/src.ac3", "rb").read()
fr = [bytearray(src[i*fs:(i+1)*fs]) for i in range(n)]
fr[20][fs // 2] ^= 0xFF
open(f"{w}/flip.ac3", "wb").write(b"".join(fr))
pk = [bytes(x) for x in fr]; pk[20] = pk[20] + b"\x55" * 200
open(f"{w}/jac3.ac3", "wb").write(b"".join(pk))
open(f"{w}/jac3.plan", "w").write("".join(f"k {len(x)}\n" for x in pk))
EOF
"$BIN" -p "$WORK/jac3.plan" -s "$WORK/sil.ac3" "$WORK/jac3.ac3" "$WORK/ojac3.ac3" > "$WORK/sjac3.txt" 2>&1
"$BIN" -a "$WORK/ojac3.ac3" > "$WORK/ajac3.txt" 2>&1
grep -q " rescued=1 rescued_packets=20@640:200 silenced_packets=$" "$WORK/sjac3.txt" && cmp -s "$WORK/ojac3.ac3" "$WORK/flip.ac3" \
  && grep -q "^crc_bad_frames=20@640$" "$WORK/ajac3.txt" \
  && ok "AC3 frame + junk, damaged body: frame copied, packet 20 listed, sanitizer reports CRC at frame 20" \
  || bad "AC3 frame + junk: $(head -1 "$WORK/sjac3.txt"); $(grep crc_bad "$WORK/ajac3.txt"); output equal to damaged source: $(cmp -s "$WORK/ojac3.ac3" "$WORK/flip.ac3" && echo yes || echo no)"
# AC3 truncated frame + whole frame (design part 4): the truncated frame's
# CRC fails, the whole frame behind it goes behind the gap.
mkpair atrunc ac3 "$FA" "$NA" 20 trunc
"$BIN" -p "$WORK/atrunc.plan" -s "$WORK/sil.ac3" "$WORK/atrunc.ac3" "$WORK/oatrunc.ac3" > "$WORK/satrunc.txt" 2>&1
slots atrunc ac3 "$FA" "$WORK/sil.ac3" 20 21 && grep -q " silence=1 .* rescued=1 rescued_packets=20@640:208 " "$WORK/satrunc.txt" \
  && ok "AC3 truncated frame + whole frame, g 1: silence, then the whole frame" || bad "AC3 truncated + whole: $(head -1 "$WORK/satrunc.txt")"

# A track with CRC whose first frame is joint stereo and the rest stereo
# (libtwolame, 128 kbit/s = 384 B frames): every built silence frame has
# the header of the frame behind it and a valid CRC.
if ffmpeg -hide_banner -encoders 2>/dev/null | grep -q libtwolame; then
    FS=384
    ffmpeg -v error -y -f lavfi -i "sine=f=440:r=48000" -f lavfi -i "sine=f=660:r=48000" \
        -filter_complex "[0][1]amerge=inputs=2" -t 2.4 -c:a libtwolame -b:a 128k \
        -mode joint_stereo -error_protection 1 "$WORK/crc.mp2" || { echo "FAIL: ffmpeg libtwolame"; exit 1; }
    NC=$(( $(stat -c %s "$WORK/crc.mp2") / FS ))
    { echo "s 2"; for i in $(seq 1 50); do echo "k $FS"; done; echo "s 3"; for i in $(seq 51 "$NC"); do echo "k $FS"; done; } > "$WORK/plan5.txt"
    "$BIN" -p "$WORK/plan5.txt" -s "$WORK/sil.mp2" "$WORK/crc.mp2" "$WORK/out5.mp2" > "$WORK/stats5.txt" 2>&1
    "$BIN" -a "$WORK/out5.mp2" > "$WORK/analyze5.txt" 2>&1; ARC=$?
    ERRS=$(ffmpeg -nostdin -v error -i "$WORK/out5.mp2" -f null - 2>&1 | wc -l)
    python3 - "$WORK" "$FS" <<'EOF' && [ "$ARC" = 0 ] && [ "$ERRS" = 0 ] && [ "$(first_pos "$WORK/out5.mp2")" = 0 ] \
      && ok "CRC track with a joint-stereo frame: silence frames carry the neighbour's header and a valid CRC" \
      || bad "CRC + joint stereo: analyze rc=$ARC ($(grep crc_bad "$WORK/analyze5.txt")), $ERRS decoder error line(s), first packet at byte $(first_pos "$WORK/out5.mp2")"
import sys
w, fs = sys.argv[1], int(sys.argv[2])
src = open(f"{w}/crc.mp2", "rb").read(); out = open(f"{w}/out5.mp2", "rb").read()
f = lambda d, i: d[i*fs:(i+1)*fs]
assert src[1] == 0xFC and (src[3] >> 6) == 1, src[:4].hex()        # frame 0 really has CRC and joint stereo
for i, nxt in ((0, 0), (1, 0), (52, 50), (53, 50), (54, 50)):       # silence frame -> the source frame behind it
    fr = f(out, i)
    assert fr[:4] == f(src, nxt)[:4] and fr[6:] == bytes(fs - 6), (i, fr[:8].hex(), f(src, nxt)[:4].hex())
assert f(out, 2) == f(src, 0) and f(out, 55) == f(src, 50)
EOF
else
    echo "note: ffmpeg has no libtwolame - CRC / joint stereo case not run"
fi

echo "RESULT: $PASS passed, $FAIL failed"
[ "$FAIL" = 0 ]
