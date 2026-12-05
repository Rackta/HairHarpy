// ❖ A braid of segments' scheme in the outliner (its folder open in the Curves column): on the left its curve with its two
// connectors (the circles at its ends), on the right its segments as leaves — the two strands' segments in a herringbone,
// from the braid's start (top) to its end. A click: the line — the curve, a circle — that connector, a leaf — that segment
// (Shift — adds / takes off; the first picked is the one a shape is copied from). ≡ List — the folder as the usual list.
#pragma once
#include <QPainterPath>
#include <QWidget>
#include <functional>
#include <vector>

namespace hm {

class Scene;
class Viewport;

class BraidSchemeView : public QWidget {
  Q_OBJECT
public:
  BraidSchemeView(Viewport* vp, Scene* sc, int gid, int width, QWidget* parent = nullptr);
  static bool hasScheme(const Scene& sc, int gid);       // a braid of segments' folder
  std::function<void()> changed;                         // (the outliner drawn anew)
  QSize sizeHint() const override;
protected:
  void paintEvent(QPaintEvent*) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseDoubleClickEvent(QMouseEvent* e) override;
  void leaveEvent(QEvent*) override;
private:
  struct Leaf { int seg; QPainterPath path; };
  void layoutAll();
  int leafAt(const QPointF& p) const;
  int partAt(const QPointF& p) const;                     // −2 the curve, −3 the start connector, −4 the end one, −1 nothing

  Viewport* vp_; Scene* sc_; int gid_, braid_ = -1, W_, H_ = 200, pairs_ = 0;
  std::vector<Leaf> leaves_;
  QPointF top_, bot_;
  QRectF ring_[2];                                         // the start's / the end's connector, drawn as a ring over / under the leaves
  QRectF listBtn_;
  int hov_ = -100;
};

}  // namespace hm
