// The HTML version's look as a Qt style sheet: its colours (--bg #1e1e1e, --panel #262626, --panel2 #2e2e2e, --line
// #3a3a3a, --txt #cfcfcf, --mut #8a8a8a, --acc #4f7fd0, --sel #3a5585), Segoe UI 12 px, its buttons (button.on — the
// selection blue, button.primary — green), sliders, scroll bars and panels. Images: the ones the page embedded
// (resources/images, ":/img/<name>").
#pragma once
#include <QColor>
#include <QCursor>
#include <QIcon>
#include <QPixmap>
#include <QString>
#include <functional>

class QAbstractButton;
class QAction;
class QApplication;
class QMenu;
class QObject;
class QPushButton;

namespace hm::ui {

namespace col {
inline const QColor bg{0x1e, 0x1e, 0x1e}, panel{0x26, 0x26, 0x26}, panel2{0x2e, 0x2e, 0x2e}, line{0x3a, 0x3a, 0x3a},
    txt{0xcf, 0xcf, 0xcf}, mut{0x8a, 0x8a, 0x8a}, acc{0x4f, 0x7f, 0xd0}, sel{0x3a, 0x55, 0x85};
}

// the palette (27.11): every colour a panel's own style sheet names is taken to the nearest of these — the greys to the ramp, the
// blues to the accent's family; a colour far from all of them (a warning's red, a check's gold, the Inspector's navy) stays its own.
// Change a colour here and it changes wherever the panels wrote one like it
namespace pal {
inline const QColor accent{0x4f, 0x7f, 0xd0}, accentHi{0x6f, 0x9f, 0xe8}, accentBg{0x3a, 0x55, 0x85}, accentDeep{0x2c, 0x3a, 0x55}, accentText{0xcf, 0xe0, 0xff};
}
QString css(const QString& sheet);                  // (a style sheet with its colours taken to the palette)
void applyTheme(QApplication& app);
QPixmap image(const QString& name);                 // ":/img/<name>.png|jpg|webp"
QIcon icon(const QString& name);
// the show / hide eye (drawn: an outline and its pupil; closed — the lid's line), 16 px (crisp on HiDPI)
QPixmap eyePix(bool open, const QColor& c = QColor(0xcf, 0xcf, 0xcf));
QIcon eyeIcon(bool open);
// the pointer of a tool: the arrow with the tool's picture beside it, lower right (the hot spot — the arrow's tip)
QCursor badgeCursor(const QString& image);

// The commands used rarely, behind one button: a menu. What is pressed again and again while working stays a button of its own.
// An item keeps the caption and the tip the command had as a button, so a key given to it (End over it) goes on working
// (Keymap::triggerCustom looks through the menus of the buttons on screen). moreMenu: the button gets the menu (its tips shown);
// moreButton: a small button with the "more" dots and no words — tip says what is in it
QMenu* moreMenu(QAbstractButton* b);
QAction* menuItem(QMenu* m, const QString& text, const QString& tip, QObject* ctx, std::function<void()> f, const QString& icon = {});
QPushButton* moreButton(const QString& tip, QMenu** menu);

}  // namespace hm::ui
