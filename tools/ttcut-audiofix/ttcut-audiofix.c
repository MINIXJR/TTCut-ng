/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

/* ttcut-audiofix - structural sanitizer for MP2/AC3/E-AC3 elementary streams.
 * Walks the ES frame by frame, drops junk bytes between valid frames,
 * reports CRC-damaged frames. No re-encode. Exit: 0 clean, 1 defects
 * found/fixed, 2 error. A third mode (-p) assembles an ES from a slot plan
 * that ttcut-demux computed (keep / drop / silence per frame).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <getopt.h>
#include <sys/mman.h>
#include <sys/stat.h>

#define RESYNC_CONFIRM 3        /* aufeinanderfolgende gueltige Rahmen fuer Wiedereinstieg */
#define BASELINE_FRAMES 3       /* Rahmen fuer die Codec-Baseline */
#define MAX_REPORT_ITEMS 100000 /* Deckel wie TTESInfo maxExtraFrames */

typedef struct {
    uint32_t frame_size;      /* bytes */
    uint32_t samples;         /* samples this frame represents (0 = dependent substream, no time) */
    uint32_t samplerate;
    uint32_t bitrate_kbps;    /* MP2: from the header; the CRC span depends on it */
    uint8_t  layer, version, bsid, acmod;
    bool     crc_present;
} frame_info_t;

typedef struct {
    const char *name;
    /* >0 = frame size; 0 = no valid frame at p; parses header only, len is remaining bytes */
    ssize_t (*parse_frame)(const uint8_t *p, size_t len, frame_info_t *out);
    /* true = CRC ok or no CRC present. MP2 real since Task 3, AC3 real
     * since Task 4; E-AC3 stub (always true) until Task 5. */
    bool (*check_crc)(const uint8_t *p, size_t frame_len, const frame_info_t *fi);
    /* Folge-/Resync-Regel gegen Baseline */
    bool (*params_plausible)(const frame_info_t *ref, const frame_info_t *cur);
    /* Assemble mode: builds a silent frame with the header of the frame at
     * tmpl into out (cap bytes) and returns its size, 0 when it cannot.
     * NULL = the codec has no builder, the -s silence frame is used. */
    size_t (*make_silence)(const uint8_t *tmpl, size_t tmpl_len, uint8_t *out, size_t cap);
} codec_ops_t;

/* ---------- CRC-16, ISO/IEC 11172-3 Annex A (x^16+x^15+x^2+1, 0x8005) ----------
 * Bit-serial, MSB-first, no reflection. Shared by MP2 (this file, Task 3) and
 * AC3/E-AC3 (Task 4/5, same polynomial per ATSC A/52 Annex A). */
static uint16_t crc16_msb_bits(uint16_t crc, const uint8_t *d, size_t nbits)
{
    for (size_t i = 0; i < nbits; i++) {
        int bit    = (d[i >> 3] >> (7 - (i & 7))) & 1;
        int outbit = (crc >> 15) & 1;
        crc = (uint16_t)(crc << 1);
        if (outbit ^ bit) crc ^= 0x8005;
    }
    return crc;
}

static uint16_t crc16_msb(uint16_t crc, const uint8_t *d, size_t nbytes)
{
    return crc16_msb_bits(crc, d, nbytes * 8);
}

/* ---------- MP2 (MPEG-1 Audio Layer II) ---------- */
static const int mp2_bitrate_kbps[] = {0,32,48,56,64,80,96,112,128,160,192,224,256,320,384};
static const int mp2_samplerate[]   = {44100,48000,32000,0};

/* Allocation tables transcribed from libtwolame 0.4.0 (deb-multimedia source
 * package twolame-dmo, `apt source libtwolame0`), libtwolame/encode.c: nbal[],
 * line[5][SBLIMIT], table_sblimit[] (== ISO 11172-3 Tables B.2a-d + the MPEG-2
 * LSF table, unreachable here since mp2_parse_frame accepts MPEG-1 only) and
 * get_js_bound()'s jsb_table[]. Table selection rule below mirrors
 * twolame_encode_init()'s MPEG-1 branch (encode.c ~195-210). Verified against
 * real libtwolame output: encoding the Tux test clip with
 * `-c:a libtwolame -error_protection 1` and recomputing the CRC for 400
 * consecutive frames reproduced the stored CRC in every frame (see
 * task-3-report.md). */
static const int mp2_crc_nbal[9] = { 4, 4, 3, 2, 4, 3, 4, 3, 2 };
static const int mp2_crc_line[5][32] = {
    {  0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3,-1,-1,-1,-1,-1 },
    {  0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3,-1,-1 },
    {  4, 4, 5, 5, 5, 5, 5, 5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1 },
    {  4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1 },
    {  6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8 },
};
static const int mp2_crc_sblimit[5] = {27,30,8,12,30};
static const int mp2_crc_jsb[4]     = {4,8,12,16};

static ssize_t mp2_parse_frame(const uint8_t *p, size_t len, frame_info_t *out)
{
    if (len < 4) return 0;
    if (p[0] != 0xFF || (p[1] & 0xE0) != 0xE0) return 0;
    int version = (p[1] >> 3) & 0x03;   /* 3 = MPEG-1 */
    int layer   = (p[1] >> 1) & 0x03;   /* 2 = Layer II */
    if (version != 3 || layer != 2) return 0;   /* nur MPEG-1 Layer II (DVB) */
    int prot    = p[1] & 0x01;          /* 0 = CRC vorhanden */
    int br_idx  = (p[2] >> 4) & 0x0F;
    int sr_idx  = (p[2] >> 2) & 0x03;
    int padding = (p[2] >> 1) & 0x01;
    if (br_idx == 0 || br_idx == 15 || sr_idx == 3) return 0; /* free format/invalid */
    int bitrate = mp2_bitrate_kbps[br_idx] * 1000;
    int sr      = mp2_samplerate[sr_idx];
    out->frame_size  = 144 * bitrate / sr + padding;
    out->samples     = 1152;
    out->samplerate  = sr;
    out->bitrate_kbps = mp2_bitrate_kbps[br_idx];
    out->layer       = 2;
    out->version     = 1;
    out->bsid        = 0;
    out->acmod       = (p[3] >> 6) & 0x03;  /* channel mode */
    out->crc_present = (prot == 0);
    if (out->frame_size < 24 || out->frame_size > len) return 0; /* Rahmen ragt ueber EOF */
    return (ssize_t)out->frame_size;
}

/* MSB-first bit reader bounded to [0, len*8). Runs off the end of the
 * frame -> *ok=false (truncated/corrupted bit-allocation area, not a crash). */
static unsigned mp2_read_bits(const uint8_t *p, size_t len, size_t *bitpos, int n, bool *ok)
{
    unsigned v = 0;
    for (int i = 0; i < n; i++) {
        size_t bytepos = *bitpos >> 3;
        if (bytepos >= len) { *ok = false; return 0; }
        v = (v << 1) | (unsigned)((p[bytepos] >> (7 - (*bitpos & 7))) & 1);
        (*bitpos)++;
    }
    return v;
}

/* CRC of the frame at p as the encoder computes it; false when the protected
 * area cannot be walked (truncated or corrupted bit allocation). */
static bool mp2_compute_crc(const uint8_t *p, size_t fs, const frame_info_t *fi, uint16_t *crc_out)
{
    int mode     = (p[3] >> 6) & 0x03;   /* 0 stereo, 1 joint stereo, 2 dual, 3 mono */
    int mode_ext = (p[3] >> 4) & 0x03;
    int bitrate  = (int)fi->bitrate_kbps;  /* parsed by mp2_parse_frame */
    int sr       = (int)fi->samplerate;
    if (bitrate <= 0 || sr <= 0) return false;   /* mp2_parse_frame already excludes this */

    int nch       = (mode == 3) ? 1 : 2;
    int br_per_ch = bitrate / nch;
    int sfrq      = sr / 1000;

    /* Table selection, ISO 11172-3 / libtwolame twolame_encode_init() MPEG-1 branch. */
    int tablenum;
    if ((sfrq == 48 && br_per_ch >= 56) || (br_per_ch >= 56 && br_per_ch <= 80))
        tablenum = 0;
    else if (sfrq != 48 && br_per_ch >= 96)
        tablenum = 1;
    else if (sfrq != 32 && br_per_ch <= 48)
        tablenum = 2;
    else
        tablenum = 3;

    int sblimit = mp2_crc_sblimit[tablenum];
    int jsbound = (mode == 1) ? mp2_crc_jsb[mode_ext] : sblimit;   /* 1 = joint stereo */

    /* Walk the bit-allocation area to find N, the length of the CRC-protected
     * data region (bit-alloc + SCFSI bits only — the scale factors themselves
     * are NOT covered, ISO 11172-3 Annex A). */
    bool ok = true;
    size_t bitpos = 6 * 8;
    int bit_alloc[2][32] = {{0}};
    for (int sb = 0; sb < sblimit && ok; sb++) {
        int chan_count = (mode == 1 && sb >= jsbound) ? 1 : nch;
        for (int ch = 0; ch < chan_count; ch++)
            bit_alloc[ch][sb] = (int)mp2_read_bits(p, fs, &bitpos,
                mp2_crc_nbal[mp2_crc_line[tablenum][sb]], &ok);
        if (mode == 1 && sb >= jsbound)
            bit_alloc[1][sb] = bit_alloc[0][sb];   /* shared allocation above jsbound */
    }
    if (!ok) return false;
    for (int sb = 0; sb < sblimit; sb++)
        for (int ch = 0; ch < nch; ch++)
            if (bit_alloc[ch][sb] != 0) bitpos += 2;   /* SCFSI: counted, not decoded */

    if ((bitpos >> 3) > fs) return false;   /* protected area runs past this frame */

    size_t nbits = bitpos - 6 * 8;
    uint16_t crc = crc16_msb(0xFFFF, p + 2, 2);
    *crc_out = crc16_msb_bits(crc, p + 6, nbits);
    return true;
}

static bool mp2_check_crc(const uint8_t *p, size_t fs, const frame_info_t *fi)
{
    if (!fi->crc_present) return true;
    uint16_t crc;
    if (!mp2_compute_crc(p, fs, fi, &crc)) return false;
    return crc == (uint16_t)(((unsigned)p[4] << 8) | p[5]);
}

/* A silent Layer II frame with the header of the frame at tmpl: nothing is
 * allocated in any subband, so no scale factors and no samples follow and
 * the rest of the frame is zero - valid for every mode and bitrate. The
 * padding bit is cleared; a CRC is written when the track carries one.
 *
 * Why not the encoder's silence frame: its header differs from a
 * broadcaster's (ffmpeg sets the "original" bit; the mode may differ too),
 * and libavformat skips the first MP2 frame of a file when the second one
 * has another mode, copyright, original or emphasis field. One leading
 * silence frame then shifted every timestamp TTCut-ng reads by one frame
 * (measured 2026-10-08: the cut started 24 ms late). */
static size_t mp2_make_silence(const uint8_t *tmpl, size_t tmpl_len, uint8_t *out, size_t cap)
{
    if (tmpl_len < 4 || cap < 6) return 0;
    memset(out, 0, cap);
    out[0] = tmpl[0];
    out[1] = tmpl[1];
    out[2] = (uint8_t)(tmpl[2] & ~0x02);
    out[3] = tmpl[3];
    frame_info_t fi;
    ssize_t fs = mp2_parse_frame(out, cap, &fi);
    if (fs <= 0) return 0;
    if (fi.crc_present) {
        uint16_t crc;
        if (!mp2_compute_crc(out, (size_t)fs, &fi, &crc)) return 0;
        out[4] = (uint8_t)(crc >> 8);
        out[5] = (uint8_t)(crc & 0xFF);
    }
    return (size_t)fs;
}

static bool mp2_params_plausible(const frame_info_t *ref, const frame_info_t *cur)
{
    /* Konstant je Spur: Samplerate, Layer, Version. Bitrate darf variieren. */
    return cur->samplerate == ref->samplerate
        && cur->layer      == ref->layer
        && cur->version    == ref->version;
}

static const codec_ops_t mp2_ops = { "mp2", mp2_parse_frame, mp2_check_crc, mp2_params_plausible, mp2_make_silence };

/* ---------- AC3 (ATSC A/52) ---------- */

/* Frame size table (words; bytes = words*2), indexed [frmsizecod][fscod]
 * (fscod 0=48kHz, 1=44.1kHz, 2=32kHz). Verified against
 * /usr/local/src/ffmpeg-src/libavcodec/ac3tab.c ff_ac3_frame_size_tab[38][3]
 * (local ffmpeg 9.0.1 source checkout, deb-multimedia ffmpeg-dmo package
 * source) -- that table is itself ATSC A/52 Table 5.18. The 48kHz column
 * also matches tools/ttcut-ac3fix/ttcut-ac3fix.c ac3_frame_sizes_48k[].
 * The 44.1kHz column carries the +1-word padding on odd frmsizecod
 * (69/70, 87/88, 104/105, ...). */
static const uint16_t ac3_frame_size_tab[38][3] = {
    { 64,   69,   96   }, { 64,   70,   96   },
    { 80,   87,   120  }, { 80,   88,   120  },
    { 96,   104,  144  }, { 96,   105,  144  },
    { 112,  121,  168  }, { 112,  122,  168  },
    { 128,  139,  192  }, { 128,  140,  192  },
    { 160,  174,  240  }, { 160,  175,  240  },
    { 192,  208,  288  }, { 192,  209,  288  },
    { 224,  243,  336  }, { 224,  244,  336  },
    { 256,  278,  384  }, { 256,  279,  384  },
    { 320,  348,  480  }, { 320,  349,  480  },
    { 384,  417,  576  }, { 384,  418,  576  },
    { 448,  487,  672  }, { 448,  488,  672  },
    { 512,  557,  768  }, { 512,  558,  768  },
    { 640,  696,  960  }, { 640,  697,  960  },
    { 768,  835,  1152 }, { 768,  836,  1152 },
    { 896,  975,  1344 }, { 896,  976,  1344 },
    { 1024, 1114, 1536 }, { 1024, 1115, 1536 },
    { 1152, 1253, 1728 }, { 1152, 1254, 1728 },
    { 1280, 1393, 1920 }, { 1280, 1394, 1920 },
};

static const int ac3_samplerate[] = { 48000, 44100, 32000 };

static uint32_t ac3_frame_size_words(int fscod, int frmsizecod)
{
    return ac3_frame_size_tab[frmsizecod][fscod];
}

static ssize_t ac3_parse_frame(const uint8_t *p, size_t len, frame_info_t *out)
{
    if (len < 8) return 0;
    if (p[0] != 0x0B || p[1] != 0x77) return 0;
    uint8_t bsid = (p[5] >> 3) & 0x1F;
    if (bsid <= 8) {
        int fscod = (p[4] >> 6) & 0x03;
        int frmsizecod = p[4] & 0x3F;
        if (fscod == 3 || frmsizecod >= 38) return 0;
        uint32_t words = ac3_frame_size_words(fscod, frmsizecod);
        out->frame_size  = words * 2;
        out->samples     = 1536;
        out->samplerate  = ac3_samplerate[fscod];
        out->bsid        = bsid;
        out->acmod       = (p[6] >> 5) & 0x07;
        out->crc_present = true;
        out->layer = 0; out->version = 0;
        if (out->frame_size > len) return 0;
        return (ssize_t)out->frame_size;
    }
    if (bsid >= 11 && bsid <= 16) {
        /* E-AC3 (ATSC A/52 Annex E). Byte 2: strmtyp(2) substreamid(3)
         * frmsiz[10:8](3) ; Byte 3: frmsiz[7:0]. Byte 4: fscod(2) then
         * fscod==3 ? fscod2(2) : numblkscod(2). */
        int strmtyp     = (p[2] >> 6) & 0x03;
        int substreamid = (p[2] >> 3) & 0x07;
        uint32_t frmsiz = ((uint32_t)(p[2] & 0x07) << 8) | p[3];
        out->frame_size = (frmsiz + 1) * 2;
        int fscod = (p[4] >> 6) & 0x03;
        int numblks;
        int sr;
        if (fscod == 3) {
            int fscod2 = (p[4] >> 4) & 0x03;
            if (fscod2 == 3) return 0;
            sr = (int[]){24000,22050,16000}[fscod2];
            numblks = 6;
        } else {
            sr = (int[]){48000,44100,32000}[fscod];
            numblks = (int[]){1,2,3,6}[(p[4] >> 4) & 0x03];
        }
        if (strmtyp == 3) return 0;
        out->samplerate  = sr;
        out->samples     = (strmtyp == 1) ? 0 : (uint32_t)numblks * 256; /* dependent: keine Zeit */
        out->bsid        = bsid;
        out->crc_present = true;
        out->acmod = 0; out->layer = 0; out->version = 0;
        (void)substreamid;
        if (out->frame_size > len) return 0;
        return (ssize_t)out->frame_size;
    }
    return 0;
}

/* E-AC3 CRC (ATSC A/52 Annex E, addr1.5 / crc note in Annex A): CRC-16
 * (poly 0x8005, init 0) over the WHOLE syncframe from byte 2 up to and
 * including the trailing CRC word (byte frame_size-2 .. frame_size-1) --
 * result 0 for an intact frame. Unlike legacy AC3's crc1/crc2 split
 * (checked twice over sub-regions), E-AC3 carries exactly one CRC word,
 * at the very end of the frame. Scope calibrated against the SES-UHD-Demo
 * E-AC3 track (gate Check 12): a wrong start byte or init value would flag
 * every frame as CRC-bad on that clean, real-world material. */
static bool eac3_check_crc(const uint8_t *p, size_t fs)
{
    return crc16_msb(0, p + 2, fs - 2) == 0;
}

static bool ac3_check_crc(const uint8_t *p, size_t fs, const frame_info_t *fi)
{
    if (fi->bsid >= 11) return eac3_check_crc(p, fs);  /* Task 5 */
    /* A/52 7.10: crc1 covers the first 5/8 of the syncframe (16-bit words),
     * starting right after the sync word and including the crc1 field
     * itself -- self-checking CRC-16 (poly 0x8005, init 0): result 0 for
     * an intact frame. crc2 is the same CRC over the whole frame (byte 2
     * .. frame_size-1). crc2 matches ffmpeg's own AC3 decoder check
     * (libavcodec/ac3dec.c: av_crc(AV_CRC_16_ANSI, 0, &buf[2],
     * frame_size-2)) -- AV_CRC_16_ANSI is exactly this poly/init/MSB-first,
     * non-reflected combination (libavutil/crc.c:
     * DECLARE_CRC_INIT_TABLE_ONCE(AV_CRC_16_ANSI, 0, 16, 0x8005)),
     * confirmed in the local ffmpeg source tree. ffmpeg's decoder does not
     * implement crc1 (early-abort check, obsolete for software decoders);
     * verified empirically here instead (gate Check 8: real DVB AC3
     * material, exit 0 -- a wrong crc1 scope would flag every frame). */
    size_t words = fs / 2;
    size_t w58   = (words >> 1) + (words >> 3);
    if (crc16_msb(0, p + 2, w58 * 2 - 2) != 0) return false;
    if (crc16_msb(0, p + 2, fs - 2) != 0) return false;
    return true;
}

static bool ac3_params_plausible(const frame_info_t *ref, const frame_info_t *cur)
{
    /* acmod DARF je Rahmen wechseln (DVB-Fall, siehe Spec). frame_size darf
     * variieren (E-AC3, Task 5). Konstant: Samplerate. */
    return cur->samplerate == ref->samplerate;
}

static const codec_ops_t ac3_ops = { "ac3", ac3_parse_frame, ac3_check_crc, ac3_params_plausible, NULL };

static const codec_ops_t *all_ops[] = { &mp2_ops, &ac3_ops, NULL };

/* ---------- Walk-Kern ---------- */
typedef struct {
    uint64_t total_frames, total_samples, junk_bytes, dropped_frames, crc_bad;
    uint32_t samplerate; /* aus dem ERSTEN gueltigen Rahmen; 0 solange keiner geparst wurde */
    uint32_t ref_frame_size; /* Groesse des ERSTEN gueltigen Rahmens; Schwelle fuer
                              * angeschnittene Raender. DVB liefert CBR, damit ist sie
                              * exakt; bei VBR ist sie eine Naeherung, was fuer ein
                              * "kleiner als ein Rahmen" genuegt. 0 = kein Rahmen geparst. */
    uint8_t  bsid;        /* aus dem ERSTEN gueltigen Rahmen (AC3: <=8 vs. E-AC3 11-16) */
    /* Report-Listen: dynamische Arrays (malloc/realloc), Deckel MAX_REPORT_ITEMS */
    struct { uint64_t frame_idx; uint64_t ms; uint32_t bytes; } *junk;  size_t njunk;
    struct { uint64_t frame_idx; uint64_t ms; } *crcbad;                size_t ncrc;
} walk_stats_t;

/* Prueft ab p eine Kette von n gueltigen, plausiblen Rahmen (fuer Resync
 * und Codec-Erkennung). ref==NULL: erster Rahmen der Kette wird Referenz. */
static bool confirm_chain(const codec_ops_t *ops, const uint8_t *p, size_t len,
                          const frame_info_t *ref, int n)
{
    frame_info_t local_ref, fi;
    size_t pos = 0;
    for (int i = 0; i < n; i++) {
        ssize_t fs = ops->parse_frame(p + pos, len - pos, &fi);
        /* Kette am EOF: weniger als n Rahmen Platz -> gelten lassen, wenn
         * alles bis EOF gueltig war (sonst ist ein sauberes Dateiende
         * faelschlich Muell). */
        if (fs == 0) return (pos > 0 && pos == len) ? true : false;
        if (ref == NULL && i == 0) { local_ref = fi; ref = &local_ref; }
        if (!ops->params_plausible(ref, &fi)) return false;
        pos += (size_t)fs;
        if (pos > len) return false;
    }
    return true;
}

/* Codec-Erkennung: erste Ops, deren Kette an einem Offset < PROBE_WINDOW
 * bestaetigt; bei mehreren gewinnt der fruehere Offset. */
#define PROBE_WINDOW (1024*1024)
static const codec_ops_t *detect_codec(const uint8_t *p, size_t len, size_t *start)
{
    size_t limit = len < PROBE_WINDOW ? len : PROBE_WINDOW;
    for (size_t off = 0; off < limit; off++)
        for (int i = 0; all_ops[i]; i++)
            if (confirm_chain(all_ops[i], p + off, len - off, NULL, RESYNC_CONFIRM)) {
                *start = off;
                return all_ops[i];
            }
    return NULL;
}

/* Haengt ein Element an eine gedeckelte Report-Liste an und liefert den
 * Zeiger darauf; NULL ueber MAX_REPORT_ITEMS hinaus oder wenn die Allokation
 * fehlschlaegt (die laufende Summe des Aufrufers steht dann trotzdem). */
static void *report_append(void **list, size_t *n, size_t elem_size)
{
    if (*n >= MAX_REPORT_ITEMS) return NULL;
    void *tmp = realloc(*list, (*n + 1) * elem_size);
    if (!tmp) return NULL;
    *list = tmp;
    return (char *)tmp + (*n)++ * elem_size;
}

/* Haengt einen Muellbereich an. Ueber MAX_REPORT_ITEMS hinaus wird nur noch
 * die Summe (junk_bytes) fortgeschrieben, die Liste bleibt gedeckelt. */
static void record_junk(walk_stats_t *st, uint64_t frame_idx, uint64_t ms, uint32_t bytes)
{
    st->junk_bytes += bytes;
    const void *slot = report_append((void **)&st->junk, &st->njunk, sizeof(*st->junk));
    if (!slot) return;
    st->junk[st->njunk - 1].frame_idx = frame_idx;
    st->junk[st->njunk - 1].ms        = ms;
    st->junk[st->njunk - 1].bytes     = bytes;
}

/* Haengt einen CRC-defekten Rahmen an. Gleicher Deckel-Mechanismus wie
 * record_junk. */
static void record_crc_bad(walk_stats_t *st, uint64_t frame_idx, uint64_t ms)
{
    st->crc_bad++;
    const void *slot = report_append((void **)&st->crcbad, &st->ncrc, sizeof(*st->crcbad));
    if (!slot) return;
    st->crcbad[st->ncrc - 1].frame_idx = frame_idx;
    st->crcbad[st->ncrc - 1].ms        = ms;
}

/* Aktuelle Zeitposition in ms, aus den bereits gezaehlten Samples und der
 * Samplerate des ersten gueltigen Rahmens. Ganzzahlig gerundet. */
static uint64_t current_ms(const walk_stats_t *st)
{
    if (st->samplerate == 0) return 0;
    return (uint64_t)((double)st->total_samples * 1000.0 / st->samplerate + 0.5);
}

/* Der eigentliche Walk. sink==NULL: analyze. sink!=NULL: gueltige Rahmen
 * dorthin schreiben (Task 2). Rueckgabe wie Exit-Code (0/1/2). */
static int walk(const codec_ops_t *ops, const uint8_t *p, size_t len,
                size_t start, FILE *sink, walk_stats_t *st)
{
    frame_info_t baseline, fi;
    bool have_baseline = false;
    size_t pos = start;
    if (start > 0) { /* Muell am Dateianfang */
        record_junk(st, 0, 0, (uint32_t)start);
    }
    while (pos < len) {
        ssize_t fs;
        if (have_baseline) {
            fs = ops->parse_frame(p + pos, len - pos, &fi);
            if (fs > 0 && !ops->params_plausible(&baseline, &fi))
                fs = 0;
        } else {
            fs = ops->parse_frame(p + pos, len - pos, &fi);
        }
        if (fs > 0) {
            /* Zeitrechnung beginnt am ERSTEN gueltigen Rahmen, unabhaengig
             * von der Plausibilitaets-Baseline (die weiter BASELINE_FRAMES
             * braucht) - sonst melden Muell/CRC-Funde vor Rahmen 3 faelschlich
             * ms=0. */
            if (st->total_frames == 0) {
                st->samplerate = fi.samplerate; st->bsid = fi.bsid;
                st->ref_frame_size = (uint32_t)fs;
            }
            if (!have_baseline && st->total_frames + 1 >= BASELINE_FRAMES)
                { baseline = fi; have_baseline = true; }
            if (!ops->check_crc(p + pos, (size_t)fs, &fi))
                record_crc_bad(st, st->total_frames, current_ms(st));
            if (sink && fwrite(p + pos, 1, (size_t)fs, sink) != (size_t)fs)
                return 2;
            st->total_frames++;
            if (fi.samples) st->total_samples += fi.samples;  /* nur unabhaengige Frames */
            pos += (size_t)fs;
            continue;
        }
        /* Kein gueltiger Rahmen: Muell oder abgeschnittener letzter Rahmen */
        size_t junk_start = pos;
        size_t next = pos + 1;
        while (next < len
               && !confirm_chain(ops, p + next, len - next,
                                 have_baseline ? &baseline : NULL, RESYNC_CONFIRM))
            next++;
        if (next >= len) {
            /* Rest der Datei ist Muell/abgeschnitten */
            record_junk(st, st->total_frames, current_ms(st), (uint32_t)(len - junk_start));
            st->dropped_frames++;   /* angeschnittener letzter Rahmen */
            pos = len;
        } else {
            record_junk(st, st->total_frames, current_ms(st), (uint32_t)(next - junk_start));
            pos = next;
        }
    }
    return (st->njunk || st->ncrc) ? 1 : 0;
}

/* ---------- Report ---------- */
static void print_report(const codec_ops_t *ops, const walk_stats_t *st)
{
    /* ac3_ops covers both legacy AC3 (bsid <= 8) and E-AC3 (bsid 11-16);
     * the report distinguishes them by the first valid frame's bsid. */
    const char *name = (ops == &ac3_ops && st->bsid >= 11) ? "eac3" : ops->name;
    printf("codec=%s\n", name);
    printf("total_frames=%" PRIu64 "\n", st->total_frames);
    printf("total_ms=%" PRIu64 "\n", current_ms(st));

    /* Ein VDR-Mitschnitt beginnt und endet mitten im Rahmen; der angeschnittene
     * Rest ist kein gueltiger Rahmen und landete darum wie jeder Defekt in
     * junk_regions -> ttcut-demux machte daraus audio_N_corrupt_ranges und
     * TTCut-ng zeigte auf praktisch jeder Aufnahme einen "Tonstoerungen"-
     * Marker. Solche Raender werden hier getrennt ausgewiesen: entfernt werden
     * sie weiterhin (der Exit-Code bleibt unberuehrt, sonst repariert
     * ttcut-demux gar nicht mehr), gemeldet werden sie nicht mehr als Defekt.
     * Rand heisst: vor dem ersten oder nach dem letzten gueltigen Rahmen UND
     * kleiner als ein Rahmen. Ist mehr als ein Rahmen betroffen, war das kein
     * sauberer Schnitt, sondern Schaden - der bleibt sichtbar. */
    uint64_t edge_bytes = 0;

    printf("junk_regions=");
    bool first_junk = true;
    for (size_t i = 0; i < st->njunk; i++) {
        const uint64_t idx = st->junk[i].frame_idx;
        const bool at_edge = (idx == 0 || idx == st->total_frames)
                          && st->ref_frame_size > 0
                          && st->junk[i].bytes < st->ref_frame_size;
        if (at_edge) { edge_bytes += st->junk[i].bytes; continue; }
        if (!first_junk) printf(",");
        first_junk = false;
        printf("%" PRIu64 "@%" PRIu64 ":%u",
               st->junk[i].frame_idx, st->junk[i].ms, st->junk[i].bytes);
    }
    printf("\n");
    printf("edge_junk_bytes=%" PRIu64 "\n", edge_bytes);

    printf("dropped_frames=%" PRIu64 "\n", st->dropped_frames);

    /* Aufeinanderfolgende Rahmenindizes werden zu einem Bereich gefasst
     * (IDX@MS-IDX@MS); ein einzelner defekter Rahmen ohne Nachbarn druckt nur
     * IDX@MS (kein degeneriertes IDX@MS-IDX@MS). Ab Task 3 mit echten
     * CRC-Befunden erstmals exerciert. */
    printf("crc_bad_frames=");
    bool first = true;
    size_t i = 0;
    while (i < st->ncrc) {
        size_t j = i;
        while (j + 1 < st->ncrc && st->crcbad[j + 1].frame_idx == st->crcbad[j].frame_idx + 1)
            j++;
        if (!first) printf(",");
        if (j == i)
            printf("%" PRIu64 "@%" PRIu64, st->crcbad[i].frame_idx, st->crcbad[i].ms);
        else
            printf("%" PRIu64 "@%" PRIu64 "-%" PRIu64 "@%" PRIu64,
                   st->crcbad[i].frame_idx, st->crcbad[i].ms,
                   st->crcbad[j].frame_idx, st->crcbad[j].ms);
        first = false;
        i = j + 1;
    }
    printf("\n");
}

/* ---------- Assemble mode (-p) ----------
 * Builds an ES from a slot plan written by ttcut-demux's plan_audio_slots:
 *   k SIZE  the next SIZE input bytes are one frame -> copy it. When they
 *           are not exactly one frame (a damaged packet) and hold a whole
 *           frame next to junk, that frame is copied and the junk dropped
 *           (rescued); without a whole frame a silence frame is written. The
 *           slot - and every slot after it - stays where the plan put it
 *   d SIZE  skip SIZE input bytes (a frame without a picture)
 *   s N     write N silence frames (slots without a frame)
 *   g N     as s N, for the gap directly behind a damaged packet: when the
 *           k op before it rescued a frame with junk only in front of it,
 *           that frame is written behind the N silence frames - the junk
 *           stands for the lost time (measured 2026-12-05 against the
 *           sender's PTS: 110 of 133 such frames belong there, 9 on the
 *           packet's own slot). The report keeps the packet's own slot.
 * Silence frame: for MP2 built from the header of the neighbouring real
 * frame (mp2_make_silence), otherwise the first valid frame of the silence
 * file. A k op that runs past the input end writes a silence frame too
 * (counted as short); input bytes behind the last op are not copied
 * (tail_bytes).
 * Damaged packets, measured 2026-12-04 on the corpus (870, classified by
 * the first frame header that fit): 577 junk + one whole frame at the end,
 * 228 one whole frame at the start + junk, 65 without a whole frame. Which
 * frame is rescued is find_whole_frame's choice (the frame ending at the
 * packet end with its CRC ok first). Before the slot rule the sanitizer
 * kept such a frame. A rescued frame with a bad CRC is copied when no
 * candidate has a good one; the sanitizer that runs on the placed track
 * reports it. */
/* first_copy_*: where the first frame that was COPIED as its whole packet
 * (not replaced, not rescued) comes from - its packet index, i.e. the number
 * of k and d ops before it - and the byte offset it was written to; packet
 * -1 = nothing was copied. A rescued frame does not count: ttcut-demux
 * proves the start offset by hashing that packet against ffprobe, and a
 * rescued frame lacks the packet's junk.
 * rescued / silenced: one entry per damaged packet, printed as
 * PKT@MS:BYTES - PKT as first_copy_packet, MS = start of its slot in the
 * output track, BYTES = input bytes of the packet not written. */
typedef struct { uint64_t pkt, ms; uint32_t bytes; } asm_damage_t;

typedef struct {
    uint64_t kept, dropped, silence, replaced, shortk, rescued;
    long long first_copy_packet;
    uint64_t  first_copy_offset;
    asm_damage_t *resc; size_t nresc;
    asm_damage_t *sild; size_t nsild;
} asm_stats_t;

#define ASM_SILENCE_CAP 2048        /* largest Layer II frame: 1729 bytes */
#define ASM_TEMPLATE_SCAN 8192      /* how far ahead a template frame is looked for */

typedef struct {
    const uint8_t *file_frame;      /* first frame of the -s file */
    size_t         file_len;
    uint8_t        built[ASM_SILENCE_CAP];
    size_t         built_len;       /* 0 = nothing built yet */
    uint8_t        built_hdr[4];    /* header the built frame was made from */
} asm_silence_t;

/* Time of the output track: samples written so far, and the sample rate of
 * the first frame written. */
typedef struct { uint64_t samples; uint32_t rate; } asm_clock_t;

static void clock_add(const codec_ops_t *ops, asm_clock_t *clk, const uint8_t *f, size_t len)
{
    frame_info_t fi;
    if (ops->parse_frame(f, len, &fi) <= 0) return;
    clk->samples += fi.samples;
    if (clk->rate == 0) clk->rate = fi.samplerate;
}

static uint64_t clock_ms(const asm_clock_t *clk)
{
    if (clk->rate == 0) return 0;
    return (uint64_t)((double)clk->samples * 1000.0 / clk->rate + 0.5);
}

/* Appends a damaged packet to a capped report list (MAX_REPORT_ITEMS, as the
 * sanitizer's lists; the counters go on beyond it). */
static void record_damage(asm_damage_t **list, size_t *n, uint64_t pkt, uint64_t ms, uint32_t bytes)
{
    asm_damage_t *d = report_append((void **)list, n, sizeof **list);
    if (!d) return;
    d->pkt = pkt; d->ms = ms; d->bytes = bytes;
}

/* The whole frame inside a damaged packet [p, p+n). Candidates are the
 * offsets at which a frame parses and lies wholly inside the packet. ref =
 * the last copied frame, NULL before the first one: a frame whose fixed
 * parameters differ from it (sample rate, MPEG layer/version - the
 * sanitizer's resync rule) is a header pattern in the junk, not a frame of
 * this track. Of the candidates it takes
 *   1. one that ends at the packet end with its CRC ok (or without a CRC):
 *      the parser ended the packet at the next frame's sync, so that frame
 *      lies between two syncs. Lost TS packets inside a frame leave its
 *      header and first bytes in front of the whole next frame, and the
 *      header claims a size that runs into that frame (design part 4,
 *      2026-12-05: 90 MP2 + 42 AC3 corpus packets with a header at the
 *      start and a frame at the end; Rookie 07x11 AC3: 27 CRC-bad frames
 *      in the placed track before, 13 after, none new);
 *   2. else the first one with its CRC ok;
 *   3. else the first one (a frame with a damaged body; the sanitizer that
 *      runs on the placed track reports its CRC).
 * Returns the frame size and sets *at, 0 = no whole frame. */
static ssize_t find_whole_frame(const codec_ops_t *ops, const uint8_t *p, size_t n,
                                const frame_info_t *ref, size_t *at, frame_info_t *out)
{
    ssize_t first = 0, first_crc = 0;
    size_t first_at = 0, first_crc_at = 0;
    frame_info_t first_fi, first_crc_fi, fi;
    for (size_t q = 0; q + 4 <= n; q++) {
        ssize_t fs = ops->parse_frame(p + q, n - q, &fi);
        if (fs <= 0 || (size_t)fs > n - q || (ref && !ops->params_plausible(ref, &fi)))
            continue;
        bool crc_ok = ops->check_crc(p + q, (size_t)fs, &fi);
        if (crc_ok && q + (size_t)fs == n) {
            *at = q; *out = fi;
            return fs;
        }
        if (first == 0) { first = fs; first_at = q; first_fi = fi; }
        if (crc_ok && first_crc == 0) { first_crc = fs; first_crc_at = q; first_crc_fi = fi; }
    }
    if (first_crc > 0) { *at = first_crc_at; *out = first_crc_fi; return first_crc; }
    if (first > 0)     { *at = first_at; *out = first_fi; }
    return first;
}

/* Writes one silence frame for the input position pos, adds its size to
 * *written and its samples to clk. With a builder (MP2) the frame takes the
 * header of the next valid input frame at or behind pos, else of the last
 * kept frame; without one, or when the input offers no template, the -s
 * frame is written. */
static bool write_silence(const codec_ops_t *ops, const uint8_t *in, size_t in_len, size_t pos,
                          const uint8_t *last_kept, asm_silence_t *sl, FILE *sink, uint64_t *written,
                          asm_clock_t *clk)
{
    const uint8_t *tmpl = NULL;
    size_t tmpl_len = 0;
    if (ops->make_silence) {
        frame_info_t fi;
        size_t end = (in_len - pos > ASM_TEMPLATE_SCAN) ? pos + ASM_TEMPLATE_SCAN : in_len;
        for (size_t q = pos; q + 4 <= end; q++) {
            if (ops->parse_frame(in + q, in_len - q, &fi) > 0) { tmpl = in + q; tmpl_len = in_len - q; break; }
        }
        if (!tmpl && last_kept) { tmpl = last_kept; tmpl_len = (size_t)(in + in_len - last_kept); }
    }
    if (tmpl) {
        const uint8_t hdr[4] = { tmpl[0], tmpl[1], (uint8_t)(tmpl[2] & ~0x02), tmpl[3] };
        if (sl->built_len == 0 || memcmp(hdr, sl->built_hdr, 4) != 0) {
            sl->built_len = ops->make_silence(tmpl, tmpl_len, sl->built, sizeof sl->built);
            memcpy(sl->built_hdr, hdr, 4);
        }
        if (sl->built_len > 0) {
            *written += sl->built_len;
            clock_add(ops, clk, sl->built, sl->built_len);
            return fwrite(sl->built, 1, sl->built_len, sink) == sl->built_len;
        }
    }
    *written += sl->file_len;
    clock_add(ops, clk, sl->file_frame, sl->file_len);
    return fwrite(sl->file_frame, 1, sl->file_len, sink) == sl->file_len;
}

static void print_damage(const char *key, const asm_damage_t *d, size_t n)
{
    fputs(key, stdout);
    for (size_t i = 0; i < n; i++)
        printf("%s%" PRIu64 "@%" PRIu64 ":%u", i ? "," : "", d[i].pkt, d[i].ms, d[i].bytes);
}

static int assemble(const codec_ops_t *ops, const uint8_t *in, size_t in_len,
                    const uint8_t *sil, size_t sil_len, FILE *plan, FILE *sink,
                    asm_stats_t *st, size_t *tail_bytes)
{
    frame_info_t fi, last_fi;
    size_t pos = 0;
    char op;
    unsigned long long arg;
    int nread;
    const uint8_t *last_kept = NULL;
    uint64_t out_bytes = 0, packets = 0;
    asm_clock_t clk = {0, 0};
    asm_silence_t sl;
    memset(&sl, 0, sizeof sl);
    sl.file_frame = sil;
    sl.file_len   = sil_len;
    st->first_copy_packet = -1;
    /* A frame rescued from behind junk waits for the next op: a g op puts
     * its silence in front of it. */
    const uint8_t *held = NULL;
    size_t held_len = 0;
    frame_info_t held_fi;
#define FLUSH_HELD() do {                                                   \
        if (held) {                                                         \
            if (fwrite(held, 1, held_len, sink) != held_len) return 2;      \
            out_bytes += held_len;                                          \
            clk.samples += held_fi.samples;                                 \
            if (clk.rate == 0) clk.rate = held_fi.samplerate;               \
            last_kept = held; last_fi = held_fi; held = NULL;               \
        }                                                                   \
    } while (0)
    while ((nread = fscanf(plan, " %c %llu", &op, &arg)) == 2) {
        bool fits = arg <= in_len - pos;
        if (op == 'g') {
            for (unsigned long long i = 0; i < arg; i++)
                if (!write_silence(ops, in, in_len, pos, held ? held : last_kept, &sl, sink, &out_bytes, &clk)) return 2;
            st->silence += arg;
            FLUSH_HELD();
            continue;
        }
        FLUSH_HELD();
        if (op == 'k') {
            bool valid = fits
                      && ops->parse_frame(in + pos, in_len - pos, &fi) == (ssize_t)arg;
            size_t at = 0;
            ssize_t whole = 0;
            if (!valid && fits)
                whole = find_whole_frame(ops, in + pos, (size_t)arg, last_kept ? &last_fi : NULL, &at, &fi);
            if (valid || whole > 0) {
                const uint8_t *f = in + pos + at;
                size_t flen = valid ? (size_t)arg : (size_t)whole;
                if (!valid)
                    record_damage(&st->resc, &st->nresc, packets, clock_ms(&clk), (uint32_t)(arg - flen));
                if (!valid && at > 0 && at + flen == (size_t)arg) {
                    /* junk only in front: the frame may belong behind a gap */
                    held = f; held_len = flen; held_fi = fi;
                    st->rescued++;
                    pos += (size_t)arg;
                    packets++;
                    continue;
                }
                if (fwrite(f, 1, flen, sink) != flen) return 2;
                if (valid && st->first_copy_packet < 0) {
                    st->first_copy_packet = (long long)packets;
                    st->first_copy_offset = out_bytes;
                }
                out_bytes += flen;
                clk.samples += fi.samples;
                if (clk.rate == 0) clk.rate = fi.samplerate;
                last_kept = f;
                last_fi = fi;
                if (valid) st->kept++; else st->rescued++;
            } else {
                if (fits)
                    record_damage(&st->sild, &st->nsild, packets, clock_ms(&clk), (uint32_t)arg);
                /* template: the frame behind the damaged one */
                size_t from = fits ? pos + (size_t)arg : in_len;
                if (!write_silence(ops, in, in_len, from, last_kept, &sl, sink, &out_bytes, &clk)) return 2;
                if (fits) st->replaced++; else st->shortk++;
            }
            pos = fits ? pos + (size_t)arg : in_len;
            packets++;
        } else if (op == 'd') {
            pos = fits ? pos + (size_t)arg : in_len;
            st->dropped++;
            packets++;
        } else if (op == 's') {
            for (unsigned long long i = 0; i < arg; i++)
                if (!write_silence(ops, in, in_len, pos, last_kept, &sl, sink, &out_bytes, &clk)) return 2;
            st->silence += arg;
        } else {
            fprintf(stderr, "Error: unknown plan op '%c'\n", op);
            return 2;
        }
    }
    FLUSH_HELD();
#undef FLUSH_HELD
    if (nread != EOF) {   /* a line that is not "<op> <number>" */
        fprintf(stderr, "Error: malformed plan line after %llu ops\n",
                (unsigned long long)(st->kept + st->rescued + st->dropped + st->replaced + st->shortk));
        return 2;
    }
    *tail_bytes = in_len - pos;
    return 0;
}

static void print_usage(const char *prog)
{
    fprintf(stderr,
        "Usage: %s -a <file>          Analyze (report only)\n"
        "       %s -f <in> <out>      Fix (write sanitized copy)\n"
        "       %s -p <plan> -s <silence> <in> <out>\n"
        "                             Assemble from a slot plan (k/d/s/g ops)\n"
        "\n"
        "Exit codes:\n"
        "  0  clean\n"
        "  1  defects found\n"
        "  2  error\n",
        prog, prog, prog);
}

/* Read-only mmap of a file. On any error prints a message to stderr and
 * returns NULL (nothing left mapped/open). Used for both the input file
 * and, in fix mode, the self-check re-read of the freshly written output. */
static const uint8_t *map_file_ro(const char *path, size_t *len_out, void **mapped_out)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "Error: cannot open '%s': %s\n", path, strerror(errno));
        return NULL;
    }
    struct stat st_buf;
    if (fstat(fd, &st_buf) < 0 || st_buf.st_size == 0) {
        fprintf(stderr, "Error: cannot stat '%s' or file is empty\n", path);
        close(fd);
        return NULL;
    }
    size_t len = (size_t)st_buf.st_size;
    void *mapped = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);  /* fd can be closed after mmap */
    if (mapped == MAP_FAILED) {
        fprintf(stderr, "Error: mmap failed for '%s': %s\n", path, strerror(errno));
        return NULL;
    }
    *len_out = len;
    *mapped_out = mapped;
    return (const uint8_t *)mapped;
}

int main(int argc, char *argv[])
{
    bool analyze = false, fix = false;
    const char *plan_path = NULL, *sil_path = NULL;
    int opt;

    while ((opt = getopt(argc, argv, "afp:s:")) != -1) {
        switch (opt) {
        case 'a': analyze = true; break;
        case 'f': fix = true; break;
        case 'p': plan_path = optarg; break;
        case 's': sil_path = optarg; break;
        default:
            print_usage(argv[0]);
            return 2;
        }
    }

    /* exactly one mode: analyze, fix or assemble */
    if ((analyze ? 1 : 0) + (fix ? 1 : 0) + (plan_path ? 1 : 0) != 1) {
        print_usage(argv[0]);
        return 2;
    }

    if (plan_path && !sil_path) {
        fprintf(stderr, "Error: assemble mode (-p) requires -s <silence>.\n");
        print_usage(argv[0]);
        return 2;
    }
    if (sil_path && !plan_path) {
        fprintf(stderr, "Error: -s is only valid with -p.\n");
        print_usage(argv[0]);
        return 2;
    }

    if ((fix || plan_path) && optind + 1 >= argc) {
        fprintf(stderr, "Error: %s requires <in> and <out>.\n",
                fix ? "fix mode (-f)" : "assemble mode (-p)");
        print_usage(argv[0]);
        return 2;
    }

    if (optind >= argc) {
        fprintf(stderr, "Error: no input file specified.\n");
        print_usage(argv[0]);
        return 2;
    }
    const char *in_path = argv[optind];
    const char *out_path = (fix || plan_path) ? argv[optind + 1] : NULL;

    size_t len = 0;
    void *mapped = NULL;
    const uint8_t *p = map_file_ro(in_path, &len, &mapped);
    if (!p) return 2;

    if (plan_path) {
        /* The codec comes from the silence file (same codec as the track):
         * the input may begin with a damaged frame. */
        size_t sil_len = 0;
        void *sil_map = NULL;
        const uint8_t *silf = map_file_ro(sil_path, &sil_len, &sil_map);
        if (!silf) { munmap(mapped, len); return 2; }
        size_t sil_start = 0;
        const codec_ops_t *sil_ops = detect_codec(silf, sil_len, &sil_start);
        frame_info_t sfi;
        ssize_t sfs = sil_ops ? sil_ops->parse_frame(silf + sil_start, sil_len - sil_start, &sfi) : 0;
        FILE *plan = NULL, *asm_sink = NULL;
        int asm_rc = 2;
        asm_stats_t ast = {0};
        size_t tail = 0;
        if (sfs <= 0) {
            fprintf(stderr, "Error: no valid frame in silence file '%s'\n", sil_path);
        } else if (!(plan = fopen(plan_path, "r"))) {
            fprintf(stderr, "Error: cannot open plan '%s': %s\n", plan_path, strerror(errno));
        } else if (!(asm_sink = fopen(out_path, "wb"))) {
            fprintf(stderr, "Error: cannot open '%s' for writing: %s\n", out_path, strerror(errno));
        } else {
            asm_rc = assemble(sil_ops, p, len, silf + sil_start, (size_t)sfs, plan, asm_sink, &ast, &tail);
        }
        if (plan) fclose(plan);
        if (asm_sink) {
            if (fclose(asm_sink) != 0) asm_rc = 2;
            if (asm_rc != 0) {
                fprintf(stderr, "Error: failed to assemble '%s', removing it\n", out_path);
                unlink(out_path);
            }
        }
        if (asm_rc == 0) {
            printf("kept=%llu dropped=%llu silence=%llu replaced=%llu short=%llu tail_bytes=%zu"
                   " first_copy_packet=%lld first_copy_offset=%llu rescued=%llu",
                   (unsigned long long)ast.kept, (unsigned long long)ast.dropped,
                   (unsigned long long)ast.silence, (unsigned long long)ast.replaced,
                   (unsigned long long)ast.shortk, tail,
                   ast.first_copy_packet, (unsigned long long)ast.first_copy_offset,
                   (unsigned long long)ast.rescued);
            print_damage(" rescued_packets=", ast.resc, ast.nresc);
            print_damage(" silenced_packets=", ast.sild, ast.nsild);
            printf("\n");
        }
        free(ast.resc);
        free(ast.sild);
        munmap(sil_map, sil_len);
        munmap(mapped, len);
        return asm_rc;
    }

    size_t start = 0;
    const codec_ops_t *ops = detect_codec(p, len, &start);
    if (!ops) {
        fprintf(stderr, "Error: no recognized audio codec found in '%s'\n", in_path);
        munmap(mapped, len);
        return 2;
    }

    FILE *sink = NULL;
    if (fix) {
        sink = fopen(out_path, "wb");
        if (!sink) {
            fprintf(stderr, "Error: cannot open '%s' for writing: %s\n", out_path, strerror(errno));
            munmap(mapped, len);
            return 2;
        }
    }

    walk_stats_t st = {0};
    int rc = walk(ops, p, len, start, sink, &st);

    munmap(mapped, len);

    if (fix) {
        bool write_err = (rc == 2);
        if (fclose(sink) != 0) write_err = true;
        if (write_err) {
            fprintf(stderr, "Error: failed to write '%s'\n", out_path);
            unlink(out_path);
            free(st.junk);
            free(st.crcbad);
            return 2;
        }

        /* Selbstpruefung: die frisch geschriebene Ausgabe erneut einlesen und
         * mit denselben Ops verwalken. "Sauber" heisst hier STRUKTURELL
         * sauber, nicht defektfrei: CRC-defekte Rahmen werden bewusst
         * durchkopiert (Spec-Entscheidung 2) und sind deshalb KEIN
         * Selbstpruefungs-Fehler, solange ihre Anzahl gegenueber dem
         * Schreib-Durchlauf unveraendert ist. Fehler sind: die Ausgabe laesst
         * sich nicht zurueck-mappen/-walken (leer, kaputt), es blieb Muell
         * drin, oder die Zahl CRC-defekter Rahmen hat sich veraendert
         * (verloren oder neu entstanden). Nicht sauber -> Ausgabe loeschen. */
        size_t out_len = 0;
        void *out_mapped = NULL;
        const uint8_t *outp = map_file_ro(out_path, &out_len, &out_mapped);
        int check_rc = -1;
        walk_stats_t check_st = {0};
        if (outp) {
            check_rc = walk(ops, outp, out_len, 0, NULL, &check_st);
            munmap(out_mapped, out_len);
        }

        bool clean = outp && check_rc != 2
                   && check_st.njunk == 0
                   && check_st.ncrc == st.ncrc;

        if (!clean) {
            if (!outp) {
                fprintf(stderr, "Error: self-check could not read back '%s' "
                        "(empty or unreadable output), removing it\n", out_path);
            } else if (check_rc == 2) {
                fprintf(stderr, "Error: self-check failed for '%s' "
                        "(re-walk error), removing it\n", out_path);
            } else if (check_st.njunk != 0) {
                fprintf(stderr, "Error: self-check failed for '%s' "
                        "(junk bytes remained in output), removing it\n", out_path);
            } else {
                fprintf(stderr, "Error: self-check failed for '%s' (CRC-bad "
                        "frame count changed: wrote %" PRIu64 ", re-walk found "
                        "%" PRIu64 "), removing it\n",
                        out_path, st.ncrc, check_st.ncrc);
            }
            unlink(out_path);
            free(check_st.junk);
            free(check_st.crcbad);
            free(st.junk);
            free(st.crcbad);
            return 2;
        }

        free(check_st.junk);
        free(check_st.crcbad);

        free(st.junk);
        free(st.crcbad);
        return rc;
    }

    if (rc == 2) {
        fprintf(stderr, "Error: internal walk failure\n");
        free(st.junk);
        free(st.crcbad);
        return 2;
    }

    print_report(ops, &st);

    free(st.junk);
    free(st.crcbad);
    return rc;
}
