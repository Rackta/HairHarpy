#include "scene/CoatUv.h"
#include <QFile>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

namespace hm::coatuv {

namespace {
template <class T> bool get(const QByteArray& b, qsizetype& p, T& v) { if (p < 0 || p + qsizetype(sizeof(T)) > b.size()) return false; std::memcpy(&v, b.constData() + p, sizeof(T)); p += sizeof(T); return true; }
template <class T> void put(QByteArray& b, T v) { b.append(reinterpret_cast<const char*>(&v), sizeof(T)); }
QString decodeName(const QByteArray& s) { const QString u = QString::fromUtf8(s); return u.contains(QChar(0xFFFD)) ? QString::fromLatin1(s) : u; }
}  // namespace

bool read(const QString& path, File& f, QString* why) {
  auto fail = [&](const QString& w) { if (why) *why = w; return false; };
  QFile fl(path); if (!fl.open(QIODevice::ReadOnly)) return fail(QStringLiteral("cannot open the file"));
  f = File(); f.raw = fl.readAll(); const QByteArray& b = f.raw;
  if (!b.startsWith("SMLC")) return fail(QStringLiteral("not a 3D-Coat .uv file (no SMLC)"));
  qsizetype p = 8; quint32 tabN = 0; if (!get(b, p, tabN) || tabN > 10000000) return fail(QStringLiteral("damaged header"));
  p = 16 + qsizetype(tabN) * 8; f.marksAt = p; quint32 nm = 0; if (!get(b, p, nm) || p + qsizetype(nm) * 12 > b.size()) return fail(QStringLiteral("damaged edge marks"));
  for (quint32 i = 0; i < nm; i++) { qint32 a, c, one; get(b, p, a); get(b, p, c); get(b, p, one); if (a < 0) f.otherMarks.push_back({a, c}); else f.cutMarks.push_back({a, c}); }
  f.marksEnd = p;
  // the XML: the groups and the UV Sets
  const QByteArray endTag = "</ClassArray.RetopoUVSet>"; const qsizetype xs = b.indexOf("6REV:", f.marksEnd); qsizetype xe = b.indexOf(endTag, xs < 0 ? 0 : xs);
  if (xs < 0 || xe < 0) return fail(QStringLiteral("no retopo groups / UV sets in the file"));
  xe += endTag.size();
  const QByteArray xml = b.mid(xs, xe - xs);
  { static const QRegularExpression gr("<RetopoGroup>.*?<Name>(.*?)</Name>", QRegularExpression::DotMatchesEverythingOption), sr("<RetopoUVSet>\\s*<Name>(.*?)</Name>", QRegularExpression::DotMatchesEverythingOption);
    const QString x = QString::fromLatin1(xml);   // (byte for byte: a name's bytes decoded below)
    for (auto it = gr.globalMatch(x); it.hasNext();) f.groups << decodeName(it.next().captured(1).toLatin1());
    for (auto it = sr.globalMatch(x); it.hasNext();) f.sets << decodeName(it.next().captured(1).toLatin1()); }
  p = xe + 2;                                                  // ("\n\0")
  quint32 nv = 0; if (!get(b, p, nv) || p + qsizetype(nv) * 12 > b.size()) return fail(QStringLiteral("damaged points"));
  f.pos.resize(nv); for (quint32 i = 0; i < nv; i++) { float x, y, z; get(b, p, x); get(b, p, y); get(b, p, z); f.pos[i] = Vec3(x, y, z); }
  f.uvAt = p; quint32 nt = 0; if (!get(b, p, nt) || p + qsizetype(nt) * 8 > b.size()) return fail(QStringLiteral("damaged UV points"));
  f.uv.resize(nt); for (quint32 i = 0; i < nt; i++) { float u, v; get(b, p, u); get(b, p, v); f.uv[i] = {u, v}; }
  quint32 nf = 0; if (!get(b, p, nf) || nf > 50000000) return fail(QStringLiteral("damaged polygons"));
  f.faces.resize(nf);
  for (quint32 i = 0; i < nf; i++) {
    quint32 a = 0, g = 0, n = 0, m = 0; quint8 x = 0; if (!get(b, p, a) || !get(b, p, g) || !get(b, p, x) || !get(b, p, n) || n > 4096) return fail(QStringLiteral("damaged polygon %1").arg(i));
    Face& F = f.faces[i]; F.group = int(a >> 8); F.set = int(g >> 8); F.v.resize(n);
    for (quint32 k = 0; k < n; k++) { quint32 v; if (!get(b, p, v) || v >= nv) return fail(QStringLiteral("damaged polygon %1").arg(i)); F.v[k] = int(v); }
    if (!get(b, p, m) || m != n) return fail(QStringLiteral("damaged polygon %1").arg(i));
    F.t.resize(m); for (quint32 k = 0; k < m; k++) { quint32 t; if (!get(b, p, t) || t >= nt) return fail(QStringLiteral("damaged polygon %1").arg(i)); F.t[k] = int(t); }
    if (n > 3 && F.v.front() == F.v.back()) { F.v.pop_back(); F.t.pop_back(); }   // (closed: the first point again)
  }
  f.facesEnd = p;
  return true;
}

QByteArray write(const File& base, const std::vector<std::array<float, 2>>& uv, const std::vector<std::vector<int>>& faceT, const std::vector<char>& changed) {
  const QByteArray& b = base.raw;
  // the cut edges: where the two polygons of an edge do not share both its UV points, or lie in two sets
  struct E { int f = -1, ta = 0, tb = 0, set = 0; bool cut = false, touched = false; int n = 0; };
  const bool all = changed.size() != base.faces.size();
  std::map<std::pair<int, int>, E> edges;
  for (size_t i = 0; i < base.faces.size(); i++) { const Face& F = base.faces[i]; const auto& T = faceT[i]; const size_t n = F.v.size();
    for (size_t k = 0; k < n; k++) { int va = F.v[k], vb = F.v[(k + 1) % n], ta = T[k], tb = T[(k + 1) % n]; if (va > vb) { std::swap(va, vb); std::swap(ta, tb); }
      E& e = edges[{va, vb}]; e.n++; if (all || changed[i]) e.touched = true;
      if (e.f < 0) { e.f = int(i); e.ta = ta; e.tb = tb; e.set = F.set; } else if (e.ta != ta || e.tb != tb || e.set != F.set) e.cut = true; } }
  std::vector<std::array<int, 2>> cuts;
  for (const auto& c : base.cutMarks) { const auto it = edges.find({std::min(c[0], c[1]), std::max(c[0], c[1])}); if (it == edges.end() || !it->second.touched) cuts.push_back(c); }   // (3D-Coat's own where nothing changed)
  for (const auto& [k, e] : edges) if (e.touched && e.cut && e.n == 2) cuts.push_back({k.first, k.second});
  QByteArray marks; put<quint32>(marks, quint32(cuts.size() + base.otherMarks.size()));
  // (as 3D-Coat wrote them: the cut edges and the other marks mixed — the order is not read back; ours first)
  for (const auto& c : cuts) { put<qint32>(marks, c[0]); put<qint32>(marks, c[1]); put<qint32>(marks, 1); }
  for (const auto& c : base.otherMarks) { put<qint32>(marks, c[0]); put<qint32>(marks, c[1]); put<qint32>(marks, 1); }
  QByteArray head = b.left(base.marksAt);
  // (the header's table: an entry holding the old marks' byte size holds the new one — the one link to them found)
  { quint32 tabN = 0; std::memcpy(&tabN, head.constData() + 8, 4); const quint32 oldSize = quint32(base.marksEnd - base.marksAt);
    for (quint32 i = 0; i < tabN; i++) { quint32 v = 0; std::memcpy(&v, head.constData() + 16 + 8 * i + 4, 4); if (v == oldSize) { const quint32 nv = quint32(marks.size()); std::memcpy(head.data() + 16 + 8 * i + 4, &nv, 4); } } }
  QByteArray out = head + marks + b.mid(base.marksEnd, base.uvAt - base.marksEnd);
  put<quint32>(out, quint32(uv.size())); for (const auto& t : uv) { put<float>(out, t[0]); put<float>(out, t[1]); }
  put<quint32>(out, quint32(base.faces.size()));
  for (size_t i = 0; i < base.faces.size(); i++) { const Face& F = base.faces[i]; const auto& T = faceT[i];
    put<quint32>(out, quint32(F.group) << 8 | 1u); put<quint32>(out, quint32(F.set) << 8); put<quint8>(out, 0);
    put<quint32>(out, quint32(F.v.size() + 1)); for (int v : F.v) put<quint32>(out, quint32(v)); put<quint32>(out, quint32(F.v.front()));
    put<quint32>(out, quint32(T.size() + 1)); for (int t : T) put<quint32>(out, quint32(t)); put<quint32>(out, quint32(T.front())); }
  out += b.mid(base.facesEnd);
  return out;
}

// ---------- matching ----------
Vec3 Similarity::apply(const Vec3& p) const {
  return Vec3(s * (R[0][0] * p.x + R[0][1] * p.y + R[0][2] * p.z) + t.x, s * (R[1][0] * p.x + R[1][1] * p.y + R[1][2] * p.z) + t.y, s * (R[2][0] * p.x + R[2][1] * p.y + R[2][2] * p.z) + t.z);
}
namespace {
// the eigen of a symmetric n × n matrix (Jacobi): values w, vectors in the columns of V
template <int N> void jacobi(double A[N][N], double w[N], double V[N][N]) {
  for (int i = 0; i < N; i++) for (int j = 0; j < N; j++) V[i][j] = i == j;
  for (int sweep = 0; sweep < 60; sweep++) {
    double off = 0; for (int i = 0; i < N; i++) for (int j = i + 1; j < N; j++) off += A[i][j] * A[i][j]; if (off < 1e-22) break;
    for (int p = 0; p < N; p++) for (int q = p + 1; q < N; q++) { if (std::abs(A[p][q]) < 1e-30) continue;
      const double th = (A[q][q] - A[p][p]) / (2 * A[p][q]); const double t = (th >= 0 ? 1 : -1) / (std::abs(th) + std::sqrt(th * th + 1)); const double c = 1 / std::sqrt(t * t + 1), s = t * c;
      for (int k = 0; k < N; k++) { const double akp = A[k][p], akq = A[k][q]; A[k][p] = c * akp - s * akq; A[k][q] = s * akp + c * akq; }
      for (int k = 0; k < N; k++) { const double apk = A[p][k], aqk = A[q][k]; A[p][k] = c * apk - s * aqk; A[q][k] = s * apk + c * aqk; }
      for (int k = 0; k < N; k++) { const double vkp = V[k][p], vkq = V[k][q]; V[k][p] = c * vkp - s * vkq; V[k][q] = s * vkp + c * vkq; } } }
  for (int i = 0; i < N; i++) w[i] = A[i][i];
}
Vec3 meanOf(const std::vector<Vec3>& a) { Vec3 m; for (const Vec3& p : a) m += p; return a.empty() ? m : m / double(a.size()); }
// the principal axes (columns, by falling variance) and the RMS radius
void axes(const std::vector<Vec3>& a, const Vec3& m, double E[3][3], double& rms) {
  double C[3][3] = {}; for (const Vec3& p0 : a) { const double d[3] = {p0.x - m.x, p0.y - m.y, p0.z - m.z}; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) C[i][j] += d[i] * d[j]; }
  double w[3], V[3][3]; jacobi<3>(C, w, V); int o[3] = {0, 1, 2}; std::sort(o, o + 3, [&](int x, int y) { return w[x] > w[y]; });
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) E[i][j] = V[i][o[j]];
  rms = std::sqrt(std::max(1e-30, (w[0] + w[1] + w[2]) / std::max<size_t>(1, a.size())));
}
// the best similarity a → b for paired points (Horn's quaternion)
Similarity fit(const std::vector<Vec3>& a, const std::vector<Vec3>& b, double fixedScale = 0) {
  Similarity S; const Vec3 ma = meanOf(a), mb = meanOf(b); double M[3][3] = {}, sa = 0, sb = 0;
  for (size_t i = 0; i < a.size(); i++) { const double p[3] = {a[i].x - ma.x, a[i].y - ma.y, a[i].z - ma.z}, q[3] = {b[i].x - mb.x, b[i].y - mb.y, b[i].z - mb.z};
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) M[r][c] += p[r] * q[c]; sa += p[0] * p[0] + p[1] * p[1] + p[2] * p[2]; sb += q[0] * q[0] + q[1] * q[1] + q[2] * q[2]; }
  double N[4][4] = {{M[0][0] + M[1][1] + M[2][2], M[1][2] - M[2][1], M[2][0] - M[0][2], M[0][1] - M[1][0]},
                    {M[1][2] - M[2][1], M[0][0] - M[1][1] - M[2][2], M[0][1] + M[1][0], M[2][0] + M[0][2]},
                    {M[2][0] - M[0][2], M[0][1] + M[1][0], -M[0][0] + M[1][1] - M[2][2], M[1][2] + M[2][1]},
                    {M[0][1] - M[1][0], M[2][0] + M[0][2], M[1][2] + M[2][1], -M[0][0] - M[1][1] + M[2][2]}};
  double w[4], V[4][4]; jacobi<4>(N, w, V); int k = 0; for (int i = 1; i < 4; i++) if (w[i] > w[k]) k = i;
  const double q0 = V[0][k], qx = V[1][k], qy = V[2][k], qz = V[3][k];
  S.R[0][0] = q0 * q0 + qx * qx - qy * qy - qz * qz; S.R[0][1] = 2 * (qx * qy - q0 * qz); S.R[0][2] = 2 * (qx * qz + q0 * qy);
  S.R[1][0] = 2 * (qy * qx + q0 * qz); S.R[1][1] = q0 * q0 - qx * qx + qy * qy - qz * qz; S.R[1][2] = 2 * (qy * qz - q0 * qx);
  S.R[2][0] = 2 * (qz * qx - q0 * qy); S.R[2][1] = 2 * (qz * qy + q0 * qx); S.R[2][2] = q0 * q0 - qx * qx - qy * qy + qz * qz;
  S.s = fixedScale > 0 ? fixedScale : sa > 0 ? std::sqrt(sb / sa) : 1; S.t = Vec3(0, 0, 0); const Vec3 ra = S.apply(ma); S.t = mb - ra;
  return S;
}
}  // namespace

Similarity fitPairs(const std::vector<Vec3>& a, const std::vector<Vec3>& b, double fixedScale) { return fit(a, b, fixedScale); }

std::vector<int> nearest(const std::vector<Vec3>& pts, const std::vector<Vec3>& query) {
  std::vector<int> out(query.size(), -1); if (pts.empty()) return out;
  Vec3 lo = pts[0], hi = pts[0]; for (const Vec3& p : pts) { lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z); hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z); }
  const double diag = std::max(1e-9, std::sqrt((hi.x - lo.x) * (hi.x - lo.x) + (hi.y - lo.y) * (hi.y - lo.y) + (hi.z - lo.z) * (hi.z - lo.z)));
  const double cell = std::max(diag / std::cbrt(double(pts.size())) * 1.5, diag * 1e-4);
  auto key = [&](long long x, long long y, long long z) { return (x * 73856093LL) ^ (y * 19349663LL) ^ (z * 83492791LL); };
  std::unordered_multimap<long long, int> grid; grid.reserve(pts.size() * 2);
  auto ci = [&](double v, double o) { return (long long)std::floor((v - o) / cell); };
  for (size_t i = 0; i < pts.size(); i++) grid.emplace(key(ci(pts[i].x, lo.x), ci(pts[i].y, lo.y), ci(pts[i].z, lo.z)), int(i));
  for (size_t q = 0; q < query.size(); q++) {
    const Vec3& p = query[q]; const long long cx = ci(p.x, lo.x), cy = ci(p.y, lo.y), cz = ci(p.z, lo.z); double best = 1e300; int bi = -1;
    for (int r = 0; r < 64 && bi < 0; r++) {                   // (rings outward until something is found, then one ring more)
      for (int pass = 0; pass < 2; pass++) { const int R = r + pass; if (pass && bi < 0) break;
        for (long long dx = -R; dx <= R; dx++) for (long long dy = -R; dy <= R; dy++) for (long long dz = -R; dz <= R; dz++) {
          if (std::max({std::llabs(dx), std::llabs(dy), std::llabs(dz)}) != R) continue;
          auto range = grid.equal_range(key(cx + dx, cy + dy, cz + dz));
          for (auto it = range.first; it != range.second; ++it) { const Vec3& o = pts[size_t(it->second)]; const double d = (o.x - p.x) * (o.x - p.x) + (o.y - p.y) * (o.y - p.y) + (o.z - p.z) * (o.z - p.z); if (d < best) { best = d; bi = it->second; } } }
        if (pass == 0 && bi >= 0) continue; } }
    out[q] = bi; }
  return out;
}

Similarity align(const std::vector<Vec3>& a, const std::vector<Vec3>& b, double* err) {
  if (a.empty() || b.empty()) { if (err) *err = 1e9; return {}; }
  const Vec3 ma = meanOf(a), mb = meanOf(b); double Ea[3][3], Eb[3][3], ra, rb; axes(a, ma, Ea, ra); axes(b, mb, Eb, rb);
  double bScale = rb; Vec3 lo = b[0], hi = b[0]; for (const Vec3& p : b) { lo.x = std::min(lo.x, p.x); lo.y = std::min(lo.y, p.y); lo.z = std::min(lo.z, p.z); hi.x = std::max(hi.x, p.x); hi.y = std::max(hi.y, p.y); hi.z = std::max(hi.z, p.z); }
  const double size = std::max(1e-9, (hi - lo).length());
  // (a sample for the trials: big meshes tried on every k-th point)
  std::vector<Vec3> as; const size_t step = std::max<size_t>(1, a.size() / 3000); for (size_t i = 0; i < a.size(); i += step) as.push_back(a[i]);
  auto meanErr = [&](const Similarity& S, const std::vector<Vec3>& pts) { std::vector<Vec3> q; q.reserve(pts.size()); for (const Vec3& p : pts) q.push_back(S.apply(p)); const auto nn = nearest(b, q); double e = 0; size_t n = 0; for (size_t i = 0; i < q.size(); i++) if (nn[i] >= 0) { e += (b[size_t(nn[i])] - q[i]).length(); n++; } return n ? e / double(n) + size * double(q.size() - n) / double(q.size()) : 1e300; };
  auto icp = [&](Similarity S, int iters) { for (int it = 0; it < iters; it++) { std::vector<Vec3> q; q.reserve(as.size()); for (const Vec3& p : as) q.push_back(S.apply(p)); const auto nn = nearest(b, q);
      std::vector<Vec3> aa, bb; for (size_t i = 0; i < nn.size(); i++) if (nn[i] >= 0) { aa.push_back(as[i]); bb.push_back(b[size_t(nn[i])]); } if (aa.size() < 3) break; const Similarity N = fit(aa, bb, S.s); if (meanErr(N, as) > meanErr(S, as) * 0.9999) break; S = N; } return S; };
  Similarity best; double bestE = 1e300;
  // (the identity first: often the same place; then the principal axes matched with every sign)
  { Similarity I; I.s = bScale / ra; I.t = mb - I.apply(ma); const Similarity S = icp(I, 20); const double e = meanErr(S, as); if (e < bestE) { bestE = e; best = S; } }
  if (bestE > size * 1e-4) for (int sg = 0; sg < 8; sg++) {
    const double sx = sg & 1 ? -1 : 1, sy = sg & 2 ? -1 : 1, sz = sg & 4 ? -1 : 1;
    Similarity S; S.s = bScale / ra;
    // R = Eb · diag(s) · Eaᵀ
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) S.R[i][j] = Eb[i][0] * sx * Ea[j][0] + Eb[i][1] * sy * Ea[j][1] + Eb[i][2] * sz * Ea[j][2];
    S.t = Vec3(0, 0, 0); S.t = mb - S.apply(ma);
    S = icp(S, 30); const double e = meanErr(S, as); if (e < bestE) { bestE = e; best = S; }
    if (bestE < size * 1e-5) break; }
  if (err) *err = meanErr(best, a) / size;
  return best;
}

}  // namespace hm::coatuv
