// The bridge from ZBrush (ZBrushLink.h).
#include "app/ZBrushLink.h"
#include "app/GoZ.h"
#include "app/ImportMesh.h"
#include "app/ZBrushSend.h"
#include "scene/Scene.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "ui/Pie.h"
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QWidget>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hm {

namespace { ZBrushLink* g_link = nullptr; const char* PLUGIN = "hairharpy_zbrush.py"; }

ZBrushLink* ZBrushLink::get() { return g_link; }

QString ZBrushLink::root() {
  QString base = qEnvironmentVariable("LOCALAPPDATA");
  if (base.isEmpty()) base = QDir::homePath();
  return QDir(base).filePath("HairHarpy/ZBrush");
}
QString ZBrushLink::pluginDir() { return QDir(root()).filePath("plugin"); }

ZBrushLink::ZBrushLink(QWidget* window, Viewport* vp, Scene* sc) : QObject(window), win_(window), vp_(vp), sc_(sc) {
  g_link = this;
  debounce_.setSingleShot(true); debounce_.setInterval(300);
  connect(&debounce_, &QTimer::timeout, this, &ZBrushLink::take);
  connect(&watch_, &QFileSystemWatcher::directoryChanged, this, [this] { debounce_.start(); });
  doneTimer_.setInterval(500);
  connect(&doneTimer_, &QTimer::timeout, this, &ZBrushLink::takeDone);
  // (a GoZ list waiting — ZBrush's GoZ button started this program: taken whatever the setting)
  const bool gozWaits = !QDir(QDir(root()).filePath("inbox")).entryList({"goz_list_*.txt"}, QDir::Files).isEmpty();
  setReceiving(gozWaits || QSettings().value("zbrush/receive", false).toBool());
}
ZBrushLink::~ZBrushLink() { if (!pidFile_.isEmpty()) QFile::remove(pidFile_); if (g_link == this) g_link = nullptr; }

void ZBrushLink::setReceiving(bool on) {
  QSettings().setValue("zbrush/receive", on);
  if (on == on_) return;
  on_ = on;
  const QString inbox = QDir(root()).filePath("inbox");
  if (on) {
    QDir().mkpath(inbox);
    pidFile_ = QDir(root()).filePath(QString("running_%1.pid").arg(QCoreApplication::applicationPid()));
    QFile f(pidFile_); if (f.open(QIODevice::WriteOnly)) f.write(QByteArray::number(QCoreApplication::applicationPid()));
    watch_.addPath(inbox);
    debounce_.start();                                         // (what was sent while the program was closed)
  } else {
    if (!watch_.directories().isEmpty()) watch_.removePaths(watch_.directories());
    if (!pidFile_.isEmpty()) QFile::remove(pidFile_); pidFile_.clear();
  }
}

void ZBrushLink::checkNow() { take(); }

void ZBrushLink::expectJob(const QString& id) { jobId_ = id; doneTimer_.setProperty("t0", QDateTime::currentMSecsSinceEpoch()); doneTimer_.start(); }

// ZBrush's answer to the job sent (its plugin writes to_zbrush\done.json): told; none in 10 minutes — no longer awaited
void ZBrushLink::takeDone() {
  const QString f = QDir(root()).filePath("to_zbrush/done.json");
  if (QDateTime::currentMSecsSinceEpoch() - doneTimer_.property("t0").toLongLong() > 600000) { doneTimer_.stop(); return; }
  QFile in(f); if (!in.open(QIODevice::ReadOnly)) return;
  const QJsonObject o = QJsonDocument::fromJson(in.readAll()).object(); in.close();
  if (o.value("id").toString() != jobId_) return;
  doneTimer_.stop(); QFile::remove(f);
  const QJsonArray done = o.value("done").toArray(), errs = o.value("errors").toArray();
  QStringList bad; for (const QJsonValue& e : errs) bad << e.toString().section(QChar(10), 0, 0);
  ui::toast(bad.isEmpty() ? tr("In ZBrush: %n object(s) placed — Zplugin → HairHarpy → Send to HairHarpy brings the changes back", nullptr, int(done.size()))
                          : tr("In ZBrush: %1 placed, not placed: %2").arg(done.size()).arg(bad.join("; ")));
}

void ZBrushLink::take() {
  if (!on_ || busy_) return;
  busy_ = true; int got = 0;
  const QDir inbox(QDir(root()).filePath("inbox"));
  // (GoZ's object lists — its EDIT_COMMAND's copies: ZBrush 2021…2025's GoZ button — each listed .GoZ an OBJ here, taken
  // below as the plugin's are; one not sent from here — in the scene's units by the last send's scale)
  for (const QString& l : inbox.entryList({"goz_list_*.txt"}, QDir::Files, QDir::Time | QDir::Reversed)) {
    goz::unpackList(inbox.filePath(l), inbox.path(), [this](const QString& name) { return zb::sentFromHere(name, sc_) ? 1.0 : zb::foreignScale(sc_); });
    QFile::remove(inbox.filePath(l));
  }
  // (what HairHarpy sent, back from ZBrush — Send to HairHarpy: a folder ret_… with its manifest, whole once it has that name)
  for (const QString& d : inbox.entryList({"ret_*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
    if (d.endsWith(".part")) continue;
    const QString dir = inbox.filePath(d);
    if (!QFile::exists(QDir(dir).filePath("manifest.json"))) continue;
    QString msg; bool keep = false;
    { ui::ThinkScope think(tr("From ZBrush…"), 400); think.now(); msg = zb::applyReturn(dir, vp_, sc_, &keep); }
    if (keep) { if (!sc_->path.isEmpty() && told_.insert(d + "|" + sc_->path).second) ui::toast(msg); continue; }   // (another project's: it waits)
    QDir(dir).removeRecursively();
    if (!msg.isEmpty()) ui::toast(msg);
    got++;
  }
  const auto files = inbox.entryInfoList({"*.obj"}, QDir::Files, QDir::Time | QDir::Reversed);
  QStringList names;
  // (SubTools HairHarpy sent, back by Send SubTool / Send Visible: the way back as Send to HairHarpy takes it — the mesh
  // updated, the hair's shape put on its curves — all of them one step)
  { std::vector<std::pair<QString, QString>> back;
    for (const QFileInfo& fi : files) if (QDateTime::currentDateTime().msecsTo(fi.lastModified()) <= -200 && zb::sentFromHere(fi.completeBaseName(), sc_)) back.push_back({fi.completeBaseName(), fi.absoluteFilePath()});
    if (!back.empty()) {
      QString msg; { ui::ThinkScope think(tr("From ZBrush…"), 400); think.now(); msg = zb::applyFiles(back, vp_, sc_); }
      for (auto& [n, f] : back) QFile::remove(f);
      if (!msg.isEmpty()) ui::toast(msg);
      got++;
    } }
  for (const QFileInfo& fi : files) {
    if (!QFile::exists(fi.absoluteFilePath())) continue;                // (taken just above)
    if (QDateTime::currentDateTime().msecsTo(fi.lastModified()) > -200) { debounce_.start(); continue; }   // (still being moved in: next time)
    // (a SubTool sent from another project — or from one not open yet: it waits for that project, as Send to HairHarpy's do)
    if (const QString from = zb::sentProject(fi.completeBaseName()); !from.isEmpty() && QDir::cleanPath(from).compare(QDir::cleanPath(sc_->path), Qt::CaseInsensitive) != 0) {
      if (!sc_->path.isEmpty() && told_.insert(fi.fileName() + "|" + sc_->path).second)
        ui::toast(tr("From ZBrush: %1 was sent from another project (%2) — open it to take it back").arg(fi.completeBaseName(), QFileInfo(from).fileName()));
      continue; }
    ui::ThinkScope think(tr("From ZBrush: %1…").arg(fi.completeBaseName()), 400); think.now();
    const QString r = receiveMesh(fi.absoluteFilePath(), fi.completeBaseName(), "ZBrush", vp_, sc_);
    QFile::remove(fi.absoluteFilePath());
    if (r.isEmpty()) { ui::toast(tr("From ZBrush: %1 could not be read").arg(fi.completeBaseName())); continue; }
    got++; names << fi.completeBaseName();
  }
  busy_ = false;
  if (got && win_) QApplication::alert(win_->window());               // (the taskbar button flashes: it has come)
}

bool ZBrushLink::pluginInstalled() const {
  if (!QFile::exists(QDir(pluginDir()).filePath(PLUGIN))) return false;
#ifdef _WIN32
  const QSettings env("HKEY_CURRENT_USER\\Environment", QSettings::NativeFormat);
  const QStringList parts = env.value("ZBRUSH_PLUGIN_PATH").toString().split(';', Qt::SkipEmptyParts);
  for (const QString& p : parts) if (QDir::cleanPath(QDir::fromNativeSeparators(p)).compare(QDir::cleanPath(pluginDir()), Qt::CaseInsensitive) == 0) return true;
  return false;
#else
  return true;
#endif
}

QString ZBrushLink::installPlugin() {
  QFile src(QString(":/bridge/%1").arg(PLUGIN)); if (!src.open(QIODevice::ReadOnly)) return "!" + tr("The plugin is missing from the program");
  QDir().mkpath(pluginDir());
  const QString dst = QDir(pluginDir()).filePath(PLUGIN);
  QFile::remove(dst);
  { QFile o(dst); if (!o.open(QIODevice::WriteOnly) || o.write(src.readAll()) < 0) return "!" + tr("Could not write %1").arg(QDir::toNativeSeparators(dst)); }
#ifdef _WIN32
  QSettings env("HKEY_CURRENT_USER\\Environment", QSettings::NativeFormat);
  QStringList parts = env.value("ZBRUSH_PLUGIN_PATH").toString().split(';', Qt::SkipEmptyParts);
  const QString mine = QDir::toNativeSeparators(pluginDir()); bool have = false;
  for (const QString& p : parts) if (QDir::cleanPath(QDir::fromNativeSeparators(p)).compare(QDir::cleanPath(pluginDir()), Qt::CaseInsensitive) == 0) have = true;
  if (!have) { parts << mine; env.setValue("ZBRUSH_PLUGIN_PATH", parts.join(';')); env.sync(); }
  DWORD_PTR res = 0;                                                  // (programs started from now on see the new variable)
  SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, LPARAM(L"Environment"), SMTO_ABORTIFHUNG, 2000, &res);
  if (env.status() != QSettings::NoError) return "!" + tr("Could not set ZBRUSH_PLUGIN_PATH");
#endif
  setReceiving(true);
  return tr("ZBrush plugin installed — restart ZBrush from the Start menu or a shortcut (a launcher that was already running keeps the old environment): Zplugin → HairHarpy → Send SubTool");
}

}  // namespace hm
