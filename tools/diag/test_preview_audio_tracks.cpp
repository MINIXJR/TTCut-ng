// Gate for the cut preview with several audio tracks (spec
// docs/superpowers/specs/2026-11-28-preview-multitrack-audio-design.md).
//
//   burst <video-es> <quiet.ac3> <burst.ac3> <workdir>
//       TTAVData::detectCutOutBurst / detectCutInBurst check the track they
//       are given. Track 0 is a quiet sine, track 1 the same sine with 60 ms
//       of loud noise right before 20.000 s; a cut ending at frame 999 of the
//       50 fps Tux H.264 ES ends at 20.000 s. Only track 1 may report a
//       burst, a track index past the list none.
//
//   dialog <m2v> <mp2> <workdir>
//       The cut preview dialog's track selection on real preview clips (one
//       cut, two clips). Three tracks - the MP2 twice and an unreadable copy
//       of it - give a combo of three entries and a hint naming track 3 in
//       every clip; picking entry 2 plays mpv track 2, entry 3 plays nothing
//       and says so, and the pick survives a clip change. One track: no
//       combo, no hint. One unreadable track: no combo, the hint, no audio.
//
//   dialogburst <video-es> <quiet.ac3> <burst.ac3> <workdir>
//       The burst row follows the picked track: the burst pair of "burst",
//       cut 100..999; the end clip warns on track 2 only, and the one-frame
//       shift (a real clip rebuild) keeps track 2 picked and playing.
//
//   reconcile
//       ttReconcilePreviewTracks: a track the muxer dropped and a track the
//       audio cut never reported both end up in failedTracks, so the clip's
//       track list matches its audio streams and the mpv ids shift with it.
//
//   buildtime <video-es> <audio-es> <tracks> <runs> <workdir>
//       Report only, no verdict: wall time of the whole preview build
//       (TTCutPreviewTask, three cuts at 20/50/80 % of the stream, default
//       preview length) with <tracks> copies of the audio track, <runs> times.
//
// Build via `cmake --build build --target test_preview_audio_tracks`.
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QThread>
#include <QTimer>

#include <cstdio>
#include <functional>

#include "avstream/ttavstream.h"
#include "avstream/ttavtypes.h"
#include "avstream/ttvideoindexlist.h"
#include "common/ttmessagelogger.h"
#include "common/ttsettings.h"
#include "data/ttavdata.h"
#include "data/ttavlist.h"
#include "data/ttcutlist.h"
#include "data/ttcutpreviewtask.h"
#include "gui/ttcutpreview.h"
#include "gui/ttmpvwrapper.h"

namespace {

int gFailures = 0;

void check(bool ok, const QString& what)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
  if (!ok) gFailures++;
}

//! Open a video ES and the given audio ES on one item, the way
//! TTOpenVideoTask / TTOpenAudioTask do (same setup as test_preview_clip).
TTAVItem* openItem(const QString& videoFile, const QStringList& audioFiles)
{
  TTVideoType    vType(videoFile);
  TTVideoStream* vStream = vType.createVideoStream();
  if (vStream == nullptr || vStream->createHeaderList() <= 0 || vStream->createIndexList() <= 0)
    return nullptr;
  if (vStream->indexList() != nullptr) vStream->indexList()->sortDisplayOrder();

  TTAVItem* item = new TTAVItem(vStream);
  for (const QString& a : audioFiles) {
    TTAudioType    aType(a);
    TTAudioStream* aStream = aType.createAudioStream();
    if (aStream == nullptr) return nullptr;
    aStream->createHeaderList();
    item->appendAudioEntry(aStream);
  }
  return item;
}

int runBurst(const QStringList& args)
{
  if (args.size() < 4) { fprintf(stderr, "usage: burst <video-es> <quiet.ac3> <burst.ac3> <workdir>\n"); return 2; }
  TTMessageLogger::getInstance()->setLogFilePath(QDir(args[3]).absoluteFilePath("burst.log"));

  TTAVItem* item = openItem(args[0], {args[1], args[2]});
  if (item == nullptr) { check(false, "fixture opened"); return 1; }
  printf("video: %d frames at %.3f fps, burst threshold %d dB\n",
         item->videoStream()->frameCount(), item->videoStream()->frameRate(),
         TTSettings::instance()->burstMinDeltaDb());

  TTAVData av;
  TTCutList cuts;
  cuts.append(item, 100, 999);
  const TTCutItem cut = cuts.at(0);

  const TTAVData::CutBurstInfo quiet = av.detectCutOutBurst(cut, 0);
  const TTAVData::CutBurstInfo loud  = av.detectCutOutBurst(cut, 1);
  const TTAVData::CutBurstInfo none  = av.detectCutOutBurst(cut, 5);
  printf("  track 0: present=%d %.1f dB (context %.1f dB)\n", quiet.present, quiet.burstDb, quiet.contextDb);
  printf("  track 1: present=%d %.1f dB (context %.1f dB)\n", loud.present, loud.burstDb, loud.contextDb);
  check(loud.present,   "cut-out burst found on track 1");
  check(!quiet.present, "no cut-out burst on the quiet track 0");
  check(!none.present,  "a track past the list reports nothing");
  check(!av.detectCutOutBurst(cut).present, "default track is 0");
  check(!av.detectCutInBurst(cut, 1).present && !av.detectCutInBurst(cut, 5).present,
        "cut-in at frame 100 has no burst on either track, none past the list");

  printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
  return gFailures ? 1 : 0;
}

//! Copy a file into <workdir>/src, so the test may take its read permission
//! away without touching the shared fixture.
QString privateCopy(const QString& file, const QString& workDir, const QString& name)
{
  const QString dir = QDir(workDir).absoluteFilePath("src");
  QDir().mkpath(dir);
  const QString copy = QDir(dir).absoluteFilePath(name);
  QFile::remove(copy);
  return QFile::copy(file, copy) ? copy : QString();
}

//! Build the preview of the cuts on av (one per pair) and return the preview
//! list, or nullptr when it did not finish.
TTCutList* buildPreview(TTAVData& av, TTCutList& job)
{
  TTCutList* preview = nullptr;
  QEventLoop l;
  QObject::connect(&av, &TTAVData::cutPreviewFinished, &l, [&](TTCutList* p) { preview = p; l.quit(); });
  QTimer::singleShot(300000, &l, &QEventLoop::quit);
  av.doCutPreview(&job);
  l.exec();
  return preview;
}

struct Dialog {
  TTCutPreview  dlg{nullptr};
  QComboBox*    clips   = nullptr;
  QComboBox*    tracks  = nullptr;
  QLabel*       missing = nullptr;
  QLabel*       burst   = nullptr;
  QPushButton*  shift   = nullptr;
  TTMpvWrapper* player  = nullptr;
  bool found() const { return clips && tracks && missing && burst && shift && player; }
};

//! Open the dialog on a finished preview the way TTCutMainWindow does, then
//! select clip `clip` the way the user does (initPreview defers the first
//! load to showEvent, which an offscreen run without exec never reaches).
bool openDialog(Dialog& d, TTCutList* preview, TTCutList* job, TTAVData* av, int clip)
{
  d.dlg.initPreview(preview, job, av, false, false, av->previewClipResults());
  d.clips   = d.dlg.findChild<QComboBox*>("cbCutPreview");
  d.tracks  = d.dlg.findChild<QComboBox*>("cbAudioTrack");
  d.missing = d.dlg.findChild<QLabel*>("lblMissingTrack");
  d.burst   = d.dlg.findChild<QLabel*>("lblBurstWarning");
  d.shift   = d.dlg.findChild<QPushButton*>("pbBurstShift");
  d.player  = d.dlg.findChild<TTMpvWrapper*>();
  if (!d.found()) { check(false, "dialog widgets found"); return false; }
  d.clips->setCurrentIndex(clip == 0 ? 1 : 0);
  d.clips->setCurrentIndex(clip);
  return true;
}

//! Watch for message boxes (a failed rebuild warns) and close them.
QStringList* watchBoxes()
{
  static QStringList boxes;
  static QTimer driver;
  QObject::connect(&driver, &QTimer::timeout, [&]() {
    if (auto* mb = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
      boxes << mb->text();
      mb->done(QMessageBox::Ok);
    }
  });
  driver.start(100);
  return &boxes;
}

//! One dialog run on a fresh preview of `audioFiles` (one cut 50..250).
//! `unreadable` = indices of audioFiles whose read permission goes after
//! opening; they are private copies.
void runDialogCase(const QString& title, const QString& m2v, const QStringList& audioFiles,
                   const QList<int>& unreadable, const std::function<void(Dialog&, TTAVItem*)>& checks)
{
  printf("-- %s\n", qPrintable(title));
  TTAVItem* item = openItem(m2v, audioFiles);
  if (item == nullptr) { check(false, title + ": fixture opened"); return; }
  for (int i : unreadable)
    if (!QFile::setPermissions(audioFiles[i], QFileDevice::WriteOwner))
      check(false, title + ": read permission taken off");

  TTAVData  av;
  TTCutList job;
  job.append(item, 50, 250);
  TTCutList* preview = buildPreview(av, job);
  for (int i : unreadable)
    QFile::setPermissions(audioFiles[i], QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  if (preview == nullptr || preview->count() != 2) { check(false, title + ": preview built (2 entries)"); return; }

  Dialog d;
  if (!openDialog(d, preview, &job, &av, 0)) return;
  checks(d, item);
}

int runDialog(const QStringList& args)
{
  if (args.size() < 3) { fprintf(stderr, "usage: dialog <m2v> <mp2> <workdir>\n"); return 2; }
  const QString m2v = args[0], mp2 = args[1], work = args[2];
  TTMessageLogger::getInstance()->setLogFilePath(QDir(work).absoluteFilePath("dialog.log"));
  QDir().mkpath(work + "/tmp");
  TTSettings::instance()->setTempDirPath(work + "/tmp");
  TTSettings::instance()->setCutPreviewSeconds(2);
  QStringList* boxes = watchBoxes();

  const QString noread = privateCopy(mp2, work, "noread.mp2");
  if (noread.isEmpty()) { check(false, "private audio copy made"); return 1; }

  runDialogCase("three tracks, track 3 unreadable", m2v, {mp2, mp2, noread}, {2},
                [&](Dialog& d, TTAVItem* item) {
    check(!d.tracks->isHidden() && d.tracks->count() == 3,
          QString("track combo shown with 3 entries (hidden=%1, count=%2)").arg(d.tracks->isHidden()).arg(d.tracks->count()));
    const QString label3 = TTCutPreview::trackLabel(2, item->audioListItemAt(2));
    printf("  entries: '%s' | '%s' | '%s'\n", qPrintable(d.tracks->itemText(0)),
           qPrintable(d.tracks->itemText(1)), qPrintable(d.tracks->itemText(2)));
    check(d.tracks->currentIndex() == 0 && d.player->audioTrack() == 1,
          QString("opens on track 1, mpv track 1 (entry %1, mpv %2)").arg(d.tracks->currentIndex()).arg(d.player->audioTrack()));
    printf("  hint: '%s'\n", qPrintable(d.missing->text()));
    check(!d.missing->isHidden() && d.missing->text().contains(label3),
          "hint shown, naming track 3");
    check(!d.missing->text().contains("playing without audio"), "hint does not claim silence while track 1 plays");

    d.tracks->setCurrentIndex(1);
    check(d.player->audioTrack() == 2, QString("entry 2 plays mpv track 2 (got %1)").arg(d.player->audioTrack()));
    d.tracks->setCurrentIndex(2);
    check(d.player->audioTrack() == -1, QString("entry 3 plays no audio (got %1)").arg(d.player->audioTrack()));
    check(d.missing->text().endsWith("playing without audio"),
          QString("hint says 'playing without audio': '%1'").arg(d.missing->text()));

    d.clips->setCurrentIndex(1);
    check(d.tracks->currentIndex() == 2 && d.player->audioTrack() == -1,
          QString("clip change keeps entry 3 (entry %1, mpv %2)").arg(d.tracks->currentIndex()).arg(d.player->audioTrack()));
    check(!d.missing->isHidden() && d.missing->text().contains(label3), "the other clip names track 3 too");
  });

  // The case the clip-position mapping exists for: track 1 is missing, so
  // list track 2 is the clip's first audio stream.
  runDialogCase("two tracks, track 1 unreadable", m2v, {noread, mp2}, {0},
                [&](Dialog& d, TTAVItem*) {
    check(!d.tracks->isHidden() && d.tracks->count() == 2, "track combo shown with 2 entries");
    check(d.player->audioTrack() == -1 && d.missing->text().endsWith("playing without audio"),
          QString("opens on the missing track 1: no audio, says so (mpv %1, '%2')")
              .arg(d.player->audioTrack()).arg(d.missing->text()));
    d.tracks->setCurrentIndex(1);
    check(d.player->audioTrack() == 1,
          QString("entry 2 is the clip's first stream: mpv track 1 (got %1)").arg(d.player->audioTrack()));
    check(!d.missing->isHidden() && !d.missing->text().contains("playing without audio"),
          "hint still names track 1, no silence claim for track 2");
  });

  runDialogCase("one track", m2v, {mp2}, {}, [&](Dialog& d, TTAVItem*) {
    check(d.tracks->isHidden(), "no track combo for a single track");
    check(d.missing->isHidden(), "no hint when nothing is missing");
    check(d.player->audioTrack() == 1, QString("mpv track 1 (got %1)").arg(d.player->audioTrack()));
  });

  runDialogCase("one unreadable track", m2v, {noread}, {0}, [&](Dialog& d, TTAVItem*) {
    check(d.tracks->isHidden(), "no track combo for a single track");
    check(!d.missing->isHidden() && d.missing->text().endsWith("playing without audio"),
          QString("hint shown, playing without audio: '%1'").arg(d.missing->text()));
    check(d.player->audioTrack() == -1, QString("no audio (got %1)").arg(d.player->audioTrack()));
  });

  check(boxes->isEmpty(), QString("no message box (%1)").arg(boxes->join(" | ")));
  printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
  return gFailures ? 1 : 0;
}

int runDialogBurst(const QStringList& args)
{
  if (args.size() < 4) { fprintf(stderr, "usage: dialogburst <video-es> <quiet.ac3> <burst.ac3> <workdir>\n"); return 2; }
  const QString work = args[3];
  TTMessageLogger::getInstance()->setLogFilePath(QDir(work).absoluteFilePath("dialogburst.log"));
  QDir().mkpath(work + "/tmp");
  TTSettings::instance()->setTempDirPath(work + "/tmp");
  TTSettings::instance()->setCutPreviewSeconds(2);
  QStringList* boxes = watchBoxes();

  TTAVItem* item = openItem(args[0], {args[1], args[2]});
  if (item == nullptr) { check(false, "fixture opened"); return 1; }
  TTAVData  av;
  TTCutList job;
  job.append(item, 100, 999);
  TTCutList* preview = buildPreview(av, job);
  if (preview == nullptr || preview->count() != 2) { check(false, "preview built (2 entries)"); return 1; }

  Dialog d;
  if (!openDialog(d, preview, &job, &av, 1)) return 1;   // clip 1 = the end of the cut
  check(d.burst->isHidden(), "track 1 (quiet): no burst row");
  d.tracks->setCurrentIndex(1);
  printf("  track 2: '%s'\n", qPrintable(d.burst->text()));
  check(!d.burst->isHidden() && !d.shift->isHidden(), "track 2: burst row with shift button");
  d.tracks->setCurrentIndex(0);
  check(d.burst->isHidden(), "back on track 1: burst row gone");
  d.tracks->setCurrentIndex(1);

  const QString mkv = TTCutPreviewTask::createPreviewFileName(2, "mkv");
  const QDateTime before = QFileInfo(mkv).lastModified();
  QThread::msleep(1100);   // file times have one-second resolution on some file systems
  d.shift->click();
  check(QFileInfo(mkv).lastModified() > before, "the shift rebuilt preview_002.mkv");
  check(job.at(0).cutOutIndex() == 998, QString("cut-out moved to 998 (got %1)").arg(job.at(0).cutOutIndex()));
  check(d.tracks->currentIndex() == 1 && d.player->audioTrack() == 2,
        QString("after the rebuild still entry 2, mpv track 2 (entry %1, mpv %2)")
            .arg(d.tracks->currentIndex()).arg(d.player->audioTrack()));

  check(boxes->isEmpty(), QString("no message box (%1)").arg(boxes->join(" | ")));
  printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
  return gFailures ? 1 : 0;
}

int runReconcile()
{
  // Tracks 0 and 1 cut, the muxer dropped track 0's file.
  TTPreviewClipResult r;
  r.ok = true;
  r.audioTracks = {0, 1};
  ttReconcilePreviewTracks(r, 2, {"/t/preview_001_a1.ac3", "/t/preview_001_a2.mp2"},
                           {"/t/preview_001_a1.ac3: no audio stream"});
  check(r.audioTracks == QVector<int>{1} && r.failedTracks == QVector<int>{0},
        QString("dropped track 0 moves to failed (audio %1, failed %2)")
            .arg(r.audioTracks.size()).arg(r.failedTracks.size()));
  check(ttPreviewMpvAudioId(r, 1) == 1 && ttPreviewMpvAudioId(r, 0) == -1,
        QString("track 1 is mpv id 1, track 0 none (%1, %2)")
            .arg(ttPreviewMpvAudioId(r, 1)).arg(ttPreviewMpvAudioId(r, 0)));

  // Three tracks: 0 cut, 2 reported failed, 1 never reported.
  TTPreviewClipResult u;
  u.ok = true;
  u.audioTracks  = {0};
  u.failedTracks = {2};
  ttReconcilePreviewTracks(u, 3, {"/t/preview_001_a1.mp2"}, {});
  check(u.audioTracks == QVector<int>{0} && u.failedTracks == (QVector<int>{1, 2}),
        "an unreported track counts as failed, list stays in track order");

  // Nothing dropped, nothing missing: unchanged.
  TTPreviewClipResult k;
  k.ok = true;
  k.audioTracks = {0, 1};
  ttReconcilePreviewTracks(k, 2, {"/t/a1.ac3", "/t/a2.ac3"}, {"/t/other.srt: unreadable"});
  check(k.audioTracks == (QVector<int>{0, 1}) && k.failedTracks.isEmpty(),
        "a dropped file of another clip or type changes nothing");

  printf("%s (%d failure%s)\n", gFailures ? "FAIL" : "PASS", gFailures, gFailures == 1 ? "" : "s");
  return gFailures ? 1 : 0;
}

int runBuildTime(const QStringList& args)
{
  if (args.size() < 5) { fprintf(stderr, "usage: buildtime <video-es> <audio-es> <tracks> <runs> <workdir>\n"); return 2; }
  const int tracks = args[2].toInt(), runs = args[3].toInt();
  const QString work = args[4];
  TTMessageLogger::getInstance()->setLogFilePath(QDir(work).absoluteFilePath("buildtime.log"));
  QDir().mkpath(work + "/tmp");
  TTSettings::instance()->setTempDirPath(work + "/tmp");

  QStringList audio;
  for (int t = 0; t < tracks; t++) audio << args[1];
  TTAVItem* item = openItem(args[0], audio);
  if (item == nullptr) { fprintf(stderr, "fixture not opened\n"); return 1; }
  const int n = item->videoStream()->frameCount();
  printf("%d frames, %d track(s), preview %d s\n", n, tracks, TTSettings::instance()->cutPreviewSeconds());

  for (int r = 0; r < runs; r++) {
    TTAVData  av;
    TTCutList job;
    for (double at : {0.2, 0.5, 0.8}) job.append(item, int(n * at) - 250, int(n * at) + 250);
    QElapsedTimer clock;
    clock.start();
    TTCutList* preview = buildPreview(av, job);
    const qint64 ms = clock.elapsed();
    int withAll = 0;
    for (const TTPreviewClipResult& c : av.previewClipResults())
      if (c.ok && c.audioTracks.size() == tracks) withAll++;
    printf("run %d: %lld ms, %s, %d of %d clips carry %d track(s)\n", r + 1, ms,
           preview ? "finished" : "NOT finished", withAll, int(av.previewClipResults().size()), tracks);
  }
  return 0;
}

} // namespace

int main(int argc, char** argv)
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  setvbuf(stdout, nullptr, _IONBF, 0);
  QApplication app(argc, argv);
  app.setQuitOnLastWindowClosed(false);

  QStringList args;
  for (int i = 2; i < argc; i++) args << QString::fromLocal8Bit(argv[i]);
  const QString mode = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();

  if (mode == "burst")       return runBurst(args);
  if (mode == "dialog")      return runDialog(args);
  if (mode == "dialogburst") return runDialogBurst(args);
  if (mode == "buildtime")   return runBuildTime(args);
  if (mode == "reconcile")   return runReconcile();

  fprintf(stderr, "usage: %s burst|dialog|dialogburst|reconcile|buildtime ...\n", argv[0]);
  return 2;
}
