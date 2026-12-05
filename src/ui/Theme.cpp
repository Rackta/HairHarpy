#include "ui/Theme.h"
#include <QApplication>
#include <QFile>
#include "ui/LineIcons.h"
#include <QFont>
#include <cmath>
#include <algorithm>
#include <QWidget>
#include <QEvent>
#include <QRegularExpression>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QAction>
#include <QMenu>
#include <QPushButton>
#include <QStyleFactory>
#include <QToolButton>

namespace hm::ui {

namespace {
const char* QSS = R"QSS(
* { font-family: "Segoe UI"; font-size: 12px; color: #cfcfcf; }
QMainWindow, QWidget#app, QDialog { background: #1e1e1e; }
QWidget[panel="true"] { background: #262626; }
QToolTip { background: #333; color: #ddd; border: 1px solid #555; padding: 3px 5px; }
QDockWidget { color: #d8d8dc; titlebar-close-icon: none; }
QDockWidget::title { background: #2b2b2e; padding: 3px 6px; border-bottom: 1px solid #3a3a3a; text-align: left; }
QDockWidget > QWidget { background: #262626; }
QMainWindow::separator { background: #333336; width: 4px; height: 4px; }
QMainWindow::separator:hover { background: #4f7fd0; }
QToolBar#barTop, QToolBar#bar2Tb { border: none; padding: 0; spacing: 0; background: #262626; }
QTabBar::tab { background: #2b2b2e; color: #b8b8be; padding: 3px 10px; border: 1px solid #3a3a3a; }
QTabBar::tab:selected { background: #2c3a55; color: #fff; border-color: #4f7fd0; }

QPushButton, QToolButton {
  background: #2e2e2e; color: #cfcfcf; border: 1px solid #444; border-radius: 4px; padding: 3px 8px;
}
QPushButton:hover, QToolButton:hover { background: #3a3a3a; }
QPushButton:disabled, QToolButton:disabled { color: #6a6a6a; border-color: #383838; }
QPushButton:checked, QToolButton:checked, QPushButton[on="true"] { background: #3a5585; border-color: #5f7fb8; color: #fff; }
QPushButton[primary="true"] { background: #2f5f3a; border-color: #4a8a57; }
QPushButton[primary="true"]:hover { background: #3a7046; }
QPushButton[danger="true"]:hover { background: #9a3a3a; border-color: #d06060; }
QPushButton[flat2="true"] { background: transparent; border-color: #3a3a3a; color: #8a8a8a; padding: 2px 6px; font-size: 11px; }
QPushButton[flat2="true"]:hover { background: #333; color: #cfcfcf; }
QToolButton::menu-indicator { image: none; width: 0; }

QPushButton[tool="true"] { background: transparent; border: 1px solid transparent; border-radius: 7px; padding: 0; }
QPushButton[tool="true"]:hover { border: 2px solid #92776d; }
QPushButton[tool="true"]:checked { background: transparent; border: 2px solid #cbbfb3; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit {
  background: #111; color: #fff; border: 1px solid #444; border-radius: 3px; padding: 2px 4px; selection-background-color: #3a5585;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { border-color: #4f7fd0; }
QComboBox { background: #1d1d1d; color: #cfcfcf; }
QComboBox QAbstractItemView { background: #262626; border: 1px solid #555; selection-background-color: #3d4b66; }
QCheckBox { spacing: 6px; }
QCheckBox::indicator { width: 13px; height: 13px; border: 1px solid #666; border-radius: 2px; background: #1b1b1b; }
QCheckBox::indicator:checked { background: #4f7fd0; border-color: #6f9fe8; }

QSlider::groove:horizontal { height: 4px; background: #444; border-radius: 2px; }
QSlider::sub-page:horizontal { background: #4f7fd0; border-radius: 2px; }
QSlider::handle:horizontal { width: 12px; height: 12px; margin: -5px 0; border-radius: 6px; background: #d8d8d8; }
QSlider::handle:horizontal:hover { background: #fff; }

QScrollBar:vertical { width: 8px; background: transparent; margin: 0; }
QScrollBar:horizontal { height: 8px; background: transparent; margin: 0; }
QScrollBar::handle:vertical, QScrollBar::handle:horizontal { background: #3f444c; border-radius: 3px; min-height: 20px; min-width: 20px; margin: 1px; }
QScrollBar::handle:hover { background: #5a616c; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QTreeWidget, QTreeView, QListWidget { background: #262626; border: none; outline: none; }
QTreeWidget::item, QListWidget::item { height: 23px; }
QTreeWidget::item:hover, QListWidget::item:hover { background: #2f2f2f; }
QTreeWidget::item:selected, QListWidget::item:selected { background: #3a5585; color: #fff; }

QMenu { background: #2b2b2b; border: 1px solid #555; padding: 4px; }
QMenu::item { padding: 4px 18px 4px 10px; border-radius: 3px; }
QMenu::item:selected { background: #3d4b66; }
QMenu::item:disabled { color: #666; }
QMenu::separator { height: 1px; background: #444; margin: 3px 2px; }

QProgressBar { background: #1b1b1b; border: 1px solid #3a3a3a; border-radius: 3px; height: 12px; text-align: center; color: #8fd6f2; font-size: 10px; }
QProgressBar::chunk { background: #3ec6f2; border-radius: 2px; }

QFrame[sep="true"] { background: #3a3a3a; }
QLabel[mut="true"] { color: #8a8a8a; }
QLabel[h4="true"] { color: #e2e2e2; font-weight: 600; }
QPushButton[hhSection="true"], QToolButton[hhSection="true"] { text-align: left; font-weight: 600; color: #dcdcdc; background: #2a2a2a; border: none; border-bottom: 1px solid #383838; border-radius: 3px; padding: 4px 6px; margin-top: 4px; }
QPushButton[hhSection="true"]:hover, QToolButton[hhSection="true"]:hover { background: #323232; color: #fff; }
QToolButton[hhSection="true"]:checked { background: #2a2a2a; }
QWidget#hhSectionBar { background: #2a2a2a; border-bottom: 1px solid #383838; border-radius: 3px; }
QSplitter::handle { background: #3a3a3a; }
QSplitter::handle:hover { background: #6f9fe8; }
)QSS";
}  // namespace

// ---- the palette's ramp and accents; a sheet's colours taken to them
namespace {
QColor snapColour(const QColor& c) {
  static const int ramp[] = {0x11, 0x16, 0x1b, 0x1e, 0x23, 0x26, 0x2a, 0x2e, 0x33, 0x3a, 0x44, 0x55, 0x66, 0x77, 0x8a, 0x9a, 0xaa, 0xbb, 0xcf, 0xdd, 0xee, 0xff};
  const int r = c.red(), g = c.green(), b = c.blue(), mx = std::max({r, g, b}), mn = std::min({r, g, b});
  if (mx - mn <= 14) {                                         // (a grey — slightly tinted ones too: the nearest step of the ramp)
    const int l = (r * 299 + g * 587 + b * 114) / 1000; int best = ramp[0]; for (int v : ramp) if (std::abs(v - l) < std::abs(best - l)) best = v; return QColor(best, best, best); }
  static const QColor fam[] = {pal::accent, pal::accentHi, pal::accentBg, pal::accentDeep, pal::accentText, QColor(0x94, 0x66, 0xbe), QColor(0x3d, 0x2f, 0x52)};
  static const QColor to[] = {pal::accent, pal::accentHi, pal::accentBg, pal::accentDeep, pal::accentText, pal::accent, pal::accentDeep};   // (the old lilac accent — the blue's)
  int bi = -1; double bd = 46; for (int i = 0; i < 7; i++) { const double d = std::sqrt(double((r - fam[i].red()) * (r - fam[i].red()) + (g - fam[i].green()) * (g - fam[i].green()) + (b - fam[i].blue()) * (b - fam[i].blue()))); if (d < bd) { bd = d; bi = i; } }
  return bi >= 0 ? to[bi] : c;
}
// (a panel's own sheet set: taken to the palette once — the result remembered, so setting it again ends the loop)
class StyleSnap : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject* o, QEvent* e) override {
    if (e->type() != QEvent::Polish && e->type() != QEvent::StyleChange) return false;
    auto* w = qobject_cast<QWidget*>(o); if (!w) return false;
    const QString s = w->styleSheet(); if (s.isEmpty() || w->property("hhCss").toString() == s) return false;
    const QString n = css(s); w->setProperty("hhCss", n); if (n != s) w->setStyleSheet(n);
    return false;
  }
};
}  // namespace

QString css(const QString& sheet) {
  // (#rgb / #rrggbb — not an object's name in a selector: "#dhead {", "#blk[float]")
  static const QRegularExpression re("#([0-9a-fA-F]{6}|[0-9a-fA-F]{3})(?![0-9a-zA-Z_-])(?!\\s*[\\{\\[:,])");
  QString out; out.reserve(sheet.size()); int last = 0;
  for (auto it = re.globalMatch(sheet); it.hasNext();) { const auto m = it.next(); out += sheet.mid(last, m.capturedStart() - last);
    QString h = m.captured(1); if (h.size() == 3) h = QString("%1%1%2%2%3%3").arg(h[0]).arg(h[1]).arg(h[2]);
    out += snapColour(QColor("#" + h)).name(); last = int(m.capturedEnd()); }
  out += sheet.mid(last); return out;
}
void applyTheme(QApplication& app) {
  app.setStyle(QStyleFactory::create("Fusion"));
  QPalette p;
  p.setColor(QPalette::Window, col::panel); p.setColor(QPalette::WindowText, col::txt);
  p.setColor(QPalette::Base, QColor(0x11, 0x11, 0x11)); p.setColor(QPalette::AlternateBase, col::panel2);
  p.setColor(QPalette::Text, col::txt); p.setColor(QPalette::Button, col::panel2); p.setColor(QPalette::ButtonText, col::txt);
  p.setColor(QPalette::Highlight, col::sel); p.setColor(QPalette::HighlightedText, Qt::white);
  p.setColor(QPalette::ToolTipBase, QColor(0x33, 0x33, 0x33)); p.setColor(QPalette::ToolTipText, QColor(0xdd, 0xdd, 0xdd));
  p.setColor(QPalette::PlaceholderText, col::mut);
  p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x66, 0x66, 0x66)); p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x66, 0x66, 0x66));
  app.setPalette(p);
  // (the interface is scaled by QT_SCALE_FACTOR — 0.9 by default: hinted to whole pixels at 12 px and then scaled, the letters' widths came out
  //  uneven — "Cam era", "geom etry". Hinted only vertically, their advances keep the font's own proportions at any scale)
  QFont f("Segoe UI"); f.setPixelSize(12); f.setHintingPreference(QFont::PreferVerticalHinting); f.setStyleStrategy(QFont::PreferAntialias); app.setFont(f);
  app.setStyleSheet(css(QString::fromUtf8(QSS)));
  app.installEventFilter(new StyleSnap(&app));                  // (the panels' own sheets: their colours to the palette)
  installGlyphIcons(app);                                       // (the buttons' typed signs — ＋ ✕ ⧉ ▾ 📁 … — drawn as one set of line icons)
}

QPixmap image(const QString& name) {
  if (name.startsWith("file:")) return QPixmap(name.mid(5));   // (a picture made at run time — an alpha's thumbnail on a pie ring: read anew each time)
  static QHash<QString, QPixmap> cache;
  auto it = cache.find(name); if (it != cache.end()) return *it;
  QPixmap pm;
  for (const char* ext : {"png", "jpg", "webp"}) { QString p = QString(":/img/%1.%2").arg(name, ext); if (QFile::exists(p)) { pm.load(p); break; } }
  cache.insert(name, pm);
  return pm;
}

QIcon icon(const QString& name) { return QIcon(image(name)); }

QMenu* moreMenu(QAbstractButton* b) {
  auto* m = new QMenu(b); m->setToolTipsVisible(true);
  if (auto* pb = qobject_cast<QPushButton*>(b)) pb->setMenu(m);
  else if (auto* tb = qobject_cast<QToolButton*>(b)) { tb->setMenu(m); tb->setPopupMode(QToolButton::InstantPopup); }
  return m;
}
QAction* menuItem(QMenu* m, const QString& text, const QString& tip, QObject* ctx, std::function<void()> f, const QString& icon) {
  QAction* a = m->addAction(text); a->setToolTip(tip); if (!icon.isEmpty()) a->setIcon(ui::icon(icon));
  if (f) QObject::connect(a, &QAction::triggered, ctx ? ctx : static_cast<QObject*>(m), [f] { f(); });
  return a;
}
QPushButton* moreButton(const QString& tip, QMenu** menu) {
  auto* b = new QPushButton; b->setIcon(ui::icon("ic_more")); b->setIconSize(QSize(18, 18)); b->setToolTip(tip); b->setFocusPolicy(Qt::NoFocus); b->setFixedWidth(40);
  if (menu) *menu = moreMenu(b);
  return b;
}

QCursor badgeCursor(const QString& name) {
  static QHash<QString, QCursor> cache; if (auto it = cache.find(name); it != cache.end()) return *it;
  const qreal k = 2;                                            // (drawn at twice the size: sharp on a scaled screen)
  QPixmap pm(int(48 * k), int(48 * k)); pm.fill(Qt::transparent); pm.setDevicePixelRatio(k);
  QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.setRenderHint(QPainter::SmoothPixmapTransform);
  QPolygonF arrow; arrow << QPointF(1, 1) << QPointF(1, 22) << QPointF(6, 17.2) << QPointF(9.6, 25.4) << QPointF(13, 24) << QPointF(9.4, 15.9) << QPointF(16, 15.9);
  p.setPen(QPen(Qt::black, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); p.setBrush(Qt::white); p.drawPolygon(arrow);
  QPixmap b = image(name); if (!b.isNull()) p.drawPixmap(QRectF(15, 15, 30, 30), b, QRectF(b.rect()));
  p.end();
  QCursor c(pm, 1, 1); cache.insert(name, c); return c;
}

QPixmap eyePix(bool open, const QColor& c) {
  static QHash<QString, QPixmap> cache; QString key = QString("%1%2").arg(open).arg(c.rgba());
  if (auto it = cache.find(key); it != cache.end()) return *it;
  const int S = 16, K = 3; QPixmap pm(S * K, S * K); pm.fill(Qt::transparent);
  QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing); p.scale(K, K);
  QPen pen(c, 1.3); pen.setCapStyle(Qt::RoundCap); pen.setJoinStyle(Qt::RoundJoin); p.setPen(pen); p.setBrush(Qt::NoBrush);
  if (open) {
    QPainterPath e; e.moveTo(1.5, 8); e.quadTo(8, 1.5, 14.5, 8); e.quadTo(8, 14.5, 1.5, 8); p.drawPath(e);
    p.setBrush(c); p.setPen(Qt::NoPen); p.drawEllipse(QPointF(8, 8), 2.4, 2.4);
  } else {
    QPainterPath l; l.moveTo(1.5, 7); l.quadTo(8, 12.5, 14.5, 7); p.drawPath(l);
    for (double x : {4.0, 8.0, 12.0}) { double y = x == 8.0 ? 9.8 : 9.0; p.drawLine(QPointF(x, y), QPointF(x + (x - 8) * 0.12, y + 2.2)); }
  }
  p.end(); pm.setDevicePixelRatio(K);
  cache.insert(key, pm); return pm;
}
QIcon eyeIcon(bool open) { return QIcon(eyePix(open)); }

}  // namespace hm::ui
