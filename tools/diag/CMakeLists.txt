# Diagnostic tools for TTCut-ng. Built on demand:
#   cmake --build build --target diag            (the default TOOLS set)
#   cmake --build build --target diag-abort      (the cut-abort harnesses)
#   cmake --build build --target test_mkvmux     (material-dependent tools)
#
# Each tool compiles its own curated source list instead of linking the full
# ttcut-core archive. This is deliberate (inherited from the deleted
# Makefile): a new GUI/mpv dependency creeping into the cut path must
# surface as an undefined-reference link error here instead of being
# silently satisfied by a full archive.

set(ROOT ${CMAKE_SOURCE_DIR})

set(NALU_FULL_SRC
  ${ROOT}/avstream/ttnaluparser.cpp
  ${ROOT}/avstream/ttbitstream.cpp
  ${ROOT}/avstream/tth264syntax.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/common/ttmessagelogger.cpp)

# avstream/ttbitstream + tth264syntax: every list that compiles
# ttnaluparser.cpp, tthevcseam.cpp or ttessmartcut.cpp needs them.
set(BITSTREAM_SRC
  ${ROOT}/avstream/ttannexb.cpp
  ${ROOT}/avstream/ttbitstream.cpp
  ${ROOT}/avstream/tth264syntax.cpp)

set(DISPMAP_SRC
  ${ROOT}/avstream/ttdisplayordermap.cpp
  ${ROOT}/common/ttmessagelogger.cpp)

set(WRAPPER_SRC
  ${DISPMAP_SRC}
  ${ROOT}/extern/ttffmpegwrapper.cpp
  ${ROOT}/avstream/ttavutil.cpp
  ${ROOT}/avstream/ttframeindexer.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/avstream/ttesinfo.cpp
  ${ROOT}/avstream/ttnaluparser.cpp
  ${BITSTREAM_SRC})

# TTAc3Reencoder and the bit reader its header parser uses.
set(AC3REENC_SRC
  ${ROOT}/extern/ttac3reencoder.cpp
  ${ROOT}/avstream/ttbitstream.cpp)

# TTAudioCutter's own dependencies, for the harnesses that call it directly
# (none of them touch TTFFmpegWrapper, so WRAPPER_SRC would be overkill).
set(AUDIOCUT_SRC
  ${ROOT}/extern/ttaudiocutter.cpp
  ${AC3REENC_SRC}
  ${ROOT}/avstream/ttavutil.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/common/ttsettings.cpp)

set(STILLFRAME_SRC
  ${ROOT}/extern/ttessmartcut.cpp
  ${ROOT}/extern/tth264bitstream.cpp
  ${ROOT}/extern/tth264standins.cpp
  ${ROOT}/extern/tthevcseam.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/avstream/ttesinfo.cpp
  ${ROOT}/avstream/ttnaluparser.cpp
  ${BITSTREAM_SRC}
  ${ROOT}/avstream/ttdisplayordermap.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/common/ttcalibrationstore.cpp)

set(SEAM_SRC ${STILLFRAME_SRC} ${ROOT}/extern/ttffmpegwrapper.cpp ${ROOT}/avstream/ttavutil.cpp ${ROOT}/avstream/ttframeindexer.cpp)

set(MKVMUX_SRC ${SEAM_SRC} ${ROOT}/extern/ttmkvmergeprovider.cpp)

set(FILEBUF_SRC
  ${ROOT}/avstream/ttfilebuffer.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  # ttfilebuffer.cpp throws TTIOException, whose base class TTException has
  # out-of-line ctor/dtor/typeinfo - without this the only user of this list
  # (test_startcode_scan) fails to LINK, which in turn breaks the documented
  # `cmake --build build --target diag` build instruction for every tool.
  ${ROOT}/common/ttexception.cpp
  ${ROOT}/common/ttsettings.cpp)

set(ESINFO_SRC
  ${ROOT}/avstream/ttesinfo.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/common/ttmessagelogger.cpp)

set(PROGEST_SRC
  ${ROOT}/common/ttprogressestimator.cpp
  ${ROOT}/common/ttcalibrationstore.cpp)

set(POOLABORT_SRC
  ${ROOT}/common/ttthreadtaskpool.cpp
  ${ROOT}/common/ttthreadtask.cpp
  ${ROOT}/common/istatusreporter.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/common/ttexception.cpp
  ${ROOT}/common/ttsettings.cpp)

# The curated MPEG-2 cut-path link set (Makefile MPEG2CUT_OBJS). Pulls NO
# GUI/mpv sources - that absence IS the guard.
set(MPEG2CUT_SRC
  ${ROOT}/common/istatusreporter.cpp
  ${ROOT}/avstream/ttaudioheaderlist.cpp
  ${ROOT}/avstream/ttavheader.cpp
  ${ROOT}/avstream/ttavstream.cpp
  ${ROOT}/avstream/ttcommon.cpp
  ${ROOT}/avstream/ttcutparameter.cpp
  ${ROOT}/common/ttexception.cpp
  ${ROOT}/avstream/ttfilebuffer.cpp
  ${ROOT}/avstream/ttheaderlist.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/mpeg2decoder/ttmpeg2decoder.cpp
  ${ROOT}/avstream/ttmpeg2videoheader.cpp
  ${ROOT}/avstream/ttmpeg2videostream.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/extern/tttranscode.cpp
  ${ROOT}/avstream/ttavutil.cpp
  ${ROOT}/avstream/ttvideoheaderlist.cpp
  ${ROOT}/avstream/ttvideoindexlist.cpp)

set(ASPECTSCAN_SRC
  ${ROOT}/data/ttsearchtask_aspectscan.cpp
  ${ROOT}/data/ttsearchtask.cpp
  ${ROOT}/data/ttaspectdetect.cpp
  ${ROOT}/data/ttanalysislog.cpp
  ${ROOT}/data/ttstreampoint.cpp
  ${ROOT}/common/ttthreadtask.cpp
  ${ROOT}/avstream/ttvideoindexlist.cpp
  ${ROOT}/avstream/ttvideoheaderlist.cpp
  ${ROOT}/avstream/ttheaderlist.cpp
  ${ROOT}/avstream/ttavheader.cpp
  ${ROOT}/avstream/ttmpeg2videoheader.cpp
  ${ROOT}/common/ttexception.cpp
  ${ROOT}/avstream/ttfilebuffer.cpp
  ${ROOT}/avstream/ttcommon.cpp
  ${ROOT}/common/istatusreporter.cpp
  ${ROOT}/mpeg2decoder/ttmpeg2decoder.cpp
  ${WRAPPER_SRC})

set(MPEG2ASPECTSCAN_SRC
  ${MPEG2CUT_SRC}
  ${ROOT}/data/ttsearchtask_aspectscan.cpp
  ${ROOT}/data/ttsearchtask.cpp
  ${ROOT}/data/ttaspectdetect.cpp
  ${ROOT}/data/ttanalysislog.cpp
  ${ROOT}/data/ttstreampoint.cpp
  ${ROOT}/common/ttthreadtask.cpp
  ${ROOT}/avstream/ttdisplayordermap.cpp
  ${ROOT}/extern/ttffmpegwrapper.cpp
  ${ROOT}/avstream/ttavutil.cpp
  ${ROOT}/avstream/ttframeindexer.cpp
  ${ROOT}/avstream/ttesinfo.cpp
  ${ROOT}/avstream/ttnaluparser.cpp
  ${BITSTREAM_SRC})

set(ANOMALYSCAN_SRC
  ${ROOT}/data/ttaudioanomalyscantask.cpp
  ${ROOT}/data/ttstreampoint.cpp
  ${ROOT}/common/ttthreadtask.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/common/istatusreporter.cpp
  ${ROOT}/common/ttexception.cpp)

set(STREAMPOINTORDER_SRC
  ${MPEG2CUT_SRC}
  ${ROOT}/data/ttstreampoint_videoworker.cpp
  ${ROOT}/data/ttstreampoint.cpp
  ${ROOT}/data/ttanalysislog.cpp
  ${ROOT}/common/ttthreadtask.cpp)

set(MKVORDER_SRC
  ${ROOT}/extern/ttmkvmergeprovider.cpp
  ${ROOT}/common/ttcut.cpp
  ${WRAPPER_SRC})

set(WINDOWJUMP_SRC
  ${MPEG2CUT_SRC}
  ${ROOT}/mpeg2window/ttmpeg2window2.cpp
  ${ROOT}/common/ttcut.cpp
  ${ROOT}/extern/ttffmpegwrapper.cpp
  ${ROOT}/avstream/ttavutil.cpp
  ${ROOT}/avstream/ttframeindexer.cpp
  ${ROOT}/avstream/ttdisplayordermap.cpp
  ${ROOT}/avstream/ttesinfo.cpp
  ${ROOT}/avstream/ttnaluparser.cpp
  ${BITSTREAM_SRC}
  ${ROOT}/avstream/ttsubtitleheaderlist.cpp
  ${ROOT}/avstream/tth26xvideostream.cpp)

# diag_tool(<name> [AV] [MPEG2] [WIDGETS] SOURCES <curated list>)
# Base link set mirrors the Makefile's LDLIBS: Qt6Core + Qt6Gui + pthread.
function(diag_tool name)
  cmake_parse_arguments(DT "AV;MPEG2;WIDGETS" "" "SOURCES" ${ARGN})
  set(srcs ${DT_SOURCES})
  if(srcs)
    list(REMOVE_DUPLICATES srcs)
  endif()
  add_executable(${name} EXCLUDE_FROM_ALL
    ${CMAKE_CURRENT_SOURCE_DIR}/${name}.cpp ${srcs})
  set_target_properties(${name} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/diag)
  target_include_directories(${name} PRIVATE ${ROOT})
  target_compile_definitions(${name} PRIVATE
    TTCUT_SAMPLES_DIR="${TTCUT_SAMPLES}" TTCUT_SOURCE_DIR="${ROOT}")
  target_link_libraries(${name} PRIVATE Qt6::Core Qt6::Gui Threads::Threads)
  if(DT_AV)
    target_link_libraries(${name} PRIVATE PkgConfig::AVLIBS)
  endif()
  if(DT_MPEG2)
    target_link_libraries(${name} PRIVATE PkgConfig::MPEG2)
  endif()
  if(DT_WIDGETS)
    target_link_libraries(${name} PRIVATE Qt6::Widgets)
  endif()
  # TTMessageLogger compresses the rotated log with zlib.
  if("${ROOT}/common/ttmessagelogger.cpp" IN_LIST srcs)
    target_link_libraries(${name} PRIVATE PkgConfig::ZLIB)
  endif()
endfunction()

set(AUDIOREPAIR_SRC
  ${ROOT}/extern/ttaudiorepair.cpp
  ${ROOT}/extern/ttdonorfill.cpp
  ${AC3REENC_SRC})

set(SILENCE_SRC
  ${ROOT}/data/ttstreampoint_audioworker.cpp
  ${ROOT}/data/ttaudioanomalyscantask.cpp
  ${ROOT}/data/ttstreampoint.cpp
  ${ROOT}/data/ttanalysislog.cpp
  ${ROOT}/common/ttthreadtask.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/common/ttsettings.cpp
  ${ROOT}/common/istatusreporter.cpp
  ${ROOT}/avstream/ttavheader.cpp
  ${ROOT}/avstream/ttheaderlist.cpp
  ${ROOT}/avstream/ttaudioheaderlist.cpp
  ${ROOT}/avstream/ttac3audioheader.cpp
  ${ROOT}/avstream/ttcommon.cpp
  ${ROOT}/common/ttexception.cpp
  ${ROOT}/avstream/ttfilebuffer.cpp)

# --- default TOOLS set (built by the `diag` umbrella target) ---
diag_tool(test_nalu_parser        SOURCES ${NALU_FULL_SRC})
diag_tool(test_au_types           SOURCES ${NALU_FULL_SRC})
diag_tool(probe_copystart         SOURCES ${NALU_FULL_SRC})
diag_tool(test_displayordermap AV SOURCES ${DISPMAP_SRC})
diag_tool(test_leadingclass    AV SOURCES ${DISPMAP_SRC})
diag_tool(test_h264_leading    AV SOURCES ${DISPMAP_SRC})
diag_tool(test_wrapper_map     AV SOURCES ${WRAPPER_SRC})
diag_tool(test_slider_decode_cost AV SOURCES)
target_link_libraries(test_slider_decode_cost PRIVATE ttcut-core)
diag_tool(test_pillarbox       AV SOURCES ${WRAPPER_SRC})
diag_tool(test_stilldisplay    AV SOURCES ${WRAPPER_SRC})
diag_tool(test_startcode_scan     SOURCES ${FILEBUF_SRC})
diag_tool(test_esinfo             SOURCES ${ESINFO_SRC})
diag_tool(test_audiofix_esinfo    SOURCES ${ESINFO_SRC})
diag_tool(test_esinfo_dump        SOURCES ${ESINFO_SRC})
diag_tool(test_hevc_seam          SOURCES ${ROOT}/extern/tthevcseam.cpp ${ROOT}/avstream/ttbitstream.cpp
  ${ROOT}/avstream/ttannexb.cpp)
diag_tool(test_bitstream          SOURCES ${ROOT}/avstream/ttbitstream.cpp ${ROOT}/avstream/ttannexb.cpp)
diag_tool(test_sps_basics_epb     SOURCES ${NALU_FULL_SRC} ${BITSTREAM_SRC})
diag_tool(test_audiorepair     AV SOURCES ${AUDIOREPAIR_SRC})
diag_tool(test_donorfill       AV SOURCES ${AUDIOREPAIR_SRC})
# Drives TTAVData::cutAudioTracks() with a real TTAVItem/TTAudioStream (the
# error path "reaches into cut segments with different channel layouts"
# needs the actual per-track loop, not just TTAudioCutter::cut in
# isolation), so it needs the whole core library (same rationale as
# test_subtitle_delay).
diag_tool(test_audiorepair_cut AV WIDGETS SOURCES)
target_link_libraries(test_audiorepair_cut PRIVATE ttcut-core)
# Audio ES input: frame time, low-rate MPEG, broken header, audio search
# (audit run 11, audio-es-input.md); planAudioCut and the cut need the core.
diag_tool(test_audio_es_input AV WIDGETS SOURCES)
target_link_libraries(test_audio_es_input PRIVATE ttcut-core)
diag_tool(test_aspectdetect       SOURCES ${ROOT}/data/ttaspectdetect.cpp)
diag_tool(test_analysislog        SOURCES ${ROOT}/data/ttanalysislog.cpp)
diag_tool(test_streampoint_anomaly SOURCES ${ROOT}/data/ttstreampoint.cpp)
# Marker time column with MPEG-2 field-picture extras (code-audit run 4, B3).
diag_tool(test_streampoint_model_time SOURCES ${ROOT}/data/ttstreampoint.cpp ${ROOT}/data/ttstreampointmodel.cpp)
diag_tool(test_silence_unavailable AV SOURCES ${SILENCE_SRC})
diag_tool(test_aspectscan  AV MPEG2 SOURCES ${ASPECTSCAN_SRC})
diag_tool(test_anomalyscan AV SOURCES ${ANOMALYSCAN_SRC})
diag_tool(test_aspectscan_mpeg2 AV MPEG2 SOURCES ${MPEG2ASPECTSCAN_SRC})
diag_tool(test_aspect_window AV MPEG2 SOURCES ${MPEG2CUT_SRC} ${ROOT}/avstream/ttaspectwindow.cpp)
diag_tool(test_pool_abort         SOURCES ${POOLABORT_SRC})
diag_tool(test_abort_after_finish SOURCES ${POOLABORT_SRC})
diag_tool(test_streampoint_order AV MPEG2 SOURCES ${STREAMPOINTORDER_SRC})
diag_tool(test_mpeg2_seek  AV MPEG2 SOURCES ${MPEG2CUT_SRC})
diag_tool(test_seqheader_missing AV MPEG2 SOURCES ${MPEG2CUT_SRC})
diag_tool(test_headerlist_eof   AV MPEG2 SOURCES ${MPEG2CUT_SRC})
diag_tool(test_window_geometry WIDGETS SOURCES ${ROOT}/gui/ttwindowgeometry.cpp)
diag_tool(test_container_sync  WIDGETS SOURCES)
diag_tool(test_settings_cancel WIDGETS SOURCES)
diag_tool(test_acmod_majority  WIDGETS SOURCES)
diag_tool(test_progressestimator  SOURCES ${PROGEST_SRC})

# --- MATERIAL_TOOLS (on demand, need a specific recording) ---
diag_tool(test_audiocut        AV SOURCES ${AUDIOCUT_SRC})
diag_tool(test_audiocut_abort  AV SOURCES ${AUDIOCUT_SRC})
diag_tool(test_audiocutter_paths AV SOURCES ${AUDIOCUT_SRC})
diag_tool(test_audioprogress   AV SOURCES ${AUDIOCUT_SRC})
diag_tool(test_ac3_reencode    AV SOURCES ${AUDIOCUT_SRC} ${AUDIOREPAIR_SRC} ${AC3REENC_SRC})
diag_tool(test_rawmap          AV SOURCES ${WRAPPER_SRC})
diag_tool(test_frameindex_dump AV SOURCES ${WRAPPER_SRC})
diag_tool(test_au_count_match  AV SOURCES ${WRAPPER_SRC})
diag_tool(test_probe_video     AV SOURCES ${WRAPPER_SRC})
diag_tool(test_adopt_paff      AV SOURCES ${WRAPPER_SRC})
diag_tool(test_index_bundle_adopt AV SOURCES ${WRAPPER_SRC})
diag_tool(test_sar             AV SOURCES ${WRAPPER_SRC})
diag_tool(test_decode_cancel   AV SOURCES ${WRAPPER_SRC})
diag_tool(test_decode_cancel_yuv AV SOURCES ${WRAPPER_SRC})
diag_tool(test_search_cancel   AV SOURCES ${WRAPPER_SRC})
diag_tool(test_stillframe      AV SOURCES ${STILLFRAME_SRC})
diag_tool(test_segshape        AV SOURCES ${STILLFRAME_SRC})
diag_tool(test_cutprogress     AV SOURCES ${STILLFRAME_SRC})
diag_tool(test_smartcut_seam   AV SOURCES ${SEAM_SRC})
diag_tool(test_smartcut_abort  AV SOURCES ${SEAM_SRC})
diag_tool(test_mkvmux          AV SOURCES ${MKVMUX_SRC})
diag_tool(bench_playback_mux   AV SOURCES ${MKVMUX_SRC})
diag_tool(test_mkvmux_abort    AV SOURCES ${MKVMUX_SRC})
diag_tool(test_mkvmux_inputs   AV SOURCES ${MKVMUX_SRC})
diag_tool(test_mkvmux_trackprops AV SOURCES ${MKVMUX_SRC})
diag_tool(test_mka_interleave  AV SOURCES ${MKVMUX_SRC})
diag_tool(test_feed_decode     AV SOURCES ${NALU_FULL_SRC})
diag_tool(test_mpeg2_cutout    AV MPEG2 SOURCES ${MPEG2CUT_SRC})
diag_tool(test_extra_index_rank AV MPEG2 SOURCES ${MPEG2CUT_SRC})
diag_tool(dump_mpeg2_fields    AV MPEG2 SOURCES ${MPEG2CUT_SRC})
diag_tool(test_mpeg2order      AV WIDGETS SOURCES ${MKVORDER_SRC})
# The one tool that links the whole ttcut-core instead of a curated list. It
# drives TTH26xCutTask through TTAVData::onDoCut(), and TTAVData already pulls
# in QMessageBox, the mplex provider and every open/cut task - a curated list
# for it would be the core library minus nothing, so the "GUI creep shows up as
# an undefined reference" guard cannot apply here anyway.
diag_tool(test_h26xcut_abort   AV WIDGETS SOURCES)
target_link_libraries(test_h26xcut_abort PRIVATE ttcut-core)
# Same rationale as test_h26xcut_abort: drives TTAVData::onDoCut()'s H.26x
# branch too (the entry point this harness checks the Exit/lastCutError
# ordering on), so it needs the whole core library rather than a curated list.
diag_tool(test_cut_outcome     AV WIDGETS SOURCES)
diag_tool(test_partial_track     AV WIDGETS SOURCES)
target_link_libraries(test_partial_track PRIVATE ttcut-core)
# Loads and writes a project through TTAVData, so it needs the whole core.
# A project that starts no open task must still end its load (code-audit
# run 5, finding C4); drives TTAVData directly, so it needs the whole core.
diag_tool(test_project_load_rejected AV WIDGETS SOURCES)
target_link_libraries(test_project_load_rejected PRIVATE ttcut-core)
diag_tool(test_cut_range_check AV WIDGETS SOURCES)
target_link_libraries(test_cut_range_check PRIVATE ttcut-core)
diag_tool(test_h264_syntax_golden AV WIDGETS SOURCES)
target_link_libraries(test_h264_syntax_golden PRIVATE ttcut-core)
diag_tool(test_h264_truncated_slice AV WIDGETS SOURCES)
target_link_libraries(test_h264_truncated_slice PRIVATE ttcut-core)
diag_tool(test_h264_mmco_neutralize AV WIDGETS SOURCES)
target_link_libraries(test_h264_mmco_neutralize PRIVATE ttcut-core)
diag_tool(test_h264_standin_release AV WIDGETS SOURCES)
target_link_libraries(test_h264_standin_release PRIVATE ttcut-core)
diag_tool(test_unrewritten_frames AV WIDGETS SOURCES)
target_link_libraries(test_unrewritten_frames PRIVATE ttcut-core)
diag_tool(test_cut_job_ownership AV WIDGETS SOURCES)
target_link_libraries(test_cut_job_ownership PRIVATE ttcut-core)
diag_tool(test_hint_column AV WIDGETS SOURCES)
target_link_libraries(test_hint_column PRIVATE ttcut-core)
diag_tool(test_aspect_hint AV WIDGETS SOURCES)
target_link_libraries(test_aspect_hint PRIVATE ttcut-core)
diag_tool(test_project_roundtrip AV WIDGETS SOURCES)
target_link_libraries(test_project_roundtrip PRIVATE ttcut-core)
# Drives TTAVData::readProjectFile() with a failing audio track (gate for
# contract findings 3+4 of code-audit run 3), so it needs the whole core.
diag_tool(test_open_track_failure AV WIDGETS SOURCES)
target_link_libraries(test_open_track_failure PRIVATE ttcut-core)
# Drives TTCutMainWindow::startAnalysisTask() offscreen (gate for finding B1
# of code-audit run 4), so it needs the whole core.
# Exit must honour what closeEvent decided (code-audit run 5, finding C3).
diag_tool(test_exit_cancel AV WIDGETS SOURCES)
target_link_libraries(test_exit_cancel PRIVATE ttcut-core)
# Gates for two findings of the full map check (2026-10-11): project name
# without extension, cut points the buttons refuse.
diag_tool(test_save_suffix AV WIDGETS SOURCES)
target_link_libraries(test_save_suffix PRIVATE ttcut-core)
diag_tool(test_marker_cutpoint AV WIDGETS SOURCES)
target_link_libraries(test_marker_cutpoint PRIVATE ttcut-core)
# Lifetime and abort of the quick-jump thumbnail workers.
diag_tool(test_quickjump_worker AV WIDGETS SOURCES)
target_link_libraries(test_quickjump_worker PRIVATE ttcut-core)
# Duplicating a cut row: which video gets the copy, and what a refusal does.
diag_tool(test_duplicate_cut AV WIDGETS SOURCES)
target_link_libraries(test_duplicate_cut PRIVATE ttcut-core)
diag_tool(test_cutlist_teardown AV WIDGETS SOURCES)
target_link_libraries(test_cutlist_teardown PRIVATE ttcut-core)
diag_tool(test_analysis_task_lifetime AV WIDGETS SOURCES)
target_link_libraries(test_analysis_task_lifetime PRIVATE ttcut-core)
# Drives TTAVData::cutSubtitleTracks() and planAudioCut() directly, so it
# needs the whole core library (same rationale as test_h26xcut_abort).
diag_tool(test_subtitle_delay    AV WIDGETS SOURCES)
target_link_libraries(test_subtitle_delay PRIVATE ttcut-core)
target_link_libraries(test_cut_outcome PRIVATE ttcut-core)
# Drives TTAVData::openAVStreams()/writeProjectFile()/readProjectFile() end to
# end (the .ttcut <Repair> round trip), so it needs the whole core library
# too (same rationale as test_subtitle_delay).
diag_tool(test_audiorepair_persist AV WIDGETS SOURCES)
target_link_libraries(test_audiorepair_persist PRIVATE ttcut-core)
# Track language/delay/order across plain open and project save/reload
# (audit run 8, track-management.md H1/H2); whole core library as above.
diag_tool(test_track_persist AV WIDGETS SOURCES)
target_link_libraries(test_track_persist PRIVATE ttcut-core)
diag_tool(test_track_props AV WIDGETS SOURCES)
target_link_libraries(test_track_props PRIVATE ttcut-core)
# Track language from file names and the per-row combo (audit run 8, H5).
diag_tool(test_track_language WIDGETS SOURCES)
target_link_libraries(test_track_language PRIVATE ttcut-core)
# Track changes seen from the real main window (audit run 8, H4/H6).
diag_tool(test_track_gui AV WIDGETS SOURCES)
target_link_libraries(test_track_gui PRIVATE ttcut-core)
# Cut-preview dialog: clip index, edge move, rebuild (audit run 9, H1/H3/H4/H8/H9).
diag_tool(test_preview_clip_index AV WIDGETS SOURCES)
target_link_libraries(test_preview_clip_index PRIVATE ttcut-core)
diag_tool(test_preview_window_in_cut AV WIDGETS SOURCES)
target_link_libraries(test_preview_window_in_cut PRIVATE ttcut-core)
diag_tool(test_preview_audio_tracks AV WIDGETS SOURCES)
target_link_libraries(test_preview_audio_tracks PRIVATE ttcut-core)
# Drift column after a neighbour preview (audit run 9, H2), real main window.
diag_tool(test_preview_drift_rows AV WIDGETS SOURCES)
target_link_libraries(test_preview_drift_rows PRIVATE ttcut-core)
diag_tool(test_repair_window_edge AV WIDGETS SOURCES)
target_link_libraries(test_repair_window_edge PRIVATE ttcut-core)
diag_tool(test_marker_delete_repair AV WIDGETS SOURCES)
target_link_libraries(test_marker_delete_repair PRIVATE ttcut-core)
diag_tool(test_audio_corruption_marker AV WIDGETS SOURCES)
target_link_libraries(test_audio_corruption_marker PRIVATE ttcut-core)
# Drives TTAudioRepairDialog (the repair dialog itself, Task 7) against a
# real TTAVData-opened AVItem, so it needs the whole core library too (same
# rationale as test_audiorepair_persist).
diag_tool(test_repairdialog_model AV WIDGETS SOURCES)
target_link_libraries(test_repairdialog_model PRIVATE ttcut-core)
# The donor fill inside the application: item, cut, project file, dialog.
diag_tool(test_donorfill_app AV WIDGETS SOURCES)
target_link_libraries(test_donorfill_app PRIVATE ttcut-core)
# Review fix 2 round 2: proves TTAudioRepairDialog's mpv-Play-button error-
# popup gate across two real loads plus a provoked load failure. Needs a
# real GL-capable platform for mpv's render context (same reason
# test_mainwindow_then_cut refuses offscreen) - deliberately NOT in the
# `diag` DEPENDS list below, same as that harness.
diag_tool(test_repairdialog_mpv_lifecycle AV WIDGETS SOURCES)
target_link_libraries(test_repairdialog_mpv_lifecycle PRIVATE ttcut-core)
# Pure + live-libmpv gate for the loadfile options quoting (subtitle path
# with a comma); links ttcut-core for ttMpvLoadfileCommand() and libmpv for
# the live part - no GL, so it runs offscreen.
diag_tool(test_mpv_loadfile_args AV WIDGETS SOURCES)
target_link_libraries(test_mpv_loadfile_args PRIVATE ttcut-core PkgConfig::MPV)
# Same shape: the mapping lives in TTMpvWrapper (whole core), part 2 drives a
# real libmpv instance.
diag_tool(test_mpv_channels AV WIDGETS SOURCES)
target_link_libraries(test_mpv_channels PRIVATE ttcut-core PkgConfig::MPV)
# Same shape: the speed property list lives in TTMpvWrapper, part 2 drives a
# real libmpv instance.
diag_tool(test_mpv_speed AV WIDGETS SOURCES)
target_link_libraries(test_mpv_speed PRIVATE ttcut-core PkgConfig::MPV)
# Same rationale as test_h26xcut_abort: drives TTAVData::onDoCut()'s MPEG-2
# branch (TTCutVideoTask on the pool, mplex for the mux stage), so it needs
# the whole core library, not a curated source list.
diag_tool(test_mpeg2cut_abort  AV MPEG2 WIDGETS SOURCES)
target_link_libraries(test_mpeg2cut_abort PRIVATE ttcut-core)
# Same rationale as test_h26xcut_abort: drives TTAudioOnlyCutTask through
# TTAVData::onDoCut(audioOnly=true), so it needs the whole core library too.
diag_tool(test_audioonlycut_abort AV WIDGETS SOURCES)
target_link_libraries(test_audioonlycut_abort PRIVATE ttcut-core)
# Same rationale as test_h26xcut_abort: drives TTCutPreviewTask through
# TTAVData::doCutPreview() (a different entry point than onDoCut(), but the
# same TTAVData/pool/QMessageBox dependency chain), so it needs the whole
# core library too.
diag_tool(test_previewcut_abort AV WIDGETS SOURCES)
target_link_libraries(test_previewcut_abort PRIVATE ttcut-core)
# Drift gate for the two preview clip producers: runs the real
# TTCutPreviewTask through TTAVData::doCutPreview() and then rebuilds one of
# its clips through data/ttpreviewclip.cpp, so it needs the same whole-core
# dependency chain (and MPEG2 for the MPEG-2 fixture's video cut).
diag_tool(test_preview_clip AV MPEG2 WIDGETS SOURCES)
target_link_libraries(test_preview_clip PRIVATE ttcut-core)
# Same rationale again, plus both codec branches in one process: it drives
# onDoCut() for H.26x AND MPEG-2 and doCutPreview(), five operations on one
# long-lived TTAVData.
diag_tool(test_cutsequence_abort AV MPEG2 WIDGETS SOURCES)
target_link_libraries(test_cutsequence_abort PRIVATE ttcut-core)
diag_tool(test_window_jump     AV MPEG2 WIDGETS SOURCES ${WINDOWJUMP_SRC})
# Drives TTProgressBar's status sink directly (dialog re-show guard). Links
# ttcut-core rather than a curated list because the dialog's header includes
# the AUTOUIC-generated ui_ttprogressform.h, and that generated include
# directory is exported by the ttcut-core target (see the root CMakeLists).
diag_tool(test_progressbar_reshow WIDGETS SOURCES)
diag_tool(test_filedialog_proxy   WIDGETS SOURCES)
diag_tool(test_dialog_then_cut    AV WIDGETS SOURCES)
diag_tool(test_preview_then_cut   AV WIDGETS SOURCES)
diag_tool(test_mainwindow_then_cut AV WIDGETS SOURCES)
diag_tool(test_playback_mux_async AV WIDGETS SOURCES)
diag_tool(test_audio_order_reset  AV MPEG2 WIDGETS SOURCES)
diag_tool(test_quickjump_thumbheight AV MPEG2 WIDGETS SOURCES)
diag_tool(test_auto_anomaly_scan_trigger AV MPEG2 WIDGETS SOURCES)
diag_tool(test_stale_abort        AV WIDGETS SOURCES)
diag_tool(test_framesearch_progress AV WIDGETS SOURCES)
diag_tool(test_directed_search AV WIDGETS SOURCES)
diag_tool(repro_playback_mkv   AV WIDGETS SOURCES)
diag_tool(test_h26x_idr_before AV WIDGETS SOURCES)
target_link_libraries(test_h26x_idr_before PRIVATE ttcut-core)
diag_tool(test_h26x_framerate AV WIDGETS SOURCES)
target_link_libraries(test_h26x_framerate PRIVATE ttcut-core)
diag_tool(test_framerate_hint AV WIDGETS SOURCES)
target_link_libraries(test_framerate_hint PRIVATE ttcut-core)
diag_tool(test_mpeg2_decoder_contract AV MPEG2 WIDGETS SOURCES)
target_link_libraries(test_mpeg2_decoder_contract PRIVATE ttcut-core)
diag_tool(test_subtitle_core AV SOURCES)
target_link_libraries(test_subtitle_core PRIVATE ttcut-core)
diag_tool(test_logging AV WIDGETS SOURCES)
target_link_libraries(test_logging PRIVATE ttcut-core)
diag_tool(test_navigator_refresh AV WIDGETS SOURCES)
target_link_libraries(test_navigator_refresh PRIVATE ttcut-core)
diag_tool(test_slider_latency AV WIDGETS SOURCES)
target_link_libraries(test_slider_latency PRIVATE ttcut-core)
diag_tool(test_keyframe_preview_identity AV SOURCES)
target_link_libraries(test_keyframe_preview_identity PRIVATE ttcut-core)
diag_tool(test_logo_roi AV WIDGETS SOURCES)
target_link_libraries(test_logo_roi PRIVATE ttcut-core)
diag_tool(test_open_cancel AV WIDGETS SOURCES)
target_link_libraries(test_open_cancel PRIVATE ttcut-core)
diag_tool(test_audio_header_strings AV WIDGETS SOURCES)
diag_tool(test_pulse_animation    WIDGETS SOURCES)
diag_tool(test_cutlist_minsize    AV WIDGETS SOURCES)
# QTest drives the keys through ShortcutOverride and the shortcut map;
# Qt6Test ships with qt6-base-dev like the other Qt modules.
find_package(Qt6 REQUIRED COMPONENTS Test)
diag_tool(test_keyboard_shortcuts AV WIDGETS SOURCES)
target_link_libraries(test_keyboard_shortcuts PRIVATE Qt6::Test)
diag_tool(test_output_name        AV WIDGETS SOURCES)
diag_tool(test_mux_script         AV WIDGETS SOURCES)
diag_tool(test_logo_render)
diag_tool(test_app_icon WIDGETS SOURCES ${ROOT}/ui/mainwindow.qrc)
diag_tool(test_mpeg2_framerate    AV WIDGETS SOURCES)
diag_tool(test_project_missing_video AV WIDGETS SOURCES)
diag_tool(test_pulse_stylesheet   WIDGETS SOURCES
  ${ROOT}/gui/ttcentredtitlestyle.cpp
  ${ROOT}/common/ttmessagelogger.cpp
  ${ROOT}/common/ttsettings.cpp)
target_link_libraries(test_stale_abort PRIVATE ttcut-core)
target_link_libraries(test_framesearch_progress PRIVATE ttcut-core)
target_link_libraries(test_directed_search PRIVATE ttcut-core)
target_link_libraries(test_container_sync PRIVATE ttcut-core)
target_link_libraries(test_settings_cancel PRIVATE ttcut-core)
target_link_libraries(test_acmod_majority PRIVATE ttcut-core)
target_link_libraries(repro_playback_mkv PRIVATE ttcut-core)
target_link_libraries(test_audio_header_strings PRIVATE ttcut-core)
target_link_libraries(test_dialog_then_cut PRIVATE ttcut-core)
target_link_libraries(test_preview_then_cut PRIVATE ttcut-core)
target_link_libraries(test_mainwindow_then_cut PRIVATE ttcut-core)
target_link_libraries(test_playback_mux_async PRIVATE ttcut-core)
target_link_libraries(test_audio_order_reset PRIVATE ttcut-core)
target_link_libraries(test_quickjump_thumbheight PRIVATE ttcut-core)
target_link_libraries(test_auto_anomaly_scan_trigger PRIVATE ttcut-core)
target_link_libraries(test_cutlist_minsize PRIVATE ttcut-core)
target_link_libraries(test_keyboard_shortcuts PRIVATE ttcut-core)
target_link_libraries(test_output_name PRIVATE ttcut-core)
target_link_libraries(test_mux_script PRIVATE ttcut-core)
target_link_libraries(test_mpeg2_framerate PRIVATE ttcut-core)
target_link_libraries(test_project_missing_video PRIVATE ttcut-core)
target_link_libraries(test_progressbar_reshow PRIVATE ttcut-core)

# test_pool_crossthread and test_task_cleanup_order are NOT CMake targets:
# their gate scripts compile them with a sanitizer themselves.

add_custom_target(diag DEPENDS
  test_nalu_parser test_au_types test_displayordermap test_wrapper_map
  test_stilldisplay test_leadingclass test_h264_leading probe_copystart
  test_startcode_scan test_esinfo test_audiofix_esinfo test_hevc_seam test_bitstream test_sps_basics_epb test_h264_syntax_golden test_h264_truncated_slice test_h264_mmco_neutralize test_h264_standin_release test_unrewritten_frames test_aspectdetect
  test_analysislog test_streampoint_anomaly test_silence_unavailable test_aspectscan test_aspectscan_mpeg2 test_aspect_window
  test_anomalyscan test_audio_corruption_marker test_donorfill
  test_pillarbox test_pool_abort test_save_suffix test_marker_cutpoint test_quickjump_worker test_duplicate_cut test_cutlist_teardown
  test_streampoint_order test_mpeg2_seek test_seqheader_missing test_headerlist_eof test_window_geometry test_container_sync test_settings_cancel
  test_progressestimator test_subtitle_delay test_audiorepair_persist test_track_persist test_track_props test_track_language test_track_gui test_preview_clip_index test_preview_window_in_cut test_preview_audio_tracks test_preview_drift_rows test_repair_window_edge test_marker_delete_repair test_audiorepair test_project_roundtrip test_project_load_rejected test_cut_range_check test_cut_job_ownership test_hint_column test_aspect_hint test_open_track_failure test_extra_index_rank test_analysis_task_lifetime test_streampoint_model_time test_exit_cancel
  test_audiorepair_cut test_repairdialog_model test_audio_es_input test_donorfill_app
  test_frameindex_dump test_au_count_match test_h26x_idr_before test_h26x_framerate test_framerate_hint test_mpeg2_decoder_contract test_subtitle_core test_logging test_navigator_refresh test_slider_latency test_keyframe_preview_identity test_logo_roi test_open_cancel test_adopt_paff test_index_bundle_adopt test_rawmap
  test_directed_search test_probe_video test_audiocutter_paths test_mpv_loadfile_args
  test_mpv_channels test_mpv_speed test_mkvmux_inputs test_mkvmux_trackprops test_mkvmux test_mux_script test_partial_track
  test_mka_interleave test_mpeg2_framerate test_project_missing_video test_logo_render test_app_icon
  test_abort_after_finish test_acmod_majority test_audio_order_reset
  test_auto_anomaly_scan_trigger test_cutlist_minsize test_keyboard_shortcuts test_decode_cancel
  test_decode_cancel_yuv test_mpeg2order test_output_name
  test_quickjump_thumbheight test_sar test_segshape test_smartcut_seam
  test_stale_abort
  test_preview_clip test_ac3_reencode)

# --- the cut-abort harness suite -------------------------------------------
# One command builds every harness the abort verification matrix runs, so a
# matrix run can never test binaries left over from an earlier session. That
# is not a hypothetical: diag_tool() writes its executables to build/diag
# (until 2026-11 to this source directory, where .gitignore hid them), and a
# stale one there is invisible to `git status` and runs happily. Naming the seven (now ten) targets by hand on the build
# line already cost one full matrix run.
#
# A target of its own so the abort matrix has one short name to build, but NOT
# a separate island: `diag` depends on it below, so `--target diag` really does
# build everything. The two names exist for different jobs - `diag` links
# curated per-tool source lists so that a new GUI/mpv dependency in the cut
# path shows up as an undefined reference (see the file header), while seven of
# these ten link the whole ttcut-core and cannot provide that guard. Keeping
# them in their own target preserves the distinction (and lets a matrix run
# rebuild just them); making `diag` depend on it means nobody has to know the
# second name to get a complete build. The price is the longer `diag` build -
# a deliberate trade.
add_custom_target(diag-abort DEPENDS
  test_smartcut_abort test_audiocut_abort test_mkvmux_abort
  test_h26xcut_abort test_mpeg2cut_abort test_audioonlycut_abort
  test_previewcut_abort test_cutsequence_abort test_progressbar_reshow
  test_cut_outcome)

add_dependencies(diag diag-abort)
