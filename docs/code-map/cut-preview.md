---
base_commit: dda9cd75878754fe264e64c82b94a4d072899691
last_verified: 2026-11-28
sources:
  - gui/ttcuttreeview.h
  - gui/ttcuttreeview.cpp
  - gui/ttcutmainwindow.h
  - gui/ttcutmainwindow.cpp
  - data/ttavdata.h
  - data/ttavdata.cpp
  - data/ttcutpreviewtask.h
  - data/ttcutpreviewtask.cpp
  - data/ttpreviewclip.h
  - data/ttpreviewclip.cpp
  - gui/ttcutpreview.h
  - gui/ttcutpreview.cpp
  - gui/ttmpvwrapper.h
  - common/ttsettings.h
  - ui/ttcutsettingssearch.ui
  - avstream/ttaspectwindow.h
  - avstream/ttesinfo.h
  - avstream/ttesinfo.cpp
---

# Code Map: Cut preview

**Scope:** from the preview action in the cut list to the closed preview
dialog — how the job list becomes a list of short preview windows, how
`TTCutPreviewTask` turns each clip into `preview_NNN.mkv` in the temp
directory (MPEG-2 through a nested cut task, H.264/H.265 through a shared
Smart Cut engine), how the drift column gets its values, how the dialog
loads clips and picks the audio track to play, shows the burst and aspect
hints of the selected transition and the tracks a clip lacks,
moves a cut edge and rebuilds one clip, and how the files are removed again.

**Neighbours, not part of this map:** where the job list comes from and what
`skipFirst`/`skipLast` mean to the selection ([cut-edit-and-start.md](cut-edit-and-start.md)),
the Smart Cut engine itself ([smart-cut.md](smart-cut.md)), the MPEG-2 cut
engine ([mpeg2-cut.md](mpeg2-cut.md)), the audio keep list, delay and drift
arithmetic ([audio-cut-timing.md](audio-cut-timing.md)), the muxer
configuration ([output-mux.md](output-mux.md)), mpv
([playback.md](playback.md)), progress brackets and cancel mechanics
([progress-reporting.md](progress-reporting.md)), the burst detector
([burst-detection.md](burst-detection.md)) and the aspect analysis
([detection-and-search.md](detection-and-search.md)).

## Data flow

Legend: solid arrows carry data (producer → consumer); dashed arrows are
triggers only.

```mermaid
flowchart TD
    TV["TTCutTreeView<br/>onEntryPreview / cutListFromSelection"]
    MW["TTCutMainWindow<br/>onCutPreview / onCutPreviewFinished"]
    AVD["TTAVData<br/>doCutPreview / onCutPreviewFinished / onCutPreviewAborted"]
    TASK["TTCutPreviewTask::operation<br/>(pool thread)"]
    PL["preview TTCutList<br/>createPreviewCutList"]
    BCL["ttBuildClipCutList"]
    SRC["ttResolvePreviewSource"]
    ENG["TTESSmartCut<br/>shared"]
    M2V["TTCutVideoTask<br/>(nested)"]
    TAIL["ttFinishPreviewClip<br/>(shared tail)"]
    AUD["TTAVData::cutAudioTracks<br/>/ cutSubtitleTracks"]
    TMP["intermediate files<br/>preview_video_temp.*, preview_NNN.m2v,<br/>preview_NNN_aK.*"]
    MUX["TTMkvMergeProvider<br/>ttConfigurePreviewMux"]
    CLIP["clip files<br/>preview_NNN.mkv / .srt"]
    CTV["TTCutTreeView::onAudioDriftUpdated<br/>(column 4)"]
    DLG["TTCutPreview<br/>initPreview / onCutSelectionChanged"]
    PLAYER["TTMpvWrapper"]
    HINT["checkBurstForCurrentCut<br/>checkAspectForCurrentCut"]
    MOVE["moveCutEdge<br/>onBurstShift / onAspectJump"]
    MODEL["TTAVItem::updateCutEntry<br/>(real cut list)"]
    REB["regeneratePreviewClip<br/>ttRebuild*PreviewClip"]
    CLEAN["ttRemovePreviewFiles"]

    TV -->|job list, skipFirst, skipLast| MW
    MW -->|job list| AVD
    AVD -->|job list, on the pool| TASK
    TASK -.->|first: delete old files| CLEAN
    TASK -->|job list| PL
    PL -->|entries of clip i| BCL
    BCL -->|clip cut list| SRC
    SRC -->|source, fps, audio file, A/V offset| ENG
    SRC -->|source, clip cut list| M2V
    ENG -->|video ES| TMP
    M2V -->|video ES| TMP
    SRC -->|source, video ES name| TAIL
    TAIL -->|item, keep list| AUD
    AUD -->|every audio track| TMP
    AUD -->|subtitle track 0| CLIP
    TAIL -->|tracks that were cut| MUX
    TMP -->|inputs| MUX
    MUX -->|clip| CLIP
    AVD -->|drift per project cut| CTV
    AVD -.->|finished / aborted| MW
    PL -->|preview list, via MW| DLG
    TAIL -.->|clip result per clip, via AVD + MW| DLG
    DLG -->|file of combo entry| PLAYER
    CLIP -->|file| PLAYER
    DLG -->|clip index| HINT
    HINT -->|segment, direction, target| MOVE
    MOVE -->|new edge| MODEL
    MOVE -->|window around new edge| PL
    MOVE -.->|rebuild current clip| REB
    REB -->|clip index| BCL
    REB -.->|rebuilt clip's result| DLG
    DLG -.->|close| CLEAN
```

Direction measured with `mmdc` (2026-09-25): `TD` viewBox ratio 0.57, `LR` 10.41.

## Edge semantics

| From → To | What crosses (data / order / invariant) |
|---|---|
| `TV` → `MW` | `previewCut(list, skipFirst, skipLast)`. `onEntryPreview` puts the selected cuts **plus their neighbours** into a fresh job list (`newJobCutList`, owned by the view, replaced by the next job); `skipFirst`/`skipLast` are true when the first/last list entry is only a neighbour. Selecting one cut in the middle therefore gives three entries and `skipFirst = skipLast = true`. The Preview button (`onPreview`) takes the other route: `cutListFromSelection(true)`, every cut of the list, no neighbours, both flags at their default `false`. |
| `MW` → `AVD` | `onCutPreview` stores the job list as `mpPreviewOriginalCutList` and the two flags, re-arms (disconnect, connect) `cutPreviewFinished` → `onCutPreviewFinished` and `cutAudioDriftCalculated` → `TTCutTreeView::onAudioDriftUpdated`, then `doCutPreview(list)`. |
| `AVD` → `TASK` | `doCutPreview` deletes the previous task, creates `TTCutPreviewTask(avData, jobList)`, connects `finished` and the pool's `aborted` → `onCutPreviewAborted`, `init(count * 2)`, `start`. The task owns its nested `TTCutVideoTask` and the preview list; it lives until the next preview starts or until `onCutPreviewAborted` deletes it — the dialog's pointer to the preview list relies on that. |
| `TASK` -.-> `CLEAN` | First thing in `operation()`: `ttRemovePreviewFiles` deletes **every** `preview*` file in `TTSettings::tempDirPath()`. |
| `TASK` → `PL` | `createPreviewCutList`: two entries per job cut, from the shared window rules in `data/ttpreviewclip`: `ttPreviewFrames` = `cutPreviewSeconds · fps / 2` (half the setting per side; the first entry's stream decides it for all), `ttPreviewCutInWindow` = `[cutIn, min(cutIn + frames, cutOut)]` with the end moved forward past B-frames (`frameType == 3`) but not past `cutOut`, `ttPreviewCutOutWindow` = `[max(cutOut − frames, cutIn), cutOut]` with the start moved back to `findIDRBefore` only while that stays `≥ cutIn`. Both windows stay inside their cut: a cut shorter than the window is shown whole (both entries then equal the cut). |
| `PL` → `BCL` | `ttBuildClipCutList(list, i)`: `ttPreviewClipCount` = `count / 2 + 1` clips; `ttPreviewCutOutEntry(i)` = `2i − 1` is clip i's first entry. Clip 0 = entry 0 (first cut-in), clip i (0 &lt; i &lt; last) = entries `2i−1` and `2i` (cut-out of cut i, cut-in of cut i+1), last clip = entry `2(n−1)+1` (last cut-out). Entries keep their `avDataItem`, so a clip can span two videos. |
| `BCL` → `SRC` | `ttResolvePreviewSource` reads everything off clip entry 0: item, video stream, source file, suffix, frame rate (stream first, `.info` only when the stream has none), `.info` A/V offset. The H.26x branch of `operation()` also resolves entry 0 of the **job** list once, for the shared engine. The MPEG-2 branch of `operation()` calls it after the nested video cut, for the tail; both rebuilds and `createH264PreviewClip` resolve first. |
| `SRC` → `ENG` | H.26x: one shared `TTESSmartCut` for the whole run, `initialize(source, fps)` (full ES parse), preview preset and the stream's display-order map (`ttApplyPreviewEncoderSettings`). Registered in `mpActiveSmartCut` under `mSmartCutMutex` before the parse, so a cancel reaches it. If the init fails without a cancel, the preview fails: `mErrorMessage` carries `lastError()`, `TTIOException`. A cancel during the init throws `TTAbortException` right there — not left to the clip loop's `isAborted()`, which `onUserAbort` sets only after it reached the engine (gate case `previewcut_initcancel`). |
| `SRC` → `M2V` | MPEG-2: `cutVideoTask->init(preview_NNN.m2v, clipList)` and `threadTaskPool()->startNested` (synchronous, outside the pool queue; `onUserAbort` forwards the cancel to it). |
| `SRC` → `TAIL` → `AUD` | All four producers (task MPEG-2 branch, `createH264PreviewClip`, both rebuilds) make the video ES their own way and hand it to `ttFinishPreviewClip(avData, clipList, src, videoFile, fileIndex, displayOrder, progress, shouldAbort)`. It cuts subtitle 0 (`cutSubtitleTracks(item, {0}, …)`) and **every** audio track in one all-tracks `cutAudioTracks` call — keep list from `buildVideoKeepList(clipList, fps)`, per-track effective delay (user delay + `.info` start offset), acmod normalization; the call goes on after a failed track. The per-track callback sorts the tracks into `audioTracks` (cut, in list order = mux order) and `failedTracks`; `failureReasons` from `audioCutFailureReasons()`. `ttReconcilePreviewTracks` then counts every track the cut never reported as failed (`cutAudioTracks` skips the callback for an out-of-range index, a missing stream or an empty plan), and after the mux every track whose file is in `TTMkvMergeProvider::droppedInputs()` (`"<file>: <reason>"`) — so `audioTracks` always matches the clip's audio streams. A cancel (`shouldAbort`) removes every produced audio file and the output and returns `aborted`. Until 2026-11-28 only track 0 was cut. |
| `ENG` / `M2V` / `AUD` → `TMP` | Audio: `ttPreviewAudioFileName(fileIndex, track, ext)` = `preview_NNN_a<track+1>.<ext>` for both codecs, keeping the source suffix (before: H.26x the fixed `preview_audio_temp.<ext>`, MPEG-2 `preview_NNN.<ext>`, which two same-codec tracks would share). Video: H.26x `preview_video_temp.<suffix>` (fixed name, one clip at a time), MPEG-2 `preview_NNN.m2v`. The tail removes the audio files after the mux; the H.26x task keeps its temp video ("for debugging"), the H.26x rebuild removes it, the MPEG-2 `.m2v` stays unless it was renamed into the clip. `removePreviewClipFiles` (task cancel/failure) removes every track's audio file. |
| `AUD` → `CLIP` | `preview_NNN.srt` next to the clip; the dialog picks it up by name. |
| `TAIL` / `TMP` → `MUX` | `ttConfigurePreviewMux`: video options for the stream and fps, `.info` A/V offset, the engine's output display order (H.26x), `setRequireAllInputs(false)`; the audio inputs are only the tracks that were cut. MPEG-2 with no track left skips the mux and renames the `.m2v` to `preview_NNN.mkv`: the target is removed first (`QFile::rename` does not overwrite). A failed mux or rename is `ok = false` with `error`; the task's MPEG-2 branch throws `TTIOException` ("Preview clip %1 could not be muxed: %2"), the H.26x branch sets `mErrorMessage` and throws, a rebuild returns the result. A failed track never fails the clip. |
| `MUX` → `CLIP` | `preview_NNN.mkv`, `NNN` = clip index + 1. A failed mux throws `TTIOException` with `mErrorMessage` set. |
| `AVD` → `CTV` | `TTAVData::onCutPreviewFinished`, on the GUI thread: `planAudioCut(track 0, buildVideoKeepList(project cut list), effective delay of track 0).drifts` (`TTESInfo::effectiveAudioDelayMs`: the user delay plus the track's `.info` start offset) over **all cuts of the project**, whatever the preview showed (user decision 2026-09-25), emitted as `cutAudioDriftCalculated`; `onAudioDriftUpdated` writes value i into row i. Connected by `onCutPreview`, disconnected by `onCutPreviewFinished` only (a cancelled or failed preview leaves it connected until the next `onCutPreview`). |
| `AVD` -.-> `MW` | Success: `onCutPreviewFinished` drops the abort connection and emits `cutPreviewFinished(previewList)`. Abort: `onCutPreviewAborted` deletes the task; empty `errorMessage()` = user cancel → `Canceled` bracket (arms `mCutOperationActive`), otherwise "Preview not possible" warning. `onCutPreviewFinished` never runs then; the next `onCutPreview` re-arms its connections. |
| `PL` → `DLG` | `onCutPreviewFinished` creates `TTCutPreview`, `initPreview(previewList, jobList, avData, skipFirst, skipLast, avData->previewClipResults())`, `exec()` (modal), deletes it, disconnects both signals. `initPreview` fills the combo from `clipLabel` (`Start`, `Cut i-(i+1)`, `End`, the first/last skipped per flag; the times come from the job-list copy: cut-in of the first joined cut to cut-out of the second, not the preview windows) with signals blocked, and sets the entry tooltips (`updatePrePostRollToolTips` → `prePostRollToolTip`: pre-/post-roll = frames of the clip's cut-out and cut-in entries / fps, plus the setting); `mClipOffset = skipFirst ? 1 : 0`. It also fills `cbAudioTrack` (signals blocked) with `trackLabel` per audio-list track of clip entry 0's item — `"<n>: <language> <codec>"`, `" – <name>"` when the track has a name — hidden for ≤ 1 track, and sets `mSelectedTrack = 0` (every dialog starts on the top track). The first load waits for `showEvent` + one event-loop turn (render context). |
| `TAIL` -.-> `DLG` | One `TTPreviewClipResult` per clip, index = clip: `TTCutPreviewTask::mClipResults` (cleared at the start of `operation()`, appended per clip), read through `TTAVData::previewClipResults()` (empty when there is no task) — the task lives until the next preview, so the copy `initPreview` takes stays valid. `regeneratePreviewClip` replaces its clip's entry with the rebuild's result before the reload. |
| `DLG` → `PLAYER` / `CLIP` → `PLAYER` | `onCutSelectionChanged(iCut)`: clip `clipIndexOf(iCut)` = `iCut + mClipOffset` (first sets the combo's own tooltip to that entry's pre-/post-roll), file `createPreviewFileName(clip + 1, "mkv")`; `preview_NNN.srt` as `--sub-file` when non-empty; `applyAudioTrack(clip)`: `setAudioTrack(ttPreviewMpvAudioId(result, mSelectedTrack))` = position of the selected list track in the clip's `audioTracks` + 1, or −1 (`aid=no`) when the clip lacks it — no other track instead (user decision 2026-11-28); a clip without a result entry gets 0 (`auto`, the behaviour before) — and the hint row `lblMissingTrack` (grid row 4) with `missingTrackHint(clip)`: the labels of `failedTracks`, plus " - playing without audio" when the selected track is among them; output channels pinned from the selected track's codec; load paused on dialog open, playing on later selections (the Back button's second stage selects the previous clip paused). A `cbAudioTrack` change (`onAudioTrackChanged`) sets `mSelectedTrack`, then on the loaded clip first `applyOutputChannels` (live; also takes a 5.1 pin off for a stereo track) and then `applyAudioTrack` (`setAudioTrack` sets `aid` live — no reload, position and play state stay), then the burst check and `updateHintRowSpace`. |
| `DLG` → `HINT` | Both checks get the **clip index** (`clipIndexOf`): 0 = cut-in of cut 1; otherwise entry `ttPreviewCutOutEntry(clip)` (cut-out) first, then the one after it (cut-in); the cut numbers in the messages are clip-based and match the combo labels. Burst reads the preview entries on the **selected track** (`detectCutInBurst/OutBurst(item, mSelectedTrack)`), aspect reads the job-list cut (`originalCutItem(segmentIdx) = job[segmentIdx / 2]`). |
| `HINT` → `MOVE` | `mBurstSegmentIdx` / `mAspectSegmentIdx`, cut-in or cut-out, and for the aspect jump `mAspectTarget`. Burst shift: ±1 frame with a one-frame-cut guard; aspect jump: to the first/last picture of the cut's majority aspect. |
| `MOVE` → `MODEL` | `updateRealCutItem`: finds the real cut by `(cutIn, cutOut, avItem)` equality with the job-list copy and calls `TTAVItem::updateCutEntry` — the project's cut list changes. The shared video stream's position is saved and restored around the whole move + rebuild. |
| `MOVE` → `PL` | `applyEdgeMoveToLists`: the job-list copy gets the new edge; both preview entries of the moved cut (2k, 2k+1) are rebuilt from the moved cut with the same rule as `createPreviewCutList` (`ttPreviewCutInWindow` / `ttPreviewCutOutWindow`), so a jump beyond the old window cannot turn an entry around and the other edge's window stays inside the cut; then every combo text is set again from `clipLabel` and the entry tooltips from `updatePrePostRollToolTips`. |
| `MOVE` -.-> `REB` | `regeneratePreviewClip(clipIndexOf(combo index))`: GUI thread, modal `QProgressDialog` without cancel, `processEvents` per stage. Output file index clip + 1. A failed rebuild shows a warning and does not reload. A failed video stage leaves the old clip file untouched; a failed mux does not — the muxer writes into `preview_NNN.mkv` itself (`avio_open`), and the tail removes the broken file. |
| `REB` → `BCL` | `ttBuildClipCutList(previewList, clip)`, then `ttRebuildMpeg2PreviewClip` (a stack `TTCutVideoTask` run through `threadTaskPool()->start(task, /*runSyncron=*/true)`; its re-raised `TTException` is caught and turned into a failed result) or `ttRebuildSmartCutPreviewClip` (a new `TTESSmartCut`, full ES parse, same temp video name, removed after the tail); both then run the shared tail and return its `TTPreviewClipResult`. Both write `preview_<clip+1>.srt` again (subtitle 0 in the tail). Afterwards the result replaces `mClipResults[clip]`, `applyAudioTrack` runs, reload paused and re-run both checks. |
| `DLG` -.-> `CLEAN` | `closeEvent` → `cleanUp`: stop the player, `ttRemovePreviewFiles`. |


## Assumptions, contracts & pitfalls

- **Three indices, one mapping each.** Combo index → clip index is
  `TTCutPreview::clipIndexOf` (adds `mClipOffset`, 1 when `skipFirst` left the
  first clip out); clip → entries is `ttPreviewCutOutEntry`; clip → file is
  `createPreviewFileName(clip + 1, …)`. Anything clip-based in the dialog goes
  through them.
- **The preview list is not the job list.** Two entries per cut, each only
  a window of half the preview length around one edge, never reaching
  outside the cut. Analyses that need
  the whole cut (aspect) go back to the job list; burst reads the window.
- **Temp directory is shared state.** `ttRemovePreviewFiles` deletes every
  `preview*` file at task start and on dialog close; the H.26x temp names
  are fixed. A second TTCut-ng instance or harness on the same temp
  directory collides (TODO „Weitere geteilte Temp-Namen“).
- **Cancel reaches:** the shared engine (registered), the nested MPEG-2
  video task (forwarded), the audio cut (predicate), the clip loop (top of
  each iteration). **Not:** the mux, the dialog's rebuild.
- **A failed audio track is a hint, not a failure — for both codecs and the
  rebuilds.** The clip is made without it, the result names it in
  `failedTracks`, the dialog shows it. Gate cases `previewcut_audionoread(_mpeg2)`,
  `preview_clip_noaudio_*`, `preview_audio_tracks_dialog`. Video and mux errors
  still differ by codec: MPEG-2 throws with a message on a failed video cut,
  mux or rename. H.26x: a failed engine init (`lastError()`, gate case
  `previewcut_noread`), a failed Smart Cut ("too damaged") and a failed mux
  throw with a message; an invalid source returns without a clip and without
  a message (not reproduced so far - kept with TODO P3).
- **mpv audio id = position in the clip, not in the audio list.** A track
  that failed is missing from the clip, so every later track moves up one
  stream. Only `ttPreviewMpvAudioId` maps list track → mpv id.
- **The track selection must survive `load()`.** `TTMpvWrapper::load` calls
  `setSpeed(1.0)`, whose property set includes `aid`; the wrapper stores the
  track (`setAudioTrack`) and passes it to both (see [playback.md](playback.md)).
- **Pitfall — `preview_NNN.mkv` can be raw MPEG-2.** Without audio (none in
  the project, or every track failed) the
  `.m2v` is renamed, not muxed; mpv sniffs the content.
- **The drift column is filled by a preview, and by an audio-only cut that
  runs while the preview connection is still live.** The audio-only cut
  emits `cutAudioDriftCalculated` too. `onCutPreview` connects the column
  and only `onCutPreviewFinished` disconnects it; a preview that is
  cancelled or fails never reaches that slot, so the connection stays until
  the next `onCutPreview` re-arms it, and an audio-only cut run in between
  writes its drifts into the column.

## Redundancy / consolidation candidates

- **Clip production twice** (TODO.md P3)
  - sites: `data/ttcutpreviewtask.cpp:TTCutPreviewTask::operation` (MPEG-2 branch) + `:createH264PreviewClip`, `data/ttpreviewclip.cpp:ttRebuildMpeg2PreviewClip` + `:ttRebuildSmartCutPreviewClip`
  - shared purpose: one clip cut list → video, every audio track, mux → `preview_NNN.mkv`
  - status: partly done 2026-11-28 → subtitle, audio and mux are one function (`ttFinishPreviewClip`); the four video paths stay apart (TODO.md P3) and still differ in video error handling, video temp cleanup and cancel
- **Clip index arithmetic**
  - sites: `data/ttpreviewclip.h:ttPreviewClipCount`, `:ttPreviewCutOutEntry`, `gui/ttcutpreview.h:TTCutPreview::clipIndexOf`
  - shared purpose: clip count, the entry indices of clip i, combo → clip
  - status: done → one helper each, used by the task, `ttBuildClipCutList` and the dialog (audit run 9)
- **Preview file names**
  - sites: the fixed temp name `preview_video_temp.*` in `createH264PreviewClip` and `ttRebuildSmartCutPreviewClip` (clip files go through `createPreviewFileName`, audio intermediates through `ttPreviewAudioFileName` everywhere)
  - shared purpose: where a clip's intermediates live
  - status: documented → TODO.md P3 and „Weitere geteilte Temp-Namen“
