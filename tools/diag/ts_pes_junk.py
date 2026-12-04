#!/usr/bin/env python3
# ts_pes_junk.py - put junk into one audio PES of a transport stream, the way
# a DVB reception fault leaves it (gate demux_damaged_packets).
#
#   ts_pes_junk.py <in> <out> <pid> <frac> <nbytes>
#
# Takes the PES of <pid> that starts at fraction <frac> of that PID's PES
# starts, inserts <nbytes> bytes 0x55 behind its first frame (MP2 or AC3,
# frame size from the header) and packs the PES again: PES length + nbytes
# when it is non-zero, the last TS packet filled by adaptation-field
# stuffing, the continuity counter of every later packet of the PID shifted
# by the packets added. Every other byte of the stream stays as it was.
# Prints the index of the PES's first TS packet.
#
# Measured 2026-12-04 (ffmpeg 9.1, mp2 192k in mpegts): ffprobe then shows
# one audio packet of frame + nbytes, junk in front of the frame, with the
# packet count and every PTS unchanged.
import sys

TS = 188


def pid_of(p):
    return ((p[1] & 0x1F) << 8) | p[2]


def payload_at(p):
    afc = (p[3] >> 4) & 3
    if not afc & 1:
        return TS
    return 4 + (1 + p[4] if afc & 2 else 0)


MP2_KBPS = [0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384]
MP2_RATE = [44100, 48000, 32000]
AC3_WORDS_48K = [64, 64, 80, 80, 96, 96, 112, 112, 128, 128, 160, 160, 192, 192, 224, 224,
                 256, 256, 320, 320, 384, 384, 448, 448, 512, 512, 640, 640, 768, 768,
                 896, 896, 1024, 1024, 1152, 1152, 1280, 1280]


def frame_size(b):
    """Size of the MP2 (layer II) or AC3 (48 kHz) frame at b."""
    if b[0] == 0xFF and (b[1] & 0xE0) == 0xE0:
        kbps = MP2_KBPS[b[2] >> 4]
        rate = MP2_RATE[(b[2] >> 2) & 3]
        return 144000 * kbps // rate + ((b[2] >> 1) & 1)
    if b[0] == 0x0B and b[1] == 0x77:
        if b[4] >> 6 != 0:
            sys.exit('AC3 frame is not 48 kHz')
        return AC3_WORDS_48K[b[4] & 0x3F] * 2
    sys.exit('no MP2/AC3 frame at the PES payload start: %s' % b[:4].hex())


def main(src, dst, pid, frac, nbytes):
    data = open(src, 'rb').read()
    pk = [data[i:i + TS] for i in range(0, len(data) - TS + 1, TS)]
    starts = [i for i, p in enumerate(pk) if pid_of(p) == pid and p[1] & 0x40]
    if len(starts) < 3:
        sys.exit('PID %d has fewer than 3 PES starts' % pid)
    k = min(int(len(starts) * frac), len(starts) - 2)
    first, nxt = starts[k], starts[k + 1]
    idx = [i for i in range(first, nxt) if pid_of(pk[i]) == pid]
    pes = b''.join(pk[i][payload_at(pk[i]):] for i in idx)
    body = 9 + pes[8]
    at = body + frame_size(pes[body:body + 8])
    pes = pes[:at] + b'\x55' * nbytes + pes[at:]
    length = (pes[4] << 8) | pes[5]
    if length:
        length += nbytes
        if length > 0xFFFF:
            sys.exit('PES length overflows')
        pes = pes[:4] + bytes([length >> 8, length & 0xFF]) + pes[6:]
    cc = pk[first][3] & 0x0F
    out = []
    pos = 0
    while pos < len(pes):
        chunk = pes[pos:pos + 184]
        pos += len(chunk)
        head = bytes([0x47, (0x40 if not out else 0) | (pid >> 8), pid & 0xFF])
        if len(chunk) < 184:
            stuff = 184 - len(chunk) - 1
            af = bytes([stuff]) + (bytes([0]) + b'\xFF' * (stuff - 1) if stuff > 0 else b'')
            out.append(head + bytes([0x30 | cc]) + af + chunk)
        else:
            out.append(head + bytes([0x10 | cc]) + chunk)
        cc = (cc + 1) & 0x0F
    extra = len(out) - len(idx)
    taken = set(idx)
    res = []
    for i, p in enumerate(pk):
        if i in taken:
            if i == first:
                res += out
            continue
        if pid_of(p) == pid and i > idx[-1] and extra:
            p = p[:3] + bytes([(p[3] & 0xF0) | ((p[3] + extra) & 0x0F)]) + p[4:]
        res.append(p)
    open(dst, 'wb').write(b''.join(res))
    print(first)


if __name__ == '__main__':
    if len(sys.argv) != 6:
        sys.exit('usage: ts_pes_junk.py <in> <out> <pid> <frac> <nbytes>')
    main(sys.argv[1], sys.argv[2], int(sys.argv[3], 0), float(sys.argv[4]), int(sys.argv[5]))
