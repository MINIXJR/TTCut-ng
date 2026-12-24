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
// TTCUTMAINWINDOW
// ----------------------------------------------------------------------------

#include <QtGui>
#include <QApplication>
#include <QPixmap>
#include <QDebug>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QTimer>
#include <QFileInfo>
#include <QThreadPool>
#include <QShortcut>
#include <QAbstractItemView>

#include "ttcutmainwindow.h"
#include "ttthemedicon.h"
#include "ttquickjumpdialog.h"
#include "ttstreampointwidget.h"
// approxAc3RangeForMarker() - marker <-> repair-item matching for the
// disabled-repair annotation in onStreamPointsLoaded().
#include "ttaudiorepairdialog.h"

#include "../common/ttexception.h"
#include "../common/ttthreadtask.h"
#include "../common/ttthreadtaskpool.h"
#include "../common/ttsettings.h"

#include "../data/ttstreampointmodel.h"
#include "../data/ttstreampoint_videoworker.h"
#include "../data/ttstreampoint_audioworker.h"
#include "../data/ttsearchtask.h"
#include "../data/ttsearchtask_blackframe.h"
#include "../data/ttsearchtask_scenechange.h"
#include "../data/ttsearchtask_logo.h"
#include "../data/ttsearchtask_aspectscan.h"
#include "../data/ttaudioanomalyscantask.h"

#include "ttcutavcutdlg.h"
#include "ttcutsettingsdlg.h"
#include "ttprogressbar.h"
#include "ttcutaboutdlg.h"
#include "ttwindowgeometry.h"

#include "../data/ttavdata.h"
#include "../data/ttavlist.h"
#include "../data/ttlogodetector.h"

// TTMPEG2Window2 is the preview window type (videoWindow(), logo ROI signal)
#include "../mpeg2window/ttmpeg2window2.h"
#include "../avstream/ttavtypes.h"
#include "../avstream/ttaudioheaderlist.h"
#include "../avstream/ttvideoindexlist.h"

#include "../ui//pixmaps/downarrow_18.xpm"
#include "../ui/pixmaps/uparrow_18.xpm"
#include "../ui/pixmaps/cancel_18.xpm"
#include "../ui/pixmaps/fileopen_24.xpm"
#include "../ui/pixmaps/filenew_16.xpm"
#include "../ui/pixmaps/fileopen_16.xpm"
#include "../ui/pixmaps/filesave_16.xpm"
#include "../ui/pixmaps/filesaveas_16.xpm"
#include "../ui/pixmaps/saveimage_16.xpm"
#include "../ui/pixmaps/settings_16.xpm"
#include "../ui/pixmaps/settings_18.xpm"
#include "../ui/pixmaps/exit_16.xpm"
#include "../ui/pixmaps/play_18.xpm"
#include "../ui/pixmaps/stop_18.xpm"
#include "../ui/pixmaps/search_18.xpm"
#include "../ui/pixmaps/preview_18.xpm"
#include "../ui/pixmaps/cutav_18.xpm"
#include "../ui/pixmaps/cutaudio_18.xpm"
#include "../ui/pixmaps/goto_18.xpm"
#include "../ui/pixmaps/note_18.xpm"
#include "../ui/pixmaps/clock_16.xpm"
#include "../ui/pixmaps/apply_18.xpm"
#include "../ui/pixmaps/addtolist_18.xpm"
#include "../ui/pixmaps/fileclose_18.xpm"
#include "../avstream/ttcommon.h"

#include <QStringList>
#include <QString>

#include <algorithm>
#include <functional>

/* /////////////////////////////////////////////////////////////////////////////
 * Application main window constructor
 */
TTCutMainWindow::TTCutMainWindow()
: QMainWindow()
{
  // Register metatype for cross-thread signal/slot
  qRegisterMetaType<QList<TTStreamPoint>>("QList<TTStreamPoint>");
  qRegisterMetaType<QList<float>>("QList<float>");

  mProjectModified = false;

  // setup Qt Designer UI
  setupUi( this );

  setupImagesAndIcons();
  setFocusPolicy(Qt::StrongFocus);

  // Message logger instance
  log = TTMessageLogger::getInstance();

  // Get the current Qt version at runtime
  log->infoMsg(__FILE__, __LINE__, QString("TTCut-Version: %1").arg(TTCut::versionString));
  log->infoMsg(__FILE__, __LINE__, QString("Qt-Version:    %1").arg(qVersion()));

  // Settings
  TTSettings::instance()->setRecentFileList(QStringList{});
  TTSettings::instance()->load();

  // Initialize navigation spinboxes from saved settings
  navigation->setThresholds(TTSettings::instance()->navBlackThreshold(), TTSettings::instance()->navSceneThreshold());

  restoreWindowGeometry();

  //AV stream controller instance
  mpAVData = new TTAVData();
  mpPreviewOriginalCutList = nullptr;

  videoFileList->setAVData(mpAVData);
  cutList->setAVData(mpAVData);

  // Stream point model and widget
  mpStreamPointModel = new TTStreamPointModel(this);
  mpStreamPointWidget = new TTStreamPointWidget(mpStreamPointModel, this);
  mpStreamPointTaskPool = new TTThreadTaskPool();
  connect(mpStreamPointTaskPool, &TTThreadTaskPool::statusReport,
          this, &TTCutMainWindow::onStatusReport);
  mStreamPointWorkersRunning = 0;
  mLogoDetector = new TTLogoDetector();

  // Add stream point widget below navigation in the Navigation GroupBox
  QGridLayout* navLayout = qobject_cast<QGridLayout*>(gbNavigation->layout());
  if (navLayout) {
    navLayout->addWidget(mpStreamPointWidget, 1, 0);
  }

  // no navigation
  navigationEnabled( false );

  // init
  mpCurrentAVDataItem     = 0;
  progressBar            = 0;
  TTSettings::instance()->setProjectFileName("");

  connectMenuSignals();
  updateRecentFileActions();
  // The recent-files menu is the canonical subscriber of the settings list
  // (comment on TTSettings::recentFilesChanged); before, insertRecentFile
  // walked every top-level widget by hand to refresh it.
  connect(TTSettings::instance(), &TTSettings::recentFilesChanged,
          this, &TTCutMainWindow::updateRecentFileActions);
  connect(mpAVData, qOverload<TTThreadTask*, int, const QString&, quint64>(&TTAVData::statusReport),
          this, &TTCutMainWindow::onStatusReport);

  mEstimatorClock.start();
  mpProgressEstimator = new TTProgressEstimator(
      &mCalibStore, [this]() { return mEstimatorClock.elapsed(); });

  connect(mpAVData, &TTAVData::operationPlanReady,
          this, [this](const QVector<TTStagePlan>& plan) {
            mpProgressEstimator->setPlan(plan);
          });

  connect(videoFileList,    &TTVideoTreeView::openFile,    this, &TTCutMainWindow::onOpenVideoFile);
  connect(audioFileList,    &TTAudioTreeView::openFile,    this, &TTCutMainWindow::onOpenAudioFile);
  connect(subtitleFileList, &TTSubtitleTreeView::openFile, this, &TTCutMainWindow::onOpenSubtitleFile);

  connectNavigationSignals();
  connectStreamPointSignals();
  connectVideoSliderSignals();
  connectFrameAndCutListSignals();
  // Navigation "Set marker" → add manual marker to stream point model
  connect(navigation,   &TTCutFrameNavigation::setMarker, this, &TTCutMainWindow::onSetStreamPointMarker);
  connect(currentFrame, &TTCurrentFrame::setMarker,       this, &TTCutMainWindow::onSetStreamPointMarker);

  connectAVDataSignals();
}

// Static pixmaps of the original TTCut plus theme icons with a Qt standard-icon fallback.
void TTCutMainWindow::setupImagesAndIcons()
{
  // images
  // --------------------------------------------------------------------------
  TTCut::imgDownArrow  = new QPixmap( downarrow_18_xpm );
  TTCut::imgUpArrow    = new QPixmap( uparrow_18_xpm );
  TTCut::imgDelete     = new QPixmap( cancel_18_xpm );
  TTCut::imgFileOpen24 = new QPixmap( fileopen_24_xpm );
  TTCut::imgFileNew    = new QPixmap( filenew_16_xpm );
  TTCut::imgFileOpen   = new QPixmap( fileopen_16_xpm );
  TTCut::imgFileSave   = new QPixmap( filesave_16_xpm );;
  TTCut::imgFileSaveAs = new QPixmap( filesaveas_16_xpm );
  TTCut::imgSaveImage  = new QPixmap( saveimage_16_xpm );
  TTCut::imgSettings   = new QPixmap( settings_16_xpm );
  TTCut::imgSettings18 = new QPixmap( settings_18_xpm );
  TTCut::imgExit       = new QPixmap( exit_16_xpm );
  TTCut::imgPlay       = new QPixmap( play_18_xpm );
  TTCut::imgStop       = new QPixmap( stop_18_xpm );
  TTCut::imgSearch     = new QPixmap( search_18_xpm );
  TTCut::imgPreview    = new QPixmap( preview_18_xpm );
  TTCut::imgCutAV      = new QPixmap( cutav_18_xpm );
  TTCut::imgCutAudio   = new QPixmap( cutaudio_18_xpm );
  TTCut::imgGoTo       = new QPixmap( goto_18_xpm );
  TTCut::imgMarker     = new QPixmap( note_18_xpm );
  TTCut::imgClock      = new QPixmap( clock_16_xpm );
  TTCut::imgApply      = new QPixmap( apply_18_xpm );
  TTCut::imgAddToList  = new QPixmap( addtolist_18_xpm );
  TTCut::imgFileClose  = new QPixmap( fileclose_18_xpm );

  // Use theme icons with Qt standard icon fallback for cross-platform support
  actionFileNew->setIcon(ttThemedIcon("document-new", QStyle::SP_FileIcon));
  actionFileOpen->setIcon(ttThemedIcon("document-open", QStyle::SP_DialogOpenButton));
  actionFileSave->setIcon(ttThemedIcon("document-save", QStyle::SP_DialogSaveButton));
  actionFileSaveAs->setIcon(ttThemedIcon("document-save-as", QStyle::SP_DialogSaveButton));
  actionExit->setIcon(ttThemedIcon("application-exit", QStyle::SP_DialogCloseButton));
  actionOpenVideo->setIcon(ttThemedIcon("video-x-generic", QStyle::SP_DriveDVDIcon));
  actionOpenAudio->setIcon(ttThemedIcon("audio-x-generic", QStyle::SP_DriveCDIcon));
  actionOpenSubtitle->setIcon(ttThemedIcon("text-x-generic", QStyle::SP_FileDialogContentsView));
  actionSaveCurrentFrame->setIcon(ttThemedIcon("image-x-generic", QStyle::SP_DesktopIcon));
  actionSettings->setIcon(ttThemedIcon("preferences-system", QStyle::SP_ComputerIcon));
  actionAbout->setIcon(ttThemedIcon("help-about", QStyle::SP_MessageBoxInformation));
}

// Restore the saved main-window geometry (clamped to its screen) or default to 80% of the screen.
void TTCutMainWindow::restoreWindowGeometry()
{
  // Restore window geometry or default to 80% of screen.
  // QSettings here is the per-window UI-state persistence — outside
  // Phase B scope (TTSettings owns app settings, not window geometry).
  QSettings geom("TTCut-ng", "TTCut-ng");
  // Both one-time upgrades run here, on the first start of this version —
  // not when some dialog happens to be opened. No-ops afterwards.
  ttMigrateGeometryBlob(geom, "MainWindow");
  ttImportStrayQuickJumpSize(geom);

  bool restored = false;
  const TTWindowGeometry saved = ttLoadWindowGeometry(geom, "MainWindow");
  if (saved.valid) {
    // Find the screen the saved window belongs to, then keep it inside that
    // screen's work area. This replaces what the old blob did with its stored
    // screen width.
    const QPoint center = saved.rect.center();
    for (QScreen* s : QGuiApplication::screens()) {
      if (!s->availableGeometry().contains(center)) continue;
      setGeometry(ttClampToArea(saved.rect, s->availableGeometry()));
      if (saved.maximized) showMaximized();
      restored = true;
      if (TTSettings::instance()->logUI())
        qDebug() << "geometry restore: stored" << saved.rect
                 << "maximized" << saved.maximized
                 << "-> geometry" << geometry()
                 << "normalGeometry" << normalGeometry();
      break;
    }
  }
  if (!restored) {
    QRect screenGeom = QGuiApplication::primaryScreen()->availableGeometry();
    int w = screenGeom.width() * 80 / 100;
    int h = screenGeom.height() * 80 / 100;
    setGeometry(
      screenGeom.x() + (screenGeom.width() - w) / 2,
      screenGeom.y() + (screenGeom.height() - h) / 2,
      w, h);
  }
}

// Main-menu actions and the recent-projects submenu.
void TTCutMainWindow::connectMenuSignals()
{
  // Signal and slot connections
  //
  // Connect signals from main menu
  // --------------------------------------------------------------------------
  connect(actionOpenVideo,         &QAction::triggered, this, &TTCutMainWindow::onOpenVideoFile);
  connect(actionOpenAudio,         &QAction::triggered, this, &TTCutMainWindow::onOpenAudioFile);
  connect(actionOpenSubtitle,      &QAction::triggered, this, &TTCutMainWindow::onOpenSubtitleFile);
  connect(actionFileNew,           &QAction::triggered, this, &TTCutMainWindow::onFileNew);
  connect(actionFileOpen,          &QAction::triggered, this, &TTCutMainWindow::onFileOpen);
  connect(actionFileSave,          &QAction::triggered, this, &TTCutMainWindow::onFileSave);
  connect(actionFileSaveAs,        &QAction::triggered, this, &TTCutMainWindow::onFileSaveAs);
  connect(actionExit,              &QAction::triggered, this, &TTCutMainWindow::onFileExit);
  connect(actionSaveCurrentFrame,  &QAction::triggered, this, &TTCutMainWindow::onActionSave);
  connect(actionSettings,          &QAction::triggered, this, &TTCutMainWindow::onActionSettings);
  connect(actionAbout,             &QAction::triggered, this, &TTCutMainWindow::onHelpAbout);
  connect(actionKeyboardShortcuts, &QAction::triggered, this, &TTCutMainWindow::onHelpKeyboardShortcuts);

  // Standard keys: Qt picks the binding of the desktop (KDE, GNOME, ...)
  actionFileNew->setShortcuts(QKeySequence::New);
  actionFileOpen->setShortcuts(QKeySequence::Open);
  actionFileSave->setShortcuts(QKeySequence::Save);
  actionFileSaveAs->setShortcuts(QKeySequence::SaveAs);
  actionExit->setShortcuts(QKeySequence::Quit);
  actionSettings->setShortcuts(QKeySequence::Preferences);
  actionKeyboardShortcuts->setShortcuts(QKeySequence::HelpContents);

  // recent files
  for (int i = 0; i < MaxRecentFiles; ++i) {
    recentFileAction[i] = new QAction(this);
    recentFileAction[i]->setVisible(false);
    menuRecentProjects->addAction(recentFileAction[i]);
    connect(recentFileAction[i], &QAction::triggered, this, &TTCutMainWindow::onFileRecent);
  }
}

// Navigation widget (frame stepping, searches, logo ROI, quick jump) to the frame widgets and this window.
void TTCutMainWindow::connectNavigationSignals()
{
  // Connect signals from navigation widget
  // --------------------------------------------------------------------------
  connect(navigation, &TTCutFrameNavigation::prevIFrame,         currentFrame, &TTCurrentFrame::onPrevIFrame);
  connect(navigation, &TTCutFrameNavigation::nextIFrame,         currentFrame, &TTCurrentFrame::onNextIFrame);
  connect(navigation, &TTCutFrameNavigation::prevPFrame,         currentFrame, &TTCurrentFrame::onPrevPFrame);
  connect(navigation, &TTCutFrameNavigation::nextPFrame,         currentFrame, &TTCurrentFrame::onNextPFrame);
  connect(navigation, &TTCutFrameNavigation::prevBFrame,         currentFrame, &TTCurrentFrame::onPrevBFrame);
  connect(navigation, &TTCutFrameNavigation::nextBFrame,         currentFrame, &TTCurrentFrame::onNextBFrame);
  connect(navigation, &TTCutFrameNavigation::setCutOut,          this, &TTCutMainWindow::onSetCutOut);
  connect(navigation, &TTCutFrameNavigation::searchBlackFrame,   this, &TTCutMainWindow::onSearchBlackFrame);
  connect(navigation, &TTCutFrameNavigation::abortBlackSearch,   this, &TTCutMainWindow::onAbortBlackSearch);
  connect(navigation, &TTCutFrameNavigation::searchSceneChange,  this, &TTCutMainWindow::onSearchSceneChange);
  connect(navigation, &TTCutFrameNavigation::abortSceneSearch,   this, &TTCutMainWindow::onAbortSceneSearch);

  connect(navigation, &TTCutFrameNavigation::selectLogoROI,  this, &TTCutMainWindow::onSelectLogoROI);
  connect(navigation, &TTCutFrameNavigation::cancelLogoROI,  this, &TTCutMainWindow::onCancelLogoROI);
  connect(navigation, &TTCutFrameNavigation::loadLogoFile,   this, &TTCutMainWindow::onLoadLogoFile);
  connect(navigation, &TTCutFrameNavigation::searchLogo,     this, &TTCutMainWindow::onSearchLogo);
  connect(navigation, &TTCutFrameNavigation::abortLogoSearch, this, &TTCutMainWindow::onAbortLogoSearch);
  connect(currentFrame->videoWindow(), &TTMPEG2Window2::logoROISelected, this, &TTCutMainWindow::onLogoROISelected);

  connect(navigation, &TTCutFrameNavigation::setCutOut, cutOutFrame, &TTCutOutFrame::onGotoCutOut);

  connect(navigation, &TTCutFrameNavigation::gotoCutIn,     currentFrame, &TTCurrentFrame::onGotoCutIn);
  connect(navigation, &TTCutFrameNavigation::gotoCutOut,    currentFrame, &TTCurrentFrame::onGotoCutOut);
  connect(navigation, &TTCutFrameNavigation::addCutRange,   this,         &TTCutMainWindow::onAppendCutEntry);
  connect(navigation, &TTCutFrameNavigation::moveNumSteps,  currentFrame, &TTCurrentFrame::onMoveNumSteps);
  connect(navigation, &TTCutFrameNavigation::moveToHome,    currentFrame, &TTCurrentFrame::onMoveToHome);
  connect(navigation, &TTCutFrameNavigation::moveToEnd,     currentFrame, &TTCurrentFrame::onMoveToEnd);
  connect(navigation, &TTCutFrameNavigation::openQuickJump, this,         &TTCutMainWindow::onQuickJump);
  connect(navigation, &TTCutFrameNavigation::shuttleBackward, currentFrame, &TTCurrentFrame::onShuttleBackward);
  connect(navigation, &TTCutFrameNavigation::shuttleStop,     currentFrame, &TTCurrentFrame::onShuttleStop);
  connect(navigation, &TTCutFrameNavigation::shuttleForward,  currentFrame, &TTCurrentFrame::onShuttleForward);

  // Space as a window shortcut, not in keyPressEvent: a focused push button
  // takes Space as its own click before keyPressEvent sees it. Text fields
  // still get it - they claim Space through ShortcutOverride.
  QShortcut* playShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
  connect(playShortcut, &QShortcut::activated, currentFrame, &TTCurrentFrame::onTogglePlayback);

  // The letter keys of the navigation must work while a list has the focus;
  // eventFilter() takes them from the item views of this window. Views of
  // popups (combo box lists) have a window of their own and are left alone.
  for (QAbstractItemView* view : findChildren<QAbstractItemView*>())
    if (view->window() == this)
      view->installEventFilter(this);
}

// Stream-point widget requests.
void TTCutMainWindow::connectStreamPointSignals()
{
  // Stream point widget signals
  connect(mpStreamPointWidget, &TTStreamPointWidget::analyzeRequested,    this, &TTCutMainWindow::onAnalyzeStreamPoints);
  connect(mpStreamPointWidget, &TTStreamPointWidget::abortRequested,      this, &TTCutMainWindow::onAbortStreamPoints);
  connect(mpStreamPointWidget, &TTStreamPointWidget::settingsRequested,   this, &TTCutMainWindow::onStreamPointSettingsRequested);
  connect(mpStreamPointWidget, &TTStreamPointWidget::jumpToFrame,         this, &TTCutMainWindow::onStreamPointJump);
  connect(mpStreamPointWidget, &TTStreamPointWidget::deleteRequested,     this, &TTCutMainWindow::onStreamPointDelete);
  connect(mpStreamPointWidget, &TTStreamPointWidget::deleteAllRequested,  this, &TTCutMainWindow::onStreamPointDeleteAll);
  connect(mpStreamPointWidget, &TTStreamPointWidget::setCutIn,            this, &TTCutMainWindow::onStreamPointSetCutIn);
  connect(mpStreamPointWidget, &TTStreamPointWidget::setCutOut,           this, &TTCutMainWindow::onStreamPointSetCutOut);
}

// Video slider with the debounced decode timer.
void TTCutMainWindow::connectVideoSliderSignals()
{
  // Connect signal from video slider
  // --------------------------------------------------------------------------
  connect(streamNavigator, &TTStreamNavigator::sliderValueChanged, this, &TTCutMainWindow::onVideoSliderChanged);
  // Debounced decode for the slider; fires 50 ms after the last movement.
  // A release must not wait for the debounce: deliver the exact frame at once.
  mpSliderDebounce = new QTimer(this);
  mpSliderDebounce->setSingleShot(true);
  mpSliderDebounce->setInterval(50);
  connect(mpSliderDebounce, &QTimer::timeout, this, &TTCutMainWindow::onSliderDecodeTimer);
  connect(streamNavigator->slider(), &QAbstractSlider::sliderReleased,
          this, &TTCutMainWindow::onSliderDecodeTimer);
  streamNavigator->slider()->installEventFilter(this);
}

// Cut-out frame, current frame and cut-list widgets.
void TTCutMainWindow::connectFrameAndCutListSignals()
{
  // Connect signals from cut-out frame widget
  // --------------------------------------------------------------------------
  connect(cutOutFrame, &TTCutOutFrame::searchEqualFrame, mpAVData, &TTAVData::onDoFrameSearch);

  // Connect signals from current frame widget
  // --------------------------------------------------------------------------
  connect(currentFrame, &TTCurrentFrame::newFramePosition, this,     &TTCutMainWindow::onNewFramePos);
  connect(currentFrame, &TTCurrentFrame::newFramePosition, mpAVData, &TTAVData::onCurrentFramePositionChanged);
  // "Set marker" button now handled via navigation signal → onSetMarker adds to model

  // Connect signals from cut list widget
  // --------------------------------------------------------------------------
  connect(cutList, &TTCutTreeView::selectionChanged, this,            &TTCutMainWindow::onCutSelectionChanged);
  connect(cutList, &TTCutTreeView::entryEdit,        navigation,      &TTCutFrameNavigation::onEditCut);
  connect(cutList, &TTCutTreeView::gotoCutIn,        currentFrame,    qOverload<int>(&TTCurrentFrame::onGotoFrame));
  connect(cutList, &TTCutTreeView::gotoCutOut,       currentFrame,    qOverload<int>(&TTCurrentFrame::onGotoFrame));
  connect(cutList, &TTCutTreeView::refreshDisplay,   streamNavigator, &TTStreamNavigator::onRefreshDisplay);
  connect(cutList, &TTCutTreeView::previewCut,       this,            &TTCutMainWindow::onCutPreview);
  connect(cutList, &TTCutTreeView::audioVideoCut,    this,            &TTCutMainWindow::onAudioVideoCut);
  connect(cutList, &TTCutTreeView::itemUpdated,      cutOutFrame,     &TTCutOutFrame::onCutOutChanged);
}

// TTAVData notifications, and the dirty tracking that sets mProjectModified
// (TTAVData changes and edits in the audio and subtitle lists).
void TTCutMainWindow::connectAVDataSignals()
{
  connect(mpAVData, &TTAVData::currentAVItemChanged, this, &TTCutMainWindow::onAVItemChanged);
  connect(mpAVData, &TTAVData::avDataReloaded,       this, &TTCutMainWindow::onAVDataReloaded);
  connect(mpAVData, &TTAVData::foundEqualFrame,      currentFrame, qOverload<int>(&TTCurrentFrame::onGotoFrame));
  connect(mpAVData, &TTAVData::streamPointsLoaded,
          this, &TTCutMainWindow::onStreamPointsLoaded);
  connect(mpAVData, &TTAVData::vdrMarkersLoaded,
          this, &TTCutMainWindow::onPointsDetected);
  connect(mpAVData, &TTAVData::logoDataLoaded,
          this, &TTCutMainWindow::onLogoDataLoaded);

  // Dirty tracking: set mProjectModified on any data change
  connect(mpAVData, &TTAVData::cutItemAppended,    this, &TTCutMainWindow::onProjectModified);
  connect(mpAVData, &TTAVData::cutItemRemoved,     this, &TTCutMainWindow::onProjectModified);
  connect(mpAVData, &TTAVData::cutItemUpdated,     this, &TTCutMainWindow::onProjectModified);
  connect(mpAVData, &TTAVData::cutOrderUpdated,    this, &TTCutMainWindow::onProjectModified);
  connect(mpAVData, &TTAVData::avItemAppended,     this, &TTCutMainWindow::onProjectModified);
  connect(mpAVData, &TTAVData::avItemRemoved,      this, &TTCutMainWindow::onProjectModified);

  // Track edits, moves and removals are stored in the project file too. The
  // views emit these only for user input: each widget gets its value before
  // it is connected.
  for (TTTrackTreeView* view : {static_cast<TTTrackTreeView*>(audioFileList),
                                static_cast<TTTrackTreeView*>(subtitleFileList)}) {
    connect(view, &TTTrackTreeView::swapItems,       this, &TTCutMainWindow::onProjectModified);
    connect(view, &TTTrackTreeView::removeItem,      this, &TTCutMainWindow::onProjectModified);
    connect(view, &TTTrackTreeView::delayChanged,    this, &TTCutMainWindow::onProjectModified);
    connect(view, &TTTrackTreeView::languageChanged, this, &TTCutMainWindow::onProjectModified);
    connect(view, &TTTrackTreeView::nameChanged,     this, &TTCutMainWindow::onProjectModified);
    connect(view, &TTTrackTreeView::flagChanged,     this, &TTCutMainWindow::onProjectModified);
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Destructor
 */
TTCutMainWindow::~TTCutMainWindow()
{
  delete mpAVData;
  mpAVData = nullptr;
  delete mLogoDetector;
  mLogoDetector = nullptr;
  delete mpProgressEstimator;
  mpProgressEstimator = nullptr;
}

/* /////////////////////////////////////////////////////////////////////////////
 * Signals from the application menu
 */
void TTCutMainWindow::keyPressEvent(QKeyEvent* e)
{
  navigation->keyPressEvent(e);
}

/* //////////////////////////////////////////////////////////////////////////////
 * show video file open dialog
 */
void TTCutMainWindow::onOpenVideoFile()
{
  const QString fn = pickFileAndRememberDir(tr("Open video file"),
      tr("All Video ES (*.m2v *.mpv *.264 *.h264 *.265 *.h265 *.hevc);;"
         "MPEG-2 Video (*.m2v *.mpv);;"
         "H.264/AVC (*.264 *.h264);;"
         "H.265/HEVC (*.265 *.h265 *.hevc);;"
         "All Files (*)"));
  if (fn.isEmpty()) return;
  onReadVideoStream(fn);
}

QString TTCutMainWindow::pickFileAndRememberDir(const QString& title, const QString& filter)
{
  const QString fn = QFileDialog::getOpenFileName(this, title, TTSettings::instance()->lastDirPath(), filter);
  if (!fn.isEmpty())
    TTSettings::instance()->setLastDirPath(QFileInfo(fn).absolutePath());
  return fn;
}

/* //////////////////////////////////////////////////////////////////////////////
 * show audio file open dialog
 */
void TTCutMainWindow::onOpenAudioFile()
{
  if (mpAVData->avCount() == 0) return;

  // Only what TTAudioType can read: AAC, E-AC3 and DTS were offered too and
  // then refused as "Unsupported audio type" (audit run 11, H2).
  QStringList patterns;
  for (const QString& suffix : TTAVTypes::readableAudioSuffixes())
    patterns << "*." + suffix;
  const QString fn = pickFileAndRememberDir(tr("Open audio file"),
      tr("Audio Files (%1);;All Files (*)").arg(patterns.join(' ')));
  if (fn.isEmpty()) return;
  onReadAudioStream(fn);
}

/* //////////////////////////////////////////////////////////////////////////////
 * show subtitle file open dialog
 */
void TTCutMainWindow::onOpenSubtitleFile()
{
  if (mpAVData->avCount() == 0) return;

  const QString fn = pickFileAndRememberDir(tr("Open subtitle file"), "Subtitle (*.srt)");
  if (fn.isEmpty()) return;
  onReadSubtitleStream(fn);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "File new" action
 */
void TTCutMainWindow::onFileNew()
{
  if (mpAVData->avCount() == 0) return;

  // Warn user only if there are unsaved changes
  if (mProjectModified) {
    QMessageBox::StandardButton reply = QMessageBox::question(this,
        tr("New Project"),
        tr("Close current project and start a new one?\nUnsaved changes will be lost."),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (reply != QMessageBox::Yes) return;
  }

  closeProject();
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "File open" action
 */
void TTCutMainWindow::onFileOpen()
{
  QString fn = QFileDialog::getOpenFileName(this,
      tr("Open project-file"),
      TTSettings::instance()->lastDirPath(),
      "TTCut Project (*.ttcut);;Legacy Project (*.prj)");

  if (!fn.isEmpty()) {
    openProjectFile(fn);
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "File save" action
 */
QString TTCutMainWindow::askProjectFileName(const QString& title)
{
  const QString prjName = ttChangeFileExt(mpCurrentAVDataItem->videoStream()->fileName(), "ttcut");
  const QFileInfo prjFileInfo(QDir(TTSettings::instance()->lastDirPath()), prjName);

  return QFileDialog::getSaveFileName(this, title,
      prjFileInfo.absoluteFilePath(),
      "TTCut Project (*.ttcut)");
}

bool TTCutMainWindow::onFileSave()
{
  if (mpAVData->avCount() == 0) return false;

  // No save target yet (never saved, or a project that was only opened - the
  // open path deliberately leaves projectFileName empty, see the comment on
  // mProjectDisplayName): ask for one.
  if (TTSettings::instance()->projectFileName().isEmpty())
  {
    const QString chosen = askProjectFileName(tr("Save project-file"));
    if (chosen.isEmpty()) return false;
    TTSettings::instance()->setProjectFileName(chosen);
  }

  // append project file extension
  if (QFileInfo(TTSettings::instance()->projectFileName()).suffix().isEmpty())
    TTSettings::instance()->setProjectFileName(TTSettings::instance()->projectFileName() + ".ttcut");

  // Built from the name WITH its extension: writeProjectFile writes where
  // this points. Built before the append, a name typed without extension
  // went to disk as typed while projectFileName said ".ttcut", and the next
  // save wrote a second file (gate save_suffix).
  const QFileInfo fInfo(TTSettings::instance()->projectFileName());

  try
  {
    TTLogoProjectData logoData;
    if (mLogoDetector->hasProfile()) {
      logoData.valid = true;
      if (mLogoDetector->isFromMarkadLogo()) {
        logoData.isMarkad = true;
        logoData.markadPath = mLogoDetector->markadLogoPath();
      } else {
        logoData.isMarkad = false;
        logoData.roi = mLogoDetector->roi();
      }
    }
    mpAVData->writeProjectFile(fInfo, mpStreamPointModel->points(), logoData);
  }
  catch (const TTException& ex)
  {
    log->errorMsg(__FILE__, __LINE__, tr("error save project file: %1").arg(TTSettings::instance()->projectFileName()));
    return false;
  }

  mProjectDisplayName =
      QFileInfo(TTSettings::instance()->projectFileName()).completeBaseName();
  setProjectModified(false);   // also refreshes the window title
  return true;
}


/* /////////////////////////////////////////////////////////////////////////////
 * Menu "File save as" action
 */
void TTCutMainWindow::onFileSaveAs()
{
  if (mpAVData->avCount() == 0) return;

  // The dialog result becomes the save target only when it is a real name:
  // the former code assigned it unconditionally, so cancelling Save as threw
  // away the save target of a project that had one (code-audit run 5, C2).
  const QString chosen = askProjectFileName(tr("Save project-file as"));
  if (chosen.isEmpty()) return;

  TTSettings::instance()->setProjectFileName(chosen);
  TTSettings::instance()->setLastDirPath(QFileInfo(chosen).absolutePath());

  onFileSave();
}


/* /////////////////////////////////////////////////////////////////////////////
 * Menu "Recent files..." action
 */
void TTCutMainWindow::onFileRecent()
{
  QAction* action = qobject_cast<QAction*>(sender());

  if (action)
    openProjectFile(action->data().toString());
}


/* /////////////////////////////////////////////////////////////////////////////
 * Menu "Exit" action
 */
void TTCutMainWindow::onFileExit()
{
  // Only close(). closeEvent() may refuse (Cancel in the unsaved-changes
  // dialog, or a "Save" that wrote nothing), and the application then has to
  // stay - the former unconditional qApp->quit() here ended it anyway, so
  // Cancel closed the application it was meant to keep open (code-audit
  // run 5, finding C3). When the window really closes, Qt's
  // quitOnLastWindowClosed and main()'s lastWindowClosed connection end the
  // application, exactly as they do for the window's own close button.
  close();
}

/* /////////////////////////////////////////////////////////////////////////////
 * React to the application window close event
 * - save settings
 * - ask for saving changes
 * - close the project
 */
void TTCutMainWindow::closeEvent(QCloseEvent* event)
{
  // Window geometry persistence — outside Phase B scope (TTSettings owns
  // app settings, not per-window UI state). normalGeometry() is the
  // un-maximised rectangle, so a maximised window still records a sensible
  // size to come back to.
  QSettings geom("TTCut-ng", "TTCut-ng");
  if (TTSettings::instance()->logUI())
    qDebug() << "geometry save: geometry" << geometry()
             << "normalGeometry" << normalGeometry()
             << "maximized" << isMaximized()
             << "minimumSize" << minimumSize();
  ttSaveWindowGeometry(geom, "MainWindow", normalGeometry(), isMaximized());

  TTSettings::instance()->save();

  if (mProjectModified) {
    QMessageBox::StandardButton reply = QMessageBox::question(this,
        tr("Exit"),
        tr("Save changes before closing?"),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (reply == QMessageBox::Cancel) {
      event->ignore();
      return;
    }
    if (reply == QMessageBox::Save && !onFileSave()) {
      // Nothing was written - the file dialog was cancelled or the write
      // failed (the error goes to the log). Closing now would drop the
      // changes the user just asked to save.
      event->ignore();
      return;
    }
  }

  closeProject();

  // Don't delete mpAVData here — the destructor handles cleanup.
  // Doing it twice (closeEvent then ~TTCutMainWindow) is a double-free.

  event->accept();
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "Save current frame" action
 */
void TTCutMainWindow::onActionSave()
{
  currentFrame->saveCurrentFrame();
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "Settings" action
 */
void TTCutMainWindow::onActionSettings()
{
  openSettingsDialog(-1);
}

/* /////////////////////////////////////////////////////////////////////////////
 * The settings button in the stream point panel
 */
void TTCutMainWindow::onStreamPointSettingsRequested()
{
  // 7 = "Stream Points", the eighth category added in TTSettingsDialog's
  // constructor. The dialog owns that order; this is the one place that has
  // to follow it.
  openSettingsDialog(7);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Settings dialog, optionally opened on a given sidebar category
 */
void TTCutMainWindow::openSettingsDialog(int category)
{
  TTCutSettingsDlg* settingsDlg = new TTCutSettingsDlg( this );
  if (category >= 0) {
    if (QListWidget* cats = settingsDlg->findChild<QListWidget*>("categoryList")) {
      if (category < cats->count()) cats->setCurrentRow(category);
    }
  }
  // The pages write TTSettings only in their saveTabData(), which accept()
  // runs; after Cancel nothing has changed and nothing is saved.
  if (settingsDlg->exec() == QDialog::Accepted) {
    TTSettings::instance()->applyLogSettings();
    TTSettings::instance()->save();

    // Burst filter setting may have changed - re-evaluate the hint column
    // (burst warnings and AC3 format-change hints share it)
    cutList->refreshHintIcons();
  }

  delete settingsDlg;
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "About" action
 */
void TTCutMainWindow::onHelpAbout()
{
  TTCutAboutDlg about(this);
  about.exec();
}

/* /////////////////////////////////////////////////////////////////////////////
 * Menu "Keyboard Shortcuts" action
 */
void TTCutMainWindow::onHelpKeyboardShortcuts()
{
  // Key names come from QKeySequence, so they follow the desktop and the Qt
  // translation (Strg, Umschalt, Leertaste); the menu rows read the bound
  // shortcut from the action itself and cannot drift from it.
  auto key = [](QKeyCombination combination) {
    return QKeySequence(combination).toString(QKeySequence::NativeText).toHtmlEscaped();
  };
  auto pair = [&key](QKeyCombination first, QKeyCombination second) {
    return key(first) + " / " + key(second);
  };
  // A modifier on its own, for the rows that combine it with a mouse action
  auto modifier = [](Qt::KeyboardModifier mod) {
    const QString withKey = QKeySequence(mod | Qt::Key_A).toString(QKeySequence::NativeText);
    return withKey.left(withKey.lastIndexOf('+')).toHtmlEscaped();
  };
  QString shortcuts;
  auto section = [&shortcuts](const QString& title) {
    if (!shortcuts.isEmpty()) shortcuts += "</table>";
    shortcuts += "<h3>" + title.toHtmlEscaped() + "</h3><table>";
  };
  auto row = [&shortcuts](const QString& keys, const QString& what) {
    shortcuts += "<tr><td><b>" + keys + "</b></td><td>" + what.toHtmlEscaped() + "</td></tr>";
  };
  auto actionRow = [&row](const QAction* action) {
    QString what = action->text().remove('&');
    if (what.endsWith("...")) what.chop(3);
    row(action->shortcut().toString(QKeySequence::NativeText).toHtmlEscaped(), what);
  };
  const TTSettings* settings = TTSettings::instance();

  section(tr("File and program"));
  for (const QAction* action : {actionFileNew, actionFileOpen, actionFileSave, actionFileSaveAs,
                                actionSettings, actionKeyboardShortcuts, actionExit})
    if (!action->shortcut().isEmpty()) actionRow(action);
  row(modifier(Qt::AltModifier) + tr("+underlined letter"), tr("Open a menu"));

  section(tr("Playback"));
  row(key(Qt::Key_Space), tr("Start / stop playback"));
  row(key(Qt::Key_L), tr("Start playback, while playing: faster"));
  row(key(Qt::Key_J), tr("Slower while playing, down to reverse"));
  row(key(Qt::Key_K), tr("Stop playback"));

  section(tr("Navigation"));
  row(pair(Qt::Key_Left, Qt::Key_Right), tr("Previous / next frame"));
  row(pair(Qt::CTRL | Qt::Key_Left, Qt::CTRL | Qt::Key_Right), tr("Jump %1 frames").arg(settings->stepPlusCtrl()));
  row(pair(Qt::SHIFT | Qt::Key_Left, Qt::SHIFT | Qt::Key_Right), tr("Jump %1 frames").arg(settings->stepPlusShift()));
  row(pair(Qt::ALT | Qt::Key_Left, Qt::ALT | Qt::Key_Right), tr("Jump %1 frames").arg(settings->stepPlusAlt()));
  row(pair(Qt::Key_PageUp, Qt::Key_PageDown), tr("Jump %1 frames").arg(settings->stepPgUpDown()));
  row(pair(Qt::Key_Home, Qt::Key_G), tr("Go to first frame"));
  row(pair(Qt::Key_End, Qt::SHIFT | Qt::Key_G), tr("Go to last frame"));
  row(key(Qt::CTRL | Qt::Key_G), tr("Time warp: keyframe thumbnails, a click jumps to the frame"));

  section(tr("Frame Types"));
  row(pair(Qt::Key_I, Qt::CTRL | Qt::Key_I), tr("Next / previous I-frame"));
  row(pair(Qt::Key_P, Qt::CTRL | Qt::Key_P), tr("Next / previous P- or I-frame"));
  row(pair(Qt::Key_B, Qt::CTRL | Qt::Key_B), tr("Next / previous frame (B, P, or I)"));
  row(pair(Qt::Key_F, Qt::CTRL | Qt::Key_F), tr("Next / previous frame (same as B)"));

  section(tr("Cutting"));
  row(key(Qt::Key_BracketLeft), tr("Set cut-in point"));
  row(key(Qt::Key_BracketRight), tr("Set cut-out point"));
  row(key(Qt::Key_Delete), tr("Delete the selected cut (in the cut list)"));

  section(tr("Mouse"));
  row(tr("Mouse wheel"), tr("Navigate frames"));
  row(modifier(Qt::ControlModifier) + tr("+Wheel"), tr("Navigate faster"));
  shortcuts += "</table>";

  QMessageBox msgBox(this);
  msgBox.setWindowTitle(tr("Keyboard Shortcuts"));
  msgBox.setTextFormat(Qt::RichText);
  msgBox.setText(shortcuts);
  msgBox.setIcon(QMessageBox::Information);
  msgBox.exec();
}

/* /////////////////////////////////////////////////////////////////////////////
 * Signals from the video info widget
 */

/* /////////////////////////////////////////////////////////////////////////////
 * Signal from open video action
 */
void TTCutMainWindow::onReadVideoStream(const QString& fName)
{
  // Fresh video open (no existing AV-item): clear the output filename so
  // the Cut dialog derives a fresh default from the current video.
  // If an AV-item already exists (multi-video project or project-loaded
  // session), keep the current name so project-defined custom names are
  // preserved.
  if (mpAVData->avCount() == 0) {
    TTSettings::instance()->setCutVideoName("");
  }
  mpAVData->openAVStreams(fName);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Signals from the audio list view widget
 */

/* /////////////////////////////////////////////////////////////////////////////
 * Signal from open audio action
 */
void TTCutMainWindow::onReadAudioStream(QString fName)
{
  QFileInfo fInfo(fName);
  // The open runs on the pool: the new track is not in the list yet, so the
  // length check waits for onAudioItemAppended. Checking here compared the
  // previous last track instead (audit run 8, track-management.md H4).
  mPendingLengthCheckFile = fInfo.absoluteFilePath();
  mpAVData->doOpenAudioStream(mpCurrentAVDataItem, fInfo.absoluteFilePath());
}

/* /////////////////////////////////////////////////////////////////////////////
 * onAudioItemAppended
 * An audio track reached the current item; if it is the file opened by hand,
 * check its length against the video.
 */
void TTCutMainWindow::onAudioItemAppended(const TTAudioItem& item)
{
  if (mPendingLengthCheckFile.isEmpty()) return;
  TTAudioStream* audio = item.getAudioStream();
  if (audio == 0 || audio->filePath() != mPendingLengthCheckFile) return;

  mPendingLengthCheckFile.clear();
  warnIfLengthMismatch(audio);
}

void TTCutMainWindow::warnIfLengthMismatch(TTAudioStream* audio)
{
  if (mpCurrentAVDataItem == 0 || mpCurrentAVDataItem->videoStream() == 0) return;

  TTVideoStream* video = mpCurrentAVDataItem->videoStream();
  QTime videoLen = video->streamLengthTime();
  QTime audioLen = audio->streamLengthTime();

  // Calculate difference in milliseconds
  int videoMs = videoLen.hour() * 3600000 + videoLen.minute() * 60000 +
                videoLen.second() * 1000 + videoLen.msec();
  int audioMs = audioLen.hour() * 3600000 + audioLen.minute() * 60000 +
                audioLen.second() * 1000 + audioLen.msec();
  int diffMs = qAbs(videoMs - audioMs);

  // Warn if difference is more than 1 second
  if (diffMs > 1000) {
    QString msg = tr("Audio and video length differ by %1 seconds.\n\n"
                     "Video: %2\nAudio: %3\n\n"
                     "This may cause A/V sync issues.")
                  .arg(diffMs / 1000.0, 0, 'f', 1)
                  .arg(videoLen.toString("hh:mm:ss.zzz"))
                  .arg(audioLen.toString("hh:mm:ss.zzz"));
    QMessageBox::warning(this, tr("Length Mismatch"), msg);
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Signal from open subtitle action
 */
void TTCutMainWindow::onReadSubtitleStream(QString fName)
{
  mpAVData->doOpenSubtitleStream(mpCurrentAVDataItem, QFileInfo(fName).absoluteFilePath());
}

void TTCutMainWindow::onAppendCutEntry(int cutIn, int cutOut)
{
  if (mpAVData->avCount() == 0) return;

  try
  {
  mpAVData->appendCutEntry(mpCurrentAVDataItem, cutIn, cutOut);
  }
  catch (const TTInvalidOperationException& ex)
  {
  	QMessageBox msgBox;
  	msgBox.setText(ex.getMessage());
  	msgBox.exec();
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Video slider position changed signal
 */
void TTCutMainWindow::onVideoSliderChanged(int sPos)
{
  if (mpAVData->avCount() == 0) return;

  // Record the newest position and let the debounce timer decode it. The
  // decode is synchronous in this thread and costs up to seconds per call on
  // UHD material (measured: H.264 1080p 70 ms, HEVC 4K 0.6 s, UHD 2.6 s per
  // event); decoding every valueChanged of a drag multiplied that by the
  // event count and froze the window. Stale intermediate positions are now
  // simply never decoded.
  //
  // While the handle is held the timer paces instead of debouncing: it is
  // started only when it is not already running. Restarting it on every
  // move meant a continuous drag never reached 50 ms of rest and showed no
  // picture at all until the hand stopped (measured 2026-10-17,
  // test_slider_latency: 0 pictures in a 3 s drag). Now the newest position
  // is shown every 50 ms plus one keyframe decode, and the event loop gets
  // those 50 ms for mouse moves and repaints. The same for a mouse held in
  // the groove (sliderHeld()): its repeated page steps restarted the timer
  // every 50 ms as well (2 pictures in a 3 s hold on Tux H.264).
  mPendingSliderPos = sPos;
  if (mSliderMousePressed) ++mSliderPressSteps;
  if (!sliderHeld() || !mpSliderDebounce->isActive())
    mpSliderDebounce->start();
}

bool TTCutMainWindow::sliderHeld() const
{
  // The first change after a press into the groove is the click itself; it
  // keeps the exact decode of a single click. Only the repeats that follow
  // while the button stays down count as holding.
  return streamNavigator->slider()->isSliderDown()
      || (mSliderMousePressed && mSliderPressSteps > 1);
}

bool TTCutMainWindow::eventFilter(QObject* watched, QEvent* event)
{
  // An item view would use I/P/B/F, J/K/L, G and [ ] for its type-ahead
  // search; they go to the frame navigation instead. Other letters still
  // search the list. Inline editors are widgets of their own and get their
  // keys directly, so typing into them is not affected.
  if (event->type() == QEvent::KeyPress && qobject_cast<QAbstractItemView*>(watched)) {
    auto* keyEvent = static_cast<QKeyEvent*>(event);
    if (TTCutFrameNavigation::isLetterKey(keyEvent->key())) {
      navigation->keyPressEvent(keyEvent);
      return true;
    }
  }

  if (watched == streamNavigator->slider()) {
    if (event->type() == QEvent::MouseButtonPress) {
      mSliderMousePressed = true;
      mSliderPressSteps   = 0;
    } else if (event->type() == QEvent::MouseButtonRelease && mSliderMousePressed) {
      const bool repeated = mSliderPressSteps > 1;
      mSliderMousePressed = false;
      mSliderPressSteps   = 0;
      // A released handle gets sliderReleased (connected above). A groove
      // hold does not: decode the position that is still pending, the way
      // a handle release does. The filter runs before the slider sees the
      // release, so a held handle still reads isSliderDown() here.
      if (repeated && !streamNavigator->slider()->isSliderDown())
        onSliderDecodeTimer();
    }
  }
  return QMainWindow::eventFilter(watched, event);
}

void TTCutMainWindow::onSliderDecodeTimer()
{
  if (mpAVData->avCount() == 0) return;
  const int sPos = mPendingSliderPos;
  if (sPos < 0) return;
  mPendingSliderPos = -1;

  // While the slider is held (handle or groove, sliderHeld()), show the
  // nearest keyframe without the DPB prefill - fast enough to track the
  // drag. The exact frame (full prefill, identical to every other decoder
  // instance, WYSIWYG for cuts) follows from the release-driven call, where
  // the slider no longer counts as held.
  if (sliderHeld()) {
    // A groove hold steps relative to the slider value, and the preview
    // snaps that value back to the keyframe at/before its target. With a
    // page step shorter than the GOP every forward step snapped back to the
    // same keyframe and the hold stood still (UHD Designermode: GOP ~49,
    // page step 40, measured 2026-10-17). Forward, aim at the I-frame
    // at/after the target instead - the one the fast-slider path goes to.
    int target = sPos;
    TTVideoStream* vs = mpCurrentAVDataItem ? mpCurrentAVDataItem->videoStream() : nullptr;
    if (!streamNavigator->slider()->isSliderDown() && vs && vs->indexList()
        && sPos > vs->currentIndex()) {
      const int next = vs->indexList()->iFrameForward(sPos);
      if (next >= 0) target = next;
    }
    currentFrame->onGotoFramePreview(target);
  } else if (TTSettings::instance()->fastSlider()) {
    // The I-frame at/after the value (the last one behind it), shown by the
    // fast keyframe decode: an I-frame needs no DPB prefill and comes out
    // pixel-identical (test_keyframe_preview_identity), while the exact path
    // took 1.07 s on UHD with the window frozen (measured 2026-10-18).
    TTVideoStream* vs = mpCurrentAVDataItem ? mpCurrentAVDataItem->videoStream() : nullptr;
    const int key = (vs && vs->indexList()) ? vs->indexList()->iFrameForward(sPos) : -1;
    if (key >= 0)
      currentFrame->onGotoFramePreview(key);
    else
      currentFrame->onGotoFrame(sPos, 1);
  } else {
    currentFrame->onGotoFrame(sPos, 0);
  }

  navigation->checkCutPosition(mpCurrentAVDataItem);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Signals from the current frame widget
 */

/* /////////////////////////////////////////////////////////////////////////////
 * New current frame position
 */
void TTCutMainWindow::onNewFramePos(int newPos)
{
  streamNavigator->slider()->blockSignals(true);
  streamNavigator->slider()->setValue( newPos );
  streamNavigator->slider()->blockSignals(false);
  navigation->checkCutPosition(mpCurrentAVDataItem, newPos);
}

void TTCutMainWindow::onSetStreamPointMarker()
{
  if (!mpCurrentAVDataItem) return;
  TTVideoStream* vs = mpCurrentAVDataItem->videoStream();
  if (!vs) return;

  int pos = vs->currentIndex();
  TTStreamPoint pt(pos, StreamPointType::ManualMarker,
    tr("Marker (manual)"));
  mpStreamPointModel->addPoint(pt);
}

void TTCutMainWindow::onAnalyzeStreamPoints()
{
  if (!mpCurrentAVDataItem) {
    QMessageBox::information(this, tr("Stream Points"),
      tr("No video stream loaded."));
    return;
  }

  TTVideoStream* vs = mpCurrentAVDataItem->videoStream();
  if (!vs) return;

  // Guard against re-entrancy while stream-point workers are already running
  // on mpStreamPointTaskPool (shared with the automatic audio-anomaly scan,
  // see maybeStartAutoAnomalyScan()). The normal GUI path cannot hit this:
  // TTStreamPointWidget shows an "Abort" button instead of re-emitting
  // analyzeRequested() while a scan is in flight. runScreenshotMode() calls
  // this method directly, though, and can land here while an auto scan
  // triggered right after the video finished loading is still running -
  // blindly zeroing mStreamPointWorkersRunning below would then leave that
  // scan's workers orphaned (their onAnalysisWorkerFinished() decrements
  // past zero) and report "analysis finished" before it actually is. See R2
  // in .superpowers/sdd/2026-08-19-audio-anomaly-repair/.
  if (mStreamPointWorkersRunning > 0) return;

  // Clear previous auto-detected points
  mpStreamPointModel->clearAutoDetected();

  mStreamPointWorkersRunning = 0;
  mStreamPointAnalysisAborted = false;
  mSkippedAnalysisNotes.clear();

  TTVideoHeaderList* videoHeaders = vs->headerList();
  TTVideoIndexList*  videoIndex   = vs->indexList();

  // Header-based aspect detection reads MPEG-2 sequence headers; only MPEG-2
  // streams have a header list at all.
  const bool haveHeaders = (videoHeaders && videoHeaders->size() > 0);
  if (TTSettings::instance()->spDetectAspectChange() && !haveHeaders) {
    // Enabled but unbuildable. Saying so here is the whole point: the worker
    // carries a "not an MPEG-2 stream - skipped" line, but it is unreachable
    // twice over - it is never constructed without a header list, and
    // detectAspectChanges() returns on the empty list before it reaches that
    // line. Without this note the detail area stays silent, and silence reads
    // as "found nothing", which is the very ambiguity this area exists to
    // remove.
    mSkippedAnalysisNotes << tr("Aspect ratio (sequence headers): stream has no "
                                "sequence headers (not MPEG-2) - skipped");
  }
  if (TTSettings::instance()->spDetectAspectChange() && haveHeaders) {
    // videoIndex is display-sorted (TTOpenVideoTask sorts right after building
    // it); the worker needs it to report markers in navigation positions.
    TTStreamPointVideoWorker* videoWorker = new TTStreamPointVideoWorker(
      vs->streamType(), videoHeaders, videoIndex, vs->frameRate());

    startDetectorTask(videoWorker);
  }

  // Pillarbox detection decodes I-frames; it needs the index list, which every
  // codec has. The frame index comes from the preview wrapper, so the scan does
  // not re-scan the file (and, for H.26x, has a valid index at all).
  const bool haveIndex = (videoIndex && videoIndex->count() > 0);
  if (TTSettings::instance()->spDetectPillarbox() && !haveIndex) {
    mSkippedAnalysisNotes << tr("Pillarbox detection: the stream has no frame "
                                "index - skipped");
  }
  if (TTSettings::instance()->spDetectPillarbox() && haveIndex) {
    TTFrameIndexBundle preBuiltIndex;
    if (const TTFFmpegWrapper* preview = currentFrame->videoWindow()->ffmpegWrapper())
      preBuiltIndex = preview->frameIndexBundle();

    TTAspectScanTask* aspectTask = new TTAspectScanTask(
      vs->filePath(), vs->streamType(), videoIndex, videoHeaders,
      vs->frameCount(), vs->frameRate(),
      TTSettings::instance()->spPillarboxThreshold(),
      TTSettings::instance()->spPillarboxSampleSeconds(),
      preBuiltIndex);

    startDetectorTask(aspectTask);
  }

  // AC3 5.1 anomaly scan (audio-anomaly-repair, Task 6): background scan for
  // CRC-valid but structurally defective center+LFE bursts. AC3-only (the
  // LFE-island rule needs it); only runs when an AC3 track is loaded.
  // Normally this scan has already run automatically right after the streams
  // finished loading (maybeStartAutoAnomalyScan()); running it here again is
  // deliberate - an explicit analysis clears the auto-detected markers first,
  // so the anomaly markers have to be produced again with it.
  if (TTSettings::instance()->audioAnomalyScanEnabled()) {
    if (!startAudioAnomalyScan())
      mSkippedAnalysisNotes << tr("Audio anomaly scan: no AC3 track loaded - skipped");
  }

  // Audio worker (silence, audio format changes)
  if (TTSettings::instance()->spDetectSilence() || TTSettings::instance()->spDetectAudioChange()) {
    // Use first audio stream if available
    TTAudioStream* audio = nullptr;
    TTAudioHeaderList* audioHeaders = nullptr;
    if (mpCurrentAVDataItem->audioCount() > 0) {
      audio = mpCurrentAVDataItem->audioStreamAt(0);
      if (audio) {
        audioHeaders = audio->headerList();
      }
    }

    if (audio) {
      TTStreamPointAudioWorker* audioWorker = new TTStreamPointAudioWorker(
        audio->filePath(),
        vs->frameRate(),
        TTSettings::instance()->spDetectSilence(), TTSettings::instance()->spSilenceThresholdDb(), TTSettings::instance()->spSilenceMinDuration(),
        TTSettings::instance()->spDetectAudioChange(), audioHeaders,
        mpAVData->extraFrameIndices());

      startDetectorTask(audioWorker);
    } else {
      mSkippedAnalysisNotes << tr("Audio analysis (silence, format changes): no "
                                  "audio track loaded - skipped");
    }
  }

  if (mStreamPointWorkersRunning > 0) {
    mpStreamPointWidget->setAnalysisRunning(true);
  } else if (!mSkippedAnalysisNotes.isEmpty()) {
    // Methods ARE enabled - they just cannot run on this material. Saying
    // "no detection methods enabled" here sent the user to the settings tab
    // to look for a checkbox that was already ticked.
    //
    // Logged as well, for the same reason as in onStatusReport(): with no
    // worker there is no progress dialog and no details area, so the dialog
    // below is the only trace - and it is gone the moment it is dismissed.
    for (const QString& note : mSkippedAnalysisNotes)
      TTMessageLogger::getInstance()->infoMsg(__FILE__, __LINE__, note);
    QMessageBox::information(this, tr("Stream Points"),
      tr("No analysis could be run on this stream:\n\n%1")
          .arg(mSkippedAnalysisNotes.join("\n")));
    mSkippedAnalysisNotes.clear();
  } else {
    QMessageBox::information(this, tr("Stream Points"),
      tr("No detection methods enabled. Check Settings tab."));
  }
}

/*!
 * Dispatch the AC3 anomaly scan for the current AV item onto the stream-point
 * task pool. Returns false (and starts nothing) when there is no AC3 track to
 * scan - the caller decides whether that deserves a note. Shared by the
 * explicit stream-point analysis and by the automatic start after loading, so
 * both wire the task up identically.
 */
bool TTCutMainWindow::startAudioAnomalyScan()
{
  if (!mpCurrentAVDataItem) return false;
  TTVideoStream* vs = mpCurrentAVDataItem->videoStream();
  if (!vs) return false;

  // Shared with TTStreamPointWidget's repair context menu (audio-anomaly-
  // repair Task 7) via TTAVItem::firstAc3TrackIndex() - both must agree on
  // which track a scan/repair belongs to.
  const int ac3TrackIndex = mpCurrentAVDataItem->firstAc3TrackIndex();
  if (ac3TrackIndex < 0) return false;

  TTAudioStream* ac3Track = mpCurrentAVDataItem->audioStreamAt(ac3TrackIndex);
  if (!ac3Track) return false;

  TTAudioAnomalyScanTask* anomalyTask = new TTAudioAnomalyScanTask(
    ac3Track->filePath(), ac3TrackIndex, vs->frameRate(),
    mpAVData->extraFrameIndices(), mpAVData->audioGapFrameRanges(vs->frameRate()));

  startDetectorTask(anomalyTask);
  mpCurrentAVDataItem->setAnomalyScanStarted();
  return true;
}

void TTCutMainWindow::startAnalysisTask(TTThreadTask* task)
{
  connect(task, &TTThreadTask::finished, this, &TTCutMainWindow::onAnalysisWorkerFinished);
  connect(task, &TTThreadTask::aborted,  this, &TTCutMainWindow::onAnalysisWorkerFinished);
  // The pool does not own its tasks (TTThreadTask::setAutoDelete(false)) and
  // the tasks have no parent: without these two connections a task lives
  // on after its run - the video and audio stream-point workers did, one
  // instance per analysis (code-audit run 4, finding B1). TTSearchTask's
  // ownership contract also puts the real teardown (freeing the MPEG-2
  // decoder etc.) in the destructor, only reached via deleteLater. Both
  // terminal signals, so a task aborted before it ever started (still
  // queued in the pool) is freed too.
  connect(task, &TTThreadTask::finished, task, &QObject::deleteLater);
  connect(task, &TTThreadTask::aborted,  task, &QObject::deleteLater);

  mpStreamPointTaskPool->start(task);
  mStreamPointWorkersRunning++;
}

/*!
 * Automatic start of the AC3 anomaly scan once video and audio tracks have
 * finished loading - what the design decided ("Auslösung: automatisch nach dem
 * Laden, abschaltbar (Setting)") and what the CHANGELOG has been claiming; the
 * scan used to hang off the stream-point analysis action alone (final review
 * I2). Gated by TTSettings::audioAnomalyScanEnabled() (default on, switchable
 * in Settings -> Stream Points).
 *
 * Reached through TWO entry points, both via a zero-timer so the scan is
 * queued after the rest of the load chain rather than in the middle of it:
 *
 *  1. onAVDataReloaded() - fires on every thread-pool exit
 *     (TTThreadTaskPool::exit() -> TTAVData::onThreadPoolExit()), including
 *     the one that ends an open or a project load. This fires on a fixed
 *     schedule (all pool tasks done) that has nothing to do with whether
 *     TTAVData has finished ITS OWN per-item bookkeeping yet.
 *  2. onAVItemChanged() - fires when mpCurrentAVDataItem is set to the newly
 *     opened item (TTAVData::currentAVItemChanged()).
 *
 * Both are needed on the video-open path (onOpenProjectFileFinished() below
 * is a separate, project-load-only third entry). TTAVData::onOpenVideoFinished
 * is the ONLY place that sets its mpCurrentAVItem and emits
 * currentAVItemChanged() for a plain open - and, before it gets there, it can
 * call showExtraFrameClusterDialog(), which shows a MODAL QMessageBox
 * ("Defective Frames Detected") whenever the .info file reports doubled-PTS
 * clusters, audio gaps, or audio/video corruption. That dialog blocks
 * onOpenVideoFinished for as long as the user takes to dismiss it - which can
 * be arbitrarily long, and in a headless run with nothing to click it never
 * returns. The thread pool's own exit() does NOT wait on any of this (it only
 * tracks task completion), so onThreadPoolExit() -> onAVDataReloaded() fires
 * and calls this gate WHILE mpCurrentAVDataItem is still null - measured
 * directly (fprintf trace + gate instrumentation on the real 1.6 GB
 * audio-anomaly-LFE-center-burst material, 2026-08-20): onOpenVideoFinished
 * is entered, but the trace point placed right before its avDataReloaded()
 * call never fires, while onAVDataReloaded() and this gate each run exactly
 * once, with mpCurrentAVDataItem == nullptr both times. Once the dialog is
 * dismissed (interactively) and onOpenVideoFinished resumes, the pool has
 * long since exited and nothing re-invoked this gate under the old,
 * single-entry-point code - a permanent miss, not merely a delayed hit. The
 * plain small tux test material carries no .info corruption/defect entries,
 * so showExtraFrameClusterDialog() returns before ever showing a dialog,
 * onOpenVideoFinished runs straight through, and onAVItemChanged() sets the
 * current item well before the pool's own exit() - which is why that
 * material always passed while the real DVB recording (repaired by
 * ttcut-audiofix, which is what put audio_0_corrupt_ranges into its .info)
 * did not. Whichever of the two entry points runs after both
 * mpCurrentAVDataItem and initialAudioLoadDone() are set is the one that
 * actually starts the scan; the guards below (particularly
 * anomalyScanStarted()) make every other call a harmless no-op.
 *
 * initialAudioLoadDone() has the SAME dialog-stall exposure from a second,
 * independent angle: TTAVData::onThreadPoolExit() marks it done by looping
 * over mpAVList, but onOpenVideoFinished() only appends avItem to that list
 * AFTER the dialog - so on the real material above, that loop ran (inside
 * the dialog's own nested event loop, alongside the pool exit just
 * described) before avItem existed in mpAVList, and nothing else ever sets
 * the flag. Fixed at the source in onOpenVideoFinished() itself (see its
 * comment right after the mpAVList->append() call) rather than here, since
 * the two triggers above are no help if the flag they wait for can never
 * become true in the first place.
 *
 * The zero-timer is NOT enough for a project load: measured (log transcript,
 * 2026-08-20), the scan started BEFORE TTAVData::onReadProjectFileFinished()
 * restored the project's own stream points, which would have produced a second
 * set of anomaly markers next to the saved ones - the model does not
 * deduplicate. That is what mProjectLoadInProgress below is for; the project
 * path re-enters here from onOpenProjectFileFinished().
 *
 * Runs at most once per AV item (TTAVItem::anomalyScanStarted()), never on top
 * of a running analysis, and never when AudioAnomaly markers are already on
 * screen (restored from the project, or left by an earlier scan).
 */
void TTCutMainWindow::maybeStartAutoAnomalyScan()
{
  if (!TTSettings::instance()->audioAnomalyScanEnabled()) return;
  // A project load restores its saved markers AFTER the pool exit that would
  // trigger us; scanning now would duplicate them. openProjectFile() sets the
  // flag, onOpenProjectFileFinished() clears it and re-runs this check.
  if (mProjectLoadInProgress) return;
  if (!mpCurrentAVDataItem || !mpCurrentAVDataItem->videoStream()) return;
  // Audio tracks open asynchronously; before this flag is latched the item
  // may not have its AC3 track yet.
  if (!mpCurrentAVDataItem->initialAudioLoadDone()) return;
  if (mpCurrentAVDataItem->anomalyScanStarted()) return;
  if (mStreamPointWorkersRunning > 0) return;
  if (mpCurrentAVDataItem->firstAc3TrackIndex() < 0) return;

  for (int i = 0; i < mpStreamPointModel->rowCount(); i++) {
    if (mpStreamPointModel->pointAt(i).type() == StreamPointType::AudioAnomaly) {
      // Already known for this material - the project carried the findings,
      // or a scan produced them earlier in this session. Latch the flag so
      // this check is not repeated on every pool exit.
      mpCurrentAVDataItem->setAnomalyScanStarted();
      return;
    }
  }

  mStreamPointAnalysisAborted = false;
  if (startAudioAnomalyScan()) {
    // Same visibility/abort mechanics as the explicit analysis: the marker
    // widget shows the running state and offers Cancel, and the task's own
    // status reports drive the progress dialog.
    mpStreamPointWidget->setAnalysisRunning(true);
    TTMessageLogger::getInstance()->infoMsg(__FILE__, __LINE__,
        "Audio anomaly scan started automatically after loading");
  }
}

void TTCutMainWindow::onAbortStreamPoints()
{
  mStreamPointAnalysisAborted = true;
  mpStreamPointTaskPool->onUserAbortRequest();
}

void TTCutMainWindow::onStreamPointJump(int frameIndex)
{
  if (!mpCurrentAVDataItem) return;

  // Deliberately not onVideoSliderChanged(): that one passes fastSlider() on
  // as onGotoFrame's second argument, and that argument is a FRAME TYPE, not a
  // speed switch - 1 means "look for the next I frame from here". With
  // FastSlider on, a marker at 7045 therefore landed on 7050, and the three
  // error markers of one defect (7045, 7048, 7048) all ended up on the same
  // picture. A marker jump has to land where the marker points; the fast mode
  // belongs to dragging the slider, where skipping to I frames is the point.
  currentFrame->onGotoFrame(frameIndex, 0);
  navigation->checkCutPosition(mpCurrentAVDataItem);
}

// A marker is display only, but it is the only handle on its planned repair
// (audio-repair.md H2): deleting it alone left the repair invisible, still
// saved and still applied. So a marker with a repair goes only together with
// the repair, after asking (user decision 2026-09-25).
void TTCutMainWindow::onStreamPointDelete(int row)
{
  if (row < 0 || row >= mpStreamPointModel->rowCount()) return;
  const int repair = TTAudioRepairDialog::repairIndexForMarker(
      mpCurrentAVDataItem, mpStreamPointModel->pointAt(row), mpAVData->extraFrameIndices());
  if (repair >= 0) {
    if (QMessageBox::question(this, tr("Delete marker"),
            tr("An audio repair is planned for this marker. Deleting the marker "
               "removes the repair as well.\n\nDelete marker and repair?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
      return;
    mpCurrentAVDataItem->removeAudioRepairAt(repair);
  }
  mpStreamPointModel->removeAt(row);
}

void TTCutMainWindow::onStreamPointDeleteAll()
{
  QList<int> repairs;
  for (int row = 0; row < mpStreamPointModel->rowCount(); row++) {
    const int repair = TTAudioRepairDialog::repairIndexForMarker(
        mpCurrentAVDataItem, mpStreamPointModel->pointAt(row), mpAVData->extraFrameIndices());
    if (repair >= 0 && !repairs.contains(repair)) repairs.append(repair);
  }
  if (!repairs.isEmpty()) {
    if (QMessageBox::question(this, tr("Delete all markers"),
            tr("%n audio repair(s) are planned for these markers. Deleting the "
               "markers removes the repairs as well.\n\nDelete markers and repairs?",
               "", repairs.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
      return;
    std::sort(repairs.begin(), repairs.end(), std::greater<int>());   // indices stay valid
    for (int repair : repairs) mpCurrentAVDataItem->removeAudioRepairAt(repair);
  }
  mpStreamPointModel->clear();
}

void TTCutMainWindow::onStreamPointSetCutIn(int frameIndex)
{
  if (!mpCurrentAVDataItem) return;
  currentFrame->onGotoFrame(frameIndex);
  navigation->onSetCutIn();
}

void TTCutMainWindow::onStreamPointSetCutOut(int frameIndex)
{
  if (!mpCurrentAVDataItem) return;
  currentFrame->onGotoFrame(frameIndex);
  navigation->onSetCutOut();
}

void TTCutMainWindow::onPointsDetected(const QList<TTStreamPoint>& points)
{
  mpStreamPointModel->addPoints(points);
}

/*!
 * Stream points restored from a project file. Same as onPointsDetected,
 * except that AudioAnomaly markers whose repair the load validation had to
 * DISABLE (range no longer fits the audio file, unreadable file, malformed
 * range - see TTCutProjectData::parseAudioSection) get that fact written into
 * their text.
 *
 * Without this the disabled state existed only in the log: the marker still
 * read "(repair planned)" - the project stores the description - while the
 * cut would skip it (final review I4).
 */
void TTCutMainWindow::onStreamPointsLoaded(const QList<TTStreamPoint>& points)
{
  QList<TTStreamPoint> annotated = points;
  int anomalyMarkers = 0, markedDisabled = 0;

  if (mpCurrentAVDataItem) {
    for (const TTStreamPoint& pt : annotated)
      if (pt.type() == StreamPointType::AudioAnomaly) anomalyMarkers++;

    const QList<TTAudioRepairItem> repairs = mpCurrentAVDataItem->audioRepairList();
    bool anyDisabled = false;
    for (const TTAudioRepairItem& r : repairs) if (!r.isEnabled()) anyDisabled = true;

    if (anyDisabled) {
      double fps = mpCurrentAVDataItem->videoStream()
                     ? mpCurrentAVDataItem->videoStream()->frameRate() : 25.0;
      const QList<int> extras = mpAVData->extraFrameIndices();

      for (TTStreamPoint& pt : annotated) {
        if (pt.type() != StreamPointType::AudioAnomaly) continue;
        qint64 from = 0, to = 0;
        TTAudioRepairDialog::approxAc3RangeForMarker(pt, fps, extras, from, to);
        for (const TTAudioRepairItem& r : repairs) {
          if (r.isEnabled()) continue;
          if (r.frameTo() < from || r.frameFrom() > to) continue;   // no overlap
          QString desc = pt.description();
          // Strip whatever language variant of the "planned" suffix is
          // actually stored (residuals R6) - it may not be the one tr()
          // resolves to in THIS session's UI language, e.g. after a
          // language switch or when reloading a project saved elsewhere.
          TTStreamPoint::stripSuffixVariant(desc, TTStreamPoint::repairPlannedSuffixVariants());
          // Same cross-language guard for the disabled suffix itself: a
          // marker reloaded from a project last annotated in a different UI
          // language already carries it, just spelled differently.
          if (!TTStreamPoint::hasSuffixVariant(desc, TTStreamPoint::repairDisabledSuffixVariants()))
            desc += TTStreamPointWidget::disabledRepairSuffix(mpCurrentAVDataItem, r);
          pt.setDescription(desc);
          markedDisabled++;
          break;
        }
      }
    }
  }

  log->infoMsg(__FILE__, __LINE__,
      QString("Project stream points restored: %1 marker(s), %2 audio anomaly, "
              "%3 marked as disabled repair")
          .arg(annotated.size()).arg(anomalyMarkers).arg(markedDisabled));

  mpStreamPointModel->addPoints(annotated);
}

void TTCutMainWindow::onAnalysisWorkerFinished()
{
  mStreamPointWorkersRunning--;
  if (mStreamPointWorkersRunning <= 0) {
    mStreamPointWorkersRunning = 0;
    mpStreamPointWidget->setAnalysisRunning(false, mStreamPointAnalysisAborted);

    // End the scan through the status chain instead of hiding the dialog
    // manually: the dialog decides itself whether to stay open (details
    // pane) and needs the finished state for its next-operation reset.
    // onStatusReport's Exit/Canceled branch also re-enables the window.
    onStatusReport(nullptr,
        mStreamPointAnalysisAborted ? StatusReportArgs::Canceled
                                    : StatusReportArgs::Exit,
        mStreamPointAnalysisAborted ? tr("Stream point analysis cancelled")
                                    : tr("Stream point analysis complete"),
        0);
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Signals from the cut list widget
 */

void TTCutMainWindow::onCutSelectionChanged(const TTCutItem& cutItem, int column)
{
	(void)column;
	mpAVData->onChangeCurrentAVItem(cutItem.avDataItem());

	cutOutFrame->onCutOutChanged(cutItem);
	currentFrame->onCutInChanged(cutItem);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Create cut preview for current cut list
 */
void TTCutMainWindow::onCutPreview(TTCutList* cutList, bool skipFirst, bool skipLast)
{
  if (cutList == 0 || cutList->count() == 0)
    return;

  mpPreviewOriginalCutList = cutList;
  mPreviewSkipFirst = skipFirst;
  mPreviewSkipLast = skipLast;

  // Re-arm instead of blindly connecting: onCutPreviewFinished() drops both
  // again, but a preview that was cancelled or that failed never reaches it,
  // so the connections would survive the operation. cutPreviewFinished is
  // harmless (that slot disconnects itself), but
  // cutAudioDriftCalculated -> onAudioDriftUpdated does not, so N cancelled
  // previews left N+1 live connections and the slot ran N+1 times per drift
  // emission. disconnect() removes EVERY matching connection, so exactly one
  // of each is live from here on - without relying on a slot disconnecting
  // itself, which is the fragility this class keeps producing.
  disconnect(mpAVData, &TTAVData::cutPreviewFinished,      this,           &TTCutMainWindow::onCutPreviewFinished);
  disconnect(mpAVData, &TTAVData::cutAudioDriftCalculated, this->cutList,  &TTCutTreeView::onAudioDriftUpdated);

  connect(mpAVData, &TTAVData::cutPreviewFinished,        this,           &TTCutMainWindow::onCutPreviewFinished);
  connect(mpAVData, &TTAVData::cutAudioDriftCalculated,   this->cutList,  &TTCutTreeView::onAudioDriftUpdated);
  mpAVData->doCutPreview(cutList);
}

/*!
 * onCutPreviewFinished
 */
void TTCutMainWindow::onCutPreviewFinished(TTCutList* cutList)
{
  TTCutPreview* cutPreview = new TTCutPreview(this);

  cutPreview->initPreview(cutList, mpPreviewOriginalCutList, mpAVData, mPreviewSkipFirst, mPreviewSkipLast,
                          mpAVData->previewClipResults());
  cutPreview->exec();

  delete cutPreview;

  disconnect(mpAVData, &TTAVData::cutPreviewFinished,      this,           &TTCutMainWindow::onCutPreviewFinished);
  disconnect(mpAVData, &TTAVData::cutAudioDriftCalculated, this->cutList,  &TTCutTreeView::onAudioDriftUpdated);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Do video and audio cut
 */
void TTCutMainWindow::onAudioVideoCut(bool audioOnly, TTCutList* cutData)
{
  // no video stream open or no cut sequences defined; exit
  if (mpAVData->avCount() == 0 || cutData->count() == 0 )
    return;

  // Detect source video codec and set encoder codec to match
  TTVideoStream* vStream = mpCurrentAVDataItem->videoStream();
  TTAVTypes::AVStreamType streamType = vStream->streamType();

  TTSettings::instance()->setEncoderCodec(TTAVTypes::encoderCodecFor(streamType));

  // Set default video cut name from video file name if not already set
  // (project settings may have loaded a custom name)
  if (TTSettings::instance()->cutVideoName().isEmpty()) {
    QString baseName = QFileInfo(vStream->fileName()).completeBaseName();
    if (TTSettings::instance()->cutAddSuffix()) {
      TTSettings::instance()->setCutVideoName(QString("%1_cut").arg(baseName));
    } else {
      TTSettings::instance()->setCutVideoName(baseName);
    }
  }

  // start dialog for cut options
  TTCutAVCutDlg* cutAVDlg = new TTCutAVCutDlg(this, audioOnly);

  // Cancel (button), X (window-close) or ESC → don't start the cut.
  if ( cutAVDlg->exec() != QDialog::Accepted )
  {
    delete cutAVDlg;
    return;
  }

  // dialog exit with start
  delete cutAVDlg;

  // Persist the settings the dialog just wrote (output path, suffix,
  // per-codec container sticky, encoder values) NOW, at cut start. This
  // used to run BEFORE the dialog, so its changes only reached disk at
  // program exit — and closeProject()'s TTSettings::load() (next project
  // open / File-New) silently reverted them in the meantime (user report
  // 2026-08-18). After Accepted only: Cancel must not persist anything.
  TTSettings::instance()->save();

  // Connect to cutFinished signal for notification. Re-armed rather than
  // blindly connected: the disconnect sits in onCutFinished(), which a
  // cancelled cut never reaches (no cutFinished() on abort - that is the
  // spec), so the connection would otherwise survive the cancelled operation
  // and accumulate. Same reasoning as onCutPreview() above.
  if (TTSettings::instance()->logUI())
      qDebug() << "Connecting cutFinished signal to onCutFinished slot";
  disconnect(mpAVData, &TTAVData::cutFinished, this, &TTCutMainWindow::onCutFinished);
  bool connected = connect(mpAVData, &TTAVData::cutFinished, this, &TTCutMainWindow::onCutFinished);
  if (TTSettings::instance()->logUI())
      qDebug() << "Connection result:" << connected;

  mpAVData->onDoCut(QFileInfo(QDir(TTSettings::instance()->cutDirPath()), TTSettings::instance()->cutVideoName()).absoluteFilePath(), cutData, audioOnly);
}

// ms -> "H:MM:SS" (hours dropped when 0 -> "M:SS").
QString TTCutMainWindow::formatDurationMs(qint64 ms)
{
  if (ms < 0) ms = 0;
  qint64 total = ms / 1000, h = total/3600, m = (total%3600)/60, s = total%60;
  if (h > 0)
    return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
  return QString("%1:%2").arg(m).arg(s, 2, 10, QChar('0'));
}

/* /////////////////////////////////////////////////////////////////////////////
 * Cutting finished - notify user
 */
void TTCutMainWindow::onCutFinished()
{
  if (TTSettings::instance()->logUI())
      qDebug() << "TTCutMainWindow::onCutFinished() called!";
  disconnect(mpAVData, &TTAVData::cutFinished, this, &TTCutMainWindow::onCutFinished);

  QString lengths;
  qint64 srcMs = mpAVData->lastCutSourceMs();
  qint64 resMs = mpAVData->lastCutResultMs();
  if (srcMs > 0 && resMs > 0) {
    qint64 removed = srcMs > resMs ? srcMs - resMs : 0;
    lengths = tr("\n\nSource:  %1\nResult:  %2  (%3 removed)")
        .arg(formatDurationMs(srcMs), formatDurationMs(resMs), formatDurationMs(removed));
  }

  // A failing cut now emits cutFinished() too, so that a headless --auto-cut
  // run cannot hang on a failure. That makes it this slot's job to tell the
  // two apart — otherwise a failed cut would be reported as a success.
  const QString cutError = mpAVData->lastCutError();
  if (!cutError.isEmpty()) {
    QMessageBox::warning(this, tr("Cutting Failed"),
        tr("The cut did not complete.\n\n%1").arg(cutError));
    return;
  }

  // What became of the planned audio repairs - the only place the user
  // learns that one was applied.
  const QStringList repairNotes = mpAVData->audioRepairNotes();
  const QString repairs = repairNotes.isEmpty() ? QString() : "\n\n" + repairNotes.join("\n");

  if (mpAVData->lastCutWasAudioOnly()) {
    QString summary = mpAVData->lastCutOutputSummary();
    QMessageBox::information(this, tr("Audio Cut Complete"),
        tr("Audio cutting has finished.\n\n%1").arg(summary) + lengths + repairs);
    return;
  }

  QString outputFile = QFileInfo(QDir(TTSettings::instance()->cutDirPath()), TTSettings::instance()->cutVideoName()).absoluteFilePath();
  if (TTSettings::instance()->logUI())
      qDebug() << "Showing completion dialog for:" << outputFile;

  QMessageBox::information(this, tr("Cutting Complete"),
      tr("Video cutting has finished successfully.\n\nOutput file:\n%1").arg(outputFile) + lengths + repairs);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Service methods
 */

/* /////////////////////////////////////////////////////////////////////////////
 * Dirty tracking: project has been modified
 */
void TTCutMainWindow::onProjectModified()
{
  if (!mProjectModified) {
    mProjectModified = true;
    updateWindowTitle();
  }
}

void TTCutMainWindow::setProjectModified(bool modified)
{
  mProjectModified = modified;
  updateWindowTitle();
}

void TTCutMainWindow::updateWindowTitle()
{
  QString title = mProjectDisplayName.isEmpty()
      ? TTCut::versionString
      : QString("%1 - %2").arg(mProjectDisplayName, TTCut::versionString);
  if (mProjectModified)
    title += " *";
  setWindowTitle(title);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Close current project or video file
 */
void TTCutMainWindow::closeProject()
{
  // A project read that never reached onOpenProjectFileFinished (aborted,
  // unreadable file) would otherwise leave the automatic anomaly scan blocked
  // for the rest of the session - TTAVData's abort path ends here.
  mProjectLoadInProgress = false;

  // Abort any running search worker BEFORE stream teardown — the worker holds
  // pointers to TTVideoIndexList / TTVideoHeaderList owned by the stream.
  // Wait for the QThreadPool runnable to actually return before we let
  // mpAVData->clear() free those lists.
  if (mpRunningSearch) {
    mpRunningSearch->onUserAbort();
    QThreadPool::globalInstance()->waitForDone();
    mpRunningSearch = nullptr;
  }

  // Stream-point tasks hold pointers into the stream's index and header lists,
  // which mpAVData->clear() below frees. Abort and wait before that happens.
  // Unconditional: mStreamPointWorkersRunning drops to 0 as soon as the GUI
  // thread processes a queued finished/aborted signal, which fires before
  // the task's run() actually returns - so the counter can already read 0
  // while a pool runnable is still executing.
  mpStreamPointTaskPool->onUserAbortRequest();
  QThreadPool::globalInstance()->waitForDone();
  mStreamPointWorkersRunning = 0;

	disconnect(cutList,  &TTCutTreeView::selectionChanged,    this, &TTCutMainWindow::onCutSelectionChanged);
  disconnect(mpAVData, &TTAVData::currentAVItemChanged,     this, &TTCutMainWindow::onAVItemChanged);

  audioFileList->onAVDataChanged(0);
  subtitleFileList->onAVDataChanged(0);
  streamNavigator->onAVItemChanged(0);
  currentFrame->onAVDataChanged(0);
  currentFrame->clearSubtitleStream();
  cutOutFrame->onAVDataChanged(0);

  navigationEnabled(false);

  mpStreamPointModel->clear();
  mpStreamPointWidget->setAVItem(nullptr);
  mpStreamPointWidget->setExtraFrameIndices(QList<int>());
  mpStreamPointModel->setExtraFrameIndices(QList<int>());
  mpAVData->clear();
  mpCurrentAVDataItem = 0;  // AVItem was deleted by clear(), null the dangling pointer

  // Restore global settings from QSettings (discard project overrides)
  TTSettings::instance()->load();
  // Clear the project identity AFTER load() — load() must never be able to
  // resurrect the closed project's file name (would let the next save silently
  // overwrite it). This clear is the last word on project identity.
  TTSettings::instance()->setProjectFileName("");
  // Clear cut video name so next cut dialog derives it from video filename
  TTSettings::instance()->setCutVideoName("");

  mProjectDisplayName.clear();
  setProjectModified(false);   // also refreshes the window title

  connect(cutList,  &TTCutTreeView::selectionChanged,    this, &TTCutMainWindow::onCutSelectionChanged);
  connect(mpAVData, &TTAVData::currentAVItemChanged,     this, &TTCutMainWindow::onAVItemChanged);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Enable or disable navigation
 */
void TTCutMainWindow::navigationEnabled( bool enabled )
{
  cutOutFrame->controlEnabled(enabled);
  currentFrame->controlEnabled(enabled);
  navigation->controlEnabled(enabled);
  streamNavigator->controlEnabled(enabled);
  cutList->controlEnabled(enabled);
}

/*! //////////////////////////////////////////////////////////////////////////////////////
 * Opening TTCut project file
 */

/**
 * Open ttcut project file
 */
void TTCutMainWindow::openProjectFile(QString fName)
{
  if (mpAVData->avCount() > 0) {
    closeProject();
  }

  QFileInfo fInfo(fName );
  TTSettings::instance()->setLastDirPath(fInfo.absolutePath());

  // Hold the automatic anomaly scan back until the project has been restored
  // completely. The pool exit that ends the stream opening fires
  // avDataReloaded() BEFORE TTAVData::onReadProjectFileFinished() restores the
  // saved stream points (measured: the scan started, the markers arrived
  // after), so without this a project that already carries AudioAnomaly
  // findings would collect a second set of them.
  mProjectLoadInProgress = true;
  connect(mpAVData, &TTAVData::readProjectFileFinished, this, &TTCutMainWindow::onOpenProjectFileFinished);
  // Mirrors the finished connection above for the abort/error path (unreadable
  // or corrupt .ttcut) — TTAVData::onReadProjectFileAborted() never emits
  // readProjectFileFinished(), so without this mProjectLoadInProgress stayed
  // true for the rest of the session and maybeStartAutoAnomalyScan() silently
  // refused to run again (both its call sites check the flag first). See R1
  // in .superpowers/sdd/2026-08-19-audio-anomaly-repair/.
  connect(mpAVData, &TTAVData::readProjectFileAborted, this, &TTCutMainWindow::onOpenProjectFileAborted);
  mpAVData->readProjectFile(fInfo);
}

/**
 * Open project file finished
 */
void TTCutMainWindow::onOpenProjectFileFinished(const QString& fName)
{
  // Released here, at the end of the restore, and followed by the scan check
  // the pool exit was not allowed to run (see openProjectFile()).
  mProjectLoadInProgress = false;
  QTimer::singleShot(0, this, &TTCutMainWindow::maybeStartAutoAnomalyScan);

  if (mpCurrentAVDataItem == 0) return;

  insertRecentFile(fName);
  mProjectDisplayName = QFileInfo(fName).completeBaseName();
  setProjectModified(false);   // also refreshes the window title

  // Refresh cut list to update acmod icons (audio streams are now loaded)
  mpAVData->emitCutDataReloaded();

  disconnect(mpAVData, &TTAVData::readProjectFileFinished, this, &TTCutMainWindow::onOpenProjectFileFinished);
  disconnect(mpAVData, &TTAVData::readProjectFileAborted, this, &TTCutMainWindow::onOpenProjectFileAborted);
}

/**
 * Open project file aborted or failed (unreadable/corrupt .ttcut). Mirrors
 * onOpenProjectFileFinished()'s flag release so mProjectLoadInProgress never
 * stays latched for the rest of the session — see R1 in
 * .superpowers/sdd/2026-08-19-audio-anomaly-repair/.
 */
void TTCutMainWindow::onOpenProjectFileAborted()
{
  mProjectLoadInProgress = false;
  // TTAVData::endAbortedProjectLoad() closes the project through
  // onAVItemChanged(nullptr) only when one of its videos had become current.
  // When none opened (missing file), the project's cuts stayed in the cut
  // list and the window counted as modified. Close unconditionally - after
  // the other route closeProject() runs a second time, which only clears
  // what is already empty.
  closeProject();
  disconnect(mpAVData, &TTAVData::readProjectFileFinished, this, &TTCutMainWindow::onOpenProjectFileFinished);
  disconnect(mpAVData, &TTAVData::readProjectFileAborted, this, &TTCutMainWindow::onOpenProjectFileAborted);
}

void TTCutMainWindow::onAVItemChanged(TTAVItem* avItem)
{
  if (avItem == mpCurrentAVDataItem)  return;

  if (avItem == 0) {
	  closeProject();
	  return;
   }

  // Re-wire the async-subtitle-load hook (see onSubtitleItemAppended) to the
  // new current item — subtitle files load via TTOpenSubtitleTask on the
  // thread pool and can finish after this switch.
  if (mpCurrentAVDataItem != 0) {
    disconnect(mpCurrentAVDataItem, &TTAVItem::subtitleItemAppended,
               this, &TTCutMainWindow::onSubtitleItemAppended);
    disconnect(mpCurrentAVDataItem, &TTAVItem::subtitleItemUpdated,
               this, &TTCutMainWindow::onSubtitleItemUpdated);
    disconnect(mpCurrentAVDataItem, &TTAVItem::subtitleItemsSwapped,
               this, &TTCutMainWindow::onSubtitleItemsSwapped);
    disconnect(mpCurrentAVDataItem, qOverload<int>(&TTAVItem::subtitleItemRemoved),
               this, &TTCutMainWindow::onSubtitleItemRemoved);
    disconnect(mpCurrentAVDataItem, &TTAVItem::audioItemAppended,
               this, &TTCutMainWindow::onAudioItemAppended);
  }
  // A length check still pending belongs to the item being left.
  mPendingLengthCheckFile.clear();

  mpCurrentAVDataItem = avItem;
  // Audio-repair context menu (Task 7) needs the current AVItem to look up
  // its AC3 track and existing TTAudioRepairItem entries, and the extra-
  // frame-indices list (review fix 1) to invert TTAudioAnomalyScanTask::
  // videoFrameForTime() correctly - same list the scan dispatch itself
  // uses below.
  mpStreamPointWidget->setAVItem(mpCurrentAVDataItem);
  mpStreamPointWidget->setExtraFrameIndices(mpAVData->extraFrameIndices());
  // The same list for the marker time column (code-audit run 4, B3).
  mpStreamPointModel->setExtraFrameIndices(mpAVData->extraFrameIndices());

  connect(mpCurrentAVDataItem, &TTAVItem::subtitleItemAppended,
          this, &TTCutMainWindow::onSubtitleItemAppended);
  connect(mpCurrentAVDataItem, &TTAVItem::subtitleItemUpdated,
          this, &TTCutMainWindow::onSubtitleItemUpdated);
  connect(mpCurrentAVDataItem, &TTAVItem::subtitleItemsSwapped,
          this, &TTCutMainWindow::onSubtitleItemsSwapped);
  connect(mpCurrentAVDataItem, qOverload<int>(&TTAVItem::subtitleItemRemoved),
          this, &TTCutMainWindow::onSubtitleItemRemoved);
  connect(mpCurrentAVDataItem, &TTAVItem::audioItemAppended,
          this, &TTCutMainWindow::onAudioItemAppended);

  // Update stream point model frame rate for time display
  if (avItem->videoStream()) {
    mpStreamPointModel->setFrameRate(avItem->videoStream()->frameRate());

    // Sync encoderCodec + transient working values from the stream's codec.
    // setEncoderCodec() also resets encoderCrf/Preset/Profile to the
    // codec-specific App-Defaults so the cut pipeline reads correct values.
    // Project-Load fires deserializeSettings() AFTER this signal, so the
    // .ttcut transient values overwrite App-Defaults last — see
    // TTAVData::onReadProjectFileFinished().
    TTSettings::instance()->setEncoderCodec(
        TTAVTypes::encoderCodecFor(avItem->videoStream()->streamType()));
  }

  currentFrame->onAVDataChanged(avItem);
  cutOutFrame->onAVDataChanged(avItem);
  audioFileList->onAVDataChanged(avItem);
  subtitleFileList->onAVDataChanged(avItem);

  // Subtitle overlay (track 0). If the subtitle file is still loading (async
  // TTOpenSubtitleTask), there is none yet and onSubtitleItemAppended() wires
  // it in once it lands.
  showSubtitleTrackZero();

  // Remember position when switching between videos
  onNewFramePos( avItem->videoStream()->currentIndex() );

  streamNavigator->onAVItemChanged(mpCurrentAVDataItem);

  navigationEnabled( true );

  // Second entry point into the auto-anomaly-scan gate - see
  // maybeStartAutoAnomalyScan() for why onAVDataReloaded() alone is not
  // reliable on the video-open path (pool-exit-vs-current-item race).
  // Deferred the same way, so mInitialAudioLoadDone/the rest of this
  // function's setup finishes first.
  QTimer::singleShot(0, this, &TTCutMainWindow::maybeStartAutoAnomalyScan);

  // Clear previous logo profile
  mLogoDetector->clearProfile();
  currentFrame->videoWindow()->clearLogoROIOverlay();
  navigation->setLogoSearchEnabled(false);

  // Auto-load markad logo if available (deferred to let UI finish initialization)
  if (mpCurrentAVDataItem) {
    TTVideoStream* vs = mpCurrentAVDataItem->videoStream();
    if (vs) {
      QString videoPath = vs->filePath();
      QString logoPath = videoPath.left(videoPath.lastIndexOf('.')) + ".logo.pgm";
      if (QFile::exists(logoPath)) {
        QTimer::singleShot(0, this, [this, logoPath]() {
          if (!mpCurrentAVDataItem || !mpCurrentAVDataItem->videoStream()) return;
          loadMarkadLogoProfile(logoPath, true);
        });
      }
    }
  }
}

/*!
 * onAVDataReloaded
 * Refresh audio/subtitle tree views after sort in onThreadPoolExit
 */
void TTCutMainWindow::onAVDataReloaded()
{
  if (mpCurrentAVDataItem) {
    audioFileList->onReloadList(mpCurrentAVDataItem);
    subtitleFileList->onReloadList(mpCurrentAVDataItem);
    // A project load can have re-sorted the subtitles (sortByProjectOrder),
    // which emits nothing on its own.
    showSubtitleTrackZero();
  }

  // Automatic AC3 anomaly scan, deferred by one event-loop turn - see
  // maybeStartAutoAnomalyScan() for why it cannot run straight from here.
  QTimer::singleShot(0, this, &TTCutMainWindow::maybeStartAutoAnomalyScan);
}

/*!
 * onSubtitleItemAppended
 * Fires when a subtitle file finishes loading asynchronously (TTOpenSubtitleTask,
 * see TTAVData::onOpenSubtitleFinished -> TTAVItem::appendSubtitleEntry) for the
 * currently displayed AV item. onAVItemChanged only wires the still-frame overlay
 * once, at item-switch time; for small/fast videos the video can finish opening
 * before the subtitle load task does, so subtitleCount() is still 0 there and the
 * overlay never gets wired. This is the same connect/disconnect pattern
 * TTSubtitleTreeView::onAVDataChanged uses for its own subtitleItemAppended hook.
 */
void TTCutMainWindow::onSubtitleItemAppended(const TTSubtitleItem&)
{
  showSubtitleTrackZero();
}

/*!
 * onSubtitleItemUpdated
 * Fires on any subtitle item change (delay spinbox, language combo, name and
 * flags, pending project-file values applied after the async load). The
 * overlay only shows track 0 and uses only its stream and delay — re-push it
 * when one of those changed, so a delay edit is visible immediately. A name
 * fires on every keystroke and changes neither, so it does not redraw.
 */
void TTCutMainWindow::onSubtitleItemUpdated(const TTSubtitleItem& before, const TTSubtitleItem& after)
{
  if (before.getSubtitleStream() == after.getSubtitleStream() &&
      before.getDelayMs() == after.getDelayMs())
    return;
  showSubtitleTrackZero();
}

/*!
 * onSubtitleItemsSwapped / onSubtitleItemRemoved
 * The up/down buttons and "delete" change which file is track 0; without
 * these the overlay kept showing the old one, even a removed track (audit
 * run 8, track-management.md H6).
 */
void TTCutMainWindow::onSubtitleItemsSwapped(int, int)
{
  showSubtitleTrackZero();
}

void TTCutMainWindow::onSubtitleItemRemoved(int)
{
  showSubtitleTrackZero();
}

void TTCutMainWindow::showSubtitleTrackZero()
{
  if (mpCurrentAVDataItem == 0) return;

  if (mpCurrentAVDataItem->subtitleCount() > 0) {
    currentFrame->setSubtitleStream(mpCurrentAVDataItem->subtitleStreamAt(0));
    currentFrame->setSubtitleDelay(mpCurrentAVDataItem->subtitleListItemAt(0).getDelayMs());
  } else {
    currentFrame->clearSubtitleStream();
  }
  // Redraw the still frame so the overlay changes now, not only after the
  // next navigation.
  currentFrame->refreshCurrentFrame();
}

// needed by frame navigation!
void TTCutMainWindow::onSetCutOut(int index)
{
	if (mpCurrentAVDataItem == 0) return;

	cutOutFrame->onAVDataChanged(mpCurrentAVDataItem);
  cutOutFrame->onGotoCutOut(index);
}

void TTCutMainWindow::ensureProgressBar()
{
  if (progressBar != 0) return;
  progressBar = new TTProgressBar(this);
  connect(progressBar, &TTProgressBar::cancel, mpAVData, &TTAVData::onUserAbortRequest);
  // Route through onAbortStreamPoints() (not directly to the pool) so a
  // cancel from this dialog also marks the run as aborted - otherwise a
  // stream-point scan cancelled here delivers its partial results as if
  // the run had completed normally (TTAspectScanTask reports on abort).
  connect(progressBar, &TTProgressBar::cancel, this, &TTCutMainWindow::onAbortStreamPoints);
}

/* /////////////////////////////////////////////////////////////////////////////
 * onStatusReport;
 */
void TTCutMainWindow::onStatusReport(TTThreadTask* task, int state, const QString& msg, quint64 value)
{
  // Stage announcements feed the progress estimator; they must never reach
  // the percent/display path below. mpProgressEstimator is guarded here and
  // below because it is deleted before some child widgets in ~TTCutMainWindow
  // (destructor order) - a late-arriving signal must not dereference it.
  if (state == StatusReportArgs::Stage) {
    if (mpProgressEstimator)
      mpProgressEstimator->beginStage(int(value));
    return;
  }

  switch(state) {
    case StatusReportArgs::Init:
      ensureProgressBar();
      this->setEnabled(false);
      // ...but not the progress dialog. It is a child of this window, and Qt
      // disables children along with their parent - child windows included. A
      // disabled dialog is painted in its disabled state, which no style
      // animates, so the bar's pulse mode (setRange(0, 0) after 5 s without a
      // Step) showed frozen stripes.
      //
      // This has to sit HERE, next to the disable, not in showBar(): Init
      // arrives once per operation - and a cut produces several pool runs in a
      // row (cut, then mux) - so anything set earlier is undone by the next
      // Init. Measured: three Inits in one session, each re-disabling the
      // dialog. That is why the pulse was ALWAYS static, not just on the first
      // operation.
      //
      // Enabled is also what the Cancel button needs.
      if (progressBar != 0) progressBar->setEnabled(true);
      break;

    case StatusReportArgs::Start:
      // Stream-point analysis never emits Init (only open/cut does), so the
      // bar has to be created here as well - otherwise a long scan runs with
      // no visible feedback whenever no open operation created it earlier.
      ensureProgressBar();
      progressBar->showBar();
      // The notes collected in onAnalyzeStreamPoints() (analyses that were
      // enabled but could not run) go into the LOG right here - and into the
      // details area only at the END of this function, never at this point.
      //
      // Why: TTProgressBar::onSetProgress()'s own Start branch calls
      // resetForNewOperation() when the dialog is still in its finished state
      // from the previous run, and that clears detailsView. Writing the notes
      // here put them in the view moments before that clear removed them
      // again - they reached the log but never the screen, which is exactly
      // how this was reported ("ich sehe nix, keine Meldung") and why the
      // details area appeared to begin with the first worker's own line.
      if (!mSkippedAnalysisNotes.isEmpty()) {
        for (const QString& note : mSkippedAnalysisNotes)
          TTMessageLogger::getInstance()->infoMsg(__FILE__, __LINE__, note);
        mPendingSkipNotesForDialog = mSkippedAnalysisNotes;
        mSkippedAnalysisNotes.clear();
      }
      break;

    case StatusReportArgs::Exit:
    case StatusReportArgs::Canceled:
      // Hiding (or keeping the dialog open to read the details log) is
      // decided in TTProgressBar::enterFinishedState() via the
      // onSetProgress() call below. Error is deliberately NOT listed here:
      // it is emitted mid-task (e.g. H.26x frame-index build during open)
      // and is never operation-terminal — the operation still ends with
      // Exit or Canceled, so the window must stay disabled until then.
      this->setEnabled(true);
      break;
  }

  if (progressBar != 0) {
    int rawPercent;
    if (task == 0) {
      // No ThreadTask (e.g. Smart Cut, MKV mux) - value IS the percent
      rawPercent = static_cast<int>(value);
    } else if (mStreamPointWorkersRunning > 0) {
      rawPercent = mpStreamPointTaskPool->overallPercentage();
      // Pool operations are single-stage; enter the ad-hoc stage once.
      if (mpProgressEstimator && !mpProgressEstimator->active())
        mpProgressEstimator->beginStage(StatusReportArgs::StagePool);
    } else {
      rawPercent = mpAVData->totalProcess();
      if (mpProgressEstimator && !mpProgressEstimator->active() && !mpProgressEstimator->planned())
        mpProgressEstimator->beginStage(StatusReportArgs::StagePool);
    }

    if (state == StatusReportArgs::Exit || state == StatusReportArgs::Canceled) {
      // Exit is "regular" only for a cut that didn't fail. mLastCutError is
      // cleared at the start of every onDoCut and only ever set by cut
      // paths, so a stale value from a PRIOR failed cut can in theory
      // linger into the Exit of a later non-cut operation (open, scan) -
      // those never write a calibKey anyway, so the only effect would be a
      // skipped (harmless) calibration write, not a wrong display.
      const bool regular = state == StatusReportArgs::Exit
                         && mpAVData->lastCutError().isEmpty();
      if (mpProgressEstimator) {
        mpProgressEstimator->finishOperation(regular);
        qint64 dur = mpProgressEstimator->operationDurationMs();
        if (state == StatusReportArgs::Canceled)
          progressBar->setRemaining(tr("Cancelled"));
        else if (regular && dur > 0)
          progressBar->setRemaining(tr("Finished after %1")
              .arg(QTime(0, 0).addMSecs(int(dur)).toString("hh:mm:ss")));
        // Exit on a failed cut: leave the remaining label as-is (no stale
        // countdown, but no fabricated "Finished after" either) - the
        // failure itself is already visible in the Exit message/action line.
      } else if (state == StatusReportArgs::Canceled) {
        progressBar->setRemaining(tr("Cancelled"));
      }
      progressBar->onSetProgress(task, state, msg, rawPercent);
      return;
    }

    // Only Step carries a real progress sample (spec §7) - every other
    // state (Init/Start/Error/AddProcessLine/ShowProcessForm/...) forwards
    // its raw/last-known percent untouched. onSetProgress() ignores the
    // totalProgress argument for all of those states anyway (only Step
    // reads it; Exit hardcodes 100), so this is a display no-op for them -
    // it only stops those filler values (often 0) from resetting the
    // estimator's stage percent / flipping the remaining label back to
    // "calculating...".
    if (state == StatusReportArgs::Step && mpProgressEstimator) {
      TTProgressEstimator::Result r = mpProgressEstimator->update(rawPercent);
      progressBar->setRemaining(formatRemaining(r));
      progressBar->onSetProgress(task, state, msg, r.totalPercent);
    } else {
      progressBar->onSetProgress(task, state, msg, rawPercent);
    }

    // After the dialog has seen this report - and therefore after any
    // resetForNewOperation() it triggered - the skipped-analysis notes are
    // safe to add. See the Start branch above for why they cannot go in
    // earlier.
    if (!mPendingSkipNotesForDialog.isEmpty()) {
      for (const QString& note : mPendingSkipNotesForDialog)
        progressBar->onSetProgress(0, StatusReportArgs::AddProcessLine, note, 0);
      mPendingSkipNotesForDialog.clear();
    }
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Human-readable remaining time (spec rounding rules): coarse on purpose -
 * a seconds-precise countdown suggests an accuracy the estimate cannot have.
 */
QString TTCutMainWindow::formatRemaining(const TTProgressEstimator::Result& r)
{
  if (r.kind == TTProgressEstimator::RemainingUnknown)
    return tr("calculating...");

  const qint64 s = r.remainingMs / 1000;
  QString t;
  if (s < 10) {
    t = tr("almost done");
  } else {
    qint64 rounded;
    if (s < 60)       rounded = ((s + 5) / 10) * 10;
    else if (s < 600) rounded = ((s + 15) / 30) * 30;
    else              rounded = ((s + 30) / 60) * 60;
    QString clock = (rounded >= 3600)
        ? QString("%1:%2:%3").arg(rounded / 3600)
              .arg((rounded % 3600) / 60, 2, 10, QChar('0'))
              .arg(rounded % 60, 2, 10, QChar('0'))
        : QString("%1:%2").arg(rounded / 60, 2, 10, QChar('0'))
              .arg(rounded % 60, 2, 10, QChar('0'));
    t = tr("about %1").arg(clock);
  }

  if (r.kind == TTProgressEstimator::RemainingStageOnly) {
    QString stage = progressStageName(r.stage);
    if (!stage.isEmpty())
      return QString("%1: %2").arg(stage, t);
  }
  return t;
}

QString TTCutMainWindow::progressStageName(int stage)
{
  switch (stage) {
    case StatusReportArgs::StageVideo: return tr("Video");
    case StatusReportArgs::StageAudio: return tr("Audio");
    case StatusReportArgs::StageMux:   return tr("Muxing");
    default:                           return QString();
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Update recent file menu actions
 */
void TTCutMainWindow::updateRecentFileActions()
{
  const QStringList& recentFiles = TTSettings::instance()->recentFileList();
  int numRecentFiles = qMin(recentFiles.size(), (int)MaxRecentFiles);

  for (int i = 0; i < numRecentFiles; ++i) {
    QString text = tr("&%1 %2").arg(i+1).
      arg(QFileInfo(recentFiles[i]).fileName());
    recentFileAction[i]->setText(text);
    recentFileAction[i]->setData(recentFiles[i]);
    recentFileAction[i]->setVisible(true);
  }

  for (int j = numRecentFiles; j < MaxRecentFiles; ++j) {
    recentFileAction[j]->setVisible(false);
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Open Quick Jump thumbnail browser dialog
 */
void TTCutMainWindow::onQuickJump()
{
  if (!mpCurrentAVDataItem) return;

  TTVideoStream* videoStream = mpCurrentAVDataItem->videoStream();
  if (!videoStream) return;

  int currentPos = videoStream->currentIndex();

  TTQuickJumpDialog dlg(videoStream, currentPos, this);
  if (dlg.exec() == QDialog::Accepted) {
    int selectedFrame = dlg.selectedFrameIndex();
    if (selectedFrame >= 0) {
      currentFrame->onGotoFrame(selectedFrame);
    }
  }
}

/* /////////////////////////////////////////////////////////////////////////////
 * Insert new file in recent file list
 */
void TTCutMainWindow::insertRecentFile(const QString& fName)
{
  // Read-modify-write through the setter so recentFilesChanged() fires
  // exactly once.
  QStringList list = TTSettings::instance()->recentFileList();
  list.removeAll(fName);
  list.prepend(fName);

  while (list.size() > MaxRecentFiles) {
    list.removeLast();
  }
  // Every main window's menu refreshes itself on recentFilesChanged (wired
  // in the constructor).
  TTSettings::instance()->setRecentFileList(list);
}

/* /////////////////////////////////////////////////////////////////////////////
 * Search for next/previous black frame from current position
 * Runs a TTBlackFrameSearchTask on a worker-owned decoder, using the shared
 * frame index for correct display-order mapping (matching the video stream).
 */
void TTCutMainWindow::onSearchBlackFrame(int startPos, int direction, float threshold)
{
  if (!mpCurrentAVDataItem || mpRunningSearch) return;
  DirectedSearchSource src;
  if (!directedSearchSource(startPos, src)) return;

  auto* task = new TTBlackFrameSearchTask(
      src.vs->filePath(),
      src.vs->streamType(),
      src.idxList,
      src.vs->headerList(),
      startPos, direction, src.frameCount,
      threshold,
      src.preBuiltIndex);
  launchDirectedSearch(task, &TTCutMainWindow::onBlackSearchFinished,
                       [this](bool on) { navigation->setBlackSearchRunning(on); },
                       tr("Searching black frame from frame %1...").arg(startPos));
}

bool TTCutMainWindow::directedSearchSource(int startPos, DirectedSearchSource& src)
{
  src.vs = mpCurrentAVDataItem->videoStream();
  if (!src.vs) return false;

  src.frameCount = src.vs->frameCount();
  if (src.frameCount <= 0) return false;

  src.idxList = src.vs->indexList();
  if (!src.idxList) return false;

  mLastSearchStartPos = startPos;

  // Index sharing (spec 2026-06-05): pulls the frame index from Owner B
  // (mpegWindow), which itself adopted Owner A's index — avoids another ~2 s
  // scan in the search worker.
  if (const TTFFmpegWrapper* preview = currentFrame->videoWindow()->ffmpegWrapper())
    src.preBuiltIndex = preview->frameIndexBundle();
  return true;
}

void TTCutMainWindow::launchDirectedSearch(TTSearchTask* task, void (TTCutMainWindow::*finished)(int, bool),
                                           const std::function<void(bool)>& setRunning,
                                           const QString& startMessage)
{
  connect(task, &TTSearchTask::progress, this,
          [this](int n) {
            statusBar()->showMessage(tr("Searching... %1 frames checked").arg(n));
          });
  connect(task, &TTSearchTask::found, this, finished);
  connect(task, &TTThreadTask::finished, task, &QObject::deleteLater);

  // A task aborted before the pool ever ran it emits aborted, never finished
  // and never found: TTThreadTask::run() throws TTAbortException before
  // reaching operation(). Without this, the task leaks and - worse -
  // mpRunningSearch stays set, which blocks every later search. The pointer
  // comparison keeps the reset from firing on a task that already reported
  // through found(), which is possible if operation() throws after emitting.
  connect(task, &TTThreadTask::aborted, task, &QObject::deleteLater);
  connect(task, &TTThreadTask::aborted, this,
          [this, task, finished]() { if (mpRunningSearch == task) (this->*finished)(-1, true); });

  mpRunningSearch = task;
  setRunning(true);
  statusBar()->showMessage(startMessage);
  mpStreamPointTaskPool->start(task);
}

void TTCutMainWindow::finishDirectedSearch(int foundPos, bool wasAborted,
                                           const std::function<void(bool)>& setRunning,
                                           const QString& abortedMessage, const QString& notFoundMessage)
{
  setRunning(false);
  mpRunningSearch = nullptr;

  if (foundPos >= 0) {
    onVideoSliderChanged(foundPos);
    statusBar()->clearMessage();
  } else {
    currentFrame->videoWindow()->showFrameAt(mLastSearchStartPos);
    statusBar()->showMessage(wasAborted ? abortedMessage : notFoundMessage, 3000);
  }
}

void TTCutMainWindow::onAbortBlackSearch()
{
  if (mpRunningSearch) mpRunningSearch->onUserAbort();
}

void TTCutMainWindow::onBlackSearchFinished(int foundPos, bool wasAborted)
{
  finishDirectedSearch(foundPos, wasAborted, [this](bool on) { navigation->setBlackSearchRunning(on); },
                       tr("Black frame search aborted"), tr("No black frame found"));
}

/*!
 * Scene change search: compare luma histograms of consecutive I-frame pairs
 */
void TTCutMainWindow::onSearchSceneChange(int startPos, int direction, float threshold)
{
  if (!mpCurrentAVDataItem || mpRunningSearch) return;
  DirectedSearchSource src;
  if (!directedSearchSource(startPos, src)) return;

  auto* task = new TTSceneChangeSearchTask(
      src.vs->filePath(),
      src.vs->streamType(),
      src.idxList,
      src.vs->headerList(),
      startPos, direction, src.frameCount,
      threshold,
      src.preBuiltIndex);
  launchDirectedSearch(task, &TTCutMainWindow::onSceneSearchFinished,
                       [this](bool on) { navigation->setSceneSearchRunning(on); },
                       tr("Searching scene change from frame %1...").arg(startPos));
}

void TTCutMainWindow::onAbortSceneSearch()
{
  if (mpRunningSearch) mpRunningSearch->onUserAbort();
}

void TTCutMainWindow::onSceneSearchFinished(int foundPos, bool wasAborted)
{
  finishDirectedSearch(foundPos, wasAborted, [this](bool on) { navigation->setSceneSearchRunning(on); },
                       tr("Scene change search aborted"), tr("No scene change found"));
}

/* /////////////////////////////////////////////////////////////////////////////
 * Logo detection: ROI selection, profile creation, search loop
 */
void TTCutMainWindow::onSelectLogoROI()
{
  if (!mpCurrentAVDataItem) return;
  currentFrame->videoWindow()->setLogoSelectionMode(true);
  statusBar()->showMessage(tr("Select the logo area in the video frame..."), 0);
}

void TTCutMainWindow::onLoadLogoFile()
{
  if (!mpCurrentAVDataItem) return;

  TTVideoStream* vs = mpCurrentAVDataItem->videoStream();
  if (!vs) return;

  // Start in the video file's directory
  QString startDir = QFileInfo(vs->filePath()).absolutePath();

  QString pgmPath = QFileDialog::getOpenFileName(this,
    tr("Load logo file"), startDir, tr("PGM Logo (*.pgm)"));

  if (pgmPath.isEmpty()) return;
  loadMarkadLogoProfile(pgmPath, false);
}

TTFFmpegWrapper* TTCutMainWindow::createAnalysisWrapper(TTVideoStream* vs)
{
  if (!currentFrame->videoWindow()->isFFmpegStream()) return nullptr;
  TTFFmpegWrapper* analysisWrapper = new TTFFmpegWrapper();
  analysisWrapper->setAnalysisMode(true);
  if (!analysisWrapper->openFile(vs->filePath())) {
    delete analysisWrapper;
    return nullptr;
  }
  const TTFFmpegWrapper* previewWrapper = currentFrame->videoWindow()->ffmpegWrapper();
  analysisWrapper->adoptOrBuildFrameIndex(
      previewWrapper ? previewWrapper->frameIndexBundle() : TTFrameIndexBundle(), vs->filePath());
  return analysisWrapper;
}

bool TTCutMainWindow::loadMarkadLogoProfile(const QString& pgmPath, bool withProgress)
{
  TTVideoStream* vs = mpCurrentAVDataItem ? mpCurrentAVDataItem->videoStream() : nullptr;
  if (!vs) return false;
  TTVideoIndexList* idxList = vs->indexList();

  // H.26x: a dedicated analysis decoder, so the visible still is not moved;
  // MPEG-2 has no libav wrapper and decodes through the preview window,
  // whose frame is restored below.
  TTFFmpegWrapper* analysisWrapper = createAnalysisWrapper(vs);
  auto decodeFn = [this, analysisWrapper](int frameIndex) -> QImage {
    if (analysisWrapper)
      return analysisWrapper->decodeFrame(frameIndex);
    currentFrame->videoWindow()->moveToVideoFrame(frameIndex);
    return currentFrame->videoWindow()->grabFrameImage();
  };
  auto nextIFn = [idxList](int pos) -> int {
    return idxList ? idxList->moveToNextIndexPos(pos, 1) : -1;
  };
  std::function<void(int, int)> progressFn;
  if (withProgress) {
    progressFn = [this](int current, int total) {
      statusBar()->showMessage(tr("Loading logo profile (%1/%2 frames)...").arg(current).arg(total), 0);
      QApplication::processEvents();
    };
    progressFn(0, 10);
  } else {
    statusBar()->showMessage(tr("Loading logo profile..."), 0);
    QApplication::processEvents();
  }

  QApplication::setOverrideCursor(Qt::WaitCursor);
  const bool ok = mLogoDetector->loadMarkadLogo(pgmPath, decodeFn, nextIFn, 0, progressFn);
  if (ok) {
    currentFrame->videoWindow()->setLogoROIOverlay(mLogoDetector->roi());
    navigation->setLogoSearchEnabled(true);
    statusBar()->showMessage(tr("Logo profile loaded: %1").arg(QFileInfo(pgmPath).fileName()), 3000);
  } else {
    // loadMarkadLogo fails only on a format, geometry or decode problem -
    // it does not compare the template against the frame (finding B4).
    statusBar()->showMessage(tr("Logo profile could not be loaded: %1").arg(QFileInfo(pgmPath).fileName()), 3000);
  }
  QApplication::restoreOverrideCursor();

  if (analysisWrapper) {
    analysisWrapper->closeFile();
    delete analysisWrapper;
  }
  currentFrame->videoWindow()->showFrameAt(vs->currentIndex());
  return ok;
}

void TTCutMainWindow::onCancelLogoROI()
{
  currentFrame->videoWindow()->setLogoSelectionMode(false);
  mLogoDetector->clearProfile();
  currentFrame->videoWindow()->clearLogoROIOverlay();
  navigation->setLogoSearchEnabled(false);
  statusBar()->showMessage(tr("Logo profile removed"), 3000);
}

void TTCutMainWindow::onLogoDataLoaded(const TTLogoProjectData& logoData)
{
  if (!mpCurrentAVDataItem || !mpCurrentAVDataItem->videoStream()) return;

  if (logoData.isMarkad) {
    // Reload markad PGM file
    QFileInfo fi(logoData.markadPath);
    if (!fi.exists()) {
      statusBar()->showMessage(tr("Logo file not found: %1").arg(logoData.markadPath), 5000);
      return;
    }

    loadMarkadLogoProfile(logoData.markadPath, false);
  } else {
    // Recreate manual ROI profile from saved coordinates
    onLogoROISelected(logoData.roi);
  }
}

void TTCutMainWindow::onLogoROISelected(QRect imageCoords)
{
  if (!mpCurrentAVDataItem) return;

  TTVideoStream* vs = mpCurrentAVDataItem->videoStream();
  if (!vs) return;

  TTVideoIndexList* idxList = vs->indexList();
  if (!idxList) return;

  mLogoDetector->setROI(imageCoords);

  const int profileFrames = 10;

  // For H.264/H.265: dedicated analysis decoder (nullptr for MPEG-2)
  TTFFmpegWrapper* analysisWrapper = createAnalysisWrapper(vs);
  const bool useAnalysis = (analysisWrapper != nullptr);

  int pos = idxList->moveToIndexPos(vs->currentIndex(), 1);
  int collected = 0;

  while (pos >= 0 && pos < vs->frameCount() && collected < profileFrames) {
    statusBar()->showMessage(tr("Creating logo profile (%1/%2 frames)")
      .arg(collected + 1).arg(profileFrames));
    QApplication::processEvents();

    QImage frame;
    if (useAnalysis && analysisWrapper) {
      frame = analysisWrapper->decodeFrame(pos);
    } else {
      currentFrame->videoWindow()->moveToVideoFrame(pos);
      frame = currentFrame->videoWindow()->grabFrameImage();
    }

    if (!frame.isNull()) {
      mLogoDetector->addEdgeSample(frame);
      collected++;
    }

    pos = idxList->moveToNextIndexPos(pos, 1);
  }

  if (analysisWrapper) {
    analysisWrapper->closeFile();
    delete analysisWrapper;
  }

  // Decoded frames are not accepted samples: the detector silently rejects
  // an area too small or outside the picture, and then has no profile.
  if (collected > 0) mLogoDetector->finalizeProfile();
  if (mLogoDetector->hasProfile()) {
    currentFrame->videoWindow()->setLogoROIOverlay(imageCoords);
    navigation->setLogoSearchEnabled(true);
    statusBar()->showMessage(tr("Logo profile created (%1 frames)").arg(collected), 3000);
  } else {
    mLogoDetector->clearProfile();
    currentFrame->videoWindow()->clearLogoROIOverlay();
    navigation->setLogoSearchEnabled(false);
    statusBar()->showMessage(tr("Logo profile could not be created"), 3000);
  }

  currentFrame->videoWindow()->showFrameAt(vs->currentIndex());
}

void TTCutMainWindow::onSearchLogo(int startPos, int direction, float threshold)
{
  if (!mpCurrentAVDataItem || mpRunningSearch) return;
  if (!mLogoDetector || !mLogoDetector->hasProfile()) return;
  DirectedSearchSource src;
  if (!directedSearchSource(startPos, src)) return;

  auto* task = new TTLogoSearchTask(
      src.vs->filePath(),
      src.vs->streamType(),
      src.idxList,
      src.vs->headerList(),
      startPos, direction, src.frameCount,
      mLogoDetector,
      threshold,
      src.preBuiltIndex);
  launchDirectedSearch(task, &TTCutMainWindow::onLogoSearchFinished,
                       [this](bool on) { navigation->setLogoSearchRunning(on); },
                       tr("Searching logo change from frame %1...").arg(startPos));
}

void TTCutMainWindow::onAbortLogoSearch()
{
  if (mpRunningSearch) mpRunningSearch->onUserAbort();
}

void TTCutMainWindow::onLogoSearchFinished(int foundPos, bool wasAborted)
{
  finishDirectedSearch(foundPos, wasAborted, [this](bool on) { navigation->setLogoSearchRunning(on); },
                       tr("Logo search aborted"), tr("No logo state change found"));
}
