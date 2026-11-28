/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/* Originally TTCut (c) 2003-2010 B. Altendorf / TriTime                      */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

// ----------------------------------------------------------------------------
// TTAVDEODATA
// ----------------------------------------------------------------------------

#ifndef TTAVDATA_H
#define TTAVDATA_H

#include <QThread>
#include <QObject>
#include <QList>
#include <QListIterator>
#include <QMap>
#include <QSet>
#include <QStringList>
#include <QPair>
#include <functional>
#include <atomic>

#include "ttcutlist.h"
#include "ttavlist.h"
#include "ttstreampoint.h"
#include "../common/ttprogressestimator.h"

#include <QMessageBox>
#include "ttcutprojectdata.h"
#include "ttpreviewclip.h"

class TTThreadTaskPool;
class TTThreadTask;
class TTMessageLogger;
class TTAVStream;
class TTAudioStream;
class TTVideoStream;
class TTESInfo;
class TTOpenVideoTask;
class TTOpenAudioTask;
class TTOpenSubtitleTask;
class TTSubtitleStream;
class TTCutPreviewTask;
class TTCutVideoTask;
class TTH26xCutTask;
class TTAudioOnlyCutTask;
class TTMuxTask;
class TTMplexProvider;
class TTCutProjectData;
class TTMuxListData;
class TTMuxListDataItem;

/* /////////////////////////////////////////////////////////////////////////////
 * TTAVData
 */
class TTAVData : public QObject
{
  Q_OBJECT

  public:
    TTAVData();
    ~TTAVData();

    void clear();

    // Re-emit cutDataReloaded so external observers (e.g. cut list view) can
    // refresh after a deferred state change (audio streams ready, marker
    // imported). Replaces direct external `emit mpAVData->cutDataReloaded()`
    // which is deprecated in Qt 5+.
    void emitCutDataReloaded()  { emit cutDataReloaded(); }

    void      openAVStreams(const QString& videoFilePath);
    void      writeProjectFile(const QFileInfo& fInfo,
                               const QList<TTStreamPoint>& streamPoints = QList<TTStreamPoint>(),
                               const TTLogoProjectData& logoData = TTLogoProjectData());
    void      readProjectFile(const QFileInfo& fInfo);

    void      appendCutEntry(TTAVItem* avItem, int cutIn, int cutOut);
    void      copyCutEntry(const TTCutItem& cutItem);
    void      sortCutItemsByOrder();


    TTAVItem* avItemAt(int index)         { return mpAVList->at(index); }
    int       avCount()                   { return mpAVList->count(); }

    TTCutItem cutItemAt(int index)        { return mpCutList->at(index); }
    int       cutIndexOf(const TTCutItem& item) { return mpCutList->indexOf(item); }
    int       cutCount()                  { return mpCutList->count(); }



    TTAVItem* doOpenVideoStream(const QString& filePath, int order=-1);
    void      doOpenAudioStream(TTAVItem* avItem, const QString& filePath, int order=-1);
    void      doOpenSubtitleStream(TTAVItem* avItem, const QString& filePath, int order=-1);

    void      setPendingAudioLanguage(TTAVItem* avItem, int order, const QString& lang);
    void      setPendingAudioDelay(TTAVItem* avItem, int order, int delayMs);
    void      setPendingAudioRepairs(TTAVItem* avItem, int order, const QList<TTAudioRepairItem>& repairs);
    void      setPendingSubtitleLanguage(TTAVItem* avItem, int order, const QString& lang);
    void      setPendingSubtitleDelay(TTAVItem* avItem, int order, int delayMs);
    void      setPendingAudioProps(TTAVItem* avItem, int order, const TTSavedTrackProps& saved);
    void      setPendingSubtitleProps(TTAVItem* avItem, int order, const TTSavedTrackProps& saved);
    void      doCutPreview(TTCutList* cutList);

    int       totalProcess() const;

    //TODO: just for testing purpose
    TTThreadTaskPool* threadTaskPool() const;
    TTCutList*        cutList() const;
    // Headless mode (--auto-cut): suppress interactive confirmation dialogs;
    // warnings go to TTMessageLogger and the cut proceeds ("Cut anyway").
    void setNonInteractive(bool v) { mNonInteractive = v; }




  public slots:
    void onChangeCurrentAVItem(int index);
    void onChangeCurrentAVItem(TTAVItem* avItem);

    void onRemoveAVItem(int index);
    void onSwapAVItems(int oldIndex, int newIndex);

    void onRemoveCutItem(const TTCutItem& item);
    void onCutOrderChanged(int, int);


    void onDoFrameSearch(const TTAVItem* avItem, int startIndex);
    void onCurrentFramePositionChanged(int position);

    void onUserAbortRequest();

    void onDoCut(QString tgtFileName, TTCutList* cutList, bool audioOnly = false);
    void onCutFinished();
    void onMpeg2MuxFinished();
    void onH26xCutFinished();
    void onAudioOnlyCutFinished();
    void onCutAborted();

    // Status forwarding for engines that report from a worker thread
    // (TTH26xCutTask) as well as for the synchronous GUI-thread providers.
    void onStatusReport(int state, const QString& msg, quint64 value);
    void onMuxProgress(int percent, const QString& msg);


  private slots:
    void onOpenVideoFinished(TTAVItem* avItem, TTVideoStream* vStream, int order, const QString& demuxedAudio);
    void onOpenAVStreamsAborted();

    void onOpenVideoAborted(const QString& reason);

    void onOpenAudioFinished(TTAVItem* avItem, TTAudioStream* aStream, int order);
    void onOpenAudioAborted(TTAVItem* avItem, const QString& filePath, const QString& reason);

    void onOpenSubtitleFinished(TTAVItem* avItem, TTSubtitleStream* sStream, int order);
    void onOpenSubtitleAborted(TTAVItem* avItem, const QString& filePath, const QString& reason);

    void onCutPreviewFinished(TTCutList* cutList);
    void onCutPreviewAborted();

    void onReadProjectFileFinished();
    void onReadProjectFileAborted();

    void onThreadPoolInit();
    void onThreadPoolExit();

  signals:
    void threadPoolExit();
    void statusReport(int state, const QString& msg, quint64 value);
    void statusReport(TTThreadTask* task, int state, const QString& msg, quint64 value);
    void dataReady();

    void readProjectFileFinished(const QString&);
    void readProjectFileAborted();
    void streamPointsLoaded(const QList<TTStreamPoint>& points);
    void logoDataLoaded(const TTLogoProjectData& logoData);
    void vdrMarkersLoaded(const QList<TTStreamPoint>& points);
    //! Audio/subtitle tracks whose open task failed during the run that just
    //! ended (one text per track); the rest of the open or project load
    //! stands. Emitted from onThreadPoolExit() before the GUI dialog.
    void trackOpenFailed(const QStringList& messages);
    //! H.26x videos opened in the run that just ended with neither .info
    //! nor SPS timing: their frame rate is kTTAssumedFrameRate.
    void frameRateAssumed(const QStringList& files);

    void avItemAppended(const TTAVItem& item);
    void avItemRemoved(int index);
    void avItemsSwapped(int oldIndex, int newIndex);
    void avItemUpdated(const TTAVItem& cItem, const TTAVItem& uItem);
    void avDataReloaded();
    void currentAVItemChanged(TTAVItem* avData);

    void cutItemAppended(const TTCutItem& item);
    void cutItemRemoved(int index);
    void cutOrderUpdated(const TTCutItem& item, int order);
    void cutItemUpdated(const TTCutItem& citem, const TTCutItem& uitem);
    void cutDataReloaded();


    void foundEqualFrame(int index);
    void cutPreviewFinished(TTCutList* cutList);
    void cutAudioDriftCalculated(const QList<float>& driftsMs);
    void cutFinished();

    //! Emitted before a cut operation's Init: the planned stage sequence
    //! with work amounts, for the progress estimator.
    void operationPlanReady(const QVector<TTStagePlan>& plan);

  public:
    //! The audio files the automatic search picks up next to a video:
    //! <base>*.<suffix> for every suffix TTAudioType can read.
    static QFileInfoList getAudioNames(const QFileInfo& vFileInfo);
    // Markers for the per-track structural damage ttcut-audiofix reported
    // (.info audio_N_corrupt_ranges), each offsetFrames before its range.
    // frames (optional) receives the number of video frames covered.
    static QList<TTStreamPoint> audioCorruptionPoints(const TTESInfo& esInfo, int offsetFrames,
                                                      int* frames = nullptr);

  private:
    TTAVItem*      createAVItem();
    static QFileInfoList getSubtitleNames(const QFileInfo& vFileInfo);
    //! The one place the current item changes: keeps mpCurrentAVItem and
    //! what currentAVItemChanged() tells the GUI in step.
    void           setCurrentAVItem(TTAVItem* avItem);
    //! Warning dialog with an "Import as Stream Points" button; the points
    //! are emitted as markers (vdrMarkersLoaded) when the user takes it.
    void           showImportAsStreamPointsWarning(const QString& title, const QString& msg,
                                                   const QList<TTStreamPoint>& points);
    //! The opening brackets every cut path emits: the stage plan, then Init
    //! and Start with an event-loop turn after each.
    void           announceCutStart(const QVector<TTStagePlan>& plan, const QString& initMsg,
                                    const QString& startMsg, quint64 startValue);
    //! Run `report(reason)` on this object's thread when an open task
    //! aborts. aborted() is emitted on the worker; a direct connection reads
    //! failureMessage() while the task is certainly alive and queues only
    //! the string back here.
    void           watchOpenAbort(TTThreadTask* task, const std::function<void(const QString&)>& report);
    void           recordTrackOpenFailure(const QString& kind, const QString& filePath, const QString& reason);
    void           clearOpenOutcome();
    void           warnLater(const QString& title, const QString& text);
    //! Ends a project read as aborted: drops the pool hooks, clears the
    //! current item (the main window closes what was loaded), emits
    //! readProjectFileAborted and frees mpProjectData.
    void           endAbortedProjectLoad();
    //! The first pair of loaded videos canCutWith refuses for one of the
    //! cuts, with its reason; false when every cut passes.
    bool           findIncompatibleVideos(QString& fileA, QString& fileB, QString& reason) const;
    //! Close the MPEG-2 cut operation: reset mCutOperationActive, emit the
    //! single final Exit bracket and cutFinished(). Called inline by
    //! onCutFinished()'s mplex/Elementary branches and by onMpeg2MuxFinished()
    //! for the MKV branch, whose mux is a second pool run.
    void           finishMpeg2Cut();
    void           doH264Cut(const QString& tgtFileName, TTCutList* cutList);
    void           doAudioOnlyCut(QString tgtFileName, TTCutList* cutList);
    // Classify the .info doubled-PTS clusters against the MPEG-2 parser's
    // field-pair list and show the warning dialog (or import silently when all
    // clusters are confirmed field pairs). Called from onOpenVideoFinished for
    // freshly-opened items only. Also refreshes mAudioGapIndices from esInfo.
    void           showExtraFrameClusterDialog(const TTAVItem* avItem, TTVideoStream* vStream,
                                               const TTESInfo& esInfo);

  private:
  	TTThreadTaskPool* mpThreadTaskPool;
    TTMessageLogger*  log;
    TTAVItem*         mpCurrentAVItem;
    TTAVList*         mpAVList;
    TTCutList*        mpCutList;
    //! The cut list the RUNNING operation was started with. onDoCut() takes a
    //! list as a parameter and only falls back to mpCutList when none is given
    //! - so the two are not the same thing, and onCutFinished() must not read
    //! mpCutList to describe what was just cut. Owned by the caller; valid for
    //! the duration of one operation.
    TTCutList*        mpRunningCutList = nullptr;
    bool mNonInteractive = false;  // --auto-cut: no modal dialogs
    TTMuxListData*    mpMuxList;
    TTCutPreviewTask*   cutPreviewTask;
    TTCutVideoTask*   cutVideoTask;
    TTH26xCutTask*    mpH26xCutTask = nullptr;
    //! Audio-only cut, running as a single pool task. Non-null only between
    //! doAudioOnlyCut() and onAudioOnlyCutFinished()/onCutAborted() - same
    //! lifetime shape as mpH26xCutTask.
    TTAudioOnlyCutTask* mpAudioOnlyCutTask = nullptr;
    //! MKV mux of the MPEG-2 cut, running as the operation's second pool task.
    //! Non-null only between onCutFinished() and onMpeg2MuxFinished()/
    //! onCutAborted().
    TTMuxTask*        mpMuxTask = nullptr;
    //! mplex mux of an MPG-output MPEG-2 cut. Unlike every other cut engine
    //! this one is NOT a pool task: it drives an external process
    //! synchronously on the GUI thread inside onCutFinished(), so
    //! mpThreadTaskPool->onUserAbortRequest() has nothing to deliver a cancel
    //! to. Published here for exactly the duration of that mplexPart() call so
    //! onUserAbortRequest() can reach it; null at every other moment. GUI
    //! thread only - onUserAbortRequest() runs re-entrantly from mplexPart()'s
    //! own qApp->processEvents(), never from another thread.
    TTMplexProvider*  mpMplexProvider = nullptr;
    //! The project file being read; owned between readProjectFile() and
    //! whichever of onReadProjectFileFinished/Aborted ends that read.
    //! Initialised here because readProjectFile deletes the previous one
    //! before it assigns: an uninitialised pointer crashed the first read
    //! (found by tools/diag/test_project_load_rejected, run 5).
    TTCutProjectData* mpProjectData = nullptr;
    int               mCurrentFramePosition;  // Track Current Frame widget position for frame search

    // Pending VDR markers to be converted to cut entries after video stream is loaded
    // Key: TTAVItem*, Value: List of (cutIn, cutOut) pairs
    QMap<TTAVItem*, QList<QPair<int, int>>> mpPendingVdrMarkers;

    // AVItems opened fresh (via openAVStreams) that should show the extra-frame
    // cluster dialog once the video stream — and thus the MPEG-2 parser's
    // field-pair list — is built (in onOpenVideoFinished). Project reload
    // bypasses openAVStreams, so it never gets an entry here (no dialog on
    // reload). Mirrors mpPendingVdrMarkers.
    QSet<TTAVItem*> mpPendingExtraFrameDialog;

    // A/V sync offset in milliseconds (from .info file, used during muxing)
    int mAvSyncOffsetMs;

    // Extra frame indices from PTS analysis (sorted, for audio time correction)
    QList<int> mExtraFrameIndices;

    // Audio gap frame indices (sorted) — for marker visualization only.
    // NOT used for audio cut time correction (separate from mExtraFrameIndices).
    QList<int> mAudioGapIndices;

    // How the open tasks of the current run ended (onOpenVideoAborted,
    // onOpenAudioAborted, onOpenSubtitleAborted): failed tracks are reported
    // by onThreadPoolExit(), and onReadProjectFileAborted() treats "only a
    // track failed" as a loaded project. Reset at every open/project start.
    QStringList mTrackOpenFailures;
    QStringList mFrameRateAssumed;   // videos opened at kTTAssumedFrameRate
    bool        mVideoOpenFailed = false;
    QString mVideoOpenFailure;   //!< its reason, for the "Project Not Loaded" dialog
    //! AV items created by doOpenVideoStream() whose onOpenVideoFinished()
    //! has not run; at the end of a pool run only failed or cancelled opens.
    QList<TTAVItem*> mPendingVideoItems;
    bool        mOpenCancelled   = false;   // an aborted() without a failure reason = user cancel

    // Pending language overrides from project file (applied after async stream open)
    QMap<QPair<TTAVItem*, int>, QString> mPendingAudioLanguages;
    // .info audio languages of a plain open, keyed by the audio file's path:
    // discovered tracks arrive with order -1, so the order key above cannot
    // tell them apart.
    QMap<QPair<TTAVItem*, QString>, QString> mPendingInfoAudioLanguages;
    QMap<QPair<TTAVItem*, int>, QString> mPendingSubtitleLanguages;
    // Subtitle files of a plain open whose .info says the source DVB
    // subtitle is hearing impaired (sub_N_hearing_impaired=1), keyed by
    // path like mPendingInfoAudioLanguages. A map (value unused) so
    // dropPendingTrackValues() treats it like the others.
    QMap<QPair<TTAVItem*, QString>, bool> mPendingInfoSubtitleHearingImpaired;

    // Pending delay overrides from project file (applied after async stream open)
    QMap<QPair<TTAVItem*, int>, int> mPendingAudioDelays;
    QMap<QPair<TTAVItem*, int>, int> mPendingSubtitleDelays;

    // Pending track name/flags from project file (applied after the
    // open-time prefill, which they replace)
    QMap<QPair<TTAVItem*, int>, TTSavedTrackProps> mPendingAudioProps;
    QMap<QPair<TTAVItem*, int>, TTSavedTrackProps> mPendingSubtitleProps;

    // Pending audio repair items from project file (applied after async
    // stream open, same mechanism as mPendingAudioDelays).
    QMap<QPair<TTAVItem*, int>, QList<TTAudioRepairItem>> mPendingAudioRepairs;

    //! Drop every parked language/delay/repair of 'item' (all items when
    //! null). The maps are keyed by the raw pointer and an entry leaves them
    //! only when its track arrives - one whose track never does (a failed
    //! open) would otherwise outlive the item and could match a later item
    //! allocated at the same address.
    void dropPendingTrackValues(const TTAVItem* item);
    //! Free the items of mPendingVideoItems - their video open failed or was
    //! cancelled - with everything parked for them.
    void dropPendingVideoItems();

    // Last-cut metadata (set by the cut path, read by the completion dialog)
    bool    mLastCutWasAudioOnly = false;
    QString mLastCutOutputSummary;
    // Empty means the cut succeeded. Set on every failing exit so the
    // completion notification can tell success from failure — without it a
    // failed cut still reported "finished successfully".
    QString mLastCutError;
    qint64  mLastCutSourceMs = 0;
    qint64  mLastCutResultMs = 0;

    //! How a cut operation ended.
    enum class CutOutcome { Success, Failed, Cancelled };

    //! Closes a cut operation: records the outcome, then reports it.
    //!
    //! The order is the point. TTCutMainWindow::onStatusReport reads
    //! lastCutError() while handling Exit to decide whether the run was
    //! regular, and TTProgressEstimator writes a calibration factor for a
    //! regular one. Setting the field after the signal - which the H.26x path
    //! did - makes every failed cut look regular and teaches the estimator
    //! from a broken run.
    //!
    //! Does NOT touch mCutOperationActive: which path sets and which consumes
    //! that flag is delicate (see docs/code-map/progress-reporting.md) and
    //! stays with the caller.
    //!
    //! message   - text of the closing bracket (progress window).
    //! errorText - text for mLastCutError (error dialog); when empty, the
    //!             bracket text is used, which is what callers with only one
    //!             wording pass. Some engines (e.g. TTH26xCutTask) keep a
    //!             longer error-dialog text separate from the shorter
    //!             progress-window text - pass both so neither is lost.
    void finishCutOperation(CutOutcome outcome, const QString& message,
                             const QString& errorText = QString());

    // True while a final cut is running (onDoCut MPEG-2 branch until
    // onCutFinished/onCutAborted, doH264Cut until onH26xCutFinished).
    // Suppresses the thread pool's own
    // Init/Exit status brackets: the pool is an inner stage of the cut
    // (audio is cut before it, muxing runs after it), and its brackets
    // would reset resp. prematurely finish the progress dialog.
    bool mCutOperationActive = false;

    // True while the MPEG-2 cut's MKV mux run (the operation's second pool
    // run) is in flight. Consumed by onThreadPoolExit(), which uses it to
    // skip the per-pool-run avDataReloaded() for that run: the mux changes no
    // AV data, and the views must reload once per operation.
    // Unlike mSyncPhaseAbort and mCutProducedFiles, this one is NOT re-cleared
    // at the cut entry points: its "false between operations" invariant is
    // global rather than local. It holds because it is set immediately before
    // the pool start and consumed by a slot connected in the constructor, and
    // TTThreadTaskPool always emits exit() when its queue drains — on the
    // finished route and on the aborted one alike. Measured across operations
    // (a leaked flag would swallow the next operation's avDataReloaded(); the
    // two operations following a two-pool-run MPEG-2 cut both reported one).
    bool mMuxPoolRunActive = false;

    // Set by onUserAbortRequest(), polled by the MPEG-2 branch of onDoCut()
    // during its synchronous audio/subtitle phase (before the pool -- and
    // thus TTThreadTaskPool::onUserAbortRequest()'s own abort delivery --
    // has anything to cancel). qApp->processEvents() inside that phase's
    // progress callbacks lets a queued Cancel click reach
    // onUserAbortRequest() re-entrantly while cutAudioTracks/cutSubtitleTracks
    // are still on the stack. Reset at the top of onDoCut()/doH264Cut()/
    // doAudioOnlyCut() so a stale request from a previous operation can't
    // kill the next one. std::atomic to match the shouldAbort predicate
    // shape TTAudioCutter::cut polls (Task 3); the write and
    // every read happen on the GUI thread, nested via processEvents(), not
    // across threads.
    std::atomic<bool> mSyncPhaseAbort { false };

    // Files the running MPEG-2 cut has created (cut audio/subtitle tracks and
    // the video ES). An abort deletes all of them - the user's decision for
    // this feature is "on abort, delete everything the run created", and after
    // a cancel none of these is useful on its own. Filled in onDoCut(),
    // consumed by the abort paths (onDoCut's own sync-phase block,
    // onCutAborted) or handed over to the mux task
    // (TTMuxTaskParams::cleanupOnAbort) when that run starts, and cleared by
    // finishMpeg2Cut() on the success path. GUI thread only.
    QStringList mCutProducedFiles;

    //! Per-track failure reasons of the last cutAudioTracks() call, in
    //! user-facing wording - see audioCutFailureReasons(). GUI thread /
    //! cut-task thread, same single-threaded usage as the call itself.
    QStringList mAudioCutFailureReasons;

    //! What became of the planned audio repairs in the last cutAudioTracks()
    //! call, one line per track that has repairs, in user-facing wording -
    //! see audioRepairNotes(). Same threading as mAudioCutFailureReasons.
    QStringList mAudioRepairNotes;

  public:
    // Count extra frames before a given frame index (for audio time correction)
    int countExtraFramesBefore(int frameIndex) const;
    const QList<int>& extraFrameIndices() const { return mExtraFrameIndices; }

    // Clustered audio-gap video-frame ranges (same gapFrames tolerance as
    // the "Audio-Gap:" marker clustering in showExtraFrameClusterDialog),
    // for TTAudioAnomalyScanTask's gap-overlap annotation. Empty when the
    // current item has no audio gaps.
    QList<QPair<int,int>> audioGapFrameRanges(double frameRate) const;

    // Burst detection result for a single cut boundary, after threshold filter.
    struct CutBurstInfo {
      bool   present  = false;
      double burstDb  = 0.0;
      double contextDb = 0.0;
    };
    // Detect audio bursts at cut boundaries using extra-frame-corrected probe
    // times, on audio track \a audioTrack of the cut's item (the preview dialog
    // passes the track it plays; the cut list and the final-cut warning use 0).
    // A track the item does not have reports nothing.
    CutBurstInfo detectCutOutBurst(const TTCutItem& item, int audioTrack = 0) const;
    // Findings at cut edges that the user may want to fix before cutting:
    // audio bursts (only for cuts with audio) and MPEG-2 aspect changes
    // (ttAnalyzeAspectWindow), one line per finding. Pure - no dialog, no log.
    QStringList cutWarnings(TTCutList* cutList) const;
    // Shows cutWarnings() in one dialog ("Cut anyway" / "Cancel"). Under
    // --auto-cut (mNonInteractive) logs them and proceeds. Returns false only
    // when the user cancels.
    bool confirmCutWarnings(TTCutList* cutList);
    // After an H.264 cut: lists re-encoded frames the SPS unification could
    // not adjust (source display positions, -1 = unknown; frameRate turns
    // them into times) and asks "Keep result" / "Discard", with a button
    // that copies the list to the clipboard. Under --auto-cut logs the list
    // and keeps the result. Returns false only when the user discards.
    bool confirmUnrewrittenFrames(const QList<int>& sourceFrames, double frameRate);

    CutBurstInfo detectCutInBurst(const TTCutItem& item, int audioTrack = 0)  const;

    //! Per-clip result of the last preview run (index = clip): the audio-list
    //! tracks each clip carries and those that could not be cut. Empty when
    //! no preview task exists; valid until the next preview starts.
    QVector<TTPreviewClipResult> previewClipResults() const;

    // Audio-cut plan with audio-frame-boundary snapping and feed-forward drift
    // compensation. keepList holds (startTime, endTime) pairs in seconds whose
    // boundaries align with the source audio's frame grid; TTAudioCutter::cut's
    // skip/stop rules then keep exactly the planned frames per segment.
    // drifts holds the cumulative A/V offset in ms after each segment (audio
    // length minus video length, sum of all preceding segments). Bounded to
    // ±½ audio-frame in steady state.
    struct AudioCutPlan {
      QList<QPair<double, double>> keepList;
      QList<float>                 drifts;
    };
    // Plan from a video-domain keep list: (startTime, endTime) per segment in
    // seconds (already extra-frame-corrected, B-frame-adjusted, etc., but
    // without per-track audio delay). Adds the delay and snaps to audio-frame
    // boundaries with feed-forward. Callers pass the effective delay
    // (TTESInfo::effectiveAudioDelayMs: user delay + .info start offset).
    static AudioCutPlan planAudioCut(TTAudioStream* audioStream,
                              const QList<QPair<double, double>>& videoKeepList,
                              int delayMs);

    // Build a video-domain keep list (seconds) from cut indices, applying the
    // extra-frame correction: (index - extraBefore)/fps, cut-out uses index+1.
    // Single home for a conversion previously open-coded in >= 6 places.
    QList<QPair<double, double>> buildVideoKeepList(TTCutList* cutList,
                                                    double frameRate) const;

    //! Builds "<cutBase>_NNN.<ext>" inside TTSettings::cutDirPath(). Used for
    //! per-track audio and subtitle output filenames. Public (rather than
    //! private, as it used to be) so TTAudioOnlyCutTask's worker thread can
    //! call it too - it is pure aside from reading the TTSettings singleton,
    //! the same thing cutAudioTracks/cutSubtitleTracks already do from there.
    static QString createCutFileName(QString cutBaseFileName, QString sourceFileName, int index);

    // Cut the given audio tracks of avItem against videoKeepList. Encapsulates
    // the per-track loop, per-track delay, planAudioCut (audio-frame snapping +
    // feed-forward drift), AC3 acmod target computation, and TTAudioCutter::cut.
    // Codec-neutral: only forwards normalizeAcmod (codec-specific normalization
    // lives inside TTAudioCutter::cut). outPath names the per-track output file;
    // onCut registers it (mux list / file list / preview). Returns the first
    // requested track's drifts for the caller's drift signal.
    // Audio anomaly repairs: for each track, enabled items from
    // avItem->audioRepairList() (filtered by trackIndex()) whose ENTIRE frame
    // range lies inside one of this track's kept windows get a replacement-
    // frame table built via TTAudioRepair::buildRepairTable (AC3 only;
    // targetAcmod is the containing segment's target, or -1 when acmod
    // normalization is off/not AC3) and merged into one table forwarded to
    // TTAudioCutter::cut's repairTable parameter. An item whose frames fall in no
    // kept window is skipped (never written, building its table would be
    // dead work and could needlessly fail on an out-of-range acmod change).
    // An item may reach out of the kept window(s) it touches - the cutter
    // never writes the frames outside - but all windows it touches must want
    // the same target acmod, which is a single scalar per buildRepairTable
    // call; otherwise it is treated like a table-build error. A table-build
    // error (or mixed targets) aborts the TRACK (ok=false via onCut, logged) -- never a silent
    // skip of the repair, per the feature's error contract.
    QList<float> cutAudioTracks(
        TTAVItem* avItem,
        const QList<int>& trackIndices,
        const QList<QPair<double, double>>& videoKeepList,
        bool normalizeAcmod,
        const std::function<QString(int trackIdx, const QString& ext)>& outPath,
        const std::function<void(int trackIdx, const QString& path,
                                 const QString& lang, bool ok)>& onCut,
        // Optional hook run just before each track is cut (progress/UI). Keeps
        // outPath a pure path computation; existing output is deleted centrally.
        const std::function<void(int trackIdx)>& beforeCut = {},
        // Optional per-track progress hook (0..100), forwarded to
        // TTAudioCutter::cut's own progress callback.
        const std::function<void(int trackIdx, int percent)>& onProgress = nullptr,
        // Optional abort predicate, polled once per track before it starts
        // and forwarded into TTAudioCutter::cut's own in-loop poll.
        const std::function<bool()>& shouldAbort = {});

    // Convenience overload for the common case: cut ALL of avItem's audio
    // tracks. Builds the all-tracks index list and forwards to the overload
    // above.
    QList<float> cutAudioTracks(
        TTAVItem* avItem,
        const QList<QPair<double, double>>& videoKeepList,
        bool normalizeAcmod,
        const std::function<QString(int trackIdx, const QString& ext)>& outPath,
        const std::function<void(int trackIdx, const QString& path,
                                 const QString& lang, bool ok)>& onCut,
        const std::function<void(int trackIdx)>& beforeCut = {},
        const std::function<void(int trackIdx, int percent)>& onProgress = nullptr,
        const std::function<bool()>& shouldAbort = {});

    //! User-facing reasons for the tracks the LAST cutAudioTracks() call could
    //! not cut, one line per failed track ("Audio track 2: the repair range
    //! 63894-63901 reaches into cut segments with different channel layouts
    //! - adjust ..."). Empty after a
    //! fully successful call; a user cancel is not a failure and adds nothing.
    //! Callers put these into the partial-failure message they show, so the
    //! actionable half of the reason does not stay in the log file alone
    //! (final review M14). Valid until the next cutAudioTracks() call.
    QStringList audioCutFailureReasons() const { return mAudioCutFailureReasons; }

    //! One line per audio track with planned repairs, saying how many were
    //! applied in the last cutAudioTracks() call, how many frames they
    //! replaced, and how many were not applied because they lie outside the
    //! cut or are disabled. Empty when no track has a repair. The completion
    //! box shows them: without it nothing told the user that a repair took
    //! effect. Valid until the next cutAudioTracks() call.
    QStringList audioRepairNotes() const { return mAudioRepairNotes; }

    //! Cut the given subtitle tracks of avItem against the video keep list
    //! (seconds, end-exclusive). Synchronous, no task pool, no MPEG-2
    //! sequence-end trailer. outPath names the target file per track;
    //! onCut reports path/language/success per track.
    void cutSubtitleTracks(
        const TTAVItem* avItem,
        const QList<int>& trackIndices,
        const QList<QPair<double, double>>& keepList,
        const std::function<QString(int trackIdx)>& outPath,
        const std::function<void(int trackIdx, const QString& path,
                                 const QString& lang, bool ok)>& onCut);

    // Convenience overload for the common case: cut ALL of avItem's subtitle
    // tracks. Builds the all-tracks index list and forwards to the overload
    // above.
    void cutSubtitleTracks(
        const TTAVItem* avItem,
        const QList<QPair<double, double>>& keepList,
        const std::function<QString(int trackIdx)>& outPath,
        const std::function<void(int trackIdx, const QString& path,
                                 const QString& lang, bool ok)>& onCut);

    // Last-cut metadata so the main window can build a meaningful completion
    // message after an audio-only cut (where cutVideoName + container extension
    // do not point at the actual output file).
    bool    lastCutWasAudioOnly()  const { return mLastCutWasAudioOnly; }
    QString lastCutOutputSummary() const { return mLastCutOutputSummary; }
    QString lastCutError()         const { return mLastCutError; }
    qint64  lastCutSourceMs()      const { return mLastCutSourceMs; }
    qint64  lastCutResultMs()      const { return mLastCutResultMs; }

  private:
    // AC3-only per-segment target acmod list (majority acmod per kept window,
    // ttAnalyzeAcmodWindow on the stream's header list). Empty unless
    // normalizeAcmod and the stream is AC3.
    static QList<int> computeTargetAcmods(TTAudioStream* stream,
                                   const QList<QPair<double, double>>& keepList,
                                   bool normalizeAcmod);
    // Source (at(0) video duration) + result (Σ kept-segment lengths) in ms
    // from the cut list, into mLastCutSourceMs/mLastCutResultMs (0 if unknown).
    void computeCutLengths(TTCutList* cutList);
};


#endif //TTAVDATA_H
