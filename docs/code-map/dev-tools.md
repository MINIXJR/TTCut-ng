---
base_commit: 8d12a06237989657b31436ab6a0ed016ad583e55
last_verified: 2026-12-06
sources:
  - build-package.sh
  - tools/paths.sh
  - tools/dev-links.sh
  - cmake/PathGuard.cmake
  - tools/diag/CMakeLists.txt
  - tools/diag/gate_paths.sh
  - tools/diag/fixtures.sh
  - tools/diag/corpus.sh
  - tools/diag/gate_corpus_mirror.sh
  - debian/rules
  - tools/ttcut-screenshots.sh
  - tools/ttcut-test.ttcut
  - tools/ttcut-repair-test.ttcut
  - tools/diag/gate_screenshots_repair.sh
  - tools/diag/run-gates.sh
  - gui/ttcutmain.cpp
  - gui/ttcutmainwindow_headless.cpp
  - gui/ttcutaboutdlg.cpp
  - gui/ttcutaboutdlg.h
  - tools/test-videos/make_test_video.sh
  - tools/test-videos/inject_fieldpictures.py
  - tools/test-videos/paff.cfg
  - tools/test-videos/EXPECTED.md
  - tools/burst-analysis/burst_analysis.py
  - tools/burst-analysis/README.md
  - tools/ttcut-burst-probe/main.cpp
  - tools/ttcut-burst-probe/CMakeLists.txt
  - tools/ttcut-burst-probe/README.md
  - CMakeLists.txt
  - extern/ttaudiocutter.cpp
---

# Code Map: Developer tools (package, screenshots, test material, burst aids)

**Scope:** the scripts and small programs a developer runs by hand and that
are not shipped: the Debian package build (`build-package.sh`), the wiki
screenshot run (`tools/ttcut-screenshots.sh` with the application's
`--screenshots` mode), the one definition of where development files lie
(`tools/paths.sh`, with the links and the CMake guard that follow it), the
generator of test videos
(`tools/test-videos/`), and two measuring aids for the burst detector
(`burst_analysis.py`, `ttcut-burst-probe`). Separate flows; they share
the Tux artwork and the two fixture directories that the gate runner reads.

**Neighbours, not part of this map:** the gates and harnesses themselves
(`tools/diag/`, table in `run-gates.sh`); the shipped tools
([ttcut-demux.md](ttcut-demux.md), [ttcut-ac3fix.md](ttcut-ac3fix.md),
[demux-helpers.md](demux-helpers.md), [quality-check.md](quality-check.md));
the detector the burst aids look at ([burst-detection.md](burst-detection.md));
what the screenshot mode does to the loaded project
([stream-open-project-load.md](stream-open-project-load.md),
[stream-points.md](stream-points.md)).

## Data flow

Legend: solid = data, dashed = trigger / configuration.

```mermaid
flowchart TD
    VER["CMakeLists.txt<br/>project VERSION"]
    PKG["build-package.sh"]
    CONF["~/.config/ttcut-ng-dev.env<br/>or environment"]
    PATHS["tools/paths.sh"]
    LINKS["dev-links.sh"]
    GUARD["cmake/PathGuard.cmake"]
    BUILD["build<br/>link or directory"]
    BDIR["build copy<br/>$TTCUT_PACKAGE_DIR/ttcut-ng-VERSION"]
    RULES["debian/rules"]
    DEB["Debian package"]
    ENV[".env<br/>APT_PUBLISH_*"]
    APT["reprepro repository<br/>other host"]

    SVG["ui/pixmaps/Tux.svg"]
    SHOT["ttcut-screenshots.sh"]
    TDATA["$TTCUT_SAMPLES<br/>tux_test.*, tux_repair.*"]
    APP["ttcut-ng --screenshots<br/>runScreenshotMode"]
    PNG["ttcutng-*.png<br/>temporary directory"]
    WIKI["wiki images"]
    DOCPNG["docs/MainWindow.png"]

    MTV["make_test_video.sh"]
    INJ["inject_fieldpictures.py"]
    JM["JM lencod<br/>outside the repository"]
    CACHE["$TTCUT_VIDEOS<br/>tux_*"]
    FIX["tools/diag/fixtures.sh"]
    NAS["$TTCUT_FIXTURES_NAS"]
    GATES["run-gates.sh<br/>gate scripts, harnesses"]

    BA["burst_analysis.py"]
    BP["ttcut-burst-probe"]
    DET["TTAudioCutter::detectBurst"]

    CONF -->|"base places"| PATHS
    PATHS -->|"TTCUT_WORK"| LINKS
    LINKS -->|"creates the link"| BUILD
    PATHS -->|"--print"| GUARD
    GUARD -. "refuses to configure" .-> BUILD
    PATHS -->|"TTCUT_PACKAGE_DIR"| PKG
    PATHS -->|"TTCUT_DIAG_BIN"| GATES
    BUILD -->|"build/diag programs"| GATES
    VER -->|"version"| PKG
    PKG -->|"rsync of the working tree"| BDIR
    BDIR -->|"dpkg-buildpackage"| RULES
    RULES --> DEB
    ENV -. "publish target" .-> PKG
    DEB -->|"scp, publish script via ssh"| APT

    SVG -->|"artwork"| SHOT
    SHOT -->|"video, audio, .info, project"| TDATA
    TDATA -->|"--project"| APP
    SHOT -. "--screenshots DIR" .-> APP
    APP --> PNG
    WIKI -->|"copied by hand"| DOCPNG
    PNG -->|"changed files only"| WIKI
    TDATA --> GATES

    SVG -->|"artwork"| MTV
    MTV -->|"frame-coded PAL stream"| INJ
    INJ -->|"field-picture stream"| CACHE
    MTV -->|"raw YUV"| JM
    JM -->|"PAFF stream"| CACHE
    MTV -->|"streams, audio, projects"| CACHE
    CACHE --> GATES
    NAS -->|"newer or missing files"| FIX
    FIX -->|"sync before a run"| CACHE
    FIX -->|"sync before a run"| TDATA
    FIX -->|"publish what was generated"| NAS
    GATES -. "sync, name pending files" .-> FIX
    SHOT -. "publish" .-> FIX
    MTV -. "publish" .-> FIX

    BA -->|"candidate boundaries"| BP
    BP -. "one boundary" .-> DET
```

## Edge semantics

| From → To | What crosses (data / order / invariant) |
|---|---|
| `VER` → `PKG` | The version is taken with `grep` from the single line `project(ttcut-ng VERSION …)`; an empty result ends the script. Package version = `VERSION+git<commit date>.<commit count>.<short hash>~<distribution>` — dots, no hyphen, because the source format is native. |
| `CONF` → `PATHS` | Four base places (`TTCUT_WORK`, `TTCUT_FIXTURES`, `TTCUT_FIXTURES_NAS`, `TTCUT_EVIDENCE`): from the environment when set there — also when set to nothing —, else from the settings file (`TTCUT_DEV_ENV` names another one), else empty. The file is read as data, unknown keys are ignored. The derived places (`TTCUT_VIDEOS`, `TTCUT_SAMPLES`, `TTCUT_PACKAGE_DIR`, `TTCUT_DIAG_BIN`) are always computed, so a value of one worktree cannot lead a script of another to the wrong programs. Everything is exported: the gates run with a `HOME` of their own and find no settings file. Without any setting everything lies inside the repository (packages: beside it). |
| `PATHS` → `LINKS` → `BUILD` | With `TTCUT_WORK` set, `build` becomes a link to `$TTCUT_WORK/build-<tree name>` (created when missing); `docs/superpowers` and `docs/plans` become links into `~/.ttcut-ng` when that has them. Nothing is replaced: a directory, a file or a link to another place is reported, exit 1. |
| `PATHS` → `GUARD` ⇢ `BUILD` | `PathGuard.cmake` takes every `--print` line as a CMake variable and ends the configure run when `TTCUT_WORK` is set and the real path of the build directory is not below the real path of it. Included before the `compile_commands.json` link is made. |
| `PATHS` → `GATES`, `BUILD` → `GATES` | `tools/diag/CMakeLists.txt` writes the harnesses to `${CMAKE_BINARY_DIR}/diag`; `run-gates.sh` and the gate scripts start them through `$TTCUT_DIAG_BIN`. Gate `paths` fails when a script starts one from the source tree. |
| `PATHS` → `PKG` | `BUILD_BASE_DIR` is `$TTCUT_PACKAGE_DIR`: `$TTCUT_WORK/package`, without `TTCUT_WORK` the parent of the repository. |
| `PKG` → `BDIR` | `rsync -a` of the **working tree**, not of the git index, into `$TTCUT_PACKAGE_DIR`; an existing copy is removed first. Excluded by explicit rules: `.git`, objects, the three build directories, the test-video cache and `tools/testdata` (without a trailing slash, so that links to them are excluded too), `docs/`, editor and assistant state (`.qtc_clangd`, `.cache` anywhere, `.superpowers`, `.claude`), core dumps in the root, and of `tools/diag` the binaries named `test_*` plus three named ones — sources (`.cpp`, `.sh`, `.py`, `.txt`) stay because `CMakeLists.txt` adds the directory. Before the copy `dch` writes a new entry into `debian/changelog`; an `EXIT` trap restores that file in the repository. The changelog text is asked for on stdin (empty or no terminal → "Git snapshot"). |
| `BDIR` → `RULES` → `DEB` | `dpkg-buildpackage -b` (binary only, unsigned) in the copy; `debian/rules` builds with CMake and Ninja in `build-deb` and installs the program and the shipped tools. The script then expects `$TTCUT_PACKAGE_DIR/ttcut-ng_<version>_<arch>.deb` and lists its content; a missing file is exit 1. |
| `ENV` ⇢ `PKG` | `.env` next to the script (gitignored; here a symbolic link to a central file outside the repository) is **parsed** line by line, never sourced: only `APT_PUBLISH_HOST`, `APT_PUBLISH_SCRIPT` and `APT_PUBLISH_INCOMING` are taken, one pair of surrounding double quotes is stripped, every other line is skipped; a missing file or key is an error. The suite is fixed in the script (`sid`). The mode comes from the arguments: none = `ask`, `--publish` = publish without asking, `--publish-only` = no build, publish the .debs of the current version; anything else is exit 2 before anything happens. With `--publish` or `--publish-only` `.env` and a `BatchMode` ssh are checked **before** the build (exit 1). |
| `DEB` → `APT` | After a successful build (or at once with `--publish-only`) exactly the .debs of `PACKAGE_VERSION` — main package and `-dbgsym`, selected by the version, which carries the HEAD hash — are uploaded: `ssh mkdir -p` of the upload directory, `scp`, then the repository's publish script via ssh with `-d <suite>` and the uploaded paths (all `BatchMode`, so a missing key fails instead of prompting). In mode `ask` the script asks `[y/N]` only when stdin is a terminal (`-t 0`; `y`/`j` in either case = yes); without a terminal — a pipe, as in the release skill's `echo … \| bash build-package.sh`, or an assistant's shell — it prints `==> Not published.` and never publishes. Output `Skipping inclusion` (reprepro skips a version it already has and still exits 0) becomes a NOTE that the version was not bumped. A failed upload or publish is exit 3; the build result and the .debs stay. `--publish-only` without .debs for the current version is exit 1 — a commit after the build changes the version. |
| `SVG` → `SHOT` → `TDATA` | From the Tux artwork: 120 s H.264 at 720×576, 25 fps (`tux_test.264`), an AC3 track of seven segments that alternate tone and silence and stereo (192 kbit/s) and 5.1 (384 kbit/s) (`tux_test.ac3`), a hand-written `.info` (`frame_rate=25/1`, one audio track, language `deu`) a two-cue SRT (`tux_test.srt`, first cue at 10 s so the stills at 0 s carry no overlay) and a project from the template `tools/ttcut-test.ttcut` (three cuts; the AC3 twice, as "Deutsch" with Original and as "Hörfilm" visually impaired, and the SRT as hearing impaired — for the track-list pictures; placeholders replaced by absolute paths). Video and audio are rebuilt only when missing or when their record (`.made-from/`) holds another checksum than the SVG has (`fixture_stale`, by content, not by time); `.info` (without a date, so it stays equal), project and SRT are rewritten on every run. For the repair dialog's pictures the script adds a second pair of tracks — `tux_repair.ac3`, 120 s of 5.1 with a chord in the centre, quiet tones around it and a silent LFE, carrying a C+LFE burst at 20 s, a stop at 50.003 s (0.5 s) and a hole of 17 ms at 80 s, and `tux_repair.mp2`, the stereo downmix of the undisturbed sound — and a project from `tools/ttcut-repair-test.ttcut` (the same video, both tracks, one cut); the pair is rebuilt when missing or when the script's recipe block (from "The recipe is the block" to "end of the repair recipe") changed. |
| `TDATA` → `APP`, `SHOT` ⇢ `APP` | Two runs into one temporary directory: `ttcut-ng --screenshots <dir> --project <file>` with the Tux project (the usual set; a run that leaves no picture ends the script), then the same with the repair project and `--screenshot-set repair`. `--repair-only` skips the first run. After `ttcutng-main.png` the usual set switches `tabFileView` to the audio and the subtitle tab and saves `ttcutng-audiolist.png` / `ttcutng-subtitlelist.png`, cropped to tab bar, list buttons, header and rows up to the end of the last column (`saveTrackListScreenshot`), then switches back to the video tab for the rest. Both start with `QT_QPA_PLATFORM=xcb` (a window opens on the desktop) unless `TTCUT_QPA_PLATFORM` names another platform (`offscreen`: no window). `main` stores directory, project and set in `TTSettings` (the set is not persisted) and calls `TTCutMainWindow::runScreenshotMode` after 500 ms. Without `--project` the mode quits at once. The script keeps the run's output in a log, shows the lines containing "Screenshot", and ends with exit 1 when the run's exit status is not 0. `TTCUT_BINARY` replaces the program (gate `screenshots_script`). |
| `APP` → `PNG` | Window fixed to 1920×1080, project loaded (wait up to 30 s; a timeout is a warning, the run goes on), then one PNG per step: main window, frame pair, navigation, cut list, controls, landing zones after `onAnalyzeStreamPoints`, quick-jump dialog, every settings page, every cut-dialog tab, about dialog (`TTCutAboutDlg`), integrity warning, go-to-frame dialog, cut-complete box. The mode ends with `QApplication::quit()`. With the set `repair` none of these is taken: `captureRepairDialogs` runs the analysis (or waits for the scan started after loading), then opens `TTAudioRepairDialog` on the first anomaly marker of each kind — `LfeBurst` → `ttcutng-repair-mute.png`, `LastingStop` → `ttcutng-repair-fadeout.png`, `Hole` → `ttcutng-repair-fill.png` — and ends with exit status 1 when a kind has no marker or the project no AC3 track. |
| `WIKI` → `DOCPNG` | Since 2026-10-14 no edge from `APP`: the screenshot mode no longer copies `ttcutng-main.png` to `docs/MainWindow.png`. The README picture is taken over from the wiki on purpose (release skill, step 5.5, `cp …/ttcutng-main.png docs/MainWindow.png`). Gate `screenshots_repair` runs both sets offscreen and checks that neither changes the file. |
| `PNG` → `WIKI` | The script compares each `ttcutng-*.png` byte for byte with the file of the same name in the output directory (default: the wiki's `images`) and copies only those that differ; the temporary directory is removed. No image at all is an error (exit 1). |
| `TDATA` → `GATES` | One gate per program: a table row and a function `gate_<name>`; where a program is run in several ways the gate is `cases <limit> <case>…` over functions `case_<name>`, each run as a process of its own with its own work directory, settings and time limit — all cases run, the gate reports the worst outcome (out of time, failed, prerequisite missing, passed) and its log one verdict line per case (gate `cases_verdict` checks that rule). After its build and again below the verdict line the runner prints the compiler warnings of that build and the number of files it compiled (the build is incremental — a file not compiled in the run does not repeat its warnings); the count does not change the exit code. Likewise the 1-minute load average (`load_note`) before the build and after the gates, against `nproc --all`, with a warning above a quarter of the CPUs — a gate with a time bound can fail for that reason alone (measured 2026-11-08: a 4K HEVC decode on the same CCD made one frame decode 27 → 140–243 ms); the load changes no verdict. `run-gates.sh` (`TESTDATA`) and ten harnesses read `$TTCUT_SAMPLES/tux_test.*` (the harnesses through the compile definition `TTCUT_SAMPLES_DIR`) — `test_audiorepair_persist` loads the generated `tux_test.ttcut` as its project without `<Repair>` and counts its `<Audio>` elements, so a template change (two tracks since v0.87.0) does not break it; the gate `screenshots_repair` runs the script with `--repair-only` and `offscreen` and expects the three repair pictures, all different, and nothing else, then the usual set, which must take `ttcutng-main.png` and the two track-list pictures (different from each other) and leave `docs/MainWindow.png` alone. An `offscreen` run outside the repository loads the installed package's translation, so new column headers show in English there; the directory is gitignored, so those gates need one screenshot-script run first. |
| `NAS` → `FIX` → `CACHE`, `TDATA` | Only with `TTCUT_FIXTURES` and `TTCUT_FIXTURES_NAS` set. `fixtures_sync` (called by `run-gates.sh` before the build) is `mirror_sync … keep` of `corpus.sh`: rsync with `-u`, no `--delete`, one at a time (`flock`); a newer local file stays. `nas_up` asks the NFS port of a `/net/<host>/` path first (2 s), because the mounts are hard and touching a host that is off would block. Nothing in here fails a run: an unreachable NAS is one line on stderr. |
| `CACHE`, `TDATA` → `FIX` → `NAS` | `fixtures_pending` lists what the NAS lacks or has in an older version (size and whole-second time, then `cmp`; a newer file on the NAS is not listed); `run-gates.sh` prints the list as `fixtures: not on the NAS yet: …`. `fixtures_publish` copies exactly these files and names them; with the NAS off it names the files written since its argument. The gates run with `TTCUT_FIXTURES_NAS=` (empty): a gate that runs the screenshot script publishes nothing. |
| `PATHS` → `GATES` (evidence) | `evidence_note`, the last line of a run that reached its verdicts: one line with the number of entries of `$TTCUT_WORK/evidence-pending`, nothing when that is missing or holds nothing, or `TTCUT_WORK` is empty; a folder it cannot list is named as such. No verdict. Copying to `$TTCUT_EVIDENCE` is done by hand; no script writes there. |
| `SVG` → `MTV` → `CACHE` | The artwork is found relative to the script; the output directory is `$TTCUT_VIDEOS`. Per variant a video stream, a 1 kHz stereo audio track (AC3 or MP2, 192 kbit/s) and a video-plus-audio project (the `.rec` directory is the exception: it carries the PAL stream's audio muxed into its two TS segments and a video-only project), all on one 120 s timeline (three colour segments with a moving Tux, three 1 s black gaps, a logo in the third segment, a test pattern) or the 30 s "duplicate" timeline (the same 10 s sequence twice). Eight variants: HEVC 4K, H.264 1080p progressive, 1080i MBAFF, 1080i PAFF, MPEG-2 576i, 720p, 576i with field pictures, a two-segment `.rec` directory; six duplicates. An output is reused when `fixture_stale` says so: it exists, is not empty and its record (`.made-from/<name>` beside it) holds the checksum of this script — a file without a record counts as current and gets one; `--force` regenerates. Records are written at the end for what the run really wrote. A reused variant still gets its project rewritten — except the `.rec` directory, whose marker file `info` ends the run before any project is written. |
| `MTV` → `INJ` → `CACHE` | The frame-coded PAL stream; every 50th picture block is written twice with `picture_structure` set to top and to bottom field. Bitstream-valid, visually broken (same payload for both fields). |
| `MTV` → `JM` → `CACHE` | PAFF only: raw YUV of the timeline (about 7 GB, deleted afterwards) through the JM reference encoder with `paff.cfg`, limit two hours; the result must carry VUI and `field_pic_flag`. Without the encoder the variant is skipped with a message and exit 0. |
| `CACHE` → `GATES` | The gate runner and the gate scripts name the cache files directly (`V264`, `A264`, `MBAFF`, `PAFF`, `MP2`, …); a missing file makes a gate SKIP. `EXPECTED.md` holds the expected frame numbers of the search markers for six of the files. The directory is `$TTCUT_VIDEOS`. |
| `BA` → `BP` | `burst_analysis.py scan` reads the RMS level per audio frame with ffmpeg `astats` and lists two kinds of boundary: those whose delta (peak of two chunks minus the context median) lies in the band `--gate-lo`..`--gate-hi` with the peak above `--floor`, and those with a delta of at least `--gate-hi` but a peak below `--floor`. It uses a simplified window (the median over the `n_ctx` = max(3, round(0.200 / frame duration)) chunks before and including chunk *i*, the peak over chunks *i* and *i*+1, CutOut orientation only). `dump` prints the chunks around given cut indices with `window_bounds` and `chunks_in_window`, CutOut or (`--cutin`) CutIn. Window bounds, the two tested chunks and the context level (`context_median`: `sorted[n/2]`) follow the detector; unlike the detector, `window_bounds` does not clamp the window start at 0. Its numbers are candidates; the README says the C++ tool decides. |
| `BP` ⇢ `DET` | `ttcut-burst-probe <audio> <seconds> [--cutin] [--min-delta dB]` calls the detector once and prints `present=1 burstDb=… contextDb=… delta=…` or `present=0`; exit 0 = burst, 1 = none, 2 = usage error. Built only on request (`EXCLUDE_FROM_ALL`), from `extern/ttaudiocutter.cpp` and the sources it needs (re-encoder, bit reader, `ttavutil`, logger, settings). |

## Assumptions, contracts & pitfalls

- **`rm -rf build` removes only the link** — the next configure makes a real
  `build` directory, stops with the guard's message and leaves CMake's first
  files in it; `dev-links.sh` then refuses until that directory is removed.
  The build tree behind the link is untouched by all of it.
- **`CMAKE_AUTOMOC_PATH_PREFIX` is needed for the link** — moc's default
  relative includes resolve from the real place of the build directory, where
  the sources are not; the tree does not compile without it.
- **A harness knows its tree** — `diag_tool()` hands every program
  `TTCUT_SAMPLES_DIR` and `TTCUT_SOURCE_DIR`; the seven harnesses that build a
  sample with `make_*_sample.sh` start the script of the tree they were built
  from (gate `paths` refuses a fixed tree in their sources). The sample files
  themselves have fixed paths in `CLAUDE_TMP` and are shared by all trees: a
  changed recipe does not show while the old file is there.
- **Two fixture directories, two makers** — `$TTCUT_SAMPLES` comes from the
  screenshot script, `$TTCUT_VIDEOS` from `make_test_video.sh`; both feed
  gates, and both are shared by all worktrees when `TTCUT_FIXTURES` is set.
  That is why a generated file is out of date by the checksum of its recipe:
  a fresh checkout makes every script newer than the files. The gate runner never
  builds either directory: its gates `need` the files and SKIP when they are
  missing. Only `screenshots_script` and `screenshots_repair` run the screenshot
  script itself (the first with `/bin/false` and `/bin/true` as the program,
  the second with `--repair-only`, which writes the repair tracks and project
  into `$TTCUT_SAMPLES`); no gate of the table calls `make_test_video.sh`. (`ac3_reencode` and other audio gates generate their own
  material with ffmpeg into the run's work directory.)
- **`build-package.sh` copies what is on disk** — a file that is neither
  tracked nor named in an exclude rule ends up in the build copy (15.7 MB
  in 574 files on 2026-10-02). A change of the rules warrants a comparison
  of the package content; the last one (2026-10-02, before and after the
  editor-state rules): same 16 files, all but the program and the Debian
  changelog with equal checksums.
- **Offscreen works, equality is not measured** — `QT_QPA_PLATFORM=offscreen`
  runs the mode to the end (21 images in 7 s, 2026-10-02) without a window;
  whether the images equal those of an `xcb` run is not measured, so the
  script stays on `xcb`. Offscreen loads no platform theme by itself: Fusion
  with light colours (window `#efefef`) instead of the desktop's Breeze
  dark (`#202326`). With `QT_QPA_PLATFORMTHEME=kde` it gets Breeze dark;
  measured 2026-10-14 against the wiki pictures: brightness equal, settings
  pages and cut dialog equal in size, main window, frames, landing zones,
  nav panel, controls and some boxes of a different height (not
  investigated). The images in the wiki are no reference for the
  script's own fixture: they were taken from other material.
- **Screenshots depend on the fixed window size, the fixture and the
  settings of the user who runs it**, not on the screen; the cut dialog
  shows free disk space, which changes two images between runs of the same
  tree.
- **`make_test_video.sh` invalidates its whole cache when the script
  changes** (its checksum is the recipe) — the PAFF variant then costs
  the JM run again. Two `.info` files and one `.srt` there are made by hand, the
  script does not write them.
- **`burst_analysis.py` is a rebuild, not the detector** — it calls ffmpeg
  with `-drc_scale 0`, because the detector decodes without the stream's
  dynamic range compression (`burst-detection.md`). Measured 2026-10-02 at
  120 boundaries of a DVB AC3 track: all chunks equal to the detector's
  except the first one of each window (0.1–0.3 dB), which the detector
  decodes right after its seek.

## Redundancy / consolidation candidates

- **Tux test audio with tone, silence and a layout change**
  - sites: `tools/ttcut-screenshots.sh:gen_ac3_segment`, `tools/test-videos/make_test_video.sh:gen_audio`, `tools/diag/run-gates.sh:make_mixed_ac3`
  - shared purpose: synthetic AC3/MP2 tracks from ffmpeg `lavfi` sources
  - status: kept separate → three different tracks for three purposes (silence and layout switches for the landing-zone screenshots, a steady tone for the search fixtures, layout switches at one frame size for the audio gates)
- **Project file written by a script**
  - sites: `tools/ttcut-screenshots.sh` (template `tools/ttcut-test.ttcut` through `sed`), `tools/test-videos/make_test_video.sh:write_ttcut_project`
  - shared purpose: a `.ttcut` file with absolute paths for a generated fixture
  - status: kept separate → the screenshot project carries three cuts from a template, the cache projects none
- **Burst window logic**
  - sites: `extern/ttaudiocutter.cpp:TTAudioCutter::detectBurst`, `tools/burst-analysis/burst_analysis.py:window_bounds`, `tools/burst-analysis/burst_analysis.py:chunks_in_window`
  - shared purpose: which audio frames belong to the window at a cut boundary and which of them are tested
  - status: kept separate → the Python copy exists to scan a whole stream without the detector; window, median rule and levels were compared with the detector on 2026-10-02 (see pitfalls)
