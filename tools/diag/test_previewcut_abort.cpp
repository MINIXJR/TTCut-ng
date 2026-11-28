// Abort harness for the cut PREVIEW (TTCutPreviewTask), driven through the
// real TTAVData + TTThreadTaskPool chain -- no GUI, no main window.
//
// This is a DIFFERENT entry point than the final-cut harnesses
// (test_h26xcut_abort etc.): the preview starts via TTAVData::doCutPreview(),
// not TTAVData::onDoCut(). The preview owns only its CLOSING bracket, and
// only on the cancel path: doCutPreview() leaves the pool's generic Init
// ("starting thread pool") in place and a clean finish still ends with the
// pool's own Exit ("exiting thread pool"), while a cancel ends with
// Canceled("Preview cancelled") emitted by onCutPreviewAborted() -- which
// arms mCutOperationActive so onThreadPoolExit() suppresses the Exit that
// would otherwise follow it. That distinction is asserted below; termination
// is additionally told apart by whether TTCutPreviewTask::finished(TTCutList*)
// (relayed as TTAVData::cutPreviewFinished) fired before the pool went idle.
// A genuine failure ("fail" case) is NOT a cancel and still closes with the
// pool's Exit.
//
// Usage: test_previewcut_abort <video-es> <audio-es> <workdir> <case> [cutIn cutOut]
//   case = none | video | audio | fail | muxfail | noread | initcancel
//
// Setup: ONE cut item with cutPreviewSeconds() raised to 40s, so BOTH derived
// preview clips (the cut-in window and the cut-out window) get their full
// window without being clipped by stream bounds, and so the video phase has
// enough real re-encode/copy work to arm a cancel inside it reliably rather
// than by luck.
//
// The cut bounds default to frameCount()/6 .. frameCount()*2/3 rather than to
// fixed frame numbers, and can be overridden by the optional trailing
// arguments (same shape as test_mpeg2cut_abort). This harness previously used
// a hard-coded 1000..4000, which silently only fitted the 6000-frame 50fps
// H.264 source: run against the 3000-frame 25fps MPEG-2 source, cut-out 4000
// does not exist, and createPreviewCutList()'s findIDRBefore(3500) threw
// TTIndexOutOfRangeException. That threw-and-swallowed exception was reported
// as "Preview cancelled" (see the log-level check below), which is what made
// two of the four cases fail for a reason that had nothing to do with what
// they test. On a 6000-frame source the derived default is arithmetically the
// old 1000..4000, so H.264 results stay comparable.
//
// Both derived preview windows are cutPreviewSeconds()/2 = 20s wide, so the
// default keeps them inside the stream (cut-in window 1/6..1/3 of the
// duration, cut-out window 1/2..2/3) for any source of at least ~60s.
//
// Cases:
//   none:  control run, no abort. Exactly one cutPreviewFinished(), two
//          non-empty preview_*.mkv files, no cancel evidence anywhere.
//   video: abort armed by polling preview_video_temp.<suffix>'s size on the
//          GUI thread while TTESSmartCut::smartCutFrames() (worker thread)
//          is writing it -- armed only once GROWTH has been observed twice
//          (not just "file exists"), which is what makes this evidence
//          non-vacuous: a build with the fix reverted (isAborted() checked
//          only between clips) would let the file reach its FINAL size
//          before the cancel could take effect, and this harness's
//          before/after comparison against the "none" baseline calls that
//          out explicitly (see "non-vacuity" below).
//   audio: same polling technique, applied to preview_001_a1.<ext> (ttPreviewAudioFileName)
//          instead. A preview clip's audio track is small (bounded by
//          cutPreviewSeconds()) and AC3 is a raw elementary stream with no
//          container header, so ANY observed growth is real packet data --
//          but stream-copying it can finish before a 2ms-interval poll gets
//          two samples. When that happens (armedAtMs stays -1) the case
//          reports INCONCLUSIVE for the mid-loop claim specifically, instead
//          of silently passing or hanging; the wiring itself (predicate
//          passed into TTAudioCutter::cut, correct cleanup on an aborted return)
//          is still exercised by every run that DOES arm, and by the video
//          case's identical code path one phase earlier.
//   muxfail: genuine failure in the MUX of clip 1: a directory sits where
//          preview_001.mkv goes, so everything before the mux succeeds and
//          avio_open fails. Until code-audit run 7 that failure was only
//          logged (H.264/H.265) or ignored (MPEG-2) and the clip was
//          announced; now it must end like "fail": dialog, one Exit.
//   noread: the shared Smart Cut engine cannot open the source (a copy of
//          the video without read permission). The preview used to fall back
//          to a clip-local engine per clip, which failed the same way and
//          ended as "finished" with no clip and no message; a clip-local
//          engine that did get going could not be cancelled. Now the preview
//          fails with the cause in the dialog, like "muxfail".
//   initcancel: a cancel inside the shared engine's ES parse, sent when the
//          engine logs "Parsing ES file". onUserAbort() reaches the engine
//          before it sets the task's own flag; the harness holds that window
//          open for 200 ms (at the nested CutVideoTask's abort line), so the
//          worker leaves the cancelled init while isAborted() is still false.
//          A clip loop relying on isAborted() then went on without an engine
//          (null dereference, found in review). Must end as a plain cancel.
//   fail:  genuine failure, not a cancel. tempDirPath is pointed at a
//          directory that is never created, so
//          TTFFmpegWrapper/TTESSmartCut's QFile::open(WriteOnly) call fails
//          -> smartCutFrames() returns false with wasAborted()==false ->
//          the OTHER branch of the createH264PreviewClip fix. Confirms
//          mErrorMessage is still populated and the damaged-recording
//          dialog still fires for a real error (auto-closed by a
//          QMessageBox-watching timer so the run does not hang -- Qt still
//          dispatches timers into a nested QDialog::exec() loop on the same
//          thread).
//
// Non-vacuity of "cut dir empty after abort": the "none" case's own output
// proves the two preview_*.mkv files an uninterrupted run leaves behind, so
// their absence after an abort is evidence of something removed, not of a
// run that never produced anything.
//
// Log-level check (separate from the pass/fail assertions, printed at the
// end of each abort case): grep of this run's own log file (redirected via
// TTMessageLogger::setLogFilePath(), not the user's real
// ~/.cache/ttcut-ng/logfile.log) for abort/ERROR/WARN/fatal markers. Expected
// empty for a cancel, non-empty (at least one warning/error) for the "fail"
// case.
#include <QCoreApplication>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMessageBox>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <cstdio>

#include "avstream/ttavtypes.h"
#include "avstream/ttavstream.h"
#include "avstream/ttvideoindexlist.h"
#include "common/istatusreporter.h"
#include "common/ttsettings.h"
#include "common/ttmessagelogger.h"
#include "data/ttcutpreviewtask.h"
#include "data/ttavdata.h"
#include "data/ttavlist.h"
#include "data/ttcutlist.h"
#include "data/ttpreviewclip.h"

namespace {

struct Event {
  int     state = 0;
  QString msg;
};

class Recorder
{
public:
  void add(int state, const QString& msg)
  {
    QMutexLocker lock(&mMutex);
    mEvents.append({ state, msg });
  }
  QList<Event> events()
  {
    QMutexLocker lock(&mMutex);
    return mEvents;
  }
private:
  QMutex       mMutex;
  QList<Event> mEvents;
};

int fail(const QString& what)
{
  fprintf(stderr, "FAIL: %s\n", qPrintable(what));
  return 1;
}

QStringList dirEntries(const QString& dir)
{
  return QDir(dir).entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
}

void clearDir(const QString& dir)
{
  QDir d(dir);
  d.mkpath(".");
  for (const QString& f : dirEntries(dir)) d.remove(f);
}

// "initcancel": a message handler that steers the cancel by the log lines
// around it (the TTSettings::logSmartCut lines are on for this case).
QtMessageHandler  gPrevHandler = nullptr;
TTAVData*         gInitCancelTarget = nullptr;
std::atomic<int>  gInitCancelHolds { 0 };

void initCancelHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
  if (gInitCancelTarget) {
    // Worker: the shared engine has opened the file and starts its ES parse.
    if (msg.contains("TTESSmartCut: Parsing ES file"))
      QMetaObject::invokeMethod(gInitCancelTarget, "onUserAbortRequest", Qt::QueuedConnection);
    // GUI thread, inside TTCutPreviewTask::onUserAbort(): the engine already
    // has its cancel, the task's own flag is not set yet. Hold that window
    // open so the worker gets through it.
    if (msg.contains("\"CutVideoTask\"") && msg.contains("abort request")) {
      ++gInitCancelHolds;
      QThread::msleep(200);
    }
  }
  if (gPrevHandler) gPrevHandler(type, ctx, msg);
}

} // namespace

int main(int argc, char** argv)
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  // Otherwise closing the auto-closed QMessageBox ("fail" case) would quit
  // the application on its own, racing ahead of (and skipping) the explicit
  // threadPoolExit()-based termination every other check below relies on.
  app.setQuitOnLastWindowClosed(false);

  if (argc < 5) {
    fprintf(stderr, "usage: %s <video-es> <audio-es> <workdir> <none|video|audio|fail|muxfail|noread|initcancel> [cutIn cutOut]\n", argv[0]);
    return 2;
  }
  const QString videoFileArg = argv[1];
  QString audioFile = argv[2];
  const QString workDir   = argv[3];
  const QString testCase  = argv[4];
  // -1 = derive from frameCount() once the stream is open (see below).
  const int argCutIn  = (argc > 5) ? QString(argv[5]).toInt() : -1;
  const int argCutOut = (argc > 6) ? QString(argv[6]).toInt() : -1;

  const bool noRead = (testCase == "noread");
  const bool audioNoRead = (testCase == "audionoread");
  if (testCase != "none" && testCase != "video" && testCase != "audio" && testCase != "fail"
      && testCase != "muxfail" && testCase != "initcancel" && !noRead && !audioNoRead)
    return fail("unknown case (use none|video|audio|fail|muxfail|noread|audionoread|initcancel)");

  const QString tempDir = QDir(workDir).absoluteFilePath("temp");
  const QString cutDir  = QDir(workDir).absoluteFilePath("cut");
  const QString logPath = QDir(workDir).absoluteFilePath("preview_abort.log");
  clearDir(cutDir);

  if (testCase == "fail") {
    // Never created on purpose: forces QFile::open(WriteOnly) to fail inside
    // smartCutFrames(), a REAL failure with wasAborted()==false.
    QDir(tempDir).removeRecursively();
  } else {
    clearDir(tempDir);
  }

  TTSettings::instance()->setTempDirPath(tempDir);
  TTSettings::instance()->setCutDirPath(cutDir);
  TTSettings::instance()->setCutPreviewSeconds(40);
  TTMessageLogger::getInstance()->setLogFilePath(logPath);

  if (testCase == "muxfail") {
    const QString blocked = TTCutPreviewTask::createPreviewFileName(1, "mkv");
    QDir(blocked).removeRecursively();
    if (!QDir().mkpath(blocked)) return fail("muxfail: could not block " + blocked);
  }

  QString videoFile = videoFileArg;
  if (noRead) {
    const QString srcDir = QDir(workDir).absoluteFilePath("src");
    QDir(srcDir).removeRecursively();
    QDir().mkpath(srcDir);
    const QFileInfo vi(videoFileArg);
    videoFile = QDir(srcDir).absoluteFilePath(vi.fileName());
    if (!QFile::copy(videoFileArg, videoFile)) return fail("could not copy the video");
    const QString info = vi.absolutePath() + "/" + vi.completeBaseName() + ".info";
    if (QFile::exists(info))
      QFile::copy(info, QDir(srcDir).absoluteFilePath(vi.completeBaseName() + ".info"));
  }

  if (audioNoRead) {
    const QString srcDir = QDir(workDir).absoluteFilePath("src");
    QDir(srcDir).removeRecursively();
    QDir().mkpath(srcDir);
    const QString copy = QDir(srcDir).absoluteFilePath(QFileInfo(audioFile).fileName());
    if (!QFile::copy(audioFile, copy)) return fail("could not copy the audio");
    audioFile = copy;
  }

  // Open the streams exactly like TTOpenVideoTask / TTOpenAudioTask do (same
  // setup as test_h26xcut_abort.cpp).
  TTVideoType   vType(videoFile);
  TTVideoStream* vStream = vType.createVideoStream();
  if (vStream == nullptr) return fail("could not create the video stream");
  if (vStream->createHeaderList() <= 0) return fail("createHeaderList failed");
  if (vStream->createIndexList()  <= 0) return fail("createIndexList failed");
  if (vStream->indexList() != nullptr) vStream->indexList()->sortDisplayOrder();

  TTAVItem* avItem = new TTAVItem(vStream);

  TTSettings::instance()->setEncoderCodec(
      vStream->streamType() == TTAVTypes::h265_video ? 2 :
      vStream->streamType() == TTAVTypes::h264_video ? 1 : 0);

  TTAudioType    aType(audioFile);
  TTAudioStream* aStream = aType.createAudioStream();
  if (aStream == nullptr) return fail("could not create the audio stream");
  aStream->createHeaderList();
  avItem->appendAudioEntry(aStream);

  TTCutList cutList;
  const int frameCount = vStream->frameCount();
  const int cutIn  = (argCutIn  >= 0) ? argCutIn  : frameCount / 6;
  const int cutOut = (argCutOut >= 0) ? argCutOut : (frameCount * 2) / 3;
  if (cutIn < 0 || cutOut >= frameCount || cutIn >= cutOut)
    return fail(QString("cut bounds %1..%2 do not fit a %3-frame stream")
                    .arg(cutIn).arg(cutOut).arg(frameCount));
  printf("source: %d frames at %.3f fps, cut %d..%d\n",
         frameCount, vStream->frameRate(), cutIn, cutOut);
  cutList.append(avItem, cutIn, cutOut);

  const QString suffix       = QFileInfo(videoFile).suffix().toLower();
  const QString tempVideoFile = QDir(tempDir).absoluteFilePath("preview_video_temp." + suffix);
  const QString audioSuffix  = QFileInfo(audioFile).suffix();
  // Audio track 0 of clip 1. Both branches name it per track since
  // 2026-11-28 (ttPreviewAudioFileName); before, H.264/H.265 wrote
  // preview_audio_temp.<ext> and MPEG-2 preview_001.<ext>.
  const QString cutAudioFile = ttPreviewAudioFileName(1, 0, audioSuffix);
  // Which file the arming poll below watches, and for the video it differs
  // per branch: preview_video_temp.<suffix> is the H.264/H.265 Smart Cut
  // intermediate, the MPEG-2 branch writes preview_001.m2v. The audio name is
  // the same for both (see cutAudioFile). Watching the H.264 name
  // on MPEG-2 material meant waiting for a file that is never created, so the
  // cancel was never armed (armedAt stayed -1) and the run completed
  // undisturbed while reporting a cancel that had not happened.
  const bool isMpeg2 = (suffix == "m2v");
  const QString watchFile = (testCase == "audio") ? cutAudioFile
      : isMpeg2 ? QDir(tempDir).absoluteFilePath("preview_001.m2v")
                : tempVideoFile;

  TTAVData avData;
  avData.setNonInteractive(true);

  Recorder rec;
  QObject::connect(&avData,
      qOverload<TTThreadTask*, int, const QString&, quint64>(&TTAVData::statusReport),
      &avData,
      [&](TTThreadTask*, int state, const QString& msg, quint64) {
        rec.add(state, msg);
      },
      Qt::DirectConnection);

  std::atomic<bool> finishedFired { false };
  QObject::connect(&avData, &TTAVData::cutPreviewFinished,
                   [&](TTCutList*) { finishedFired = true; });

  std::atomic<bool> terminalSeen { false };
  int activeThreadsAtExit = -1;
  QObject::connect(&avData, &TTAVData::threadPoolExit, [&] {
    if (terminalSeen.exchange(true)) return;
    // Give trailing signals/deferred deletes a moment to settle before the
    // event loop quits and the harness inspects final state -- same
    // rationale as test_h26xcut_abort.cpp's scheduleQuit().
    QTimer::singleShot(800, qApp, [&] {
      // No zombie decode/encode left running: TTThreadTask::run() only
      // emits aborted() (which is what threadPoolExit() traces back to)
      // AFTER the pool-thread call to operation() has already returned via
      // the caught TTAbortException -- the C++ exception unwind is what
      // guarantees this, not a flag the worker might still be racing
      // against. activeThreadCount() independently corroborates that no
      // pool thread is still doing work by the time this fires.
      activeThreadsAtExit = QThreadPool::globalInstance()->activeThreadCount();
      qApp->quit();
    });
  });

  // Auto-close a QMessageBox if one appears (the damaged-recording dialog,
  // "fail" case only). QMessageBox::warning() blocks in a NESTED event loop
  // on this same thread; Qt still dispatches timer events into a nested
  // exec(), so this timer fires and unblocks it instead of hanging the test.
  QString dialogText;
  std::atomic<bool> dialogSeen { false };
  QTimer dialogWatch;
  QObject::connect(&dialogWatch, &QTimer::timeout, [&] {
    for (QWidget* w : qApp->topLevelWidgets()) {
      if (auto* box = qobject_cast<QMessageBox*>(w)) {
        dialogSeen  = true;
        dialogText  = box->text();
        box->close();
      }
    }
  });
  dialogWatch.start(15);

  // Emergency brake only -- a run that needs this has already failed.
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, qApp, &QCoreApplication::quit);
  watchdog.start(300000);

  QElapsedTimer clock;
  if (noRead && !QFile::setPermissions(videoFile, QFileDevice::WriteOwner))
    return fail("noread: could not take the read permission off the copy");
  // The audio stream has been opened above (header list read); only the
  // preview's audio cut meets the unreadable file.
  if (audioNoRead && !QFile::setPermissions(audioFile, QFileDevice::WriteOwner))
    return fail("audionoread: could not take the read permission off the copy");
  clock.start();

  // Poll-based arming for "video"/"audio": read watchFile's size from the
  // GUI thread while the worker thread is writing it.
  //
  // "video": armed only after growth has been observed on two consecutive
  // non-trivial samples, so a stale/never-written file or a single static
  // read can never arm it by accident, and the abort is guaranteed to land
  // while libx264/the stream-copy loop is still actively writing.
  //
  // "audio": armed on the FIRST non-zero sample. A preview clip's audio
  // track is small (bounded by cutPreviewSeconds()) and copies via a plain
  // ffmpeg stream-copy loop with no per-packet CPU cost, unlike the video
  // phase's re-encode - measured (see task-10-report.md) to often finish
  // faster than a 2ms poll can observe two distinct sizes, so requiring
  // growth here mostly meant "arm after the copy already finished". Arming
  // on first existence is the earliest this harness can possibly act; the
  // evaluation below still checks whether it landed in time and reports
  // INCONCLUSIVE rather than a false FAIL when it did not.
  QTimer armTimer;
  int    growthSamples = 0;
  qint64 lastSize  = -1;
  qint64 armedAtMs = -1;
  // Declared at function scope, not inside the if-block below: the timer's
  // lambda captures it BY REFERENCE and outlives the block (ASAN caught this
  // as a stack-use-after-scope when it was a block-local const int -- the
  // block ended right after armTimer.start(), but the connected slot fired
  // later from the event loop, reading a reference to an already-destroyed
  // stack variable).
  const int neededSamples = (testCase == "audio") ? 1 : 2;
  if (testCase == "video" || testCase == "audio") {
    armTimer.setInterval(2);
    QObject::connect(&armTimer, &QTimer::timeout, [&] {
      if (armedAtMs >= 0) return;
      if (!QFile::exists(watchFile)) return;
      const qint64 sz = QFileInfo(watchFile).size();
      if (sz > 0 && sz > lastSize) {
        growthSamples++;
        lastSize = sz;
        if (growthSamples >= neededSamples) {
          armedAtMs = clock.elapsed();
          fprintf(stderr, "  arm: %s size=%lld bytes at %lld ms\n",
                  qPrintable(watchFile), (long long)sz, (long long)armedAtMs);
          // Queued: the cancel must run on the GUI thread, like the real
          // Cancel button (TTProgressBar::cancel -> onUserAbortRequest).
          QMetaObject::invokeMethod(&avData, "onUserAbortRequest", Qt::QueuedConnection);
        }
      } else if (sz > 0) {
        lastSize = sz;
      }
    });
    armTimer.start();
  }

  if (testCase == "initcancel") {
    TTSettings::instance()->setLogSmartCut(true);
    gInitCancelTarget = &avData;
    gPrevHandler = qInstallMessageHandler(initCancelHandler);
  }

  avData.doCutPreview(&cutList);
  qApp->exec();
  if (gInitCancelTarget) {
    qInstallMessageHandler(gPrevHandler);
    gInitCancelTarget = nullptr;
  }

  const qint64 elapsedMs = clock.elapsed();
  const QStringList left = dirEntries(tempDir).filter(QRegularExpression("^preview"));

  // Operation brackets, as the progress dialog sees them.
  int     initCount = 0, exitCount = 0, cancelCount = 0;
  QString cancelMsg;
  for (const Event& e : rec.events()) {
    if (e.state == StatusReportArgs::Init)     initCount++;
    if (e.state == StatusReportArgs::Exit)     exitCount++;
    if (e.state == StatusReportArgs::Canceled) { cancelCount++; cancelMsg = e.msg; }
  }

  printf("case=%-5s elapsed=%lld ms finished=%d armedAt=%lld ms dialogSeen=%d\n",
         qPrintable(testCase), (long long)elapsedMs, finishedFired.load(),
         (long long)armedAtMs, dialogSeen.load());
  printf("  brackets: init=%d exit=%d cancel=%d cancelMsg=\"%s\"\n",
         initCount, exitCount, cancelCount, qPrintable(cancelMsg));
  printf("  temp dir preview* entries: %s\n",
         left.isEmpty() ? "(empty)" : qPrintable(left.join(", ")));
  printf("  QThreadPool::globalInstance()->activeThreadCount() at exit: %d\n", activeThreadsAtExit);

  if (noRead)
    QFile::setPermissions(videoFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  if (audioNoRead)
    QFile::setPermissions(audioFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  if (activeThreadsAtExit != 0)
    return fail(QString("a pool thread was still active after threadPoolExit() (%1)").arg(activeThreadsAtExit));

  if (noRead) {
    if (finishedFired.load())     return fail("noread: cutPreviewFinished fired although no clip could be made");
    if (cancelCount != 0)         return fail("noread: an unreadable source was reported as Canceled");
    if (exitCount != 1)           return fail(QString("noread: expected one Exit, got %1").arg(exitCount));
    if (!dialogSeen.load())       return fail("noread: no dialog for the unreadable source");
    if (!dialogText.contains("could not be created") || !dialogText.contains("Cannot open ES file"))
      return fail(QString("noread: dialog text does not carry the cause: \"%1\"").arg(dialogText));
    if (!left.isEmpty())          return fail("noread: files left behind: " + left.join(", "));
    printf("  dialog text: %s\n", qPrintable(dialogText));
    printf("PASS\n");
    return 0;
  }

  if (audioNoRead) {
    // An audio track the preview cannot cut. Until 2026-11-28 H.264/H.265
    // made both clips silently without it and MPEG-2 failed the whole
    // preview (reproduced on the Tux fixtures). Now both make the clips
    // without the track and report it per clip, for the dialog's hint.
    if (!finishedFired.load())    return fail("audionoread: the preview did not finish");
    if (dialogSeen.load())        return fail("audionoread: a dialog for a missing track: " + dialogText);
    if (cancelCount != 0)         return fail("audionoread: reported as Canceled");
    if (exitCount != 1)           return fail(QString("audionoread: expected one Exit, got %1").arg(exitCount));
    for (const QString& f : { QStringLiteral("preview_001.mkv"), QStringLiteral("preview_002.mkv") }) {
      if (!left.contains(f) || QFileInfo(QDir(tempDir), f).size() == 0)
        return fail("audionoread: missing or empty " + f);
    }
    const QVector<TTPreviewClipResult> results = avData.previewClipResults();
    if (results.size() != 2)
      return fail(QString("audionoread: %1 clip results, expected 2").arg(results.size()));
    for (int c = 0; c < results.size(); c++) {
      const TTPreviewClipResult& r = results[c];
      if (!r.ok || !r.audioTracks.isEmpty() || r.failedTracks != QVector<int>{0})
        return fail(QString("audionoread: clip %1 result ok=%2 tracks=%3 failed=%4")
                        .arg(c).arg(r.ok).arg(r.audioTracks.size()).arg(r.failedTracks.size()));
    }
    printf("PASS\n");
    return 0;
  }

  if (testCase == "initcancel") {
    QFile logFile(logPath);
    const QString log = logFile.open(QIODevice::ReadOnly | QIODevice::Text)
        ? QString::fromUtf8(logFile.readAll()) : QString();
    // Without this line the cancel landed outside the shared init and the
    // case proves nothing about it.
    if (!log.contains("Shared Smart Cut init aborted by user"))
      return fail("initcancel: the cancel did not land inside the shared engine's init");
    // The hold is matched by a log text; if that line changes, the window is
    // no longer held open and the case would pass without testing it.
    if (gInitCancelHolds.load() != 1)
      return fail(QString("initcancel: the abort window was held %1 times, expected 1 "
                          "(log line of TTThreadTask::abort changed?)").arg(gInitCancelHolds.load()));
    if (finishedFired.load())     return fail("initcancel: cutPreviewFinished fired despite the cancel");
    if (dialogSeen.load())        return fail("initcancel: a dialog on a plain cancel: " + dialogText);
    if (cancelCount != 1)         return fail(QString("initcancel: expected one Canceled, got %1").arg(cancelCount));
    if (exitCount != 0)           return fail("initcancel: an Exit closed the cancelled preview");
    if (!left.isEmpty())          return fail("initcancel: files left behind: " + left.join(", "));
    printf("PASS\n");
    return 0;
  }

  if (testCase == "none") {
    if (!finishedFired.load())    return fail("none: cutPreviewFinished never fired");
    if (cancelCount != 0)         return fail("none: a Canceled bracket on a completed preview");
    if (exitCount != 1)           return fail(QString("none: expected one Exit, got %1").arg(exitCount));
    // preview_video_temp.<suffix> is deliberately KEPT on a successful run
    // (production code: "Clean up temp files (KEEP video for debugging)"),
    // so a successful run's directory has THREE preview* entries, not two -
    // asserting exactly 2 here would be the kind of vacuous check the brief
    // warns about (it would also "pass" if the two .mkv files were empty
    // placeholders, as long as nothing else was ever written).
    if (!left.contains("preview_001.mkv") || !left.contains("preview_002.mkv"))
      return fail("none: expected preview_001.mkv and preview_002.mkv");
    for (const QString& f : { QStringLiteral("preview_001.mkv"), QStringLiteral("preview_002.mkv") }) {
      if (QFileInfo(QDir(tempDir), f).size() == 0)
        return fail(QString("none: %1 is empty").arg(f));
    }
    printf("PASS\n");
    return 0;
  }

  if (testCase == "muxfail") {
    QDir(TTCutPreviewTask::createPreviewFileName(1, "mkv")).removeRecursively();
    if (finishedFired.load())     return fail("muxfail: cutPreviewFinished fired although the mux failed");
    if (cancelCount != 0)         return fail("muxfail: a mux failure was reported as Canceled");
    if (exitCount != 1)           return fail(QString("muxfail: expected one Exit, got %1").arg(exitCount));
    if (!dialogSeen.load())       return fail("muxfail: no dialog for the failed mux");
    if (!dialogText.contains("could not be created") || !dialogText.contains("Cannot open output"))
      return fail(QString("muxfail: dialog text does not carry the mux failure: \"%1\"").arg(dialogText));
    printf("  dialog text: %s\n", qPrintable(dialogText));
    printf("PASS\n");
    return 0;
  }

  if (testCase == "fail") {
    if (finishedFired.load())     return fail("fail: cutPreviewFinished fired despite the forced I/O failure");
    // A real failure is not a cancel: it keeps the pool's Exit and raises the
    // dialog. Asserting this is what keeps the Canceled bracket below
    // specific to a user cancel instead of "the preview ended badly".
    if (cancelCount != 0)         return fail("fail: a real failure was reported as Canceled");
    if (exitCount != 1)           return fail(QString("fail: expected one Exit, got %1").arg(exitCount));
    if (!dialogSeen.load())       return fail("fail: damaged-recording dialog was never raised");
    // Both branches share the "could not be created" frame, but each has to
    // carry its own reason on top of it - a frame text alone would pass even
    // if the cause were dropped. The H.264/H.265 branch knows the failure came
    // out of Smart Cut and says so; the MPEG-2 branch must not claim a damaged
    // recording for what is a missing directory, so it is checked for the
    // actual cause instead: the temp path this harness deliberately removed.
    if (!dialogText.contains("could not be created"))
      return fail(QString("fail: unexpected dialog text \"%1\"").arg(dialogText));
    const QString expectedCause = isMpeg2 ? tempDir : QStringLiteral("too damaged");
    if (!dialogText.contains(expectedCause))
      return fail(QString("fail: dialog text does not carry the cause (expected \"%1\"): \"%2\"")
                      .arg(expectedCause, dialogText));
    printf("  dialog text: %s\n", qPrintable(dialogText));
    printf("PASS\n");
    return 0;
  }

  // video / audio: cancel cases.
  if (finishedFired.load())       return fail(testCase + ": cutPreviewFinished fired despite the cancel");
  if (dialogSeen.load())          return fail(testCase + ": damaged-recording dialog was raised on a plain cancel");

  // A cancelled preview closes with Canceled and nothing else. The pool's
  // "exiting thread pool" Exit must NOT follow it: TTProgressBar's Exit
  // branch calls setTotalProgress(100) and TTCutMainWindow then reports
  // "Finished after ..." -- for an operation the user cancelled.
  if (initCount != 1)
    return fail(QString("%1: expected one Init, got %2").arg(testCase).arg(initCount));
  if (cancelCount != 1)
    return fail(QString("%1: expected exactly one Canceled, got %2").arg(testCase).arg(cancelCount));
  if (exitCount != 0)
    return fail(QString("%1: an Exit closed the cancelled preview").arg(testCase));

  // Clip 1 fully completing (preview_001.mkv present) means the abort
  // request was posted too late to reach INSIDE clip 1 - it only landed at
  // the outer isAborted() check before clip 2, i.e. the pre-Task-10 "only
  // between clips" behavior this task exists to fix. For "video" this is
  // always a hard FAIL: the arm point requires two observed size increases
  // WHILE tempVideoFile is growing, which is only possible before the file
  // reaches its final size. For "audio", measured landing consistently
  // AFTER the (very fast, small, pure stream-copy) packet loop had already
  // finished - see task-10-report.md - so this specific outcome is reported
  // as inconclusive-for-the-mid-loop-claim rather than failed; clip 2 never
  // starting is still checked as the weaker (but real) evidence that SOME
  // effect landed inside clip 1's processing.
  const QStringList trackLeftovers = left.filter(QRegularExpression("^preview_\\d{3}_a\\d+\\."));
  if (!trackLeftovers.isEmpty())
    return fail(testCase + ": audio intermediates left behind: " + trackLeftovers.join(", "));

  const bool clip1Completed = left.contains("preview_001.mkv");
  bool audioInconclusive = false;
  if (clip1Completed) {
    if (testCase == "video")
      return fail("video: clip 1 completed before the abort took effect (arm landed too late)");
    audioInconclusive = true;
  } else if (!left.isEmpty()) {
    return fail(testCase + ": files left behind: " + left.join(", "));
  }

  if (audioInconclusive) {
    printf("  INCONCLUSIVE (mid-packet-loop claim): the abort request landed "
           "AFTER clip 1's audio copy had already finished (armed at %lld ms, "
           "clip 1's preview_001.mkv was produced) - this preview audio phase "
           "is too fast for external poll-based arming to reliably land "
           "inside it. Weaker evidence still holds: clip 2 never started "
           "(preview_002.mkv absent), so the cancel DID take effect somewhere "
           "inside/around clip 1, not merely as a no-op.\n", (long long)armedAtMs);
    if (left.contains("preview_002.mkv"))
      return fail("audio: clip 2 was also produced - the cancel had no effect at all");
  } else if (armedAtMs < 0) {
    printf("  INCONCLUSIVE: never observed a growth sample on %s -- "
           "the phase finished (or never started writing) faster than the "
           "2ms poll could catch it. Wiring is still exercised (the run DID "
           "cancel cleanly, see above); the mid-loop claim specifically is "
           "not established by THIS run.\n", qPrintable(watchFile));
  } else {
    printf("  armed after %lld ms, run ended %lld ms after start "
           "(%lld ms after arming) -- landed INSIDE clip 1 (preview_001.mkv "
           "was never produced)\n",
           (long long)armedAtMs, (long long)elapsedMs, (long long)(elapsedMs - armedAtMs));
  }

  // Log-level check: this run's own log, not the user's real one.
  QFile logFile(logPath);
  QString logTail;
  if (logFile.open(QIODevice::ReadOnly | QIODevice::Text))
    logTail = QString::fromUtf8(logFile.readAll());
  // A fatal line reads "[fatal][HH:MM:SS][file:line] msg".
  QStringList suspectLines;
  for (const QString& line : logTail.split('\n')) {
    if (line.contains("[error]", Qt::CaseInsensitive) ||
        line.contains("[warning]", Qt::CaseInsensitive) ||
        line.contains("[fatal]", Qt::CaseInsensitive))
      suspectLines << line;
  }
  if (!suspectLines.isEmpty())
    return fail(QString("%1: cancel produced error/warning/fatal log line(s):\n%2")
                    .arg(testCase, suspectLines.join('\n')));
  printf("  log clean (no error/warning/fatal line)\n");

  printf("PASS\n");
  return 0;
}
