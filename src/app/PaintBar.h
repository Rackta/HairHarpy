// The Paint room's bars: the top one (Symmetry, the display mode, the map painted) and the second one (the brush's quick
// settings, the map's own).
#pragma once
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QComboBox;

namespace hm {

class PaintSession;
class Viewport;

QStringList paintDisplayModes();                 // std flat normal (the keys; the hotkeys 1 2 3 in this order)
QString paintDisplayName(const QString& key);
QWidget* makePaintTopBar(PaintSession* s, Viewport* vp, std::function<void()> openMaterial);
QWidget* scrollableBar(QWidget* inner);
// the maps into a list under their groups — the toon shader's blocks in its order (Base colour, Relief, Shadows…): a group's title a
// row that is not picked; result: the Relief's "Normal map (the result)" too (29.11)
void fillMapList(QComboBox* c, bool result = true);   // (a bar scrolled sideways in a narrow window: its widgets never laid one over another)
QWidget* makePaintModeBar(PaintSession* s, Viewport* vp, std::function<void(bool)> setProjection);

}  // namespace hm
