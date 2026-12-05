#include "app/UpdateCheck.h"
#include "ui/Pie.h"
#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QTextBrowser>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#ifndef HH_VERSION
#define HH_VERSION "0.0.0"
#endif

namespace hm::updates {

namespace {
const char* kApi = "https://api.github.com/repos/Rackta/HairHarpy/releases/latest";
const char* kReleases = "https://github.com/Rackta/HairHarpy/releases/latest";

QString clean(QString v) { v = v.trimmed(); if (v.startsWith('v', Qt::CaseInsensitive)) v.remove(0, 1); return v; }
// (2.0.10 > 2.0.9: compared number by number; a missing part counts as 0)
int compare(const QString& a, const QString& b) {
  const QStringList x = clean(a).split('.'), y = clean(b).split('.');
  for (int i = 0; i < std::max(x.size(), y.size()); i++) {
    const int p = i < x.size() ? x[i].toInt() : 0, q = i < y.size() ? y[i].toInt() : 0;
    if (p != q) return p < q ? -1 : 1;
  }
  return 0;
}

// the newer version: its number, what is new (the release's notes) and the way to its page
void showNewer(QWidget* parent, const QString& ver, const QString& notes, const QString& url, bool manual) {
  auto* d = new QDialog(parent); d->setAttribute(Qt::WA_DeleteOnClose); d->setWindowTitle(QObject::tr("Update available"));
  d->resize(620, 480);
  auto* v = new QVBoxLayout(d);
  auto* t = new QLabel(QObject::tr("HairHarpy %1 is out — you have %2.").arg(ver, currentVersion()));
  t->setStyleSheet("font-size:14px;font-weight:600;color:#e8e8e8"); v->addWidget(t);
  auto* nb = new QTextBrowser; nb->setOpenExternalLinks(true);
  if (notes.trimmed().isEmpty()) nb->setPlainText(QObject::tr("No notes for this release."));
  else nb->setMarkdown(notes);
  v->addWidget(nb, 1);
  auto* bar = new QHBoxLayout; v->addLayout(bar);
  auto* skip = new QPushButton(QObject::tr("Skip this version")); skip->setToolTip(QObject::tr("The automatic check won't tell about %1 again").arg(ver));
  auto* later = new QPushButton(QObject::tr("Later"));
  auto* go = new QPushButton(QObject::tr("Open the download page")); go->setDefault(true); go->setProperty("primary", true);
  if (!manual) bar->addWidget(skip);
  bar->addStretch(1); bar->addWidget(later); bar->addWidget(go);
  QObject::connect(skip, &QPushButton::clicked, d, [d, ver] { QSettings().setValue("update/skip", ver); d->close(); });
  QObject::connect(later, &QPushButton::clicked, d, &QDialog::close);
  QObject::connect(go, &QPushButton::clicked, d, [d, url] { QDesktopServices::openUrl(QUrl(url.isEmpty() ? QString(kReleases) : url)); d->close(); });
  d->show(); d->raise(); d->activateWindow();
}
}  // namespace

QString currentVersion() {
  // (checks only — --shot runs under their own name: an older version pretended, to see the "Update available" window)
  if (QCoreApplication::applicationName() == "HairHarpyCheck" && qEnvironmentVariableIsSet("HH_CHECK_AS_VERSION")) return clean(qEnvironmentVariable("HH_CHECK_AS_VERSION"));
  return clean(QStringLiteral(HH_VERSION));
}
bool autoCheck() { return QSettings().value("update/auto", false).toBool(); }
void setAutoCheck(bool on) { QSettings().setValue("update/auto", on); }

void check(QWidget* parent, bool manual, const std::function<void(const QString&)>& done) {
  static QNetworkAccessManager* net = nullptr;
  if (!net) net = new QNetworkAccessManager(qApp);
  QNetworkRequest rq{QUrl(QString(kApi))};
  rq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("HairHarpy/%1").arg(currentVersion()));   // (GitHub's API asks for one)
  rq.setRawHeader("Accept", "application/vnd.github+json");
  rq.setTransferTimeout(15000);
  QNetworkReply* r = net->get(rq);
  QPointer<QWidget> pw(parent);
  QObject::connect(r, &QNetworkReply::finished, r, [r, pw, manual, done] {
    r->deleteLater();
    auto say = [&](const QString& m) { if (done) done(m); else if (manual) ui::toast(m); };
    QSettings().setValue("update/last", QDateTime::currentSecsSinceEpoch());
    const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
    const QString ver = clean(o.value("tag_name").toString());
    if (r->error() != QNetworkReply::NoError || code != 200 || ver.isEmpty()) {
      say(code == 403 || code == 429 ? QObject::tr("GitHub asks to wait a little — try again later")
                                     : QObject::tr("Could not reach GitHub — no internet, or it is blocked"));
      return;
    }
    if (compare(ver, currentVersion()) <= 0) { say(QObject::tr("You have the latest version")); return; }
    say(QObject::tr("Version %1 is out").arg(ver));
    if (!manual && QSettings().value("update/skip").toString() == ver) return;
    QWidget* over = QApplication::activeWindow() ? QApplication::activeWindow() : pw.data();   // (over the start screen, if it is up)
    showNewer(over, ver, o.value("body").toString(), o.value("html_url").toString(), manual);
  });
}

void autoCheckAtStart(QWidget* parent) {
  if (!autoCheck()) return;
  const qint64 last = QSettings().value("update/last", 0).toLongLong();
  if (QDateTime::currentSecsSinceEpoch() - last < 20 * 3600) return;   // (once a day is plenty)
  QPointer<QWidget> pw(parent);
  QTimer::singleShot(4000, qApp, [pw] { if (pw) check(pw, false); });   // (after the start has settled — never in its way)
}

}  // namespace hm::updates
