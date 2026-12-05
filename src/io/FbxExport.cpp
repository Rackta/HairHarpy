// FBX export: binary FBX 7.4 (what Maya, 3ds Max, Blender, Unreal, Unity read). Per mesh a Model + Geometry: the polygons
// as they are (quads stay quads), Edges, the normals per polygon corner (the file's own custom normals when the mesh
// has them, else smooth ones split at the hard edges), the smoothing (per edge — soft / hard — or 3ds Max smoothing
// groups per polygon), edge creases, the UVs and the material slots. Y up, centimetres (UnitScaleFactor 1).
#include "io/Export.h"
#include "scene/Topo.h"
#include <QColor>
#include <QDateTime>
#include <QSet>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <unordered_map>

namespace hm {

namespace {

// ---------- the binary node tree ----------
struct Prop { char t; QByteArray d; };      // the type code and its little-endian payload
struct Node {
  QByteArray name; std::vector<Prop> props; std::vector<Node> kids;
  Node(const char* n, std::vector<Prop> p = {}, std::vector<Node> k = {}) : name(n), props(std::move(p)), kids(std::move(k)) {}
};
template <class T> QByteArray le(T v) { QByteArray b(int(sizeof(T)), Qt::Uninitialized); std::memcpy(b.data(), &v, sizeof(T)); return b; }
Prop pI(int32_t v) { return {'I', le(v)}; }
Prop pL(int64_t v) { return {'L', le(v)}; }
Prop pD(double v) { return {'D', le(v)}; }
Prop pC(bool v) { return {'C', QByteArray(1, v ? 1 : 0)}; }
Prop pS(const QByteArray& s) { return {'S', le(uint32_t(s.size())) + s}; }
Prop pR(const QByteArray& s) { return {'R', le(uint32_t(s.size())) + s}; }
template <class T> Prop arr(char t, const std::vector<T>& v) {
  QByteArray b = le(uint32_t(v.size())) + le(uint32_t(0)) + le(uint32_t(v.size() * sizeof(T)));
  b.append(reinterpret_cast<const char*>(v.data()), qsizetype(v.size() * sizeof(T))); return {t, b};
}
Prop pAi(const std::vector<int32_t>& v) { return arr('i', v); }
Prop pAd(const std::vector<double>& v) { return arr('d', v); }

const int SENTINEL = 13;                     // the null record closing a node's children (7.4: 32-bit offsets)
const uint32_t VERSION = 7400;
const unsigned char FILE_ID[16] = {0x28, 0xb3, 0x2a, 0xeb, 0xb6, 0x24, 0xcc, 0xc2, 0xbf, 0xc8, 0xb0, 0x2a, 0xa9, 0x2b, 0xfc, 0xf1};
const unsigned char FOOT_ID[16] = {0xfa, 0xbc, 0xab, 0x09, 0xd0, 0xc8, 0xd4, 0x66, 0xb1, 0x76, 0xfb, 0x83, 0x1c, 0xf7, 0x26, 0x7e};
const unsigned char FOOT_MAGIC[16] = {0xf8, 0x5a, 0x8c, 0x6a, 0xde, 0xf5, 0xd9, 0x7e, 0xec, 0xe9, 0x0c, 0xe3, 0x75, 0x8f, 0x29, 0x0b};

// (a node's children end with a null record, and so does a node with neither properties nor children — unless it's
// the last of its siblings: the layout the FBX SDK writes)
void write(QByteArray& out, const Node& n, bool last) {
  const qsizetype at = out.size(); QByteArray props; for (auto& p : n.props) { props.append(p.t); props.append(p.d); }
  out.append(le(uint32_t(0))); out.append(le(uint32_t(n.props.size()))); out.append(le(uint32_t(props.size())));
  out.append(char(n.name.size())); out.append(n.name); out.append(props);
  for (size_t i = 0; i < n.kids.size(); i++) write(out, n.kids[i], i + 1 == n.kids.size());
  if (!n.kids.empty() || (n.props.empty() && !last)) out.append(QByteArray(SENTINEL, '\0'));
  const uint32_t end = uint32_t(out.size()); std::memcpy(out.data() + at, &end, 4);
}
QByteArray encode(const std::vector<Node>& top) {
  QByteArray out("Kaydara FBX Binary  \0\x1a\0", 23); out.append(le(VERSION));
  for (size_t i = 0; i < top.size(); i++) write(out, top[i], i + 1 == top.size());
  out.append(QByteArray(SENTINEL, '\0'));
  out.append(reinterpret_cast<const char*>(FOOT_ID), 16); out.append(QByteArray(4, '\0'));
  qsizetype pad = ((out.size() + 15) & ~qsizetype(15)) - out.size(); if (pad == 0) pad = 16;
  out.append(QByteArray(pad, '\0')); out.append(le(VERSION)); out.append(QByteArray(120, '\0'));
  out.append(reinterpret_cast<const char*>(FOOT_MAGIC), 16);
  return out;
}
Node p70(const char* name, const char* type, const char* label, const char* flags, std::vector<Prop> vals = {}) {
  std::vector<Prop> p{pS(name), pS(type), pS(label), pS(flags)}; for (auto& v : vals) p.push_back(v); return Node("P", p);
}
QByteArray cls(const QString& name, const char* c) { return name.toUtf8() + QByteArray("\0\x01", 2) + c; }
Node layerInfo(const char* type, int ver, const char* mapping, const char* ref, std::vector<Node> data) {
  std::vector<Node> k{Node("Version", {pI(ver)}), Node("Name", {pS("")}), Node("MappingInformationType", {pS(mapping)}), Node("ReferenceInformationType", {pS(ref)})};
  for (auto& d : data) k.push_back(std::move(d));
  return Node(type, {pI(0)}, std::move(k));
}

// ---------- the mesh's data ----------
inline uint64_t ekey(int a, int b) { if (a > b) std::swap(a, b); return (uint64_t(uint32_t(a)) << 32) | uint32_t(b); }
struct Dsu { std::vector<int> p; explicit Dsu(size_t n) : p(n) { std::iota(p.begin(), p.end(), 0); }
  int find(int x) { while (p[size_t(x)] != x) x = p[size_t(x)] = p[size_t(p[size_t(x)])]; return x; }
  void unite(int a, int b) { a = find(a); b = find(b); if (a != b) p[size_t(a)] = b; } };

// a polygon that names one point twice (a corner doubled where two points were welded) the FBX SDK cannot triangulate — and
// then drops the whole mesh ("unable to triangulate mesh … it will be omitted", Unreal): such a polygon is written without the
// double (a quad becomes a triangle), one left with fewer than three points or with a point twice not side by side is not
// written — as the OBJ export does. Empty: the mesh has none (written as it is)
std::optional<PolyMesh> withoutDoubles(const PolyMesh& m) {
  const int nf = m.faceCount(); const size_t nc = m.faceVerts.size();
  auto keep = [&](int f, std::vector<int>& ks) {
    ks.clear(); const int s = m.faceStart[size_t(f)], e = m.faceStart[size_t(f) + 1];
    for (int k = s; k < e; k++) if (ks.empty() || m.faceVerts[size_t(k)] != m.faceVerts[size_t(ks.back())]) ks.push_back(k);
    while (ks.size() > 1 && m.faceVerts[size_t(ks.back())] == m.faceVerts[size_t(ks.front())]) ks.pop_back();
    std::set<int> uniq; for (int k : ks) uniq.insert(m.faceVerts[size_t(k)]); if (uniq.size() != ks.size() || ks.size() < 3) ks.clear();
    return int(ks.size()) == e - s; };
  std::vector<int> ks; int f0 = 0; while (f0 < nf && keep(f0, ks)) f0++;
  if (f0 == nf) return std::nullopt;
  PolyMesh r = m; r.faceStart = {0}; r.faceVerts.clear();
  const bool uv = m.cornerUV.size() == nc, nor = m.cornerNormal.size() == nc;
  if (uv) r.cornerUV.clear(); if (nor) r.cornerNormal.clear();
  for (auto& s : r.setUV) if (s.size() == nc) s.clear();
  auto perFace = [&](auto& dst, const auto& src) { if (src.size() == size_t(nf)) dst.clear(); };
  perFace(r.faceGroup, m.faceGroup); perFace(r.faceMat, m.faceMat); perFace(r.faceSets, m.faceSets); perFace(r.faceLive, m.faceLive);
  for (int f = 0; f < nf; f++) {
    keep(f, ks); if (ks.empty()) continue;
    for (int k : ks) { r.faceVerts.push_back(m.faceVerts[size_t(k)]); if (uv) r.cornerUV.push_back(m.cornerUV[size_t(k)]); if (nor) r.cornerNormal.push_back(m.cornerNormal[size_t(k)]);
      for (size_t s = 0; s < m.setUV.size(); s++) if (m.setUV[s].size() == nc) r.setUV[s].push_back(m.setUV[s][size_t(k)]); }
    r.faceStart.push_back(int(r.faceVerts.size()));
    if (m.faceGroup.size() == size_t(nf)) r.faceGroup.push_back(m.faceGroup[size_t(f)]);
    if (m.faceMat.size() == size_t(nf)) r.faceMat.push_back(m.faceMat[size_t(f)]);
    if (m.faceSets.size() == size_t(nf)) r.faceSets.push_back(m.faceSets[size_t(f)]);
    if (m.faceLive.size() == size_t(nf)) r.faceLive.push_back(m.faceLive[size_t(f)]);
  }
  return r;
}

struct Built { std::vector<Node> objects; std::vector<Node> conns; int models = 0, geoms = 0, mats = 0; std::map<QString, int64_t> matIds; };   // (matIds: one Material per name — the meshes of a UV set share it)

void buildMesh(Built& B, const ExportMesh& em, double sc, bool groups, int64_t& nextId, QSet<QString>& used) {
  // (the hair flows' coordinates ride through the clean-up as one more UV list — the last one — and come off it after)
  const bool hasFlow = em.flow.size() == em.mesh->faceVerts.size() && !em.flow.empty();
  std::optional<PolyMesh> withFlow; if (hasFlow) { withFlow = *em.mesh; withFlow->setUV.push_back(em.flow); }
  const PolyMesh& src = withFlow ? *withFlow : *em.mesh;
  std::optional<PolyMesh> clean = withoutDoubles(src);
  PolyMesh mFlowLess; std::vector<std::array<float, 2>> flowC;
  if (hasFlow) { mFlowLess = clean ? std::move(*clean) : src; flowC = std::move(mFlowLess.setUV.back()); mFlowLess.setUV.pop_back(); clean.reset(); }
  const PolyMesh& m = hasFlow ? mFlowLess : (clean ? *clean : *em.mesh); const int nf = m.faceCount(); if (nf <= 0) return;
  const size_t nc = m.faceVerts.size();
  // the edges: each once, as the corner it starts from (FBX: an index into PolygonVertexIndex)
  std::vector<int> faceOf(nc); for (int f = 0; f < nf; f++) for (int k = m.faceStart[size_t(f)]; k < m.faceStart[size_t(f) + 1]; k++) faceOf[size_t(k)] = f;
  auto nextC = [&](int k) { int f = faceOf[size_t(k)]; return k + 1 < m.faceStart[size_t(f) + 1] ? k + 1 : m.faceStart[size_t(f)]; };
  std::unordered_map<uint64_t, int> edgeId; std::vector<int32_t> edges; std::vector<int> cornerEdge(nc);
  edgeId.reserve(nc);
  for (size_t k = 0; k < nc; k++) { uint64_t key = ekey(m.faceVerts[k], m.faceVerts[size_t(nextC(int(k)))]);
    auto r = edgeId.emplace(key, int(edges.size())); if (r.second) edges.push_back(int32_t(k)); cornerEdge[k] = r.first->second; }
  std::vector<char> hard(edges.size(), 0); std::vector<double> crease(edges.size(), 0); bool anyCrease = false;
  for (auto& e : m.hardEdges) { auto it = edgeId.find(ekey(e[0], e[1])); if (it != edgeId.end()) hard[size_t(it->second)] = 1; }
  for (auto& c : m.creases) { auto it = edgeId.find(ekey(c.a, c.b)); if (it != edgeId.end() && c.w > 0) { crease[size_t(it->second)] = std::min(1.0, double(c.w)); anyCrease = true; } }
  // (the edges along a border or shared by more than two polygons — by the polygons each edge has)
  std::vector<std::array<int, 2>> ef(edges.size(), {-1, -1}); std::vector<int> ecount(edges.size(), 0);
  for (size_t k = 0; k < nc; k++) { int e = cornerEdge[k]; if (ecount[size_t(e)] < 2) ef[size_t(e)][size_t(ecount[size_t(e)])] = faceOf[k]; ecount[size_t(e)]++; }

  // the normals: the file's own, else smooth — the corners round a point joined across the soft edges
  std::vector<double> normals; normals.reserve(nc * 3);
  if (m.cornerNormal.size() == nc) for (auto& n : m.cornerNormal) { normals.push_back(n[0]); normals.push_back(n[1]); normals.push_back(n[2]); }
  else {
    std::vector<Vec3> fn(static_cast<size_t>(nf));
    for (int f = 0; f < nf; f++) { Vec3 n; int s = m.faceStart[size_t(f)], e = m.faceStart[size_t(f) + 1];
      for (int k = s; k < e; k++) { const Vec3& a = m.pos[size_t(m.faceVerts[size_t(k)])]; const Vec3& b = m.pos[size_t(m.faceVerts[size_t(k + 1 < e ? k + 1 : s)])];
        n.x += (a.y - b.y) * (a.z + b.z); n.y += (a.z - b.z) * (a.x + b.x); n.z += (a.x - b.x) * (a.y + b.y); }
      fn[size_t(f)] = n; }
    Dsu u(nc);
    if (m.hardEdges.empty()) { std::vector<int> first(m.pos.size(), -1); for (size_t k = 0; k < nc; k++) { int v = m.faceVerts[k]; if (first[size_t(v)] < 0) first[size_t(v)] = int(k); else u.unite(int(k), first[size_t(v)]); } }
    else {
      // across a soft edge shared by two polygons: the corner at each of its ends joined with the other polygon's corner there
      std::unordered_map<uint64_t, int> at; at.reserve(nc);       // (polygon, point) → corner
      for (size_t k = 0; k < nc; k++) at.emplace((uint64_t(uint32_t(faceOf[k])) << 32) | uint32_t(m.faceVerts[k]), int(k));
      for (size_t k = 0; k < nc; k++) { int e = cornerEdge[k]; if (hard[size_t(e)] || ecount[size_t(e)] != 2) continue;
        int other = ef[size_t(e)][0] == faceOf[k] ? ef[size_t(e)][1] : ef[size_t(e)][0]; if (other < 0 || other == faceOf[k]) continue;
        for (int c : {int(k), nextC(int(k))}) { auto it = at.find((uint64_t(uint32_t(other)) << 32) | uint32_t(m.faceVerts[size_t(c)])); if (it != at.end()) u.unite(c, it->second); } }
    }
    std::vector<Vec3> sum(nc); for (size_t k = 0; k < nc; k++) sum[size_t(u.find(int(k)))] += fn[size_t(faceOf[k])];
    for (size_t k = 0; k < nc; k++) { Vec3 n = sum[size_t(u.find(int(k)))]; n = n.lengthSq() > 0 ? n.normalized() : Vec3(0, 1, 0); normals.push_back(n.x); normals.push_back(n.y); normals.push_back(n.z); }
  }

  std::vector<double> verts; verts.reserve(m.pos.size() * 3); for (auto& p : m.pos) { verts.push_back(p.x * sc); verts.push_back(p.y * sc); verts.push_back(p.z * sc); }
  std::vector<int32_t> pvi(nc); for (int f = 0; f < nf; f++) { int s = m.faceStart[size_t(f)], e = m.faceStart[size_t(f) + 1];
    for (int k = s; k < e; k++) pvi[size_t(k)] = k + 1 == e ? -(m.faceVerts[size_t(k)] + 1) : m.faceVerts[size_t(k)]; }

  std::vector<Node> geo{Node("Vertices", {pAd(verts)}), Node("PolygonVertexIndex", {pAi(pvi)}), Node("Edges", {pAi(edges)}), Node("GeometryVersion", {pI(124)})};
  std::vector<const char*> layers;
  geo.push_back(layerInfo("LayerElementNormal", 101, "ByPolygonVertex", "Direct", {Node("Normals", {pAd(normals)})})); layers.push_back("LayerElementNormal");
  if (groups) {
    // 3ds Max smoothing groups: the regions joined by soft edges, a bit each, neighbours across a hard edge apart
    Dsu u(static_cast<size_t>(nf)); for (size_t e = 0; e < edges.size(); e++) if (!hard[e] && ecount[e] == 2 && ef[e][1] >= 0) u.unite(ef[e][0], ef[e][1]);
    std::map<int, std::set<int>> nb; for (size_t e = 0; e < edges.size(); e++) if (hard[e] && ef[e][1] >= 0) { int a = u.find(ef[e][0]), b = u.find(ef[e][1]); if (a != b) { nb[a].insert(b); nb[b].insert(a); } }
    std::unordered_map<int, int32_t> bit; std::vector<int32_t> sg(static_cast<size_t>(nf));
    for (int f = 0; f < nf; f++) { int r = u.find(f); auto it = bit.find(r);
      if (it == bit.end()) { uint32_t taken = 0; for (int o : nb[r]) { auto j = bit.find(o); if (j != bit.end()) taken |= uint32_t(j->second); }
        int b = 0; while (b < 31 && (taken >> b & 1u)) b++; it = bit.emplace(r, int32_t(1u << b)).first; }
      sg[size_t(f)] = it->second; }
    bool allSoft = true; for (char h : hard) if (h) { allSoft = false; break; } if (allSoft) std::fill(sg.begin(), sg.end(), 1);
    geo.push_back(layerInfo("LayerElementSmoothing", 102, "ByPolygon", "Direct", {Node("Smoothing", {pAi(sg)})}));
  } else {
    std::vector<int32_t> s(edges.size()); for (size_t e = 0; e < edges.size(); e++) s[e] = hard[e] ? 0 : 1;
    geo.push_back(layerInfo("LayerElementSmoothing", 102, "ByEdge", "Direct", {Node("Smoothing", {pAi(s)})}));
  }
  layers.push_back("LayerElementSmoothing");
  if (anyCrease) { geo.push_back(layerInfo("LayerElementEdgeCrease", 101, "ByEdge", "Direct", {Node("EdgeCrease", {pAd(crease)})})); layers.push_back("LayerElementEdgeCrease"); }
  if (m.cornerUV.size() == nc) {
    // (the UVs shared where they are the same, as an index)
    std::map<std::pair<float, float>, int> uvAt; std::vector<double> uv; std::vector<int32_t> uvi(nc);
    for (size_t k = 0; k < nc; k++) { auto r = uvAt.emplace(std::make_pair(m.cornerUV[k][0], m.cornerUV[k][1]), int(uvAt.size()));
      if (r.second) { uv.push_back(m.cornerUV[k][0]); uv.push_back(m.cornerUV[k][1]); } uvi[k] = r.first->second; }
    Node l = layerInfo("LayerElementUV", 101, "ByPolygonVertex", "IndexToDirect", {Node("UV", {pAd(uv)}), Node("UVIndex", {pAi(uvi)})});
    l.kids[1] = Node("Name", {pS("UVMap")}); geo.push_back(std::move(l)); layers.push_back("LayerElementUV");
  }
  // (01.12: the hair flows' coordinates — the second UV set "FlowCoords", VNShader's UV3: u across the strand, v along it from the root)
  // (02.12: FlowCoords on every mesh — (−1, −1) where no flow — so the UV channels stand at the same numbers in a combined mesh: UV0 the
  //  texture, UV1 FlowCoords, UV2 + UV3 the outline's normal)
  if (m.cornerUV.size() == nc && flowC.size() != nc) flowC.assign(nc, {-1.f, -1.f});
  const bool flowOut = m.cornerUV.size() == nc && flowC.size() == nc;
  if (flowOut) {
    std::map<std::pair<float, float>, int> at; std::vector<double> uv; std::vector<int32_t> uvi(nc);
    for (size_t k = 0; k < nc; k++) { auto r = at.emplace(std::make_pair(flowC[k][0], flowC[k][1]), int(at.size())); if (r.second) { uv.push_back(flowC[k][0]); uv.push_back(flowC[k][1]); } uvi[k] = r.first->second; }
    Node l = layerInfo("LayerElementUV", 101, "ByPolygonVertex", "IndexToDirect", {Node("UV", {pAd(uv)}), Node("UVIndex", {pAi(uvi)})});
    l.props[0] = pI(1); l.kids[1] = Node("Name", {pS("FlowCoords")}); geo.push_back(std::move(l));
  }
  // (02.12, the author: "a torn outline" — the moon's rim in Unreal: its hard edges part the shading normals, and the inverted hull pushed
  //  along them split open. The outline's normal — every polygon at a spot summed by area, the points welded where they lie together,
  //  in the file's axes (Y up) — goes in UV2 (x, y) and UV3 (z, 0); the engines' outline pushes along it)
  bool outOut = false; std::vector<std::array<double, 3>> onC;
  if (flowOut) {
    std::unordered_map<uint64_t, int> at; at.reserve(m.pos.size()); std::vector<int> wid(m.pos.size());
    for (size_t v = 0; v < m.pos.size(); v++) { const Vec3& q = m.pos[v]; const double g = 1e4;
      const uint64_t key = uint64_t(int64_t(std::llround(q.x * g)) & 0x1FFFFF) | uint64_t(int64_t(std::llround(q.y * g)) & 0x1FFFFF) << 21 | uint64_t(int64_t(std::llround(q.z * g)) & 0x1FFFFF) << 42;
      wid[v] = at.emplace(key, int(v)).first->second; }
    std::vector<Vec3> acc(m.pos.size());
    for (int f = 0; f < nf; f++) { const int s0 = m.faceStart[size_t(f)], e0 = m.faceStart[size_t(f) + 1]; Vec3 n;
      for (int k = s0; k < e0; k++) { const Vec3& p0 = m.pos[size_t(m.faceVerts[size_t(k)])]; const Vec3& p1 = m.pos[size_t(m.faceVerts[size_t(k + 1 < e0 ? k + 1 : s0)])];
        n.x += (p0.y - p1.y) * (p0.z + p1.z); n.y += (p0.z - p1.z) * (p0.x + p1.x); n.z += (p0.x - p1.x) * (p0.y + p1.y); }
      for (int k = s0; k < e0; k++) acc[size_t(wid[size_t(m.faceVerts[size_t(k)])])] += n; }
    onC.resize(nc); for (size_t k = 0; k < nc; k++) { Vec3 n = acc[size_t(wid[size_t(m.faceVerts[k])])]; n = n.lengthSq() > 1e-30 ? n.normalized() : Vec3(0, 0, 0); onC[k] = {n.x, n.y, n.z}; }
    for (int ch = 0; ch < 2; ch++) {
      std::map<std::pair<double, double>, int> uat; std::vector<double> uv; std::vector<int32_t> uvi(nc);
      for (size_t k = 0; k < nc; k++) { const std::pair<double, double> v2 = ch == 0 ? std::make_pair(onC[k][0], onC[k][1]) : std::make_pair(onC[k][2], 0.0);
        auto r = uat.emplace(v2, int(uat.size())); if (r.second) { uv.push_back(v2.first); uv.push_back(v2.second); } uvi[k] = r.first->second; }
      Node l = layerInfo("LayerElementUV", 101, "ByPolygonVertex", "IndexToDirect", {Node("UV", {pAd(uv)}), Node("UVIndex", {pAi(uvi)})});
      l.props[0] = pI(2 + ch); l.kids[1] = Node("Name", {pS(ch == 0 ? "OutlineNormalXY" : "OutlineNormalZ")}); geo.push_back(std::move(l)); }
    outOut = true;
  }
  // the materials: each polygon's UV set (the project's texture sets — a painter makes a texture per material: one per set, not one per mesh);
  // a mesh with no sets — its UV Mats, else one of its own
  const bool sets = !m.uvSetNames.empty() && int(m.faceSets.size()) == nf;
  const QString own = topo::defaultUvSetName(m);   // (a mesh with no sets is in the project's "UV Set 1" — as the UV Sets list shows it)
  std::vector<QString> mn; std::vector<int> mc; std::vector<int32_t> fm(static_cast<size_t>(nf), 0); { std::map<QString, int> at;
    for (int f = 0; f < nf; f++) { QString n; int ci = -1;
      if (sets) n = exportSlotName(m, f);
      if (n.isEmpty()) { const int fmI = size_t(f) < m.faceMat.size() ? m.faceMat[size_t(f)] : 0; if (fmI >= 0 && size_t(fmI) < m.matNames.size()) ci = fmI; n = own; }   // (its colour from its mat, if any)
      auto r = at.emplace(n, int(mn.size())); if (r.second) { mn.push_back(n); mc.push_back(ci); } fm[size_t(f)] = r.first->second; } }
  if (mn.empty()) { mn.push_back(own); mc.push_back(-1); }
  const int nm = int(mn.size());
  if (nm > 1) geo.push_back(layerInfo("LayerElementMaterial", 101, "ByPolygon", "IndexToDirect", {Node("Materials", {pAi(fm)})}));
  else geo.push_back(layerInfo("LayerElementMaterial", 101, "AllSame", "IndexToDirect", {Node("Materials", {pAi({0})})}));
  layers.push_back("LayerElementMaterial");
  std::vector<Node> layer{Node("Version", {pI(100)})};
  for (const char* t : layers) layer.push_back(Node("LayerElement", {}, {Node("Type", {pS(t)}), Node("TypedIndex", {pI(0)})}));
  geo.push_back(Node("Layer", {pI(0)}, std::move(layer)));
  if (flowOut) geo.push_back(Node("Layer", {pI(1)}, {Node("Version", {pI(100)}), Node("LayerElement", {}, {Node("Type", {pS("LayerElementUV")}), Node("TypedIndex", {pI(1)})})}));
  if (outOut) for (int ch = 2; ch <= 3; ch++) geo.push_back(Node("Layer", {pI(ch)}, {Node("Version", {pI(100)}), Node("LayerElement", {}, {Node("Type", {pS("LayerElementUV")}), Node("TypedIndex", {pI(ch)})})}));

  QString name = em.name.trimmed().isEmpty() ? QStringLiteral("Mesh") : em.name.trimmed(); { QString n0 = name; for (int i = 2; used.contains(name); i++) name = n0 + "_" + QString::number(i); used.insert(name); }
  const int64_t model = ++nextId, geom = ++nextId;
  B.objects.push_back(Node("Geometry", {pL(geom), pS(cls(name, "Geometry")), pS("Mesh")}, std::move(geo)));
  B.objects.push_back(Node("Model", {pL(model), pS(cls(name, "Model")), pS("Mesh")}, {
    Node("Version", {pI(232)}),
    Node("Properties70", {}, {p70("Lcl Translation", "Lcl Translation", "", "A", {pD(0), pD(0), pD(0)}), p70("Lcl Rotation", "Lcl Rotation", "", "A", {pD(0), pD(0), pD(0)}),
                              p70("Lcl Scaling", "Lcl Scaling", "", "A", {pD(1), pD(1), pD(1)}), p70("DefaultAttributeIndex", "int", "Integer", "", {pI(0)}), p70("InheritType", "enum", "", "", {pI(1)})}),
    Node("MultiLayer", {pI(0)}), Node("MultiTake", {pI(0)}), Node("Shading", {pC(true)}), Node("Culling", {pS("CullingOff")})}));
  B.conns.push_back(Node("C", {pS("OO"), pL(model), pL(0)})); B.conns.push_back(Node("C", {pS("OO"), pL(geom), pL(model)}));
  for (int i = 0; i < nm; i++) {                                 // (in the order the polygons' indices count them; one Material per name across the file)
    int64_t mat; auto known = B.matIds.find(mn[size_t(i)]);
    if (known != B.matIds.end()) mat = known->second;
    else { const int ci = mc[size_t(i)];
      QColor c(ci >= 0 && size_t(ci) < m.matColor.size() && !m.matColor[size_t(ci)].isEmpty() ? m.matColor[size_t(ci)] : QStringLiteral("#9a9a9a")); if (!c.isValid()) c = QColor(0x9a, 0x9a, 0x9a);
      mat = ++nextId; B.matIds[mn[size_t(i)]] = mat;
      B.objects.push_back(Node("Material", {pL(mat), pS(cls(mn[size_t(i)], "Material")), pS("")}, {
        Node("Version", {pI(102)}), Node("ShadingModel", {pS("phong")}), Node("MultiLayer", {pI(0)}),
        Node("Properties70", {}, {p70("DiffuseColor", "Color", "", "A", {pD(c.redF()), pD(c.greenF()), pD(c.blueF())}), p70("DiffuseFactor", "Number", "", "A", {pD(1)})})}));
      B.mats++; }
    B.conns.push_back(Node("C", {pS("OO"), pL(mat), pL(model)}));
  }
  B.models++; B.geoms++;
}

}  // namespace

QString exportSlotName(const PolyMesh& m, int f) {
  const int nf = m.faceCount(); if (m.uvSetNames.empty() || int(m.faceSets.size()) != nf || f < 0 || f >= nf) return {};
  int s = size_t(f) < m.faceLive.size() ? m.faceLive[size_t(f)] : -1;
  if (s < 0 || size_t(s) >= m.uvSetNames.size() || !(m.faceSets[size_t(f)] >> s & 1u)) { s = -1; for (size_t k = 0; k < m.uvSetNames.size(); k++) if (m.faceSets[size_t(f)] >> k & 1u) { s = int(k); break; } }
  return s >= 0 ? m.uvSetNames[size_t(s)] : QString();
}

QByteArray exportFbx(const std::vector<ExportMesh>& list, double sc, bool smoothGroups) {
  if (!(sc > 0)) sc = 1;
  Built B; int64_t nextId = 1000000; QSet<QString> used;
  for (auto& em : list) if (em.mesh) buildMesh(B, em, sc, smoothGroups, nextId, used);
  const QByteArray creator = "HairHarpy";
  const QDateTime now = QDateTime::currentDateTime();
  auto app = [&](const char* pre) { QByteArray p(pre); return std::vector<Node>{
    p70(pre, "Compound", "", ""), p70((p + "|ApplicationVendor").constData(), "KString", "", "", {pS("Catarackta")}),
    p70((p + "|ApplicationName").constData(), "KString", "", "", {pS(creator)}), p70((p + "|ApplicationVersion").constData(), "KString", "", "", {pS("2.0")}),
    p70((p + "|DateTime_GMT").constData(), "DateTime", "", "", {pS("01/01/1970 00:00:00.000")})}; };
  std::vector<Node> info{p70("DocumentUrl", "KString", "Url", "", {pS("/hair.fbx")}), p70("SrcDocumentUrl", "KString", "Url", "", {pS("/hair.fbx")})};
  for (auto& n : app("Original")) info.push_back(n); info.push_back(p70("Original|FileName", "KString", "", "", {pS("/hair.fbx")})); for (auto& n : app("LastSaved")) info.push_back(n);
  std::vector<Node> meta{Node("Version", {pI(100)})}; for (const char* k : {"Title", "Subject", "Author", "Keywords", "Revision", "Comment"}) meta.push_back(Node(k, {pS("")}));
  auto ip = [](const char* n, int v) { return p70(n, "int", "Integer", "", {pI(v)}); };
  auto dp = [](const char* n, double v) { return p70(n, "double", "Number", "", {pD(v)}); };
  std::vector<Node> top{
    Node("FBXHeaderExtension", {}, {
      Node("FBXHeaderVersion", {pI(1003)}), Node("FBXVersion", {pI(int32_t(VERSION))}), Node("EncryptionType", {pI(0)}),
      Node("CreationTimeStamp", {}, {Node("Version", {pI(1000)}), Node("Year", {pI(now.date().year())}), Node("Month", {pI(now.date().month())}), Node("Day", {pI(now.date().day())}),
                                     Node("Hour", {pI(now.time().hour())}), Node("Minute", {pI(now.time().minute())}), Node("Second", {pI(now.time().second())}), Node("Millisecond", {pI(now.time().msec())})}),
      Node("Creator", {pS(creator)}),
      Node("SceneInfo", {pS(QByteArray("GlobalInfo\0\x01SceneInfo", 22)), pS("UserData")}, {Node("Type", {pS("UserData")}), Node("Version", {pI(100)}), Node("MetaData", {}, meta), Node("Properties70", {}, info)})}),
    // (FileId, CreationTime and the footer go together: the constants Blender writes, which the FBX SDK accepts)
    Node("FileId", {pR(QByteArray(reinterpret_cast<const char*>(FILE_ID), 16))}),
    Node("CreationTime", {pS("1970-01-01 10:00:00:000")}),
    Node("Creator", {pS(creator)}),
    Node("GlobalSettings", {}, {Node("Version", {pI(1000)}), Node("Properties70", {}, {
      ip("UpAxis", 1), ip("UpAxisSign", 1), ip("FrontAxis", 2), ip("FrontAxisSign", 1), ip("CoordAxis", 0), ip("CoordAxisSign", 1), ip("OriginalUpAxis", 1), ip("OriginalUpAxisSign", 1),
      dp("UnitScaleFactor", 1), dp("OriginalUnitScaleFactor", 1), p70("AmbientColor", "ColorRGB", "Color", "", {pD(0), pD(0), pD(0)}),
      p70("DefaultCamera", "KString", "", "", {pS("Producer Perspective")}), p70("TimeMode", "enum", "", "", {pI(11)}),
      p70("TimeSpanStart", "KTime", "Time", "", {pL(0)}), p70("TimeSpanStop", "KTime", "Time", "", {pL(46186158000LL)}), dp("CustomFrameRate", 24)})}),
    Node("Documents", {}, {Node("Count", {pI(1)}), Node("Document", {pL(++nextId), pS(""), pS("Scene")}, {
      Node("Properties70", {}, {p70("SourceObject", "object", "", ""), p70("ActiveAnimStackName", "KString", "", "", {pS("")})}), Node("RootNode", {pL(0)})})}),
    Node("References"),
    Node("Definitions", {}, {Node("Version", {pI(100)}), Node("Count", {pI(1 + B.models + B.geoms + B.mats)}),
      Node("ObjectType", {pS("GlobalSettings")}, {Node("Count", {pI(1)})}), Node("ObjectType", {pS("Model")}, {Node("Count", {pI(B.models)})}),
      Node("ObjectType", {pS("Geometry")}, {Node("Count", {pI(B.geoms)})}), Node("ObjectType", {pS("Material")}, {Node("Count", {pI(B.mats)})})}),
    Node("Objects", {}, std::move(B.objects)),
    Node("Connections", {}, std::move(B.conns)),
    Node("Takes", {}, {Node("Current", {pS("")})})};
  return encode(top);
}

}  // namespace hm
