// ⌇ A setting along a lock as a graph (the author, 28.11: "for all the modifiers the same adjustment — not only with
// sliders, with graphs"): the setting's value × the graph at the place along the lock (t 0 — the root / start, 1 — the
// tip / end). Kept in the item's "p" as "g_<key>": [[t, ×], …] (at least two points), its smoothing "g_<key>Sm" and its
// mode "g_<key>Mode" (the author, 28.11: "a rounded curve mode, and a mode where the anchors have handles — fully
// adjustable"):
//   0 Smooth  — a monotone curve through the points (no overshoot); Smoothing blends it toward straight lines
//   1 Round   — a rounded curve through the points (Catmull-Rom: it swings past them, as a drawn curve does); Smoothing too
//   2 Handles — each piece a Bézier between two anchors, every anchor its own two handles: a point [t, ×, in.t, in.×,
//               out.t, out.×] (the handles' ends relative to the anchor). A handle reaches at most to the next anchor along
//               t, so the graph stays a graph (one value at each place)
// No graph — ×1 everywhere. (The braid of segments keeps its own names: "graph", "gflat", "ginfl", … — the same graphs.)
#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace hm::pgraph {

using Pts = std::vector<std::array<double, 2>>;
using Hnd = std::vector<std::array<double, 4>>;                // (per anchor: in.t, in.×, out.t, out.× — relative)
enum Mode { Smooth = 0, Round = 1, Handles = 2 };

inline size_t seg(const Pts& g, double t) { size_t i = 0; while (i + 2 < g.size() && t > g[i + 1][0]) i++; return i; }
inline double linear(const Pts& g, double t) {
  const size_t i = seg(g, t); const double h = g[i + 1][0] - g[i][0], s = h > 1e-12 ? (t - g[i][0]) / h : 0;
  return g[i][1] + s * (g[i + 1][1] - g[i][1]);
}
inline double hermite(const Pts& g, const std::vector<double>& m, double t) {
  const size_t i = seg(g, t); const double h = g[i + 1][0] - g[i][0], s = h > 1e-12 ? (t - g[i][0]) / h : 0, s2 = s * s, s3 = s2 * s;
  return (2 * s3 - 3 * s2 + 1) * g[i][1] + (s3 - 2 * s2 + s) * h * m[i] + (-2 * s3 + 3 * s2) * g[i + 1][1] + (s3 - s2) * h * m[i + 1];
}
// the slopes at the points: monotone (Fritsch–Carlson) or rounded (Catmull-Rom by the neighbours)
inline std::vector<double> slopes(const Pts& g, bool round) {
  const size_t n = g.size(); std::vector<double> d(n - 1), m(n);
  for (size_t k = 0; k + 1 < n; k++) { const double hk = g[k + 1][0] - g[k][0]; d[k] = hk > 1e-12 ? (g[k + 1][1] - g[k][1]) / hk : 0; }
  m[0] = d[0]; m[n - 1] = d[n - 2];
  if (round) { for (size_t k = 1; k + 1 < n; k++) { const double hh = g[k + 1][0] - g[k - 1][0]; m[k] = hh > 1e-12 ? (g[k + 1][1] - g[k - 1][1]) / hh : 0; }
    if (n > 2) { m[0] = 1.5 * d[0] - 0.5 * m[1]; m[n - 1] = 1.5 * d[n - 2] - 0.5 * m[n - 2]; }   // (the ends: rounded into the first / last piece too)
    return m; }
  for (size_t k = 1; k + 1 < n; k++) m[k] = d[k - 1] * d[k] <= 0 ? 0 : (d[k - 1] + d[k]) / 2;
  for (size_t k = 0; k + 1 < n; k++) { if (std::abs(d[k]) < 1e-12) { m[k] = m[k + 1] = 0; continue; } const double a = m[k] / d[k], b = m[k + 1] / d[k], q = a * a + b * b; if (q > 9) { const double c = 3 / std::sqrt(q); m[k] = c * a * d[k]; m[k + 1] = c * b * d[k]; } }
  return m;
}
// a Bézier piece's handle ends, kept within the piece along t (the graph one value at each place)
inline void pieceCtl(const Pts& g, const Hnd& h, size_t i, double c[4][2]) {
  const double w = g[i + 1][0] - g[i][0];
  const double ox = std::clamp(h[i][2], 0.0, w), ix = std::clamp(h[i + 1][0], -w, 0.0);
  c[0][0] = g[i][0]; c[0][1] = g[i][1]; c[1][0] = g[i][0] + ox; c[1][1] = g[i][1] + h[i][3];
  c[2][0] = g[i + 1][0] + ix; c[2][1] = g[i + 1][1] + h[i + 1][1]; c[3][0] = g[i + 1][0]; c[3][1] = g[i + 1][1];
}
inline double bez(double a, double b, double c, double d, double s) { const double u = 1 - s; return u * u * u * a + 3 * u * u * s * b + 3 * u * s * s * c + s * s * s * d; }
inline double handles(const Pts& g, const Hnd& h, double t) {
  const size_t i = seg(g, t); double c[4][2]; pieceCtl(g, h, i, c);
  double lo = 0, hi = 1; for (int k = 0; k < 40; k++) { const double m = (lo + hi) / 2; if (bez(c[0][0], c[1][0], c[2][0], c[3][0], m) < t) lo = m; else hi = m; }   // (x along the piece rises: its handles kept inside it)
  return bez(c[0][1], c[1][1], c[2][1], c[3][1], (lo + hi) / 2);
}

// the graph at t (≥ 0)
inline double eval(const Pts& g, double t, double smooth = 1, int mode = Smooth, const Hnd* h = nullptr) {
  if (g.empty()) return 1; if (g.size() == 1 || t <= g.front()[0]) return g.front()[1]; if (t >= g.back()[0]) return g.back()[1];
  if (mode == Handles && h && h->size() == g.size()) return std::max(0.0, handles(g, *h, t));
  const double lin = linear(g, t); if (smooth <= 0) return lin;
  const double cub = hermite(g, slopes(g, mode == Round), t);
  return std::max(0.0, smooth >= 1 ? cub : lin + (cub - lin) * smooth);
}

// handles that keep the curve as it is now (switching to Handles; a new anchor): each anchor's slope there, a third of
// the way to its neighbours
inline Hnd autoHandles(const Pts& g, double smooth, int mode, const Hnd* h = nullptr) {
  Hnd out(g.size(), {0, 0, 0, 0}); if (g.size() < 2) return out;
  for (size_t i = 0; i < g.size(); i++) {
    const double e = 1e-4, a = std::max(g.front()[0], g[i][0] - e), b = std::min(g.back()[0], g[i][0] + e);
    const double m = b > a ? (eval(g, b, smooth, mode, h) - eval(g, a, smooth, mode, h)) / (b - a) : 0;
    if (i > 0) { const double dx = -(g[i][0] - g[i - 1][0]) / 3; out[i][0] = dx; out[i][1] = m * dx; }
    if (i + 1 < g.size()) { const double dx = (g[i + 1][0] - g[i][0]) / 3; out[i][2] = dx; out[i][3] = m * dx; }
  }
  return out;
}

inline Pts read(const QJsonValue& v, double ymax = 4, Hnd* h = nullptr) {
  std::vector<std::array<double, 6>> all;
  for (const QJsonValue& x : v.toArray()) { const QJsonArray q = x.toArray(); if (q.size() != 2 && q.size() != 6) continue;
    std::array<double, 6> r{std::clamp(q[0].toDouble(), 0.0, 1.0), std::clamp(q[1].toDouble(), 0.0, ymax), 0, 0, 0, 0};
    if (q.size() == 6) for (int k = 2; k < 6; k++) r[size_t(k)] = q[k].toDouble();
    all.push_back(r); }
  std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a[0] < b[0]; });
  Pts out; for (auto& r : all) out.push_back({r[0], r[1]}); if (out.size() < 2) out.clear();
  if (h) { h->clear(); if (!out.empty()) for (auto& r : all) h->push_back({r[2], r[3], r[4], r[5]}); }
  return out;
}
inline QJsonArray toJson(const Pts& P, const Hnd* h = nullptr) {
  QJsonArray a; for (size_t i = 0; i < P.size(); i++) { QJsonArray q{P[i][0], P[i][1]}; if (h && h->size() == P.size()) for (double x : (*h)[i]) q.append(x); a.append(q); } return a;
}

// one setting's graph, read once (a loop along the lock evaluates it many times)
struct G {
  Pts pts; Hnd h; double sm = 1; int mode = Smooth;
  bool on() const { return pts.size() >= 2; }
  double operator()(double t) const { return on() ? eval(pts, t, sm, mode, &h) : 1.0; }
  double maxv() const { if (!on()) return 1; double m = 0; for (int k = 0; k <= 64; k++) m = std::max(m, (*this)(k / 64.0)); return m; }
};
inline QString gkey(const QString& key) { return "g_" + key; }
// (by the graph's own name in "p": its smoothing "<name>Sm", its mode "<name>Mode")
inline G ofRaw(const QJsonObject& p, const QString& name, double ymax = 4) {
  G g; g.pts = read(p.value(name), ymax, &g.h); const QJsonValue s = p.value(name + "Sm"); g.sm = s.isDouble() ? std::clamp(s.toDouble(), 0.0, 1.0) : 1.0;
  g.mode = std::clamp(p.value(name + "Mode").toInt(Smooth), 0, 2); return g;
}
inline G of(const QJsonObject& p, const QString& key) { return ofRaw(p, gkey(key)); }
inline double at(const QJsonObject& p, const QString& key, double t) { if (!p.contains(gkey(key))) return 1.0; return of(p, key)(t); }

}  // namespace hm::pgraph
