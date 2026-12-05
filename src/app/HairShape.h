// HairHarpy — the hair highlight's shape painted in flow space (01.12, VNShader's way: one picture repeated over every strip of every
// strand — x across one strip, y along the band, the root at the top; white is the highlight). The toon shader reads it by the flow
// coordinates (toon slot SHairShape, the material's mapHairShape); any other shader can too (UV3 + this picture)
#pragma once
#include <QImage>
#include <QWidget>
#include <vector>

namespace hm {

class HairShapeCanvas : public QWidget {
  Q_OBJECT
 public:
  explicit HairShapeCanvas(QWidget* parent = nullptr);
  enum Preset { Soft, Toon, Teeth, Double, Sparkle, Clear };
  static QImage preset(int kind, int w = 256, int h = 256);
  static QString folder();                         // (Documents/HairHarpy Hair Shapes)

  void setImage(const QImage& img);                // (taken as gray, 256 × 256 when it is another size)
  const QImage& image() const { return img_; }
  void setErase(bool on) { erase_ = on; }
  bool erase() const { return erase_; }
  void setBrush(double sizePx, double hardness) { size_ = sizePx; hard_ = hardness; update(); }
  void setMirror(bool on) { mirror_ = on; }
  void undo();
  bool canUndo() const { return !undo_.empty(); }
  void applyPreset(int kind);                      // (as a stroke: undone by Undo)
  QSize sizeHint() const override { return {330, 300}; }

 signals:
  void changed(bool final);                        // (final: the stroke let go — save then)

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void tabletEvent(class QTabletEvent* e) override;
  void leaveEvent(QEvent*) override { hover_ = QPointF(-1, -1); update(); }

 private:
  QRectF tile(int k) const;                        // (k −1, 0, 1: the picture and its neighbours either side — the strips next to it)
  bool toImage(const QPointF& p, QPointF& uv) const;
  void dab(const QPointF& p, double pressure);
  void stroke(const QPointF& to, double pressure);
  QImage img_;
  std::vector<QImage> undo_;
  bool erase_ = false, mirror_ = true, down_ = false;
  double size_ = 18, hard_ = 0.6, pressure_ = 1; qint64 penAt_ = 0;
  QPointF last_, hover_{-1, -1};
};

}  // namespace hm
