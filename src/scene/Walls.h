// NURBS walls (item 'surface': a wall between curves a and b) as the HTML version builds them for the viewport:
// wallShapeRows — the wall's own adaptive rows along both curves (the new logic: the shape only, no loops), then
// surfaceData — a grid of quads between them with Width segments and Bulge (and the twin wall back, p.b2on).
// (Only the new logic: old-logic projects aren't supported.)
#pragma once
#include "scene/Scene.h"
#include <array>
#include <set>
#include <unordered_map>
#include <vector>

namespace hm {

// every curve sampled as rebuildCurve does: 24 points a segment + the cumulative arc length
struct CurveSampling { std::vector<Vec3> p; std::vector<int> seg; std::vector<double> arc; };
using CurveCache = std::unordered_map<int, CurveSampling>;
CurveCache sampleAllCurves(const Scene& sc);

struct WallMesh {
  int surfaceId = 0;
  std::vector<Vec3> pos;
  std::vector<std::array<int, 4>> quads;     // (a quad collapsed at a pointed end keeps its 4 indices)
  std::vector<int> vrow;                     // each vertex's row (an edge within one row runs across the lock)
  // the grids in pos: the wall's own, then its twin's (back from b to a) — R rows of M points from pos[start]
  struct Grid { int start = 0, R = 0, M = 0; bool twin = false; std::vector<double> rowV; };   // (rowV: of a converted modifier's walls — each row's cross-section, a share 0…1 of the anchors)
  std::vector<Grid> grids;
};

// polyFlatIndex: the triangles of polygons as the HTML version cuts them (each polygon's fan from its own "provoking"
// corner) — anything that intersects the wall triangles (the cocoon rings on the lock) must cut the same diagonals
std::vector<uint32_t> polyFlatIndex(const std::vector<std::vector<int>>& faces, int nv);

double projectStep(const Scene& sc);
double usedStep(const Scene& sc);           // the step most walls' groups use (0: none)         // defaultStep: settings.step, else the step most walls' groups use, else headH / 24
double loopStep(const Scene& sc, const Item& it);   // convOf(it).step

// every visible wall's mesh (one per surface item; a twin wall is appended to its surface's mesh); only — just these
// surfaces; draft — the coarser row search used while anchors are dragged
std::vector<WallMesh> buildWalls(const Scene& sc, const CurveCache& cc, bool includeHidden = false,
                                 const std::set<int>* only = nullptr, bool draft = false);
// one curve sampled as rebuildCurve does
CurveSampling sampleCurveFull(const Scene& sc, const Item& c);

// a wall whose two curves end on one braid connector (on its anchors or attached to it): the ring's points between the two
// ends both ways round, as anchor ids, each arc ordered from curve a's end to curve b's (p.broot — "Segments to the
// connector": the wall's width segments end on the points of one arc, its twin's on the other's)
struct WallBraidRoot { int conn = -1, ea = -1, eb = -1; std::array<std::vector<int>, 2> arc; };
std::vector<WallBraidRoot> wallBraidRoots(const Scene& sc, const Item& sf);
// which arc the wall itself takes (the twin — the other): the shorter way round between its curves' ends (the author, 28.11:
// "to the shortest" — two neighbouring points: one segment), the other one with "Bulge to the other side"
// (p.brule 2 — the shortest; a wall stuck to a connector before (no brule) — the longer, as it was made: its "Bulge to the
// other side" was set to get the short way, so it stays as the author left it)
inline int wallBraidArc(const WallBraidRoot& r, bool flip, bool shortest = true) {
  return int(shortest ? r.arc[1].size() < r.arc[0].size() : r.arc[1].size() > r.arc[0].size()) ^ int(flip); }
inline bool wallBraidShortest(const QJsonObject& p) { return p.value("brule").toInt(0) >= 2; }

}  // namespace hm
