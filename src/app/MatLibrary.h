// The material library (27.11, replaces UV Mats and the shader mode's switch): one window — on the left every material of the project as
// a die lit by its shader, its instances in a row beside it, "+" under them for a new one; a right click — rename, put on the selected
// polygons or objects, take off them, select what wears it, delete. In the middle the picked one's settings: for a material its shader
// (Standard, the presets — clay, gold, silver…, Toon and its presets) as dice, then its blocks — a toon's each switched on or off, a map
// slot showing its picture; for an instance the material it is made from, then the same blocks: a value changed in it shows ↺ (back to
// the material's), the rest follow the material (as Unreal's material instances). On the right the texture library: the SmartTextures —
// the Paint room's layers of a UV set for one map, composed — and the pictures; one dragged onto a map slot.
#pragma once
#include <QCoreApplication>
#include <QPushButton>
#include <functional>

namespace hm {
class Viewport; struct Scene;

// the window (one, reused); libChanged — the library written back to the project and drawn again
QWidget* materialLibrary(Scene* sc, Viewport* vp, std::function<void()> libChanged, QWidget* parent);
// (checks: the window drawn into a picture, the key picked — "m:<id>" / "i:<id>", empty — as it is)
bool materialLibraryGrab(const QString& png, const QString& pick = {});
bool materialLibraryClickTile(const QString& name);   // (checks: a real mouse press on the tile of that name — a material, an instance, a preset)
// F2 with the window in front or under the pointer: the picked material / instance renamed (true — it was the library's)
bool materialLibraryRename();
bool materialLibraryShot(const QString& png);   // (checks: the window as it is now, saved)
void materialLibraryPick(const QString& key);   // (the window open: that material / instance picked)

// its button (the Topology room's modes, the Paint room's tools): a die of gold
class MatLibButton : public QPushButton {
  Q_DECLARE_TR_FUNCTIONS(hm::MatLibButton)   // (no Q_OBJECT: tr() under its own name, as lupdate files it — else the base class's, never translated)
public:
  explicit MatLibButton(int px, QWidget* parent = nullptr);
};

}  // namespace hm
