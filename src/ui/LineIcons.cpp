#include "ui/LineIcons.h"
#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QToolButton>
#include <cmath>
#include <functional>

namespace hm::ui {

namespace {

// (each drawn on a 24-unit square — Lucide's grid — with a 2-unit round stroke; made at 32 px for a 16 px icon)
using Draw = std::function<void(QPainter&)>;
QPainterPath poly(std::initializer_list<QPointF> pts) { QPainterPath p; bool first = true; for (const QPointF& q : pts) { if (first) p.moveTo(q); else p.lineTo(q); first = false; } return p; }
const QHash<QString, Draw>& drawings() {
  static const QHash<QString, Draw> D = [] {
    QHash<QString, Draw> d;
    auto L = [](QPainter& p, double x1, double y1, double x2, double y2) { p.drawLine(QPointF(x1, y1), QPointF(x2, y2)); };
    d["add"] = [L](QPainter& p) { L(p, 12, 5, 12, 19); L(p, 5, 12, 19, 12); };
    d["close"] = [L](QPainter& p) { L(p, 6, 6, 18, 18); L(p, 18, 6, 6, 18); };
    d["trash"] = [L](QPainter& p) { L(p, 4, 7, 20, 7); p.drawPath(poly({{9, 7}, {9, 4}, {15, 4}, {15, 7}})); p.drawPath(poly({{6, 7}, {7, 20}, {17, 20}, {18, 7}})); L(p, 10, 11, 10, 16); L(p, 14, 11, 14, 16); };
    d["duplicate"] = [](QPainter& p) { p.drawRoundedRect(QRectF(9, 9, 11, 11), 2, 2); p.drawPath(poly({{15, 5}, {15, 4.5}, {5, 4.5}, {4.5, 5}, {4.5, 15}, {5, 15}})); };
    d["import"] = [L](QPainter& p) { L(p, 12, 4, 12, 15); p.drawPath(poly({{7, 10}, {12, 15}, {17, 10}})); p.drawPath(poly({{4, 16}, {4, 20}, {20, 20}, {20, 16}})); };
    d["export"] = [L](QPainter& p) { L(p, 12, 15, 12, 4); p.drawPath(poly({{7, 9}, {12, 4}, {17, 9}})); p.drawPath(poly({{4, 16}, {4, 20}, {20, 20}, {20, 16}})); };
    d["folder"] = [](QPainter& p) { QPainterPath f = poly({{3, 6}, {3, 19}, {21, 19}, {21, 8}, {12, 8}, {10, 5}, {4, 5}}); f.closeSubpath(); p.drawPath(f); };
    d["save"] = [](QPainter& p) { p.drawRoundedRect(QRectF(4, 4, 16, 16), 2, 2); p.drawPath(poly({{8, 4}, {8, 9}, {15, 9}, {15, 4}})); p.drawPath(poly({{7, 20}, {7, 14}, {17, 14}, {17, 20}})); };
    d["reset"] = [](QPainter& p) { QPainterPath a; a.arcMoveTo(QRectF(4, 4, 16, 16), 150); a.arcTo(QRectF(4, 4, 16, 16), 150, -290); p.drawPath(a); p.drawPath(poly({{4, 5}, {4.5, 10}, {9.5, 9.5}})); };
    d["refresh"] = [](QPainter& p) { QPainterPath a; a.arcMoveTo(QRectF(4, 4, 16, 16), 30); a.arcTo(QRectF(4, 4, 16, 16), 30, 290); p.drawPath(a); p.drawPath(poly({{20, 5}, {19.5, 10}, {14.5, 9.5}})); };
    d["more"] = [](QPainter& p) { p.setBrush(p.pen().color()); for (double x : {6.0, 12.0, 18.0}) p.drawEllipse(QPointF(x, 12), 1.2, 1.2); };
    d["chevronRight"] = [](QPainter& p) { p.drawPath(poly({{9, 6}, {15, 12}, {9, 18}})); };
    d["chevronDown"] = [](QPainter& p) { p.drawPath(poly({{6, 9}, {12, 15}, {18, 9}})); };
    d["foldAll"] = [](QPainter& p) { p.drawPath(poly({{7, 20}, {12, 15}, {17, 20}})); p.drawPath(poly({{7, 4}, {12, 9}, {17, 4}})); };
    d["unfoldAll"] = [](QPainter& p) { p.drawPath(poly({{7, 15}, {12, 20}, {17, 15}})); p.drawPath(poly({{7, 9}, {12, 4}, {17, 9}})); };
    d["texture"] = [L](QPainter& p) { p.drawRoundedRect(QRectF(4, 4, 16, 16), 2, 2); L(p, 4, 12, 20, 12); L(p, 12, 4, 12, 20); };
    d["apply"] = [L](QPainter& p) { L(p, 6, 6, 16, 16); p.drawPath(poly({{16, 9}, {16, 16}, {9, 16}})); L(p, 19, 4, 19, 20); };
    d["select"] = [](QPainter& p) { p.drawEllipse(QPointF(12, 12), 8, 8); p.setBrush(p.pen().color()); p.drawEllipse(QPointF(12, 12), 2.5, 2.5); };
    d["up"] = [L](QPainter& p) { L(p, 12, 19, 12, 5); p.drawPath(poly({{6, 11}, {12, 5}, {18, 11}})); };
    d["down"] = [L](QPainter& p) { L(p, 12, 5, 12, 19); p.drawPath(poly({{6, 13}, {12, 19}, {18, 13}})); };
    d["rename"] = [](QPainter& p) { QPainterPath r = poly({{16.5, 3.5}, {20.5, 7.5}, {8, 20}, {4, 20}, {4, 16}}); r.closeSubpath(); p.drawPath(r); };
    d["star"] = [](QPainter& p) { QPainterPath s; for (int i = 0; i < 10; i++) { const double a = -M_PI / 2 + i * M_PI / 5, r = i % 2 ? 3.8 : 8.6; const QPointF q(12 + r * std::cos(a), 12.6 + r * std::sin(a)); if (!i) s.moveTo(q); else s.lineTo(q); } s.closeSubpath(); p.drawPath(s); };
    d["clock"] = [](QPainter& p) { p.drawEllipse(QPointF(12, 12), 9, 9); p.drawPath(poly({{12, 7}, {12, 12}, {15.5, 14}})); };
    d["gear"] = [L](QPainter& p) { p.drawEllipse(QPointF(12, 12), 3, 3); p.drawEllipse(QPointF(12, 12), 7, 7); for (int i = 0; i < 8; i++) { const double a = i * M_PI / 4; L(p, 12 + 7 * std::cos(a), 12 + 7 * std::sin(a), 12 + 9.5 * std::cos(a), 12 + 9.5 * std::sin(a)); } };
    d["eye"] = [](QPainter& p) { QPainterPath e; e.moveTo(2.5, 12); e.quadTo(12, 3, 21.5, 12); e.quadTo(12, 21, 2.5, 12); p.drawPath(e); p.drawEllipse(QPointF(12, 12), 3, 3); };
    d["lock"] = [](QPainter& p) { p.drawRoundedRect(QRectF(5, 11, 14, 10), 2, 2); QPainterPath s; s.moveTo(8, 11); s.lineTo(8, 8); s.arcTo(QRectF(8, 4, 8, 8), 180, -180); s.lineTo(16, 11); p.drawPath(s); };
    d["scissors"] = [L](QPainter& p) { p.drawEllipse(QPointF(6, 6), 3, 3); p.drawEllipse(QPointF(6, 18), 3, 3); L(p, 8.2, 8.2, 20, 20); L(p, 8.2, 15.8, 20, 4); };
    d["check"] = [](QPainter& p) { p.drawPath(poly({{5, 12.5}, {10, 17.5}, {19, 7}})); };
    d["expand"] = [L](QPainter& p) { p.drawPath(poly({{14, 4}, {20, 4}, {20, 10}})); L(p, 20, 4, 13, 11); p.drawPath(poly({{10, 20}, {4, 20}, {4, 14}})); L(p, 4, 20, 11, 13); };
    d["swap"] = [L](QPainter& p) { L(p, 4, 8, 19, 8); p.drawPath(poly({{15, 4.5}, {19, 8}, {15, 11.5}})); L(p, 20, 16, 5, 16); p.drawPath(poly({{9, 12.5}, {5, 16}, {9, 19.5}})); };
    d["clear"] = [L](QPainter& p) { QPainterPath b = poly({{9, 5}, {20, 5}, {20, 19}, {9, 19}, {3, 12}}); b.closeSubpath(); p.drawPath(b); L(p, 12, 9, 17, 15); L(p, 17, 9, 12, 15); };
    d["hex"] = [](QPainter& p) { QPainterPath h; for (int i = 0; i < 6; i++) { const double a = M_PI / 6 + i * M_PI / 3; const QPointF q(12 + 9 * std::cos(a), 12 + 9 * std::sin(a)); if (!i) h.moveTo(q); else h.lineTo(q); } h.closeSubpath(); p.drawPath(h); };
    d["crown"] = [](QPainter& p) { QPainterPath c; c.moveTo(4, 18); c.lineTo(3, 7); c.lineTo(8.5, 12); c.lineTo(12, 5); c.lineTo(15.5, 12); c.lineTo(21, 7); c.lineTo(20, 18); c.closeSubpath(); p.drawPath(c); };
    d["search"] = [L](QPainter& p) { p.drawEllipse(QPointF(11, 11), 7, 7); L(p, 16, 16, 21, 21); };
    d["camera"] = [](QPainter& p) { p.drawRoundedRect(QRectF(2.5, 7, 13.5, 10.5), 2, 2); QPainterPath l = poly({{16, 10.5}, {21.5, 7.5}, {21.5, 16.5}, {16, 13.5}}); l.closeSubpath(); p.drawPath(l); };
    d["image"] = [](QPainter& p) { p.drawRoundedRect(QRectF(3, 4, 18, 16), 2, 2); p.drawEllipse(QPointF(8.5, 9.5), 1.8, 1.8); p.drawPath(poly({{3.5, 17.5}, {9, 12}, {13.5, 16.5}, {16.5, 13.5}, {20.5, 17.5}})); };
    d["solo"] = [](QPainter& p) { p.drawEllipse(QPointF(12, 12), 8.5, 8.5); p.drawEllipse(QPointF(12, 12), 3.5, 3.5); };
    d["symmetry"] = [L](QPainter& p) { QPen pn = p.pen(); QPen d2 = pn; d2.setDashPattern({1.2, 1.6}); p.setPen(d2); L(p, 12, 3, 12, 21); p.setPen(pn);
      QPainterPath a = poly({{9.5, 6}, {9.5, 18}, {3, 18}}); a.closeSubpath(); p.drawPath(a); QPainterPath b = poly({{14.5, 6}, {14.5, 18}, {21, 18}}); b.closeSubpath(); p.drawPath(b); };
    d["link"] = [](QPainter& p) { for (const QPointF& c : {QPointF(8.6, 15.4), QPointF(15.4, 8.6)}) { p.save(); p.translate(c); p.rotate(-45); p.drawRoundedRect(QRectF(-5.5, -3, 11, 6), 3, 3); p.restore(); } };
    d["globe"] = [L](QPainter& p) { p.drawEllipse(QPointF(12, 12), 9, 9); p.drawEllipse(QPointF(12, 12), 4, 9); L(p, 3, 12, 21, 12); };
    d["pipette"] = [L](QPainter& p) { p.save(); p.translate(12, 12); p.rotate(45); p.drawRoundedRect(QRectF(-2.5, -9, 5, 6), 1.5, 1.5); L(p, -4.5, -3, 4.5, -3);
      p.drawPath(poly({{-1.8, -3}, {-1.8, 6}, {0, 9}, {1.8, 6}, {1.8, -3}})); p.restore(); };   // (03.12: a stop takes the pipette's colour)
    d["palette"] = [](QPainter& p) { QPainterPath q; q.moveTo(12, 3); q.cubicTo(5, 3, 3, 8, 3, 12); q.cubicTo(3, 17, 7, 21, 12, 21); q.cubicTo(14, 21, 14.5, 19.5, 13.5, 18); q.cubicTo(12.5, 16.5, 13.5, 15, 15, 15);
      q.lineTo(17.5, 15); q.cubicTo(19.5, 15, 21, 13.5, 21, 11.5); q.cubicTo(21, 6.5, 17, 3, 12, 3); p.drawPath(q);
      p.save(); p.setBrush(p.pen().color()); for (const QPointF& c : {QPointF(7.5, 11), QPointF(10, 7), QPointF(14.5, 7), QPointF(17, 10.5)}) p.drawEllipse(c, 0.9, 0.9); p.restore(); };   // (03.12: the hair colour presets)
    d["pin"] = [L](QPainter& p) { L(p, 8, 3, 16, 3); QPainterPath q = poly({{9.5, 3}, {9.5, 10}, {6, 14}, {18, 14}, {14.5, 10}, {14.5, 3}}); p.drawPath(q); L(p, 12, 14, 12, 21); };
    return d; }();
  return D;
}
QPixmap render(const QString& name, const QColor& ink) {
  QPixmap pm(32, 32); pm.fill(Qt::transparent); QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.scale(32.0 / 24.0, 32.0 / 24.0);
  p.setPen(QPen(ink, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::NoBrush);
  if (auto it = drawings().find(name); it != drawings().end()) it.value()(p);
  p.end(); pm.setDevicePixelRatio(2.0); return pm;
}

// (the typed signs → the icons)
const QHash<QString, QString>& glyphs() {
  static const QHash<QString, QString> G = {
    {QString::fromUtf8("＋"), "add"}, {"+", "add"}, {QString::fromUtf8("➕"), "add"}, {QString::fromUtf8("✕"), "close"}, {QString::fromUtf8("×"), "close"}, {QString::fromUtf8("✖"), "close"},
    {QString::fromUtf8("⧉"), "duplicate"}, {QString::fromUtf8("⤓"), "import"}, {QString::fromUtf8("⤒"), "export"}, {QString::fromUtf8("↺"), "reset"}, {QString::fromUtf8("⟲"), "reset"},
    {QString::fromUtf8("⟳"), "refresh"}, {QString::fromUtf8("↻"), "refresh"}, {QString::fromUtf8("…"), "more"}, {QString::fromUtf8("▸"), "chevronRight"}, {QString::fromUtf8("▾"), "chevronDown"},
    {QString::fromUtf8("▸▸"), "foldAll"}, {QString::fromUtf8("▾▾"), "unfoldAll"}, {QString::fromUtf8("▦"), "texture"}, {QString::fromUtf8("⇲"), "apply"}, {QString::fromUtf8("◉"), "select"},
    {QString::fromUtf8("▲"), "up"}, {QString::fromUtf8("▼"), "down"}, {QString::fromUtf8("✎"), "rename"}, {QString::fromUtf8("★"), "star"}, {QString::fromUtf8("📁"), "folder"},
    {QString::fromUtf8("💾"), "save"}, {QString::fromUtf8("⏱"), "clock"}, {QString::fromUtf8("⚙"), "gear"}, {QString::fromUtf8("👁"), "eye"}, {QString::fromUtf8("🔒"), "lock"},
    {QString::fromUtf8("✂"), "scissors"}, {QString::fromUtf8("✓"), "check"}, {QString::fromUtf8("⤢"), "expand"}, {QString::fromUtf8("⇄"), "swap"}, {QString::fromUtf8("⌫"), "clear"},
    {QString::fromUtf8("⬡"), "hex"}, {QString::fromUtf8("🔍"), "search"}, {QString::fromUtf8("📌"), "pin"}, {QString::fromUtf8("🎥"), "camera"}, {QString::fromUtf8("🖼"), "image"}, {QString::fromUtf8("◎"), "solo"},
    {QString::fromUtf8("⇋"), "symmetry"}, {QString::fromUtf8("🔗"), "link"}, {QString::fromUtf8("🌐"), "globe"}, {QString::fromUtf8("📷"), "camera"}};
  return G;
}

// a button's sign turned into its icon (once per text it is given: a panel that writes ▸ / ▾ as it folds gets the icon each time)
void convert(QAbstractButton* b) {
  const QString t = b->text(); if (t.isEmpty() || b->property("hhGlyphText").toString() == t) return;
  const QString whole = t.trimmed(); QString name = glyphIconName(whole), rest;
  if (name.isEmpty()) { const int sp = t.indexOf(' '); if (sp > 0 && sp <= 3) { name = glyphIconName(t.left(sp)); rest = t.mid(sp).trimmed(); } }
  if (name.isEmpty()) return;
  if (!b->icon().isNull() && !b->property("hhGlyphIcon").toBool() && !rest.isEmpty()) return;   // (a header with a picture of its own: its sign kept, the picture not taken away)
  b->setIcon(lineIcon(name)); if (b->iconSize().width() > 18 || b->iconSize().width() < 12) b->setIconSize(QSize(14, 14));
  b->setText(rest); b->setProperty("hhGlyphText", rest); b->setProperty("hhGlyphIcon", true);
  if (auto* tb = qobject_cast<QToolButton*>(b)) tb->setToolButtonStyle(rest.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
}
class GlyphFilter : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject* o, QEvent* e) override {
    const auto t = e->type();
    if (t == QEvent::Polish || t == QEvent::Show || t == QEvent::Paint) {
      if (auto* b = qobject_cast<QAbstractButton*>(o)) {
        // (only Qt's own buttons: one that paints itself would lose its text and show nothing)
        const char* cn = b->metaObject()->className();
        if (!qstrcmp(cn, "QPushButton") || !qstrcmp(cn, "QToolButton")) { const QString tx = b->text(); if (!tx.isEmpty() && (tx.at(0).unicode() > 0x2000 || tx.at(0) == '+' || tx.at(0).isSurrogate())) convert(b); } } }
    return false;
  }
};

}  // namespace

QIcon lineIcon(const QString& name) {
  static QHash<QString, QIcon> cache; if (auto it = cache.find(name); it != cache.end()) return it.value();
  QIcon ic; ic.addPixmap(render(name, QColor(0xd2, 0xd2, 0xd2)), QIcon::Normal); ic.addPixmap(render(name, QColor(0x5e, 0x5e, 0x5e)), QIcon::Disabled);
  ic.addPixmap(render(name, QColor(0xff, 0xff, 0xff)), QIcon::Active);
  cache.insert(name, ic); return ic;
}
QString glyphIconName(const QString& g) { QString k = g; k.remove(QChar(0xFE0F)); return glyphs().value(k); }   // (an emoji's variation sign — 🖼️ — ignored)
void installGlyphIcons(QApplication& app) { app.installEventFilter(new GlyphFilter(&app)); }

}  // namespace hm::ui
