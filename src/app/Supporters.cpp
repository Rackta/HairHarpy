#include "app/Supporters.h"
#include <QDesktopServices>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace hm::supporters {

QStringList names() {
  static const QStringList list = [] {
    QStringList out; QFile f(":/supporters/supporters.json"); if (!f.open(QIODevice::ReadOnly)) return out;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonArray a = doc.isArray() ? doc.array() : doc.object().value("supporters").toArray();
    for (const QJsonValue& v : a) {   // (a name, or {"name": …})
      const QString n = (v.isObject() ? v.toObject().value("name").toString() : v.toString()).trimmed();
      if (!n.isEmpty()) out << n; }
    return out; }();
  return list;
}

void openDonate() { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kDonateUrl))); }
void openAuthor() { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kAuthorUrl))); }

namespace {
const char* kStyle =
    "#supPanel{background:#232323;border:1px solid #3a3a3a;border-radius:8px}"
    " #supTitle{color:#e8e8e8;font-size:15px;font-weight:600}"
    " #supNames{color:#cfcfcf;font-size:13px} #supNone{color:#8a8a8a;font-size:12px}"
    " #supScroll, #supScroll > QWidget, #supScroll > QWidget > QWidget{background:transparent}"
    " #supScroll QScrollBar:vertical{background:transparent;width:8px} #supScroll QScrollBar::handle:vertical{background:rgba(255,255,255,50);border-radius:3px;min-height:30px}"
    " #supScroll QScrollBar::add-line:vertical, #supScroll QScrollBar::sub-line:vertical{height:0}"
    " QPushButton#supJoin{background:#2f5296;border:1px solid #4a7fd6;border-radius:4px;color:#fff;padding:7px 20px;font-size:13px}"
    " QPushButton#supJoin:hover{background:#3a63b4}";

QPushButton* joinButton(bool none) {
  auto* b = new QPushButton(none ? QObject::tr("Be the first") : QObject::tr("Join them")); b->setObjectName("supJoin"); b->setCursor(Qt::PointingHandCursor);
  b->setToolTip(QObject::tr("Support the project on Boosty — opens in the browser"));
  QObject::connect(b, &QPushButton::clicked, b, [] { openDonate(); });
  return b;
}
QLabel* noneLabel() { auto* l = new QLabel(QObject::tr("No names here yet.")); l->setObjectName("supNone"); return l; }
}  // namespace

QWidget* startPanel(int width) {
  auto* f = new QFrame; f->setObjectName("supPanel"); f->setStyleSheet(kStyle); f->setFixedWidth(width); f->setMinimumHeight(190);
  auto* v = new QVBoxLayout(f); v->setContentsMargins(24, 18, 20, 16); v->setSpacing(10);
  auto* t = new QLabel(QObject::tr("Thanks for the support")); t->setObjectName("supTitle"); t->setAlignment(Qt::AlignCenter); v->addWidget(t);
  { auto* line = new QFrame; line->setFixedHeight(1); line->setStyleSheet("background:#4a4a4a;border:none"); v->addWidget(line); }   // (under the title, as wide as the block)
  const QStringList n = names();
  if (n.isEmpty()) v->addWidget(noneLabel());
  else { auto* l = new QLabel(n.join(QStringLiteral("   ·   "))); l->setObjectName("supNames"); l->setWordWrap(true); l->setTextInteractionFlags(Qt::TextSelectableByMouse); v->addWidget(l); }
  v->addStretch(1);
  auto* r = new QHBoxLayout; r->addStretch(1); r->addWidget(joinButton(n.isEmpty())); v->addLayout(r);
  return f;
}

QWidget* viewportPopup(QWidget* parent) {
  auto* w = new QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint);
  w->setAttribute(Qt::WA_TranslucentBackground); w->setAttribute(Qt::WA_ShowWithoutActivating);
  auto* o = new QVBoxLayout(w); o->setContentsMargins(0, 0, 0, 0);
  auto* f = new QFrame; f->setObjectName("supPanel"); f->setStyleSheet(kStyle); o->addWidget(f);
  auto* v = new QVBoxLayout(f); v->setContentsMargins(16, 12, 14, 12); v->setSpacing(8);
  auto* t = new QLabel(QObject::tr("Thanks for the support")); t->setObjectName("supTitle"); v->addWidget(t);
  const QStringList n = names();
  if (n.isEmpty()) v->addWidget(noneLabel());
  else {
    auto* l = new QLabel(n.join('\n')); l->setObjectName("supNames");
    auto* s = new QScrollArea; s->setObjectName("supScroll"); s->setFrameShape(QFrame::NoFrame); s->setWidgetResizable(true); s->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    s->setWidget(l); s->setFixedHeight(std::min(l->sizeHint().height() + 4, 300)); v->addWidget(s);
  }
  auto* r = new QHBoxLayout; r->addStretch(1); r->addWidget(joinButton(n.isEmpty())); v->addLayout(r);
  w->setFixedWidth(250); w->adjustSize();
  return w;
}

}  // namespace hm::supporters
