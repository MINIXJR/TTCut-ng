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
// TTCUTPREVIEWTASK
// ----------------------------------------------------------------------------

#include "ttcutpreviewtask.h"
#include "ttpreviewclip.h"

#include <QFileInfo>

#include "../common/ttexception.h"
#include "../common/ttmessagelogger.h"
#include "../common/ttsettings.h"
#include "../common/ttthreadtaskpool.h"
#include "../common/istatusreporter.h"
#include "../avstream/ttavtypes.h"
#include "../data/ttcutlist.h"
#include "../data/ttavdata.h"
#include "../avstream/ttavstream.h"
#include "../data/ttcutvideotask.h"
#include "../extern/ttmuxlistdata.h"
#include "../extern/ttmkvmergeprovider.h"

#include "../extern/ttessmartcut.h"
#include "../avstream/ttcommon.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QDir>
#include <QDebug>
#include <QProcess>
#include <QFile>
#include <QTextStream>
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QScopeGuard>

/**
 * Create cut preview clips task
 */
TTCutPreviewTask::TTCutPreviewTask(TTAVData* avData, TTCutList* cutList) :
                  TTThreadTask("CutPreviewTask")
{
	mpAVData         = avData;
	mpCutList        = cutList;
	mpPreviewCutList = nullptr;   // built in operation(); the destructor deletes it unconditionally
	cutVideoTask     = new TTCutVideoTask(mpAVData);
}

/**
 * The task owns the cut task it builds here and the preview cut list that
 * operation() derives; neither was released before.
 */
TTCutPreviewTask::~TTCutPreviewTask()
{
	delete cutVideoTask;
	delete mpPreviewCutList;
}

/**
 * Operation abort requested
 *
 * Runs on the GUI thread while operation() runs on the pool. mpActiveSmartCut
 * is worker-owned (the shared Smart Cut instance for H.264/H.265);
 * mSmartCutMutex is what makes reading it here safe against
 * the worker creating, reassigning or destroying it concurrently. The
 * invariant that makes this race-free: the worker always clears the pointer
 * under the mutex BEFORE deleting the pointee, never after (see the header).
 * requestAbort() itself is just an atomic store, so calling it once more than
 * strictly necessary (e.g. between clips, on an instance about to be reused
 * for the next one) is harmless.
 */
void TTCutPreviewTask::onUserAbort()
{
  {
    QMutexLocker lock(&mSmartCutMutex);
    if (mpActiveSmartCut) mpActiveSmartCut->requestAbort();
  }

  // Forward to the nested MPEG-2 video task. TTThreadTaskPool::onUserAbortRequest()
  // broadcasts over mTaskQueue only, and startNested() deliberately keeps its
  // task out of that queue - so cutVideoTask never learned of a cancel, even
  // though its own abort check (TTCutVideoTask::operation) has been in place
  // all along. Measured before this: a cancel armed 36 ms into a clip still
  // let that clip finish 2.4 s later, and only clip 2 was skipped.
  //
  // No mutex, unlike mpActiveSmartCut above: that pointer is created and
  // destroyed by the worker while this runs on the GUI thread, whereas
  // cutVideoTask is allocated in the constructor and freed in the destructor,
  // so it is valid for this task's whole lifetime. onUserAbort() only sets
  // flags (its own and the shared cut stream's), which is the same cross-thread
  // contract TTCutVideoTask and TTCutTask already rely on.
  if (cutVideoTask != 0) cutVideoTask->onUserAbort();

  abort();
}

/**
 * Clean up after operation
 */
void TTCutPreviewTask::cleanUp()
{
}

/**
 * Task operation method
 */
void TTCutPreviewTask::operation()
{
  // Clean up old preview files BEFORE creating new ones
  // This prevents stale files from previous sessions being loaded
  const int removedPreviewFiles = ttRemovePreviewFiles();
  if (TTSettings::instance()->logCutPipeline())
      qDebug() << "Cleaned up" << removedPreviewFiles << "old preview files";

  mpPreviewCutList = createPreviewCutList(mpCutList);
  mClipResults.clear();

	int  numPreview = ttPreviewClipCount(mpPreviewCutList);

	// Report the start HERE, not after the Smart Cut engine has been built.
	// The window is disabled the moment the pool emits its Init, but the
	// progress dialog only appears once a task reports Start - and the
	// TTESSmartCut::initialize() below parses the whole elementary stream,
	// which its own comment describes as running "for seconds on a real
	// recording". Reporting afterwards left the application locked and silent
	// for that whole time. Same defect as TTFrameSearchTask had, same fix:
	// everything this line needs (numPreview) is already known.
	onStatusReport(this, StatusReportArgs::Start, tr("create cut preview clips"), numPreview);

	const bool isH264H265 = mpCutList->isH26xCut();

	// Always use MKV for preview output (handles all audio formats)
	QString outputExt = "mkv";

	// For H.264/H.265: create shared Smart Cut instance (parses ES file once)
	TTESSmartCut* sharedSmartCut = nullptr;

	// One place that knows the release order, and a guard that runs it on
	// EVERY way out of this function. The order matters: the tracking pointer
	// the GUI thread reaches for in onUserAbort() must be cleared under the
	// mutex BEFORE the engine dies, never after.
	//
	// Previously three separate delete sites carried that order, and a fourth
	// exit had none: the abort check at the top of the clip loop throws
	// straight out of operation(), past all of them. Cancelling BETWEEN two
	// preview clips therefore leaked the engine with every decoded frame it
	// held - measured at ~535 MB (TODO entry of 2026-08-10). A guard covers
	// that exit and any future one.
	auto releaseEngine = [this](TTESSmartCut*& engine) {
		if (!engine) return;
		{
			QMutexLocker lock(&mSmartCutMutex);
			mpActiveSmartCut = nullptr;
		}
		delete engine;
		engine = nullptr;
	};
	auto engineGuard = qScopeGuard([&] { releaseEngine(sharedSmartCut); });
	if (isH264H265) {
		// Same resolution the clip production uses: stream rate first, .info
		// only as a fallback.
		const TTPreviewSource src = ttResolvePreviewSource(mpCutList);
		const double frameRate = src.frameRate;

		QElapsedTimer initTimer;
		initTimer.start();
		sharedSmartCut = new TTESSmartCut();
		// Register as the active engine BEFORE initialize(): the ES parse it
		// does can run for seconds on a real recording and polls checkAbort()
		// internally (TTESSmartCut::initialize()), but happens entirely before
		// the clip loop below, so isAborted() has no poll point covering it.
		// Without this, a cancel during the initial parse only took effect
		// after the parse had already run to completion.
		{
			QMutexLocker lock(&mSmartCutMutex);
			mpActiveSmartCut = sharedSmartCut;
		}
		if (!sharedSmartCut->initialize(src.sourceFile, frameRate)) {
			// A cancel during the ES parse comes back through the same false
			// return as a real parse failure — only the latter is a warning
			// (logging a plain user cancel at warning level would put a
			// failure-looking line in the persistent log for something the
			// user asked for).
			if (sharedSmartCut->wasAborted()) {
				TTMessageLogger::getInstance()->infoMsg(__FILE__, __LINE__,
					"Preview: Shared Smart Cut init aborted by user");
				// End the preview here, not at the clip loop's isAborted():
				// onUserAbort() reaches the engine before it sets the task's
				// own flag, so the loop could still read false and run a clip
				// without an engine (null dereference, test_previewcut_abort
				// initcancel). Message-only constructor: a cancel is not logged
				// as an error. engineGuard releases the engine.
				throw TTAbortException("user abort");
			} else {
				// A real failure ends the preview here. It used to fall back to a
				// clip-local engine per clip, which opened the same file and failed
				// the same way: the preview ended as finished, without a clip and
				// without a message (measured 2026-10-17, test_previewcut_abort
				// noread). initialize() fails only on an unopenable file or an
				// unknown codec, so the fallback only helped when the file became
				// readable in between - and then a cancel could not reach it.
				const QString err = sharedSmartCut->lastError();
				TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
					QString("Preview: Shared Smart Cut init failed: %1").arg(err));
				mErrorMessage = tr("The preview could not be created:\n\n%1").arg(err);
				// engineGuard releases the engine as the throw leaves operation().
				throw TTIOException(__FILE__, __LINE__,
					QString("Preview Smart Cut init failed: %1").arg(err));
			}
		} else {
			const int mapEntries = ttApplyPreviewEncoderSettings(*sharedSmartCut, src);
			if (TTSettings::instance()->logCutPipeline()) {
				if (mapEntries >= 0)
					qDebug() << "Preview shared: Injected display-order map ("
					         << mapEntries << "entries)";
				qDebug() << "Preview: Shared Smart Cut initialized in" << initTimer.elapsed() << "ms"
				         << "(ES parsed once for all clips, preview preset:"
				         << TTSettings::instance()->previewPreset() << ")";
			}
		}
	}

	QElapsedTimer totalTimer;
	totalTimer.start();

  for (int i = 0; i < numPreview; i++) {
    if (isAborted())
      // Message-only constructor deliberately: the (caller, line) overload
      // writes an error line on construction (TTException::TTException(caller,
      // line, msg) -> log->errorMsg(), common/ttexception.cpp), which would
      // record a deliberate user cancel as an error (same fix as
      // TTH26xCutTask::abortNow(), Task 6).
  		throw TTAbortException("Task gets abort signal!");

    onStatusReport(this, StatusReportArgs::Step, tr("Creating preview clip %1 of %2").
        arg(i+1).arg(numPreview), i+1);

    TTCutList* tmpCutList = new TTCutList();
    ttBuildClipCutList(mpPreviewCutList, i, tmpCutList);

    QString outputFile = createPreviewFileName(i + 1, outputExt);

    if (isH264H265) {
      // For H.264/H.265: use ffmpeg directly to extract preview clips
      // The TTCutVideoTask cutting is not yet implemented for H.264/H.265
      try
      {
        mClipResults.append(createH264PreviewClip(tmpCutList, i + 1, sharedSmartCut));
      }
      catch (const TTException&)
      {
        // Smart Cut aborted (e.g. un-cuttable damaged stream) or a plain user
        // cancel routed through createH264PreviewClip's own TTAbortException
        // (see there for how the two are told apart before this point). Clean
        // up the per-iteration cut list and the shared Smart Cut engine (both
        // are otherwise deleted at the end of operation(), which we now
        // skip), then re-raise so TTThreadTask::run() reports it as a clean
        // abort.
        delete tmpCutList;
        // The engine is released by engineGuard as the throw leaves
        // operation() - same order, one place.
        throw;
      }
    } else {
      // For MPEG-2: use traditional cutting workflow.
      // videoExt lives outside the try: the catch blocks below need it to
      // clean up this clip's files.
      const QString videoExt = "m2v";
      try
      {
        cutVideoTask->init(createPreviewFileName(i + 1, videoExt), tmpCutList);
        // This operation() runs in a pool thread; startNested() keeps the
        // pool's task queue in its own thread.
        mpAVData->threadTaskPool()->startNested(cutVideoTask);

        const TTPreviewSource src = ttResolvePreviewSource(tmpCutList);
        if (src.avOffsetMs != 0 && TTSettings::instance()->logCutPipeline())
            qDebug() << "MPEG-2 preview: A/V sync offset from .info:" << src.avOffsetMs << "ms";

        // Every audio track, subtitle 0 and the mux (or the rename when no
        // audio is left) - shared with the H.264/H.265 branch and both
        // rebuilds. A track that cannot be cut is left out of the clip and
        // reported for the dialog's hint; until 2026-11-28 it failed the
        // whole preview here ("The audio track for preview clip %1 could not
        // be cut."). The abort predicate reaches into the audio copy loop,
        // and a cancel there removes the clip's files before the mux.
        const TTPreviewClipResult result = ttFinishPreviewClip(mpAVData, tmpCutList, src,
            createPreviewFileName(i + 1, videoExt), i + 1, {}, {},
            [this] { return isAborted(); });
        if (result.aborted) {
          if (TTSettings::instance()->logCutPipeline())
              qDebug() << "MPEG-2 preview audio cut aborted by user";
          // Message-only constructor: the (caller, line) overload logs at
          // fatal level, which would record a deliberate cancel as the most
          // severe class of log event.
          throw TTAbortException("user abort");
        }
        if (!result.ok)
          throw TTIOException(__FILE__, __LINE__,
              tr("Preview clip %1 could not be muxed: %2").arg(i + 1).arg(result.error));
        mClipResults.append(result);
        if (TTSettings::instance()->logCutPipeline())
            qDebug() << "MPEG-2 preview clip:" << outputFile
                     << "audio tracks" << result.audioTracks << "failed" << result.failedTracks;
      }
      catch (const TTAbortException&)
      {
        // User cancel. mErrorMessage stays EMPTY on purpose: that is how
        // onCutPreviewAborted() tells a cancel from a failure, and a cancel
        // must not raise the error dialog. Remove what this clip produced
        // before the cancel landed - otherwise the preview dialog picks up a
        // half-written clip as a valid result (same treatment as the
        // H.264/H.265 branch gives its own intermediate files).
        removePreviewClipFiles(i + 1, videoExt, tmpCutList, outputFile);
        delete tmpCutList;
        if (TTSettings::instance()->logCutPipeline())
            qDebug() << "MPEG-2 preview clip aborted by user";
        throw;
      }
      catch (const TTException& e)
      {
        // A real failure. Until TTThreadTask::run() learned to re-raise
        // TTException for synchronous tasks, this catch could never fire:
        // the nested TTCutVideoTask/TTCutTask swallowed the exception and
        // this branch ran on to mux a clip that had never been written, so
        // the preview reported success for a run that produced nothing.
        //
        // Record the reason so onCutPreviewAborted() can tell it apart from a
        // cancel and show it. Deliberately NOT the H.264 branch's "recording
        // too damaged" wording: that branch knows the failure came out of
        // Smart Cut, whereas anything can arrive here - a missing temp
        // directory is not a damaged recording, and saying so would send the
        // user looking in the wrong place.
        TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
            QString("catched exception from cutVideoTask: %1").arg(e.getMessage()));
        mErrorMessage = tr("The preview could not be created:\n\n%1").arg(e.getMessage());
        removePreviewClipFiles(i + 1, videoExt, tmpCutList, outputFile);
        delete tmpCutList;
        throw;
      }
    }

    onStatusReport(this, StatusReportArgs::Step, tr("Preview clip %1 of %2 created").
        arg(i+1).arg(numPreview), i+1);
    delete tmpCutList;
  }

  releaseEngine(sharedSmartCut);

  if (TTSettings::instance()->logCutPipeline())
      qDebug() << "Preview: Total time for all clips:" << totalTimer.elapsed() << "ms";

  onStatusReport(this, StatusReportArgs::Finished, tr("preview cuts done"), 0);
  emit finished(mpPreviewCutList);
}

/**
 * Create H.264/H.265 preview clip using Smart Cut (frame-accurate)
 * Uses TTESSmartCut for elementary stream files
 */
TTPreviewClipResult TTCutPreviewTask::createH264PreviewClip(TTCutList* cutList, int fileIndex,
                                                             TTESSmartCut* sharedSmartCut)
{
  if (cutList->count() == 0) return TTPreviewClipResult();

  // Source file, frame rate, A/V offset and audio tracks: all off cut entry 0,
  // the same resolution the dialog's rebuild uses.
  const TTPreviewSource src = ttResolvePreviewSource(cutList);
  if (!src.isValid()) return TTPreviewClipResult();

  const QString  outputFile = createPreviewFileName(fileIndex, "mkv");
  const QString  sourceFile = src.sourceFile;
  const double   frameRate  = src.frameRate;
  const QString  suffix     = src.suffix;
  const int      avOffsetMs = src.avOffsetMs;

  if (TTSettings::instance()->logCutPipeline()) {
    if (src.frameRateFromInfo)
      qDebug() << "Preview: ES frame rate from .info (fallback):" << frameRate << "fps";
    if (avOffsetMs != 0)
      qDebug() << "Preview: A/V sync offset from .info:" << avOffsetMs << "ms";
  }

  if (TTSettings::instance()->logCutPipeline())
      qDebug() << "H.264 preview: source=" << sourceFile << "fps=" << frameRate
               << "audio tracks=" << src.avItem->audioCount();

  const QList<QPair<int, int>> cutFrames = cutList->frameRanges();
  if (TTSettings::instance()->logCutPipeline())
    for (int i = 0; i < cutFrames.count(); i++)
      qDebug() << "  Preview segment" << i+1 << ": frames" << cutFrames[i].first << "->" << cutFrames[i].second;

  // --- Video Smart Cut (shared instance) ---
  QElapsedTimer clipTimer;
  clipTimer.start();

  if (TTSettings::instance()->logCutPipeline())
      qDebug() << "Preview: Using Smart Cut (frame-accurate)";

  // operation() fails the preview when the shared engine cannot be built, so
  // it is always there.
  TTESSmartCut* smartCut = sharedSmartCut;

  // Create temporary video output
  QString tempVideoFile = QString("%1/preview_video_temp.%2")
      .arg(TTSettings::instance()->tempDirPath())
      .arg(suffix);

  // Perform frame-accurate video cut. On failure (e.g. a display-order map
  // that cannot be built consistently on a badly damaged recording) abort the
  // WHOLE preview instead of silently returning: the caller looped over every
  // cut segment, and a swallowed failure let it keep spawning decoder/encoder
  // instances per segment and then mux/play non-existent clips — on a large
  // corrupt stream this exhausted threads/memory and crashed the process.
  bool smartCutOk;
  {
    // Register this engine as the active one for the duration of THIS call
    // only, so onUserAbort() (GUI thread) can reach into it - this is what
    // makes a cancel take effect INSIDE a clip instead of only being noticed
    // between clips. qScopeGuard covers both the normal return and the throw
    // below: the guard only clears the tracking pointer, it never deletes the
    // engine (that stays owned by the caller — sharedSmartCut in operation()),
    // so there is no ordering hazard here
    // like the ones in operation() (which DOES delete its engine and has to
    // clear the pointer strictly before that).
    {
      QMutexLocker lock(&mSmartCutMutex);
      mpActiveSmartCut = smartCut;
    }
    auto clearActiveSmartCut = qScopeGuard([this] {
      QMutexLocker lock(&mSmartCutMutex);
      mpActiveSmartCut = nullptr;
    });
    smartCutOk = smartCut->smartCutFrames(tempVideoFile, cutFrames);
  }
  if (!smartCutOk) {
    if (smartCut->wasAborted()) {
      // Plain user cancel: NOT a failure, so mErrorMessage stays empty -
      // onCutPreviewAborted() reads a non-empty mErrorMessage as "tell the
      // user the recording is too damaged", and a cancel must not raise that
      // dialog. Delete what this clip has produced so far (this is the ONLY
      // thing smartCutFrames could have created before the abort landed).
      if (TTSettings::instance()->logCutPipeline())
          qDebug() << "Preview Smart Cut aborted by user";
      QFile::remove(tempVideoFile);
      QFile::remove(outputFile);
      // Message-only constructor: the (caller, line) overload logs at fatal
      // level on construction, which would record a deliberate cancel as the
      // most severe class of log event (see TTH26xCutTask::abortNow()).
      throw TTAbortException("user abort");
    }
    const QString err = smartCut->lastError();
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Preview Smart Cut failed: %1").arg(err));
    // Record the reason so onCutPreviewAborted() can tell this real error
    // apart from a plain user cancel (which leaves mErrorMessage empty) and
    // surface it to the user in a dialog.
    mErrorMessage = tr("The preview could not be created: this recording is "
                       "too damaged for frame-accurate cutting.\n\n%1").arg(err);
    throw TTAbortException(__FILE__, __LINE__,
        QString("Preview not possible — recording too damaged for frame-accurate cutting: %1").arg(err));
  }

  qint64 smartCutMs = clipTimer.elapsed();
  if (TTSettings::instance()->logCutPipeline())
      qDebug() << "Preview Smart Cut complete in" << smartCutMs << "ms:"
               << smartCut->framesReencoded() << "re-encoded,"
               << smartCut->framesStreamCopied() << "stream-copied";

  // --- Audio, subtitle, mux ---
  //
  // Shared with the MPEG-2 branch and both rebuilds (ttFinishPreviewClip):
  // every audio track through cutAudioTracks, subtitle 0, the mux with the
  // engine's output display order. A track that cannot be cut is left out and
  // reported - until 2026-11-28 a failed audio cut here was logged only and
  // the clip played silently. The abort predicate reaches into the audio copy
  // loop. The mux is deliberately NOT wired to requestAbort(): a preview clip
  // is at most cutPreviewSeconds() of already-cut ES, its mux takes tens of
  // milliseconds, and the clip loop's isAborted() check stops the next clip.
  QElapsedTimer tailTimer;
  tailTimer.start();
  const TTPreviewClipResult result = ttFinishPreviewClip(mpAVData, cutList, src, tempVideoFile,
      fileIndex, smartCut->outputDisplayOrder(), {}, [this] { return isAborted(); });

  if (result.aborted) {
    // Plain user cancel: no failure, mErrorMessage stays empty. The tail
    // removed the audio files and the output; the video temp is this
    // branch's own.
    if (TTSettings::instance()->logCutPipeline())
        qDebug() << "Preview audio cut aborted by user";
    QFile::remove(tempVideoFile);
    QFile::remove(outputFile);
    throw TTAbortException("user abort");
  }
  if (!result.ok) {
    // Logged only, until code-audit run 7: the clip was announced anyway and
    // the player got a file that was never written.
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Preview mux failed: %1").arg(result.error));
    mErrorMessage = tr("The preview could not be created:\n\n%1").arg(result.error);
    throw TTIOException(__FILE__, __LINE__, QString("Preview mux failed: %1").arg(result.error));
  }

  if (TTSettings::instance()->logCutPipeline()) {
    qDebug() << "Preview audio + mux complete in" << tailTimer.elapsed() << "ms:" << outputFile
             << "audio tracks" << result.audioTracks << "failed" << result.failedTracks;
    qDebug() << "Preview clip total time:" << clipTimer.elapsed() << "ms";
    // The video temp is kept for debugging; the audio intermediates are gone.
    qDebug() << "DEBUG: Keeping temp video file:" << tempVideoFile;
  }

  return result;
}

/**
 * Creates the preview cut list
 */
TTCutList* TTCutPreviewTask::createPreviewCutList(TTCutList* cutList)
{
	TTVideoStream* vStream        = cutList->at(0).avDataItem()->videoStream();
	TTCutList*     previewCutList = new TTCutList();
	const long     previewFrames  = ttPreviewFrames(vStream);

	for (int i = 0; i < cutList->count(); i++) {
		TTCutItem      cutItem      = cutList->at(i);
		TTVideoStream* pVideoStream = cutItem.avDataItem()->videoStream();

		const QPair<int, int> in  = ttPreviewCutInWindow(pVideoStream, cutItem.cutInIndex(),
		                                                 cutItem.cutOutIndex(), previewFrames);
		previewCutList->append(cutItem.avDataItem(), in.first, in.second);

		const QPair<int, int> out = ttPreviewCutOutWindow(pVideoStream, cutItem.cutInIndex(),
		                                                  cutItem.cutOutIndex(), previewFrames);
		previewCutList->append(cutItem.avDataItem(), out.first, out.second);
	}
	return previewCutList;
}

/**
 * Removes everything one MPEG-2 preview clip has written so far.
 *
 * The H.264/H.265 branch gets away with two QFile::remove() calls because its
 * Smart Cut writes a single intermediate plus the muxed output. The MPEG-2
 * branch produces one file per stream (video, audio, subtitle) and only muxes
 * them at the very end, so a clip interrupted anywhere in between leaves up to
 * four files behind. They must go: the preview dialog picks clips up by name,
 * and a half-written preview_NNN.mkv - or a preview_NNN.m2v left for the next
 * run - is indistinguishable from a complete one.
 *
 * Missing files are not an error here; QFile::remove() simply returns false
 * for the phases that had not started yet.
 */
void TTCutPreviewTask::removePreviewClipFiles(int clipIndex, const QString& videoExt,
                                              TTCutList* clipCutList, const QString& outputFile)
{
  QFile::remove(outputFile);
  QFile::remove(createPreviewFileName(clipIndex, videoExt));

  if (clipCutList == nullptr || clipCutList->count() == 0) return;

  TTAVItem* avItem = clipCutList->at(0).avDataItem();
  if (avItem == nullptr) return;

  for (int t = 0; t < avItem->audioCount(); t++) {
    TTAudioStream* audio = avItem->audioStreamAt(t);
    if (audio != nullptr)
      QFile::remove(ttPreviewAudioFileName(clipIndex, t, QFileInfo(audio->filePath()).suffix()));
  }
  if (avItem->subtitleCount() > 0)
    QFile::remove(createPreviewFileName(clipIndex, "srt"));
}

/**
 * Creates the filenames used for preview clips
 */
QString TTCutPreviewTask::createPreviewFileName(int index, QString extension)
{
	 QString   previewFileName;

	 previewFileName = QString("preview_%1.%2").arg(index, 3, 10, QChar('0')).arg(extension);

	 return QFileInfo(QDir(TTSettings::instance()->tempDirPath()), previewFileName).absoluteFilePath();
}
