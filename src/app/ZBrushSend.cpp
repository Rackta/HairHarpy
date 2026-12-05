// The bridge to ZBrush and back (ZBrushSend.h).
#include "app/ZBrushSend.h"
#include "app/GoZ.h"
#include "app/ImportMesh.h"
#include "app/ZBrushLink.h"
#include "io/Export.h"
#include "scene/Braid.h"
#include "scene/Convert.h"
#include "scene/HairState.h"
#include "scene/MeshMods.h"
#include "scene/Scene.h"
#include "scene/Symmetry.h"
#include "scene/Topo.h"
#include "scene/Tubes.h"
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hm::zb {

QString scope() { const QString s = QSettings().value("zbrush/scope", "vis").toString(); return s == "all" || s == "sel" ? s : QString("vis"); }
QString kind() { const QString k = QSettings().value("zbrush/kind", "both").toString(); return k == "mesh" || k == "hair" ? k : QString("both"); }
double hairDensity() { return std::clamp(QSettings().value("zbrush/hairDensity", 1.0).toDouble(), 0.05, 1.0); }
void setScope(const QString& s) { QSettings().setValue("zbrush/scope", s); }
void setKind(const QString& k) { QSettings().setValue("zbrush/kind", k); }
void setHairDensity(double d) { QSettings().setValue("zbrush/hairDensity", std::clamp(d, 0.05, 1.0)); }
bool mergeGroups() { return QSettings().value("zbrush/mergeGroups", true).toBool(); }
void setMergeGroups(bool on) { QSettings().setValue("zbrush/mergeGroups", on); }

namespace {

QString sessionPath() { return QDir(ZBrushLink::root()).filePath("zb_session.json"); }

// a name ZBrush's fields can take: Latin letters (Cyrillic spelled in them), digits, a few signs; the rest '_'
QString asciiName(const QString& in, const QString& fallback) {
  static const char* RU[] = {"a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p", "r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya"};
  QString out;
  for (QChar ch : in) {
    const ushort u = ch.unicode();
    if (u >= 0x0430 && u <= 0x044F) { out += RU[u - 0x0430]; continue; }
    if (u >= 0x0410 && u <= 0x042F) { QString s = RU[u - 0x0410]; if (!s.isEmpty()) s[0] = s[0].toUpper(); out += s; continue; }
    if (u == 0x0451) { out += "e"; continue; }
    if (u == 0x0401) { out += "E"; continue; }
    if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == ' ' || u == '_' || u == '-' || u == '.' || u == '(' || u == ')' || u == '&' || u == '+' || u == '#' || u == '!' || u == '\'')
      out += ch;
    else out += '_';
  }
  out = out.simplified();
  while (out.endsWith('.')) out.chop(1);
  return out.isEmpty() ? fallback : out;
}

QString num(double v) { return QString::number(v, 'g', 9); }

const Item* groupAbove(const Scene& sc, const Item& it) {
  for (int p = it.parent; p >= 0;) { const Item* g = sc.item(p); if (!g) return nullptr; if (g->type == ItemType::Group) return g; p = g->parent; }
  return nullptr;
}
bool underSelection(const Scene& sc, const Item& it, const std::set<int>& sel) {
  for (const Item* p = &it; p; p = p->parent >= 0 ? sc.item(p->parent) : nullptr) if (sel.count(p->id)) return true;
  return false;
}

// ---- the hair as one mesh ----
struct HairGroup { int lock = -1; bool mirror = false; int ax = -1; Vec3 c; QString name; };
struct HairOut {
  std::vector<Vec3> pos; std::vector<std::array<int, 3>> tri; std::vector<int> tg;
  std::vector<HairGroup> groups; std::map<int, std::vector<int>> lockCurves;   // (lock id → its walls' curves)
  int walls = 0;
};

// a point's place along a curve's samples (arc length at the nearest point) and how far it is from them
std::pair<double, double> onCurve(const CurveSampling& c, const Vec3& p) {
  double bd = 1e300, ba = 0;
  if (c.p.size() == 1) return {0, (c.p[0] - p).length()};
  for (size_t i = 0; i + 1 < c.p.size() && i + 1 < c.arc.size(); i++) {
    const Vec3 a = c.p[i], ab = c.p[i + 1] - a; const double L2 = ab.lengthSq();
    const double t = L2 > 0 ? std::clamp((p - a).dot(ab) / L2, 0.0, 1.0) : 0; const double d = (a + ab * t - p).lengthSq();
    if (d < bd) { bd = d; ba = c.arc[i] + (c.arc[i + 1] - c.arc[i]) * t; }
  }
  return {ba, std::sqrt(bd)};
}

// a curve's point at a place along it (arc length)
Vec3 curveAt(const CurveSampling& c, double s) {
  if (c.p.empty()) return {};
  if (s <= c.arc.front()) return c.p.front();
  if (s >= c.arc.back()) return c.p.back();
  const size_t i = size_t(std::upper_bound(c.arc.begin(), c.arc.end(), s) - c.arc.begin());
  const double a = c.arc[i - 1], b = c.arc[i]; return b > a ? c.p[i - 1] + (c.p[i] - c.p[i - 1]) * ((s - a) / (b - a)) : c.p[i];
}

// one lock's walls as ONE surface (29.11 — the author: "the surfaces are torn, not one lock: Inflate can't swell them";
// then: "the lock came torn"). The curves of a lock share anchors: two curves run on the same anchors for a stretch, a
// lock's curves meet at its tip, a branch goes on along another curve's anchors. So the points of a wall's edge are not
// the curve's own but the SEGMENT's: every stretch between two anchors gets its points once (by the step), and every
// curve that runs along that stretch — whatever its id — uses those same points; the anchors are points of their own.
// Walls on such curves then share their edges point for point, and where two curves of one wall run together the wall
// closes there by itself (its triangles there have a point twice — dropped). Between a wall's two edges (and its inner
// columns, a wall's own surface) the triangles zip by the place along.
QStringList* stitchLog = nullptr;   // (HM_ZBDBG: each lock's walls, step, the shared stretches)
std::vector<std::array<Vec3, 3>> stitchLock(const Scene& sc, const std::vector<std::pair<const Item*, const WallMesh*>>& ws, const CurveCache& cc, double density, double scale) {
  struct Col { std::vector<Vec3> p; std::vector<double> f; };
  struct GridInfo { const WallMesh* wm; size_t g; int c[2] = {-1, -1}; double s[2][2] = {{0, 0}, {0, 0}}; bool rev = false; std::vector<double> u, fs[2]; };
  std::vector<GridInfo> grids; std::vector<double> steps;
  const double tolOn = scale * 2e-3;
  for (auto& [s, wm] : ws) {
    size_t qi = 0;
    for (size_t g = 0; g < wm->grids.size(); g++) {
      const auto& G = wm->grids[g]; const size_t nq = size_t(std::max(0, G.R - 1) * std::max(0, G.M - 1));
      GridInfo gi; gi.wm = wm; gi.g = g; gi.rev = qi < wm->quads.size() && nq && wm->quads[qi][0] != G.start;
      qi += nq;
      if (G.R < 2 || G.M < 2) continue;
      auto P = [&](int r, int j) -> const Vec3& { return wm->pos[size_t(G.start + r * G.M + j)]; };
      std::vector<double> fr[2] = {std::vector<double>(size_t(G.R)), std::vector<double>(size_t(G.R))};
      for (int side = 0; side < 2; side++) {
        const int j = side ? G.M - 1 : 0; int best = -1; double bd = 1e300;
        for (int c : {s->a, s->b}) { auto f = cc.find(c); if (c < 0 || f == cc.end() || f->second.p.size() < 2) continue;
          double sum = 0, mx = 0; for (int r = 0; r < G.R; r++) { const double d = onCurve(f->second, P(r, j)).second; sum += d; mx = std::max(mx, d); }
          const double avg = sum / G.R; if (avg < tolOn && mx < 5 * tolOn && avg < bd) { bd = avg; best = c; } }
        auto& F = fr[side];
        if (best >= 0) {
          const auto& cs = cc.at(best); const double a0 = onCurve(cs, P(0, j)).first, a1 = onCurve(cs, P(G.R - 1, j)).first;
          if (std::abs(a1 - a0) > scale * 1e-6) {
            gi.c[side] = best; gi.s[side][0] = a0; gi.s[side][1] = a1;
            for (int r = 0; r < G.R; r++) F[size_t(r)] = std::clamp((onCurve(cs, P(r, j)).first - a0) / (a1 - a0), 0.0, 1.0);
            steps.push_back(std::abs(a1 - a0) / (G.R - 1));
            continue;
          }
        }
        double L = 0; F[0] = 0; for (int r = 1; r < G.R; r++) { L += (P(r, j) - P(r - 1, j)).length(); F[size_t(r)] = L; }
        for (auto& x : F) x = L > 0 ? x / L : 0;
        if (L > 0) steps.push_back(L / (G.R - 1));
      }
      gi.u.resize(size_t(G.R)); for (int r = 0; r < G.R; r++) gi.u[size_t(r)] = 0.5 * (fr[0][size_t(r)] + fr[1][size_t(r)]);
      for (int r = 1; r < G.R; r++) gi.u[size_t(r)] = std::max(gi.u[size_t(r)], gi.u[size_t(r - 1)]);   // (in order along)
      for (int sd = 0; sd < 2; sd++) { for (int r = 1; r < G.R; r++) fr[sd][size_t(r)] = std::max(fr[sd][size_t(r)], fr[sd][size_t(r - 1)]); gi.fs[sd] = fr[sd]; }
      grids.push_back(std::move(gi));
    }
  }
  if (grids.empty()) return {};
  std::sort(steps.begin(), steps.end());
  const double step = std::max(scale * 1e-5, (steps.empty() ? scale * 0.01 : steps[steps.size() / 2]) / std::clamp(density, 0.05, 1.0));

  // ---- each curve's points: its anchors, and between them the stretch's shared points ----
  struct Stretch { std::vector<Vec3> p; std::vector<double> f; };       // (inner points from the lower anchor id to the higher, f 0…1 that way)
  std::map<std::pair<int, int>, Stretch> stretches;
  std::map<int, std::vector<std::pair<double, Vec3>>> curvePts;          // curve → (place along it, point)
  auto pointsOf = [&](int cid) -> const std::vector<std::pair<double, Vec3>>& {
    auto f = curvePts.find(cid); if (f != curvePts.end()) return f->second;
    auto& out = curvePts[cid]; const CurveSampling& S = cc.at(cid); const Item* it = sc.item(cid);
    const int nA = it ? int(it->anchors.size()) : 0;
    const bool byAnchors = it && nA >= 2 && S.seg.size() == S.p.size() && !S.seg.empty() && S.seg.back() == nA - 2;
    if (!byAnchors) {                                                    // (a curve not on its anchors: its own points by the step)
      const double L = S.arc.back(); const int n = std::max(1, int(std::lround(L / step)));
      for (int m = 0; m <= n; m++) out.push_back({L * m / n, curveAt(S, L * m / n)});
      return out;
    }
    auto first = [&](int k) { for (size_t i = 0; i < S.seg.size(); i++) if (S.seg[i] >= k) return i; return S.p.size() - 1; };
    auto apos = [&](int k) { const Anchor* a = sc.anchor(it->anchors[size_t(k)]); return a ? a->pos : S.p[k == nA - 1 ? S.p.size() - 1 : first(k)]; };
    for (int k = 0; k + 1 < nA; k++) {
      const size_t i0 = first(k), i1 = k + 2 < nA ? first(k + 1) : S.p.size() - 1;
      const double r0 = S.arc[i0], r1 = S.arc[i1];
      out.push_back({r0, apos(k)});
      const int A = it->anchors[size_t(k)], B = it->anchors[size_t(k + 1)]; const bool fwd = A < B;
      auto key = std::make_pair(std::min(A, B), std::max(A, B));
      auto sf = stretches.find(key);
      if (sf == stretches.end()) {                                      // (the first curve along it gives the stretch its points)
        Stretch st; const int n = std::max(1, int(std::lround((r1 - r0) / step)));
        for (int m = 1; m < n; m++) { const double t = double(m) / n; st.p.push_back(curveAt(S, r0 + (r1 - r0) * (fwd ? t : 1 - t))); st.f.push_back(t); }
        if (!fwd) std::reverse(st.p.begin(), st.p.end());
        sf = stretches.emplace(key, std::move(st)).first;
      }
      const Stretch& st = sf->second; const size_t n = st.p.size();
      for (size_t m = 0; m < n; m++) { const size_t i = fwd ? m : n - 1 - m; const double t = fwd ? st.f[i] : 1 - st.f[i]; out.push_back({r0 + (r1 - r0) * t, st.p[i]}); }
    }
    out.push_back({S.arc.back(), apos(nA - 1)});
    // (each point's place along: where it lies on this curve — the samples' segment numbers are not always the anchors'
    // (a curve made of a path of others): counted by them, the places drifted by up to a tenth of the lock and the
    // strips zipped far-apart points into fans)
    for (auto& e : out) e.first = onCurve(S, e.second).first;
    std::stable_sort(out.begin(), out.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    if (stitchLog) { double mx = 0, ma = 0; for (auto& e : out) { const auto oc = onCurve(S, e.second); mx = std::max(mx, oc.second); ma = std::max(ma, std::abs(oc.first - e.first)); }
      if (mx > tolOn || ma > step) *stitchLog << QString("  curve %1 (%2): its shared points off it by %3, along by %4").arg(cid).arg(it->name).arg(mx / scale, 0, 'g', 3).arg(ma / scale, 0, 'g', 3); }
    return out;
  };

  std::vector<std::array<Vec3, 3>> out;
  for (const GridInfo& gi : grids) {
    const auto& G = gi.wm->grids[gi.g];
    auto P = [&](int r, int j) -> const Vec3& { return gi.wm->pos[size_t(G.start + r * G.M + j)]; };
    // (the wall's own surface at share t of its length, along column j)
    auto own = [&](int j, double t) {
      if (t <= 0) return P(0, j); if (t >= 1) return P(G.R - 1, j);
      size_t r = size_t(std::upper_bound(gi.u.begin(), gi.u.end(), t) - gi.u.begin()); if (r == 0) r = 1; if (r >= gi.u.size()) r = gi.u.size() - 1;
      const double ua = gi.u[r - 1], ub = gi.u[r], w = ub > ua ? std::clamp((t - ua) / (ub - ua), 0.0, 1.0) : 0.0;
      return P(int(r - 1), j) * (1 - w) + P(int(r), j) * w; };
    std::vector<Col> cols(size_t(G.M));
    for (int side = 0; side < 2; side++) {
      const int c = gi.c[side]; if (c < 0) continue;
      Col& C = cols[size_t(side ? G.M - 1 : 0)];
      const auto& pts = pointsOf(c); const double a0 = gi.s[side][0], a1 = gi.s[side][1], lo = std::min(a0, a1), hi = std::max(a0, a1), eps = 0.35 * step;
      std::vector<std::pair<double, Vec3>> pick;
      for (const auto& e : pts) if (e.first > lo + eps && e.first < hi - eps) pick.push_back(e);
      // (the ends: the curve's point there when one is that near — an anchor, mostly — else the wall's own end on it)
      auto endAt = [&](double x) { const std::pair<double, Vec3>* b = nullptr; for (const auto& e : pts) if (std::abs(e.first - x) <= eps && (!b || std::abs(e.first - x) < std::abs(b->first - x))) b = &e;
        return b ? *b : std::make_pair(x, curveAt(cc.at(c), x)); };
      pick.insert(pick.begin(), endAt(lo)); pick.push_back(endAt(hi));
      if (a1 < a0) std::reverse(pick.begin(), pick.end());
      // (a point's place: the wall's row through it — a row joins its two curves at shares of their own that differ where
      // one curve runs on and the other turns away; zipped by the rows, not by the shares, against fans)
      auto toU = [&](double f) { const auto& F = gi.fs[side]; const size_t r = size_t(std::upper_bound(F.begin(), F.end(), f) - F.begin());
        if (r == 0) return gi.u.front(); if (r >= F.size()) return gi.u.back();
        const double w = F[r] > F[r - 1] ? (f - F[r - 1]) / (F[r] - F[r - 1]) : 0; return gi.u[r - 1] + (gi.u[r] - gi.u[r - 1]) * w; };
      for (const auto& e : pick) { C.p.push_back(e.second); C.f.push_back(toU(std::clamp((e.first - a0) / (a1 - a0), 0.0, 1.0))); }
    }
    const int nL = cols[0].p.empty() ? -1 : int(cols[0].p.size()), nR = cols[size_t(G.M - 1)].p.empty() ? -1 : int(cols[size_t(G.M - 1)].p.size());
    if (stitchLog) { QString fl, fr2; for (double x : cols[0].f) fl += QString::number(x, 'f', 2) + " "; for (double x : cols[size_t(G.M - 1)].f) fr2 += QString::number(x, 'f', 2) + " ";
      *stitchLog << QString("  wall %1 grid %2 R %3 M %4 curves %5 %6 arcs %7..%8 / %9..%10: L %11 [%12] R %13 [%14]").arg(gi.wm->surfaceId).arg(gi.g).arg(G.R).arg(G.M).arg(gi.c[0]).arg(gi.c[1])
        .arg(gi.s[0][0] / scale, 0, 'f', 3).arg(gi.s[0][1] / scale, 0, 'f', 3).arg(gi.s[1][0] / scale, 0, 'f', 3).arg(gi.s[1][1] / scale, 0, 'f', 3).arg(nL).arg(fl).arg(nR).arg(fr2); }
    const int dflt = std::max(2, int(std::lround(std::max(nL, nR) > 0 ? std::max(nL, nR) : (G.R - 1) * 1.0)));
    for (int j = 0; j < G.M; j++) {
      Col& C = cols[size_t(j)]; if (!C.p.empty()) continue;
      const double sj = G.M > 1 ? double(j) / (G.M - 1) : 0;
      const int n = std::max(2, nL > 0 && nR > 0 ? int(std::lround(nL + (nR - nL) * sj)) : dflt);
      for (int m = 0; m < n; m++) { const double t = double(m) / (n - 1); C.p.push_back(own(j, t)); C.f.push_back(t); }
    }
    // (column j zipped to j + 1, as the quad (L_k, R_k, R_k+1, L_k+1) — the wall's winding; a point both columns have
    // — two curves on one anchor, one stretch — closes the strip there)
    for (int j = 0; j + 1 < G.M; j++) {
      const Col &Lc = cols[size_t(j)], &Rc = cols[size_t(j + 1)];
      size_t i = 0, k = 0;
      auto put = [&](const Vec3& a, const Vec3& b, const Vec3& c) { if (a == b || b == c || a == c) return; std::array<Vec3, 3> t{a, b, c}; if (gi.rev) std::swap(t[1], t[2]); out.push_back(t); };
      while (i + 1 < Lc.p.size() || k + 1 < Rc.p.size()) {
        if (i + 1 < Lc.p.size() && k + 1 < Rc.p.size() && Lc.p[i + 1] == Rc.p[k + 1]) { put(Lc.p[i], Rc.p[k], Lc.p[i + 1]); i++; k++; continue; }
        // (the shorter diagonal — so two walls over one strip cut it alike and their triangles are the same ones; by the
        // place along when the counts drift apart, against fans)
        bool moveR = i + 1 >= Lc.p.size();
        if (!moveR && k + 1 < Rc.p.size()) {
          const double dR = (Rc.p[k + 1] - Lc.p[i]).lengthSq(), dL = (Lc.p[i + 1] - Rc.p[k]).lengthSq();
          const double lag = Rc.f[k + 1] - Lc.f[i + 1];
          moveR = std::abs(lag) > 0.08 ? lag < 0 : dR != dL ? dR < dL : Rc.f[k + 1] <= Lc.f[i + 1];
        }
        if (moveR) { put(Lc.p[i], Rc.p[k], Rc.p[k + 1]); k++; } else { put(Lc.p[i], Rc.p[k], Lc.p[i + 1]); i++; }
      }
    }
  }
  if (stitchLog) *stitchLog << QString("  walls' grids %1, step %2, stretches %3, triangles %4").arg(grids.size()).arg(step / scale, 0, 'g', 3).arg(stretches.size()).arg(out.size());
  return out;
}

// a lock's triangles all facing one way, outward (29.11 — the author: "some hair surfaces come with inverted normals:
// with Double off their back faces aren't drawn, and the brushes work wrongly"). Each wall kept its own winding, and a
// wall and its neighbour on one curve could face opposite ways. So: a triangle turned to match its neighbour across
// every edge two triangles share (a fork's edge of three or more is not followed), and each piece so joined turned as a
// whole to face away from its own middle (a tube, a folded sheet) — a flat one, away from the head
void orientLock(std::vector<std::array<int, 3>>& T, const std::vector<Vec3>& P, const Vec3& headC) {
  const size_t n = T.size(); if (!n) return;
  std::map<std::pair<int, int>, std::vector<int>> edges;
  for (size_t t = 0; t < n; t++) for (int k = 0; k < 3; k++) { const int a = T[t][size_t(k)], b = T[t][size_t((k + 1) % 3)]; edges[{std::min(a, b), std::max(a, b)}].push_back(int(t)); }
  auto dirOf = [&](int t, int a, int b) { for (int k = 0; k < 3; k++) if (T[size_t(t)][size_t(k)] == a && T[size_t(t)][size_t((k + 1) % 3)] == b) return 1; return -1; };   // (+1: a→b in its winding)
  std::vector<int> comp(n, -1); int nc = 0;
  for (size_t s0 = 0; s0 < n; s0++) {
    if (comp[s0] >= 0) continue;
    std::vector<int> stack{int(s0)}; comp[s0] = nc; std::vector<int> members;
    while (!stack.empty()) {
      const int t = stack.back(); stack.pop_back(); members.push_back(t);
      for (int k = 0; k < 3; k++) {
        const int a = T[size_t(t)][size_t(k)], b = T[size_t(t)][size_t((k + 1) % 3)];
        const auto& es = edges[{std::min(a, b), std::max(a, b)}]; if (es.size() != 2) continue;
        const int u = es[0] == t ? es[1] : es[0]; if (comp[size_t(u)] >= 0) continue;
        if (dirOf(u, a, b) == 1) std::swap(T[size_t(u)][1], T[size_t(u)][2]);   // (a neighbour runs the shared edge the other way)
        comp[size_t(u)] = nc; stack.push_back(u);
      }
    }
    // (the piece: outward from its own middle, else from the head)
    Vec3 mid; double A = 0; std::vector<Vec3> nrm(members.size()), cen(members.size());
    for (size_t i = 0; i < members.size(); i++) { const auto& t = T[size_t(members[i])]; const Vec3 &a = P[size_t(t[0])], &b = P[size_t(t[1])], &c = P[size_t(t[2])];
      nrm[i] = (b - a).cross(c - a) * 0.5; cen[i] = (a + b + c) * (1.0 / 3); const double ar = nrm[i].length(); mid = mid + cen[i] * ar; A += ar; }
    if (A <= 0) { nc++; continue; }
    mid = mid * (1 / A);
    // (first: a ray from the piece along its normals — out of a closed lock it crosses the lock's surface an even number
    // of times, into it an odd one; a piece the forks cut off from the rest is judged so by the whole lock round it)
    int even = 0, odd = 0;
    { const size_t step = std::max<size_t>(1, members.size() / 25);
      for (size_t i = 0; i < members.size(); i += step) {
        const double L = nrm[i].length(); if (L <= 0) continue; const Vec3 d = nrm[i] * (1 / L);
        const Vec3 o = cen[i] + d * 1e-9; int hitsN = 0;
        for (size_t t = 0; t < n; t++) {
          if (int(t) == members[i]) continue;
          const Vec3 &a = P[size_t(T[t][0])], &b = P[size_t(T[t][1])], &c = P[size_t(T[t][2])];
          const Vec3 e1 = b - a, e2 = c - a, pv = d.cross(e2); const double det = e1.dot(pv); if (std::abs(det) < 1e-30) continue;
          const double inv = 1 / det; const Vec3 tv = o - a; const double u = tv.dot(pv) * inv; if (u < 0 || u > 1) continue;
          const Vec3 qv = tv.cross(e1); const double w = d.dot(qv) * inv; if (w < 0 || u + w > 1) continue;
          if (e2.dot(qv) * inv > 1e-12) hitsN++;
        }
        (hitsN % 2 ? odd : even)++;
      } }
    double v = 0, vAbs = 0, h = 0;
    for (size_t i = 0; i < members.size(); i++) { const double d = nrm[i].dot(cen[i] - mid); v += d; vAbs += std::abs(d); h += nrm[i].dot(cen[i] - headC); }
    const bool flip = odd > even * 1.5 + 1 ? true : even > odd * 1.5 + 1 ? false : std::abs(v) > 0.2 * vAbs ? v < 0 : h < 0;
    if (flip) for (int t : members) std::swap(T[size_t(t)][1], T[size_t(t)][2]);
    nc++;
  }
}

// the braids and the profile modifiers (29.11 — the author: "they go to ZBrush as well, keeping their shape; edited
// there, nothing comes back — they come for the look, and the way back ignores them"): each built as the viewport builds
// it (a modifier's rings of its profile, a braid's strands or its segments), one SubTool, a polygroup each, facing out
PolyMesh viewOnly(Viewport* vp, const Scene& sc, const QString& scp, const std::set<int>& sel) {
  PolyMesh out; const Vec3 cen = vp->camera().sceneCenter; const CurveCache& cc = vp->hair().curves;
  std::vector<const Item*> owners;
  for (auto& [id, it] : sc.items) if (it.type == ItemType::Tube || it.type == ItemType::Braid) {
    if (scp == "vis" && !sc.isVisible(it)) continue;
    if (scp == "sel" && !underSelection(sc, it, sel)) continue;
    owners.push_back(&it);
  }
  std::sort(owners.begin(), owners.end(), [](auto* a, auto* b) { return a->order < b->order; });
  for (const Item* it : owners) {
    PolyMesh m;
    auto rings = [&](const std::vector<Vec3>& pos, int n, int NR) {   // (rings of n points, NR of them, closed round)
      if (n < 3 || NR < 2) return; const int off = int(m.pos.size()); m.pos.insert(m.pos.end(), pos.begin(), pos.end());
      for (int i = 0; i + 1 < NR; i++) for (int j = 0; j < n; j++) { const int j1 = (j + 1) % n; int q[4] = {off + i * n + j, off + i * n + j1, off + (i + 1) * n + j1, off + (i + 1) * n + j}; m.addFace(q, 4); } };
    if (it->type == ItemType::Tube) { if (auto t = tube::buildTube(sc, cc, *it, cen)) rings(t->pos, t->n, t->NR); }
    else if (braid::segMode(*it)) { if (auto S = braid::buildSegments(sc, cc, *it, cen)) { const int off = int(m.pos.size()); m.pos.insert(m.pos.end(), S->mesh.pos.begin(), S->mesh.pos.end());
        for (int f = 0; f < S->mesh.faceCount(); f++) { std::vector<int> v; for (int q = S->mesh.faceStart[size_t(f)]; q < S->mesh.faceStart[size_t(f) + 1]; q++) v.push_back(S->mesh.faceVerts[size_t(q)] + off); m.addFace(v.data(), int(v.size())); } } }
    else if (auto B = braid::build(sc, cc, *it, cen)) for (auto& st : B->strands) { std::vector<Vec3> P; for (auto& R : st.rings) P.insert(P.end(), R.begin(), R.end()); if (!st.rings.empty()) rings(P, int(st.rings[0].size()), int(st.rings.size())); }
    if (m.faceCount() == 0) continue;
    // (facing out: the whole piece turned when its normals point at its middle)
    Vec3 mid; for (auto& p : m.pos) mid = mid + p; mid = mid * (1.0 / double(m.pos.size()));
    double v = 0;
    for (int f = 0; f < m.faceCount(); f++) { const int s0 = m.faceStart[size_t(f)], e = m.faceStart[size_t(f) + 1]; const Vec3& a = m.pos[size_t(m.faceVerts[size_t(s0)])];
      for (int q = s0 + 1; q + 1 < e; q++) { const Vec3 &b = m.pos[size_t(m.faceVerts[size_t(q)])], &c = m.pos[size_t(m.faceVerts[size_t(q + 1)])]; v += (b - a).cross(c - a).dot((a + b + c) * (1.0 / 3) - mid); } }
    if (v < 0) for (int f = 0; f < m.faceCount(); f++) std::reverse(m.faceVerts.begin() + m.faceStart[size_t(f)], m.faceVerts.begin() + m.faceStart[size_t(f) + 1]);
    const int off = int(out.pos.size()), g = int(out.groupNames.size()); out.groupNames.push_back(asciiName(it->name, "Braid"));
    out.pos.insert(out.pos.end(), m.pos.begin(), m.pos.end());
    for (int f = 0; f < m.faceCount(); f++) { std::vector<int> fv; for (int q = m.faceStart[size_t(f)]; q < m.faceStart[size_t(f) + 1]; q++) fv.push_back(m.faceVerts[size_t(q)] + off); out.addFace(fv.data(), int(fv.size())); out.faceGroup.push_back(g); }
  }
  return out;
}

HairOut buildHair(Viewport* vp, const Scene& sc, const QString& scp, const std::set<int>& sel, double density) {
  HairOut H;
  const auto& walls = vp->hair().walls;
  const double scale = std::max(1e-9, sceneScale(sc)), q = scale * 1e-6;
  const Vec3 headC = vp->camera().sceneCenter;
  // the walls by lock (the group they stand in; none — one lock "Hair")
  std::map<int, std::vector<const Item*>> byLock; std::vector<int> lockOrder;
  std::vector<const Item*> surfs; for (auto& [id, it] : sc.items) if (it.type == ItemType::Surface && walls.count(id)) surfs.push_back(&it);
  std::sort(surfs.begin(), surfs.end(), [](auto* a, auto* b) { return a->order < b->order; });
  for (const Item* s : surfs) {
    if (scp == "vis" && !sc.isVisible(*s)) continue;
    if (scp == "sel" && !underSelection(sc, *s, sel)) continue;
    const Item* g = groupAbove(sc, *s); const int L = g ? g->id : -1;
    if (!byLock.count(L)) lockOrder.push_back(L);
    byLock[L].push_back(s);
  }
  PolyMesh pm; std::set<QString> used;
  auto uniq = [&](QString n) { QString b = n; int k = 2; while (used.count(n.toLower())) n = QString("%1 %2").arg(b).arg(k++); used.insert(n.toLower()); return n; };
  for (int L : lockOrder) {
    const Item* lg = L >= 0 ? sc.item(L) : nullptr;
    const QString lname = uniq(asciiName(lg ? lg->name : QString("Hair"), "Lock"));
    auto& curves = H.lockCurves[L];
    for (int half = 0; half < 2; half++) {
      // (the lock's own walls — then, a symmetric lock, its mirrored copy: a polygroup of its own)
      int ax = -1; Vec3 cen;
      if (half) { const Item* s0 = byLock[L].front(); ax = sym::symAxis(sc, *s0); if (ax < 0) break; cen = sym::symCenter(sc, *s0, headC); }
      const int gi = int(H.groups.size());
      H.groups.push_back({L, half == 1, ax, cen, half ? uniq(lname + " mirror") : lname});
      pm.groupNames.push_back(H.groups.back().name);
      std::unordered_map<std::string, int> cell;
      auto vid = [&](Vec3 p) {
        if (half) p = sym::mirrorPt(p, ax, cen);
        long long x = std::llround(p.x / q), y = std::llround(p.y / q), z = std::llround(p.z / q);
        std::string k(reinterpret_cast<const char*>(&x), 8); k.append(reinterpret_cast<const char*>(&y), 8); k.append(reinterpret_cast<const char*>(&z), 8);
        auto it = cell.find(k); if (it != cell.end()) return it->second;
        const int id = int(pm.pos.size()); pm.pos.push_back(p); cell.emplace(std::move(k), id); return id;
      };
      std::vector<std::pair<const Item*, const WallMesh*>> ws; std::set<std::array<int, 3>> seen;
      for (const Item* s : byLock[L]) {
        if (half && sym::symAxis(sc, *s) < 0) continue;
        ws.push_back({s, &walls.at(s->id)});
        if (!half) { H.walls++; for (int c : {s->a, s->b}) if (c >= 0 && std::find(curves.begin(), curves.end(), c) == curves.end()) curves.push_back(c); }
      }
      QStringList slog; if (!half && qEnvironmentVariableIsSet("HM_ZBDBG")) { stitchLog = &slog; slog << "lock " + lname; }
      const auto lockTris = stitchLock(sc, ws, vp->hair().curves, density, scale);
      if (stitchLog) { stitchLog = nullptr; QFile f(QDir(ZBrushLink::root()).filePath("zb_stitch.txt")); if (f.open(QIODevice::Append | QIODevice::Text)) f.write((slog.join(QChar(10)) + QChar(10)).toUtf8()); }
      std::vector<std::array<int, 3>> lockT;
      for (const auto& T : lockTris) {
        int v[3] = {vid(T[0]), vid(T[1]), vid(T[2])};
        if (half) std::swap(v[1], v[2]);                              // (mirrored: the winding turned)
        if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue;
        { std::array<int, 3> k{v[0], v[1], v[2]}; std::sort(k.begin(), k.end()); if (!seen.insert(k).second) continue; }   // (two walls over one stretch — the same triangle twice: one layer)
        const Vec3 &A = pm.pos[size_t(v[0])], &B = pm.pos[size_t(v[1])], &C = pm.pos[size_t(v[2])];
        if ((B - A).cross(C - A).lengthSq() < q * q * 1e-6) continue;
        lockT.push_back({v[0], v[1], v[2]});
      }
      orientLock(lockT, pm.pos, half ? sym::mirrorPt(headC, ax, cen) : headC);
      for (auto& t : lockT) { pm.addFace(t.data(), 3); pm.faceGroup.push_back(gi); }
    }
  }
  if (pm.faceCount() == 0) return H;
  H.pos = pm.pos;
  for (int f = 0; f < pm.faceCount(); f++) { const int st = pm.faceStart[size_t(f)]; H.tri.push_back({pm.faceVerts[size_t(st)], pm.faceVerts[size_t(st + 1)], pm.faceVerts[size_t(st + 2)]}); H.tg.push_back(pm.faceGroup[size_t(f)]); }
  // (only the vertices the triangles use, in the order they first use them — ZBrush keeps every point of the file, the
  // order is what the shape is read back by)
  std::vector<int> re(H.pos.size(), -1); std::vector<Vec3> P;
  for (auto& t : H.tri) for (int& v : t) { if (re[size_t(v)] < 0) { re[size_t(v)] = int(P.size()); P.push_back(H.pos[size_t(v)]); } v = re[size_t(v)]; }
  H.pos = std::move(P);
  return H;
}

QByteArray hairObj(const HairOut& H, double k) {
  QByteArray o; o.reserve(int(H.pos.size() * 40 + H.tri.size() * 30));
  o += "# HairHarpy -> ZBrush: the hair, a polygroup per lock\no Hair\n";
  for (const Vec3& p : H.pos) o += "v " + num(p.x * k).toLatin1() + " " + num(p.y * k).toLatin1() + " " + num(p.z * k).toLatin1() + "\n";
  std::vector<int> order(H.tri.size()); for (size_t i = 0; i < order.size(); i++) order[i] = int(i);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return H.tg[size_t(a)] < H.tg[size_t(b)]; });
  int g = -1;
  for (int t : order) {
    if (H.tg[size_t(t)] != g) { g = H.tg[size_t(t)]; QString n = H.groups[size_t(g)].name; n.replace(' ', '_'); o += "g " + n.toUtf8() + "\n"; }
    const auto& T = H.tri[size_t(t)]; o += "f " + QByteArray::number(T[0] + 1) + " " + QByteArray::number(T[1] + 1) + " " + QByteArray::number(T[2] + 1) + "\n";
  }
  return o;
}

// a mesh as ZBrush takes it without asking or mending (29.11 — the author: "check the mesh in HairHarpy before sending,
// so ZBrush doesn't change it by itself"): polygons of more than 4 corners split into triangles (a fan from the first
// corner — ZBrush stops the import with a question on them), a polygon naming one point twice without the double (fewer
// than 3 left — none), the same polygon twice once, and the points no polygon uses left out (ZBrush asks to remove those).
// keep: the source's index of each point written, in order (the way back reads the points by it)
PolyMesh forZBrush(const PolyMesh& m, std::vector<int>& keep) {
  PolyMesh o; o.groupNames = m.groupNames; o.matNames = m.matNames; o.flipY = m.flipY; o.uvSetNames = m.uvSetNames;
  const size_t nc = m.faceVerts.size(); const int nf = m.faceCount();
  const bool uv = nc && m.cornerUV.size() == nc, fg = int(m.faceGroup.size()) == nf, fm = int(m.faceMat.size()) == nf;
  const bool fs = !m.uvSetNames.empty() && int(m.faceSets.size()) == nf, fl = int(m.faceLive.size()) == nf;
  std::vector<int> re(m.pos.size(), -1); keep.clear();
  std::set<std::vector<int>> seen;
  auto put = [&](const std::vector<int>& ks, int f) {
    std::vector<int> key; for (int k : ks) key.push_back(m.faceVerts[size_t(k)]); std::sort(key.begin(), key.end());
    if (!seen.insert(key).second) return;                    // (the same polygon twice)
    std::vector<int> v;
    for (int k : ks) { int& r = re[size_t(m.faceVerts[size_t(k)])]; if (r < 0) { r = int(keep.size()); keep.push_back(m.faceVerts[size_t(k)]); } v.push_back(r); if (uv) o.cornerUV.push_back(m.cornerUV[size_t(k)]); }
    o.addFace(v.data(), int(v.size()));
    if (fg) o.faceGroup.push_back(m.faceGroup[size_t(f)]); if (fm) o.faceMat.push_back(m.faceMat[size_t(f)]);
    if (fs) o.faceSets.push_back(m.faceSets[size_t(f)]); if (fs && fl) o.faceLive.push_back(m.faceLive[size_t(f)]);
  };
  for (int f = 0; f < nf; f++) {
    std::vector<int> ks; for (int k = m.faceStart[size_t(f)]; k < m.faceStart[size_t(f) + 1]; k++) if (ks.empty() || m.faceVerts[size_t(k)] != m.faceVerts[size_t(ks.back())]) ks.push_back(k);
    while (ks.size() > 1 && m.faceVerts[size_t(ks.back())] == m.faceVerts[size_t(ks.front())]) ks.pop_back();
    { std::set<int> u; for (int k : ks) u.insert(m.faceVerts[size_t(k)]); if (u.size() != ks.size()) continue; }   // (a point twice, not side by side: no polygon)
    if (ks.size() < 3) continue;
    if (ks.size() <= 4) { put(ks, f); continue; }
    for (size_t k = 1; k + 1 < ks.size(); k++) put({ks[0], ks[k], ks[k + 1]}, f);
  }
  for (int i : keep) o.pos.push_back(m.pos[size_t(i)]);
  if (m.vcol.size() == m.pos.size()) for (int i : keep) o.vcol.push_back(m.vcol[size_t(i)]);
  return o;
}

// meshes as ONE SubTool (29.11 — the author: "the body's polygroups were torn into meshes"): the parts one after
// another, each its own polygroup (one with polygroups of its own: <part>_<group>); UVs and materials go along
struct Part { const Item* it; std::vector<int> keep; };
PolyMesh mergeParts(const std::vector<Part>& parts, const std::vector<PolyMesh>& clean) {
  PolyMesh o; bool allUV = true; for (auto& c : clean) if (c.cornerUV.size() != c.faceVerts.size()) allUV = false;
  bool allCol = true; for (auto& c : clean) if (c.vcol.size() != c.pos.size()) allCol = false;
  for (size_t i = 0; i < parts.size(); i++) {
    const PolyMesh& c = clean[i]; const int off = int(o.pos.size()); const QString pn = parts[i].it->name;
    o.pos.insert(o.pos.end(), c.pos.begin(), c.pos.end());
    if (allCol) o.vcol.insert(o.vcol.end(), c.vcol.begin(), c.vcol.end());
    const bool own = c.groupNames.size() > 1 && int(c.faceGroup.size()) == c.faceCount();
    const int g0 = int(o.groupNames.size());
    if (own) for (auto& g : c.groupNames) o.groupNames.push_back(pn + "_" + g); else o.groupNames.push_back(pn);
    const int m0 = int(o.matNames.size()); o.matNames.insert(o.matNames.end(), c.matNames.begin(), c.matNames.end());
    for (int f = 0; f < c.faceCount(); f++) {
      std::vector<int> v; for (int k = c.faceStart[size_t(f)]; k < c.faceStart[size_t(f) + 1]; k++) { v.push_back(c.faceVerts[size_t(k)] + off); if (allUV) o.cornerUV.push_back(c.cornerUV[size_t(k)]); }
      o.addFace(v.data(), int(v.size()));
      o.faceGroup.push_back(own ? g0 + std::clamp(c.faceGroup[size_t(f)], 0, int(c.groupNames.size()) - 1) : g0);
      o.faceMat.push_back(size_t(f) < c.faceMat.size() ? m0 + c.faceMat[size_t(f)] : 0);
    }
  }
  if (o.matNames.empty()) o.faceMat.clear();
  return o;
}

// an OBJ's points scaled (what came back from ZBrush, in its units — into the scene's: added as a new mesh)
bool scaledObj(const QString& src, const QString& dst, double f) {
  QFile in(src); if (!in.open(QIODevice::ReadOnly)) return false; QByteArray out; out.reserve(int(in.size()));
  for (const QByteArray& l : in.readAll().split('\x0a')) {
    if (l.startsWith("v ")) { const QList<QByteArray> w = l.simplified().split(' ');
      if (w.size() >= 4) { out += "v " + QByteArray::number(w[1].toDouble() * f, 'g', 9) + " " + QByteArray::number(w[2].toDouble() * f, 'g', 9) + " " + QByteArray::number(w[3].toDouble() * f, 'g', 9);
        for (int k = 4; k < w.size(); k++) out += " " + w[k]; out += '\x0a'; continue; } }
    out += l; out += '\x0a';
  }
  QSaveFile o(dst); if (!o.open(QIODevice::WriteOnly)) return false; o.write(out); return o.commit();
}

// the scale things go to ZBrush at: a power of ten that brings the whole scene (all of it — the same for every send of
// this project, so the SubTools of one send and the next fit together) near ZBrush's own size of 2 units (its brushes,
// DynaMesh and the like are tuned to that); ZBrush's Export Scale gets 1 / this, so its own exports are in the scene's units
double zbUnits(const Scene& sc, Viewport* vp) {
  Box3 b;
  for (auto& [id, it] : sc.items) if (it.poly) for (auto& p : it.poly->pos) b.expand(p);
  for (auto& [id, wm] : vp->hair().walls) for (auto& p : wm.pos) b.expand(p);
  for (auto& [id, a] : sc.anchors) b.expand(a.pos);
  const Vec3 s = b.size(); const double L = std::max({s.x, s.y, s.z});
  if (!(L > 0) || !std::isfinite(L)) return 1;
  return std::pow(10.0, std::round(std::log10(2.0 / L)));
}

bool writeBytes(const QString& path, const QByteArray& data) {
  QSaveFile f(path); if (!f.open(QIODevice::WriteOnly)) return false; f.write(data); return f.commit();
}

// ---- ZBrush running, its plugin, starting it ----
bool sameExe(const QString& a, const QString& b) {
  return !a.isEmpty() && QDir::cleanPath(QDir::fromNativeSeparators(a)).compare(QDir::cleanPath(QDir::fromNativeSeparators(b)), Qt::CaseInsensitive) == 0; }
// the one picked in Bridge → ZBrush ('' — none, or gone)
QString chosenExe() { const QString s = QSettings().value("zbrush/exe").toString(); return !s.isEmpty() && QFile::exists(s) ? QDir::fromNativeSeparators(s) : QString(); }
// GoZ's own (GoZBrush/GoZ_Config.txt: PATH = "…\ZBrush.exe" — the ZBrush that ran last)
QString gozExe() {
  QFile g("C:/Users/Public/Pixologic/GoZBrush/GoZ_Config.txt");
  if (g.open(QIODevice::ReadOnly)) for (const QString& l : QString::fromLocal8Bit(g.readAll()).split('\n')) { const QString t = l.trimmed();
    if (t.startsWith("PATH", Qt::CaseInsensitive)) { int a = t.indexOf('"'), b = t.lastIndexOf('"'); if (a >= 0 && b > a) { const QString p = t.mid(a + 1, b - a - 1); if (QFile::exists(p)) return QDir::fromNativeSeparators(p); } } }
  return {};
}
// every ZBrush in the usual places (X:\, X:\Program Files\, X:\Program Files\Maxon\, X:\Program Files\Pixologic\ — *ZBrush*)
QStringList foundExes() {
  QStringList found;
  for (const QFileInfo& drv : QDir::drives()) for (const QString& base : {drv.absolutePath(), drv.absolutePath() + "Program Files/", drv.absolutePath() + "Program Files/Maxon/", drv.absolutePath() + "Program Files/Pixologic/"}) {
    QDir d(base); for (const QString& n : d.entryList({"*ZBrush*"}, QDir::Dirs | QDir::NoDotAndDotDot)) { const QString e = d.filePath(n + "/ZBrush.exe"); if (QFile::exists(e)) found << e; } }
  return found;
}
#ifdef _WIN32
QString exeOfPid(DWORD pid) {
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) return {};
  wchar_t buf[1024]; DWORD n = 1024; QString r; if (QueryFullProcessImageNameW(p, 0, buf, &n)) r = QString::fromWCharArray(buf, int(n));
  CloseHandle(p); return r;
}
// a ZBrush window — of that ZBrush.exe when one is named (05.12: several versions side by side), else any
HWND zbWindow(DWORD* pidOut, const QString& exe = {}) {
  struct Ctx { std::vector<HWND> hs; } c;
  EnumWindows([](HWND h, LPARAM l) -> BOOL {
    wchar_t cls[64]; if (!GetClassNameW(h, cls, 64) || wcscmp(cls, L"ZBrush") != 0 || !IsWindowVisible(h)) return TRUE;
    reinterpret_cast<Ctx*>(l)->hs.push_back(h); return TRUE; }, reinterpret_cast<LPARAM>(&c));
  for (HWND h : c.hs) {
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (!exe.isEmpty() && !sameExe(exeOfPid(pid), exe)) continue;
    if (pidOut) *pidOut = pid;
    return h;
  }
  return nullptr;
}
#endif

QString pluginFile() { return QDir(ZBrushLink::pluginDir()).filePath("hairharpy_zbrush.py"); }

// the plugin in its folder as this version has it (written again when it differs — a newer HairHarpy's)
bool pluginCurrent() {
  QFile src(":/bridge/hairharpy_zbrush.py"); if (!src.open(QIODevice::ReadOnly)) return false; const QByteArray want = src.readAll();
  QFile cur(pluginFile()); if (cur.open(QIODevice::ReadOnly) && cur.readAll() == want) return true;
  ZBrushLink* zl = ZBrushLink::get(); if (!zl) return false;
  return !zl->installPlugin().startsWith('!');
}

// ZBrush brought forward — started, when it is not running (the plugin run as its start script: it watches for the job
// from the start, ZBRUSH_PLUGIN_PATH or not); one running without this plugin (installed after it started) given it:
// ZBrush.exe with a ZScript file passes it to the running ZBrush, the ZScript runs the plugin
QString bringZBrush() {
  if (qEnvironmentVariableIsSet("HM_ZBNOLAUNCH")) return " (checks: ZBrush left alone)";   // (test runs: no ZBrush started or loaded)
#ifdef _WIN32
  DWORD pid = 0; HWND h = zbWindow(&pid, chosenExe());   // (the version picked: its window — another version running is left alone)
  if (h) {
    const QString alive = QDir(ZBrushLink::root()).filePath(QString("zbrush_plugin_%1.alive").arg(pid));
    QString note;
    // (no plugin in it, or an older one — a newer HairHarpy's: this one loaded into it)
    QByteArray want; { QFile src(":/bridge/hairharpy_zbrush.py"); if (src.open(QIODevice::ReadOnly)) { const QByteArray all = src.readAll(); const int i = all.indexOf(QByteArray(1, '\x0a') + "VERSION = "); if (i >= 0) want = all.mid(i + 11, all.indexOf('\x0a', i + 1) - i - 11).trimmed(); } }
    QByteArray have; { QFile a(alive); if (a.open(QIODevice::ReadOnly)) have = a.readAll().trimmed(); }
    if (have.isEmpty() || (!want.isEmpty() && have != want)) {
      const QString exe = exeOfPid(pid);
      const QString zs = QDir(ZBrushLink::root()).filePath("load_plugin.txt");
      QFile::remove(QDir(ZBrushLink::root()).filePath("load_plugin.zsc"));
      writeBytes(zs, "[Python,\"import os;p=os.getenv('LOCALAPPDATA')+'/HairHarpy/ZBrush/plugin/hairharpy_zbrush.py';exec(open(p).read())\"]\n");
      if (!exe.isEmpty()) QProcess::startDetached(exe, {QDir::toNativeSeparators(zs)}, QFileInfo(exe).absolutePath());
      note = QObject::tr(" (the plugin loaded into it)");
    }
    if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
    SetForegroundWindow(h);
    return note;
  }
  const QString exe = zbrushExe();
  if (exe.isEmpty()) return "!" + QObject::tr("ZBrush is not running and its ZBrush.exe was not found — set it in Bridge → ZBrush");
  if (!QProcess::startDetached(exe, {"-script", QDir::toNativeSeparators(pluginFile())}, QFileInfo(exe).absolutePath())) return "!" + QObject::tr("Could not start %1").arg(QDir::toNativeSeparators(exe));
  return QObject::tr(" (ZBrush starting — the objects come in once it is up)");
#else
  return {};
#endif
}

// ---- back: an OBJ's points in the file's order ----
std::vector<Vec3> objPoints(const QString& path) {
  std::vector<Vec3> out; QFile f(path); if (!f.open(QIODevice::ReadOnly)) return out;
  const QByteArray all = f.readAll(); const char* p = all.constData(); const char* e = p + all.size();
  while (p < e) {
    const char* le = static_cast<const char*>(memchr(p, '\n', size_t(e - p))); if (!le) le = e;
    if (le - p > 2 && p[0] == 'v' && (p[1] == ' ' || p[1] == '\t')) {
      double v[3] = {0, 0, 0}; const char* q = p + 2;
      for (int k = 0; k < 3; k++) { while (q < le && (*q == ' ' || *q == '\t')) q++; char* end = nullptr; v[k] = std::strtod(q, &end); q = end && end > q ? end : le; }
      out.push_back({v[0], v[1], v[2]});
    }
    p = le + 1;
  }
  return out;
}

// the nearest point of a triangle (Ericson, Real-Time Collision Detection 5.1.5): its weights on a, b, c
Vec3 closestOnTri(const Vec3& p, const Vec3& a, const Vec3& b, const Vec3& c, double w[3]) {
  const Vec3 ab = b - a, ac = c - a, ap = p - a;
  const double d1 = ab.dot(ap), d2 = ac.dot(ap);
  if (d1 <= 0 && d2 <= 0) { w[0] = 1; w[1] = w[2] = 0; return a; }
  const Vec3 bp = p - b; const double d3 = ab.dot(bp), d4 = ac.dot(bp);
  if (d3 >= 0 && d4 <= d3) { w[1] = 1; w[0] = w[2] = 0; return b; }
  const double vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) { const double v = d1 / (d1 - d3); w[0] = 1 - v; w[1] = v; w[2] = 0; return a + ab * v; }
  const Vec3 cp = p - c; const double d5 = ab.dot(cp), d6 = ac.dot(cp);
  if (d6 >= 0 && d5 <= d6) { w[2] = 1; w[0] = w[1] = 0; return c; }
  const double vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) { const double t = d2 / (d2 - d6); w[0] = 1 - t; w[2] = t; w[1] = 0; return a + ac * t; }
  const double va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { const double t = (d4 - d3) / ((d4 - d3) + (d5 - d6)); w[1] = 1 - t; w[2] = t; w[0] = 0; return b + (c - b) * t; }
  const double den = 1 / (va + vb + vc), v = vb * den, ww = vc * den;
  w[0] = 1 - v - ww; w[1] = v; w[2] = ww; return a + ab * v + ac * ww;
}
struct Frame { Vec3 e1, e2, n; bool ok = false; };
Frame frameOf(const Vec3& a, const Vec3& b, const Vec3& c) {
  Frame F; F.e1 = b - a; Vec3 n = (b - a).cross(c - a); if (F.e1.lengthSq() < 1e-30 || n.lengthSq() < 1e-30) return F;
  F.e1 = F.e1.normalized(); F.n = n.normalized(); F.e2 = F.n.cross(F.e1); F.ok = true; return F;
}
Vec3 turn(const Vec3& v, const Frame& from, const Frame& to) { return to.e1 * v.dot(from.e1) + to.e2 * v.dot(from.e2) + to.n * v.dot(from.n); }
Vec3 mirrorVec(Vec3 v, int ax) { if (ax == 0) v.x = -v.x; else if (ax == 1) v.y = -v.y; else if (ax == 2) v.z = -v.z; return v; }

struct Bound { Vec3 to; Frame f0, f1; double d = 1e300; bool ok = false; };
// p on the rest hair (the triangles of these groups) → where that place is on the returned one
Bound follow(const Vec3& p, const std::vector<int>& tris, const std::vector<Vec3>& R, const std::vector<Vec3>& N, const std::vector<std::array<int, 3>>& T) {
  Bound B; int best = -1; double bw[3] = {0, 0, 0}; Vec3 bq;
  for (int t : tris) { const auto& tr = T[size_t(t)]; double w[3]; const Vec3 q = closestOnTri(p, R[size_t(tr[0])], R[size_t(tr[1])], R[size_t(tr[2])], w); const double d = (q - p).lengthSq();
    if (d < B.d) { B.d = d; best = t; bq = q; bw[0] = w[0]; bw[1] = w[1]; bw[2] = w[2]; } }
  if (best < 0) return B;
  const auto& tr = T[size_t(best)];
  B.f0 = frameOf(R[size_t(tr[0])], R[size_t(tr[1])], R[size_t(tr[2])]); B.f1 = frameOf(N[size_t(tr[0])], N[size_t(tr[1])], N[size_t(tr[2])]);
  const Vec3 q1 = N[size_t(tr[0])] * bw[0] + N[size_t(tr[1])] * bw[1] + N[size_t(tr[2])] * bw[2];
  B.to = B.f0.ok && B.f1.ok ? q1 + turn(p - bq, B.f0, B.f1) : q1 + (p - bq);
  B.ok = true; B.d = std::sqrt(B.d);
  return B;
}

}  // namespace

QString zbrushExe() {
  if (const QString c = chosenExe(); !c.isEmpty()) return c;   // (the version picked in Bridge → ZBrush)
#ifdef _WIN32
  { DWORD pid = 0; if (zbWindow(&pid) && pid) { const QString e = exeOfPid(pid); if (!e.isEmpty()) return QDir::fromNativeSeparators(e); } }
#endif
  if (const QString g = gozExe(); !g.isEmpty()) return g;
  QStringList found = foundExes();
  std::sort(found.begin(), found.end());                    // (the newest version last: "Maxon ZBrush 2026" after "… 2025")
  return found.isEmpty() ? QString() : found.last();
}

QString zbrushChosen() { return chosenExe(); }

void setZbrushChosen(const QString& exe) {
  QSettings s; s.setValue("zbrush/exe", exe.isEmpty() ? QString() : QDir::fromNativeSeparators(exe));
  if (exe.isEmpty()) return;
  QStringList added = s.value("zbrush/exes").toStringList(); bool have = false;   // (one added by hand stays in the list)
  for (const QString& a : added) have = have || sameExe(a, exe);
  if (!have) { added << QDir::fromNativeSeparators(exe); s.setValue("zbrush/exes", added); }
}

QStringList zbrushList() {
  QStringList all = foundExes();
  for (const QString& a : QSettings().value("zbrush/exes").toStringList()) if (QFile::exists(a)) all << a;
  if (const QString g = gozExe(); !g.isEmpty()) all << g;
  if (const QString c = chosenExe(); !c.isEmpty()) all << c;
#ifdef _WIN32
  { DWORD pid = 0; if (zbWindow(&pid) && pid) { const QString e = exeOfPid(pid); if (!e.isEmpty()) all << e; } }
#endif
  QStringList out;
  for (const QString& e : all) { bool have = false; for (const QString& o : out) have = have || sameExe(o, e); if (!have) out << QDir::fromNativeSeparators(e); }
  std::sort(out.begin(), out.end(), [](const QString& a, const QString& b) { return zbrushLabel(a).compare(zbrushLabel(b), Qt::CaseInsensitive) < 0; });
  return out;
}

QString zbrushLabel(const QString& exe) {
  const QString dir = QFileInfo(exe).absoluteDir().dirName();
  static const QRegularExpression ver("(20\\d\\d(?:\\.\\d+)*|\\b4R\\d+\\b)");
  const auto m = ver.match(dir);
  return m.hasMatch() ? QString("ZBrush %1").arg(m.captured(1)) : dir;
}

QString via() { const QString v = QSettings().value("zbrush/via", "auto").toString(); return v == "plugin" || v == "goz" ? v : QString("auto"); }
void setVia(const QString& v) { QSettings().setValue("zbrush/via", v); }
bool viaGoZ() {
  const QString v = via(); if (v != "auto") return v == "goz";
  const QString e = zbrushExe();
  if (e.isEmpty()) return QFile::exists(QDir(goz::publicDir()).filePath("GoZBrush/GoZBrushFromApp.exe"));   // (none found: GoZ's launcher knows one)
  return !goz::usesPython(e);
}

QString send(QWidget* win, Viewport* vp, Scene* sc) {
  Q_UNUSED(win);
  const QString scp = scope(), knd = kind();
  std::set<int> sel(vp->selection().items.begin(), vp->selection().items.end());
  if (scp == "sel" && sel.empty()) return "!" + QObject::tr("Nothing selected — select objects or groups, or send all / the visible");
  const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz");
  QDir root(ZBrushLink::root()); root.mkpath("to_zbrush");
  QDir jobs(root.filePath("to_zbrush"));
  for (const QString& n : jobs.entryList({"job_*"}, QDir::Dirs | QDir::NoDotAndDotDot)) QDir(jobs.filePath(n)).removeRecursively();   // (the jobs sent before: only our own job_ folders)
  const QString jd = jobs.filePath("job_" + stamp); QDir().mkpath(jd);
  const double k = zbUnits(*sc, vp);                                 // (the scene's units → ZBrush's)
  QJsonArray objs; QJsonObject sess; sess.insert("project", sc->path); sess.insert("job", stamp); sess.insert("k", k);
  QJsonObject objMap; std::set<QString> used{"hair"}; int nMesh = 0, nHairTri = 0, nView = 0;
  auto uniq = [&](QString n) { QString b = n; int k = 2; while (used.count(n.toLower())) n = QString("%1 %2").arg(b).arg(k++); used.insert(n.toLower()); return n; };
  // ---- meshes ----
  if (knd != "hair") {
    std::vector<const Item*> ms;
    for (auto& [id, it] : sc->items) {
      if (!(it.type == ItemType::Mesh || it.type == ItemType::IMesh || it.type == ItemType::Head) || !it.poly || it.poly->faceCount() == 0) continue;
      if (scp == "vis" && !sc->isVisible(it)) continue;
      if (scp == "sel" && !underSelection(*sc, it, sel)) continue;
      ms.push_back(&it);
    }
    std::sort(ms.begin(), ms.end(), [](auto* a, auto* b) { return a->order < b->order; });
    // (the meshes of one group — an imported model's parts — one SubTool, a polygroup each; Bridge → ZBrush can send
    // them apart; a mesh in no group: a SubTool of its own)
    const bool merge = mergeGroups();
    std::vector<std::pair<const Item*, std::vector<const Item*>>> subs;   // (its group — none: alone — and its meshes)
    for (const Item* it : ms) {
      const Item* g = merge ? groupAbove(*sc, *it) : nullptr;
      auto f = g ? std::find_if(subs.begin(), subs.end(), [&](auto& x) { return x.first == g; }) : subs.end();
      if (f == subs.end()) subs.push_back({g, {it}}); else f->second.push_back(it);
    }
    for (auto& [g0, list] : subs) {
      const Item* g = list.size() > 1 ? g0 : nullptr;                 // (one mesh of its group: a SubTool of its own, in the group's folder)
      const Item* alone = g ? nullptr : list.front();
      const QString name = uniq(asciiName(g ? g->name : alone->name, "Mesh").replace('.', '_'));   // (ZBrush names a SubTool by its file — up to the first dot)
      const Item* up = g ? groupAbove(*sc, *g) : groupAbove(*sc, *alone); const QString folder = asciiName(up ? up->name : QString("Meshes"), "Meshes");
      std::vector<Part> parts; std::vector<PolyMesh> clean;
      for (const Item* it : list) { parts.push_back({it, {}}); clean.push_back(forZBrush(*it->poly, parts.back().keep)); }
      const PolyMesh M = mergeParts(parts, clean);
      if (M.faceCount() == 0) continue;
      const QString file = QDir(jd).filePath(name + ".obj");
      if (!writeBytes(file, exportText("obj", {{name, &M}}, k, false))) return "!" + QObject::tr("Could not write %1").arg(QDir::toNativeSeparators(file));
      objs.append(QJsonObject{{"name", name}, {"file", file}, {"folder", folder}, {"kind", "mesh"}});
      QJsonArray PA; int total = 0;
      for (const Part& pt : parts) {
        QJsonObject o{{"id", pt.it->id}, {"n", int(pt.keep.size())}, {"of", int(pt.it->poly->pos.size())}};
        if (int(pt.keep.size()) != int(pt.it->poly->pos.size())) { QJsonArray K; for (int i : pt.keep) K.append(i); o.insert("keep", K); }
        PA.append(o); total += int(pt.keep.size());
      }
      objMap.insert(name, QJsonObject{{"kind", "mesh"}, {"n", total}, {"parts", PA}});
      nMesh += int(list.size());
    }
  }
  // ---- the hair ----
  if (knd != "mesh" && sc->room == "hair") {
    const HairOut H = buildHair(vp, *sc, scp, sel, hairDensity());
    if (!H.tri.empty()) {
      const QString file = QDir(jd).filePath("Hair.obj");
      if (!writeBytes(file, hairObj(H, k))) return "!" + QObject::tr("Could not write %1").arg(QDir::toNativeSeparators(file));
      objs.append(QJsonObject{{"name", "Hair"}, {"file", file}, {"folder", "Hair"}, {"kind", "hair"}});
      QJsonArray P, T, G, GR;
      for (const Vec3& p : H.pos) { P.append(p.x); P.append(p.y); P.append(p.z); }
      for (const auto& t : H.tri) { T.append(t[0]); T.append(t[1]); T.append(t[2]); }
      for (int g : H.tg) G.append(g);
      for (const auto& g : H.groups) { QJsonArray cs; for (int c : H.lockCurves.at(g.lock)) cs.append(c);
        GR.append(QJsonObject{{"lock", g.lock}, {"mirror", g.mirror}, {"ax", g.ax}, {"c", QJsonArray{g.c.x, g.c.y, g.c.z}}, {"curves", cs}, {"name", g.name}}); }
      objMap.insert("Hair", QJsonObject{{"kind", "hair"}, {"n", int(H.pos.size())}, {"pos", P}, {"tri", T}, {"tg", G}, {"groups", GR}});
      nHairTri = int(H.tri.size());
    }
    // (the braids and profile modifiers: to look at — the way back leaves them alone)
    vp->beforeFrame();
    const PolyMesh V0 = viewOnly(vp, *sc, scp, sel);
    if (V0.faceCount() > 0) {
      std::vector<int> keep; PolyMesh V = forZBrush(V0, keep);
      const QString vname = uniq("Braids_Profiles"), file = QDir(jd).filePath(vname + ".obj");
      if (!writeBytes(file, exportText("obj", {{vname, &V}}, k, false))) return "!" + QObject::tr("Could not write %1").arg(QDir::toNativeSeparators(file));
      objs.append(QJsonObject{{"name", vname}, {"file", file}, {"folder", "Hair"}, {"kind", "view"}});
      objMap.insert(vname, QJsonObject{{"kind", "view"}});
      nView = int(V0.groupNames.size());
    }
  }
  if (objs.isEmpty()) { QDir(jd).removeRecursively();
    return "!" + (knd == "hair" ? (sc->room == "hair" ? QObject::tr("No hair walls to send (%1)").arg(scp == "sel" ? QObject::tr("in the selection") : scp == "vis" ? QObject::tr("visible") : QObject::tr("in the scene")) : QObject::tr("The hair is sent from the Hair room"))
                                : QObject::tr("Nothing to send — no meshes or hair %1").arg(scp == "sel" ? QObject::tr("in the selection") : scp == "vis" ? QObject::tr("shown") : QString())); }
  sess.insert("objects", objMap);
  if (!writeBytes(sessionPath(), QJsonDocument(sess).toJson(QJsonDocument::Compact))) return "!" + QObject::tr("Could not write %1").arg(QDir::toNativeSeparators(sessionPath()));
  if (viaGoZ()) {                                             // (ZBrush without Python: GoZ — its .GoZ files, its lists, its launcher)
    std::vector<std::pair<QString, QString>> no;
    for (const QJsonValue& v : objs) { const QJsonObject o = v.toObject(); no.push_back({o.value("name").toString(), o.value("file").toString()}); }
    const QString how = goz::send(no, zbrushExe()); if (how.startsWith('!')) return how;
    if (ZBrushLink* zl = ZBrushLink::get()) if (!zl->receiving()) zl->setReceiving(true);   // (the way back open: GoZ's button in ZBrush)
    QStringList what; if (nMesh) what << QObject::tr("%n mesh(es)", nullptr, nMesh); if (nHairTri) what << QObject::tr("the hair (%1 triangles)").arg(nHairTri); if (nView) what << QObject::tr("%n braid(s) / profile modifier(s) to look at", nullptr, nView);
    return QObject::tr("To ZBrush by GoZ: %1%2 — back: the GoZ button in ZBrush").arg(what.join(QObject::tr(" and ")), how);
  }
  QFile::remove(jobs.filePath("done.json"));
  const QJsonObject job{{"id", stamp}, {"objects", objs}, {"exportScale", 1 / k}};
  if (!writeBytes(jobs.filePath("job.json"), QJsonDocument(job).toJson())) return "!" + QObject::tr("Could not write the job");
  if (ZBrushLink* zl = ZBrushLink::get()) { if (!zl->receiving()) zl->setReceiving(true); zl->expectJob(stamp); }   // (the way back open; its answer awaited)
  if (!pluginCurrent()) return "!" + QObject::tr("The ZBrush plugin could not be installed — Bridge → ZBrush → Install the plugin");
  const QString how = bringZBrush(); if (how.startsWith('!')) return how;
  QStringList what; if (nMesh) what << QObject::tr("%n mesh(es)", nullptr, nMesh); if (nHairTri) what << QObject::tr("the hair (%1 triangles)").arg(nHairTri); if (nView) what << QObject::tr("%n braid(s) / profile modifier(s) to look at", nullptr, nView);
  return QObject::tr("To ZBrush: %1%2").arg(what.join(QObject::tr(" and ")), how);
}

void dbg(const QString& m) {                                  // (HM_ZBDBG set: what the return did, into zb_debug.txt — checks)
  static const bool on = qEnvironmentVariableIsSet("HM_ZBDBG"); if (!on) return;
  QFile f(QDir(ZBrushLink::root()).filePath("zb_debug.txt")); if (f.open(QIODevice::Append | QIODevice::Text)) f.write((QDateTime::currentDateTime().toString("hh:mm:ss.zzz ") + m + QChar(10)).toUtf8());
}

QJsonObject readSession() { QFile sf(sessionPath()); if (!sf.open(QIODevice::ReadOnly)) return {}; return QJsonDocument::fromJson(sf.readAll()).object(); }
bool sameProject(const QJsonObject& sess, const Scene* sc) { return QDir::cleanPath(sess.value("project").toString()).compare(QDir::cleanPath(sc->path), Qt::CaseInsensitive) == 0; }

QString sentProject(const QString& name) {
  const QJsonObject sess = readSession(); return sess.value("objects").toObject().contains(name) ? sess.value("project").toString() : QString();
}

QString gozWaitingProject() {
  if (QDir(QDir(ZBrushLink::root()).filePath("inbox")).entryList({"goz_list_*.txt"}, QDir::Files).isEmpty()) return {};
  const QString p = readSession().value("project").toString(); return QFile::exists(p) ? p : QString();
}

double foreignScale(const Scene* sc) {
  const QJsonObject sess = readSession(); if (sess.isEmpty() || !sameProject(sess, sc)) return 1;
  const double k = sess.value("k").toDouble(1); return k > 0 ? 1 / k : 1;
}

bool sentFromHere(const QString& name, const Scene* sc) {
  const QJsonObject sess = readSession(); return !sess.isEmpty() && sameProject(sess, sc) && sess.value("objects").toObject().contains(name);
}

QString applyReturn(const QString& dir, Viewport* vp, Scene* sc, bool* keep) {
  if (keep) *keep = false;
  dbg("applyReturn " + dir + " project " + sc->path);
  QFile mf(QDir(dir).filePath("manifest.json")); if (!mf.open(QIODevice::ReadOnly)) return {};
  const QJsonArray items = QJsonDocument::fromJson(mf.readAll()).object().value("objects").toArray(); mf.close();
  const QJsonObject sess = readSession(); if (sess.isEmpty()) return QObject::tr("From ZBrush: nothing here was sent from HairHarpy");
  if (!sameProject(sess, sc)) {
    const QString proj = sess.value("project").toString();
    if (keep) *keep = true;
    return QObject::tr("From ZBrush: these objects were sent from another project (%1) — open it to take them back").arg(proj.isEmpty() ? QObject::tr("an unsaved one") : QFileInfo(proj).fileName());
  }
  std::vector<std::pair<QString, QString>> nf;
  for (const QJsonValue& v : items) { const QJsonObject o = v.toObject(); nf.push_back({o.value("name").toString(), QDir(dir).filePath(o.value("file").toString())}); }
  return applyFiles(nf, vp, sc);
}

QString applyFiles(const std::vector<std::pair<QString, QString>>& nameFile, Viewport* vp, Scene* sc) {
  const QJsonObject sess = readSession(); if (sess.isEmpty() || !sameProject(sess, sc)) return {};
  const QJsonObject objMap = sess.value("objects").toObject();
  struct MeshUp { int id; std::vector<int> idx; std::vector<Vec3> pos; };   // (the points sent: their indices in the mesh, where they are now)
  std::vector<MeshUp> meshUps; std::vector<std::pair<QString, QString>> asNew; QStringList notes;
  std::map<int, Vec3> anchorTo; std::map<int, std::pair<Frame, Frame>> anchorTurn; std::map<int, int> anchorMirAx;
  std::vector<int> hairCurves; int unchanged = 0, viewOnlyBack = 0;
  const double k = sess.value("k").toDouble(1) > 0 ? sess.value("k").toDouble(1) : 1;   // (ZBrush's units → the scene's: / k)
  for (const auto& [name, file] : nameFile) {
    if (!objMap.contains(name)) continue;                    // (not of the last send: left alone)
    const QJsonObject so = objMap.value(name).toObject();
    if (so.value("kind").toString() == "view") { viewOnlyBack++; continue; }   // (the braids and profile modifiers: sent to look at — what was done to them there stays there)
    std::vector<Vec3> P = objPoints(file);
    for (Vec3& p : P) p = p * (1 / k);
    if (so.value("kind").toString() == "mesh") {
      // (one SubTool: the parts one after another — a mesh each — their points as sent: those it kept, in order)
      QJsonArray parts = so.value("parts").toArray();
      if (parts.isEmpty()) parts.append(QJsonObject{{"id", so.value("id")}, {"n", so.value("n")}, {"of", so.value("n")}});   // (a send of an older version)
      bool fits = int(P.size()) == so.value("n").toInt(); QStringList gone; std::vector<MeshUp> ups; size_t at = 0;
      for (const QJsonValue& v : parts) {
        const QJsonObject pt = v.toObject(); const Item* it = sc->item(pt.value("id").toInt()); const int n = pt.value("n").toInt();
        if (!it || !it->poly) { gone << name; at += size_t(n); continue; }
        if (int(it->poly->pos.size()) != pt.value("of").toInt() || (it->base && it->base->pos.size() != it->poly->pos.size())) { fits = false; break; }
        MeshUp U{it->id, {}, {}}; const QJsonArray K = pt.value("keep").toArray();
        for (int i = 0; i < n && fits; i++) { const int vi = K.isEmpty() ? i : K[i].toInt(); if (vi < 0 || vi >= int(it->poly->pos.size()) || at + size_t(i) >= P.size()) { fits = false; break; } U.idx.push_back(vi); U.pos.push_back(P[at + size_t(i)]); }
        at += size_t(n); ups.push_back(std::move(U));
      }
      if (!gone.isEmpty()) notes << QObject::tr("a part of %1 is gone from the scene").arg(name);
      if (!fits) { const QString tmp = QDir(QFileInfo(file).absolutePath()).filePath(QFileInfo(file).completeBaseName() + ".scaled.obj");
        asNew.push_back({scaledObj(file, tmp, 1 / k) ? tmp : file, name + " (ZBrush)"}); continue; }
      for (MeshUp& U : ups) {
        const Item* it = sc->item(U.id); const double tol = std::max({1e-9, it->poly->bounds().size().length() * 1e-6, 2e-5 / k}); bool diff = false;   // (ZBrush writes 6 decimals of its units)
        for (size_t i = 0; i < U.idx.size() && !diff; i++) if ((U.pos[i] - it->poly->pos[size_t(U.idx[i])]).length() > tol) diff = true;
        if (!diff) { unchanged++; continue; }
        meshUps.push_back(std::move(U));
      }
      continue;
    }
    // ---- the hair ----
    const QJsonArray PA = so.value("pos").toArray(), TA = so.value("tri").toArray(), GA = so.value("tg").toArray(), GR = so.value("groups").toArray();
    std::vector<Vec3> R(size_t(PA.size() / 3)); for (size_t i = 0; i < R.size(); i++) R[i] = {PA[int(i * 3)].toDouble(), PA[int(i * 3 + 1)].toDouble(), PA[int(i * 3 + 2)].toDouble()};
    if (P.size() != R.size()) { notes << QObject::tr("the hair came back with %1 points instead of %2 — its shape can't be read (keep the SubTool's topology: no DynaMesh / ZRemesher on it)").arg(P.size()).arg(R.size()); continue; }
    std::vector<std::array<int, 3>> T(size_t(TA.size() / 3)); for (size_t t = 0; t < T.size(); t++) T[t] = {TA[int(t * 3)].toInt(), TA[int(t * 3 + 1)].toInt(), TA[int(t * 3 + 2)].toInt()};
    Box3 bb; for (auto& p : R) bb.expand(p); const double tol = std::max({1e-9, bb.size().length() * 2e-6, 2e-5 / k});
    { double mx = 0; for (size_t i = 0; i < R.size(); i++) mx = std::max(mx, (P[i] - R[i]).length()); if (mx <= tol) { unchanged++; continue; } }
    struct G { int lock; bool mirror; int ax; Vec3 c; std::vector<int> tris; };
    std::vector<G> groups; for (const QJsonValue& gv : GR) { const QJsonObject g = gv.toObject(); const QJsonArray c = g.value("c").toArray();
      groups.push_back({g.value("lock").toInt(), g.value("mirror").toBool(), g.value("ax").toInt(-1), Vec3(c[0].toDouble(), c[1].toDouble(), c[2].toDouble()), {}}); }
    for (size_t t = 0; t < T.size() && t < size_t(GA.size()); t++) { const int g = GA[int(t)].toInt(); if (g >= 0 && g < int(groups.size())) groups[size_t(g)].tris.push_back(int(t)); }
    // (each anchor of the locks' curves: the locks it is on)
    std::map<int, std::set<int>> anchorLocks;
    for (const QJsonValue& gv : GR) { const QJsonObject g = gv.toObject(); if (g.value("mirror").toBool()) continue; const int L = g.value("lock").toInt();
      for (const QJsonValue& cv : g.value("curves").toArray()) { const Item* c = sc->item(cv.toInt()); if (!c || c->type != ItemType::Curve) continue;
        if (std::find(hairCurves.begin(), hairCurves.end(), c->id) == hairCurves.end()) hairCurves.push_back(c->id);
        for (int a : c->anchors) anchorLocks[a].insert(L); } }
    dbg(QString("hair: points %1 rest %2 tris %3 groups %4 anchors %5 tol %6").arg(P.size()).arg(R.size()).arg(T.size()).arg(groups.size()).arg(anchorLocks.size()).arg(tol));
    for (auto& [aid, locks] : anchorLocks) {
      const Anchor* an = sc->anchor(aid); if (!an || an->raw.value("at").isObject()) continue; const Vec3 p = an->pos;   // (one attached to another curve rides on it: moved alone it would come off)
      Bound own, mir; int mirAx = -1;
      for (const G& g : groups) { if (!locks.count(g.lock)) continue;
        if (!g.mirror) { Bound b = follow(p, g.tris, R, P, T); if (b.ok && b.d < own.d) own = b; }
        else { Bound b = follow(sym::mirrorPt(p, g.ax, g.c), g.tris, R, P, T); if (b.ok && b.d < mir.d) { b.to = sym::mirrorPt(b.to, g.ax, g.c); mir = b; mirAx = g.ax; } } }
      const double d0 = own.ok ? (own.to - p).length() : 0, d1 = mir.ok ? (mir.to - p).length() : 0;
      if (std::max(d0, d1) <= tol) continue;
      if (d1 > d0) { anchorTo[aid] = mir.to; anchorTurn[aid] = {mir.f0, mir.f1}; anchorMirAx[aid] = mirAx; }
      else { anchorTo[aid] = own.to; anchorTurn[aid] = {own.f0, own.f1}; }
    }
  }
  // (a lock whose anchors came apart — a stretch between two of them now many times as long: the hair in ZBrush torn
  // or pulled out of shape there — said, not hidden; it is put in all the same: one undo takes it back)
  { std::set<QString> torn;
    auto now = [&](int a) { auto f = anchorTo.find(a); if (f != anchorTo.end()) return f->second; const Anchor* x = sc->anchor(a); return x ? x->pos : Vec3(); };
    for (int cid : hairCurves) { const Item* c = sc->item(cid); if (!c) continue;
      for (size_t i = 0; i + 1 < c->anchors.size(); i++) { const Anchor* a = sc->anchor(c->anchors[i]); const Anchor* b = sc->anchor(c->anchors[i + 1]); if (!a || !b) continue;
        const double d0 = (a->pos - b->pos).length(), d1 = (now(c->anchors[i]) - now(c->anchors[i + 1])).length();
        if (d1 > 4 * d0 + sceneScale(*sc) * 0.05) { const Item* g = groupAbove(*sc, *c); torn.insert(g ? g->name : c->name); break; } } }
    if (!torn.empty() && !anchorTo.empty()) notes << QObject::tr("the hair came apart in %1 — check it (Ctrl+Z takes the return back)").arg(QStringList(torn.begin(), torn.end()).join(", ")); }
  dbg(QString("result: meshUps %1 anchors %2 asNew %3 unchanged %4 notes %5").arg(meshUps.size()).arg(anchorTo.size()).arg(asNew.size()).arg(unchanged).arg(notes.join(" | ")));
  int nMesh = 0, nAnch = 0;
  if (!meshUps.empty() || !anchorTo.empty()) {
    vp->runEdit([&](Scene& s, Selection& sel, const CurveCache&) -> QString {
      for (auto& U : meshUps) {
        Item* it = s.item(U.id); if (!it || !it->poly) continue;
        if (it->base && it->base->pos.size() == it->poly->pos.size()) {   // (its own space: the Transform undone)
          const Affine Mi = meshmods::meshMatrix(s, *it).inverse();
          auto nb = std::make_shared<PolyMesh>(*it->base); topo::shareTopo(nb, it->base);
          for (size_t i = 0; i < U.idx.size(); i++) nb->pos[size_t(U.idx[i])] = Mi.apply(U.pos[i]);
          it->base = nb; it->poly = nb;
        } else {
          auto np = std::make_shared<PolyMesh>(*it->poly); for (size_t i = 0; i < U.idx.size(); i++) np->pos[size_t(U.idx[i])] = U.pos[i]; it->poly = np; if (it->base) it->base = np;
        }
        nMesh++;
      }
      for (auto& [aid, to] : anchorTo) if (Anchor* a = s.anchor(aid)) { a->pos = to; nAnch++; }
      for (int cid : hairCurves) if (Item* c = s.item(cid)) for (auto& [aid, h] : c->ovr) {
        auto f = anchorTurn.find(aid); if (f == anchorTurn.end() || !f->second.first.ok || !f->second.second.ok) continue;
        auto mx = anchorMirAx.find(aid); const int ax = mx == anchorMirAx.end() ? -1 : mx->second;
        auto tv = [&](Vec3 v) { if (ax >= 0) v = mirrorVec(v, ax); v = turn(v, f->second.first, f->second.second); if (ax >= 0) v = mirrorVec(v, ax); return v; };
        if (h.in) h.in = tv(*h.in); if (h.out) h.out = tv(*h.out);
      }
      s.revision++; Q_UNUSED(sel);
      QStringList w; if (nMesh) w << QObject::tr("%n mesh(es) updated", nullptr, nMesh); if (nAnch) w << QObject::tr("the hair reshaped (%n anchor(s) moved)", nullptr, nAnch);
      return QObject::tr("From ZBrush: %1").arg(w.join(", "));
    });
  }
  for (auto& [file, name] : asNew) { if (!receiveMesh(file, name, "ZBrush", vp, sc).isEmpty()) notes << QObject::tr("%1 came with other points — added as a new mesh").arg(name); }
  if (meshUps.empty() && anchorTo.empty() && asNew.empty()) notes.prepend(QObject::tr("no changes"));
  if (viewOnlyBack) notes << QObject::tr("the braids and profile modifiers go to ZBrush only to look at — their changes there are not taken");
  return notes.isEmpty() ? QString() : QObject::tr("From ZBrush: %1").arg(notes.join("; "));
}

}  // namespace hm::zb
