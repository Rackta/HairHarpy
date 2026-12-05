// ⌇ The Graphs block of a modifier's settings (the author, 28.11: "for all the modifiers the same adjustment — not only
// with sliders, with graphs"; "a rounded curve mode, and a mode where the anchors have handles — fully adjustable"): a row
// of buttons choosing which setting's graph it shows, the graph itself (the lock's root / the braid's start on the left,
// its tip / end on the right; × the setting), its mode (Smooth / Round / Handles), its Smoothing, the presets and ×1 (the
// graph taken off). Used by the braids (of segments and woven), the Tube modifier and its Noise and Curl extras.
#pragma once
#include "scene/ParamGraph.h"
#include <QString>
#include <QWidget>
#include <functional>
#include <vector>

class QVBoxLayout;

namespace hm {

class Scene;
class Viewport;

// one graph: drag a point, click on the empty field for a new one, double-click / RMB on a point deletes it (the two ends
// stay: up and down only). Handles mode: every anchor's two handles — drag one: the other stays in line with it (its own
// length kept); Alt + drag or RMB + drag: that handle alone (a corner)
class GraphEdit : public QWidget {
public:
  using Pts = pgraph::Pts;
  using Hnd = pgraph::Hnd;
  GraphEdit(Pts p, Hnd h, int mode, double ymax, std::function<void(const Pts&, const Hnd&)> live, std::function<void()> done);
  void setPts(const Pts& p, const Hnd& h) { pts_ = p; h_ = h; update(); }
  void setSm(double v) { sm_ = v; update(); }
  QPointF knob(int i, int part) const { return part == 0 ? at(pts_[size_t(i)][0], pts_[size_t(i)][1]) : handlePt(i, part); }   // (checks: where to press)
protected:
  void paintEvent(class QPaintEvent*) override;
  void mousePressEvent(class QMouseEvent* e) override;
  void mouseDoubleClickEvent(class QMouseEvent* e) override;
  void mouseMoveEvent(class QMouseEvent* e) override;
  void mouseReleaseEvent(class QMouseEvent*) override;
  void leaveEvent(class QEvent*) override;
private:
  struct Hit { int i = -1, part = 0; };                      // (part: 0 — the anchor, 1 — its in-handle, 2 — its out-handle)
  QRectF field() const;
  QPointF at(double t, double k) const;
  std::array<double, 2> val(const QPointF& p, bool clampIt = true) const;
  QPointF handlePt(int i, int part) const;
  Hit near(const QPointF& p) const;
  bool handles() const { return mode_ == pgraph::Handles && h_.size() == pts_.size(); }
  void del(int i);
  Pts pts_; Hnd h_; int mode_; double ymax_; std::function<void(const Pts&, const Hnd&)> live_; std::function<void()> done_;
  Hit drag_, hot_; double sm_ = 1; bool brk_ = false;   // (brk_: the handle dragged with RMB — alone)
};

struct GraphKey {
  QString label, key, smKey;   // (the settings' names in the item's "p": the graph, its smoothing; its mode — key + "Mode")
  bool base = false;           // a graph the setting always has (the braid's radius): no ×1, never taken off
  double ymax = 2;
};
// (cur: which graph is shown — kept by the caller between the panel's rebuilds; done: the edit let go — one undo step)
void addGraphBlock(QVBoxLayout* v, Viewport* vp, Scene* sc, int id, const std::vector<GraphKey>& keys, QString& cur, std::function<void()> done);
// the usual keys of a modifier's setting: "g_<key>", "g_<key>Sm"
inline GraphKey gk(const QString& label, const QString& key) { return {label, pgraph::gkey(key), pgraph::gkey(key) + "Sm", false, 2}; }

}  // namespace hm
