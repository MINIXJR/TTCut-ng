/*----------------------------------------------------------------------------*/
/* SPDX-License-Identifier: GPL-3.0-or-later                                  */
/*                                                                            */
/* TTCut-ng - frame-accurate video cutter                                     */
/* Copyright (c) 2024-2026 MINIXJR                                            */
/* Originally TTCut (c) 2003-2010 B. Altendorf / TriTime                      */
/*                                                                            */
/* Free software under the GNU GPL v3 or later - see the LICENSE file.        */
/*----------------------------------------------------------------------------*/

#ifndef TTMPVWRAPPER_H
#define TTMPVWRAPPER_H

#include <QObject>

#include "../avstream/ttavtypes.h"
#include <QList>
#include <QPair>
#include <QString>
#include <QVariant>

class ITTMpvBackend;
class QWidget;

// Öffentliche Player-Klasse. Hält ein ITTMpvBackend, bietet die High-Level-
// Player-API und cached beobachtete Properties (z.B. time-pos).
class TTMpvWrapper : public QObject
{
  Q_OBJECT
public:
  explicit TTMpvWrapper(QObject* parent = nullptr);
  ~TTMpvWrapper() override;

  // Keep mpv on the file at EOF instead of unloading it. Must be called before
  // the first renderWidget()/load() (both start the backend, and the option
  // only takes effect before mpv_initialize()). See ITTMpvBackend::setKeepOpen
  // for the measured behaviour.
  void   setKeepOpen(bool keepOpen);

  // Liefert das Render-Widget des Backends (libmpv). Nach der Phase-2-
  // Migration ist renderWidget() immer nicht-nullptr.
  QWidget* renderWidget();

  void   load(const QString& file, double startSec = 0.0,
              const QString& audioFile = QString(),
              bool autoPlay = true);
  void   play();    // resume from pause (file must already be loaded)
  void   pause();   // pause without tearing mpv down
  void   stop();    // hard shutdown: terminates mpv process
  // Absolute seek within the loaded file. Unlike load(), this keeps the file
  // open and the decoder warm; measured to work even from the eof-reached
  // state, which is how Play at the end restarts without a reload.
  void   seek(double seconds);

  // True once playback has reached its end, from either signal source.
  // Cleared by load(), play() and seek(); stop() does not clear it, but that
  // is harmless because every restart goes through one of those three first.
  bool   isAtEnd() const                     { return mAtEnd; }
  bool   isPlaying() const                  { return mPlaying; }

  void   setSpeed(double factor);            // ±-Faktor; <0 → play-dir=backward

  //! The mpv properties setSpeed(\a factor) sets, in the order it sets them.
  //! load() applies the list for 1× before every file, because these are
  //! runtime properties: they outlive `loadfile` (measured 2026-10-28), so a
  //! reverse run that ended at the file start would leave the next Play
  //! running backwards, at 2×, muted and without its audio track.
  //!
  //! Reverse deselects the audio track (`aid=no`) before switching direction:
  //! muting alone keeps mpv decoding an external audio ES backwards, which has
  //! no index - on a 1800 s recording the reverse start took over 12 s
  //! instead of 0.1-0.2 s (measured 2026-10-28, MP2 and AC3). Forward selects
  //! it again: `aid=auto`, or the track chosen with setAudioTrack()
  //! (\a audioTrack, same encoding) - otherwise the 1x list load() applies
  //! would undo the choice on every file.
  static QList<QPair<QString, QVariant>> speedPropertiesFor(double factor, int audioTrack = 0);

  //! Audio track to play: 0 = mpv's own choice (auto, the default), -1 = none,
  //! n >= 1 = mpv track id n. Kept across loads: load() passes it as the
  //! per-file option --aid (measured 2026-11-28, test_mpv_loadfile_args part 3:
  //! the per-file option wins over the runtime aid=auto that the speed reset
  //! sets just before, and the next file without it is back on the default).
  //! Also applied at once to a loaded file. TTCurrentFrame never calls it.
  void   setAudioTrack(int mpvId);
  int    audioTrack() const                  { return mAudioTrack; }
  //! The value for mpv's `audio-channels` that this audio track should be
  //! played with, or an empty string when mpv is to be left alone.
  //!
  //! Empty unless the user picked a fixed layout AND the track's codec can
  //! carry more than stereo - a format that is stereo by definition never
  //! makes mpv switch layouts, so pinning it would gain nothing.
  //!
  //! Playback only. Nothing in the cut or mux chain reads this.
  static QString channelsOptionFor(TTAVTypes::AVStreamType audioType);

  //! Apply \a channels (from channelsOptionFor) to the player. An empty
  //! string sets mpv's default (outputChannelsValue), so it takes an earlier
  //! pin off; measured 2026-11-28 (gate mpv_channels part 3): both reach a
  //! file that is already playing. Unlike setKeepOpen this works
  //! after mpv_initialize - `audio-channels` is a runtime property (measured:
  //! set_property returns success and the next file opens the output once
  //! instead of three times on a stream that switches channel mode twice).
  void   setOutputChannels(const QString& channels);
  //! The audio-channels value setOutputChannels() sets for \a channels: the
  //! pin itself, or mpv's default "auto-safe" when there is none - an empty
  //! value must take an earlier pin off (the preview switches between an AC3
  //! and an MP2 track in one mpv instance).
  static QString outputChannelsValue(const QString& channels);

  void   setSubtitleFile(const QString& path);
  void   clearSubtitleFile();
  void   setSubtitleDelay(int delayMs);

  double playbackPosition() const            { return mPlaybackPosition; }

signals:
  void playerPlaying();
  void playerFinished();
  void fileLoaded();   // mpv hat das File geladen, Decoder bereit (1. Frame im Anflug)
  // mpv hat den initialen --start-Seek abgeschlossen, der Zielframe ist
  // dekodiert/anzeigebereit. Caller schaltet erst jetzt auf das renderWidget.
  void playbackRestarted();
  void positionChanged(double seconds);
  void playerError(const QString& message);

private slots:
  void onPropertyChanged(const QString& name, const QVariant& value);
  void onBackendConnected();
  void onBackendPlaybackFinished();
  void onPlaybackRestarted();

private:
  //! The one end of a playback: whichever source reports it first
  //! (eof-reached, END_FILE, stop()) emits playerFinished(); the others find
  //! mAtEnd set and stay silent - a caller never sees two per ending.
  void finishPlayback();

private:
  ITTMpvBackend* mBackend          = nullptr;
  QString        mSubtitleFile;
  int            mSubtitleDelayMs = 0;
  int            mAudioTrack       = 0;   // setAudioTrack(): 0 auto, -1 none, n id  // mpv --sub-delay sign: positive = show later
  double         mPlaybackPosition = 0.0;
  bool           mPlaying          = false;
  bool           mAtEnd            = false;
  // Einmal-Flag: nach dem initialen --start-Seek (PLAYBACK_RESTART) entpausen.
  // Verhindert das Aufblitzen des Lande-Keyframes vor dem gewählten Frame.
  bool           mPendingAutoPlay  = false;
};

#endif // TTMPVWRAPPER_H
