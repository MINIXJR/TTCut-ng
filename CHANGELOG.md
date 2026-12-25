# Changelog

All notable changes to TTCut-ng are documented in this file.

## v0.88.2 (2026-12-25)

**H.264 PAFF: clean pictures behind the cut-in**

### Fixed
- **Picture errors and stutter behind a cut-in on H.264 PAFF recordings**
  (1080i with separately coded fields, e.g. DF1 HD). Behind the
  re-encoded frames of a cut-in, copied frames could differ from the source
  until a later keyframe, appear out of order or be missing. On 12 cuts of
  three DF1 HD recordings the copied frames now match the source, except up
  to three per cut at the seam itself, which are nearly identical
  (SSIM 0.995 or higher).
- **Crash when closing the window after a cut had been moved up in the cut
  list.**
- **Crash while re-encoding a cut-out when the decoder returned no frame.**
  Seen on a generated PAFF test video only. Such a cut now succeeds; if a
  decoder ever returns nothing, the cut fails with a message.
- **Build with FFmpeg 6.0**, which failed on two frame flags that came with
  6.1.
- **Shortcut help for Ctrl+G** describes what it opens: the time warp dialog
  with keyframe thumbnails.

### Changed
- **Preview and cut of long PAFF recordings start sooner.** Reading a 3.4 GB
  recording before the first cut takes 4.3 s instead of 31.8 s.

## v0.88.1 (2026-12-06)

**ttcut-demux: audio at VDR file boundaries and behind damage**

### Fixed
- **ttcut-demux: silence at every file boundary of a VDR recording.** VDR
  splits a recording by size, so an audio packet can start in one file and
  end in the next; ttcut-demux read each file on its own and put one frame
  of silence per track at every boundary (an 11-file recording: 11 replaced
  packets per track instead of 1). Files that continue byte for byte are
  now read as one stream; a VDR cut joint stays a boundary. On a 9-part
  recording the subtitles no longer drift later at each file (4.468 s by
  the ninth file before, 0.020 s now). Needs the `ttcut-pts-analyze` of
  this release.
- **ttcut-demux: damaged audio packets reported again.** Since the slot
  rule a packet that was not exactly one frame became silence without a
  word. Its whole frame is now kept where there is one, and every damaged
  packet inside the recording is listed in the `.info`, so TTCut-ng shows
  it as a "Ton-Datenfehler" marker.
- **ttcut-demux: audio up to 28 ms off its place after damage.** Behind a
  lost audio frame or a VDR cut joint the rest of a track could sit up to
  28 ms away from the delay TTCut-ng applies, in one recording for
  86 minutes. Every frame is now placed against the track's own start
  offset, the probe reads the PTS the broadcaster sent, and a frame rescued
  from a damaged packet lands behind the gap. On the 68 tracks of the test
  recordings no frame lies more than half a frame (+1 ms) off any more; the price is a few
  dropped frames with silence in their place per track.
  Recordings demuxed before this release with damage in the audio, or
  split into several files, gain from a new demux.

### Changed
- `ttcut-demux` needs the `ttcut-audiofix` and `ttcut-pts-analyze` of the
  same release and stops at its start when it finds older ones. Copy all
  tools together when you install them by hand.
- **Installation with debug symbols:** `INSTALL` shows how to update the
  package together with `ttcut-ng-dbgsym` (it requires the exact same
  version; updating only the main package leaves apt refusing to work).
- Development: build output, packages and test material moved off the
  source tree (`tools/paths.sh`); no change for users of the package.

## v0.88.0 (2026-11-29)

**Cut preview with every audio track**

### Added
- **Cut preview with every audio track.** Each preview clip now carries all
  audio tracks, and the preview dialog has a track selection next to the clip
  selection (shown when the project has more than one track). The choice stays
  while you step through the clips and after moving a cut edge; the burst
  warning checks the selected track.
- **Security policy.** `SECURITY.md` says which versions get security fixes
  and how to report a vulnerability privately through GitHub.

### Fixed
- **Preview: a track that cannot be cut is no longer hidden.** Before, the
  clip played silently (H.264/H.265, and every rebuilt clip) or the whole
  preview failed (MPEG-2). Now the clip is made without that track and the
  dialog names it, adding "playing without audio" when it is the selected
  track.

## v0.87.2 (2026-11-21)

**ttcut-demux: no audio dropouts on HD channels, ffmpeg 9.1**

### Fixed
- **ttcut-demux: short audio dropouts on some HD channels.** Some
  broadcasters steer their clock, so single pictures arrive a tick
  (1/90000 s) early or late. Where an audio frame started exactly on such a
  picture, ttcut-demux took the tiny gap for missing pictures and dropped
  the frame: AC3 got 32 ms of silence there, and MP2 lost 24 ms and then
  played one frame early, often for tens of seconds, until a later such
  picture put it back with 48 ms of silence. Measured on a two-hour
  BR Fernsehen Süd HD recording: 38 dropped MP2 frames and 33 AC3 frames,
  and 43 % of the MP2 track 24 ms early; now none. Recordings demuxed with
  v0.86.0 to v0.87.1 from such a channel need a new demux.
- **ttcut-demux with ffmpeg 9.1: audio lost its start offset.** ffprobe 9.1
  no longer ends a CSV row with a comma, so the check of the first copied
  audio frame failed and every track was written without
  `audio_N_start_offset_ms`, and the audio of a cut sat off: measured on a
  Comedy Central recording, +13 instead of −11 ms (one MP2 frame).
  Recordings demuxed with ffmpeg 9.1 before this release need a new demux;
  ffmpeg 9.0 was not affected.

### Changed
- **A/V gate checks whole recordings.** `gate_av_sync_real.sh` now counts
  lost and inserted audio frames away from picture gaps over the whole
  recording instead of the first 250 MB, and the gates read the recording
  corpus from a local mirror (`tools/diag/corpus.sh`).

## v0.87.1 (2026-11-15)

**Smooth playback on a busy machine**

### Fixed
- **Playback in "Current Frame" stuttered on a busy machine.** During
  playback the position below the picture, the slider and the Set Cut-In/Out
  buttons followed every single frame, and each update made most of the main
  window repaint. That alone took 40 % of a CPU core; with a video encoder
  running in parallel the window could no longer keep up and mpv dropped
  about three of four frames (sound stayed in sync). The position now
  follows ten times per second and repaints only itself. Measured on a
  720p50 H.264 recording with HandBrake running: 44–52 instead of 12–17
  frames shown per second. The stop position is still frame-exact.
- **A frame that could not be decoded logged two errors.** H.264/H.265 retry
  the frame before it once; that attempt logged its own error on top of the
  one for the requested frame. It is one error now, naming both frames.

## v0.87.0 (2026-11-07)

**Track names and MKV flags for audio and subtitle tracks**

### Added
- **Each audio and subtitle track can carry a name and MKV flags.** The
  track lists have new columns: Name, Original, Visually impaired (audio),
  Hearing impaired, and Forced (subtitles). The values are saved in the
  project file and written to the MKV (and to the MKA of an audio-only
  cut) on every cut path, including `--auto-cut`.
- **The flags are prefilled from the recording**, with the reason as
  tooltip: an audio track with language code `mis` (audio description) is
  marked visually impaired, one with `qks` (ARD "Klare Sprache") hearing
  impaired; both get the language German. DVB subtitles that the broadcast
  marks for the hearing impaired are marked hearing impaired. Original and
  Forced are never prefilled. A language stored in the project file wins.
- **ttcut-demux writes `sub_N_hearing_impaired=1` to the `.info`** for
  DVB subtitles flagged for the hearing impaired. Copy the new
  `ttcut-demux` to where you run it from; no new option.

### Changed
- **A visually or hearing impaired audio track sorts behind the main
  track.** Before, `mis` and `qks` tracks landed there only because their
  language code is in no preference list; now that they get the language
  German, the flag keeps them behind the German main track.
- **Editing, moving or removing a track marks the project modified.**
  Delay, language, name and flag edits in the track lists put the "*" in
  the title, and New / Exit ask before dropping them.

## v0.86.6 (2026-10-29)

**Keyboard shortcuts for menus and playback, reverse playback starts at once**

### Added
- **The menu entries have keyboard shortcuts.** New, Open, Save, Save as,
  Exit, Settings and Keyboard Shortcuts use the standard keys of the
  desktop (for example Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S, Ctrl+Q, F1).
  The menus and their entries can be opened with Alt and the underlined
  letter.
- **Playback keys as in other video editors:** Space starts and stops like
  the play button, L starts playback and then speeds it up, J slows it down
  and on into reverse, K stops. Ctrl+G opens the time warp dialog, Del
  deletes the selected cut while the cut list has the focus.
- **The keyboard shortcuts dialog lists every key**, with the key names of
  the desktop and the language in use.

### Changed
- **j and k no longer step single frames.** They are now playback keys; the
  arrow keys and B/F step frames as before.

### Fixed
- **Reverse playback of MPEG-2 starts at once.** With a separate audio
  file, J took seconds to start reversing, the later in the recording the
  longer (over 12 s near the end of a 30-minute recording). The audio track
  is now switched off while playing backwards and comes back when playback
  goes forward again.
- **Play after a reverse run to the start of the video plays normally.**
  It ran backwards, at double speed and without sound, while the speed
  display said 1×.
- **The navigation keys work after a click into a list.** With the focus in
  the cut list (or the video, audio, subtitle or stream-point list), I, P,
  B, F, J, K, L, G and [ ] searched the list instead of moving in the video.

## v0.86.5 (2026-10-25)

**New logo**

### Changed
- **TTCut-ng has a new logo:** a curved film strip with scissors, and Tux
  in the last frame. The small sizes (16-32 px) use a simplified, bolder
  drawing so the icon stays readable in the title bar and the task bar.
- **The logo is the window icon and appears in the About dialog.** The
  About dialog shows it above the text and is taller for that.
- **The package installs the icon into the hicolor icon theme** (PNG
  16-512 px plus a scalable SVG) instead of `/usr/share/pixmaps`.
  Installing it removes the old `/usr/share/pixmaps/ttcut-ng.png`.
- **The credits name all Tux authors.** CREDITS.md, the README and
  `debian/copyright` name Larry Ewing, Simon Budig and Garrett LeSage.

## v0.86.2 (2026-10-18)

**Bugfix release: a more responsive slider and mouse wheel on UHD material, cancelling an open works, a hang on MPEG-2 field pictures is gone**

### Fixed
- **Slider and mouse wheel are more responsive on UHD material.** Dragging
  the slider showed no picture until it rested, holding the mouse in the
  slider groove neither, a click took about a second with the window frozen,
  and five quick wheel notches over the current frame froze it for six
  seconds. Dragging and holding now show a picture about every 0.2 s on UHD,
  and turning the wheel reaches its target after 2-2.5 s instead of 10-12 s.
  For clicks and the wheel to be fast as well, switch on **"Snap slider and
  mouse wheel to I-frames only"** (Settings → Navigation, off by default):
  then a click shows its picture after about 0.2 s on UHD, 0.1 s on 4K and
  0.05 s on HD, and every wheel notch goes to an I-frame just as fast.
  Without it, a click on UHD still takes about a second, because the exact
  frame has to be decoded.
- **The slider reaches the end of the video again.** With I-frame snapping
  on, the End key on the slider, a click behind the last I-frame and a wheel
  notch past it did nothing; the slider jumped back. They now go to the last
  I-frame.
- **Going to the last frame of an MPEG-2 video with field pictures no longer
  hangs the program.** The End key on such a video never came back.
- **Cancelling the open of an H.264/H.265 video cancels it.** The open ran to
  its end and the video appeared anyway.
- **Cancelling a video open or a project load no longer crashes.**
- **An AC3 track with signal loss is read to its end.** Behind a broken
  frame the track could end early: a DVB recording of 61:30 was listed with
  10:53 of audio. At the very end of a track a cut-off header could add a
  phantom frame.
- **The preview reports when it cannot start.** When the H.264/H.265 Smart
  Cut engine could not be set up (for example an unreadable file), the
  preview ended without a clip and without a message. It now shows the
  error.
- **A logo area that cannot be used is reported.** An area that was too
  small, or a saved area from a video of another size, still said "Logo
  profile created", and the search then did nothing. It now says that no
  profile was created.
- **SRT files with a UTF-8 BOM read correctly.** The first subtitle could be
  dropped and a false "missing subtitle" warning appeared.
- **Opening files no longer leaks memory** (open tasks, audio and subtitle
  streams, the item of a failed or cancelled video open).

### Changed
- **The setting "Snap to I-frames only while dragging" is now "Snap slider
  and mouse wheel to I-frames only"** (Settings → Navigation). It now also
  applies to the mouse wheel over the current frame. With it off, every
  wheel notch shows the exact frame at once on material that decodes
  quickly, as before.

### Known issue
- **On KDE Plasma with plasma-integration 6.7.4, closing a message box can
  crash the program** once a file dialog has been open — including the
  "Save changes before closing?" question at exit, before anything is
  saved. This is KDE bug 523039, fixed in plasma-integration 6.7.5, and
  affects other Qt programs too. Until that update: save with Ctrl+S before
  quitting.

## v0.86.1 (2026-10-14)

**Bugfix release: a recording with one unreadable picture can be cut again; runs without a window leave the settings alone**

### Fixed
- **A recording with one unreadable picture can be cut again (H.264/H.265).**
  When a transmission error destroys the start code in front of a picture's
  data, the picture is left as a delimiter without data. TTCut-ng counted it
  as a picture in one place and not in another and then refused every cut of
  the whole recording ("display-order map unavailable or misaligned"). Both
  places count alike now. `ttcut-demux` reports the lost picture in the
  `.info` as before.
- **A run without a window no longer changes your settings.** `--auto-cut`
  and `--screenshots` saved on exit like a normal session: one test cut
  left the main window un-maximized at the next start, switched the encoder
  codec, replaced the cut and output directories and the recent files, and
  stored an encode/copy cost ratio about 140 times too high, which skews the
  progress display at the start of the next H.264 cut. Such a run now reads
  your settings as before and writes into a temporary copy that is deleted at
  its end.
- **A project name typed without extension was saved under two names.** The
  first save wrote the file as typed, while the title and the remembered
  name already carried `.ttcut`; the next save then wrote a second file.
  The file is now written under the name with its extension from the start.
  Measured with Qt's own file dialog; a desktop file dialog that appends the
  extension itself never showed it.
- **"Set cut-in" and "Set cut-out" on a marker, and the keys `[` and `]`,
  obey the cut-point rule.** With the encoder mode switched off only certain
  frames are cut points and the two buttons are disabled elsewhere, but the
  marker menu and the keys set the cut point anyway, and the cut reached the
  cut list. They now do nothing where the button is disabled. With the
  encoder mode on (the default) every frame is a cut point and nothing
  changes.
- **The quick-jump window frees its thumbnail workers.** Every page turn,
  resize and interval change left one worker object behind, and closing the
  window freed none of them (measured: 2 after opening, 7 after three page
  turns, still 7 after closing). Each worker now deletes itself when it has
  finished or was aborted. A worker that was replaced before it had started
  is aborted as well; before, it decoded its whole page for nothing.
- **Duplicating cuts of two videos no longer ends the program.** With cut
  rows of two videos selected, "Duplicate" put every copy on the current
  video. A range that video does not have was refused by an error nobody
  handled and the program ended; a range that fits landed on the wrong
  video. Every copy now goes to the video of its own row.
- **`ttcut-demux` looks for `ttcut-ocr-glyphs` in `PATH`.** A copy of the
  script without the helper next to it fell back to a fixed path of the
  author's source tree. It now takes the helper next to the script, else the
  one in `PATH`. The installed package was not affected.

### Changed
- **An unknown command-line option ends the program at once.** `ttcut-ng`
  prints "Unknown option" and exits with code 1 before it loads anything;
  before, the main window opened anyway.

## v0.86.0 (2026-10-11)

**Audio sits on the picture after demuxing; abrupt stops and holes in the sound can be repaired; many fixes from the audit runs**

### Added
- **A hole in the sound can be filled from a second audio track.** The
  anomaly scan reports short holes in the AC3 track ("Loch im Ton"); such a
  marker now offers "Repair..." when the video has another two-channel
  48 kHz track (MP2 or AC3 2.0). The dialog finds the hole, where the same
  sound lies in the donor track and how loud it must be; the only thing to
  choose is the donor track. In a 5.1 track the centre is filled from the
  donor's mid, in a stereo track left from left and right from right, with
  2 ms cross-fades; all other channels stay untouched. The dialog shows how
  well the donor matches at that place and says so when the fill would gain
  little. Measured on the two holes of one recording (17 ms each): the
  program finds the same hole, shift and level as the reference measurement
  to 3 samples. The repair is stored in the project file; when its donor
  track is removed it is disabled, not dropped.

### Fixed
- **`ttcut-demux`: the name of a recording is no longer read as program
  text.** For MPEG-2 video the tool counts the null bytes at the end of the
  demuxed video file with a short Python program, and it pasted the file's
  path into that program's source. A name with an apostrophe or a backslash
  made the count fail silently (the null bytes then stayed in the file), and
  a crafted name was run as code — a recording's name comes from the
  programme title. The path is now handed over as an argument.
- **A planned audio repair stays with its track when another track of the
  project cannot be opened.** A project remembers each repair under the
  position of its audio track. When a track in front of it was missing at
  load time, the tracks behind moved up and the repair pointed at the next
  track: the repaired track was cut without its repair, and the repair was
  applied to the track behind it — or the cut failed when that track had
  fewer channels. Saving the project then stored the repair under the wrong
  track. The repair now follows its own track.
- **Audio sits on the picture again after demuxing.** In the cut MKV the
  sound was off the picture compared with the original recording — measured
  end to end (original TS → `ttcut-demux` → cut → MKV): +100 to +464 ms on
  "Das Erste HD" (H.264), +128 ms on DF1 HD (H.264 PAFF), +268 ms on an
  H.265 UHD recording, −72 to −96 ms on MPEG-2 SD, and on a recording with
  heavy signal loss (The Rookie 07x12, 500 s lost) up to 19 seconds behind
  the damage. Three causes, one remedy: `ttcut-demux` now places every audio
  frame on the picture its own timestamp names — read from the original TS,
  against the picture TTCut-ng shows as frame 0, from the first frame to the
  last and through every damage zone. Audio frames without a picture are
  dropped, missing ones become silence; frames are copied, never re-encoded.
  This replaces the head trim, the disturbance-zone balance and the end
  padding. Measured on 15 recordings (`tools/diag/gate_av_sync_real.sh`;
  the first 250 MB of each, the three recordings in several files whole):
  every track within one audio frame of the picture throughout the part
  checked, and within half a frame in the cut MKV on the 14 TTCut-ng can
  cut. **Recordings must be demuxed again** — existing elementary streams
  keep their offset.
  - `.info`: new per-track key `audio_N_start_offset_ms` (the remainder
    below one audio frame); TTCut-ng adds it to the track's delay when
    cutting and for the drift column. The delay field and the project file
    keep showing your own value. `first_video_pts` is the PTS of frame 0,
    `video_duration_ms` counts the pictures TTCut-ng shows (H.264 PAFF
    recordings were reported at twice their length and padded with as much
    silence).
  - A recording in several files, a timestamp wrap between them and
    interlaced MPEG-2 across a signal loss are covered by the same rule
    (Remington Steele 03x15: about 150 ms off at the seam before, now −6 to
    +2 ms).
  - `ttcut-demux` needs the `ttcut-audiofix` of the same version (new
    assemble mode `-p`) and stops at once with a message when an older one
    is on the PATH.
  - Subtitle export: times are relative to the same frame 0 (not
    re-measured).
  - Gates: `demux_slotplan`, `demux_slot_e2e`, `audiofix_assemble`,
    `esinfo`; measurement tools `tools/diag/av_chain_check.py` and
    `tools/diag/av_track_audit.py`.
- **Closing a marker's context menu without choosing no longer opens the
  audio repair dialog.** It did so on every marker, also on a hand-placed
  one: an empty choice was taken for "Repair…". Gate:
  `marker_delete_repair`.
- **The marker for damaged audio data names the track by its file and is
  called "Audio data error"** (German „Ton-Datenfehler", formerly
  „Tonstörungen"). It gave a track number counted in `.info` order, while
  the audio list sorts AC3 first and can be reordered — "track 2" pointed at
  the MP2 row when the damage was in the AC3 track; it now carries the file
  name the list shows. The new name no longer promises an audible defect:
  the marker stands for removed junk bytes or a frame with a bad checksum,
  and such a frame can decode without any difference (measured on one
  recording). Markers in saved projects keep their old text. Gate:
  `audio_corruption_marker`.
- **Log line of the anomaly scan** printed "98.8%% null"; one percent sign
  now.
- **ttcut-demux no longer reports "junk removed" where nothing was
  removed.** For a track whose only finding was a frame with a bad checksum
  the log said "junk removed (N bytes) at video frame(s) X" — the frame at X
  stays untouched, and N was the size of the partial frames at the recording
  edges. The log now has one line per kind: "junk removed (N bytes) at …"
  with the bytes removed there, "bad checksum, frame(s) left untouched, at
  …", and an info line for the edge frames. The `.info` and the demuxed
  files are unchanged (compared byte for byte on one recording). Gate:
  `audiofix_log_text`.
- **Repaired and layout-converted AC3 frames no longer stand out.** A frame
  that TTCut-ng re-encodes (audio repair, channel layout normalisation) was
  louder than its stream-copied neighbours — by 8 dB on players that apply
  the dialogue level, by 1–2 dB in mpv and in the preview — and its audio
  sat 5 ms late, with a short dip at the start of the range and fades in the
  wrong place. Re-encoded frames now carry the source's header fields, keep
  their level and sit sample-accurate. Gate: `ac3_reencode`.
- **AC3 header repair in ttcut-demux decides on the whole track.** The test
  that keeps valid stereo tracks from being "repaired" decoded only the
  first two seconds, so wrong headers that start later stayed. The track is
  now decoded completely, and the repaired copy as well: it replaces the
  track only when it decodes with fewer errors. A failing `ttcut-ac3fix` no
  longer ends the demux run without a message.
- **ttcut-ac3fix keeps every byte.** A run with an output file dropped all
  bytes that belonged to no frame, unreported, before the audio sanitizer
  could report them; the output is now the input with only the patched
  header bits changed. Foreign bytes in mid-file are reported, a 44.1 kHz or
  E-AC3 track is named as unsupported instead of being read as a few chance
  frames, and using the input as output is refused instead of emptying the
  file. Gate: `ac3fix_contract`.
- **Audio-change marker "5.1 → 5.1" is gone.** A broadcaster switching from
  5.1 to stereo drops the LFE channel two frames before the others; that
  gave a marker labelled "Audio 5.1 → 5.1" and a second one three frames
  later. A transition shorter than 5 AC3 frames is now one marker, labelled
  with the layouts before and after ("Audio 5.1 → 2.0") and placed where
  the transition starts. Layouts are named by main channels and LFE (5.0,
  4.1, 2.1 were mislabelled). Gate: `audio_es_input`.
- **ttcut-quality-check finds A/V offsets in every segment.** It measured
  only the start of the first segment: an offset of 200 ms from the second
  segment on was reported as +0 ms PASS. Audio without a clear correlation
  (a steady tone, silence) is now "not measurable" instead of a pass.
- **ttcut-quality-check reads your defect-region settings** and names the
  config file only when a value came from it; correct 23.976/29.97/59.94 fps
  cuts no longer fail the timestamp test; the reference is built once, next
  to the cut instead of in `/tmp`. The package now recommends `mkvtoolnix`.
  Gate: `quality_check`.
- **Subtitle glyph repair: the right line.** A line starting with Ö, Ä or Ü
  or an empty OCR line shifted the pairing of subtitle lines and bitmap
  lines, so a music note could be put on the wrong line or missed (10 of
  1035 subtitles of a measured episode). Gate: `ocr_glyphs_selftest`.
- **ttcut-demux says when the glyph repair cannot run.** Without Pillow
  (`python3-pil`) the repair was skipped silently; it now warns.
- **VDR example script** (`tools/vdr-demux-example.sh`): it stopped at once
  whenever `ttcut-demux` was installed, pointed to a TTCut-ng path that no
  longer exists, and a second recording with the same name overwrote the
  first one's files - it now gets its recording date appended. Gate:
  `vdr_example_names`.
- **A new cut shows up at once in the bar above the video slider.** The bar
  kept the old cuts until the slider was moved. Gate: `navigator_refresh`.
- **"Create log file" off means no log file.** TTCut-ng still moved the
  earlier sessions one generation on and wrote the first lines of every
  start before it read the setting. Gates: `log_file_off`, `log_app_file_off`.
- **libav errors reach the log.** While the player was running, every libav
  message - TTCut-ng's own decoders and encoders included - went to the player
  and came back as "Playback error", and the "log libav" switch had no
  effect. Errors are now always logged, everything below them with the
  switch. Gates: `log_levels`, `log_libav_mpv`.
- **The log rotation no longer loses sessions.** Without the `gzip` program
  it left a `.uncompressed` file behind and from the second start on deleted
  the previous session. The compression now runs inside TTCut-ng. Gate:
  `log_rotation`.
- **Cut subtitles no longer repeat the last subtitle.** When a kept part
  started after the last subtitle, the cut wrote that subtitle again - with
  its end before its start and a text from a part that had been cut away.
  Gate: `subtitle_core`.
- **SRT files from other sources are read completely.** Timing lines with
  a dot, a one-digit hour or position fields no longer turn into subtitles
  at 00:00:00, files mixing Windows and Unix line ends keep all subtitles,
  subtitles out of time order are sorted, and overlapping subtitles are
  shown together in the picture. Gate: `subtitle_core`.
- **Quick-jump thumbnails of MPEG-2 videos show the right picture.** Each
  thumbnail was the picture after its position. Gate:
  `mpeg2_decoder_contract`.
- **MPEG-2: the right picture in a GOP without its own sequence header.**
  The decoder started at the previous sequence header and stopped at the
  previous GOP's I picture, so every picture of such a GOP - shown,
  searched or re-encoded at a cut - came from the GOP before. Broadcast
  recordings repeat the header almost always. Gate: `mpeg2_decoder_contract`.
- **H.264 without a .info file is cut at the right frame rate.** A raw
  H.264 elementary stream without its .info file was opened at twice its
  frame rate (progressive and MBAFF): the video of the cut ran at double
  speed and the audio came from the wrong part of the recording. The frame
  rate now comes from the timing in the stream itself; a stream without it
  opens at 25 fps with a warning instead of 1.2 million fps. A .info file
  without a frame rate line no longer forces 25 fps.
  Gates: `h26x_framerate`, `framerate_assumed`, `framerate_hint`.
- **ttcut-demux: 29.97i PAFF recordings get their frame rate.** The field
  rate was halved only when it was twice 25 (a fixed default, not a
  measurement); the check now compares against the frame rate of the
  recording. 25i recordings are unchanged. Gate: `demux_framerate`.
- **The cut-out preview of H.264/H.265 with open GOPs starts where it
  should.** Its start was meant to move back to the preceding IDR frame, but
  took any key frame (H.264 recovery point, HEVC CRA) and searched in decode
  order, so it often landed a few frames later - e.g. 7 on a DVB recording -
  and for a cut of only a few frames the window started behind its own end.
  It now moves back to a real IDR frame only; recordings without IDR frames
  keep the plain start. Gate: `h26x_idr_before`.
- **Audio at 44.1 kHz stays in sync across cuts.** The length of an MPEG
  audio or AC3 frame was taken from its byte size, which at 44.1 kHz varies
  with the padding bit; the first frame's value, which the cut plan works
  with, was 26.083 instead of 26.122 ms. Every kept segment then lost about
  20 ms of audio - 0.2 s after ten cuts - while the drift column showed
  almost none. The frame length now comes from its sample count. 48 kHz
  (DVB) is unchanged. Gate: `audio_es_input`.
- **MPEG-2 audio at 16/22.05/24 kHz (Layer I/II) opens.** Its frames were
  parsed at half their length, so the file was refused as unsupported.
- **One broken MPEG audio frame header no longer hides the rest of the
  track.** The header list ended at the first unreadable header, so e.g.
  the audio list showed 2:00 for a 10-minute track; it now skips the header
  and goes on, as for AC3.
- **Silence and audio-change markers sit on the right frame.** They
  ignored the extra (doubled) frames of the video - one frame early per
  extra frame before them - and audio-change markers assumed 48 kHz AC3,
  which put them 48.8 s early at 10:00 of a 44.1 kHz track. They now map
  the audio time to the frame the same way the audio anomaly markers do.
  Gate: `audio_es_input`.
- **Only readable audio files are offered.** The open dialog listed AAC,
  E-AC3 and DTS files and the automatic search next to a video picked up
  `.aac` files, which were then refused as "Unsupported audio type". Both
  now offer MPEG audio (`.mpa`, `.mp2`, `.mp3`) and AC3 (`.ac3`) only;
  `.mp3` is now found next to a video as well.
- **A planned audio repair works when a cut edge or a preview window runs
  through it.** The repair had to lie inside one cut segment: otherwise the
  cut failed, and the preview of that edge came without audio, with the
  reason only in the log. Now the part inside the kept audio is repaired;
  only a repair reaching into two segments with different channel layouts
  is still refused. Gates: `repair_window_edge`, `audiorepair_cut`.
- **Audio repairs work in a recording whose AC3 bit rate changes.** The
  replacement frames were encoded at the bit rate of the file's first
  frame, so a repair in a part with another bit rate - e.g. a 5.1 film at
  384 kbit/s after a stereo stretch at 192 kbit/s - could not be built and
  failed the cut. They now use the bit rate of the frames they replace.
  Gate: `audiorepair`.
- **The repair dialog refuses a repair the cut could not apply.** OK used
  to accept any range and channel set; a range across a change of channel
  layout or bit rate, a channel the track does not have (the default
  centre + LFE on a stereo track) or no channel at all failed only the cut.
  The dialog now builds the repair once and says what is wrong while the
  range can still be changed. Gate: `repairdialog_model`.
- **Deleting an audio anomaly marker no longer leaves an invisible repair.**
  The planned repair stayed in the project and was applied to every cut,
  with no marker left to see or remove it. Deleting a marker with a planned
  repair (or all markers) now asks, and removes the repair along with it.
  Gate: `marker_delete_repair`.
- **Audio anomaly markers sit on the right frame behind runs of doubled
  frames.** Behind three or more extra frames in a row a marker landed up to
  three frames early. Gate: `anomalyscan`.
- **The cut preview shows only what the cut keeps.** When a cut was shorter
  than half the preview length, its preview windows ran on into the material
  behind the cut - cut-away frames and the next cut - and the preview list
  showed the whole recording as the clip's time span (e.g. every transition
  of a 12-second test as "00:00:00 - 00:00:11" with a 25-second preview).
  The windows now stay inside their cut. The list shows the cuts a clip
  joins - cut-in of the first to cut-out of the second, as in the cut list -
  and the tooltip of each entry says how much the clip plays before the
  cut-out and after the cut-in ("Pre-roll 2.4 s · Post-roll 4.0 s"); both
  follow a burst shift or aspect jump. Gates: `preview_window_in_cut`,
  `preview_clip_index`.
- **The cut preview's aspect jump no longer closes TTCut-ng.** Jumping the
  cut-in or cut-out to the first picture of the cut's main aspect ratio could
  land outside the short preview window; the rebuilt clip then had its start
  after its end, the MPEG-2 cut failed and the unhandled error ended the
  program. The window now moves with the edge, and a failed rebuild shows a
  warning. Gate: `preview_clip_index`.
- **Previewing a cut with its neighbours shows the hints of the right
  transition.** The burst and aspect hints, the burst shift, the aspect jump
  and the clip rebuild all worked one transition off whenever the preview
  left out the first clip - the usual case of previewing one cut in the
  middle. Gate: `preview_clip_index`.
- **A rebuilt preview clip is really replaced.** An MPEG-2 clip without audio
  kept the old clip on screen after a burst shift or aspect jump, and the
  subtitles of a rebuilt clip still followed the old cut edge. Gate:
  `preview_clip_index`.
- **The drift column is right after previewing some of the cuts.** A preview
  of selected cuts wrote its values into the first rows of the list and
  added them up from the first previewed cut; every row now shows its value
  over all cuts of the project. Gate: `preview_drift_rows`.
- **Subtitle languages, delays and order survive saving and reopening a
  project.** Every subtitle found next to the video or added by hand was saved
  with the same position, so on reopening one subtitle got the language and
  delay of another, the others lost theirs, and a changed order was lost.
  Projects saved before the fix are read in file order. Gate: `track_persist`.
- **Audio languages from the `.info` file are used.** When a recording was
  opened directly, the languages that `ttcut-demux` writes into the `.info`
  file were ignored and the language always came from the file name. Gate:
  `track_persist`.
- **Adding an audio file by hand checks the length of that file.** The
  "Length Mismatch" warning compared the video with the track that was loaded
  before, so a wrong file went unnoticed and a correct one could raise a
  warning about another track. Gate: `track_gui`.
- **The subtitle shown on the still frame follows the first subtitle track.**
  After moving or deleting subtitle tracks the still frame kept showing the
  old track, even one that was no longer in the list. Gate: `track_gui`.
- **Track languages from file names match the language list.** A file named
  `*_ger.ac3` now gets `deu`, so it matches the language preference; a code
  the list does not know (for example `mul`) is shown as it is instead of
  "und". Gate: `track_language`.
- **A project whose video file is missing is reported and leaves nothing
  behind.** The load failed silently: the window showed the project's cuts,
  counted as modified and asked to save on closing. It now says "Project Not
  Loaded" with the reason and returns to an empty window. Gate:
  `project_missing_video`.
- **MPEG-2 at 23.976, 29.97, 50, 59.94 and 60 fps is cut at the right speed.**
  Only 24, 25 and 30 fps were recognised; everything else was treated as
  25 fps, so a 720p50 recording came out at half speed with its audio cut from
  the wrong place, and times in the GUI were off by the same factor. Gates:
  `mpeg2_framerate`, `mpeg2_framerate_cut`.
- **MKV output at 29.97, 59.94 and 23.976 fps stays in sync.** The video
  timestamps were built from a frame duration rounded to whole milliseconds:
  29.97 fps video ran 1.1 % short of the audio (0.66 s per minute), 23.976 fps
  0.7 % long. 25 and 50 fps (DVB PAL) were never affected. Gate:
  `mkv_framerate`.
- **The MPG target chosen for MPEG-2 output reaches mplex.** Every MPG was
  written as "DVD with NAV sectors" whatever the cut dialog said. Gate:
  `mplex_target`.
- **A cut no longer produces an MKV or MKA that is missing a track.** An
  audio or subtitle file the muxer could not open was skipped silently and the
  cut reported success; the cut now fails and names the file. Preview clips
  and playback still go ahead without the track and log it. Gate:
  `mkvmux_inputs`.
- **A file named `chapters.txt` in the output directory survives a cut with
  chapters.** The chapter file was written under that fixed name and deleted
  after the mux. Gate: `chapter_file`.
- **The mplex batch script is a shell script and holds only MPEG-2 cuts.** Its
  `#!/bin/sh` line was the second line, and every H.264/H.265 cut of the session
  added an mplex line for its MKV. Gate: `mux_script`.
- **A preview clip whose mux fails is reported instead of shown.** The preview
  announced the clip and the player loaded a file that was never written; the
  preview now ends with the reason, and rebuilding a single clip shows a
  warning and keeps the previous clip. Gates: `previewcut_muxfail`,
  `previewcut_muxfail_mpeg2`, `preview_clip_*`.
- **Audio-only MKA output.** A cut in which a track fails no longer writes a
  short MKA (like the video cuts, it stops and keeps the finished tracks); the
  cut track files are deleted after the mux only when "delete ES after
  muxing" is on (they were always deleted); the tracks are interleaved in the
  file instead of written one after the other; and the mux stage reports
  progress. Gates: `partial_track`, `mka_interleave`.
- **`--auto-cut` reports failure in its exit code.** It exited 0 even when
  the cut failed, the project did not load or held no cuts; it now exits 0
  only for a completed cut and 1 otherwise, and logs "Auto-cut: cut complete"
  or the reason. A project whose video file is missing no longer leaves the
  run waiting forever on a hidden "Save changes?" dialog. Gate:
  `autocut_exit`.
- **A project with two videos that cannot be cut together no longer loads.**
  Cuts from a project file skipped the check the cut list applies (same
  codec, frame rate, audio tracks); a hand-written project with an MPEG-2 and
  an H.264 video loaded, and the cut sent the H.264 part through the MPEG-2
  path, leaving an incomplete file. The project is now refused with the
  reason. Gate: `project_incompatible`.
- **H.264 Smart Cut: a damaged slice header right after a seam no longer
  hangs the cut.** The first access units copied after a re-encoded stretch
  get their memory-management commands removed; a slice header that ended
  inside that list (damaged DVB data) kept the parser looping forever. It now
  stops at the end of the data and leaves such a slice unchanged. The same
  guard protects the header rewrite of the re-encoded pictures. Gate:
  `h264_truncated_slice`.
- **H.264: the frame index and the MKV muxer read every SPS correctly.**
  Both took `frame_mbs_only_flag` and the `frame_num` width from the raw SPS
  bytes; an emulation-prevention byte early in the SPS shifted the fields
  behind it, so a field-coded stream could be treated as frame-coded. Only
  SPS with large `poc_type 1` offsets are affected - none of the measured
  recordings. Gate: `sps_basics_epb`.
- **H.264 Smart Cut on CAVLC sources: the frames after a seam are no longer
  damaged.** The memory-management commands of the first copied access units
  are removed after each seam; for CAVLC-coded slices this shifted the slice
  data by up to seven bits, so their first macroblocks decoded as garbage.
  CABAC material (most DVB H.264) was not affected. Gate:
  `h264_mmco_neutralize`.
- **H.264: an SPS that ends early is no longer read as field-coded.** The
  missing `frame_mbs_only_flag` counted as 0, which made a progressive stream
  look like a field stream. It now stays unknown.

### Changed
- **An abrupt stop of the sound can be repaired by a fade-out.** The anomaly
  marker "sound stops abruptly" offers "Repair…" again: all channels fade
  out before the stop (20 ms, adjustable from 10 to 100), stay silent across
  it and return within 5 ms. The program looks for the stop itself; the end
  of the fade-out can be moved in steps of 1 ms. The scan now tells such a
  stop from a short hole ("hole in the sound"), for which no repair is
  offered yet. A repair with a method this version does not know is
  disabled on load. Gates: `audiorepair`, `repairdialog_model`,
  `audiorepair_persist`, `audiorepair_cut`, `anomalyscan`.
- **A cut says what became of the planned audio repairs.** The completion
  box and the log carry one line per audio track with repairs: how many
  were applied, how many frames were replaced, how many were not applied
  because they lie outside the cut or are disabled. Until now an applied
  repair showed only in the cut not failing. In the repair dialog the
  accepting button reads "Plan repair" ("Vormerken") instead of "OK":
  accepting changes nothing yet, the repair is noted for the cut. Gates:
  `audiorepair_cut`, `repairdialog_model`.
- **The audio anomaly scan looks for short defects.** A finding of the LFE
  search longer than about half a second is dropped — measured on two
  recordings, these were deep tones, an explosion and a shot, not defects.
  A second search reports places where the sound of all channels stops
  abruptly: a click at a hard cut (a drop of 30 dB that lasts), or a short
  deep hole (the sound is back within 32 ms; reported from 45 dB — the
  shallower holes measured were not heard). Both give "Audio anomaly"
  markers; they are hints where to listen, not verdicts — on the reference
  recording three of four markers are confirmed defects, the fourth lies in
  an ad break and was not judged. A repair is offered for an LFE marker
  only: muting with a short fade ends as hard as an abrupt stop itself (no
  difference heard between original and repaired), so a stop marker stays a
  hint. "Repair…" jumps to the marker's frame before the dialog opens; the
  dialog's "Go to frame" button is gone. The project file stores the kind
  of an anomaly marker
  (`<AnomalyKind>`) and the channels of its frames (`<AudioChannels>`).
  Gates: `anomalyscan`, `repairdialog_model`, `audiorepair_persist`,
  `marker_delete_repair`; a real recording is checked with
  `tools/diag/gate_anomaly_real.sh`.
- **H.264 cuts report re-encoded frames that could not be adjusted to the
  source stream.** Such a frame used to stay in the result silently and could
  decode with artefacts. After the cut a dialog lists the frames with their
  source position and time, offers *Keep result* or *Discard*, and copies the
  list to the clipboard on request; the log names every frame. `--auto-cut`
  logs and keeps. Gate: `unrewritten_frames`.
- **Clearer log lines.** An error that TTCut-ng catches and reports is logged
  as `[error]` instead of an untagged fatal line; a real fatal line carries
  `[fatal]` and also goes to the console. TTCut-ng's own debug lines name
  their source file and line instead of `[qt]`. Gates: `log_levels`,
  `log_qdebug_context`.
- **Building needs `zlib1g-dev`** (log rotation).
- **Project files no longer carry `<Marker>` blocks.** The old marker list
  behind them has had no display since the marker tab was removed; manual
  and VDR marks are stream points. Older projects with `<Marker>` still
  load, the blocks are skipped. Gate: `project_marker_dropped`.

## v0.85.0 (2026-09-22)

**Aspect changes at cut edges, a pinnable playback layout, preview audio through the cut's own chain**

### Added
- **Playback: the audio channel layout can be pinned.** An AC3 track that
  switches its channel mode inside the recording (5.1 ↔ 2.0, common in DVB)
  makes mpv close and reopen the audio output at every switch - measured on
  PipeWire: three openings for two switches. Playback reads the source audio, so
  the switch reaches it unchanged; the finished MKV is unaffected, because the
  cut normalises the channel mode. The new setting *Channel layout during
  playback* (Audio tab) offers `Original` - which changes nothing and stays the
  default - and `5.1`, which pins the output for AC3 tracks so no switch occurs;
  stereo material then occupies the front channels unchanged. Tracks that are
  stereo by definition are never pinned. Affects playback only, never the cut.
  Gate: `mpv_channels`.
- **MPEG-2: aspect ratio changes at cut edges are flagged and can be fixed
  frame-exactly.** A cut that starts on the last 4:3 picture before a 16:9
  programme produced an MKV whose whole video track was marked 4:3 - the
  muxer takes the display aspect from the first sequence header, so the
  programme played squeezed. The cut list shows `Aspect start` /
  `Aspect end` with the change frame and the distance, the warning before
  the cut lists it next to audio bursts, and the preview offers a button
  that moves the edge to the first (last) picture of the cut's majority
  aspect. Gates: `aspect_window`, `aspect_hint`, `aspect_autocut`.

### Fixed
- **The preview clip rebuilt after moving a cut edge sounded different from the
  one it replaced.** Moving an edge (audio-burst shift, aspect jump) rebuilds
  that clip, and the rebuild cut its audio without grid snapping, without AC3
  channel-mode normalisation and without the track delay - so it could carry a
  channel-mode switch the original preview did not, and sat at a different
  offset when a delay was set. Both preview paths now cut audio through the
  same code as every final cut. Clips of unaffected recordings are unchanged
  (byte-identical on progressive, MBAFF, PAFF and HEVC material). Gates:
  `preview_clip_h264`, `preview_clip_mpeg2`.
- **ttcut-demux: no subtitle SRT when ccextractor crashes on the stream.**
  ccextractor 0.96.6 segfaults on some DVB subtitle streams, and the run
  then kept the bitmap track only. The OCR stage now retries from a
  subtitle stream re-encoded with ffmpeg's dvbsub encoder when the direct
  run fails; recordings whose direct run works are untouched. The glyph
  repair reads the same file as the OCR, so both ccextractor clocks stay
  together.
- **`--auto-cut` ignored the requested output path.** It passed only the
  base name on, so the codec's default muxer ran (mplex for MPEG-2 on a
  fresh configuration), the intermediate stream had no extension and the
  `.mpg` went to the home directory. The extension of the path now picks
  the container (`.mkv`, or `.mpg` for MPEG-2) and the result lands where
  it was asked for; H.264/H.265 output is packet-identical to before
  (`gate_cut_identity.sh`). The gate runner also gives every gate its own
  `HOME`, so harnesses that mux with mplex no longer write into the real
  home directory.

### Changed
- **The audio-burst dialog before the cut is now one "Cut Warnings" dialog**
  for bursts and aspect changes. Its burst part is checked per cut; before,
  a first cut without audio skipped the burst check for the whole list.

## v0.84.0 (2026-09-14)

**Cut ranges are validated, six audit runs, three new code maps**

### Fixed
- **Cancelling the equal-frame search now takes effect during the frame
  being decoded, not only between frames.** The search decode kept the
  unbounded skip loop its sibling lost in v0.82.5 and the search task
  never handed its abort flag to the decoder. The directed searches
  (black frame, scene change, logo) get the same treatment: their
  sub-decoders now see the cancel inside a running decode instead of
  after the current batch. Gates: `tools/diag/test_decode_cancel_yuv`,
  `tools/diag/test_search_cancel`.
- **A fresh configuration cut MPEG-2 to MKV although the MPEG-2 muxer
  default is mplex.** The transient output container was initialised from
  the legacy global `OutputContainer` key instead of the codec's muxer
  default, and the codec setter only re-syncs it when the codec changes;
  `--auto-cut` had no way around it, the cut dialog showed MKV
  preselected. Gate: `tools/diag/test_container_sync`.

- **A cut range is now checked before it enters the cut list.** Nothing on
  the path from a gesture to the engines looked at one: `TTAVItem::checkCut`
  had its only test commented out, so an inverted or negative range was
  accepted and reported a plausible length (the length is an absolute
  difference). Both write paths validate now - appending refuses with a
  message, changing an existing range refuses silently because its callers
  are Qt slots. The one route that never passes a navigator, a project file,
  skips a bad range with a warning instead of aborting the load. Gate:
  `tools/diag/test_cut_range_check`.
- **The compatibility check between two videos never compared them.** Its
  MPEG-2 half read both sides of every comparison from the same stream at
  the same position, so the aspect-ratio and picture-size tests could not
  fail. They compare the two videos now, each at its own cut positions -
  loading a second video that differs in aspect ratio or size is refused, as
  the messages always said.
- **Saving under a new name lost the save target when the dialog was
  cancelled**, and the exit dialog asked twice on Cancel while a "Save" whose
  file dialog was cancelled closed the window with the changes unsaved.
  Gates: `tools/diag/test_exit_cancel`, `_exit_discard`, `_exit_savefail`.
- **A project whose video could not be opened never finished loading** - the
  load flag stayed set for the rest of the session and blocked the automatic
  anomaly scan. Gate: `tools/diag/test_project_load_rejected`.
- **The cut list's time column ignored field pictures**, and the marker added
  by hand was labelled in German inside the English UI.

### Changed
- **The three range gestures stop at the other end of their range.** The
  cut-out still no longer moves below the cut-in, the current frame no longer
  above the cut-out (both only while a cut is selected), and the burst shift
  says so when a one-frame cut leaves it no room.
- **The cut list's AC3 format-change hint and the cut's acmod
  normalisation now use one majority rule.** They had separate
  implementations with different sampling and could disagree on a segment;
  the former file scan also mis-sampled segments shorter than 100 frames
  (it looked before the cut-in), which could normalise such a segment to
  its surroundings' layout. One header-list function serves both; no file
  scan per segment any more. Gate: `tools/diag/test_acmod_majority`.
- **German wording of the AC3 5.1 anomaly scan unified to „Tonanomalie".**
  The setting, the scan messages and the marker used three spellings for
  one feature („Tonstörung", „Ton-Anomalie", „Tonanomalie"); „Tonstörungen"
  stays reserved for the structural damage markers from `ttcut-audiofix`,
  whose text is now a translatable string (English UI: "Audio corruption").
- **Preparing H.264/H.265 playback no longer freezes the window.** The
  temp MKV for the first Play (video and audio muxed so mpv can seek) is
  now built on a worker thread behind a progress dialog that can be
  cancelled; the window stays responsive meanwhile, and a stream switch
  during the mux discards it cleanly. Gate: `tools/diag/test_playback_mux_async`.

## v0.83.0 (2026-09-05)

**Two audits, three refactors, two fixes**

### Fixed
- **The audio cut could crash when the target channel layout differed
  between cut ranges.** With AC3 layout normalisation on, a recording that
  switches between stereo and 5.1 could make one range aim for stereo and
  the next for 5.1; the encoder and resampler were set up once, from the
  first re-encoded frame, and a later range with another layout ran into a
  resampler expecting six channels. Both are now re-created whenever the
  target or the input layout changes. Gate: `tools/diag/test_audiocutter_paths`
  (run B3).
- **Playback lost the subtitles (and the "start paused" option) when the
  recording's name contained a comma.** The player hands its per-file
  options to libmpv as one comma-separated list; a subtitle path such as
  `03x11_-_Da_glaub_i,_haben_wir_..._deu.srt` was cut at the comma, the rest
  rejected as an unknown option and every option after it dropped. Each
  value now carries mpv's length prefix and is taken literally, whatever the
  name contains (comma, quote, bracket, umlaut). Gate:
  `tools/diag/test_mpv_loadfile_args`.

### Changes
- **Code audits.** A second dead-code pass (eleven unreferenced methods and
  the dead audio-cut path removed) and two structure/DRY audits with a new
  `code-audit` skill: mechanical tool findings settled, duplicated blocks
  folded into helpers, two latent errors fixed on the way (an uninitialised
  preview cut list, an uninitialised `acmod`), dead accessors removed,
  conventions written down in `docs/conventions.md`, every verdict kept in
  `docs/code-audit/verdicts.tsv`.
- **Structure.** `TTFFmpegWrapper` split into `TTAudioCutter` (audio ES cut,
  burst detection, acmod analysis) and `TTFrameIndexer` (frame index
  bundle); the H.26x video streams own their index and no longer need a
  wrapper to open (`ttProbeVideo`); the `common -> avstream` and
  `extern -> data` module edges are gone; `TTAbortableTask` carries the
  cancel flag, created-files list and abort funnel of the three pool tasks;
  `TTTrackTreeView` carries what the video, audio and subtitle lists
  shared; `TTAudioCutter::cut`, `collectFrameStats`, `walk_ac3_frames`,
  `find_video_pid`, `collect_access_units` and `detect_pts_grid` are split
  into named steps. Cut output, harness matrices and screenshots were held
  byte-identical across every step.
- **ttcut-demux.** The repeated probe, fraction, splice-gap, concat-list
  and drift blocks are helpers now; ES output byte-identical on MPEG-2,
  H.264, HEVC and VDR multi-file fixtures.
- **Packaging.** `build-package.sh` no longer copies 1.9 GB of untracked
  material into the build tree; debhelper compat 13, `Standards-Version`
  4.7, a new package version scheme (`0.83.0+git<date>.<count>.<hash>~forky`),
  desktop file without the `xcb` override.
- **Gates.** New harnesses `gate_cut_identity.sh` (five Tux projects,
  per-stream MD5 and packet lists), `gate_ac3fix.sh`, `test_audiocutter_paths`,
  `test_mpv_loadfile_args`; `ttcut-burst-probe` and the abort matrix rebuilt
  in one `diag` target.

## v0.82.6 (2026-08-30)

**Loading no longer hangs, and the audio no longer cries wolf**

### Fixed
- **Opening a video could hang the application indefinitely.** A stream whose
  last byte happens to be `0xB8` — `group_start_code` — sent the MPEG-2 header
  parser into an endless loop: it kept re-reading that byte, filling the log
  file at about 22 MB/s and growing the process by roughly one leaked header
  object per turn. Reported as "loading takes ages"; it never finished at all.
  A 678 MB recording that used to hang now loads in 0.67 seconds. The stream
  buffer's end-of-file state is no longer cleared by a partial read, and a
  header that could not be read in full is discarded instead of entering the
  list with parsed garbage.
- **Nearly every recording showed a "Tonstörungen" marker near the end.** It
  was neither a defect nor at the end: a recording is cut off mid audio frame,
  and that partial frame was reported as damage at a position derived from the
  audio timeline, landing some frames before the end of the video. `.info`
  files now carry `audio_N_corrupt_ranges` only when real damage was found, so
  the marker means something again. The byte counters (`audio_N_junk_bytes`,
  `audio_N_dropped_frames`) still account for everything removed.
- **The demux log warned three times per recording about the same non-issue.**
  A recording is also cut off mid PES packet, which ffmpeg reports as
  `PES packet size mismatch` / `Packet corrupt`. When all such reports for an
  audio track sit within two seconds of either end, one info line replaces
  them. A report further into the recording still surfaces in full, and video
  packet reports are untouched — those continue to drive the "Bildstörungen"
  markers.
- **Subtitle OCR mangled lines starting with a music note.** The glyph repair
  in `ttcut-ocr-glyphs` recognised the note only in one broadcaster's
  rendering, and where it did match, it inserted the note in front of the
  misread character instead of replacing it. Lines now come out as the bitmap
  shows them.

### Changed
- `ttcut-audiofix` reports the partial frames at the start and end of a
  recording as `edge_junk_bytes` rather than listing them as junk regions.
  They are still removed. An older `ttcut-demux` ignores the new field and
  behaves exactly as before.
- `ttcut-ac3fix` distinguishes a partial frame at the file edge from real
  trailing garbage, and now counts the bytes it discards while scanning — its
  byte figure used to be a leftover buffer count of under seven bytes
  regardless of how much was actually unusable.

## v0.82.5 (2026-08-28)

**Quick-jump dialog no longer freezes, and its thumbnails are adjustable**

### Added
- **The thumbnail height in the quick-jump dialog is now configurable**
  (Settings → Navigation → Time Jump), between 60 and 300 pixels. The default
  is 100, so the tiles are larger than before even without changing anything.
  Only the height is set: the width follows the video's aspect ratio, so
  pictures are never distorted. Larger tiles mean fewer of them per page.

### Changed
- **`ttcut-demux` reports real progress during the timestamp repair.** That
  remux is the first long step of a run and previously reported nothing while
  it worked, so a supervising script sat at 0 % for the whole phase. The fixed
  marks are also spaced by measured duration now: the bar used to jump from
  40 to 76 near the end and never walked its upper half; it now moves from the
  fourth second on and reaches 94 before the tail.

### Fixed
- **The quick-jump dialog froze the whole interface after a picture was
  selected, sometimes for minutes.** On interlaced H.264 recordings, thumbnails
  also stayed blank. The decoder was handed a frame index without the stream
  metadata that goes with it; on field-coded material it then searched for a
  frame it could never recognise and read the file to its end before giving up —
  71 seconds per attempt on a 54-minute recording, repeated for the preceding
  frame. Closing the dialog waited for that work to finish, which is what locked
  the window. The same frame now decodes in 13 ms, and a decode that does fail
  gives up in well under a second.
- **Aborting a decode now takes effect immediately** instead of only between
  frames, so closing the dialog while thumbnails are still loading no longer
  blocks the interface.

## v0.82.2 (2026-08-24)

**Disturbance-zone model for the demux gap repair**

Touches `tools/ttcut-demux` only.

### Fixed
- **A signal-loss segment boundary was counted twice.** A broadcast outage
  spanning a VDR segment split produced one video-gap row and one audio-gap
  row for the same real-world event; both fed the same repair offset, so the
  outage's duration was subtracted twice from the position where later
  repairs landed. Measured on a real recording ("03x15"): every repair after
  the splice landed 26.4 s too early, and the audio ended up a constant
  808 ms behind the picture from the splice to the end of an 82-minute
  recording — invisible in `duration_drift_ms` because the end-of-file
  padding normalizes both tracks' total length regardless of where the drift
  actually sits.
- **Fix**: gap rows across all tracks are merged into disturbance zones
  (`build_disturbance_zones`) before repair; each zone balances its own
  audio-vs-video loss once (`build_zone_edits`), so a mid-recording outage
  detected on both the video and the audio track shifts the repair position
  by that outage's duration exactly once.

### Added
- **`es_lost_ms`** in the `.info` file: picture time missing from the output
  elementary stream, summed over every detected video gap — including the
  gap across a VDR segment splice. It reports the same loss as
  `es_missing_ranges`, from the same source, so the two always agree. Above
  1000 ms it is also logged as `Material loss: N s missing at ... - picture
  jumps there, audio stays in sync`, and both `VDR_Demux.sh` and
  `tools/vdr-demux-example.sh` show it in their closing dialog.
- **`tools/diag/gate_demux_zonesync.sh`**: acceptance gate for the zone
  model, checking zone merging, balance math and the repair threshold
  against real measured gap data.
- **`tools/diag/measure_es_offset.py`**: finds a byte pattern from a
  reference audio ES at several points in a test audio ES and reports the
  time delta at each — a mid-stream sync check that end-of-file drift
  numbers cannot catch (see above).

### Changed
- `tools/vdr-demux-example.sh` no longer starts TTCut with
  `QT_QPA_PLATFORM=xcb`. The override has been unnecessary since v0.71.0,
  when the libmpv render backend made the app run on Wayland natively; xcb
  remains a fallback for a misbehaving compositor, not the default.
- `tools/diag/measure_av_sync.py` — the cross-correlation A/V sync check
  (elementary-stream audio against the original TS at sample points) now
  lives in the repository. It was the one surviving script of 42 paths that
  documentation and notes pointed at inside the temp directory, which is
  excluded from backups.

## v0.82.1 (2026-08-23)

**Gap repair rebuilt in the demux tool**

This release touches `tools/` only — the application behaves exactly as in
v0.82.0. Everything below is in `ttcut-demux`, which the package installs to
`/usr/bin`, and in the wrapper example beside it.

### Fixed
- **Gap repair no longer scales quadratically.** Each gap spawned its own
  ffmpeg call with the seek as an output option, so every call re-demuxed the
  track from the start to the cut point — measured 450 falling to 356
  segments/min as the position advanced. The surviving spans are now concat
  `inpoint`/`outpoint` entries against the source itself, assembled in one
  pass. On a recording with 6730 gaps the phase fell from roughly 18 minutes
  to 2.5; the audio it produces is byte-identical.
- **Track durations are read from packet timestamps, not extrapolated from
  the bitrate.** For a raw elementary stream `ffprobe format=duration` scales
  the first frame's bitrate over the file size, so a single 192k→384k switch —
  stereo to 5.1, i.e. programme to ad break — threw it off by that share
  (2391 s reported against 1797 s real). Two decisions rode on that number: a
  correct gap repair was discarded because the check compared two
  differently-wrong values, and the end pad was skipped on a track that looked
  a third longer than it was.
- **Splice gaps between VDR segments are measured again.** ffprobe appends an
  empty trailing field to the stream row for some streams, so every probe of
  the video stream failed a numeric test and multi-file recordings always took
  the "ffprobe failed" path. The gap between segments — real broadcast time
  the concat demuxer drops silently — went unmeasured on every one of them.
- **Defect range lists are wrapped** instead of running to a single line of up
  to 7189 characters.

### Added
- **Damage verdict.** After gap classification a recording that is beyond
  saving says so in one line, tripped by either the share of video frames that
  never arrived (>5%) or the density of audio gaps (>20/min per track). It
  reports only; the run continues and still produces its output.
- **Progress reporting.** `ttcut-demux` writes a 0..100 for the recording to
  `.<name>.progress`, so a supervising wrapper need not guess from bytes on
  disk. The repair band is sized at runtime from the gap count, because no
  fixed weighting fits both a recording where the repair is most of the run
  and a clean one where it is nothing. The file is removed when the run ends,
  including on an abort.
- **`tools/vdr-demux-example.sh`** collects the verdict per recording, puts it
  into the closing dialog, and colours ERROR and the verdict when printing the
  log — the log file itself stays free of escape sequences.

### Known limitation
- A 33-bit PTS wrap (every 26.5 h) makes both gap detectors blind at exactly
  that point: the timestamp difference goes strongly negative and no threshold
  is reached. It can never invent a gap, only miss one. The A/V-relevant part
  is unaffected — `detect_segment_boundaries` compares per-segment durations
  and is immune. Tracked in `TODO.md` (Low) with material in the test corpus.

## v0.82.0 (2026-08-20)

**AC3 Audio Anomaly Detection and Repair**

### Added
- **Audio anomaly scan**: after loading an AC3 5.1 audio track, TTCut-ng
  automatically scans it for CRC-valid transmission glitches that
  structure-only tools (ttcut-audiofix, ProjectX) cannot see — center-channel
  bursts paired with an LFE pulse in material whose LFE is otherwise digital
  silence. Findings show up as `AudioAnomaly` markers on the timeline
  (distinct from the existing `Error` markers from ttcut-audiofix); the scan
  runs in the background and is abortable like any other stream point
  analysis. It also runs as part of an explicit stream point analysis, and it
  is skipped when the project already carries anomaly markers, so reopening a
  project does not collect a second set.
- **Anomaly scan settings**: Settings → Stream Points carries the scan's
  switch and its four thresholds (LFE threshold, center contrast factor, LFE
  silence share, LFE minimum peak), including "Reset to defaults". Switching
  the scan off also stops the automatic run after loading. Only 48 kHz tracks
  are scanned — the detection grid is one 32 ms AC3 frame, which does not hold
  at any other sample rate; a track with a different rate is reported as not
  scanned instead of being measured against the wrong grid.
- **Repair… context menu**: right-clicking an `AudioAnomaly` marker opens a
  dialog to plan a destruction-free repair — channel selection (pre-filled
  from the scan), start/end fine adjustment, and Before/After audition of the
  affected range through mpv. Repairs live only in the project (source files
  are never touched); Undo is deleting the entry.
- **`.ttcut` project format**: a new optional `<Repair>` element per audio
  track records planned repairs (frame range, channel mask, method).
  Existing projects load unchanged; a project saved by an older TTCut-ng
  version drops any `<Repair>` entries it doesn't know about (documented
  limitation, no migration).
- **Repair applied during cut**: planned repairs are baked into the audio
  stream at cut time — affected AC3 frames are decoded, the marked channels
  replaced with silence with a short edge fade, and re-encoded in the
  segment's target channel layout before the packet is written. Everything
  outside a repaired range is untouched (measured byte-identical to a cut
  without repairs). If a repair cannot be built (missing encoder, decode
  failure) the cut aborts before any audio is written rather than silently
  cutting the unrepaired glitch through.
- **Load-time validation**: a repair range that no longer fits the
  referenced audio file (e.g. the recording was re-demuxed after the project
  was saved), or that is structurally impossible (end before start, negative
  start), is disabled on load with a warning — never silently applied and
  never dropped. Its marker says so ("repair DISABLED"), and a cut logs a
  warning for every disabled repair it skips.
- **Marker carries the exact AC3 frame range**: an `AudioAnomaly` marker
  stores the scanner's own frame numbers (`<AudioFrameFrom>`/`<AudioFrameTo>`
  in the project file) instead of only a video frame plus a duration, so the
  repair dialog proposes exactly the range that was found. Markers from older
  projects still work — they fall back to the previous estimate.
- **Window title names the open project**: the main window title now reads
  "<project> - TTCut-ng - <version>" while a project is open (with the
  existing " *" for unsaved changes), instead of showing only the version.
  The project name was never part of the title — this closes a gap, not a
  regression. Opening a plain video file, or closing the project, keeps the
  plain version string.
- **Failed audio tracks say why**: when a cut can only produce some of the
  audio tracks, the failure message now names the reason per track (e.g. "the
  repair range 63894-63901 spans a cut-segment boundary — adjust the repair
  range or the cut points") instead of pointing at the log file.

## v0.81.2 (2026-08-18)

**Cut Dialog Settings Persistence, Stable Audio Track Order, Demux Gap Fix**

### Fixes
- **Cut dialog settings survive the session**: values changed in the cut
  dialog (output path, suffix, container choice, encoder overrides) were only
  written to disk at program exit; opening the next recording or File-New
  silently reverted them, so a changed cut path had to be re-selected for
  every recording. They are now persisted the moment the cut starts (Cancel
  still discards).
- **Manual audio track order sticks**: rearranging audio tracks with the
  up/down buttons was undone by the next background operation (opening a
  file, search, preview, cut) — an internal re-sort ran after every thread
  pool run. Automatic ordering (AC3 first, language preference) now applies
  only while a video is initially loading; afterwards the order belongs to
  the user. Projects save the visible track order and restore exactly that
  order on reload (previously the stored order was the discovery order and
  the language preference re-sorted it on every load).
- **ttcut-demux: audio ran ~0.8 s ahead after a shared A/V transmission
  outage**: one real outage hits video and audio at the same wall-clock
  time, but the PES muxer lead shifts the two gap windows against each
  other — the truncation path treated the shifted remainder as extra audio
  and cut it a second time. Also fixed on the way: a sub-frame silence
  insert could silently destroy a track (concat abort left a 16 s torso,
  padded with hours of silence; a duration validation now guards every
  repair), and silence inserts are rounded to the nearest codec frame
  (measured max sync error after a repaired outage: 54 ms → 22 ms).

### Changes
- New diag harness: `test_audio_order_reset` (drives the real main window:
  track reorder across tab switches, pool runs and project save/reload, plus
  the cut-dialog persistence flow).

## v0.81.1 (2026-08-17)

**Subtitle Timeline Fix, Dotted-Title Fix, Clearer Demux Logs**

### Fixes
- **Subtitle export timeline**: the OCR SRT and the bitmap `.mks` were shifted
  early by the length of the recording's subtitle-free lead-in (measured 37 s
  on real material) — ffmpeg's input rebase nullified the intended ES-timeline
  offset in the subtitle-only extraction. Both tracks now carry true
  ES-timeline timestamps (`-copyts`); recordings whose subtitles start near
  the video begin were unaffected.
- **Cut output name**: titles containing dots (e.g. a VDR-masked trailing
  `..#2E`, or `Mission 1.5`) lost their last dot-segment every time the cut
  dialog rebuilt the output filename; only known container/ES extensions are
  stripped now.
- **Cut-list buttons**: the action-button column could overlap and clip when
  shrinking the main window — hand-written minimum sizes underrode the real
  layout minimum (window minimum height grows ~40 px as a result).
- **vdr-demux-example.sh**: `vdr_unmask` now also decodes `#2E` (dot), and the
  end-of-run log listing no longer drops logs of runs longer than five minutes.

### Changes
- **ttcut-demux log output**: defect positions (audio junk, missing and
  corrupt video frames) are written directly into the log as frame ranges
  with timestamps instead of pointing at the `.info` file; every processing
  section starts with a `[STEP]` line; subtitle-extraction ffmpeg output runs
  through the shared warning filter.
- New diag tools: `bench_playback_mux` (playback-mux throughput),
  `test_cutlist_minsize`, `test_output_name` (regression harnesses).

## v0.81.0 (2026-08-16)

**Audio ES Sanitizer, Subtitle Export with OCR, Editable Subtitle Delay**

### Features

- **Editable per-track subtitle delay.** The subtitle list's "Delay" column
  (a dead placeholder since the column existed) is now a QSpinBox
  (±9999 ms), mirroring the audio delay: the value shifts the subtitles in
  the preview overlay, is passed to mpv playback as `--sub-delay`, is baked
  into the cut subtitle timestamps (final cut and cut preview), and is
  persisted as an optional `<Delay>` element in the `.ttcut` project file.

- **ttcut-demux subtitle export is now a per-run option — and actually
  works.** New flags `--subs` / `--no-subs` (default: off) control whether
  subtitle streams are exported alongside the elementary streams: DVB
  bitmap subtitles as a Matroska subtitle file (`.mks`, stream copy),
  embedded SubRip tracks as `.srt`. Three defects had made the previous
  always-on extraction silently produce nothing: the emptiness pre-check
  used an ffprobe call that enumerates zero packets on real DVB subtitle
  streams, extraction read from the timestamp-repaired TS which carries no
  subtitle streams at all (`-map 0:v:0 -map 0:a?`), and the `.sup`
  container cannot hold `dvb_subtitle` in the first place. All three are
  fixed; the pre-check now byte-counts an ffmpeg stream-copy sample of the
  original source. Note the behavior change: without `--subs` no subtitle
  files are written anymore.
- **DVB bitmap subtitles are OCRed to a cuttable text SRT.** With `--subs`,
  ccextractor (German tesseract model, LSTM engine) converts the bitmap
  track to `<name>_<lang>.srt` next to the lossless `.mks`; invalid UTF-8
  bytes are dropped and line endings normalized, while the SRT markup
  (`<font color>` speaker colors, `<i>`, `<b>`) is kept — TTCut renders it
  in the subtitle overlay. Both
  outputs are rebased to the elementary-stream timeline (first video PTS =
  0), so the SRT lines up with the demuxed streams and TTCut-ng auto-loads
  it for preview overlay and cutting. If OCR finds no captions, the bitmap
  track alone is kept. Glyphs outside tesseract's charset — the music note
  that OCR garbles into ">", "}", "$" — are repaired deterministically: a
  helper (`ttcut-ocr-glyphs`) compares each line's leading and trailing
  glyph bitmap against a template library (`ocr-glyphs/`, extensible per
  broadcaster font with one `learn` call, no code change) and fixes the
  SRT edge tokens from pixel truth instead of OCR guesses.

### Changed

- **Delay sign convention now follows mkvmerge/mpv: positive = track plays
  later.** The audio delay applied the opposite (undocumented) sign since
  its introduction in v0.66.0. Both delay columns (audio, subtitle) now use
  the mkvmerge convention, stated in the spinbox tooltips. **Breaking:**
  a non-zero audio `<Delay>` stored in an existing `.ttcut` project file
  now means the opposite direction — negate the value when reopening such
  a project.

### Fixes

- **Ctrl-C now aborts a ttcut-demux run instead of skipping one step.**
  ffmpeg catches SIGINT and exits normally, so the shell's deferred trap
  let the script march on to the next processing step after every Ctrl-C.
  An explicit INT/TERM handler now kills background jobs and exits with
  status 130; temp cleanup still runs exactly once via the EXIT trap.

- **ttcut-demux now repairs damaged audio elementary streams at demux time**
  instead of passing the damage through. A new standalone tool,
  `ttcut-audiofix`, walks each MP2/AC3/E-AC3 audio track frame by frame,
  removes junk bytes found between valid frames, and reports (without
  touching) any frame that fails its CRC. Previously such a break in the
  frame chain could make libav's demuxer give up on the track partway
  through a recording, silently truncating the audio far short of the
  video. The affected regions are recorded per track in the `.info` file
  and surface in TTCut-ng's cut-list timeline as "Tonstörungen: X–Y (Spur
  N)" markers, correctly attributed to the audio track instead of being
  mislabeled as a picture defect.

## v0.80.0 (2026-08-15)

**Qt 6, truthful progress and failure reporting, and a responsive slider**

### Changed

- **The progress dialog's details pane now explains the landing-zone
  analysis instead of only counting samples.** Each of the three analyses
  logs the settings it is running with, every confirmed finding with its
  timecode and frame number, and a closing summary. The pillarbox scan
  additionally reports every candidate it discarded, with how long the run
  held and how long it needed — so a stretch that looks like a format change
  but was rejected is now visible instead of silently absent. The summary
  breaks the samples down into 16:9, 4:3 pillarbox and "no statement", and
  splits the latter by the reason it was rejected (bars too wide, centre too
  dark, unusable). Runs that cannot find anything by construction now say so:
  a stream that is not MPEG-2 for the sequence-header aspect check, an audio
  track without AC3 headers for the channel-change check, a missing audio
  header list. Previously all of these were indistinguishable from a run that
  simply found nothing. Progress bar, percentage and remaining-time estimate
  are unaffected — the new output uses a status kind that carries no progress
  meaning.

- **The application now builds against Qt 6 (6.7 minimum, developed against
  6.10) instead of Qt 5.15.** `find_package(Qt6 ...)` replaces the Qt5
  lookup in `CMakeLists.txt`; the linked components are Core, Widgets, Gui,
  Xml, OpenGL, and OpenGLWidgets. The `Network` component is gone — nothing
  in the tree used it. The deprecation gate
  (`QT_DISABLE_DEPRECATED_BEFORE`) is raised from `0x060000` to `0x060700`,
  closing off everything Qt deprecated between 6.0 and 6.7. Debian packaging
  (`debian/control`, `debian/rules`) builds against `qt6-base-dev` and
  `qt6-l10n-tools`.

- **Cancel now stops a running cut.** Pressing Cancel in the progress dialog
  — or closing it with the window X or Esc, which do the same thing — aborts
  the H.264/H.265 cut, the audio and muxing phases of an MPEG-2 cut, an
  audio-only cut, and an H.264/H.265 cut preview. Previously only the MPEG-2
  video phase reacted; everything else ran to the end no matter what, leaving
  the main window disabled for the rest of the cut. The cancelled cut
  removes the files it had already written, so nothing half-finished is left
  behind for you to clean up, and it is reported as cancelled rather than as
  a completed or failed cut. A cut that fails for a real reason still leaves
  its partial files in place, so the cause can be examined. This includes the
  final multiplexing step of an MPG (rather than MKV) output: the external
  `mplex` process is stopped, and the partial `.mpg` is removed together with
  the cut elementary streams that fed it. One thing is unchanged: cancelling
  the preview of an MPEG-2 recording still has no effect.
- Progress dialog details pane is now a live, timestamped status log
  (including re-encoder/mplex output lines); with details open the dialog
  stays open after the operation finishes (Cancel becomes Close)
- Audio cutting reports real per-track progress instead of one jump per
  finished track (all cut pipelines)
- The progress dialog now covers the whole MPEG-2 final cut: audio cutting
  (previously silent, before any dialog appeared) and muxing (previously
  invisible, after the dialog was already hidden) are shown, and the cut
  reports a proper completion status
- Progress dialog: remaining-time estimate (measured, self-calibrating per
  machine and material - no hardcoded codec factors), single 0-100 total
  progress sweep per operation (video/audio/mux weighted by measured cost),
  pulsing bar after 5 s without progress messages, debug wall clock behind
  the details checkbox (replaces the frozen "Time elapsed" field)
- Smart Cut: progress is now reported inside encode passes ("Encoding
  segment N/M") and weighted by measured re-encode cost - long re-encodes
  no longer look like hangs
- File-open progress: H.264/H.265 raw frame-index scanning now tracks the
  demuxer's byte position instead of an estimated frame count (a fixed
  10000-frame estimate previously made progress hit 100% at ~3% of a real
  2h recording and then fall silent for the rest of the scan); the H.26x
  video-open task is now weighted in bytes like the audio-open tasks, so
  building the video frame/GOP index - the dominant wall-time cost - moves
  the open progress bar instead of being swamped by the faster audio scans;
  a pool task's Step progress is now clamped monotonically non-decreasing,
  so a late-delivered signal from an already-finished task can no longer
  flicker the overall percentage backwards
- Remaining-time estimate: shown in clock format ("about 01:30" instead of
  "about 1.5 minutes"); a trailing ~15 s recent-rate window keeps the ETA
  responsive to the current pace of a stage instead of an initial burst
  (e.g. Smart Cut's stream-copy-first ordering) dragging a whole-stage
  average down for minutes; the Smart Cut encode/copy cost ratio and the
  video stage's own per-codec cost factor are now persisted across runs
  (like the existing audio/mux factors), so from the second run of a given
  cut kind onward a total ETA is shown from the very start instead of
  "calculating..."; short, fully-calibrated operations (a few seconds) now
  fall back to a coarse whole-plan ETA instead of showing "calculating..."
  for their entire run
- Progress dialog layout: the action line now spans its own full-width row;
  the Remaining/Elapsed rows are left-aligned with each other (previously
  one was indented); the debug wall clock moved from beside the bar to a
  row below it; the redundant static "Complete" label was removed (the
  percentage value next to it already reads "100%"); the dialog re-appears
  on the next progress message if the user closes it while an operation is
  still running, instead of leaving a disabled, apparently-dead main window
  behind — this now also covers phases that report only process output and
  no percentage (the mplex step for MPG output), where closing the dialog
  used to hide it for the rest of the run

### Fixed

- **The aspect-format scan no longer floods the progress details.** It logged
  its sample counter every 20 samples - 272 lines for a full scan, burying the
  few lines that say something. The counter now drives only the progress bar;
  the details log keeps a single line for the scan.

- **A cut that loses an audio track now fails instead of pretending.** When
  one of several audio tracks could not be cut - a vanished file, a broken
  stream - the cut carried on, muxed the output without that track and
  reported success; the remaining-time calibration was fed wrong numbers on
  top. Such a cut now stops before the mux, names how many tracks made it
  ("Only 1 of 2 audio tracks could be cut"), and keeps the finished streams
  on disk for a retry.

- **Dragging the position slider now tracks live.** While the handle is held
  down, the picture follows in keyframe steps (a few milliseconds on HD, about
  a tenth of a second on UHD); the exact frame appears once the slider is
  released. Previously every intermediate position of a drag was decoded in
  full on the spot, which froze the window for seconds on HD and - together
  with the decoder bug above - for minutes on UHD. Positions skipped over
  during a drag are no longer decoded at all.

- **Stepping through UHD material no longer freezes the application for
  minutes.** On H.265 streams with hierarchical B-frames the decoder buffers
  more output than the display path collected, and a full decoder was answered
  by throwing the pending compressed packet away - after which every further
  packet met the same full decoder, the requested frame could never be
  delivered, and a single slider movement read the rest of the file start to
  end several times over. The decoder is now drained before more data is
  pushed in, and a packet the decoder cannot yet accept is kept for the next
  round instead of being dropped. A jump into a 4K recording now decodes in
  about two and a half seconds; HD material is unaffected.

- **A cancel that arrives after the work is done no longer reports the run as
  cancelled.** Pressing Cancel in the moment a task had just finished made it
  announce both outcomes at once, so a completed operation could end up
  reported as aborted - and its cleanup ran twice. Such a late cancel is now
  ignored and noted in the log, while cancelling a task that has not started
  yet, or one that is running, works as before.

- **Searching for the same frame is about twice as fast.** The search opened
  the stream a second time and scanned it from end to end to build a frame
  index the application had already built when the file was opened. On a
  90-minute recording that scan took 5.5 of the 11.5 seconds a search needed,
  with a progress dialog that had nothing to report meanwhile. The search now
  reuses the existing index and falls back to scanning only when there is none.
  Results are unchanged - verified frame for frame on four recordings.

- **The progress bar's pulse moves again.** When a step takes longer than five
  seconds the bar switches to a moving "still working" indicator - but on KDE
  it stood still and only showed static stripes. Cause was a one-line
  application stylesheet used to centre group box titles: any stylesheet on the
  application replaces the platform style for every widget, and the KDE styles
  then stop animating such bars. The titles are now centred by a proxy style
  instead, which leaves the drawing - and the animation - to the user's own
  style. Measured on Breeze, Oxygen, Fusion and Windows.

- **A multiplex that loses the audio track now says so.** mplex ends a stream
  it considers broken, carries on without it, exits successfully and reports
  "completed" - so a 90-minute recording came out with 85 minutes of video and
  4.7 minutes of audio, reported as a finished cut. The one warning that means
  data loss is now treated as a failure, while mplex's routine complaints are
  still ignored. The message names the cause: a damaged frame in the recording
  itself, which ttcut-demux records in the .info file and shows as a timeline
  marker, and which the MKV output tolerates.

- **A failed multiplex keeps its elementary streams.** They were deleted even
  when the multiplex had failed, so a retry meant cutting everything again
  instead of just muxing again.

- **Cancelling a preview no longer breaks the next one.** The cancel was pushed
  into the video stream, which is shared and outlives the operation, and stayed
  there when it arrived after the stream had finished its work. The next preview
  then aborted itself and only the one after that worked.

- **Progress is shown when a long step begins, not when it ends.** Searching for
  a frame and creating previews reported their start only after opening a
  decoder, building a frame index or parsing the elementary stream - so the
  window sat locked and silent for up to 13 seconds before the progress dialog
  appeared for the remainder.

- **The muxer uses the cut list that was actually cut.** It read a different one
  than the cut had used, which was harmless in the interface (both are the same
  object there) but wrong for any other caller, and crashed outright on an empty
  list.

- **Analyses that cannot run explain themselves in the log, too.** The
  explanation went only into the progress dialog's details area, which is hidden
  unless it is switched on, and was wiped by the dialog's own reset a moment
  after being written.

- **A failed cut no longer writes nothing and calls it done.** Writing the cut
  output was never checked for success. A cut into a directory it could not
  write to produced a hundred warnings from Qt, wrote no data, and still
  reported that it had finished - and the run that followed crashed. Failed
  writes are now noticed where they happen, and the cut stops with the reason
  and the file it could not write.

- **A cut that fails is no longer reported as one the user cancelled.** Only a
  cancel is now called a cancel; a cut that failed says so and shows why.

- **Cancelling a preview of MPEG-2 material now takes effect immediately.** The
  cancel only ever arrived between the two preview clips, so the clip being
  worked on was always finished first - visibly so on longer previews - and its
  files were left behind. It now stops within the clip, and the half-finished
  files are removed instead of being picked up as a result.

- **A preview that cannot be created says so instead of reporting success.**
  On MPEG-2 material a failure during preview creation was silently passed
  over: no preview clip was written, and the preview still reported itself as
  complete. The failure is now reported with its reason. Previews of
  H.264/H.265 material already behaved this way.

- **Two TTCut-ng processes no longer spoil each other's MPEG-2 cut.** Every
  re-encode at a cut point wrote its intermediate files under one fixed name
  in the temporary directory, and cleaned up afterwards by deleting every file
  of that name it found - including the ones a second process was still
  writing. The affected run then read back foreign data and died. Each
  re-encode now works in a directory of its own.

- **A video stream without a sequence header is reported, not fatal.** The
  search for the first sequence header read past the end of its list when
  there was none, which terminated the program. It now says what is missing
  and the cut fails with a message.

- **A failed cut no longer reports itself as a successful one.** The
  H.264/H.265 path recorded the failure only after announcing that the
  operation had ended, so the progress dialog counted a failed run as a
  regular finish - and the remaining-time estimate then learned its timing
  from a run that never completed. Three more paths never recorded a failure
  at all: an audio-only cut reported none of its failures, an MPG multiplex
  that failed still said "Cut complete", and a multiplexer that could not be
  started at all - the common case, since mplex is optional and often not
  installed - was not noticed either. Every cut path now records the outcome
  before announcing it, through one shared exit point, and the error dialog
  gets the detailed reason instead of the short progress-window wording.
  Partial failures are visible too: cutting three audio tracks and losing one
  now says so instead of reporting success.

- **Cancelling a cut preview no longer leaks the decoder engine.** The engine
  was released on three code paths but not on the one taken when the cancel
  landed between two preview clips, which lost it together with every decoded
  frame it held. Cancelling an MPEG-2 cut likewise kept the target file buffer
  with its file descriptor open, so a deleted video elementary stream vanished
  from the directory but kept occupying disk until the program ended. Both
  release properly now, along with three smaller objects that had no owner.

- **Aborting a running MPEG-2 final cut had no effect until the current
  cut-list entry finished.** `TTCutVideoTask::onUserAbort()` set only its
  own thread-task abort flag, never forwarding it to the video stream's
  transfer loop (`TTCutTask::onUserAbort()`, used for the same stream,
  already did) - a cut list with one long entry was effectively
  unabortable. The stream abort flag is now forwarded the same way, so an
  abort request takes effect mid-cut.

- **"Frozen" window areas under KWin with fractional display scaling
  (150 %/175 %) and a large window no longer occur.** The mpv render
  widget — an OpenGL widget kept permanently visible (though covered)
  behind the still frame — turned out to be the in-app trigger of a KWin
  presentation bug: parts of the window stopped refreshing until the
  first playback. The widget stack now keeps the render widget truly
  hidden outside playback and only exposes it for the duration of a
  playback session. The previous workarounds (X11 via
  `QT_QPA_PLATFORM=xcb`, integer scaling, playing once) are no longer
  needed.

- **The whole main window was visibly rebuilt when the first video was
  opened.** The mpv render widget (a QOpenGLWidget) was created lazily at
  stream open; the first OpenGL widget entering an already visible window
  forces Qt to destroy and recreate the native top-level window, which
  looked like the entire UI reloading. The widget is now created before
  the window is first shown, so the window is GL-capable from the start
  and is never rebuilt; the mpv render context itself is still set up
  lazily at stream open.

- **4:3 MPEG-2 still frames were displayed too narrow (storage aspect
  instead of 4:3), unlike playback.** The still-frame path handled only the
  16:9 aspect code; 4:3 recordings showed the current frame at the raw
  720/576 storage shape while mpv playback showed the correct 4:3 picture.
  All MPEG-2 display aspect codes (4:3, 16:9, 2.21:1) are now corrected,
  in the upscale direction so no detail is lost before the widget scaling.
  Still frame and playback now show the same shape.

- **After stopping playback, still frames could take on the aspect of the
  file's beginning.** The aspect lookup used a display-cache marker that
  the stop path invalidates, falling back to the file's first sequence
  header — on recordings starting with a 4:3 ad block, a 16:9 still was
  squeezed to 4:3 by the next repaint (window resize, stop). The lookup is
  now anchored to the frame actually displayed.

- **Preview dialog: the Play button stayed on "Play" although playback was
  running.** Clicking Forward auto-plays the next clip; any mpv error-level
  log message arriving right after (typically "Can not open external file
  preview_00N.srt") reset the button while playback continued. Two causes,
  both fixed: the dialog no longer treats non-fatal mpv log messages as
  playback failures (it only logs them, like the main window's player), and
  a preview clip range without any subtitle entries no longer produces an
  empty `.srt` — `cutSubtitleTracks` removes the 0-byte file instead of
  handing it to mpv or the muxer. Empty subtitle files also no longer end
  up as empty subtitle tracks in the final MKV.

- **libav messages leaked to the console after the first mpv playback,
  despite disabled libav logging.** libmpv takes over the process-global
  av_log callback at `mpv_create()` and restores ffmpeg's *default* stderr
  callback — not the application's — when the mpv context is destroyed.
  After the first Play from the Current Frame widget, every later libav
  operation (frame decode, preview encode, audio probing) therefore logged
  raw to the terminal, bypassing the "Log libav messages" setting. The
  callback (now in `common/ttavlog.{h,cpp}`) is re-installed after every
  mpv teardown.

- **"Cannot load libcuda.so.1" was printed to the terminal once per
  playback session on non-NVIDIA systems.** libmpv eagerly loads all GPU
  hwdec interops when the render context is created, even with hardware
  decoding disabled; the failed CUDA probe is reported by ffnvcodec's
  loader directly on stderr, outside any logging mechanism. With hardware
  decoding off (the default), interop loading is now blocked entirely
  (`gpu-hwdec-interop=no`); an `MPV_HWDEC` override keeps the interop path
  available.

- **Esc in the audio-burst warning dialog now cancels the cut instead of
  starting it.** The dialog's old `QMessageBox::warning(parent, title, text,
  button0Text, button1Text)` overload is removed in Qt6; the replacement
  (a `QMessageBox` instance with `addButton(..., role)`) changes Esc's
  behaviour along the way. Previously Esc returned `-1`, and `ret != 1`
  mapped that to "Cut anyway" — Esc silently starting a warned cut was a
  trap, not a feature. Esc now maps to the button with `RejectRole`
  (Cancel), matching what a user pressing Esc actually expects. Deliberate
  behaviour change, not a side effect; see commit `b1e65bcf`.

- **Subtitles were neither cut nor muxed for H.264/H.265 (final cut and
  preview).** Subtitle streams opened alongside video and audio were ignored
  by the smart-cut pipeline and did not appear in the output MKV. Both
  preview and final cuts now cut and mux subtitle streams alongside video and
  audio.

- **"Delete ES files after muxing" setting was ignored by H.264/H.265 cuts.**
  The cleanup hook ran only after MPEG-2 multiplexing; for H.264/H.265 cuts
  the setting was never checked. Intermediate cut video segments are now
  cleaned up when the setting is enabled.

- **SRT markup is now rendered in the still-frame overlay instead of showing
  literal tags.** Subtitles containing formatted text (`<font color>`, `<i>`,
  etc.) were displayed with the markup visible; the overlay now decodes and
  applies the formatting. The default subtitle color is now white, the DVB
  SRT convention (previously yellow); tag colors still override it.

- **Cut subtitle files no longer end with a stray MPEG-2 sequence-end code.**
  SRT files are text and do not use NAL units; an accidental MPEG-2
  sequence-end was appended to every cut subtitle file. The erroneous append
  is removed.

- **Subtitles are now shown during main-window playback, and the still-frame
  overlay no longer depends on subtitle-load order.** PLAY never passed a
  subtitle to the player; it now passes the source SRT to mpv via
  `--sub-file` at load time. Separately, the still-frame overlay was wired
  only once, when the AV item changed — for small/fast videos the subtitle
  file (loaded asynchronously) could still be loading at that point, leaving
  the overlay permanently empty. The overlay is now also re-wired when the
  asynchronous subtitle load finishes, and the current still frame is
  refreshed immediately so it appears without requiring navigation.

- **A fast (cache-hot) MPEG-2 cut could mux an MKV without the subtitle
  track.** `TTAVData::onDoCut` started the MPEG-2 video task in the thread
  pool first, then ran the audio and subtitle cuts synchronously afterwards,
  appending their results to the video task's mux list item. Both
  synchronous cuts pump the event loop while reporting status; if the (tiny,
  cache-hot) video task finished during that pump, the queued pool-exit
  signal fired and muxed the item before the later subtitle append had
  landed. Audio and subtitles are now cut to completion before the video
  task is started, so all mux-list appends exist before the pool can ever
  trigger the mux.

- **UTF-8 SRT files were read as Latin-1, garbling non-ASCII characters.**
  `TTFileBuffer::readLine` maps raw bytes 1:1 onto `QChar`s; SRT files
  produced by the ttcut-demux workflow are UTF-8, so multi-byte sequences
  (e.g. German umlauts) showed up as mojibake in the overlay and were
  double-encoded in cut subtitle output (final MKV tracks, preview SRTs).
  `TTSrtSubtitleStream::createHeaderList` now recovers the original bytes
  and decodes subtitle text as UTF-8, falling back to Latin-1 for genuinely
  Latin-1-encoded legacy files.

- Window close button (X) did nothing in the "Defective Frames Detected"
  and "Stream Integrity Warning" dialogs
- "Show details" in the progress dialog showed nothing for cut operations

## v0.79.0 (2026-08-03)

**The build system is CMake now — the last Qt5-based release before the Qt6 migration**

This release intentionally closes out the Qt5 era: the commit is additionally
tagged `qt5-final` as the immutable fallback point the Qt6 migration plan
calls for. A Qt6 feasibility probe against this tree already passed (three
one-line fixes to a full build, playback working); details in `TODO.md`.

### Changed

- **qmake is gone; TTCut-ng builds with CMake and Ninja.**
  `cmake -B build -G Ninja && cmake --build build` replaces the qmake/make
  invocation, and the Debian package builds through debhelper's cmake
  buildsystem. Building from source now needs `cmake` and `ninja-build`
  installed. `compile_commands.json` comes straight out of the configure
  step, so `bear` is no longer needed. The diagnostic tools and the
  burst-detector probe (`tools/ttcut-burst-probe`, the last qmake consumer
  in the tree) are CMake targets as well.

### Fixed

- **`build-package.sh` left the dch entry behind in `debian/changelog`.**
  The restore ran after the script had changed into the package build
  directory — an rsync copy without `.git` — so it failed silently and
  every run left the source tree modified. The cleanup is now anchored to
  the source tree.

## v0.78.0 (2026-08-02)

**The window remembers its size, an MPEG-2 cut reports when it is done, and a headless cut no longer hangs**

### Fixed

- **`--auto-cut` never ended by itself after an MPEG-2 cut.** The cut ran
  correctly, the MKV was finalised — and the process then sat idle until
  someone closed the window. The signal that announces a finished cut was
  simply never sent on that path: MPEG-2 finishes inside a slot triggered by
  the thread pool, while the H.264 and audio-only paths run synchronously and
  emit at their end. Anyone scripting a cut had to kill the process on a timer.

- **An MPEG-2 cut now shows the completion dialog.** This is the other half of
  the same defect: because the signal was missing, the "Cutting Complete"
  message with output file and lengths never appeared for MPEG-2, while H.264
  cuts showed it. It has been absent since the dialog was introduced.

- **A failed cut no longer hangs a headless run either.** The H.264 path had
  three exits — engine start, the cut itself, muxing — that returned without
  announcing anything, so a failure left the process running forever. All three
  now report, and because "finished" no longer implies "succeeded", the dialog
  distinguishes the two: a failed cut shows a warning naming the cause instead
  of claiming success.

### Changed

- **The stream point detection settings moved into the settings dialog**, into
  a category of their own ("Landezonen"), reachable directly through the icon
  next to the stream point list's heading. The navigation panel now shows only
  the list of detected points. That is what lets the main window be made
  smaller: its content demanded 1067 px of height before, the settings tab
  alone accounting for 325 of them, and the window now stops at 863.

### Fixed

- **The window no longer forgets its size.** Every start came up at 1024×768,
  no matter what size the window had when it was closed: `main()` called
  `resize(1024, 768)` two lines after showing the window, discarding the
  geometry that had just been restored. The line dates back to the very first
  commit and had the same effect on the previous implementation — it stayed
  unnoticed because the stored value was not readable. The window now opens at
  the size it was left at, or at 80% of the screen when there is no stored
  value.

  A hand-edited size that no longer fits is reduced to the screen it opens on.
  The window *position* can only be honoured under X11: a Wayland client is not
  permitted to place its own window, so `x` and `y` are recorded but only take
  effect with `QT_QPA_PLATFORM=xcb`.

- **The "go to frame" dialog stored its size in a second settings file** under
  `Unknown Organization`, because the application never set an organisation
  name. The value now lives in the application's own settings file, and the
  stray file is picked up and removed on the first start. Note that the
  directory is shared with other applications and therefore stays.

### Changed

- **Window position and size are stored as plain numbers** (`x`, `y`, `width`,
  `height`, `maximized` under `[MainWindow]`) instead of a serialised byte
  array, so they can be inspected and edited by hand. An existing entry is
  converted automatically on the first start.

- **The detection thresholds are readable too.** Black frame, scene change and
  logo threshold and the minimum silence duration were the only settings stored
  as binary blobs, because they were the only ones held as `float` — a type
  QSettings cannot render as text. They are plain decimals now. Values from an
  older configuration are rounded when read, so an inherited `0.98` does not
  reappear as `0.9800000190734863`.

- **677 lines of dead code and 16 unused images removed.** Nothing that ran:
  the largest item was a process-output window that was compiled into every
  build but never created — its pointer permanently null, two of its three
  methods already reduced to comments. Alongside it six exception classes that
  were never thrown, two unused parameter-set classes, three methods the linker
  had already discarded, and resource entries nothing referenced. The cut
  output is unchanged, verified packet by packet against the previous version.

## v0.77.0 (2026-07-31)

**Pillarbox detection works on H.264/H.265, and the search no longer crashes when cancelled**

### Features

- **Pillarbox detection now runs on H.264 and H.265.** The setting existed and
  could be switched on, but for those codecs the scan never started — the old
  implementation was tied to the MPEG-2 sequence headers, and its workers
  decoded into empty images without a frame index. It has been rebuilt as a
  full-stream scan on the same decode path the other searches use, so 4:3
  content inside a 16:9 frame is found for MPEG-2, H.264 and H.265 alike.
  The related "Aspect ratio (4:3/16:9)" detection is unchanged and remains
  MPEG-2 only — it reads the sequence headers, which H.264/H.265 do not have.
  The tooltips now say so instead of leaving it to be discovered.

  Two judgement calls are visible in the results. A frame that cannot support
  a statement — a black frame, a bar wider than 1.5× the nominal width (dark
  picture content at the edge), a decode error — is skipped rather than
  counted as "no pillarbox", so a dark night scene no longer ends the run.
  And a detected change is reported at the frame where it happens: the scan
  samples at intervals, then refines the transition to be frame-exact.

- **New setting "Sample distance (s)" for the pillarbox scan** (stream point
  settings). Smaller values scan more slowly; the reported position stays
  frame-exact either way. The four pillarbox controls now enable and disable
  independently of the aspect-ratio ones, and all four follow the check box
  state when the dialog is opened — previously two of them stayed greyed out
  until the box was toggled once.

- **The stream point settings tab is laid out in two levels.** Detection kinds
  are headings, their value fields are indented underneath, and the audio and
  video sections are separated. Nothing moved between tabs; it is the same
  settings, grouped so the value belonging to a check box is visible at a
  glance.

### Fixes

- **Cancelling a running search could crash the application.** Aborting a task
  pool freed tasks that were still being handed back by their worker threads
  (use-after-free, reproduced under ASAN). Task teardown now runs `cleanUp()`
  before the terminal signal rather than after it, and the queue is only
  touched from the pool's own thread — the previous code manipulated it from
  whichever worker happened to finish, which is a data race regardless of
  whether it was ever observed to bite.

- **Jumping to a marker landed on the following I frame.** The jump now lands
  on the marker itself. The frame type shown on the fast slider follows the
  jump instead of keeping the previous frame's type.

- **Aspect markers were placed by bitstream position, not display position.**
  On material with B frames the two differ, so a detected change was marked a
  few frames away from where it is seen. The detection now looks up the
  display position.

- **The progress dialog blocked the window while it was hidden**, and its
  window close button (X) did nothing where the Cancel button worked. The X
  now cancels like the button.

- **ttcut-demux aborted when the output directory was given as a relative
  path.** The audio padding step wrote a concat list whose entries the demuxer
  resolves relative to the list file's own directory, so `dir/file` was looked
  up as `dir/dir/file`. The run died with exit 254, no `.info` file and no
  error message on screen. Absolute paths — the VDR_Demux.sh workflow — were
  never affected.

### Changes

- **README: system requirements, and two missing build packages.**
  `libqt5opengl5-dev` and `libmpv-dev` were absent from the install line even
  though `qmake` fails without them; libmpv was still listed as an optional
  video preview although it has been linked in as a library since v0.71.0.
  The claim that Wayland needs `QT_QPA_PLATFORM=xcb` is gone — it is a
  fallback for a misbehaving compositor now, not a requirement.

- **`TODO.md` holds only open work.** Finished work moved to
  `docs/completed-work.md` together with the evidence it was closed on, so a
  question that has already been investigated can be recognised as such. Six
  topics that were being tracked twice are now tracked once.

- **A known limitation was identified as a compositor bug, not ours:** under
  KWin 6.7.2 with fractional display scaling and a maximized window, large
  painted areas are not refreshed on screen — the still frame keeps showing
  the previous picture while frame number and timecode advance. Workarounds
  (integer scaling, do not maximize, or `QT_QPA_PLATFORM=xcb`) and the
  evidence are in `TODO.md`.

## v0.76.1 (2026-07-26)

**Quality-Check liest wieder die richtigen Extra-Frame-Positionen**

### Fixes

- **ttcut-quality-check rechnete auf aktuellen Demux-Ergebnissen ohne
  Extra-Frame-Korrektur.** Das Werkzeug las weiterhin das `.info`-Feld
  `es_extra_frames`, das `ttcut-demux` seit v0.76.0 nicht mehr schreibt
  (ersetzt durch `es_doubled_pts_aus` + `es_total_aus`). Es bekam damit
  immer eine leere Liste, und die Zeitkorrektur fiel still aus — an realem
  MPEG-2-Material (150 Feldpaare, 25 fps) sind das 6 Sekunden Zeitfehler am
  Dateiende, die direkt in die A/V-Sync- und Dauer-Prüfungen gingen. Das
  neue Feld wird jetzt gelesen, das alte bleibt als Rückfall für ältere
  `.info`-Dateien. Auf PAFF-Material verwirft das Werkzeug die Liste mit
  einer Warnung, weil dort jedes Halbbild eine eigene Zugriffseinheit ist
  und die Positionen nicht zu den Schnitt-Frames passen.

## v0.76.0 (2026-07-26)

**H.265 RASL-preserving seam, damaged-recording repair in ttcut-demux, goto-frame dialog**

### Features

- **Jump to a frame or timecode from the position display.** Clicking the
  position readout in the "Current Frame" widget opens a small dialog with two
  synchronized fields: the frame number and the timecode. Editing one updates
  the other, so you can type either `63376` or `01:28:01` and land on the same
  picture; a German decimal comma is accepted as well. Values beyond the end of
  the recording are limited to the last frame, and the dialog is prefilled with
  the position you clicked on.

- **The cut result length is shown when cutting finishes.** The completion
  dialog now reports the source duration, the resulting duration and how much
  was removed, e.g. `Source: 1:30:00 / Result: 42:15 (47:45 removed)` — for
  video cuts and for audio-only cuts alike.

- **Cut preview: stays on the last frame, and Forward starts playback.**
  Reaching the end of a clip previously jumped the preview back to the first
  frame; it now holds on the last frame instead, and pressing Play restarts
  from the beginning in one click. Forward and the cut selector now start
  playback right away instead of leaving the preview paused on the newly
  loaded frame. Back is two-stage, like the skip-back button on a CD player:
  the first press returns to the start of the current clip, the second moves
  to the previous cut — both as a still image, so Back never starts playing
  on its own.

- **H.265 Smart Cut: the RASL window at cut-in seams is preserved** — cutting
  into broadcast HEVC (CRA-based open GOPs, e.g. UHD/HLG channels) silently
  dropped the leading pictures right after the seam, visible as a short freeze
  of roughly 100–200 ms per cut. Those frames are now kept: the seam runs
  without an end-of-bitstream NAL, uses the source parameter sets from the
  start of the segment and rewrites the re-encoded slices so the leading
  pictures resolve against them. When the source cannot be matched (encoder
  parameters, scaling lists, POC range), the previous behavior is used
  unchanged and the affected seam is reported in the cut progress window and
  the log. Material without leading pictures at the seam (IDR-only streams)
  and all H.264 cutting are byte-for-byte unaffected.

- **ttcut-demux detects and repairs damaged recordings** — TS-packet
  corruption and VDR signal-loss segment boundaries are now found by a
  frame-scale PTS-gap scan across ALL segments of a multi-file recording
  (not just the first) and repaired timeline-faithfully: audio-only gaps get
  codec-native, layout-faithful silence (correct AC3 acmod, no channel-count
  guessing), video-only gaps trim the matching amount of audio. Video gap
  detection uses decode-order DTS jumps rather than PTS (PTS is not
  monotonic under B-frame reorder); repair assembly is segment stream-copy,
  no re-encode of surviving audio, with overlapping/touching repair windows
  coalesced before splicing. Reported in new `.info` fields
  (`es_missing_frames`/`es_missing_ranges`, `corrupt_frame_ranges`,
  `audio_N_silence_ms`/`audio_N_removed_ms`) plus an independent loud
  count-check warning for silent (no-PTS-jump) frame loss. TTCut-ng shows
  the affected ranges as clustered error landing zones ("Videoverlust: X–Y
  (T s) — Audio angepasst", a distinct "Signalverlust-Ende" marker for
  losses over 2 s, "Bildstörungen: X–Y" for corrupt-but-retained frames).
  Measured on real material: a mildly damaged recording (07x11) repaired
  with 0 failures and −11 ms residual drift; a heavily damaged 5-segment
  recording with ≈7.6 min of combined signal loss (07x12) went from −35 s
  drift to −23 ms across 496 applied splices, with all 4 segment-boundary
  loss ranges reported. Undamaged recordings remain byte-identical.

### Changes

- **Consistent dialog buttons, and "OK" is now "Save" in the settings.** The
  primary action is the one Enter triggers, and it sits on the right: the cut
  dialog is now `[Reset to defaults] … [Cancel] [Start]` with Start as the
  default (previously Enter triggered "Reset to defaults"), the preview dialog
  triggers Start/Stop, and the about dialog OK. The settings dialog is
  deliberately different: it saves immediately, with no separate apply step, so
  its confirm button is now labelled **Save** and Enter deliberately does
  nothing — a stray Enter while editing a field can no longer close and commit
  the whole dialog. Escape still discards everywhere.

### Fixes

- **The stream-integrity warning no longer recommends ProjectX.** The dialog
  shown for a recording whose `.info` reports decode errors advised demuxing
  the file with ProjectX, which is not part of the workflow — `ttcut-demux`
  handles every codec, and since this version it detects and repairs exactly
  the kind of gaps the warning is about. It now says so.

- **MPEG-2 chapter marks no longer run past the end when cutting a selection.**
  With automatic chapters enabled, cutting only selected entries computed the
  chapter total from the full project cut list, so chapters could be placed
  beyond the end of the output file. The total now follows the entries actually
  cut.

- **Playback of H.264/H.265 no longer leaves a temporary file behind, and a
  stream without a usable frame rate is refused cleanly.** Closing the window
  during playback used to leave the temporary playback MKV in the temp
  directory; it is now removed. A stream whose frame rate cannot be determined
  reports that playback is unavailable instead of computing an undefined frame
  duration.

- **Preview dialog: the audio-burst warning is fully readable and its
  correction button points the right way.** The warning shared a row with the
  cut selector and four buttons, so the text was clipped mid-word without an
  ellipsis — the German translation hit the limit first. It now occupies its
  own full-width row, whose height is reserved even without a burst so the
  video frame no longer jumps between cuts. The button's arrow was set once at
  construction while its caption changed per burst type, so a burst at the
  cut-in showed "+1 Frame" next to a left arrow; caption, arrow and tooltip now
  come from one place and cannot drift apart. The button reads "1 Frame" and
  names the affected cut point and direction in its tooltip — the previous
  captions were never translated and showed English in the German interface.
  The cut selector may now grow to show its full range instead of being pinned
  to 220 px.

- **H.264 Smart Cut: frame-accurate cuts on IDR-free DVB material (e.g.
  ARD/ONE progressive HD) no longer corrupt the seam.** When the stream-copy
  started at a non-IDR keyframe with leading B-pictures, the standard seam
  silently emitted the keyframe several display slots early followed by the
  corrupted leading pictures (defect A). Such seams now use the
  SPS-unification path, whose single POC domain lets the leading pictures
  resolve against the re-encoded frames (correct content at re-encode
  quality); IDR seams and leading-pic-free seams keep the previous
  byte-identical path. Two latent unification defects this exposed were
  fixed along the way: ref-pic-list modification diffs are now translated
  from the encoder's modular PicNum domain into the linear source numbering
  (re-encodes longer than 16 frames referenced pictures a full frame_num
  cycle back — pixel-neutral "reference picture missing" floods), and the
  MMCO neutralization at the seam is PAFF-only now (blanket-emptying the
  marking commands damaged frame-coded material whose adaptive reference
  management is load-bearing). New quality gate:
  `tools/diag/gate_h264_seam.sh`.
- **H.264/H.265: anamorphic SD material is no longer shown distorted in the
  still-frame windows.** The CurrentFrame and CutOut windows displayed
  H.26x frames at storage resolution (720×576 = 5:4), ignoring the signaled
  sample aspect ratio — anamorphic widescreen (SAR 16:11, DAR 20:11) appeared
  ~45 % too narrow, 4:3 DVB (SAR 12:11) ~9 %, while mpv playback letterboxed
  correctly. Still frames now apply the SAR in the upscale direction (width
  for SAR > 1), matching the playback shape; square-pixel material and the
  MPEG-2 path are unchanged.
- **H.264 Smart Cut: re-encoded segments no longer come out as uniform gray
  frames.** The SPS-unification slice rewriter emitted (and consumed) the
  CABAC alignment bits unconditionally; per H.264 7.3.4 they exist only when
  the slice header does not already end on a byte boundary. Whenever the
  rewritten header (widened frame_num/poc_lsb fields plus the new pps_id)
  happened to land exactly on a byte boundary, a spurious 0xFF byte was
  inserted before the CABAC payload — the decoder silently discarded the
  slice and concealed the whole frame gray, and the following P-frames
  (mostly skip macroblocks) carried the gray until the next stream-copy IDR.
  Stream-dependent bit-length luck: measured on a mixed MBAFF+PAFF recording
  (first re-encoded IDR hit exactly 48 header bits → 161 gray frames), while
  neighbouring cut positions on the same recording were fine. Alignment is
  now conditional on both the read and write side; outputs whose headers
  never hit a byte boundary stay byte-identical (verified on progressive,
  MBAFF and full-PAFF material).
- **H.264 PAFF: navigating to a field-pair frame no longer hangs for ~2
  minutes.** The still-frame decoders of the CurrentFrame/CutOut windows
  adopt the frame index from the stream owner but never ran the index-build
  pass that detects PAFF, so their decode-order tagging counted field packets
  as frames — a field-pair target was never recognized as delivered and the
  decoder drained the whole file to EOF (twice, ~53 s each) before falling
  back to a neighbor frame. The owner's measured stream state (PAFF flag,
  SPS field parameters) now travels with the adopted index; the same decode
  is instant (13 ms measured). Affects mixed MBAFF+PAFF and full-PAFF
  recordings.
- **H.264/H.265: legitimate PAFF field pairs are no longer reported as
  defects.** ttcut-pts-analyze skips the PTS-grid heuristic for H.26x
  (field-rate PTS is normal there; measured on a mixed MBAFF+PAFF recording:
  1296 false positives, zero real defects). The .info contract is now
  `es_total_aus`/`es_doubled_pts_aus` (raw AU numbering; the old
  `es_extra_frames` key is retired and no longer parsed), and TTCut
  classifies the remaining candidates through the PAFF merge map with an
  AU-count guard — fixing false "defective frames" dialogs/markers and an
  audio-timing error that grew to ~29 s on mixed MBAFF+PAFF recordings.
  Re-demux affected recordings to refresh their .info.
- **ttcut-demux: fixed a buffering race that truncated the extra-frame list
  in the .info** (the analysis tool's stderr was interleaved into the
  captured stdout CSV, cutting the list mid-stream and appending garbage).

- **A recording too damaged to smart-cut no longer crashes the program.**
  When the display-order map cannot be built consistently on a badly
  corrupted stream, the preview previously kept attempting the doomed cut
  for every segment and then tried to play clips that were never written —
  on a large stream this exhausted threads/memory and aborted the whole GUI.
  The preview now stops on the first un-cuttable segment and shows a dialog
  explaining that the recording is too damaged for frame-accurate cutting,
  instead of failing silently or crashing.

- **Legitimate field pairs are no longer added as timeline markers.** When
  opening interlaced MPEG-2 material, parser-confirmed field-picture pairs
  (doubled-PTS positions that are normal encoder output, not a defect) were
  silently imported as `Error` stream points and cluttered the timeline
  without asking. They are now counted for logging but never turned into
  markers; only real defects, audio gaps, and demuxer-reported loss/
  corruption produce markers. The internal audio-drift correction, which
  reads the same field-pair positions, is unaffected.

## v0.75.0 (2026-07-18)

**Smart-cut corruption fix on progressive DVB, two MPEG-2 tail fixes, dead-code cleanup**

### Fixes

- **H.264 smart cut: SPS unification no longer corrupts progressive sources** —
  the unification slice rewriter skipped writing `pic_order_cnt_lsb` when the
  re-encode encoder used poc_type 2 (libx264's choice for progressive content),
  although the rewritten slices run under the source SPS (poc_type 0), which
  requires the field. Every rewritten slice header was bit-shifted from that
  point, mass-corrupting the output (measured on ONE-HD 720p50: 495 decoder
  errors, 13 of 1001 frames lost). The field is now inserted (anchored POC
  numbering) when the encoder slice has none. Reachable on progressive non-IDR
  DVB material whenever a cut lands on a POC seam outside the encoder bridge
  window (~1 in 3 probed cut positions). Interlaced unification cuts
  (MBAFF/PAFF, encoder poc_type 0) are byte-identical to before; the standard
  seam path is untouched (byte-identical). New diagnostic harness:
  `tools/diag/test_smartcut_seam`.

- **MPEG-2: no more phantom start codes past the end of file** —
  `TTFileBuffer::readByte()` never threw at EOF and returned stale ring-buffer
  bytes past `writePos`. The header parser could read a phantom
  `picture_start_code` a few bytes before the file end, truncating the last
  slice of a copied cut (visible as `ac-tex damaged` on the final macroblock).
  `readByte()` now throws `StreamEOF` (the contract the array variant already
  implemented) and the start-code scanner stops when fewer than 4 bytes remain.

- **MPEG-2: cutting the file tail no longer crashes** — a cut-in on a non-I
  frame with no I-frame following (recording truncated mid-GOP) drove
  `encodePart()` with an invalid range and aborted via an uncaught exception
  (SIGABRT). `getCutStartObject()` now re-encodes the whole remaining range in
  that case. All non-tail cuts verified byte-identical.

### Changes

- **Dead-code audit, first pass: ~2 200 lines removed** — orphaned files
  (including two unused dialogs and their `.ui` files), the unused
  `TTMessageBox`, dead marker CRUD, pre-refactor smart-cut helpers, the
  `TTStreamPointCutDerivation` subsystem, and dead methods across
  avstream/list/provider/GUI classes. Verified by clean rebuilds and a
  bit-identical package QC build. New reusable audit tooling lives in the
  global skill collection.

- **Tux attribution added** — `CREDITS.md` (Larry Ewing, The GIMP), a README
  credits pointer, and a `debian/copyright` paragraph for the bundled
  `ui/pixmaps/Tux.svg`. The application logo itself contains no Tux.

### Known issues

- **H.264/H.265 smart cut: the re-encode → stream-copy seam damages the
  copy-start keyframe's leading pictures** on IDR-free open-GOP material
  (all ARD/ONE HD): up to reorder-depth corrupt frames (H.264) or silently
  dropped RASL frames (H.265) per cut-in. Confirmed and measured this cycle
  (defect A in `docs/code-map/smart-cut.md`); the fix needs its own design
  round and is the next major work item. Pre-existing in all earlier releases.

## v0.74.0 (2026-07-12)

**MPEG-2 B-frame cut-out fix, ttcut-demux duration fix + ES-only mode, smart-cut seam consolidation**

### Changes

- **ttcut-demux: the normalized-MKV mode is gone** — elementary-stream demux
  (the TTCut workflow) is now the only mode and the default; `-e` is still
  accepted for compatibility. The MKV mode dated from the v0.52 initial
  import and required mkvmerge, which nothing else needs anymore.

- **H.264 smart cut: IDR copy-starts are no longer frame_num-patched** — when the
  stream-copy section after a re-encoded head begins with a true IDR, the old code
  patched `frame_num` into every copied AU including the IDR itself (`frame_num != 0`
  on an IDR violates H.264 7.4.3; decoders tolerated it). An IDR resets
  `PrevRefFrameNum`, so no bridging is needed there at all. Decoded output is
  byte-identical (verified via framemd5 on a purpose-built IDR-seam cut); all
  non-IDR material cuts bit-identically to before. Rare in practice: DVB broadcasts
  carry few true IDRs (ARD none at all), so most seams start on non-IDR I-slices
  and are unaffected. Also fixed: a non-IDR keyframe whose `frame_num` wrapped to 0
  is now bridged in the SPS-unification path (was skipped).

### Fixes

- **ttcut-demux: video duration is measured from the video PTS span**, not the
  container span — fixes an inflated frame count, over-padded audio, and a
  circular drift report on recordings whose audio leads the video (the span
  start uses the stream's first decodable frame, excluding open-GOP leading
  B-frames). The "defective regions" warning for doubled-PTS pictures is
  reworded (field pairs are legitimate). TTCut now prefers the MPEG-2 parser's
  field-pair list over the .info heuristic for audio time correction and labels
  confirmed field-pair clusters "Feldpaare:" (no warning dialog when every
  cluster is a confirmed field pair).
- **MPEG-2: cut-out on a B-frame no longer loses up to M-1 frames** at the end
  of the segment. A block in `getCutEndObject()` (introduced unnoticed in an
  i18n commit) suppressed the tail re-encode based on a display-index vs.
  bitstream-order mixup; the "duplicate frames" case it claimed to prevent was
  disproved empirically (structural argument + A/B runs over 8 cut-out
  positions, see `tools/diag/test_mpeg2_cutout`).

### Internal

- Smart cut: the SPS-unification branch decision now probes the encoder's
  real POC parameters (throwaway libx264 open, SPS from extradata) instead
  of assuming `log2_max_poc_lsb=4`; the constant remains only as a fallback
  and the real per-segment SPS is cross-checked against the probe. Measured
  along the way: libx264 uses poc_type 2 for progressive bf=0 encodes (the
  everyday case — seam continuity there is EOS + frame_num, unchanged).
  Verified byte-identical on MBAFF/IDR-seam/progressive/HEVC reference cuts.
- Audio-cut chain consolidated onto `TTAVData::buildVideoKeepList` +
  `cutAudioTracks` (five producers + the drift-only site; bit-identical audio
  payloads verified on MPEG-2/MP2 and H.264/AC3 cuts).
- Smart-cut seam helpers: the two encoder→copy `frame_num` bridges unified into
  `bridgeFrameNum`, the four EOS-emit sites into `writeEos`; removed the
  unreachable `processSegment` "PAFF fallback" branch (+ dead IDR-injection
  helpers) and the write-only `ReencodeContext::realStartAU` field.
- MPEG-2: `picture_coding_type` magic numbers replaced by `enum Mpeg2PicCoding`.
- New diagnostic `tools/diag/probe_copystart` (classify copy-start keyframes,
  list IDRs).

## v0.73.0 (2026-07-10)

**Burst detection: crash fix, a threshold slider that finally works, and honest limits**

### Fixes

- **Crash when updating a cut on AC3 with per-frame channel-mode changes** —
  `detectAudioBurst()` looped over the decoder context's channel count, but an AC3 stream
  may change `acmod` from frame to frame (e.g. 5.1 → 2.0). For a 2-channel frame in a
  6-channel context, `frame->data[2]` is legitimately `NULL` for planar formats, and the
  interleaved stride over-read past the frame. The per-frame channel count
  (`frame->ch_layout.nb_channels`) is now used. Moving a cut's in/out point and pressing
  Update no longer segfaults on such streams.

- **AC3 format-change hint vanished from the cut list after opening the settings dialog** —
  column 5 is written by two producers: `updateBurstIcon()` sets it (and clears it when
  there is no burst), `updateAcmodIcon()` appends to it. Their call order was an implicit
  contract, and `refreshBurstIcons()` — invoked unconditionally when the settings dialog
  closes, even on Cancel — called only the first one. The "AC3 start/end" hint therefore
  disappeared until the cut was edited again. Both now go through a single entry point,
  `updateHintColumn()`; `refreshBurstIcons()` is renamed `refreshHintIcons()` because it
  refreshes both hint kinds. Also fixes a stale text left behind in the hint column when a
  cut has no audio track.

- **Burst detection: threshold slider had no effect below 20 dB** — `detectAudioBurst()`
  enforced a hardcoded 20 dB relative threshold while `applyBurstDeltaFilter()` re-tested
  the same quantity against `burstMinDeltaDb`. Since a filter can only reject, never
  admit, any setting from 0 to 20 behaved identically. The threshold is now passed into
  the detector and the post-filter is gone; values 1–19 finally work. Verified on DVB
  reference material: a boundary with a 10.94 dB delta is reported at `--min-delta 10`
  and suppressed at 20, where before the rewrite it was structurally always missed.

- **Burst detection now reports the burst peak** — the detector returned the *first*
  chunk above the threshold; it now returns the **peak** of the tested chunks, so the
  level shown in the warning tooltip is the audible peak rather than a point on the
  onset ramp (which climbs 38–51 dB within a single 32 ms audio frame). This changes
  the *displayed* level only, not which cuts are flagged: both detection conditions are
  monotone in level, so peak and first-hit agree on detection. The absolute −40 dB
  audibility gate keeps its value and is now documented in the code.

### Behaviour change

- **`burstMinDeltaDb = 0` now disables burst detection.** Previously it skipped the
  post-filter, which left the detector's own 20 dB threshold in force — 0 therefore behaved
  exactly like 20. Anyone who had 0 configured will see no burst warnings until they set a
  value ≥ 1. The setting is now also short-circuited before the audio file is opened.

### Documentation

- **Burst detection is documented as approximate** (`TODO.md` → Known Limitations). It
  reliably flags a loud advertising burst reaching the cut boundary, but its resolution is
  limited by design and a missing warning does not mean the cut is clean. Every stated limit
  is measured: time resolution is one audio frame (32 ms, so short transients average away),
  only the outermost two chunks (~64 ms) of the 200 ms window are tested, an untested loud
  chunk raises the context median and thereby makes detection *less* sensitive, and the
  −40 dB audibility gate is cleared by under 4 dB by two of three real bursts.

### Internal

- New developer tools, not part of the application build: `tools/ttcut-burst-probe` calls
  `detectAudioBurst()` directly for a single cut boundary, and `tools/burst-analysis` scans
  a whole stream for candidate boundaries. Together they turned statements about the
  detector's thresholds into measurements — and disproved two of them.

## v0.72.2 (2026-07-06)

**Fixes: default audio track flag and P-frame navigation**

### Fixes

- **AC3 audio track not marked as default in the output MKV** — `addAudioInputs()`
  copied only the codec parameters (`avcodec_parameters_copy()` does not carry the
  stream disposition), so all audio output streams were muxed with an empty
  disposition. The libav matroska muxer then marked *no* audio track as default,
  leaving e.g. an AC3 track (or any track after the first) without the default
  flag. Every audio track now gets `AV_DISPOSITION_DEFAULT`, so the player selects
  a track according to its own language/codec preferences. Applies to both the ES
  cut and the audio-only mux via the shared helper.

- **P-button navigation stuck at the last I-frame** — jumping to the last I-frame
  and then pressing the P (next P/I frame) button did nothing. `moveToNextPIFrame()`
  chose the nearer of the next I- and P-frame with a plain minimum, but the index
  search returns `-1` when no such frame follows, and `-1` won every comparison —
  so with no further I-frame the result was `-1` and the position stayed put even
  though P-frames still followed. The nearer frame is now selected only among valid
  positions; `moveToPrevPIFrame()` was made symmetric for clarity.

## v0.72.1 (2026-07-05)

**Fix: H.264 open-GOP streams no longer hang on load**

### Fixes

- **H.264 open-GOP cold-start leading pictures** — a demuxed H.264 elementary
  stream whose first coded picture is a non-IDR open-GOP I-frame with leading
  pictures (`I B B B P …`) hung TTCut-ng at load ("Frames werden verarbeitet…
  99 %"). The leading B-frames display *before* the first I and reference a GOP
  before it that does not exist at stream start, so a conforming decoder drops
  them — but the display-order map still ranked them, so `decodeFrame(display 0)`
  waited for a frame the decoder never emits and drained the entire file to EOF,
  retrying forever. The map now marks these cold-start leading pictures as
  dropped (POC-based, mirroring the existing HEVC RASL handling), so loading,
  navigation, search, and the frame-accurate cut all agree with the decoder.
  Affects e.g. ZDF-neo and Das-Erste-HD 720p50 recordings. Regression introduced
  in v0.72.0.

## v0.72.0 (2026-07-05)

**Frame-accurate H.264/H.265 smart cutting, display-order correctness, and correct playback/output timestamps**

### Features

- **Context-relative audio-burst detection** — the burst filter now compares
  each candidate against its local surroundings (RMS median of the neighbourhood)
  instead of a fixed absolute dBFS threshold. This catches the quieter
  real-world advertising bursts that the old absolute filter silently missed,
  without flagging normal loud passages. A new setting *"Minimum burst jump
  above surroundings (dB, 0 = off)"* (default 20) in the audio settings tab
  controls the sensitivity, and the cut list's burst icons now refresh
  immediately when settings are saved — no preview run required.
- **Single frame-index scan** — the reference video stream now builds the frame
  index once and shares it with the still-image window and frame search
  (`TTH26xVideoStream::provideFrameIndexTo`), instead of each consumer
  re-scanning the stream. Fewer redundant passes, one authoritative index.
- **`--auto-cut` runs unattended on burst-containing projects** — the burst
  warning at the final cut is logged instead of blocking on a modal dialog when
  running headless, so batch cuts no longer hang waiting for a click.

### Fixes

- **HEVC frame numbers now match the decoder/player** — the display-order map
  ranked the first CRA's RASL leading pictures, which every conforming decoder
  (ffmpeg, mpv) drops because they reference frames before the random-access
  point. That inflated the HEVC frame count and shifted every frame number by a
  constant (e.g. +7 on a reference DVB stream) relative to playback. These
  undecodable leading pictures are now dropped from the display dimension, so
  the still image, frame search, the cut, and the navigable frame count all
  agree with ffmpeg/mpv display order. Detection is dynamic (NAL type +
  HEVC `NoRaslOutputFlag` rule: first IRAP / post-EOS / BLA); the count is never
  assumed. H.264 and MPEG-2 are unaffected (no RASL NAL types). Verified end to
  end: `decodeFrame(N)`/search/cut all land on ffmpeg display frame N
  (Pearson r ≈ 1.0), and a full HEVC cut starts exactly at the selected
  display frame (no leading advertising/logo frames).
- **Frame-accurate cut-out** — H.264/H.265 smart cut used to include frames
  that *display* after the cut-out point (B-frame reorder leaked them into the
  contiguous decode-order stream-copy), causing extra trailing frames at
  segment ends (e.g. a stray advertising frame at a film→ad boundary) and
  accumulating A/V drift. The cut-out is now frame-accurate via a tail-GOP
  re-encode (forced-IDR), symmetric to the frame-accurate cut-in. Each segment
  outputs exactly `cutOut − cutIn + 1` display frames, so A/V sync is automatic.
  Verified: MBAFF full cut frame-exact with ~1-frame end A/V; PAFF A/V drift
  reduced (376 → 232 ms vs the prior baseline).
- **Frame-accurate cut-in** — cut positions are now display positions end to
  end, converted to access-unit (decode) indices through an authoritative
  display↔decode map (`TTDisplayOrderMap`, built from the libav parser's
  `output_picture_number`, no decode pass). This removes the prior mixed-index
  cut-in offset where a cut started a few display frames late inside the
  programme.
- **Correct frame timestamps in the output MKV (display-PTS)** — smart-cut
  elementary-stream video was muxed with decode-order timestamps, so the
  resulting MKV carried non-monotonic display timing. The muxer now assigns
  display-order PTS for H.264/H.265 (preview and final cut) and for MPEG-2
  (derived from `temporal_reference`), while DTS stays in decode order. Players
  and downstream tools now see the correct frame timing.
- **Smoother H.264/H.265 playback (no ±140 ms jitter)** — the temporary
  playback MKV was muxed with decode-order PTS, so the current-frame player
  re-timed video against the correct audio clock and frames appeared up to
  ±140 ms early/late in a B-pyramid pattern. The temp MKV now carries
  display-order PTS, and the play-start / timecode / stop-position conversions
  are coupled to it. A/V sync verified objectively (lip-closure ↔ audio dip
  alignment: 0 ms).
- **POC-domain seam at re-encode → stream-copy transitions** — per-segment SPS
  unification plus POC anchoring on the minimum display-POC of the first
  stream-copy GOP removes the picture-order-count mismatch that could interleave
  frames at a segment seam.
- **First-segment stream-copy no longer leaks leading pictures** — the
  first-segment override could include display-order pictures from before the
  cut-in; it is now skipped when the segment is folded into a re-encode.
- **H.264/H.265 preview audio drift** — preview audio is now routed through the
  same `planAudioCut` path as the final cut, so preview A/V matches the result.
- **New Project no longer silently overwrites the previous project file** — a
  fresh project could reuse the previous file path and overwrite it without
  warning.

### Changes

- The absolute burst threshold setting (`burstThresholdDb`) is replaced by the
  context-relative `burstMinDeltaDb` (see Features). The obsolete key is cleaned
  up automatically on load.
- Burst UI strings converted to English source with a German translation, in
  line with the project-wide i18n convention.
- New maintained data-flow maps under `docs/code-map/` (frame-order,
  burst-detection); `docs/` is excluded from the Debian package build.

## v0.71.0 (2026-06-03)

**libmpv in-process render backend (native Wayland), new playback player, H.264/H.265 playback fixes**

### Features

- **libmpv in-process render backend** — playback now renders through
  the MPV_RENDER_API (OpenGL) inside a `QOpenGLWidget` instead of
  launching mpv as a child process embedded via `--wid`. TTCut-ng runs
  natively on Wayland without the `QT_QPA_PLATFORM=xcb` workaround. The
  IPC-socket path is gone entirely. New classes: `ITTMpvBackend`,
  `TTMpvLibBackend`, `TTMpvRenderWidget`, `TTMpvWrapper`; the old
  `TTVideoPlayer`/`TTMplayerWidget` were removed.
- **Playback controls** — combined Play/Stop toggle button, fast
  forward / reverse (±2×/±4×) with auto-mute above 1×, and a live
  timecode that runs with the mpv clock during playback.
- **Faster re-play** — the temporary playback MKV (H.264/H.265 ES has no
  timestamps, so it is muxed into an MKV before playback) is now cached
  across STOP→PLAY cycles. Re-playing the same source starts instantly
  instead of re-muxing the whole stream (~5 s). The cache is invalidated
  by a source fingerprint (video + audio path) and cleared on source
  change / close. The temp file is now uniquely named
  `ttcut-ng_playback_temp.mkv`.

### Fixes

- **Advertising flash on PLAY** (H.264/H.265) — the app frame index is
  decode-order while mpv seeks by display time; PLAY landed on the GOP
  keyframe before the cut-in (typically an ad frame). The display
  position is now derived from the frame actually decoded, so playback
  starts on the selected frame.
- **First PLAY no longer fails** — the render context is created at
  stream open so the very first PLAY no longer hit "No render context
  set" and stayed black.
- **PAFF playback jump** — the decode-order tag now counts per frame
  instead of per packet (PAFF has two field packets per frame), removing
  a large position jump on PAFF streams.
- **Frame "flicker" on play↔still switch** — the still-frame widget lost
  its stray ~2 px white frame border (a stylesheet overrode
  `setFrameShape(NoFrame)`), so the still and the mpv frame are now
  pixel-congruent.
- **MPEG-2 field-picture stop position** — play/stop position drift
  corrected via field-picture index correction.

### Changes

- The still-frame on STOP is taken from the last actually rendered mpv
  frame instead of the (ahead-running) playback clock, reducing the
  stop jump from ~16 to ~5 frames. The ~5-frame remainder is an inherent
  `vo=libmpv` pipeline depth (documented in TODO.md / Known Limitations).
- `hwdec` defaults to `no` (env-overridable via `MPV_HWDEC`) to avoid a
  Mesa/RDNA4 VA-API decode bug; CPU decode is fine at 1080p25.
- Build dependencies: `libmpv-dev`, `libqt5opengl5-dev`.

## v0.70.0 (2026-05-20)

**Settings dialog and Cut-Dialog overhaul, persistent/transient settings split, English UI source strings**

### Features

- **Settings dialog redesign** — the former 4-tab dialog is now a
  7-category sidebar: Navigation, Search & Preview, Audio & Language,
  Encoder, Multiplexing, Paths, Logging. Sidebar labels and tooltips
  reworked, the last-used category is restored on reopen.
- **Reset-to-defaults buttons** in each Settings category and in the
  Cut-Dialog. Each button restores the compile-time defaults for its
  own page only.
- **Persistent/transient settings split** — the encoder pipeline now
  reads transient working values (`encoderXxx()`), so a one-off change
  in the Cut-Dialog no longer overwrites the app-wide codec defaults.
  Seven `working*` variants added for mux/audio settings.
- **Cut-Dialog** reduced from 3 tabs to 2; the output group box gained
  a per-codec container choice, persisted in the `.ttcut` project file
  (`MuxMode`, `Mpeg2Target`, `AudioOnlyFormat`).
- **Configurable default output directory** in the Paths category.
- **libav log routing** — `qDebug`/`qWarning` and libav's own log
  output are routed through `TTMessageLogger`, gated by a `logLibav`
  toggle.

### Fixes

- **Burst detection** ran on the wrong audio track when a project was
  loaded; it now targets the first audio track consistently.
- **Cut-Dialog dialog semantics** — closing via the window X now
  cancels instead of silently accepting, an overwrite confirmation was
  added for existing output files, and the spurious UI auto-connect
  `okButton → accept()` was removed so cancel paths are honoured.
- **Cut-Dialog Encoder tab** hides the empty preview-settings group box
  instead of showing a blank frame.
- **MPEG-2 preview clip regeneration** applies `planAudioCut` for
  parity with the full preview path, and applies the field-picture
  extras correction so the regenerated clip matches the full cut.
- **Infinite loop** in `transferCutObjects` at end-of-stream fixed with
  an end-of-stream guard.
- **TTMessageLogger** made thread-safe; a `qDebug` recursion via the
  installed message handler fixed.

### Changes

- **English UI source strings** — the Settings dialog (7 category
  widgets) and the Cut-Dialog are fully converted to English source
  strings, with German translations in `trans/ttcut-ng_de_DE.ts`. The
  unused, 96%-empty `ttcut-ng_en_US.ts` stub was removed.
- **`.prj` → `.ttcut` migration** — legacy `.prj` projects are migrated
  read-only to `.ttcut` on save. Old `.prj` files still load.
- **Dead code removal** — legacy `<Marker>` stream-point
  reconstruction, obsolete MPEG2Schnitt IDD-Files support, the unused
  `mpeg2_mplexed_video` stream-type enum value, and 11 dead settings
  removed; `stepArrowKeys` and `stepSliderClick` reanimated.
- Sidebar reordered (UI interaction → processing → output → system),
  the "Allgemein" category dropped, the fast-slider setting moved to
  the Navigation category.

## v0.69.0 (2026-05-14)

**Logging refactor, MPEG-2 A/V drift fix, ttcut-demux multi-file recovery, internal cleanup wave**

### Features

- **Logging subsystem toggles** — six TTSettings booleans gate `qDebug`
  trace logging per subsystem (Files-Tab → "Erweiterte Logging-Optionen"):
  `logFFmpegDecoder`, `logSmartCut`, `logMkvMux`, `logCutPipeline`,
  `logAVStream`, `logUI`. All trace sites default off; failure paths are
  rewritten as `TTMessageLogger::warningMsg` with `[warning][file:line]`
  format so they remain visible regardless of toggle state. ~310 qDebug
  sites across `extern/`, `data/`, `avstream/`, `gui/` and ~40 warnings
  triaged. Bit-identical MKV output verified after each phase via
  ffprobe show_packets diff on MBAFF synthetic test fixture.
- **H.264/H.265 equal-frame search** — `TTFrameSearchTask` now routes
  H.264 and H.265 streams through `TTFFmpegWrapper::decodeFrameYUV`
  instead of falling back to MPEG-2 only. Equal-frame lookup in the
  CutOut widget works on H.264/H.265 ES files.
- **10-bit / non-YUV420P slow-path** in `TTFFmpegWrapper::decodeFrameYUV`
  for HEVC Main 10 content that earlier returned a black image.

### Fixed

- **MPEG-2 field-picture A/V drift in gap-recordings** (11.85 s drift on
  affected files). `TTMpeg2VideoStream::createIndexList` now detects
  field-picture pairs in the index, and `TTAVData` loads the extra
  frame indices so audio cuts apply the correct per-segment offset via
  `countExtraFramesBefore()`. Verified on real DVB recordings: A/V sync
  perfect; the residual 104 ms end-PTS diff is a frame-duration
  asymmetry artefact, not real drift.
- **ttcut-demux multi-file VDR recordings**: audio extraction recovered
  from 40.9 s to full duration (2981 s on Two_Part_File). Concat-demuxer
  list file with absolute paths replaces the broken concat: protocol.
  Per-segment-boundary silence-insertion (or audio truncation) corrects
  the inhaltlicher A/V drift that surfaced after the audio-loss fix:
  new `detect_segment_boundaries()` bash function emits 4-field entries
  in the same CLASSIFIED_FILE format the existing audio-gap-fix uses;
  `repair_audio_with_silence_inserts` extended with signed silence_ms
  (positive = insert silence, negative = truncate audio).
- **Latent for-loop-i leak** in `repair_audio_with_silence_inserts`
  surfaced by the synthetic single-track multifile test. Three
  `for ((i = 0; i < n; i++))` without `local i` leaked `i = n` to the
  caller; the caller's outer `for i in "${!AUDIO_FILES[@]}"` then
  indexed `${CLASSIFIED_FILES[$i]}` past array bounds and aborted
  the script. Single-line `local i` fix.
- **Black-frame and scene-change search on HEVC 10-bit content**
  (Main 10). `TTFFmpegWrapper::isFrameBlack` and `buildHistogram` cast
  `mDecodedFrame->data[0]` to `uint8_t*` and indexed by column, so for
  yuv420p10le frames the byte-wise read aliased low/high bytes of
  consecutive 10-bit samples and the early-exit threshold (avg byte ≈
  32 for TV-range black Y=64) discarded every black frame. Both
  functions now detect luma bit depth via `av_pix_fmt_desc_get` and
  read 10/12-bit samples as `uint16_t` with right-shift to 8-bit space.
- **Frame rate detection for raw H.264/H.265 elementary streams.**
  `TTFFmpegWrapper::getStreamInfo` preferred libav's `avg_frame_rate`,
  which on raw ES files reports real/2 because the first GOP loses
  `bframes` display frames at the front to the B-frame reorder window.
  Now `r_frame_rate` (from SPS VUI timing) is preferred. PAFF/MBAFF
  streams keep their final progressive rate via the existing
  `frame_rate>30` correction in `tth26xvideostream.cpp:153`.

### Internal refactors

- **TTSettings God-Singleton refactor (Phase A+B)**: 30 commits
  (`6fa0e75..358cd32`). Six dead status vars deleted (Phase A); ~80
  persistent settings + ~318 call sites in 26 files migrated through
  TTSettings strangler-fig (Phase B). Legacy `gui/ttcutsettings.{h,cpp}`
  (~410 lines) removed. TTCut shrunk 281→127h / 367→213cpp. New
  `--auto-cut <out.mkv>` CLI flag enables headless QC regression.
  Bit-identical verified vs pre-refactor master (MBAFF/PAFF/H.265).
- **TTMessageLogger redesign**: lazy file open (constructor no longer
  touches filesystem), XDG default path (`~/.cache/ttcut-ng/logfile.log`
  instead of CWD), `enableLogFile(false)` honest (just suppresses file
  writes instead of side-effecting `logLevel = NONE`), 1024-byte stack
  buffer in eight overloads replaced with `QString` builders, thread-safe
  `getInstance()` via `std::call_once`.
- **reencodeFrames split** (`9f31ede`, squash-merged): 673-line function
  → 48-line orchestrator + 13 focused helpers (`computeDecodeRange`,
  `resetDecoderForSegment`, `selectFramesPAFF`/`selectFramesNonPAFF`,
  `parseEncoderSpsFromPacket`, `transformEncoderPacket`, `applyPocDomainFix`,
  …). Per-call state in `ReencodeContext` POD with RAII destructor.
  Bit-identical encoder packet output verified on MBAFF/PAFF/HEVC.
- **buildFrameIndex split** (`38bb6ea`): ~300 lines → ~15-line
  orchestrator + 6 helpers. PAFF-merging moved from inline-while-scan
  to post-process on raw index. Bit-identical CSV-validated.
- **mux() refactor** (`bb218bd`): setup/PAFF helpers extracted; audio
  input shared with `muxAudioOnly`; dead container-remux path removed.
- **TTH26xVideoStream base class** (`c95cc19`): TTH264VideoStream and
  TTH265VideoStream consolidated onto a common parent.
- **GUI threading + search performance** (`d20a070`): TTSearchTask
  base class moves black/scene/logo workers off the GUI thread.
  `setSearchMode` flag enables direct keyframe-seek (~28× less decode
  work). Coordinator + parallelMap with N sub-decoders
  (`TTSettings::searchWorkerCount`, default 4). MBAFF search jumped
  from ~1-2 fps to ~120 fps; HEVC 4K CRA-only sees modest improvement
  bounded by memory bandwidth.

### Security audit follow-up

Twenty-two of 25 findings from the 2026-05-01 audit fixed across
~30 commits (`eb04368..a01f11e`): path/list-size validation on
project/info input, hardened stream-parser bounds, libav return-value
checks on all media-IO paths, exception-by-value/catch-by-const-ref,
plug RGB frame buffer leak, plug MPEG audio probe leak, fix
searchTimeIndex precedence bug, guard cut/marker XML parsers, fix
four GUI bugs (header guard, double-free, dead cleanup, null deref),
drop broken-by-design `TTFileBuffer::readArray()`, route mux() error
paths through cleanup label.

### Tooling

- **Multi-codec test video generator** (`tools/test-videos/`):
  `make_test_video.sh` produces synthetic test files with known
  black-frame/scene-change/logo markers across HEVC 4K Main 10
  (CRA-only Open-GOP), H.264 1080p progressive, H.264 1080i MBAFF,
  H.264 1080i PAFF (via JM Reference Encoder), MPEG-2 PAL DVB-SD,
  MPEG-2 720p progressive, and MPEG-2 576i field-picture. Plus
  MPEG-2 576i multifile variant for VDR multi-file demux tests.
- **ttcut-demux improvements**: FFMPEG_INPUT_ARGS array unifies
  all ffmpeg invocations; A/V-sync-aware audio gap detection with
  marker emission; centralised audio codec→extension mapping.
- **`tools/vdr-demux-example.sh`**: decodes VFAT character escapes
  (`#3A → :`, `#3F → ?`) in path components.
- **`tools/test-videos/paff.cfg`** IDRPeriod tuned from 1500 to 25
  (every I-slice is now an IDR). Matches real DVB-PAFF cadence
  (Moon_Crash_(2022) IDR distribution analysis showed 1.2-1.3 s
  IDR cadence as dominant mode). The original IDRPeriod=1500 made
  the synthetic PAFF test file unusable for Smart Cut regression
  (only 2 IDRs in 120s).

### Tests

- All 170+ commits in this release built and run-tested with
  bit-identical MKV output verified at each major refactor checkpoint
  (TTSettings refactor, reencodeFrames split, logging refactor phases
  3-6). Smoke-tested on MBAFF synthetic, PAFF Moon_Crash_(2022), HEVC
  Designermode, and multiple VDR multi-file recordings.

## v0.68.0 (2026-05-01)

**Audio-only cut, audio-burst detection overhaul, cut-list/preview polish**

### Features
- Audio-only cut: the *Audio schneiden* button in the cut list now
  actually performs an audio-only cut. Previously it dispatched the
  same A/V cut path because the receiving slot dropped the
  `audioOnly` flag. New output-format selector with four presets:
  *Original codec (per track)* leaves per-track elementary streams
  in the cut directory; *Matroska Audio (.mka)* muxes all tracks
  into one MKA via the libav matroska muxer; *MP3* and *AAC* are
  reserved for re-encoding (currently fall back to ES with a
  warning until the encoding stage lands). The cut list also gains
  a fourth *Auswahl schneiden* button for selection-only audio cuts,
  symmetric to the existing A/V variant.
- Audio drift bounded to ±½ frame: each segment no longer loses
  0…2 audio-frame durations independently. The new feed-forward
  planning in `TTAVData::planAudioCut()` snaps once per segment
  and carries the per-segment residual into the next one, so
  cumulative drift stays bounded across the timeline. The cut
  list's *Audio-Drift* column now reflects what the actual cut
  produces, not a parallel estimate.
- Diagnostic tools (`make diag`): three small helper binaries —
  `check_idr`, `test_nalu_parser`, `test_au_types` — now build
  reproducibly under `tools/diag/` against the existing
  `obj/ttnaluparser.o`. Useful for inspecting GOP structure and
  Access-Unit types of arbitrary H.264/H.265 elementary streams.
- VDR demux example script (`tools/vdr-demux-example.sh`) now
  decodes VFAT character escapes (`#3A → :`, `#3F → ?`, etc.) in
  show names and neutralises stray slashes, so the demuxed file
  basenames are readable instead of `09x01_-_Ehekrise#3A_…#3F`.
- Cut entries can now be opened for editing by double-clicking the
  row in the cut list. Same effect as the existing context menu
  / toolbar Edit button.

### Fixes
- Audio-burst detection: same boundary-time at all three call
  sites (cut list, preview dialog, final-cut warning). Previously
  cut list and preview probed the raw frame index while the
  final-cut warning subtracted `countExtraFramesBefore`, so on
  streams with TS-corruption-induced extra frames a borderline
  burst could be flagged in one place but not the other. The
  preview dialog also missed CutIn warnings on the first cut and
  CutOut warnings on the last cut. New helpers
  `TTAVData::detectCutOut/InBurst()` apply the extra-frame
  correction and the threshold filter consistently in one place.
- Audio-burst detection window: post-boundary tail tightened from
  a hardcoded 48 ms to half an audio-frame (12 ms on MP2,
  16 ms on AC3). The prior tail plus extra reject-slack let the
  analyser inspect frames up to 72/80 ms past the cut, well
  beyond what frame-snapping can ever leak into the kept audio,
  and produced false-positive bursts on inaudible material.
- Burst-shift in the preview: clicking *Shift -1 Frame* on an
  MPEG-2 source now actually reloads the regenerated clip. The
  output path was being constructed with `.mpg` extension while
  the helper muxed to `.mkv`, so mpv started, failed to open the
  dead path, and silently bounced back to *Play*. Also fixes a
  latent file-index mismatch when the preview was launched in
  *transitions only* mode (the regen overwrote the wrong file).
- Burst-shift label colour reset: navigating between cuts after a
  successful shift no longer renders the next cut's burst warning
  in green. The orange-warning style is now reset at the top of
  every check, not only after a regenerate.
- Edit re-entry: double-clicking a different cut while another
  one is in edit mode now clears the previous row's highlight
  brushes instead of leaving two rows visually highlighted with
  inconsistent `editItemIndex` state.

### Changes
- QGroupBox titles are now centred application-wide via a
  one-line stylesheet in `main()`. The current Breeze default
  is left-aligned; the stylesheet pins the centred look across
  styles. Per-widget alignment overrides in `.ui` files (only
  `gbProcessView` today) still win.
- Two `gridLayout` name collisions in `ui/currentframewidget.ui`
  and `ui/avcutdialog.ui` resolved (renamed to
  `gridLayoutCurrentFrame` / `gridLayoutOutputOptions`); uic no
  longer prints "name 'gridLayout' is already in use" warnings
  on every build.

### Build / repository
- `tools/ttcut-pts-analyze` is now buildable on a fresh clone:
  the C source and its Makefile were tracked properly (they had
  been excluded by the global `Makefile` ignore pattern).
- `tools/` cleanup: dead one-off test programs from the v0.60.0
  libav migration (`test_es_smartcut`, `test_prj_smartcut`,
  `test_smartcut`) are gone; the still-useful diagnostic sources
  are consolidated under `tools/diag/`. The Python NAL test
  harness (`tools/nal-test-harness/nal-verify.py`) is now
  tracked and uses standard tempdir resolution.
- Working notes (implementation plans and design specs that used
  to accumulate under `docs/plans/` and `docs/superpowers/`) are
  no longer tracked; `ttcut-quality-check.py` defaults to the
  standard `tempfile` location instead of a developer-machine
  fallback path.

## v0.67.0 (2026-04-23)

**HEVC MKV output, UI cleanup, various fixes**

### Fixes
- MKV muxer: codec-aware NAL parsing. H.265/HEVC MKV output now contains
  both video and audio; previously the muxer parsed all NAL units as H.264,
  dropped every HEVC video packet as non-VCL, and silently wrote MKV files
  with only an audio track. `TTMkvMergeProvider` now receives the codec
  ID via `setVideoCodecId()` and dispatches parsing per codec (H.264, HEVC,
  MPEG-2 pass-through).
- Cut dialog: filename field updates live when the suffix checkbox, video
  codec, or output container changes. Previously the suffix was applied
  only once on dialog open; switching container from MKV to MPG after
  opening left the wrong extension in the field.
- cutVideoName session leak: first cut after app start no longer writes
  to a stale output path from the previous session. The global
  `TTCut::cutVideoName` is now reset in the new-project flow.
- mplex muxer: filenames with non-ASCII characters (umlauts etc.) are now
  passed correctly through the mplex call; previously UTF-8 was not
  preserved and the multiplex step failed.

### Changes
- Muxing tab UI cleanup: the muxing-program combo was relabeled, the
  non-functional MP4 output option was removed, and the mplex selection is
  now guarded for MPEG-2 only (it cannot be picked together with H.264 or
  H.265, because mplex does not mux those).
- Removed four inactive UI elements: the Chapters tab in the Settings
  dialog and in the Cut dialog (both spumux/DVD-authoring legacy, always
  hidden at construction time), the empty Configure Muxer button
  (leftover from the mplex-CLI era before v0.60.0), and the
  `videoFileInfo` widget in the main window (pinned to 0 pixels height,
  fully redundant with the video tree view columns). The orphaned
  `chapter_18.xpm` pixmap and the unused `TTCut::imgChapter` singleton
  are cleaned up along with them. A new TODO tracks a future custom
  MKV chapter editor.

## v0.66.0 (2026-04-12)

**Per-Track Audio Delay, Audio-Drift Display, Project Settings Persistence, Audio Language Preference**

### Features
- Audio list: Editable per-track audio delay (±9999 ms) via QSpinBox. Applied
  during audio cutting (keepList PTS offset) and preview for all codecs
  (MPEG-2, H.264, H.265). Persisted in `.ttcut` project files.
- Cut list: Column renamed from "Audiooffset" to "Audio-Drift". Shows
  accumulated audio frame boundary drift per cut, calculated during preview
  (first audio track). Displays "—" placeholder until preview is run.
- TTESInfo now parses per-track `audio_N_trimmed_ms` and `audio_N_first_pts`
  from `.info` files generated by ttcut-demux v0.65.2+.
- Project settings persistence: Output path, filename, suffix option, muxing
  settings (container, chapters, interval, delete ES), and encoder settings
  (preset, CRF, profile) are now stored per-project in the `.ttcut` file.
  On project load, these override the global defaults. On project close,
  globals are restored from QSettings. Old `.ttcut` files without settings
  load without error.
- Audio language preference: New setting (Allgemein tab) to configure a
  comma-separated list of preferred audio languages. Replaces the hardcoded
  system-locale sort. Accepts 2-letter (`de`), canonical 3-letter (`deu`),
  and alternative ISO 639-2 forms (`ger`, `fre`, `nld`, ...). Empty list =
  system locale (previous behavior).

### Fixes
- Fix: Dangling pointer in `closeProject()` caused segfault when opening a
  new video after a project was previously loaded.

### Fixes
- Fix: Audio list UI not refreshed after locale-based sorting — system language
  audio track (e.g., "deu") now correctly appears first after async stream
  loading completes.

## v0.65.2 (2026-04-08)

**ttcut-demux: Per-Track Audio Trim Fix**

### Fixes
- Fix: ttcut-demux used the first audio stream's PTS offset to trim all audio
  tracks. When tracks had different PTS offsets (e.g., MP2 at -384ms vs AC3 at
  -320ms from video), non-primary tracks were over-trimmed, causing A/V desync
  (64ms in typical SAT.1/RTL recordings with dual MP2+AC3 audio).
- Each audio track now gets its own PTS probe and individual trim value.
- The .info file includes per-track fields (`audio_N_first_pts`,
  `audio_N_trimmed_ms`) for diagnostics.
- Fix: Buffer overrun in `nextStartCodeTS()` when scanning past end of file
  during MPEG-2 TS start code search (Boyer-Moore loop missing EOF check).

## v0.65.1 (2026-04-07)

**H.264 Frame Display & Smart Cut Fixes**

### Fixes
- Fix: Cut-Out-Frame and Aktueller Frame showed different images for the same
  frame index due to Open-GOP B-frames decoding differently with warm vs cold
  DPB. seekToFrame() now seeks to the previous keyframe for DPB prefill, and
  the sequential decode optimization is disabled for consistent results.
- Fix: MBAFF SPS regression from PAFF commit — patchH264SpsReorderFrames()
  unconditionally inflated num_ref_frames and max_dec_frame_buffering to 8,
  causing "co located POCs unavailable" errors in MBAFF streams. Now
  conditional on isPAFF.
- Fix: Pre-existing frame_num gap after EOS in standard Smart Cut path caused
  "illegal short term buffer state" decoder errors, especially with small
  MaxFrameNum (32). frameNumDelta is now recalculated after re-encoding.

## v0.65.0 (2026-04-06)

**PAFF Smart Cut & Progress-Fix**

### Features
- H.264 PAFF (1080i50) Smart Cut: Frame-accurate cutting for DVB PAFF streams
  (separated field coding, used by kabel eins, DF1 HD, etc.)
- TTNaluParser: PAFF field-pair merging, independent PAFF detection
- SPS Unification: Rewrite encoder MBAFF output for source PAFF SPS compatibility
- EOS DPB flush + MMCO neutralization at re-encode/stream-copy transitions
  (all slice types I/P/B, first 32 AUs after EOS)
- PAFF-aware MKV muxing: field-pair PTS assignment, per-packet detection
- ttcut-demux: Correct frame rate detection for interlaced streams
- Audio file sorting by codec priority (AC3 first) then locale language

### Fixes
- Fix: Smart Cut progress bar was always 0% (task=0 bypassed TaskPool)
- Fix: Elapsed time display during Smart Cut (QElapsedTimer for non-task operations)
- Fix: MBAFF regression where ad frames appeared at cut boundaries (restore realStartAU filter)
- Fix: Frame repetitions at PAFF re-encode/stream-copy transition (overlap extension)
- Fix: Compiler warnings (unused variables, deprecated QLabel::pixmap, signed/unsigned)

### Changes
- Progress reporting standardized from permille (0-1000) to percent (0-100) throughout
- verify-smartcut skill: added top_block decoder error check

## v0.64.0 (2026-03-29)

**Logo-Erkennung, Pillarbox-Erkennung & UI-Verbesserungen**

### Features
- Logo-Erkennung: Senderlogo-Detektion via markad PGM-Import oder manueller ROI-Selektion
  mit Sobel-Edge-Profiling fuer Werbeblock-Navigation
- Logo-Profil-Persistenz in Projektdateien (.ttcut)
- Pillarbox-Erkennung: 4:3 Inhalt in 16:9 Containern (schwarze Balken links/rechts)
  mit 10-Sekunden-Hysterese, alle Codecs (MPEG-2, H.264, H.265)
- Fortschrittsdialog fuer Landezonen-Analyse (Prozentanzeige, Abbrechen-Button)
- Projektdatei-Endung: Neue Projekte speichern als `.ttcut` (`.prj` wird weiterhin geladen)
- ttcut-pts-analyze: mmap-basierter Start-Code-Scanner mit Multi-Thread Decode-Testing
  (ersetzt ttcut-esrepair)
- Smart Cut Performance: mmap Bulk-Write-Optimierung fuer Stream-Copy
- Extra-Frame-Korrektur fuer A/V-Sync und Quality-Check bei defekten MPEG-2 Streams

### Fixes
- Fix: Projektdatei-Parser behandelte LogoProfile/StreamPoint XML-Elemente als Video-Streams
- Fix: Zeitsprung zentriert auf aktuellen Frame mit Anker-basiertem Intervallfilter
- Fix: Alle 25 Security-Audit-Findings behoben (Bounds-Checks, Cleanup)
- Fix: H.265 false positives bei Decode-Testing (AV_EF_CAREFUL nur fuer H.264/H.265)

### Changes
- Redundante F-Buttons aus Navigation-Widget entfernt, Frame-Typ-Labels hinzugefuegt (I, P/I, B/P/I)
- Redundanter "Cut-Out setzen" Eintrag aus Schnittlisten-Kontextmenue entfernt, Eintraege neu sortiert
- Uebersetzungen aktualisiert (25 neue Strings)
- Tools in eigene Unterverzeichnisse verschoben, Debian-Build aktualisiert

## v0.63.0 (2026-03-22)

**Screenshot-Automation, Dirty-Tracking & Sicherheitsfixes**

### Features
- Screenshot-Automation: `--screenshots <dir> --project <prj>` CLI-Modus fuer automatisierte
  Wiki-Screenshots mit Testmedia-Generierung (`tools/ttcut-screenshots.sh`)
- Dirty-Tracking: Warnung bei ungespeicherten Projektaenderungen vor destruktiven Aktionen
- AC3 acmod Normalisierung beim MPEG-2 Schnitt (Stereo/5.1 Kanalwechsel)

### Fixes
- Fix: MPEG-2 Preview-Freeze beim Burst-Shift (Segmentgrenzen-Behandlung)
- Fix: Security-Audit Findings — Bounds-Checks und Cleanup (2 Critical, 6 High)
- Fix: Schnittliste Spalte 5 Header von "Burst" auf tr("Notice")/"Hinweis"
- Fix: Zeitsprung zentriert auf aktuellen Frame mit Anker-basiertem Intervallfilter
  (vorher: feste Seitengrenzen, aktueller Keyframe oft nicht sichtbar)

### Changes
- i18n-Standardisierung: Q_OBJECT Makros, englische Source-Texte, QString(tr()) Fixes
- Visueller Abstand zwischen Navigationswidget-Gruppen
- Inaktive UI-Elemente dokumentiert (Chapters-Tabs, Configure-Button, videoFileInfo)

## v0.62.0 (2026-03-18)

**Landezonen, Zeitsprung & Uebersetzungen**

### Features
- Landezonen (Stream Point Detection): Automatische Erkennung von Schwarzbildern, Stille,
  Audioformatwechsel (AC3 acmod), Szenenwechsel und Seitenverhaeltnisaenderungen (MPEG-2 4:3/16:9)
  mit Schnittvorschlaegen und Projektpersistenz
- Zeitsprung: Keyframe-basierter Thumbnail-Browser mit Seitennavigation, dynamischen
  Seitenverhaeltnis-Thumbnails, Intervallfilter und Fenstergeometrie-Persistenz
- Interaktive Schwarzbild- und Szenenwechsel-Navigation ueber Buttons im Navigationswidget
- Histogramm- und Szenenwechselanalyse in Video-Decodern (MPEG-2, H.264, H.265)

### Fixes
- Fix: ttcut-demux Audio-Padding zerstoerte AC3 per-Frame acmod (Stereo/5.1 Wechsel gingen verloren)
  - Padding nutzt jetzt anullsrc + concat stream-copy statt Vollre-Encoding
- Fix: B/F Navigationsbuttons sprangen zurueck zur Cut-In Position

### Changes
- Deutsche Uebersetzungen vollstaendig aktualisiert (165 fehlende Strings ergaenzt)
- TODO bereinigt: erledigte Eintraege entfernt (Quick Jump, AC3 Demux)

## v0.61.7 (2026-03-11)

**MPEG-2 MKV Muxing Fix + Settings Migration**

- Fix: MPEG-2 finaler Schnitt erzeugte MKV ohne Video (nur Audio)
  - Root Cause: `setDefaultDuration()` fehlte im MPEG-2 MKV-Mux-Pfad (`onCutFinished`)
  - Matroska-Muxer verwarf alle Video-Packets wegen fehlender Timestamps
- Fix: MPEG-2 MKV hatte falsches Seitenverhältnis (16:9 als 4:3 dargestellt)
  - Root Cause: Matroska-Muxer nutzt `stream->sample_aspect_ratio`, nicht `codecpar->sample_aspect_ratio`
  - SAR wird jetzt auf Stream-Level kopiert (ES-Mux und Container-Remux Pfade)
- Settings-Pfad von `~/.config/TriTime/TTCut.conf` nach `~/.config/TTCut-ng/TTCut-ng.conf` migriert

## v0.61.6 (2026-03-09)

**Audio Drift Fix bei B-Frame Reorder**

- Fix: Akkumulierender A/V-Drift (bis 448ms bei 4 Segmenten) bei H.264 Streams mit B-Frames
- Root Cause: B-Frame Display-Order-Mapping verschiebt CutIn-AU nach vorn, Video hat weniger
  Frames als die Audio-Schnittbereiche vorgeben
- Smart Cut meldet jetzt tatsaechliche Start-AUs pro Segment via `actualOutputFrameRanges()`
- Audio keepList-Startzeiten werden nach Video-Smart-Cut an tatsaechliche Video-Ausgabe angepasst
- Restdrift: 32ms (= 1 AC3 Frame, physikalisches Minimum bei Audio-Stream-Copy)

## v0.61.5 (2026-03-08)

**H.264 POC Domain Mismatch Fix**

- Fix: POC-Domain-Mismatch am Re-Encode/Stream-Copy Uebergang wenn Encoder-SPS (MaxPocLsb=16)
  und Source-SPS (MaxPocLsb=64) unterschiedliche Parameter haben
- Patch: poc_lsb im letzten Encoder-Slice wird korrigiert um PicOrderCntMsb-Wrap zu verhindern
- Case A/B vereinheitlicht: beide erweitern Re-Encode zum naechsten Keyframe
- Encoder-SPS wird aus Inline-NAL im ersten Encoder-Paket geparst (x264 ohne GLOBAL_HEADER)
- `findH264SpsInPacket()` Helper eliminiert Code-Duplikation
- Post-Patch-Validation mit Brute-Force-Fallback falls Modulo-Clamping Wrap re-introduziert

## v0.61.4 (2026-03-01)

**Smart Cut B-Frame Reorder Boundary Fix**

- Fix: B-Frame Reorder Delay verschiebt CutIn ueber Stream-Copy-Grenze
- `needsIDR` Parameter durch `adjustedStreamCopyStart` Output-Parameter ersetzt
- EOS NAL wird immer vor Stream-Copy geschrieben (DPB-Flush)
- Pre-Extension der Decode-Range vor dem Decode-Loop

## v0.61.3 (2026-03-01)

**Navigation/Auto-Save Trennung**

- Navigation-Buttons (B/I/P) in der Navigation-Leiste speichern nicht mehr automatisch
- Trennung von Navigation und Schnittpunkt-Setzen: Navigieren ist frei, Speichern nur
  ueber explizite Buttons

## v0.61.2 (2026-02-27)

**Shared VideoStream Position Fix**

- Fix: Shared videoStream Position-Korruption bei Navigation und Schnittpunkt-Bearbeitung
- Expliziter Positions-Parameter in `updateCurrentPosition()` und `checkCutPosition()`

## v0.61.1 (2026-02-26)

**Frame Position Sync Fix**

- Fix: Slider/Positions-Label sprangen zum CutOut bei Navigation-Buttons
- Synchronisation zwischen Slider und Navigation-Buttons korrigiert

## v0.61.0 (2026-02-25)

**H.264 Smart Cut Inter-Segment Stutter Fix**

- `forced-idr=1` + `AV_FRAME_FLAG_KEY` im Encoder: IDR statt Non-IDR I-Frame
- First-Segment Override: Seg 0 = pure Stream-Copy (Decoder startet leer)
- SPS-Inline-Patching mit `max_num_reorder_frames`
- EOS NAL Typ 10->11 (H.264), Typ 36->37 (H.265)
- `computeReorderDelay()` verbessert (20 GOPs)
- MKV Duration Fix
- Separate Preview-Encoder-Preset-Einstellung (Standard: ultrafast)

## v0.60.0 (2026-02-21)

**CLI-to-Library Migration**

- Entfernt: 1.882 Zeilen Dead Code aus ttffmpegwrapper.cpp
- Audio-Cutting: ffmpeg CLI -> libav stream-copy API (verlustfrei)
- MKV-Muxing: mkvmerge CLI -> libav matroska muxer (Container-Remux + ES-Mux)
- Playback-MKV: QProcess/mkvmerge -> TTMkvMergeProvider
- macOS Support-Code entfernt (Linux-only)
- mplex ist das einzige verbleibende externe CLI-Tool

## v0.59.0 (2026-02-21)

**Audio Boundary Burst Detection**

- Burst-Icon + Text in Cut-Liste bei Audio-Bursts an Schnittpunkten
- Preview: Burst-Warnung + "Shift -1 Frame" Button
- Warndialog fuer verbleibende Bursts beim finalen Schnitt
- burstThresholdDb Einstellung (konfigurierbar)
- Audio-Burst-Erkennung via libav (vorher ffmpeg CLI)

## v0.58.0 (2026-02-19)

**Non-IDR I-Frame Fix + Audio Quality**

- `analyzeCutPoints()` erkennt Non-IDR I-Frames -> `needsReencodeAtStart = true`
- EOS NAL Upgrade: H.264 Typ 10->11, H.265 Typ 36->37
- `writeParameterSets()` nach EOS NAL und vor Stream-Copy
- SSIM-Verbesserung: 0.761 -> 0.995
- Audio: Click False Positive Fix (-80dBFS Silence Floor)
- Audio: Duration Mismatch 122ms->6ms (Off-by-One Fix)
- H.264 Smart Cut Display-Order Mapping und Interlace-Support
- A/V Sync Offset Vorzeichen-Konvention korrigiert
- ttcut-demux: Bitrate-Autoerkennung via ffprobe

## v0.57.0 (2026-02-15)

**HEVC B-Frame Detection + Audio Fixes**

- Fix: ttffmpegwrapper.cpp hardcoded alle Non-Keyframes als P-Frames
- Echte `slice_type` Erkennung aus HEVC Slice Header Bitstream
- Fix: Cut-List Navigation und Cut-In/Out Editing
- Fix: Cut-Edit Navigation und First-Click Frame Display

## v0.56.0 (2026-02-14)

**AC3 Header Repair + .info Languages**

- Fix: `ttcut-ac3fix` Heuristik ">=384kbps + stereo = 5.1" war falsch
- Decode-Test vor Reparatur: ffmpeg Validierung
- Audio-Sprachen aus `.info`-Datei laden
- Fix: Verlustfreies Audio-Cutting via libav stream-copy
- Fix: Thread-Pool Deadlock, AC3 Parser Hang bei E-AC3

## v0.55.0 (2026-02-13)

**Security + Quality Fixes**

- Fix: Kritische Sicherheits- und Qualitaetsprobleme aus Code-Audit

## v0.54.0 (2026-02-13)

**AC3 Repair + Decoder Fixes**

- AC3 Header Repair in ttcut-demux integriert
- Fix: Decoder EOF Drain und Cut-List Spalten-Navigation

## v0.53.0 (2026-02-12)

**Smart Cut Improvements**

- Fix: ttcut-demux A/V-Sync fuer H.264/H.265
- Smart Cut Display-Order Fix, A/V Sync und 10-bit Support
- Smart Cut Quality Test Suite

## v0.52.0 (2026-02-08)

**Initial TTCut-ng Release (git)**

- Erste Git-Version basierend auf TTCut-ng 0.51.0
- Projektstruktur bereinigt, Build-Artefakte entfernt
- Deutsche Uebersetzungen erweitert (de_DE)
- Multi-Stream Audio/Subtitle Support mit Sprachcodes

## v0.51.0

**H.264/H.265 Playback + UI**

- H.264/H.265 Video-Wiedergabe mit A/V-Sync (via mpv + temporaere MKV)
- Interlace-Erkennung fuer MPEG-2 Re-Encoding
- Deutsche Uebersetzungen fuer zentrale UI-Elemente (de_DE)
- Video-Editing Farbschema (I=blau, P=gruen, B=orange)
- Theme-Icons via QIcon::fromTheme() mit Fallback
- ttcut-demux Multi-Core Optimierung (parallele Extraktion)
- Frame-Position wird beim Videowechsel beibehalten
- Encoder-Modus standardmaessig aktiviert
- Fix: Frame-Suche mit korrekter Referenz und HD-skaliertem Schwellwert
- Fix: Preview Prev/Next Button-Reihenfolge (waren vertauscht)
- Fix: Uebersetzungsdateien fuer installierte Pakete

## v0.50.3

- Fix: MPEG-2 Schnitt bei kurzen Segmenten ohne I-Frames
- Fix: build-package.sh Git-Info in Version

## v0.50.2

- Play-Button im Current-Frame Widget (mpv mit Audio)
- Previous/Next Cut Navigation im Preview-Dialog
- A/V-Sync Offset fuer demuxte Streams (.info)
- ttcut-demux: Timestamp-Reparatur (ffmpeg +genpts+igndts)
- Vim-Style Tastaturkuerzel (j/k/g/G/[/])
- Tastaturkuerzel-Hilfe (Help-Menue)
- Benutzer-Warnungen (ungesicherte Aenderungen, A/V-Laengendifferenz)
- Elementary Streams als Pflichtformat (kein automatisches Container-Demuxing)
- Fix: MPEG-2 Decoder Crash beim Rueckwaerts-Scrollen nahe Videostart
- Fix: Cut-Liste weisser Hintergrund bei Dark Themes
- Fix: Veraltete Preview-Dateien zeigten falsches Video
- Fix: Container-Erkennungsreihenfolge (mpegvideo vs. mpeg)
- Fix: Doppelte ES-Datei-Loeschung im Mplex-Provider

## v0.50.1

- VDR markad Marks-Datei Support in ttcut-demux
- VDR Marker Integration (Auto-Load aus .info-Dateien)
- Marker in Cut-Tab und Marker-Tab sichtbar
- Fix: Audio-Dateiname-Zaehler in ttcut-demux

## v0.50.0

**H.264/H.265 Smart Cut + ttcut-demux**

- H.264/H.265 framegenauer Smart Cut (TTESSmartCut)
  - Nativer NAL-Unit-Parser (TTNaluParser) mit mmap I/O
  - Re-Encode partieller GOPs an Schnittpunkten (~0,5% der Frames)
  - Stream-Copy vollstaendiger GOPs (kein Qualitaetsverlust, ~99,5%)
  - Audio-Cut via libav stream-copy
  - MKV-Ausgabe mit Kapitelmarken
- ttcut-demux: TS-Demuxer fuer H.264/H.265
  - Elementary-Stream-Output mit .info Metadaten
  - Audio Padding/Trimming fuer A/V-Sync
  - VDR Marks Support
  - Filler-NALU-Entfernung
- Encoder-UI-Einstellungen an Encoder angebunden (CRF, Preset, Profil)
- Neues GUI-Layout mit TreeView-Widgets und Multi-Input-Stream-Support
- Batch-Muxing via Mux-Script-Generierung
- Debian-Paketierung und Desktop-Integration

## v0.40.0

- UI-Umstrukturierung: Cut-Liste 3-Spalten-Layout, Copy-Button, Tabs umbenannt
- Separater Subtitles-Tab im Hauptfenster
- Fix: Stream-Navigator zeigte keine Cut-Marker
- Fix: FFmpeg Encoding-Parameter
- Fix: Audiooffset-Spalte zeigte GUID statt "0"
- Subtitle-Support im XML-Projektdatei-Format

## v0.30.0

**SRT Subtitle Support**

- SRT-Untertitel-Support mit Preview-Integration (von Minei3oat)
- Auto-Loading: SRT-Dateien passend zum Videonamen werden automatisch geladen
- Preview-Overlay: Untertitel im Videobild via QPainter
- mpv Preview: Untertitel via --sub-file Parameter
- Schnitt: Untertitel werden zusammen mit Video/Audio geschnitten
- Migration von QGLWidget zu QImage/QPixmap (volle Wayland-Kompatibilitaet)
- Migration von transcode zu libavcodec API fuer Frame-Encoding
- Migration von mplayer zu mpv fuer Preview

---

## Legacy Releases (TTCut original, B. Altendorf 2005-2008)

### v0.20.4

- Release Candidate fuer 0.21.0
- Thread-Support und Thread-Abort
- Kleinere Bugfixes

### v0.20.3

- Thread-Support und Multi-Thread Progress-Dialog
- Native Style unter OS X
- Phonon fuer Previews (Linux und OS X)
- Multiple Input-Video Grundfunktion
- Cut-Out/Current-Frame mit QImage (kein OpenGL mehr noetig)
- Marker-Positionen pro Video, gespeichert im Projektfile

### v0.20.2

- Qt >= 4.4.3 erforderlich
- Phonon-Libs erforderlich
- AVData-Controller fuer Multiple-Video-Support

### v0.20.1

- Stabil unter OS X und Linux
- Umfangreiches Refactoring
- Unit-Tests und Valgrind-Pruefungen
- Fix: Memory Leaks und Buffer Overflows
- Neues XML-Projektdatei-Format

### v0.20.0

- OS X Support
- Neuer TTFileBuffer (Qt-basiert)
- Video-Stream-Analyse beschleunigt
- Speicherverbrauch reduziert

### v0.19.6

- Fix: Layout unter Qt 4.3.x
- Speicherverbrauch reduziert
- IDD-Leseleistung verbessert

### v0.19.5

- Fix: Audio/Video asynchron nach mehreren Schnitten
- Fix: Projektdatei-Extension anhaengen

### v0.19.4

- Fix: Ressourcen-Freigabe nach neuem Video/Projekt
- Fix: Crash bei langem Video nach kurzem
- Fix: Segfault bei Preview/Cut mit Encoder

### v0.19.3

- Elementary Cut-Stream nach Mplex loeschen
- Alle Audio-Dateien zu Video automatisch lesen
- Audio-Only-Cut implementiert
- Fix: Crash bei Video ohne Audio

### v0.19.2

- Fix: Deutsche Umlaut-Behandlung
- Progressbar fuer AC3/DTS Audio-Headerlist
- User-Abort waehrend Video-Cut
- Fix: Percent/Progress bei grossen Dateien

### v0.19.1

- Qt3-Support entfernt
- Fix: Aspect-Ratio-Wechsel (4:3 -> 16:9) bei Closed GOPs
- Direktes Mplexing nach Cut
- Mplex-Optionen im Settings-Dialog

### v0.11.2 - v0.11.4

- Qt3-Support vollstaendig entfernt
- GUI in .ui-Dateien
- Stream-Navigator fuer Cut-Visualisierung
- Fix: Cut-Liste bei neuer Cut-Range
