#include "app/Language.h"
#include "app/HoverTranslate.h"
#include "app/MainWindow.h"
#include "app/ZBrushSend.h"
#include "ui/MenuSearch.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMessageBox>
#include <QPalette>
#include <QSettings>
#include <algorithm>
#include <QStyleFactory>
#include <QTimer>
#include <QVulkanInstance>
#ifdef _WIN32
#include <QtGui/private/qguiapplication_p.h>
#endif
#include <set>
#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif


// the program was "Stylized HairMesh Creator" before 2.0: its settings (recent projects, folders, preferences) carried over
// to HairHarpy's once, on the first start — a path into the old install folder that now lies under the renamed one follows it
static void carryOldSettings() {
  QSettings now("Catarackta", "HairHarpy"), old("Catarackta", "HairMeshCreatorNative");
  if (!now.allKeys().isEmpty() || old.allKeys().isEmpty()) return;
  auto moved = [](const QString& s) { if (!s.contains("Stylized HairMesh Creator")) return s; QString t = s; t.replace("Stylized HairMesh Creator", "HairHarpy");
    return QFileInfo::exists(t) || !QFileInfo::exists(s) ? t : s; };
  for (const QString& k : old.allKeys()) { QVariant v = old.value(k);
    if (v.typeId() == QMetaType::QString) v = moved(v.toString());
    else if (v.typeId() == QMetaType::QStringList) { QStringList l = v.toStringList(); for (QString& s : l) s = moved(s); v = l; }
    now.setValue(k, v); }
}

int main(int argc, char** argv) {
  // the interface size (👁 Display → Interface; 90 % — the size the HTML version was used at in the browser): a scale
  // factor Qt takes before the application starts — a change applies on the next start (⟳ Reload)
  { bool check = false; for (int i = 1; i < argc; i++) if (QByteArray(argv[i]) == "--shot") check = true;
    if (!check) carryOldSettings();
    QSettings s("Catarackta", check ? "HairHarpyCheck" : "HairHarpy");
    double k = std::clamp(s.value("ui/scale", 1.0).toDouble(), 0.6, 1.5);
    qputenv("QT_SCALE_FACTOR", QByteArray::number(k, 'f', 2)); }
  QApplication app(argc, argv);
#ifdef _WIN32
  // (30.11 rec, the author: "the pressure's taper did not work — the reason was Windows Ink turned off; it is turned off for ZBrush and
  //  3D-Coat as a rule". Qt 6 reads the pen through Windows Ink only, unless WinTab is let in: then a tablet whose driver has WinTab gives
  //  the pressure with Ink off too. HM_NO_WINTAB=1 — Windows Ink only, as before)
  if (qEnvironmentVariableIntValue("HM_NO_WINTAB") == 0)
    if (auto* wa = app.nativeInterface<QNativeInterface::Private::QWindowsApplication>()) wa->setWinTabEnabled(true);
#endif
  QApplication::setOrganizationName("Catarackta");
  // (checks run from the command line — --shot — keep their settings apart: recent projects, autosave, folders)
  QApplication::setApplicationName(app.arguments().contains("--shot") ? "HairHarpyCheck" : "HairHarpy");
  hm::lang::install(app);          // (the interface language chosen on the start screen — before any window or string is made)
  hm::ui::applyTheme(app);
  hm::ui::MenuSearch::install();   // (before any window is made: every menu is seen as it is filled)
  // (Qt refuses a picture over 256 MB once decoded — an 8K map at 16 bits a channel is 512 MB, and it would come up as a texture
  // "that could not be read": the limit lifted to what such sets need)
  QImageReader::setAllocationLimit(4096);

  QVulkanInstance inst;
#ifndef NDEBUG
  inst.setLayers({"VK_LAYER_KHRONOS_validation"});   // (skipped quietly when the SDK's layers aren't installed)
#endif
  inst.setApiVersion(QVersionNumber(1, 1));
  if (!inst.create()) {
    QMessageBox::critical(nullptr, "HairHarpy",
                          QObject::tr("Vulkan is not available (error %1). Update the graphics driver.").arg(inst.errorCode()));
    return 1;
  }

  hm::MainWindow w(&inst);
  hm::hovertr::install(&w);        // (F1: what is under the pointer translated — after the window's own key filter, so it sees the key first)
  w.resize(1500, 900);
  // (a check — --shot — never takes the user's focus: it is shown without being activated and put under the other windows.
  // A check run while the author painted in 3D-Coat came to the front and took the keyboard for 4 s — recording 20261116-190407,
  // 63:22. Under the other windows it still draws: Vulkan presents to a covered window, the shot reads the frame itself.)
  const bool checkRun = app.arguments().contains("--shot");
  if (checkRun) w.setAttribute(Qt::WA_ShowWithoutActivating);
  // (and every other window of a check — the Materials & Shader window, a menu, a dialog — the same: recording 20261126-212449 (SDF)
  //  saw a check's Materials & Shader window take the front from 3D-Coat at 13:32, in the middle of an erasing stroke, and its popups at
  //  06:01, 10:26, 12:00. Polish comes before a window's first show — the attribute is read when it is shown)
  struct NoActivate : QObject { bool eventFilter(QObject* o, QEvent* e) override {
    if (e->type() == QEvent::Polish || e->type() == QEvent::Show) if (auto* x = qobject_cast<QWidget*>(o); x && x->isWindow()) {
      x->setAttribute(Qt::WA_ShowWithoutActivating);
#ifdef Q_OS_WIN
      if (e->type() == QEvent::Show && x->internalWinId()) SetWindowPos(HWND(x->internalWinId()), HWND_BOTTOM, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
#endif
    }
    return false; } };
  if (checkRun) app.installEventFilter(new NoActivate);
#ifdef Q_OS_WIN
  // (and when one comes to the front anyway — an activateWindow() somewhere, a dialog — the window the user was in gets it back at
  //  once: the program's 13 activateWindow() calls each would need a guard of its own. The user's window is followed while the check
  //  runs: whatever was in front and not ours)
  if (checkRun) {
    static HWND userFg = nullptr; auto ours = [](HWND h) { DWORD pid = 0; GetWindowThreadProcessId(h, &pid); return pid == GetCurrentProcessId(); };
    if (HWND h = GetForegroundWindow(); h && !ours(h)) userFg = h;
    auto* t = new QTimer(&app); QObject::connect(t, &QTimer::timeout, [ours] {
      HWND h = GetForegroundWindow(); if (!h) return;
      if (!ours(h)) { userFg = h; return; }
      if (userFg && IsWindow(userFg)) SetForegroundWindow(userFg); });
    t->start(15);
  }
#endif
  w.show();
#ifdef Q_OS_WIN
  if (checkRun) SetWindowPos(HWND(w.winId()), HWND_BOTTOM, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
#endif
  // a project given on the command line (a double-click on a .hairmesh file);
  // --shot <png>: render it, save the viewport's frame and quit (checks / regression pictures); --fit: the default
  // framing of the whole model instead of the project's camera
  QStringList args = app.arguments(); args.removeFirst();
  QString shot;
  if (int i = int(args.indexOf("--shot")); i >= 0 && i + 1 < args.size()) { shot = args.at(i + 1); args.remove(i, 2); }
  bool fit = args.removeAll("--fit") > 0;
  if (int i = int(args.indexOf("--size")); i >= 0 && i + 1 < args.size()) {   // --size WxH: the window's size (a check made at the user's screen size)
    const QStringList s = args.at(i + 1).split('x'); if (s.size() == 2) w.resize(s[0].toInt(), s[1].toInt()); args.remove(i, 2); }
  QString view;                                     // --view persp | front | right | left | back | top
  if (int i = int(args.indexOf("--view")); i >= 0 && i + 1 < args.size()) { view = args.at(i + 1); args.remove(i, 2); }
  QString select;                                   // --select <id,id,…>: items selected (checks of what a selection shows)
  if (int i = int(args.indexOf("--select")); i >= 0 && i + 1 < args.size()) { select = args.at(i + 1); args.remove(i, 2); }
  bool given = false;
  if (!args.isEmpty() && !args.first().startsWith("--") && (given = w.openProject(args.first()))) {
    if (fit) w.resetView();
    if (!view.isEmpty()) w.setView(view);
    if (!select.isEmpty()) { std::set<int> ids; for (const QString& s : select.split(',')) ids.insert(s.toInt()); w.selectItems(ids); }
  }
  // (ZBrush's GoZ button started the program — its EDIT_COMMAND: no project given — the project those SubTools came from)
  if (!given && shot.isEmpty()) if (const QString p = hm::zb::gozWaitingProject(); !p.isEmpty()) given = w.openProject(p);
  // --events "<script>": mouse events posted to the viewport once it is up (see MainWindow::runEvents); the report goes
  // next to the shot (<shot>.txt)
  QString events;
  if (int i = int(args.indexOf("--events")); i >= 0 && i + 1 < args.size()) { events = args.at(i + 1); args.remove(i, 2); }
  // (a normal start: autosave, the recovery copy; with no project — ⟳ Reload's project, else the File window)
  if (shot.isEmpty()) QTimer::singleShot(300, &w, [&w, given] { w.startup(given); });
  if (!shot.isEmpty()) QTimer::singleShot(1500, &w, [&w, shot, events] {
    w.forgetChanges();
    if (!events.isEmpty()) {
      QString rep = w.runEvents(events);
      QFile f(shot + ".txt"); if (f.open(QIODevice::WriteOnly | QIODevice::Text)) f.write(rep.toUtf8());
      QTimer::singleShot(700, &w, [&w, shot] { w.saveViewportShot(shot); QApplication::quit(); });
      return;
    }
    w.saveViewportShot(shot); QApplication::quit();
  });
  return app.exec();
}
