#!/bin/bash
# run-gates.sh - builds and runs every self-verdicting harness and gate script
# that needs nothing beyond the repository fixtures (the Tux set in
# $TTCUT_VIDEOS, $TTCUT_SAMPLES, synthetic files), one PASS/FAIL/SKIP
# line per gate with its run time. Quality roadmap step 1
# (docs/quality-roadmap.md): run before every merge to master and in the
# release skill (step 5).
#
#   tools/diag/run-gates.sh              all tiers
#   tools/diag/run-gates.sh --quick      tier unit only (no video fixtures)
#   tools/diag/run-gates.sh --list       print the table and exit
#   tools/diag/run-gates.sh --no-build   skip the cmake step
#   tools/diag/run-gates.sh NAME...      only these gates (names from --list)
#
# Tiers: unit = synthetic input or none, seconds each; tux = Tux fixtures,
# up to minutes each; san = sanitizer builds (ThreadSanitizer, AddressSanitizer).
#
# Verdict = exit code of the gate: 0 PASS; 77 SKIP (a prerequisite is missing,
# the reason is the first line of the log); 124 or 137 TIMEOUT; anything else
# FAIL. Exit code of the whole run: 0 all PASS, 1 at least one FAIL or
# TIMEOUT, 2 no FAIL but at least one SKIP.
#
# Every gate runs with QT_QPA_PLATFORM=offscreen, LANGUAGE unset, a private
# XDG_CONFIG_HOME and XDG_CACHE_HOME and a work directory of its own under
# the run directory (RUN, below): the user's TTCut-ng.conf is neither read nor written, a stored
# TempDirPath cannot leak in, and the log file a harness inspects is its own.
# The CMake targets a gate needs are built first, so no stale binary from an
# earlier session is ever run (the programs lie in build/diag, where git
# status shows nothing). The run prints the compiler warnings of that
# build and the number of files it compiled, after the build and again below
# the verdict line; the count does not change the exit code. Likewise the
# machine load (1-minute average) at the start and at the end, with a warning
# when other processes keep the machine busy: gates with a time bound can
# then fail for that reason alone. The load changes no verdict either.
#
# Deliberately NOT in the table:
#   need a display (refuse offscreen): test_dialog_then_cut,
#     test_filedialog_proxy, test_mainwindow_then_cut, test_preview_then_cut,
#     test_pulse_animation, test_pulse_stylesheet, test_repairdialog_mpv_lifecycle
#   compare two builds, need a baseline: gate_cut_identity.sh,
#     gate_refactor_identity.sh, gate_ac3fix.sh
#   need material outside the repository: gate_ac3_reencode_real.sh (a DVB AC3
#     recording), gate_av_sync_real.sh (recordings; sound against picture
#     through demux and cut), gate_audiofix.sh (NAS corpus, no skip
#     path), gate_h264_leading.sh corpus cases, test_wrapper_map and
#     test_stillframe (expectations frozen on corpus files), test_aspectscan
#     (no Tux fixture has an aspect switch), test_auto_anomaly_scan_trigger
#     project-markers (needs a project with an AudioAnomaly marker)
#   need material outside the repository, measured 2026-09-11 on the Tux set:
#     test_playback_mux_async (its header asks for a mux of several seconds;
#     on the 33 MB fixture the dialog never showed and progress stayed at -1,
#     3 of 18 checks failed), test_search_cancel (search mode decodes only
#     keyframes without DPB prefill, one packet with no cancel poll inside;
#     on the Tux fixtures such a decode takes 3-30 ms, the 40 % trigger lands
#     after it and a frame is produced; documented run: Moon-Crash 5000/77777),
#     test_h264_leading on the PAFF fixture (compares the raw AU map with
#     decoder frames, 6000 field AUs against 3000 frames - the gate covers
#     progressive and MBAFF only, as its header says)
#   helper missing: gate_hevc_align.sh (dump_img was never checked in)
#   report only, no verdict: test_nalu_parser, test_au_types, probe_copystart,
#     test_startcode_scan, test_esinfo_dump, test_frameindex_dump,
#     test_probe_video, test_rawmap, test_pillarbox, test_stilldisplay,
#     test_feed_decode, test_streampoint_order,
#     test_slider_decode_cost, test_mpeg2_seek, test_window_jump,
#     test_mpeg2_cutout, test_audio_header_strings, test_directed_search,
#     test_framesearch_progress, test_cutprogress, test_audiocut,
#     test_audioprogress, test_mkvmux, test_smartcut_seam (gated through
#     gate_h264_seam.sh instead), test_hevc_seam (needs a smart-cut output),
#     bench_playback_mux, repro_playback_mkv, dump_mpeg2_fields
set -u

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
D="$ROOT/tools/diag"
# shellcheck source=tools/diag/fixtures.sh
. "$D/fixtures.sh"          # sources tools/paths.sh
CACHE="$TTCUT_VIDEOS"
# shellcheck source=tools/diag/ttcut-project.sh
. "$D/ttcut-project.sh"
TESTDATA="$TTCUT_SAMPLES"
GATES_ROOT=/usr/local/src/CLAUDE_TMP/TTCut-ng/gates

V264="$CACHE/tux_h264_1080p_progressive_test.264"   # 1080p50 progressive
A264="$CACHE/tux_h264_1080p_progressive_test.ac3"   # 192 kbit/s, 768 B frames
SRT="$CACHE/tux_h264_1080p_progressive_test.srt"
PRJ264="$CACHE/tux_h264_1080p_progressive_test.ttcut"
MBAFF="$CACHE/tux_h264_1080i_mbaff_test.264"
PAFF="$CACHE/tux_h264_1080i_paff_test.264"
PAFFNI="$CACHE/tux_h264_1080i_paff_nonidr_test.264"
PAFFLEAD="$CACHE/tux_h264_1080i_paff_leading_test.264"       # leading pictures need the frame before the I picture
PAFFLEAD1="$CACHE/tux_h264_1080i_paff_leading_1ref_test.264" # one reference frame
H265="$CACHE/tux_hevc4k_cra_test.265"
TD="$ROOT/tools/diag/testdata/h264-syntax"
M2V="$CACHE/tux_mpeg2_576i_pal_test.m2v"
M2VFP="$CACHE/tux_mpeg2_576i_fieldpic_test.m2v"        # field pictures every 50 frames
MP2="$CACHE/tux_mpeg2_576i_pal_test.mp2"            # 192 kbit/s, 576 B frames
DEMUX="$ROOT/tools/ttcut-demux/ttcut-demux"
AUDIOFIX="$ROOT/tools/ttcut-audiofix/ttcut-audiofix"
AC3FIX="$ROOT/tools/ttcut-ac3fix/ttcut-ac3fix"

# ---- table: name | tier | timeout s | cmake targets (- = none) ---------------
# The gate function is gate_<name>; W (work dir) is set and current when it runs.
# One gate per program: where a program is run in several ways the gate is
# "cases <limit> <case>...", the cases are functions case_<name> further down,
# and the gate's time limit is the cases' limits added up.
GATES='
displayordermap        unit  120  test_displayordermap
bitstream              unit  120  test_bitstream
sps_basics_epb         unit  120  test_sps_basics_epb
h264_truncated_slice   unit  120  test_h264_truncated_slice
h264_mmco_neutralize   unit  120  test_h264_mmco_neutralize
h264_standin_release   unit  120  test_h264_standin_release
unrewritten_frames     unit  120  test_unrewritten_frames
leadingclass           unit  120  test_leadingclass
analysislog            unit  120  test_analysislog
aspectdetect           unit  120  test_aspectdetect
progressestimator      unit  120  test_progressestimator
streampoint_anomaly    unit  120  test_streampoint_anomaly
esinfo                 unit  120  test_esinfo
audiofix_esinfo        unit  120  test_audiofix_esinfo
audio_corruption_marker unit 120  test_audio_corruption_marker
mpeg2order             unit  120  test_mpeg2order
mkv_framerate          unit  300  test_mkvmux
mux_script             unit  120  test_mux_script
mpeg2_framerate        unit  300  test_mpeg2_framerate
audio_es_input         unit  300  test_audio_es_input
ac3_reencode           unit  300  test_ac3_reencode
framerate_assumed      unit  120  test_h26x_framerate
framerate_hint         unit  120  test_framerate_hint
subtitle_core          unit  60   test_subtitle_core
logging                unit  240  test_logging
log_app_file_off       tux   300  -
log_qdebug_context     tux   300  -
acm_cut_isolated       tux   300  -
navigator_refresh      tux   300  test_navigator_refresh
slider_drag            tux   300  test_slider_latency
slider_hold            tux   300  test_slider_latency
slider_wheel           tux   300  test_slider_latency
slider_click           tux   300  test_slider_latency
slider_end             tux   300  test_slider_latency
keyframe_preview_identity tux 300 test_keyframe_preview_identity
mpeg2_end_frame        tux   300  test_slider_latency
logo_roi               tux   300  test_logo_roi
open_cancel            tux   840  test_open_cancel
mpeg2_framerate_cut    tux   600  -
trackprops_autocut     tux   900  -
diag_target_complete   unit  60   -
cases_verdict          unit  60   -
quickjump_thumbheight  unit  120  test_quickjump_thumbheight
window_geometry        unit  120  test_window_geometry
container_sync         unit  120  test_container_sync
settings_cancel        unit  120  test_settings_cancel
analysis_task_lifetime unit  120  test_analysis_task_lifetime
streampoint_model_time unit  120  test_streampoint_model_time
project_load_rejected  unit  120  test_project_load_rejected
track_language         unit  60   test_track_language
project_missing_video  unit  120  test_project_missing_video
cut_range_check        unit  120  test_cut_range_check
cut_job_ownership      unit  120  test_cut_job_ownership
aspect_window          unit  120  test_aspect_window
aspect_hint            unit  300  test_aspect_hint
preview_clip_index     unit  300  test_preview_clip_index
preview_window_in_cut  unit  300  test_preview_window_in_cut
preview_audio_tracks   tux   600  test_preview_audio_tracks
aspect_autocut         unit  300  -
exit_cancel            tux   900  test_exit_cancel
save_suffix            tux   300  test_save_suffix
marker_cutpoint        tux   600  test_marker_cutpoint
quickjump_worker       tux   600  test_quickjump_worker
duplicate_cut          tux   600  test_duplicate_cut
cutlist_teardown       tux   600  test_cutlist_teardown
pool_abort             unit  120  test_pool_abort
abort_after_finish     unit  120  test_abort_after_finish
cutlist_minsize        unit  120  test_cutlist_minsize
keyboard_shortcuts     unit  120  test_keyboard_shortcuts
output_name            unit  120  test_output_name
progressbar_reshow     unit  120  test_progressbar_reshow
silence_unavailable    unit  120  test_silence_unavailable
anomalyscan            unit  300  test_anomalyscan
audiorepair            unit  300  test_audiorepair
audiorepair_cut        unit  300  test_audiorepair_cut
donorfill              unit  300  test_donorfill
repairdialog_model     unit  300  test_repairdialog_model
demux_framerate        unit  60   -
demux_sub_hi           unit  60   -
demux_slotplan         unit  120  -
demux_slot_e2e         unit  300  -
demux_trailing_nulls   unit  60   -
demux_glyph_lookup     unit  60   -
pts_boundaries         unit  120  -
demux_file_boundaries  unit  300  -
demux_damaged_packets  unit  300  -
au_without_slice       unit  600  test_au_count_match
vdr_example_names      unit  120  -
ocr_glyphs_selftest    unit  60   -
ffmpeg_edge_packets    unit  120  -
audiofix_log_text      unit  60   -
corpus_mirror          unit  60   -
paths                  unit  120  -
audiofix_edge          unit  240  -
audiofix_assemble      unit  120  -
ac3fix_contract        unit  120  -
screenshots_script     unit  60   -
logo                   unit  120  test_logo_render
app_icon               unit  60   test_app_icon
h264_leading           tux   600  test_h264_leading
sar                    tux   120  test_sar
decode_cancel          tux   300  test_decode_cancel
decode_cancel_yuv      tux   300  test_decode_cancel_yuv
adopt_paff             tux   300  test_adopt_paff
h26x_idr_before        tux   300  test_h26x_idr_before
h26x_framerate         tux   300  test_h26x_framerate
mpeg2_decoder_contract tux   300  test_mpeg2_decoder_contract
index_bundle_adopt     tux   300  test_index_bundle_adopt
aspectscan_mpeg2       tux   300  test_aspectscan_mpeg2
seqheader_missing      tux   300  test_seqheader_missing
headerlist_eof         tux   300  test_headerlist_eof
project_incompatible   tux   600  -
autocut_exit           tux   600  -
headless_settings      tux   600  -
mplex_target           tux   600  -
chapter_file           tux   600  -
segshape               tux   600  test_segshape
h264_seam              tux   600  test_smartcut_seam
h264_seam_paff         tux   600  test_smartcut_seam
h264_seam_paff_nonidr  tux   600  test_smartcut_seam
h264_seam_paff_leading tux   600  test_smartcut_seam
h264_seam_paff_wrap    tux   600  test_smartcut_seam
h264_seam_paff_leading_1ref tux 600 test_smartcut_seam
h264_seam_paff_tail    tux   600  test_smartcut_seam
h264_syntax_golden     tux   300  test_h264_syntax_golden
acmod_majority         tux   300  test_acmod_majority
hint_column            tux   300  test_hint_column
audiocutter_paths      tux   300  test_audiocutter_paths
mpv_loadfile_args      tux   300  test_mpv_loadfile_args
mpv_channels           unit  300  test_mpv_channels
mpv_speed              tux   300  test_mpv_speed
subtitle_delay         tux   600  test_subtitle_delay
audiorepair_persist    tux   600  test_audiorepair_persist
donorfill_app          tux   600  test_donorfill_app
screenshots_repair     tux   600  -
track_persist          tux   600  test_track_persist
track_props            tux   600  test_track_props
track_gui              tux   600  test_track_gui
preview_drift_rows     tux   600  test_preview_drift_rows
repair_window_edge     tux   600  test_repair_window_edge
marker_delete_repair   tux   600  test_marker_delete_repair
audio_order_reset      tux   600  test_audio_order_reset
anomaly_trigger        tux   1800 test_auto_anomaly_scan_trigger
cut_outcome            tux   600  test_cut_outcome
partial_track          tux   600  test_partial_track
project_roundtrip      tux   1800 test_project_roundtrip
quality_check          tux   900  -
open_track_failure     tux   600  test_open_track_failure
extra_index_rank       tux   300  test_extra_index_rank
stale_abort            tux   600  test_stale_abort
audiocut_abort         tux   300  test_audiocut_abort
audioonlycut_abort     tux   1800 test_audioonlycut_abort
h26xcut_abort          tux   3600 test_h26xcut_abort
mkvmux_abort           tux   300  test_mkvmux_abort
mkvmux_inputs          tux   300  test_mkvmux_inputs
mkvmux_trackprops      tux   300  test_mkvmux_trackprops
mka_interleave         tux   300  test_mka_interleave
mpeg2cut_abort         tux   3600 test_mpeg2cut_abort
cutsequence_abort      tux   900  test_cutsequence_abort
previewcut_abort       tux   3600 test_previewcut_abort
preview_clip           tux   3600 test_preview_clip
smartcut_abort         tux   1200 test_smartcut_abort
encode_tempdir         tux   900  test_mpeg2cut_abort
pool_crossthread       san   900  -
task_cleanup_order     san   600  -
'

# ---- helpers for the gate functions -----------------------------------------
need() { local f; for f in "$@"; do [ -e "$f" ] || { echo "SKIP: missing $f"; exit 77; }; done; }
need_bin() { local b="$TTCUT_DIAG_BIN/$1"; [ -x "$b" ] || { echo "SKIP: not built: $b"; exit 77; }; }

# cases <limit s> <case>...: one gate for several cases of one program. A
# case is a function case_<name>; it runs as a gate does - a process, a work
# directory with home and settings of its own ($W/<name>), its own time limit.
# Every case runs, whatever the ones before it did. The gate's exit status:
# 124 when a case ran out of time, else 1 when one failed, else 77 when one
# missed a prerequisite, else 0. The log holds a line "=== case <name>:
# <verdict>" per case.
cases() {
  local secs=$1 c rc cw failed=0 skipped=0 timedout=0
  shift
  for c in "$@"; do
    cw="$W/$c"; mkdir -p "$cw/xdg-config" "$cw/xdg-cache" "$cw/home"
    echo "=== case $c"
    W="$cw" HOME="$cw/home" XDG_CONFIG_HOME="$cw/xdg-config" XDG_CACHE_HOME="$cw/xdg-cache" \
      timeout -k 10 "$secs" "$D/run-gates.sh" --exec-case "$c"   # not $0: the gate runs in its work directory
    rc=$?
    case $rc in
      0)       echo "=== case $c: PASS" ;;
      77)      echo "=== case $c: SKIP"; skipped=1 ;;
      124|137) echo "=== case $c: TIMEOUT"; timedout=1 ;;
      *)       echo "=== case $c: FAIL (rc=$rc)"; failed=1 ;;
    esac
  done
  [ $timedout -eq 1 ] && return 124
  [ $failed -eq 1 ] && return 1
  [ $skipped -eq 1 ] && return 77
  return 0
}

# stereo + 5.1 + stereo at one frame size plus four junk bytes; the recipe of
# gate_ac3fix.sh, kept identical so both see the same acmod switches.
# Pink noise as AC3: every frame differs from every other, so a timing
# difference of even one audio frame shows up as different bytes. A steady
# tone does NOT work for this - it encodes to repeating frames, and a
# whole-frame shift then copies identical bytes (measured 2026-09-22 on the
# tux AC3: a 200 ms track delay left the cut audio byte-identical).
make_noise_ac3() {
  ffmpeg -y -v error -f lavfi -i "anoisesrc=d=120:c=pink:r=48000:a=0.3" \
      -af "aformat=channel_layouts=stereo" -c:a ac3 -b:a 448k "$1"
}

# Two 60 s AC3 tracks for the per-track burst check: a quiet 440 Hz sine
# (amplitude 0.02, above the -40 dB audibility floor), and the same sine with
# 60 ms of loud noise right before 20.000 s - the end of a cut at frame 999 of
# a 50 fps stream.
make_burst_pair() {
  ffmpeg -y -v error -f lavfi -i "aevalsrc=0.02*sin(2*PI*440*t)|0.02*sin(2*PI*440*t):d=60:s=48000" \
      -c:a ac3 -b:a 448k "$1" || return 1
  ffmpeg -y -v error -f lavfi \
      -i "aevalsrc=if(between(t\,19.94\,20.0)\,0.9*(2*random(0)-1)\,0.02*sin(2*PI*440*t))|if(between(t\,19.94\,20.0)\,0.9*(2*random(1)-1)\,0.02*sin(2*PI*440*t)):d=60:s=48000" \
      -c:a ac3 -b:a 448k "$2"
}

make_mixed_ac3() {
  local out=$1 t; t=$(mktemp -d)
  ffmpeg -y -v error -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=8" \
      -ac 2 -c:a ac3 -b:a 448k "$t/stereo.ac3" || return 1
  ffmpeg -y -v error -f lavfi -i "sine=frequency=330:sample_rate=48000:duration=4" \
      -af "pan=5.1|FL=c0|FR=c0|FC=c0|LFE=c0|BL=c0|BR=c0" \
      -c:a ac3 -b:a 448k "$t/s51.ac3" || return 1
  { cat "$t/stereo.ac3" "$t/s51.ac3" "$t/stereo.ac3"; printf 'junk'; } > "$out"
  rm -rf "$t"
}

# 12 s MPEG-2 with open GOPs (-bf 2: from the second GOP on every I-picture
# has two leading B-pictures) whose sequence headers 10..14 are patched to
# 16:9; the rest stays 4:3. $2 receives "A B", the display positions of the
# first and last 16:9 picture, computed from GOP base + temporal_reference -
# an oracle that does not go through TTCut's index list.
make_aspect_m2v() {
  local out=$1 expect=$2
  ffmpeg -y -v error -f lavfi -i "testsrc2=size=720x576:rate=25" -t 12 \
      -c:v mpeg2video -pix_fmt yuv420p -aspect 4:3 -b:v 4M -bf 2 -g 12 \
      -sc_threshold 1000000000 -f mpeg2video "$out.src" || return 1
  python3 - "$out.src" "$out" "$expect" <<'PY' || return 1
import sys
d = bytearray(open(sys.argv[1], 'rb').read())
PATCH = range(10, 15)
k = pos = 0
while (i := d.find(b'\x00\x00\x01\xb3', pos)) >= 0:
    if k in PATCH:
        d[i + 7] = (d[i + 7] & 0x0F) | 0x30      # aspect_ratio_information = 3
    k += 1
    pos = i + 4
assert k > max(PATCH), f"only {k} sequence headers"
open(sys.argv[2], 'wb').write(d)
pos = pic = base = 0
ar = None
wide = []
while (i := d.find(b'\x00\x00\x01', pos)) >= 0 and i + 6 <= len(d):
    c = d[i + 3]
    if c == 0xB3:
        ar = d[i + 7] >> 4
    elif c == 0xB8:
        base = pic
    elif c == 0x00:
        tref = (d[i + 4] << 2) | (d[i + 5] >> 6)
        if ar == 3:
            wide.append(base + tref)
        pic += 1
    pos = i + 3
wide.sort()
assert wide and wide == list(range(wide[0], wide[-1] + 1)), "16:9 run not contiguous"
open(sys.argv[3], 'w').write(f"{wide[0]} {wide[-1]}\n")
PY
  rm -f "$out.src"
}

# Two-track MPEG-2 project with a cut, as test_audio_order_reset.cpp documents.
make_two_track_project() {
  local out=$1
  cp "$MP2" "$W/tux_audio_eng.mp2"; cp "$MP2" "$W/tux_audio_deu.mp2"
  cat > "$out" <<PRJ
<!DOCTYPE TTCut-Projectfile>
<TTCut-Projectfile>
 <Version>1.0</Version>
 <Video>
  <Order>0</Order>
  <Name>$M2V</Name>
  <Audio><Order>0</Order><Name>$W/tux_audio_eng.mp2</Name><Language>eng</Language></Audio>
  <Audio><Order>1</Order><Name>$W/tux_audio_deu.mp2</Name><Language>deu</Language></Audio>
  <Cut><Order>0</Order><CutIn>200</CutIn><CutOut>400</CutOut></Cut>
 </Video>
</TTCut-Projectfile>
PRJ
}

# ---- tier unit ---------------------------------------------------------------
# cases() itself: what a gate made of several cases reports. Four cases made
# for this - one passes, one fails, one misses a prerequisite, one runs out
# of time.
case_verdict_pass() { : > "$W/ran"; }
case_verdict_fail() { : > "$W/ran"; exit 3; }
case_verdict_skip() { need "$W/does-not-exist"; }
case_verdict_slow() { sleep 30; }
gate_cases_verdict() {
  local rc=0 got
  expect() {   # <expected exit status> <what> <case>...
    local want=$1 what=$2; shift 2
    rm -f "$W"/verdict_*/ran
    ( cases 2 "$@" ) > "$W/out.log" 2>&1; got=$?
    if [ "$got" -eq "$want" ]; then echo "PASS: $what -> $got"; else echo "FAIL: $what -> $got, expected $want"; cat "$W/out.log"; rc=1; fi
  }
  expect 0   "all cases pass" verdict_pass
  expect 1   "one case fails" verdict_fail verdict_pass
  [ -e "$W/verdict_pass/ran" ] && echo "PASS: the case behind a failed one still runs" || { echo "FAIL: the case behind a failed one did not run"; rc=1; }
  grep -q "^=== case verdict_fail: FAIL (rc=3)" "$W/out.log" && grep -q "^=== case verdict_pass: PASS" "$W/out.log" \
    && echo "PASS: the log names each case with its verdict" || { echo "FAIL: verdict lines missing"; cat "$W/out.log"; rc=1; }
  expect 77  "one case misses a prerequisite, none fails" verdict_pass verdict_skip
  expect 1   "a failure outranks a missing prerequisite" verdict_skip verdict_fail
  expect 124 "one case runs out of time" verdict_slow verdict_pass
  [ -e "$W/verdict_pass/ran" ] && echo "PASS: the case behind a timed-out one still runs" || { echo "FAIL: the case behind a timed-out one did not run"; rc=1; }
  return $rc
}
gate_displayordermap()       { "$TTCUT_DIAG_BIN/test_displayordermap"; }
gate_bitstream()             { "$TTCUT_DIAG_BIN/test_bitstream"; }
gate_sps_basics_epb()        { "$TTCUT_DIAG_BIN/test_sps_basics_epb"; }
gate_h264_truncated_slice()  { "$TTCUT_DIAG_BIN/test_h264_truncated_slice"; }
gate_h264_mmco_neutralize()  { "$TTCUT_DIAG_BIN/test_h264_mmco_neutralize"; }
gate_h264_standin_release()  { "$TTCUT_DIAG_BIN/test_h264_standin_release"; }
gate_unrewritten_frames()    { "$TTCUT_DIAG_BIN/test_unrewritten_frames"; }
gate_leadingclass()          { "$TTCUT_DIAG_BIN/test_leadingclass"; }
gate_analysislog()           { "$TTCUT_DIAG_BIN/test_analysislog"; }
gate_aspectdetect()          { "$TTCUT_DIAG_BIN/test_aspectdetect"; }
gate_progressestimator()     { "$TTCUT_DIAG_BIN/test_progressestimator"; }
gate_streampoint_anomaly()   { "$TTCUT_DIAG_BIN/test_streampoint_anomaly"; }
gate_esinfo()                { "$TTCUT_DIAG_BIN/test_esinfo"; }
gate_audiofix_esinfo()       { "$TTCUT_DIAG_BIN/test_audiofix_esinfo"; }
gate_audio_corruption_marker() { "$TTCUT_DIAG_BIN/test_audio_corruption_marker"; }
gate_mpeg2order()            { "$TTCUT_DIAG_BIN/test_mpeg2order"; }
gate_mkv_framerate()         { "$D/gate_mkv_framerate.sh" "$W"; }
gate_mux_script()             { "$TTCUT_DIAG_BIN/test_mux_script" "$W"; }
gate_mpeg2_framerate()        { "$D/gate_mpeg2_framerate.sh" "$W"; }
# Every program this table runs must be built by `cmake --build build --target
# diag` (diag + diag-abort). 14 were not until 2026-09-24: after a diag build,
# `--no-build` or a direct call then ran a stale binary without any sign.
gate_diag_target_complete() {
  python3 - "$D/run-gates.sh" "$D/CMakeLists.txt" <<'PY'
import re, sys
gates = open(sys.argv[1]).read()
table = gates[gates.index("GATES='") + 7:]
table = table[:table.index("'")]
wanted = set()
for line in table.splitlines():
    cols = line.split()
    if len(cols) >= 4 and cols[3] != "-":
        wanted.update(cols[3].split(","))
cmake = open(sys.argv[2]).read()
built = set()
for name in ("diag", "diag-abort"):
    m = re.search(r"add_custom_target\(" + re.escape(name) + r"\s+DEPENDS(.*?)\)", cmake, re.S)
    if not m:
        print(f"FAIL: target {name} not found"); sys.exit(1)
    built.update(m.group(1).split())
missing = sorted(wanted - built)
print(f"{len(wanted)} programs in the gate table, {len(built)} in diag/diag-abort")
if missing:
    print("FAIL: not built by the diag target: " + " ".join(missing)); sys.exit(1)
print("PASS: every gate program is part of the diag target")
PY
}
# The 720p50 Tux MPEG-2 cut 100-599 is 500 frames = 10 s. Read as 25 fps
# (before 2026-09-24) it became a 20 s MKV at half speed, with the audio cut
# from 4-24 s instead of 2-12 s.
gate_mpeg2_framerate_cut() {
  local m2v="$CACHE/tux_mpeg2_720p_test.m2v" mp2="$CACHE/tux_mpeg2_720p_test.mp2"
  need "$m2v" "$mp2"
  mkdir -p "$W/out"
  ttcut_project_xml "$m2v" "$mp2" - 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/p.ttcut" --auto-cut "$W/out/p.mkv" \
    || { echo "FAIL: auto-cut failed"; exit 1; }
  local v a
  v=$(ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 "$W/out/p.mkv" | sort -g | tail -1)
  a=$(ffprobe -v error -select_streams a:0 -show_entries packet=pts_time -of csv=p=0 "$W/out/p.mkv" | sort -g | tail -1)
  echo "last video pts $v s (want 9.98), last audio pts $a s (want about 10)"
  awk -v v="$v" -v a="$a" 'BEGIN { exit !(v > 9.93 && v < 10.03 && a > 9.8 && a < 10.2) }' \
    || { echo "FAIL: the cut does not run at 50 fps"; exit 1; }
  echo "PASS: 720p50 cut is 10 s of video and 10 s of audio"; }
gate_trackprops_autocut() {
  need "$TESTDATA/tux_test.264" "$TESTDATA/tux_test.ac3" "$M2V" "$MP2"
  "$D/gate_trackprops_autocut.sh" "$W" "$ROOT/build/ttcut-ng" "$TESTDATA/tux_test.264" "$TESTDATA/tux_test.ac3" "$M2V" "$MP2"; }
gate_quickjump_thumbheight() { "$TTCUT_DIAG_BIN/test_quickjump_thumbheight"; }
gate_audio_es_input()        { "$TTCUT_DIAG_BIN/test_audio_es_input" "$W"; }
gate_ac3_reencode()          { "$TTCUT_DIAG_BIN/test_ac3_reencode" "$W"; }
gate_window_geometry()       { "$TTCUT_DIAG_BIN/test_window_geometry"; }
gate_container_sync()        { "$TTCUT_DIAG_BIN/test_container_sync"; }
gate_settings_cancel()       { "$TTCUT_DIAG_BIN/test_settings_cancel"; }
gate_analysis_task_lifetime() { "$TTCUT_DIAG_BIN/test_analysis_task_lifetime"; }
gate_streampoint_model_time() { "$TTCUT_DIAG_BIN/test_streampoint_model_time"; }
gate_project_load_rejected() { "$TTCUT_DIAG_BIN/test_project_load_rejected" "$W"; }
gate_track_language()      { "$TTCUT_DIAG_BIN/test_track_language"; }
gate_project_missing_video() { "$TTCUT_DIAG_BIN/test_project_missing_video" "$W"; }
gate_cut_range_check() { "$TTCUT_DIAG_BIN/test_cut_range_check" "$W"; }
gate_cut_job_ownership() { "$TTCUT_DIAG_BIN/test_cut_job_ownership" "$W"; }
gate_exit_cancel() { cases 300 exit_cancel exit_discard exit_savefail; }
case_exit_cancel()           { need "$V264"; "$TTCUT_DIAG_BIN/test_exit_cancel" "$V264" cancel; }
case_exit_discard()          { need "$V264"; "$TTCUT_DIAG_BIN/test_exit_cancel" "$V264" discard; }
case_exit_savefail()         { need "$V264"; "$TTCUT_DIAG_BIN/test_exit_cancel" "$V264" savefail; }
gate_save_suffix()           { need "$V264"; mkdir -p "$W/save"; "$TTCUT_DIAG_BIN/test_save_suffix" "$V264" "$W/save"; }
gate_marker_cutpoint() { cases 300 marker_cutpoint_mpeg2 marker_cutpoint_h264; }
case_marker_cutpoint_mpeg2() { need "$M2V";  "$TTCUT_DIAG_BIN/test_marker_cutpoint" "$M2V"; }
case_marker_cutpoint_h264()  { need "$V264"; "$TTCUT_DIAG_BIN/test_marker_cutpoint" "$V264"; }
gate_quickjump_worker() { cases 300 quickjump_worker_h264 quickjump_worker_mpeg2; }
case_quickjump_worker_h264()  { need "$V264"; "$TTCUT_DIAG_BIN/test_quickjump_worker" "$V264"; }
case_quickjump_worker_mpeg2() { need "$M2V";  "$TTCUT_DIAG_BIN/test_quickjump_worker" "$M2V"; }
gate_duplicate_cut() { cases 300 duplicate_cut_beyond duplicate_cut_fits; }
case_duplicate_cut_beyond() { need "$M2V"; need "$M2VFP"; "$TTCUT_DIAG_BIN/test_duplicate_cut" "$M2V" "$M2VFP" action; }
case_duplicate_cut_fits()   { need "$M2V"; need "$M2VFP"; "$TTCUT_DIAG_BIN/test_duplicate_cut" "$M2V" "$M2VFP" action fits; }
# Closing the window with cuts in the list. "moved": a row was moved up before,
# so teardown takes a row out of the middle of the tree (abort in QList::at).
gate_cutlist_teardown() { cases 300 cutlist_teardown_moved cutlist_teardown_selected cutlist_teardown_plain; }
case_cutlist_teardown_moved()    { need "$M2V"; "$TTCUT_DIAG_BIN/test_cutlist_teardown" "$M2V" 1 selected moveup; }
case_cutlist_teardown_selected() { need "$M2V"; "$TTCUT_DIAG_BIN/test_cutlist_teardown" "$M2V" 3 selected; }
case_cutlist_teardown_plain()    { need "$M2V"; "$TTCUT_DIAG_BIN/test_cutlist_teardown" "$M2V" -1; }
gate_pool_abort()            { "$TTCUT_DIAG_BIN/test_pool_abort"; }
gate_abort_after_finish()    { "$TTCUT_DIAG_BIN/test_abort_after_finish"; }
gate_cutlist_minsize()       { "$TTCUT_DIAG_BIN/test_cutlist_minsize"; }
gate_keyboard_shortcuts()    { "$TTCUT_DIAG_BIN/test_keyboard_shortcuts"; }
gate_output_name()           { "$TTCUT_DIAG_BIN/test_output_name"; }
gate_progressbar_reshow()    { "$TTCUT_DIAG_BIN/test_progressbar_reshow"; }
gate_silence_unavailable()   { "$TTCUT_DIAG_BIN/test_silence_unavailable"; }
gate_anomalyscan()           { "$TTCUT_DIAG_BIN/test_anomalyscan"; }
gate_audiorepair()           { "$TTCUT_DIAG_BIN/test_audiorepair"; }
gate_audiorepair_cut()       { "$TTCUT_DIAG_BIN/test_audiorepair_cut"; }
gate_donorfill()             { "$TTCUT_DIAG_BIN/test_donorfill"; }
gate_repairdialog_model()    { need "$TESTDATA/tux_test.264" "$TESTDATA/tux_test.ac3"; "$TTCUT_DIAG_BIN/test_repairdialog_model"; }
gate_demux_framerate()       { need "$DEMUX"; "$D/gate_demux_framerate.sh"; }
gate_demux_sub_hi()          { need "$DEMUX"; "$D/gate_demux_sub_hi.sh"; }
gate_demux_slotplan()        { need "$DEMUX"; "$D/gate_demux_slotplan.sh"; }
gate_demux_slot_e2e()        { need "$DEMUX" "$AUDIOFIX"; "$D/gate_demux_slot_e2e.sh"; }
gate_demux_trailing_nulls()  { need "$DEMUX"; "$D/gate_demux_trailing_nulls.sh"; }
gate_demux_glyph_lookup()    { need "$DEMUX"; "$D/gate_demux_glyph_lookup.sh"; }
gate_pts_boundaries()        { "$D/gate_pts_boundaries.sh"; }
gate_demux_file_boundaries() { need "$DEMUX" "$AUDIOFIX"; "$D/gate_demux_file_boundaries.sh"; }
gate_demux_damaged_packets() { need "$DEMUX" "$AUDIOFIX"; "$D/gate_demux_damaged_packets.sh"; }
# A picture without a slice NAL (slice start code damaged) must not make the
# recording uncuttable; one generated recording per codec.
gate_au_without_slice() { cases 300 au_without_slice_h264 au_without_slice_hevc; }
case_au_without_slice_h264() { need "$DEMUX" "$AUDIOFIX"; "$D/gate_au_without_slice.sh" h264; }
case_au_without_slice_hevc() { need "$DEMUX" "$AUDIOFIX"; "$D/gate_au_without_slice.sh" hevc; }
gate_vdr_example_names()     { need "$DEMUX"; "$D/gate_vdr_example_names.sh" "$W"; }
# Edge-repair rules and line bands of the subtitle glyph repair (needs Pillow).
gate_ocr_glyphs_selftest() {
  python3 -c "import PIL" 2>/dev/null || { echo "SKIP: python3-pil not installed"; exit 77; }
  python3 "$ROOT/tools/ttcut-demux/ttcut-ocr-glyphs" --selftest
}
gate_ffmpeg_edge_packets()   { need "$DEMUX"; "$D/gate_ffmpeg_edge_packets.sh" "$DEMUX"; }
gate_audiofix_log_text()     { need "$DEMUX"; "$D/gate_audiofix_log_text.sh" "$DEMUX"; }
gate_corpus_mirror()         { "$D/gate_corpus_mirror.sh" "$W"; }
gate_paths()                 { "$D/gate_paths.sh" "$W"; }
gate_audiofix_edge() { cases 120 audiofix_edge_ac3 audiofix_edge_mp2; }
case_audiofix_edge_ac3()     { need "$AUDIOFIX" "$A264"; "$D/gate_audiofix_edge.sh" "$AUDIOFIX" "$A264" 768; }
case_audiofix_edge_mp2()     { need "$AUDIOFIX" "$MP2";  "$D/gate_audiofix_edge.sh" "$AUDIOFIX" "$MP2" 576; }
gate_audiofix_assemble()     { need "$AUDIOFIX"; "$D/gate_audiofix_assemble.sh" "$AUDIOFIX"; }
# tools/ttcut-screenshots.sh must fail when the application run fails or
# leaves no image (audit run 20, T5); it used to report "0 updated" with exit
# code 0. The fixture has to exist, or the script would first encode it.
gate_screenshots_script() {
  need "$TESTDATA/tux_test.264" "$TESTDATA/tux_test.ac3"
  local b rc want log
  for b in /bin/false /bin/true; do
    log="$W/$(basename "$b").log"
    rc=0; TTCUT_BINARY=$b "$ROOT/tools/ttcut-screenshots.sh" "$W/out" > "$log" 2>&1 || rc=$?
    want="screenshot run failed"; [ "$b" = /bin/true ] && want="produced no image"
    if [ "$rc" -eq 1 ] && grep -q "$want" "$log"; then echo "PASS: $b -> exit 1, \"$want\""
    else echo "FAIL: $b -> exit $rc, expected 1 and \"$want\""; exit 1; fi
  done
}
gate_ac3fix_contract()       { need "$AC3FIX" "$DEMUX"; "$D/gate_ac3fix_contract.sh" "$AC3FIX" "$DEMUX" "$W"; }
gate_logo()                  { "$D/gate_logo.sh" "$ROOT" "$W"; }
gate_app_icon()              { "$TTCUT_DIAG_BIN/test_app_icon"; }

# ---- tier tux ----------------------------------------------------------------
# Only the progressive fixture has a documented drop count (0, IDR start); the
# other three still assert displayToDecode(0) and the prefix alignment.
# The harness decodes the whole file single-threaded for its ground truth but
# compares only the first 2000 display positions, so a 2000-AU head slice
# (byte-identical start) checks the same window: 65 s -> about 20 s, most of
# it the 4K HEVC fixture (measured 2026-09-25).
gate_h264_leading()  { need "$V264" "$MBAFF" "$H265"
                       ffmpeg -y -v error -i "$V264"  -c copy -frames:v 2000 -f h264 "$W/prog.264"  || exit 1
                       ffmpeg -y -v error -i "$MBAFF" -c copy -frames:v 2000 -f h264 "$W/mbaff.264" || exit 1
                       ffmpeg -y -v error -i "$H265"  -c copy -frames:v 2000 -f hevc "$W/hevc.265"  || exit 1
                       "$D/gate_h264_leading.sh" "$TTCUT_DIAG_BIN/test_h264_leading" "$W/prog.264:0" "$W/mbaff.264" "$W/hevc.265"; }
gate_sar()           { need "$V264"; "$TTCUT_DIAG_BIN/test_sar" "$V264" 1.0; }
gate_decode_cancel()     { need "$V264"; "$TTCUT_DIAG_BIN/test_decode_cancel" "$V264" 1500; }
gate_decode_cancel_yuv() { need "$V264"; "$TTCUT_DIAG_BIN/test_decode_cancel_yuv" "$V264" 1500; }
gate_adopt_paff()        { need "$PAFF"; "$TTCUT_DIAG_BIN/test_adopt_paff" "$PAFF" 200; }
# findIDRBefore = last true IDR at or before a display position; open GOP
# (progressive H.264, HEVC CRA: IDR at 0 only) and closed GOP (PAFF). 600-AU
# head slices hold 12 GOPs each, enough for the leading-picture cases.
gate_h26x_idr_before()   { need "$V264" "$PAFF" "$H265"
                           ffmpeg -y -v error -i "$V264" -c copy -frames:v 600 -f h264 "$W/prog.264" || exit 1
                           ffmpeg -y -v error -i "$PAFF" -c copy -frames:v 600 -f h264 "$W/paff.264" || exit 1
                           ffmpeg -y -v error -i "$H265" -c copy -frames:v 600 -f hevc "$W/hevc.265" || exit 1
                           "$TTCUT_DIAG_BIN/test_h26x_idr_before" "$W/prog.264" "$W/paff.264" "$W/hevc.265"; }
# Raw ES without SPS timing: 25 fps assumed, not libav's 1200000/1.
# A .info without frame_rate gives no rate (not TTESInfo's default 25).
gate_framerate_assumed() { need "$TD/novui.264" "$TD/novui.265"
                           cp "$TD/novui.264" "$W/norate.264"
                           printf '[video]\nfile=norate.264\ncodec=h264\n' > "$W/norate.info"
                           "$TTCUT_DIAG_BIN/test_h26x_framerate" "$TD/novui.264=25:Assumed:log=no .info and no SPS timing" \
                               "$TD/novui.265=25:Assumed" \
                               "$W/norate.264=25:Assumed:log=.info without frame_rate and no SPS timing"; }
# SRT parser, time lookup and cut (audit run 14): .srt files written by the harness.
gate_subtitle_core()     { "$TTCUT_DIAG_BIN/test_subtitle_core" "$W"; }
# Logger (audit run 15, docs/code-map/logging.md). FATAL must also reach stderr.
gate_logging() { cases 60 log_levels log_file_off log_libav_mpv log_rotation; }
case_log_levels() {
  "$TTCUT_DIAG_BIN/test_logging" levels "$W/levels.log" 2>"$W/stderr" || exit 1
  grep -q "MARK-FATAL" "$W/stderr" || { echo "FAIL: the FATAL line did not reach stderr"; exit 1; }
  echo "PASS: the FATAL line reached stderr"
}
# With "create log file" off, nothing may rotate or write the log - not the
# settings load (harness) and not the lines of the app's start (app gate).
log_settings_file_off() {
  mkdir -p "$XDG_CONFIG_HOME/TTCut-ng" "$XDG_CACHE_HOME/ttcut-ng"
  printf '[Settings]\nLogFile\\CreateLogFile=false\n' > "$XDG_CONFIG_HOME/TTCut-ng/TTCut-ng.conf"
  echo "MARK-OLD-SESSION" > "$XDG_CACHE_HOME/ttcut-ng/logfile.log"
}
log_left_alone() {   # $1 = log file, $2 = what ran
  if [ "$(cat "$1")" != "MARK-OLD-SESSION" ] || [ -e "$1.1" ]; then
    echo "FAIL: $2 rotated or wrote the log:"; ls "$(dirname "$1")"; head -3 "$1"; exit 1
  fi
  echo "PASS: $2 left the log alone"
}
case_log_file_off() {
  log_settings_file_off
  "$TTCUT_DIAG_BIN/test_logging" fileoff || exit 1
  log_left_alone "$XDG_CACHE_HOME/ttcut-ng/logfile.log" "loading the settings (log file off)"
}
case_log_libav_mpv()    { "$TTCUT_DIAG_BIN/test_logging" mpv "$W/mpv.log"; }
# Two rotations without gzip on the PATH: every session must survive, as a
# valid .gz, and no .uncompressed fallback may appear.
case_log_rotation() {
  local L="$W/r/logfile.log" f
  mkdir -p "$W/r" "$W/nobin"
  echo "MARK-SESSION-A" > "$L"; echo "MARK-SESSION-B" > "$L.1"
  for _ in 1 2; do PATH="$W/nobin" "$TTCUT_DIAG_BIN/test_logging" rotate "$L" >/dev/null || exit 1; done
  grep -q "MARK-ROTATE-RUN" "$L.1" \
    && [ "$(gzip -dc "$L.2.gz" 2>/dev/null)" = "MARK-SESSION-A" ] \
    && [ "$(gzip -dc "$L.3.gz" 2>/dev/null)" = "MARK-SESSION-B" ] \
    || { echo "FAIL: sessions lost in the rotation:"; for f in "$W"/r/*; do echo "  ${f##*/}: $( (gzip -dc "$f" 2>/dev/null || cat "$f") | head -1)"; done; exit 1; }
  ls "$W"/r/*.uncompressed >/dev/null 2>&1 && { echo "FAIL: a .uncompressed fallback was left"; exit 1; }
  echo "PASS: two rotations without gzip kept every session"
}
# qt.qpa debug categories log while QApplication is still being built, i.e.
# before the settings are loaded.
gate_log_app_file_off() {
  need "$V264" "$A264"; mkdir -p "$W/out"
  log_settings_file_off
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  QT_LOGGING_RULES="qt.qpa.*=true" LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/p.ttcut" \
    --auto-cut "$W/out/p.mkv" >"$W/app.out" 2>&1 || { echo "FAIL: auto-cut failed"; exit 1; }
  log_left_alone "$XDG_CACHE_HOME/ttcut-ng/logfile.log" "the app (log file off)"
}
# The application's own qDebug lines carry file and line, not [qt].
gate_log_qdebug_context() {
  need "$V264" "$A264"; mkdir -p "$W/out"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/p.ttcut" --auto-cut "$W/out/p.mkv" \
    >"$W/app.out" 2>&1 || { echo "FAIL: auto-cut failed"; exit 1; }
  local log="$XDG_CACHE_HOME/ttcut-ng/logfile.log"
  grep -Eq '^\[debug\]\[[0-9:]+\]\[ttcutprojectdata:[0-9]+\] TTCutProjectData::parseVideoSection' "$log" \
    || { echo "FAIL: qDebug line without file:line - got: $(grep -m1 'parseVideoSection' "$log")"; exit 1; }
  echo "PASS: $(grep -m1 'parseVideoSection' "$log")"
}
# The cut overview bar above the slider follows the cut list (audit run 16).
gate_navigator_refresh() {
  need "$V264" "$A264"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_navigator_refresh" "$W/p.ttcut"
}
# A held slider shows pictures while it moves, not only after 50 ms of rest.
gate_slider_drag() {
  need "$V264" "$A264"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/p.ttcut" 1 40 gate
}
# The same for a mouse held in the groove (repeated page steps).
gate_slider_hold() {
  need "$V264" "$A264"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/p.ttcut" 1 40 gatehold
}
# Mouse wheel over the current frame: queued notches are not decoded one by
# one; with FastSlider on every notch lands on an I-frame, with it off on the
# exact frame.
gate_slider_wheel() {
  need "$V264" "$A264"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/p.ttcut" 1 40 gatewheel &&
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/p.ttcut" 0 40 gatewheel
}
# FastSlider on: a click or jump shows its I-frame with the fast keyframe
# decode (Tux H.265 4K: the exact path takes ~600-750 ms).
gate_slider_click() {
  need "$H265" "${H265%.265}.ac3"
  ttcut_project_xml "$H265" "${H265%.265}.ac3" deu 100:599 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/p.ttcut" 1 40 gateclick
}
# FastSlider on, behind the last I-frame: the End key on the slider and a
# wheel notch reach the last I-frame (before 2026-10-18 nothing moved).
gate_slider_end() {
  need "$M2V" "$MP2" "$V264" "$A264" "$H265" "${H265%.265}.ac3"
  local rc=0
  ttcut_project_xml "$M2V" "$MP2" deu 100:599 > "$W/m2v.ttcut"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/h264.ttcut"
  ttcut_project_xml "$H265" "${H265%.265}.ac3" deu 100:599 > "$W/hevc.ttcut"
  for p in m2v h264 hevc; do
    echo "== $p"
    LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/$p.ttcut" 1 40 gatesliderend || rc=1
  done
  return $rc
}
# That fast decode shows the same picture as the exact one, for every codec
# shape it serves.
gate_keyframe_preview_identity() {
  need "$V264" "$PAFF" "$MBAFF" "$H265"
  local f rc=0
  for f in "$V264" "$PAFF" "$MBAFF" "$H265"; do
    "$TTCUT_DIAG_BIN/test_keyframe_preview_identity" "$f" 20 || rc=1
  done
  return $rc
}
# The End key shows the last frame on every Tux format (2026-10-18: the
# field-picture MPEG-2 video hung in TTMpeg2Decoder::decodeNextFrame).
gate_mpeg2_end_frame() {
  need "$M2V" "$MP2" "$M2VFP" "${M2VFP%.m2v}.mp2" "$V264" "$A264" "$PAFF" "${PAFF%.264}.ac3" \
       "$MBAFF" "${MBAFF%.264}.ac3" "$H265" "${H265%.265}.ac3"
  local rc=0
  ttcut_project_xml "$M2V" "$MP2" deu 100:599 > "$W/m2v.ttcut"
  ttcut_project_xml "$M2VFP" "${M2VFP%.m2v}.mp2" deu 100:599 > "$W/m2vfp.ttcut"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/h264.ttcut"
  ttcut_project_xml "$PAFF" "${PAFF%.264}.ac3" deu 100:599 > "$W/paff.ttcut"
  ttcut_project_xml "$MBAFF" "${MBAFF%.264}.ac3" deu 100:599 > "$W/mbaff.ttcut"
  ttcut_project_xml "$H265" "${H265%.265}.ac3" deu 100:599 > "$W/hevc.ttcut"
  for p in m2v m2vfp h264 paff mbaff hevc; do
    echo "== $p"
    LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_slider_latency" "$W/$p.ttcut" 0 40 gateend || rc=1
  done
  return $rc
}
# A logo area is reported as a profile only when the detector built one.
gate_logo_roi() {
  need "$PRJ264"
  LC_ALL=C.UTF-8 "$TTCUT_DIAG_BIN/test_logo_roi" "$PRJ264"
}
# Cancelling a video open or a project load leaves the item to its owner.
gate_open_cancel() {
  cases 120 open_cancel_unit open_cancel_fresh_0 open_cancel_fresh_20 open_cancel_fresh_100 \
            open_cancel_project_0 open_cancel_project_20 open_cancel_project_100 \
            open_cancel_pending_fail open_cancel_pending_cancel open_cancel_pending_ok \
            open_cancel_pending_dialog open_cancel_index_264 open_cancel_index_265 \
            open_cancel_index_264_0ms open_cancel_index_264_late open_cancel_index_264_repeat \
            open_cancel_audio_mp2
}
# The item of a failed or cancelled fresh open is freed when the pool run
# ends; a listed item survives, also when the run ends inside the
# extra-frame dialog (.info with an audio gap). The H.26x cancel lands inside
# the frame index build: open_cancel_index_264/_265; at 0 ms it lands before
# the task has a stream: open_cancel_index_264_0ms; after the scan:
# open_cancel_index_264_late. No video stream may outlive a cancel.
case_open_cancel_pending_fail() {
  need "$A264"; head -c 2000000 /dev/zero | tr '\0' 'U' > "$W/fail.264"; cp "$A264" "$W/fail.ac3"
  "$TTCUT_DIAG_BIN/test_open_cancel" pending "$W/fail.264" -1 0; }
case_open_cancel_pending_cancel() {
  need "$M2V" "$MP2"; cp "$M2V" "$W/c.m2v"; cp "$MP2" "$W/c.mp2"
  "$TTCUT_DIAG_BIN/test_open_cancel" pending "$W/c.m2v" 20 0; }
case_open_cancel_index_264() {
  need "$V264"; cp "$V264" "$W/i.264"
  "$TTCUT_DIAG_BIN/test_open_cancel" index "$W/i.264"; }
case_open_cancel_index_264_0ms() {
  need "$V264"; cp "$V264" "$W/i0.264"
  "$TTCUT_DIAG_BIN/test_open_cancel" index "$W/i0.264" 0; }
case_open_cancel_index_264_late() {
  need "$V264"; cp "$V264" "$W/il.264"
  "$TTCUT_DIAG_BIN/test_open_cancel" index "$W/il.264" late; }
# The owner deleting a task raced the pool's own aborted handler: SIGSEGV in
# 5 of 30 runs of the index case (2026-10-17, before startOwned). 20 runs
# catch a rate like that with about 97 %.
case_open_cancel_index_264_repeat() {
  need "$V264"; cp "$V264" "$W/ir.264"
  local i
  for i in $(seq 1 20); do
    "$TTCUT_DIAG_BIN/test_open_cancel" index "$W/ir.264" > "$W/ir.out" 2>&1 || { echo "run $i: rc=$?"; tail -3 "$W/ir.out"; return 1; }
  done
  echo "PASS: 20 of 20 runs"; }
# A long audio track (30 x the Tux MP2, 86 MB), so the cancel lands inside
# its header list; the task must not leave its stream behind.
case_open_cancel_audio_mp2() {
  need "$M2V" "$MP2"; cp "$M2V" "$W/a.m2v"
  local i; for i in $(seq 1 30); do cat "$MP2"; done > "$W/a.mp2"
  "$TTCUT_DIAG_BIN/test_open_cancel" audio "$W/a.m2v"; }
case_open_cancel_index_265() {
  need "$H265"; cp "$H265" "$W/i.265"
  "$TTCUT_DIAG_BIN/test_open_cancel" index "$W/i.265"; }
case_open_cancel_pending_ok() {
  need "$M2V" "$MP2"; cp "$M2V" "$W/ok.m2v"; cp "$MP2" "$W/ok.mp2"
  "$TTCUT_DIAG_BIN/test_open_cancel" pending "$W/ok.m2v" -1 1; }
case_open_cancel_pending_dialog() {
  need "$V264"; cp "$V264" "$W/gap.264"
  printf '[video]\nfile=gap.264\ncodec=h264\nframe_rate=50/1\n\n[warnings]\naudio_gap_frames=1000\n' > "$W/gap.info"
  "$TTCUT_DIAG_BIN/test_open_cancel" pending "$W/gap.264" -1 1; }
# 0 ms: the cancel lands while the tasks wait in or enter QThreadPool
# (TTThreadTask::abort, see test_task_cleanup_order).
case_open_cancel_fresh_0()     { need "$V264";   "$TTCUT_DIAG_BIN/test_open_cancel" cancel "$V264" 0; }
case_open_cancel_project_0()   { need "$PRJ264"; "$TTCUT_DIAG_BIN/test_open_cancel" cancel "$PRJ264" 0; }
case_open_cancel_unit()        { "$TTCUT_DIAG_BIN/test_open_cancel" unit; }
case_open_cancel_fresh_20()    { need "$V264";   "$TTCUT_DIAG_BIN/test_open_cancel" cancel "$V264" 20; }
case_open_cancel_fresh_100()   { need "$V264";   "$TTCUT_DIAG_BIN/test_open_cancel" cancel "$V264" 100; }
case_open_cancel_project_20()  { need "$PRJ264"; "$TTCUT_DIAG_BIN/test_open_cancel" cancel "$PRJ264" 20; }
case_open_cancel_project_100() { need "$PRJ264"; "$TTCUT_DIAG_BIN/test_open_cancel" cancel "$PRJ264" 100; }
# acm-cut.sh must not rotate the caller's log (XDG_CACHE_HOME stands for ~/.cache).
gate_acm_cut_isolated() {
  need "$V264" "$A264"; mkdir -p "$W/out" "$XDG_CACHE_HOME/ttcut-ng"
  echo "MARK-OLD-SESSION" > "$XDG_CACHE_HOME/ttcut-ng/logfile.log"
  ttcut_project_xml "$V264" "$A264" deu 100:599 > "$W/p.ttcut"
  "$D/acm-cut.sh" "$W/p.ttcut" "$W/out/p.mkv" >"$W/acm.out" 2>&1
  [ -s "$W/out/p.mkv" ] || { echo "FAIL: acm-cut produced no output"; cat "$W/acm.out"; exit 1; }
  log_left_alone "$XDG_CACHE_HOME/ttcut-ng/logfile.log" "acm-cut.sh"
}
gate_framerate_hint()    { need "$TD/novui.264" "$TD/cqm.264"
                           "$TTCUT_DIAG_BIN/test_framerate_hint" "$TD/novui.264" "$TD/cqm.264" "$W"; }
# Frame rate without .info = SPS timing (raw H.264 r_frame_rate is 2x for
# progressive and MBAFF); .info wins and a disagreement is logged.
gate_h26x_framerate()    { need "$V264" "$MBAFF" "$PAFF" "$H265"
                           ffmpeg -y -v error -i "$V264"  -c copy -frames:v 600 -f h264 "$W/prog.264"  || exit 1
                           ffmpeg -y -v error -i "$MBAFF" -c copy -frames:v 600 -f h264 "$W/mbaff.264" || exit 1
                           ffmpeg -y -v error -i "$PAFF"  -c copy -frames:v 600 -f h264 "$W/paff.264"  || exit 1
                           ffmpeg -y -v error -i "$H265"  -c copy -frames:v 600 -f hevc "$W/hevc.265"  || exit 1
                           cp "$W/prog.264" "$W/withinfo.264"; cp "$W/prog.264" "$W/mismatch.264"
                           printf '[video]\nfile=withinfo.264\ncodec=h264\nframe_rate=50/1\n' > "$W/withinfo.info"
                           printf '[video]\nfile=mismatch.264\ncodec=h264\nframe_rate=30/1\n' > "$W/mismatch.info"
                           cp "$W/prog.264" "$W/norate.264"
                           printf '[video]\nfile=norate.264\ncodec=h264\n' > "$W/norate.info"
                           "$TTCUT_DIAG_BIN/test_h26x_framerate" "$W/prog.264=50:StreamTiming" "$W/mbaff.264=25:StreamTiming" \
                               "$W/paff.264=25:StreamTiming" "$W/hevc.265=50:StreamTiming" \
                               "$W/withinfo.264=50:Info" "$W/mismatch.264=30:Info:warn" \
                               "$W/norate.264=50:StreamTiming:log=.info without frame_rate, frame rate from the SPS timing"; }
# Second case = bound B of the 2026-08-28 frame-index-bundle spec: with wrong
# metadata the decode must fail fast, with one neighbour attempt and one error.
gate_index_bundle_adopt() { cases 120 index_bundle_delivery index_bundle_wrong_metadata; }
case_index_bundle_delivery()       { need "$PAFF"; "$TTCUT_DIAG_BIN/test_index_bundle_adopt" "$PAFF" 200; }
case_index_bundle_wrong_metadata() { need "$PAFF"; BREAK_METADATA=1 "$TTCUT_DIAG_BIN/test_index_bundle_adopt" "$PAFF" 200; }
# The Tux timeline has no aspect switch: the gate is "exactly 0 transitions".
gate_aspectscan_mpeg2()  { need "$M2V"; "$TTCUT_DIAG_BIN/test_aspectscan_mpeg2" "$M2V" 2 0; }
gate_aspect_window() { make_aspect_m2v "$W/aspect.m2v" "$W/aspect.expect" || exit 1
  read -r A B < "$W/aspect.expect"
  "$TTCUT_DIAG_BIN/test_aspect_window" "$W/aspect.m2v" "$A" "$B"; }
# The harness needs a header list WITHOUT a sequence header (what a run reads
# back after another instance overwrote its encode.m2v): the first GOP of the
# fixture, from its group_start_code up to the next sequence_header_code.
gate_seqheader_missing() { need "$M2V"
  python3 - "$M2V" "$W/noseq.m2v" <<'PY' || exit 1
import sys
d = open(sys.argv[1], 'rb').read(4_000_000)
gop = d.find(b'\x00\x00\x01\xb8'); seq = d.find(b'\x00\x00\x01\xb3', gop)
assert gop > 0 and seq > gop, (gop, seq)
open(sys.argv[2], 'wb').write(d[gop:seq])
PY
  "$TTCUT_DIAG_BIN/test_seqheader_missing" "$W/noseq.m2v"; }
gate_headerlist_eof()    { need "$M2V"; "$D/gate_headerlist_eof.sh" "$TTCUT_DIAG_BIN/test_headerlist_eof" "$M2V"; }
# TTMpeg2Decoder contracts (audit run 13): own TFrameInfo per decoder, the
# right picture in a GOP without its own sequence header (the fixture with
# the 50th sequence header removed), quick-jump thumbnail = picture at its
# index, a null list refused.
gate_mpeg2_decoder_contract() { need "$M2V"
  python3 - "$M2V" "$W/strip50.m2v" <<'PY' || exit 1
import sys
d = open(sys.argv[1], 'rb').read()
i = -1
for _ in range(50):
    i = d.find(b'\x00\x00\x01\xb3', i + 1)
    assert i >= 0
gop = d.find(b'\x00\x00\x01\xb8', i)
assert gop > i
open(sys.argv[2], 'wb').write(d[:i] + d[gop:])
PY
  "$TTCUT_DIAG_BIN/test_mpeg2_decoder_contract" "$M2V" "$W/strip50.m2v"; }
# Two segments across the BLUE/BLACK/RED boundaries at 30 s and 31 s (50 fps).
gate_segshape()  { need "$V264"; "$TTCUT_DIAG_BIN/test_segshape" "$V264" 50 300 700 1450 1600; }
gate_h264_seam() { need "$V264"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$V264" 300 700 50; }
# PAFF seam (copy from IDR 325): the copied frames must match the source. A
# fixed 32-AU MMCO neutralization stripped the source's load-bearing MMCOs and
# left 42 copied positions deviating (spec 2026-12-24).
gate_h264_seam_paff() { need "$PAFF"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$PAFF" 310 690 25 injectmap; }
# PAFF seam, copy from a non-IDR I (AU 100), source marking by MMCO only: the
# decoder keeps the re-encode standins after the seam (ffmpeg ignores the EOS
# NAL), so they must be released explicitly. Before that 2 frames were missing
# and "illegal short term buffer state" came at every frame_num wrap
# (spec 2026-12-24-paff-poc-anchor).
gate_h264_seam_paff_nonidr() { need "$PAFFNI"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$PAFFNI" 92 240 25 injectmap; }
# PAFF seam with real leading pictures (copy from I 48, B 46/47 behind it in
# decode order): MMCO neutralization span plus the standin release behind it.
# The two leading pictures predict from standins and may deviate.
gate_h264_seam_paff_leading() { need "$PAFFLEAD"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$PAFFLEAD" 44 130 25 injectmap; }
# The same with the poc_lsb wrap between the last re-encoded frame (58) and the
# copy keyframe (0): applyPocDomainFix took the wrap for a jump, moved that
# frame below its predecessors and the decoder dropped a picture (160 of 161).
gate_h264_seam_paff_wrap() { need "$PAFFLEAD"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$PAFFLEAD" 80 240 25 injectmap; }
# One reference frame: the I picture's first field releases the frame before
# it, so no leading picture can need a standin. Neutralizing that command left
# a standin at reference index 0 of the second field: 24 copied frames wrong.
gate_h264_seam_paff_leading_1ref() { need "$PAFFLEAD1"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$PAFFLEAD1" 20 110 25 injectmap; }
# Tail re-encode behind a head re-encode: the decoder reused after a flush
# returned no frame for the tail (0 of 69 AUs), and the encoder flush then
# went through a null encoder (SIGSEGV).
gate_h264_seam_paff_tail() { need "$PAFFLEAD"; "$D/gate_h264_seam.sh" "$TTCUT_DIAG_BIN/test_smartcut_seam" "$PAFFLEAD" 20 110 25 injectmap; }
# Golden output of the H.264/H.265 bit-stream helpers, recorded with the
# pre-unification bit layer (docs/superpowers/specs/2026-09-23-bitstream-unification-design.md).
gate_h264_syntax_golden() {
  need "$V264" "$MBAFF" "$PAFF" "$H265"
  "$TTCUT_DIAG_BIN/test_h264_syntax_golden" "$CACHE" "$D/testdata/h264-syntax" "$W/es" > golden.out 2> golden.err
  diff -u "$D/testdata/h264-syntax/golden.txt" golden.out
}
gate_acmod_majority()    { make_mixed_ac3 "$W/mixed.ac3" || exit 1; "$TTCUT_DIAG_BIN/test_acmod_majority" "$W/mixed.ac3"; }
# Playback channel layout: the mapping, plus a live libmpv run on the same
# mixed-acmod fixture that counts audio-output initialisations.
gate_mpv_channels()      { make_mixed_ac3 "$W/mixed.ac3" || exit 1
  ffmpeg -y -v error -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=10" -ac 2 \
      -c:a mp2 -b:a 192k "$W/stereo.mp2" || exit 1
  "$TTCUT_DIAG_BIN/test_mpv_channels" "$W/mixed.ac3" "$W/stereo.mp2"; }
gate_hint_column()       { need "$V264"; make_mixed_ac3 "$W/mixed.ac3" || exit 1; "$TTCUT_DIAG_BIN/test_hint_column" "$V264" "$W/mixed.ac3" "$W/hint"; }
gate_aspect_hint() { make_aspect_m2v "$W/aspect.m2v" "$W/aspect.expect" || exit 1
  read -r A B < "$W/aspect.expect"
  "$TTCUT_DIAG_BIN/test_aspect_hint" "$W/aspect.m2v" "$A" "$B" "$W/hint"; }
gate_preview_clip_index() { make_aspect_m2v "$W/aspect.m2v" "$W/aspect.expect" || exit 1
  read -r A B < "$W/aspect.expect"
  "$TTCUT_DIAG_BIN/test_preview_clip_index" "$W/aspect.m2v" "$A" "$B" "$W/run"; }
gate_preview_window_in_cut() { make_aspect_m2v "$W/aspect.m2v" "$W/aspect.expect" || exit 1
  read -r A B < "$W/aspect.expect"
  "$TTCUT_DIAG_BIN/test_preview_window_in_cut" "$W/aspect.m2v" "$A" "$B" "$W/run"; }
# --auto-cut on a 4:3-start cut: the aspect warning must reach the log and the
# run must end (a modal dialog would hang it until the timeout). LC_ALL=C.UTF-8
# because the translator follows the system locale; the log file is on by
# default and lives below XDG_CACHE_HOME, which the runner points into $W.
# A project naming two videos that cannot be cut into one output must not
# load: the loader appends its cuts without TTAVData::appendCutEntry, so the
# check the GUI runs (canCutWith) happens once all streams are in. The mixed
# MPEG-2 + H.264 project used to load and cut entry 1 through the MPEG-2 path
# (measured 2026-09-23: "H.264 stream cut() is a deprecated stub", no MKV).
# The control, two compatible MPEG-2 videos, must still load and cut. Verdict
# from the log, the files and the exit code. LC_ALL as in aspect_autocut: the
# reason is canCutWith's translated text.
write_two_video_project() { # out.ttcut video1 audio1 video2 audio2
  cat > "$1" <<PRJ
<!DOCTYPE TTCut-Projectfile>
<TTCut-Projectfile>
 <Version>1.0</Version>
 <Video>
  <Order>0</Order>
  <Name>$2</Name>
  <Audio><Order>0</Order><Name>$3</Name></Audio>
  <Cut><Order>0</Order><CutIn>100</CutIn><CutOut>300</CutOut></Cut>
 </Video>
 <Video>
  <Order>1</Order>
  <Name>$4</Name>
  <Audio><Order>0</Order><Name>$5</Name></Audio>
  <Cut><Order>1</Order><CutIn>100</CutIn><CutOut>300</CutOut></Cut>
 </Video>
</TTCut-Projectfile>
PRJ
}
# --auto-cut must tell a caller whether it produced its output: exit 0 only
# for a completed cut, 1 for every run that ended without one. Measured
# before the fix: all four cases below exited 0.
gate_autocut_exit() {
  need "$M2V" "$MP2"
  local rc
  mkdir -p "$W/ok" "$W/ro" && chmod 555 "$W/ro"
  ttcut_project_xml "$M2V" "$MP2" - 100:300 > "$W/one.ttcut"
  ttcut_project_xml "$M2V" "$MP2" - > "$W/nocut.ttcut"
  ttcut_project_xml "$W/missing.m2v" "$MP2" - 100:300 > "$W/missing.ttcut"
  expect_rc() { # want project output label
    LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$2" --auto-cut "$3"; rc=$?
    echo "$4: exit code $rc (want $1)"
    [ "$rc" -eq "$1" ] || { echo "FAIL: $4 exited $rc, want $1"; exit 1; }
  }
  expect_rc 0 "$W/one.ttcut"     "$W/ok/out.mkv" "completed cut"
  expect_rc 1 "$W/nocut.ttcut"   "$W/ok/nocut.mkv" "project without cuts"
  expect_rc 1 "$W/one.ttcut"     "$W/ro/out.mkv" "cut into a read-only directory"
  expect_rc 1 "$W/missing.ttcut" "$W/ok/missing.mkv" "project whose video is missing"
  # A failure inside the pool's video task (audio written, the video ES path
  # is a directory) reaches TTAVData::onCutAborted and must count as a failed
  # cut, not as a cancel - a cancel sends no cutFinished() and would leave
  # --auto-cut waiting. Measured 2026-09-24: "Failed", exit 1.
  mkdir -p "$W/vt/out.m2v"
  expect_rc 1 "$W/one.ttcut"     "$W/vt/out.mkv" "failure inside the video task"
  grep -F "Auto-cut: cut failed" "$XDG_CACHE_HOME/ttcut-ng/logfile.log" | tail -1 \
    | grep -F "could not be completed" \
    || { echo "FAIL: the video-task failure was not reported as a failed cut"; exit 1; }
  echo "PASS: exit 0 for the completed cut, 1 for the four runs without output"; }
# A run without a window works on a throwaway copy of the settings: it reads
# them (the log goes to the stored LogFilePath) and leaves the file byte for
# byte unchanged. Before 2026-10-14 one --auto-cut rewrote 16 lines of the
# user's file - main window no longer maximized, EncoderCodec, the cut and
# mux directories, RecentFiles, the H.264 progress calibration (21.7 -> 3015).
gate_headless_settings() {
  need "$V264" "$A264"
  local conf="$XDG_CONFIG_HOME/TTCut-ng/TTCut-ng.conf" rc
  mkdir -p "$(dirname "$conf")" "$W/out"
  printf '%s\n' '[MainWindow]' 'height=1412' 'maximized=true' 'width=2400' 'x=0' 'y=0' '' \
    '[Settings]' 'Encoder\EncoderCodec=0' 'LogFile\CreateLogFile=true' \
    "LogFile\\LogFilePath=$W/marker.log" '' \
    '[progressCalibration]' 'videok\h264=21.731677912063464' > "$conf"
  cp "$conf" "$W/before.conf"
  ttcut_project_xml "$V264" "$A264" - 100:399 > "$W/p.ttcut"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/p.ttcut" --auto-cut "$W/out/cut.mkv"; rc=$?
  [ "$rc" -eq 0 ] || { echo "FAIL: --auto-cut exited $rc"; exit 1; }
  echo "PASS: --auto-cut exited 0"
  if cmp -s "$W/before.conf" "$conf"; then echo "PASS: the settings file is unchanged"
  else echo "FAIL: the run changed the settings file:"; diff "$W/before.conf" "$conf"; exit 1; fi
  grep -qF "Auto-cut: cut complete" "$W/marker.log" 2>/dev/null \
    || { echo "FAIL: no log at the stored LogFilePath $W/marker.log - the settings were not read"; exit 1; }
  echo "PASS: the log went to the stored LogFilePath (settings were read)"; }
# The MPG target chosen in the cut dialog (stored as Mpeg2Target) must reach
# mplex. Before code-audit run 7 every run got -f8: target 3 (Generic MPEG2)
# produced the DVD file byte for byte, NAV packets included.
gate_mplex_target() {
  need "$M2V" "$MP2"
  command -v mplex >/dev/null || { echo "SKIP: mplex not installed"; exit 77; }
  local tgt nav
  for tgt in 3 7; do
    mkdir -p "$W/t$tgt"
    ttcut_project_xml "$M2V" "$MP2" - 0:300 -- " <Settings><Mpeg2Target>$tgt</Mpeg2Target></Settings>" \
      > "$W/t$tgt.ttcut"
    LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/t$tgt.ttcut" --auto-cut "$W/t$tgt/out.mpg" \
      || { echo "FAIL: target $tgt: auto-cut failed"; exit 1; }
    [ -s "$W/t$tgt/out.mpg" ] || { echo "FAIL: target $tgt: no .mpg"; ls -la "$W/t$tgt"; exit 1; }
    # DVD NAV packs are private stream 2 (00 00 01 BF); only -f8 writes them.
    nav=$(python3 -c "import sys; print(open(sys.argv[1],'rb').read().count(b'\x00\x00\x01\xbf'))" "$W/t$tgt/out.mpg")
    echo "target $tgt: $nav NAV packets"
    eval "nav$tgt=$nav"
  done
  [ "$nav3" -eq 0 ] || { echo "FAIL: Generic MPEG2 (f3) output carries DVD NAV packets - target not passed to mplex"; exit 1; }
  [ "$nav7" -gt 0 ] || { echo "FAIL: DVD (f8) output has no NAV packets - control broken"; exit 1; }
  echo "PASS: mplex gets the chosen target (f3 without, f8 with NAV packets)"; }
# The chapter file is a temporary of the cut. It used to be
# <cut dir>/chapters.txt, written and deleted there: a user file of that name
# in the output directory was gone after the cut (code-audit run 7, H4).
gate_chapter_file() {
  need "$V264" "$A264"
  mkdir -p "$W/out"
  echo "user file - must survive" > "$W/out/chapters.txt"
  ttcut_project_xml "$V264" "$A264" - 0:1480 -- \
    " <Settings>" "  <MkvCreateChapters>true</MkvCreateChapters>" \
    "  <MkvChapterInterval>1</MkvChapterInterval>" " </Settings>" > "$W/ch.ttcut"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/ch.ttcut" --auto-cut "$W/out/ch.mkv" \
    || { echo "FAIL: auto-cut failed"; exit 1; }
  local chapters; chapters=$(ffprobe -v error -show_chapters -of csv=p=0 "$W/out/ch.mkv" | wc -l)
  echo "output: $chapters chapter(s); directory: $(ls "$W/out" | tr '\n' ' ')"
  [ "$chapters" -ge 1 ] || { echo "FAIL: MKV has no chapters"; exit 1; }
  [ "$(cat "$W/out/chapters.txt" 2>/dev/null)" = "user file - must survive" ] \
    || { echo "FAIL: the user's chapters.txt was overwritten or deleted"; exit 1; }
  [ "$(ls "$W/out" | grep -c -i chapter)" -eq 1 ] \
    || { echo "FAIL: a temporary chapter file was left behind"; exit 1; }
  echo "PASS: chapters written, the user's chapters.txt untouched, no temporary left"; }
gate_project_incompatible() {
  local dup="$CACHE/tux_mpeg2_576i_pal_duplicate" mbaff="${MBAFF%.264}"
  need "$M2V" "$MP2" "$MBAFF" "$mbaff.ac3" "$dup.m2v" "$dup.mp2"
  local log="$XDG_CACHE_HOME/ttcut-ng/logfile.log"
  mkdir -p "$W/mixed" "$W/same"
  # The MPEG-2 video against an H.264 one with the same frame rate and track
  # count, so the codec is what canCutWith refuses. The H.264 frame rate comes
  # from a .info next to a link to the MBAFF ES (TTCut reads it there).
  ln -s "$MBAFF" "$W/h264_25.264"
  printf '[video]\nfile=h264_25.264\ncodec=h264\nframe_rate=25/1\n' > "$W/h264_25.info"
  write_two_video_project "$W/mixed.ttcut" "$M2V" "$MP2" "$W/h264_25.264" "$mbaff.ac3"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/mixed.ttcut" --auto-cut "$W/mixed/out.mkv"
  local rc=$?; echo "mixed: auto-cut exit code $rc"
  [ "$rc" -eq 1 ] || { echo "FAIL: rejected project exited $rc, want 1"; exit 1; }
  grep -F "cannot be cut together" "$log" | grep -F "Video files to cut must have the same codec type" \
    || { echo "FAIL: mixed project not rejected (no reason in $log)"; exit 1; }
  grep -F "Auto-cut: project failed to load" "$log" \
    || { echo "FAIL: mixed project still loaded after the rejection"; exit 1; }
  [ -z "$(ls -A "$W/mixed")" ] || { echo "FAIL: mixed project was cut:"; ls -la "$W/mixed"; exit 1; }
  mv "$log" "$W/mixed.log"
  write_two_video_project "$W/same.ttcut" "$M2V" "$MP2" "$dup.m2v" "$dup.mp2"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/same.ttcut" --auto-cut "$W/same/out.mkv"
  rc=$?; echo "same: auto-cut exit code $rc"
  [ "$rc" -eq 0 ] || { echo "FAIL: compatible project exited $rc, want 0"; exit 1; }
  ! grep -F "cannot be cut together" "$log" || { echo "FAIL: compatible project rejected"; exit 1; }
  local fmt; fmt=$(ffprobe -v error -show_entries format=format_name -of default=nw=1:nk=1 "$W/same/out.mkv" 2>/dev/null)
  [ "${fmt%%,*}" = matroska ] || { echo "FAIL: compatible project gave no MKV (format '$fmt')"; ls -la "$W/same"; exit 1; }
  echo "PASS: mixed codecs rejected with reason, compatible pair cut"; }
gate_aspect_autocut() { make_aspect_m2v "$W/aspect.m2v" "$W/aspect.expect" || exit 1
  read -r A B < "$W/aspect.expect"
  ffmpeg -y -v error -f lavfi -i "sine=frequency=440:sample_rate=48000:duration=12" \
      -c:a mp2 -b:a 192k "$W/aspect.mp2" || exit 1
  mkdir -p "$W/out"
  ttcut_project_xml "$W/aspect.m2v" "$W/aspect.mp2" deu "$((A - 1)):$((B - 5))" > "$W/aspect.ttcut"
  LC_ALL=C.UTF-8 "$ROOT/build/ttcut-ng" --project "$W/aspect.ttcut" --auto-cut "$W/out/aspect.mkv"
  local rc=$?; echo "auto-cut exit code $rc"
  [ "$rc" -eq 0 ] || { echo "FAIL: auto-cut exited $rc, want 0"; exit 1; }
  local log="$XDG_CACHE_HOME/ttcut-ng/logfile.log"
  grep -F "Cut 1: starts in 4:3, the cut is 16:9 from frame $A" "$log" \
    || { echo "FAIL: no aspect warning in $log"; exit 1; }
  grep -F "cut warning(s) - proceeding (auto-cut)" "$log" \
    || { echo "FAIL: no auto-cut summary line in $log"; exit 1; }
  # The requested output decides container and place: aspect.mkv must be an
  # MKV right there, the intermediate ES must carry its extension, and
  # nothing may land in HOME (the mplex default directory).
  local fmt; fmt=$(ffprobe -v error -show_entries format=format_name -of default=nw=1:nk=1 "$W/out/aspect.mkv" 2>/dev/null)
  [ "${fmt%%,*}" = matroska ] || { echo "FAIL: out/aspect.mkv is not an MKV (format '$fmt')"; ls -la "$W/out"; exit 1; }
  [ ! -e "$W/out/aspect" ] || { echo "FAIL: intermediate ES written without extension"; exit 1; }
  [ -z "$(ls -A "$HOME")" ] || { echo "FAIL: files written to HOME:"; ls -la "$HOME"; exit 1; }
  echo "PASS: aspect warning logged, aspect.mkv written, HOME untouched"; }
gate_audiocutter_paths() { make_mixed_ac3 "$W/mixed.ac3" || exit 1; "$TTCUT_DIAG_BIN/test_audiocutter_paths" "$W/mixed.ac3" "$W/out"; }
# A subtitle path with a comma, a space and an umlaut (reference_mpv_loadfile_comma).
gate_mpv_loadfile_args() { need "$V264" "$SRT"; mkdir -p "$W/kömma, tést"; cp "$SRT" "$W/kömma, tést/a,b_deu.srt"
                           ffmpeg -y -v error -f lavfi -i "testsrc=d=4:s=320x240:r=25" \
                               -f lavfi -i "sine=f=440:d=4" -f lavfi -i "sine=f=880:d=4" \
                               -map 0 -map 1 -map 2 -c:v mpeg2video -c:a mp2 "$W/two-audio.mkv" || exit 1
                           "$TTCUT_DIAG_BIN/test_mpv_loadfile_args" "$V264" "$W/kömma, tést/a,b_deu.srt" "$W/two-audio.mkv"; }
gate_mpv_speed()           { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_mpv_speed" "$M2V" "$MP2"; }
gate_subtitle_delay()      { need "$A264"; "$TTCUT_DIAG_BIN/test_subtitle_delay" "$A264" "$W"; }
gate_audiorepair_persist() { need "$TESTDATA/tux_test.ttcut"; "$TTCUT_DIAG_BIN/test_audiorepair_persist" "$W"; }
gate_donorfill_app() { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_donorfill_app" "$W"; }
gate_screenshots_repair() { need "$TESTDATA/tux_test.264"; "$D/gate_screenshots_repair.sh" "$W"; }
gate_track_persist()       { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_track_persist" "$W"; }
gate_track_props()         { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_track_props" "$W"; }
gate_track_gui()           { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_track_gui" "$W"; }
gate_preview_drift_rows() { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_preview_drift_rows" "$W"; }
gate_repair_window_edge() { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_repair_window_edge" "$W"; }
gate_marker_delete_repair() { need "$TESTDATA/tux_test.264"; "$TTCUT_DIAG_BIN/test_marker_delete_repair" "$W"; }
gate_audio_order_reset()   { need "$M2V" "$MP2" "$SRT"; make_two_track_project "$W/roundtrip.ttcut"
                             "$TTCUT_DIAG_BIN/test_audio_order_reset" "$W/roundtrip.ttcut" "$SRT" "$W"; }
gate_anomaly_trigger() { cases 600 anomaly_trigger_video anomaly_trigger_project anomaly_trigger_abort; }
case_anomaly_trigger_video()   { need "$V264"; "$TTCUT_DIAG_BIN/test_auto_anomaly_scan_trigger" video "$V264" "$W"; }
case_anomaly_trigger_project() { need "$PRJ264"; cp "$PRJ264" "$W/p.ttcut"; "$TTCUT_DIAG_BIN/test_auto_anomaly_scan_trigger" project-clean "$W/p.ttcut" "$W"; }
case_anomaly_trigger_abort()   { need "$V264"; "$TTCUT_DIAG_BIN/test_auto_anomaly_scan_trigger" project-abort-then-video "$V264" "$W"; }
gate_cut_outcome()   { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_cut_outcome" "$V264" "$A264" "$W"; }
gate_partial_track() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_partial_track" "$V264" "$A264" "$W"; }
gate_project_roundtrip() { cases 600 project_roundtrip_264 project_roundtrip_m2v project_marker_dropped; }
case_project_roundtrip_264() { need "$PRJ264"; "$TTCUT_DIAG_BIN/test_project_roundtrip" "$PRJ264" "$W" rt264; }
# A project written while TTCut-ng still kept the old marker list: it loads
# without a word about the <Marker> element, and the saved project has none.
case_project_marker_dropped() {
  need "$V264" "$A264"
  ttcut_project_xml "$V264" "$A264" deu 100:599 \
    | sed 's#</Cut>#</Cut><Marker><Order>0</Order><MarkerPos>150</MarkerPos><MarkerType>1</MarkerType></Marker>#' \
    > "$W/p.ttcut"
  grep -q "<Marker>" "$W/p.ttcut" || { echo "FAIL: test project has no <Marker>"; exit 1; }
  "$TTCUT_DIAG_BIN/test_project_roundtrip" "$W/p.ttcut" "$W" mk > "$W/rt.out" 2>&1 \
    || { cat "$W/rt.out"; exit 1; }
  if grep -q "<Marker>" "$W/mk-a.ttcut"; then echo "FAIL: the saved project still carries <Marker>"; exit 1; fi
  # What the parser says about an element it does not handle, or a broken one.
  if grep -qiE "unkown node|parseMarkerSection" "$W/rt.out"; then
    echo "FAIL: loading complained about the <Marker> element:"; grep -iE "unkown node|parseMarkerSection" "$W/rt.out"; exit 1
  fi
  echo "PASS: a <Marker> project loads silently and is saved without it"
}
gate_quality_check()      { need "$V264" "$A264"; "$D/gate_quality_check.sh" "$V264" "$A264" "$W"; }
case_project_roundtrip_m2v() { need "$M2V" "$MP2"; make_two_track_project "$W/rt-two-track.ttcut"
                               "$TTCUT_DIAG_BIN/test_project_roundtrip" "$W/rt-two-track.ttcut" "$W" rtm2v; }
gate_open_track_failure()  { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_open_track_failure" "$M2V" "$MP2" "$W"; }
gate_extra_index_rank()    { need "$M2VFP"; "$TTCUT_DIAG_BIN/test_extra_index_rank" "$M2VFP" 4; }
gate_stale_abort()   { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_stale_abort" "$M2V" "$MP2" "$W"; }
# The abort matrix, phase by phase (same invocations as gate_refactor_identity.sh's
# harness suite). Several of these write into a fixed CLAUDE_TMP/cut-abort path.
gate_audiocut_abort()    { need "$A264"; mkdir -p "$GATES_ROOT/../cut-abort"; "$TTCUT_DIAG_BIN/test_audiocut_abort" "$A264"; }
gate_audioonlycut_abort() { cases 600 audioonlycut_none audioonlycut_audio audioonlycut_mux; }
case_audioonlycut_none()  { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_audioonlycut_abort" "$V264" "$A264" "$W" none; }
case_audioonlycut_audio() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_audioonlycut_abort" "$V264" "$A264" "$W" audio; }
case_audioonlycut_mux()   { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_audioonlycut_abort" "$V264" "$A264" "$W" mux; }
gate_h26xcut_abort() { cases 900 h26xcut_none h26xcut_video h26xcut_audio h26xcut_mux; }
case_h26xcut_none()  { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_h26xcut_abort" "$V264" "$A264" "$W" none; }
case_h26xcut_video() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_h26xcut_abort" "$V264" "$A264" "$W" video; }
case_h26xcut_audio() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_h26xcut_abort" "$V264" "$A264" "$W" audio; }
case_h26xcut_mux()   { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_h26xcut_abort" "$V264" "$A264" "$W" mux; }
gate_mkvmux_abort()  { need "$V264" "$A264"; mkdir -p "$GATES_ROOT/../cut-abort"; "$TTCUT_DIAG_BIN/test_mkvmux_abort" "$V264" "$A264" 50; }
gate_mkvmux_inputs() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_mkvmux_inputs" "$V264" "$A264" 50 "$W"; }
gate_mkvmux_trackprops() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_mkvmux_trackprops" "$V264" "$A264" "$W/s.srt" 50 "$W"; }
gate_mka_interleave() { need "$A264"; "$TTCUT_DIAG_BIN/test_mka_interleave" "$A264" "$W"; }
gate_mpeg2cut_abort() { cases 900 mpeg2cut_none mpeg2cut_audio mpeg2cut_video mpeg2cut_mux; }
case_mpeg2cut_none()  { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_mpeg2cut_abort" "$M2V" "$MP2" "$W" none; }
case_mpeg2cut_audio() { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_mpeg2cut_abort" "$M2V" "$MP2" "$W" audio; }
case_mpeg2cut_video() { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_mpeg2cut_abort" "$M2V" "$MP2" "$W" video; }
case_mpeg2cut_mux()   { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_mpeg2cut_abort" "$M2V" "$MP2" "$W" mux; }
gate_cutsequence_abort() { need "$V264" "$A264" "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_cutsequence_abort" "$V264" "$A264" "$M2V" "$MP2" "$W"; }
gate_previewcut_abort() { cases 600 previewcut_none previewcut_video previewcut_audio previewcut_fail previewcut_muxfail previewcut_muxfail_mpeg2 previewcut_noread previewcut_initcancel previewcut_audionoread previewcut_audionoread_mpeg2; }
case_previewcut_none()  { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" none; }
case_previewcut_video() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" video; }
# Holds the preview dialog's single-clip rebuild against the clip the preview
# TASK produced for the same cut - the two must not drift apart. Both codec
# branches, because they share the fragments but not the audio cut.
# Several audio tracks in the cut preview: the burst helpers check the track
# they are given.
gate_preview_audio_tracks() { cases 300 preview_audio_tracks_reconcile preview_audio_tracks_burst preview_audio_tracks_dialog preview_audio_tracks_dialogburst; }
case_preview_audio_tracks_reconcile() { "$TTCUT_DIAG_BIN/test_preview_audio_tracks" reconcile; }
case_preview_audio_tracks_burst() { need "$V264"; make_burst_pair "$W/quiet.ac3" "$W/burst.ac3" || exit 1
  "$TTCUT_DIAG_BIN/test_preview_audio_tracks" burst "$V264" "$W/quiet.ac3" "$W/burst.ac3" "$W"; }
case_preview_audio_tracks_dialog() { need "$M2V" "$MP2"
  "$TTCUT_DIAG_BIN/test_preview_audio_tracks" dialog "$M2V" "$MP2" "$W"; }
case_preview_audio_tracks_dialogburst() { need "$V264"; make_burst_pair "$W/quiet.ac3" "$W/burst.ac3" || exit 1
  "$TTCUT_DIAG_BIN/test_preview_audio_tracks" dialogburst "$V264" "$W/quiet.ac3" "$W/burst.ac3" "$W"; }
gate_preview_clip() { cases 600 preview_clip_h264 preview_clip_mpeg2 \
  preview_clip_twotrack_h264 preview_clip_twotrack_mpeg2 \
  preview_clip_noaudio_h264 preview_clip_noaudio_mpeg2; }
case_preview_clip_h264()  { need "$V264"; make_noise_ac3 "$W/noise.ac3" || exit 1
  "$TTCUT_DIAG_BIN/test_preview_clip" "$V264" "$W/noise.ac3" "$W"; }
case_preview_clip_mpeg2() { need "$M2V" "$MP2";   "$TTCUT_DIAG_BIN/test_preview_clip" "$M2V" "$MP2" "$W"; }
# Two audio tracks from one file: for MPEG-2 the case where the two tracks'
# intermediate files share a suffix and must not collide.
case_preview_clip_twotrack_h264()  { need "$V264"; make_noise_ac3 "$W/noise.ac3" || exit 1
  PREVIEW_CLIP_SECOND_AUDIO="$W/noise.ac3" "$TTCUT_DIAG_BIN/test_preview_clip" "$V264" "$W/noise.ac3" "$W"; }
case_preview_clip_twotrack_mpeg2() { need "$M2V" "$MP2"
  PREVIEW_CLIP_SECOND_AUDIO="$MP2" "$TTCUT_DIAG_BIN/test_preview_clip" "$M2V" "$MP2" "$W"; }
# The rebuild meets an unreadable audio track: reported, clip still made. The
# harness takes the read permission off its audio argument, so it gets a copy.
case_preview_clip_noaudio_h264()  { need "$V264"; make_noise_ac3 "$W/noise.ac3" || exit 1
  PREVIEW_CLIP_AUDIO_NOREAD=1 "$TTCUT_DIAG_BIN/test_preview_clip" "$V264" "$W/noise.ac3" "$W"; }
case_preview_clip_noaudio_mpeg2() { need "$M2V" "$MP2"; cp "$MP2" "$W/audio.mp2" || exit 1
  PREVIEW_CLIP_AUDIO_NOREAD=1 "$TTCUT_DIAG_BIN/test_preview_clip" "$M2V" "$W/audio.mp2" "$W"; }
case_previewcut_audio() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" audio; }
case_previewcut_fail()  { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" fail; }
case_previewcut_muxfail() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" muxfail; }
case_previewcut_muxfail_mpeg2() { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$M2V" "$MP2" "$W" muxfail; }
case_previewcut_noread() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" noread; }
# An audio track the preview cannot cut (the harness copies the audio and
# takes the read permission off the copy): clips made, track reported.
case_previewcut_audionoread() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" audionoread; }
case_previewcut_audionoread_mpeg2() { need "$M2V" "$MP2"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$M2V" "$MP2" "$W" audionoread; }
case_previewcut_initcancel() { need "$V264" "$A264"; "$TTCUT_DIAG_BIN/test_previewcut_abort" "$V264" "$A264" "$W" initcancel; }
gate_smartcut_abort() { cases 600 smartcut_abort_h264 smartcut_abort_hevc; }
case_smartcut_abort_h264() { need "$V264"; mkdir -p "$GATES_ROOT/../cut-abort"; "$TTCUT_DIAG_BIN/test_smartcut_abort" "$V264" 50; }
case_smartcut_abort_hevc() { need "$H265"; mkdir -p "$GATES_ROOT/../cut-abort"; "$TTCUT_DIAG_BIN/test_smartcut_abort" "$H265" 50; }
gate_encode_tempdir() { need "$M2V" "$MP2"; "$D/gate_encode_tempdir.sh"; }

# ---- tier san ----------------------------------------------------------------
gate_pool_crossthread() { "$D/gate_pool_crossthread.sh"; }
# Built by hand with AddressSanitizer, the recipe at the bottom of the harness.
gate_task_cleanup_order() {
  local moc mocdir; moc="$(pkg-config --variable=libexecdir Qt6Core)/moc"; mocdir="$W/moc"; mkdir -p "$mocdir"
  # -p gives moc an absolute include prefix: the work directory lies on
  # another mount, so the relative path moc computes from there does not resolve.
  local h; for h in ttthreadtask ttthreadtaskpool ttsettings istatusreporter; do
    "$moc" -p "$ROOT/common" "$ROOT/common/$h.h" -o "$mocdir/moc_$h.cpp" || exit 1; done
  "$moc" -p "$D" "$D/test_task_cleanup_order.cpp" -o "$mocdir/moc_test_task_cleanup_order.cpp" || exit 1
  g++ -g -O1 -fsanitize=address -fno-omit-frame-pointer -fPIC -std=gnu++17 \
      -I"$ROOT" -I"$mocdir" $(pkg-config --cflags Qt6Core) \
      -o "$W/test_task_cleanup_order" "$D/test_task_cleanup_order.cpp" \
      "$ROOT"/common/{ttthreadtask,ttthreadtaskpool,ttmessagelogger,ttexception,ttsettings,istatusreporter}.cpp \
      "$mocdir"/moc_{ttthreadtask,ttthreadtaskpool,ttsettings,istatusreporter}.cpp \
      $(pkg-config --libs Qt6Core zlib) -lpthread || exit 1
  "$W/test_task_cleanup_order"
}

# ---- runner ------------------------------------------------------------------
table() { echo "$GATES" | awk 'NF==4'; }

if [ "${1:-}" = --exec ] || [ "${1:-}" = --exec-case ]; then   # child: one gate, or one case of a gate; environment already set
  cd "$W" || exit 1
  exec < /dev/null   # a gate must never read the runner's stdin (ffmpeg would take table lines as commands)
  if [ "$1" = --exec ]; then "gate_$2"; else "case_$2"; fi
  exit $?
fi

QUICK=0; BUILD=1; LIST=0; SELECT=()
for a in "$@"; do
  case "$a" in
    --quick) QUICK=1 ;; --no-build) BUILD=0 ;; --list) LIST=1 ;;
    --help|-h) sed -n '2,/^[^#]/{/^#/p}' "$0"; exit 0 ;;   # the header comment
    -*) echo "unknown option $a"; exit 2 ;;
    *) SELECT+=("$a") ;;
  esac
done

selected() {                            # name tier -> 0 if this gate runs
  local name=$1 tier=$2 s
  if [ ${#SELECT[@]} -gt 0 ]; then
    for s in "${SELECT[@]}"; do [ "$s" = "$name" ] && return 0; done; return 1
  fi
  [ $QUICK -eq 1 ] && [ "$tier" != unit ] && return 1
  return 0
}

if [ $LIST -eq 1 ]; then
  table | awk '{printf "%-24s %-5s %5ss  %s\n", $1, $2, $3, $4}'; exit 0
fi
for s in "${SELECT[@]}"; do
  table | awk -v n="$s" '$1==n{f=1} END{exit !f}' || { echo "unknown gate $s (see --list)"; exit 2; }
done

# Machine load beside the verdicts. Measured 2026-11-08: a software 4K HEVC
# decode (HandBrake) on the same CCD slowed one TTCut frame decode from 27 ms
# to 140-243 ms by sharing the L3 cache, and slider_wheel/index_bundle_adopt
# failed on master for that reason alone. Read before the build: the build
# itself loads every CPU. Warning above a quarter of the CPUs busy. The load
# average counts the whole machine, so all CPUs: plain nproc counts only the
# CPUs this process may use (2 under taskset -c 2,18).
load_note() {                           # label -> one line
  local l n; l=$(cut -d' ' -f1 /proc/loadavg); n=$(nproc --all)
  printf 'load: %s (1-minute average, %s CPUs) %s' "$l" "$n" "$1"
  awk -v l="$l" -v n="$n" 'BEGIN{exit !(l > n/4)}' &&
    printf ' - WARNING: other processes keep the machine busy; a gate with a time bound can fail for that reason alone'
  echo
}

# Proof made while the NAS was off waits in $TTCUT_WORK/evidence-pending, and
# TTCUT_WORK may be deleted at any time. One line, no verdict.
evidence_note() {
  local n d="$TTCUT_WORK/evidence-pending"
  { [ -n "$TTCUT_WORK" ] && [ -e "$d" ]; } || return 0
  # the slash: without it find does not enter a link
  n=$(find "$d/" -mindepth 1 -maxdepth 1 -printf x 2>/dev/null) || { echo "evidence: cannot read $d"; return 0; }
  [ -z "$n" ] || echo "evidence: ${#n} in $d still to be copied to TTCUT_EVIDENCE"
}

RUN="$GATES_ROOT/$(date +%Y%m%d-%H%M%S)"; mkdir -p "$RUN"
echo "run directory: $RUN"
load_start=$(load_note "at the start, before the build")
echo "$load_start"
fixtures_sync
fixtures_note=$(fixtures_pending | tr '\n' ' ')
[ -n "$fixtures_note" ] && echo "fixtures: not on the NAS yet: $fixtures_note"
# Build and gates run outside the terminal's cgroup memory limit where
# systemd-run is available (reference_konsole_memory_high_cgroup: a 1 GB
# memory.high slows a full build by a factor of five and a mux by 25).
runner=(); command -v systemd-run >/dev/null && runner=(systemd-run --user --scope -p MemoryHigh=infinity --quiet)

if [ $BUILD -eq 1 ]; then
  targets=$(table | while read -r n t s tg; do selected "$n" "$t" && [ "$tg" != - ] && echo "$tg"; done | sort -u | tr '\n' ' ')
  echo "building: ttcut-ng tools $targets"
  # Outside the terminal's cgroup memory limit where systemd-run is available
  # (reference_konsole_memory_high_cgroup: a 1 GB memory.high slows a full
  # build by a factor of five).
  { "${runner[@]}" cmake --build "$ROOT/build" && \
    { [ -z "$targets" ] || "${runner[@]}" cmake --build "$ROOT/build" --target $targets; }; } > "$RUN/build.log" 2>&1 \
    || { echo "BUILD FAILED - see $RUN/build.log"; tail -n 20 "$RUN/build.log"; exit 1; }
  # The build is incremental: a file that was not compiled in this run does
  # not repeat its warnings. The number of compiled files says how much the
  # warning count covers - only after a clean build is it the whole tree.
  build_note="build: $(grep -c 'warning:' "$RUN/build.log") compiler warnings in $(grep -cE 'Building (C|CXX) object' "$RUN/build.log") files compiled in this run ($RUN/build.log)"
else
  build_note="build: skipped (--no-build)"
fi
echo "$build_note"

pass=0; fail=0; skip=0
printf '%-8s %-24s %8s\n' VERDICT GATE TIME
while read -r name tier secs targets; do
  selected "$name" "$tier" || continue
  W="$RUN/work/$name"; mkdir -p "$W/xdg-config" "$W/xdg-cache" "$W/home"
  t0=$(date +%s.%N)
  # HOME too: TTSettings defaults the mplex output directory (and the last
  # directory) to QDir::homePath(), so harnesses that drive TTAVData without
  # setting it wrote their .mpg into the real home directory on every run.
  # LANGUAGE unset: it outranks LC_ALL in Qt's UI-language list, so a
  # desktop's LANGUAGE=de would translate the texts a gate greps for.
  # TTCUT_FIXTURES_NAS empty: the gates that run ttcut-screenshots.sh must not
  # publish what they generate.
  env -u LANGUAGE W="$W" TTCUT_FIXTURES_NAS= QT_QPA_PLATFORM=offscreen HOME="$W/home" XDG_CONFIG_HOME="$W/xdg-config" XDG_CACHE_HOME="$W/xdg-cache" \
    "${runner[@]}" timeout -k 10 "$secs" "$0" --exec "$name" < /dev/null > "$RUN/$name.log" 2>&1
  rc=$?
  dt=$(awk -v a="$t0" -v b="$(date +%s.%N)" 'BEGIN{printf "%.1f", b-a}')
  case $rc in
    0)       v=PASS;    pass=$((pass+1)) ;;
    77)      v=SKIP;    skip=$((skip+1)) ;;
    124|137) v=TIMEOUT; fail=$((fail+1)) ;;
    *)       v=FAIL;    fail=$((fail+1)) ;;
  esac
  printf '%-8s %-24s %7ss' "$v" "$name" "$dt"
  case $v in
    SKIP) printf '  %s' "$(grep -m1 -v '^=== ' "$RUN/$name.log")" ;;   # the reason; "===" lines are a gate's case headers
    FAIL|TIMEOUT) printf '  rc=%s  %s' "$rc" "$RUN/$name.log" ;;
  esac
  echo
done < <(table)

echo "---- $pass PASS, $fail FAIL, $skip SKIP  (logs: $RUN)"
echo "$build_note"
echo "$load_start"
load_note "at the end"
evidence_note
[ $fail -gt 0 ] && exit 1
[ $skip -gt 0 ] && exit 2
exit 0
