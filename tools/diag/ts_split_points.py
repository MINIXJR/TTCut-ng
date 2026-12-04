#!/usr/bin/env python3
# ts_split_points.py - find TS packet indices inside an audio PES, for gates
# that split a generated recording the way VDR's size split does.
#
#   points <ts> <frac>...    for each fraction f, the first split index k with
#                            k >= f * packets where packet k-1 starts a PES of
#                            an audio PID (stream_id 0xC0-0xDF or 0xBD, PES
#                            length > 0) and packet k is not the next start of
#                            that PID - the PES continues behind the split.
#                            Prints "k pid" per fraction.
#   trunc <in> <out> <pid>   copy <in> without the packets of <pid> that come
#                            before its first PES start: the file then starts
#                            as if the tail of that PES had been cut away.
#
# An independent walk on purpose: the gates check ttcut-pts-analyze and
# ttcut-demux against it, so it shares no code with them.
import sys

TS = 188


def packets(data):
    for off in range(0, len(data) - TS + 1, TS):
        yield off // TS, data[off:off + TS]


def pid_of(p):
    return ((p[1] & 0x1F) << 8) | p[2]


def payload(p):
    afc = (p[3] >> 4) & 3
    if not afc & 1:
        return b''
    i = 4 + (1 + p[4] if afc & 2 else 0)
    return p[i:] if i < TS else b''


def is_audio_pes_start(p):
    if p[0] != 0x47 or not p[1] & 0x40:
        return False
    x = payload(p)
    if len(x) < 6 or x[:3] != b'\0\0\1':
        return False
    sid = x[3]
    return (0xC0 <= sid <= 0xDF or sid == 0xBD) and ((x[4] << 8) | x[5]) > 0


def points(path, fracs):
    data = open(path, 'rb').read()
    pk = list(packets(data))
    n = len(pk)
    for f in fracs:
        want = int(float(f) * n)
        found = None
        for k in range(max(want, 1), n):
            prev = pk[k - 1][1]
            if not is_audio_pes_start(prev):
                continue
            pid = pid_of(prev)
            # the PES continues: a later packet of this PID before its next start
            for j in range(k, n):
                q = pk[j][1]
                if pid_of(q) != pid:
                    continue
                if not q[1] & 0x40:
                    found = (k, pid)
                break
            if found:
                break
        if not found:
            sys.exit('no split point inside an audio PES behind fraction %s' % f)
        print(found[0], found[1])


def trunc(src, dst, pid):
    data = open(src, 'rb').read()
    out = bytearray()
    seen_start = False
    for _, p in packets(data):
        if pid_of(p) == pid and not seen_start:
            if p[1] & 0x40:
                seen_start = True
            else:
                continue
        out += p
    open(dst, 'wb').write(out)


if __name__ == '__main__':
    if len(sys.argv) >= 4 and sys.argv[1] == 'points':
        points(sys.argv[2], sys.argv[3:])
    elif len(sys.argv) == 5 and sys.argv[1] == 'trunc':
        trunc(sys.argv[2], sys.argv[3], int(sys.argv[4]))
    else:
        sys.exit(__doc__ if __doc__ else 'usage: points <ts> <frac>... | trunc <in> <out> <pid>')
