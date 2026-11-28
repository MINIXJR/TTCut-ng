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
// TTPREVIEWCLIP
// ----------------------------------------------------------------------------

#include "ttpreviewclip.h"

#include "../avstream/ttavstream.h"
#include "../avstream/ttavtypes.h"
#include "../avstream/ttcommon.h"
#include "../avstream/ttesinfo.h"
#include "../avstream/tth26xvideostream.h"
#include "../common/ttexception.h"
#include "../common/ttmessagelogger.h"
#include "../common/ttsettings.h"
#include "../common/ttthreadtaskpool.h"
#include "../data/ttavdata.h"
#include "../data/ttavlist.h"
#include "../data/ttcutlist.h"
#include "../data/ttcutpreviewtask.h"
#include "../data/ttcutvideotask.h"
#include "../extern/ttessmartcut.h"
#include "../extern/ttmkvmergeprovider.h"

#include <QDebug>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <QFileInfo>
#include <QStringList>
#include <QTime>

/**
 * Everything the clip production reads off cut entry 0
 */
TTPreviewSource ttResolvePreviewSource(TTCutList* clipCutList)
{
  TTPreviewSource src;

  if (clipCutList == nullptr || clipCutList->count() == 0) return src;

  TTAVItem* avItem = clipCutList->at(0).avDataItem();
  if (avItem == nullptr) return src;

  src.avItem  = avItem;
  src.vStream = avItem->videoStream();
  if (src.vStream == nullptr) return src;

  src.sourceFile = src.vStream->filePath();
  src.suffix     = QFileInfo(src.sourceFile).suffix().toLower();
  src.frameRate  = src.vStream->frameRate();

  // The stream's frame rate is authoritative - it is already PAFF-corrected.
  // Only a stream that reports none falls back to the .info file.
  const TTESInfoTiming info = TTESInfo::timingForVideo(src.sourceFile);
  if (src.frameRate <= 0 && info.frameRate > 0) {
    src.frameRate         = info.frameRate;
    src.frameRateFromInfo = true;
  }
  src.avOffsetMs = info.avOffsetMs;

  src.hasAudio = (avItem->audioCount() > 0);
  if (src.hasAudio) {
    if (TTAudioStream* aStream = avItem->audioStreamAt(0))
      src.audioFile = aStream->filePath();
    else
      src.hasAudio = false;
  }

  return src;
}

/**
 * Delete every preview* file in the temp directory
 */
int ttRemovePreviewFiles()
{
  QDir tempDir(TTSettings::instance()->tempDirPath());
  QStringList filters;
  filters << "preview*";

  const QFileInfoList previewFiles = tempDir.entryInfoList(filters, QDir::Files);
  for (const QFileInfo& fi : previewFiles) {
    QFile::remove(fi.absoluteFilePath());
  }

  return previewFiles.count();
}

/**
 * Preview window length and the two windows
 */
long ttPreviewFrames(TTVideoStream* vStream)
{
  QTime previewTime(0, 0, 0);
  previewTime = previewTime.addSecs(TTSettings::instance()->cutPreviewSeconds());
  return ttTimeToFrames(previewTime, vStream->frameRate()) / 2;
}

QPair<int, int> ttPreviewCutInWindow(TTVideoStream* vStream, int cutIn, int cutOut, long frames)
{
  const long limit = qMin<long>(cutOut, vStream->frameCount() - 1);
  int endIndex = int(qMin<long>(cutIn + frames, limit));

  // the window should end at an I-frame or P-frame - but not behind the cut
  while (vStream->frameType(endIndex) == 3 && endIndex < limit)
    endIndex++;

  return qMakePair(cutIn, endIndex);
}

QPair<int, int> ttPreviewCutOutWindow(TTVideoStream* vStream, int cutIn, int cutOut, long frames)
{
  int startIndex = int(qMax<long>(cutOut - frames, qMax(cutIn, 0)));

  // Prefer IDR frame for stutter-free preview (non-IDR I-frames cause decoder
  // stall), unless it lies before the cut: the preview shows the cut only.
  const int idrPos = vStream->findIDRBefore(startIndex);
  if (idrPos >= cutIn)
    startIndex = idrPos;

  return qMakePair(startIndex, cutOut);
}

/**
 * Number of clips of a preview list
 */
int ttPreviewClipCount(TTCutList* previewCutList)
{
  return previewCutList == nullptr ? 0 : previewCutList->count() / 2 + 1;
}

/**
 * Collect the cut entries clip iClip is built from
 */
void ttBuildClipCutList(TTCutList* previewCutList, int iClip, TTCutList* out)
{
  if (previewCutList == nullptr || out == nullptr) return;

  const int numPreview = ttPreviewClipCount(previewCutList);
  if (iClip < 0 || iClip >= numPreview) return;

  // First cut-in
  if (iClip == 0) {
    TTCutItem item = previewCutList->at(0);
    out->append(item.avDataItem(), item.cutInIndex(), item.cutOutIndex());
    return;
  }

  // Every clip past the first is anchored on the cut-out entry of its
  // transition, which is the odd entry of the preceding cut.
  const int iPos = ttPreviewCutOutEntry(iClip);
  if (iPos >= previewCutList->count()) return;

  // Last cut-out: no following segment to show
  if (iClip == numPreview - 1) {
    TTCutItem item = previewCutList->at(iPos);
    out->append(item.avDataItem(), item.cutInIndex(), item.cutOutIndex());
    return;
  }

  // Transition: cut-out of segment X plus cut-in of segment X+1
  TTCutItem item1 = previewCutList->at(iPos);
  TTCutItem item2 = previewCutList->at(iPos + 1);
  out->append(item1.avDataItem(), item1.cutInIndex(), item1.cutOutIndex());
  out->append(item2.avDataItem(), item2.cutInIndex(), item2.cutOutIndex());
}

/**
 * Preview preset and display-order map for the Smart Cut engine
 */
int ttApplyPreviewEncoderSettings(TTESSmartCut& smartCut, const TTPreviewSource& src)
{
  smartCut.setPresetOverride(TTSettings::instance()->previewPreset());

  const auto* h26x = dynamic_cast<const TTH26xVideoStream*>(src.vStream);
  if (h26x == nullptr) return -1;

  smartCut.setDisplayOrderMap(h26x->displayOrderMap());
  return h26x->displayOrderMap().count();
}

/**
 * Muxer configuration for a preview clip
 */
void ttConfigurePreviewMux(TTMkvMergeProvider& mux, const TTPreviewSource& src,
                           const QVector<int>& displayOrder)
{
  TTMkvVideoOptions options =
      TTMkvMergeProvider::videoOptionsFor(src.vStream, src.frameRate, src.avOffsetMs);
  // Display-PTS: Smart Cut supplies the output order; empty means linear PTS.
  options.displayOrder = displayOrder;
  mux.setVideoOptions(options);
  // A preview without one of its tracks is still worth showing; the muxer
  // logs what it skipped.
  mux.setRequireAllInputs(false);
}

namespace {

void report(const TTPreviewProgressFn& progress, TTPreviewStage stage)
{
  if (progress) progress(stage);
}

} // namespace

/**
 * Intermediate audio file of one track of one clip
 */
QString ttPreviewAudioFileName(int fileIndex, int track, const QString& ext)
{
  const QString name = QString("preview_%1_a%2.%3")
      .arg(fileIndex, 3, 10, QChar('0')).arg(track + 1).arg(ext);
  return QFileInfo(QDir(TTSettings::instance()->tempDirPath()), name).absoluteFilePath();
}

/**
 * mpv audio track id of a list track in a clip
 */
int ttPreviewMpvAudioId(const TTPreviewClipResult& result, int listTrack)
{
  const int pos = result.audioTracks.indexOf(listTrack);
  return pos < 0 ? -1 : pos + 1;
}

/**
 * Track lists of a clip against what the audio cut and the muxer did
 */
void ttReconcilePreviewTracks(TTPreviewClipResult& result, int trackCount,
                              const QStringList& cutFiles, const QStringList& droppedInputs)
{
  QVector<int> kept;
  for (int i = 0; i < result.audioTracks.size(); i++) {
    const QString file = i < cutFiles.size() ? cutFiles.at(i) : QString();
    const bool dropped = !file.isEmpty() && std::any_of(droppedInputs.cbegin(), droppedInputs.cend(),
        [&file](const QString& d) { return d.startsWith(file + QStringLiteral(": ")); });
    if (dropped) result.failedTracks << result.audioTracks.at(i);
    else         kept << result.audioTracks.at(i);
  }
  result.audioTracks = kept;

  for (int t = 0; t < trackCount; t++)
    if (!result.audioTracks.contains(t) && !result.failedTracks.contains(t))
      result.failedTracks << t;
  std::sort(result.failedTracks.begin(), result.failedTracks.end());
}

/**
 * Subtitle, every audio track, mux - shared by all four clip producers
 */
TTPreviewClipResult ttFinishPreviewClip(TTAVData* avData, TTCutList* clipCutList,
                                        const TTPreviewSource& src, const QString& videoFile,
                                        int fileIndex, const QVector<int>& displayOrder,
                                        const TTPreviewProgressFn& progress,
                                        const std::function<bool()>& shouldAbort)
{
  TTPreviewClipResult result;
  if (avData == nullptr || !src.isValid() || src.avItem == nullptr) {
    result.error = QStringLiteral("no source for the preview clip");
    return result;
  }

  const QString outputFile = TTCutPreviewTask::createPreviewFileName(fileIndex, "mkv");
  const auto videoKeepList = avData->buildVideoKeepList(clipCutList, src.frameRate);

  // Subtitle track 0: the dialog loads preview_<n>.srt by name and passes only
  // one --sub-file, so only the first track is cut.
  if (src.avItem->subtitleCount() > 0) {
    avData->cutSubtitleTracks(src.avItem, {0}, videoKeepList,
        [fileIndex](int) { return TTCutPreviewTask::createPreviewFileName(fileIndex, "srt"); },
        [](int, const QString&, const QString&, bool) {});
  }

  // Every audio track, through the spine every final cut uses (extra-frame
  // correction, per-track effective delay, frame snapping with feed-forward
  // drift, acmod normalization). It goes on with the next track after a
  // failed one; a failed track is left out of the clip instead of failing it,
  // and the dialog says so. Until 2026-11-28 only track 0 was cut, and its
  // failure was a silent clip in three of the four producers and a failed
  // preview in the fourth.
  QStringList producedFiles;   // every path the cut wrote to, for the cleanup
  QStringList cutAudioFiles;   // the ones that go into the mux, in track order
  if (src.avItem->audioCount() > 0) {
    report(progress, TTPreviewStage::CutAudio);
    avData->cutAudioTracks(src.avItem, videoKeepList, TTSettings::instance()->normalizeAcmod(),
        [fileIndex](int trk, const QString& ext) { return ttPreviewAudioFileName(fileIndex, trk, ext); },
        [&](int trk, const QString& path, const QString&, bool ok) {
          producedFiles << path;
          if (ok) {
            result.audioTracks << trk;
            cutAudioFiles << path;
          } else {
            result.failedTracks << trk;
          }
        },
        {}, nullptr, shouldAbort);

    // A cancel during the audio copy leaves partial files (TTAudioCutter::cut
    // still finalizes the container). Leaving before the mux is what keeps a
    // truncated track out of a clip that would then look complete.
    if (shouldAbort && shouldAbort()) {
      for (const QString& f : producedFiles) QFile::remove(f);
      QFile::remove(outputFile);
      result.aborted = true;
      return result;
    }
    result.failureReasons = avData->audioCutFailureReasons();
  }
  // A track the cut skipped without a word is missing from the clip too.
  ttReconcilePreviewTracks(result, src.avItem->audioCount(), cutAudioFiles, {});

  report(progress, TTPreviewStage::Mux);

  const bool isMpeg2 = (src.vStream->streamType() == TTAVTypes::mpeg2_demuxed_video);
  if (isMpeg2 && cutAudioFiles.isEmpty()) {
    // No audio left: the .m2v becomes the clip. QFile::rename() does not
    // overwrite, so the previous clip has to go first - otherwise a rebuild
    // "succeeds" while the player keeps loading the old file.
    QFile::remove(outputFile);
    if (!QFile::rename(videoFile, outputFile)) {
      result.error = QString("could not rename %1 to %2").arg(videoFile, outputFile);
      return result;
    }
  } else {
    TTMkvMergeProvider mux;
    ttConfigurePreviewMux(mux, src, displayOrder);
    const bool muxed = mux.mux(outputFile, videoFile, cutAudioFiles, QStringList());
    for (const QString& f : producedFiles) QFile::remove(f);
    if (!muxed) {
      QFile::remove(outputFile);
      result.error = mux.lastError();
      return result;
    }
    // setRequireAllInputs(false) lets the muxer skip an audio file it cannot
    // use; the clip then has one stream less than the cut reported.
    ttReconcilePreviewTracks(result, src.avItem->audioCount(), cutAudioFiles, mux.droppedInputs());
  }

  result.ok = true;
  return result;
}

/**
 * Rebuild one MPEG-2 preview clip
 */
TTPreviewClipResult ttRebuildMpeg2PreviewClip(TTAVData* avData, TTCutList* clipCutList,
                                              int fileIndex, const TTPreviewProgressFn& progress)
{
  TTPreviewClipResult failed;
  if (avData == nullptr) return failed;

  const TTPreviewSource src = ttResolvePreviewSource(clipCutList);
  if (!src.isValid()) return failed;

  report(progress, TTPreviewStage::CutVideo);

  // --- Cut video ---
  const QString videoFile = TTCutPreviewTask::createPreviewFileName(fileIndex, "m2v");
  TTCutVideoTask cutVideoTask(avData);
  cutVideoTask.init(videoFile, clipCutList);
  // A synchronous run re-raises the task's TTException (TTThreadTask::run).
  // Nothing above this function catches it - it would leave the dialog's
  // button slot and end the application in std::terminate.
  try {
    avData->threadTaskPool()->start(&cutVideoTask, true);
  } catch (const TTException& e) {
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Rebuild: MPEG-2 video cut failed: %1").arg(e.getMessage()));
    QFile::remove(videoFile);
    failed.error = e.getMessage();
    return failed;
  }

  const TTPreviewClipResult result =
      ttFinishPreviewClip(avData, clipCutList, src, videoFile, fileIndex, {}, progress);
  if (!result.ok)
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Rebuild: preview clip %1 not written: %2").arg(fileIndex).arg(result.error));
  else if (TTSettings::instance()->logCutPipeline())
    qDebug() << "Rebuild MPEG-2 preview (MKV):"
             << TTCutPreviewTask::createPreviewFileName(fileIndex, "mkv");

  return result;
}

/**
 * Rebuild one H.264/H.265 preview clip
 */
TTPreviewClipResult ttRebuildSmartCutPreviewClip(TTAVData* avData, TTCutList* clipCutList,
                                                 int fileIndex, const TTPreviewProgressFn& progress)
{
  TTPreviewClipResult failed;
  if (avData == nullptr) return failed;

  const TTPreviewSource src = ttResolvePreviewSource(clipCutList);
  if (!src.isValid()) return failed;

  report(progress, TTPreviewStage::SmartCutVideo);

  // --- Smart Cut video ---
  TTESSmartCut smartCut;
  if (!smartCut.initialize(src.sourceFile, src.frameRate)) {
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Rebuild: Smart Cut init failed: %1").arg(smartCut.lastError()));
    failed.error = smartCut.lastError();
    return failed;
  }

  const int mapEntries = ttApplyPreviewEncoderSettings(smartCut, src);
  if (mapEntries >= 0 && TTSettings::instance()->logCutPipeline())
      qDebug() << "Rebuild: Injected display-order map (" << mapEntries << "entries)";

  const QList<QPair<int, int>> cutFrames = clipCutList->frameRanges();

  const QString tempVideoFile = QString("%1/preview_video_temp.%2")
      .arg(TTSettings::instance()->tempDirPath()).arg(src.suffix);

  if (!smartCut.smartCutFrames(tempVideoFile, cutFrames)) {
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Rebuild: Smart Cut failed: %1").arg(smartCut.lastError()));
    failed.error = smartCut.lastError();
    return failed;
  }

  const TTPreviewClipResult result = ttFinishPreviewClip(avData, clipCutList, src, tempVideoFile,
      fileIndex, smartCut.outputDisplayOrder(), progress);
  QFile::remove(tempVideoFile);
  if (!result.ok)
    TTMessageLogger::getInstance()->warningMsg(__FILE__, __LINE__,
        QString("Rebuild: preview mux failed: %1").arg(result.error));

  return result;
}
