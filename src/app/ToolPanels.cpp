#include "app/ToolPanels.h"
#include "core/Plural.h"
#include "scene/Pose.h"
#include "scene/Edit.h"
#include "app/BraidPanels.h"
#include "app/CrownPanels.h"
#include "app/ModPanels.h"
#include "app/ShellPanels.h"
#include <QSettings>
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QHash>
#include <QApplication>
#include <QCheckBox>
#include <QPushButton>
#include <QToolButton>
#include <set>
#include <QGridLayout>
#include <QMenu>
#include <QInputDialog>
#include "ui/Theme.h"
#include "ui/LineIcons.h"
#include <QSlider>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPointer>
#include <QKeyEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QScreen>
#include <QGuiApplication>
#include <QCursor>
#include <cmath>

namespace hm {

namespace {
// (the plain sliders — not the rows': a double click back to the value each had when first seen, Ctrl + drag finely)
class SliderAssist : public QObject {
public:
  using QObject::QObject;
  bool eventFilter(QObject* o, QEvent* e) override {
    auto* s = qobject_cast<QSlider*>(o); if (!s || s->property("srow").toBool()) return false;
    if (!s->property("def0").isValid()) s->setProperty("def0", s->value());
    if (e->type() == QEvent::MouseButtonDblClick) { s->setValue(s->property("def0").toInt()); emit s->sliderReleased(); return true; }
    if (e->type() != QEvent::MouseButtonPress && e->type() != QEvent::MouseMove && e->type() != QEvent::MouseButtonRelease) return false;
    auto* m = static_cast<QMouseEvent*>(e);
    if (e->type() == QEvent::MouseButtonPress && m->button() == Qt::LeftButton && (m->modifiers() & Qt::ControlModifier)) { s_ = s; x0_ = m->globalPosition().x(); v0_ = s->value(); return true; }
    if (s_ == s && e->type() == QEvent::MouseMove) { const double span = std::max(120, s->width()); s->setValue(int(std::lround(v0_ + (m->globalPosition().x() - x0_) / span * (s->maximum() - s->minimum()) * 0.1))); return true; }
    if (s_ == s && e->type() == QEvent::MouseButtonRelease) { s_ = nullptr; emit s->sliderReleased(); return true; }
    return false;
  }
private:
  QSlider* s_ = nullptr; double x0_ = 0, v0_ = 0;
};
// (every number field — a spin box: Ctrl held, press on it and drag left / right — the number scrolls with the pointer, a
// step per 4 px, Shift — a tenth of it; set as it goes (every 0.1 s), and on release. The author, 29.11: "press Ctrl on the
// number and scroll it by moving the cursor". A panel rebuilt under the drag: the field now at the press point goes on)
class SpinScrub : public QObject {
public:
  using QObject::QObject;
  static QAbstractSpinBox* spinOf(QObject* o) { for (QObject* x = o; x; x = x->parent()) { if (auto* s = qobject_cast<QAbstractSpinBox*>(x)) return s; if (x->isWidgetType() && static_cast<QWidget*>(x)->isWindow()) break; } return nullptr; }
  static double valueOf(QAbstractSpinBox* s) { if (auto* d = qobject_cast<QDoubleSpinBox*>(s)) return d->value(); if (auto* i = qobject_cast<QSpinBox*>(s)) return i->value(); return 0; }
  static double stepOf(QAbstractSpinBox* s) { if (auto* d = qobject_cast<QDoubleSpinBox*>(s)) return d->singleStep(); if (auto* i = qobject_cast<QSpinBox*>(s)) return i->singleStep(); return 1; }
  static void setOf(QAbstractSpinBox* s, double v) { if (auto* d = qobject_cast<QDoubleSpinBox*>(s)) d->setValue(v); else if (auto* i = qobject_cast<QSpinBox*>(s)) i->setValue(int(std::lround(v))); }
  bool eventFilter(QObject* o, QEvent* e) override {
    const QEvent::Type t = e->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::MouseMove && t != QEvent::MouseButtonRelease) return false;
    auto* m = static_cast<QMouseEvent*>(e);
    if (t == QEvent::MouseButtonPress) {
      if (on_ || m->button() != Qt::LeftButton || !(m->modifiers() & Qt::ControlModifier)) return false;
      QAbstractSpinBox* s = spinOf(o); if (!s || !s->isEnabled() || s->isReadOnly() || !(qobject_cast<QDoubleSpinBox*>(s) || qobject_cast<QSpinBox*>(s))) return false;
      on_ = true; s_ = s; press_ = m->globalPosition().toPoint(); x0_ = m->globalPosition().x(); v0_ = valueOf(s); step_ = stepOf(s); acc_ = 0; lastX_ = x0_; clock_.start();
      QApplication::setOverrideCursor(Qt::SizeHorCursor); return true; }
    if (!on_) return false;
    QAbstractSpinBox* s = s_; if (!s) { s = spinOf(QApplication::widgetAt(press_)); s_ = s; }   // (the panel rebuilt: the field at the press point now)
    const double x = m->globalPosition().x(); acc_ += (x - lastX_) * ((m->modifiers() & Qt::ShiftModifier) ? 0.1 : 1.0); lastX_ = x;
    if (s) setOf(s, v0_ + std::round(acc_ / 4) * step_);
    if (t == QEvent::MouseMove) { if (s && clock_.elapsed() > 100) { clock_.restart(); emit s->editingFinished(); } return true; }
    on_ = false; QApplication::restoreOverrideCursor(); if (s) emit s->editingFinished(); s_ = nullptr; return true;
  }
private:
  bool on_ = false; QPointer<QAbstractSpinBox> s_; QPoint press_; double x0_ = 0, v0_ = 0, step_ = 1, acc_ = 0, lastX_ = 0; QElapsedTimer clock_;
};
// (typing over a selection always replaces it — the author, 29.11: "selected the whole number 17.5 (the caret had been
// between 1 and 7), pressed 0 — got 107.5": the selection went, the caret stayed. What drops it was not found; so the
// selection the user made — by the mouse or the keys — is kept, and when a typed key finds it gone with the text as it was
// and nothing of the user's in between (a click, a caret key), it is put back first; each time logged in the session's record)
class SelKeep : public QObject {
public:
  using QObject::QObject;
  static QLineEdit* lineOf(QObject* o) { if (auto* l = qobject_cast<QLineEdit*>(o)) return l; if (auto* s = qobject_cast<QAbstractSpinBox*>(o)) return s->findChild<QLineEdit*>(); return nullptr; }
  bool eventFilter(QObject* o, QEvent* e) override {
    const QEvent::Type t = e->type();
    if (t != QEvent::MouseButtonPress && t != QEvent::MouseButtonRelease && t != QEvent::MouseButtonDblClick && t != QEvent::KeyPress && t != QEvent::KeyRelease) return false;
    QLineEdit* le = lineOf(o); if (!le || le->isReadOnly()) return false;
    if (t == QEvent::MouseButtonPress || t == QEvent::MouseButtonDblClick) { forget(); return false; }   // (the user's own click: whatever it makes is theirs)
    if (t == QEvent::MouseButtonRelease) { QTimer::singleShot(0, le, [this, le] { note(le); }); return false; }
    auto* k = static_cast<QKeyEvent*>(e);
    const bool caretKey = k->key() == Qt::Key_Left || k->key() == Qt::Key_Right || k->key() == Qt::Key_Home || k->key() == Qt::Key_End || k->key() == Qt::Key_Up || k->key() == Qt::Key_Down
                          || k->key() == Qt::Key_PageUp || k->key() == Qt::Key_PageDown || (k->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    if (t == QEvent::KeyRelease) { if (caretKey || k->key() == Qt::Key_Shift) QTimer::singleShot(0, le, [this, le] { note(le); }); return false; }
    if (caretKey) { forget(); return false; }
    const bool typing = (!k->text().isEmpty() && k->text().at(0).isPrint()) || k->key() == Qt::Key_Backspace || k->key() == Qt::Key_Delete;
    if (!typing || le != w_ || len_ <= 0) { if (typing) forget(); return false; }
    if (!le->hasSelectedText() && le->text() == text_) {
      le->setSelection(start_, len_);
      ui::devLog("selfix", {{"field", o->metaObject()->className()}, {"text", text_}, {"selected", le->selectedText()}, {"caret", le->cursorPosition()}, {"key", k->text()}});
    }
    forget(); return false;
  }
private:
  void note(QLineEdit* le) { if (!le->hasFocus()) { forget(); return; } w_ = le; text_ = le->text(); len_ = le->selectedText().size(); start_ = le->selectionStart(); }
  void forget() { w_ = nullptr; len_ = 0; }
  QPointer<QLineEdit> w_; QString text_; int start_ = 0, len_ = 0;
};
// (a button whose menu opens on the press — Navigation ▾ and the other drop-downs — tapped with the pen: 01.12 rec, the author: "I can't
//  press the button with the pen" — six taps on Navigation ▾, no menu; the mouse opened it at once. The pen's press opened the menu and
//  its release, delivered as a tablet event, closed it again at once. The pen's press on such a button now opens nothing; its release
//  opens the menu, as a click does)
class PenMenu : public QObject {
public:
  using QObject::QObject;
  static QToolButton* btnOf(QObject* o) { auto* b = qobject_cast<QToolButton*>(o); return b && b->isEnabled() && b->popupMode() == QToolButton::InstantPopup && b->menu() ? b : nullptr; }
  bool eventFilter(QObject* o, QEvent* e) override {
    const QEvent::Type t = e->type();
    const bool pen = t == QEvent::TabletPress || t == QEvent::TabletRelease
                     || ((t == QEvent::MouseButtonPress || t == QEvent::MouseButtonRelease || t == QEvent::MouseButtonDblClick) && static_cast<QMouseEvent*>(e)->source() != Qt::MouseEventNotSynthesized);
    if (!pen) return false;
    QToolButton* b = btnOf(o); if (!b) return false;
    if (t == QEvent::TabletPress || t == QEvent::MouseButtonPress || t == QEvent::MouseButtonDblClick) { down_ = b; e->accept(); return true; }
    if (down_ == b) { down_ = nullptr; QPointer<QToolButton> p(b); QTimer::singleShot(0, b, [p] { if (p) p->showMenu(); }); }
    e->accept(); return true;
  }
private:
  QPointer<QToolButton> down_;
};
}  // namespace
void installSliderAssist() { static bool done = false; if (done) return; done = true; qApp->installEventFilter(new SliderAssist(qApp)); qApp->installEventFilter(new SpinScrub(qApp)); qApp->installEventFilter(new SelKeep(qApp)); qApp->installEventFilter(new PenMenu(qApp)); }

SliderRow::SliderRow(const QString& label, double lo, double hi, double step, double value, std::function<QString(double)> fmt, QWidget* parent)
    : QWidget(parent), lo_(lo), hi_(hi), step_(step), fmt_(std::move(fmt)) {
  auto* h = new QHBoxLayout(this); h->setContentsMargins(0, 2, 0, 2); h->setSpacing(6);
  auto* l = new QLabel(label); l->setProperty("mut", true); l->setFixedWidth(96); if (label.isEmpty()) l->hide(); l_ = l;   // (no name: the slider takes its room)
  s_ = new QSlider(Qt::Horizontal); s_->setRange(0, int(std::lround((hi - lo) / step))); s_->setProperty("srow", true);
  v_ = new QLineEdit; v_->setFixedWidth(48); v_->setAlignment(Qt::AlignRight | Qt::AlignVCenter); v_->setFrame(false);
  v_->setStyleSheet("QLineEdit{color:#aaa;background:transparent;border:none} QLineEdit:focus{color:#eee;background:#1b1b1b;border:1px solid #4a6fb0;border-radius:3px}");
  v_->setToolTip(tr("Type a value (Enter); Ctrl + drag — finely"));
  h->addWidget(l); h->addWidget(s_, 1); h->addWidget(v_);
  setValue(value);
  // (its default: the value it first had in this run, unless setReset says otherwise)
  static QHash<QString, double> first; const QString key = label + "|" + QString::number(lo) + "|" + QString::number(hi);
  if (!first.contains(key)) first.insert(key, value); reset_ = first.value(key); hasReset_ = true;
  s_->installEventFilter(this); v_->installEventFilter(this);
  connect(s_, &QSlider::valueChanged, this, [this](int x) { hasExact_ = false; double v = fromPos(x); v_->setText(fmt_(v)); emit changed(v); if (!s_->isSliderDown() && !fine_) emit released(v); });   // (a click on the groove, the keys: done at once)
  connect(s_, &QSlider::sliderReleased, this, [this] { emit released(this->value()); });
  connect(v_, &QLineEdit::editingFinished, this, [this] { typed(); });
}
void SliderRow::setCompact() {
  const int lw = l_ && !l_->text().isEmpty() ? l_->fontMetrics().horizontalAdvance(l_->text()) + 4 : 0; if (l_) l_->setFixedWidth(lw);
  v_->setFixedWidth(42); s_->setMinimumWidth(36);
  setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
  setMinimumWidth(lw + 42 + 36 + 12); setMaximumWidth(260);
}
int SliderRow::toPos(double v) const {
  if (log_ && lo_ > 0 && hi_ > lo_) return int(std::lround(std::log(std::clamp(v, lo_, hi_) / lo_) / std::log(hi_ / lo_) * s_->maximum()));
  return int(std::lround((v - lo_) / step_));
}
double SliderRow::fromPos(int p) const {
  if (log_ && lo_ > 0 && hi_ > lo_) return lo_ * std::pow(hi_ / lo_, double(p) / std::max(1, s_->maximum()));
  return lo_ + p * step_;
}
// (the number shown against the value: what a typed number is divided by — 100 when it shows percent, …)
double SliderRow::shownK() const {
  auto num = [](const QString& s) { QRegularExpressionMatch m = QRegularExpression("[-+]?[0-9]*[.,]?[0-9]+(?:[eE][-+]?[0-9]+)?").match(s); return m.hasMatch() ? m.captured(0).replace(',', '.').toDouble() : 0.0; };
  for (double ref : {hi_, lo_, (lo_ + hi_) / 2}) { if (std::abs(ref) < 1e-12) continue; const double k = num(fmt_(ref)) / ref; if (std::isfinite(k) && std::abs(k) > 1e-9) return k; }
  return 1;
}
void SliderRow::typed() {
  QRegularExpressionMatch m = QRegularExpression("[-+]?[0-9]*[.,]?[0-9]+(?:[eE][-+]?[0-9]+)?").match(v_->text());
  if (!m.hasMatch()) { v_->setText(fmt_(value())); return; }
  const double v = std::clamp(m.captured(0).replace(',', '.').toDouble() / shownK(), std::min(lo_, hi_), std::max(lo_, hi_));
  setValue(v); exact_ = v; hasExact_ = true; v_->setText(fmt_(v)); v_->clearFocus(); emit changed(v); emit released(v);
}
void SliderRow::setLog(bool on) { const double v = value(); log_ = on; if (on) s_->setRange(0, 1000); setValue(v); }
void SliderRow::setReset(double v) { reset_ = v; hasReset_ = true; }
void SliderRow::setTip(const QString& t) { setToolTip(t); s_->setToolTip(t); }
double SliderRow::value() const { return hasExact_ ? exact_ : fromPos(s_->value()); }
bool SliderRow::eventFilter(QObject* o, QEvent* e) {
  if (o == s_ && hasReset_ && e->type() == QEvent::MouseButtonDblClick) { setValue(reset_); emit changed(reset_); emit released(reset_); return true; }
  if ((o == s_ || o == v_) && (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease)) {
    auto* m = static_cast<QMouseEvent*>(e);
    if (e->type() == QEvent::MouseButtonPress && m->button() == Qt::LeftButton && (m->modifiers() & Qt::ControlModifier)) {   // (Ctrl + drag: finely)
      fine_ = true; fineX0_ = m->globalPosition().x(); fineV0_ = log_ ? double(s_->value()) : value(); return true; }
    if (fine_ && e->type() == QEvent::MouseMove) {
      const double dx = m->globalPosition().x() - fineX0_, span = std::max(120, s_->width());
      if (log_) { QSignalBlocker b(s_); s_->setValue(int(std::lround(fineV0_ + dx / span * s_->maximum() * 0.1))); hasExact_ = false; const double v = fromPos(s_->value()); v_->setText(fmt_(v)); emit changed(v); }
      else { const double v = std::clamp(fineV0_ + dx / span * (hi_ - lo_) * 0.1, std::min(lo_, hi_), std::max(lo_, hi_)); setValue(v); exact_ = v; hasExact_ = true; emit changed(v); }
      return true; }
    if (fine_ && e->type() == QEvent::MouseButtonRelease) { fine_ = false; emit released(value()); return true; }
  }
  return QWidget::eventFilter(o, e);
}
void SliderRow::setValue(double v) { QSignalBlocker b(s_); s_->setValue(toPos(v)); hasExact_ = false; if (!v_->hasFocus()) v_->setText(fmt_(v)); }

namespace {
QLabel* h4(const QString& t) { auto* l = new QLabel(t); l->setProperty("h4", true); return l; }
QLabel* muted(const QString& t) { auto* l = new QLabel(t); l->setProperty("mut", true); l->setWordWrap(true); return l; }
QWidget* modes(const std::vector<std::tuple<QString, QString, QString>>& list, const QString& cur, std::function<void(const QString&)> set) {
  auto* w = new QWidget; auto* h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 6); h->setSpacing(4);
  for (auto& [k, lab, tip] : list) { auto* b = new QPushButton(lab); b->setCheckable(true); b->setChecked(k == cur); b->setToolTip(tip); QString kk = k; QObject::connect(b, &QPushButton::clicked, w, [set, kk] { set(kk); }); h->addWidget(b, 1); }
  return w;
}
QString pct(double v) { return QString("%1%").arg(int(std::lround(v * 100))); }
// the Curve tool's modes: Curve, Lock — drawn; Edges — a mesh's edges picked and made into curves (the Edges tool)
QWidget* curveModes(Viewport* vp) {
  const QString cur = vp->tool() == "edge" ? QString("edges") : vp->drawMode;
  return modes({{"curve", QObject::tr("Curve"), QObject::tr("Draw a plain curve: LMB — points, Esc — finish")},
                {"lock", QObject::tr("Lock"), QObject::tr("Draw a flat lock: the curve is its middle line, the circle at the cursor — its width")},
                {"edges", QObject::tr("Edges"), QObject::tr("Pick a mesh's edges (an imported or a converted mesh) and make curves of them — Path → curve, Mesh → curves & surfaces (V)")}},
               cur, [vp](const QString& k) { if (vp->drawingCurve() >= 0) vp->finishDrawing(); vp->drawMode = k; vp->setTool(k == "edges" ? "edge" : "draw"); vp->shellChanged(); emit vp->brushChanged(); });
}
}  // namespace

namespace {
// (Drawing Panels' grey "+": the kinds of panel in a fly-out under it — open while the pointer is over the "+" or over the
// fly-out, gone when it leaves both; as the Paint room's drawing modes. A click on a kind — a new panel of it)
class HgFly : public QFrame {
public:
  QRect anchor;
  static inline QPointer<HgFly> open;
  HgFly(QWidget* owner, std::function<void(const QString&)> pick) : QFrame(owner, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus) {
    setAttribute(Qt::WA_ShowWithoutActivating); setAttribute(Qt::WA_DeleteOnClose); setAttribute(Qt::WA_StyledBackground); setObjectName("hgFly");
    setStyleSheet("#hgFly{background:#262626;border:1px solid #5c5c5c} #hgFly QToolButton{padding:0;background:transparent;border:1px solid transparent;border-radius:6px}"
                  " #hgFly QToolButton:hover{background:#323232;border:1px solid #92776d}");
    auto* h = new QHBoxLayout(this); h->setContentsMargins(5, 5, 5, 5); h->setSpacing(3);
    for (auto [k, icon, tip] : std::initializer_list<std::tuple<const char*, const char*, const char*>>{
           {"bangs", "hgp_bangs", QT_TRANSLATE_NOOP("QObject", "Bangs panel")}, {"sideL", "hgp_sideL", QT_TRANSLATE_NOOP("QObject", "Side panel (left)")},
           {"sideR", "hgp_sideR", QT_TRANSLATE_NOOP("QObject", "Side panel (right)")}, {"back", "hgp_back", QT_TRANSLATE_NOOP("QObject", "Back panel")}}) {
      auto* b = new QToolButton; b->setIcon(ui::icon(icon)); b->setIconSize(QSize(40, 40)); b->setFixedSize(48, 48); b->setToolTip(QObject::tr(tip)); b->setFocusPolicy(Qt::NoFocus); h->addWidget(b);
      const QString key = k; QObject::connect(b, &QToolButton::clicked, this, [this, key, pick] { const auto f = pick; close(); f(key); }); }
    timer_.setInterval(30);
    QObject::connect(&timer_, &QTimer::timeout, this, [this] {
      const QPoint p = QCursor::pos();
      if (geometry().adjusted(-2, -2, 2, 2).contains(p) || anchor.contains(p) || QApplication::mouseButtons() != Qt::NoButton) return;
      close(); });
  }
  void showAt(QPoint at) {
    adjustSize(); if (QScreen* sc = QGuiApplication::screenAt(QCursor::pos())) { const QRect a = sc->availableGeometry(); at.setX(std::clamp(at.x(), a.left(), std::max(a.left(), a.right() - width()))); at.setY(std::clamp(at.y(), a.top(), std::max(a.top(), a.bottom() - height()))); }
    move(at); show(); open = this; timer_.start(); }
private:
  QTimer timer_;
};
// (a tool button that tells when the pointer comes over it)
class HoverTool : public QToolButton {
public:
  using QToolButton::QToolButton; std::function<void()> entered;
protected:
  void enterEvent(QEnterEvent* e) override { QToolButton::enterEvent(e); if (entered) entered(); }
};
QWidget* ownPanel(Viewport* vp, Scene* sc);
}  // namespace

// a cocoon (or a modifier of one) selected: the Shell modifiers menu is open whatever the tool — on top, the tool's own
// menu below it; the tool isn't switched
QWidget* buildToolPanel(Viewport* vp, Scene* sc) {
  if (vp->tool() == "guide") return buildShellPanel(vp, sc);
  QWidget* own = ownPanel(vp, sc);
  // 📌 a pinned modifier menu stays with every tool (that tool's menu goes below it)
  if (vp->tool() != "modifier" && QSettings().value("pinMod").toBool()) {
    auto* w = new QWidget; auto* v = new QVBoxLayout(w); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(0);
    v->addWidget(buildModPanel(vp, sc));
    if (own) { auto* f = new QFrame; f->setFixedHeight(1); f->setStyleSheet("background:#4a4a4a;margin:10px 0 8px"); v->addWidget(f); v->addWidget(own); }
    own = w;
  }
  return own;   // (a selected cocoon no longer brings the Shell modifiers panel into every tool: it is the Shell modifiers tool's own)
}

namespace {
QWidget* ownPanel(Viewport* vp, Scene* sc) {
  const QString& t = vp->tool();
  auto* w = new QWidget; auto* v = new QVBoxLayout(w); v->setSpacing(4);
  if (t == "brush") {
    v->addWidget(h4(QObject::tr("◍ Brush")));
    v->addWidget(modes({{"screen", QObject::tr("Screen"), QObject::tr("Everything inside the circle on screen moves, whatever its depth")},
                        {"surface", QObject::tr("Surface"), QObject::tr("Only what is near the touched point in 3D moves (the front-most hair under the cursor)")}},
                       vp->brushMode(), [vp](const QString& k) { vp->setBrushMode(k); emit vp->brushChanged(); }));
    auto* r = new SliderRow(QObject::tr("Radius"), 8, 400, 1, vp->brushR, [](double x) { return QString("%1px").arg(int(std::lround(x))); });
    auto* hd = new SliderRow(QObject::tr("Hardness"), 0, 1, 0.01, vp->brushHard, pct);
    QObject::connect(r, &SliderRow::changed, vp, [vp](double x) { vp->brushR = x; vp->requestUpdate(); });
    QObject::connect(hd, &SliderRow::changed, vp, [vp](double x) { vp->brushHard = x; vp->requestUpdate(); });
    v->addWidget(r); v->addWidget(hd);
    v->addWidget(muted(QObject::tr("Shift — smooth. Ctrl + drag — inflate the lock, Ctrl+Alt + drag — shrink it. With curves (or a disc) selected, only they are affected. Ctrl+RMB drag — radius / hardness.")));
  } else if (t == "draw") {
    v->addWidget(h4(QObject::tr("✎ Curve")));
    v->addWidget(curveModes(vp));
    if (vp->drawMode == "lock") {
      auto* r = new SliderRow(QObject::tr("Width"), 3, 400, 1, vp->ribR, [](double x) { return QString("%1px").arg(int(std::lround(x * 2))); });
      r->setTip(QObject::tr("Width of the lock at the next point, on the screen (the circle at the cursor). Ctrl + wheel or Ctrl+RMB drag in the viewport — the same"));
      QObject::connect(r, &SliderRow::changed, vp, [vp](double x) { vp->ribR = x; vp->shellChanged(); });
      v->addWidget(r);
      v->addWidget(muted(QObject::tr("LMB — points of the lock's middle line (each gets the circle's width there), Esc — finish. Ctrl + wheel / Ctrl+RMB drag — the width. Anchors of other curves selected before (Cursor, Shift + click): two — a flat lock starts between them, as wide as they are apart; three or more (across a lock) — a volume branch starts through all of them, its cross-section their ring. The first click only starts it; on Convert its curves go on from those anchors back along their curves (a common trunk). Then select the curve: its settings — profile smoothing, tip, Convert to 2 curves & a wall; select its anchors — width and rotation there.")));
    } else v->addWidget(muted(QObject::tr("LMB — the curve's points (on the head, or on the plane through the last point facing you), Esc / Enter — finish.")));
  } else if (t == "cut") {
    v->addWidget(h4(QObject::tr("✂ Scissors")));
    v->addWidget(modes({{"curve", QObject::tr("Curve"), QObject::tr("Cut curves: drag a line across them")},
                        {"surface", QObject::tr("NURBS surface"), QObject::tr("Cut a NURBS wall in two along a curve placed on it anchor by anchor — from one of its curves to the other, or from its top / bottom edge (or anywhere on it): an end not brought to an edge is carried there")},
                        {"ends", QObject::tr("Split ends"), QObject::tr("Click a curve: from there to its tip it splits into two branches (a Y curve). Ctrl+RMB drag — how far the ends spread")},
                        {"branches", QObject::tr("Branches"), QObject::tr("Click a lock that forks: each of its branches goes into a group of its own (the shared trunk stays), so each can get a cocoon with its own loops")}},
                       vp->cutMode, [vp, sc](const QString& k) {
                         vp->cutMode = k; if (k != "surface") vp->cancelSurfCut();
                         std::vector<int> w; for (int id : vp->selection().items) if (const Item* x = sc->item(id); x && x->type == ItemType::Surface) w.push_back(id);
                         if (k == "surface" && !vp->surfCutting() && w.size() == 1) vp->startSurfCut(w[0]);   // (a wall already selected — that one)
                         emit vp->brushChanged(); }));
    if (vp->cutMode == "ends") {
      auto* r = new SliderRow(QObject::tr("Spread"), 2, 300, 1, vp->splitR, [](double x) { return QString("%1px").arg(int(std::lround(x))); });
      r->setTip(QObject::tr("How far each end moves from where the tip was, in screen pixels (the circle at the cursor). Ctrl+RMB drag in the viewport — the same"));
      QObject::connect(r, &SliderRow::changed, vp, [vp](double x) { vp->splitR = x; vp->requestUpdate(); });
      v->addWidget(r);
      v->addWidget(muted(QObject::tr("Click a curve where its end should split: from there to the tip it becomes a Y curve — the curve and a new branch sharing its trunk; their ends spread apart (the preview shows both). A wall on one side stays with the curve, a wall on the other side goes over to the new branch; a tip shared with other curves splits too — each keeps the tip of its side. Ctrl+RMB drag — the spread (circle radius). Click near an anchor — the split starts there.")));
    } else if (vp->cutMode == "branches") {
      v->addWidget(muted(QObject::tr("Click a curve or a wall of a lock that forks into branches. The branch most strands go to stays in the lock's group; every other branch — the curves only its strands run along and the walls between them — goes into a group of its own right after it (Name_a, Name_b…). The trunk the branches share stays. A cocoon made of the whole lock keeps only its main branch; make a cocoon of each new group: its loops then go round that branch too. One step to undo.")));
    } else if (vp->cutMode == "surface") {
      v->addWidget(muted(vp->surfCutting() ? QObject::tr("Cutting the selected wall.") : QObject::tr("Click the NURBS wall to cut.")));
      v->addWidget(muted(QObject::tr("Click one of the wall's curves where the cut starts — on an anchor, or a new anchor goes in there keeping the curve's shape. Click on the wall to add anchors (they stick to it), click its other curve to end. Then: drag the anchors (the ends slide along the curves), RMB on the cut — insert an anchor, double click — delete one. The cut stays on the wall; anchors it needs to follow a bent wall are added. Enter (or Shift+RMB → Cut) — cut: the wall splits in two along a new curve. While cutting, the Shift+RMB menu holds only the cut. Backspace — undo the last anchor while placing, Esc — cancel.")));
      if (vp->surfCutReady() || vp->surfCutEdgeReady()) {   // (from curve to curve — or begun on the wall / its edge: from edge to edge)
        auto* bar = new QWidget; auto* bh = new QHBoxLayout(bar); bh->setContentsMargins(0, 6, 0, 0); bh->setSpacing(4);
        auto* ok = new QPushButton(QObject::tr("✂ Cut (Enter)")); ok->setProperty("primary", true); auto* no = new QPushButton(QObject::tr("Cancel (Esc)"));
        QObject::connect(ok, &QPushButton::clicked, vp, [vp] { vp->surfCutFinish(); });
        QObject::connect(no, &QPushButton::clicked, vp, [vp] { vp->cancelSurfCut(); emit vp->brushChanged(); });
        bh->addWidget(ok, 1); bh->addWidget(no); v->addWidget(bar);
      }
    } else {
      int n = 0; QString one; for (int id : vp->selection().items) if (const Item* c = sc->item(id); c && c->type == ItemType::Curve) { n++; one = c->name; }
      v->addWidget(muted(n ? QObject::tr("To cut: %1.").arg(n == 1 ? one : QObject::tr("%1 curves").arg(n)) : QObject::tr("No curve picked yet.")));
      v->addWidget(muted(QObject::tr("RMB on a curve picks it (Shift — add more; or select curves before). Then drag a line across it with LMB → pie: Split into two curves / Split, delete the upper part / Split, delete the lower part (upper — the part whose free end is higher). The shape is kept; a wall between two curves cut by the same stroke is cut too (cut the whole lock — it stays a lock), a wall with only one of its curves cut is deleted; guide hits and modifiers follow the pieces.")));
    }
  } else if (t == "edge") {
    // (the Mesh → curves settings: kept in the app's settings)
    static bool loaded = false;
    if (!loaded) { loaded = true; QSettings st; vp->m2c.maxC = st.value("m2c/maxC", 8).toInt(); vp->m2c.angle = st.value("m2c/angle", 30).toDouble(); vp->m2c.count = st.value("m2c/count", 6).toInt(); vp->m2c.root = st.value("m2c/root", "top").toString(); }
    v->addWidget(h4(QObject::tr("✎ Curve")));
    v->addWidget(curveModes(vp));
    v->addWidget(muted(QObject::tr("On an imported or a converted mesh: LMB — an edge, double click — the edge loop up to a fork, Shift — add, Ctrl — deselect (double click — the loop, drag — a box), Ctrl+Shift — the shortest path from the last picked edge. Esc — deselect. Shift+RMB — the path → a curve.")));
    const Item* em = sc->item(vp->edges.mesh); size_t n = em ? vp->edges.list.size() : 0;
    auto* st = new QLabel(n ? QObject::tr("%1 edge%2 on %3").arg(n).arg(n == 1 ? "" : hm::pl("s")).arg(em->name) : QObject::tr("No edges selected")); st->setStyleSheet("color:#ccc"); v->addWidget(st);
    auto* cv = new QPushButton(QObject::tr("∿ Path → curve")); cv->setProperty("primary", true); cv->setEnabled(n > 0);
    cv->setToolTip(QObject::tr("Every chain of the selected edges becomes a curve (chains meeting at a vertex share the anchor there). New curves go into the selected group, else into \"<mesh> paths\""));
    QObject::connect(cv, &QPushButton::clicked, vp, [vp] { vp->edgesToCurves(); });
    auto* cl = new QPushButton(QObject::tr("Deselect")); cl->setEnabled(n > 0); QObject::connect(cl, &QPushButton::clicked, vp, [vp] { vp->clearEdges(); });
    auto* bar = new QWidget; auto* bh = new QHBoxLayout(bar); bh->setContentsMargins(0, 4, 0, 4); bh->setSpacing(4); bh->addWidget(cv); bh->addWidget(cl); bh->addStretch(1); v->addWidget(bar);
    v->addWidget(h4(QObject::tr("◆ Mesh → curves & surfaces")));
    v->addWidget(muted(QObject::tr("Every separate part of the mesh is taken for a lock: curves run along its edges (the creases), walls between them. Quad meshes follow their edge loops; other meshes are sliced across. Everything goes into a new group.")));
    auto save = [vp] { QSettings st; st.setValue("m2c/maxC", vp->m2c.maxC); st.setValue("m2c/angle", vp->m2c.angle); st.setValue("m2c/count", vp->m2c.count); st.setValue("m2c/root", vp->m2c.root); };
    auto* r1 = new SliderRow(QObject::tr("Max curves around"), 3, 16, 1, vp->m2c.maxC, [](double x) { return QString::number(int(x)); });
    r1->setTip(QObject::tr("A lock with this many edge lines around it (or fewer) gets a curve on every one of them; more lines — only the creases"));
    QObject::connect(r1, &SliderRow::changed, vp, [vp](double x) { vp->m2c.maxC = int(x); }); QObject::connect(r1, &SliderRow::released, vp, [save](double) { save(); });
    auto* r2 = new SliderRow(QObject::tr("Crease angle"), 5, 90, 1, vp->m2c.angle, [](double x) { return QString("%1°").arg(int(x)); });
    r2->setTip(QObject::tr("Lines where the surface bends at least this much count as creases (edges of the lock)"));
    QObject::connect(r2, &SliderRow::changed, vp, [vp](double x) { vp->m2c.angle = x; }); QObject::connect(r2, &SliderRow::released, vp, [save](double) { save(); });
    auto* r3 = new SliderRow(QObject::tr("Smooth lock: curves"), 3, 12, 1, vp->m2c.count, [](double x) { return QString::number(int(x)); });
    r3->setTip(QObject::tr("A round lock without creases (or a mesh that isn't made of quads) gets this many curves around it"));
    QObject::connect(r3, &SliderRow::changed, vp, [vp](double x) { vp->m2c.count = int(x); }); QObject::connect(r3, &SliderRow::released, vp, [save](double) { save(); });
    v->addWidget(r1); v->addWidget(r2); v->addWidget(r3);
    v->addWidget(modes({{"top", QObject::tr("Root: top end"), QObject::tr("The highest end — hair hanging down")}, {"head", QObject::tr("Root: nearest the head"), QObject::tr("The end closest to the head surface — locks sticking up")}},
                       vp->m2c.root, [vp, save](const QString& k) { vp->m2c.root = k; save(); emit vp->brushChanged(); }));
    int mm = vp->convertibleMesh();
    auto* mb = new QPushButton(mm >= 0 ? QObject::tr("◆ Convert %1").arg(sc->item(mm)->name) : QObject::tr("◆ Convert (select a mesh)")); mb->setProperty("primary", true); mb->setEnabled(mm >= 0);
    QObject::connect(mb, &QPushButton::clicked, vp, [vp, mm] { vp->meshToCurves(mm); });
    v->addWidget(mb);
  } else if (t == "lockfix") {
    { static bool llLoaded = false; if (!llLoaded) { llLoaded = true; QSettings st; vp->llOpt.mode = locklines::Mode(std::clamp(st.value("ll/mode", 0).toInt(), 0, 2)); vp->llOpt.contrast = st.value("ll/contrast", 0.5).toDouble(); vp->llOpt.spur = st.value("ll/spur", 0.02).toDouble(); vp->llOpt.stitch = st.value("ll/stitch", 0.008).toDouble(); vp->llCocoon = st.value("ll/cocoon", false).toBool(); vp->llBulge = st.value("ll/bulge", true).toBool(); vp->llOpt.swapEnds = false; } }
    v->addWidget(h4(QObject::tr("◈ Lock lines")));
    v->addWidget(muted(QObject::tr("Generates the lock's curves from a mesh: the lines marked on it are found, thinned to their middle, the lock's ends are worked out and the lines meeting there sewn together. Select the lock's mesh (an imported one) and press Generate.")));
    auto save = [vp] { QSettings st; st.setValue("ll/mode", int(vp->llOpt.mode)); st.setValue("ll/contrast", vp->llOpt.contrast); st.setValue("ll/spur", vp->llOpt.spur); st.setValue("ll/stitch", vp->llOpt.stitch); st.setValue("ll/cocoon", vp->llCocoon); st.setValue("ll/bulge", vp->llBulge); };   // (the ends' swap: not kept — each start begins unswapped)
    const QString cur = vp->llOpt.mode == locklines::Mode::Polypaint ? "poly" : vp->llOpt.mode == locklines::Mode::HardEdges ? "hard" : "crease";
    v->addWidget(modes({{"poly", QObject::tr("Polypaint"), QObject::tr("The contrast lines painted on the mesh (vertex colours): the dark lines on a light lock, or the light ones on a dark")},
                        {"hard", QObject::tr("Hard edges"), QObject::tr("The edges the mesh keeps hard (the smoothing broken there)")},
                        {"crease", QObject::tr("Creases"), QObject::tr("The edges creased for subdivision")}},
                       cur, [vp, save](const QString& k) { vp->llOpt.mode = k == "poly" ? locklines::Mode::Polypaint : k == "hard" ? locklines::Mode::HardEdges : locklines::Mode::Creases; save(); emit vp->brushChanged(); }));
    if (vp->llOpt.mode == locklines::Mode::Polypaint) {
      auto* r1 = new SliderRow(QObject::tr("Contrast"), 0.1, 0.9, 0.01, vp->llOpt.contrast, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); });
      r1->setTip(QObject::tr("How far a vertex's brightness must lie from the mesh's usual colour to count as a line. Lower — thicker lines (and ones that merge), higher — only the darkest core"));
      QObject::connect(r1, &SliderRow::changed, vp, [vp](double x) { vp->llOpt.contrast = x; }); QObject::connect(r1, &SliderRow::released, vp, [save](double) { save(); });
      v->addWidget(r1);
    }
    auto* r2 = new SliderRow(QObject::tr("Cut short branches"), 0, 0.1, 0.002, vp->llOpt.spur, [](double x) { return QString("%1%").arg(x * 100, 0, 'f', 1); });
    r2->setTip(QObject::tr("Side branches that end free next to a junction and are shorter than this (a share of the lock's length) are cut off: the blots and the rough ends of the paint"));
    QObject::connect(r2, &SliderRow::changed, vp, [vp](double x) { vp->llOpt.spur = x; }); QObject::connect(r2, &SliderRow::released, vp, [save](double) { save(); });
    auto* r3 = new SliderRow(QObject::tr("Join ends within"), 0, 0.08, 0.001, vp->llOpt.stitch, [](double x) { return QString("%1%").arg(x * 100, 0, 'f', 1); });
    r3->setTip(QObject::tr("Line ends and junctions nearer to each other than this (a share of the lock's length) are one point: a gap in the paint closed. The lines meeting at the lock's tip are sewn anyway"));
    QObject::connect(r3, &SliderRow::changed, vp, [vp](double x) { vp->llOpt.stitch = x; }); QObject::connect(r3, &SliderRow::released, vp, [save](double) { save(); });
    v->addWidget(r2); v->addWidget(r3);
    auto* sw = new QCheckBox(QObject::tr("Swap root and tip")); sw->setChecked(vp->llOpt.swapEnds);
    sw->setToolTip(QObject::tr("The root is taken as the end where the lines start apart, the tip — where they come together. If it is guessed wrong, swap them"));
    QObject::connect(sw, &QCheckBox::toggled, vp, [vp, save](bool on) { vp->llOpt.swapEnds = on; save(); });
    auto* cc = new QCheckBox(QObject::tr("◍ Create a cocoon")); cc->setChecked(vp->llCocoon);
    cc->setToolTip(QObject::tr("Also make a live cocoon of the lock from the curves made"));
    QObject::connect(cc, &QCheckBox::toggled, vp, [vp, save](bool on) { vp->llCocoon = on; save(); });
    auto* bg = new QCheckBox(QObject::tr("Bulge — walls follow the mesh (up to 3)")); bg->setChecked(vp->llBulge);
    bg->setToolTip(QObject::tr("The curves are optimized and joined by walls (along the paths through the forks). On — each wall's Bulge (up to 3), its profile along the wall and its Width segments are fitted so it lies on the mesh; off — flat walls"));
    QObject::connect(bg, &QCheckBox::toggled, vp, [vp, save](bool on) { vp->llBulge = on; save(); });
    v->addWidget(sw); v->addWidget(bg); v->addWidget(cc);
    int mm = vp->convertibleMesh();
    auto* gb = new QPushButton(mm >= 0 ? QObject::tr("◈ Generate from %1").arg(sc->item(mm)->name) : QObject::tr("◈ Generate (select a mesh)")); gb->setProperty("primary", true); gb->setEnabled(mm >= 0);
    QObject::connect(gb, &QPushButton::clicked, vp, [vp, mm] { vp->lockLinesRun(mm); });
    v->addWidget(gb);
  } else if (t == "lockex") {
    v->addWidget(h4(QObject::tr("⇲ Lock Extrude")));
    v->addWidget(muted(QObject::tr("Click a flat lock (curves joined by walls in a row); Shift — add one more. Then drag:\nLMB ←→ — extrude away from the head / toward it (the tip stays welded), ↑↓ — the back's segments (curves in its middle, standing out: one — a pentagon across)\nRMB ←→ — the thickness narrowing at the root, ↑↓ — narrowing toward the tip\nAnother tool or another object — the extrusion is done.")));
    const lockex::Params P = vp->lockExParams();
    auto row = [&](const QString& lab, double lo, double hi, double step, double val, std::function<QString(double)> fmt, std::function<void(lockex::Params&, double)> set) {
      auto* r = new SliderRow(lab, lo, hi, step, val, fmt);
      QObject::connect(r, &SliderRow::changed, vp, [vp, set](double x) { lockex::Params q = vp->lockExParams(); set(q, x); vp->lockExSet(q); });
      v->addWidget(r); r->setEnabled(vp->lockExActive()); };
    row(QObject::tr("Thickness"), -2, 2, 0.01, P.d, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); }, [](lockex::Params& q, double x) { q.d = x; });
    row(QObject::tr("Back segments"), 1, 16, 1, P.segs, [](double x) { return QString::number(int(x)); }, [](lockex::Params& q, double x) { q.segs = int(x); });
    row(QObject::tr("Root narrowing"), 0, 1, 0.01, P.root, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); }, [](lockex::Params& q, double x) { q.root = x; });
    row(QObject::tr("Tip narrowing"), 0.02, 1, 0.01, P.tip, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); }, [](lockex::Params& q, double x) { q.tip = x; });
  } else if (t == "hguide") {
    v->addWidget(h4(QObject::tr("▦ Drawing Panels")));
    hguide::Guide* g = vp->hgGuide(); const bool has = g != nullptr; const int act = vp->hgActive();
    const QString btnCss = "QToolButton{padding:0;background:transparent;border:1px solid transparent;border-radius:5px} QToolButton:hover{border:1px solid #92776d} QToolButton:checked{background:#3a3340;border:1px solid #e0609a} QToolButton::menu-indicator{image:none}";
    // the panels: a card each (its kind's icon; LMB — work on it, RMB — delete it), the grey "+" last — the kinds open under it
    { std::vector<int> gids; for (auto& [id, it] : sc->items) if (hguide::isGuideGroup(*sc, id)) gids.push_back(id);   // (by id — the order they were made)
      auto* cw = new QWidget; auto* cg = new QGridLayout(cw); cg->setContentsMargins(0, 2, 0, 6); cg->setSpacing(4); int n = 0; const int perRow = 5;
      const QString cardCss = "QToolButton{padding:0;background:#262626;border:1px solid #3c3c3c;border-radius:6px} QToolButton:hover{border:1px solid #92776d} QToolButton:checked{background:#3a3340;border:2px solid #e0609a}";
      for (int gid : gids) {
        const Item* it = sc->item(gid); const QString pre = it->raw.value("hguide").toObject().value("preset").toString("bangs");
        auto* b = new QToolButton; b->setIcon(ui::icon("hgp_" + pre)); b->setIconSize(QSize(36, 36)); b->setFixedSize(46, 46); b->setCheckable(true); b->setChecked(gid == act);
        b->setFocusPolicy(Qt::NoFocus); b->setStyleSheet(cardCss); b->setContextMenuPolicy(Qt::CustomContextMenu);
        b->setToolTip(QObject::tr("%1 — click: work on it, RMB: delete it").arg(it->name));
        QObject::connect(b, &QToolButton::clicked, vp, [vp, gid] { vp->hgPick(gid); });
        QObject::connect(b, &QToolButton::customContextMenuRequested, vp, [vp, gid](const QPoint&) { QTimer::singleShot(0, vp, [vp, gid] { vp->hgDeletePanel(gid); }); });
        cg->addWidget(b, n / perRow, n % perRow); n++; }
      auto* add = new HoverTool; add->setIcon(ui::icon("hg_add")); add->setIconSize(QSize(36, 36)); add->setFixedSize(46, 46); add->setFocusPolicy(Qt::NoFocus); add->setStyleSheet(cardCss);
      add->setToolTip(QObject::tr("New panel — point at it and pick the kind: bangs, a side, the back"));
      auto openFly = [vp, add] {
        if (HgFly::open) { if (HgFly::open->anchor == QRect(add->mapToGlobal(QPoint(0, 0)), add->size())) return; HgFly::open->close(); }
        auto* f = new HgFly(add->window(), [vp](const QString& k) { vp->hgNew(k); });
        f->anchor = QRect(add->mapToGlobal(QPoint(0, 0)), add->size()); f->showAt(add->mapToGlobal(QPoint(0, add->height()))); };
      add->entered = openFly; QObject::connect(add, &QToolButton::clicked, add, openFly);
      cg->addWidget(add, n / perRow, n % perRow); cg->setColumnStretch(perRow, 1);
      v->addWidget(cw); }
    if (!has) {
      v->addWidget(muted(QObject::tr("Point at the grey + and pick a panel: bangs, a side, the back.")));
    } else {
      // the panel's four: its shape, drawing the locks, erase all drawn, delete the panel
      const bool shapeOn = vp->hgMode == "shape";
      auto* bar = new QWidget; auto* bh = new QHBoxLayout(bar); bh->setContentsMargins(0, 0, 0, 6); bh->setSpacing(3);
      auto ico = [&](const char* icon, const QString& tip) { auto* b = new QToolButton; b->setIcon(ui::icon(icon)); b->setIconSize(QSize(28, 28)); b->setFixedSize(34, 34); b->setToolTip(tip); b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet(btnCss); bh->addWidget(b); return b; };
      auto* sb = ico("hg_shape", QObject::tr("Shape: drag the panel's green points; its size and grid below")); sb->setCheckable(true); sb->setChecked(shapeOn);
      QObject::connect(sb, &QToolButton::clicked, vp, [vp] { vp->hgMode = "shape"; vp->topoChanged(); emit vp->brushChanged(); });
      auto* db = ico("hg_draw", QObject::tr("Draw the locks: LMB — the marker, Ctrl — erase, Shift+click — take a lock's colour, RMB in an outline or on its line — fill the lock")); db->setCheckable(true); db->setChecked(!shapeOn);
      QObject::connect(db, &QToolButton::clicked, vp, [vp] { vp->hgMode = "marker"; vp->topoChanged(); emit vp->brushChanged(); });
      auto* sep = new QFrame; sep->setFixedSize(1, 24); sep->setStyleSheet("background:#4a4a4a"); bh->addWidget(sep);
      auto* cb = ico("hg_clearall", QObject::tr("Erase all drawn on the panel — every layer"));
      QObject::connect(cb, &QToolButton::clicked, vp, [vp] { vp->hgMask("clearall"); });
      auto* xb = ico("rc_delete", QObject::tr("Delete the panel (the locks it made stay in its folder)"));
      QObject::connect(xb, &QToolButton::clicked, vp, [vp, act] { QTimer::singleShot(0, vp, [vp, act] { vp->hgDeletePanel(act); }); });
      bh->addStretch(1); v->addWidget(bar);
      auto* sy = new QCheckBox(QObject::tr("Symmetry")); sy->setChecked(vp->hgSym);
      sy->setToolTip(QObject::tr("On a symmetric panel (bangs, back): the marker and the dragged points mirrored across the head's middle"));
      QObject::connect(sy, &QCheckBox::toggled, vp, [vp](bool on) { vp->hgSym = on; });
      if (shapeOn) {
        v->addWidget(h4(QObject::tr("Shape")));
        auto* r = new SliderRow(QObject::tr("Soft"), 0, 4, 0.1, vp->hgSoft, [](double x) { return QString::number(x, 'f', 1); });
        r->setTip(QObject::tr("How far the neighbours of a dragged point follow it, in grid cells (0 — the point alone). The yellow circle round the point under the pointer shows the reach; [ / ], Ctrl + wheel or Ctrl + RMB drag change it"));
        QObject::connect(r, &SliderRow::changed, vp, [vp](double x) { vp->hgSoft = x; }); v->addWidget(r);
        v->addWidget(sy);
        const hguide::Params P = g->P;
        auto row = [&](const QString& lab, double lo, double hi, double step, double val, std::function<QString(double)> fmt, std::function<void(hguide::Params&, double)> set, const QString& tip) {
          auto* r = new SliderRow(lab, lo, hi, step, val, fmt); r->setTip(tip);
          QObject::connect(r, &SliderRow::changed, vp, [vp, set](double x) { hguide::Guide* gg = vp->hgGuide(); if (!gg) return; hguide::Params q = gg->P; set(q, x); vp->hgSetParams(q, false); });
          QObject::connect(r, &SliderRow::released, vp, [vp, set](double x) { hguide::Guide* gg = vp->hgGuide(); if (!gg) return; hguide::Params q = gg->P; set(q, x); vp->hgSetParams(q, true); });
          v->addWidget(r); };
        row(QObject::tr("Width"), 0.3, 2, 0.01, P.span, pct, [](hguide::Params& q, double x) { q.span = x; }, QObject::tr("How far round the head the panel reaches"));
        row(QObject::tr("Length"), 0, 3, 0.01, P.length, pct, [](hguide::Params& q, double x) { q.length = x; }, QObject::tr("How far the panel hangs below the head"));
        row(QObject::tr("Offset"), 0, 0.2, 0.002, P.offset, [](double x) { return QString("%1%").arg(x * 100, 0, 'f', 1); }, [](hguide::Params& q, double x) { q.offset = x; }, QObject::tr("The panel's distance from the head, a share of the head's height"));
        row(QObject::tr("Points across"), 2, 16, 1, P.cols, [](double x) { return QString::number(int(x)); }, [](hguide::Params& q, double x) { q.cols = int(x); }, QObject::tr("The panel's control points across (the moves made are kept)"));
        row(QObject::tr("Points down"), 2, 16, 1, P.rows, [](double x) { return QString::number(int(x)); }, [](hguide::Params& q, double x) { q.rows = int(x); }, QObject::tr("The panel's control points from the root to the tip (the moves made are kept)"));
      } else {
        // the drawing: marker / eraser, the mask's commands; the colours, the size, the layers; then the Crown and the locks
        v->addWidget(h4(QObject::tr("Draw")));
        // the colours: a swatch each (used on the mask — full, not yet — faint), the marker's ringed; + — a colour not used yet
        { std::set<int> used; for (int k : hguide::coloursUsed(*g)) used.insert(k > hguide::TWIN ? k - hguide::TWIN : k);
          int last = std::max(vp->hgColour, used.empty() ? 0 : *used.rbegin()); last = std::min(hguide::TWIN, std::max(12, ((last + 1 + 11) / 12) * 12));
          auto* pw = new QWidget; auto* gl = new QGridLayout(pw); gl->setContentsMargins(0, 0, 0, 4); gl->setSpacing(3);
          for (int k = 1; k <= last; k++) {
            auto* b = new QToolButton; b->setFixedSize(20, 20); b->setFocusPolicy(Qt::NoFocus); QColor c = hguide::colourOf(k); if (!used.count(k)) c.setAlpha(90);
            b->setStyleSheet(QString("QToolButton{background:%1;border:%2;border-radius:4px}").arg(c.name(QColor::HexArgb), k == vp->hgColour ? "2px solid #ffffff" : "1px solid #2a2a2a"));
            b->setToolTip(used.count(k) ? QObject::tr("Colour %1 — a lock on the mask").arg(k) : QObject::tr("Colour %1 — not used yet").arg(k));
            QObject::connect(b, &QToolButton::clicked, vp, [vp, k] { vp->hgColour = k; vp->hgMode = "marker"; vp->topoChanged(); emit vp->brushChanged(); });
            gl->addWidget(b, (k - 1) / 12, (k - 1) % 12); }
          auto* nb2 = new QToolButton; nb2->setText("+"); nb2->setFixedSize(20, 20); nb2->setFocusPolicy(Qt::NoFocus); nb2->setStyleSheet("QToolButton{color:#e8e8e8;font-weight:bold;font-size:14px;background:#2e2e2e;border:1px solid #5a5a5a;border-radius:4px;padding:0}"); nb2->setToolTip(QObject::tr("A colour not on the mask yet — the next lock"));
          QObject::connect(nb2, &QToolButton::clicked, vp, [vp] { vp->hgColour = vp->hgFreeColour(); vp->hgMode = "marker"; vp->topoChanged(); emit vp->brushChanged(); });
          gl->addWidget(nb2, (last - 1) / 12, 12);
          v->addWidget(pw); }
        auto* ne = new QCheckBox(QObject::tr("New colour every stroke")); ne->setChecked(vp->hgNewEach);
        ne->setToolTip(QObject::tr("Each stroke of the marker starts a lock of its own (a colour not used yet). Shift+click a lock — go on painting it"));
        QObject::connect(ne, &QCheckBox::toggled, vp, [vp](bool on) { vp->hgNewEach = on; }); v->addWidget(ne);
        auto* r = new SliderRow(QObject::tr("Size"), 2, 300, 1, vp->hgBrush, [](double x) { return QString("%1px").arg(int(std::lround(x))); });
        r->setTip(QObject::tr("The marker's radius on the screen. Ctrl+RMB drag in the viewport — the same"));
        QObject::connect(r, &SliderRow::changed, vp, [vp](double x) { vp->hgBrush = x; vp->topoChanged(); }); v->addWidget(r);
        v->addWidget(sy);
        v->addWidget(h4(QObject::tr("Layers")));
        for (int i = int(g->layers.size()) - 1; i >= 0; i--) {   // (the top of the list — the last one, as in a painting program)
          const auto& L = g->layers[size_t(i)]; const bool act = i == g->active;
          auto* row = new QWidget; auto* h = new QHBoxLayout(row); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(3);
          auto* eye = new QToolButton; eye->setIcon(ui::eyeIcon(L.visible)); eye->setIconSize(QSize(18, 18)); eye->setFixedSize(24, 24); eye->setFocusPolicy(Qt::NoFocus); eye->setStyleSheet("QToolButton{background:transparent;border:none}");
          eye->setToolTip(QObject::tr("Shown / hidden — a hidden layer is not drawn and gives no locks at Convert"));
          QObject::connect(eye, &QToolButton::clicked, vp, [vp, i] { vp->hgLayer("vis", i); });
          // (the Crown's label: this layer's locks go on over the Crown's area — not cut at its edge)
          auto* kb = new QToolButton; kb->setIcon(ui::lineIcon("crown")); kb->setIconSize(QSize(16, 16)); kb->setFixedSize(24, 24); kb->setCheckable(true); kb->setChecked(L.ignoreCrown); kb->setFocusPolicy(Qt::NoFocus);
          kb->setStyleSheet("QToolButton{background:transparent;border:none;border-radius:3px} QToolButton:checked{background:#5a4a2a}");
          kb->setToolTip(QObject::tr("Ignore the Crown: this layer's locks go on over the Crown's area instead of being cut at its edge"));
          QObject::connect(kb, &QToolButton::clicked, vp, [vp, i] { vp->hgLayer("igc", i); });
          auto* nb3 = new QPushButton(L.name); nb3->setCheckable(true); nb3->setChecked(act); nb3->setFocusPolicy(Qt::NoFocus); nb3->setContextMenuPolicy(Qt::CustomContextMenu);
          nb3->setToolTip(QObject::tr("Click — the layer the marker paints on (drawn on top). RMB — subtract the other layers, mirror, flip, clear, rename, delete"));
          nb3->setStyleSheet(act ? "QPushButton{text-align:left;padding:2px 6px;border:1px solid #e0609a;background:#3a3340;color:#fff}" : "QPushButton{text-align:left;padding:2px 6px}");
          QObject::connect(nb3, &QPushButton::clicked, vp, [vp, i] { vp->hgLayer("active", i); if (vp->hgMode == "shape") vp->hgMode = "marker"; emit vp->brushChanged(); });
          QObject::connect(nb3, &QPushButton::customContextMenuRequested, vp, [vp, nb3, i](const QPoint& at) {
            hguide::Guide* gg = vp->hgGuide(); if (!gg || i >= int(gg->layers.size())) return; QMenu m;
            auto* all = m.addAction(QObject::tr("Subtract the other layers")); all->setToolTip(QObject::tr("Where the other shown layers are painted, this one is cleared — the locks' borders meet"));
            QMenu* one = m.addMenu(QObject::tr("Subtract a layer")); std::vector<std::pair<QAction*, int>> ones;
            for (int j = 0; j < int(gg->layers.size()); j++) if (j != i) ones.push_back({one->addAction(gg->layers[size_t(j)].name), j});
            one->setEnabled(!ones.empty()); m.addSeparator();
            auto* kr = m.addAction(QObject::tr("Ignore the Crown")); kr->setCheckable(true); kr->setChecked(gg->layers[size_t(i)].ignoreCrown); m.addSeparator();
            auto* lr = m.addAction(QObject::tr("Mirror left → right")); auto* rl = m.addAction(QObject::tr("Mirror right → left")); auto* fl = m.addAction(QObject::tr("Flip left ↔ right"));
            lr->setToolTip(QObject::tr("Each colour goes over as its twin — a lock of its own on the other side")); m.addSeparator();
            auto* cl = m.addAction(QObject::tr("Clear the layer"));
            auto* rn = m.addAction(QObject::tr("Rename…")); auto* dl = m.addAction(QObject::tr("Delete")); dl->setEnabled(gg->layers.size() > 1);
            QAction* got = m.exec(nb3->mapToGlobal(at)); if (!got) return;
            if (got == kr) vp->hgLayer("igc", i);
            else if (got == lr) vp->hgLayer("mirror", i, "lr"); else if (got == rl) vp->hgLayer("mirror", i, "rl"); else if (got == fl) vp->hgLayer("mirror", i, "flip");
            else if (got == cl) vp->hgLayer("clear", i);
            else if (got == all) vp->hgLayer("sub", i);
            else if (got == rn) { bool ok = false; const QString nm = QInputDialog::getText(QApplication::activeWindow(), QObject::tr("Rename the layer"), QObject::tr("Name"), QLineEdit::Normal, gg->layers[size_t(i)].name, &ok); if (ok) vp->hgLayer("rename", i, nm); }
            else if (got == dl) vp->hgLayer("del", i);
            else for (auto& [a, j] : ones) if (got == a) vp->hgLayer("subone", i, QString::number(j)); });
          h->addWidget(eye); h->addWidget(nb3, 1); h->addWidget(kb); v->addWidget(row); }
        auto* al = new QPushButton(QString::fromUtf8("＋ ") + QObject::tr("Layer")); al->setToolTip(QObject::tr("A new empty layer on top — its locks may lie over the others'"));
        QObject::connect(al, &QPushButton::clicked, vp, [vp] { vp->hgLayer("add", -1); vp->hgColour = vp->hgFreeColour(); if (vp->hgMode == "shape") vp->hgMode = "marker"; emit vp->brushChanged(); });
        v->addWidget(al, 0, Qt::AlignLeft);
        v->addWidget(h4(QObject::tr("Locks")));
        auto* lf = new SliderRow(QObject::tr("Locks lift"), 0, 0.05, 0.0005, g->lift, [](double x) { return QString("%1%").arg(x * 100, 0, 'f', 2); });
        lf->setTip(QObject::tr("How far the locks stand off the panel, a share of the head's height"));
        QObject::connect(lf, &SliderRow::changed, vp, [vp](double x) { vp->hgSetLift(x, false); }); QObject::connect(lf, &SliderRow::released, vp, [vp](double x) { vp->hgSetLift(x, true); });
        v->addWidget(lf);
        // (the Crown (the author, 29.11): the slider fills the panel from its top — that area becomes a Crown at Convert; the locks
        // painted into it are cut at its edge and attached to its lower connector)
        auto* crw = new SliderRow(QObject::tr("Crown"), 0, 0.9, 0.005, g->crown, [](double x) { return x < 1e-9 ? QObject::tr("off") : QString("%1%").arg(x * 100, 0, 'f', 1); });
        crw->setTip(QObject::tr("The panel's top down to this share of its length becomes a Crown at Convert (pink). Locks painted into it are cut at its edge and attached to its lower connector — unless their layer ignores the Crown"));
        crw->setReset(0);
        QObject::connect(crw, &SliderRow::changed, vp, [vp](double x) { vp->hgSetCrown(x, false); }); QObject::connect(crw, &SliderRow::released, vp, [vp](double x) { vp->hgSetCrown(x, true); });
        v->addWidget(crw);
        // (the thickness the locks are made with — Lock Extrude's, at Convert; the cyan lines on the guide preview it)
        auto thick = [&](const QString& label, double lo, double hi, double st, double* val, std::function<QString(double)> fmt, const QString& tip, double reset) {
          auto* r = new SliderRow(label, lo, hi, st, *val, fmt); r->setTip(tip); r->setReset(reset);
          QObject::connect(r, &SliderRow::changed, vp, [vp, val](double x) { *val = x; vp->hgPreviewChanged(); }); v->addWidget(r); };
        thick(QObject::tr("Thickness"), -1, 2, 0.01, &vp->hgThick, [](double x) { return std::abs(x) < 1e-9 ? QObject::tr("flat") : QString("×%1").arg(x, 0, 'f', 2); },
              QObject::tr("The locks made thick at Convert: × each lock's mean width, + away from the head, − toward it; 0 — flat. The cyan lines show where the extruded side goes"), 0);
        thick(QObject::tr("Tip taper"), 0, 1, 0.01, &vp->hgTipTaper, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); },
              QObject::tr("The share of the length over which the thickness narrows to the tip"), 0.3);
        thick(QObject::tr("Root taper"), 0, 1, 0.01, &vp->hgRootTaper, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); },
              QObject::tr("How much the thickness narrows at the root (100% — to nothing there)"), 0);
        auto* cv = new QPushButton(g->made.empty() ? QObject::tr("Convert to locks (Enter)") : QObject::tr("Convert again (Enter)")); cv->setProperty("primary", true);
        cv->setToolTip(QObject::tr("Every colour of the mask becomes a lock: two curves along its edges and a flat wall between them, in the panel's group. Again — the locks this panel made before are replaced"));
        QObject::connect(cv, &QPushButton::clicked, vp, [vp] { vp->hgConvert(); }); v->addWidget(cv);
      }
    }
    v->addWidget(muted(QObject::tr("Drawing Panels. The cards above are the panels: LMB — work on one, RMB — delete it; the grey + — a new one (point at it, pick bangs, a side or the back); its rows run from the root (top) to the tip. Under the cards: Shape — drag the green points (Soft — the neighbours follow, Symmetry — the mirrored point too), the size and the grid of the panel; Draw — the marker: paint each lock in a colour of its own (the swatches; + — a colour not used yet; New colour every stroke — each stroke a lock). Colours may touch: each is still a lock of its own. Ctrl — erase, Shift+click — take a lock's colour to go on painting it. RMB inside a lock's outline or on its line — the lock filled (small gaps in the line close by themselves). A layer's RMB menu: mirror it left → right, right → left, flip it, clear it. A patch that splits lower down gives a lock for each branch; Symmetry paints the mirrored half as a lock of its own. The yellow lines show the locks Convert will make. Convert (Enter): each lock — two curves along its edges (one anchor at the tip) and a flat wall, in the panel's group. Crown: the panel's top (pink) becomes a Crown — the parting line along the top edge, the lower connector along the pink area's edge; the locks painted into it are cut there and their roots attached to the lower connector (a layer's crown label — its locks ignore the Crown). The panel and the mask stay: reshape, repaint and convert again — the locks are replaced. Erase all — every layer cleared; delete the panel — the locks it made stay in its folder.")));
  } else if (t == "braid") {
    delete w; return buildBraidPanel(vp, sc);
  } else if (t == "crown") {
    delete w; return buildCrownPanel(vp, sc);
  } else if (t == "pose") {   // ⟆ Pose lock: the selected locks' cores — their rest, their anchors added on bends
    v->addWidget(h4(QObject::tr("⟆ Pose lock")));
    std::set<int> cs; for (int id : vp->selection().items) { const Item* it = sc->item(id); if (!it) continue; if (pose::isCore(*it)) cs.insert(id); else if (const int l = pose::lockOf(*sc, id); l >= 0) if (const int c = pose::coreOf(*sc, l); c >= 0) cs.insert(c); }
    for (int a : vp->selection().anchors) for (int c : pose::cores(*sc)) if (const Item* ci = sc->item(c); ci && std::find(ci->anchors.begin(), ci->anchors.end(), a) != ci->anchors.end()) cs.insert(c);
    std::set<int> bare; for (int id : vp->selection().items) if (const int l = pose::lockOf(*sc, id); l >= 0 && pose::coreOf(*sc, l) < 0 && !(sc->item(id) && pose::isCore(*sc->item(id)))) bare.insert(l);
    for (int l : bare) { auto* mk = new QPushButton(QObject::tr("Make core: %1").arg(sc->item(l)->name)); mk->setToolTip(QObject::tr("A core curve through the lock's middle — move its anchors and the lock follows"));
      QObject::connect(mk, &QPushButton::clicked, vp, [vp, l] { vp->poseOpen(l); }); v->addWidget(mk); }
    if (cs.empty() && bare.empty()) v->addWidget(muted(QObject::tr("Select a lock")));
    for (int c : cs) {
      const Item* ci = sc->item(c); const QJsonObject P = ci->raw.value("pose").toObject(); const Item* lk = sc->item(P.value("lock").toInt(-1));
      v->addWidget(muted(QObject::tr("%1 — %2 anchors bound").arg(lk ? lk->name : QObject::tr("(no lock)")).arg(P.value("b").toArray().size() / 5)));
      auto* add = new QCheckBox(QObject::tr("Add anchors where it bends")); add->setChecked(P.value("add").toBool(true));
      add->setToolTip(QObject::tr("Where the core turns a piece of a lock curve between two of its anchors more than the angle below, an anchor is added in its middle — the curve bends with the core instead of cutting the corner"));
      QObject::connect(add, &QCheckBox::toggled, vp, [vp, c](bool on) { vp->runEdit([c, on](Scene& s, Selection&, const CurveCache&) { pose::setOption(s, c, "add", on); return QString(); }, false); });
      v->addWidget(add);
      auto* tl = new SliderRow(QObject::tr("Tolerance"), 0.1, 3, 0.05, P.value("tol").toDouble(0.002) * 100, [](double x) { return QString("%1%").arg(x, 0, 'f', 2); });
      tl->setReset(0.2); tl->setTip(QObject::tr("How far a curve may leave the lock's own course (× the core's length) before an anchor is added there — bigger: fewer anchors. Double-click — 0.2%"));
      QObject::connect(tl, &SliderRow::released, vp, [vp, c](double x) { vp->runEdit([c, x](Scene& s, Selection&, const CurveCache&) { pose::setOption(s, c, "tol", x / 100); return QString(); }, false); });
      v->addWidget(tl);
      // (the lock's thickness at the picked core anchors — the author, 05.12)
      { std::vector<int> as; for (int a : vp->selection().anchors) if (std::find(ci->anchors.begin(), ci->anchors.end(), a) != ci->anchors.end()) as.push_back(a);
        if (!as.empty()) {
          auto* wr = new SliderRow(QObject::tr("Thickness here"), 0.1, 3, 0.01, pose::widthOf(*sc, c, as.front()), [](double x) { return QString("×%1").arg(x, 0, 'f', 2); });
          wr->setReset(1); wr->setTip(QObject::tr("The lock's thickness round the core at the picked core anchors (%1), easing to the next ones — ×1 as it was bound. Double-click — ×1").arg(as.size()));
          QObject::connect(wr, &SliderRow::changed, vp, [vp, c, as](double x) { vp->poseSetWidth(c, as, x, false); });
          QObject::connect(wr, &SliderRow::released, vp, [vp, c, as](double x) { vp->poseSetWidth(c, as, x, true); });
          v->addWidget(wr); } }
      auto* rest = new QPushButton(QObject::tr("Set as rest")); rest->setToolTip(QObject::tr("The lock and the core as they are now become the rest pose: the core straightened again bends the lock from here"));
      QObject::connect(rest, &QPushButton::clicked, vp, [vp, c] { vp->runEdit([c](Scene& s, Selection&, const CurveCache& cc) { return pose::rebind(s, cc, c); }, false); });
      auto* del = new QPushButton(QObject::tr("Remove core")); del->setToolTip(QObject::tr("The core deleted — the lock stays as it is posed"));
      del->setToolTip(QObject::tr("The core deleted — the lock stays as it is posed; the anchors its curves can do without taken off"));
      QObject::connect(del, &QPushButton::clicked, vp, [vp, c] { vp->setSelectedItems({c}); vp->runEdit([c](Scene& s, Selection& sl, const CurveCache& cc) {
        const int lock = s.item(c) ? s.item(c)->raw.value("pose").toObject().value("lock").toInt(-1) : -1; const double L = pose::coreLength(s, cc, c);
        const int n = lock >= 0 ? pose::simplify(s, lock, 0.0025 * L) : 0; edit::deleteItems(s, cc, sl);
        return QObject::tr("Core removed%1").arg(n ? QObject::tr(" — %1 anchors the curves did without taken off").arg(n) : QString()); }, true); });
      auto* simp = new QPushButton(QObject::tr("Simplify")); simp->setToolTip(QObject::tr("The anchors the lock's curves can do without taken off (each one whose curves stay as they are without it)"));
      QObject::connect(simp, &QPushButton::clicked, vp, [vp, c] { vp->runEdit([c](Scene& s, Selection&, const CurveCache& cc) {
        const int lock = s.item(c) ? s.item(c)->raw.value("pose").toObject().value("lock").toInt(-1) : -1; const int n = lock >= 0 ? pose::simplify(s, lock, 0.0025 * pose::coreLength(s, cc, c)) : 0;
        return n ? QObject::tr("%1 anchors taken off").arg(n) : QObject::tr("Every anchor is needed"); }, true); });
      auto* row = new QWidget; auto* rl = new QHBoxLayout(row); rl->setContentsMargins(0, 0, 0, 0); rl->setSpacing(4); rl->addWidget(rest); rl->addWidget(simp); rl->addWidget(del); v->addWidget(row);
    }
  } else if (t == "modifier") {
    delete w; return buildModPanel(vp, sc);
  } else if (t == "cursor" || t == "move" || t == "rotate" || t == "gizmo" || (sc->room == "topo" && t.startsWith('t'))) {   // (the Topology room's tools: their options in the tools' own panel — no card here)
    delete w; return nullptr;
  } else {
    v->addWidget(h4(t));
    v->addWidget(muted(QObject::tr("This tool comes with the next parts of this rewrite.")));
  }
  v->addStretch(1);
  return w;
}
}  // namespace

}  // namespace hm
