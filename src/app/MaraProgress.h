// A long job's window in the Inspector's look (02.12, the author: "we have the Inspector's window with the loading and Mara who reacts" —
// the texture export showed a plain Qt progress box): Mara at work (petted on her head as everywhere), the title, what is done now, the
// bar and Stop; at the end — Mara pleased (or sorry), the result, Open folder and OK.
#pragma once
#include <QFrame>
#include <QString>

class QLabel;
class QProgressBar;
class QPushButton;

namespace hm {

class MaraProgress : public QFrame {
  Q_OBJECT
public:
  MaraProgress(QWidget* parent, const QString& title, int total);
  bool step(int done, const QString& what);       // (the bar moved, the line shown; false — Stop was pressed)
  bool stopped() const { return stopped_; }
  void setTotal(int total);                         // (the work's size known later: the bar's end moved)
  void finish(const QString& title, const QString& text, bool good, const QString& folder = {});   // (stays open till OK — Esc, a click outside it does not close it)
private:
  QLabel *mara_, *title_, *text_; QProgressBar* bar_; QPushButton *stop_, *open_, *ok_;
  int total_ = 1; bool stopped_ = false; QString folder_;
  void placeOver();
};

}  // namespace hm
