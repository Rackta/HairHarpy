// A bar of buttons that may be narrower than what it holds (GitHub #2: on a 16:10 screen at 150 % the Paint room's top bar
// asked for more than the screen's width, and the window grew past the screen's right edge): the bar keeps its whole width
// when there is room; when there is not, it scrolls sideways — the wheel over it, or the ‹ › arrows shown at its ends. Its
// right end stops `rightInset` px before its own (the window's corner pictures stand there).
#pragma once
#include <QCoreApplication>
#include <QScrollArea>

class QToolButton;

namespace hm::ui {

class ScrollStrip : public QScrollArea {
  Q_DECLARE_TR_FUNCTIONS(hm::ui::ScrollStrip)
public:
  ScrollStrip(QWidget* bar, int rightInset, QWidget* parent = nullptr);
  QSize minimumSizeHint() const override;
  QSize sizeHint() const override;
protected:
  void wheelEvent(QWheelEvent* e) override;
  void resizeEvent(QResizeEvent* e) override;
private:
  void sync();
  int inset_ = 0;
  QToolButton *l_ = nullptr, *r_ = nullptr;
};

}  // namespace hm::ui
