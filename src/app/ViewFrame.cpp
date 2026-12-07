#include "app/ViewFrame.h"
#include "app/Supporters.h"
#include "ui/Pie.h"
#include "ui/Theme.h"
#include "view/Viewport.h"
#include <QApplication>
#include <QCursor>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QJsonArray>
#include <array>
#include <QWidget>
#include <algorithm>
#include <cmath>

namespace hm {

namespace {
constexpr int kSize = 28, kGap = 4, kMargin = 8;
constexpr double kReach = 100;   // (px round the control where it shows)
constexpr int kChim = 64;        // (the chimera: under the top right view's controls)
constexpr int kChimGap = 56;     // (px between the controls and her)
constexpr int kHoldMs = 500, kAwayMs = 250;   // (held on her this long — the supporters' list; off her and the list this long — it goes)

class FBtn : public QWidget {
public:
  enum Kind { WireOnly, MeshWire, Cull, Grid, Axes, Display, Pdo, Vis, LightDir, LightHeight, LightBright, FlatLight, Silhouette, Chimera };
  FBtn(QWidget* parent, Kind k) : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint), kind(k) {
    setAttribute(Qt::WA_TranslucentBackground); setAttribute(Qt::WA_ShowWithoutActivating); setMouseTracking(true);
    setFixedSize(kSize, kSize); setCursor(Qt::PointingHandCursor);
  }
  Kind kind; bool on = false, dragEnabled = false, freeDrag = false;   // (freeDrag: both axes at once, not the one the drag took)
  double lYaw = 35, lPitch = 30, lBright = 1; bool lOn = true; int lMode = 0;   // (the light's icons draw what it is now)
  std::function<void()> click, press, release, dbl;             // (press / release: a drag's start and end; dbl — a double click)
  std::function<void(double dx, double dy)> drag;          // (px since the last move, along the one axis the drag took)
  std::function<void(const QPoint&)> context;
  bool busy() const { return down_; }
protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    const QColor ink(0xd8, 0xd8, 0xd8);
    const double rr = kind == Chimera ? 10 : 6;
    p.setPen(Qt::NoPen); p.setBrush(QColor(0xd0, 0xd0, 0xd0, on ? 95 : 38)); p.drawRoundedRect(QRectF(1, 1, width() - 2, height() - 2), rr, rr);
    if (kind == Chimera) { p.setRenderHint(QPainter::SmoothPixmapTransform); const QPixmap pm = ui::image("chimera"); p.drawPixmap(QRectF(rect()).adjusted(3, 3, -3, -3), pm, QRectF(pm.rect())); return; }
    if (kind == FlatLight) {                                   // (the mesh panel's own Flat picture — the silhouette, no light)
      p.setRenderHint(QPainter::SmoothPixmapTransform); static const QPixmap pm = ui::image("disp_silhouette");
      QPainterPath clip; clip.addRoundedRect(QRectF(rect()).adjusted(3, 3, -3, -3), 4, 4); p.setClipPath(clip);
      p.setOpacity(on ? 1.0 : 0.8); p.drawPixmap(QRectF(rect()).adjusted(3, 3, -3, -3), pm, QRectF(pm.rect())); return; }
    if (kind == Silhouette) {                                  // (06.12: a light sheet, on it a head with its hair all one black — the bangs' spikes, a lock down each side)
      const QRectF sh = QRectF(rect()).adjusted(5, 5, -5, -5); p.setPen(Qt::NoPen);
      p.setBrush(QColor(0xec, 0xe8, 0xe0, on ? 255 : 200)); p.drawRoundedRect(sh, 3, 3);
      const QPointF c(kSize / 2.0, kSize / 2.0 + 0.5);
      QPainterPath h; h.addEllipse(c + QPointF(0, -1.5), 6.2, 6.4);
      QPainterPath f; f.moveTo(c + QPointF(-6.4, 0)); f.lineTo(c + QPointF(-7.2, 8.5)); f.lineTo(c + QPointF(-4.6, 4.5)); f.lineTo(c + QPointF(-3.2, 7.5));
      f.lineTo(c + QPointF(-1.6, 3.2)); f.lineTo(c + QPointF(0.4, 6.2)); f.lineTo(c + QPointF(1.8, 3.2)); f.lineTo(c + QPointF(3.6, 7.5));
      f.lineTo(c + QPointF(4.8, 4.5)); f.lineTo(c + QPointF(7.2, 8.5)); f.lineTo(c + QPointF(6.4, 0)); f.closeSubpath();
      p.setClipRect(sh); p.setBrush(QColor(0x14, 0x14, 0x14, on ? 255 : 215)); p.drawPath(h.united(f)); return; }
    p.setBrush(Qt::NoBrush); QPen pen(ink, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin); p.setPen(pen);
    const QPointF c(kSize / 2.0, kSize / 2.0);
    switch (kind) {
      case WireOnly: case MeshWire: {                       // (a cube: wire alone / over its shaded sides)
        QPolygonF hex; for (int i = 0; i < 6; i++) hex << c + QPointF(std::cos(M_PI / 6 + i * M_PI / 3) * 8.5, std::sin(M_PI / 6 + i * M_PI / 3) * 8.5);
        if (kind == MeshWire) { p.setBrush(QColor(0xd8, 0xd8, 0xd8, 70)); p.setPen(Qt::NoPen); p.drawPolygon(hex); p.setBrush(Qt::NoBrush); p.setPen(pen); }
        p.drawPolygon(hex); p.drawLine(c, hex[1]); p.drawLine(c, hex[3]); p.drawLine(c, hex[5]);
        if (kind == WireOnly) { QPen d = pen; d.setStyle(Qt::DotLine); p.setPen(d); p.drawLine(c, hex[1]); }
        break; }
      case Cull: {                                            // (backface culling: a face with its normal out of it; the one behind — its back to us — dashed, not drawn)
        QPolygonF back{c + QPointF(-3, -9), c + QPointF(9, -6), c + QPointF(9, 4), c + QPointF(-3, 1)};
        QPen d = pen; d.setWidthF(1.1); d.setStyle(Qt::DotLine); p.setPen(d); p.drawPolygon(back);
        QPolygonF front{c + QPointF(-9, -3), c + QPointF(3, 0), c + QPointF(3, 10), c + QPointF(-9, 7)};
        p.setPen(pen); p.setBrush(QColor(0xd8, 0xd8, 0xd8, 90)); p.drawPolygon(front); p.setBrush(Qt::NoBrush);
        const QPointF o = c + QPointF(-3, 3.5), t = o + QPointF(-7, 6.5); p.drawLine(o, t);   // (the normal: towards the viewer, down left)
        p.drawLine(t, t + QPointF(3.6, 0.2)); p.drawLine(t, t + QPointF(0.6, -3.5));
        break; }
      case Grid: {
        // (a plain grid: three lines each way inside a square)
        const double h = 8; p.drawRect(QRectF(c.x() - h, c.y() - h, 2 * h, 2 * h));
        p.drawLine(QPointF(c.x() - h / 3, c.y() - h), QPointF(c.x() - h / 3, c.y() + h)); p.drawLine(QPointF(c.x() + h / 3, c.y() - h), QPointF(c.x() + h / 3, c.y() + h));
        p.drawLine(QPointF(c.x() - h, c.y() - h / 3), QPointF(c.x() + h, c.y() - h / 3)); p.drawLine(QPointF(c.x() - h, c.y() + h / 3), QPointF(c.x() + h, c.y() + h / 3));
        break; }
      case Axes: { p.drawLine(c + QPointF(-6, 6), c + QPointF(-6, -8)); p.drawLine(c + QPointF(-6, 6), c + QPointF(8, 6)); p.drawLine(c + QPointF(-6, 6), c + QPointF(4, -2));
        p.setBrush(ink); p.drawEllipse(c + QPointF(-6, 6), 1.6, 1.6); break; }
      case Display: { QPainterPath e; e.moveTo(c + QPointF(-9, 0)); e.quadTo(c + QPointF(0, -10), c + QPointF(9, 0)); e.quadTo(c + QPointF(0, 10), c + QPointF(-9, 0)); p.drawPath(e); p.drawEllipse(c, 3.2, 3.2); break; }
      case Vis: {                                              // (an eye over two layers: what this window shows)
        QPainterPath e; e.moveTo(c + QPointF(-8, -3)); e.quadTo(c + QPointF(0, -11), c + QPointF(8, -3)); e.quadTo(c + QPointF(0, 5), c + QPointF(-8, -3)); p.drawPath(e); p.drawEllipse(c + QPointF(0, -3), 2.4, 2.4);
        p.drawLine(c + QPointF(-7, 6), c + QPointF(7, 6)); p.drawLine(c + QPointF(-5, 9.5), c + QPointF(5, 9.5)); break; }
      case Pdo: { QFont f = font(); f.setPixelSize(10); f.setBold(true); p.setFont(f); p.drawText(rect(), Qt::AlignCenter, "PDO"); break; }
      case LightDir: {                                         // (the orbit seen from a little above, the sun on it where it is turned; dashed — behind the camera)
        const double rx = 9.5, ry = 4.2, a = lYaw * M_PI / 180; QPen o = pen; o.setWidthF(1.2); if (lMode == 0) o.setStyle(Qt::DashLine); p.setPen(o);
        p.drawEllipse(c + QPointF(0, 2), rx, ry); p.setPen(pen);
        p.setBrush(QColor(0xd8, 0xd8, 0xd8, 60)); p.drawEllipse(c + QPointF(0, 0.5), 2.6, 2.6); p.setBrush(Qt::NoBrush);   // (the model)
        const QPointF s = c + QPointF(std::sin(a) * rx, 2 + std::cos(a) * ry); const bool behind = std::cos(a) < 0;
        p.setPen(Qt::NoPen); p.setBrush(QColor(0xff, 0xd8, 0x70, behind ? 130 : 255)); p.drawEllipse(s, 3.0, 3.0);
        p.setPen(pen); p.setBrush(Qt::NoBrush);
        // (the arrows over it: it turns either way)
        p.drawLine(QPointF(9, 6), QPointF(19, 6)); p.drawLine(QPointF(9, 6), QPointF(11.5, 4)); p.drawLine(QPointF(9, 6), QPointF(11.5, 8));
        p.drawLine(QPointF(19, 6), QPointF(16.5, 4)); p.drawLine(QPointF(19, 6), QPointF(16.5, 8));
        break; }
      case LightHeight: {                                      // (the horizon, the arc over it, the sun at its height)
        const QPointF o(c.x() - 2, c.y() + 6); const double r = 9.5, a = lPitch * M_PI / 180;
        p.drawLine(QPointF(3.5, o.y()), QPointF(20, o.y()));
        QPen d = pen; d.setWidthF(1.1); d.setStyle(Qt::DotLine); p.setPen(d); p.drawArc(QRectF(o.x() - r, o.y() - r, 2 * r, 2 * r), 0, 180 * 16); p.setPen(pen);
        const QPointF s = o + QPointF(std::cos(a) * r, -std::sin(a) * r);
        p.drawLine(o, s); p.setPen(Qt::NoPen); p.setBrush(QColor(0xff, 0xd8, 0x70)); p.drawEllipse(s, 3.0, 3.0); p.setBrush(Qt::NoBrush); p.setPen(pen);
        p.drawLine(QPointF(24, 5), QPointF(24, 20)); p.drawLine(QPointF(24, 5), QPointF(22, 7.5)); p.drawLine(QPointF(24, 5), QPointF(26, 7.5));   // (up / down)
        p.drawLine(QPointF(24, 20), QPointF(22, 17.5)); p.drawLine(QPointF(24, 20), QPointF(26, 17.5));
        break; }
      case LightBright: {                                      // (the sun: its rays as long as it is bright; off — crossed out)
        const double b = std::clamp(lBright, 0.0, 4.0), k = std::min(b, 2.0) / 2.0;
        if (!lOn) { p.drawEllipse(c, 4.5, 4.5); for (int i = 0; i < 8; i++) { const double a = i * M_PI / 4; p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * 7.0, c + QPointF(std::cos(a), std::sin(a)) * 8.5); }
          QPen x = pen; x.setWidthF(1.8); p.setPen(x); p.drawLine(c + QPointF(-8, 8), c + QPointF(8, -8)); break; }
        p.setPen(Qt::NoPen); p.setBrush(QColor(0xff, 0xd8, 0x70, int(110 + 145 * k))); p.drawEllipse(c, 4.5, 4.5); p.setBrush(Qt::NoBrush); p.setPen(pen);
        for (int i = 0; i < 8; i++) { const double a = i * M_PI / 4; p.drawLine(c + QPointF(std::cos(a), std::sin(a)) * 6.8, c + QPointF(std::cos(a), std::sin(a)) * (7.6 + 4.4 * k)); }
        break; }
      default: break;
    }
  }
  void mousePressEvent(QMouseEvent* e) override { down_ = true; btn_ = e->button(); last_ = e->globalPosition(); acc_ = {}; axis_ = 0; dragging_ = false; }
  void mouseDoubleClickEvent(QMouseEvent* e) override {
    if (e->button() == Qt::LeftButton && dbl) { down_ = false; dragging_ = false; dbl(); return; }
    mousePressEvent(e); }
  void mouseMoveEvent(QMouseEvent* e) override {
    if (!down_ || btn_ != Qt::LeftButton || !dragEnabled) return;
    const QPointF d = e->globalPosition() - last_; last_ = e->globalPosition();
    if (!axis_) { acc_ += d; if (std::abs(acc_.x()) < 4 && std::abs(acc_.y()) < 4) return; axis_ = std::abs(acc_.y()) >= std::abs(acc_.x()) ? 2 : 1; dragging_ = true; if (press) press();
      if (drag) { if (freeDrag) drag(acc_.x(), acc_.y()); else drag(axis_ == 1 ? acc_.x() : 0, axis_ == 2 ? acc_.y() : 0); } return; }
    if (drag) { if (freeDrag) drag(d.x(), d.y()); else drag(axis_ == 1 ? d.x() : 0, axis_ == 2 ? d.y() : 0); }
  }
  void mouseReleaseEvent(QMouseEvent* e) override {
    if (!down_) return; down_ = false;
    if (btn_ == Qt::RightButton) { if (context && rect().contains(e->position().toPoint())) context(e->globalPosition().toPoint()); }
    else if (btn_ == Qt::LeftButton && !dragging_ && rect().contains(e->position().toPoint()) && click) click();
    if (dragging_ && release) release();
    dragging_ = false;
  }
private:
  bool down_ = false, dragging_ = false; Qt::MouseButton btn_ = Qt::NoButton; QPointF last_, acc_; int axis_ = 0;
};
}  // namespace

// (each pane of the viewport has its own set of controls at its top right corner, and its own grid and axes settings)
struct ViewFrame::Impl {
  struct Set { FBtn *wireOnly = nullptr, *meshWire = nullptr, *cull = nullptr, *grid = nullptr, *axes = nullptr, *room = nullptr, *vis = nullptr, *lDir = nullptr, *lHeight = nullptr, *lBright = nullptr, *flat = nullptr, *sil = nullptr;
    std::vector<FBtn*> all; std::vector<double> alpha; double lastFloorOp = 1, lastAxOp = 0.6; };
  QWidget* host; Viewport* vp; Hooks h;
  toon::Sun ls; double raw = 0;   // (the light being dragged: as at the press, and the drag's unsnapped value)
  static bool shiftDown() { return QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier; }
  void lightHud(int ms) { if (h.lightText) ui::hud(h.lightText(), ms); }
  Set S[4]; int stripPane = -1;
  FBtn* chim = nullptr; QWidget* pop = nullptr; double chimAlpha = 0; int holdMs = 0, awayMs = 0;   // (one chimera, at the top right view)
  QString dispBack = "std";   // (the Paint room's display the Flat light button goes back to)

  // (each view's wire: "paneWire" [[only, wire] × 4]; an older project's one setting for all views — wireOnly / showMeshWire — read as
  // every view's until a view's button is clicked)
  std::array<Viewport::PaneWire, 4> wires() const {
    const QJsonObject v = h.view(); std::array<Viewport::PaneWire, 4> o{};
    const QJsonArray a = v.value("paneWire").toArray();
    for (int p = 0; p < 4; p++) { if (v.contains("paneWire")) { const QJsonArray q = a.at(p).toArray(); o[size_t(p)] = {q.at(0).toBool(false), q.at(1).toBool(false)}; }
      else o[size_t(p)] = {v.value("wireOnly").toBool(false), v.value("showMeshWire").toBool(false) && !v.value("wireOnly").toBool(false)}; }
    return o; }
  void setWire(int p, bool only, bool wire) {
    auto o = wires(); o[size_t(p & 3)] = {only, wire && !only};
    QJsonArray a; for (const auto& w : o) a.append(QJsonArray{w.only, w.wire});
    const QJsonObject v = h.view(); const bool old = !v.contains("paneWire");
    h.setView("paneWire", a);
    if (old) { if (v.value("wireOnly").toBool(false)) h.setView("wireOnly", false); if (v.value("showMeshWire").toBool(false)) h.setView("showMeshWire", false); }   // (the old one-for-all taken over by the views)
  }
  // (each view's backface culling — GitHub #6: "paneCull" [bool × 4], off by default)
  std::array<bool, 4> culls() const { const QJsonArray a = h.view().value("paneCull").toArray(); std::array<bool, 4> o{}; for (int p = 0; p < 4; p++) o[size_t(p)] = a.at(p).toBool(false); return o; }
  void setCull(int p, bool on) { auto o = culls(); o[size_t(p & 3)] = on; QJsonArray a; for (bool b : o) a.append(b); h.setView("paneCull", a); }
  // (each view's silhouette — "paneSil" [bool × 4], off by default)
  std::array<bool, 4> sils() const { const QJsonArray a = h.view().value("paneSil").toArray(); std::array<bool, 4> o{}; for (int p = 0; p < 4; p++) o[size_t(p)] = a.at(p).toBool(false); return o; }
  void setSil(int p, bool on) { auto o = sils(); o[size_t(p & 3)] = on; QJsonArray a; for (bool b : o) a.append(b); h.setView("paneSil", a); }
  void sync() {
    QWidget* w = host->window();
    const bool vis = host->isVisible() && w->isVisible() && !w->isMinimized() && QApplication::activeWindow() != nullptr && !QApplication::activeModalWidget();   // (a modal window open — the reference canvas, a dialog: nothing of the viewport's frame over it, it could not be clicked)
    const QString room_ = vp->room(); const bool topo = room_ == "topo", hair = room_ == "hair";
    const QJsonObject v = h.view();
    (void)v; const auto pw = wires();
    if (pw != vp->paneWires) { vp->paneWires = pw; vp->requestUpdate(); }
    if (const auto pc = culls(); pc != vp->paneCulls) { vp->paneCulls = pc; vp->requestUpdate(); }
    if (const auto ps = sils(); ps != vp->paneSils) { vp->paneSils = ps; vp->requestUpdate(); }
    const bool showRoom = topo, paintRoom = room_ == "paint";
    const QPoint cur = QCursor::pos(); const auto shown = vp->shownPanes();
    const toon::Sun sun = h.light ? h.light() : toon::Sun{};
    const std::array<double, 3> lv = sun.mode != 0 && h.lightVec ? h.lightVec() : std::array<double, 3>{0, 0, 0};
    for (int p = 0; p < 4; p++) {
      Set& s = S[p]; const bool inUse = std::find(shown.begin(), shown.end(), p) != shown.end() && vp->paneCamera(p).view != "uv";
      for (FBtn* b : {s.lDir, s.lHeight, s.lBright}) { b->lYaw = sun.yaw; b->lPitch = sun.pitch; b->lBright = sun.bright; b->lOn = sun.on; b->lMode = sun.mode; }
      if (sun.mode != 0) {                                     // (fixed in the world / to the head: the sun on the orbit where this view sees it — in front, at its right…)
        const Camera& C = vp->paneCamera(p); const Vec3 L(lv[0], lv[1], lv[2]), f = C.dir() * -1.0, r = C.right();
        if (std::abs(L.dot(r)) + std::abs(L.dot(f)) > 1e-6) s.lDir->lYaw = std::atan2(L.dot(r), L.dot(f)) * 180 / M_PI; }
      const Viewport::Floor& F = vp->paneFloor(p);
      s.wireOnly->on = pw[size_t(p)].only; s.meshWire->on = pw[size_t(p)].wire && !pw[size_t(p)].only; s.cull->on = vp->paneCulls[size_t(p)]; s.grid->on = F.op > 0.001; s.axes->on = F.ax > 0.001;
      s.room->on = topo && vp->tdisp.pdoOn;
      s.vis->on = paintRoom && (vp->paneHid(p) || (vp->paneVis(p).sync && p != vp->mainPane()));
      s.flat->on = !sun.on || (paintRoom && vp->paintDisp == "flat") || (topo && vp->tdisp.unlit);
      s.sil->on = vp->paneSils[size_t(p)];
      const QRect pr = vp->paneRect(p); const QRect g(host->mapToGlobal(pr.topLeft()), pr.size());
      int x = g.right() - kMargin - kSize + 1;
      for (size_t i = 0; i < s.all.size(); i++) {
        FBtn* b = s.all[i];
        const bool want = vis && inUse && !(b == s.room && !showRoom) && b != s.vis && !(paintRoom && (b == s.room || b == s.wireOnly));   // (the Paint room: the wire, the floor, the axes — as the other rooms; a window's visibility set is picked in the camera menu, not here)
        if (!want) { s.alpha[i] = 0; if (b->isVisible()) b->hide(); continue; }
        const QRect r(QPoint(x, g.top() + kMargin), QSize(kSize, kSize)); x -= kSize + kGap;
        if (b->geometry() != r) b->setGeometry(r);
        const double dx = std::max({double(r.left() - cur.x()), 0.0, double(cur.x() - r.right())}), dy = std::max({double(r.top() - cur.y()), 0.0, double(cur.y() - r.bottom())});
        const double d = std::hypot(dx, dy);
        double t = d >= kReach ? 0 : 1 - d / kReach; t = t * t * (3 - 2 * t);   // (smooth: full at the control, none at 100 px)
        if (QApplication::mouseButtons() != Qt::NoButton && !b->busy()) t = 0;   // (a stroke or an orbit near the edge: no flashing)
        s.alpha[i] += (t - s.alpha[i]) * 0.4; if (std::abs(t - s.alpha[i]) < 0.01) s.alpha[i] = t;
        if (s.alpha[i] < 0.02 && !b->busy()) { if (b->isVisible()) b->hide(); continue; }
        b->setWindowOpacity(std::clamp(s.alpha[i], 0.0, 1.0) * 0.9); if (!b->isVisible()) b->show(); b->update();
      }
    }
    // (the Hair room's display settings: a panel under the pane's buttons, open while the pointer is on them — or on it)
    if (QWidget* ds = h.strip ? h.strip() : nullptr) {
      ds->setAttribute(Qt::WA_ShowWithoutActivating);
      bool want = false; int at = stripPane;
      if (vis && hair) for (int p : shown) {
        const QRect pr = vp->paneRect(p), g(host->mapToGlobal(pr.topLeft()), pr.size());
        const int bw = 5 * (kSize + kGap);   // (the wire, the culling, the grid, the axes buttons)
        const QRect row(QPoint(g.right() - kMargin - bw + kGap, g.top() + kMargin), QSize(bw, kSize));
        const bool onRow = row.adjusted(-10, -10, 10, 10).contains(cur) && (QApplication::mouseButtons() == Qt::NoButton || ds->isVisible());
        const bool onStrip = ds->isVisible() && p == stripPane && ds->geometry().adjusted(-10, -10, 10, 10).contains(cur);
        const bool busy = ds->isVisible() && p == stripPane && QApplication::mouseButtons() != Qt::NoButton;   // (a slider being dragged: the panel stays)
        if (onRow || onStrip || busy) { want = true; at = p; break; }
      }
      if (want) {
        stripPane = at; const QRect pr = vp->paneRect(at), g(host->mapToGlobal(pr.topLeft()), pr.size());
        if (!ds->isVisible() && h.syncStrip) h.syncStrip();
        ds->adjustSize(); ds->move(g.right() - kMargin - ds->width() + 1, g.top() + kMargin + kSize + 6);
        if (!ds->isVisible()) { ds->show(); ds->raise(); }
      } else if (ds->isVisible()) ds->hide();
    }
    syncChimera(vis, shown, cur);
  }
  // (the chimera: under the controls of the view at the top right — shown near the pointer as they are; clicked — the
  // author's site; held under the pointer — the list of those who support the project at her left, kept while the
  // pointer is on her or on it)
  template <class Panes> void syncChimera(bool vis, const Panes& shown, const QPoint& cur) {
    int at = -1; QRect best;
    if (vis) for (int p : shown) { if (vp->paneCamera(p).view == "uv") continue;
      const QRect pr = vp->paneRect(p), g(host->mapToGlobal(pr.topLeft()), pr.size());
      if (at < 0 || g.right() > best.right() + 2 || (std::abs(g.right() - best.right()) <= 2 && g.top() < best.top())) { at = p; best = g; } }
    const bool popUp = pop && pop->isVisible();
    if (at < 0) { chimAlpha = 0; holdMs = awayMs = 0; if (chim->isVisible()) chim->hide(); if (popUp) pop->hide(); return; }
    int y = best.top() + kMargin + kSize + kChimGap;   // (well below the controls: not caught on the way to them)
    if (QWidget* ds = h.strip ? h.strip() : nullptr; ds && ds->isVisible() && stripPane == at) y = std::max(y, ds->geometry().bottom() + kChimGap);   // (the Hair room's display panel open there: under it)
    const QRect r(QPoint(best.right() - kMargin - kChim + 1, y), QSize(kChim, kChim));
    if (chim->geometry() != r) chim->setGeometry(r);
    const bool buttons = QApplication::mouseButtons() != Qt::NoButton;
    const bool onChim = r.contains(cur), onPop = popUp && pop->geometry().adjusted(-12, -12, 12, 12).contains(cur);
    const double dx = std::max({double(r.left() - cur.x()), 0.0, double(cur.x() - r.right())}), dy = std::max({double(r.top() - cur.y()), 0.0, double(cur.y() - r.bottom())});
    const double dist = std::hypot(dx, dy);
    double t = dist >= kReach ? 0 : 1 - dist / kReach; t = t * t * (3 - 2 * t);
    if (buttons && !chim->busy()) t = 0;   // (a stroke or an orbit near the corner: no flashing)
    if (popUp) t = 1;
    chimAlpha += (t - chimAlpha) * 0.4; if (std::abs(t - chimAlpha) < 0.01) chimAlpha = t;
    chim->on = onChim;
    if (chimAlpha < 0.02 && !chim->busy()) { if (chim->isVisible()) chim->hide(); }
    else { chim->setWindowOpacity(std::clamp(chimAlpha, 0.0, 1.0) * 0.95); if (!chim->isVisible()) chim->show(); chim->update(); }
    // (the list: held on her)
    holdMs = onChim && !buttons ? holdMs + 33 : 0;
    const QPoint popAt = pop ? QPoint(r.left() - 8 - pop->width(), r.top()) : QPoint();
    if (!popUp && holdMs >= kHoldMs) {
      if (!pop) pop = supporters::viewportPopup(host->window());
      pop->move(r.left() - 8 - pop->width(), r.top()); pop->show(); pop->raise(); awayMs = 0;
    } else if (popUp) {
      awayMs = onChim || onPop ? 0 : awayMs + 33;
      if (awayMs >= kAwayMs) { pop->hide(); awayMs = 0; holdMs = 0; }
      else if (pop->pos() != popAt) pop->move(popAt);
    }
  }
};

QImage ViewFrame::lightIcons(const toon::Sun& s) {
  QImage img(6 * (kSize + kGap) * 2, kSize * 2, QImage::Format_ARGB32_Premultiplied); img.fill(QColor(0x3a, 0x3a, 0x3a));
  QPainter p(&img); p.scale(2, 2); int x = 0;
  for (FBtn::Kind k : {FBtn::LightDir, FBtn::LightHeight, FBtn::LightBright, FBtn::Silhouette, FBtn::FlatLight}) {   // (left to right, as they stand; then the silhouette on)
    FBtn b(nullptr, k); b.on = k == FBtn::FlatLight; b.lYaw = s.yaw; b.lPitch = s.pitch; b.lBright = s.bright; b.lOn = s.on; b.lMode = s.mode;
    b.render(&p, QPoint(x, 0), QRegion(), QWidget::DrawChildren); x += kSize + kGap; }
  { FBtn b(nullptr, FBtn::Silhouette); b.on = true; b.render(&p, QPoint(x, 0), QRegion(), QWidget::DrawChildren); }
  return img;
}

QImage ViewFrame::wireIcons(bool cullOn) {
  QImage img(4 * (kSize + kGap) * 2, kSize * 2, QImage::Format_ARGB32_Premultiplied); img.fill(QColor(0x3a, 0x3a, 0x3a));
  QPainter p(&img); p.scale(2, 2); int x = 0;
  for (FBtn::Kind k : {FBtn::Axes, FBtn::Grid, FBtn::Cull, FBtn::MeshWire}) {   // (left to right, as they stand)
    FBtn b(nullptr, k); b.on = k == FBtn::Cull && cullOn; b.render(&p, QPoint(x, 0), QRegion(), QWidget::DrawChildren); x += kSize + kGap; }
  return img;
}

ViewFrame::ViewFrame(QWidget* host, Viewport* vp, Hooks hooks) : QObject(host), d_(new Impl{host, vp, std::move(hooks), {}}) {
  Impl* d = d_; QWidget* win = host->window();
  for (int p = 0; p < 4; p++) {
    Impl::Set& s = d->S[p];
    auto mk = [&](FBtn::Kind k, const QString& tip) { auto* b = new FBtn(win, k); b->setToolTip(tip); s.all.push_back(b); s.alpha.push_back(0); return b; };
    s.wireOnly = mk(FBtn::WireOnly, tr("Wireframe view — this view only: the meshes that have a wire shown as their wire alone (their polygons go fully transparent); Head Collision's objects stay as they are. Off by default; turns the next button off"));
    s.meshWire = mk(FBtn::MeshWire, tr("The wire of the meshes that have it switched on, over their polygons — this view only; not on Head Collision's objects. Off by default; turns the wireframe view off"));
    s.cull = mk(FBtn::Cull, tr("Backface culling — this view only: the faces turned away from the camera are not drawn, as in a game engine that culls them. A mesh can have it on its own too (the mesh panel's Display). Off by default"));
    s.grid = mk(FBtn::Grid, tr("This view's grids, the floor included: click — on / off; hold and drag up / down — opacity, left / right — position. RMB — reset. Each view has its own"));
    s.axes = mk(FBtn::Axes, tr("This view's world axes: click — on / off; hold and drag up / down — opacity. RMB — reset. Each view has its own"));
    s.room = mk(FBtn::Display, tr("Display"));
    s.vis = mk(FBtn::Vis, tr("What this window shows (the Paint room): the scene as it is, or a visibility set — a part alone, to paint it with nothing in the way; its camera with the main view's. The sets are made in the camera menu (Tab)"));
    // (05.12: Flat light — the viewport with no light, the colours as they are; again — the light back. Paint: its Flat display
    //  (back to the one it was in); Topology: its display's Unlit; the other rooms: the viewport's light off)
    s.flat = mk(FBtn::FlatLight, tr("Flat light: the viewport with no light — the colours and textures as they are (Paint: the Flat display, 2; Topology: the display's Unlit). Again — the light back"));
    s.flat->click = [d] { Viewport* vp = d->vp; const QString room = vp->room(); toon::Sun L = d->h.light ? d->h.light() : toon::Sun{};
      const bool isFlat = !L.on || (room == "paint" && vp->paintDisp == "flat") || (room == "topo" && vp->tdisp.unlit);
      if (isFlat) {                                            // (back: every way it was flat undone)
        if (!L.on && d->h.setLight) { L.on = true; d->h.setLight(L, true); }
        if (room == "paint" && vp->paintDisp == "flat") vp->setPaintDisp(d->dispBack.isEmpty() || d->dispBack == "flat" ? QString("std") : d->dispBack);
        if (room == "topo" && vp->tdisp.unlit) { vp->tdisp.unlit = false; vp->saveTopoPrefs(); vp->topoDisplayChanged(); }
      } else if (room == "paint") { d->dispBack = vp->paintDisp; vp->setPaintDisp("flat"); }
      else if (room == "topo") { vp->tdisp.unlit = true; vp->saveTopoPrefs(); vp->topoDisplayChanged(); }
      else if (d->h.setLight) { L.on = false; d->h.setLight(L, true); }
      vp->requestUpdate();
      ui::hud(isFlat ? QObject::tr("Light on") : QObject::tr("Flat light — no light"), 800); };
    s.sil = mk(FBtn::Silhouette, tr("Silhouette — this view only: everything one black on a light ground, no light, no textures, no grid, wire or reference pictures — "
                                    "how the shape reads at a glance. Handy in a second view while you work in the main one. Again — back"));
    s.sil->click = [d, p] { const bool on = !d->sils()[size_t(p)]; d->setSil(p, on); ui::hud(on ? QObject::tr("Silhouette on (this view)") : QObject::tr("Silhouette off (this view)"), 900); };
    // (the light: left of the view's own controls — its turn round the model, its height, its brightness)
    s.lBright = mk(FBtn::LightBright, tr("Light brightness: hold and drag up / down (or left / right), Shift — by 25%. Double click — the lighting on / off. RMB — reset"));
    s.lHeight = mk(FBtn::LightHeight, tr("Light height: hold and drag up / down (or left / right) — the light rises over the model or sinks under it, Shift — by 45°. RMB — reset"));
    s.lDir = mk(FBtn::LightDir, tr("Light direction: hold and drag left / right — the light goes round the model, clockwise or back, Shift — by 45°. "
                                   "RMB — where it is fixed: behind the camera (turns with the view, the orbit dashed), in the world, to the head"));
    for (FBtn* b : {s.lDir, s.lHeight, s.lBright}) { b->dragEnabled = true; b->freeDrag = true;
      b->press = [d] { if (!d->h.light) return; d->ls = d->h.light(); };
      b->release = [d] { if (d->h.setLight) d->h.setLight(d->ls, true); d->lightHud(900); }; }
    s.lDir->press = [d] { if (!d->h.light) return; d->ls = d->h.light(); d->raw = d->ls.yaw; };
    s.lDir->drag = [d](double dx, double) { if (!d->h.setLight) return; d->raw += dx * 0.6;
      const double y = Impl::shiftDown() ? std::round(d->raw / 45) * 45 : d->raw; d->ls.yaw = std::remainder(y, 360.0); if (d->ls.yaw <= -180) d->ls.yaw += 360;
      d->h.setLight(d->ls, false); d->lightHud(0); };
    s.lHeight->press = [d] { if (!d->h.light) return; d->ls = d->h.light(); d->raw = d->ls.pitch; };
    s.lHeight->drag = [d](double dx, double dy) { if (!d->h.setLight) return; d->raw = std::clamp(d->raw + (dx - dy) * 0.5, -89.0, 89.0);
      d->ls.pitch = Impl::shiftDown() ? std::clamp(std::round(d->raw / 45) * 45, -89.0, 89.0) : d->raw; d->h.setLight(d->ls, false); d->lightHud(0); };
    s.lBright->press = [d] { if (!d->h.light) return; d->ls = d->h.light(); d->raw = d->ls.on ? d->ls.bright : 0; };
    s.lBright->drag = [d](double dx, double dy) { if (!d->h.setLight) return; d->raw = std::clamp(d->raw + (dx - dy) * 0.006, 0.0, 4.0);
      d->ls.bright = Impl::shiftDown() ? std::round(d->raw * 4) / 4 : d->raw; d->ls.on = true; d->h.setLight(d->ls, false); d->lightHud(0); };
    s.lBright->dbl = [d] { if (!d->h.light || !d->h.setLight) return; toon::Sun L = d->h.light(); L.on = !L.on; d->h.setLight(L, true); d->lightHud(900); };
    s.lDir->context = [d](const QPoint& at) { if (!d->h.light) return; QMenu m(d->host->window()); const toon::Sun L = d->h.light();
      QAction* md[3]; const QString names[3] = {QObject::tr("Behind the camera — turns with the view"), QObject::tr("Fixed in the world"), QObject::tr("Fixed to the head (the head locator)")};
      for (int i = 0; i < 3; i++) { md[i] = m.addAction(names[i]); md[i]->setCheckable(true); md[i]->setChecked(L.mode == i); }
      m.addSeparator(); QAction* rs = m.addAction(QObject::tr("Direction to the default (35°)"));
      QAction* r = m.exec(at); if (!r) return;
      if (r == rs) { toon::Sun n = L; n.yaw = 35; d->h.setLight(n, true); d->lightHud(900); return; }
      for (int i = 0; i < 3; i++) if (r == md[i] && d->h.setLightMode) { d->h.setLightMode(i); d->lightHud(1200); } };
    s.lHeight->context = [d](const QPoint& at) { if (!d->h.light) return; QMenu m(d->host->window()); QAction* rs = m.addAction(QObject::tr("Height to the default (30°)"));
      if (m.exec(at) == rs) { toon::Sun n = d->h.light(); n.pitch = 30; d->h.setLight(n, true); d->lightHud(900); } };
    s.lBright->context = [d](const QPoint& at) { if (!d->h.light) return; QMenu m(d->host->window()); const toon::Sun L = d->h.light();
      QAction* rs = m.addAction(QObject::tr("Brightness to the default (100%)")); QAction* on = m.addAction(QObject::tr("Lighting")); on->setCheckable(true); on->setChecked(L.on);
      QAction* r = m.exec(at); if (!r) return; toon::Sun n = L; if (r == rs) { n.bright = 1; n.on = true; } else n.on = !L.on; d->h.setLight(n, true); d->lightHud(900); };
    s.vis->click = [d, p] { Viewport* vp = d->vp; QMenu m(d->host->window()); const Viewport::PaneVis pv = vp->paneVis(p); const bool has = bool(vp->paneHid(p));
      QAction* sc = m.addAction(QObject::tr("As the scene (the main view)")); sc->setCheckable(true); sc->setChecked(!has);
      std::vector<std::pair<QAction*, QString>> sets; for (const QString& n : vp->visSetNames()) { QAction* a = m.addAction(QObject::tr("Set: %1").arg(n)); a->setCheckable(true); a->setChecked(has && pv.set == n); sets.push_back({a, n}); }
      m.addSeparator(); QAction* sy = m.addAction(QObject::tr("Camera follows the main view")); sy->setCheckable(true); sy->setChecked(pv.sync); sy->setEnabled(p != vp->mainPane());
      m.addSeparator(); QAction* nw = m.addAction(QObject::tr("New set of what is shown now"));
      QAction* r = m.exec(QCursor::pos()); if (!r) return; Viewport::PaneVis v = pv;
      if (r == sc) v.set.clear(); else if (r == sy) v.sync = sy->isChecked(); else if (r == nw) { ui::toast(QObject::tr("Visibility set %1 made").arg(vp->visSetSave(QString()))); return; }
      else for (auto& [a, n] : sets) if (a == r) v.set = n;
      vp->setPaneVis(p, v); };
    Impl::Set* ps = &s;
    s.wireOnly->click = [d, p] { const bool on = d->wires()[size_t(p)].only; d->setWire(p, !on, false); };   // (this view only)
    s.meshWire->click = [d, p] { const auto w = d->wires()[size_t(p)]; d->setWire(p, false, !(w.wire && !w.only)); };
    s.cull->click = [d, p] { const bool on = !d->culls()[size_t(p)]; d->setCull(p, on); ui::hud(on ? QObject::tr("Backface culling on (this view)") : QObject::tr("Backface culling off (this view)"), 900); };
    s.grid->dragEnabled = s.axes->dragEnabled = true;
    s.grid->click = [d, p, ps] { auto F = d->vp->paneFloor(p); if (F.op > 0.001) { ps->lastFloorOp = F.op; F.op = 0; } else F.op = ps->lastFloorOp > 0.001 ? ps->lastFloorOp : 1; d->vp->setPaneFloor(p, F); };
    s.grid->drag = [d, p](double dx, double dy) { auto F = d->vp->paneFloor(p);
      if (dy != 0) { F.op = std::clamp(F.op - dy / 150.0, 0.0, 1.0); ui::hud(QObject::tr("Grid opacity %1%").arg(int(std::lround(F.op * 100))), 800); }
      if (dx != 0) { F.dy = std::clamp(F.dy + dx * 0.004, -0.5, 0.5); ui::hud(QObject::tr("Grid position %1").arg(F.dy, 0, 'f', 3), 800); }
      d->vp->setPaneFloor(p, F); };
    s.grid->context = [d, p](const QPoint& at) { QMenu m(d->host->window()); auto F0 = d->vp->paneFloor(p);
      QAction* a = m.addAction(QObject::tr("Opacity to the default")); QAction* b = m.addAction(QObject::tr("Position to the default")); QAction* c = m.addAction(QObject::tr("Both to the default"));
      m.addSeparator(); QAction* z = m.addAction(QObject::tr("Floor under the model (at its lowest point)")); z->setCheckable(true); z->setChecked(!F0.zero);
      z->setToolTip(QObject::tr("Off (the default) — the floor at the world's zero height; on — fitted under the model"));
      QAction* r = m.exec(at); if (!r) return; auto F = d->vp->paneFloor(p);
      if (r == a || r == c) F.op = 1; if (r == b || r == c) F.dy = 0; if (r == z) F.zero = !z->isChecked();
      d->vp->setPaneFloor(p, F); };
    s.axes->click = [d, p, ps] { auto F = d->vp->paneFloor(p); if (F.ax > 0.001) { ps->lastAxOp = F.ax; F.ax = 0; } else F.ax = ps->lastAxOp > 0.001 ? ps->lastAxOp : 0.6; d->vp->setPaneFloor(p, F); };
    s.axes->drag = [d, p](double, double dy) { if (dy == 0) return; auto F = d->vp->paneFloor(p); F.ax = std::clamp(F.ax - dy / 150.0, 0.0, 1.0); ui::hud(QObject::tr("Axes opacity %1%").arg(int(std::lround(F.ax * 100))), 800); d->vp->setPaneFloor(p, F); };
    s.axes->context = [d, p](const QPoint& at) { QMenu m(d->host->window()); QAction* a = m.addAction(QObject::tr("Opacity to the default")); if (m.exec(at) == a) { auto F = d->vp->paneFloor(p); F.ax = 0.6; d->vp->setPaneFloor(p, F); } };
    // (the room's own control: the Hair room's display strip; the Topology room's PDO — RMB there: its display panel)
    FBtn* room = s.room;
    s.room->click = [d, room] {
      if (d->vp->room() == "topo") { d->vp->tdisp.pdoOn = !d->vp->tdisp.pdoOn; d->vp->saveTopoPrefs(); d->vp->topoDisplayChanged(); }
      else if (d->h.openHairDisplay) d->h.openHairDisplay(room->geometry().bottomRight()); };
    s.room->context = [d, room](const QPoint&) { if (d->vp->room() == "topo" && d->h.openTopoDisplay) d->h.openTopoDisplay(room->geometry().bottomRight()); };
  }
  d->chim = new FBtn(win, FBtn::Chimera); d->chim->setFixedSize(kChim, kChim);   // (no tooltip: held, she shows her own list)
  d->chim->click = [] { supporters::openAuthor(); };
  auto* t = new QTimer(this); t->setInterval(33);
  QObject::connect(t, &QTimer::timeout, this, [d] {
    // (the room's control changes with the room)
    const bool topo = d->vp->room() == "topo";
    const FBtn::Kind want = topo ? FBtn::Pdo : FBtn::Display;
    for (auto& s : d->S) if (s.room->kind != want) { s.room->kind = want; s.room->setToolTip(topo ? QObject::tr("PDO on / off: the active geometry drawn nearer the camera so it covers the meshes it lies on. RMB — the display panel (its amount, shading, wire)") : QObject::tr("Display: X-ray, show / hide and opacity of anchors, curves, guides, the walls' edges, NURBS surfaces, modifiers")); }
    d->sync(); });
  t->start();
}

}  // namespace hm
