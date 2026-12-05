// 3D-Coat's .uv — the Retopo / UV room's mesh saved with its UV Sets (26.11: the author laid the staff's UV out again in 3D-Coat,
// saved it as StafUV.uv and wanted the project's UV brought up to date; then: "import and export of the sets in this format").
// What is known of the file (read from one, Moon Enchanter, 3D-Coat 2025.11):
//   "SMLC", 0, a table (u32 count, then count × (u32 index, u32 value)) — kept as it is;
//   the edge marks: u32 count, count × (i32 a, i32 b, i32 1) — a, b ≥ 0: an edge the UV is cut along (a seam, a set's border);
//     ~a, ~b (negative): an edge marked otherwise (the seams marked for Unwrap) — kept;
//   "6REV:" … the XML of the retopo groups (<RetopoGroup><Name>) and the UV Sets (<RetopoUVSet><Name>);
//   "\n\0", u32 nv, nv × 3 f32 — the points; u32 nt, nt × 2 f32 — the UV points; u32 nf, then per polygon: u32 (group << 8 | 1),
//     u32 (set << 8), u8 0, u32 n, n × u32 point (closed: the first again at the end), u32 n, n × u32 UV point;
//   the rest ("2LES" — a selection, …) — kept as it is.
// Writing: a file 3D-Coat made is the base — only the UV points, the polygons' UV indices and the cut edges are written anew.
#pragma once
#include "core/Math.h"
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <array>
#include <vector>

namespace hm::coatuv {

struct Face { int group = 0, set = 0; std::vector<int> v, t; };   // (v, t: open — the closing repeat dropped)
struct File {
  QStringList groups, sets;
  std::vector<Vec3> pos;
  std::vector<std::array<float, 2>> uv;
  std::vector<Face> faces;
  QByteArray raw;                       // (the whole file: the base for writing)
  qsizetype marksAt = 0, marksEnd = 0;  // (the edge marks: their count's offset, the end)
  qsizetype uvAt = 0, facesEnd = 0;     // (the UV points' count's offset; the end of the polygons)
  std::vector<std::array<int, 2>> otherMarks;   // (the negative marks, as stored)
  std::vector<std::array<int, 2>> cutMarks;     // (the cut edges, as stored)
};
bool read(const QString& path, File& f, QString* why = nullptr);
// the base with the UV points and each polygon's UV indices replaced (faces parallel to base.faces; uv the new UV points), the cut
// edges made anew from them; the rest as it was
// changed (parallel to the polygons; empty — all): the polygons whose UV was changed — an edge of none of them keeps 3D-Coat's own mark
QByteArray write(const File& base, const std::vector<std::array<float, 2>>& uv, const std::vector<std::vector<int>>& faceT, const std::vector<char>& changed = {});

// ---- matching a mesh to a group of the file: the same polygons, maybe moved / turned / scaled (3D-Coat's scene vs the project's) ----
struct Similarity { double s = 1; double R[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}; Vec3 t; Vec3 apply(const Vec3& p) const; };
// the transform taking the points a onto the points b (b ≈ s·R·a + t) — found from their shapes: principal axes (every sign), then
// closest points (ICP) — a and b need not be in the same order; err: the mean distance left, a share of b's size
Similarity align(const std::vector<Vec3>& a, const std::vector<Vec3>& b, double* err = nullptr);
// the nearest of pts to each query (a grid; −1 — none)
std::vector<int> nearest(const std::vector<Vec3>& pts, const std::vector<Vec3>& query);
// the best transform for points already paired (a[i] → b[i]); fixedScale > 0 — that scale kept
Similarity fitPairs(const std::vector<Vec3>& a, const std::vector<Vec3>& b, double fixedScale = 0);

}  // namespace hm::coatuv
