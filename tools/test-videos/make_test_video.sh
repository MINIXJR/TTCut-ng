#!/bin/bash
# Generate test videos with known black-frame, scene-change, and logo
# markers for TTCut-ng search verification. Eight variants (seven streams
# and one two-segment recording directory) share the same 120-second Tux
# timeline:
#
#   0-30s   BLUE  + Tux moves L->R
#   30-31s  BLACK 1 (1s pure black)
#   31-60s  RED   + Tux moves R->L
#   60-61s  BLACK 2
#   61-90s  GREEN + Tux moves L->R + small Tux LOGO top-right
#   90-91s  BLACK 3
#   91-120s checkerboard (testsrc2)
#
# Naming: tux_<codec><resolution>_<gop_pattern>_test.<ext>
#   codec        = hevc | h264 | mpeg2
#   resolution   = 4k | 1080p | 1080i | 576i | 720p
#   gop_pattern  = cra (HEVC open-gop)
#                  progressive (H.264/MPEG-2 progressive)
#                  mbaff | paff (H.264 interlaced variants)
#                  pal (MPEG-2 DVB-SD)
#
# Six more files ("duplicate") carry a 30-second timeline for the
# equal-frame search, see below.
#
# Tux artwork (c) Larry Ewing. Used here for testing only.
#
# Outputs go to $TTCUT_VIDEOS (tools/paths.sh). Existing files are reused
# (skip-if-present); pass --force to regenerate. What is new there is copied
# to the NAS at the end when one is configured.
#
# NOTE: some raw-ES probes need a manually created .info file (frame-rate
# override) sitting next to its cached video, e.g.
# tux_h264_1080p_progressive_test.info and tux_hevc4k_cra_test.info. This
# script does NOT produce those — if the cache is regenerated (--force or a
# fresh checkout), recreate them by hand before relying on the probe.
#
# Usage:
#   ./make_test_video.sh             # everything
#   ./make_test_video.sh hevc4k      # only HEVC 4K
#   ./make_test_video.sh h264        # all H.264 variants
#   ./make_test_video.sh mpeg2       # all MPEG-2 variants
#   ./make_test_video.sh mpeg2_576i_fieldpic    # only the field-picture variant
#   ./make_test_video.sh mpeg2_576i_multifile   # only the two-segment recording
#   ./make_test_video.sh paff        # only the slow JM PAFF run
#   ./make_test_video.sh paff_nonidr # only the short JM PAFF run without IDRs
#   ./make_test_video.sh paff_leading # the same with leading pictures
#   ./make_test_video.sh duplicate   # the six 30-second duplicate files
#   ./make_test_video.sh --force ... # regenerate even if files exist

set -euo pipefail

SCRIPT_PATH="$(realpath "${BASH_SOURCE[0]}")"
SCRIPTDIR="$(dirname "$SCRIPT_PATH")"
# shellcheck source=tools/diag/fixtures.sh
. "$SCRIPTDIR/../diag/fixtures.sh"
OUTDIR="$TTCUT_VIDEOS"
mkdir -p "$OUTDIR"
cd "$OUTDIR"
STARTED=$(date +%s)

TUX_SVG="$(realpath "$SCRIPTDIR/../../ui/pixmaps/Tux.svg")"
JM_LENCOD="/usr/local/src/jm-reference/bin/lencod_static"
JM_CFG_DIR="/usr/local/src/jm-reference/cfg"

FORCE=0
if [[ "${1:-}" == "--force" ]]; then
    FORCE=1
    shift
fi

# Returns 0 (= skip generation) if $1 exists, was made by this version of the
# script and FORCE is not set: editing the script changes its checksum, so
# encoder-parameter changes invalidate cached outputs automatically.
RECIPE=$(sha256sum < "$SCRIPT_PATH")
TO_RECORD=()
output_already_present() {
    if [[ $FORCE -eq 0 ]] && ! fixture_stale "$1" "$RECIPE"; then return 0; fi
    TO_RECORD+=("$1")
    return 1
}

# skip_if_present <output> <label> <basename> <video_ext> <audio_ext|"">
# Returns 0 when <output> is already present: says so and (re)writes the
# project file, so a cached variant still gets a current .ttcut. Returns 1
# when the variant has to be generated. Callers return right after a 0.
skip_if_present() {
    local output=$1 label=$2
    shift 2
    output_already_present "$output" || return 1
    echo "==> ${label} already present: ${output} (use --force to regenerate)"
    write_ttcut_project "$@"
    return 0
}

# ---------- Tux PNG render (cached) ----------
render_tux() {
    if [[ ! -s tux_main.png ]]; then
        rsvg-convert "$TUX_SVG" -h 800 -o tux_main.png
    fi
    if [[ ! -s tux_logo.png ]]; then
        rsvg-convert "$TUX_SVG" -h 250 -o tux_logo.png
    fi
}

# ---------- Audio generator ----------
# gen_audio <ac3|mp2> <out> [duration]  — 1 kHz stereo tone, 120 s by default.
gen_audio() {
    local codec=$1 out=$2
    local duration=${3:-120}
    ffmpeg -y -hide_banner -loglevel warning \
        -f lavfi -i "sine=frequency=1000:sample_rate=48000:duration=${duration}" \
        -ac 2 -c:a "$codec" -b:a 192k \
        "$out"
}

# ---------- Project file writer ----------
# write_ttcut_project <basename> <video_ext> <audio_ext|""> [video_path]
# An empty audio_ext writes a video-only project; video_path overrides the
# default ${OUTDIR}/${basename}.${video_ext} (multi-file recordings point at
# their first .ts segment).
write_ttcut_project() {
    local basename=$1 video_ext=$2 audio_ext=$3
    local video_path=${4:-${OUTDIR}/${basename}.${video_ext}}
    {
        cat <<EOF
<!DOCTYPE TTCut-Projectfile>
<TTCut-Projectfile>
 <Version>1.0</Version>
 <Video>
  <Order>0</Order>
  <Name>${video_path}</Name>
EOF
        if [[ -n "$audio_ext" ]]; then
            cat <<EOF
  <Audio>
   <Order>0</Order>
   <Name>${OUTDIR}/${basename}.${audio_ext}</Name>
   <Language>deu</Language>
  </Audio>
EOF
        fi
        cat <<EOF
 </Video>
</TTCut-Projectfile>
EOF
    } > "${basename}.ttcut"
}

# ---------- Tux timeline filter graph ----------
# Produces a 120-second concatenated [outv] stream for the given resolution.
build_tux_timeline_args() {
    local W=$1 H=$2 R=$3
    cat <<EOF
-f lavfi -i color=c=blue:s=${W}x${H}:r=${R}:d=30
-f lavfi -i color=c=black:s=${W}x${H}:r=${R}:d=1
-f lavfi -i color=c=red:s=${W}x${H}:r=${R}:d=29
-f lavfi -i color=c=black:s=${W}x${H}:r=${R}:d=1
-f lavfi -i color=c=green:s=${W}x${H}:r=${R}:d=29
-f lavfi -i color=c=black:s=${W}x${H}:r=${R}:d=1
-f lavfi -i testsrc2=s=${W}x${H}:r=${R}:d=29
-i tux_main.png
-i tux_logo.png
EOF
}

# Filter graph (constant string).
TUX_FILTERGRAPH="
[0:v][7:v]overlay=x='150+(W-w-300)*t/30':y='(H-h)/2':format=auto[seg_a];
[2:v][7:v]overlay=x='W-w-150-(W-w-300)*t/29':y='(H-h)/2':format=auto[seg_c];
[4:v][7:v]overlay=x='150+(W-w-300)*t/29':y='(H-h)/2':format=auto[seg_e_main];
[seg_e_main][8:v]overlay=x=W-w-80:y=80:format=auto[seg_e];
[seg_a][1:v][seg_c][3:v][seg_e][5:v][6:v]concat=n=7:v=1:a=0[outv]
"

# ---------- Duplicate-segment timeline (30s) ----------
# For Equal-Frame-Search testing (DVB ad-repeat use case).
# Two identical 10-second Tux sequences separated by a 2-second black gap,
# followed by 8 seconds of testsrc2 padding. The lavfi color+overlay filter
# graph is fully deterministic: rendering the same Tux-on-blue sequence
# twice with identical input parameters produces bit-identical YUV pixels.
# After the lossy encoder pass, the two segments remain visually identical
# and easily score below the equal-frame threshold (~10% per pixel).
#
#   0-10s   Tux moves L->R over BLUE        ← Sequence A (instance 1)
#   10-12s  BLACK gap                       ← simulates ad-block
#   12-22s  Tux moves L->R over BLUE        ← Sequence A (instance 2)
#   22-30s  testsrc2 checkerboard           ← non-matching tail
#
# Inputs (5):
#   [0]  blue 10s
#   [1]  black 2s
#   [2]  blue 10s (identical to [0])
#   [3]  testsrc2 8s
#   [4]  tux_main.png (overlay sprite)
build_duplicate_timeline_args() {
    local W=$1 H=$2 R=$3
    cat <<EOF
-f lavfi -i color=c=blue:s=${W}x${H}:r=${R}:d=10
-f lavfi -i color=c=black:s=${W}x${H}:r=${R}:d=2
-f lavfi -i color=c=blue:s=${W}x${H}:r=${R}:d=10
-f lavfi -i testsrc2=s=${W}x${H}:r=${R}:d=8
-i tux_main.png
EOF
}

DUPLICATE_FILTERGRAPH="
[0:v][4:v]overlay=x='150+(W-w-300)*t/10':y='(H-h)/2':format=auto[seg_a1];
[2:v][4:v]overlay=x='150+(W-w-300)*t/10':y='(H-h)/2':format=auto[seg_a2];
[seg_a1][1:v][seg_a2][3:v]concat=n=4:v=1:a=0[outv]
"

# ---------- Shared encode step ----------
# encode_variant <base> <video_ext> <ac3|mp2> <tux|duplicate> <W> <H> <R> <label> [--vf <chain>] <codec args...>
# Cache check, Tux render, audio, the ffmpeg encode with the shared timeline
# header, project file and "Done" line — everything the codec variants have
# in common; the codec-specific encoder arguments follow the label.
# An optional "--vf <chain>" right after the label appends <chain> to the
# shared filtergraph just before [outv], for frame-level properties the
# encoder reads from the frame rather than from its options (e.g.
# setfield=tff: mpeg2video takes top_field_first from the frame flag; the
# old "-top 1" output option is decoder-only since ffmpeg 7 and rejected).
# Sets ENCODE_SKIPPED=1 when the output was already present (so a caller can
# skip its post-encode checks), 0 after an encode. Called plainly, never in a
# || list: errexit must still abort the script when ffmpeg fails.
ENCODE_SKIPPED=0
encode_variant() {
    local BASE=$1 vext=$2 acodec=$3 timeline=$4 W=$5 H=$6 R=$7 label=$8
    shift 8
    local post_filter=""
    if [[ ${1:-} == --vf ]]; then
        post_filter=$2
        shift 2
    fi
    ENCODE_SKIPPED=0
    if skip_if_present "${BASE}.${vext}" "$label" "$BASE" "$vext" "$acodec"; then
        ENCODE_SKIPPED=1
        return 0
    fi
    echo "==> Generating ${label}..."
    render_tux
    local duration=120 args_fn=build_tux_timeline_args graph=$TUX_FILTERGRAPH
    if [[ $timeline == duplicate ]]; then
        duration=30; args_fn=build_duplicate_timeline_args; graph=$DUPLICATE_FILTERGRAPH
    fi
    if [[ -n $post_filter ]]; then
        graph="${graph/\[outv\]/[pre];[pre]${post_filter}[outv]}"
    fi
    gen_audio "$acodec" "${BASE}.${acodec}" "$duration"
    # shellcheck disable=SC2046  # the timeline builder emits separate ffmpeg arguments
    ffmpeg -y -hide_banner -loglevel warning -stats \
        $("$args_fn" "$W" "$H" "$R") \
        -filter_complex "$graph" \
        -map "[outv]" \
        "$@" \
        -an "${BASE}.${vext}"
    write_ttcut_project "$BASE" "$vext" "$acodec"
    echo "    Done: ${BASE}.${vext} / ${BASE}.${acodec} / ${BASE}.ttcut"
}

# verify_stream_flag <file> <grep -E pattern> <present|absent> <warning>
# Warns when the trace_headers dump of the first second matches (present)
# or fails to match (absent) the pattern.
verify_stream_flag() {
    local file=$1 pattern=$2 expect=$3 warning=$4 hit=0
    if ffmpeg -v debug -i "$file" -c copy -bsf:v trace_headers -t 1 -f null - 2>&1 \
        | grep -qE "$pattern"; then hit=1; fi
    if [[ ($expect == present && $hit -eq 1) || ($expect == absent && $hit -eq 0) ]]; then
        echo "    WARNING: $warning" >&2
    fi
}

# generate_mpeg2_fieldpic <base> <source_base> <source_generator> <label>
# Field-picture variant: inject field pictures every 50 frames into an
# existing frame-coded PAL stream, reusing its audio.
generate_mpeg2_fieldpic() {
    local BASE=$1 SRC_BASE=$2 src_fn=$3 label=$4
    if skip_if_present "${BASE}.m2v" "$label" "$BASE" "m2v" "mp2"; then
        return 0
    fi
    echo "==> Generating ${label} (inject every 50 frames)..."
    if [[ ! -s "${SRC_BASE}.m2v" ]]; then
        "$src_fn"
    fi
    python3 "$SCRIPTDIR/inject_fieldpictures.py" "${SRC_BASE}.m2v" "${BASE}.m2v" --every 50
    if [[ ! -s "${BASE}.mp2" ]]; then
        cp "${SRC_BASE}.mp2" "${BASE}.mp2"
    fi
    write_ttcut_project "$BASE" "m2v" "mp2"
    echo "    Done: ${BASE}.m2v / ${BASE}.mp2 / ${BASE}.ttcut"
}

# ---------- HEVC 4K CRA-only Open-GOP ----------
generate_hevc4k_cra() {
    encode_variant tux_hevc4k_cra_test 265 ac3 tux 3840 2160 50 \
        "HEVC 4K (Main 10, CRA-only Open-GOP)" \
        -c:v libx265 -preset fast -pix_fmt yuv420p10le -profile:v main10 \
        -x265-params "keyint=50:min-keyint=50:bframes=4:b-pyramid=1:open-gop=1:scenecut=0:repeat-headers=1:log-level=error"
}

# ---------- H.264 variants ----------
generate_h264_1080p_progressive() {
    local BASE="tux_h264_1080p_progressive_test"
    encode_variant "$BASE" 264 ac3 tux 1920 1080 50 \
        "H.264 1080p progressive 50fps (High Profile)" \
        -c:v libx264 -preset fast -pix_fmt yuv420p -profile:v high \
        -x264-params "keyint=50:min-keyint=50:bframes=4:b-pyramid=normal:open-gop=1:scenecut=0:repeat-headers=1:force-cfr=1"
    [[ $ENCODE_SKIPPED -eq 1 ]] && return 0
    verify_stream_flag "${BASE}.264" 'frame_mbs_only_flag.*0|MbInterlace|field_pic_flag.*1' present \
        "H.264 1080p output appears interlaced (expected progressive)"
}
generate_h264_1080i_mbaff() {
    local BASE="tux_h264_1080i_mbaff_test"
    encode_variant "$BASE" 264 ac3 tux 1920 1080 25 \
        "H.264 1080i MBAFF 25fps (50 fields)" \
        -c:v libx264 -preset fast -pix_fmt yuv420p -profile:v high \
        -x264-params "keyint=25:min-keyint=25:bframes=4:b-pyramid=normal:scenecut=0:repeat-headers=1:interlaced=1:tff=1"
    [[ $ENCODE_SKIPPED -eq 1 ]] && return 0
    verify_stream_flag "${BASE}.264" 'mb_adaptive_frame_field_flag.*1' absent \
        "H.264 MBAFF output is missing mb_adaptive_frame_field_flag=1"
}
generate_h264_1080i_paff() {
    local BASE="tux_h264_1080i_paff_test"
    if skip_if_present "${BASE}.264" "H.264 1080i PAFF" "$BASE" "264" "ac3"; then
        return 0
    fi
    echo "==> Generating H.264 1080i PAFF via JM Reference Encoder (slow)..."
    if [[ ! -x "$JM_LENCOD" ]]; then
        echo "    SKIP: JM lencod_static not found at $JM_LENCOD" >&2
        return 0
    fi
    render_tux
    gen_audio ac3 "${BASE}.ac3"

    local RAW="${BASE}.yuv"
    echo "    Step 1/3: dump raw YUV (~7 GB)..."
    # shellcheck disable=SC2046  # the timeline builder emits separate ffmpeg arguments
    ffmpeg -y -hide_banner -loglevel warning -stats \
        $(build_tux_timeline_args 1920 1080 25) \
        -filter_complex "$TUX_FILTERGRAPH" \
        -map "[outv]" \
        -c:v rawvideo -pix_fmt yuv420p -f rawvideo \
        "$RAW"

    echo "    Step 2/3: JM encode (this is slow — expect 30+ min)..."
    local START
    START=$(date +%s)
    timeout 7200 "$JM_LENCOD" -d "$JM_CFG_DIR/encoder_main.cfg" -f "$SCRIPTDIR/paff.cfg" \
        -p InputFile="$RAW" -p OutputFile="${BASE}.264" \
        > "${BASE}.jm.log" 2>&1 || {
        local rc=$?
        echo "    WARNING: JM encode failed or timed out (rc=$rc)" >&2
        rm -f "$RAW"
        return 1
    }
    local ELAPSED=$(( $(date +%s) - START ))
    echo "    JM encode finished in ${ELAPSED}s"
    rm -f data.txt log.dat stats.dat leakybucketparam.cfg   # JM's reports, written to the current directory

    echo "    Step 3/3: verify VUI + PAFF flags..."
    rm -f "$RAW"
    local trace
    trace=$(ffmpeg -v debug -i "${BASE}.264" -c copy -bsf:v trace_headers -t 1 -f null - 2>&1)
    if ! grep -qE 'vui_parameters_present_flag.*= 1' <<<"$trace"; then
        echo "    WARNING: JM output has no VUI (paff.cfg EnableVUISupport set?)" >&2
        return 1
    fi
    if ! grep -qE 'field_pic_flag.*= 1' <<<"$trace"; then
        echo "    WARNING: JM output is not PAFF (field_pic_flag missing)" >&2
        return 1
    fi
    write_ttcut_project "$BASE" "264" "ac3"
    echo "    Done: ${BASE}.264 / ${BASE}.ac3 / ${BASE}.ttcut"
}
# PAFF with non-IDR I-slices after the first picture and a short POC cycle
# (log2_max_pic_order_cnt_lsb = 6): the copy keyframe of a Smart Cut seam is
# then a non-IDR I whose poc_lsb can land inside the re-encode's POC span,
# like DVB PAFF (Moon Crash, preview 5-6, 2026-12-24). One reference frame
# makes every I a clean entry point (with two, JM predicts across the I and a
# decode starting there matches no source frame); JM still marks references
# with MMCO commands, as the broadcasters do. 250 frames keep the
# single-threaded JM run to a few minutes.
# Short JM PAFF run with one IDR at the start and non-IDR I pictures after it.
# $1 base name, $2 label, $3 IntraPeriod, further arguments go to JM. With the
# BBP pattern a period of 25 puts every I picture right behind a P picture (no
# leading pictures); 24 puts it behind two B pictures, which then precede it
# in display order. An I picture is a clean entry only when nothing behind it
# reaches back past it: one reference frame does that, or two with
# PList0References=1 and IntraBottom=1 (the bottom field of an I picture is
# otherwise a P field predicting from the frame before).
generate_h264_1080i_paff_nonidr_variant() {
    local BASE="$1" LABEL="$2" INTRA="$3"
    shift 3
    local FRAMES=250
    if skip_if_present "${BASE}.264" "$LABEL" "$BASE" "264" ""; then
        return 0
    fi
    echo "==> Generating $LABEL via JM Reference Encoder..."
    if [[ ! -x "$JM_LENCOD" ]]; then
        echo "    SKIP: JM lencod_static not found at $JM_LENCOD" >&2
        return 0
    fi
    render_tux

    local RAW="${BASE}.yuv"
    echo "    Step 1/3: dump raw YUV (${FRAMES} frames)..."
    # shellcheck disable=SC2046  # the timeline builder emits separate ffmpeg arguments
    ffmpeg -y -hide_banner -loglevel warning -stats \
        $(build_tux_timeline_args 1920 1080 25) \
        -filter_complex "$TUX_FILTERGRAPH" \
        -map "[outv]" -frames:v "$FRAMES" \
        -c:v rawvideo -pix_fmt yuv420p -f rawvideo \
        "$RAW"

    echo "    Step 2/3: JM encode..."
    local START
    START=$(date +%s)
    timeout 3600 "$JM_LENCOD" -d "$JM_CFG_DIR/encoder_main.cfg" -f "$SCRIPTDIR/paff.cfg" \
        -p InputFile="$RAW" -p OutputFile="${BASE}.264" \
        -p FramesToBeEncoded="$FRAMES" -p IDRPeriod=0 -p IntraPeriod="$INTRA" \
        -p Log2MaxPOCLsbMinus4=2 "$@" \
        > "${BASE}.jm.log" 2>&1 || {
        local rc=$?
        echo "    WARNING: JM encode failed or timed out (rc=$rc)" >&2
        rm -f "$RAW"
        return 1
    }
    echo "    JM encode finished in $(( $(date +%s) - START ))s"
    # JM's reports and its reconstruction (ReconFile in encoder_main.cfg),
    # written to the current directory
    rm -f data.txt log.dat stats.dat leakybucketparam.cfg test_rec.yuv
    rm -f "$RAW"

    echo "    Step 3/3: verify PAFF, non-IDR I-slices, POC width..."
    local trace
    trace=$(ffmpeg -v debug -i "${BASE}.264" -c copy -bsf:v trace_headers -f null - 2>&1)
    if ! grep -qE 'field_pic_flag.*= 1' <<<"$trace"; then
        echo "    WARNING: JM output is not PAFF (field_pic_flag missing)" >&2
        return 1
    fi
    # JM codes only the first field of the first frame as IDR: one IDR NAL.
    if [[ $(grep -cE 'nal_unit_type +[0-9]+ = 5$' <<<"$trace") -ne 1 ]]; then
        echo "    WARNING: expected exactly one IDR NAL (the first field)" >&2
        return 1
    fi
    if ! grep -qE 'log2_max_pic_order_cnt_lsb_minus4 +[0-9]+ = 2$' <<<"$trace"; then
        echo "    WARNING: log2_max_pic_order_cnt_lsb is not 6" >&2
        return 1
    fi
    write_ttcut_project "$BASE" "264" ""
    echo "    Done: ${BASE}.264 / ${BASE}.ttcut"
}
generate_h264_1080i_paff_nonidr() {
    generate_h264_1080i_paff_nonidr_variant tux_h264_1080i_paff_nonidr_test \
        "H.264 1080i PAFF non-IDR" 25 -p NumberReferenceFrames=1
}
# Leading pictures that predict from the picture before the I picture, as in
# broadcast streams.
generate_h264_1080i_paff_leading() {
    generate_h264_1080i_paff_nonidr_variant tux_h264_1080i_paff_leading_test \
        "H.264 1080i PAFF non-IDR with leading pictures" 24 \
        -p NumberReferenceFrames=2 -p PList0References=1 -p IntraBottom=1
}
# Leading pictures by order only: with one reference frame they can predict
# from the I picture alone.
generate_h264_1080i_paff_leading_1ref() {
    generate_h264_1080i_paff_nonidr_variant tux_h264_1080i_paff_leading_1ref_test \
        "H.264 1080i PAFF non-IDR, leading pictures, one reference frame" 24 \
        -p NumberReferenceFrames=1
}
generate_mpeg2_576i_pal() {
    encode_variant tux_mpeg2_576i_pal_test m2v mp2 tux 720 576 25 \
        "MPEG-2 PAL DVB-SD 720x576 25fps interlaced" \
        --vf setfield=tff \
        -c:v mpeg2video -pix_fmt yuv420p -aspect 4:3 \
        -flags +ilme+ildct \
        -b:v 5M -minrate 5M -maxrate 9M -bufsize 1835008 \
        -force_key_frames "0,30,31,60,61,90,91" \
        -g 12
}
# ---------- MPEG-2 576i field-picture variant ----------
generate_mpeg2_576i_fieldpic() {
    generate_mpeg2_fieldpic tux_mpeg2_576i_fieldpic_test tux_mpeg2_576i_pal_test \
        generate_mpeg2_576i_pal "MPEG-2 576i field-picture variant"
}
generate_mpeg2_720p() {
    encode_variant tux_mpeg2_720p_test m2v mp2 tux 1280 720 50 \
        "MPEG-2 720p progressive 50fps" \
        -c:v mpeg2video -pix_fmt yuv420p -aspect 16:9 \
        -b:v 8M -minrate 8M -maxrate 12M -bufsize 1835008 \
        -force_key_frames "0,30,31,60,61,90,91" \
        -g 50
}

# ============================================================================
# Duplicate-segment generators (Equal-Frame-Search test fixtures, 30s each)
# ============================================================================
# Test pattern (per file):
#   - Reference frame: index R within instance 1 of Sequence A
#   - Search start:    index S = first frame of instance 2 of Sequence A
#   - Expected match:  offset R from S (= same content position in A2)
#
# Frame indices per fps:
#   25 fps:  A1=0..249, BLACK=250..299, A2=300..549, padding=550..749
#            Suggested test: Ref=100 (in A1), Search=300, expect offset 100
#   50 fps:  A1=0..499, BLACK=500..599, A2=600..1099, padding=1100..1499
#            Suggested test: Ref=200 (in A1), Search=600, expect offset 200

# ---------- HEVC 4K CRA-only Open-GOP, duplicate ----------
generate_hevc4k_cra_duplicate() {
    encode_variant tux_hevc4k_cra_duplicate 265 ac3 duplicate 3840 2160 50 \
        "HEVC 4K duplicate (Main 10, CRA-only Open-GOP, 30s)" \
        -c:v libx265 -preset fast -pix_fmt yuv420p10le -profile:v main10 \
        -x265-params "keyint=50:min-keyint=50:bframes=4:b-pyramid=1:open-gop=1:scenecut=0:repeat-headers=1:log-level=error"
}

# ---------- H.264 1080p progressive, duplicate ----------
generate_h264_1080p_progressive_duplicate() {
    encode_variant tux_h264_1080p_progressive_duplicate 264 ac3 duplicate 1920 1080 50 \
        "H.264 1080p progressive duplicate 50fps (High Profile, 30s)" \
        -c:v libx264 -preset fast -pix_fmt yuv420p -profile:v high \
        -x264-params "keyint=50:min-keyint=50:bframes=4:b-pyramid=normal:open-gop=1:scenecut=0:repeat-headers=1:force-cfr=1"
}

# ---------- H.264 1080i MBAFF, duplicate ----------
generate_h264_1080i_mbaff_duplicate() {
    encode_variant tux_h264_1080i_mbaff_duplicate 264 ac3 duplicate 1920 1080 25 \
        "H.264 1080i MBAFF duplicate 25fps (50 fields, 30s)" \
        -c:v libx264 -preset fast -pix_fmt yuv420p -profile:v high \
        -x264-params "keyint=25:min-keyint=25:bframes=4:b-pyramid=normal:scenecut=0:repeat-headers=1:interlaced=1:tff=1"
}

# ---------- MPEG-2 PAL DVB-SD, duplicate ----------
generate_mpeg2_576i_pal_duplicate() {
    encode_variant tux_mpeg2_576i_pal_duplicate m2v mp2 duplicate 720 576 25 \
        "MPEG-2 PAL DVB-SD duplicate 720x576 25fps (30s)" \
        --vf setfield=tff \
        -c:v mpeg2video -pix_fmt yuv420p -aspect 4:3 \
        -flags +ilme+ildct \
        -b:v 5M -minrate 5M -maxrate 9M -bufsize 1835008 \
        -force_key_frames "0,10,12,22" \
        -g 12
}

# ---------- MPEG-2 576i field-picture variant, duplicate ----------
generate_mpeg2_576i_fieldpic_duplicate() {
    generate_mpeg2_fieldpic tux_mpeg2_576i_fieldpic_duplicate tux_mpeg2_576i_pal_duplicate \
        generate_mpeg2_576i_pal_duplicate "MPEG-2 576i field-picture duplicate (30s)"
}

# ---------- MPEG-2 720p progressive, duplicate ----------
generate_mpeg2_720p_duplicate() {
    encode_variant tux_mpeg2_720p_duplicate m2v mp2 duplicate 1280 720 50 \
        "MPEG-2 720p progressive duplicate 50fps (30s)" \
        -c:v mpeg2video -pix_fmt yuv420p -aspect 16:9 \
        -b:v 8M -minrate 8M -maxrate 12M -bufsize 1835008 \
        -force_key_frames "0,10,12,22" \
        -g 50
}

# ---------- MPEG-2 576i synthetic multifile variant ----------
# Wraps the PAL m2v + audio into a single .ts, then dd-splits it
# at a TS-aligned (188-byte) offset into 00001.ts / 00002.ts under
# a synthetic recording directory. Exercises ttcut-demux's VDR
# multi-file detection and concat-demuxer extraction path on a
# recording with continuous PCR/PTS (the regular 2 GB split case).

generate_mpeg2_576i_multifile() {
    local rec_dir="$OUTDIR/tux_mpeg2_576i_multifile_test.rec"
    local seg1="$rec_dir/00001.ts"
    local seg2="$rec_dir/00002.ts"
    local marker="$rec_dir/info"

    if output_already_present "$marker"; then
        echo "[skip] $rec_dir/"
        return 0
    fi

    # Ensure PAL variant prerequisites exist
    local src_video="$OUTDIR/tux_mpeg2_576i_pal_test.m2v"
    local src_audio_mp2="$OUTDIR/tux_mpeg2_576i_pal_test.mp2"
    local src_audio_ac3="$OUTDIR/tux_mpeg2_576i_pal_test.ac3"
    local src_audio=""
    if [[ -s "$src_audio_mp2" ]]; then
        src_audio="$src_audio_mp2"
    elif [[ -s "$src_audio_ac3" ]]; then
        src_audio="$src_audio_ac3"
    fi
    if [[ ! -s "$src_video" || -z "$src_audio" ]]; then
        generate_mpeg2_576i_pal
        if [[ -s "$src_audio_mp2" ]]; then
            src_audio="$src_audio_mp2"
        elif [[ -s "$src_audio_ac3" ]]; then
            src_audio="$src_audio_ac3"
        fi
    fi

    mkdir -p "$rec_dir"

    local whole_ts="$rec_dir/.whole.ts"
    echo "[gen]  $rec_dir/00001.ts + 00002.ts"

    # Mux video + audio into one TS file.
    # -fflags +genpts on the raw ES video input generates missing PTS values
    # so the MPEG-TS muxer can assign PCR/PTS timestamps correctly.
    ffmpeg -y -loglevel error \
        -fflags +genpts -i "$src_video" -i "$src_audio" \
        -c copy -f mpegts "$whole_ts"

    # Split at half the file size, rounded down to a multiple of 188
    # (TS packet size). dd writes 00001.ts and 00002.ts with byte
    # boundaries that the MPEG-TS demuxer can resync from.
    local total_size split_pkt_count
    total_size=$(stat -c%s "$whole_ts")
    split_pkt_count=$(( total_size / 2 / 188 ))

    dd if="$whole_ts" of="$seg1" bs=188 count="$split_pkt_count" status=none
    dd if="$whole_ts" of="$seg2" bs=188 skip="$split_pkt_count" status=none

    rm -f "$whole_ts"

    # Touch a minimal VDR-style info marker so output_already_present treats
    # the directory as "generated" on subsequent runs.
    echo "Synthetic multi-file test recording" > "$marker"

    # Also write a .ttcut project file pointing at 00001.ts (video only)
    write_ttcut_project tux_mpeg2_576i_multifile_test ts "" "$seg1"

    echo "    Done: 00001.ts ($(du -h "$seg1" | cut -f1)) + 00002.ts ($(du -h "$seg2" | cut -f1))"
}

# ---------- Dispatch ----------
ARG="${1:-all}"
case "$ARG" in
    hevc4k)
        generate_hevc4k_cra
        ;;
    h264)
        generate_h264_1080p_progressive
        generate_h264_1080i_mbaff
        generate_h264_1080i_paff
        generate_h264_1080i_paff_nonidr
        generate_h264_1080i_paff_leading
        generate_h264_1080i_paff_leading_1ref
        ;;
    mpeg2)
        generate_mpeg2_576i_pal
        generate_mpeg2_720p
        generate_mpeg2_576i_fieldpic
        generate_mpeg2_576i_multifile
        ;;
    mpeg2_576i_fieldpic)
        generate_mpeg2_576i_fieldpic
        ;;
    mpeg2_576i_multifile)
        generate_mpeg2_576i_multifile
        ;;
    paff)
        generate_h264_1080i_paff
        ;;
    paff_nonidr)
        generate_h264_1080i_paff_nonidr
        ;;
    paff_leading)
        generate_h264_1080i_paff_leading
        generate_h264_1080i_paff_leading_1ref
        ;;
    duplicate)
        # Equal-Frame-Search test fixtures (PAFF deferred — JM Reference too slow)
        generate_hevc4k_cra_duplicate
        generate_h264_1080p_progressive_duplicate
        generate_h264_1080i_mbaff_duplicate
        generate_mpeg2_576i_pal_duplicate
        generate_mpeg2_576i_fieldpic_duplicate
        generate_mpeg2_720p_duplicate
        ;;
    all)
        generate_hevc4k_cra
        generate_h264_1080p_progressive
        generate_h264_1080i_mbaff
        generate_h264_1080i_paff
        generate_h264_1080i_paff_nonidr
        generate_h264_1080i_paff_leading
        generate_h264_1080i_paff_leading_1ref
        generate_mpeg2_576i_pal
        generate_mpeg2_720p
        generate_mpeg2_576i_fieldpic
        generate_mpeg2_576i_multifile
        generate_hevc4k_cra_duplicate
        generate_h264_1080p_progressive_duplicate
        generate_h264_1080i_mbaff_duplicate
        generate_mpeg2_576i_pal_duplicate
        generate_mpeg2_576i_fieldpic_duplicate
        generate_mpeg2_720p_duplicate
        ;;
    *)
        echo "Unknown argument: $ARG" >&2
        echo "Usage: $0 [all|hevc4k|h264|mpeg2|mpeg2_576i_fieldpic|mpeg2_576i_multifile|paff|paff_nonidr|paff_leading|duplicate]" >&2
        exit 1
        ;;
esac

# Only what this run wrote: a variant may have been skipped (no JM encoder).
for f in "${TO_RECORD[@]}"; do
    if [[ -s "$f" && $(stat -c %Y "$f") -ge $STARTED ]]; then fixture_made "$f" "$RECIPE"; fi
done
echo "==> All requested generations complete."
fixtures_publish "$STARTED"
