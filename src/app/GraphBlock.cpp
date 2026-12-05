#include "app/GraphBlock.h"
#include "app/ToolPanels.h"
#include "scene/Braid.h"
#include "view/Viewport.h"
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>

namespace hm {

GraphEdit::GraphEdit(Pts p, Hnd h, int mode, double ymax, std::function<void(const Pts&, const Hnd&)> live, std::function<void()> done)
    : pts_(std::move(p)), h_(std::move(h)), mode_(mode), ymax_(ymax), live_(std::move(live)), done_(std::move(done)) {
  setMinimumHeight(140); setMouseTracking(true); setCursor(Qt::CrossCursor);
  if (mode_ == pgraph::Handles && h_.size() != pts_.size()) h_ = pgraph::autoHandles(pts_, 1, pgraph::Smooth);
}
QRectF GraphEdit::field() const { return QRectF(14, 10, width() - 28, height() - 32); }
QPointF GraphEdit::at(double t, double k) const { const QRectF f = field(); return {f.left() + t * f.width(), f.bottom() - k / ymax_ * f.height()}; }
std::array<double, 2> GraphEdit::val(const QPointF& p, bool clampIt) const {
  const QRectF f = field(); const double t = (p.x() - f.left()) / f.width(), k = (f.bottom() - p.y()) / f.height() * ymax_;
  return clampIt ? std::array<double, 2>{std::clamp(t, 0.0, 1.0), std::clamp(k, 0.0, ymax_)} : std::array<double, 2>{t, k};
}
QPointF GraphEdit::handlePt(int i, int part) const {
  const auto& a = pts_[size_t(i)]; const auto& h = h_[size_t(i)];
  return part == 1 ? at(a[0] + h[0], a[1] + h[1]) : at(a[0] + h[2], a[1] + h[3]);
}
GraphEdit::Hit GraphEdit::near(const QPointF& p) const {
  Hit best; double bd = 9;
  auto test = [&](const QPointF& q, int i, int part) { const double d = std::hypot(q.x() - p.x(), q.y() - p.y()); if (d < bd) { bd = d; best = {i, part}; } };
  for (size_t i = 0; i < pts_.size(); i++) test(at(pts_[i][0], pts_[i][1]), int(i), 0);
  if (handles()) for (size_t i = 0; i < pts_.size(); i++) { if (i > 0) test(handlePt(int(i), 1), int(i), 1); if (i + 1 < pts_.size()) test(handlePt(int(i), 2), int(i), 2); }
  return best;
}
void GraphEdit::paintEvent(QPaintEvent*) {
  QPainter g(this); g.setRenderHint(QPainter::Antialiasing); const QRectF f = field();
  g.fillRect(rect(), QColor(0x22, 0x22, 0x24));
  g.setPen(QPen(QColor(0x3a, 0x3a, 0x40), 1, Qt::DashLine)); g.drawLine(at(0, 1), at(1, 1));   // (×1)
  g.setPen(QPen(QColor(0xe8, 0xe8, 0xec), 2.4)); g.drawLine(QPointF(f.left(), f.top()), QPointF(f.left(), f.bottom())); g.drawLine(QPointF(f.right(), f.top()), QPointF(f.right(), f.bottom()));
  g.drawLine(QPointF(f.left(), f.bottom()), QPointF(f.right(), f.bottom()));
  g.save(); g.setClipRect(rect());
  QPainterPath path; for (int i = 0; i <= 160; i++) { const double t = i / 160.0; const QPointF q = at(t, pgraph::eval(pts_, t, sm_, mode_, &h_)); if (i) path.lineTo(q); else path.moveTo(q); }
  g.setPen(QPen(QColor(0x5b, 0x6e, 0xe1), 3, Qt::SolidLine, Qt::RoundCap)); g.setBrush(Qt::NoBrush); g.drawPath(path);
  if (handles()) for (size_t i = 0; i < pts_.size(); i++) {   // (the handles: a line from the anchor to each knob)
    const QPointF a = at(pts_[i][0], pts_[i][1]);
    for (int part : {1, 2}) { if ((part == 1 && i == 0) || (part == 2 && i + 1 == pts_.size())) continue; const QPointF q = handlePt(int(i), part);
      const bool hot = (hot_.i == int(i) && hot_.part == part) || (drag_.i == int(i) && drag_.part == part);
      g.setPen(QPen(QColor(0xa8, 0xa8, 0xb4), 1.2)); g.drawLine(a, q);
      g.setPen(QPen(QColor(0xff, 0xff, 0xff), 1)); g.setBrush(hot ? QColor(0xff, 0xc8, 0x5a) : QColor(0x2a, 0x2a, 0x30)); g.drawRect(QRectF(q.x() - 3.5, q.y() - 3.5, 7, 7)); } }
  for (size_t i = 0; i < pts_.size(); i++) { const QPointF q = at(pts_[i][0], pts_[i][1]); const bool hot = (hot_.i == int(i) && hot_.part == 0) || (drag_.i == int(i) && drag_.part == 0);
    g.setPen(QPen(QColor(0xff, 0xff, 0xff), 1.2)); g.setBrush(hot ? QColor(0xff, 0xc8, 0x5a) : QColor(0x5b, 0x6e, 0xe1)); g.drawEllipse(q, hot ? 5.5 : 4.5, hot ? 5.5 : 4.5); }
  g.restore();
  g.setPen(QColor(0xc8, 0xc8, 0xd0)); QFont ft = font(); ft.setPointSizeF(ft.pointSizeF() * 0.9); g.setFont(ft);
  g.drawText(QRectF(f.left() - 10, f.bottom() + 3, 60, 16), Qt::AlignLeft, QObject::tr("start")); g.drawText(QRectF(f.right() - 50, f.bottom() + 3, 60, 16), Qt::AlignRight, QObject::tr("end"));
  if (const Hit h = drag_.i >= 0 ? drag_ : hot_; h.i >= 0 && size_t(h.i) < pts_.size() && h.part == 0)
    g.drawText(QRectF(f.left() + 6, f.top() + 2, f.width() - 12, 16), Qt::AlignRight, QString("×%1 · %2%").arg(pts_[size_t(h.i)][1], 0, 'f', 2).arg(int(std::lround(pts_[size_t(h.i)][0] * 100))));
}
void GraphEdit::mousePressEvent(QMouseEvent* e) {
  const Hit h = near(e->position());
  if (e->button() == Qt::RightButton) { if (h.part == 0) del(h.i); else if (h.i >= 0) { drag_ = h; brk_ = true; } return; }   // (RMB on a handle: dragged alone — a sharp corner; the author, 29.11)
  if (e->button() != Qt::LeftButton) return;
  if (h.i >= 0) { drag_ = h; return; }
  const auto q = val(e->position()); if (q[0] <= 0.005 || q[0] >= 0.995) return;
  // (a new anchor: in Handles its handles along the curve as it runs there, a third of the way to its neighbours)
  double m = 0; if (handles()) { const double e2 = 1e-4; m = (pgraph::eval(pts_, q[0] + e2, sm_, mode_, &h_) - pgraph::eval(pts_, q[0] - e2, sm_, mode_, &h_)) / (2 * e2); }
  size_t at = 0; while (at < pts_.size() && pts_[at][0] < q[0]) at++;
  pts_.insert(pts_.begin() + long(at), q);
  if (handles() || mode_ == pgraph::Handles) {
    const double dl = at > 0 ? (q[0] - pts_[at - 1][0]) / 3 : 0, dr = at + 1 < pts_.size() ? (pts_[at + 1][0] - q[0]) / 3 : 0;
    h_.insert(h_.begin() + long(std::min(at, h_.size())), {-dl, -dl * m, dr, dr * m}); }
  drag_ = {int(at), 0}; live_(pts_, h_); update();
}
void GraphEdit::mouseDoubleClickEvent(QMouseEvent* e) { const Hit h = near(e->position()); if (h.part == 0) del(h.i); }
void GraphEdit::mouseMoveEvent(QMouseEvent* e) {
  if (drag_.i < 0) { const Hit h = near(e->position()); if (h.i != hot_.i || h.part != hot_.part) { hot_ = h; update(); } return; }
  const size_t i = size_t(drag_.i);
  if (drag_.part == 0) {
    auto q = val(e->position());
    if (i == 0) q[0] = 0; else if (i + 1 == pts_.size()) q[0] = 1; else q[0] = std::clamp(q[0], pts_[i - 1][0] + 0.01, pts_[i + 1][0] - 0.01);
    pts_[i] = q;
  } else {   // (a handle: its end where the pointer is; the other one of the anchor turned to stay in line, unless Alt)
    const auto q = val(e->position(), false); auto& h = h_[i];
    double dt = q[0] - pts_[i][0], dk = q[1] - pts_[i][1];
    if (drag_.part == 1) dt = std::clamp(dt, i > 0 ? pts_[i - 1][0] - pts_[i][0] : 0.0, 0.0); else dt = std::clamp(dt, 0.0, i + 1 < pts_.size() ? pts_[i + 1][0] - pts_[i][0] : 0.0);   // (no further than the next anchor along: the graph one value at each place)
    if (drag_.part == 1) { h[0] = dt; h[1] = dk; } else { h[2] = dt; h[3] = dk; }
    const bool other = drag_.part == 1 ? i + 1 < pts_.size() : i > 0;
    if (other && !(e->modifiers() & Qt::AltModifier) && !brk_) {
      const QPointF a = at(pts_[i][0], pts_[i][1]), me = handlePt(int(i), drag_.part), op = handlePt(int(i), drag_.part == 1 ? 2 : 1);
      const double len = std::hypot(op.x() - a.x(), op.y() - a.y()), ml = std::hypot(me.x() - a.x(), me.y() - a.y());
      if (ml > 1e-6) { const QPointF dir((a.x() - me.x()) / ml, (a.y() - me.y()) / ml); const auto o = val(QPointF(a.x() + dir.x() * len, a.y() + dir.y() * len), false);
        const double ot = o[0] - pts_[i][0], ok = o[1] - pts_[i][1];
        if (drag_.part == 1) { h[2] = std::clamp(ot, 0.0, pts_[i + 1][0] - pts_[i][0]); h[3] = ok; } else { h[0] = std::clamp(ot, pts_[i - 1][0] - pts_[i][0], 0.0); h[1] = ok; } } }
  }
  live_(pts_, h_); update();
}
void GraphEdit::mouseReleaseEvent(QMouseEvent*) { brk_ = false; if (drag_.i >= 0) { drag_ = {}; done_(); update(); } }
void GraphEdit::leaveEvent(QEvent*) { hot_ = {}; update(); }
void GraphEdit::del(int i) {
  if (i <= 0 || i + 1 >= int(pts_.size())) return;
  pts_.erase(pts_.begin() + i); if (size_t(i) < h_.size()) h_.erase(h_.begin() + i);
  hot_ = {}; live_(pts_, h_); done_(); update();
}

namespace {
void setPv(Scene& sc, int id, const QString& k, const QJsonValue& v) { Item* it = sc.item(id); if (!it) return; QJsonObject p = it->raw.value("p").toObject(); if (v.isUndefined()) p.remove(k); else p.insert(k, v); it->raw.insert("p", p); }
}  // namespace

void addGraphBlock(QVBoxLayout* v, Viewport* vp, Scene* sc, int id, const std::vector<GraphKey>& keys, QString& cur, std::function<void()> done) {
  const Item* it = sc->item(id); if (!it || keys.empty()) return;
  const QJsonObject pj = it->raw.value("p").toObject();
  const GraphKey* K = &keys[0]; for (auto& k : keys) if (k.key == cur) K = &k;
  const GraphKey key = *K; QString* curP = &cur; const QString modeKey = key.key + "Mode";
  auto* hd = new QLabel(QObject::tr("Graphs")); hd->setProperty("h4", true); hd->setStyleSheet("margin-top:4px"); v->addWidget(hd);
  // (the choice: a button each; ⌇ — that setting has a graph)
  auto* which = new QWidget; auto* wl = new QGridLayout(which); wl->setContentsMargins(0, 0, 0, 0); wl->setSpacing(3);
  const int cols = keys.size() > 4 ? 3 : int(keys.size()); int i = 0;
  for (auto& k : keys) { const bool used = !k.base && pj.value(k.key).toArray().size() >= 2;
    auto* b = new QPushButton(k.label + (used ? " ⌇" : QString())); b->setFocusPolicy(Qt::NoFocus); b->setCheckable(true); b->setChecked(k.key == key.key);
    b->setToolTip(QObject::tr("The graph of %1 along the lock (× the setting)%2").arg(k.label, used ? QObject::tr(" — set") : QString()));
    const QString kk = k.key; QObject::connect(b, &QPushButton::clicked, vp, [vp, curP, kk] { *curP = kk; emit vp->brushChanged(); });
    wl->addWidget(b, i / cols, i % cols); i++; }
  v->addWidget(which);
  pgraph::Hnd hnd; pgraph::Pts pts = pgraph::read(pj.value(key.key), key.ymax, &hnd); if (pts.size() < 2) { pts = {{0, 1}, {1, 1}}; hnd.clear(); }
  const int mode = std::clamp(pj.value(modeKey).toInt(pgraph::Smooth), 0, 2);
  const double sm = pj.value(key.smKey).isDouble() ? std::clamp(pj.value(key.smKey).toDouble(), 0.0, 1.0) : 1.0;
  // (the mode: Smooth / Round / Handles — switched to Handles, the anchors get handles that keep the curve as it is)
  { auto* mw = new QWidget; auto* ml = new QHBoxLayout(mw); ml->setContentsMargins(0, 0, 0, 0); ml->setSpacing(3);
    const std::pair<QString, QString> M[3] = {{QObject::tr("Smooth"), QObject::tr("A smooth curve through the points that never swings past them (Smoothing — toward straight lines)")},
                                              {QObject::tr("Round"), QObject::tr("A rounded curve through the points: it swings past them as a drawn curve does (Smoothing — toward straight lines)")},
                                              {QObject::tr("Handles"), QObject::tr("Each anchor has two handles: drag a handle — the other stays in line (its own length kept); Alt + drag — that handle alone (a corner)")}};
    for (int k = 0; k < 3; k++) { auto* b = new QPushButton(M[k].first); b->setFocusPolicy(Qt::NoFocus); b->setCheckable(true); b->setChecked(k == mode); b->setToolTip(M[k].second);
      QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, key, modeKey, pts, hnd, mode, sm, k, done] {
        if (k == pgraph::Handles && hnd.size() != pts.size()) { const auto h2 = pgraph::autoHandles(pts, sm, mode); setPv(*sc, id, key.key, pgraph::toJson(pts, &h2)); }
        setPv(*sc, id, modeKey, k); vp->liveTubes(); done(); emit vp->brushChanged(); });
      ml->addWidget(b, 1); }
    v->addWidget(mw); }
  auto* graph = new GraphEdit(pts, hnd, mode, key.ymax, [vp, sc, id, key, mode](const pgraph::Pts& p, const pgraph::Hnd& h) { setPv(*sc, id, key.key, pgraph::toJson(p, mode == pgraph::Handles ? &h : nullptr)); vp->liveTubes(); }, done);
  graph->setToolTip(QObject::tr("%1 along the lock — its start (root) on the left, its end (tip) on the right; × the setting: drag a point; click — a new one; double-click or RMB — delete it%2")
                      .arg(key.label, mode == pgraph::Handles ? QObject::tr(". A handle: drag — the other stays in line; Alt + drag — alone") : QString()));
  graph->setSm(sm);
  v->addWidget(graph);
  if (mode != pgraph::Handles) {
    auto* smr = new SliderRow(QObject::tr("Smoothing"), 0, 1, 0.01, sm, [](double x) { return QString("%1%").arg(int(std::lround(x * 100))); });
    smr->setReset(1); smr->setTip(QObject::tr("The graph between its points: 0 — straight lines, 100% — the curve. Double-click — 100%"));
    QObject::connect(smr, &SliderRow::changed, vp, [vp, sc, id, key, graph](double x) { setPv(*sc, id, key.smKey, x); graph->setSm(x); vp->liveTubes(); });
    QObject::connect(smr, &SliderRow::released, vp, [done](double) { done(); });
    v->addWidget(smr); }
  auto* row = new QWidget; auto* rl = new QHBoxLayout(row); rl->setContentsMargins(0, 0, 0, 0); rl->setSpacing(4);
  auto* presets = new QComboBox; presets->addItem(QObject::tr("Graph preset…"), -1); presets->setToolTip(QObject::tr("The graph made as a preset"));
  for (size_t k = 0; k < braid::graphPresets().size(); k++) presets->addItem(braid::graphPresets()[k].name, int(k));
  QObject::connect(presets, &QComboBox::activated, vp, [vp, sc, id, key, presets, graph, done, mode](int) { const int k = presets->currentData().toInt(); if (k < 0) return;
    const pgraph::Pts P = braid::graphPresets()[size_t(k)].pts; const pgraph::Hnd H = pgraph::autoHandles(P, 1, pgraph::Smooth);   // (in Handles: handles that draw the preset's own curve)
    setPv(*sc, id, key.key, pgraph::toJson(P, mode == pgraph::Handles ? &H : nullptr)); graph->setPts(P, H); vp->liveTubes(); done(); presets->setCurrentIndex(0); emit vp->brushChanged(); });
  rl->addWidget(presets, 1);
  // (↺ — the graph back to its start: flat ×1 all along, its smoothing and mode as new — every graph, the radius's too
  // (the author's recording 29.11 18:55: "add a reset button to the graphs"))
  { auto* off = new QPushButton(QString::fromUtf8("↺ ") + QObject::tr("Reset")); off->setFocusPolicy(Qt::NoFocus);
    off->setToolTip(key.base ? QObject::tr("The graph back to flat: ×1 all along") : QObject::tr("This graph taken off: the setting the same all along"));
    const QJsonArray cur = pj.value(key.key).toArray(); bool flat = cur.size() < 2;
    if (key.base && cur.size() == 2) { flat = true; for (const QJsonValue& x : cur) { const QJsonArray q = x.toArray(); if (q.size() < 2 || std::abs(q[1].toDouble() - 1) > 1e-9) flat = false; } }
    off->setEnabled(!flat || pj.contains(key.smKey) || pj.contains(modeKey));
    QObject::connect(off, &QPushButton::clicked, vp, [vp, sc, id, key, modeKey, done] {
      for (const QString& k : {key.smKey, modeKey}) setPv(*sc, id, k, QJsonValue(QJsonValue::Undefined));
      setPv(*sc, id, key.key, key.base ? QJsonValue(QJsonArray{QJsonArray{0, 1}, QJsonArray{1, 1}}) : QJsonValue(QJsonValue::Undefined));
      vp->liveTubes(); done(); emit vp->brushChanged(); });
    rl->addWidget(off); }
  v->addWidget(row);
}

}  // namespace hm
