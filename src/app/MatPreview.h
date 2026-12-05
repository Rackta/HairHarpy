// The material library's look of a material: a sixteen-sided die without pips (its faces spread evenly over a sphere — pentagons and hexagons, as a resin d16 — its edges rounded) — drawn on the
// CPU by sphere tracing, lit as the viewport lights a model and shaded by the material's own shader: standard (its colour, its map,
// roughness, metal, specular, the clay look — mesh_tex.frag's maths) or toon (the parameters packed as toon.frag reads them — every
// block's switch honoured — and toon_core's maths, its outline round the silhouette). Transparent ground.
#pragma once
#include <QImage>
#include <QJsonObject>
#include <QString>
#include <functional>

namespace hm::matpreview {

// eff: the material's parameters with its defaults (toon::Lib::paramsOfKey); tex: a map's picture by its reference (a file, a SmartTexture)
// shape: what the material is shown on — 0 a ball, 1 a flat tile, 2 the die, 3 a head, 4 a cylinder; −1 — the one picked (remembered)
QImage dice(const QJsonObject& eff, int px, const std::function<QImage(const QString&)>& tex = {}, int shape = -1);
int shape(); void setShape(int s);
// a picture made small (fitting side × side, smooth) — kept by the picture's cacheKey: a 4096 SmartTexture is not scaled again at every
// preview and every slot drawn (29.11)
QImage small(const QImage& img, int side);

}  // namespace hm::matpreview
