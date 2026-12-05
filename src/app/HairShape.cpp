#include "app/HairShape.h"

#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QTabletEvent>
#include <algorithm>
#include <cmath>

namespace hm {

HairShapeCanvas::HairShapeCanvas(QWidget* parent) : QWidget(parent) {
  setMouseTracking(true); setAttribute(Qt::WA_TabletTracking); setMinimumSize(260, 220); setCursor(Qt::CrossCursor);
  img_ = preset(Toon);
}

QString HairShapeCanvas::folder() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/HairHarpy Hair Shapes"; }

// the ready shapes: y 0 — toward the root, 0.5 — the band's middle; x across one strip (its middle at 0.5)
QImage HairShapeCanvas::preset(int kind, int w, int h) {
  QImage o(w, h, QImage::Format_Grayscale8); o.fill(0);
  auto sm = [](double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); };
  for (int y = 0; y < h; y++) { uchar* row = o.scanLine(y); const double v = (y + 0.5) / h - 0.5;
    for (int x = 0; x < w; x++) { const double u = (x + 0.5) / w - 0.5; double a = 0;
      switch (kind) {
        case Soft: a = std::exp(-v * v / (2 * 0.16 * 0.16)); break;
        case Toon: { const double half = 0.2 + 0.1 * std::cos(u * 2 * 3.14159265358979); a = 1 - sm(half - 0.012, half + 0.012, std::abs(v)); break; }
        case Teeth: {   // (a flat edge toward the root, a tooth toward the tip — the middle of the strip the longest)
          const double top = -0.16, bot = 0.0 + 0.42 * (1 - std::abs(u) * 2); a = (1 - sm(-0.01, 0.01, top - v)) * (1 - sm(-0.01, 0.01, v - bot)); break; }
        case Double: a = std::max(1 - sm(0.07, 0.09, std::abs(v + 0.12)), 0.7 * (1 - sm(0.03, 0.05, std::abs(v - 0.18)))); break;
        case Sparkle: { const double ax = std::abs(u), ay = std::abs(v); const double r = std::pow(std::pow(ax, 0.5) + std::pow(ay, 0.5), 2.0);
          a = 1 - sm(0.14, 0.17, r); break; }
        default: break;
      }
      row[x] = uchar(std::lround(std::clamp(a, 0.0, 1.0) * 255)); } }
  return o;
}

void HairShapeCanvas::setImage(const QImage& img) {
  QImage g = img.isNull() ? preset(Clear) : img.convertToFormat(QImage::Format_Grayscale8);
  if (g.size() != QSize(256, 256)) g = g.scaled(256, 256, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  img_ = g; undo_.clear(); update();
}
void HairShapeCanvas::undo() { if (undo_.empty()) return; img_ = undo_.back(); undo_.pop_back(); update(); emit changed(true); }
void HairShapeCanvas::applyPreset(int kind) { undo_.push_back(img_); if (undo_.size() > 40) undo_.erase(undo_.begin()); img_ = preset(kind, img_.width(), img_.height()); update(); emit changed(true); }

QRectF HairShapeCanvas::tile(int k) const {
  const double tw = std::min(width() / 3.0, height() * 0.75), th = height() - 2.0, x0 = (width() - tw) / 2.0;
  return QRectF(x0 + k * tw, 1, tw, th);
}
bool HairShapeCanvas::toImage(const QPointF& p, QPointF& uv) const {
  const QRectF t = tile(0); double u = (p.x() - t.left()) / t.width(); const double v = (p.y() - t.top()) / t.height();
  u -= std::floor(u); uv = QPointF(u * img_.width(), v * img_.height()); return v > -0.2 && v < 1.2;
}

void HairShapeCanvas::dab(const QPointF& p, double pressure) {
  QPointF c; if (!toImage(p, c)) return;
  const QRectF t = tile(0); const double R = std::max(1.0, size_ * 0.5 * std::clamp(pressure, 0.05, 1.0));
  const double rx = R * img_.width() / t.width(), ry = R * img_.height() / t.height();   // (round on the screen)
  const int W = img_.width(), H = img_.height();
  auto one = [&](double cx) {
    const int y0 = std::max(0, int(std::floor(c.y() - ry))), y1 = std::min(H - 1, int(std::ceil(c.y() + ry)));
    const int xa = int(std::floor(cx - rx)), xb = int(std::ceil(cx + rx));
    for (int y = y0; y <= y1; y++) { uchar* row = img_.scanLine(y);
      for (int xx = xa; xx <= xb; xx++) { const double dx = (xx + 0.5 - cx) / rx, dy = (y + 0.5 - c.y()) / ry, d = std::sqrt(dx * dx + dy * dy); if (d >= 1) continue;
        const double e = hard_ >= 0.999 ? 1.0 : 1.0 - std::clamp((d - hard_) / (1 - hard_), 0.0, 1.0); const double a = e * e * (3 - 2 * e);
        const int x = ((xx % W) + W) % W; uchar& q = row[x];
        q = erase_ ? uchar(std::min<int>(q, std::lround(255 * (1 - a)))) : uchar(std::max<int>(q, std::lround(255 * a))); } } };
  one(c.x()); if (mirror_) one(W - c.x());
}
void HairShapeCanvas::stroke(const QPointF& to, double pressure) {
  const double step = std::max(1.0, size_ * 0.15); const QPointF d = to - last_; const double L = std::hypot(d.x(), d.y());
  const int n = std::max(1, int(L / step)); for (int i = 1; i <= n; i++) dab(last_ + d * (double(i) / n), pressure);
  last_ = to; update(); emit changed(false);
}

void HairShapeCanvas::tabletEvent(QTabletEvent* e) { pressure_ = e->pressure(); penAt_ = QDateTime::currentMSecsSinceEpoch(); e->ignore(); }   // (the mouse events follow with the pen's pressure)
void HairShapeCanvas::mousePressEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return;
  undo_.push_back(img_); if (undo_.size() > 40) undo_.erase(undo_.begin());
  down_ = true; last_ = e->position(); const double pr = QDateTime::currentMSecsSinceEpoch() - penAt_ < 80 ? pressure_ : 1.0; dab(last_, pr); update(); emit changed(false);
}
void HairShapeCanvas::mouseMoveEvent(QMouseEvent* e) {
  hover_ = e->position();
  if (down_) stroke(e->position(), QDateTime::currentMSecsSinceEpoch() - penAt_ < 80 ? pressure_ : 1.0); else update();
}
void HairShapeCanvas::mouseReleaseEvent(QMouseEvent* e) { if (e->button() != Qt::LeftButton || !down_) return; down_ = false; emit changed(true); }

void HairShapeCanvas::paintEvent(QPaintEvent*) {
  QPainter p(this); p.fillRect(rect(), QColor(24, 24, 26)); p.setRenderHint(QPainter::SmoothPixmapTransform);
  QImage tinted = img_.convertToFormat(QImage::Format_ARGB32);   // (white highlight over the hair's own gray)
  for (int y = 0; y < tinted.height(); y++) { QRgb* r = reinterpret_cast<QRgb*>(tinted.scanLine(y)); const uchar* g = img_.constScanLine(y);
    for (int x = 0; x < tinted.width(); x++) { const int a = g[x]; r[x] = qRgb(70 + (255 - 70) * a / 255, 74 + (255 - 74) * a / 255, 86 + (255 - 86) * a / 255); } }
  for (int k = -1; k <= 1; k++) { const QRectF t = tile(k); p.setOpacity(k == 0 ? 1.0 : 0.45); p.drawImage(t, tinted); }
  p.setOpacity(1);
  const QRectF t = tile(0);
  p.setPen(QPen(QColor(90, 170, 230, 160), 1, Qt::DashLine)); p.drawLine(QPointF(tile(-1).left(), t.center().y()), QPointF(tile(1).right(), t.center().y()));   // (the band's middle)
  p.setPen(QPen(QColor(120, 120, 130), 1)); p.setBrush(Qt::NoBrush); p.drawRect(t.adjusted(0, 0, -1, -1));
  p.setPen(QColor(150, 150, 160)); QFont f = p.font(); f.setPointSizeF(8); p.setFont(f);
  p.drawText(QRectF(4, 2, 70, 14), Qt::AlignLeft, tr("↑ root")); p.drawText(QRectF(4, height() - 16, 70, 14), Qt::AlignLeft, tr("↓ tip"));
  if (hover_.x() >= 0) { const double R = size_ * 0.5; p.setPen(QPen(erase_ ? QColor(240, 120, 120) : QColor(255, 255, 255, 200), 1)); p.drawEllipse(hover_, R, R);
    if (mirror_) { QPointF uv; if (toImage(hover_, uv)) { const double mx = t.left() + (1 - uv.x() / img_.width()) * t.width(); const double sx = hover_.x() - t.left() - std::floor((hover_.x() - t.left()) / t.width()) * t.width();
        p.setPen(QPen(QColor(255, 255, 255, 80), 1, Qt::DotLine)); p.drawEllipse(QPointF(mx + (hover_.x() - t.left() - sx), hover_.y()), R, R); } } }
}

}  // namespace hm
