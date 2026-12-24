/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

// ----------------------------------------------------------------------------
// TTESSMARTCUT
// Smart Cut engine for H.264/H.265 elementary streams
// Re-encodes only partial GOPs at cut boundaries, stream-copies the rest
// ----------------------------------------------------------------------------

#ifndef TTESSMARTCUT_H
#define TTESSMARTCUT_H

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>
#include <QFile>
#include <QObject>
#include <atomic>

#include "../avstream/ttnaluparser.h"
#include "../avstream/ttdisplayordermap.h"
#include "tthevcseam.h"

// Forward declarations for libav types
struct AVDictionary;
struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;
struct TTStandinReleasePlan;

// ----------------------------------------------------------------------------
// Cut segment information
// ----------------------------------------------------------------------------
struct TTCutSegmentInfo {
    int startFrame;     // First AU to keep (decode order; = displayToDecode(startDisplay))
    int endFrame;       // Last AU to keep (decode order)
    int startDisplay;   // First display position to keep (UI cut-in, Direction A)
    int endDisplay;     // Last display position to keep (UI cut-out)

    // Analyzed info
    int cutInGOP;                // GOP containing cut-in point
    int cutOutGOP;               // GOP containing cut-out point
    bool needsReencodeAtStart;   // Cut-in is not at keyframe
    bool needsReencodeAtEnd;     // Cut-out is at B-frame (optional)

    // Frame ranges
    int reencodeStartFrame;      // First frame to re-encode (-1 if none)
    int reencodeEndFrame;        // Last frame to re-encode (-1 if none)
    int streamCopyStartFrame;    // First frame to stream-copy
    int streamCopyEndFrame;      // Last frame to stream-copy

    // Frame-accurate cut-OUT (tail re-encode). When needsReencodeAtEnd is true,
    // stream-copy ends at streamCopyEndFrame (= tailStartFrame-1) and the tail
    // GOP [tailStartFrame .. ] is re-encoded keeping only display <= endDisplay.
    int tailStartFrame;          // AU/decode index: keyframe starting the re-encoded tail (-1 if none)
};

// ----------------------------------------------------------------------------
// TTESSmartCut class
// ----------------------------------------------------------------------------
class TTESSmartCut : public QObject
{
    Q_OBJECT

public:
    TTESSmartCut();
    ~TTESSmartCut();

    // Override encoder preset (0-8, -1 = use TTCut settings)
    void setPresetOverride(int presetIndex) { mPresetOverride = presetIndex; }

    // Inject the display-order <-> decode-order (AU) map. When set (Task 6),
    // smartCutFrames uses it instead of building its own from the input file.
    void setDisplayOrderMap(const TTDisplayOrderMap& map) { mDisplayMap = map; }

    // Initialize with ES file
    bool initialize(const QString& esFile, double frameRate = -1);
    void cleanup();
    bool isInitialized() const { return mIsInitialized; }

    // File info
    QString inputFile() const { return mInputFile; }
    int frameCount() const;
    int gopCount() const;
    double frameRate() const { return mFrameRate; }

    // Smart Cut operation
    // Frame-based version
    // cutFrames: pairs of (startFrame, endFrame) - frames to KEEP
    bool smartCutFrames(const QString& outputFile,
                        const QList<QPair<int, int>>& cutFrames);

    // Analyze cut points without performing cut
    QList<TTCutSegmentInfo> analyzeCutPoints(const QList<QPair<int, int>>& cutFrames);

    // Check if SPS changes between frame and frame+1 (or frame-1 for cutIn)
    bool hasSPSChangeAtBoundary(int frameIndex, bool isCutOut);

    // B-frame reorder delay (frames)

    // Statistics from last cut
    int framesStreamCopied() const { return mFramesStreamCopied; }
    int framesReencoded() const { return mFramesReencoded; }
    int64_t bytesWritten() const { return mBytesWritten; }

    // Actual output frame ranges from last smartCutFrames() call.
    // B-frame reorder delay may shift segment start AUs forward,
    // so actual start frames can differ from the requested cut-in frames.
    QList<QPair<int, int>> actualOutputFrameRanges() const { return mActualOutputRanges; }

    // Display position (frame units, output-local) of each mux packet in the
    // written ES, in write order. Empty when tracking was invalidated (any
    // anomaly) — callers then keep the muxer's legacy linear PTS behavior.
    QVector<int> outputDisplayOrder() const;

    // Error handling
    QString lastError() const { return mLastError; }

    // Seam fallback notes collected during smartCutFrames (English tr()
    // strings; empty when every seam took the RASL-preserving path or no
    // H.265 CRA+RASL seam occurred).
    QStringList seamNotes() const { return mSeamNotes; }

    // Source display positions of re-encoded frames whose slices could not
    // be rewritten for SPS unification and were written as the encoder
    // produced them (-1 when the position is unknown). Such a frame may
    // decode with artefacts; the caller asks the user whether to keep the
    // result. Empty in the normal case.
    QList<int> unrewrittenSourceFrames() const { return mUnrewrittenFrames; }

    // Cooperative abort: thread-safe request from any thread (GUI or task's
    // onUserAbort). Work loops poll the flag and return through the normal
    // false/error path; wasAborted() distinguishes abort from real errors.
    void requestAbort() { mAbortRequested.store(true, std::memory_order_relaxed); }
    bool wasAborted() const { return mWasAborted; }

signals:
    void progressChanged(int percent, const QString& message);

private:
    struct ReencodeContext;  // forward; defined in ttessmartcut.cpp

    // State
    bool mIsInitialized;
    int mPresetOverride;     // -1 = use TTCut settings, 0-8 = override preset
    QString mInputFile;
    double mFrameRate;

    // NAL parser
    TTNaluParser mParser;

    // Display-order <-> decode-order (AU) map. Injected via setDisplayOrderMap
    // (Task 6) or built standalone from mInputFile in smartCutFrames.
    TTDisplayOrderMap mDisplayMap;

    // Libav contexts for decode/encode
    AVCodecContext* mDecoder;
    AVCodecContext* mEncoder;

    // Decoded frame parameters (set after first successful decode)
    // These are used to initialize the encoder with correct parameters
    int mDecodedWidth;
    int mDecodedHeight;
    int mDecodedPixFmt;  // AVPixelFormat
    bool mInterlaced;    // true if source is interlaced (MBAFF/PAFF)
    bool mTopFieldFirst; // true if TFF, false if BFF

    // B-frame reorder delay (measured from decoder)
    int mReorderDelay;

    // H.264 frame_num field width in bits (log2_max_frame_num_minus4 + 4)
    int mLog2MaxFrameNum;

    // Source SPS: POC-related fields for poc_lsb domain mismatch fix
    int mLog2MaxPocLsb;       // log2_max_pic_order_cnt_lsb (0 if poc_type != 0)
    int mPocType;             // pic_order_cnt_type (0, 1, or 2; -1 if unknown)
    bool mFrameMbsOnly;       // frame_mbs_only_flag

    // Encoder SPS: parsed from encoder extradata for poc_lsb patching
    int mEncoderLog2MaxFrameNum;
    int mEncoderLog2MaxPocLsb;
    int mEncoderPocType;
    bool mEncoderFrameMbsOnly;

    // Probed encoder POC parameters (one throwaway libx264 open with
    // GLOBAL_HEADER per run, before the first branch decision). -1 = probe
    // failed or not run; kExpectedEncoderLog2PocLsb stays the fallback.
    bool mPocProbeDone = false;
    int  mProbedEncoderLog2PocLsb = -1;
    int  mProbedEncoderPocType = -1;

    // SPS Unification mode: rewrite encoder output to match source SPS
    // Set by processSegment() for PAFF H.264, checked in reencodeFrames()
    bool mSpsUnification;
    QFile* mSpsUnificationOutFile;  // output file for encoder PPS injection
    // poc_lsb of the stream-copy start AU when unification runs for a
    // non-bridgeable POC seam; -1 otherwise (PAFF keeps the legacy linear
    // POC numbering for byte-identical output).
    int mSpsUnificationPocAnchor;   // source poc_lsb at copy start, or -1
    int mSpsUnificationPocBase;     // poc_lsb for encoder frameIndex 0, or -1
    int mEncoderPacketsWritten;     // track encoder packets for PPS injection

    // --- HEVC seam fix (Defekt A / H.265, spec 2026-07-21) ---
    bool mHevcSeamFix;                 // fix mode active for current segment
    bool mHevcSeamRewriteFailed;       // P5: rewrite failed -> rollback
    QString mHevcSeamFailReason;
    THevcSliceRewriteCtx mHevcSeamCtx;
    QString mHevcSeamX265Params;       // derived x265-params for setupEncoder
    QStringList mSeamNotes;            // fallback notes (GUI)
    QList<int>  mUnrewrittenFrames;    // see unrewrittenSourceFrames()

    static QString deriveX265SeamParams(const THevcSpsSeamInfo& src);
    bool probeHevcEncoderSeamSps(const THevcSpsSeamInfo& srcSps,
                                 const QString& x265Params,
                                 THevcSpsSeamInfo* encSps);
    static bool hevcSpsSeamCompatible(const THevcSpsSeamInfo& src,
                                      const THevcSpsSeamInfo& enc,
                                      QString* reason);
    bool planHevcSeamFix(const TTCutSegmentInfo& segment);

    // Output display-order tracking for the MKV muxer. One entry per written
    // parser AU (= one frame; TTNaluParser merges PAFF field pairs), in write
    // order, holding the SOURCE display index; outputDisplayOrder() converts
    // to output-local rank. Invalidated on any anomaly — muxer then falls
    // back to legacy linear PTS.
    QVector<int> mOutputDisplayOrder;
    bool mOutputDisplayOrderValid;
    void appendOutputDisplay(int mapDisplayIndex, int srcAuIndex);

    // Encoder PTS counter (reset per segment in setupEncoder)
    int64_t mEncoderPts;

    // Statistics
    int mFramesStreamCopied;
    int mFramesReencoded;
    int64_t mBytesWritten;

    // Progress tracking
    int mTotalFrames;
    int mCurrentSegment;
    int mTotalSegments;

    // Work-weighted progress (measured cost ratio encode/copy):
    int  weightedProgressPercent(int encodeInFlight) const;
    void emitCutProgress(const QString& msg, int encodeInFlight);

    // Planned work split (from analyzeCutPoints results) + measured cost:
    int    mPlannedCopyFrames   = 0;
    int    mPlannedEncodeFrames = 0;
    qint64 mCopyMsAcc   = 0;
    qint64 mEncodeMsAcc = 0;
    int    mCopyFramesAcc   = 0;
    int    mEncodeFramesAcc = 0;
    int    mLastEmittedPercent = 0;

    // Seed for the encode/copy cost ratio k (see weightedProgressPercent):
    // the LAST run's measured k for this codec, loaded in initialize() and
    // used as the fallback weight until this run has measured both rates
    // itself. This is a machine-relative RATIO, not an absolute-time
    // calibration, so it does not fall under "video has no stored
    // calibration" (that rule is about mux/audio-style ms-per-work-unit
    // factors for absolute ETA; k only rebalances copy vs. encode frames
    // against each other within the video stage). < 0 = not yet seeded.
    double mSeedK = -1.0;

    // Cooperative abort flag. Cleared ONLY in initialize() -- nowhere else.
    // Precise timing: a requestAbort() that arrives AFTER initialize() has
    // run intentionally fails the next (or current) smartCutFrames() call at
    // its entry check. One that arrives BEFORE initialize() is discarded --
    // initialize()'s clear (extern/ttessmartcut.cpp) runs after it and wins.
    // Every owner constructs a fresh TTESSmartCut per operation, so a stale
    // request can never leak into an unrelated later run.
    std::atomic<bool> mAbortRequested { false };
    bool mWasAborted = false;   // output, not input; cleared at smartCutFrames() entry

    // Actual output frame ranges (start AU may differ from requested due to B-frame reorder)
    QList<QPair<int, int>> mActualOutputRanges;

    // Error handling
    QString mLastError;
    void setError(const QString& error);

    // Poll point for cooperative abort (see mAbortRequested / mWasAborted).
    bool checkAbort();

    // Internal methods

    // Setup decoder/encoder
    bool setupDecoder();
    bool setupEncoder();
    bool probeEncoderPocParams();
    // Opens a throwaway encoder with GLOBAL_HEADER so its parameter sets
    // land in extradata without encoding a frame; frame rate, bf=0 and
    // single-threading as in setupEncoder(). Consumes *opts. Empty on
    // failure. Shared by the H.264 POC probe and the HEVC seam probe.
    QByteArray probeEncoderExtradata(const char* codecName, int width, int height,
                                     int bitDepthLuma, bool interlaced,
                                     AVDictionary** opts);
    // The preset index setupEncoder() and the probes use: the per-cut
    // override when set, else the settings value, clamped to the table.
    int effectivePresetIndex() const;
    void freeDecoder();
    void freeEncoder();

    // Process a single segment
    // frameNumDelta: H.264 frame_num offset for inter-segment continuity
    // actualStartAU: output — actual first AU written (may differ from segment.startFrame)
    bool processSegment(QFile& outFile, const TTCutSegmentInfo& segment,
                        int& frameNumDelta, int* actualStartAU = nullptr);

    // Stream-copy NAL units (no re-encoding)
    // patchReorderFrames > 0: patch inline H.264 SPS NALs with max_num_reorder_frames
    // frameNumDelta != 0: patch H.264 slice frame_num for inter-segment continuity
    // standinRelease: MMCO 1 commands to prepend to one copied AU (PAFF seam)
    bool streamCopyFrames(QFile& outFile, int startFrame, int endFrame,
                          int patchReorderFrames = 0, int frameNumDelta = 0,
                          int neutralizeMmcoFrames = 0,
                          const TTStandinReleasePlan* standinRelease = nullptr);

    // Re-encode frames (for partial GOPs)
    // streamCopyStartFrame: AU index where stream-copy begins after re-encode (-1 if none)
    // adjustedStreamCopyStart: output — if re-encode consumed frames past streamCopyStartFrame,
    //   this is set to the new stream-copy start (next keyframe). -1 if unchanged.
    // actualStartAU: output — the actual first AU that was encoded (may differ from startFrame
    //   due to B-frame display-order mapping). -1 if unchanged.
    bool reencodeFrames(QFile& outFile, int startFrame, int endFrame,
                        int streamCopyStartFrame, int* adjustedStreamCopyStart = nullptr,
                        int* actualStartAU = nullptr, int startDisplay = -1,
                        int endDisplay = -1, bool tailMode = false);

    // Re-encode the tail GOP [tailStartFrame ..] keeping only frames displaying
    // <= endDisplay; forced-IDR closed sub-segment (frame-accurate cut-out).
    bool reencodeTail(QFile& outFile, int tailStartFrame, int endDisplay);

    // Compute decode range for re-encoding: decodeStart with runway extension,
    // decodeEnd with pre-extension to next keyframe after streamCopyStartFrame.
    bool computeDecodeRange(ReencodeContext& ctx);

    // Reset decoder (flush) and recreate encoder for a new segment.
    // libx264's lookahead can't be restarted after flush, hence the recreate.
    bool resetDecoderForSegment(ReencodeContext& ctx);

    // One-shot encoder init based on a probed decoded frame's parameters.
    // Idempotent: returns true immediately if ctx.encoderInitialized is already true.
    bool ensureEncoderInitialized(ReencodeContext& ctx, AVFrame* probeFrame);

    // Decode all frames in [ctx.decodeStart, ctx.decodeEnd] plus drain on EOF,
    // appending each decoded AVFrame* to ctx.allDecodedFrames. Calls
    // ensureEncoderInitialized on the first received frame. Tracks
    // mReorderDelay from decoder->has_b_frames.
    bool decodeFramesIntoList(ReencodeContext& ctx);

    // Display-order based frame selection (PAFF and non-PAFF, unified), with
    // three modes:
    //   head/mixed: DISPLAY >= ctx.startDisplay && AU < stream-copy boundary
    //   pure re-encode (streamCopyStartFrame<0, endDisplay>=0):
    //               ctx.startDisplay <= DISPLAY <= ctx.endDisplay
    //   tail (ctx.tailMode): AU >= ctx.startFrame && DISPLAY <= ctx.endDisplay
    // Sets ctx.framesToEncode, ctx.streamCopyLimit,
    // *ctx.adjustedStreamCopyStart. The cut-in boundary-crossing extension
    // applies only to head/mixed mode.
    void selectFramesByDisplayOrder(ReencodeContext& ctx);

    // One-shot parse of encoder's H.264 SPS from the first encoder packet.
    // Idempotent: returns immediately if ctx.encoderSpsParsed. No-op for HEVC.
    void parseEncoderSpsFromPacket(ReencodeContext& ctx, const QByteArray& rawData);

    // Apply SPS Unification rewrite (H.264 + mSpsUnification + parsed) OR
    // SPS Reorder Patch (H.264 + mReorderDelay > 0). HEVC and pre-parse:
    // returns input unchanged.
    QByteArray transformEncoderPacket(ReencodeContext& ctx, const QByteArray& rawData);

    // Buffer the previous packet to outFile and store transformedData as the
    // new pending packet. Increments ctx.packetsReceived and mEncoderPacketsWritten.
    bool bufferAndWriteEncoderPacket(ReencodeContext& ctx, const QByteArray& transformedData);

    // Iterate ctx.framesToEncode, send each to encoder, drain output packets.
    // Calls parseEncoderSpsFromPacket + transformEncoderPacket +
    // bufferAndWriteEncoderPacket per output packet.
    bool runEncodePass(ReencodeContext& ctx);

    // Send NULL frame to encoder, drain remaining packets via the same
    // parse → transform → buffer-and-write chain as runEncodePass.
    bool flushEncoder(ReencodeContext& ctx);

    // POC domain mismatch fix: patch poc_lsb in ctx.pendingPacket to prevent
    // PicOrderCntMsb wrap at the re-encode→stream-copy transition. Only
    // applies to H.264 with poc_type=0 when stream-copy follows re-encode.
    void applyPocDomainFix(ReencodeContext& ctx);

    // Final flush: write the buffered last packet (post-poc-patch) to outFile.
    bool writePendingPacket(ReencodeContext& ctx);

    // Helper: write NAL unit with start code

    // Helper: write parameter sets (SPS/PPS/VPS)
    // patchReorderFrames > 0: patch H.264 SPS to add bitstream_restriction
    // with max_num_reorder_frames = patchReorderFrames
    bool writeParameterSets(QFile& outFile, int patchReorderFrames = 0);

    // Write the codec's EOS NAL to flush the decoder DPB at a splice point.
    void writeEos(QFile& outFile) const;

    // Bridge the encoder AUs' frame_num sequence to the stream-copy start.
    // Returns the delta to add to every copied AU's frame_num (0 = don't
    // patch). encLog2Fn is the frame_num width of the encoder AUs as written
    // to the output: source width when SPS unification rewrote the slices,
    // encoder SPS width otherwise. Not const: readAccessUnitData does file I/O.
    int bridgeFrameNum(int scStartAU, int encLog2Fn);
    // PAFF seam, non-IDR copy start: which re-encode standins the copied
    // stream never releases (see extern/tth264standins.h)
    TTStandinReleasePlan planStandinRelease(int scStart, int scEnd, int frameNumDelta,
                                            int neutralizeCount);

    // Time/frame conversion
};

#endif // TTESSMARTCUT_H
