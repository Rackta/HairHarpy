// Own braid types (Braid.h): a short braid the user modelled — a polygroup per segment — baked into a segment template.
// The polygroups ordered along the braid; the step from one segment to the next found on the middle ones (the nearest
// points matched and the best move + mirror / turn fitted, a few rounds), checked on every neighbour; the braid's own
// frame made of it (y along, x across — the mirror's normal, z to the front); one segment taken, its seams with the
// neighbours made to meet point for point, its n-gons cut into quads and triangles.
#include "scene/Braid.h"
#include "scene/MeshMods.h"
#include <Eigen/Dense>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>

namespace hm::braid {

namespace {
using M3 = Eigen::Matrix3d; using V3 = Eigen::Vector3d;
V3 ev(const Vec3& p) { return V3(p.x, p.y, p.z); }
Vec3 vv(const V3& p) { return Vec3(p.x(), p.y(), p.z()); }

// the nearest of Q to p (brute force: a segment is a few hundred / thousand points)
double nearest(const std::vector<V3>& Q, const V3& p, int* at = nullptr) {
  double b = 1e300; int k = -1; for (int i = 0; i < int(Q.size()); i++) { const double d = (Q[size_t(i)] - p).squaredNorm(); if (d < b) { b = d; k = i; } }
  if (at) *at = k; return std::sqrt(b);
}
double rms(const std::vector<V3>& P, const std::vector<V3>& Q, const M3& R, const V3& t) {
  double s = 0; for (auto& p : P) { const double d = nearest(Q, R * p + t); s += d * d; } return P.empty() ? 1e300 : std::sqrt(s / double(P.size()));
}
// the best R, t (R proper or a reflection, as asked) taking P onto its matched points Q
void fit(const std::vector<V3>& P, const std::vector<V3>& Q, bool reflect, M3& R, V3& t) {
  V3 cp = V3::Zero(), cq = V3::Zero(); for (size_t i = 0; i < P.size(); i++) { cp += P[i]; cq += Q[i]; } cp /= double(P.size()); cq /= double(P.size());
  M3 H = M3::Zero(); for (size_t i = 0; i < P.size(); i++) H += (P[i] - cp) * (Q[i] - cq).transpose();
  Eigen::JacobiSVD<M3> svd(H, Eigen::ComputeFullU | Eigen::ComputeFullV); M3 U = svd.matrixU(), V = svd.matrixV();
  M3 D = M3::Identity(); const double d = (V * U.transpose()).determinant(); if ((d < 0) != reflect) D(2, 2) = -1;
  R = V * D * U.transpose(); t = cq - R * cp;
}
// a few rounds: match each point to its nearest under the current guess, fit again
double icp(const std::vector<V3>& P, const std::vector<V3>& Q, bool reflect, M3& R, V3& t) {
  for (int it = 0; it < 12; it++) { std::vector<V3> m; m.reserve(P.size()); for (auto& p : P) { int k; nearest(Q, R * p + t, &k); m.push_back(Q[size_t(k)]); } fit(P, m, reflect, R, t); }
  return rms(P, Q, R, t);
}
M3 rotAbout(const V3& a, double ang) { return Eigen::AngleAxisd(ang, a.normalized()).toRotationMatrix(); }
// an n-gon: a quad of four corners in a row (the squarest), the rest again (as the drops' bake did)
double ang3(const std::vector<V3>& P, int a, int b, int c) { const V3 u = P[size_t(a)] - P[size_t(b)], w = P[size_t(c)] - P[size_t(b)]; return std::acos(std::clamp(u.dot(w) / (u.norm() * w.norm() + 1e-12), -1.0, 1.0)) * 57.29578; }
void splitN(const std::vector<V3>& P, const std::vector<int>& f, std::vector<std::array<int, 4>>& out) {
  const int n = int(f.size());
  if (n == 3) { out.push_back({f[0], f[1], f[2], -1}); return; }
  if (n == 4) { out.push_back({f[0], f[1], f[2], f[3]}); return; }
  double best = 1e300; int bs = 0;
  for (int s = 0; s < n; s++) { int q[4]; for (int k = 0; k < 4; k++) q[k] = f[size_t((s + k) % n)]; double bad = 0;
    for (int k = 0; k < 4; k++) bad = std::max(bad, std::abs(90 - ang3(P, q[(k + 3) % 4], q[k], q[(k + 1) % 4]))); if (bad < best) { best = bad; bs = s; } }
  out.push_back({f[size_t(bs % n)], f[size_t((bs + 1) % n)], f[size_t((bs + 2) % n)], f[size_t((bs + 3) % n)]});
  std::vector<int> r; for (int k = 0; k < n - 2; k++) r.push_back(f[size_t((bs + 3 + k) % n)]); splitN(P, r, out);
}
}  // namespace

// the template made of a segment in the braid's frame (o, x across, y along — root to tip, z to the front; H — the step):
// its points a step = 1 apart; the seams with the neighbours (and the ones after them) brought point onto point; its
// n-gons cut into quads and triangles. P — the points (world), verts — the segment's, polys — its polygons (P's numbers)
struct Aff { M3 L = M3::Identity(); V3 t = V3::Zero(); V3 operator()(const V3& p) const { return L * p + t; } Aff inv() const { Aff r; r.L = L.inverse(); r.t = -(r.L * t); return r; } };
static Aff mulA(const Aff& a, const Aff& b) { Aff r; r.L = a.L * b.L; r.t = a.L * b.t + a.t; return r; }
static CustomBake finishTemplate(const std::vector<V3>& P, const std::vector<int>& verts, const std::vector<std::vector<int>>& polys, const V3& o, const V3& x, const V3& y, const V3& z,
                                 double H, const QString& kind, double ang, double tolWorld, double D, int n, const QString& name, double fit, std::vector<Aff> inner = {}) {
  CustomBake R0; std::map<int, int> ix; std::vector<V3> q;
  for (int v : verts) { ix[v] = int(q.size()); const V3 d = P[size_t(v)] - o; q.push_back(V3(x.dot(d), y.dot(d), z.dot(d)) / H); }
  // (the template moved so its lowest point is at 0 along, a move's one centred across; a nested pair's transforms follow it)
  V3 c(0, 1e300, 0); for (auto& p : q) c.y() = std::min(c.y(), p.y());
  if (kind == "shift" && inner.empty()) { double x0 = 1e300, x1 = -1e300; for (auto& p : q) { x0 = std::min(x0, p.x()); x1 = std::max(x1, p.x()); } c.x() = (x0 + x1) / 2; }
  for (auto& p : q) p -= c; for (auto& I : inner) I.t = I.L * c + I.t - c;
  // the segments' places: step j (the pair's), then the pair's own piece i
  const int spp = int(inner.size()) + 1;
  auto stepJ = [&](int j) { Aff O; if (kind == "mirror" && (j % 2 != 0)) O.L(0, 0) = -1;
    if (kind == "turn") { const double cc = std::cos(ang * j), ss = std::sin(ang * j); O.L(0, 0) = cc; O.L(0, 2) = -ss; O.L(2, 0) = ss; O.L(2, 2) = cc; }
    O.t = V3(0, double(j), 0); return O; };
  auto segA = [&](int sidx) { const int j = int(std::floor(double(sidx) / spp)), i = sidx - j * spp; return i ? mulA(stepJ(j), inner[size_t(i - 1)]) : stepJ(j); };
  std::vector<Aff> neigh; for (int sidx = -2 * spp; sidx <= 2 * spp; sidx++) if (sidx) neigh.push_back(segA(sidx));
  // the seams: a point whose place in a neighbouring segment lies on another of its points — both moved to meet exactly
  double gap = 0; const double tolS = tolWorld / H; int seams = 0;
  for (int pass = 0; pass < 4; pass++) for (const Aff& T : neigh) { const Aff Ti = T.inv(); for (size_t a = 0; a < q.size(); a++) {
    const V3 pa = T(q[a]); int b; const double e = nearest(q, pa, &b); if (b < 0 || size_t(b) == a || e > tolS) continue;
    if (pass == 0) { gap = std::max(gap, e); seams++; }
    const V3 mid = (pa + q[size_t(b)]) / 2; q[size_t(b)] = mid; q[a] = Ti(mid); } }
  if (seams == 0) { R0.error = QObject::tr("The segments don't meet: no point of a segment lies on its neighbour's — weld the seams between the segments (or set the step so they touch)"); return R0; }
  // the polygons (triangles and quads; n-gons cut), the template's numbers
  std::vector<std::array<int, 4>> F;
  for (auto& pg : polys) { std::vector<int> g; for (int pv : pg) { auto it = ix.find(pv); if (it == ix.end()) { g.clear(); break; } if (std::find(g.begin(), g.end(), it->second) == g.end()) g.push_back(it->second); }
    if (g.size() >= 3) splitN(q, g, F); }
  QJsonArray Vj, Fj, Ij; for (auto& p : q) { Vj.append(p.x()); Vj.append(p.y()); Vj.append(p.z()); } for (auto& f : F) for (int cc : f) Fj.append(cc);
  for (auto& I : inner) { QJsonArray a; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) a.append(I.L(i, j)); a.append(I.t(i)); } Ij.append(a); }
  R0.type = QJsonObject{{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)}, {"name", name}, {"kind", kind}, {"H", 1.0}, {"ang", ang}, {"v", Vj}, {"f", Fj},
                        {"segs", n}, {"polys", int(F.size())}, {"fit", fit}};
  if (!inner.empty()) R0.type.insert("inner", Ij);
  const QString kindTr = kind == "mirror" ? QObject::tr("each next segment mirrored") : kind == "turn" ? QObject::tr("each next segment turned by %1°").arg(std::abs(ang) * 57.29578, 0, 'f', 0) : QObject::tr("repeated by a move (a segment — a pair)");
  R0.report = inner.empty() ? QObject::tr("%1 segments, %2; one segment — %3 polygons; seams brought together (they were up to %4 % apart)").arg(n).arg(kindTr).arg(F.size()).arg(gap * H / D * 100, 0, 'f', 2)
                            : QObject::tr("%1 pairs of %2 segments (an Array in an Array), the pairs %3; one segment — %4 polygons; seams brought together (they were up to %5 % apart)").arg(n).arg(spp).arg(kind == "mirror" ? QObject::tr("mirrored in turn") : kind == "turn" ? QObject::tr("turned") : QObject::tr("moved")).arg(F.size()).arg(gap * H / D * 100, 0, 'f', 2);
  return R0;
}

CustomBake bakeCustomType(const Scene& sc, int meshId, const QString& name) {
  CustomBake R0; auto fail = [&](const QString& e) { R0.error = e; return R0; };
  const Item* it = sc.item(meshId);
  if (!it || !(it->type == ItemType::Mesh || it->type == ItemType::IMesh) || !it->poly || it->poly->faceCount() == 0) return fail(QObject::tr("Select one mesh — the short braid"));
  const PolyMesh& M = *it->poly; const Affine W = meshmods::meshMatrix(sc, *it);
  std::vector<V3> P; P.reserve(M.pos.size()); for (auto& p : M.pos) P.push_back(ev(W.apply(p)));
  // the segments: a polygroup each (its polygons' points; the seams' points in both neighbours)
  if (M.faceGroup.size() != size_t(M.faceCount())) return fail(QObject::tr("The mesh has no polygroups — give each segment a polygroup of its own"));
  std::map<int, std::vector<int>> facesOf; for (int f = 0; f < M.faceCount(); f++) facesOf[M.faceGroup[size_t(f)]].push_back(f);
  struct Seg { int g; std::vector<int> faces, verts; V3 c; std::vector<V3> pts; };
  std::vector<Seg> S;
  for (auto& [g, fl] : facesOf) { Seg s; s.g = g; s.faces = fl; std::set<int> vs; for (int f : fl) for (int k = M.faceStart[size_t(f)]; k < M.faceStart[size_t(f) + 1]; k++) vs.insert(M.faceVerts[size_t(k)]);
    s.verts.assign(vs.begin(), vs.end()); s.c = V3::Zero(); for (int v : s.verts) { s.pts.push_back(P[size_t(v)]); s.c += P[size_t(v)]; } s.c /= double(s.verts.size()); S.push_back(std::move(s)); }
  if (S.size() < 3) return fail(QObject::tr("%1 polygroup(s) — at least 3 segments are needed (6 single or 3 paired), a polygroup each").arg(S.size()));
  // along the braid: the segments' middles' main direction; the root — the upper end (else the first polygroup's)
  V3 cm = V3::Zero(); for (auto& s : S) cm += s.c; cm /= double(S.size());
  M3 C = M3::Zero(); for (auto& s : S) C += (s.c - cm) * (s.c - cm).transpose();
  Eigen::SelfAdjointEigenSolver<M3> es(C); V3 a0 = es.eigenvectors().col(2).normalized();
  std::sort(S.begin(), S.end(), [&](const Seg& x, const Seg& y) { return x.c.dot(a0) < y.c.dot(a0); });
  const bool vertical = std::abs(a0.y()) > 0.3;
  if (vertical ? S.front().c.y() < S.back().c.y() : S.front().g > S.back().g) { std::reverse(S.begin(), S.end()); a0 = -a0; }
  const int n = int(S.size()); double D = 0; for (auto& s : S) { V3 lo = s.pts[0], hi = s.pts[0]; for (auto& p : s.pts) { lo = lo.cwiseMin(p); hi = hi.cwiseMax(p); } D = std::max(D, (hi - lo).norm()); }
  // the step: on the middle pair, from guesses — a move, a mirror (its normal across the braid every few degrees), a turn
  const int m = std::max(0, n / 2 - 1); const Seg &A = S[size_t(m)], &B = S[size_t(m + 1)];
  std::vector<V3> sample; { const size_t step = std::max<size_t>(1, A.pts.size() / 160); for (size_t i = 0; i < A.pts.size(); i += step) sample.push_back(A.pts[i]); }
  V3 e1 = a0.unitOrthogonal(), e2 = a0.cross(e1).normalized();
  struct Guess { bool refl; M3 R; double score; };
  std::vector<Guess> gs;
  auto tryG = [&](bool refl, const M3& R) { const V3 t = B.c - R * A.c; gs.push_back({refl, R, rms(sample, B.pts, R, t)}); };
  tryG(false, M3::Identity());
  for (int d = 0; d < 180; d += 6) { const V3 nn = std::cos(d * 0.0174533) * e1 + std::sin(d * 0.0174533) * e2; tryG(true, M3::Identity() - 2 * nn * nn.transpose()); }
  for (int d = 6; d < 360; d += 6) tryG(false, rotAbout(a0, d * 0.0174533));
  std::sort(gs.begin(), gs.end(), [](const Guess& x, const Guess& y) { return x.score < y.score; });
  M3 Rb = M3::Identity(); V3 tb = V3::Zero(); double eb = 1e300;
  bool rb = false;
  for (size_t k = 0; k < std::min<size_t>(4, gs.size()); k++) { M3 R = gs[k].R; V3 t = B.c - R * A.c; const double e = icp(sample, B.pts, gs[k].refl, R, t); if (e < eb) { eb = e; Rb = R; tb = t; rb = gs[k].refl; } }
  // (then on every point of the pair — and on all the neighbours at once, matched both ways: the step the whole braid agrees on)
  for (int round = 0; round < 20; round++) {
    std::vector<V3> Pm, Qm;
    for (int k = 0; k + 1 < int(S.size()); k++) { const auto &Pk = S[size_t(k)].pts, &Qk = S[size_t(k + 1)].pts;
      for (auto& p : Pk) { int j; nearest(Qk, Rb * p + tb, &j); Pm.push_back(p); Qm.push_back(Qk[size_t(j)]); }
      const M3 Ri = Rb.transpose(); for (auto& qq : Qk) { int j; nearest(Pk, Ri * (qq - tb), &j); Pm.push_back(Pk[size_t(j)]); Qm.push_back(qq); } }
    fit(Pm, Qm, rb, Rb, tb); }
  eb = rms(A.pts, B.pts, Rb, tb);
  const double tolFit = 0.02 * D;
  if (eb > tolFit) return fail(QObject::tr("Segment %1 is not a copy of segment %2 (off by %3 % of its size) — each next segment must repeat the previous one: moved, mirrored or turned").arg(m + 2).arg(m + 1).arg(eb / D * 100, 0, 'f', 1));
  // every neighbour the same step
  double worst = 0;
  for (int k = 0; k + 1 < n; k++) { const double e = rms(S[size_t(k)].pts, S[size_t(k + 1)].pts, Rb, tb); worst = std::max(worst, e);
    if (e > 2 * tolFit) return fail(QObject::tr("Segment %1 does not follow segment %2 the way the others do (off by %3 % of its size)").arg(k + 2).arg(k + 1).arg(e / D * 100, 0, 'f', 1)); }
  // the kind and the braid's own frame: y along, x across, z to the front (the world's +Z side), right-handed
  const bool refl = Rb.determinant() < 0; QString kind; double H = 0, ang = 0; V3 y, o, nrm = V3::Zero();
  if (refl) {
    M3 K = (M3::Identity() - Rb) * 0.5; int c = 0; for (int j = 1; j < 3; j++) if (K.col(j).norm() > K.col(c).norm()) c = j; nrm = K.col(c).normalized();
    const double tn = tb.dot(nrm); const V3 tr = tb - tn * nrm; H = tr.norm(); y = tr / H; o = A.c - (nrm.dot(A.c) - tn / 2) * nrm; kind = "mirror";
  } else {
    const double c = std::clamp((Rb.trace() - 1) / 2, -1.0, 1.0), phi = std::acos(c);
    if (phi < 3 * 0.0174533) { Rb = M3::Identity(); tb = B.c - A.c; H = tb.norm(); y = tb / H; o = A.c; kind = "shift"; }
    else { V3 u(Rb(2, 1) - Rb(1, 2), Rb(0, 2) - Rb(2, 0), Rb(1, 0) - Rb(0, 1)); u.normalize(); if (u.dot(tb) < 0) u = -u; y = u; H = tb.dot(y);
      Eigen::Matrix<double, 4, 3> Lm; Eigen::Vector4d r; Lm.topRows<3>() = M3::Identity() - Rb; Lm.row(3) = y.transpose(); r.head<3>() = tb - H * y; r(3) = y.dot(A.c);
      o = Lm.colPivHouseholderQr().solve(r); kind = "turn"; }
  }
  if (!(H > 1e-9 * std::max(1.0, D))) return fail(QObject::tr("The segments don't move along the braid"));
  V3 z; { const V3 w(0, 0, 1); V3 z0 = refl ? y.cross(nrm) : (w - w.dot(y) * y);
    if (!refl) {   // (no mirror to tell across from depth: across — where the segment is widest round the axis, depth — the thinnest)
      const Seg& U = S[size_t(m)]; V3 c0 = V3::Zero(); for (auto& p : U.pts) c0 += p; c0 /= double(U.pts.size()); M3 Cv = M3::Zero();
      for (auto& p : U.pts) { V3 d = p - c0; d -= d.dot(y) * y; Cv += d * d.transpose(); }
      Eigen::SelfAdjointEigenSolver<M3> e2s(Cv); V3 thin = e2s.eigenvectors().col(1); thin -= thin.dot(y) * y;   // (col 0 — along the axis, ~0; col 1 — the smaller of the two across)
      if (thin.norm() > 1e-6) z0 = thin; } if (z0.norm() < 1e-6) z0 = y.unitOrthogonal(); z0.normalize(); if (z0.dot(w) < 0 || (std::abs(z0.dot(w)) < 0.1 && z0.dot(V3(0, -1, 0)) < 0)) z0 = -z0; z = z0; }
  const V3 x = y.cross(z).normalized();
  if (kind == "turn") { const M3 F = (M3() << x.transpose(), y.transpose(), z.transpose()).finished(); const M3 Cn = F * Rb * F.transpose(); ang = std::atan2(Cn(2, 0), Cn(0, 0)); }
  // the template: the middle segment in that frame, a step = 1
  const Seg& T = S[size_t(m)]; std::vector<std::vector<int>> polys;
  for (int f : T.faces) { std::vector<int> g; for (int k = M.faceStart[size_t(f)]; k < M.faceStart[size_t(f) + 1]; k++) g.push_back(M.faceVerts[size_t(k)]); polys.push_back(g); }
  return finishTemplate(P, T.verts, polys, o, x, y, z, H, kind, ang, std::max(4 * worst, 0.002 * D), D, n, name, worst / D);
}

// an own braid type straight from an Array group: its step, mirror and turn as they are set — no polygroups needed; the
// segment is everything in the group, about the group's point and axes (the author's study of the other programs, 29.11)
CustomBake bakeCustomFromArray(const Scene& sc, int groupId, const QString& name) {
  CustomBake R0; auto fail = [&](const QString& e) { R0.error = e; return R0; };
  const Item* g = sc.item(groupId); if (!g || !g->raw.value("array").isObject()) return fail(QObject::tr("Select an Array group"));
  const QJsonObject vs = meshmods::arraySpec(sc, *g);
  const int al = std::clamp(vs.value("along").toInt(1), 0, 2), a = std::clamp(vs.value("axis").toInt(0), 0, 2); const bool mir = vs.value("mirror").toBool(true) && a != al;
  const double step = vs.value("step").toDouble(0); if (std::abs(step) < 1e-9) return fail(QObject::tr("The Array's step is 0"));
  if (std::abs(vs.value("scale").toDouble(100) - 100) > 1e-6) return fail(QObject::tr("A braid preset takes no Scale each copy — set it to 100 %; the braid's own Radius graph tapers it"));
  const auto r = meshmods::tileRot(vs); for (int i = 0; i < 3; i++) if (i != al && std::abs(r[size_t(i)]) > 1e-6) return fail(QObject::tr("A braid preset turns its segments only round the Along axis — set the other turns to 0"));
  const double turn = r[size_t(al)]; if (mir && std::abs(turn) > 1e-6) return fail(QObject::tr("A braid preset takes either the mirror or the turn, not both"));
  // the segment: every mesh in the group, in the group's own frame
  std::vector<V3> P; std::vector<int> verts; std::vector<std::vector<int>> polys; const Affine G = meshmods::vsymFrame(sc, *g), Gi = G.inverse();
  // (an Array in this Array — every mesh in the same inner groups: a nested type — the segment is the modelled piece, the
  // inner copies the other segments of a pair (the author, 29.11: "two segments, not one"); else the inner copies are
  // merged into the segment)
  std::vector<int> innerIds; bool sameInner = true, firstM = true;
  std::function<void(const Item&)> scan = [&](const Item& x) { for (int c : x.children) if (const Item* m = sc.item(c)) {
      if (m->type == ItemType::IMesh && (m->base || m->poly)) { std::vector<int> ids; for (const Item* q : meshmods::modChain(sc, *m, groupId)) ids.push_back(q->id);
        if (firstM) { innerIds = ids; firstM = false; } else if (ids != innerIds) sameInner = false; }
      scan(*m); } };
  scan(*g);
  std::vector<Affine> innerW; if (sameInner && !innerIds.empty()) { std::vector<const Item*> ch; for (int id : innerIds) ch.push_back(sc.item(id)); innerW = meshmods::chainWorld(sc, ch); if (innerW.size() > 7) innerW.clear(); }
  const bool nested = !innerW.empty();
  std::function<void(const Item&)> walk = [&](const Item& x) { for (int c : x.children) if (const Item* m = sc.item(c)) {
      if (m->type == ItemType::IMesh && (m->base || m->poly)) { const PolyMesh& B = m->base ? *m->base : *m->poly; const Affine M = meshmods::meshMatrix(sc, *m);
        // (with the copies of the groups between it and this one merged in — unless it is a nested type)
        std::vector<Affine> C{Affine{}}; if (!nested) for (const Affine& x : meshmods::chainWorld(sc, meshmods::modChain(sc, *m, groupId))) C.push_back(x);
        for (const Affine& c : C) { const int o0 = int(P.size()); const bool flip = c.det() < 0;
          for (const Vec3& p : B.pos) { const Vec3 w = Gi.apply(c.apply(M.apply(p))); P.push_back(V3(w.x, w.y, w.z)); }
          for (int f = 0; f < B.faceCount(); f++) { std::vector<int> pg; for (int k = B.faceStart[size_t(f)]; k < B.faceStart[size_t(f) + 1]; k++) pg.push_back(o0 + B.faceVerts[size_t(k)]); if (flip) std::reverse(pg.begin(), pg.end()); polys.push_back(pg); } } }
      walk(*m); } };
  walk(*g); if (polys.empty()) return fail(QObject::tr("The Array group has no mesh in it"));
  V3 lo = P[0], hi = P[0]; for (auto& p : P) { lo = lo.cwiseMin(p); hi = hi.cwiseMax(p); } const double D = (hi - lo).norm();
  // (the pieces' points lying on each other — a half and its mirror meeting down the middle — made one)
  { const double wt = std::max(vs.value("weld").toBool(true) ? vs.value("weldDist").toDouble(0.001) : 0.0, 1e-5 * D); std::vector<int> rep(P.size());
    std::map<std::array<long long, 3>, std::vector<int>> grid; auto key = [&](const V3& p, int dx, int dy, int dz) { return std::array<long long, 3>{(long long)std::floor(p.x() / wt) + dx, (long long)std::floor(p.y() / wt) + dy, (long long)std::floor(p.z() / wt) + dz}; };
    for (size_t i = 0; i < P.size(); i++) { int hit = -1;
      for (int dx = -1; dx <= 1 && hit < 0; dx++) for (int dy = -1; dy <= 1 && hit < 0; dy++) for (int dz = -1; dz <= 1 && hit < 0; dz++) { auto f = grid.find(key(P[i], dx, dy, dz)); if (f == grid.end()) continue; for (int j : f->second) if ((P[size_t(j)] - P[i]).norm() <= wt) { hit = j; break; } }
      rep[i] = hit >= 0 ? hit : int(i); if (hit < 0) grid[key(P[i], 0, 0, 0)].push_back(int(i)); }
    for (auto& pg : polys) for (int& v : pg) v = rep[size_t(v)];
    verts.clear(); for (size_t i = 0; i < P.size(); i++) if (rep[i] == int(i)) verts.push_back(int(i)); }
  // the frame: y — the way the copies go (root to tip), x — the mirror's axis (or across), z — the rest, to the front
  auto e = [](int i) { V3 v = V3::Zero(); v(i) = 1; return v; };
  const V3 y = e(al) * (step > 0 ? 1.0 : -1.0); const double H = std::abs(step);
  // (z: the group's third axis — not along, not the mirror's — its + side the front, as the built-in sets are modelled)
  V3 z = mir ? e(3 - al - a) : (al == 2 ? e(0) : e(2));
  const V3 x = y.cross(z).normalized(); const QString kind = mir ? "mirror" : std::abs(turn) > 1e-6 ? "turn" : "shift";
  double ang = 0;
  if (kind == "turn") { const Affine T1 = meshmods::tileCopy(vs, 1); M3 L; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) L(i, j) = T1.L[i][j];
    const M3 F = (M3() << x.transpose(), y.transpose(), z.transpose()).finished(); const M3 Cn = F * L * F.transpose(); ang = std::atan2(Cn(2, 0), Cn(0, 0)); }
  const double tol = std::max(vs.value("weld").toBool(true) ? vs.value("weldDist").toDouble(0.001) : 0.0, 0.002 * D);
  std::vector<Aff> inner;   // (the inner copies in the braid's frame, a step = 1: L = F·L·Fᵀ, t = F·t / H — about the group's point)
  if (nested) { const M3 F = (M3() << x.transpose(), y.transpose(), z.transpose()).finished();
    for (const Affine& W : innerW) { const Affine Lg = Affine::mul(Gi, Affine::mul(W, G)); Aff A; M3 L; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) L(i, j) = Lg.L[i][j];
      A.L = F * L * F.transpose(); A.t = F * V3(Lg.t.x, Lg.t.y, Lg.t.z) / H; inner.push_back(A); } }
  return finishTemplate(P, verts, polys, V3::Zero(), x, y, z, H, kind, ang, tol, D, std::max(2, vs.value("count").toInt(6)), name, 0, inner);
}

QJsonArray builtinCustomTypes() {
  static const QJsonArray all = [] { QJsonArray a; for (const char* n : {"leaf", "beads"}) { QFile f(QString(":/braids/%1.json").arg(n)); if (f.open(QIODevice::ReadOnly)) { const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(); if (!o.isEmpty()) a.append(o); } } return a; }();
  return all;
}
QString customTypesFile() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/HairHarpy Presets/braid_types.json"; }
QJsonArray loadCustomTypes() { QFile f(customTypesFile()); if (!f.open(QIODevice::ReadOnly)) return {}; return QJsonDocument::fromJson(f.readAll()).array(); }
bool saveCustomTypes(const QJsonArray& a) {
  QDir().mkpath(QFileInfo(customTypesFile()).absolutePath()); QSaveFile f(customTypesFile());
  if (!f.open(QIODevice::WriteOnly)) return false; f.write(QJsonDocument(a).toJson(QJsonDocument::Compact)); return f.commit();
}
QString customTypeName(const Item& b) { const QJsonObject p = b.raw.value("p").toObject(); return p.value("preset").toString() == "custom" ? p.value("cseg").toObject().value("name").toString() : QString(); }

}  // namespace hm::braid
