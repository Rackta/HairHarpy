// The Paint room's panels of the right column: Layers (layers, masks, fill / adjustment layers, blends), Brush (the brush list with
// the ABR import, the dynamics, the bump / flow modes), Bake (a high-poly onto a low-poly's UVs, the bump read as a normal map),
// Bridge (Photoshop / 3D-Coat) and Lighting & Toon (the light rig, the toon shader with its anisotropic highlight).
#pragma once
#include <QWidget>
#include <QPointF>
#include <functional>
#include "paint/LayerFx.h"

namespace hm {

class PaintSession;
class Viewport;
class Scene;

QWidget* makePaintLayersPanel(PaintSession* s, Viewport* vp);
// the reference: a picture beside the work (the author, 18.11 — the dress's concept was looked at in a messenger and a viewer) —
// opened, dropped or pasted; the wheel zooms, a drag moves it, a click takes its colour into the palette
QWidget* makePaintReferencePanel(PaintSession* s);
// listOut: the brush list (with its commands) made as a widget of its own — a column beside the settings; null: in the panel
// the notes of a panel: kept on it (its "help" property), shown by the "?" on its title — not as text in the panel (the author, 17.11)
void addHelp(QWidget* panel, const QString& text);
void paintPieceMenu(PaintSession* s, Viewport* vp, const QPointF& m);   // (a short RMB click on the model: Copy to all the same)
QString paintCopyToSame(PaintSession* s, Viewport* vp, const QPointF& m, int* count = nullptr);   // (the same without the menu: the piece under m)
int paintBakeLight(PaintSession* s, Viewport* vp, const paint::LightBake& o, bool cast, QString* why = nullptr);   // (Bake light without its window: the layer's id)
QString helpOf(QWidget* panel);                    // (the panel's notes and every part's of it, one paragraph each)
void exportPaintMaps(PaintSession* s, QWidget* parent, const QString& autoDir = {}, const QString& shot = {}, const QString& autoOpts = {});   // (autoDir — checks: the window saved to shot, then exported there unasked)   // (every map that has layers, for every UV set, as PNGs into a folder)
void faceSdfDialog(PaintSession* s, Viewport* vp);   // (Paint → Face SDF…: the steps ticked, the picture saved and worn)
std::vector<QImage> faceSdfSteps(PaintSession* s, const std::vector<int>& layerIds);   // (Face SDF: the light steps out of layers, bottom → top)
QString faceSdfMake(PaintSession* s, const std::vector<QImage>& steps, double a0, double a1, const QString& path, bool wear);   // (the picture written, worn if asked; "!" + why not)
QString importSetGuess(const std::vector<QString>& names, const QString& file);   // (the UV set a texture's file name holds — 3D-Coat's Albedo_<model>_<set>.psd; empty: none)
bool importSetAsk(PaintSession* s, Viewport* vp, const QString& file);   // (Layers from a file: which UV set — the one the file's name holds offered first; false — cancelled)
std::function<int(int, int)> layerSizeAsk(PaintSession* s, Viewport* vp);   // (Layers from a file bigger than the texture: raise the texture / scale the file down / cancel → 1 / 0 / −1)
QWidget* makePaintBrushPanel(PaintSession* s, QWidget** listOut = nullptr);
QWidget* makePaintBakePanel(PaintSession* s, Viewport* vp, Scene* sc);
QWidget* makePaintBridgePanel(PaintSession* s, Viewport* vp, Scene* sc);
QWidget* makePaintLookPanel(PaintSession* s);
int paintHairColours(PaintSession* s, const QImage& picture, bool keepHighlights, float highlightAt, const QString& name);   // (Hair colours from a picture: the Gradient Map layer's id, −1 — nothing to match; highlightAt < 0 — found by itself)

}  // namespace hm
