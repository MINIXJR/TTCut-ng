---
base_commit: bd58b3aaba8681297b35400b2b2a912bd194622e
last_verified: 2026-12-25
sources:
  - common/ttexception.cpp
  - data/tth26xcuttask.cpp
  - data/tth26xcuttask.h
  - extern/ttessmartcut.cpp
  - extern/ttessmartcut.h
  - extern/tthevcseam.cpp
  - extern/tthevcseam.h
  - extern/tth264bitstream.cpp
  - extern/tth264bitstream.h
  - extern/tth264standins.cpp
  - extern/tth264standins.h
  - avstream/ttbitstream.cpp
  - avstream/ttbitstream.h
  - avstream/tth264syntax.cpp
  - avstream/tth264syntax.h
  - avstream/ttannexb.cpp
  - avstream/ttannexb.h
  - avstream/ttnaluparser.cpp
  - avstream/ttnaluparser.h
  - avstream/ttdisplayordermap.cpp
  - avstream/ttdisplayordermap.h
  - data/ttcutpreviewtask.cpp
  - data/ttcutpreviewtask.h
  - data/ttavdata.cpp
  - gui/ttcutpreview.cpp
  - extern/ttmkvmergeprovider.cpp
  - extern/ttmkvmergeprovider.h
  - common/ttmessagelogger.h
  - data/ttpreviewclip.cpp
  - data/ttpreviewclip.h
  - data/ttabortabletask.cpp
  - data/ttabortabletask.h
---

# Code Map: Smart Cut (H.264 / H.265)

**Scope:** The `TTESSmartCut` engine — from a display-order cut list to a written
elementary stream. Covers segment planning (`analyzeCutPoints`), the three
execution branches in `processSegment`, and the bitstream surgery that bridges
the re-encode → stream-copy seam (EOS, `frame_num`, POC, MMCO, SPS). The H.264
surgery is a set of free functions in `extern/tth264bitstream.cpp` (SPS/PPS
parsing, `frame_num`/POC patches, `ttNeutralizeMmcoInAU`, the SPS-unification
rewrite, `ttPatchH264SpsReorderFrames`); the HEVC counterpart is
`extern/tthevcseam.cpp`. Both read and write syntax only through
`avstream/ttbitstream` (`TTBitReader`, `TTBitWriter`, `ttOverwriteBits`,
`ttRbspFromNal`/`ttNalFromRbsp`); the H.264 SPS header walk is
`ttParseH264SpsHeader` (`avstream/tth264syntax.cpp`, together with the
profile predicate `ttIsH264HighProfile`), shared with `TTNaluParser`. Start
codes and NAL boundaries come from `avstream/ttannexb` (`ttStartCodeLength`,
`ttNextStartCode`, `ttNalEnd`) for both.

**Not covered here:**
- MPEG-2 cutting — a separate engine (`TTMpeg2VideoStream::cut` →
  `TTTranscodeProvider`), no `TTESSmartCut` involvement. See `mpeg2-cut.md`.
- Decode-order vs display-order semantics of the *display/navigation* path —
  see `frame-order.md`, which is the authority for `TTDisplayOrderMap` and for
  the RASL / open-GOP cold-start findings this map relies on.

**Scope of the 2026-08-10 update:** `feature/cut-abort` (`f5a22762`..
`f9352969`) added cooperative abort to this engine and chunked the bulk
stream-copy write so it has somewhere to poll. That pass re-verified the
abort rows and the engine-ownership pitfall below against the code; the seam,
POC/`frame_num` and variant-matrix sections were **not** re-derived and are
carried forward from the 2026-08-02 verification (the cut-abort commits did
not touch them — the only functional change inside a seam path was the
`runEncodePass` double-free fix, `4547c300`, which corrected frame cleanup
without altering what is written).

**Scope of the 2026-08-15 update:** `f9352969`..`67341cd1` (cut-outcome-
reporting and preview-ownership work) touched two things inside this map's
scope. (1) `decodeFramesIntoList` and `runEncodePass` (`extern/ttessmartcut.cpp`,
commit `851e2286`): an `av_packet_alloc` failure must not `break` out of the
per-AU loop and let the function fall through to a normal `true` return,
silently truncating the segment; both now call `setError()` and `return
false` (`flushEncoder` already returned `false` there, without `setError()`). (2) `TTCutPreviewTask::operation()`
(`data/ttcutpreviewtask.cpp`, commit `bf6fd1dd`): the engine-leak gap the
"Who owns the engine" pitfall below describes — see
that bullet for the new shape and the *different* gap it left behind. The
seam, POC/`frame_num`, MMCO, SPS and variant-matrix sections were **not**
re-derived (no source file behind them changed) and are carried forward
unchanged.

**Codec scope:** `NALU_CODEC_H264` and `NALU_CODEC_H265` only. There is one
class for both; codec and stream-type differences are runtime branches, not
subclasses. That is why this is one map with a variant matrix rather than one
map per codec.

## Data flow

```mermaid
flowchart TD
    UI["Cut list<br/>(display positions)"] --> SCF["smartCutFrames()"]
    DOM["TTDisplayOrderMap<br/>display &lt;-&gt; decode AU"] --> SCF
    SCF --> ACP["analyzeCutPoints()"]
    ACP --> OVR["first-segment override<br/>(leading-pic probe)"]
    OVR --> SEG["TTCutSegmentInfo[]<br/>(decode-order AU ranges)"]
    SEG --> PS["processSegment()"]

    PS -->|"H.264 &amp;&amp; (PAFF or !pocBridgeable<br/>or seamNeedsUnification)"| UNI["SPS-Unification branch"]
    PS -->|"H.265 &amp;&amp; CRA copy-start<br/>+ RASL + preflight ok"| HSF["HEVC RASL-preserving seam<br/>(planHevcSeamFix)"]
    PS -->|"H.265 otherwise, or H.264 progressive<br/>&amp; pocBridgeable &amp; !seamNeedsUnification"| STD["Standard branch"]

    UNI --> RE["reencodeFrames()"]
    STD --> RE
    HSF --> RE
    HSF -.->|"rewrite fails"| RB["rollback: truncate<br/>+ standard branch"]
    RB --> STD

    RE --> CDR["computeDecodeRange()"]
    CDR --> DEC["decodeFramesIntoList()<br/>(libav decoder, thread_count=1)"]
    DEC --> SEL["selectFramesByDisplayOrder()<br/>display bounds + streamCopyLimit"]
    SEL --> ENC["runEncodePass()<br/>(libx264/x265, bf=0, forced-idr for libx264)"]
    ENC --> TEP["transformEncoderPacket()<br/>SPS-unify, HEVC seam rewrite<br/>or reorder-patch"]
    TEP --> BUF["bufferAndWriteEncoderPacket()<br/>(1-packet pending buffer)"]
    BUF --> PDF["applyPocDomainFix()<br/>(patches the last packet)"]
    PDF --> WPP["writePendingPacket()"]

    WPP -->|"standard / unification"| EOS["EOS NAL<br/>(H.264: ignored by ffmpeg)"]
    WPP -->|"HEVC RASL seam:<br/>no EOB, DPB survives"| SC
    EOS --> FND["frameNumDelta bridge"]
    FND --> SC["streamCopyFrames()<br/>+ MMCO neutralize (unification + PAFF,<br/>leading pictures only)"]
    SC --> TAIL["reencodeTail()<br/>(forced-IDR closed sub-segment)"]

    SC --> OUT["output ES"]
    TAIL --> OUT
    BUF --> ODO["mOutputDisplayOrder<br/>(source display idx per AU)"]
    SC --> ODO
    ODO --> CONS["tth26xcuttask / ttcutpreviewtask<br/>ttpreviewclip"]
    CONS -->|"TTMkvVideoOptions::displayOrder"| MKV["TTMkvMergeProvider<br/>(MKV display PTS)"]
```

## Edge semantics

| From → To | What crosses (data / order / invariant) |
|---|---|
| UI cut list → `smartCutFrames` | **Display** positions (Direction A). Every index below this line is a **decode-order AU** index. Conversion is `TTDisplayOrderMap` and nothing else. |
| `smartCutFrames` → `analyzeCutPoints` | Display pairs; `analyzeCutPoints` converts via `displayToDecode`. `endFrame` is the **max AU over a 32-frame trailing display window** — a frame displaying ≤ `endDisplay` can sit at a later AU under B-frame reorder. |
| `analyzeCutPoints` → `TTCutSegmentInfo` | Three shapes, encoded in the sentinel fields: pure stream-copy (`reencodeStartFrame < 0`), pure re-encode (`streamCopyStartFrame < 0`), mixed (both ≥ 0). `needsReencodeAtEnd` (with `tailStartFrame ≥ 0`) is an additional flag on top of the first and third shape; the pure re-encode never carries it (the collapse sets it to `false`, the display upper bound replaces the tail). |
| `smartCutFrames` → first-segment override | Only for segment 0, only when `streamCopyStartFrame ≥ 0`. Downgrades a Non-IDR re-encode to pure stream-copy **iff** the cut-in keyframe has no leading pictures (probe: any AU in `(startFrame, startFrame+16]` with `decodeToDisplay(au) < cutInDisplay`; `-1` counts as "before"). Decoder starts with an empty `delayed_pic[]`, so no IDR barrier is needed. |
| `processSegment` → `reencodeFrames` | Head mode carries `startDisplay` (display lower bound) and `streamCopyStartFrame` (AU upper bound). Returns `adjustedStreamCopyStart` when the re-encode had to swallow the whole copy GOP. |
| `selectFramesByDisplayOrder` → `ctx.framesToEncode` | Keep-predicate is **mode-dependent**: tail → `au ≥ startFrame && disp ≤ endDisplay`; pure re-encode → `startDisplay ≤ disp ≤ endDisplay`; head/mixed → `disp ≥ startDisplay && au < streamCopyLimit`. `AVFrame::pts` carries the **source AU index**, not a timestamp. |
| `selectFramesByDisplayOrder` → `*adjustedStreamCopyStart` | Boundary crossing: if any AU in `[streamCopyLimit, nextKF)` displays before `startDisplay`, the re-encode extends to `nextKF` and the stream-copy start moves with it. This is the old "Case A/B" distinction, now exact via the map. |
| `runEncodePass` → `bufferAndWriteEncoderPacket` | With `bf=0` the encoder emits packets 1:1 in submission order, so packet *k* belongs to `framesToEncode[k]`. The pending-packet buffer delays the *write* by one packet but preserves FIFO order — this is what lets `applyPocDomainFix` patch the **last** encoder packet after the fact. |
| `reencode → stream-copy` seam | The load-bearing boundary. Carries, in order: EOS NAL (resets an H.265 decoder; ffmpeg's H.264 decoder ignores it, the standins stay in the DPB) → *(standard only)* source SPS/PPS → `frame_num` continuity via `frameNumDelta` → *(unification + PAFF only)* MMCO neutralization of the copy keyframe through its last leading picture (`lastLeadingPicAu`; 0 for an IDR copy start or a keyframe without leading pictures). Getting any of these wrong drops the first copied GOP. Neutralization is PAFF-only since 2026-07-20: on frame-coded material with load-bearing adaptive marking (ONE-HD) blanket-emptying the ops inverted display order and damaged references deep into the copy. PAFF marking is load-bearing too: the former fixed 32 AUs left 16–42 copied frames deviating from the source (2026-12-24, gate `h264_seam_paff`); only the leading pictures need it, to keep the re-encode standins referenced. *(PAFF, non-IDR copy start)* Behind that span `planStandinRelease` replays the copied AUs' marking (`ttPlanStandinRelease`, `extern/tth264standins.cpp`) and `streamCopyFrames` prepends MMCO 1 commands (`ttPrependMmcoReleaseInAU`) for the standins no source command releases and for the targets of the emptied commands; left alone they enter the default lists of copied fields and collide at the next `frame_num` wrap (gate `h264_seam_paff_nonidr`). |
| `reencode → stream-copy` seam, **HEVC RASL-preserving variant** | Carries the opposite of the standard seam: source VPS/SPS/PPS are written **before** the re-encode (not at the seam) and **no EOB** is emitted, so the DPB survives and the copy-start CRA's RASL pictures resolve against the re-encode standins instead of being discarded (`NoRaslOutputFlag`). Encoder VPS/SPS are dropped, the encoder PPS is moved to a free `pps_id`, and every encoder slice is rewritten in `rewriteHevcEncoderPacket` (IDR→CRA demotion on packet 0, POC anchoring into the source `poc_lsb` domain, RPS retain extension). An SPS **content** switch at the seam would flush the DPB by itself — that is why the source sets must rule from segment start. |
| `processSegment` → `streamCopyFrames` (`frameNumDelta`) | Bridges the encoder's own `frame_num` sequence (0..N-1) to the source's — computed by `bridgeFrameNum(scStartAU, encLog2Fn)` for both branches. **EOS flushes the DPB but does not reset `PrevRefFrameNum`** — only an IDR does; hence an **IDR copy-start yields delta 0** (never patch an IDR's fn — H.264 7.4.3). Otherwise delta = `lastEncFrameNum - firstScFrameNum`, where `lastEncFrameNum = ((N-1) mod EncMaxFrameNum) + 1`. The modulo matters once `N > EncMaxFrameNum`; without it the decoder floods the DPB with dummy refs and temporal-direct B-frames lose their co-located picture. |
| `frameNumDelta`: which `log2` width? | Unification branch uses **source** `mLog2MaxFrameNum` (slices were rewritten into the source domain); standard branch uses **encoder** `mEncoderLog2MaxFrameNum`. Swapping these silently corrupts the seam. |
| `runEncodePass` / `flushEncoder` → `transformEncoderPacket` → `bufferAndWriteEncoderPacket` | Per encoder packet, after the one-shot `parseEncoderSpsFromPacket` (H.264 only). Three exclusive paths: HEVC seam fix active → `rewriteHevcEncoderPacket` (the first packet also captures the encoder SPS/PPS; failure sets `mHevcSeamRewriteFailed` and returns an empty array, which the caller turns into the rollback); H.264 SPS unification (once the encoder PPS is parsed) → `ttRewriteEncoderPacketForSourceSps`, a slice it cannot rewrite stays as encoded and its source display position goes to `mUnrewrittenFrames`; otherwise H.264 with `mReorderDelay > 0` → `ttPatchSpsNalsInAccessUnit`. H.265 without the seam fix is passed through unchanged. |
| `applyPocDomainFix` → `ctx.pendingPacket` | Patches the last encoder `poc_lsb` so `PicOrderCntMsb` does not wrap into the first copied GOP. Only H.264, only `poc_type == 0`, only when a stream-copy follows. Reads source POC at the *actual* copy start (post-adjustment). Skipped while the POC anchor is set (`mSpsUnificationPocAnchor >= 0`): the anchored POCs already end right below the copy start modulo MaxPocLsb, and the plain difference took the lsb wrap between them for a jump — the patched frame fell below its predecessors and the decoder dropped a picture (gate `h264_seam_paff_wrap`). |
| `smartCutFrames` → `processSegment` → `streamCopyFrames` (segment i → i+1) | Between segments, in the `smartCutFrames` segment loop: EOS + `writeParameterSets` + a **cumulative** `frame_num` delta (the `int& frameNumDelta` that `processSegment` passes on to `streamCopyFrames`) computed from the last non-B AU of segment *i* to the first copied AU of segment *i+1*, modulo `MaxFrameNum`. The delta is H.264 only; the EOS and parameter sets are written for H.265 too. |
| `streamCopyFrames` → output | Bulk-write (one `mmap`ped AU range, written in 8 MB chunks) **only** when no patching is needed. Forcing the per-AU path: `patchReorderFrames > 0` and `frameNumDelta ≠ 0` (both only for H.264; `frameNumDelta` also needs a known `mLog2MaxFrameNum`), and `neutralizeMmcoFrames > 0` (any codec). |
| `stream-copy → tail` seam | Clean by construction: the tail's first frame is a **forced IDR**, which resets `PrevRefFrameNum`. No `frameNumDelta`, no MMCO, no SPS unification needed across this boundary — unlike the head seam. |
| `streamCopyFrames` / `bufferAndWriteEncoderPacket` → `mOutputDisplayOrder` | One entry per written AU, in write order, holding the **source display index** (`bufferAndWriteEncoderPacket` is reached from `runEncodePass` and `flushEncoder`). Any anomaly invalidates the whole vector: a negative display index (`appendOutputDisplay`, e.g. an HEVC dropped-RASL slot) or an encoder that emits more packets than frames submitted; `outputDisplayOrder()` also returns an empty vector for a duplicate source display index. The muxer then falls back to legacy linear PTS. |
| `mOutputDisplayOrder` → `TTMkvMergeProvider` | Output-local display rank, used to assign MKV display PTS. Empty vector = "trust the muxer's linear timeline instead". |
| `smartCutFrames` → caller (failure) | The boolean return is **load-bearing**: `createH264PreviewClip` must not swallow it and keep looping over the remaining segments, muxing clips that were never written — on a badly damaged recording that piled up decoder/encoder instances until `pthread_create` failed and the GUI aborted (`ba064f15`, 2026-07-19). Callers must stop the whole preview/cut run on false, not just the current segment. |
| `requestAbort()` (GUI thread) → `checkAbort()` (worker) | Cooperative abort, added by `feature/cut-abort` (`f5a22762`..`f9352969`). `requestAbort()` is a relaxed store on `std::atomic<bool> mAbortRequested`; the worker polls it at **7 sites** — `smartCutFrames()`'s entry check and its segment loop, `streamCopyFrames()`'s per-frame path **and** its 8 MB chunked bulk-write path, `decodeFramesIntoList()`, `runEncodePass()` (per frame sent) and `flushEncoder()` — plus `TTNaluParser::parseFile()` per NAL unit, reached because `initialize()` forwards `checkAbort()` through `TTNaluParser::setAbortCallback()`. Every poll returns through the function's **normal `false` error path**, so nothing else in the engine needed an abort-aware exit. The bulk-write path was chunked (`kChunk = 8 MB`) *for* this: an un-chunked `mmap`→`write` of a whole segment has nowhere to poll. |
| `checkAbort()` → `mLastError` (**not** `setError()`) | A cancel must never read as an error. `checkAbort()` sets `mWasAborted = true` and assigns `mLastError = "aborted by user"` **directly**, deliberately bypassing `setError()`, which logs at ERROR level through `TTMessageLogger`. The same rule is why the *callers* throw the message-only `TTAbortException(msg)`: the `(file, line, msg)` overload logs at ERROR level on construction (`TTException::TTException(caller, line, msg)` calls `errorMsg`, `common/ttexception.cpp`). A cancelled cut therefore produces no error, warning or fatal line at all. The same reasoning is now shared: `TTAbortableTask::abortNow()` (`data/ttabortabletask.cpp`) carries the identical comment and constructor choice for its other two subclasses (`TTAudioOnlyCutTask`, `TTMuxTask`). |
| `mAbortRequested` / `mWasAborted` lifetimes | Deliberately asymmetric, and the asymmetry is load-bearing. `mAbortRequested` is an **input**, cleared in `initialize()` only — so a `requestAbort()` arriving *during* `initialize()` still stops the parse, and a cancel between `initialize()` and `smartCutFrames()` is not lost. `mWasAborted` is an **output**, cleared at `smartCutFrames()` entry; it is a plain `bool`, so `wasAborted()` may only be read after the run ends or across a happens-before edge, never polled live. Consequence for reuse: `initialize()` must **not** consult `wasAborted()` on a parse failure — on a reused engine that flag can still carry the previous run's value. It reads `mAbortRequested` directly instead (the `mAbortRequested.load(...)` check right after the `mParser.parseFile()` failure branch in `TTESSmartCut::initialize()`, `extern/ttessmartcut.cpp`). |
| `TTESSmartCut::seamNotes()` → `TTH26xCutTask::runCut` → `reportStep` | Per-seam fallback notes (English `tr()` strings), filled whenever the HEVC RASL-preserving seam was wanted but a preflight or the rewrite rejected it. Cleared at the start of each `smartCutFrames`. Empty is the normal case — either every seam took the fix path or no CRA+RASL seam occurred. Surfaced in the cut progress window and the log, never as an error. |
| `TTESSmartCut::unrewrittenSourceFrames()` → `TTH26xCutTask` → `TTAVData::confirmUnrewrittenFrames` | Source display positions (`-1` = unknown) of re-encoded frames whose slices `ttRewriteEncoderPacketForSourceSps` could not rewrite and kept as encoded — each logged as "SPS unification: re-encoded frame not adjusted …". Asked **after** the whole cut (video, audio, mux) in `onH26xCutFinished`: "Keep result" / "Discard", plus a clipboard copy of the list; Discard deletes `TTH26xCutTask::createdFiles()` and closes the operation as `Cancelled` ("Cut result discarded"). `--auto-cut` logs and keeps; the preview path only logs. Empty in the normal case. |

## Variant matrix — which branch fires, and what it must guarantee

`processSegment` picks a branch by `codecType()` and `isPAFF()`; `analyzeCutPoints`
picks a segment shape by keyframe/IDR status at the cut-in.

| Stream property | H.264 | H.265 |
|---|---|---|
| **CRA copy-start with RASL window** | n/a (the H.264 analogue is the `seamNeedsUnification` trigger one row down). | **RASL-preserving seam** (defect A / H.265 fix, 2026-07-21). Trigger in `planHevcSeamFix`: copy-start AU is a CRA (slice NAL type 21, not IDR/BLA) **and** ≥ 1 RASL AU (type 8/9) follows in decode order **and** the preflight passes. Preflight (all failures fall back to the standard seam with a note in `seamNotes()`): uniform source SPS, no non-flat scaling lists, all source PPS parsable with a free `pps_id`, CRA slice header + RPS readable, POC window does not wrap the `lsb` cycle, and a **measured** encoder-SPS match — `deriveX265SeamParams` derives `tu-intra/inter-depth`, `amp`, `sao`, `tmvp`, `strong-intra-smoothing` from the source SPS, `probeHevcEncoderSeamSps` opens a throwaway libx265 with `GLOBAL_HEADER` and `hevcSpsSeamCompatible` compares every CABAC-/parse-relevant field. Matching overrides preset defaults. |
| **PAFF** (field pairs) | SPS-Unification branch, always (`isPAFF ⇒ useSpsUnification`). Encoder emits MBAFF; source SPS params (`log2_max_frame_num`, `log2_max_pic_order_cnt_lsb`, `frame_mbs_only_flag`) are stamped back onto the encoder slices. EOS before copy; MMCO neutralized for the copy keyframe through its last leading picture (none for an IDR copy start or without leading pictures); `ttPatchH264SpsReorderFrames(isPAFF=true)` raises `num_ref_frames`/`max_dec_frame_buffering` for the MBAFF→PAFF DPB transition. POC anchor as for non-PAFF when the copy start is not an IDR (standin POCs below the first displayed copy frame — they stay in the DPB); `-1` (linear numbering) for an IDR copy start. Leftover standins are released explicitly (seam row above). No neutralization when the source SPS has `max_num_ref_frames == 1`: the keyframe's first field then releases the frame before it, no leading picture can reach a standin, and the emptied command would leave one at reference index 0 of the second field (gate `h264_seam_paff_leading_1ref`). Gates per case: `h264_seam_paff` (IDR copy start), `h264_seam_paff_nonidr` (no leading pictures), `h264_seam_paff_leading` (leading pictures that need the frame before the keyframe). | **n/a** — `isPAFF()` is an H.264 concept; HEVC never enters this cell. |
| **Progressive / MBAFF**, POC seam bridgeable | Standard branch **only when the copy-start keyframe is IDR or has no leading pictures**. Otherwise the `seamNeedsUnification` trigger (defect A fix, 2026-07-20: probe `kfHasLeadingPics`, non-IDR check on the copy-start AU) routes the seam through unification regardless of bridgeability. Standard seam: EOS → source SPS/PPS → `frameNumDelta` recalculated from the **encoder's** `log2_max_frame_num` → stream-copy. `applyPocDomainFix` bridges the POC seam. No MMCO neutralization. | Standard branch. EOS NAL type 37 → VPS+SPS+PPS → stream-copy. **No** `frame_num`, POC, MMCO or SPS patching at all — every one of those is gated on `NALU_CODEC_H264`. |
| **Progressive**, POC seam **not** bridgeable | SPS-Unification branch (`!pocBridgeable`). Slices rewritten into the **source** POC domain; `mSpsUnificationPocAnchor` = source `poc_lsb` of the first *displayed* copy frame (min-display AU in the copy GOP, not the copy-start AU — its leading B pictures carry smaller POCs). | Cannot occur: `pocBridgeable` is only computed for H.264. |
| **Non-IDR I-frame cut-in** (open GOP, DVB) | `needsReencodeAtStart = !isAtKeyframe \|\| !isAtIDR` → re-encode with `forced-idr=1` produces an IDR barrier. Exception: segment 0 without leading pics → override to pure stream-copy. | Same rule, same override; the IDR comes without `forced-idr` (not set for libx265): each re-encode pass opens a fresh encoder and its first picture is an IDR (measured with `tools/diag/test_smartcut_seam` on `tux_hevc4k_cra_test.265`, libx265 4.3: `IDR_N_LP` at the tail; at the RASL-preserving head seam `rewriteHevcEncoderPacket` demotes it to CRA). `findKeyframeBefore/After` accept IDR/CRA/I-slice alike. |
| **Open-GOP leading pictures** at cut-in | Excluded by the display lower bound `disp ≥ startDisplay` in `selectFramesByDisplayOrder`. | Same. HEVC RASL pictures map to `decodeToDisplay == -1` and are therefore treated as "displays before the cut-in". See `frame-order.md`. This concerns the **cut-in**; the RASL window at the **seam** is a different question and is preserved by the row above. |
| **Cut-out mid-GOP** | Tail re-encode: stream-copy ends at `tailStartFrame-1` (whole GOPs only), tail GOP re-encoded as a forced-IDR closed sub-segment bounded by `disp ≤ endDisplay`. Collapses to a pure re-encode when `tailStart ≤ streamCopyStart`. | Identical (codec-agnostic path). |

## Assumptions, contracts & pitfalls

- **Bit layer (`avstream/ttbitstream`)** — the one reader/writer for all
  H.264/H.265 NAL syntax. Reader past the end of the data: sticky
  `error()`, missing bits read as 0, `ue()`/`se()` return 0 once the flag
  is set; more than 31 leading zeros also set it, mid-buffer, after
  the 32 zero bits were consumed. A return value alone does not end every syntax loop (reference
  list modification only exits on idc 3), so the slice loops in
  `ttNeutralizeMmcoInAU` and `ttRewriteEncoderSliceForSourceSps` stop on
  `error() || atEnd()`, and both check `error()` once more after the whole
  header: a source slice that cannot be read to its end is left unchanged,
  such an encoder slice is rejected — `ttRewriteEncoderPacketForSourceSps`
  keeps the original NAL, counts it (`failedSlices`) and `transformEncoderPacket`
  records the frame for the keep/discard question after the cut (edge table).
  `ttNeutralizeMmcoInAU` rebuilds CABAC slices with alignment ones and a byte
  copy of the payload, CAVLC slices with a bit copy up to the stop bit and
  fresh trailing bits (CAVLC slice data is not byte-aligned). `num_ref_idx_lX_active_minus1` is clamped to
  the spec limit 31 for the weight-table loops. Writing appends
  (`TTBitWriter` grows); fixed-width in-place patches (`frame_num`,
  `poc_lsb`, the PAFF `mb_adaptive_frame_field_flag`) use `ttOverwriteBits`.
  **Scope limits, by design:** `ttNeutralizeMmcoInAU` does not parse
  `redundant_pic_cnt` (only Baseline/Extended profiles carry it) and
  `ttRewriteEncoderSliceForSourceSps` does not parse the L1 half of
  `pred_weight_table` (B slices; the re-encode runs with `bf=0`). Gates: `test_bitstream` (module + frozen legacy
  reference), `test_h264_syntax_golden` (every helper against
  `tools/diag/testdata/h264-syntax/golden.txt`), `test_h264_truncated_slice`
  (termination).

- **`TTESSmartCut::smartCutFrames`** — assumes: the injected or self-built
  `TTDisplayOrderMap` has exactly `frameCount()` entries; hard-fails otherwise
  (a misaligned map cannot cut accurately). Guarantees: all indices below it are
  decode-order AU indices. The two counts come from two splitters —
  `TTNaluParser::buildAccessUnits` and libav's packets (`TTFrameIndexer`).
  They agree on a picture whose slice start code is destroyed: the parser
  closes an access unit only once it holds a slice, so the left-over AUD + SEI
  open the next one, as in libav's packet (gate `au_without_slice`, H.264 and
  HEVC). In a stream copy those damaged bytes are written with the next
  picture. Any other disagreement still ends in the hard failure.

- **Who owns the engine on the abort path** — the two callers differ, and
  getting it wrong leaks the whole engine with every decoded frame it still
  holds. `TTH26xCutTask` holds its engine **by value** (`TTESSmartCut
  mSmartCut` in `data/tth26xcuttask.h`), so its lifetime is the task's and an
  abort exit needs no cleanup at all. `TTCutPreviewTask` shares **one** engine
  (`sharedSmartCut`) across all preview clips (the ES is parsed once) and
  publishes it as `mpActiveSmartCut` under `mSmartCutMutex` so `onUserAbort()`
  (GUI thread) can call `requestAbort()` on it. `createH264PreviewClip` uses a
  separate `qScopeGuard` (`clearActiveSmartCut`) that only clears the tracking
  pointer for the duration of one `smartCutFrames()` call — it never deletes,
  since the engine stays owned by `operation()`.

  `operation()` releases the shared engine in exactly one place: the
  `releaseEngine` lambda clears `mpActiveSmartCut` under `mSmartCutMutex`
  **before** it deletes the engine. A `qScopeGuard` (`engineGuard`) runs it on
  every exit of `operation()`, including the loop-top `isAborted()` throw and
  the two throws of a failed or cancelled init; the explicit `releaseEngine`
  call at the end of the function runs earlier, so the guard then finds a null
  engine and does nothing. `~TTCutPreviewTask` deletes
  `cutVideoTask` and `mpPreviewCutList`. There is no clip-local engine: a
  failed shared init fails the preview (`docs/completed-work.md`).

- **`analyzeCutPoints`** — assumes: a keyframe exists within the segment,
  otherwise it degrades to a full re-encode. The `endFrame` search window is
  **32 display frames** and the `maxKeptAU` search window is **64 AUs**; a
  reorder depth beyond those windows would silently truncate the segment. Both
  are fixed constants, not derived from `mReorderDelay`.

- **`processSegment` / `useSpsUnification`** — the branch condition
  (`extern/ttessmartcut.cpp`) is `H.264 && (isPAFF || !pocBridgeable ||
  seamNeedsUnification)` — three independent triggers, not two. The third,
  `seamNeedsUnification` (defect A fix, see the variant matrix row
  "Progressive / MBAFF, POC seam bridgeable"), fires for a **bridgeable**
  progressive seam too whenever the copy-start keyframe is non-IDR with
  leading pictures — this bullet previously omitted it. **Pitfall:**
  `CLAUDE.md` describes SPS Unification as a PAFF-only mechanism. It is not —
  a progressive H.264 stream with a non-bridgeable POC seam, or with a
  bridgeable one but leading-pic-bearing non-IDR copy-start, takes the same
  branch. Conversely the MMCO neutralization is emitted *only* by this
  branch and, inside it, only for PAFF, and there only over the non-IDR copy keyframe and its
  leading pictures (`lastLeadingPicAu`, same probe window as
  `kfHasLeadingPics`) — narrower than the branch itself.

- **`pocDomainBridgeable`** — since `1893497` the encoder POC width is
  **measured up front** by `probeEncoderPocParams()` (one throwaway libx264
  open with `GLOBAL_HEADER`; the SPS sits in `extradata` without encoding a
  frame; knobs mirrored from parser-derived sources — probe==real verified
  empirically for progressive AND MBAFF). `kExpectedEncoderLog2PocLsb = 4`
  is only the fallback (probe failure / poc_type ≠ 0), and per H.264
  7.4.2.1.1 `log2_max_poc_lsb >= 4`, so the old assumption could only ever
  be conservative — the feared "seam wrongly called bridgeable" direction is
  spec-impossible. `parseEncoderSpsFromPacket` cross-checks probe vs. real
  per-segment SPS and warns loudly on mismatch (log2 AND poc_type).
  **Measured fact (2026-07-12):** libx264 picks **poc_type 2** for
  progressive bf=0 encodes; poc_type 0 (with log2 4) only under interlace
  flags. Every progressive cut has always run with a poc_type-2 encoder —
  `applyPocDomainFix` never fires there (no poc_lsb exists), seam continuity
  is carried by EOS + the frame_num bridge, and the 4-based classification
  is a consequence-free heuristic routing onto proven paths (deliberately
  unchanged; byte-identity is the contract). The old "log2=4" framing
  applies to the interlaced case only.

- **`selectFramesByDisplayOrder`** — guarantees: `AVFrame::pts` carries the
  source AU index. The head/mixed selection filters by the display lower bound
  (`disp >= startDisplay`) and caps at `au < streamCopyLimit`; it has no AU
  lower bound (only the tail mode has `au >= startFrame`).

- **`decodeFramesIntoList`** — assumes `thread_count = 1` on the decoder.
  Frame-threading reassigns PTS and would break the AU-index-in-`pts` contract.

- **`runEncodePass`** — assumes `max_b_frames = 0`, which is what makes the
  packet↔frame 1:1 mapping (and therefore `mOutputDisplayOrder`) valid. The
  encoder is recreated per re-encode pass (`resetDecoderForSegment`, once per
  `reencodeFrames` call, tail included) because libx264's lookahead cannot
  restart after a flush. The decoder is recreated there too, not flushed: a
  flushed one returned no frame for the tail of a PAFF cut with two reference
  frames (gate `h264_seam_paff_tail`). A decode that returns no frame at all
  fails the cut in `reencodeFrames` — the encoder is set up from the first
  decoded frame, so there is none to flush.

- **`decodeFramesIntoList` / `runEncodePass` — `av_packet_alloc` failure** —
  an allocation failure calls `setError(...)` and returns `false` from the
  per-AU/per-frame loop; it must not `break` out of it, because the function
  would then fall through to its normal drain-and-`return true` path and
  silently truncate the segment. `flushEncoder`'s own `av_packet_alloc` check
  returns `false` too (without `setError`).

- **`streamCopyFrames`** — **pitfall:** `neutralizeMmcoFrames > 0` sets
  `needsPatching`, which disables the bulk-write fast path *regardless of codec*,
  while the neutralization itself is H.264-gated. Currently unreachable for HEVC
  (only the H.264-only unification branch passes a non-zero count), but the guard
  is a codec check away from being a silent performance cliff.

- **EOS + Non-IDR (defect A — H.264 FIXED 2026-07-20 via `seamNeedsUnification`
  trigger; H.265 RASL loss FIXED 2026-07-21 via the RASL-preserving seam, see
  the variant matrix row "CRA copy-start with RASL window". Everything the
  paragraph below says about the H.265 loss describes the behavior BEFORE that
  fix and the measurements the fix is built on; it is kept because the fallback
  path still produces exactly this behavior when the preflight rejects a seam)**
  — after EOS
  the decoder's DPB is flushed (H.265; ffmpeg's H.264 decoder ignores the EOS
  and keeps the pictures, measured 2026-12-24) but `PrevRefFrameNum` is not reset. The standard
  branch bridges `frame_num` with `frameNumDelta`, but the **leading pictures of
  the non-IDR copy-start keyframe** still reference pre-EOS frames; the bridge
  makes those references resolve to *wrong* pictures instead of missing ones.
  Measured damage: exactly the copy-start keyframe's leading pics (1 frame at
  `bf=1` synthetic, 3 frames on real ONE-HD 720p50 material), everything after
  bit-identical, frame count preserved — i.e. **silent** corruption (`bf=1`
  produced zero decoder errors; `bf≥2` logs `mmco: unref short failure`).
  The old claim "the extension always fires at `has_b_frames ≥ 2`" is
  **disproven**: the boundary-crossing extension fires only when leading pics
  display *before the cut-in* (cuts landing inside the copy-start keyframe's
  reorder window), never for ordinary mid-GOP cuts. Reachability is real-world:
  ARD/ONE progressive HD DVB is non-IDR throughout (0 IDR in 600-frame probes,
  Tatort/Petrocelli). **H.265 variant (measured 2026-07-17): silent frame LOSS
  instead of corruption** — the copy-start CRA's RASL pictures are discarded
  after the EOS (`NoRaslOutputFlag = 1`): a synthetic x265 open-gop `bf=4` cut
  lost exactly 4 frames (the RASL window, display 196–199), zero decoder
  errors, all delivered frames clean. **Measured 2026-07-20 (both fix-design
  checkpoints resolved):** (1) the extension/next-keyframe idea is refuted —
  every mid-GOP cut already seams at a "next keyframe", and moved seams show
  the identical damage class. Two standard-branch seams (KF with 1 and with 3
  leading Bs) both emit **the keyframe N display slots early, followed by the
  N leading Bs silently corrupted** (hashes match no source frame; 0–1 decoder
  errors; everything from the KF on bit-identical). The same seam class
  through the **unification branch** is benign: correct order, correct
  content at re-encode quality (SSIM 0.97–0.98 vs 0.92 neighbor baseline),
  zero errors — i.e. MMCO neutralization + POC-domain continuity achieve
  standin-resolution WITH the EOS in place; severity is a POC lottery via
  `pocBridgeable`. Evidence-backed fix direction: give the standard-branch
  seam the unification seam treatment. H.265: the RASL loss moves with the
  seam unchanged (next-CRA seam loses exactly its RASL window again).
  (2) The suspected A/V shift is refuted: the app-faithful mux
  (`outputDisplayOrder`) gives RASL AUs their own PTS slots; the MKV timeline
  stays content-true (PTS gap at the seam, full total duration) — the symptom
  is a ~200 ms freeze, no cumulative sync drift. For H.264 the container PTS
  also carry the correct slots, masking the ES-level display inversion on
  PTS-honoring players; the visible symptom is N corrupt frames + a
  non-monotonic PTS wobble. **Fix (2026-07-20, H.264):** non-IDR copy-start
  keyframes with leading pictures take the unification branch
  (`seamNeedsUnification`, probe `kfHasLeadingPics` — decodeToDisplay -1
  counts as "before"); IDR and leading-pic-free seams keep the byte-identical
  standard path. Two latent unification defects fixed with it: RPLM
  short-term diffs are translated from the encoder's modular PicNum domain
  (MaxPicNum 16, full-cycle no-op padding entries!) into the linear source
  numbering, and MMCO neutralization is PAFF-only. Residual: one benign
  `mmco: unref short failure` per seam on periodic-MMCO sources (chain
  reestablishment, pixel-neutral — window-shift proof). Quality gate:
  `tools/diag/gate_h264_seam.sh` (COUNT/DECERR/ORDER/COPY verdicts).
  Repro harnesses:
  `tools/diag/test_smartcut_seam.cpp`, `tools/diag/test_mkvmux.cpp`;
  the artifacts of that time are lost (2026-08-16).

- **SPS-Unification × poc_type-2 encoder (defect B — FIXED 2026-07-16)** —
  `ttRewriteEncoderSliceForSourceSps` step 8 was gated on
  `encLog2MaxPocLsb > 0 && srcLog2MaxPocLsb > 0`: with a progressive
  (poc_type 2) encoder it skipped the `pic_order_cnt_lsb` write entirely, while
  the rewritten slice runs under the **source** SPS (poc_type 0), which
  requires the field. Every rewritten slice header was bit-shifted from that
  point → mass corruption ("illegal reordering_of_pic_nums_idc", "corrupted
  macroblock 0 0"), measured 495 decoder-error lines and 13/1001 frames lost on
  a real Petrocelli cut. Reachable whenever a **progressive** non-IDR source
  hits a non-bridgeable POC seam (~2 of 6 probed cut positions); the MBAFF/PAFF
  unification cases (encoder poc_type 0) were unaffected — and were the only
  ones ever exercised. The probe/real cross-check warnings did not cover this
  hole (both report poc_type 2, consistently); the computed POC anchoring base
  was silently never written.
  **Fix:** the gate is now `srcLog2MaxPocLsb > 0` alone; when the encoder slice
  carries no POC field (`encLog2MaxPocLsb == 0`) nothing is consumed and the
  anchored `pic_order_cnt_lsb` is **inserted** (`delta_pic_order_cnt_bottom`
  written as 0 if the encoder PPS requires its presence). Verified: the broken
  Petrocelli seams heal (0 decoder errors, exactly 1001 frames, copy region
  bit-identical to source outside the defect-A window); MBAFF unification
  (encoder poc_type 0) and the standard branch are **byte-identical** to
  pre-fix. Residual seam drift at such cuts (34 frames, SSIM ≥ 0.84, no
  artifacts) is defect A's cross-seam reference mechanism, tracked separately.

- **SPS-Unification × byte-aligned slice header (defect E — FIXED
  2026-07-19)** — `ttRewriteEncoderSliceForSourceSps` step 17 read and wrote
  the CABAC alignment bits **unconditionally** (1 alignment bit + pad). Per
  H.264 7.3.4 `cabac_alignment_one_bit` exists only *while* the header is
  not byte-aligned; a header ending exactly on a byte boundary has none.
  The unification deltas (+1 bit frame_num 4→5, +3 bits poc_lsb 4→7,
  +2 bits pps_id 0→1) pushed a 42-bit x264 IDR header to exactly 48 bits →
  a spurious 0xFF byte landed before the CABAC payload → ffmpeg discarded
  the slice silently ("no picture", all 1620 MBs concealed gray), and the
  following bf=0 P-frames (~98 % skip MBs) propagated the gray to the next
  stream-copy IDR. Symptom looked position-local ("only this cut is gray")
  but is pure per-slice header-bit-length luck — a neighbouring seam on the
  same recording had a 50-bit header and was clean. The read side had the
  symmetric bug (would eat 8 payload bits if an x264 header ever ended
  aligned). **Fix:** both sides now pad conditionally (`(8 - pos % 8) % 8`,
  the same pattern `ttNeutralizeMmcoInAU` always used; `ttPatchFrameNumInAU` /
  `applyPocDomainFix` patch values at fixed bit width and were never
  affected). H.265 never enters the rewriter (both transform paths are
  H.264-gated). Gates: gray seam heals (0 concealment, luma matches
  source); progressive/MBAFF/PAFF unification outputs and the standard
  branch stay **byte-identical**. Diag: `tools/diag/test_feed_decode.cpp`
  (decoder-feed isolation); the minimal repro streams are lost (2026-08-16).

## Redundancy / consolidation candidates



- **Two** encoder→copy
  `frame_num` bridge computations (unification branch, standard branch) — the
  inter-segment block in `smartCutFrames` is a **different** computation
  (source→source, cumulative across segments, load-bearing `int&` semantics) and
  stays separate. The two copies differed in more than the `log2` width: the
  unification guard was `fn > 0` (skipped bridging a non-IDR keyframe wrapped to
  fn 0), the standard guard `fn >= 0` (patched IDR `frame_num` — violates H.264
  7.4.3, tolerated by libav). Both now call `bridgeFrameNum(scStartAU, encLog2Fn)`
  with one semantic: parser `isIDR` test (never patch an IDR; bridge a wrapped
  non-IDR), delta 0 on unreadable fn, the wrap correction once. Verified
  bit-identical on all non-IDR material; on a purpose-built IDR-copy-start
  project the bitstream changes as intended with byte-identical decoded frames.

- The four EOS-emit sites (`processSegment` unification/
  standard/tail epilogue, `smartCutFrames` inter-segment) now call
  `writeEos(outFile)`; the codec dispatch (H.264 type 11 / H.265 type 37) lives
  once. The unification branch's H.264 write is unconditional
  in effect (that branch is H.264-only).

- **Parameter-set writing after EOS is asymmetric**: the standard branch (and,
  until its removal in `3191d98`, the fallback branch) calls
  `writeParameterSets` after the EOS; the unification branch
  deliberately does **not** (the first copied keyframe AU carries inline SPS/PPS,
  and writing duplicates makes the h264 parser merge them into one oversized
  packet → "Invalid NAL unit size"). This asymmetry is correct but load-bearing
  and easy to "clean up" into a bug. Documented here so it is not.
