#include "scene/Pose.h"
#include "scene/Edit.h"
#include "scene/Network.h"
#include <QJsonArray>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

namespace hm::pose {

namespace {

const double PI = 3.14159265358979323846;

struct Fr { Vec3 p, T, N, B; };

Vec3 tangentAt(const std::vector<Vec3>& P, size_t i) {
  const size_t n = P.size(); const Vec3 d = i == 0 ? P[1] - P[0] : i + 1 == n ? P[n - 1] - P[n - 2] : P[i + 1] - P[i - 1];
  return d.normalized();
}
Vec3 perpTo(const Vec3& v, const Vec3& T) { Vec3 x = v - T * v.dot(T); return x; }
// the minimal rotation taking unit a to unit b, applied to v
Vec3 rotateFromTo(const Vec3& a, const Vec3& b, const Vec3& v) {
  const Vec3 k = a.cross(b); const double s = k.length(), c = std::clamp(a.dot(b), -1.0, 1.0);
  if (s < 1e-12) return c > 0 ? v : v * -1.0;
  const Vec3 u = k / s; return v * c + u.cross(v) * s + u * (u.dot(v) * (1 - c));
}
// rotation-minimising frames along the samples (the double reflection method), the first normal given
std::vector<Fr> frames(const std::vector<Vec3>& P, const Vec3& N0) {
  const size_t n = P.size(); std::vector<Fr> F(n); if (n < 2) return F;
  std::vector<Vec3> T(n); for (size_t i = 0; i < n; i++) T[i] = tangentAt(P, i);
  Vec3 r = perpTo(N0, T[0]); if (r.lengthSq() < 1e-16) r = perpTo(Vec3(1, 0, 0), T[0]); if (r.lengthSq() < 1e-16) r = perpTo(Vec3(0, 0, 1), T[0]); r = r.normalized();
  for (size_t i = 0; i < n; i++) {
    F[i] = {P[i], T[i], r, T[i].cross(r).normalized()};
    if (i + 1 == n) break;
    const Vec3 v1 = P[i + 1] - P[i]; const double c1 = v1.dot(v1);
    if (c1 < 1e-24) continue;
    const Vec3 rL = r - v1 * (2 / c1 * v1.dot(r)), tL = T[i] - v1 * (2 / c1 * v1.dot(T[i]));
    const Vec3 v2 = T[i + 1] - tL; const double c2 = v2.dot(v2);
    r = c2 < 1e-24 ? rL : rL - v2 * (2 / c2 * v2.dot(rL));
    r = perpTo(r, T[i + 1]); r = r.lengthSq() > 1e-20 ? r.normalized() : F[i].N;
  }
  return F;
}
// the start's normal as the profile modifier takes it (tube framesAlong): out from the model's vertical axis through the
// centre, square to the curve (up when the curve runs out from the axis)
Vec3 headN0(const std::vector<Vec3>& P, const Vec3& cen) {
  const Vec3 T0 = tangentAt(P, 0), h(P[0].x - cen.x, 0, P[0].z - cen.z); Vec3 N = perpTo(h, T0);
  if (h.lengthSq() < 1e-12 || N.lengthSq() < 0.09 * h.lengthSq()) N = perpTo(Vec3(0, 1, 0), T0);
  if (N.lengthSq() < 1e-12) N = perpTo(Vec3(1, 0, 0), T0);
  return N.normalized();
}
Fr frameAt(const std::vector<Fr>& F, double x) {
  const double xc = std::clamp(x, 0.0, double(F.size() - 1)); const size_t i = std::min(size_t(std::floor(xc)), F.size() - 2); const double f = xc - double(i);
  Fr o; o.p = F[i].p.lerp(F[i + 1].p, f); o.T = F[i].T.lerp(F[i + 1].T, f).normalized();
  o.N = perpTo(F[i].N.lerp(F[i + 1].N, f), o.T).normalized(); o.B = o.T.cross(o.N).normalized(); return o;
}
// where q stands along the polyline: its nearest point (x — the sample index, fractional)
double project(const std::vector<Vec3>& P, const Vec3& q) {
  double best = 1e300, bx = 0;
  for (size_t i = 0; i + 1 < P.size(); i++) {
    const Vec3 d = P[i + 1] - P[i]; const double L = d.lengthSq(); const double f = L > 1e-24 ? std::clamp((q - P[i]).dot(d) / L, 0.0, 1.0) : 0;
    const double dd = (P[i] + d * f).distanceTo(q); if (dd < best) { best = dd; bx = double(i) + f; }
  }
  return bx;
}

struct Bind { int a; double x; Vec3 l; };                  // anchor; place along the core; offset (N, B, T) there
struct HBind { int c, a, which; Vec3 l; };                 // a curve's frozen handle at an anchor: which 0 — in, 1 — out
// a piece of a lock curve between two neighbouring anchors: where its points at ¼, ½, ¾ stood on the core at rest — the
// lock's own course between them, so an anchor added there goes onto the curve as it was, not a guess
// (depth: 0 — the curve's own piece, its three points exact; 1 — half of one: its middle exact (the parent's quarter point),
// its quarters guessed; 2 — a quarter: not split again — splitting on guessed points ran away, 543 anchors, the test of 28.11)
struct Piece { int c, a, b; Bind q[3]; int depth = 0; };
struct Data {
  int lock = -1, n = 0, rev = 0; double bend = 30; bool add = true;
  bool head = false; Vec3 cen;                               // (the head's middle the frames face out from — kept with the core)
  Vec3 N0; std::vector<Vec3> rest; std::vector<double> restLen; std::vector<Bind> b; std::vector<HBind> h;
  std::vector<Piece> pc; double tol = 0.002;                // (tol: how far a curve may leave the lock's course before an anchor is added — × the core's length)
  // (05.12, the author: "a core anchor picked — the lock's thickness set there": the lock's cross-section round the core scaled at
  // each core anchor (1 — as bound), smoothly between them; wrev — bumped when it changes, so the lock is put back from it)
  std::vector<double> w; int wrev = 0;
};

Data parse(const QJsonObject& P) {
  Data d; d.lock = P.value("lock").toInt(-1); d.n = P.value("n").toInt(); d.rev = P.value("rev").toInt();
  d.bend = std::clamp(P.value("bend").toDouble(30), 5.0, 90.0); d.add = P.value("add").toBool(true);
  const QJsonArray ce = P.value("cen").toArray(); if (ce.size() == 3) { d.head = true; d.cen = Vec3(ce[0].toDouble(), ce[1].toDouble(), ce[2].toDouble()); }
  const QJsonArray n0 = P.value("N0").toArray(); if (n0.size() == 3) d.N0 = Vec3(n0[0].toDouble(), n0[1].toDouble(), n0[2].toDouble());
  const QJsonArray r = P.value("rest").toArray(); for (int i = 0; i + 2 < r.size(); i += 3) d.rest.push_back(Vec3(r[i].toDouble(), r[i + 1].toDouble(), r[i + 2].toDouble()));
  for (size_t i = 0; i + 1 < d.rest.size(); i++) d.restLen.push_back(d.rest[i].distanceTo(d.rest[i + 1]));
  const QJsonArray b = P.value("b").toArray(); for (int i = 0; i + 4 < b.size(); i += 5) d.b.push_back({b[i].toInt(), b[i + 1].toDouble(), Vec3(b[i + 2].toDouble(), b[i + 3].toDouble(), b[i + 4].toDouble())});
  const QJsonArray h = P.value("h").toArray(); for (int i = 0; i + 5 < h.size(); i += 6) d.h.push_back({h[i].toInt(), h[i + 1].toInt(), h[i + 2].toInt(), Vec3(h[i + 3].toDouble(), h[i + 4].toDouble(), h[i + 5].toDouble())});
  const QJsonArray m = P.value("m").toArray();
  for (int i = 0; i + 15 < m.size(); i += 16) { Piece q{m[i].toInt(), m[i + 1].toInt(), m[i + 2].toInt(), {}, m[i + 15].toInt()};
    for (int k = 0; k < 3; k++) { const int o = i + 3 + 4 * k; q.q[k] = {0, m[o].toDouble(), Vec3(m[o + 1].toDouble(), m[o + 2].toDouble(), m[o + 3].toDouble())}; }
    d.pc.push_back(q); }
  d.tol = std::clamp(P.value("tol").toDouble(0.002), 0.0005, 0.05);
  for (const QJsonValue& x : P.value("w").toArray()) d.w.push_back(std::clamp(x.toDouble(1), 0.05, 10.0));
  d.wrev = P.value("wrev").toInt();
  return d;
}
QJsonObject write(const Data& d) {
  QJsonArray r, b, h;
  for (auto& p : d.rest) { r.append(p.x); r.append(p.y); r.append(p.z); }
  for (auto& e : d.b) { b.append(e.a); b.append(e.x); b.append(e.l.x); b.append(e.l.y); b.append(e.l.z); }
  for (auto& e : d.h) { h.append(e.c); h.append(e.a); h.append(e.which); h.append(e.l.x); h.append(e.l.y); h.append(e.l.z); }
  QJsonArray m; for (auto& q : d.pc) { m.append(q.c); m.append(q.a); m.append(q.b); for (auto& e : q.q) { m.append(e.x); m.append(e.l.x); m.append(e.l.y); m.append(e.l.z); } m.append(q.depth); }
  QJsonObject o{{"lock", d.lock}, {"n", d.n}, {"rev", d.rev}, {"bend", d.bend}, {"add", d.add}, {"tol", d.tol}, {"N0", QJsonArray{d.N0.x, d.N0.y, d.N0.z}}, {"rest", r}, {"b", b}, {"h", h}, {"m", m}};
  if (d.head) o.insert("cen", QJsonArray{d.cen.x, d.cen.y, d.cen.z});
  bool anyW = false; for (double x : d.w) if (std::abs(x - 1) > 1e-9) anyW = true;
  if (anyW) { QJsonArray w; for (double x : d.w) w.append(x); o.insert("w", w); }
  o.insert("wrev", d.wrev);
  return o;
}

bool specialGroup(const Item& g) {
  return g.raw.value("braidGroup").toBool() || g.raw.value("meshesGroup").toBool() || g.raw.value("collGroup").toBool() || g.raw.value("importGroup").toBool() || g.raw.value("hguide").isObject();
}
// the lock's own curves: under its group, not edge curves (made of others), not connectors, not discs' rings
std::vector<int> lockCurveIds(const Scene& sc, int gid) {
  std::vector<int> out;
  for (auto& [id, c] : sc.items) if (c.type == ItemType::Curve && !c.hasPath() && c.conn.isEmpty() && c.ring < 0 && c.anchors.size() >= 2 && sc.isDescendant(id, gid)) out.push_back(id);
  std::sort(out.begin(), out.end()); return out;
}
// the anchors that stay: attached to a connector, or on a curve outside the lock
std::set<int> pinned(const Scene& sc, const std::set<int>& lockC) {
  std::set<int> mine; for (int c : lockC) for (int a : sc.item(c)->anchors) mine.insert(a);
  std::set<int> out;
  for (int a : mine) if (const Anchor* A = sc.anchor(a); A && A->raw.value("at").isObject()) out.insert(a);
  for (auto& [id, c] : sc.items) if (c.type == ItemType::Curve && !lockC.count(id) && !c.hasPath() && !isCore(c)) for (int a : c.anchors) if (mine.count(a)) out.insert(a);
  return out;
}

// the core as it stands: its samples; its frames carried on from the rest's first normal
struct Cur { std::vector<Vec3> P; std::vector<Fr> F; };
Cur current(const Data& d, const std::vector<Vec3>& P) {
  Cur c; c.P = P; if (P.size() < 2 || d.rest.size() < 2) return c;
  const Vec3 n0 = d.head ? headN0(P, d.cen) : rotateFromTo(tangentAt(d.rest, 0), tangentAt(P, 0), d.N0);   // (out from the head, as the modifier; an old core — its start's normal turned as its tangent turned)
  c.F = frames(P, n0); return c;
}
double stretchAt(const Data& d, const Cur& c, double x) {
  if (d.restLen.empty() || c.P.size() < 2) return 1;
  const size_t i = std::min(size_t(std::clamp(x, 0.0, double(c.P.size() - 2))), std::min(d.restLen.size(), c.P.size() - 1) - 1);
  return d.restLen[i] > 1e-12 ? c.P[i].distanceTo(c.P[i + 1]) / d.restLen[i] : 1.0;
}
// the thickness at x: the core anchors' scales, eased between them (none set — 1)
double widthAt(const Data& d, const Cur& c, double x) {
  if (d.w.size() < 2 || c.P.size() < 2) return 1;
  const double spp = double(c.P.size() - 1) / double(d.w.size() - 1); if (!(spp > 0)) return 1;
  const double u = std::clamp(x / spp, 0.0, double(d.w.size() - 1)); const size_t k = std::min(size_t(u), d.w.size() - 2); const double f = u - double(k), e = f * f * (3 - 2 * f);
  return d.w[k] + (d.w[k + 1] - d.w[k]) * e;
}
Vec3 placeAt(const Data& d, const Cur& c, double x, const Vec3& l) {
  const Fr f = frameAt(c.F, x); const double w = widthAt(d, c, x); return f.p + f.N * (l.x * w) + f.B * (l.y * w) + f.T * (l.z * stretchAt(d, c, x));
}
Vec3 vecAt(const Data& d, const Cur& c, double x, const Vec3& l) {
  const Fr f = frameAt(c.F, x); const double w = widthAt(d, c, x); return f.N * (l.x * w) + f.B * (l.y * w) + f.T * (l.z * stretchAt(d, c, x));
}
// (bound where it stands now, on the core as it is now: back through the stretch and the thickness)
Bind bindNow(const Data& d, const Cur& c, int a, const Vec3& q) {
  const double x = project(c.P, q); const Fr f = frameAt(c.F, x); const Vec3 v = q - f.p; const double s = stretchAt(d, c, x), w = std::max(1e-6, widthAt(d, c, x));
  return {a, x, Vec3(v.dot(f.N) / w, v.dot(f.B) / w, v.dot(f.T) / (s > 1e-9 ? s : 1))};
}
Vec3 localVec(const Data& d, const Cur& c, double x, const Vec3& v) {
  const Fr f = frameAt(c.F, x); const double s = stretchAt(d, c, x), w = std::max(1e-6, widthAt(d, c, x)); return Vec3(v.dot(f.N) / w, v.dot(f.B) / w, v.dot(f.T) / (s > 1e-9 ? s : 1));
}

struct Mat { Vec3 c[3]; };                                  // (columns)
Mat ofFrame(const Fr& f) { return {{f.N, f.B, f.T}}; }
double relAngle(const Fr& ra, const Fr& rb, const Fr& ca, const Fr& cb) {
  // (how differently the core turns the lock at a and at b: rest a→b against now a→b)
  auto rel = [](const Fr& a, const Fr& b) { const Mat A = ofFrame(a), B = ofFrame(b); Mat R; for (int j = 0; j < 3; j++) R.c[j] = Vec3(A.c[0].dot(B.c[j]), A.c[1].dot(B.c[j]), A.c[2].dot(B.c[j])); return R; };
  const Mat R0 = rel(ra, rb), R1 = rel(ca, cb);
  double tr = 0; for (int j = 0; j < 3; j++) tr += R0.c[j].dot(R1.c[j]);
  return std::acos(std::clamp((tr - 1) / 2, -1.0, 1.0)) * 180 / PI;
}

struct RT { int rev = -1, wrev = 0, passes = 0; QByteArray sig, refined; bool init = false; Data d; std::vector<Fr> restF; std::unordered_map<int, Vec3> placed; };
std::map<int, RT>& cache() { static std::map<int, RT> m; return m; }

QByteArray sigOf(const std::vector<Vec3>& P) { return QByteArray(reinterpret_cast<const char*>(P.data()), qsizetype(P.size() * sizeof(Vec3))); }

// every anchor and frozen handle of the lock bound to the core as it is now (the rest: the core now)
void bindAll(Scene& sc, Item& core, const std::vector<Vec3>& P, const QJsonObject& keep) {
  Data d = parse(keep); d.lock = keep.value("lock").toInt(-1); d.n = int(core.anchors.size()); d.rev = keep.value("rev").toInt() + 1;
  d.w.clear(); d.wrev++;                                     // (the lock as it is now — its thickness too — is the rest)
  d.rest = P; d.restLen.clear(); for (size_t i = 0; i + 1 < P.size(); i++) d.restLen.push_back(P[i].distanceTo(P[i + 1]));
  if (d.head) d.N0 = headN0(P, d.cen);
  else { const Vec3 T0 = tangentAt(P, 0); Vec3 n0 = perpTo(Vec3(0, 0, 1), T0); if (n0.lengthSq() < 1e-8) n0 = perpTo(Vec3(1, 0, 0), T0); d.N0 = n0.normalized(); }
  Cur c; c.P = P; c.F = frames(P, d.N0);
  const auto ids = lockCurveIds(sc, d.lock); const std::set<int> lockC(ids.begin(), ids.end()); const auto pin = pinned(sc, lockC);
  d.b.clear(); d.h.clear(); std::set<int> done;
  for (int cid : ids) for (int a : sc.item(cid)->anchors) if (!pin.count(a) && done.insert(a).second) if (const Anchor* A = sc.anchor(a)) d.b.push_back(bindNow(d, c, a, A->pos));
  std::unordered_map<int, double> xs; for (auto& e : d.b) xs[e.a] = e.x;
  for (int cid : ids) for (auto& [a, ho] : sc.item(cid)->ovr) { auto f = xs.find(a); if (f == xs.end()) continue;
    if (ho.in) d.h.push_back({cid, a, 0, localVec(d, c, f->second, *ho.in)}); if (ho.out) d.h.push_back({cid, a, 1, localVec(d, c, f->second, *ho.out)}); }
  d.pc.clear();
  for (int cid : ids) { const Item* cv = sc.item(cid); if (cv->closed) continue; const CurveSampling S = sampleCurveFull(sc, *cv); const size_t n = cv->anchors.size();
    if (S.p.size() != (n - 1) * 24 + 1) continue;
    for (size_t k = 0; k + 1 < n; k++) { Piece q{cid, cv->anchors[k], cv->anchors[k + 1], {}, 0}; for (int j = 0; j < 3; j++) q.q[j] = bindNow(d, c, 0, S.p[k * 24 + size_t(6 * (j + 1))]); d.pc.push_back(q); } }
  core.raw.insert("pose", write(d));
  cache().erase(core.id);
}

}  // namespace

bool isCore(const Item& c) { return c.type == ItemType::Curve && c.conn == "pose"; }

int lockOf(const Scene& sc, int item) {
  const Item* it = sc.item(item); if (!it) return -1;
  if (isCore(*it)) return sc.item(it->raw.value("pose").toObject().value("lock").toInt(-1)) ? it->raw.value("pose").toObject().value("lock").toInt(-1) : -1;
  if (it->type == ItemType::Cocoon) { const QString src = it->raw.value("src").toString(); for (auto& [id, g] : sc.items) if (g.type == ItemType::Group && g.name == src) return id; return -1; }
  for (const Item* g = it; g; g = g->parent >= 0 ? sc.item(g->parent) : nullptr) {
    if (g->type != ItemType::Group) continue;
    if (specialGroup(*g)) return -1;
    return lockCurveIds(sc, g->id).empty() ? -1 : g->id;
  }
  return -1;
}

int coreOf(const Scene& sc, int lock) {
  for (auto& [id, c] : sc.items) if (isCore(c) && c.raw.value("pose").toObject().value("lock").toInt(-1) == lock) return id;
  return -1;
}
std::vector<int> cores(const Scene& sc) { std::vector<int> out; for (auto& [id, c] : sc.items) if (isCore(c)) out.push_back(id); return out; }

QString makeCore(Scene& sc, const CurveCache& cc, int lock, const Vec3& center, int* coreOut) {
  const Item* g = sc.item(lock); if (!g) return QObject::tr("!Select a lock (its group, a curve or a wall of it)");
  if (const int k = coreOf(sc, lock); k >= 0) { if (coreOut) *coreOut = k; return QObject::tr("%1 has its core already").arg(g->name); }
  const auto ids = lockCurveIds(sc, lock); if (ids.empty()) return QObject::tr("!%1 has no curves").arg(g->name);
  // the strands root → tip (the higher end first); the long ones averaged by their length: the lock's middle line
  std::vector<std::vector<Vec3>> strands;
  { std::vector<int> net; for (int id : ids) if (edit::segNetCurve(*sc.item(id))) net.push_back(id);
    const std::set<int> set(ids.begin(), ids.end());
    for (auto& p : edit::pathsFor(sc, cc, net, true)) { bool ok = true; for (auto& s : p) if (!set.count(s.c)) ok = false; if (ok) strands.push_back(edit::pathPts(sc, cc, p)); }
    if (strands.empty()) for (int id : ids) if (auto f = cc.find(id); f != cc.end() && f->second.p.size() >= 2) strands.push_back(f->second.p); }
  auto lenOf = [](const std::vector<Vec3>& P) { double s = 0; for (size_t i = 1; i < P.size(); i++) s += P[i].distanceTo(P[i - 1]); return s; };
  double mx = 0; for (auto& s : strands) mx = std::max(mx, lenOf(s)); if (!(mx > 0)) return QObject::tr("!%1: its curves have no length").arg(g->name);
  const int K = 120; std::vector<Vec3> mid(K + 1); int used = 0;
  for (auto& s : strands) {
    if (lenOf(s) < 0.5 * mx || s.size() < 2) continue;
    std::vector<Vec3> P = s; if (P.front().y < P.back().y) std::reverse(P.begin(), P.end());
    std::vector<double> L{0}; for (size_t i = 1; i < P.size(); i++) L.push_back(L.back() + P[i].distanceTo(P[i - 1]));
    size_t j = 1; for (int k = 0; k <= K; k++) { const double t = L.back() * k / K; while (j + 1 < P.size() && L[j] < t) j++; const double h = L[j] - L[j - 1]; mid[size_t(k)] += P[j - 1].lerp(P[j], h > 0 ? std::clamp((t - L[j - 1]) / h, 0.0, 1.0) : 0); }
    used++; }
  if (!used) return QObject::tr("!%1: no strand to follow").arg(g->name);
  for (auto& p : mid) p = p / double(used);
  // its anchors: evenly along it — more where it turns
  double turn = 0; for (int k = 1; k < K; k++) { const Vec3 a = (mid[size_t(k)] - mid[size_t(k - 1)]).normalized(), b = (mid[size_t(k + 1)] - mid[size_t(k)]).normalized(); turn += std::acos(std::clamp(a.dot(b), -1.0, 1.0)); }
  const int na = std::clamp(5 + int(turn * 180 / PI / 35), 5, 12);
  std::vector<double> L{0}; for (int k = 1; k <= K; k++) L.push_back(L.back() + mid[size_t(k)].distanceTo(mid[size_t(k - 1)]));
  std::vector<int> as; size_t j = 1;
  for (int q = 0; q < na; q++) { const double t = L.back() * q / (na - 1); while (j + 1 < mid.size() && L[j] < t) j++; const double h = L[j] - L[j - 1];
    as.push_back(sc.addAnchor(mid[j - 1].lerp(mid[j], h > 0 ? std::clamp((t - L[j - 1]) / h, 0.0, 1.0) : 0)).id); }
  Item& c = sc.addItem(ItemType::Curve, -1, QObject::tr("%1 core").arg(g->name));
  c.anchors = as; c.conn = "pose"; c.raw.insert("conn", "pose"); c.round = 0.6; c.fair = 0; c.roundSet = c.fairSet = true;
  const int cid = c.id; sc.reindex();
  Item& core = *sc.item(cid);
  const CurveSampling S = sampleCurveFull(sc, core);
  bindAll(sc, core, S.p, QJsonObject{{"lock", lock}, {"rev", 0}, {"bend", 30}, {"add", true}, {"cen", QJsonArray{center.x, center.y, center.z}}});
  if (coreOut) *coreOut = cid;
  return QObject::tr("%1: a core with %2 anchors — move them (or Move / Rotate them), the lock follows").arg(core.name).arg(na);
}

QString rebind(Scene& sc, const CurveCache& cc, int coreId) {
  Item* core = sc.item(coreId); if (!core || !isCore(*core)) return QObject::tr("!Select a lock's core");
  auto f = cc.find(coreId); const std::vector<Vec3> P = f != cc.end() && f->second.p.size() >= 2 ? f->second.p : sampleCurveFull(sc, *core).p;
  bindAll(sc, *core, P, core->raw.value("pose").toObject());
  return QObject::tr("%1: the lock as it is now is its rest pose").arg(core->name);
}

void setOption(Scene& sc, int coreId, const QString& key, const QJsonValue& v) {
  Item* core = sc.item(coreId); if (!core) return; QJsonObject p = core->raw.value("pose").toObject(); p.insert(key, v);
  p.insert("rev", p.value("rev").toInt() + 1); core->raw.insert("pose", p);   // (a new revision: the cached binding read again, the option with it)
}

void setWidth(Scene& sc, int coreId, const std::vector<int>& anchors, double w) {
  Item* core = sc.item(coreId); if (!core || !isCore(*core)) return;
  QJsonObject P = core->raw.value("pose").toObject(); const int n = int(core->anchors.size()); if (n < 2) return;
  QJsonArray old = P.value("w").toArray(); QJsonArray nw;
  for (int k = 0; k < n; k++) { double v = k < old.size() ? old[k].toDouble(1) : 1.0;
    if (std::find(anchors.begin(), anchors.end(), core->anchors[size_t(k)]) != anchors.end()) v = std::clamp(w, 0.05, 10.0);
    nw.append(v); }
  P.insert("w", nw); P.insert("wrev", P.value("wrev").toInt() + 1); core->raw.insert("pose", P);
}

double widthOf(const Scene& sc, int coreId, int anchor) {
  const Item* core = sc.item(coreId); if (!core) return 1; const auto f = std::find(core->anchors.begin(), core->anchors.end(), anchor); if (f == core->anchors.end()) return 1;
  const QJsonArray w = core->raw.value("pose").toObject().value("w").toArray(); const int k = int(f - core->anchors.begin());
  return k < w.size() ? w[k].toDouble(1) : 1.0;
}

double coreLength(const Scene& sc, const CurveCache& cc, int core) {
  const Item* c = sc.item(core); if (!c) return 0; auto f = cc.find(core); const std::vector<Vec3> P = f != cc.end() && f->second.p.size() >= 2 ? f->second.p : sampleCurveFull(sc, *c).p;
  double L = 0; for (size_t i = 1; i < P.size(); i++) L += P[i].distanceTo(P[i - 1]); return L;
}

int simplify(Scene& sc, int lock, double tol) {
  const auto ids = lockCurveIds(sc, lock); const std::set<int> lockC(ids.begin(), ids.end()); const auto pin = pinned(sc, lockC);
  std::set<int> inPath; for (auto& [id, c] : sc.items) if (c.type == ItemType::Curve && c.hasPath()) for (auto& st : c.path) { inPath.insert(st[1]); inPath.insert(st[2]); }
  // (how far the curve as it was strays from it without the anchor: each old sample to the nearest of the new polyline, near
  // the same share of its length)
  auto strays = [&](const std::vector<Vec3>& A, const std::vector<Vec3>& B) {
    double worst = 0; const size_t nb = B.size(); if (nb < 2) return 1e300;
    for (size_t i = 0; i < A.size(); i += 2) { const size_t c = size_t(double(i) / double(std::max<size_t>(1, A.size() - 1)) * double(nb - 1)); const size_t lo = c > 60 ? c - 60 : 0, hi = std::min(nb - 1, c + 60);
      double dm = 1e300; for (size_t j = lo; j < hi; j++) { const Vec3 e = B[j + 1] - B[j]; const double L = e.lengthSq(); const double t = L > 1e-24 ? std::clamp((A[i] - B[j]).dot(e) / L, 0.0, 1.0) : 0; dm = std::min(dm, A[i].distanceTo(B[j] + e * t)); }
      worst = std::max(worst, dm); if (worst > tol) break; }
    return worst; };
  int removed = 0;
  for (int pass = 0; pass < 6; pass++) {
    bool any = false; std::vector<int> cand; for (int cid : ids) for (int a : sc.item(cid)->anchors) cand.push_back(a);
    std::sort(cand.begin(), cand.end()); cand.erase(std::unique(cand.begin(), cand.end()), cand.end());
    for (int a : cand) {
      if (pin.count(a) || inPath.count(a) || !sc.anchor(a)) continue;
      std::vector<int> where; bool ok = true;
      for (int cid : ids) { const Item* c = sc.item(cid); const auto f = std::find(c->anchors.begin(), c->anchors.end(), a); if (f == c->anchors.end()) continue;
        const size_t k = size_t(f - c->anchors.begin()); if (c->closed || k == 0 || k + 1 == c->anchors.size() || c->ovr.count(a) || c->anchors.size() <= 3) ok = false; where.push_back(cid); }
      if (!ok || where.empty()) continue;
      for (int cid : where) { Item* c = sc.item(cid); const CurveSampling S0 = sampleCurveFull(sc, *c); const auto keep = c->anchors;
        c->anchors.erase(std::find(c->anchors.begin(), c->anchors.end(), a)); const CurveSampling S1 = sampleCurveFull(sc, *c); c->anchors = keep;
        if (strays(S0.p, S1.p) > tol) { ok = false; break; } }
      if (!ok) continue;
      for (int cid : where) { Item* c = sc.item(cid); c->anchors.erase(std::find(c->anchors.begin(), c->anchors.end(), a)); }
      bool used = false; for (auto& [id, c] : sc.items) if (c.type == ItemType::Curve && std::find(c.anchors.begin(), c.anchors.end(), a) != c.anchors.end()) used = true;
      if (!used) sc.anchors.erase(a);
      removed++; any = true;
    }
    if (!any) break;
  }
  if (removed) sc.reindex();
  return removed;
}

QString debugPieces(const Scene& sc, const CurveCache& cc, int coreId, const QString& curveName) {
  const Item* core = sc.item(coreId); if (!core) return "no core"; const Data d = parse(core->raw.value("pose").toObject());
  auto ci = cc.find(coreId); if (ci == cc.end()) return "no core samples"; const Cur C = current(d, ci->second.p);
  double coreLen = 0; for (size_t i = 1; i < C.P.size(); i++) coreLen += C.P[i].distanceTo(C.P[i - 1]);
  std::unordered_map<int, Bind> bi; for (auto& e : d.b) bi[e.a] = e;
  QStringList out; out << QString("core %1 tol %2 pieces %3").arg(coreLen, 0, 'f', 1).arg(d.tol * coreLen, 0, 'f', 2).arg(d.pc.size());
  for (int cId : lockCurveIds(sc, d.lock)) { const Item* c = sc.item(cId); if (c->name != curveName) continue; auto f = cc.find(cId); const size_t n = c->anchors.size();
    if (f == cc.end() || f->second.p.size() != (n - 1) * 24 + 1) { out << "stale size"; continue; }
    for (size_t k = 0; k + 1 < n; k++) { const int a = c->anchors[k], b = c->anchors[k + 1];
      const Anchor* A = sc.anchor(a); const Anchor* B = sc.anchor(b); const double gap = A ? (A->pos - f->second.p[k * 24]).length() : -1;
      if (!bi.count(a) || !bi.count(b)) { out << QString("%1: unbound").arg(k); continue; }
      int pi = -1; bool rev = false; for (size_t i = 0; i < d.pc.size(); i++) { const Piece& q = d.pc[i]; if (q.c != cId) continue; if (q.a == a && q.b == b) { pi = int(i); break; } if (q.a == b && q.b == a) { pi = int(i); rev = true; break; } }
      Bind q[3]; const Bind ea = bi[a], eb = bi[b];
      if (pi >= 0) for (int j = 0; j < 3; j++) q[j] = d.pc[size_t(pi)].q[rev ? 2 - j : j]; else { q[1] = {0, (ea.x + eb.x) / 2, (ea.l + eb.l) * 0.5}; q[0] = {0, (ea.x + q[1].x) / 2, (ea.l + q[1].l) * 0.5}; q[2] = {0, (q[1].x + eb.x) / 2, (q[1].l + eb.l) * 0.5}; }
      double err = 0, turn = 0; const Vec3 I[5] = {A->pos, placeAt(d, C, q[0].x, q[0].l), placeAt(d, C, q[1].x, q[1].l), placeAt(d, C, q[2].x, q[2].l), B->pos};
      for (int j = 0; j < 3; j++) err = std::max(err, f->second.p[k * 24 + size_t(6 * (j + 1))].distanceTo(I[j + 1]));
      for (int j = 0; j < 4; j++) { const Vec3 u = I[j + 1] - I[j], w = f->second.p[k * 24 + size_t(6 * (j + 1))] - f->second.p[k * 24 + size_t(6 * j)]; if (u.lengthSq() > 1e-12 && w.lengthSq() > 1e-12) turn = std::max(turn, std::acos(std::clamp(u.normalized().dot(w.normalized()), -1.0, 1.0)) * 180 / PI); }
      out << QString("%1: piece %2 err %3 turn %4 len %5 gap %6").arg(k).arg(pi >= 0 ? QString("d%1").arg(d.pc[size_t(pi)].depth) : QString("lin")).arg(err, 0, 'f', 2).arg(turn, 0, 'f', 1).arg(A->pos.distanceTo(B->pos), 0, 'f', 1).arg(gap, 0, 'f', 3); } }
  return out.join(" | ");
}

std::vector<int> sync(Scene& sc, const CurveCache& cc, std::vector<int>* relinked, bool settled, bool* more) {
  std::vector<int> moved; std::set<int> alive;
  const double eps = 1e-6 * std::max(1.0, sc.bounds().empty() ? 1.0 : sc.bounds().size().length());
  for (int cid : cores(sc)) {
    alive.insert(cid);
    Item* core = sc.item(cid); const QJsonObject PJ = core->raw.value("pose").toObject();
    const int lock = PJ.value("lock").toInt(-1); if (!sc.item(lock)) continue;
    auto ci = cc.find(cid); if (ci == cc.end() || ci->second.p.size() < 2) continue;
    const std::vector<Vec3>& P = ci->second.p;
    // (the core's anchors added or taken off: the lock bound to it anew, as it is now)
    if (PJ.value("n").toInt() != int(core->anchors.size()) || PJ.value("rest").toArray().size() != int(P.size() * 3)) { bindAll(sc, *core, P, PJ); continue; }
    RT& R = cache()[cid];
    if (R.rev != PJ.value("rev").toInt() || R.d.lock != lock) { R = RT{}; R.d = parse(PJ); R.rev = R.d.rev; R.wrev = R.d.wrev; R.restF = frames(R.d.rest, R.d.head ? headN0(R.d.rest, R.d.cen) : R.d.N0); }
    // (the thickness changed at the core's anchors: the lock put back from its binding with it — not taken as a move by hand)
    bool reshape = false;
    if (const int wr = PJ.value("wrev").toInt(); wr != R.wrev) { const Data nd = parse(PJ); R.d.w = nd.w; R.d.wrev = nd.wrev; R.wrev = wr; reshape = R.init; }
    Data& d = R.d; const Cur C = current(d, P); if (C.F.size() != P.size() || R.restF.size() != P.size()) continue;
    const QByteArray sig = sigOf(P); bool dirty = false;
    if (sig != R.sig || reshape) R.passes = 0;
    std::unordered_map<int, size_t> bi; for (size_t i = 0; i < d.b.size(); i++) bi[d.b[i].a] = i;
    // (the core left as it is, nothing dragged: where it bends a lock curve's piece too far, an anchor added — once per pose)
    if (R.init && sig == R.sig && settled && d.add && R.refined != sig) {
      double coreLen = 0; for (size_t i = 1; i < P.size(); i++) coreLen += P[i].distanceTo(P[i - 1]);
      const double tol = d.tol * coreLen; bool stale = false, inserted = false;
      auto lin = [](const Bind& x, const Bind& y) { return Bind{0, (x.x + y.x) / 2, (x.l + y.l) * 0.5}; };
      auto pieceOf = [&](int c, int a, int b, bool& rev) -> int { for (size_t i = 0; i < d.pc.size(); i++) { const Piece& q = d.pc[i]; if (q.c != c) continue;
          if (q.a == a && q.b == b) { rev = false; return int(i); } if (q.a == b && q.b == a) { rev = true; return int(i); } } return -1; };
      for (int cId : lockCurveIds(sc, lock)) {
        Item* c = sc.item(cId); if (c->closed || c->anchors.size() >= 160) continue;
        // (the curve as drawn now: only once it has been rebuilt for the core as it is — else next frame)
        auto f = cc.find(cId); const size_t n = c->anchors.size();
        if (f == cc.end() || f->second.p.size() != (n - 1) * 24 + 1) { stale = true; continue; }
        bool fresh = true; for (size_t k = 0; k < n && fresh; k++) if (const Anchor* A = sc.anchor(c->anchors[k]); A && (A->pos - f->second.p[k * 24]).lengthSq() > eps * eps * 1e4) fresh = false;
        if (!fresh) { stale = true; continue; }
        for (size_t k = 0; k + 1 < n; k++) {
          const int a = c->anchors[k], b = c->anchors[k + 1]; auto fa = bi.find(a), fb = bi.find(b); if (fa == bi.end() || fb == bi.end()) continue;
          const Bind ea = d.b[fa->second], eb = d.b[fb->second];
          if (sc.anchor(a) && sc.anchor(b) && sc.anchor(a)->pos.distanceTo(sc.anchor(b)->pos) < 0.01 * coreLen) continue;   // (crowded anchors fold a curve)
          bool rev = false; const int pi = pieceOf(cId, a, b, rev);
          if (pi < 0 || d.pc[size_t(pi)].depth >= 2) continue;     // (no exact point of the lock's course left to put an anchor on)
          const int depth = d.pc[size_t(pi)].depth;
          Bind q[3]; for (int j = 0; j < 3; j++) q[j] = d.pc[size_t(pi)].q[rev ? 2 - j : j];
          // (how far the curve's middle has left where the lock's own middle there goes with the core)
          double err = 0; for (int j = 0; j < 3; j++) if (depth == 0 || j == 1) err = std::max(err, f->second.p[k * 24 + size_t(6 * (j + 1))].distanceTo(placeAt(d, C, q[j].x, q[j].l)));   // (at ¼, ½, ¾ — a bend near an anchor too; a half: its exact middle only)
          // (and how far its course has turned off the lock's own: the chords anchor → ¼ → ½ → ¾ → anchor, each against the
          // same of the lock's course — a corner shifts a curve little but shows)
          double turn = 0;
          if (depth == 0) { const Vec3 I[5] = {sc.anchor(a)->pos, placeAt(d, C, q[0].x, q[0].l), placeAt(d, C, q[1].x, q[1].l), placeAt(d, C, q[2].x, q[2].l), sc.anchor(b)->pos};
            for (int j = 0; j < 4; j++) { const Vec3 u = I[j + 1] - I[j], w = f->second.p[k * 24 + size_t(6 * (j + 1))] - f->second.p[k * 24 + size_t(6 * j)];
              if (u.lengthSq() > 1e-12 && w.lengthSq() > 1e-12) turn = std::max(turn, std::acos(std::clamp(u.normalized().dot(w.normalized()), -1.0, 1.0)) * 180 / PI); } }
          if (err <= tol && turn <= 8) continue;
          Bind m = q[1]; Anchor& N = sc.addAnchor(placeAt(d, C, m.x, m.l)); m.a = N.id;
          bi[m.a] = d.b.size(); d.b.push_back(m); R.placed[m.a] = N.pos; moved.push_back(m.a);
          // (into every curve of the lock running from a to b — welded trunks stay one; each one's piece split in two, their
          // own quarter points the halves' middles)
          for (int oId : lockCurveIds(sc, lock)) { Item* oc = sc.item(oId); auto& OA = oc->anchors;
            for (size_t r2 = 0; r2 + 1 < OA.size(); r2++) { if (!((OA[r2] == a && OA[r2 + 1] == b) || (OA[r2] == b && OA[r2 + 1] == a))) continue;
              const int from = OA[r2], to = OA[r2 + 1]; OA.insert(OA.begin() + long(r2 + 1), m.a); inserted = true;
              bool rv = false; const int pj = pieceOf(oId, from, to, rv);
              if (pj >= 0) { const Piece P0 = d.pc[size_t(pj)]; const Bind fa2 = d.b[bi[from]], fb2 = d.b[bi[to]]; Bind Q[3]; for (int j = 0; j < 3; j++) Q[j] = P0.q[rv ? 2 - j : j];
                const int nd = P0.depth == 0 ? 1 : 2; d.pc.erase(d.pc.begin() + pj);
                d.pc.push_back({oId, from, m.a, {lin(fa2, Q[0]), Q[0], lin(Q[0], m)}, nd}); d.pc.push_back({oId, m.a, to, {lin(m, Q[2]), Q[2], lin(Q[2], fb2)}, nd}); }
              for (auto& h : d.h) if (h.c == oId && ((h.a == from && h.which == 1) || (h.a == to && h.which == 0))) {   // (the frozen handles toward it: half as long)
                h.l = h.l * 0.5; if (auto o = oc->ovr.find(h.a); o != oc->ovr.end()) { auto& v = h.which ? o->second.out : o->second.in; if (v) v = *v * 0.5; } }
              if (relinked) relinked->push_back(oId); break; } }
          c = sc.item(cId); dirty = true; stale = true;              // (the curve changed: its next pieces judged once it is drawn again)
          break; }
      }
      if (!stale) R.refined = sig;                                // (every curve drawn for this pose and none left too far off: done)
      // (not done yet: another frame asked for — nothing else draws one once the pointer rests, and the lock stayed cut
      // straight where the core bent (the session of 05.12: pieces 13 units off, the tolerance 4); a bound on the frames)
      else if (more && ++R.passes < 600) *more = true;
      // (the edge curves laid along the lock's curves — the walls' sides — take the added anchors too, as after any edit: else
      // their handles found no curve with their old pair of anchors and went straight — the lock's edge cut across its curl
      // as a flat wedge, the session of 05.12; saved and opened again it was right)
      if (inserted) { std::vector<int> si, sa; CurveCache none; Network net(sc, none, si, sa); net.repairPathCurves(); }
      if (inserted || (relinked && !relinked->empty())) sc.reindex();
    }
    if (R.init && sig == R.sig && !reshape) {
      // the core as it was: anchors of the lock moved by hand are bound again where they are; new ones bound
      for (auto& e : d.b) { const Anchor* A = sc.anchor(e.a); if (!A) continue; auto pl = R.placed.find(e.a);
        if (pl != R.placed.end() && (pl->second - A->pos).lengthSq() > eps * eps) { e = bindNow(d, C, e.a, A->pos); pl->second = A->pos; dirty = true; } }
      const auto ids = lockCurveIds(sc, lock); const std::set<int> lockC(ids.begin(), ids.end());
      bool fresh = false; for (int c : ids) for (int a : sc.item(c)->anchors) if (!bi.count(a)) fresh = true;
      if (fresh) { const auto pin = pinned(sc, lockC);
        for (int c : ids) for (int a : sc.item(c)->anchors) if (!bi.count(a) && !pin.count(a)) if (const Anchor* A = sc.anchor(a)) { bi[a] = d.b.size(); d.b.push_back(bindNow(d, C, a, A->pos)); R.placed[a] = A->pos; dirty = true; } }
      // (frozen handles changed by hand: bound again)
      for (auto& h : d.h) { const Item* c = sc.item(h.c); auto f = bi.find(h.a); if (!c || f == bi.end()) continue; auto o = c->ovr.find(h.a); if (o == c->ovr.end()) continue;
        const std::optional<Vec3>& v = h.which ? o->second.out : o->second.in; if (!v) continue;
        const Vec3 want = vecAt(d, C, d.b[f->second].x, h.l); if ((want - *v).lengthSq() > eps * eps) { h.l = localVec(d, C, d.b[f->second].x, *v); dirty = true; } }
    } else {
      // the core moved: every bound anchor and frozen handle put back from its binding (on the first look — after opening,
      // after an undo — one standing elsewhere than its binding puts it was moved by hand: bound again instead)
      for (auto& e : d.b) { Anchor* A = sc.anchor(e.a); if (!A) continue; const Vec3 q = placeAt(d, C, e.x, e.l);
        if (!R.init && (q - A->pos).lengthSq() > eps * eps * 1e4) { e = bindNow(d, C, e.a, A->pos); dirty = true; R.placed[e.a] = A->pos; continue; }
        if ((q - A->pos).lengthSq() > eps * eps) { A->pos = q; moved.push_back(e.a); } R.placed[e.a] = A->pos; }
      for (auto& h : d.h) { Item* c = sc.item(h.c); auto f = bi.find(h.a); if (!c || f == bi.end()) continue; auto o = c->ovr.find(h.a); if (o == c->ovr.end()) continue;
        std::optional<Vec3>& v = h.which ? o->second.out : o->second.in; if (!v) continue; const Vec3 w = vecAt(d, C, d.b[f->second].x, h.l);
        if ((w - *v).lengthSq() > eps * eps) { v = w; moved.push_back(h.a); } }
    }
    R.sig = sig; R.init = true;
    if (dirty) { d.rev++; R.rev = d.rev; core->raw.insert("pose", write(d)); }
  }
  for (auto it = cache().begin(); it != cache().end();) { if (!alive.count(it->first)) it = cache().erase(it); else ++it; }
  return moved;
}

}  // namespace hm::pose
