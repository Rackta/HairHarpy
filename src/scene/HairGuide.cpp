#include <set>
#include "scene/HairGuide.h"
#include "scene/Edit.h"
#include "scene/Crown.h"
#include "scene/Scene.h"
#include "scene/Walls.h"
#include "scene/Display.h"
#include <QBuffer>
#include <QJsonArray>
#include <QObject>
#include <algorithm>
#include <cmath>
#include <climits>

namespace hm::hguide {

namespace {
const double PI = 3.14159265358979323846;
QJsonArray vecs(const std::vector<Vec3>& v) { QJsonArray a; for (const Vec3& p : v) { a.append(p.x); a.append(p.y); a.append(p.z); } return a; }
std::vector<Vec3> vecsOf(const QJsonArray& a) { std::vector<Vec3> v; for (int i = 0; i + 2 < a.size(); i += 3) v.push_back({a[i].toDouble(), a[i + 1].toDouble(), a[i + 2].toDouble()}); return v; }

Vec3 cr(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, double t) {
  const double t2 = t * t, t3 = t2 * t;
  return (p1 * 2 + (p2 - p0) * t + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * t2 + (p1 * 3 - p0 - p2 * 3 + p3) * t3) * 0.5;
}
// a grid's point with ghost points past its ends (the line carried on straight)
Vec3 gridAt(const std::function<Vec3(int, int)>& P, int nc, int nr, int i, int j) {
  auto col = [&](int jj) -> Vec3 {
    if (i < 0) return P(0, jj) * 2 - P(std::min(1, nc - 1), jj);
    if (i >= nc) return P(nc - 1, jj) * 2 - P(std::max(0, nc - 2), jj);
    return P(i, jj); };
  if (j < 0) return col(0) * 2 - col(std::min(1, nr - 1));
  if (j >= nr) return col(nr - 1) * 2 - col(std::max(0, nr - 2));
  return col(j);
}
Vec3 evalGrid(const std::function<Vec3(int, int)>& P, int nc, int nr, double u, double v) {
  const double x = clamp(u, 0, 1) * (nc - 1), y = clamp(v, 0, 1) * (nr - 1);
  const int i = std::clamp(int(std::floor(x)), 0, std::max(0, nc - 2)), j = std::clamp(int(std::floor(y)), 0, std::max(0, nr - 2));
  const double tx = x - i, ty = y - j;
  Vec3 r[4]; for (int k = 0; k < 4; k++) { const int jj = j - 1 + k;
    r[k] = cr(gridAt(P, nc, nr, i - 1, jj), gridAt(P, nc, nr, i, jj), gridAt(P, nc, nr, i + 1, jj), gridAt(P, nc, nr, i + 2, jj), tx); }
  return cr(r[0], r[1], r[2], r[3], ty);
}
std::vector<Vec3> resampleN(const std::vector<Vec3>& Q, int n) {
  if (Q.size() < 2) return std::vector<Vec3>(size_t(n), Q.empty() ? Vec3() : Q[0]);
  std::vector<double> L{0}; for (size_t i = 1; i < Q.size(); i++) L.push_back(L.back() + Q[i].distanceTo(Q[i - 1]));
  const double T = L.back() > 0 ? L.back() : 1; std::vector<Vec3> out; size_t j = 0;
  for (int k = 0; k < n; k++) {
    const double s = T * k / (n - 1); while (j + 2 < Q.size() && L[j + 1] < s) j++;
    const double g = L[j + 1] - L[j]; out.push_back(Q[j].lerp(Q[j + 1], g > 0 ? clamp((s - L[j]) / g, 0, 1) : 0)); }
  return out;
}
double polyLen(const std::vector<Vec3>& Q) { double s = 0; for (size_t i = 1; i < Q.size(); i++) s += Q[i].distanceTo(Q[i - 1]); return s; }

struct Preset { double phi0, phi1, th0, th1, hang; };   // (degrees round the head from the front; from the top down; × the head's height below it)
Preset presetOf(const QString& k) {
  if (k == "sideL") return {62, 122, 22, 92, 0.55};
  if (k == "sideR") return {-122, -62, 22, 92, 0.55};
  if (k == "back") return {112, 248, 8, 108, 0.8};
  return {-62, 62, 14, 72, 0.3};                         // bangs
}

void fixSign(Guide& g) {
  Vec3 du = at(g, 0.55, 0.5) - at(g, 0.45, 0.5), dv = at(g, 0.5, 0.55) - at(g, 0.5, 0.45);
  g.nsign = 1; Vec3 n = du.cross(dv); const Vec3 p = at(g, 0.5, 0.5);
  if (n.dot(p - g.center) < 0) g.nsign = -1;
}
}  // namespace

QJsonObject toJson(const Guide& g) {
  QJsonObject o;
  o.insert("preset", g.P.preset); o.insert("cols", g.P.cols); o.insert("rows", g.P.rows); o.insert("span", g.P.span); o.insert("length", g.P.length); o.insert("offset", g.P.offset);
  o.insert("c", vecs({g.center})); o.insert("H", g.H); o.insert("base", vecs(g.base)); o.insert("d", vecs(g.d)); o.insert("lift", g.lift); if (g.crown > 0) o.insert("crown", g.crown); o.insert("ns", g.nsign);
  QJsonArray m; for (int id : g.made) m.append(id); o.insert("made", m);
  QJsonArray ls;
  for (const Guide::Layer& L : g.layers) { QJsonObject lo{{"name", L.name}, {"vis", L.visible}}; if (L.ignoreCrown) lo.insert("igc", true);
    if (!L.mask.isNull()) { QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); L.mask.save(&buf, "PNG"); lo.insert("mask", QString::fromLatin1(b.toBase64())); }
    ls.append(lo); }
  o.insert("layers", ls); o.insert("active", g.active);
  return o;
}

std::optional<Guide> fromJson(const QJsonObject& o) {
  if (o.isEmpty()) return std::nullopt;
  Guide g; g.P.preset = o.value("preset").toString("bangs"); g.P.cols = std::max(2, o.value("cols").toInt(7)); g.P.rows = std::max(2, o.value("rows").toInt(6));
  g.P.span = o.value("span").toDouble(1); g.P.length = o.value("length").toDouble(1); g.P.offset = o.value("offset").toDouble(0.03);
  auto c = vecsOf(o.value("c").toArray()); if (!c.empty()) g.center = c[0]; g.H = o.value("H").toDouble(1);
  g.base = vecsOf(o.value("base").toArray()); g.d = vecsOf(o.value("d").toArray()); g.lift = o.value("lift").toDouble(0.004); g.crown = std::clamp(o.value("crown").toDouble(0), 0.0, 0.9);
  for (const auto& v : o.value("made").toArray()) g.made.push_back(v.toInt());
  const size_t n = size_t(g.P.cols) * size_t(g.P.rows); if (g.base.size() != n) return std::nullopt; g.d.resize(n);
  auto img = [](const QJsonValue& v) { QImage m; if (v.isString()) m.loadFromData(QByteArray::fromBase64(v.toString().toLatin1()), "PNG"); return m.isNull() ? m : m.convertToFormat(QImage::Format_Grayscale8); };
  for (const QJsonValue& x : o.value("layers").toArray()) { const QJsonObject lo = x.toObject(); g.layers.push_back({lo.value("name").toString("Layer"), img(lo.value("mask")), lo.value("vis").toBool(true), lo.value("igc").toBool(false)}); }
  if (g.layers.empty()) g.layers.push_back({QStringLiteral("Layer 1"), img(o.value("mask")), true});   // (an older guide: its one mask — the first layer)
  g.active = std::clamp(o.value("active").toInt(0), 0, int(g.layers.size()) - 1);
  { QSize sz; for (auto& L : g.layers) if (!L.mask.isNull()) sz = L.mask.size();   // (every layer the same size)
    if (sz.isValid()) for (auto& L : g.layers) if (L.mask.isNull() || L.mask.size() != sz) { L.mask = QImage(sz, QImage::Format_Grayscale8); L.mask.fill(0); } }
  if (o.contains("ns")) g.nsign = o.value("ns").toDouble(1) < 0 ? -1 : 1; else fixSign(g);
  return g;
}

bool isGuideGroup(const Scene& sc, int id) { const Item* it = sc.item(id); return it && it->type == ItemType::Group && it->raw.value("hguide").isObject(); }
int guideOfItem(const Scene& sc, int id) { for (const Item* it = sc.item(id); it; it = sc.item(it->parent)) if (isGuideGroup(sc, it->id)) return it->id; return -1; }

void build(Guide& g, const HeadHit& hit, const Box3& head) {
  const Params& P = g.P; const Preset pr = presetOf(P.preset);
  const Vec3 C = head.center(), S = head.size(); const double H = std::max(S.y, 1e-6), off = P.offset * H;
  g.center = C; g.H = H;
  const double mid = (pr.phi0 + pr.phi1) / 2, half = (pr.phi1 - pr.phi0) / 2 * P.span;
  const double hang = pr.hang * P.length * H;
  // (the old grid: its moves carried over — read at each new point's (u, v))
  const int oc = g.base.empty() ? 0 : g.cols(), orr = g.base.empty() ? 0 : g.rows();
  std::vector<Vec3> oldD = g.d; const int oldC = int(oldD.size()) == oc * orr ? oc : 0, oldR = oldC ? orr : 0;
  (void)oc;
  std::vector<Vec3> base(size_t(P.cols) * size_t(P.rows));
  // (the head's surface along dir: the first hit going out from a fifth of the head's height off its middle — not the
  // outermost: Head Collision may hold antennae, ears, the whole body; the eyes inside left behind)
  auto headR = [&](const Vec3& o, const Vec3& dir) -> std::optional<Vec3> { return hit ? hit(o + dir * (0.2 * H), dir, false) : std::nullopt; };
  for (int i = 0; i < P.cols; i++) {
    const double phi = (mid - half + 2 * half * i / std::max(1, P.cols - 1)) * PI / 180;
    const Vec3 h(std::sin(phi), 0, std::cos(phi));
    std::vector<Vec3> line;
    for (int k = 0; k <= 24; k++) {                                  // (over the head: from the top down)
      const double th = (pr.th0 + (pr.th1 - pr.th0) * k / 24.0) * PI / 180;
      const Vec3 dir(std::sin(th) * h.x, std::cos(th), std::sin(th) * h.z);
      Vec3 q; if (auto p = headR(C, dir)) q = *p; else q = C + Vec3(S.x / 2 * dir.x, S.y / 2 * dir.y, S.z / 2 * dir.z);
      line.push_back(q + dir * off);
    }
    // (below the head: straight down, kept off the head — and never back toward it: hair hangs over the face, not under the nose)
    const Vec3 q0 = line.back(); double r = (q0 - Vec3(C.x, q0.y, C.z)).dot(h);
    for (int k = 1; k <= 16 && hang > 0; k++) {
      const double y = q0.y - hang * k / 16.0; const Vec3 ax(C.x, y, C.z);
      if (auto p = headR(ax, h)) r = std::max(r, (*p - ax).dot(h) + off);
      line.push_back(ax + h * r);
    }
    const auto col = resampleN(line, P.rows);
    for (int j = 0; j < P.rows; j++) base[size_t(j) * size_t(P.cols) + size_t(i)] = col[size_t(j)];
  }
  std::vector<Vec3> d(base.size());
  if (oldC >= 2 && oldR >= 2) {
    auto OP = [&](int i, int j) { return oldD[size_t(j) * size_t(oldC) + size_t(i)]; };
    for (int j = 0; j < P.rows; j++) for (int i = 0; i < P.cols; i++) {
      // (bilinear: the moves are not a shape — a curve through them would overshoot)
      const double x = double(i) / std::max(1, P.cols - 1) * (oldC - 1), y = double(j) / std::max(1, P.rows - 1) * (oldR - 1);
      const int i0 = std::min(int(x), oldC - 2), j0 = std::min(int(y), oldR - 2); const double tx = x - i0, ty = y - j0;
      d[size_t(j) * size_t(P.cols) + size_t(i)] = OP(i0, j0).lerp(OP(i0 + 1, j0), tx).lerp(OP(i0, j0 + 1).lerp(OP(i0 + 1, j0 + 1), tx), ty);
    }
  }
  g.base = std::move(base); g.d = std::move(d);
  fixSign(g);
}

Guide make(const Params& P, const HeadHit& hit, const Box3& head) {
  Guide g; g.P = P; build(g, hit, head);
  // the mask: about a pixel per 1/300 of the head's height (square on the surface)
  double wu = 0, wv = 0; for (int k = 0; k <= 4; k++) { std::vector<Vec3> a, b; for (int s = 0; s <= 32; s++) { a.push_back(at(g, s / 32.0, k / 4.0)); b.push_back(at(g, k / 4.0, s / 32.0)); } wu = std::max(wu, polyLen(a)); wv = std::max(wv, polyLen(b)); }
  const double px = g.H / 300; const int W = std::clamp(int(std::lround(wu / px)), 64, 1024), Hh = std::clamp(int(std::lround(wv / px)), 64, 1024);
  g.layers = {{QStringLiteral("Layer 1"), QImage(W, Hh, QImage::Format_Grayscale8), true}}; g.layers[0].mask.fill(0); g.active = 0;
  return g;
}

Vec3 at(const Guide& g, double u, double v, Vec3* normal) {
  auto P = [&](int i, int j) { return g.ctrl(i, j); };
  const Vec3 p = evalGrid(P, g.cols(), g.rows(), u, v);
  if (normal) {
    const double e = 1e-3;
    const Vec3 du = evalGrid(P, g.cols(), g.rows(), std::min(1.0, u + e), v) - evalGrid(P, g.cols(), g.rows(), std::max(0.0, u - e), v);
    const Vec3 dv = evalGrid(P, g.cols(), g.rows(), u, std::min(1.0, v + e)) - evalGrid(P, g.cols(), g.rows(), u, std::max(0.0, v - e));
    *normal = (du.cross(dv) * g.nsign).normalized();
  }
  return p;
}

Dense dense(const Guide& g, int per) {
  Dense D; D.nu = (g.cols() - 1) * per + 1; D.nv = (g.rows() - 1) * per + 1;
  D.p.resize(size_t(D.nu) * size_t(D.nv)); D.n.resize(D.p.size());
  for (int j = 0; j < D.nv; j++) for (int i = 0; i < D.nu; i++) D.p[size_t(j) * size_t(D.nu) + size_t(i)] = at(g, double(i) / (D.nu - 1), double(j) / (D.nv - 1));
  for (int j = 0; j < D.nv; j++) for (int i = 0; i < D.nu; i++) {
    auto P = [&](int a, int b) { return D.p[size_t(std::clamp(b, 0, D.nv - 1)) * size_t(D.nu) + size_t(std::clamp(a, 0, D.nu - 1))]; };
    D.n[size_t(j) * size_t(D.nu) + size_t(i)] = ((P(i + 1, j) - P(i - 1, j)).cross(P(i, j + 1) - P(i, j - 1)) * g.nsign).normalized();
  }
  for (int j = 0; j + 1 < D.nv; j++) for (int i = 0; i + 1 < D.nu; i++) {
    const uint32_t a = uint32_t(j * D.nu + i), b = a + 1, c = a + uint32_t(D.nu), d = c + 1;
    D.tris.insert(D.tris.end(), {a, b, d, a, d, c});
  }
  return D;
}

Vec3 Dense::at(double u, double v, Vec3* normal) const {
  const double x = clamp(u, 0, 1) * (nu - 1), y = clamp(v, 0, 1) * (nv - 1);
  const int i = std::min(int(x), nu - 2), j = std::min(int(y), nv - 2); const double tx = x - i, ty = y - j;
  auto I = [&](int a, int b) { return size_t(b) * size_t(nu) + size_t(a); };
  if (normal) *normal = n[I(i, j)].lerp(n[I(i + 1, j)], tx).lerp(n[I(i, j + 1)].lerp(n[I(i + 1, j + 1)], tx), ty).normalized();
  return p[I(i, j)].lerp(p[I(i + 1, j)], tx).lerp(p[I(i, j + 1)].lerp(p[I(i + 1, j + 1)], tx), ty);
}

UV uvOfHit(const Dense& D, int tri, const Vec3& q) {
  if (tri < 0 || size_t(tri) * 3 + 2 >= D.tris.size()) return {0, 0};
  const int cell = tri / 2, ci = cell % (D.nu - 1), cj = cell / (D.nu - 1);
  const uint32_t* t = &D.tris[size_t(tri) * 3];
  auto uvOf = [&](uint32_t k) -> UV { return {double(k % uint32_t(D.nu)) / (D.nu - 1), double(k / uint32_t(D.nu)) / (D.nv - 1)}; };
  const Vec3 a = D.p[t[0]], b = D.p[t[1]], c = D.p[t[2]];
  const Vec3 v0 = b - a, v1 = c - a, v2 = q - a;
  const double d00 = v0.dot(v0), d01 = v0.dot(v1), d11 = v1.dot(v1), d20 = v2.dot(v0), d21 = v2.dot(v1), den = d00 * d11 - d01 * d01;
  (void)ci; (void)cj;
  if (std::abs(den) < 1e-30) return uvOf(t[0]);
  const double w1 = (d11 * d20 - d01 * d21) / den, w2 = (d00 * d21 - d01 * d20) / den, w0 = 1 - w1 - w2;
  const UV A = uvOf(t[0]), B = uvOf(t[1]), Cc = uvOf(t[2]);
  return {clamp(A[0] * w0 + B[0] * w1 + Cc[0] * w2, 0, 1), clamp(A[1] * w0 + B[1] * w1 + Cc[1] * w2, 0, 1)};
}

std::array<double, 2> metric(const Dense& D, double u, double v) {
  const double eu = 1.0 / (D.nu - 1), ev = 1.0 / (D.nv - 1);
  const double u0 = std::max(0.0, u - eu / 2), u1 = std::min(1.0, u0 + eu), v0 = std::max(0.0, v - ev / 2), v1 = std::min(1.0, v0 + ev);
  return {D.at(u1, v).distanceTo(D.at(u0, v)) / std::max(1e-9, u1 - u0), D.at(u, v1).distanceTo(D.at(u, v0)) / std::max(1e-9, v1 - v0)};
}

QColor colourOf(int k) {
  if (k <= 0) return QColor(0, 0, 0);
  const int b = k > TWIN ? k - TWIN : k; const double h = std::fmod(0.93 + (b - 1) * 0.618033988749895, 1.0);
  return QColor::fromHsvF(h, k > TWIN ? 0.55 : 0.62, k > TWIN ? 0.78 : 0.98);
}

std::vector<int> coloursUsed(const QImage& m) {
  std::vector<char> on(256, 0); for (int y = 0; y < m.height(); y++) { const uchar* r = m.constScanLine(y); for (int x = 0; x < m.width(); x++) on[r[x]] = 1; }
  std::vector<int> o; for (int k = 1; k < 256; k++) if (on[size_t(k)]) o.push_back(k); return o;
}

void stamp(Guide& g, const UV& c, double ru, double rv, int k) {
  QImage& Mk = g.M(); if (Mk.isNull()) return;
  const int W = Mk.width(), H = Mk.height();
  const double cx = c[0] * W, cy = c[1] * H, rx = std::max(0.5, ru * W), ry = std::max(0.5, rv * H);
  const int y0 = std::max(0, int(std::floor(cy - ry))), y1 = std::min(H - 1, int(std::ceil(cy + ry)));
  const int x0 = std::max(0, int(std::floor(cx - rx))), x1 = std::min(W - 1, int(std::ceil(cx + rx)));
  const uchar val = uchar(std::clamp(k, 0, 255));
  for (int y = y0; y <= y1; y++) { uchar* row = Mk.scanLine(y); const double dy = (y + 0.5 - cy) / ry;
    for (int x = x0; x <= x1; x++) { const double dx = (x + 0.5 - cx) / rx; if (dx * dx + dy * dy <= 1) row[x] = val; } }
}

std::vector<std::vector<std::array<int, 3>>> runs(const QImage& m) {
  std::vector<std::vector<std::array<int, 3>>> R(size_t(std::max(0, m.height())));
  for (int y = 0; y < m.height(); y++) { const uchar* row = m.constScanLine(y);
    for (int x = 0; x < m.width();) { const int k = row[x]; if (!k) { x++; continue; } int e = x; while (e + 1 < m.width() && row[e + 1] == k) e++; R[size_t(y)].push_back({x, e, k}); x = e + 1; } }
  return R;
}

static std::vector<Lock> locksOf(const Guide& g, const QImage& mask, const Dense& D) {
  std::vector<Lock> out; if (mask.isNull()) return out;
  const int W = mask.width(), H = mask.height();
  const auto R = runs(mask);
  // tracks: a lock is a stretch of one colour carried on row after row; a stretch that splits — the widest part goes on, the
  // others start locks of their own; stretches that meet — the one with more in common goes on, the other ends there
  struct Track { int y0 = 0; std::vector<std::array<int, 3>> iv; bool open = true; };
  std::vector<Track> T; std::vector<int> open;
  for (int y = 0; y < H; y++) {
    const auto& row = R[size_t(y)];
    struct Pair { int ov, t, k; }; std::vector<Pair> pairs;
    for (int ti : open) { const auto& l = T[size_t(ti)].iv.back();
      // (touching corner to corner, or a pixel apart, goes on too: a thin tip drawn slanting is a stair of rows that only
      // touch — the lock ended where they stopped overlapping, its tip cut off blunt (the author, 05.12: "the lock's tip is
      // badly detected", "the tip must be sharp"))
      for (size_t k = 0; k < row.size(); k++) { if (row[k][2] != l[2]) continue; const int ov = std::min(l[1], row[k][1]) - std::max(l[0], row[k][0]) + 1; if (ov > -2) pairs.push_back({ov, ti, int(k)}); } }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.ov > b.ov; });
    std::vector<int> owner(row.size(), -1); std::vector<int> cont;
    for (const Pair& p : pairs) { if (owner[size_t(p.k)] >= 0 || std::find(cont.begin(), cont.end(), p.t) != cont.end()) continue; owner[size_t(p.k)] = p.t; cont.push_back(p.t); }
    for (int ti : open) if (std::find(cont.begin(), cont.end(), ti) == cont.end()) T[size_t(ti)].open = false;
    std::vector<int> next;
    for (size_t k = 0; k < row.size(); k++) {
      if (owner[k] >= 0) { T[size_t(owner[k])].iv.push_back(row[k]); next.push_back(owner[k]); }
      else { Track t; t.y0 = y; t.iv.push_back(row[k]); T.push_back(t); next.push_back(int(T.size()) - 1); }
    }
    open = next;
  }
  const int minRows = std::max(3, H / 60);
  for (const Track& t : T) {
    const int n = int(t.iv.size()); if (n < minRows) continue;
    long area = 0; for (auto& iv : t.iv) area += iv[1] - iv[0] + 1; if (area < 12) continue;
    // the edges in (u, v), evened out over a few rows (the marker's pixel steps)
    std::vector<double> l(static_cast<size_t>(n)), r(static_cast<size_t>(n));
    for (int k = 0; k < n; k++) { l[size_t(k)] = t.iv[size_t(k)][0]; r[size_t(k)] = t.iv[size_t(k)][1] + 1.0; }
    const int win = std::max(1, std::min(H / 50, n / 4));   // (the author, 29.11: "optimise and smooth the curves" — the marker's steps and wobbles evened out: a wider window, twice)
    // (the window narrows toward the ends — even there: the last rows were averaged with the ones above, a tip turning aside
    // was pulled back and never reached (05.12))
    auto smooth = [&](std::vector<double>& a) { std::vector<double> b = a; for (int k = 0; k < n; k++) { const int w = std::min({win, k, n - 1 - k}); double s = 0; int c = 0; for (int q = k - w; q <= k + w; q++) { s += a[size_t(q)]; c++; } b[size_t(k)] = s / c; } a = b; };
    smooth(l); smooth(r); smooth(l); smooth(r);
    Lock L; L.colour = t.iv[0][2];
    for (int k = 0; k < n; k++) {
      const double v = (k == 0 ? t.y0 : t.y0 + k + 0.5) / double(H);
      L.uvL.push_back({l[size_t(k)] / W, v}); L.uvR.push_back({r[size_t(k)] / W, v});
    }
    // the tip: one point under the last row's middle (both edges end there) — unless the lock was drawn cut off flat (its last
    // row a third of its widest or more): then each edge ends on its own, the tip left open — the user caps it (29.11)
    double maxw = 0; for (int k = 0; k < n; k++) maxw = std::max(maxw, r[size_t(k)] - l[size_t(k)]);
    const double wl = r.back() - l.back(); const double vEnd = std::min(1.0, (t.y0 + n) / double(H));
    if (wl >= 0.33 * maxw && wl >= 3) { L.flat = true; L.uvL.push_back({l.back() / W, vEnd}); L.uvR.push_back({r.back() / W, vEnd}); }
    else { const UV tipUV{(l.back() + r.back()) / 2 / W, vEnd}; L.uvL.push_back(tipUV); L.uvR.push_back(tipUV); }
    const double lift = g.lift * g.H;
    for (const UV& q : L.uvL) { Vec3 nn; Vec3 p = D.at(q[0], q[1], &nn); L.L.push_back(p + nn * lift); }
    for (const UV& q : L.uvR) { Vec3 nn; Vec3 p = D.at(q[0], q[1], &nn); L.R.push_back(p + nn * lift); }
    out.push_back(std::move(L));
  }
  return out;
}

// every visible layer's locks — each layer on its own: its locks keep the shapes drawn, over the other layers' ones
std::vector<Lock> locks(const Guide& g, const Dense& D) {
  std::vector<Lock> out;
  for (const Guide::Layer& L : g.layers) if (L.visible) {
    // (the Crown's area: the layer's paint above its edge left out — the locks start on it — unless the layer ignores it)
    const int cr = L.ignoreCrown || L.mask.isNull() ? 0 : crownRow(g, L.mask.height());
    if (cr > 0) { QImage m = L.mask.copy(); for (int y = 0; y < std::min(cr, m.height()); y++) std::fill_n(m.scanLine(y), m.width(), uchar(0));
      auto k = locksOf(g, m, D); for (auto& x : k) { x.atCrown = !x.uvL.empty() && x.uvL.front()[1] <= (cr + 0.5) / m.height(); out.push_back(std::move(x)); } continue; }
    auto k = locksOf(g, L.mask, D); for (auto& x : k) out.push_back(std::move(x)); }
  return out;
}
std::vector<int> coloursUsed(const Guide& g) {
  std::set<int> u; for (const Guide::Layer& L : g.layers) for (int k : coloursUsed(L.mask)) u.insert(k);
  return {u.begin(), u.end()};
}
int subtract(Guide& g, int target, const std::vector<int>& from) {
  if (target < 0 || target >= int(g.layers.size())) return 0; QImage& T = g.layers[size_t(target)].mask; if (T.isNull()) return 0; int n = 0;
  for (int f : from) { if (f == target || f < 0 || f >= int(g.layers.size())) continue; const QImage& F = g.layers[size_t(f)].mask; if (F.size() != T.size()) continue;
    for (int y = 0; y < T.height(); y++) { uchar* t = T.scanLine(y); const uchar* q = F.constScanLine(y); for (int x = 0; x < T.width(); x++) if (q[x] && t[x]) { t[x] = 0; n++; } } }
  return n;
}

void dragPoint(Guide& g, int i, int j, const Vec3& D, const std::vector<Vec3>& d0, double soft, bool sym) {
  const int C = g.cols(), R = g.rows();
  // (the guide's outline — its side columns, top and bottom rows — stays where it is when an inner point is dragged: the
  // shape rounded inside without the edges coming along (the author, 29.11); an outline point dragged takes its outline
  // neighbours softly)
  auto onEdge = [&](int a, int b) { return a == 0 || a == C - 1 || b == 0 || b == R - 1; };
  auto apply = [&](int ci, int cj, const Vec3& dd, std::vector<double>& wsum) {
    const bool fromEdge = onEdge(ci, cj);
    for (int b = 0; b < R; b++) for (int a = 0; a < C; a++) {
      if (!(a == ci && b == cj) && !fromEdge && onEdge(a, b)) continue;
      const double r2 = double((a - ci) * (a - ci) + (b - cj) * (b - cj));
      double w = a == ci && b == cj ? 1 : soft > 0.01 ? std::exp(-r2 / (2 * soft * soft)) : 0;
      if (w < 0.01) continue; const size_t k = size_t(b) * size_t(C) + size_t(a);
      if (w > wsum[k]) { wsum[k] = w; g.d[k] = d0[k] + dd * w; }
    } };
  std::vector<double> wsum(g.d.size(), 0.0); g.d = d0;
  Vec3 dd = D; const int mi = C - 1 - i;
  if (sym && g.symmetric() && mi == i) dd.x = 0;   // (the middle column: stays in the middle)
  apply(i, j, dd, wsum);
  if (sym && g.symmetric() && mi != i) apply(mi, j, Vec3(-dd.x, dd.y, dd.z), wsum);
  // (the middle column stays on the mirror: a point and its twin both reach it softly — it went sideways, crooked (29.11))
  if (sym && g.symmetric() && C % 2 == 1) { const int m = C / 2; for (int b = 0; b < R; b++) { const size_t k = size_t(b) * size_t(C) + size_t(m); g.d[k].x = d0[k].x; } }
}
// a region of the mask (4-neighbours of the same number as at x, y) given colour k; the pixels changed
int fill(Guide& g, int x, int y, int k) {
  QImage& M = g.M(); if (M.isNull() || x < 0 || y < 0 || x >= M.width() || y >= M.height()) return 0;
  const int was = M.constScanLine(y)[x]; if (was == k) return 0; const int W = M.width(), H = M.height(); int n = 0;
  std::vector<std::pair<int, int>> st{{x, y}};
  while (!st.empty()) { auto [px, py] = st.back(); st.pop_back(); uchar* r = M.scanLine(py); if (r[px] != was) continue; r[px] = uchar(k); n++;
    if (px > 0) st.push_back({px - 1, py}); if (px + 1 < W) st.push_back({px + 1, py}); if (py > 0) st.push_back({px, py - 1}); if (py + 1 < H) st.push_back({px, py + 1}); }
  return n;
}

int fillOutline(Guide& g, int x, int y, int k, int gap) {
  QImage& M = g.M(); if (M.isNull() || x < 0 || y < 0 || x >= M.width() || y >= M.height()) return 0;
  const int W = M.width(), H = M.height(); auto at = [&](int px, int py) { return int(M.constScanLine(py)[px]); };
  const int c = at(x, y); gap = std::max(0, gap);
  // the walls: the line's colour (clicked on a line) or every colour (in an empty room), widened by gap
  std::vector<uchar> wall(size_t(W) * H, 0);
  for (int py = 0; py < H; py++) for (int px = 0; px < W; px++) { const int v = at(px, py); if (!(c ? v == c : v != 0)) continue;
    for (int dy = -gap; dy <= gap; dy++) for (int dx = -gap; dx <= gap; dx++) { if (dx * dx + dy * dy > gap * gap + gap) continue; const int qx = px + dx, qy = py + dy;
      if (qx >= 0 && qy >= 0 && qx < W && qy < H) wall[size_t(qy) * W + qx] = 1; } }
  std::vector<uchar> in(size_t(W) * H, 0);
  auto flood = [&](std::vector<uchar>& mark, std::vector<std::pair<int, int>> st) {
    while (!st.empty()) { auto [px, py] = st.back(); st.pop_back(); const size_t i = size_t(py) * W + px; if (wall[i] || mark[i]) continue; mark[i] = 1;
      if (px > 0) st.push_back({px - 1, py}); if (px + 1 < W) st.push_back({px + 1, py}); if (py > 0) st.push_back({px, py - 1}); if (py + 1 < H) st.push_back({px, py + 1}); } };
  if (c) {   // (on a line: the rooms not reached from the panel's border)
    std::vector<uchar> out(size_t(W) * H, 0); std::vector<std::pair<int, int>> st;
    for (int px = 0; px < W; px++) { st.push_back({px, 0}); st.push_back({px, H - 1}); } for (int py = 0; py < H; py++) { st.push_back({0, py}); st.push_back({W - 1, py}); }
    flood(out, st); bool any = false;
    for (size_t i = 0; i < in.size(); i++) if (!wall[i] && !out[i]) { in[i] = 1; any = true; }
    if (!any) return -1;
  } else {   // (in an empty room: it, unless it is open — three sides of the panel reached)
    if (wall[size_t(y) * W + x]) return fill(g, x, y, k);   // (right by a line: the plain fill)
    flood(in, {{x, y}});
    bool L = false, R = false, T = false, B = false;
    for (int py = 0; py < H; py++) { L = L || in[size_t(py) * W]; R = R || in[size_t(py) * W + W - 1]; } for (int px = 0; px < W; px++) { T = T || in[size_t(px)]; B = B || in[size_t(H - 1) * W + px]; }
    if (int(L) + int(R) + int(T) + int(B) >= 3) return -1;
  }
  // (the room grown back over the widening, through the empty pixels: it meets the line, the gaps closed)
  std::vector<int> dist(size_t(W) * H, -1); std::vector<std::pair<int, int>> q;
  for (int py = 0; py < H; py++) for (int px = 0; px < W; px++) if (in[size_t(py) * W + px] && at(px, py) == 0) { dist[size_t(py) * W + px] = 0; q.push_back({px, py}); }
  for (size_t h = 0; h < q.size(); h++) { auto [px, py] = q[h]; const int d = dist[size_t(py) * W + px]; if (d > gap) continue;
    const int nx[4] = {px - 1, px + 1, px, px}, ny[4] = {py, py, py - 1, py + 1};
    for (int e = 0; e < 4; e++) { if (nx[e] < 0 || ny[e] < 0 || nx[e] >= W || ny[e] >= H) continue; const size_t j = size_t(ny[e]) * W + nx[e]; if (dist[j] >= 0 || at(nx[e], ny[e]) != 0) continue; dist[j] = d + 1; q.push_back({nx[e], ny[e]}); } }
  const uchar col = uchar(c ? c : k); int n = 0;
  for (auto [px, py] : q) { M.scanLine(py)[px] = col; n++; }
  // (the specks left where the line's ends met: small empty pockets wholly in the colour — filled too)
  std::vector<uchar> seen(size_t(W) * H, 0); const int small = (2 * gap + 2) * (2 * gap + 2) * 2;
  for (int sy = 0; sy < H; sy++) for (int sx = 0; sx < W; sx++) {
    if (seen[size_t(sy) * W + sx] || at(sx, sy) != 0) continue;
    std::vector<std::pair<int, int>> comp{{sx, sy}}; seen[size_t(sy) * W + sx] = 1; bool ok = true;
    for (size_t h = 0; h < comp.size(); h++) { auto [px, py] = comp[h]; if (px == 0 || py == 0 || px == W - 1 || py == H - 1) ok = false;
      const int nx[4] = {px - 1, px + 1, px, px}, ny[4] = {py, py, py - 1, py + 1};
      for (int e = 0; e < 4; e++) { if (nx[e] < 0 || ny[e] < 0 || nx[e] >= W || ny[e] >= H) continue; const int v = at(nx[e], ny[e]); const size_t j = size_t(ny[e]) * W + nx[e];
        if (v == 0) { if (!seen[j]) { seen[j] = 1; comp.push_back({nx[e], ny[e]}); } } else if (v != col) ok = false; } }
    if (ok && int(comp.size()) <= small) for (auto [px, py] : comp) { M.scanLine(py)[px] = col; n++; } }
  return n;
}

void mirrorMask(QImage& m, const QString& how) {
  if (m.isNull()) return; const int W = m.width();
  for (int y = 0; y < m.height(); y++) { uchar* r = m.scanLine(y);
    if (how == "flip") { for (int x = 0; x < W / 2; x++) { const uchar a = r[x], b = r[W - 1 - x]; r[x] = uchar(twinOf(b)); r[W - 1 - x] = uchar(twinOf(a)); } if (W % 2) r[W / 2] = uchar(twinOf(r[W / 2])); }
    else if (how == "rl") { for (int x = 0; x < W / 2; x++) r[x] = uchar(twinOf(r[W - 1 - x])); }
    else for (int x = 0; x < W / 2; x++) r[W - 1 - x] = uchar(twinOf(r[x])); }
}

int crownRow(const Guide& g, int maskH) { return g.crown > 0 ? std::clamp(int(std::lround(g.crown * maskH)), 1, maskH) : 0; }

std::optional<CrownLines> crownLines(const Guide& g, const Dense& D) {
  const int MH = g.M().isNull() ? 240 : g.M().height(); const int cr = crownRow(g, MH); if (cr <= 0) return std::nullopt;
  const double vC = double(cr) / MH, lift = g.lift * g.H;
  auto P = [&](double u, double v) { Vec3 nn; Vec3 p = D.at(std::clamp(u, 0.0, 1.0), std::clamp(v, 0.0, 1.0), &nn); return p + nn * lift; };
  double lt = 0, lb = 0; { Vec3 a0 = P(0, 0), b0 = P(0, vC); for (int s = 1; s <= 32; s++) { const double u = s / 32.0; Vec3 a = P(u, 0), b = P(u, vC); lt += a.distanceTo(a0); lb += b.distanceTo(b0); a0 = a; b0 = b; } }
  CrownLines C;
  const int np = std::clamp(int(std::lround(lt / (g.H * 0.12))) + 2, 3, 11);
  for (int i = 0; i < np; i++) C.part.push_back(P(double(i) / (np - 1), 0));
  const int nc = std::clamp(int(std::lround(std::max(lt, lb) / (g.H * 0.1))) + 2, 3, 13);
  for (int i = 0; i < nc; i++) {
    const double u = double(i) / (nc - 1), len = P(u, 0).distanceTo(P(u, vC));
    const int na = std::clamp(int(std::lround(len / (g.H * 0.1))) + 2, 3, 6);
    std::vector<Vec3> r; for (int q = 0; q < na; q++) r.push_back(P(u, vC * (1 - double(q) / (na - 1))));
    C.rads.push_back(std::move(r));
  }
  return C;
}

QString convert(Scene& sc, const CurveCache& cc, int gid, std::vector<int>* made) {
  Item* gi = sc.item(gid); if (!gi || !isGuideGroup(sc, gid)) return QObject::tr("!Pick a drawing panel first");
  auto og = fromJson(gi->raw.value("hguide").toObject()); if (!og) return QObject::tr("!The panel's record is damaged");
  Guide g = *og; const Dense D = dense(g);
  const auto L = locks(g, D);
  const auto CL = crownLines(g, D);
  if (L.empty() && !CL) return QObject::tr("!Nothing painted on the panel yet — paint the locks with the marker, a colour for each lock");
  { Selection del; for (int id : g.made) if (sc.item(id)) del.items.push_back(id); if (!del.items.empty()) { sc.reindex(); edit::deleteItems(sc, cc, del); } }
  const double eps = g.H * 1e-4; std::vector<int> out; int n = 0;
  const QString base = gi->name;
  int low = -1;
  if (CL) { const int cg = crown::crownFromLines(sc, gid, QObject::tr("%1 crown").arg(base), CL->part, CL->rads, &low); if (cg >= 0) { sc.item(cg)->color = "#f07ab0"; out.push_back(cg); } }
  int attached = 0; std::vector<std::pair<int, int>> roots;   // (each attached lock's two roots on the lower connector)
  for (const Lock& k : L) {
    n++;
    const double len = std::max(polyLen(k.L), polyLen(k.R));
    const int na = std::clamp(int(std::lround(len / (g.H * 0.16))) + 2, 3, 9);   // (an anchor about every sixth of the head — fewer, the curve smooth through them)
    auto pl = resampleN(k.L, na), pr = resampleN(k.R, na);
    // (each lock in a folder of its own inside the guide's — the folder's marker the colour that painted it (the author, 29.11))
    Item& fg = sc.addItem(ItemType::Group, gid, QObject::tr("%1 lock %2").arg(base).arg(n)); fg.expanded = false; fg.color = colourOf(k.colour).name(); const int fid = fg.id; out.push_back(fid);
    Item& cl = edit::makeUserCurve(sc, fid); cl.name = QString("%1 %2 L").arg(base).arg(n); const int idL = cl.id;
    Item& crr = edit::makeUserCurve(sc, fid); crr.name = QString("%1 %2 R").arg(base).arg(n); const int idR = crr.id;
    std::vector<int> al, ar; for (int q = 0; q < na; q++) { al.push_back(sc.addAnchor(pl[size_t(q)]).id); ar.push_back(sc.addAnchor(pr[size_t(q)]).id); }
    if (!k.flat && pl.back().distanceTo(pr.back()) <= std::max(eps, g.H * 2e-3)) { sc.anchors.erase(ar.back()); ar.back() = al.back(); }   // (the tip: one anchor for both)
    sc.item(idL)->anchors = al; sc.item(idR)->anchors = ar;
    sc.reindex();
    // (a lock cut at the Crown's edge: its root's two anchors onto the lower connector — the crown builds its columns there)
    if (k.atCrown && low >= 0) { const CurveCache none; crown::insertIntoConnector(sc, none, low, al.front()); crown::insertIntoConnector(sc, none, low, ar.front()); attached++; roots.push_back({al.front(), ar.front()}); }
    const int s = edit::makeSurface(sc, idL, idR);
    if (s >= 0) { Item* w = sc.item(s); QJsonObject p = w->raw.value("p").toObject(); p.insert("bulge", 0); w->raw.insert("p", p); w->name = QString("%1 %2").arg(base).arg(n); out.push_back(s); }
    out.push_back(idL); out.push_back(idR);
  }
  sc.reindex();
  // (05.12, the author: "locks must not overlap after Convert — such roots go into one point": two neighbour locks on the lower
  // connector whose roots cross (the next one's first root before this one's last) or all but meet — one root for both, halfway)
  int merged = 0, detached = 0;
  if (low >= 0 && roots.size() > 1) {
    const CurveCache none;
    auto idx = [&](int a) { const Item* c = sc.item(low); if (!c) return -1; auto it = std::find(c->anchors.begin(), c->anchors.end(), a); return it == c->anchors.end() ? -1 : int(it - c->anchors.begin()); };
    struct R { int lo, hi; }; std::vector<R> rs;
    for (auto [a, b] : roots) { const int ia = idx(a), ib = idx(b); if (ia < 0 || ib < 0) continue; rs.push_back(ia <= ib ? R{a, b} : R{b, a}); }
    std::sort(rs.begin(), rs.end(), [&](const R& x, const R& y) { return idx(x.lo) < idx(y.lo); });
    const double near = g.H * 0.004;   // (all but the same point)
    size_t pi = 0;   // (the lock before: the last one still on the connector)
    for (size_t q = 1; q < rs.size(); q++) {
      R& A = rs[pi]; const R& B = rs[q];
      const int iah = idx(A.hi), ibl = idx(B.lo), ibh = idx(B.hi);
      // (05.12, the author: a lock wholly within the other's roots (a layer over another) — taken off the connector: its roots
      // stay where they are, free; the outer lock keeps its own)
      if (ibh <= iah && A.hi != B.lo) {
        if (Item* c = sc.item(low)) { auto& V = c->anchors; V.erase(std::remove_if(V.begin(), V.end(), [&](int x) { return x == B.lo || x == B.hi; }), V.end()); }
        detached++; continue; }
      pi = q;
      if (A.hi == B.lo) continue;
      const Anchor* pa = sc.anchor(A.hi); const Anchor* pb = sc.anchor(B.lo); if (!pa || !pb) continue;
      // (the author: "no overlap on the connector; below it they may lie over each other")
      if (!(ibl < iah || pa->pos.distanceTo(pb->pos) < near)) continue;
      const Vec3 mid = (pa->pos + pb->pos) * 0.5;
      if (crown::joinOnConnector(sc, none, A.hi, B.lo).startsWith('!')) continue;
      sc.anchor(B.lo)->pos = mid; A.hi = B.lo; merged++;
    }
    sc.reindex();
  }
  g.made = out; sc.item(gid)->raw.insert("hguide", toJson(g));
  if (made) *made = out;
  if (low >= 0 && L.empty()) return QObject::tr("%1: the Crown — no locks painted below it").arg(base);
  if (low >= 0) return QObject::tr("%1: the Crown and %2 lock(s), %3 attached to its lower connector").arg(base).arg(L.size()).arg(attached)
                       + (merged ? QObject::tr(" — %1 pair(s) of crossing roots made one").arg(merged) : QString())
                       + (detached ? QObject::tr(" — %1 lock(s) lying within another's roots left off the connector").arg(detached) : QString());
  return QObject::tr("%1: %2 lock(s) — two curves and a flat wall each").arg(base).arg(L.size());
}

}  // namespace hm::hguide
