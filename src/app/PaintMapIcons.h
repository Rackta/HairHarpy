// The Paint room's maps as small drawn pictures (29.11): the brush's map switches (as 3D-Coat's brush channels — colour, depth, gloss…)
// and the marks in a layer's row that say which maps it holds. Each map its own sign in its own colour: the colour three dots, the relief
// a bump, the shade a dark half-moon, the highlight a star, the rim a lit edge, emission a sun, metal a shining ball…
#pragma once
#include "paint/PaintDoc.h"
#include <QPixmap>
#include <QWidget>

class QComboBox;

namespace hm {

class PaintSession;

QPixmap paintMapIcon(paint::Channel ch, int px, bool tile = false);   // (tile: on a dark rounded tile — a button's face)
// the Map picker (30.11): the map shown and, in its list, the brush's maps — the names on the left (a click: that map shown, its mode on),
// their icons and boxes on the right (what a stroke writes; a right click — its value)
QWidget* makeMapPicker(PaintSession* s);
void inkMenu(PaintSession* s, paint::Channel c, QWidget* anchor, const QPoint& global);

}  // namespace hm
