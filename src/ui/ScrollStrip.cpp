#include "ui/ScrollStrip.h"
#include <QScrollBar>
#include <QToolButton>
#include <QWheelEvent>
#include <algorithm>

namespace hm::ui {

ScrollStrip::ScrollStrip(QWidget* bar, int rightInset, QWidget* parent) : QScrollArea(parent), inset_(rightInset) {
  setObjectName(bar->objectName() + "Strip");
  setWidget(bar); setWidgetResizable(true); setFrameShape(QFrame::NoFrame);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  setFixedHeight(bar->minimumSizeHint().expandedTo(bar->minimumSize()).height());
  setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  setViewportMargins(0, 0, inset_, 0);
  setStyleSheet(QString("#%1{background:#262626;border:none}").arg(objectName()));
  viewport()->setAutoFillBackground(false);
  // (the arrows: over the bar's ends, only while there is more of it that way)
  auto arrow = [this](const QString& t, int dir) {
    auto* b = new QToolButton(this); b->setText(t); b->setFocusPolicy(Qt::NoFocus); b->setCursor(Qt::PointingHandCursor); b->setAutoRepeat(true);
    b->setStyleSheet("QToolButton{background:rgba(38,38,38,235);color:#d0d0d4;border:none;font-size:16px;font-weight:bold;padding:0}"
                     "QToolButton:hover{background:#3a3f4a}");
    connect(b, &QToolButton::clicked, this, [this, dir] { QScrollBar* s = horizontalScrollBar(); s->setValue(s->value() + dir * std::max(60, viewport()->width() / 3)); });
    b->hide(); return b; };
  l_ = arrow(QString::fromUtf8("‹"), -1); r_ = arrow(QString::fromUtf8("›"), 1);
  l_->setToolTip(tr("More of the bar to the left (or the wheel over the bar)")); r_->setToolTip(tr("More of the bar to the right (or the wheel over the bar)"));
  connect(horizontalScrollBar(), &QScrollBar::rangeChanged, this, [this] { sync(); });
  connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { sync(); });
}

// (what the window has to give it: next to nothing — the bar scrolls; as wide as the bar when there is room)
QSize ScrollStrip::minimumSizeHint() const { return QSize(inset_ + 80, height()); }
QSize ScrollStrip::sizeHint() const { const QWidget* w = widget(); return QSize((w ? w->sizeHint().width() : 0) + inset_, height()); }

void ScrollStrip::wheelEvent(QWheelEvent* e) {
  QScrollBar* s = horizontalScrollBar(); if (s->maximum() <= 0) { e->ignore(); return; }
  const QPoint d = e->angleDelta(); const int step = d.x() != 0 ? d.x() : d.y();
  s->setValue(s->value() - step / 2); e->accept();
}

void ScrollStrip::resizeEvent(QResizeEvent* e) { QScrollArea::resizeEvent(e); sync(); }

void ScrollStrip::sync() {
  const QScrollBar* s = horizontalScrollBar(); const int h = height(), w = 18, right = width() - inset_;
  l_->setGeometry(0, 0, w, h - 1); r_->setGeometry(right - w, 0, w, h - 1);
  l_->setVisible(s->maximum() > 0 && s->value() > s->minimum()); r_->setVisible(s->maximum() > 0 && s->value() < s->maximum());
  l_->raise(); r_->raise();
}

}  // namespace hm::ui
