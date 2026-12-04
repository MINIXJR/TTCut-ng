/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <getopt.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <libgen.h>

/*
 * ttcut-pts-analyze - PTS Grid Analysis Tool for TTCut-ng
 *
 * Analyzes MPEG Transport Stream files for extra frames caused by TS
 * corruption.  Detects them via PTS grid analysis (frames with half-duration
 * PTS spacing are extras).
 *
 * Extracted from ttcut-esrepair.c — functions copied verbatim.
 */

/* TS constants */
#define TS_PACKET_SIZE   188
#define TS_SYNC_BYTE     0x47
#define PAT_PID          0x0000

/* Stream types in PMT */
#define ST_MPEG2_VIDEO   0x02
#define ST_H264_VIDEO    0x1B
#define ST_H265_VIDEO    0x24

typedef struct {
    int64_t pts;          /* PTS from PES header (-1 if absent) */
    int64_t dts;          /* DTS from PES header (-1 if absent) */
    int64_t es_offset;    /* Cumulative byte offset in ES file */
    int64_t es_size;      /* Payload bytes contributed to ES */
    int     cc_errors;    /* Continuity counter errors in this AU's packets */
    bool    extra;        /* true if identified as extra frame */
} AccessUnit;

static int open_mmap(const char *path, const uint8_t **data, int64_t *size)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        fprintf(stderr, "Error: cannot open '%s': %s\n", path, strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(fd, &st) < 0 || st.st_size == 0) {
        fprintf(stderr, "Error: cannot stat '%s' or file is empty: %s\n", path, strerror(errno));
        close(fd);
        return -1;
    }
    *size = st.st_size;
    void *mapped = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);  /* fd can be closed after mmap */
    if (mapped == MAP_FAILED) {
        fprintf(stderr, "Error: mmap failed for '%s': %s\n", path, strerror(errno));
        *data = NULL;
        return -1;
    }
    *data = (const uint8_t *)mapped;
    madvise(mapped, st.st_size, MADV_SEQUENTIAL);
    return 0;
}

static void close_mmap(const uint8_t *data, int64_t size)
{
    if (data) munmap((void *)data, size);
}

/* ---- TS packet parsing ---- */

/* Extract payload from a TS packet, accounting for adaptation field.
 * Returns pointer to payload start and sets *payload_len.
 * Returns NULL if no payload, packet is scrambled, or sync byte invalid. */
static const uint8_t *ts_payload(const uint8_t *pkt, int *payload_len)
{
    if (pkt[0] != TS_SYNC_BYTE)
        return NULL;

    /* transport_scrambling_control: bits 6-7 of byte 3 */
    if ((pkt[3] >> 6) & 0x03)
        return NULL;

    /* adaptation_field_control: bits 4-5 of byte 3 */
    int afc = (pkt[3] >> 4) & 0x03;
    int hdr_len;

    switch (afc) {
    case 0x01:  /* 01: payload only */
        hdr_len = 4;
        break;
    case 0x03:  /* 11: adaptation field + payload */
        hdr_len = 5 + pkt[4];  /* 4 header + 1 AF length byte + AF data */
        if (hdr_len >= TS_PACKET_SIZE)
            return NULL;
        break;
    case 0x02:  /* 10: adaptation field only, no payload */
    case 0x00:  /* 00: reserved */
    default:
        return NULL;
    }

    /* hdr_len is 4 or, guarded above, < TS_PACKET_SIZE: the payload is never empty */
    *payload_len = TS_PACKET_SIZE - hdr_len;
    return pkt + hdr_len;
}

/* PID of a TS packet, or -1 when the sync byte is missing. */
static int ts_packet_pid(const uint8_t *pkt)
{
    if (pkt[0] != TS_SYNC_BYTE)
        return -1;
    return ((pkt[1] & 0x1F) << 8) | pkt[2];
}

/* Iterate the PSI section starts of one PID: from *off onwards, find the next
 * packet of target_pid that carries a payload, skip the pointer_field when
 * payload_unit_start_indicator is set, advance *off past that packet and
 * return the section pointer with *remaining bytes; NULL when no further
 * packet exists. */
static const uint8_t *next_pid_section(const uint8_t *ts_data, int64_t ts_size,
                                       int64_t *off, int target_pid, int *remaining)
{
    for (; *off + TS_PACKET_SIZE <= ts_size; *off += TS_PACKET_SIZE) {
        const uint8_t *pkt = ts_data + *off;
        if (ts_packet_pid(pkt) != target_pid)
            continue;

        int plen;
        const uint8_t *payload = ts_payload(pkt, &plen);
        if (!payload || plen < 1)
            continue;

        const uint8_t *p = payload;
        int rem = plen;
        if (pkt[1] & 0x40) {
            int pointer = p[0];
            p += 1 + pointer;
            rem -= 1 + pointer;
        }
        *off += TS_PACKET_SIZE;
        *remaining = rem;
        return p;
    }
    return NULL;
}

/* Next section of table_id on pid, starting at *off: skips sections of
 * another table or shorter than min_len, consumes the 3-byte section header
 * (table_id + section_length) and returns the pointer past it, with
 * *remaining and *section_length set. NULL when no section is left. */
static const uint8_t *ts_locate_section(const uint8_t *ts_data, int64_t ts_size, int64_t *off,
                                        int pid, uint8_t table_id, int min_len,
                                        int *remaining, int *section_length)
{
    const uint8_t *p;
    while ((p = next_pid_section(ts_data, ts_size, off, pid, remaining)) != NULL) {
        if (*remaining < min_len)
            continue;
        if (p[0] != table_id)
            continue;
        *section_length = ((p[1] & 0x0F) << 8) | p[2];
        *remaining -= 3;
        return p + 3;
    }
    return NULL;
}

/* Parse PAT to find PMT PID, then PMT to find video stream PID.
 * Also reports the PMT stream_type of the selected video stream via
 * *stream_type_out (0 if not found). Returns video PID or -1 on failure. */
static int find_video_pid(const uint8_t *ts_data, int64_t ts_size,
                          int *stream_type_out)
{
    int pmt_pid = -1;
    int video_pid = -1;

    if (stream_type_out)
        *stream_type_out = 0;

    /* Step 1: Find PAT (PID 0) and extract first non-NIT PMT PID.
     * PAT section: table_id(1) + section_length(2) + tsid(2) + ver(1) + secnum(1) + lastsec(1) */
    int64_t off = 0;
    const uint8_t *p;
    int remaining, section_length;
    while ((p = ts_locate_section(ts_data, ts_size, &off, PAT_PID, 0x00, 8,
                                  &remaining, &section_length)) != NULL) {
        /* Skip transport_stream_id(2) + reserved/version/current(1) + section_number(1) + last_section_number(1);
         * remaining >= 5 follows from the min_len 8 above */
        p += 5;
        remaining -= 5;

        /* Subtract CRC32 (4 bytes) from section data */
        int data_len = section_length - 5 - 4;
        if (data_len < 4 || data_len > remaining)
            continue;

        /* Program entries: program_number(2) + PMT_PID(2) */
        for (int i = 0; i + 3 < data_len; i += 4) {
            int program_number = (p[i] << 8) | p[i + 1];
            if (program_number == 0)
                continue;  /* NIT, skip */
            pmt_pid = ((p[i + 2] & 0x1F) << 8) | p[i + 3];
            break;  /* Take first non-NIT program */
        }
        break;
    }

    if (pmt_pid < 0)
        return -1;

    /* Step 2: Find PMT and extract video PID.
     * PMT section: table_id(1) + section_length(2) + program_number(2)
     * + reserved/version/current(1) + section_number(1) + last_section_number(1)
     * + PCR_PID(2) + program_info_length(2) */
    off = 0;
    while ((p = ts_locate_section(ts_data, ts_size, &off, pmt_pid, 0x02, 12,
                                  &remaining, &section_length)) != NULL) {
        /* Skip program_number(2) + ver(1) + secnum(1) + lastsec(1) + PCR_PID(2);
         * remaining >= 9 follows from the min_len 12 above */
        p += 7;
        remaining -= 7;

        int program_info_length = ((p[0] & 0x0F) << 8) | p[1];
        p += 2;
        remaining -= 2;

        /* Skip program-level descriptors */
        if (program_info_length > remaining)
            continue;
        p += program_info_length;
        remaining -= program_info_length;

        /* Subtract CRC32 and already-consumed header from section_length */
        int stream_data_len = section_length - 9 - program_info_length - 4;
        if (stream_data_len > remaining)
            stream_data_len = remaining;

        /* Stream entries: stream_type(1) + reserved+PID(2) + ES_info_length(2) + descriptors */
        const uint8_t *s = p;
        int srem = stream_data_len;
        while (srem >= 5) {
            uint8_t stream_type = s[0];
            int es_pid = ((s[1] & 0x1F) << 8) | s[2];
            int es_info_length = ((s[3] & 0x0F) << 8) | s[4];
            s += 5;
            srem -= 5;

            if (stream_type == ST_MPEG2_VIDEO ||
                stream_type == ST_H264_VIDEO  ||
                stream_type == ST_H265_VIDEO) {
                video_pid = es_pid;
                if (stream_type_out)
                    *stream_type_out = stream_type;
                return video_pid;
            }

            /* Skip ES descriptors */
            if (es_info_length > srem)
                break;
            s += es_info_length;
            srem -= es_info_length;
        }
        break;
    }

    return video_pid;
}

/* ---- PES header parsing and access unit collection ---- */

/* Parse PTS or DTS from 5 bytes in PES optional header.
 * Format: 4-bit marker | 3 bits [32..30] | 1 marker | 15 bits [29..15] |
 *         1 marker | 15 bits [14..0] | 1 marker
 * Returns 33-bit timestamp in 90kHz units, or -1 on error. */
static int64_t parse_pes_timestamp(const uint8_t *p)
{
    int64_t ts = ((int64_t)(p[0] >> 1) & 0x07) << 30;
    ts |= ((int64_t)p[1]) << 22;
    ts |= ((int64_t)(p[2] >> 1)) << 15;
    ts |= ((int64_t)p[3]) << 7;
    ts |= ((int64_t)(p[4] >> 1));
    return ts;
}

/* True for VDR's segment file names: NNNNN.ts (5-digit number). */
static bool is_vdr_segment_name(const char *base)
{
    if (strlen(base) != 8 || strcmp(base + 5, ".ts") != 0)
        return false;
    for (int i = 0; i < 5; i++) {
        if (base[i] < '0' || base[i] > '9')
            return false;
    }
    return true;
}

/* Read PTS/DTS from the PES header at the start of a video PES packet and
 * return the number of payload bytes the header occupies (0 when the payload
 * does not start with a video PES header; pts/dts stay -1 then). */
static int parse_video_pes_header(const uint8_t *payload, int plen,
                                  int64_t *pts, int64_t *dts)
{
    /* Verify PES start code: 0x00 0x00 0x01 */
    if (plen < 9 || payload[0] != 0x00 || payload[1] != 0x00 || payload[2] != 0x01)
        return 0;

    uint8_t stream_id = payload[3];
    /* Video stream IDs: 0xE0-0xEF */
    if (stream_id < 0xE0 || stream_id > 0xEF)
        return 0;

    int pes_header_data_length = payload[8];
    int pts_dts_flags = (payload[7] >> 6) & 0x03;

    if (pts_dts_flags == 2 && plen >= 14) {
        /* PTS only */
        *pts = parse_pes_timestamp(payload + 9);
    } else if (pts_dts_flags == 3 && plen >= 19) {
        /* PTS + DTS */
        *pts = parse_pes_timestamp(payload + 9);
        *dts = parse_pes_timestamp(payload + 14);
    }
    return 9 + pes_header_data_length;
}

/* Given a TS path like "/path/00001.ts", find all sibling VDR segments
 * (00002.ts, 00003.ts, ...) in the same directory.
 * Returns array of malloc'd path strings and count. Caller frees. */
static int find_vdr_segments(const char *first_ts, char ***segments, int *count)
{
    *segments = NULL;
    *count = 0;

    /* Work on copies since dirname/basename may modify their argument */
    char *path_copy1 = strdup(first_ts);
    char *path_copy2 = strdup(first_ts);
    if (!path_copy1 || !path_copy2) {
        free(path_copy1);
        free(path_copy2);
        return -1;
    }

    const char *dir = dirname(path_copy1);
    const char *base = basename(path_copy2);

    if (!is_vdr_segment_name(base)) {
        /* Not a VDR recording — return single entry */
        *segments = (char **)malloc(sizeof(char *));
        if (!*segments) {
            free(path_copy1);
            free(path_copy2);
            return -1;
        }
        (*segments)[0] = strdup(first_ts);
        *count = 1;
        free(path_copy1);
        free(path_copy2);
        return 0;
    }

    /* VDR recording: iterate 00001.ts, 00002.ts, ... */
    int capacity = 16;
    char **segs = (char **)malloc(capacity * sizeof(char *));
    if (!segs) {
        free(path_copy1);
        free(path_copy2);
        return -1;
    }

    int num = 0;
    for (int n = 1; ; n++) {
        char filename[16];
        snprintf(filename, sizeof(filename), "%05d.ts", n);

        char fullpath[PATH_MAX];
        snprintf(fullpath, sizeof(fullpath), "%s/%s", dir, filename);

        /* Check if file exists */
        if (access(fullpath, R_OK) != 0)
            break;

        if (num >= capacity) {
            capacity *= 2;
            char **tmp = (char **)realloc(segs, capacity * sizeof(char *));
            if (!tmp) {
                for (int i = 0; i < num; i++) free(segs[i]);
                free(segs);
                free(path_copy1);
                free(path_copy2);
                return -1;
            }
            segs = tmp;
        }

        segs[num] = strdup(fullpath);
        num++;
    }

    free(path_copy1);
    free(path_copy2);

    if (num == 0) {
        free(segs);
        return -1;
    }

    *segments = segs;
    *count = num;
    return 0;
}

static void free_segment_paths(char **paths, int count)
{
    for (int i = 0; i < count; i++)
        free(paths[i]);
    free(paths);
}

/* Growing AccessUnit array plus the running state of the packet walk. */
typedef struct {
    AccessUnit *aus;
    int         count;
    int         capacity;
    int64_t     cumulative_es;   /* ES bytes seen so far = offset of the next AU */
    bool        have_current;    /* an AU is open (its es_size still unknown) */
    int         prev_cc;         /* continuity counter of the previous video packet, -1 at start */
} AuCollector;

/* Continuity-counter check for one video packet; a break while an AU is
 * open is charged to that AU. */
static void au_collector_check_cc(AuCollector *c, int cc)
{
    if (c->prev_cc >= 0) {
        int expected = (c->prev_cc + 1) & 0x0F;
        if (cc != expected && c->have_current)
            c->aus[c->count - 1].cc_errors++;
    }
    c->prev_cc = cc;
}

/* Payload of a PUSI packet = new PES packet = new Access Unit: closes the
 * open AU, grows the array when full and opens the next AU from the PES
 * header. Returns -1 when the array could not grow (c->aus stays valid). */
static int au_collector_start_au(AuCollector *c, const uint8_t *payload, int plen)
{
    /* Finalize previous AU's es_size */
    if (c->have_current)
        c->aus[c->count - 1].es_size = c->cumulative_es - c->aus[c->count - 1].es_offset;

    if (c->count >= c->capacity) {
        int capacity = c->capacity * 2;
        AccessUnit *tmp = (AccessUnit *)realloc(c->aus, capacity * sizeof(AccessUnit));
        if (!tmp)
            return -1;
        c->aus = tmp;
        c->capacity = capacity;
    }

    /* Parse PES header */
    int64_t pts = -1, dts = -1;
    int es_skip = parse_video_pes_header(payload, plen, &pts, &dts);

    /* Initialize new AU */
    AccessUnit *au = &c->aus[c->count];
    au->pts = pts;
    au->dts = dts;
    au->es_offset = c->cumulative_es;
    au->es_size = 0;
    au->cc_errors = 0;
    au->extra = false;
    c->count++;
    c->have_current = true;

    /* Count ES bytes in this first packet (after PES header) */
    int es_bytes = plen - es_skip;
    if (es_bytes > 0)
        c->cumulative_es += es_bytes;
    return 0;
}

/* Scan TS file(s) for video PES packets, extract PTS/DTS, track ES byte offsets.
 * Handles VDR multi-file: mmaps each segment internally, processes sequentially.
 * Returns 0 on success, -1 on error. */
static int collect_access_units(const char *ts_path, int video_pid,
                                AccessUnit **out, int *count,
                                int64_t *total_es_bytes, int verbose)
{
    *out = NULL;
    *count = 0;
    *total_es_bytes = 0;

    char **seg_paths = NULL;
    int seg_count = 0;
    if (find_vdr_segments(ts_path, &seg_paths, &seg_count) < 0)
        return -1;

    if (verbose && seg_count > 1)
        fprintf(stderr, "VDR multi-file: %d segments detected\n", seg_count);

    AuCollector c = { .aus = NULL, .count = 0, .capacity = 4096,
                      .cumulative_es = 0, .have_current = false,
                      .prev_cc = -1 };   /* continuity counter tracking across segments */
    c.aus = (AccessUnit *)malloc(c.capacity * sizeof(AccessUnit));
    if (!c.aus) {
        free_segment_paths(seg_paths, seg_count);
        return -1;
    }

    for (int s = 0; s < seg_count; s++) {
        const uint8_t *ts_data = NULL;
        int64_t ts_size = 0;

        if (open_mmap(seg_paths[s], &ts_data, &ts_size) < 0) {
            fprintf(stderr, "Warning: cannot open TS segment '%s', skipping\n", seg_paths[s]);
            continue;
        }

        if (verbose && seg_count > 1)
            fprintf(stderr, "  Processing segment %d/%d: %s (%lld bytes)\n",
                    s + 1, seg_count, seg_paths[s], (long long)ts_size);

        for (int64_t off = 0; off + TS_PACKET_SIZE <= ts_size; off += TS_PACKET_SIZE) {
            const uint8_t *pkt = ts_data + off;
            if (ts_packet_pid(pkt) != video_pid)
                continue;

            au_collector_check_cc(&c, pkt[3] & 0x0F);

            /* Get TS payload */
            int plen;
            const uint8_t *payload = ts_payload(pkt, &plen);
            if (!payload || plen <= 0)
                continue;

            bool pusi = (pkt[1] & 0x40) != 0;

            if (pusi) {
                /* Payload Unit Start Indicator — new PES packet = new Access Unit */
                if (au_collector_start_au(&c, payload, plen) < 0) {
                    free(c.aus);
                    close_mmap(ts_data, ts_size);
                    free_segment_paths(seg_paths, seg_count);
                    return -1;
                }
            } else {
                /* Continuation packet — all payload bytes are ES data */
                if (c.have_current)
                    c.cumulative_es += plen;
            }
        }

        close_mmap(ts_data, ts_size);
    }

    /* Finalize last AU's es_size */
    if (c.have_current && c.count > 0) {
        c.aus[c.count - 1].es_size = c.cumulative_es - c.aus[c.count - 1].es_offset;
    }

    free_segment_paths(seg_paths, seg_count);

    *out = c.aus;
    *count = c.count;
    *total_es_bytes = c.cumulative_es;
    return 0;
}

/* Compare helper for qsort of PTS entries */
typedef struct {
    int64_t pts;
    int     orig_idx;    /* index into AccessUnit array */
} PtsSortEntry;

static int cmp_pts_entry(const void *a, const void *b)
{
    int64_t va = ((const PtsSortEntry *)a)->pts;
    int64_t vb = ((const PtsSortEntry *)b)->pts;
    return (va > vb) - (va < vb);
}

/* Verbose summary line of one detection method. */
static void report_extra_count(const char *method, int extras, int verbose)
{
    if (extras > 0 && verbose)
        fprintf(stderr, "PTS/DTS analysis: %d extra frames detected (%s)\n", extras, method);
}

/* Method 1: DTS monotonicity. Marks AUs whose DTS steps backwards or repeats;
 * a jump of more than one second backwards is a PTS/DTS wrap or segment
 * boundary, not an anomaly. Returns the number of extra frames marked. */
static int detect_dts_monotonicity(AccessUnit *aus, int count, int verbose)
{
    int64_t last_valid_dts = -1;
    int dts_extras = 0;

    for (int i = 0; i < count; i++) {
        if (aus[i].dts < 0)
            continue;

        if (last_valid_dts >= 0 && aus[i].dts <= last_valid_dts) {
            if ((last_valid_dts - aus[i].dts) > 90000) {
                /* >1s backward jump = PTS/DTS wrap or segment boundary */
                if (verbose)
                    fprintf(stderr, "  DTS epoch reset at AU #%d: %lld -> %lld\n",
                            i, (long long)last_valid_dts, (long long)aus[i].dts);
                last_valid_dts = aus[i].dts;
            } else {
                aus[i].extra = true;
                dts_extras++;
                if (verbose)
                    fprintf(stderr, "  Extra frame AU #%d: DTS=%lld (non-monotonic, prev=%lld)\n",
                            i, (long long)aus[i].dts, (long long)last_valid_dts);
            }
        } else {
            last_valid_dts = aus[i].dts;
        }
    }

    report_extra_count("DTS monotonicity method", dts_extras, verbose);
    return dts_extras;
}

/* Method 2: exact PTS duplicates within a sliding window of 16 AUs.
 * Returns the number of extra frames marked. */
static int detect_pts_duplicates(AccessUnit *aus, int count, int verbose)
{
    int dup_extras = 0;

    for (int i = 1; i < count; i++) {
        if (aus[i].pts < 0)
            continue;

        int window_start = (i - 16 > 0) ? i - 16 : 0;
        for (int j = i - 1; j >= window_start; j--) {
            if (aus[j].pts == aus[i].pts && aus[j].pts >= 0) {
                aus[i].extra = true;
                dup_extras++;
                if (verbose)
                    fprintf(stderr, "  Extra frame AU #%d: PTS=%lld (duplicate of AU #%d)\n",
                            i, (long long)aus[i].pts, j);
                break;
            }
        }
    }

    report_extra_count("PTS duplicate method", dup_extras, verbose);
    return dup_extras;
}

/* Nominal frame duration in 90 kHz ticks = the most common gap between
 * consecutive sorted PTS values (first 10000 gaps), out of the known frame
 * rates: 3600 (25fps), 3003 (29.97fps), 1800 (50fps), 1501 (59.94fps), 3750,
 * 7200, 6006. Defaults to 3600 when none of them occurs. */
static int64_t nominal_frame_duration(const PtsSortEntry *sorted, int valid_count)
{
    int64_t gap_counts[8] = {0};
    const int64_t gap_values[8] = {3600, 3003, 1800, 1501, 3750, 7200, 6006, 0};
    int num_gap_types = 7;

    for (int i = 1; i < valid_count && i < 10000; i++) {
        int64_t gap = sorted[i].pts - sorted[i-1].pts;
        for (int g = 0; g < num_gap_types; g++) {
            if (gap == gap_values[g]) {
                gap_counts[g]++;
                break;
            }
        }
    }

    int64_t nominal_duration = 3600;  /* default: 25fps */
    int64_t best_count = 0;
    for (int g = 0; g < num_gap_types; g++) {
        if (gap_counts[g] > best_count) {
            best_count = gap_counts[g];
            nominal_duration = gap_values[g];
        }
    }
    return nominal_duration;
}

/* Walks the sorted PTS list for runs of half-duration gaps and marks every
 * frame in such a run whose PTS is off the nominal grid (anchored on the
 * frame just before the run) as extra. Returns the number marked. */
static int mark_off_grid_frames(AccessUnit *aus, const PtsSortEntry *sorted, int valid_count,
                                int64_t nominal_duration, int64_t half_duration, int verbose)
{
    int grid_extras = 0;
    int i = 0;
    while (i < valid_count - 1) {
        int64_t gap = sorted[i + 1].pts - sorted[i].pts;

        if (gap == half_duration) {
            /* Start of a half-duration run */
            int run_start = i;
            int run_end = i + 1;
            while (run_end < valid_count - 1 &&
                   sorted[run_end + 1].pts - sorted[run_end].pts == half_duration) {
                run_end++;
            }

            /* Establish grid base: use the frame just before the run if it exists,
             * otherwise use the run's first frame */
            int64_t grid_base;
            if (run_start > 0)
                grid_base = sorted[run_start - 1].pts;
            else
                grid_base = sorted[run_start].pts;

            /* Mark frames in the run that don't align with the nominal grid */
            int run_extras = 0;
            for (int j = run_start; j <= run_end; j++) {
                int64_t offset = sorted[j].pts - grid_base;
                if (offset % nominal_duration != 0) {
                    int orig = sorted[j].orig_idx;
                    aus[orig].extra = true;
                    grid_extras++;
                    run_extras++;
                    if (verbose)
                        fprintf(stderr, "  Extra frame AU #%d: PTS=%lld (off-grid by %lld ticks)\n",
                                orig, (long long)sorted[j].pts,
                                (long long)(offset % nominal_duration));
                }
            }

            if (verbose && run_extras > 0) {
                int run_len = run_end - run_start + 1;
                fprintf(stderr, "  Half-duration run [%d..%d]: %d frames, %d extra, "
                        "PTS %lld..%lld\n",
                        run_start, run_end, run_len, run_extras,
                        (long long)sorted[run_start].pts,
                        (long long)sorted[run_end].pts);
            }

            i = run_end + 1;
        } else {
            i++;
        }
    }
    return grid_extras;
}

/* Method 3: PTS grid analysis (primary for MPEG-2). Sort PTS values and detect
 * regions where spacing drops to half the nominal frame duration. In those
 * regions, frames that fall off the normal frame-duration grid are extra
 * (doubled frames from TS corruption).
 *
 * Example: 25fps nominal = 3600 ticks. In corrupted regions, spacing
 * drops to 1800 ticks (50 fields/s). Every other frame in such a run
 * is extra - specifically the ones whose PTS doesn't align with the
 * 3600-tick grid established by the surrounding normal frames.
 * Returns the number of extra frames marked. */
static int detect_pts_grid(AccessUnit *aus, int count, int verbose)
{
    /* Collect AUs with valid PTS */
    int valid_count = 0;
    for (int i = 0; i < count; i++) {
        if (aus[i].pts >= 0)
            valid_count++;
    }

    if (valid_count < 2) {
        if (verbose)
            fprintf(stderr, "PTS/DTS analysis: insufficient PTS data for grid analysis\n");
        return 0;
    }

    PtsSortEntry *sorted = (PtsSortEntry *)malloc(valid_count * sizeof(PtsSortEntry));
    if (!sorted)
        return 0;

    int si = 0;
    for (int i = 0; i < count; i++) {
        if (aus[i].pts >= 0) {
            sorted[si].pts = aus[i].pts;
            sorted[si].orig_idx = i;
            si++;
        }
    }

    qsort(sorted, valid_count, sizeof(PtsSortEntry), cmp_pts_entry);

    int64_t nominal_duration = nominal_frame_duration(sorted, valid_count);
    int64_t half_duration = nominal_duration / 2;

    if (verbose)
        fprintf(stderr, "PTS grid analysis: nominal frame duration = %lld ticks (%.2f fps)\n",
                (long long)nominal_duration, 90000.0 / nominal_duration);

    /* If nominal is already the smallest unit (e.g., 1800 for 50fps progressive),
     * grid analysis cannot detect extras — there's no "half" to find */
    if (half_duration < 900) {
        if (verbose)
            fprintf(stderr, "PTS grid analysis: frame rate too high for half-duration detection\n");
        free(sorted);
        return 0;
    }

    /* Find runs of half-duration gaps and mark off-grid frames as extra */
    int grid_extras = mark_off_grid_frames(aus, sorted, valid_count,
                                           nominal_duration, half_duration, verbose);

    free(sorted);

    if (verbose)
        fprintf(stderr, "PTS/DTS analysis: %d extra frames detected (PTS grid method, "
                "half-duration=%lld ticks)\n", grid_extras, (long long)half_duration);

    return grid_extras;
}

/* Analyze DTS/PTS sequence to identify extra frames.
 *
 * Three detection methods, applied in order; the first one that finds
 * anything decides:
 * 1. DTS monotonicity (when DTS present)
 * 2. PTS duplicates within a sliding window
 * 3. PTS grid analysis (primary for MPEG-2; skipped for H.26x, whose
 *    interlaced streams legitimately carry field-rate PTS - measured
 *    2026-07-19 on mixed MBAFF+PAFF material: 1296 grid hits, zero real
 *    defects - Methods 1/2 still catch genuine PTS/DTS defects there)
 *
 * Handles PTS/DTS wrap (>1s backward jump = epoch reset, not anomaly).
 * Returns number of extra frames detected. */
static int detect_extra_frames(AccessUnit *aus, int count, int verbose,
                               bool skip_grid)
{
    if (count <= 1)
        return 0;

    int extras = detect_dts_monotonicity(aus, count, verbose);
    if (extras > 0)
        return extras;

    extras = detect_pts_duplicates(aus, count, verbose);
    if (extras > 0)
        return extras;

    if (skip_grid) {
        if (verbose)
            fprintf(stderr, "PTS grid analysis: skipped for H.264/H.265 "
                    "(field-rate PTS is legitimate)\n");
        return 0;
    }

    return detect_pts_grid(aus, count, verbose);
}

/* ---- main ---- */

/* ---- File boundaries of a VDR recording (--boundaries) ----
 *
 * VDR splits a recording by size, so an audio (or subtitle) PES can start
 * at the end of one file and continue at the start of the next. Read as two
 * inputs, that PES is a whole frame in neither file. A boundary may be read
 * through only when the bytes continue: for every PID whose last PES in A
 * carries a length, B must hold exactly the missing payload bytes before
 * that PID's next PES start, with continuous CC - and at least one PES must
 * actually cross the boundary. At a VDR cut joint the last PES can be cut
 * short (CC still continuous, VDR smooths it); reading through there would
 * merge the cut frame with the next whole one. */

#define BOUNDARY_WINDOW_PACKETS 40000   /* scanned at each file edge (7.5 MB) */
#define TS_PID_COUNT            8192

typedef struct {
    bool    open;        /* the last PES start of this PID lies in A's window */
    int     stream_id;
    int64_t pes_bytes;   /* PES_packet_length + 6; 0 = length not given */
    int64_t collected;   /* bytes of that PES (header included) found in A */
    int     last_cc;
    int64_t pts;         /* -1 if absent */
    /* B side */
    bool    decided;
    int64_t continued;   /* payload bytes of this PID in B before its next PES start */
    int     cc;
    bool    cc_broken;
} BoundaryPid;

/* Verdict of one boundary between the mapped files A and B: 1 = read
 * through, 0 = keep split. *continued counts PIDs whose PES crosses the
 * boundary with matching bytes, *mismatch PIDs whose bytes do not fit. */
static int judge_boundary(const uint8_t *a, int64_t asz, const uint8_t *b, int64_t bsz,
                          bool verbose, int *continued, int *mismatch)
{
    *continued = 0;
    *mismatch = 0;
    if (asz < TS_PACKET_SIZE || bsz < TS_PACKET_SIZE || asz % TS_PACKET_SIZE != 0
        || a[asz - TS_PACKET_SIZE] != TS_SYNC_BYTE || b[0] != TS_SYNC_BYTE) {
        if (verbose)
            fprintf(stderr, "  not a TS boundary on packet grid (size %lld, mod 188 = %lld)\n",
                    (long long)asz, (long long)(asz % TS_PACKET_SIZE));
        return 0;
    }

    BoundaryPid *pids = calloc(TS_PID_COUNT, sizeof(BoundaryPid));
    if (!pids) {
        fprintf(stderr, "Error: out of memory\n");
        return -1;
    }

    /* A: the state of every PID at the end of the file */
    int64_t a_packets = asz / TS_PACKET_SIZE;
    int64_t first = a_packets > BOUNDARY_WINDOW_PACKETS ? a_packets - BOUNDARY_WINDOW_PACKETS : 0;
    for (int64_t i = first; i < a_packets; i++) {
        const uint8_t *pkt = a + i * TS_PACKET_SIZE;
        int pid = ts_packet_pid(pkt);
        if (pid < 0)
            continue;
        int plen;
        const uint8_t *pl = ts_payload(pkt, &plen);
        if (!pl)
            continue;
        BoundaryPid *s = &pids[pid];
        s->last_cc = pkt[3] & 0x0F;
        if (pkt[1] & 0x40) {
            s->open = plen >= 9 && pl[0] == 0x00 && pl[1] == 0x00 && pl[2] == 0x01 && pl[3] >= 0xBC;
            if (!s->open)
                continue;
            int len = (pl[4] << 8) | pl[5];
            s->stream_id = pl[3];
            s->pes_bytes = len ? len + 6 : 0;
            s->collected = plen;
            s->pts = (((pl[7] >> 6) & 0x02) && plen >= 14) ? parse_pes_timestamp(pl + 9) : -1;
        } else if (s->open) {
            s->collected += plen;
        }
    }

    /* B: what follows each judged PID before its next PES start */
    int64_t b_packets = bsz / TS_PACKET_SIZE;
    if (b_packets > BOUNDARY_WINDOW_PACKETS)
        b_packets = BOUNDARY_WINDOW_PACKETS;
    for (int64_t i = 0; i < b_packets; i++) {
        const uint8_t *pkt = b + i * TS_PACKET_SIZE;
        int pid = ts_packet_pid(pkt);
        if (pid < 0)
            continue;
        BoundaryPid *s = &pids[pid];
        if (!s->open || s->pes_bytes == 0 || s->decided)
            continue;
        int plen;
        const uint8_t *pl = ts_payload(pkt, &plen);
        if (!pl)
            continue;
        int cc = pkt[3] & 0x0F;
        int expect = ((s->continued == 0 ? s->last_cc : s->cc) + 1) & 0x0F;
        if (cc != expect)
            s->cc_broken = true;
        s->cc = cc;
        if (pkt[1] & 0x40)
            s->decided = true;   /* the next PES starts: counting ends here */
        else
            s->continued += plen;
    }

    for (int pid = 0; pid < TS_PID_COUNT; pid++) {
        BoundaryPid *s = &pids[pid];
        if (!s->open || s->pes_bytes == 0)
            continue;
        if (!s->decided && s->continued == 0)
            continue;   /* this PID never shows up in B's window */
        int64_t missing = s->pes_bytes - s->collected;
        const char *verdict;
        if (missing < 0 || s->continued != missing || s->cc_broken) {
            (*mismatch)++;
            verdict = "MISMATCH";
        } else if (missing > 0) {
            (*continued)++;
            verdict = "continued";
        } else {
            verdict = "ends at boundary";
        }
        if (verbose)
            fprintf(stderr, "  pid %d sid 0x%02x last PES pts %.3f: %lld bytes missing, "
                    "next file continues with %lld, CC %s -> %s\n",
                    pid, s->stream_id, s->pts >= 0 ? s->pts / 90000.0 : -1.0,
                    (long long)missing, (long long)s->continued,
                    s->cc_broken ? "broken" : "ok", verdict);
    }
    free(pids);
    return (*mismatch == 0 && *continued > 0) ? 1 : 0;
}

/* --boundaries: one line per boundary of files[0..nfiles-1]. Returns the
 * exit code (0, or 2 on a fatal error). */
static int run_boundaries(int nfiles, char **files, bool verbose)
{
    if (nfiles < 2) {
        fprintf(stderr, "Error: --boundaries needs at least two files.\n");
        return 2;
    }
    const uint8_t *a = NULL, *b = NULL;
    int64_t asz = 0, bsz = 0;
    if (open_mmap(files[0], &a, &asz) < 0)
        return 2;
    for (int i = 1; i < nfiles; i++) {
        if (open_mmap(files[i], &b, &bsz) < 0) {
            close_mmap(a, asz);
            return 2;
        }
        if (verbose)
            fprintf(stderr, "boundary %d: %s -> %s\n", i, files[i - 1], files[i]);
        int continued, mismatch;
        int join = judge_boundary(a, asz, b, bsz, verbose, &continued, &mismatch);
        if (join < 0) {
            close_mmap(a, asz);
            close_mmap(b, bsz);
            return 2;
        }
        printf("boundary=%d join=%d continued=%d mismatch=%d\n", i, join, continued, mismatch);
        close_mmap(a, asz);
        a = b;
        asz = bsz;
    }
    close_mmap(a, asz);
    return 0;
}

static void print_usage(const char *prog)
{
    fprintf(stderr,
        "Usage: %s [--verbose] <file.ts>\n"
        "       %s --boundaries [--verbose] <file1.ts> <file2.ts> [...]\n\n"
        "Analyze TS file for extra frames via PTS grid analysis.\n\n"
        "--boundaries judges each boundary between consecutive files of a\n"
        "recording split by size (VDR 00001.ts, 00002.ts, ...): may the files be\n"
        "read through there? Only where a PES crosses the boundary and every\n"
        "PES with a length continues with exactly its missing bytes.\n"
        "  boundary=<n> join=<0|1> continued=<PIDs> mismatch=<PIDs>   per boundary\n\n"
        "Options:\n"
        "  --verbose, -v   Show progress on stderr\n"
        "  --help, -h      Show this help\n\n"
        "Output (stdout):\n"
        "  total_aus=<AU count>            (always)\n"
        "  doubled_pts_aus=<comma-separated AU indices>\n"
        "  (candidate line only when doubled-PTS AUs were detected)\n\n"
        "Exit codes:\n"
        "  0  Clean stream\n"
        "  1  Extra frames detected\n"
        "  2  Fatal error\n",
        prog, prog);
}

/* Verbose: how many AUs carry a DTS and a PTS. */
static void print_au_summary(const AccessUnit *aus, int au_count)
{
    int with_dts = 0, with_pts = 0;
    for (int i = 0; i < au_count; i++) {
        if (aus[i].dts >= 0) with_dts++;
        if (aus[i].pts >= 0) with_pts++;
    }
    fprintf(stderr, "Access units: %d (DTS: %d, PTS: %d)\n",
            au_count, with_dts, with_pts);
}

/* The doubled_pts_aus= line: comma-separated indices of the extra AUs. */
static void print_doubled_pts_list(const AccessUnit *aus, int au_count)
{
    printf("doubled_pts_aus=");
    bool first = true;
    for (int i = 0; i < au_count; i++) {
        if (aus[i].extra) {
            if (!first) printf(",");
            printf("%d", i);
            first = false;
        }
    }
    printf("\n");
}

int main(int argc, char *argv[])
{
    bool verbose = false;
    bool boundaries = false;

    static struct option long_options[] = {
        {"boundaries", no_argument, NULL, 'b'},
        {"verbose", no_argument, NULL, 'v'},
        {"help",    no_argument, NULL, 'h'},
        {NULL,      0,           NULL,  0 }
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "vh", long_options, NULL)) != -1) {
        switch (opt) {
        case 'b': boundaries = true; break;
        case 'v': verbose = true; break;
        case 'h': print_usage(argv[0]); return 0;
        default:  print_usage(argv[0]); return 2;
        }
    }

    if (boundaries)
        return run_boundaries(argc - optind, argv + optind, verbose);

    if (optind >= argc) {
        fprintf(stderr, "Error: No input file specified.\n\n");
        print_usage(argv[0]);
        return 2;
    }

    const char *ts_file = argv[optind];

    const uint8_t *ts_data = NULL;
    int64_t ts_size = 0;
    if (open_mmap(ts_file, &ts_data, &ts_size) < 0)
        return 2;

    if (verbose)
        fprintf(stderr, "TS file: %s (%lld bytes)\n", ts_file, (long long)ts_size);

    int stream_type = 0;
    int video_pid = find_video_pid(ts_data, ts_size, &stream_type);
    if (video_pid < 0) {
        fprintf(stderr, "Error: cannot detect video PID from TS.\n");
        close_mmap(ts_data, ts_size);
        return 2;
    }

    if (verbose) {
        fprintf(stderr, "Video PID: 0x%04x (%d)\n", video_pid, video_pid);
        fprintf(stderr, "Stream type: 0x%02x (%s)\n", stream_type,
                stream_type == ST_MPEG2_VIDEO ? "MPEG-2" :
                stream_type == ST_H264_VIDEO  ? "H.264"  :
                stream_type == ST_H265_VIDEO  ? "H.265"  : "unknown");
    }

    close_mmap(ts_data, ts_size);

    AccessUnit *aus = NULL;
    int au_count = 0;
    int64_t total_es_bytes = 0;

    if (collect_access_units(ts_file, video_pid,
                             &aus, &au_count, &total_es_bytes, verbose) < 0) {
        fprintf(stderr, "Error: PTS analysis failed\n");
        return 2;
    }

    if (verbose)
        print_au_summary(aus, au_count);

    bool skip_grid = (stream_type == ST_H264_VIDEO ||
                      stream_type == ST_H265_VIDEO);
    int extra_count = detect_extra_frames(aus, au_count, verbose, skip_grid);

    printf("total_aus=%d\n", au_count);

    if (extra_count <= 0) {
        if (verbose)
            fprintf(stderr, "No extra frames detected\n");
        free(aus);
        return 0;
    }

    print_doubled_pts_list(aus, au_count);

    if (verbose)
        fprintf(stderr, "Extra frames detected: %d\n", extra_count);

    free(aus);
    return 1;
}
