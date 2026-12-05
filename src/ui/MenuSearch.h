// A search line on top of every long menu of the program (the author's note, 26.11: "in the menus with many items, a search that
// leaves only the items holding the typed words or parts of words"). Installed once on the application: a menu of 12 or more plain
// items gets the line when it opens, the keys typed go into it at once, Enter takes the first item left.
#pragma once
#include <QObject>

namespace hm::ui {

class MenuSearch : public QObject {
public:
  static void install();                 // (once, after the QApplication is made)
  static constexpr int MinItems = 12;
protected:
  bool eventFilter(QObject* o, QEvent* e) override;
private:
  using QObject::QObject;
};

}  // namespace hm::ui
