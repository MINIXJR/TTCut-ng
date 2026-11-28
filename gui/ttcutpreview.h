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
// TTCUTPREVIEW
// ----------------------------------------------------------------------------

#ifndef TTCUTPREVIEW_H
#define TTCUTPREVIEW_H

#include "ui_previewwidget.h"

#include <QCloseEvent>
#include <QLabel>

#include <optional>

#include "../common/ttcut.h"
#include "../data/ttcutlist.h"
#include "../data/ttpreviewclip.h"

class TTAVData;
class TTAVItem;
class TTAudioItem;
class QProgressDialog;
class QVBoxLayout;
class QHBoxLayout;
class QGridLayout;
class QSpacerItem;
class QComboBox;
class QPushButton;
class QFrame;
class QWidget;
class TTMpvWrapper;

/* /////////////////////////////////////////////////////////////////////////////
 * Class TTCutPreview
 */
class TTCutPreview: public QDialog, Ui::TTPreviewWidget
{
Q_OBJECT

public:
	explicit TTCutPreview(QWidget* parent = 0, int prevW = 640, int prevH = 480);
	~TTCutPreview();

	void initPreview(TTCutList* previewCutList, TTCutList* originalCutList, TTAVData* avData = nullptr,
	                 bool skipFirst = false, bool skipLast = false,
	                 const QVector<TTPreviewClipResult>& clipResults = {});

	//! Text of an audio track in the track selection and the hint:
	//! "<number>: <language> <codec>", plus " – <name>" when the track has one.
	static QString trackLabel(int listTrack, const TTAudioItem& track);
	//! Hint for a clip whose cut lost tracks: names every list track that
	//! could not be cut; empty when the clip has them all (or is unknown).
	QString missingTrackHint(int clipIndex) const;

protected:
	void closeEvent(QCloseEvent* event);
	void showEvent(QShowEvent* event);
	void cleanUp();

protected slots:
  void onPlayerPlaying();
	void onPlayerFinished();
	void onPlayerError(const QString& message);
	void onCutSelectionChanged(int iCut);
	void onPlayPreview();
	void onExitPreview();
	void onPrevCut();
	void onNextCut();
	void onBurstShift();
	void onAspectJump();
	void onAudioTrackChanged(int index);

private:
  TTMpvWrapper*  mPlayer;
	int            previewWidth;
	int            previewHeight;
	QString        current_video_file;

    // Burst warning
    QLabel*      lblBurstWarning;
    QPushButton* pbBurstShift;
    TTCutList*   mpCutList;
    TTCutList*   mpOriginalCutList;
    TTAVData*    mpAVData;
    int          mBurstSegmentIdx;
    int          mClipOffset;
    bool         mBurstIsCutOut;

    // Aspect change row (own grid row, hidden entirely when there is nothing
    // to report). mAspectTarget is the frame the jump moves the edge to.
    QLabel*      lblAspectWarning;
    QPushButton* pbAspectJump;
    int          mAspectSegmentIdx;
    bool         mAspectIsCutOut;
    int          mAspectTarget;

    //! False while the dialog loads its first clip, true once the user drives
    //! the selection. Decides whether a cut change starts playback: opening
    //! the dialog must not play, a deliberate cut change must.
    bool mAutoPlayOnSelect = false;

    //! True until showEvent() has loaded the first clip. The load cannot happen
    //! in initPreview(): TTCutMainWindow calls that before exec(), so the mpv
    //! render widget has never been painted and mpv has no render target yet.
    bool mInitialLoadPending = true;

    // Audio track selection (controls row, hidden for a single track) and
    // the hint row naming tracks a clip lacks (own grid row, hidden when
    // empty). mSelectedTrack is an audio-list index, kept for the lifetime of
    // the dialog; every dialog starts on the top track.
    QComboBox*   cbAudioTrack;
    QLabel*      lblMissingTrack;
    int          mSelectedTrack = 0;

    //! What each clip carries (index = clip): which audio-list tracks are in
    //! it and which could not be cut. A rebuild replaces its clip's entry.
    QVector<TTPreviewClipResult> mClipResults;

    //! Clip behind a combo entry: the combo omits the first clip when
    //! skipFirst was set, so every clip-based lookup - checks, rebuild, file
    //! name - goes through this one mapping.
    int  clipIndexOf(int comboIndex) const { return comboIndex + mClipOffset; }
    //! Combo text of a clip: the times of the cuts it joins, from the job
    //! list - cut-in of the first to cut-out of the second.
    QString clipLabel(int clipIndex) const;
    //! Tooltip of a clip's combo entry: pre-roll (before the cut-out) and
    //! post-roll (after the cut-in) the clip really plays, and the setting.
    QString prePostRollToolTip(int clipIndex) const;
    //! Set the entry tooltips of all combo entries and the combo's own
    //! tooltip (the current entry's).
    void updatePrePostRollToolTips();
    void checkBurstForCurrentCut(int clipIndex);
    void configureBurstShiftButton(bool isCutOut);
    void checkAspectForCurrentCut(int clipIndex);
    //! Tell the player which of the clip's audio streams plays the selected
    //! track, and show or hide the hint row for the clip.
    void applyAudioTrack(int clipIndex);
    //! The audio item of the preview's source, nullptr when there is none.
    const TTAVItem* sourceItem() const;
    void updateHintRowSpace();
    void setBurstMessage(const QString& message, bool resolved);
    void setAspectMessage(const QString& message, bool resolved);
    static void applyHintMessage(QLabel* label, const QString& message, bool resolved);
    //! The cut behind a preview-list index (two entries per cut) in the copy
    //! of the original list; nullopt when out of range.
    std::optional<TTCutItem> originalCutItem(int segmentIdx) const;
    void updateRealCutItem(const TTCutItem& copyItem, bool isCutOut, int oldIdx, int newIdx);
    void applyEdgeMoveToLists(const TTCutItem& copyItem, int segmentIdx, bool isCutOut, int newIdx);
    void moveCutEdge(int segmentIdx, bool isCutOut, int oldIdx, int newIdx);
    //! Pin the output channel layout for the track this preview plays, if
    //! the user asked for it. Called before every load; the clip carries the
    //! source track's codec, so the source's type decides.
    void applyOutputChannels();
    void regeneratePreviewClip(int clipIndex);
};

#endif // TTCUTPREVIEW_H
