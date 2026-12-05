#include "app/MatPreview.h"
#include "io/MeshImport.h"
#include "scene/Toon.h"
#include <QColor>
#include <QFile>
#include <QSettings>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>
#include <vector>

namespace hm::matpreview {

namespace {
struct V3 { double x = 0, y = 0, z = 0; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
V3 mul(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(V3 a) { return std::sqrt(dot(a, a)); }
V3 nrm(V3 a) { const double l = len(a); return l > 1e-12 ? a * (1 / l) : a; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V3 mix(V3 a, V3 b, double t) { return a + (b - a) * t; }
double sat(double x) { return std::clamp(x, 0.0, 1.0); }
double smooth(double a, double b, double x) { const double t = sat((x - a) / ((b - a) == 0 ? 1e-9 : (b - a))); return t * t * (3 - 2 * t); }
double lin(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double srgb(double x) { x = sat(x); return x <= 0.0031308 ? x * 12.92 : 1.055 * std::pow(x, 1 / 2.4) - 0.055; }
V3 linOf(QRgb c) { return {lin(qRed(c) / 255.0), lin(qGreen(c) / 255.0), lin(qBlue(c) / 255.0)}; }

// the die: a sixteen-sided one, no pips — sixteen faces whose middles are spread evenly over a sphere (pushed apart from a spiral until
// they rest: pentagons and hexagons, as a resin d16), its edges rounded (the faces joined by a soft maximum)
const std::array<V3, 16>& faceNormals() {
  static const std::array<V3, 16> N = [] {
    std::array<V3, 16> n{}; const double ga = M_PI * (3 - std::sqrt(5.0));
    for (int i = 0; i < 16; i++) { const double y = 1 - (i + 0.5) * 2 / 16.0, r = std::sqrt(1 - y * y); n[size_t(i)] = {std::cos(ga * i) * r, y, std::sin(ga * i) * r}; }
    for (int it = 0; it < 400; it++) {                       // (each pushed away from the others, kept on the sphere)
      std::array<V3, 16> f{};
      for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) if (i != j) { const V3 d = n[size_t(i)] - n[size_t(j)]; const double l = std::max(len(d), 1e-6); f[size_t(i)] = f[size_t(i)] + d * (1 / (l * l * l)); }
      for (int i = 0; i < 16; i++) n[size_t(i)] = nrm(n[size_t(i)] + f[size_t(i)] * 0.004); }
    return n; }();
  return N;
}
double sdfDie(V3 p) {
  const double k = 0.045; double m = -1e9; std::array<double, 16> d{};
  for (size_t i = 0; i < 16; i++) { d[i] = dot(faceNormals()[i], p) - 1; m = std::max(m, d[i]); }
  double s = 0; for (double x : d) s += std::exp((x - m) / k);
  return m + k * std::log(s) - k * 0.9;                       // (a soft maximum: the edges rounded, the faces where they were)
}
// the other shapes: a ball, a flat tile (the picture seen whole), a cylinder — the head is a mesh (Head Collision's preset), drawn apart
double cylinder(V3 p, double r, double h, double round) { const double dx = std::sqrt(p.x * p.x + p.z * p.z) - (r - round), dy = std::abs(p.y) - (h - round);
  return std::min(std::max(dx, dy), 0.0) + len(V3{std::max(dx, 0.0), std::max(dy, 0.0), 0}) - round; }
int g_shape = 2;
double sdf(V3 p) {
  switch (g_shape) {
    case 0: return len(p) - 1.05;
    case 1: { const V3 q{std::abs(p.x) - 1.0, std::abs(p.y) - 1.0, std::abs(p.z) - 0.04}; return len(V3{std::max(q.x, 0.0), std::max(q.y, 0.0), std::max(q.z, 0.0)}) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0) - 0.03; }
    case 4: return cylinder(p, 0.82, 1.0, 0.09);
    default: return sdfDie(p);
  }
}
V3 normalAt(V3 p) { const double e = 0.0015;
  return nrm(V3{sdf(p + V3{e, 0, 0}) - sdf(p - V3{e, 0, 0}), sdf(p + V3{0, e, 0}) - sdf(p - V3{0, e, 0}), sdf(p + V3{0, 0, e}) - sdf(p - V3{0, 0, e})}); }

// the head: Head Collision's preset mesh (resources/collision/head.fbx) — its middle at the origin, its size to the others', smooth normals
struct HeadMesh { std::vector<V3> pos, nrm; struct Tri { int v[3]; double uv[3][2]; }; std::vector<Tri> tri; };
const HeadMesh& headMesh() {
  static const HeadMesh H = [] {
    HeadMesh h; QFile f(":/coll/head.fbx"); if (!f.open(QIODevice::ReadOnly)) return h;
    const auto m = parseFbx(f.readAll()); if (!m || m->pos.empty()) return h;
    V3 lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};
    for (const Vec3& q : m->pos) { lo = {std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z)}; hi = {std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z)}; }
    const V3 c = (lo + hi) * 0.5; const double half = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z}) * 0.5; const double k = half > 0 ? 1.2 / half : 1;
    for (const Vec3& q : m->pos) h.pos.push_back((V3{q.x, q.y, q.z} - c) * k);
    h.nrm.assign(h.pos.size(), V3{});
    const bool uv = m->cornerUV.size() == m->faceVerts.size();
    for (int fc = 0; fc < m->faceCount(); fc++) { const int s = m->faceStart[size_t(fc)], e = m->faceStart[size_t(fc) + 1];
      for (int k2 = s + 1; k2 + 1 < e; k2++) { HeadMesh::Tri t; const int cs[3] = {s, k2, k2 + 1};
        for (int j = 0; j < 3; j++) { t.v[j] = m->faceVerts[size_t(cs[j])]; t.uv[j][0] = uv ? m->cornerUV[size_t(cs[j])][0] : 0; t.uv[j][1] = uv ? m->cornerUV[size_t(cs[j])][1] : 0; }
        const V3 fn = cross(h.pos[size_t(t.v[1])] - h.pos[size_t(t.v[0])], h.pos[size_t(t.v[2])] - h.pos[size_t(t.v[0])]);
        for (int j = 0; j < 3; j++) h.nrm[size_t(t.v[j])] = h.nrm[size_t(t.v[j])] + fn;
        h.tri.push_back(t); } }
    for (V3& n : h.nrm) n = nrm(n);
    return h; }();
  return H;
}

V3 hsvOf(V3 c) {
  const double mx = std::max({c.x, c.y, c.z}), mn = std::min({c.x, c.y, c.z}), d = mx - mn; double h = 0;
  if (d > 1e-10) { if (mx == c.x) h = std::fmod((c.y - c.z) / d, 6.0); else if (mx == c.y) h = (c.z - c.x) / d + 2; else h = (c.x - c.y) / d + 4; h /= 6; if (h < 0) h += 1; }
  return {h, mx > 1e-10 ? d / mx : 0, mx};
}
V3 rgbOf(V3 h) {
  const double H = h.x * 6, C = h.z * h.y, X = C * (1 - std::abs(std::fmod(H, 2.0) - 1)), m = h.z - C; V3 r;
  if (H < 1) r = {C, X, 0}; else if (H < 2) r = {X, C, 0}; else if (H < 3) r = {0, C, X}; else if (H < 4) r = {0, X, C}; else if (H < 5) r = {X, 0, C}; else r = {C, 0, X};
  return r + V3{m, m, m};
}
}  // namespace

int shape() { static bool read = false; if (!read) { read = true; g_shape = std::clamp(QSettings().value("matLib/shape", 2).toInt(), 0, 4); } return g_shape; }
void setShape(int s) { g_shape = std::clamp(s, 0, 4); QSettings().setValue("matLib/shape", g_shape); }

QImage small(const QImage& img, int side) {
  if (img.isNull() || (img.width() <= side && img.height() <= side)) return img;
  static std::map<std::pair<qint64, int>, QImage> cache; static std::mutex mx;
  const std::pair<qint64, int> k{img.cacheKey(), side};
  { std::lock_guard<std::mutex> lk(mx); const auto f = cache.find(k); if (f != cache.end()) return f->second; }
  QImage s = img;   // (halved fast while far bigger, the last step smooth)
  while (s.width() > side * 4 || s.height() > side * 4) s = s.scaled(std::max(1, s.width() / 2), std::max(1, s.height() / 2), Qt::IgnoreAspectRatio, Qt::FastTransformation);
  s = s.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  std::lock_guard<std::mutex> lk(mx); if (cache.size() > 64) cache.clear(); cache[k] = s; return s;
}

QImage dice(const QJsonObject& P, int px, const std::function<QImage(const QString&)>& tex, int shapeOverride) {
  shape(); const int keep = g_shape; if (shapeOverride >= 0) g_shape = shapeOverride;
  struct Back { int& s; int v; ~Back() { s = v; } } back{g_shape, keep};
  const int S = 2, W = px * S;                                    // (drawn twice the size, then halved: smooth edges)
  QImage out(W, W, QImage::Format_ARGB32); out.fill(Qt::transparent);
  const bool toonS = toon::shaderOf(P) == "toon";
  // (the pictures it reads: its base colour — and for the toon: shade, emission)
  auto pic = [&](const char* key) { const QString r = toon::str(P, key); if (r.isEmpty() || !tex) return QImage(); QImage i = tex(r); if (i.isNull()) return i;
    i = small(i, 256); return i.format() == QImage::Format_ARGB32 ? i : i.convertToFormat(QImage::Format_ARGB32); };
  const QImage baseMap = pic("mapBase"), shadeMap = toonS ? pic("mapShade") : QImage(), emisMap = toonS ? pic("mapEmission") : QImage();
  auto sample = [](const QImage& i, double u, double v) { u -= std::floor(u); v -= std::floor(v); const int x = std::clamp(int(u * i.width()), 0, i.width() - 1), y = std::clamp(int((1 - v) * i.height()), 0, i.height() - 1); return i.pixel(x, y); };
  const QColor tc = toon::col(P, "baseTint"); const V3 tint{lin(tc.redF()), lin(tc.greenF()), lin(tc.blueF())};
  // the toon's parameters as toon.frag reads them (the blocks' switches packed in)
  std::array<bool, toon::SlotCount> has{}; has[toon::SBase] = !baseMap.isNull(); has[toon::SShade] = !shadeMap.isNull(); has[toon::SEmission] = !emisMap.isNull();
  const auto U = toon::ubo(P, has, toon::Head{}); auto Pv = [&](int i) { return V3{U[size_t(i * 4)], U[size_t(i * 4 + 1)], U[size_t(i * 4 + 2)]}; }; auto Pw = [&](int i, int c) { return double(U[size_t(i * 4 + c)]); };
  const double rough = sat(toon::num(P, "roughness")), metal = sat(toon::num(P, "metallic")), spec = sat(toon::num(P, "specular")); const bool clay = toon::flag(P, "clay");
  // the view: from the front right, a little above; the light from the upper left, in front
  const V3 dir = g_shape == 1 ? nrm(V3{-0.42, -0.3, -0.86}) : g_shape == 3 ? nrm(V3{-0.55, -0.12, -0.83}) : nrm(V3{-0.62, -0.38, -0.82}), up0{0, 1, 0};
  const V3 right = nrm(V3{dir.z * up0.y - dir.y * up0.z, dir.x * up0.z - dir.z * up0.x, dir.y * up0.x - dir.x * up0.y}) * -1.0;
  const V3 up = nrm(V3{right.y * dir.z - right.z * dir.y, right.z * dir.x - right.x * dir.z, right.x * dir.y - right.y * dir.x});
  const V3 L = nrm(V3{-0.45, 0.8, 0.55}), Vv = dir * -1.0;
  const double ext = 1.42; const bool outline = toonS && Pw(18, 0) > 0.5 && Pw(17, 3) > 0.01; const double olW = outline ? 0.012 * Pw(17, 3) : 0;
  const V3 SKY{1, 1, 1}, GROUND{0.0423, 0.0423, 0.0423}; const double INV_PI = 0.31830988618;
  // (one point of the surface shaded: its normal, its UV — the same for every shape)
  auto shadeAt = [&](V3 n, double u, double v) -> QRgb {
    V3 base = tint; if (!baseMap.isNull()) base = mul(base, linOf(sample(baseMap, u, v)));
    V3 col;
    if (!toonS) {
      const double ndl = std::max(dot(n, L), 0.0); const V3 hemi = mix(GROUND, SKY, 0.5 * n.y + 0.5) * 1.3; const double sunK = 1.7;
      const V3 Vd = Vv; const double ndv = std::max(dot(n, Vd), 1e-3);
      if (clay && metal < 0.5) {
        const double wrap = sat((dot(n, L) + 0.4) / 1.4); const V3 hemiC = mix(V3{0.030, 0.026, 0.022}, V3{1.0, 0.97, 0.92}, 0.5 * n.y + 0.5) * 1.3;
        const double edge = 0.5 + 0.5 * std::pow(ndv, 0.55); const V3 hh = nrm(L + Vd);
        const double sp = std::pow(std::max(dot(n, hh), 0.0), 6 + 42 * (1 - rough)) * spec * 0.3 * sunK; const double rim = std::pow(1 - ndv, 3.0) * 0.06 * 1.3;
        col = mul(base, hemiC * 0.55 + V3{1, 1, 1} * (wrap * wrap * 1.35 * sunK)) * (INV_PI * edge) + V3{sp, sp, sp} + base * rim;
      } else {
        const V3 h = nrm(L + Vd); const double ndh = std::max(dot(n, h), 0.0);
        const double a = std::max(rough * rough, 0.002), a2 = a * a, dd = ndh * ndh * (a2 - 1) + 1, D = a2 / (3.14159265 * dd * dd);
        const V3 F0 = mix(V3{0.04 * spec, 0.04 * spec, 0.04 * spec}, base, metal);
        const double fh = std::pow(1 - std::max(dot(h, Vd), 0.0), 5.0); const V3 F = F0 + (V3{1, 1, 1} - F0) * fh;
        const double kk = (rough + 1) * (rough + 1) / 8, G = (ndl / (ndl * (1 - kk) + kk)) * (ndv / (ndv * (1 - kk) + kk));
        const V3 sp = F * (D * G / (4 * std::max(ndl, 1e-3) * ndv) * ndl * sunK * (metal > 0 ? 1.0 : spec));
        const V3 R = nrm(n * (2 * dot(n, Vd)) - Vd); const double fr = std::pow(1 - ndv, 5.0) * (1 - rough);
        const V3 env = mul(F0 + (V3{1, 1, 1} - F0) * fr, mix(GROUND, SKY, 0.5 * R.y + 0.5)) * (1.3 * (0.15 + 0.35 * (1 - rough)));
        col = mul(base * ((1 - metal) * INV_PI), hemi + V3{ndl * sunK, ndl * sunK, ndl * sunK}) + sp + env;
      }
    } else {
      // toon_core's hh_toon, as toon.frag calls it (no strands' map, no face SDF here)
      const double hl = sat(dot(n, L) * 0.5 + 0.5);
      const double term = Pw(1, 0), shad = Pw(1, 1), sft = std::max(Pw(1, 2), 1e-4);
      const double litK = smooth(term - sft, term + sft, hl), pen = smooth(shad - sft, shad + sft, hl);
      V3 hs = hsvOf(V3{std::max(base.x, 0.0), std::max(base.y, 0.0), std::max(base.z, 0.0)});
      hs.x = std::fmod(hs.x + Pw(5, 0) + 1, 1.0); hs.y = sat(hs.y * Pw(5, 1)); hs.z = hs.z * Pw(5, 2);
      V3 tintC = Pv(4); if (!shadeMap.isNull()) { const QRgb s = sample(shadeMap, u, v); tintC = mix(tintC, linOf(s), qAlpha(s) / 255.0); }   // (the tint map over the Tint)
      const V3 shade = mul(rgbOf(hs), mix(V3{1, 1, 1}, tintC, Pw(7, 3)));
      const V3 penC = mix(shade, base, Pw(4, 3)); col = mix(mix(shade, penC, pen), base, litK);
      if (Pw(3, 1) > 0.5) { const double band = 1 - smooth(0, std::max(Pw(3, 0), 1e-4), std::abs(hl - term)); col = mix(col, Pv(2), band * Pw(2, 3)); }
      const V3 H = nrm(L + Vv);
      if (Pw(7, 2) > 0.5) { const double th = 1 - Pw(7, 0) * 0.5, ss = std::max(Pw(7, 1), 1e-4); col = col + Pv(6) * (smooth(th - ss, th + ss, std::max(dot(n, H), 0.0)) * Pw(6, 3)); }
      if (Pw(20, 0) > 0.5) { const V3 T = nrm(V3{0, 1, 0} - n * n.y); if (len(T) > 0.1) { const double th1 = dot(nrm(T + n * Pw(20, 2)), H); const double k1 = std::pow(std::sqrt(std::max(1 - th1 * th1, 0.0)), Pw(20, 1));
          col = col + Pv(19) * (k1 * smooth(0, 0.2, dot(n, L)) * Pw(19, 3)); } }
      if (Pw(9, 2) > 0.5) { const double fr = 1 - std::max(dot(n, Vv), 0.0), th = 1 - Pw(9, 0), ss = std::max(Pw(9, 1), 1e-4); double r = smooth(th - ss, th + ss, fr); if (Pw(9, 3) > 0.5) r *= litK; col = col + Pv(8) * (r * Pw(8, 3)); }
      col = col * Pw(12, 0) + mul(base, Pv(13)) * Pw(12, 1);
      if (Pw(11, 0) > 0.5 && !emisMap.isNull()) col = col + mul(linOf(sample(emisMap, u, v)), Pv(10)) * Pw(10, 3);
      // (01.12: the glitter, as toon_core's hh_glitter — the pixel's span of cells guessed from the die's size, no derivatives here)
      if (Pw(32, 3) > 0) {
        auto fr = [](double x) { return x - std::floor(x); };
        auto hash = [&](double px0, double py0) { double a = fr(px0 * 0.1031), b = fr(py0 * 0.1030), c = fr(px0 * 0.0973);
          const double dd = a * (b + 33.33) + b * (a + 33.33) + c * (c + 33.33); a += dd; b += dd; c += dd;   // (p3 += dot(p3, p3.yxz + 33.33))
          return V3{fr((a + b) * c), fr((a + c) * b), fr((b + c) * a)}; };
        const double D = std::max(Pw(33, 0), 1.0), qx = u * D, qy = v * D, cx = std::floor(qx), cy = std::floor(qy), fx = qx - cx, fy = qy - cy;
        const double px = D / (W * 1.4);
        const V3 h1 = hash(cx, cy), h2 = hash(cx + 37, cy + 17);
        if (h1.z <= Pw(34, 0)) {
          const double r = 0.5 * sat(Pw(33, 1)) * (0.55 + 0.45 * h2.z), ox = r + (1 - 2 * r) * h1.x, oy = r + (1 - 2 * r) * h1.y, aa = std::max(px * 0.7, 0.01);
          double cov = 1 - smooth(r - aa, r + aa, std::hypot(fx - ox, fy - oy)); cov = cov + (3.14159 * r * r - cov) * sat(px - 0.6);
          const V3 upv = std::abs(n.y) < 0.95 ? V3{0, 1, 0} : V3{1, 0, 0};
          const V3 t1 = nrm(V3{upv.y * n.z - upv.z * n.y, upv.z * n.x - upv.x * n.z, upv.x * n.y - upv.y * n.x}), t2{n.y * t1.z - n.z * t1.y, n.z * t1.x - n.x * t1.z, n.x * t1.y - n.y * t1.x};
          const double tk = sat(Pw(33, 2)) * 1.2; const V3 nf = nrm(n + t1 * ((h2.x * 2 - 1) * tk) + t2 * ((h2.y * 2 - 1) * tk));
          const double th = 0.9 + (0.9995 - 0.9) * sat(Pw(33, 3)), fl = smooth(th, th + (1 - th) * 0.35, dot(nf, H));
          const double lit = smooth(-0.05, 0.15, dot(n, L)) * (1 - sat(Pw(34, 1))) + sat(Pw(34, 1));
          const V3 tint = mul(Pv(32), mix(V3{1, 1, 1}, base, sat(Pw(34, 2))));
          col = col + tint * (cov * fl * lit * Pw(32, 3) * Pw(12, 0)); } }
    }
    return qRgba(int(srgb(col.x) * 255 + 0.5), int(srgb(col.y) * 255 + 0.5), int(srgb(col.z) * 255 + 0.5), 255); };
  const QColor olc = toon::col(P, "outlineColor");
  if (g_shape == 3) {                                            // (the head: Head Collision's preset mesh, drawn with a depth buffer)
    const HeadMesh& M = headMesh(); std::vector<float> zb(size_t(W) * size_t(W), 1e30f);
    auto proj = [&](V3 q, double& X, double& Y, double& Z) { X = (dot(q, right) / ext + 1) * 0.5 * W; Y = (1 - dot(q, up) / ext) * 0.5 * W; Z = dot(q, dir); };
    for (const auto& t : M.tri) {
      double X[3], Y[3], Z[3]; for (int k = 0; k < 3; k++) proj(M.pos[size_t(t.v[k])], X[k], Y[k], Z[k]);
      const double area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]); if (std::abs(area) < 1e-12) continue;
      const int x0 = std::max(0, int(std::floor(std::min({X[0], X[1], X[2]})))), x1 = std::min(W - 1, int(std::ceil(std::max({X[0], X[1], X[2]}))));
      const int y0 = std::max(0, int(std::floor(std::min({Y[0], Y[1], Y[2]})))), y1 = std::min(W - 1, int(std::ceil(std::max({Y[0], Y[1], Y[2]}))));
      for (int y = y0; y <= y1; y++) { auto* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = x0; x <= x1; x++) { const double px2 = x + 0.5, py2 = y + 0.5;
          const double w0 = ((X[1] - px2) * (Y[2] - py2) - (X[2] - px2) * (Y[1] - py2)) / area, w1 = ((X[2] - px2) * (Y[0] - py2) - (X[0] - px2) * (Y[2] - py2)) / area, w2 = 1 - w0 - w1;
          if (w0 < -1e-7 || w1 < -1e-7 || w2 < -1e-7) continue;
          const float z = float(w0 * Z[0] + w1 * Z[1] + w2 * Z[2]); float& zz = zb[size_t(y) * size_t(W) + size_t(x)]; if (z >= zz) continue; zz = z;
          V3 n = nrm(M.nrm[size_t(t.v[0])] * w0 + M.nrm[size_t(t.v[1])] * w1 + M.nrm[size_t(t.v[2])] * w2); if (dot(n, dir) > 0) n = n * -1.0;
          const double u = t.uv[0][0] * w0 + t.uv[1][0] * w1 + t.uv[2][0] * w2, v = t.uv[0][1] * w0 + t.uv[1][1] * w1 + t.uv[2][1] * w2;
          row[x] = shadeAt(n, u, v); } } }
    if (outline) { const int r = std::max(1, int(std::lround(olW / (2 * ext) * W)));   // (the toon's outline: round the silhouette)
      QImage o2 = out; for (int y = 0; y < W; y++) { auto* row = reinterpret_cast<QRgb*>(o2.scanLine(y));
        for (int x = 0; x < W; x++) { if (qAlpha(row[x])) continue; bool near = false;
          for (int dy = -r; dy <= r && !near; dy++) for (int dx = -r; dx <= r && !near; dx++) { const int xx = x + dx, yy = y + dy;
            if (xx >= 0 && yy >= 0 && xx < W && yy < W && dx * dx + dy * dy <= r * r && zb[size_t(yy) * size_t(W) + size_t(xx)] < 1e29f) near = true; }
          if (near) row[x] = qRgba(olc.red(), olc.green(), olc.blue(), 255); } } out = o2; }
    return out.scaled(px, px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  }
  // (the shape seen from the preview's camera — what each pixel hits, its normal, its UV, how near the silhouette passes — is the same
  //  for every material: marched once per shape and size and kept; only the shading is done per material. Before, every die marched
  //  the soft-max SDF again — 0.6–1.9 s stalls as the library's window built its gallery, 29.11)
  struct GPx { V3 n; float u = 0, v = 0, dmin = 1e9f; bool hit = false; };
  static std::map<std::pair<int, int>, std::vector<GPx>> gcache; static std::mutex gmx;
  std::vector<GPx> G;
  { std::lock_guard<std::mutex> lk(gmx); const auto f = gcache.find({g_shape, W}); if (f != gcache.end()) G = f->second; }
  if (G.empty()) {
    G.resize(size_t(W) * size_t(W));
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
      GPx& g = G[size_t(y) * size_t(W) + size_t(x)];
      const double sx = (x + 0.5) / W * 2 - 1, sy = 1 - (y + 0.5) / W * 2;
      V3 o = right * (sx * ext) + up * (sy * ext) - dir * 6.0; double t = 0, dmin = 1e9; bool hit = false; V3 p;
      for (int k = 0; k < 90; k++) { p = o + dir * t; const double d = sdf(p); dmin = std::min(dmin, d); if (d < 0.0008) { hit = true; break; } t += d * 0.8; if (t > 12) break; }
      g.dmin = float(dmin); g.hit = hit; if (!hit) continue;
      g.n = normalAt(p);
      // (the map wrapped round it: U — round the axis, V — up; the tile — the picture whole on it)
      double u = std::atan2(p.z, p.x) / (2 * M_PI) + 0.5, v = std::clamp(p.y / 2.5 + 0.5, 0.0, 1.0);
      if (g_shape == 1) { u = p.x * 0.5 + 0.5; v = p.y * 0.5 + 0.5; }
      else if (g_shape == 0) v = std::asin(std::clamp(p.y / std::max(len(p), 1e-6), -1.0, 1.0)) / M_PI + 0.5;
      else if (g_shape == 4) v = std::clamp(p.y / 2.0 + 0.5, 0.0, 1.0);
      g.u = float(u); g.v = float(v); }
    std::lock_guard<std::mutex> lk(gmx); if (gcache.size() > 24) gcache.clear(); gcache[{g_shape, W}] = G;
  }
  for (int y = 0; y < W; y++) { auto* row = reinterpret_cast<QRgb*>(out.scanLine(y));
    for (int x = 0; x < W; x++) { const GPx& g = G[size_t(y) * size_t(W) + size_t(x)];
      if (!g.hit) { if (outline && g.dmin < olW) row[x] = qRgba(olc.red(), olc.green(), olc.blue(), 255); continue; }
      row[x] = shadeAt(g.n, g.u, g.v); } }
  return out.scaled(px, px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

}  // namespace hm::matpreview
