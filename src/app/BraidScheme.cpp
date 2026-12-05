#include "app/BraidScheme.h"
#include "scene/Braid.h"
#include "view/Viewport.h"
#include <QJsonArray>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>
#include <cmath>

namespace hm {

bool BraidSchemeView::hasScheme(const Scene& sc, int gid) {
  const Item* g = sc.item(gid); if (!g || g->type != ItemType::Group || !g->raw.value("braidGroup").toBool()) return false;
  const int b = braid::braidOfItem(sc, gid); const Item* bi = b >= 0 ? sc.item(b) : nullptr; return bi && braid::segMode(*bi);
}

BraidSchemeView::BraidSchemeView(Viewport* vp, Scene* sc, int gid, int width, QWidget* parent) : QWidget(parent), vp_(vp), sc_(sc), gid_(gid), W_(std::max(120, width - 20)) {
  setMouseTracking(true); braid_ = braid::braidOfItem(*sc, gid); layoutAll();
}

QSize BraidSchemeView::sizeHint() const { return QSize(W_ + 16, H_ + 34); }

// a leaf from its stem (on the braid's middle line) out to its tip: two curved sides, wider near the stem
static QPainterPath leafPath(const QPointF& base, const QPointF& tip, double w) {
  const QPointF d = tip - base; const double L = std::hypot(d.x(), d.y()); if (L < 1e-6) return {};
  const QPointF u = d / L, n(-u.y(), u.x());
  QPainterPath p; p.moveTo(base);
  p.cubicTo(base + u * (L * 0.15) + n * w, base + u * (L * 0.7) + n * (w * 0.9), tip);
  p.cubicTo(base + u * (L * 0.75) - n * (w * 0.15), base + u * (L * 0.35) - n * (w * 0.35), base);
  p.closeSubpath(); return p;
}

void BraidSchemeView::layoutAll() {
  leaves_.clear(); pairs_ = 0;
  const Item* b = braid_ >= 0 ? sc_->item(braid_) : nullptr;
  if (b) if (auto SB = braid::buildSegments(*sc_, vp_->hair().curves, *b, vp_->camera().sceneCenter)) pairs_ = SB->pairs;
  const int N = std::max(1, pairs_);
  const double step = std::clamp(320.0 / N, 10.0, 34.0);                // (a pair's height: long braids smaller leaves)
  const double ringH = 14, pad = ringH + 12;               // (room for the connectors' rings over and under the leaves)
  H_ = int(std::max(120.0, step * (N + 1.1) + 20 + 2 * pad));
  top_ = QPointF(18, 10); bot_ = QPointF(18, H_ - 10);
  const double xc = 36 + (W_ - 36) / 2.0, lw = std::min(150.0, (W_ - 36) / 2.0 - 6);
  const double rw = std::min(2 * lw * 0.8, 170.0);
  ring_[0] = QRectF(xc - rw / 2, 4, rw, ringH); ring_[1] = QRectF(xc - rw / 2, H_ - 4 - ringH, rw, ringH);
  for (int k = 0; k < N; k++) for (int s = 0; s < 2; s++) {
    const double y0 = 12 + pad + step * k + (s ? step * 0.5 : 0);   // (the second strand half a pair down: the herringbone)
    const QPointF base(xc, y0 + step * 1.5), tip(s ? xc + lw : xc - lw, y0);
    leaves_.push_back({2 * k + s, leafPath(base, tip, step * 0.75)}); }
  listBtn_ = QRectF(4, H_ + 6, 64, 20);
  setMinimumHeight(H_ + 30); updateGeometry();
}

int BraidSchemeView::leafAt(const QPointF& p) const {
  for (auto it = leaves_.rbegin(); it != leaves_.rend(); ++it) if (it->path.contains(p)) return it->seg;
  return -1;
}

int BraidSchemeView::partAt(const QPointF& p) const {
  const Item* b = braid_ >= 0 ? sc_->item(braid_) : nullptr; const bool loop = b && braid::loopOf(*b);
  if (loop) { if (p.x() > top_.x() - 16 && p.x() < top_.x() + 5 && p.y() > top_.y() - 4 && p.y() < bot_.y() + 4) return -2; return -1; }
  if (ring_[0].adjusted(-3, -3, 3, 3).contains(p) || QLineF(p, top_).length() < 7) return -3;
  if (ring_[1].adjusted(-3, -3, 3, 3).contains(p) || QLineF(p, bot_).length() < 7) return -4;
  if (std::abs(p.x() - top_.x()) < 5 && p.y() > top_.y() && p.y() < bot_.y()) return -2;
  return -1;
}

void BraidSchemeView::paintEvent(QPaintEvent*) {
  QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
  const Selection& S = vp_->selection(); const Item* b = braid_ >= 0 ? sc_->item(braid_) : nullptr;
  const int src = b ? b->raw.value("src").toInt(-1) : -1;
  int conn[2] = {-1, -1}; if (b) for (const QJsonValue& x : b->raw.value("conns").toArray()) if (const Item* k = sc_->item(x.toInt(-1))) { const int e = k->raw.value("end").toInt(-1); if (e == 0 || e == 1) conn[e] = k->id; }
  // the curve and its connectors
  const bool cs = S.hasItem(src), ch = hov_ == -2, loop = b && braid::loopOf(*b);
  p.setPen(QPen(cs ? QColor(0xff, 0x8a, 0x1e) : ch ? QColor(0xc8, 0xc0, 0xff) : QColor(0x8b, 0x83, 0xe6), cs ? 3.4 : 2.6, Qt::SolidLine, Qt::RoundCap)); p.setBrush(Qt::NoBrush);
  if (loop) { QPainterPath rp; rp.moveTo(top_); rp.lineTo(bot_); rp.cubicTo(bot_ + QPointF(-14, 0), bot_ + QPointF(-14, 0), bot_ + QPointF(-12, -10));   // (a ring: the curve coming back to its start, no connectors)
    rp.lineTo(top_ + QPointF(-12, 10)); rp.cubicTo(top_ + QPointF(-14, 0), top_ + QPointF(-14, 0), top_); p.drawPath(rp); }
  else p.drawLine(top_, bot_);
  for (int e = 0; e < 2 && !loop; e++) { const Item* k = conn[e] >= 0 ? sc_->item(conn[e]) : nullptr; const bool on = k && S.hasItem(conn[e]), hv = hov_ == (e ? -4 : -3), shown = k && k->visible;
    p.setPen(QPen(QColor(0xe6, 0xe6, 0xe6), 1.4)); p.setBrush(QColor(0x25, 0x25, 0x25)); p.drawEllipse(e ? bot_ : top_, 3.5, 3.5);   // (the curve's end)
    if (!k) { p.setPen(QColor(0x80, 0x80, 0x80)); p.drawText(ring_[e], Qt::AlignCenter, tr("point — no connector")); continue; }
    // (the connector: a ring, yellow as in the viewport; hidden — grey, dashed)
    const QColor c = on ? QColor(0xff, 0x8a, 0x1e) : !shown ? QColor(0x7a, 0x7a, 0x7a) : hv ? QColor(0xff, 0xe8, 0x80) : QColor(0xf2, 0xc4, 0x2c);
    p.setPen(QPen(QColor(0x6a, 0x6a, 0x6a), 1, Qt::DotLine)); p.drawLine(e ? bot_ : top_, QPointF(ring_[e].left(), ring_[e].center().y()));
    p.setPen(QPen(c, on || hv ? 2.6 : 2.0, shown ? Qt::SolidLine : Qt::DashLine)); p.setBrush(Qt::NoBrush); p.drawEllipse(ring_[e]);
    const int n = int(k->anchors.size()); p.setPen(Qt::NoPen); p.setBrush(c);
    for (int i = 0; i < std::min(n, 48); i++) { const double a = 2 * 3.14159265358979 * i / std::min(n, 48); p.drawEllipse(ring_[e].center() + QPointF(std::cos(a) * ring_[e].width() / 2, std::sin(a) * ring_[e].height() / 2), 1.6, 1.6); } }
  // the segments
  const auto tones = b ? vp_->braidTones(braid_) : std::array<QColor, 4>{};
  std::vector<int> picked = vp_->segSel().braid == braid_ ? vp_->segSel().segs : std::vector<int>{};
  for (const Leaf& L : leaves_) {
    const int k = L.seg / 2, s = L.seg % 2; const bool on = std::find(picked.begin(), picked.end(), L.seg) != picked.end(), first = !picked.empty() && picked[0] == L.seg;
    QColor c = on ? QColor(0xe6, 0xe6, 0xe6) : tones[size_t(s * 2 + k % 2)]; if (hov_ == L.seg && !on) c = c.lighter(125);
    p.setPen(QPen(QColor(0x1e, 0x1e, 0x1e), first && picked.size() > 1 ? 2.4 : 1)); p.setBrush(c); p.drawPath(L.path); }   // (the first picked — the copy source: a thicker outline)
  if (pairs_ == 0) { p.setPen(QColor(0x88, 0x88, 0x88)); p.drawText(QRectF(30, 0, W_ - 30, H_), Qt::AlignCenter, tr("(no segments)")); }
  // ≡ List
  QFont f = font(); f.setPixelSize(11); p.setFont(f);
  p.setPen(QColor(0x55, 0x55, 0x55)); p.setBrush(QColor(0x33, 0x33, 0x33)); p.drawRoundedRect(listBtn_.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
  p.setPen(QColor(0xdd, 0xdd, 0xdd)); p.drawText(listBtn_, Qt::AlignCenter, tr("≡ List"));
}

void BraidSchemeView::mouseMoveEvent(QMouseEvent* e) {
  const QPointF m = e->position(); int h = leafAt(m); if (h < 0) h = partAt(m); if (h == -1) h = -100;
  if (h != hov_) { hov_ = h; update();
    QString t = h >= 0 ? tr("Segment %1 · strand %2 — click: pick it (Shift — add / take off)").arg(h / 2 + 1).arg(h % 2 + 1) : h == -2 ? tr("The braid's curve — click: select it") : h == -3 ? tr("The start's connector — click: select it (move its points — the braid's end follows); double-click: show / hide") : h == -4 ? tr("The end's connector — click: select it (move its points — the braid's end follows); double-click: show / hide") : QString();
    if (t.isEmpty()) QToolTip::hideText(); else QToolTip::showText(e->globalPosition().toPoint(), t, this); }
  setCursor(h != -100 || listBtn_.contains(m) ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void BraidSchemeView::leaveEvent(QEvent*) { if (hov_ != -100) { hov_ = -100; update(); } }

void BraidSchemeView::mousePressEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return;
  const QPointF m = e->position(); const bool shift = e->modifiers() & Qt::ShiftModifier;
  if (listBtn_.contains(m)) { const int gid = gid_; vp_->runEdit([gid](Scene& s, Selection&, const CurveCache&) { if (Item* g = s.item(gid)) g->raw.insert("view", "list"); return QString(); }, false); if (changed) changed(); return; }
  const Item* b = braid_ >= 0 ? sc_->item(braid_) : nullptr; if (!b) return;
  if (const int seg = leafAt(m); seg >= 0) {
    std::vector<int> segs = vp_->segSel().braid == braid_ ? vp_->segSel().segs : std::vector<int>{};
    if (shift) { auto f = std::find(segs.begin(), segs.end(), seg); if (f != segs.end()) segs.erase(f); else segs.push_back(seg); } else segs = {seg};
    vp_->setSegSel(braid_, segs); update(); return; }
  const int part = partAt(m);
  if (part == -2) { const int src = b->raw.value("src").toInt(-1); if (sc_->item(src)) vp_->selectItem(src, shift); update(); return; }
  if (part == -3 || part == -4) { const int e2 = part == -3 ? 0 : 1;
    for (const QJsonValue& x : b->raw.value("conns").toArray()) if (const Item* k = sc_->item(x.toInt(-1)); k && k->raw.value("end").toInt(-1) == e2) { vp_->selectItem(k->id, shift); break; }
    update(); }
}

void BraidSchemeView::mouseDoubleClickEvent(QMouseEvent* e) {   // (a connector's ring: shown / hidden)
  const int part = partAt(e->position()); if (part != -3 && part != -4) { mousePressEvent(e); return; }
  const Item* b = braid_ >= 0 ? sc_->item(braid_) : nullptr; if (!b) return; const int e2 = part == -3 ? 0 : 1;
  for (const QJsonValue& x : b->raw.value("conns").toArray()) if (const Item* k = sc_->item(x.toInt(-1)); k && k->raw.value("end").toInt(-1) == e2) {
    const int kid = k->id; vp_->runEdit([kid](Scene& s, Selection&, const CurveCache&) { if (Item* x2 = s.item(kid)) x2->visible = !x2->visible; return QString(); }, false); vp_->sceneChanged(false); break; }
  update(); if (changed) changed();
}

}  // namespace hm
