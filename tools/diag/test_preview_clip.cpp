// Drift gate for the two preview clip producers.
//
// TTCutPreviewTask builds the preview clips for every cut; TTCutPreview
// rebuilds a SINGLE clip when the user moves a cut edge (burst shift, aspect
// jump). Both are needed and both stay - what must not happen is that they
// drift apart, because a rebuilt clip that is muxed differently from the
// originals looks right and is not. Everything they share now lives in
// data/ttpreviewclip.cpp, and this harness holds the two against each other.
//
// It needs no recorded reference: the run produces BOTH sides itself. First
// the real task (TTAVData::doCutPreview) writes preview_001..NNN.mkv, then
// ttRebuildMpeg2PreviewClip / ttRebuildSmartCutPreviewClip rebuilds one of
// them from the same cut entries - the way the dialog does after an edge move.
// The two files must then describe the same clip.
//
// Driving the rebuild at all is what the extraction bought: TTCutPreview
// cannot run here, it builds a TTMpvWrapper and needs a GL context (see
// test_preview_then_cut.cpp, which refuses to run offscreen for that reason).
//
//   usage: test_preview_clip <video-es> <audio-es> <workdir> [cutIn cutOut]
//
// Two cuts are placed so the preview list has four entries and three clips:
// clip 0 (first cut-in), clip 1 (the transition between the cuts) and clip 2
// (last cut-out). Clip 1 is the one rebuilt - it is the only one built from
// two cut entries, so it exercises the pair branch of ttBuildClipCutList.
//
// What is compared, and why not everything:
//
//   video   packet count, and per packet pts/dts/flags. For H.264/H.265 the
//           payload MD5 as well: same source, same preset, same segment
//           bounds, and the encoder is recreated per segment, so the bytes
//           have to match. For MPEG-2 the payload is deliberately NOT
//           compared - that re-encoder runs with thread_count = 0 and is not
//           reproducible from run to run (TODO.md, "Der MPEG-2-Neucodierer
//           ist von Lauf zu Lauf nicht reproduzierbar"), which is a property
//           of the encoder, not of this refactor.
//
//   audio   everything: codec, channels, sample rate, packet count, payload
//           MD5, and the per-frame channel layout. Both producers cut audio
//           through TTAVData::cutAudioTracks since 2026-09-22, so they must
//           agree exactly. The layout check is the one this gate lacked when
//           it passed on 2026-09-21 while the rebuilt clip carried an AC3
//           channel-mode switch the task's clip did not - codecpar reports
//           the FIRST frame, so the difference was invisible to it. The layout
//           may change at a SEGMENT SEAM (normalization unifies each segment
//           on its own majority), so the bound is one run per segment.
//
// A FAIL on the video side is what this gate exists for: it means the two
// producers no longer agree about a clip.
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QTimer>

#include <cstdio>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include "avstream/ttavstream.h"
#include "avstream/ttavtypes.h"
#include "avstream/ttvideoindexlist.h"
#include "common/ttmessagelogger.h"
#include "common/ttsettings.h"
#include "data/ttavdata.h"
#include "data/ttavlist.h"
#include "data/ttcutlist.h"
#include "data/ttpreviewclip.h"

namespace {

int fail(const QString& msg)
{
  printf("FAIL: %s\n", qPrintable(msg));
  return 1;
}

struct Packet {
  qint64     pts  = AV_NOPTS_VALUE;
  qint64     dts  = AV_NOPTS_VALUE;
  int        size = 0;
  int        flags = 0;
  QByteArray md5;
};

struct StreamInfo {
  bool           ok         = false;
  //! Channel count per decoded frame, run-length collapsed. A mid-stream
  //! change shows here and NOWHERE else: codecpar reports the first frame
  //! only, which is why this gate passed on 2026-09-21 while the rebuilt clip
  //! carried an AC3 channel-mode switch the task's clip did not.
  QList<int>     channelRuns;
  AVCodecID      codecId    = AV_CODEC_ID_NONE;
  int            width      = 0;
  int            height     = 0;
  int            channels   = 0;
  int            sampleRate = 0;
  double         durationSec = 0.0;
  QList<Packet>  packets;
};

struct ClipInfo {
  bool              ok = false;
  StreamInfo        video;
  StreamInfo        audio;          //!< first audio stream (= audioStreams.value(0))
  QList<StreamInfo> audioStreams;   //!< every audio stream, in container order
};

//! Read one MKV into per-stream packet lists. Container-level fields are never
//! compared (a Matroska segment UID differs on every mux by design).
ClipInfo probeClip(const QString& path)
{
  ClipInfo info;

  AVFormatContext* fmt = nullptr;
  if (avformat_open_input(&fmt, path.toUtf8().constData(), nullptr, nullptr) < 0) return info;
  if (avformat_find_stream_info(fmt, nullptr) < 0) { avformat_close_input(&fmt); return info; }

  int videoIdx = -1;
  // Container stream index -> position in info.audioStreams, and one decoder
  // per audio stream: the per-frame channel count is only visible after
  // decoding. An AC3 stream can change acmod per frame, and codecpar keeps
  // reporting the first frame's layout.
  QHash<int, int> audioPos;
  QList<AVCodecContext*> adecs;
  for (unsigned i = 0; i < fmt->nb_streams; i++) {
    AVStream* st = fmt->streams[i];
    if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && videoIdx < 0) {
      videoIdx = static_cast<int>(i);
      info.video.ok      = true;
      info.video.codecId = st->codecpar->codec_id;
      info.video.width   = st->codecpar->width;
      info.video.height  = st->codecpar->height;
      if (st->duration > 0)
        info.video.durationSec = st->duration * av_q2d(st->time_base);
    } else if (st->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
      StreamInfo a;
      a.ok         = true;
      a.codecId    = st->codecpar->codec_id;
      a.channels   = st->codecpar->ch_layout.nb_channels;
      a.sampleRate = st->codecpar->sample_rate;
      if (st->duration > 0)
        a.durationSec = st->duration * av_q2d(st->time_base);
      audioPos.insert(static_cast<int>(i), info.audioStreams.size());
      info.audioStreams.append(a);

      AVCodecContext* adec = nullptr;
      if (const AVCodec* dec = avcodec_find_decoder(st->codecpar->codec_id)) {
        adec = avcodec_alloc_context3(dec);
        if (adec != nullptr) {
          avcodec_parameters_to_context(adec, st->codecpar);
          if (avcodec_open2(adec, dec, nullptr) < 0) avcodec_free_context(&adec);
        }
      }
      adecs.append(adec);
    }
  }
  AVFrame* aframe = av_frame_alloc();

  AVPacket* pkt = av_packet_alloc();
  while (av_read_frame(fmt, pkt) >= 0) {
    const int apos = audioPos.value(pkt->stream_index, -1);
    StreamInfo* target = (pkt->stream_index == videoIdx) ? &info.video
                       : (apos >= 0) ? &info.audioStreams[apos]
                       : nullptr;
    if (target != nullptr) {
      Packet p;
      p.pts   = pkt->pts;
      p.dts   = pkt->dts;
      p.size  = pkt->size;
      p.flags = pkt->flags;
      p.md5   = QCryptographicHash::hash(
          QByteArray(reinterpret_cast<const char*>(pkt->data), pkt->size),
          QCryptographicHash::Md5);
      target->packets.append(p);
    }

    AVCodecContext* adec = (apos >= 0) ? adecs[apos] : nullptr;
    if (adec != nullptr && aframe != nullptr) {
      if (avcodec_send_packet(adec, pkt) >= 0) {
        while (avcodec_receive_frame(adec, aframe) == 0) {
          const int nch = aframe->ch_layout.nb_channels;
          QList<int>& runs = info.audioStreams[apos].channelRuns;
          if (runs.isEmpty() || runs.last() != nch) runs.append(nch);
          av_frame_unref(aframe);
        }
      }
    }
    av_packet_unref(pkt);
  }
  av_packet_free(&pkt);
  av_frame_free(&aframe);
  for (AVCodecContext* adec : adecs)
    if (adec != nullptr) avcodec_free_context(&adec);
  avformat_close_input(&fmt);

  info.audio = info.audioStreams.value(0);
  info.ok = true;
  return info;
}

//! Compare the video streams. comparePayload is false for MPEG-2 (see header).
bool compareVideo(const StreamInfo& a, const StreamInfo& b, bool comparePayload)
{
  if (!a.ok || !b.ok) {
    fail("one of the clips has no video stream");
    return false;
  }
  if (a.codecId != b.codecId) {
    fail(QString("video codec %1 vs %2").arg(avcodec_get_name(a.codecId))
                                        .arg(avcodec_get_name(b.codecId)));
    return false;
  }
  if (a.width != b.width || a.height != b.height) {
    fail(QString("video size %1x%2 vs %3x%4")
             .arg(a.width).arg(a.height).arg(b.width).arg(b.height));
    return false;
  }
  if (a.packets.count() != b.packets.count()) {
    fail(QString("video packet count %1 vs %2")
             .arg(a.packets.count()).arg(b.packets.count()));
    return false;
  }

  for (int i = 0; i < a.packets.count(); i++) {
    const Packet& pa = a.packets[i];
    const Packet& pb = b.packets[i];
    if (pa.pts != pb.pts || pa.dts != pb.dts) {
      fail(QString("video packet %1: pts/dts %2/%3 vs %4/%5")
               .arg(i).arg(pa.pts).arg(pa.dts).arg(pb.pts).arg(pb.dts));
      return false;
    }
    if ((pa.flags & AV_PKT_FLAG_KEY) != (pb.flags & AV_PKT_FLAG_KEY)) {
      fail(QString("video packet %1: key flag differs").arg(i));
      return false;
    }
    if (comparePayload) {
      if (pa.size != pb.size) {
        fail(QString("video packet %1: size %2 vs %3").arg(i).arg(pa.size).arg(pb.size));
        return false;
      }
      if (pa.md5 != pb.md5) {
        fail(QString("video packet %1: payload differs").arg(i));
        return false;
      }
    }
  }
  return true;
}

//! Compare the audio streams. Since 2026-09-22 both producers cut audio
//! through TTAVData::cutAudioTracks, so there is nothing left to tolerate:
//! same keep list, same planning, same acmod handling. The old two-frame
//! slack is gone on purpose - it existed only to let the "Option A"
//! divergence pass, and letting it pass is what hid the defect.
bool compareAudio(const StreamInfo& a, const StreamInfo& b, int segmentCount)
{
  if (a.ok != b.ok) {
    fail("only one of the clips has audio");
    return false;
  }
  if (!a.ok) return true;
  if (a.codecId != b.codecId) {
    fail(QString("audio codec %1 vs %2").arg(avcodec_get_name(a.codecId))
                                        .arg(avcodec_get_name(b.codecId)));
    return false;
  }
  if (a.channels != b.channels) {
    fail(QString("audio channels %1 vs %2").arg(a.channels).arg(b.channels));
    return false;
  }
  if (a.sampleRate != b.sampleRate) {
    fail(QString("audio sample rate %1 vs %2").arg(a.sampleRate).arg(b.sampleRate));
    return false;
  }
  if (a.packets.isEmpty() || b.packets.isEmpty()) {
    fail("one of the clips has an audio stream without packets");
    return false;
  }

  if (a.packets.count() != b.packets.count()) {
    fail(QString("audio packet count %1 vs %2")
             .arg(a.packets.count()).arg(b.packets.count()));
    return false;
  }
  for (int i = 0; i < a.packets.count(); i++) {
    if (a.packets[i].md5 != b.packets[i].md5) {
      fail(QString("audio packet %1: payload differs").arg(i));
      return false;
    }
  }

  // The channel layout must not change inside a clip, and must not differ
  // between the two. A mid-stream change makes mpv rebuild its audio output;
  // acmod normalization is there to prevent exactly that, and before
  // 2026-09-22 the rebuild skipped it.
  auto runsText = [](const QList<int>& runs) {
    QStringList parts;
    for (int n : runs) parts << QString::number(n);
    return parts.join(QStringLiteral(" -> "));
  };
  if (a.channelRuns != b.channelRuns) {
    fail(QString("channel layout differs: task %1, rebuild %2")
             .arg(runsText(a.channelRuns)).arg(runsText(b.channelRuns)));
    return false;
  }
  // At most one run PER SEGMENT. Acmod normalization unifies each segment on
  // its own majority, so a clip built from two distant parts of a recording
  // may legitimately change layout at the seam - measured on the ZDFneo
  // Rookie 07x11 recording, whose cut-out window is 69 stereo against 56 5.1
  // frames (majority stereo) while its cut-in window is all 5.1. What must
  // NOT happen is a change inside a segment; that is what normalization is
  // for, and it is what the rebuild used to skip.
  if (a.channelRuns.size() > segmentCount) {
    fail(QString("channel layout changes inside a segment: %1 runs over %2 segment(s): %3")
             .arg(a.channelRuns.size()).arg(segmentCount).arg(runsText(a.channelRuns)));
    return false;
  }

  printf("  audio: %s %d ch @ %d Hz, %d packets, payload identical, "
         "%d layout run(s) over %d segment(s)\n",
         avcodec_get_name(a.codecId), a.channels, a.sampleRate, static_cast<int>(a.packets.count()),
         static_cast<int>(a.channelRuns.size()), segmentCount);
  return true;
}

//! Assert that ttBuildClipCutList picks the entries the clip is built from.
bool checkClipCutLists(TTCutList* previewList)
{
  const int numPreview = previewList->count() / 2 + 1;

  for (int i = 0; i < numPreview; i++) {
    TTCutList clip;
    ttBuildClipCutList(previewList, i, &clip);

    const int expected = (i == 0 || i == numPreview - 1) ? 1 : 2;
    if (clip.count() != expected) {
      printf("FAIL: clip %d built from %d entries, expected %d\n", i, clip.count(), expected);
      return false;
    }

    const int iPos = (i == 0) ? 0 : (i - 1) * 2 + 1;
    if (clip.at(0).cutInIndex()  != previewList->at(iPos).cutInIndex() ||
        clip.at(0).cutOutIndex() != previewList->at(iPos).cutOutIndex()) {
      printf("FAIL: clip %d entry 0 is not preview entry %d\n", i, iPos);
      return false;
    }
    if (expected == 2 &&
        (clip.at(1).cutInIndex()  != previewList->at(iPos + 1).cutInIndex() ||
         clip.at(1).cutOutIndex() != previewList->at(iPos + 1).cutOutIndex())) {
      printf("FAIL: clip %d entry 1 is not preview entry %d\n", i, iPos + 1);
      return false;
    }
  }

  // Out-of-range indices must add nothing rather than reach past the list.
  TTCutList spill;
  ttBuildClipCutList(previewList, -1, &spill);
  ttBuildClipCutList(previewList, numPreview, &spill);
  if (spill.count() != 0) {
    printf("FAIL: an out-of-range clip index produced %d entries\n", spill.count());
    return false;
  }

  printf("  clip cut lists: %d clips, entries as expected\n", numPreview);
  return true;
}

//! Assert ttRemovePreviewFiles clears preview* and leaves everything else.
bool checkPreviewFileRemoval(const QString& tempDir)
{
  QDir dir(tempDir);
  const QString decoy = dir.absoluteFilePath("keep_me.txt");
  const QString bait  = dir.absoluteFilePath("preview_999.mkv");

  QFile d(decoy), b(bait);
  if (!d.open(QIODevice::WriteOnly) || !b.open(QIODevice::WriteOnly)) {
    printf("FAIL: cannot create the decoy files in %s\n", qPrintable(tempDir));
    return false;
  }
  d.write("keep"); d.close();
  b.write("drop"); b.close();

  const int removed = ttRemovePreviewFiles();

  if (QFile::exists(bait)) {
    printf("FAIL: ttRemovePreviewFiles left preview_999.mkv behind\n");
    return false;
  }
  if (!QFile::exists(decoy)) {
    printf("FAIL: ttRemovePreviewFiles deleted a file that is not a preview\n");
    return false;
  }
  QFile::remove(decoy);

  printf("  preview cleanup: removed %d file(s), left the decoy\n", removed);
  return true;
}

} // namespace

int main(int argc, char* argv[])
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  app.setQuitOnLastWindowClosed(false);

  if (argc < 4) {
    fprintf(stderr, "usage: %s <video-es> <audio-es> <workdir> [cutIn cutOut]\n", argv[0]);
    return 2;
  }

  const QString videoFile = argv[1];
  const QString audioFile = argv[2];
  const QString workDir   = argv[3];
  const int argCutIn  = (argc > 4) ? QString(argv[4]).toInt() : -1;
  const int argCutOut = (argc > 5) ? QString(argv[5]).toInt() : -1;

  const QString tempDir = QDir(workDir).absoluteFilePath("temp");
  const QString cutDir  = QDir(workDir).absoluteFilePath("cut");
  QDir().mkpath(tempDir);
  QDir().mkpath(cutDir);
  for (const QFileInfo& fi : QDir(tempDir).entryInfoList(QDir::Files))
    QFile::remove(fi.absoluteFilePath());

  TTSettings::instance()->setTempDirPath(tempDir);
  TTSettings::instance()->setCutDirPath(cutDir);
  TTSettings::instance()->setCutPreviewSeconds(8);
  TTMessageLogger::getInstance()->setLogFilePath(
      QDir(workDir).absoluteFilePath("preview_clip.log"));

  // Open the streams the way TTOpenVideoTask / TTOpenAudioTask do.
  TTVideoType    vType(videoFile);
  TTVideoStream* vStream = vType.createVideoStream();
  if (vStream == nullptr)            return fail("could not create the video stream");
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

  // PREVIEW_CLIP_SECOND_AUDIO=<audio-es>: a second track on the same item, so
  // the run covers a clip with two audio streams. The same file twice is
  // fine - and for MPEG-2 it is the case that matters, two tracks with one
  // suffix whose intermediate files must not collide.
  const QString secondAudio = qEnvironmentVariable("PREVIEW_CLIP_SECOND_AUDIO");
  if (!secondAudio.isEmpty()) {
    TTAudioType    aType2(secondAudio);
    TTAudioStream* aStream2 = aType2.createAudioStream();
    if (aStream2 == nullptr) return fail("could not create the second audio stream");
    aStream2->createHeaderList();
    avItem->appendAudioEntry(aStream2);
    printf("second audio track: %s\n", qPrintable(secondAudio));
  }

  // A non-zero per-track delay, so the run covers it. The rebuild used to drop
  // it (the three-argument TTAudioCutter::cut never sees a delay), which made a
  // rebuilt clip's audio sit at a different offset than the clip it replaced.
  // 200 ms is far more than the audio-frame grid, so a dropped delay cannot
  // hide inside the snapping.
  // PREVIEW_CLIP_DELAY_MS overrides it, so a run can show that the delay
  // reaches the output at all (set it to 0 and compare) - on a fixture whose
  // frames actually differ over time. A steady tone encodes to repeating AC3
  // frames, and a whole-frame shift then copies identical bytes, which makes
  // any delay check on such material vacuous.
  const int delayMs = qEnvironmentVariableIsSet("PREVIEW_CLIP_DELAY_MS")
                    ? qEnvironmentVariableIntValue("PREVIEW_CLIP_DELAY_MS") : 200;
  avItem->onAudioDelayChanged(0, delayMs);   // the path the audio list uses
  printf("track delay set to %d ms\n", avItem->audioListItemAt(0).getDelayMs());

  const bool isMpeg2 = (vStream->streamType() == TTAVTypes::mpeg2_demuxed_video);

  // Two cuts, so the preview list has four entries and the middle clip is a
  // real transition (two cut entries) rather than a lone window.
  const int frameCount = vStream->frameCount();
  const int cutIn  = (argCutIn  >= 0) ? argCutIn  : frameCount / 8;
  const int cutOut = (argCutOut >= 0) ? argCutOut : frameCount / 3;
  const int cut2In  = cutOut + qMax(1, frameCount / 12);
  const int cut2Out = qMin(frameCount - 1, cut2In + (cutOut - cutIn));
  if (cutIn < 0 || cut2Out >= frameCount || cutIn >= cutOut || cut2In >= cut2Out)
    return fail(QString("cut bounds %1..%2 / %3..%4 do not fit a %5-frame stream")
                    .arg(cutIn).arg(cutOut).arg(cut2In).arg(cut2Out).arg(frameCount));

  printf("source: %d frames at %.3f fps, cuts %d..%d and %d..%d\n",
         frameCount, vStream->frameRate(), cutIn, cutOut, cut2In, cut2Out);

  TTCutList cutList;
  cutList.append(avItem, cutIn,  cutOut);
  cutList.append(avItem, cut2In, cut2Out);

  TTAVData avData;
  avData.setNonInteractive(true);

  TTCutList* previewList = nullptr;
  QEventLoop loop;
  QObject::connect(&avData, &TTAVData::cutPreviewFinished,
                   [&](TTCutList* list) { previewList = list; loop.quit(); });
  QObject::connect(&avData, &TTAVData::threadPoolExit, [&] { loop.quit(); });

  // A watchdog rather than a hang: the pool signals are the only exits.
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&watchdog, &QTimer::timeout, [&] { loop.quit(); });
  watchdog.start(10 * 60 * 1000);

  avData.doCutPreview(&cutList);
  loop.exec();

  if (previewList == nullptr)      return fail("the preview task produced no cut list");
  if (previewList->count() != 4)   return fail(QString("preview list has %1 entries, expected 4")
                                                   .arg(previewList->count()));

  if (!checkClipCutLists(previewList)) return 1;

  // Clip 1 is the transition. The task wrote it as preview_002.mkv; keep that
  // file and rebuild the same clip next to it.
  const int  clipIndex  = 1;
  const int  fileIndex  = clipIndex + 1;
  const QString taskClip    = QDir(tempDir).absoluteFilePath("preview_002.mkv");
  const QString keptTaskClip = QDir(workDir).absoluteFilePath("task_clip.mkv");

  if (!QFileInfo::exists(taskClip)) return fail("the task wrote no preview_002.mkv");
  QFile::remove(keptTaskClip);
  if (!QFile::copy(taskClip, keptTaskClip)) return fail("could not keep the task's clip");

  TTCutList clip;
  ttBuildClipCutList(previewList, clipIndex, &clip);
  if (clip.count() != 2) return fail("the transition clip was not built from two entries");

  const TTPreviewClipResult rebuilt = isMpeg2
      ? ttRebuildMpeg2PreviewClip(&avData, &clip, fileIndex)
      : ttRebuildSmartCutPreviewClip(&avData, &clip, fileIndex);
  if (!rebuilt.ok) return fail("the rebuild reported a failure: " + rebuilt.error);

  const ClipInfo fromTask    = probeClip(keptTaskClip);
  const ClipInfo fromRebuild = probeClip(taskClip);
  if (!fromTask.ok)    return fail("could not read the task's clip");
  if (!fromRebuild.ok) return fail("could not read the rebuilt clip");

  printf("  video: %s %dx%d, %d packets both sides\n",
         avcodec_get_name(fromTask.video.codecId),
         fromTask.video.width, fromTask.video.height,
         static_cast<int>(fromTask.video.packets.count()));

  // MPEG-2 re-encodes non-reproducibly (thread_count = 0), so its payload is
  // out of scope here - see the file header.
  if (!compareVideo(fromTask.video, fromRebuild.video, /*comparePayload=*/!isMpeg2))
    return 1;
  if (isMpeg2)
    printf("  video payload not compared (MPEG-2 re-encoder is not reproducible)\n");

  // Task and rebuild carry the same tracks, and each one cut the same way.
  if (fromTask.audioStreams.size() != fromRebuild.audioStreams.size())
    return fail(QString("audio streams: task %1, rebuild %2")
                    .arg(fromTask.audioStreams.size()).arg(fromRebuild.audioStreams.size()));
  for (int t = 0; t < fromTask.audioStreams.size(); t++) {
    if (!compareAudio(fromTask.audioStreams[t], fromRebuild.audioStreams[t], clip.count()))
      return fail(QString("audio stream %1 differs between task and rebuild").arg(t));
  }

  // Every audio track of the item is in the rebuilt clip, in list order, and
  // its intermediates are gone.
  {
    QVector<int> expected;
    for (int t = 0; t < avItem->audioCount(); t++) expected << t;
    if (rebuilt.audioTracks != expected || !rebuilt.failedTracks.isEmpty())
      return fail(QString("rebuild: audioTracks %1 failedTracks %2, expected all %3 track(s)")
                      .arg(rebuilt.audioTracks.size()).arg(rebuilt.failedTracks.size())
                      .arg(expected.size()));
    if (fromRebuild.audioStreams.size() != expected.size())
      return fail(QString("rebuild: %1 audio stream(s) in the clip, expected %2")
                      .arg(fromRebuild.audioStreams.size()).arg(expected.size()));
    const QStringList leftovers = QDir(tempDir).entryList(QDir::Files)
        .filter(QRegularExpression("^preview_\\d{3}_a\\d+\\."));
    if (!leftovers.isEmpty())
      return fail("rebuild left audio intermediates: " + leftovers.join(", "));
    printf("  rebuild: %d audio stream(s), list order, no intermediates left\n",
           static_cast<int>(expected.size()));
  }

  // A rebuild whose mux fails must say so. It returned true regardless until
  // code-audit run 7, and the dialog then loaded a clip that was never
  // written. A directory in place of the output file makes exactly the mux
  // fail: video and audio are cut to other names first.
  {
    QFile::remove(taskClip);
    if (!QDir().mkpath(taskClip)) return fail("could not block the clip path");
    const TTPreviewClipResult blocked = isMpeg2
        ? ttRebuildMpeg2PreviewClip(&avData, &clip, fileIndex)
        : ttRebuildSmartCutPreviewClip(&avData, &clip, fileIndex);
    QDir(taskClip).removeRecursively();
    if (blocked.ok) return fail("the rebuild reported success although its mux failed");
    if (blocked.aborted) return fail("a failing mux was reported as a cancel");
    printf("  rebuild with a failing mux: reported as failed\n");
  }

  // PREVIEW_CLIP_AUDIO_NOREAD=1: rebuild with the audio source unreadable.
  // Until 2026-11-28 both rebuilds returned true with a silent clip and the
  // dialog never learned why (reproduced on the Tux fixtures). Now the track
  // is reported as failed and the clip is still made. Takes the read
  // permission off <audio-es> itself - pass a copy, not a fixture.
  if (qgetenv("PREVIEW_CLIP_AUDIO_NOREAD") == "1") {
    if (!QFile::setPermissions(audioFile, QFileDevice::WriteOwner))
      return fail("could not take the read permission off the audio");
    const TTPreviewClipResult r = isMpeg2
        ? ttRebuildMpeg2PreviewClip(&avData, &clip, fileIndex)
        : ttRebuildSmartCutPreviewClip(&avData, &clip, fileIndex);
    QFile::setPermissions(audioFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    const ClipInfo noAudio = probeClip(taskClip);
    if (!r.ok)                              return fail("noread: the clip was not made: " + r.error);
    if (!r.audioTracks.isEmpty())           return fail("noread: the unreadable track is listed as in the clip");
    if (r.failedTracks != QVector<int>{0})  return fail("noread: track 0 is not listed as failed");
    if (r.failureReasons.isEmpty())         return fail("noread: no failure reason for the track");
    if (!noAudio.ok)                        return fail("noread: the clip cannot be read");
    if (!noAudio.audioStreams.isEmpty())    return fail("noread: the clip carries an audio stream");
    printf("  rebuild with unreadable audio: clip made, track 0 failed (%s)\n",
           qPrintable(r.failureReasons.join(" | ")));
    printf("PASS: unreadable audio track reported, clip made without it\n");
    return 0;
  }

  // PREVIEW_CLIP_KEEP=1 skips the cleanup check so the produced clips stay on
  // disk for a hand measurement (the task's clip is kept as task_clip.mkv
  // either way; the rebuilt one is preview_002.mkv in the temp directory).
  // Same shape as test_preview_then_cut.cpp's PREVIEW_EXEC.
  if (qgetenv("PREVIEW_CLIP_KEEP") == "1") {
    printf("  preview cleanup skipped (PREVIEW_CLIP_KEEP=1), clips kept in %s\n",
           qPrintable(tempDir));
  } else if (!checkPreviewFileRemoval(tempDir)) {
    return 1;
  }

  printf("PASS: the rebuilt clip matches the one the task produced\n");
  return 0;
}
