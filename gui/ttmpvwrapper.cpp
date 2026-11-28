/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/* Originally TTCut (c) 2003-2010 B. Altendorf / TriTime                      */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

#include "ttmpvwrapper.h"
#include "ittmpvbackend.h"
#include "ttmpvlibbackend.h"
#include "../common/ttsettings.h"
#include <QVariant>
#include <QStringList>

TTMpvWrapper::TTMpvWrapper(QObject* parent)
  : QObject(parent)
{
  mBackend = new TTMpvLibBackend(this);

  connect(mBackend, &ITTMpvBackend::propertyChanged,
          this,     &TTMpvWrapper::onPropertyChanged);
  connect(mBackend, &ITTMpvBackend::connected,
          this,     &TTMpvWrapper::onBackendConnected);
  connect(mBackend, &ITTMpvBackend::playbackFinished,
          this,     &TTMpvWrapper::onBackendPlaybackFinished);
  connect(mBackend, &ITTMpvBackend::fileLoaded,
          this,     &TTMpvWrapper::fileLoaded);
  connect(mBackend, &ITTMpvBackend::playbackRestarted,
          this,     &TTMpvWrapper::onPlaybackRestarted);
  connect(mBackend, &ITTMpvBackend::mpvError,
          this,     &TTMpvWrapper::playerError);
}

TTMpvWrapper::~TTMpvWrapper()
{
  if (mBackend)
    mBackend->shutdown();
  // mBackend is parented to this — Qt deletes it
}

void TTMpvWrapper::setKeepOpen(bool keepOpen)
{
  if (mBackend)
    mBackend->setKeepOpen(keepOpen);
}

namespace {
//! mpv's value for the aid property / option from setAudioTrack()'s encoding.
QString aidValueFor(int audioTrack)
{
  if (audioTrack == 0) return QStringLiteral("auto");
  if (audioTrack < 0)  return QStringLiteral("no");
  return QString::number(audioTrack);
}
} // namespace

QString TTMpvWrapper::channelsOptionFor(TTAVTypes::AVStreamType audioType)
{
  if (TTSettings::instance()->playbackAudioChannels() != TTSettings::PlaybackChannels51)
    return QString();

  // Only codecs that can carry more than stereo. An MP2 track never makes mpv
  // switch layouts, so pinning it would gain nothing and would hand PipeWire a
  // six-channel stream with four silent channels for no reason.
  if (audioType != TTAVTypes::ac3_audio)
    return QString();

  return QStringLiteral("5.1");
}

QString TTMpvWrapper::outputChannelsValue(const QString& channels)
{
  return channels.isEmpty() ? QStringLiteral("auto-safe") : channels;
}

void TTMpvWrapper::setOutputChannels(const QString& channels)
{
  if (!mBackend) return;

  // Runtime property, unlike keep-open: this may be called after the backend
  // is up. No pin sets mpv's default instead of nothing - otherwise a 5.1 pin
  // from an AC3 track stayed on the MP2 track picked next in the preview.
  mBackend->setProperty(QStringLiteral("audio-channels"), outputChannelsValue(channels));
}

QWidget* TTMpvWrapper::renderWidget()
{
  // Backend liefert sein eigenes Widget (libmpv). Lazy start: damit das
  // mWidget existiert, muss Backend.start() gelaufen sein. Wenn der
  // Caller renderWidget() vor load() ruft, ziehen wir start() hier vor.
  if (mBackend) {
    if (QWidget* w = mBackend->renderWidget())
      return w;
    mBackend->start();
    return mBackend->renderWidget();
  }
  return nullptr;
}

void TTMpvWrapper::load(const QString& file, double startSec,
                        const QString& audioFile, bool autoPlay)
{
  // mPlaying tracks "is mpv actively rendering frames". With autoPlay=false
  // mpv is launched paused (still shows first frame), so we are not playing.
  mPlaying         = autoPlay;
  mPendingAutoPlay = autoPlay;
  mAtEnd = false;
  // The cached position belongs to the file being replaced. Without this it
  // survives into the new file until mpv's first time-pos arrives (~100 ms),
  // and TTCutPreview::onPrevCut() would read a stale "not at the start" and
  // jump to the beginning instead of to the previous cut.
  mPlaybackPosition = startSec;

  mBackend->start();

  // Direction, speed, mute and audio track are runtime properties and survive
  // loadfile: a reverse run that reached the file start would otherwise carry
  // over into this file. Back to normal before loading.
  setSpeed(1.0);

  // Start position, extra audio track, subtitle file and pause state are
  // passed as mpv CLI options. mpv applies them when it loads the file —
  // race-free, independent of when the IPC socket connects.
  QStringList loadArgs;
  loadArgs << QStringLiteral("loadfile") << file;
  if (startSec > 0.0)
    loadArgs << QString("--start=%1").arg(startSec, 0, 'f', 3);
  if (!audioFile.isEmpty())
    loadArgs << QString("--audio-file=%1").arg(audioFile);
  // Only a chosen track: without it the command stays as TTCurrentFrame has
  // always sent it, and mpv picks the track itself.
  if (mAudioTrack != 0)
    loadArgs << QString("--aid=%1").arg(aidValueFor(mAudioTrack));
  if (!mSubtitleFile.isEmpty()) {
    loadArgs << QString("--sub-file=%1").arg(mSubtitleFile);
    if (mSubtitleDelayMs != 0)
      loadArgs << QString("--sub-delay=%1").arg(mSubtitleDelayMs / 1000.0, 0, 'f', 3);
  }
  // IMMER pausiert laden. mpv führt den --start-Seek beim Laden aus und bleibt
  // auf dem Zielframe stehen. Bei sofortigem Abspielen rendert die Render-API
  // während des Seeks kurz den Lande-Keyframe (= Frame vor dem Cut-In, also
  // Werbung). Wir entpausen erst in onPlaybackRestarted(), wenn der gewählte
  // Frame dekodiert und anzeigebereit ist.
  loadArgs << QStringLiteral("--pause=yes");
  mBackend->command(loadArgs);
}

void TTMpvWrapper::play()
{
  // Resume from pause without tearing mpv down. The file must already be
  // loaded via load(); calling play() without a prior load() is a no-op.
  mBackend->setProperty("pause", false);
  mPlaying = true;
  mAtEnd = false;
  emit playerPlaying();
}

void TTMpvWrapper::pause()
{
  // Pause without shutting mpv down — the current frame stays on screen and
  // play() can resume in place.
  mPendingAutoPlay = false;   // expliziter Pause schlägt den verzögerten Unpause
  mBackend->setProperty("pause", true);
  mPlaying = false;
}

void TTMpvWrapper::seek(double seconds)
{
  // Absolute seek; mpv clears eof-reached itself when it lands.
  mBackend->command(QStringList() << QStringLiteral("seek")
                                  << QString::number(seconds, 'f', 3)
                                  << QStringLiteral("absolute"));
  mAtEnd = false;
  // Mirrors load(): keep the cached position in sync with the seek target
  // right away, instead of leaving it stale until mpv's next time-pos update
  // (~100 ms later).
  mPlaybackPosition = seconds;
}

void TTMpvWrapper::stop()
{
  // Hard shutdown: terminates the mpv process. Used by TTCurrentFrame's
  // Play/Stop toggle, where stopping returns control to the frame navigator.
  // For pause-style stopping that keeps the frame visible, use pause().
  //
  // NOTE: we do not pause() here because the backend's shutdown() already
  // handles it internally — a synchronous pause followed by a synchronous
  // time-pos read — so the last playback position is captured stably (and
  // propagated to mPlaybackPosition) before mpv_terminate_destroy tears the
  // handle down. A separate pause() here would be redundant.
  mPendingAutoPlay = false;
  mBackend->shutdown();
  // Emit playerFinished explicitly: shutdown() disconnects mProcess to avoid
  // use-after-free, so onProcessFinished → playbackFinished can no longer
  // fire. Without this emit, callers connected to playerFinished (e.g. the
  // Play/Stop button reset in TTCurrentFrame) would never wake up.
  if (mPlaying) finishPlayback();
}

void TTMpvWrapper::finishPlayback()
{
  if (mAtEnd) return;
  mAtEnd   = true;
  mPlaying = false;
  emit playerFinished();
}

QList<QPair<QString, QVariant>> TTMpvWrapper::speedPropertiesFor(double factor, int audioTrack)
{
  QList<QPair<QString, QVariant>> props;
  if (factor >= 0.0) {
    props.append({QStringLiteral("play-dir"), QStringLiteral("forward")});
    props.append({QStringLiteral("speed"),    factor == 0.0 ? 1.0 : factor});
    props.append({QStringLiteral("aid"),      aidValueFor(audioTrack)});
  } else {
    // Deselect the audio track first, so mpv never starts decoding it
    // backwards.
    props.append({QStringLiteral("aid"),      QStringLiteral("no")});
    props.append({QStringLiteral("play-dir"), QStringLiteral("backward")});
    props.append({QStringLiteral("speed"),    -factor});
  }
  // Mute audio at any non-normal speed (fast forward / reverse)
  props.append({QStringLiteral("mute"), factor != 1.0});
  return props;
}

void TTMpvWrapper::setSpeed(double factor)
{
  for (const auto& p : speedPropertiesFor(factor, mAudioTrack))
    mBackend->setProperty(p.first, p.second);
}

void TTMpvWrapper::setAudioTrack(int mpvId)
{
  mAudioTrack = mpvId;
  // A loaded file switches at once, without a reload: position and play
  // state stay. The next load() passes it again as a per-file option.
  if (mBackend) mBackend->setProperty(QStringLiteral("aid"), aidValueFor(mpvId));
}

void TTMpvWrapper::setSubtitleFile(const QString& path)
{
  mSubtitleFile = path;
}

void TTMpvWrapper::clearSubtitleFile()
{
  mSubtitleFile.clear();
  mSubtitleDelayMs = 0;
}

void TTMpvWrapper::setSubtitleDelay(int delayMs)
{
  mSubtitleDelayMs = delayMs;
}

// ---------------------------------------------------------------------------
// Private slots
// ---------------------------------------------------------------------------

void TTMpvWrapper::onPropertyChanged(const QString& name, const QVariant& value)
{
  if (name == QLatin1String("time-pos") && value.isValid()) {
    mPlaybackPosition = value.toDouble();
    emit positionChanged(mPlaybackPosition);
  }

  if (name == QLatin1String("eof-reached") && value.isValid()) {
    const bool atEnd = value.toBool();
    if (atEnd) {
      // mpv pauses itself here (measured: pause=1 about 12 ms later). Report
      // the same playerFinished() the END_FILE path reports, so callers need
      // not know which mode they are in.
      finishPlayback();
    } else {
      mAtEnd = false;
    }
  }
}

void TTMpvWrapper::onBackendConnected()
{
  // IPC socket is up — register the time-pos observer that drives the live
  // timecode. Start position / audio / subtitle were already passed as CLI
  // options in load(), so nothing else is needed here.
  mBackend->observeProperty("time-pos");
  // With keep-open the file is not unloaded at the end, so mpv emits no
  // END_FILE and the backend's playbackFinished() never fires. eof-reached
  // is the replacement source. Observing it unconditionally is harmless:
  // without keep-open, mpv does deliver an eof-reached change at EOF too, but
  // as an unavailable/NONE node (the file is already gone by then) —
  // onPropertyChanged()'s value.isValid() guard drops it, so TTCurrentFrame
  // (keep-open=no) never sees a spurious playerFinished() from this path.
  mBackend->observeProperty(QStringLiteral("eof-reached"));
  // Only signal "playing" when load() was called with autoPlay=true. In the
  // preloaded-paused case (autoPlay=false), the caller drives play()/pause()
  // explicitly and does not want a stray playerPlaying() at startup.
  if (mPlaying)
    emit playerPlaying();
}

void TTMpvWrapper::onBackendPlaybackFinished()
{
  // END_FILE path. With keep-open this does not fire at a natural end, but it
  // still does on error or shutdown; finishPlayback()'s guard keeps it from
  // reporting an ending the eof-reached handler already did.
  finishPlayback();
}

//! mpv hat den initialen --start-Seek abgeschlossen und zeigt den Zielframe.
//! Jetzt — und erst jetzt — entpausen, falls die Wiedergabe gewünscht war.
//! So ist der erste sichtbare Frame garantiert der gewählte, nie der
//! Lande-Keyframe davor.
void TTMpvWrapper::onPlaybackRestarted()
{
  // mpv hat den initialen --start-Seek abgeschlossen, der Zielframe ist
  // dekodiert und anzeigebereit. ZUERST das Signal weiterreichen, damit der
  // Caller (TTCurrentFrame) jetzt — und nicht früher — auf das renderWidget
  // umschaltet. DANN entpausen. Würden wir vor dem Stack-Switch entpausen,
  // liefe die Wiedergabe kurz hinter dem noch sichtbaren mpegWindow.
  emit playbackRestarted();

  if (mPendingAutoPlay) {
    mPendingAutoPlay = false;
    if (mBackend)
      mBackend->setProperty(QStringLiteral("pause"), false);
  }
}
