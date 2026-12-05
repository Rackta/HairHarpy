#include <QElapsedTimer>
// ⌇ A braid of segments (Braid.h, "Segments"): the approved exemplar segment (BraidSegTemplate.inc) laid in a herringbone
// along the braid's curve — strand 1's segments one module (√2) apart, strand 2 the mirror of strand 1 about x = 1.06,
// half a module up. Their meeting points are welded, so the segments are one mesh: each a surface of its own (its
// polygons, its brushed offsets) that never comes off its neighbours. Density: the whole assembly subdivided together
// (Edge Flow: a new point on the smooth curve through its edge's line; on a seam — an edge bent more than 30°, the
// valleys between the lobes — on the edge itself), so the segments always share their edges' points. In the exemplar's
// space x is across, y along, z in depth (front +z); the assembly's y runs along the curve, its x and z scaled by the
// radius there (the radius × the radius graph), z flattened by Flatten.
#include "scene/Braid.h"
#include "scene/Network.h"
#include <QJsonArray>
#include <QFile>
#include <QJsonDocument>
#include <QObject>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <unordered_map>
#include <functional>
#include <list>
#include <mutex>

namespace hm::braid {

namespace {
#include "scene/BraidSegTemplate.inc"
#include "scene/BraidSegTemplateLow.inc"
#include "scene/BraidSegTemplateLow2.inc"
#include "scene/BraidSegTemplateLow3.inc"
const double SD = 1.4142135623730951, CX = 1.06;         // the module (a strand's next segment), the mirror plane
const int MAXLVL = 2, MINLVL = -3, MAXPAIRS = 80;   // (density −3: the lowest segment (Low2.inc), −2: the very low one (Low3.inc), −1: the low one (Low.inc); 0: the exemplar; 1, 2: it subdivided)
const double PI = 3.14159265358979323846;

struct QM { std::vector<Vec3> p; std::vector<std::array<int, 4>> f; };   // (a triangle: its 4th corner −1 — the low segment only; subdivided are quads only)
int fsize(const std::array<int, 4>& f) { return f[3] < 0 ? 3 : 4; }
using EKey = std::pair<int, int>;
EKey ek(int a, int b) { return a < b ? EKey{a, b} : EKey{b, a}; }

// one step of subdivision: each quad into four. The old points keep their place and number; then a point per edge (in
// the order the polygons meet them), then one per polygon; polygon fi's children are 4·fi + k (k — its corner)
struct Sub { QM m; std::map<EKey, int> ep; int nV = 0, nE = 0; };
const bool CC_SMOOTH = true;                              // (×4, ×16: Catmull-Clark — smooth; false: the interpolating step alone)
Sub subdivide(const QM& m, bool flow) {
  Sub o; o.nV = int(m.p.size()); const int n = o.nV;
  std::map<EKey, std::vector<int>> ef; std::vector<EKey> order;
  for (size_t fi = 0; fi < m.f.size(); fi++) for (int k = 0; k < 4; k++) { const EKey e = ek(m.f[fi][size_t(k)], m.f[fi][size_t((k + 1) % 4)]); auto& l = ef[e]; if (l.empty()) order.push_back(e); l.push_back(int(fi)); }
  std::vector<std::vector<int>> nb(static_cast<size_t>(n)), vf(static_cast<size_t>(n)), bn(static_cast<size_t>(n));
  for (size_t fi = 0; fi < m.f.size(); fi++) for (int k = 0; k < 4; k++) vf[size_t(m.f[fi][size_t(k)])].push_back(int(fi));
  for (auto& [e, fs] : ef) { nb[size_t(e.first)].push_back(e.second); nb[size_t(e.second)].push_back(e.first); if (fs.size() == 1) { bn[size_t(e.first)].push_back(e.second); bn[size_t(e.second)].push_back(e.first); } }
  std::vector<Vec3> fn(m.f.size());
  for (size_t fi = 0; fi < m.f.size(); fi++) { const auto& f = m.f[fi]; fn[fi] = (m.p[size_t(f[2])] - m.p[size_t(f[0])]).cross(m.p[size_t(f[3])] - m.p[size_t(f[1])]).normalized(); }
  // the point beyond x on the line y → x: along the border on a border edge; across a 4-edge inner point; none else
  auto beyond = [&](int x, int y) -> int {
    if (ef[ek(x, y)].size() == 1) { const auto& b = bn[size_t(x)]; if (b.size() != 2) return -1; return b[0] == y ? b[1] : b[0]; }
    if (nb[size_t(x)].size() != 4 || !bn[size_t(x)].empty()) return -1;
    std::set<int> near{y};
    for (int fi : vf[size_t(x)]) { const auto& f = m.f[size_t(fi)]; if (std::find(f.begin(), f.end(), y) == f.end()) continue; const int k = int(std::find(f.begin(), f.end(), x) - f.begin()); near.insert(f[size_t((k + 1) % 4)]); near.insert(f[size_t((k + 3) % 4)]); }
    int r = -1, c = 0; for (int z : nb[size_t(x)]) if (!near.count(z)) { r = z; c++; } return c == 1 ? r : -1; };
  const double seamCos = std::cos(30 * PI / 180);
  o.m.p = m.p;
  for (const EKey& e : order) {
    const int a = e.first, b = e.second; const auto& fs = ef[e]; Vec3 P;
    const bool seam = fs.size() == 2 && fn[size_t(fs[0])].dot(fn[size_t(fs[1])]) < seamCos;
    if (flow && !seam) { const int za = beyond(a, b), zb = beyond(b, a);
      const Vec3 p0 = za >= 0 ? m.p[size_t(za)] : m.p[size_t(a)] * 2 - m.p[size_t(b)], p3 = zb >= 0 ? m.p[size_t(zb)] : m.p[size_t(b)] * 2 - m.p[size_t(a)];
      P = (m.p[size_t(a)] * 9 + m.p[size_t(b)] * 9 - p0 - p3) * (1.0 / 16); }   // (Catmull-Rom at the middle)
    else P = (m.p[size_t(a)] + m.p[size_t(b)]) * 0.5;
    o.ep[e] = int(o.m.p.size()); o.m.p.push_back(P); }
  o.nE = int(order.size());
  for (size_t fi = 0; fi < m.f.size(); fi++) {
    const auto& f = m.f[fi]; Vec3 E, C; int e4[4];
    for (int k = 0; k < 4; k++) { e4[k] = o.ep[ek(f[size_t(k)], f[size_t((k + 1) % 4)])]; E += o.m.p[size_t(e4[k])]; C += m.p[size_t(f[size_t(k)])]; }
    const int fp = int(o.m.p.size()); o.m.p.push_back(E * 0.5 - C * 0.25);   // (the edges' curves carried into the middle)
    for (int k = 0; k < 4; k++) o.m.f.push_back({f[size_t(k)], e4[k], fp, e4[(k + 3) % 4]}); }
  if (flow && CC_SMOOTH) {
    // Catmull-Clark (28.11, the author: "×4 and ×16 — the grid crumpled"): the step above runs its new rows exactly through
    // the coarser points, so the coarse facets come back as ripples; a smoothing step evens them. The creases between the
    // lobes (edges bent over 30°) and the open rims stay sharp (the crease rules); the numbering is the same, so the
    // brushed offsets carry between the densities as before
    const size_t nf = m.f.size(); std::vector<Vec3> F(nf);
    for (size_t fi = 0; fi < nf; fi++) { Vec3 c; for (int k = 0; k < 4; k++) c += m.p[size_t(m.f[fi][size_t(k)])]; F[fi] = c * 0.25; o.m.p[size_t(n + o.nE) + fi] = F[fi]; }
    std::vector<char> crease(order.size(), 0); std::vector<std::vector<int>> vce(static_cast<size_t>(n));
    for (size_t ei = 0; ei < order.size(); ei++) { const EKey e = order[ei]; const auto& fs = ef[e];
      const bool cr = fs.size() != 2 || fn[size_t(fs[0])].dot(fn[size_t(fs[1])]) < seamCos; crease[ei] = cr;
      const Vec3 mid = (m.p[size_t(e.first)] + m.p[size_t(e.second)]) * 0.5;
      o.m.p[size_t(n) + ei] = cr ? mid : (m.p[size_t(e.first)] + m.p[size_t(e.second)] + F[size_t(fs[0])] + F[size_t(fs[1])]) * 0.25;
      if (cr) { vce[size_t(e.first)].push_back(e.second); vce[size_t(e.second)].push_back(e.first); } }
    for (int v = 0; v < n; v++) {
      const auto& C2 = vce[size_t(v)]; const Vec3 S = m.p[size_t(v)];
      if (C2.size() == 2) { o.m.p[size_t(v)] = S * 0.75 + (m.p[size_t(C2[0])] + m.p[size_t(C2[1])]) * 0.125; continue; }   // (on a crease / a rim: along it)
      if (C2.size() > 2) continue;                                                                                          // (a corner: stays)
      const auto& fl = vf[size_t(v)]; const auto& nl = nb[size_t(v)]; const double k = double(nl.size()); if (fl.size() != nl.size() || k < 3) continue;
      Vec3 Q, R; for (int fi : fl) Q += F[size_t(fi)]; Q = Q / double(fl.size()); for (int u : nl) R += (S + m.p[size_t(u)]) * 0.5; R = R / k;
      o.m.p[size_t(v)] = (Q + R * 2 + S * (k - 3)) / k; }
  }
  return o;
}

// the segment alone at each density: its polygons, where its edges' new points go, each point's weight (0 on its rim,
// 1 farthest in — for Inflate)
struct TLevel { QM m; std::map<EKey, int> ep; int nE = 0; std::vector<double> w; };
double segDist(const Vec3& p, const Vec3& a, const Vec3& b) { const Vec3 ab = b - a; const double l = ab.lengthSq(), t = l > 0 ? std::clamp((p - a).dot(ab) / l, 0.0, 1.0) : 0; return (a + ab * t).distanceTo(p); }
std::vector<double> rimWeights(const QM& M) {
  std::map<EKey, int> cnt; for (auto& f : M.f) { const int n = fsize(f); for (int k = 0; k < n; k++) cnt[ek(f[size_t(k)], f[size_t((k + 1) % n)])]++; }
  std::vector<EKey> rim; for (auto& [e, c] : cnt) if (c == 1) rim.push_back(e);
  std::vector<double> w(M.p.size(), 0); double mx = 0;
  for (size_t v = 0; v < M.p.size(); v++) { double d = 1e300; for (auto& e : rim) d = std::min(d, segDist(M.p[v], M.p[size_t(e.first)], M.p[size_t(e.second)])); w[v] = d < 1e-9 ? 0 : d; mx = std::max(mx, w[v]); }
  for (double& x : w) x = mx > 0 ? x / mx : 0; return w;
}
const std::vector<TLevel>& tmpl() {
  static const std::vector<TLevel> L = [] {
    std::vector<TLevel> L(size_t(MAXLVL + 1));
    for (int k = 0; k < SEG_NV; k++) L[0].m.p.push_back(Vec3(SEG_V[k][0], SEG_V[k][1], SEG_V[k][2]));
    for (int f = 0; f < SEG_NF; f++) L[0].m.f.push_back({SEG_F[f][0], SEG_F[f][1], SEG_F[f][2], SEG_F[f][3]});
    for (int l = 0; l <= MAXLVL; l++) {
      const Sub s = subdivide(L[size_t(l)].m, true); L[size_t(l)].ep = s.ep; L[size_t(l)].nE = s.nE;
      if (l < MAXLVL) L[size_t(l + 1)].m = s.m;
      // (the weights: how far from the rim, on its own scale)
      L[size_t(l)].w = rimWeights(L[size_t(l)].m); }
    return L; }();
  return L;
}
// the low segments (no subdivision from them): −1 the low one, −2 the very low one, −3 the lowest
template <int NV, int NF> TLevel lowLevel(const double (&v)[NV][3], const int (&f)[NF][4]) {
  TLevel t; for (int k = 0; k < NV; k++) t.m.p.push_back(Vec3(v[k][0], v[k][1], v[k][2]));
  for (int i = 0; i < NF; i++) t.m.f.push_back({f[i][0], f[i][1], f[i][2], f[i][3]});
  t.w = rimWeights(t.m); return t;
}
const TLevel& tlow(int l) {
  static const TLevel A = lowLevel(SEGL_V, SEGL_F), B = lowLevel(SEGL3_V, SEGL3_F), C = lowLevel(SEGL2_V, SEGL2_F);
  return l <= -3 ? C : l == -2 ? B : A;
}
const TLevel& tlev(int l) { return l < 0 ? tlow(l) : tmpl()[size_t(l)]; }
struct Bounds { double xmin, ymin, ymax, zmin, zmax, w0, z0; };
const Bounds& bounds() {
  static const Bounds B = [] { Bounds b{1e300, 1e300, -1e300, 1e300, -1e300, 0, 0};
    for (int k = 0; k < SEG_NV; k++) { b.xmin = std::min(b.xmin, SEG_V[k][0]); b.ymin = std::min(b.ymin, SEG_V[k][1]); b.ymax = std::max(b.ymax, SEG_V[k][1]); b.zmin = std::min(b.zmin, SEG_V[k][2]); b.zmax = std::max(b.zmax, SEG_V[k][2]); }
    b.w0 = CX - b.xmin; b.z0 = (b.zmin + b.zmax) / 2; return b; }();
  return B;
}

// the assembly of N pairs at a density: its points (keys: each segment it belongs to, with its own number there), its
// polygons (fsrc: the segment and its polygon there)
struct Asm { QM m; std::vector<std::vector<std::pair<int, int>>> keys; std::vector<std::pair<int, int>> fsrc; double y0 = 0, y1 = 1; };   // (y0, y1: the braid's start and end along it)
int localOf(const std::vector<std::pair<int, int>>& keys, int seg) { for (auto& [s, l] : keys) if (s == seg) return l; return -1; }
Asm assemble(int N, int L) {
  Asm A; const auto& T = tlev(std::min(L, 0)); const int NV = int(T.m.p.size()), NF = int(T.m.f.size()); const double tol = 0.06; std::vector<Vec3> sum; std::vector<int> cnt;
  std::unordered_map<long long, std::vector<int>> grid; auto cell = [](double x) { return (long long)std::floor(x / 0.12); };
  auto hkey = [](long long a, long long b, long long c) { return (a * 73856093LL) ^ (b * 19349663LL) ^ (c * 83492791LL); };
  for (int i = 0; i < N; i++) for (int s = 0; s < 2; s++) {
    const int seg = 2 * i + s; std::vector<int> map(static_cast<size_t>(NV));
    for (int k = 0; k < NV; k++) {
      const Vec3& q = T.m.p[size_t(k)]; const Vec3 p = s ? Vec3(2 * CX - q.x, q.y + SD / 2 + i * SD, q.z) : Vec3(q.x, q.y + i * SD, q.z);
      int hit = -1; const long long cx = cell(p.x), cy = cell(p.y), cz = cell(p.z);
      for (long long a = cx - 1; a <= cx + 1 && hit < 0; a++) for (long long b = cy - 1; b <= cy + 1 && hit < 0; b++) for (long long c = cz - 1; c <= cz + 1 && hit < 0; c++) {
        auto g = grid.find(hkey(a, b, c)); if (g == grid.end()) continue;
        for (int j : g->second) if ((sum[size_t(j)] / cnt[size_t(j)]).distanceTo(p) < tol && localOf(A.keys[size_t(j)], seg) < 0) { hit = j; break; } }
      if (hit < 0) { hit = int(sum.size()); sum.push_back(Vec3()); cnt.push_back(0); A.keys.emplace_back(); grid[hkey(cx, cy, cz)].push_back(hit); }
      sum[size_t(hit)] += p; cnt[size_t(hit)]++; A.keys[size_t(hit)].push_back({seg, k}); map[size_t(k)] = hit; }
    for (int f = 0; f < NF; f++) { const auto& tf = T.m.f[size_t(f)]; const int n = fsize(tf); std::array<int, 4> c{-1, -1, -1, -1}; for (int k = 0; k < n; k++) c[size_t(k)] = map[size_t(tf[size_t(k)])];
      if (s) std::reverse(c.begin(), c.begin() + n);   // (the mirror: turned inside out — its polygons the other way round)
      A.m.f.push_back(c); A.fsrc.push_back({seg, f}); } }
  for (size_t j = 0; j < sum.size(); j++) A.m.p.push_back(sum[j] / cnt[j]);   // (two segments' meeting points: in the middle)
  // (the ends: the herringbone's own — diamond-shaped rings; the braid runs from the lowest point to the highest)
  A.y0 = bounds().ymin; A.y1 = (N - 1) * SD + SD / 2 + bounds().ymax;
  return A;
}
void subAsm(Asm& A, int lvl) {
  const TLevel& T = tmpl()[size_t(lvl)]; const int tnV = int(T.m.p.size());
  const Sub S = subdivide(A.m, true);
  std::vector<std::vector<std::pair<int, int>>> keys(S.m.p.size()); for (size_t v = 0; v < A.keys.size(); v++) keys[v] = A.keys[v];
  std::vector<std::pair<int, int>> fsrc(S.m.f.size());
  auto addKey = [&](int v, int seg, int l) { auto& K = keys[size_t(v)]; if (localOf(K, seg) < 0) K.push_back({seg, l}); };
  for (size_t fi = 0; fi < A.m.f.size(); fi++) {
    const auto [seg, j] = A.fsrc[fi]; const auto& f = A.m.f[fi];
    for (int k = 0; k < 4; k++) { const int a = f[size_t(k)], b = f[size_t((k + 1) % 4)], la = localOf(A.keys[size_t(a)], seg), lb = localOf(A.keys[size_t(b)], seg);
      auto te = T.ep.find(ek(la, lb)); auto se = S.ep.find(ek(a, b)); if (te != T.ep.end() && se != S.ep.end()) addKey(se->second, seg, te->second); }
    addKey(S.nV + S.nE + int(fi), seg, tnV + T.nE + j);
    const auto& tf = T.m.f[size_t(j)];
    for (int k = 0; k < 4; k++) { const int l = localOf(A.keys[size_t(f[size_t(k)])], seg); const int idx = int(std::find(tf.begin(), tf.end(), l) - tf.begin());
      fsrc[4 * fi + size_t(k)] = {seg, 4 * j + std::clamp(idx, 0, 3)}; } }
  A.m = S.m; A.keys = std::move(keys); A.fsrc = std::move(fsrc);
}
const Asm& asmOf(int N, int L) {
  static std::map<std::pair<int, int>, Asm> cache;
  auto it = cache.find({N, L}); if (it != cache.end()) return it->second;
  if (cache.size() > 64) cache.clear();
  Asm A = L > 0 ? asmOf(N, L - 1) : assemble(N, L);
  if (L > 0) subAsm(A, L - 1);
  return cache.emplace(std::make_pair(N, L), std::move(A)).first->second;
}

double numOf(const QJsonObject& p, const char* k, double def) { const QJsonValue v = p.value(k); return v.isDouble() ? v.toDouble() : def; }
QString keyOf(int seg, int l) { return QString("%1:%2").arg(seg).arg(l); }

// ---------- the stylized preset (the video "How to Model a Stylize Braid") ----------
// Its master segment (BraidSegStylized.inc) is a 4 × 10 quad grid; a braid segment is the master and its second part (the
// master turned through the centre and moved one polygon down: p → −p + STY_T), segments STY_D apart along the braid.
// Density: not subdivision — the master's grid read as a smooth surface (Catmull-Rom across both directions, through every
// point) and sampled again at Na × Nl quads, any counts (the author, 24.11: the seam's edges change too). Across, the seam
// row is two stretches — the quarter the next segment's second part meets and the three quarters the second part meets —
// each sampled evenly, so the one-polygon shift still lands on points; the rims that meet the second part and the next
// segment are then put exactly on each other, so every density tiles.
#include "scene/BraidSegStylized.inc"
const double STY_D = 1.409696; const Vec3 STY_T(0, -0.375, 0);
struct StyDens { int na, nl; };
const int STY_BASE = 10000;                               // (a stylized density among the offsets' levels: STY_BASE + na × 100 + nl)
StyDens styDens(int lv) { return {std::clamp(lv / 100, 2, 32), std::clamp(lv % 100, 2, 80)}; }
int styN1(int na) { return std::clamp(int(std::lround(na / 4.0)), 1, na - 1); }   // (quads in the seam row's first quarter)
double styU(int na, int j) { const int n1 = styN1(na), n2 = na - n1; return j <= n1 ? 0.25 * j / n1 : 0.25 + 0.75 * (j - n1) / n2; }   // (column j's place across, 0…1)
Vec3 crv(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, double u) {
  return (p1 * 2 + (p2 - p0) * u + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * (u * u) + (p1 * 3 - p0 - p2 * 3 + p3) * (u * u * u)) * 0.5;
}
Vec3 curveAt(const std::vector<Vec3>& P, double s) {
  const int n = int(P.size()); const int k = std::clamp(int(std::floor(s)), 0, n - 2); const double u = s - k;
  const Vec3 p0 = k > 0 ? P[size_t(k - 1)] : P[0] * 2 - P[1], p3 = k + 2 < n ? P[size_t(k + 2)] : P[size_t(n - 1)] * 2 - P[size_t(n - 2)];
  return crv(p0, P[size_t(k)], P[size_t(k + 1)], p3, u);
}
// the master at a density: (nl + 1) × (na + 1) points, row-major
const std::vector<Vec3>& styMaster(int lv) {
  static std::map<int, std::vector<Vec3>> cache; auto it = cache.find(lv); if (it != cache.end()) return it->second;
  const int na = styDens(lv).na, nl = styDens(lv).nl, R0 = STY_R - 1, C0 = STY_C - 1;
  std::vector<std::vector<Vec3>> rows(static_cast<size_t>(STY_R)); for (int i = 0; i < STY_R; i++) for (int j = 0; j < STY_C; j++) rows[size_t(i)].push_back(Vec3(STY_P[i][j][0], STY_P[i][j][1], STY_P[i][j][2]));
  std::vector<Vec3> P(static_cast<size_t>((nl + 1) * (na + 1)));
  auto at = [&](int i, int j) -> Vec3& { return P[size_t(i * (na + 1) + j)]; };
  for (int j = 0; j <= na; j++) {
    std::vector<Vec3> col; for (int i = 0; i < STY_R; i++) col.push_back(curveAt(rows[size_t(i)], double(C0) * styU(na, j)));
    for (int i = 0; i <= nl; i++) at(i, j) = curveAt(col, double(R0) * i / nl); }
  // the ties (on the master they hold exactly; here the new points between them made to hold too): a point = f(another)
  struct Tie { int a, b, k; };                              // (k: 0 — the next segment, p − D; 1 — the second part, −p + T; 2 — the next segment's second part, −p + T + D)
  std::vector<Tie> ties; const int n1 = styN1(na);
  for (int i = 0; i <= nl; i++) ties.push_back({i * (na + 1) + na, i * (na + 1), 0});   // (column na = column 0 moved −D)
  for (int j = n1; j <= na; j++) ties.push_back({nl * (na + 1) + (na + n1 - j), j, 1});   // (the three quarters: place u ↔ 5/4 − u — row nl = the second part of row 0)
  for (int j = 0; j <= n1; j++) ties.push_back({nl * (na + 1) + (n1 - j), j, 2});        // (the quarter: u ↔ 1/4 − u — the next segment's second part)
  auto f = [&](int k, const Vec3& p) { return k == 0 ? p - Vec3(0, STY_D, 0) : k == 1 ? STY_T - p : STY_T - p + Vec3(0, STY_D, 0); };
  auto finv = [&](int k, const Vec3& p) { return k == 0 ? p + Vec3(0, STY_D, 0) : k == 1 ? STY_T - p : STY_T + Vec3(0, STY_D, 0) - p; };
  for (int r = 0; r < 600; r++) for (auto& t : ties) { const Vec3 mid = (P[size_t(t.a)] + f(t.k, P[size_t(t.b)])) * 0.5; P[size_t(t.a)] = mid; P[size_t(t.b)] = finv(t.k, mid); }
  return cache.emplace(lv, std::move(P)).first->second;
}
const TLevel& styLevel(int lv) {
  static std::map<int, TLevel> cache; auto it = cache.find(lv); if (it != cache.end()) return it->second;
  TLevel t; const int na = styDens(lv).na, nl = styDens(lv).nl; t.m.p = styMaster(lv);
  for (int i = 0; i < nl; i++) for (int j = 0; j < na; j++) t.m.f.push_back({i * (na + 1) + j, (i + 1) * (na + 1) + j, (i + 1) * (na + 1) + j + 1, i * (na + 1) + j + 1});
  t.w = rimWeights(t.m); return cache.emplace(lv, std::move(t)).first->second;
}
// N segments (each the master and its second part): points welded where they are the same (exactly, by the ties)
const Asm& styAsm(int N, int lv) {
  static std::map<std::pair<int, int>, Asm> cache; auto it = cache.find({N, lv}); if (it != cache.end()) return it->second;
  if (cache.size() > 12) cache.clear();
  const TLevel& T = styLevel(lv); Asm A; std::map<std::array<long long, 3>, int> grid;
  auto key = [](const Vec3& p) { return std::array<long long, 3>{std::llround(p.x * 1e5), std::llround(p.y * 1e5), std::llround(p.z * 1e5)}; };
  for (int k = 0; k < N; k++) for (int s = 0; s < 2; s++) {
    const int seg = 2 * k + s; std::vector<int> map(T.m.p.size());
    for (size_t v = 0; v < T.m.p.size(); v++) {
      const Vec3 p = (s ? STY_T - T.m.p[v] : T.m.p[v]) - Vec3(0, STY_D * k, 0);
      int hit = -1; const auto kk = key(p);
      for (long long dx = -1; dx <= 1 && hit < 0; dx++) for (long long dy = -1; dy <= 1 && hit < 0; dy++) for (long long dz = -1; dz <= 1 && hit < 0; dz++) {
        auto g = grid.find({kk[0] + dx, kk[1] + dy, kk[2] + dz}); if (g != grid.end() && A.m.p[size_t(g->second)].distanceTo(p) < 1e-5 && localOf(A.keys[size_t(g->second)], seg) < 0) hit = g->second; }
      if (hit < 0) { hit = int(A.m.p.size()); A.m.p.push_back(p); A.keys.emplace_back(); grid[kk] = hit; }
      A.keys[size_t(hit)].push_back({seg, int(v)}); map[v] = hit; }
    for (size_t f = 0; f < T.m.f.size(); f++) { std::array<int, 4> c{}; for (int q = 0; q < 4; q++) c[size_t(q)] = map[size_t(T.m.f[f][size_t(q)])];
      if (s) std::reverse(c.begin(), c.end());   // (turned through the centre: inside out — its polygons the other way round)
      A.m.f.push_back(c); A.fsrc.push_back({seg, int(f)}); } }
  double y0 = 1e300, y1 = -1e300; for (auto& p : A.m.p) { y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
  A.y0 = y0; A.y1 = y1;
  return cache.emplace(std::make_pair(N, lv), std::move(A)).first->second;
}
struct StyBounds { double xmin, w0, z0; };
const StyBounds& styBounds() {
  static const StyBounds B = [] { double x0 = 1e300, x1 = -1e300, z0 = 1e300, z1 = -1e300;
    for (int i = 0; i < STY_R; i++) for (int j = 0; j < STY_C; j++) for (int s = 0; s < 2; s++) { const double x = s ? -STY_P[i][j][0] : STY_P[i][j][0], z = s ? -STY_P[i][j][2] : STY_P[i][j][2];
      x0 = std::min(x0, x); x1 = std::max(x1, x); z0 = std::min(z0, z); z1 = std::max(z1, z); }
    return StyBounds{x0, (x1 - x0) / 2, (z0 + z1) / 2}; }();
  return B;
}
// ---------- the drops preset (Photo Reports/2026-11-23 Fake Braids/Lilly Braid) ----------
// A segment of two drops with a groove between them, pointed at both ends; the next segment is its mirror (x negated)
// moved DRP_H along the braid, its connector lying on this one's point for point — so a pair is two segments, the module
// 2 × DRP_H. Density 0, 1, 2: the author's own three retopologies of the segment (made in the Array group of the retopology
// scene, baked by bake_author.py — each tiles exactly). (Grids rebuilt by a generator — fans / triangles / all quads — and
// his mesh subdivided were tried before and dropped, 27.11: the lines came out crumpled / too dense.)
#include "scene/BraidSegDrops.inc"
// The lobes preset (braid 2 straightened, Photo Reports/2026-11-23 Fake Braids/Braid 2 Straight, 28.11) is baked the same
// way — the author's three retopologies of one segment, one lobe whose open border meets the segments ±1, ±2 — and built
// by the same code: a baked set (its step along, its densities); lv = set × 100 + density
#include "scene/BraidSegLobes.inc"
const int DRP_BASE = 100000;                              // (a baked density among the offsets' levels: DRP_BASE + lv)
struct BakedSet { double H; const DrpT* T; int n; int kind = 1; double ang = 0; const std::vector<Affine>* inner = nullptr; };   // inner: a nested own type's pair (an Array in an Array) — the segments of one pair after the first, each this transform of it   // kind: 0 — each next a move (a pair a segment), 1 — a mirror (x negated), 2 — a turn round the axis by ang
// the own types (p.cseg): baked sets of their own, numbered from the type's content (2 + its hash) — the same type the
// same number in every session, so the brushed offsets kept by level stay with it
struct CustSet { std::vector<std::array<double, 3>> v; std::vector<std::array<int, 4>> f; DrpT t{}; BakedSet bs{}; QByteArray name; std::vector<Affine> inner; };
std::map<int, CustSet>& custSets() { static std::map<int, CustSet> m; return m; }
int registerCust(const QJsonObject& c) {
  const QJsonArray V = c.value("v").toArray(), F = c.value("f").toArray(); const double H = c.value("H").toDouble(0);
  if (V.size() < 9 || V.size() % 3 || F.size() < 4 || F.size() % 4 || !(H > 0)) return -1;
  const QByteArray sig = QJsonDocument(QJsonObject{{"v", V}, {"f", F}, {"H", H}, {"kind", c.value("kind")}, {"ang", c.value("ang")}, {"inner", c.value("inner")}}).toJson(QJsonDocument::Compact);
  const int set = 2 + int(qHash(sig) % 1000000u); auto& M = custSets(); if (M.count(set)) return set;
  CustSet& S = M[set];
  for (int i = 0; i + 2 < V.size(); i += 3) S.v.push_back({V[i].toDouble(), V[i + 1].toDouble(), V[i + 2].toDouble()});
  const int nv = int(S.v.size());
  for (int i = 0; i + 3 < F.size(); i += 4) { std::array<int, 4> q{F[i].toInt(-1), F[i + 1].toInt(-1), F[i + 2].toInt(-1), F[i + 3].toInt(-1)}; bool ok = true;
    for (int k = 0; k < 3; k++) if (q[size_t(k)] < 0 || q[size_t(k)] >= nv) ok = false; if (q[3] >= nv) ok = false; if (ok) S.f.push_back(q); }
  if (S.f.empty()) { M.erase(set); return -1; }
  const QString kd = c.value("kind").toString(); S.name = c.value("name").toString().toUtf8();
  S.t = DrpT{0, nv, int(S.f.size()), reinterpret_cast<const double(*)[3]>(S.v.data()), reinterpret_cast<const int(*)[4]>(S.f.data()), S.name.constData()};
  for (const QJsonValue& x : c.value("inner").toArray()) { const QJsonArray a = x.toArray(); if (a.size() != 12) continue; Affine A;   // (a nested type: 3 × 4, row by row)
    for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) A.L[i][j] = a[i * 4 + j].toDouble(); (i == 0 ? A.t.x : i == 1 ? A.t.y : A.t.z) = a[i * 4 + 3].toDouble(); } S.inner.push_back(A); }
  S.bs = BakedSet{H, &S.t, 1, kd == "shift" ? 0 : kd == "turn" ? 2 : 1, c.value("ang").toDouble(0), S.inner.empty() ? nullptr : &S.inner};
  return set;
}
const BakedSet& bakedSet(int lv) { static const BakedSet S[2] = {{DRP_H, DRP_T, DRP_N}, {LOB_H, LOB_T, LOB_N}};
  const int set = lv / 100; if (set >= 2) { auto& M = custSets(); if (auto f = M.find(set); f != M.end()) return f->second.bs; } return S[std::clamp(set, 0, 1)]; }
int segsPerPair(int lv) { const BakedSet& B = bakedSet(lv); return B.inner ? int(B.inner->size()) + 1 : B.kind == 0 ? 1 : 2; }
double moduleOf(int lv) { const BakedSet& B = bakedSet(lv); return B.inner ? B.H : segsPerPair(lv) * B.H; }   // (along the braid, a pair's length)
// segment seg's place: a plain set — the step taken seg times (moved, every odd one mirrored / turned seg × ang); a nested
// one — pair j = seg / its size, its own transform i = seg % it, then the step taken j times
Affine segXform(const BakedSet& BS, int seg) {
  const int spp = BS.inner ? int(BS.inner->size()) + 1 : 1, j = BS.inner ? seg / spp : seg, i = BS.inner ? seg % spp : 0;
  Affine O; if (BS.kind == 1 && j % 2) O.L[0][0] = -1;
  if (BS.kind == 2) { const double c = std::cos(BS.ang * j), s = std::sin(BS.ang * j); O.L[0][0] = c; O.L[0][2] = -s; O.L[2][0] = s; O.L[2][2] = c; }
  O.t.y = BS.H * j; return i ? Affine::mul(O, (*BS.inner)[size_t(i - 1)]) : O;
}
const DrpT& drpOf(int lv) { const BakedSet& S = bakedSet(lv); return S.T[std::clamp(lv % 100, 0, S.n - 1)]; }
int drpKey(int lv) { return (lv / 100) * 100 + drpOf(lv).level; }
const TLevel& drpLevel(int lv) {
  static std::map<int, TLevel> cache; const DrpT& D = drpOf(lv); const int key = drpKey(lv); auto it = cache.find(key); if (it != cache.end()) return it->second;
  TLevel t; for (int k = 0; k < D.nv; k++) t.m.p.push_back(Vec3(D.v[k][0], D.v[k][1], D.v[k][2]));
  for (int i = 0; i < D.nf; i++) t.m.f.push_back({D.f[i][0], D.f[i][1], D.f[i][2], D.f[i][3]});
  t.w = rimWeights(t.m); return cache.emplace(key, std::move(t)).first->second;
}
// N pairs: segment 2k the template moved 2k × H, segment 2k + 1 its mirror moved (2k + 1) × H; welded where the
// connectors lie on each other (exactly, by the bake). An own type: each next segment the set's own step — a move, a
// mirror or a turn round the axis — and a pair one segment when it is repeated by a move
const Asm& drpAsm(int N, int lv) {
  static std::map<std::pair<int, int>, Asm> cache; const int key = drpKey(lv); const BakedSet& BS = bakedSet(lv); const double H = BS.H; auto it = cache.find({N, key}); if (it != cache.end()) return it->second;
  if (cache.size() > 12) cache.clear();
  const TLevel& T = drpLevel(lv); Asm A; std::map<std::array<long long, 3>, int> grid;
  auto gk = [](const Vec3& p) { return std::array<long long, 3>{std::llround(p.x * 1e4), std::llround(p.y * 1e4), std::llround(p.z * 1e4)}; };
  for (int seg = 0; seg < segsPerPair(lv) * N; seg++) {
    const Affine X = segXform(BS, seg); const bool s = X.det() < 0; std::vector<int> map(T.m.p.size()); (void)H;
    for (size_t v = 0; v < T.m.p.size(); v++) {
      const Vec3 p = X.apply(T.m.p[v]);
      int hit = -1; const auto kk = gk(p);
      for (long long dx = -1; dx <= 1 && hit < 0; dx++) for (long long dy = -1; dy <= 1 && hit < 0; dy++) for (long long dz = -1; dz <= 1 && hit < 0; dz++) {
        auto g = grid.find({kk[0] + dx, kk[1] + dy, kk[2] + dz}); if (g != grid.end() && A.m.p[size_t(g->second)].distanceTo(p) < 2e-5 && localOf(A.keys[size_t(g->second)], seg) < 0) hit = g->second; }
      if (hit < 0) { hit = int(A.m.p.size()); A.m.p.push_back(p); A.keys.emplace_back(); grid[kk] = hit; }
      A.keys[size_t(hit)].push_back({seg, int(v)}); map[v] = hit; }
    for (size_t f = 0; f < T.m.f.size(); f++) { const auto& tf = T.m.f[f]; const int n = fsize(tf); std::array<int, 4> c{-1, -1, -1, -1}; for (int q = 0; q < n; q++) c[size_t(q)] = map[size_t(tf[size_t(q)])];
      if (s) std::reverse(c.begin(), c.begin() + n);        // (the mirror: its polygons the other way round)
      A.m.f.push_back(c); A.fsrc.push_back({seg, int(f)}); } }
  double y0 = 1e300, y1 = -1e300; for (auto& p : A.m.p) { y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
  A.y0 = y0; A.y1 = y1;
  return cache.emplace(std::make_pair(N, key), std::move(A)).first->second;
}
const StyBounds& drpBounds(int lv) {                     // (the set's low density measured: all its densities placed alike)
  static std::map<int, StyBounds> cache; const int set = lv / 100; auto it = cache.find(set); if (it != cache.end()) return it->second;
  const BakedSet& BS = bakedSet(lv); const DrpT& D = BS.T[0]; double x1 = 0, z0 = 1e300, z1 = -1e300;
  for (int k = 0; k < D.nv; k++) { x1 = std::max(x1, std::abs(D.v[k][0])); z0 = std::min(z0, D.v[k][2]); z1 = std::max(z1, D.v[k][2]); }
  if (BS.kind == 2) { x1 = 0; for (int k = 0; k < D.nv; k++) x1 = std::max(x1, std::hypot(D.v[k][0], D.v[k][2])); z0 = z1 = 0; }   // (a turn: round its axis — as wide every way)
  if (BS.inner && BS.kind != 2) for (const Affine& I : *BS.inner) for (int k = 0; k < D.nv; k++) { const Vec3 p = I.apply(Vec3(D.v[k][0], D.v[k][1], D.v[k][2])); x1 = std::max(x1, std::abs(p.x)); z0 = std::min(z0, p.z); z1 = std::max(z1, p.z); }   // (a nested pair: its other pieces too)
  return cache.emplace(set, StyBounds{-x1, x1, (z0 + z1) / 2}).first->second;
}
}  // namespace

// ---------- settings ----------
SegParams segParamsOf(const Item& b) {
  const QJsonObject p = b.raw.value("p").toObject(); SegParams o;
  o.pairs = std::clamp(int(std::lround(numOf(p, "pairs", o.pairs))), 1, MAXPAIRS); o.density = std::clamp(int(std::lround(numOf(p, "density", 0))), MINLVL, MAXLVL);
  o.radius = std::max(1e-6, numOf(p, "radius", o.radius)); o.mirror = p.value("mirror").toVariant().toBool();
  o.graph = pgraph::ofRaw(p, "graph"); if (!o.graph.on()) o.graph = pgraph::G{pgraph::Pts{{0, 1}, {1, 1}}};
  const QString ps = p.value("preset").toString(); o.preset = ps == "stylized" || ps == "drops" || ps == "lobes" ? ps : QString("herring");
  if (ps == "custom") { o.cset = registerCust(p.value("cseg").toObject()); if (o.cset >= 2) o.preset = "custom"; }   // (an own type: its template carried by the braid itself)
  o.ddens = std::clamp(int(std::lround(numOf(p, "ddens", 0))), 0, DRP_N - 1);
  o.sna = std::clamp(int(std::lround(numOf(p, "sna", 4))), 2, 32); o.snl = std::clamp(int(std::lround(numOf(p, "snl", 10))), 2, 80);
  o.fit = std::clamp(numOf(p, "fit", 0), 0.0, 1.0); o.slen = std::clamp(numOf(p, "slen", 1), 0.25, 4.0); o.cring = std::clamp(int(std::lround(numOf(p, "cring", 1))), 1, 4);
  o.cring0 = std::clamp(int(std::lround(numOf(p, "cring0", o.cring))), 1, 5); o.cring1 = std::clamp(int(std::lround(numOf(p, "cring1", o.cring))), 1, 5);
  if (o.preset == "custom") { if (o.cring0 == 2 || o.cring0 == 3) o.cring0 = 1; if (o.cring1 == 2 || o.cring1 == 3) o.cring1 = 1; }   // (an own type: its connectors as its mesh has them — no ½ / ⅓)
  o.cut0 = std::max(1, int(std::lround(numOf(p, "cut0", 1)))); o.cut1 = std::max(1, int(std::lround(numOf(p, "cut1", 1))));
  o.loop = p.value("loop").toBool(false);
  o.gflat = pgraph::ofRaw(p, "gflat"); o.ginfl = pgraph::ofRaw(p, "ginfl"); o.gsharp = pgraph::ofRaw(p, "gsharp"); o.grot = pgraph::ofRaw(p, "grot");
  o.flat = std::clamp(numOf(p, "flat", 0), 0.0, 0.9); o.inflate = std::clamp(numOf(p, "inflate", 0), -0.5, 1.5); o.sharp = std::clamp(numOf(p, "sharp", 0), 0.0, 1.0); o.rot = numOf(p, "rot", 0);
  return o;
}
QJsonObject segDefaults(double len, double radius) {
  const double R = std::max(radius, 1e-6); const int pairs = std::clamp(int(std::lround(len * bounds().w0 / (SD * R))) - 2, 1, MAXPAIRS);
  return QJsonObject{{"mode", "segments"}, {"pairs", pairs}, {"radius", R}, {"graph", QJsonArray{QJsonArray{0, 1}, QJsonArray{1, 1}}}, {"density", 0}, {"flat", 0}, {"inflate", 0.3}, {"sharp", 0}, {"rot", 0}};
}
// the graph at t: the shared engine (scene/ParamGraph.h)
double graphAt(const std::vector<std::array<double, 2>>& g, double t, double smooth) { return pgraph::eval(g, t, smooth); }
const std::vector<GraphPreset>& graphPresets() {
  static const std::vector<GraphPreset> P{
    {QObject::tr("Even"), {{0, 1}, {1, 1}}},
    {QObject::tr("Taper"), {{0, 1}, {0.5, 0.82}, {1, 0.55}}},
    {QObject::tr("Fading"), {{0, 1}, {0.3, 0.62}, {0.65, 0.33}, {1, 0.15}}},
    {QObject::tr("Thin start"), {{0, 0.5}, {0.3, 0.92}, {1, 1}}},
    {QObject::tr("Spindle"), {{0, 0.55}, {0.5, 1}, {1, 0.55}}},
    {QObject::tr("Waist"), {{0, 1}, {0.5, 0.65}, {1, 1}}}};
  return P;
}

// ---------- the offsets (brushed) ----------
QHash<QString, Vec3> segOffsets(const Item& b, int L) {
  const QJsonObject o = b.raw.value("soff").toObject(); QHash<QString, Vec3> m; int ls = o.value("lvl").toInt(L);
  ls = ls >= STY_BASE ? ls : std::clamp(ls, MINLVL, MAXLVL);
  if (ls >= DRP_BASE || L >= DRP_BASE) { if (ls != L) return {}; }   // (the drops: each baked density its own points — the brushed shape kept for that one only)
  const QJsonObject v = o.value("v").toObject();
  for (auto it = v.begin(); it != v.end(); ++it) { const QJsonArray a = it.value().toArray(); if (a.size() == 3) m.insert(it.key(), Vec3(a[0].toDouble(), a[1].toDouble(), a[2].toDouble())); }
  if (m.isEmpty()) return m;
  if ((ls >= STY_BASE) != (L >= STY_BASE)) return {};         // (another preset's: not carried over)
  if (L >= STY_BASE) {
    if (ls == L) return m;
    // (the stylized master at another density: each new point takes the offset of the old point nearest its place on the grid)
    const StyDens a = styDens(ls - STY_BASE), b2 = styDens(L - STY_BASE); QHash<QString, Vec3> k;
    std::set<int> sg; for (auto it = m.begin(); it != m.end(); ++it) sg.insert(it.key().section(':', 0, 0).toInt());
    for (int s2 : sg) for (int i = 0; i <= b2.nl; i++) for (int j = 0; j <= b2.na; j++) {
      const int oi = int(std::lround(double(i) * a.nl / b2.nl)); int oj = 0; double bd = 1e9;
      for (int jj = 0; jj <= a.na; jj++) { const double d = std::abs(styU(a.na, jj) - styU(b2.na, j)); if (d < bd) { bd = d; oj = jj; } }
      if (auto f = m.find(keyOf(s2, oi * (a.na + 1) + oj)); f != m.end()) k.insert(keyOf(s2, i * (b2.na + 1) + j), f.value()); }
    return k; }
  std::set<int> segs; for (auto it = m.begin(); it != m.end(); ++it) segs.insert(it.key().section(':', 0, 0).toInt());
  // (the low segment ↔ the exemplar: each point takes the offset of the nearest points of the other, in their own space)
  auto across = [&](const TLevel& from, const TLevel& to, int nn) {
    QHash<QString, Vec3> k;
    for (int s2 : segs) for (size_t v = 0; v < to.m.p.size(); v++) {
      std::vector<std::pair<double, size_t>> d; for (size_t u = 0; u < from.m.p.size(); u++) d.push_back({from.m.p[u].distanceTo(to.m.p[v]), u});
      std::partial_sort(d.begin(), d.begin() + std::min<size_t>(size_t(nn), d.size()), d.end());
      Vec3 x; double ws = 0; for (int q = 0; q < nn && q < int(d.size()); q++) { const double w = 1 / (d[size_t(q)].first + 1e-6); auto f = m.find(keyOf(s2, int(d[size_t(q)].second))); if (f != m.end()) x += f.value() * w; ws += w; }
      if (ws > 0 && x.lengthSq() > 0) k.insert(keyOf(s2, int(v)), x / ws); }
    m = k; };
  if (ls == L) return m;
  if (ls < 0) { across(tlev(ls), tmpl()[0], 3); ls = 0; }   // (a low level: to the exemplar first)
  if (L < 0) { while (ls > 0) { const int nV = int(tmpl()[size_t(ls - 1)].m.p.size()); QHash<QString, Vec3> k;
      for (auto it = m.begin(); it != m.end(); ++it) if (it.key().section(':', 1).toInt() < nV) k.insert(it.key(), it.value()); m = k; ls--; }
    across(tmpl()[0], tlev(L), 1); return m; }
  while (ls > L) {   // (fewer points: the ones that stay — the coarser level's are its first)
    const int nV = int(tmpl()[size_t(ls - 1)].m.p.size()); QHash<QString, Vec3> k;
    for (auto it = m.begin(); it != m.end(); ++it) if (it.key().section(':', 1).toInt() < nV) k.insert(it.key(), it.value());
    m = k; ls--; }
  while (ls < L) {   // (more points: each new one the middle of its edge's / polygon's)
    const TLevel& T = tmpl()[size_t(ls)]; const int nV = int(T.m.p.size());
    QHash<QString, Vec3> k = m;
    for (int s : segs) { auto at = [&](int l) { auto f = m.find(keyOf(s, l)); return f == m.end() ? Vec3() : f.value(); };
      for (auto& [e, id] : T.ep) { const Vec3 x = (at(e.first) + at(e.second)) * 0.5; if (x.lengthSq() > 0) k.insert(keyOf(s, id), x); }
      for (size_t j = 0; j < T.m.f.size(); j++) { Vec3 x; for (int c : T.m.f[j]) x += at(c); x = x * 0.25; if (x.lengthSq() > 0) k.insert(keyOf(s, nV + T.nE + int(j)), x); } }
    m = k; ls++; }
  return m;
}
void setSegOffsets(Item& b, int L, const QHash<QString, Vec3>& m) {
  QJsonObject v; for (auto it = m.begin(); it != m.end(); ++it) if (it.value().lengthSq() > 1e-16) v.insert(it.key(), QJsonArray{it.value().x, it.value().y, it.value().z});
  if (v.isEmpty()) { b.raw.remove("soff"); return; }
  b.raw.insert("soff", QJsonObject{{"lvl", L}, {"v", v}});
}

// ---------- a segment's place; a segment's own mesh ----------
// The assembly and the template a braid's settings use (N pairs)
static void asmFor(const SegParams& P, int N, const Asm*& A, const TLevel*& T) {
  const bool sty = P.preset == "stylized", lob = P.preset == "lobes", cus = P.preset == "custom", drp = P.preset == "drops" || lob || cus; const int dlv = cus ? P.cset * 100 : (lob ? 100 : 0) + P.ddens;
  if (drp) { A = &drpAsm(N, dlv); T = &drpLevel(dlv); } else if (sty) { A = &styAsm(N, P.sna * 100 + P.snl); T = &styLevel(P.sna * 100 + P.snl); } else { A = &asmOf(N, P.density); T = &tlev(P.density); }
}
// where segment `seg` stands in the assembly: p = M·q + t (q — the template's own point); found from its points (a move,
// a mirror or a turn through the centre — whatever the preset does), least squares
struct Place { Vec3 c[3]; Vec3 t; Vec3 apply(const Vec3& q) const { return c[0] * q.x + c[1] * q.y + c[2] * q.z + t; } Vec3 lin(const Vec3& q) const { return c[0] * q.x + c[1] * q.y + c[2] * q.z; } };
static bool solve4(double a[4][5]) {
  for (int i = 0; i < 4; i++) { int pv = i; for (int r = i + 1; r < 4; r++) if (std::abs(a[r][i]) > std::abs(a[pv][i])) pv = r;
    if (std::abs(a[pv][i]) < 1e-12) return false; if (pv != i) for (int k = 0; k < 5; k++) std::swap(a[i][k], a[pv][k]);
    for (int r = 0; r < 4; r++) if (r != i) { const double f = a[r][i] / a[i][i]; for (int k = i; k < 5; k++) a[r][k] -= f * a[i][k]; } }
  for (int i = 0; i < 4; i++) a[i][4] /= a[i][i]; return true;
}
static bool placeOf(const Asm& A, const TLevel& T, int seg, Place& out) {
  std::vector<std::pair<Vec3, Vec3>> pr;
  for (size_t v = 0; v < A.keys.size() && v < A.m.p.size(); v++) { const int l = localOf(A.keys[v], seg); if (l >= 0 && l < int(T.m.p.size())) pr.push_back({T.m.p[size_t(l)], A.m.p[v]}); }
  if (pr.size() < 4) return false;
  double g[4][4] = {}; double rhs[3][4] = {};
  for (auto& [q, p] : pr) { const double x[4] = {q.x, q.y, q.z, 1}; const double y[3] = {p.x, p.y, p.z};
    for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) g[i][j] += x[i] * x[j]; for (int c = 0; c < 3; c++) rhs[c][i] += x[i] * y[c]; } }
  double sol[3][4];
  for (int c = 0; c < 3; c++) { double a[4][5]; for (int i = 0; i < 4; i++) { for (int j = 0; j < 4; j++) a[i][j] = g[i][j] + (i == j ? 1e-12 : 0); a[i][4] = rhs[c][i]; }
    if (!solve4(a)) return false; for (int i = 0; i < 4; i++) sol[c][i] = a[i][4]; }
  for (int k = 0; k < 3; k++) out.c[k] = Vec3(sol[0][k], sol[1][k], sol[2][k]);
  out.t = Vec3(sol[0][3], sol[1][3], sol[2][3]); return true;
}
static bool invert3(const Vec3 c[3], Vec3 o[3]) {   // (columns in, columns out)
  const double a = c[0].x, b = c[1].x, cc = c[2].x, d = c[0].y, e = c[1].y, f = c[2].y, g = c[0].z, h = c[1].z, i = c[2].z;
  const double det = a * (e * i - f * h) - b * (d * i - f * g) + cc * (d * h - e * g); if (std::abs(det) < 1e-15) return false;
  const double r[3][3] = {{(e * i - f * h) / det, (cc * h - b * i) / det, (b * f - cc * e) / det}, {(f * g - d * i) / det, (a * i - cc * g) / det, (cc * d - a * f) / det}, {(d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det}};
  for (int k = 0; k < 3; k++) o[k] = Vec3(r[0][k], r[1][k], r[2][k]); return true;
}
const int CUST0 = 1000000;                                 // (a segment's own mesh: its inner points' numbers start here)
// the segments with a mesh of their own (edited in the Topology room, raw "segcust": {level: {seg: {v, l, f}}}): their
// polygons put in place of the template's; the rim points (l ≥ 0) are the template's own — shared with the neighbours,
// never moved; the inner ones new (v — in the template's space, placed as that segment stands)
static bool putCustom(Asm& A, const TLevel& T, const QJsonObject& cs, int nSegs) {
  bool any = false;
  for (auto it = cs.begin(); it != cs.end(); ++it) {
    const int seg = it.key().toInt(); if (seg < 0 || seg >= nSegs) continue;
    const QJsonObject o = it.value().toObject(); const QJsonArray V = o.value("v").toArray(), Lc = o.value("l").toArray(), F = o.value("f").toArray();
    if (V.isEmpty() || V.size() != Lc.size() || F.isEmpty()) continue;
    Place pl; if (!placeOf(A, T, seg, pl)) continue;
    std::unordered_map<int, int> byLocal; for (size_t v = 0; v < A.keys.size(); v++) { const int l = localOf(A.keys[v], seg); if (l >= 0 && l < CUST0) byLocal[l] = int(v); }
    std::vector<int> map(size_t(V.size()), -1); bool ok = true;
    for (int i = 0; i < V.size(); i++) { const int l = Lc[i].toInt(-1); if (l >= 0) { auto f = byLocal.find(l); if (f == byLocal.end()) { ok = false; break; } map[size_t(i)] = f->second; } }
    if (!ok) continue;
    for (int i = 0; i < V.size(); i++) if (map[size_t(i)] < 0) { const QJsonArray q = V[i].toArray(); if (q.size() != 3) { ok = false; break; }
      map[size_t(i)] = int(A.m.p.size()); A.m.p.push_back(pl.apply(Vec3(q[0].toDouble(), q[1].toDouble(), q[2].toDouble()))); A.keys.push_back({{seg, CUST0 + i}}); }
    if (!ok) continue;
    // (which way round: the template's polygons along a rim edge, and the new ones along the same edge, go the same way)
    std::map<std::pair<int, int>, int> dirOld; for (size_t fi = 0; fi < A.m.f.size(); fi++) if (A.fsrc[fi].first == seg) { const auto& f = A.m.f[fi]; const int n = fsize(f); for (int k = 0; k < n; k++) dirOld[{f[size_t(k)], f[size_t((k + 1) % n)]}] = 1; }
    std::vector<std::vector<int>> nf; int same = 0, against = 0;
    for (const QJsonValue& fv : F) { std::vector<int> g; for (const QJsonValue& x : fv.toArray()) { const int i = x.toInt(-1); if (i < 0 || i >= int(map.size())) { g.clear(); break; } g.push_back(map[size_t(i)]); } if (g.size() < 3) continue;
      for (size_t k = 0; k < g.size(); k++) { const int a = g[k], b = g[(k + 1) % g.size()]; if (dirOld.count({a, b})) same++; else if (dirOld.count({b, a})) against++; }
      nf.push_back(g); }
    if (nf.empty()) continue;
    if (against > same) for (auto& g : nf) std::reverse(g.begin(), g.end());
    std::vector<std::array<int, 4>> keepF; std::vector<std::pair<int, int>> keepS;
    for (size_t fi = 0; fi < A.m.f.size(); fi++) if (A.fsrc[fi].first != seg) { keepF.push_back(A.m.f[fi]); keepS.push_back(A.fsrc[fi]); }
    for (auto& g : nf) { if (g.size() <= 4) { std::array<int, 4> c{-1, -1, -1, -1}; for (size_t k = 0; k < g.size(); k++) c[k] = g[k]; keepF.push_back(c); keepS.push_back({seg, -1}); }
      else for (size_t k = 1; k + 1 < g.size(); k++) { keepF.push_back({g[0], g[k], g[k + 1], -1}); keepS.push_back({seg, -1}); } }   // (an n-gon: a fan of triangles)
    A.m.f = std::move(keepF); A.fsrc = std::move(keepS); any = true;
  }
  return any;
}

// ---------- built ----------
QString g_segProf; static QElapsedTimer g_segT; static void segMark(const char* w) { g_segProf += QString("%1 %2 ms; ").arg(w).arg(g_segT.nsecsElapsed() / 1e6, 0, 'f', 1); g_segT.restart(); }
const QString& segProf() { return g_segProf; }
static std::optional<SegBuilt> buildSegmentsNow(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center) {
  g_segProf.clear(); g_segT.start();
  auto ci = cc.find(b.raw.value("src").toInt(-1)); if (ci == cc.end() || ci->second.p.size() < 2) return std::nullopt;
  const auto& CP = ci->second.p; double len = 0; for (size_t i = 1; i < CP.size(); i++) len += CP[i].distanceTo(CP[i - 1]); if (!(len > 0)) return std::nullopt;
  (void)sc;
  const SegParams P = segParamsOf(b); const bool sty = P.preset == "stylized", lob = P.preset == "lobes", cus = P.preset == "custom", drp = P.preset == "drops" || lob || cus; const int dlv = cus ? P.cset * 100 : (lob ? 100 : 0) + P.ddens; const int SPP = drp ? segsPerPair(dlv) : 2;
  // (the preset's own measures: the herringbone exemplar's, or the stylized master's — centred on x = 0, its module STY_D)
  Bounds Bd = bounds(); double MOD = SD, cx = CX;
  if (sty) { const StyBounds& sb = styBounds(); Bd.xmin = sb.xmin; Bd.w0 = sb.w0; Bd.z0 = sb.z0; MOD = STY_D; cx = 0; }
  // (the stylized master is modelled facing −z, the others +z: turned half round the braid's axis, its front to the front
  // as theirs — a turn, not a mirror: the polygons keep their way round; the brushed offsets turn with it)
  const double face = sty ? -1 : 1;
  if (drp) { const StyBounds& sb = drpBounds(dlv); Bd.xmin = sb.xmin; Bd.w0 = sb.w0; Bd.z0 = sb.z0; MOD = moduleOf(dlv); cx = 0; }
  // the weave fitted to the radius (Fit): a module along the curve as long as the radius there wants (the exemplar's own
  // proportion) — where the braid narrows, the segments shorter and more of them, never stretched. The pairs: as many as
  // fit by the radius along the whole length (Fit 100%), the set number (0), between them; the place along the curve:
  // t(s) = ∫ g^−fit / its total (g — the radius graph)
  const int NS = 512; std::vector<double> cum(NS + 1, 0.0); double invG = 0;
  for (int i = 1; i <= NS; i++) { const double sm = (i - 0.5) / NS, g = std::max(0.02, P.graph(sm)); cum[size_t(i)] = cum[size_t(i - 1)] + std::pow(g, -P.fit) / NS; invG += 1 / g / NS; }
  const double total = cum[NS];
  const int autoPairs = std::clamp(int(std::lround(len * Bd.w0 / (P.radius * MOD * P.slen) * invG)) - (drp || P.loop ? 0 : 2), 1, MAXPAIRS);   // (the drops: end to end, nothing hangs past the ends)
  const int N = std::clamp(int(std::lround(P.pairs + (autoPairs - P.pairs) * P.fit)), 1, MAXPAIRS), L = drp ? DRP_BASE + dlv : sty ? STY_BASE + P.sna * 100 + P.snl : P.density;
  segMark("start");
  const Asm& A0 = drp ? drpAsm(N, dlv) : sty ? styAsm(N, P.sna * 100 + P.snl) : asmOf(N, L); const TLevel& T = drp ? drpLevel(dlv) : sty ? styLevel(P.sna * 100 + P.snl) : tlev(L);
  segMark("asm");
  Asm AC; const Asm* Ap = &A0;   // (the segments edited in the Topology room: their own meshes put in)
  { const QJsonObject cs = b.raw.value("segcust").toObject().value(QString::number(L)).toObject(); if (!cs.isEmpty()) { AC = A0; if (putCustom(AC, T, cs, SPP * N)) Ap = &AC; } }
  // a ring (the author, 28.11): N + 1 pairs built — segment s + 2N is segment s again round the ring: its points welded
  // to theirs (by each point's own number in its segment), the extra pair's own polygons left out; the place along the
  // ring taken modulo N pairs' length, so the last pair meets the first exactly
  Asm AR;
  if (P.loop) {
    const Asm& B1 = drp ? drpAsm(N + 1, dlv) : sty ? styAsm(N + 1, P.sna * 100 + P.snl) : asmOf(N + 1, L);
    Asm BC; const Asm* Bp = &B1;
    { const QJsonObject cs = b.raw.value("segcust").toObject().value(QString::number(L)).toObject(); if (!cs.isEmpty()) { BC = B1; if (putCustom(BC, T, cs, SPP * N)) Bp = &BC; } }
    const Asm& B = *Bp; const int S2 = SPP * N; const size_t n = B.m.p.size();
    std::vector<int> par(n); for (size_t v = 0; v < n; v++) par[v] = int(v);
    std::function<int(int)> root = [&](int v) { while (par[size_t(v)] != v) { par[size_t(v)] = par[size_t(par[size_t(v)])]; v = par[size_t(v)]; } return v; };
    std::map<std::pair<int, int>, int> first;
    for (size_t v = 0; v < n; v++) for (auto& [s, l] : B.keys[v]) { const std::pair<int, int> k{s % S2, l}; auto f = first.find(k);
      if (f == first.end()) first[k] = int(v); else { const int a = root(int(v)), c = root(f->second); if (a != c) par[size_t(std::max(a, c))] = std::min(a, c); } }
    std::vector<int> nid(n, -1);
    for (size_t v = 0; v < n; v++) if (root(int(v)) == int(v)) { nid[v] = int(AR.m.p.size()); AR.m.p.push_back(B.m.p[v]); AR.keys.emplace_back(); }
    for (size_t v = 0; v < n; v++) { auto& K = AR.keys[size_t(nid[size_t(root(int(v)))])]; for (auto& [s, l] : B.keys[v]) if (localOf(K, s % S2) < 0) K.push_back({s % S2, l}); }
    for (size_t fi = 0; fi < B.m.f.size(); fi++) { if (B.fsrc[fi].first >= S2) continue; std::array<int, 4> c = B.m.f[fi];
      for (int k = 0; k < fsize(B.m.f[fi]); k++) c[size_t(k)] = nid[size_t(root(c[size_t(k)]))]; AR.m.f.push_back(c); AR.fsrc.push_back(B.fsrc[fi]); }
    AR.y0 = B.y0; AR.y1 = B.y0 + N * MOD; Ap = &AR;
  }
  segMark("cust+loop");
  const Asm& A = *Ap;
  const double ymin = A.y0, ymax = A.y1, Ly = std::max(ymax - ymin, 1e-6), keepZ0 = 1 - P.flat;   // (the curve's start to its end: the braid's lowest point to its highest)
  auto along = [&](double tn, double& dsdt) {               // (template place 0…1 → place along the curve 0…1; ds/dt there)
    const double t = std::clamp(tn, 0.0, 1.0) * total; size_t i = size_t(std::lower_bound(cum.begin(), cum.end(), t) - cum.begin()); i = std::clamp<size_t>(i, 1, size_t(NS));
    const double f = (t - cum[i - 1]) / std::max(cum[i] - cum[i - 1], 1e-12), sv = (double(i - 1) + std::clamp(f, 0.0, 1.0)) / NS;
    dsdt = total * std::pow(std::max(0.02, P.graph(sv)), P.fit); return sv; };
  Vec3 cen = center; { const QJsonArray c = b.raw.value("p").toObject().value("cen").toArray(); if (c.size() == 3) cen = Vec3(c[0].toDouble(), c[1].toDouble(), c[2].toDouble()); }   // (its own, kept since it was made)
  segMark("pre"); const auto F = framesOnCurve(CP, 400, cen, P.rot, P.loop, P.mirror); segMark("frames"); if (F.size() < 2) return std::nullopt;
  auto frameAt = [&](double u) { const double x = std::clamp(u, 0.0, 1.0) * double(F.size() - 1); const size_t i = std::min(size_t(std::floor(x)), F.size() - 2); const double f = x - double(i);
    CFrame o; o.p = F[i].p.lerp(F[i + 1].p, f); o.T = F[i].T.lerp(F[i + 1].T, f).normalized(); o.N = (F[i].N.lerp(F[i + 1].N, f) - o.T * F[i].N.lerp(F[i + 1].N, f).dot(o.T)).normalized(); o.B = o.N.cross(o.T).normalized() * (P.mirror ? -1.0 : 1.0); return o; };
  // (the normals in the exemplar's space)
  const size_t nv = A.m.p.size(); std::vector<Vec3> nrm(nv);
  for (auto& f : A.m.f) { const int fn = fsize(f); Vec3 n; for (int k = 0; k < fn; k++) n += A.m.p[size_t(f[size_t(k)])].cross(A.m.p[size_t(f[size_t((k + 1) % fn)])]); for (int k = 0; k < fn; k++) nrm[size_t(f[size_t(k)])] += n; }
  for (auto& n : nrm) n = n.normalized();
  // (outwards: a set modelled the other way round (Rope — the author, 29.11 18:55: "Inflate works backwards, less puffs up,
  // more sinks in") has its polygons facing the axis — its normals turned, so Inflate always puffs outwards)
  { double out = 0; for (auto& f : A.m.f) { const int fn = fsize(f); Vec3 c, n; for (int k = 0; k < fn; k++) { c += A.m.p[size_t(f[size_t(k)])]; n += A.m.p[size_t(f[size_t(k)])].cross(A.m.p[size_t(f[size_t((k + 1) % fn)])]); }
      c = c / double(fn); out += n.dot(Vec3(c.x - cx, 0, c.z - Bd.z0)); }
    if (out < 0) for (auto& n : nrm) n = n * -1.0; }
  const auto off = segOffsets(b, L);
  SegBuilt out; out.pairs = N; out.segs = SPP * N; out.autoPairs = autoPairs; out.level = L; out.radius = P.radius; out.len = len; out.keys = A.keys; out.nrm = nrm;
  out.tpos.resize(nv); out.toff.resize(nv); out.inv.resize(nv); out.t.resize(nv); out.mesh.pos.resize(nv); out.rim.resize(nv);
  // (a segment's own mesh (edited in the Topology room): its inner points get the template's measure too — 0 on the rim,
  // 1 the farthest in — by their distance from that segment's rim, so Inflate puffs it up as the others (the author, 28.11:
  // "inflate does not work on the edited segments"))
  std::vector<double> wCust(nv, -1);
  { std::map<int, std::vector<Vec3>> rimOf; std::map<int, std::vector<size_t>> innerOf;
    for (size_t fi = 0; fi < A.m.f.size(); fi++) { const int sg = A.fsrc[fi].first; const auto& f = A.m.f[fi];
      for (int k = 0; k < fsize(f); k++) { const size_t v = size_t(f[size_t(k)]); const int l = localOf(A.keys[v], sg);
        if (l >= CUST0) innerOf[sg].push_back(v); else if (l >= 0) rimOf[sg].push_back(A.m.p[v]); } }   // (an edited segment keeps only its rim's template points)
    for (auto& [sg, in] : innerOf) { const auto& R = rimOf[sg]; if (R.empty()) continue; double mx = 0; std::vector<std::pair<size_t, double>> d;
      for (size_t v : in) { if (wCust[v] >= 0) continue; double m = 1e300; for (auto& r : R) m = std::min(m, r.distanceTo(A.m.p[v])); d.push_back({v, m}); wCust[v] = 0; mx = std::max(mx, m); }
      for (auto& [v, m] : d) wCust[v] = mx > 0 ? m / mx : 0; } }
  const bool shapeG = P.gflat.on() || P.ginfl.on() || P.gsharp.on() || P.grot.on();
  for (size_t v = 0; v < nv; v++) {
    Vec3 q = A.m.p[v];
    const int l0 = A.keys[v].empty() ? 0 : A.keys[v][0].second; const double w = wCust[v] >= 0 ? wCust[v] : l0 < int(T.w.size()) ? T.w[size_t(l0)] : 0;
    out.rim[v] = float(A.keys[v].size() > 1 ? 0.0 : w);   // (0 on a segment's rim — shared with a neighbour — up to 1 in its middle)
    // (the shape's graphs read where the point stands along the braid — its place in the template, before it is puffed up)
    double u0 = 0; if (shapeG) { double tn0 = (q.y - ymin) / Ly; if (P.loop) tn0 -= std::floor(tn0); double dd = 1; u0 = along(tn0, dd); }
    const double infl = P.inflate * P.ginfl(u0), sharp = std::clamp(P.sharp * P.gsharp(u0), 0.0, 1.0);
    if (infl != 0 && w > 0) { const double dome = 1 - (1 - w) * (1 - w), point = std::pow(w, 1.6), h = dome + (point - dome) * sharp;
      q += nrm[v] * (infl * 0.22 * h); }   // (puffed up along its normal: most in its middle, none on its rim)
    out.tpos[v] = q;
    Vec3 o; int c = 0; for (auto& [s, l] : A.keys[v]) if (auto it = off.find(keyOf(s, l)); it != off.end()) { o += it.value(); c++; }
    if (c) o = o / c; out.toff[v] = o; q += o;
    double tn = (q.y - ymin) / Ly; if (P.loop) tn -= std::floor(tn);   // (a ring: round and round)
    double dsdt = 1; const double uc = along(tn, dsdt); CFrame f = frameAt(uc);
    const double keepZ = shapeG ? 1 - std::clamp(P.flat * P.gflat(uc), 0.0, 0.9) : keepZ0;
    if (P.grot.on() && P.rot != 0) { const double d = P.rot * (P.grot(uc) - 1) * 3.14159265358979 / 180, cs = std::cos(d), sn = std::sin(d);   // (turned round the curve by its graph: ×1 — as Rotation)
      const Vec3 B = f.B * cs + f.N * sn, N = f.N * cs - f.B * sn; f.B = B; f.N = N; }
    const double r = P.radius * std::max(0.02, P.graph(uc)), s = r / Bd.w0;
    out.mesh.pos[v] = f.p + f.B * ((q.x - cx) * s * face) + f.N * ((q.z - Bd.z0) * s * keepZ * face) + f.T * ((tn - std::clamp(tn, 0.0, 1.0)) * len * dsdt);
    out.inv[v] = {f.B * (Bd.w0 / r * face), f.T * (Ly / (len * dsdt)), f.N * (Bd.w0 / (r * std::max(keepZ, 0.05)) * face)};
    out.t[v] = float(uc); }
  segMark("place");
  // the polygons: a polygroup per strand; outwards
  out.mesh.groupNames = {QObject::tr("Strand 1"), QObject::tr("Strand 2")};
  double outward = 0;
  for (size_t fi = 0; fi < A.m.f.size(); fi++) { const auto& f = A.m.f[fi]; const int fn = fsize(f); Vec3 c, n;
    for (int k = 0; k < fn; k++) { c += out.mesh.pos[size_t(f[size_t(k)])]; n += out.mesh.pos[size_t(f[size_t(k)])].cross(out.mesh.pos[size_t(f[size_t((k + 1) % fn)])]); } c = c / double(fn);
    outward += n.dot(c - frameAt(out.t[size_t(f[0])]).p); }
  const bool flip = outward < 0;
  std::vector<std::vector<int>> faces; for (auto& f : A.m.f) { std::vector<int> g(f.begin(), f.begin() + fsize(f)); if (flip) std::reverse(g.begin(), g.end()); faces.push_back(g); }
  // Straight ends (the author, 28.11: "the braid has transverse loops — the cut goes along them, how much is cut is set"):
  // closed loops of quads round the braid, nearly square to it in the exemplar's space; the edge loop along each side of
  // such a loop of polygons is a cut line. An end set to Straight: everything from that end up to its n-th cut line taken
  // off — the line becomes the end's open ring (its connector)
  if (!P.loop) {
    std::map<EKey, std::vector<int>> ef; for (size_t fi = 0; fi < faces.size(); fi++) { const auto& f = faces[fi]; for (size_t k = 0; k < f.size(); k++) ef[ek(f[k], f[(k + 1) % f.size()])].push_back(int(fi)); }
    const double segLen = MOD / 2; std::vector<std::pair<double, std::set<EKey>>> lines; std::set<EKey> rungSeen;
    for (auto& [e0, fl0] : ef) {
      if (rungSeen.count(e0) || fl0.empty()) continue;
      std::vector<int> fl; std::vector<EKey> rungs{e0}; EKey e = e0; int cur = fl0[0]; bool closed = false;
      while (true) { const auto& f = faces[size_t(cur)]; if (f.size() != 4) break;
        int k = -1; for (int q = 0; q < 4; q++) if (ek(f[size_t(q)], f[size_t((q + 1) % 4)]) == e) k = q; if (k < 0) break;
        fl.push_back(cur); const EKey o = ek(f[size_t((k + 2) % 4)], f[size_t((k + 3) % 4)]);
        if (o == e0) { closed = true; break; } if (std::find(rungs.begin(), rungs.end(), o) != rungs.end()) break; rungs.push_back(o);
        const auto& on = ef[o]; int nx = -1; for (int x : on) if (x != cur) nx = x; if (nx < 0) break; e = o; cur = nx; }
      for (auto& r : rungs) rungSeen.insert(r);
      if (!closed || fl.size() < 6) continue;
      // (round the braid: its polygons' middles all the way round the exemplar's axis)
      std::set<int> sect; for (int fi : fl) { Vec3 c; for (int v : faces[size_t(fi)]) c += out.tpos[size_t(v)]; c = c / 4.0; sect.insert(int(std::floor((std::atan2(c.z - Bd.z0, c.x - cx) + 3.14159265358979) / (2 * 3.14159265358979) * 12)) % 12); }
      if (sect.size() < 10) continue;
      // (its two sides: the edges of its polygons that are not rungs)
      const std::set<EKey> rs(rungs.begin(), rungs.end()); std::vector<EKey> sides;
      for (int fi : fl) { const auto& f = faces[size_t(fi)]; for (int q = 0; q < 4; q++) { const EKey x = ek(f[size_t(q)], f[size_t((q + 1) % 4)]); if (!rs.count(x)) sides.push_back(x); } }
      std::map<int, std::vector<EKey>> byV; for (auto& x : sides) { byV[x.first].push_back(x); byV[x.second].push_back(x); }
      std::set<EKey> done;
      for (auto& s0 : sides) { if (done.count(s0)) continue; std::set<EKey> line; std::vector<EKey> st{s0};
        while (!st.empty()) { const EKey x = st.back(); st.pop_back(); if (done.count(x)) continue; done.insert(x); line.insert(x); for (int v : {x.first, x.second}) for (auto& y : byV[v]) if (!done.count(y)) st.push_back(y); }
        double y0 = 1e300, y1 = -1e300, ym = 0; int n = 0; for (auto& x : line) for (int v : {x.first, x.second}) { const double y = out.tpos[size_t(v)].y; y0 = std::min(y0, y); y1 = std::max(y1, y); ym += y; n++; }
        if (n && y1 - y0 < 0.2 * segLen && line.size() >= 6) { bool dup = false; for (auto& L : lines) if (L.second == line) dup = true; if (!dup) lines.push_back({ym / n, line}); } } }
    std::sort(lines.begin(), lines.end(), [](auto& a, auto& b) { return a.first < b.first; });
    out.straightLines = int(lines.size());
    for (int e = 0; e < 2 && !lines.empty(); e++) {
      if ((e ? P.cring1 : P.cring0) != 5) continue;
      const int k = std::clamp(e ? P.cut1 : P.cut0, 1, int(lines.size())) - 1; const auto& cut = e ? lines[lines.size() - 1 - size_t(k)].second : lines[size_t(k)].second;
      // (the polygons from that end up to the line, flooded without crossing it)
      std::map<EKey, std::vector<int>> ef2; for (size_t fi = 0; fi < faces.size(); fi++) { const auto& f = faces[fi]; if (f.empty()) continue; for (size_t q = 0; q < f.size(); q++) ef2[ek(f[q], f[(q + 1) % f.size()])].push_back(int(fi)); }
      std::vector<int> seed; for (size_t fi = 0; fi < faces.size(); fi++) { const auto& f = faces[fi]; if (f.empty()) continue; double y = 0; for (int v : f) y += out.tpos[size_t(v)].y; y /= double(f.size());
        bool open = false; for (size_t q = 0; q < f.size(); q++) if (ef2[ek(f[q], f[(q + 1) % f.size()])].size() == 1) open = true;
        if (open && (e ? y > (ymin + ymax) / 2 : y < (ymin + ymax) / 2)) seed.push_back(int(fi)); }
      std::vector<char> gone(faces.size(), 0); std::vector<int> st = seed;
      while (!st.empty()) { const int fi = st.back(); st.pop_back(); if (gone[size_t(fi)]) continue; gone[size_t(fi)] = 1; const auto& f = faces[size_t(fi)];
        for (size_t q = 0; q < f.size(); q++) { const EKey x = ek(f[q], f[(q + 1) % f.size()]); if (cut.count(x)) continue; for (int g : ef2[x]) if (!gone[size_t(g)]) st.push_back(g); } }
      int left = 0; for (size_t fi = 0; fi < faces.size(); fi++) if (!faces[fi].empty() && !gone[fi]) left++;
      if (left == 0) continue;   // (the line not crossed: it was the whole braid — left as it is)
      for (size_t fi = 0; fi < faces.size(); fi++) if (gone[fi]) faces[fi].clear(); }
  }
  segMark("straight");
  // the open rings at the ends: border edges as their polygons run them
  std::vector<std::vector<int>> loops;
  { std::map<int, int> nxt; std::map<EKey, int> cnt;
    for (auto& f : faces) for (size_t k = 0; k < f.size(); k++) cnt[ek(f[k], f[(k + 1) % f.size()])]++;
    for (auto& f : faces) for (size_t k = 0; k < f.size(); k++) if (cnt[ek(f[k], f[(k + 1) % f.size()])] == 1) nxt[f[k]] = f[(k + 1) % f.size()];
    std::set<int> seen;
    for (auto& [a0, _] : nxt) { if (seen.count(a0)) continue; std::vector<int> lp; int x = a0; while (!seen.count(x) && nxt.count(x)) { seen.insert(x); lp.push_back(x); x = nxt[x]; } if (lp.size() >= 3) loops.push_back(lp); }
    std::sort(loops.begin(), loops.end(), [&](auto& p, auto& q) { double x = 0, y = 0; for (int v : p) x += out.t[size_t(v)]; for (int v : q) y += out.t[size_t(v)]; return x / p.size() < y / q.size(); }); }
  segMark("loops");
  std::vector<int> rep(nv); for (size_t v = 0; v < nv; v++) rep[v] = int(v);
  // the connectors optimized (Connector points ½ / ⅓, as the author's examples on braid_x1, 24.11): each ring's four corners
  // (its sharpest turns, in the exemplar's space) stay; between two corners every second / third point stays, spread
  // evenly by count, the others merged into the nearest one that stays (the polygon beside a merge — a triangle); ½ — the
  // points that stay slid along the ring to even steps, ⅓ — none moves
  std::set<int> gathered;                                   // (the points a ring was gathered into)
  for (size_t li = 0; li < loops.size(); li++) {
    auto& R = loops[li]; const int cr = li == 0 ? P.cring0 : li + 1 == loops.size() ? P.cring1 : std::max(P.cring0, P.cring1);
    const int n = int(R.size()); if (cr < 2 || cr == 5 || n < 3) continue;
    if (cr == 4) {   // (gathered into a point: the ring's points one, at their middle — the polygons round it triangles; no connector there)
      Vec3 c, ct; for (int v : R) { c += out.mesh.pos[size_t(v)]; ct += out.tpos[size_t(v)]; } c = c / double(n); ct = ct / double(n);
      const int to = R[0]; out.mesh.pos[size_t(to)] = c; out.tpos[size_t(to)] = ct; gathered.insert(to);
      for (int i = 1; i < n; i++) { const int from = R[size_t(i)]; rep[size_t(from)] = to; for (auto& kk : out.keys[size_t(from)]) if (localOf(out.keys[size_t(to)], kk.first) < 0) out.keys[size_t(to)].push_back(kk); }
      continue; }
    if (n < 8) continue;
    std::vector<std::pair<double, int>> turn;
    for (int i = 0; i < n; i++) { const Vec3 a = out.tpos[size_t(R[size_t((i + n - 1) % n)])] - out.tpos[size_t(R[size_t(i)])], c = out.tpos[size_t(R[size_t((i + 1) % n)])] - out.tpos[size_t(R[size_t(i)])];
      turn.push_back({a.normalized().dot(c.normalized()), i}); }
    std::sort(turn.begin(), turn.end(), [](auto& x, auto& y) { return x.first > y.first; });   // (the sharpest: the largest cosine)
    std::vector<int> cs; for (auto& [cv, i] : turn) { bool near = false; for (int c : cs) { const int dd = std::abs(c - i); if (std::min(dd, n - dd) < 2) near = true; } if (!near) cs.push_back(i); if (cs.size() == 4) break; }
    std::sort(cs.begin(), cs.end());
    std::vector<char> keep(static_cast<size_t>(n), 0); for (int c : cs) keep[size_t(c)] = 1;
    struct Slide { int idx, c0, len; double frac; }; std::vector<Slide> slides;
    for (size_t k = 0; k < cs.size(); k++) {
      const int c0 = cs[k], c1 = k + 1 < cs.size() ? cs[k + 1] : cs[0] + n, Lc = c1 - c0, parts = std::max(1, int(std::lround(double(Lc) / cr)));
      for (int j = 1; j < parts; j++) { const int i = (c0 + int(std::lround(double(j) * Lc / parts))) % n; keep[size_t(i)] = 1; slides.push_back({i, c0, Lc, double(j) / parts}); } }
    std::vector<Vec3> W(static_cast<size_t>(n)), Tp(static_cast<size_t>(n)); for (int i = 0; i < n; i++) { W[size_t(i)] = out.mesh.pos[size_t(R[size_t(i)])]; Tp[size_t(i)] = out.tpos[size_t(R[size_t(i)])]; }
    for (int i = 0; i < n; i++) { if (keep[size_t(i)]) continue;
      int bk = 1; while (!keep[size_t((i - bk + n) % n)]) bk++; int fw = 1; while (!keep[size_t((i + fw) % n)]) fw++;
      const int to = R[size_t(fw < bk ? (i + fw) % n : (i - bk + n) % n)], from = R[size_t(i)];
      rep[size_t(from)] = to; for (auto& kk : out.keys[size_t(from)]) if (localOf(out.keys[size_t(to)], kk.first) < 0) out.keys[size_t(to)].push_back(kk); }
    if (cr == 2) for (auto& sl : slides) {                // (½: along the ring's own polyline, to its even place between the corners)
      std::vector<double> acc{0}; for (int j = 0; j < sl.len; j++) acc.push_back(acc.back() + W[size_t((sl.c0 + j + 1) % n)].distanceTo(W[size_t((sl.c0 + j) % n)]));
      const double want = acc.back() * sl.frac; int j = 0; while (j + 1 < sl.len && acc[size_t(j + 1)] < want) j++;
      const double f = (want - acc[size_t(j)]) / std::max(acc[size_t(j + 1)] - acc[size_t(j)], 1e-12);
      const int a0 = (sl.c0 + j) % n, a1 = (sl.c0 + j + 1) % n, v = R[size_t(sl.idx)];
      out.mesh.pos[size_t(v)] = W[size_t(a0)].lerp(W[size_t(a1)], f); out.tpos[size_t(v)] = Tp[size_t(a0)].lerp(Tp[size_t(a1)], f); } }
  // a quad tapering to an edge much shorter than the one across it looks like a triangle — not allowed (the author, 27.11 /
  // 28.11; the drops' and lobes' own retopologies have a few such wedges at their tips): that edge's two points merged
  // into one at its middle, the quad a triangle (its neighbour across the edge too). Judged in the exemplar's space
  { auto root = [&](int v) { while (rep[size_t(v)] != v) v = rep[size_t(v)]; return v; };
    for (int pass = 0; pass < 2; pass++) for (auto& f0 : faces) {
      std::vector<int> f; for (int v : f0) { const int x = root(v); if (std::find(f.begin(), f.end(), x) == f.end()) f.push_back(x); }
      if (f.size() != 4) continue;
      bool nearPoint = false; for (int x : f) if (gathered.count(x)) nearPoint = true; if (nearPoint) continue;   // (round a gathered point many polygons meet: merging there made an edge three polygons share)
      for (int k = 0; k < 4; k++) { const int a = f[size_t(k)], b = f[size_t((k + 1) % 4)], c = f[size_t((k + 2) % 4)], d = f[size_t((k + 3) % 4)];
        const double e = out.tpos[size_t(a)].distanceTo(out.tpos[size_t(b)]), o = out.tpos[size_t(c)].distanceTo(out.tpos[size_t(d)]);
        if (e < 0.3 * o) { out.mesh.pos[size_t(a)] = out.mesh.pos[size_t(a)].lerp(out.mesh.pos[size_t(b)], 0.5); out.tpos[size_t(a)] = out.tpos[size_t(a)].lerp(out.tpos[size_t(b)], 0.5);
          rep[size_t(b)] = a; for (auto& kk : out.keys[size_t(b)]) if (localOf(out.keys[size_t(a)], kk.first) < 0) out.keys[size_t(a)].push_back(kk); break; } } }
    for (size_t v = 0; v < nv; v++) rep[v] = root(int(v)); }
  segMark("conn+wedge");
  // (the points left, numbered anew)
  std::vector<char> used(nv, 0); for (auto& f : faces) for (int v : f) used[size_t(rep[size_t(v)])] = 1;   // (a segment's own mesh: the template's points it no longer uses left out)
  std::vector<int> nid(nv, -1); int kept = 0; for (size_t v = 0; v < nv; v++) if (rep[v] == int(v) && used[v]) nid[v] = kept++;
  { SegBuilt o2; o2.pairs = out.pairs; o2.segs = out.segs; o2.autoPairs = out.autoPairs; o2.level = out.level; o2.radius = out.radius; o2.len = out.len;
    for (size_t v = 0; v < nv; v++) if (nid[v] >= 0) { o2.mesh.pos.push_back(out.mesh.pos[v]); o2.keys.push_back(out.keys[v]); o2.tpos.push_back(out.tpos[v]); o2.toff.push_back(out.toff[v]); o2.inv.push_back(out.inv[v]); o2.nrm.push_back(out.nrm[v]); o2.t.push_back(out.t[v]); o2.rim.push_back(out.rim[v]); }
    o2.mesh.groupNames = {QObject::tr("Strand 1"), QObject::tr("Strand 2")};
    for (size_t fi = 0; fi < faces.size(); fi++) {
      std::vector<int> f; for (int v : faces[fi]) { const int x = nid[size_t(rep[size_t(v)])]; if (f.empty() || f.back() != x) f.push_back(x); }
      while (f.size() > 1 && f.front() == f.back()) f.pop_back(); if (f.size() < 3) continue;
      auto put = [&](const std::vector<int>& g) { o2.mesh.addFace(g.data(), int(g.size())); o2.mesh.faceGroup.push_back(A.fsrc[fi].first % 2); o2.faceSeg.push_back(A.fsrc[fi].first);
        for (int k : g) { const Vec3& q = o2.tpos[size_t(k)]; o2.mesh.cornerUV.push_back({float((q.x - Bd.xmin) / (2 * Bd.w0)), float((q.y - ymin) / (2 * Bd.w0))}); } };
      // (a quad with a straight corner looks like a triangle — not allowed (the author, 27.11 / 28.11): split into two
      // triangles from that corner to the one across; judged in the exemplar's space, so bending the curve changes nothing)
      int flatK = -1;
      if (f.size() == 4) { double worst = -0.94;
        for (int k = 0; k < 4; k++) { const Vec3& p = o2.tpos[size_t(f[size_t(k)])]; const Vec3 a = o2.tpos[size_t(f[size_t((k + 3) % 4)])] - p, c = o2.tpos[size_t(f[size_t((k + 1) % 4)])] - p;
          const double la = a.length(), lc = c.length(); if (la < 1e-12 || lc < 1e-12) continue; const double cs = a.dot(c) / (la * lc); if (cs < worst) { worst = cs; flatK = k; } } }
      if (flatK >= 0) { const int k = flatK; put({f[size_t(k)], f[size_t((k + 1) % 4)], f[size_t((k + 2) % 4)]}); put({f[size_t(k)], f[size_t((k + 2) % 4)], f[size_t((k + 3) % 4)]}); }
      else put(f); }
    if (loops.size() >= 2) { for (int e = 0; e < 2; e++) { const auto& R = e ? loops.back() : loops.front(); auto& E = o2.endRing[e];
        for (int v : R) { const int x = nid[size_t(rep[size_t(v)])]; if (E.empty() || E.back() != x) E.push_back(x); }
        while (E.size() > 1 && E.front() == E.back()) E.pop_back(); }
      for (auto& R : o2.endRing) { const auto m = std::min_element(R.begin(), R.end()); std::rotate(R.begin(), m, R.end()); } }
    out = std::move(o2); }
  segMark("final"); g_segProf += QString("nv %1 faces %2").arg(nv).arg(A.m.f.size());
  return out;
}

// built once per state: the viewport, the panel (twice), the connectors and the brush all ask for the same braid in one
// frame — each built it anew (0.4 s on a long braid; the window stood while a slider was dragged, the session of 28.11).
// The state: its settings, its brushed shapes, its curve, the centre
std::optional<SegBuilt> buildSegments(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center) {
  auto ci = cc.find(b.raw.value("src").toInt(-1)); if (ci == cc.end()) return std::nullopt;
  QByteArray sig = QJsonDocument(b.raw.value("p").toObject()).toJson(QJsonDocument::Compact);
  sig += QJsonDocument(b.raw.value("soff").toObject()).toJson(QJsonDocument::Compact);
  sig += QJsonDocument(b.raw.value("segcust").toObject()).toJson(QJsonDocument::Compact);   // (the segments' own meshes)
  sig.append(reinterpret_cast<const char*>(ci->second.p.data()), qsizetype(ci->second.p.size() * sizeof(Vec3)));
  sig.append(reinterpret_cast<const char*>(&center), sizeof center); sig += QByteArray::number(b.raw.value("src").toInt(-1));
  static std::mutex mx; static std::list<std::pair<QByteArray, std::optional<SegBuilt>>> cache;
  { std::lock_guard<std::mutex> g(mx);
    for (auto it = cache.begin(); it != cache.end(); ++it) if (it->first == sig) { cache.splice(cache.begin(), cache, it); return cache.front().second; } }
  auto r = buildSegmentsNow(sc, cc, b, center);
  { std::lock_guard<std::mutex> g(mx); cache.emplace_front(sig, r); while (cache.size() > 160) cache.pop_back(); }   // (more than the braids a scene has: a pass over all of them must not evict each other)
  return r;
}

int pickSegment(const SegBuilt& B, const Vec3& o, const Vec3& d, double* tHit) {
  double best = 1e300; int seg = -1;
  auto tri = [&](const Vec3& a, const Vec3& b, const Vec3& c) -> double {
    const Vec3 e1 = b - a, e2 = c - a, p = d.cross(e2); const double det = e1.dot(p); if (std::abs(det) < 1e-18) return -1;
    const double iv = 1 / det; const Vec3 s = o - a; const double u = s.dot(p) * iv; if (u < 0 || u > 1) return -1;
    const Vec3 q = s.cross(e1); const double v = d.dot(q) * iv; if (v < 0 || u + v > 1) return -1; return e2.dot(q) * iv; };
  for (int fi = 0; fi < B.mesh.faceCount(); fi++) { const int a0 = B.mesh.faceStart[size_t(fi)], e0 = B.mesh.faceStart[size_t(fi) + 1]; const auto& P = B.mesh.pos; const auto& V = B.mesh.faceVerts;
    for (int k = a0 + 1; k + 1 < e0; k++) { const double t = tri(P[size_t(V[size_t(a0)])], P[size_t(V[size_t(k)])], P[size_t(V[size_t(k + 1)])]);
      if (t > 0 && t < best) { best = t; seg = B.faceSeg[size_t(fi)]; } } }
  if (tHit) *tHit = best;
  return seg;
}

QString resetSegment(Scene& sc, const CurveCache& cc, int id, int seg, const Vec3& center) {
  Item* b = sc.item(id); if (!b || b->type != ItemType::Braid || !segMode(*b)) return QObject::tr("!Select a braid of segments");
  if (seg < 0) { const bool had = b->raw.contains("soff"); b->raw.remove("soff"); return had ? QObject::tr("Every segment's shape reset") : QObject::tr("The segments are not brushed — nothing to reset"); }
  auto B = buildSegments(sc, cc, *b, center); if (!B) return "!";
  auto m = segOffsets(*b, B->level); const int was = int(m.size()); std::set<int> vs;
  for (int fi = 0; fi < B->mesh.faceCount(); fi++) if (B->faceSeg[size_t(fi)] == seg) for (int k = B->mesh.faceStart[size_t(fi)]; k < B->mesh.faceStart[size_t(fi) + 1]; k++) vs.insert(B->mesh.faceVerts[size_t(k)]);
  for (int v : vs) for (auto& [s, l] : B->keys[size_t(v)]) m.remove(keyOf(s, l));   // (its rim too — the neighbours' sides along it go back with it)
  setSegOffsets(*b, B->level, m);
  return was != int(m.size()) ? QObject::tr("Segment %1 (strand %2) reset").arg(seg / 2 + 1).arg(seg % 2 + 1) : QObject::tr("Segment %1 is not brushed — nothing to reset").arg(seg / 2 + 1);
}

// several segments reset: their brushed offsets and their own meshes (edited in the Topology room) taken off
QString resetSegments(Scene& sc, const CurveCache& cc, int id, const std::vector<int>& segs, const Vec3& center) {
  Item* b = sc.item(id); if (!b || b->type != ItemType::Braid || !segMode(*b)) return QObject::tr("!Select a braid of segments");
  auto B = buildSegments(sc, cc, *b, center); if (!B) return "!";
  for (int seg : segs) resetSegment(sc, cc, id, seg, center);
  b = sc.item(id); QJsonObject sc2 = b->raw.value("segcust").toObject(); QJsonObject lv = sc2.value(QString::number(B->level)).toObject();
  for (int seg : segs) lv.remove(QString::number(seg));
  if (lv.isEmpty()) sc2.remove(QString::number(B->level)); else sc2.insert(QString::number(B->level), lv);
  if (sc2.isEmpty()) b->raw.remove("segcust"); else b->raw.insert("segcust", sc2);
  return segs.size() == 1 ? QObject::tr("Segment %1 (strand %2) reset").arg(segs[0] / 2 + 1).arg(segs[0] % 2 + 1) : QObject::tr("%1 segments reset").arg(segs.size());
}

// one segment's shape onto others: its brushed offsets (turned as each segment stands — a mirrored strand mirrored) and its
// own mesh, if it has one. The rims stay the targets' own (shared with their neighbours: nothing comes apart)
QString segCopyShape(Scene& sc, const CurveCache& cc, int id, int from, const std::vector<int>& to, const Vec3& center) {
  Item* b = sc.item(id); if (!b || b->type != ItemType::Braid || !segMode(*b)) return QObject::tr("!Select a braid of segments");
  auto B = buildSegments(sc, cc, *b, center); if (!B) return "!";
  const SegParams P = segParamsOf(*b); const Asm* A = nullptr; const TLevel* T = nullptr; asmFor(P, B->pairs, A, T);
  Place pf; if (!placeOf(*A, *T, from, pf)) return QObject::tr("!The segment's place not found");
  Vec3 fi[3]; if (!invert3(pf.c, fi)) return "!";
  auto m = segOffsets(*b, B->level);
  // (the source's inner points: their offsets in the template's own space)
  std::vector<std::pair<int, Vec3>> src;
  for (size_t v = 0; v < B->keys.size(); v++) { if (B->keys[v].size() != 1 || B->keys[v][0].first != from) continue; const int l = B->keys[v][0].second;
    auto f = m.find(keyOf(from, l)); const Vec3 o = f == m.end() ? Vec3() : f.value(); src.push_back({l, fi[0] * o.x + fi[1] * o.y + fi[2] * o.z}); }
  QJsonObject cs = b->raw.value("segcust").toObject(); QJsonObject lv = cs.value(QString::number(B->level)).toObject();
  const QJsonValue own = lv.value(QString::number(from));
  int n = 0;
  for (int t : to) { if (t == from || t < 0 || t >= B->segs) continue; Place pt; if (!placeOf(*A, *T, t, pt)) continue;
    for (size_t v = 0; v < B->keys.size(); v++) if (B->keys[v].size() == 1 && B->keys[v][0].first == t) m.remove(keyOf(t, B->keys[v][0].second));
    for (auto& [l, o] : src) { const Vec3 d = pt.lin(o); if (d.lengthSq() > 1e-16) m.insert(keyOf(t, l), d); }
    if (own.isObject()) lv.insert(QString::number(t), own); else lv.remove(QString::number(t));
    n++; }
  setSegOffsets(*b, B->level, m);
  if (lv.isEmpty()) cs.remove(QString::number(B->level)); else cs.insert(QString::number(B->level), lv);
  if (cs.isEmpty()) b->raw.remove("segcust"); else b->raw.insert("segcust", cs);
  return n ? QObject::tr("Segment %1's shape copied onto %2 segment(s)").arg(from / 2 + 1).arg(n) : QObject::tr("!No segment to copy onto");
}

// ---------- a segment's shape as a preset ----------
static int familyOf(int L) { return L >= DRP_BASE ? 2 + (L - DRP_BASE) / 100 : L >= STY_BASE ? 1 : 0; }   // (drops 2, lobes 3, an own type 2 + its set)
static const TLevel& levelT(int L) { return L >= DRP_BASE ? drpLevel(L - DRP_BASE) : L >= STY_BASE ? styLevel(L - STY_BASE) : tlev(L); }
bool segShapeFits(const QJsonObject& shape, int level) { return shape.isEmpty() || familyOf(shape.value("L").toInt()) == familyOf(level); }

QJsonObject segShape(const Scene& sc, const CurveCache& cc, const Item& b, int seg, const Vec3& center) {
  auto B = buildSegments(sc, cc, b, center); if (!B || seg < 0 || seg >= B->segs) return {};
  const SegParams P = segParamsOf(b); const Asm* A = nullptr; const TLevel* T = nullptr; asmFor(P, B->pairs, A, T);
  Place pf; Vec3 fi[3]; if (!placeOf(*A, *T, seg, pf) || !invert3(pf.c, fi)) return {};
  const auto m = segOffsets(b, B->level); QJsonObject off;
  for (size_t v = 0; v < B->keys.size(); v++) { if (B->keys[v].size() != 1 || B->keys[v][0].first != seg) continue; const int l = B->keys[v][0].second; if (l >= CUST0) continue;
    auto f = m.find(keyOf(seg, l)); if (f == m.end()) continue; const Vec3 o = fi[0] * f.value().x + fi[1] * f.value().y + fi[2] * f.value().z;
    if (o.lengthSq() > 1e-16) off.insert(QString::number(l), QJsonArray{o.x, o.y, o.z}); }
  const QJsonValue own = b.raw.value("segcust").toObject().value(QString::number(B->level)).toObject().value(QString::number(seg));
  QJsonObject out{{"L", B->level}, {"kind", P.preset}, {"off", off}};
  if (own.isObject()) out.insert("mesh", own);
  return out;
}

QString segApplyShape(Scene& sc, const CurveCache& cc, int id, const QJsonObject& shape, const std::vector<int>& to, const Vec3& center) {
  if (shape.isEmpty()) return resetSegments(sc, cc, id, to, center);   // (the standard shape)
  Item* b = sc.item(id); if (!b || b->type != ItemType::Braid || !segMode(*b)) return QObject::tr("!Select a braid of segments");
  auto B = buildSegments(sc, cc, *b, center); if (!B) return "!";
  const int L0 = shape.value("L").toInt(); if (!segShapeFits(shape, B->level)) return QObject::tr("!This shape was made on another kind of braid segment");
  const SegParams P = segParamsOf(*b); const Asm* A = nullptr; const TLevel* T = nullptr; asmFor(P, B->pairs, A, T);
  // (its offsets at this braid's density: through a stand-in braid holding them as one segment's at their own level)
  Item tmp; QJsonObject v; const QJsonObject off = shape.value("off").toObject();
  for (auto it = off.begin(); it != off.end(); ++it) v.insert("0:" + it.key(), it.value());
  tmp.raw.insert("soff", QJsonObject{{"lvl", L0}, {"v", v}});
  const auto conv = v.isEmpty() ? QHash<QString, Vec3>{} : segOffsets(tmp, B->level);
  if (!v.isEmpty() && conv.isEmpty()) return QObject::tr("!This shape was made at another density of this segment — set the density it was made at");
  const bool ownFits = shape.value("mesh").isObject() && L0 == B->level;
  auto m = segOffsets(*b, B->level);
  QJsonObject cs = b->raw.value("segcust").toObject(); QJsonObject lv = cs.value(QString::number(B->level)).toObject();
  int n = 0;
  for (int t : to) { if (t < 0 || t >= B->segs) continue; Place pt; if (!placeOf(*A, *T, t, pt)) continue;
    for (size_t k = 0; k < B->keys.size(); k++) if (B->keys[k].size() == 1 && B->keys[k][0].first == t) m.remove(keyOf(t, B->keys[k][0].second));
    for (auto it = conv.begin(); it != conv.end(); ++it) { const int l = it.key().section(':', 1).toInt(); const Vec3 d = pt.lin(it.value()); if (d.lengthSq() > 1e-16) m.insert(keyOf(t, l), d); }
    if (ownFits) lv.insert(QString::number(t), shape.value("mesh")); else lv.remove(QString::number(t));
    n++; }
  setSegOffsets(*b, B->level, m);
  if (lv.isEmpty()) cs.remove(QString::number(B->level)); else cs.insert(QString::number(B->level), lv);
  if (cs.isEmpty()) b->raw.remove("segcust"); else b->raw.insert("segcust", cs);
  return QObject::tr("The shape put on %1 segment(s)%2").arg(n).arg(shape.value("mesh").isObject() && !ownFits ? QObject::tr(" — its own mesh only at the density it was made at") : QString());
}

PolyMesh segShapeMesh(const QJsonObject& shape, int level) {
  const int L = shape.isEmpty() ? level : shape.value("L").toInt(); const TLevel& T = levelT(L); PolyMesh M;
  const QJsonObject off = shape.value("off").toObject();
  auto at = [&](int l) { Vec3 q = T.m.p[size_t(l)]; const QJsonArray a = off.value(QString::number(l)).toArray(); if (a.size() == 3) q += Vec3(a[0].toDouble(), a[1].toDouble(), a[2].toDouble()); return q; };
  const QJsonObject own = shape.value("mesh").toObject();
  if (!own.isEmpty()) {   // (its own mesh: its rim the template's points, its inner points its own)
    const QJsonArray V = own.value("v").toArray(), Lc = own.value("l").toArray(), F = own.value("f").toArray();
    for (int i = 0; i < V.size(); i++) { const int l = Lc[i].toInt(-1); const QJsonArray q = V[i].toArray();
      M.pos.push_back(l >= 0 && l < int(T.m.p.size()) ? at(l) : q.size() == 3 ? Vec3(q[0].toDouble(), q[1].toDouble(), q[2].toDouble()) : Vec3()); }
    for (const QJsonValue& fv : F) { std::vector<int> g; for (const QJsonValue& x : fv.toArray()) { const int i = x.toInt(-1); if (i >= 0 && i < int(M.pos.size())) g.push_back(i); } if (g.size() >= 3) M.addFace(g.data(), int(g.size())); }
    return M; }
  for (size_t l = 0; l < T.m.p.size(); l++) M.pos.push_back(at(int(l)));
  for (auto& f : T.m.f) { std::vector<int> g(f.begin(), f.begin() + fsize(f)); M.addFace(g.data(), int(g.size())); }
  return M;
}

// a segment taken out as a mesh in the world, to be edited in the Topology room: each point's template number (its rim
// ones shared with the neighbours), its place in the template's space, the move world → template there
std::optional<SegPiece> segExtract(const SegBuilt& B, int seg) {
  SegPiece out; std::vector<int> map(B.mesh.pos.size(), -1);
  for (int fi = 0; fi < B.mesh.faceCount(); fi++) { if (size_t(fi) >= B.faceSeg.size() || B.faceSeg[size_t(fi)] != seg) continue; std::vector<int> f;
    for (int k = B.mesh.faceStart[size_t(fi)]; k < B.mesh.faceStart[size_t(fi) + 1]; k++) { const int v = B.mesh.faceVerts[size_t(k)];
      if (map[size_t(v)] < 0) { map[size_t(v)] = int(out.mesh.pos.size()); out.mesh.pos.push_back(B.mesh.pos[size_t(v)]); out.src.push_back(v);
        out.local.push_back(localOf(B.keys[size_t(v)], seg)); out.q0.push_back(B.tpos[size_t(v)] + B.toff[size_t(v)]); out.toff0.push_back(B.toff[size_t(v)]); out.inv.push_back(B.inv[size_t(v)]); }
      f.push_back(map[size_t(v)]); }
    out.mesh.addFace(f.data(), int(f.size())); }
  if (out.mesh.faceCount() == 0) return std::nullopt;
  // (the rim: the piece's open border — where it meets its neighbours or the braid's end)
  std::map<std::pair<int, int>, int> ec; const PolyMesh& M = out.mesh;
  for (int fi = 0; fi < M.faceCount(); fi++) { const int a0 = M.faceStart[size_t(fi)], e0 = M.faceStart[size_t(fi) + 1]; for (int k = a0; k < e0; k++) { const int a = M.faceVerts[size_t(k)], c = M.faceVerts[size_t(k + 1 < e0 ? k + 1 : a0)]; ec[{std::min(a, c), std::max(a, c)}]++; } }
  out.rim.assign(M.pos.size(), 0); for (auto& [e, n] : ec) if (n == 1) { out.rim[size_t(e.first)] = 1; out.rim[size_t(e.second)] = 1; }
  return out;
}

// the piece edited in the Topology room, back into the braid. Its rim must stay as it was (the points snapped back onto
// theirs); the same polygons — the inner points' moves become the segment's offsets (the brush works on them after);
// polygons added / removed — the segment gets a mesh of its own, in the template's space
QString segApplyEdit(Scene& sc, const CurveCache& cc, int id, const QJsonObject& E, const PolyMesh& M, const Vec3& center) {
  Item* b = sc.item(id); if (!b || b->type != ItemType::Braid || !segMode(*b)) return QObject::tr("!The braid is gone");
  auto B = buildSegments(sc, cc, *b, center); if (!B) return "!";
  const int seg = E.value("seg").toInt(-1), level = E.value("level").toInt(); if (seg < 0 || seg >= B->segs) return QObject::tr("!The segment is gone (the braid's pairs changed)");
  if (B->level != level) return QObject::tr("!The braid's density changed since the segment was opened — open it again");
  auto vec = [](const QJsonValue& x) { const QJsonArray a = x.toArray(); return a.size() == 3 ? Vec3(a[0].toDouble(), a[1].toDouble(), a[2].toDouble()) : Vec3(); };
  const QJsonArray P0 = E.value("p0").toArray(), Q0 = E.value("q0").toArray(), T0 = E.value("toff0").toArray(), J0 = E.value("inv").toArray(), L0 = E.value("local").toArray(), R0 = E.value("rim").toArray(), F0 = E.value("faces").toArray();
  const int n0 = P0.size(); if (n0 == 0 || Q0.size() != n0 || L0.size() != n0 || J0.size() != n0) return "!";
  // (the edited mesh's open border: onto the rim points it was, one each)
  std::map<std::pair<int, int>, int> ec;
  for (int fi = 0; fi < M.faceCount(); fi++) { const int a0 = M.faceStart[size_t(fi)], e0 = M.faceStart[size_t(fi) + 1]; for (int k = a0; k < e0; k++) { const int a = M.faceVerts[size_t(k)], c = M.faceVerts[size_t(k + 1 < e0 ? k + 1 : a0)]; ec[{std::min(a, c), std::max(a, c)}]++; } }
  std::vector<char> bord(M.pos.size(), 0); for (auto& [e, n] : ec) if (n == 1) { bord[size_t(e.first)] = 1; bord[size_t(e.second)] = 1; }
  std::vector<int> rimIdx; for (int i = 0; i < n0; i++) if (R0[i].toInt()) rimIdx.push_back(i);
  int nb = 0; for (char x : bord) nb += x;
  if (nb != int(rimIdx.size())) return QObject::tr("!The segment's rim changed (%1 points on its border, it had %2) — its border must stay as it was").arg(nb).arg(rimIdx.size());
  std::vector<int> origOf(M.pos.size(), -1); std::set<int> taken;
  for (size_t v = 0; v < M.pos.size(); v++) if (bord[v]) { int best = -1; double bd = 1e300; for (int i : rimIdx) { const double d = M.pos[v].distanceTo(vec(P0[i])); if (d < bd && !taken.count(i)) { bd = d; best = i; } } if (best < 0) return "!"; origOf[v] = best; taken.insert(best); }
  // (every point in the template's space: from the original point nearest it, by the move there)
  std::vector<Vec3> q(M.pos.size());
  for (size_t v = 0; v < M.pos.size(); v++) {
    if (bord[v]) { q[v] = vec(Q0[origOf[v]]); continue; }
    int u = -1; double bd = 1e300; for (int i = 0; i < n0; i++) { const double d = M.pos[v].distanceTo(vec(P0[i])); if (d < bd) { bd = d; u = i; } }
    const QJsonArray j = J0[u].toArray(); const Vec3 d = M.pos[v] - vec(P0[u]);
    const Vec3 J[3] = {Vec3(j[0].toDouble(), j[1].toDouble(), j[2].toDouble()), Vec3(j[3].toDouble(), j[4].toDouble(), j[5].toDouble()), Vec3(j[6].toDouble(), j[7].toDouble(), j[8].toDouble())};
    q[v] = vec(Q0[u]) + Vec3(d.dot(J[0]), d.dot(J[1]), d.dot(J[2])); }
  // (the same polygons? then offsets)
  bool same = int(M.pos.size()) == n0 && M.faceCount() == F0.size();
  if (same) for (int fi = 0; fi < M.faceCount() && same; fi++) { const QJsonArray f = F0[fi].toArray(); const int a0 = M.faceStart[size_t(fi)], e0 = M.faceStart[size_t(fi) + 1];
    if (f.size() != e0 - a0) { same = false; break; } for (int k = a0; k < e0; k++) if (M.faceVerts[size_t(k)] != f[k - a0].toInt()) { same = false; break; } }
  QJsonObject cs = b->raw.value("segcust").toObject(); QJsonObject lv = cs.value(QString::number(level)).toObject();
  const bool hadOwn = lv.contains(QString::number(seg));
  auto m = segOffsets(*b, level);
  if (same && !hadOwn) {
    int moved = 0;
    for (int i = 0; i < n0; i++) { if (R0[i].toInt()) continue; const int l = L0[i].toInt(-1); if (l < 0) continue;
      const Vec3 off = vec(T0[i]) + (q[size_t(i)] - vec(Q0[i])); if ((q[size_t(i)] - vec(Q0[i])).lengthSq() > 1e-16) moved++;
      if (off.lengthSq() > 1e-16) m.insert(keyOf(seg, l), off); else m.remove(keyOf(seg, l)); }
    setSegOffsets(*b, level, m);
    return QObject::tr("Segment %1 (strand %2): %3 points moved").arg(seg / 2 + 1).arg(seg % 2 + 1).arg(moved);
  }
  // (a mesh of its own: in the template's own space — placed as the segment stands)
  const SegParams SP = segParamsOf(*b); const Asm* A = nullptr; const TLevel* T = nullptr; asmFor(SP, B->pairs, A, T);
  Place pl; Vec3 ic[3]; if (!placeOf(*A, *T, seg, pl) || !invert3(pl.c, ic)) return QObject::tr("!The segment's place not found");
  QJsonArray V, Lj, F;
  for (size_t v = 0; v < M.pos.size(); v++) { const Vec3 d = q[v] - pl.t; const Vec3 t = ic[0] * d.x + ic[1] * d.y + ic[2] * d.z; V.append(QJsonArray{t.x, t.y, t.z});
    Lj.append(bord[v] ? L0[origOf[v]].toInt(-1) : -1); }
  for (int fi = 0; fi < M.faceCount(); fi++) { QJsonArray f; for (int k = M.faceStart[size_t(fi)]; k < M.faceStart[size_t(fi) + 1]; k++) f.append(M.faceVerts[size_t(k)]); F.append(f); }
  lv.insert(QString::number(seg), QJsonObject{{"v", V}, {"l", Lj}, {"f", F}}); cs.insert(QString::number(level), lv); b->raw.insert("segcust", cs);
  // (its inner points' offsets are in the mesh now; its rim keeps its own)
  for (int i = 0; i < n0; i++) if (!R0[i].toInt()) { const int l = L0[i].toInt(-1); if (l >= 0) m.remove(keyOf(seg, l)); }
  for (auto it = m.begin(); it != m.end();) { const QString k = it.key(); if (k.section(':', 0, 0).toInt() == seg && k.section(':', 1, 1).toInt() >= CUST0) it = m.erase(it); else ++it; }
  setSegOffsets(*b, level, m);
  return QObject::tr("Segment %1 (strand %2): its own mesh — %3 polygons").arg(seg / 2 + 1).arg(seg % 2 + 1).arg(M.faceCount());
}

// ---------- the ends: connectors ----------
bool slotConnector(const Item& k) { return k.raw.value("slots").toBool(); }
std::array<EndFrame, 2> segEnds(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center) {
  std::array<EndFrame, 2> out; auto B = buildSegments(sc, cc, b, center); if (!B) return out;
  auto ci = cc.find(b.raw.value("src").toInt(-1)); const auto F = framesOnCurve(ci->second.p, 64, center, segParamsOf(b).rot, false, segParamsOf(b).mirror); const SegParams P = segParamsOf(b);
  for (int e = 0; e < 2; e++) { const auto& R = B->endRing[e]; if (R.size() < 3) continue; Vec3 c; for (int v : R) c += B->mesh.pos[size_t(v)]; c = c / double(R.size());
    const CFrame& f = e ? F.back() : F.front(); out[size_t(e)] = {true, c, f.T, f.N, f.B, 2 * P.radius * std::max(0.02, P.graph(e)), -1};
    for (const QJsonValue& x : b.raw.value("conns").toArray()) if (const Item* k = sc.item(x.toInt(-1)); k && k->raw.value("end").toInt(-1) == e) out[size_t(e)].conn = k->id; }
  return out;
}

namespace {
// a curve's anchor `from` replaced by `to` (a connector's point going away: the locks on it moved onto its neighbour)
void repoint(Scene& sc, int from, int to, int except) {
  for (auto& [id, it] : sc.items) { if (id == except || it.type != ItemType::Curve) continue; auto& A = it.anchors;
    if (std::find(A.begin(), A.end(), from) == A.end()) continue;
    if (std::find(A.begin(), A.end(), to) != A.end()) A.erase(std::remove(A.begin(), A.end(), from), A.end()); else std::replace(A.begin(), A.end(), from, to); }
}
}  // namespace

// the two connectors: closed curves through the end rings' points (an anchor per future vertex — the locks' curves
// attach only there). The density changed: the anchors that stay keep their number (the coarser ring's points are
// every other one of the finer), those that go hand their locks to the nearest that stays
QString segUpdateConnectors(Scene& sc, const CurveCache& cc, int id, const Vec3& center) {
  Item* b = sc.item(id); if (!b) return "!"; auto B = buildSegments(sc, cc, *b, center); if (!B) return "!";
  sc.reindex();
  auto kill = [&](int kid) { std::vector<int> s, a; Network net(sc, cc, s, a); net.deleteItem(kid); net.pruneAnchors(); };
  int have[2] = {-1, -1}; std::vector<int> drop;
  for (const QJsonValue& x : b->raw.value("conns").toArray()) {
    const Item* k = sc.item(x.toInt(-1)); if (!k || k->type != ItemType::Curve || k->raw.value("braidOf").toInt(-1) != id) continue;
    const int e = k->raw.value("end").toInt(-1); if ((e != 0 && e != 1) || have[e] >= 0 || k->raw.value("strand").toInt(-1) >= 0) drop.push_back(k->id); else have[e] = k->id; }
  for (int kid : drop) if (sc.item(kid)) kill(kid);
  QJsonArray conns;
  for (int e = 0; e < 2; e++) {
    const auto& R = B->endRing[e];
    if (R.size() < 3) { if (have[e] >= 0 && sc.item(have[e])) kill(have[e]); continue; }   // (gathered into a point: no connector there)
    std::vector<Vec3> P; for (int v : R) P.push_back(B->mesh.pos[size_t(v)]);
    int kid = have[e];
    if (kid < 0 || !sc.item(kid)) {
      b = sc.item(id); const QString base = b->name.section(" (", 0, 0), en = e ? QObject::tr("end") : QObject::tr("start");
      Item& nk = sc.addItem(ItemType::Curve, b->parent, QString("%1 %2").arg(base, en)); kid = nk.id;
      std::vector<int> as; for (const Vec3& p : P) as.push_back(sc.addAnchor(p).id);
      Item* x = sc.item(kid); x->anchors = as; x->closed = true; x->conn = "braid"; x->raw.insert("closed", true); x->raw.insert("conn", "braid");
      x->raw.insert("braidOf", id); x->raw.insert("end", e); x->raw.insert("strand", -1);
    } else {
      Item* k = sc.item(kid); std::vector<int> old = k->anchors; const size_t n = P.size(); std::vector<int> as(n, -1);
      // (each old anchor onto the ring point nearest it, if that one is free; the points left — new anchors; the anchors
      // left — their locks moved onto the nearest point, the anchor gone)
      std::vector<std::pair<double, std::pair<size_t, size_t>>> pairs;
      for (size_t j = 0; j < old.size(); j++) if (const Anchor* A = sc.anchor(old[j])) for (size_t i = 0; i < n; i++) pairs.push_back({A->pos.distanceTo(P[i]), {j, i}});
      std::sort(pairs.begin(), pairs.end()); std::vector<char> usedOld(old.size(), 0);
      for (auto& [d, ji] : pairs) if (!usedOld[ji.first] && as[ji.second] < 0) { usedOld[ji.first] = 1; as[ji.second] = old[ji.first]; }
      for (size_t i = 0; i < n; i++) if (as[i] < 0) as[i] = sc.addAnchor(P[i]).id;
      for (size_t j = 0; j < old.size(); j++) if (!usedOld[j]) { const Anchor* A = sc.anchor(old[j]); size_t bi = 0; double bd = 1e300;
        for (size_t i = 0; i < n && A; i++) { const double d = A->pos.distanceTo(P[i]); if (d < bd) { bd = d; bi = i; } } repoint(sc, old[j], as[bi], kid); sc.anchors.erase(old[j]); }
      k = sc.item(kid); k->anchors = as;
    }
    Item* k = sc.item(kid); for (size_t i = 0; i < k->anchors.size() && i < P.size(); i++) if (Anchor* A = sc.anchor(k->anchors[i])) A->pos = P[i];
    k->raw.insert("slots", true); k->raw.insert("lvl", B->level); k->closed = true;
    conns.append(kid);
  }
  b = sc.item(id); b->raw.insert("conns", conns); b->raw.insert("connVer", 3); sc.reindex();
  return QString();
}

// a connector's points moved by hand: the braid's end ring follows them (the author, 28.11: "the connectors don't deform
// the braid" — and then: "only the edge it is attached to; the rest not, nothing passed on to the links"). Each ring point
// gets its anchor's move (in the exemplar's space: it follows the curve, the radius and Flatten as a brushed offset does);
// no other point moves. Kept as the segments' brushed offsets (↺ Reset takes it off)
static bool segConnectorDeform(Item& b, const SegBuilt& B, int e, const std::vector<Vec3>& want) {
  const auto& R = B.endRing[e]; if (R.size() < 3 || R.size() != want.size()) return false;
  auto m = segOffsets(b, B.level); bool any = false;
  for (size_t i = 0; i < R.size(); i++) { const int v = R[i]; const Vec3 d = want[i] - B.mesh.pos[size_t(v)]; if (d.lengthSq() < 1e-12) continue; any = true;
    const auto& J = B.inv[size_t(v)]; const Vec3 dt(d.dot(J[0]), d.dot(J[1]), d.dot(J[2]));
    for (auto& [sg, l] : B.keys[size_t(v)]) { const QString k = keyOf(sg, l); auto f = m.find(k); m.insert(k, (f == m.end() ? Vec3() : f.value()) + dt); } }
  if (!any) return false;
  setSegOffsets(b, B.level, m);
  return true;
}

// every frame: the connectors' anchors on the rings' points. The braid changed (its settings, its curve, its offsets) —
// the anchors follow the rings; an anchor moved by hand while the braid stayed as it was — the braid's end follows it
std::vector<int> segSyncConnectors(Scene& sc, const CurveCache& cc, int id, const Vec3& center) {
  static std::map<int, std::pair<QByteArray, std::array<std::vector<Vec3>, 2>>> cache;
  std::vector<int> moved; Item* b = sc.item(id); if (!b) return moved;
  auto ci = cc.find(b->raw.value("src").toInt(-1)); if (ci == cc.end()) return moved;
  QByteArray sig = QJsonDocument(b->raw.value("p").toObject()).toJson(QJsonDocument::Compact) + QJsonDocument(b->raw.value("soff").toObject()).toJson(QJsonDocument::Compact) + QJsonDocument(b->raw.value("segcust").toObject()).toJson(QJsonDocument::Compact);
  sig.append(reinterpret_cast<const char*>(ci->second.p.data()), qsizetype(ci->second.p.size() * sizeof(Vec3))); sig.append(reinterpret_cast<const char*>(&center), sizeof center);
  auto& C = cache[id];
  const bool fresh = C.first != sig;
  if (fresh) { C.first = sig; C.second = {}; if (auto B = buildSegments(sc, cc, *b, center)) for (int e = 0; e < 2; e++) for (int v : B->endRing[e]) C.second[size_t(e)].push_back(B->mesh.pos[size_t(v)]); }
  if (!fresh) {   // (the braid as it was: an anchor off its ring point was moved by hand — the end deformed to it)
    std::optional<SegBuilt> B; bool changed = false;
    for (const QJsonValue& x : b->raw.value("conns").toArray()) {
      const Item* k = sc.item(x.toInt(-1)); if (!k) continue; const int e = k->raw.value("end").toInt(-1); if (e != 0 && e != 1) continue;
      const auto& P = C.second[size_t(e)]; if (P.size() != k->anchors.size()) continue;
      bool off = false; std::vector<Vec3> want; for (size_t i = 0; i < P.size(); i++) { const Anchor* A = sc.anchor(k->anchors[i]); want.push_back(A ? A->pos : P[i]); if (A && (A->pos - P[i]).lengthSq() > 1e-12) off = true; }
      if (!off) continue;
      if (!B) B = buildSegments(sc, cc, *b, center); if (!B) break;
      if (segConnectorDeform(*b, *B, e, want)) changed = true; }
    if (changed) { C.first.clear(); return moved; }   // (rebuilt next frame: its ring where the anchors are)
  }
  for (const QJsonValue& x : b->raw.value("conns").toArray()) {
    const Item* k = sc.item(x.toInt(-1)); if (!k) continue; const int e = k->raw.value("end").toInt(-1); if (e != 0 && e != 1) continue;
    const auto& P = C.second[size_t(e)]; if (P.size() != k->anchors.size()) continue;
    for (size_t i = 0; i < P.size(); i++) if (Anchor* A = sc.anchor(k->anchors[i]); A && (A->pos - P[i]).lengthSq() > 1e-18) { A->pos = P[i]; moved.push_back(A->id); } }
  return moved;
}

}  // namespace hm::braid

namespace hm::braid {
// (checks) a short braid of a built-in baked set, as a user would model it: `segs` segments, each next the previous
// mirrored and moved on, a polygroup ("g") each, welded; hanging down (turned half round z — the front stays +z), a
// little turned round y, scaled and moved
bool writeCustomTestObj(int set, int segs, const QString& path, bool plain) {
  const bool paired = segs < 0; if (paired) segs = -2 * segs;   // (−n: n pairs, a polygroup per pair — each next pair a move)
  const int lv = std::clamp(set, 0, 1) * 100; const BakedSet& BS = bakedSet(lv); const TLevel& T = drpLevel(lv);
  const double a = 25 * 3.14159265358979 / 180, ca = std::cos(a), sa = std::sin(a), sc = 37;
  auto world = [&](Vec3 p) { if (plain) return p; p = Vec3(-p.x, -p.y, p.z);   // (plain: as the set has it — y up the braid, x across)
    p = Vec3(ca * p.x + sa * p.z, p.y, -sa * p.x + ca * p.z); return p * sc + Vec3(5, 120, -3); };
  std::vector<Vec3> V; std::map<std::array<long long, 3>, int> grid; QString out = "# HairHarpy check: a short braid, a polygroup per segment\n"; QStringList faces;
  for (int s = 0; s < segs; s++) { std::vector<int> map(T.m.p.size());
    for (size_t v = 0; v < T.m.p.size(); v++) { const Vec3& q = T.m.p[v]; const Vec3 p((s % 2) ? -q.x : q.x, q.y + BS.H * s, q.z);
      const std::array<long long, 3> k{std::llround(p.x * 1e4), std::llround(p.y * 1e4), std::llround(p.z * 1e4)}; auto f = grid.find(k);
      if (f != grid.end()) map[v] = f->second; else { map[v] = int(V.size()); grid[k] = map[v]; V.push_back(world(p)); } }
    if (!paired) faces << QString("g Segment_%1").arg(s + 1); else if (s % 2 == 0) faces << QString("g Pair_%1").arg(s / 2 + 1);
    for (auto& f : T.m.f) { const int n = fsize(f); QStringList c; for (int k = 0; k < n; k++) c << QString::number(map[size_t(f[size_t((s % 2) ? n - 1 - k : k)])] + 1); faces << "f " + c.join(' '); } }
  for (auto& p : V) out += QString("v %1 %2 %3\n").arg(p.x, 0, 'f', 6).arg(p.y, 0, 'f', 6).arg(p.z, 0, 'f', 6);
  out += faces.join('\n') + "\n";
  QFile f(path); if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false; f.write(out.toUtf8()); return true;
}
}  // namespace hm::braid
