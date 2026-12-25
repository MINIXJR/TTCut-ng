// Gate for a crash seen 2026-12-25 (SIGABRT while closing the main window):
// TTAVData::clear() empties the per-video cut list from the end; every entry
// leaves the global list first and its tree row afterwards. While the row is
// being taken out the view's selection changes, and
// TTCutTreeView::onItemSelectionChanged() asked the global list for the
// row that was still current - one past its end.
//
// Writes window geometry and settings like the program: run it with its own
// XDG_CONFIG_HOME.
//
//   usage: test_cutlist_teardown <video-es> <current-row|-1> [selected] [moveup]
//     current-row  the row made current before the project is closed
//     selected     also select that row (what a click leaves behind)
//     moveup       move that row one up first ("Move up" in the context menu):
//                  the global list then no longer has the order of the
//                  video's own list, and teardown takes a row out of the middle
// Build via `cmake --build build --target test_cutlist_teardown`.
#include <QApplication>
#include <QAbstractButton>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QTreeWidget>
#include <cstdio>

#include "gui/ttcutmainwindow.h"
#include "gui/ttcuttreeview.h"

namespace {

void pump(int ms)
{
  QElapsedTimer t; t.start();
  while (t.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 20);
}

void waitIdle(int timeoutMs)
{
  QElapsedTimer t; t.start();
  int quiet = 0;
  while (t.elapsed() < timeoutMs && quiet < 10) {
    QApplication::processEvents(QEventLoop::AllEvents, 20);
    QThread::msleep(10);
    quiet = (QThreadPool::globalInstance()->activeThreadCount() == 0) ? quiet + 1 : 0;
  }
}

} // namespace

int main(int argc, char** argv)
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  if (argc < 3) {
    fprintf(stderr, "usage: %s <video-es> <current-row|-1> [selected] [moveup]\n", argv[0]);
    return 2;
  }
  const QString video   = QString::fromUtf8(argv[1]);
  const int currentRow  = atoi(argv[2]);
  bool selected = false, moveUp = false;
  for (int i = 3; i < argc; ++i) {
    if (QString::fromUtf8(argv[i]) == "selected") selected = true;
    if (QString::fromUtf8(argv[i]) == "moveup")   moveUp   = true;
  }
  int failures = 0;

  TTCutMainWindow mainWnd;
  mainWnd.show();
  QApplication::processEvents();

  // "Save changes before closing?" is answered with Discard.
  auto* boxTimer = new QTimer(qApp);
  QObject::connect(boxTimer, &QTimer::timeout, [&]() {
    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
      if (QAbstractButton* discard = box->button(QMessageBox::Discard)) discard->click();
      else box->reject();
    }
  });
  boxTimer->start(50);

  QTimer::singleShot(0, &mainWnd, [&]() {
    auto* cutView = mainWnd.findChild<TTCutTreeView*>();
    auto* cutTree = cutView ? cutView->findChild<QTreeWidget*>() : nullptr;
    if (!cutTree) { printf("FAIL: cut list not found\n"); failures++; qApp->exit(1); return; }

    mainWnd.onReadVideoStream(video); pump(500); waitIdle(60000);
    for (int i = 0; i < 4; ++i) { mainWnd.onAppendCutEntry(100 + 200 * i, 200 + 200 * i); pump(100); }
    if (cutTree->topLevelItemCount() != 4) {
      printf("FAIL: expected four cuts, got %d\n", cutTree->topLevelItemCount());
      failures++; qApp->exit(1); return;
    }

    cutTree->clearSelection();
    cutTree->setCurrentItem(currentRow < 0 ? nullptr : cutTree->topLevelItem(currentRow), 0,
                            selected ? QItemSelectionModel::ClearAndSelect : QItemSelectionModel::NoUpdate);
    pump(100);
    if (moveUp) { QMetaObject::invokeMethod(cutView, "onEntryUp", Qt::DirectConnection); pump(100); }
    printf("observed: rows=%d current=%d selected=%d\n", cutTree->topLevelItemCount(),
           cutTree->indexOfTopLevelItem(cutTree->currentItem()), int(cutTree->selectedItems().size()));
    fflush(stdout);

    // The route of the crash: closeEvent() -> closeProject() -> TTAVData::clear().
    mainWnd.close();
    pump(200);

    const bool empty = cutTree->topLevelItemCount() == 0;
    printf("%s: the cut list is empty after closing the project\n", empty ? "PASS" : "FAIL");
    if (!empty) failures++;
    qApp->exit(0);
  });

  app.exec();
  printf("%s\n", failures ? "CUTLIST-TEARDOWN FAIL" : "CUTLIST-TEARDOWN PASS");
  return failures ? 1 : 0;
}
