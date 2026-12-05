// The Hair Guide tool's data (the Hair room) — after VRoid Studio's hand-drawn hair, reworked for this program's locks.
// A guide is a surface round the head: a grid of control points (rows run root → tip, row 0 on the head) through which a
// smooth surface passes (Catmull–Rom both ways). It is made from a preset (bangs, sides, back) fitted on Head Collision,
// then shaped by dragging its points. On it the user paints a mask with a marker in many colours: each colour is a lock of
// its own (two colours side by side — two locks), the eraser clears. The mask lies in the guide's own coordinates (u across,
// v down: a picture over the surface), so it follows the guide while the guide is reshaped. Convert reads the mask row by
// row down the guide: every stretch of one colour carried on from the row above is one lock; where one splits, the widest
// part goes on and the others start locks of their own; a colour in two separate patches — two locks. Each lock becomes two curves along its edges (the tip shared) and a flat wall between them, in the guide's group.
// Converting again replaces the locks the guide made before.
// The guide lives in a group's record: raw "hguide" (so it is saved, undone and deleted with the group).
#pragma once
#include "core/Math.h"
#include <QColor>
#include <QImage>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

namespace hm {
class Scene;
struct CurveSampling;
namespace hguide {

using UV = std::array<double, 2>;
// a ray at the head (Head Collision): from o along d — the first hit, or the last one (outermost: the outer surface)
using HeadHit = std::function<std::optional<Vec3>(const Vec3& o, const Vec3& d, bool outermost)>;

struct Params {
  QString preset = "bangs";   // bangs | sideL | sideR | back
  int cols = 7, rows = 6;     // control points across / down
  double span = 1;            // × the preset's width round the head
  double length = 1;          // × the preset's length hanging below the head
  double offset = 0.03;       // the distance from the head — a share of the head's height
};

struct Guide {
  Params P;
  Vec3 center; double H = 1;            // the head's middle and height when made (the presets' frame)
  std::vector<Vec3> base;               // the preset's points (rows × cols, row by row)
  std::vector<Vec3> d;                  // the user's moves of each point (kept when the settings make the base anew)
  // the layers (the author, 29.11: "instead of colours — layers"): each a mask of its own — Grayscale8, x — u, y — v (row 0
  // at the root), the pixel the colour's number (0 — none); a layer's locks keep their shapes over the others' (overlapping),
  // subtracting the other layers from one cuts it to their borders. The marker paints on the active one, drawn on top
  // ignoreCrown: the layer's locks go on over the Crown area (not cut at its edge)
  struct Layer { QString name; QImage mask; bool visible = true; bool ignoreCrown = false; };
  std::vector<Layer> layers; int active = 0;
  QImage& M() { if (layers.empty()) layers.push_back({QStringLiteral("Layer 1"), {}, true}); active = std::clamp(active, 0, int(layers.size()) - 1); return layers[size_t(active)].mask; }
  const QImage& M() const { static const QImage none; return layers.empty() ? none : layers[size_t(std::clamp(active, 0, int(layers.size()) - 1))].mask; }
  // the Crown (the author, 29.11): the guide's top down to this share of its length becomes a Crown at Convert — the top edge
  // the parting line, its lower edge the lower connector, crown curves between; the locks painted into it are cut at its edge
  // (unless their layer ignores it) and their roots attached to the lower connector. 0 — no crown
  double crown = 0;
  double lift = 0.004;                  // the locks stand this far off the guide — a share of the head's height
  double nsign = 1;                     // (the normal's side: away from the head)
  std::vector<int> made;                // the items the last Convert made
  int cols() const { return P.cols; }
  int rows() const { return P.rows; }
  Vec3 ctrl(int i, int j) const { const size_t k = size_t(j) * size_t(P.cols) + size_t(i); return base[k] + d[k]; }
  bool symmetric() const { return P.preset == "bangs" || P.preset == "back"; }   // (about the head's middle: x ↔ −x)
};

QJsonObject toJson(const Guide& g);
std::optional<Guide> fromJson(const QJsonObject& o);
bool isGuideGroup(const Scene& sc, int id);
int guideOfItem(const Scene& sc, int id);                      // (the guide group the item is in, or is; −1 — none)

// the preset's points made for P (the user's moves kept, resampled if the grid's size changed)
void build(Guide& g, const HeadHit& hit, const Box3& head);
Guide make(const Params& P, const HeadHit& hit, const Box3& head);

// the surface: a point at (u, v) ∈ [0, 1]², its normal (away from the head)
Vec3 at(const Guide& g, double u, double v, Vec3* normal = nullptr);
// the surface sampled: (nu × nv points, row by row), with normals; triangles two a cell
struct Dense { int nu = 0, nv = 0; std::vector<Vec3> p, n; std::vector<uint32_t> tris;
  Vec3 at(double u, double v, Vec3* normal = nullptr) const; };   // (bilinear between the samples — fast)
Dense dense(const Guide& g, int perCell = 6);
UV uvOfHit(const Dense& D, int tri, const Vec3& p);              // (a point of a dense triangle → its (u, v))
// the size of a step in u / in v on the surface there (world units per 1.0 of u / v)
std::array<double, 2> metric(const Dense& D, double u, double v);

// the colours: 1 … TWIN — painted ones; the mirrored half of a colour k (Symmetry) is k + TWIN — a lock of its own
const int TWIN = 120;
inline int twinOf(int k) { return k <= 0 ? 0 : k > TWIN ? k - TWIN : k + TWIN; }
QColor colourOf(int k);                                         // (as shown: a hue of its own; the twin a little darker)
// the marker: an ellipse of radii (ru, rv) — in u, v — painted with colour k (0 — erased) round c
void stamp(Guide& g, const UV& c, double ru, double rv, int k);
// the mask's runs of one colour: per mask row y, [x0, x1 (inclusive), colour]
std::vector<std::vector<std::array<int, 3>>> runs(const QImage& mask);
std::vector<int> coloursUsed(const QImage& mask);              // (the colours painted, twins as their own numbers)
std::vector<int> coloursUsed(const struct Guide& g);           // (on every layer)
int subtract(Guide& g, int target, const std::vector<int>& from);   // (the target layer cleared where the others are painted; pixels cleared)

// the locks the mask holds: their edges on the guide (root → tip), lifted off it by `lift`
struct Lock { std::vector<Vec3> L, R; std::vector<UV> uvL, uvR; int colour = 0; bool flat = false; bool atCrown = false; };   // (flat: cut off — the edges end apart, no shared tip; atCrown: cut at the Crown's edge — its root goes onto the lower connector)
std::vector<Lock> locks(const Guide& g, const Dense& D);
// the Crown's area: the mask row where it ends (0 — none); its lines — the parting line along the guide's top edge (left → right)
// and crown curves (root on its lower edge → the top)
int crownRow(const Guide& g, int maskH);
struct CrownLines { std::vector<Vec3> part; std::vector<std::vector<Vec3>> rads; };
std::optional<CrownLines> crownLines(const Guide& g, const Dense& D);

// a control point dragged by D: its neighbours with it (soft — how far, in grid cells), mirrored across x (sym)
void dragPoint(Guide& g, int i, int j, const Vec3& D, const std::vector<Vec3>& d0, double soft, bool sym);
int fill(Guide& g, int x, int y, int k);                       // (the marker's fill: the region of one number at x, y — colour k; pixels changed)
// (RMB in the marker, 05.12: a lock's outline filled — on its line: the room the line closes, in its colour; in an empty room:
// the room, in colour k. Gaps in the line up to 2·gap pixels are closed. −1 — the room is not closed (it reaches three sides
// of the panel), 0 — nothing to fill; else the pixels changed)
int fillOutline(Guide& g, int x, int y, int k, int gap);
// (a layer's symmetry: "lr" — the left half onto the right, "rl" — the right onto the left, "flip" — the halves swapped; each colour
// as its twin)
void mirrorMask(QImage& m, const QString& how);

// the locks made: curves along the edges, a flat wall between each pair (in the group); the old ones the guide made go first
// (cc: the curves' samples — deleting the old ones keeps the network right); → the message ('!' — nothing done)
QString convert(Scene& sc, const std::unordered_map<int, CurveSampling>& cc, int groupId, std::vector<int>* made);

}  // namespace hguide
}  // namespace hm
