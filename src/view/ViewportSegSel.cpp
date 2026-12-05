// ⌇ A braid of segments: its segments picked one by one (its folder in the segments mode — the viewport; the scheme in
// the outliner — always), its tones from its group's colour, and a segment taken to the Topology room to be edited there
// (its rim pinned — shared with its neighbours) and brought back.
#include "scene/Convert.h"
#include "scene/MeshMods.h"
#include "scene/Network.h"
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace hm {

bool Viewport::segPickMode(int braid) const {
  const Item* b = scene_->item(braid); if (!b) return false;
  const Item* g = b->parent >= 0 ? scene_->item(b->parent) : nullptr;
  return g && g->raw.value("braidGroup").toBool() && g->raw.value("segPick").toBool();
}

void Viewport::setSegSel(int braid, std::vector<int> segs) {
  if (braid >= 0 && !(sel_.items.size() == 1 && sel_.items[0] == braid)) { segSel_ = {}; sel_.items = {braid}; sel_.anchors.clear(); onSelChange(); }
  segSel_.braid = segs.empty() ? -1 : braid; segSel_.segs = segs;
  overlayRev_++; requestUpdate();
  emit segSelChanged();
}

// the four tones: strand 1 and 2, every other segment of each lighter / darker; the group's colour (its own or a parent's)
// over the default violet / pink
std::array<QColor, 4> Viewport::braidTones(int braid) const {
  std::array<QColor, 4> def{QColor(0xb8, 0x8c, 0xe8), QColor(0x96, 0x70, 0xd0), QColor(0xe8, 0x9c, 0xc4), QColor(0xcc, 0x7c, 0xa8)};
  const Item* b = scene_->item(braid); const QString t = b ? scene_->tintOf(*b) : QString(); if (t.isEmpty()) return def;
  const QColor c(t); float h = 0, s = 0, l = 0; c.getHslF(&h, &s, &l); if (h < 0) h = 0;
  auto mk = [&](double dh, double dl) { QColor o; o.setHslF(float(std::fmod(h + dh + 1.0, 1.0)), s, float(std::clamp(l + dl, 0.1, 0.9))); return o; };
  return {mk(0, 0.10), mk(0, -0.02), mk(0.035, 0.04), mk(0.035, -0.09)};
}

// the open rim of an edited segment held where it was: each border point onto the rim point nearest it
void Viewport::segEditPin(const Item& it, const PolyMesh& topo, std::vector<Vec3>& pos) const {
  const QJsonObject E = it.raw.value("segEdit").toObject(); if (E.isEmpty()) return;
  const QJsonArray P0 = E.value("p0").toArray(), R0 = E.value("rim").toArray(); std::vector<Vec3> R;
  for (int i = 0; i < P0.size() && i < R0.size(); i++) if (R0[i].toInt()) { const QJsonArray a = P0[i].toArray(); if (a.size() == 3) R.push_back(Vec3(a[0].toDouble(), a[1].toDouble(), a[2].toDouble())); }
  if (R.empty()) return;
  std::map<std::pair<int, int>, int> ec;
  for (int fi = 0; fi < topo.faceCount(); fi++) { const int a0 = topo.faceStart[size_t(fi)], e0 = topo.faceStart[size_t(fi) + 1];
    for (int k = a0; k < e0; k++) { const int a = topo.faceVerts[size_t(k)], c = topo.faceVerts[size_t(k + 1 < e0 ? k + 1 : a0)]; ec[{std::min(a, c), std::max(a, c)}]++; } }
  std::vector<char> bord(pos.size(), 0); for (auto& [e, n] : ec) if (n == 1) { if (size_t(e.first) < bord.size()) bord[size_t(e.first)] = 1; if (size_t(e.second) < bord.size()) bord[size_t(e.second)] = 1; }
  for (size_t v = 0; v < pos.size(); v++) if (bord[v]) { double bd = 1e300; Vec3 best = pos[v]; for (const Vec3& r : R) { const double d = (r - pos[v]).lengthSq(); if (d < bd) { bd = d; best = r; } } pos[v] = best; }
}

// the segment taken out as a mesh (the Meshes group: shared with the Topology room), that room opened on it alone
QString Viewport::segEditOpen(int id, int seg) {
  const Item* b = scene_->item(id); if (!b || !braid::segMode(*b)) return tr("!Select a braid of segments");
  auto SB = braid::buildSegments(*scene_, hair_.curves, *b, cam_.sceneCenter); if (!SB) return "!";
  auto piece = braid::segExtract(*SB, seg); if (!piece) return tr("!The segment has no polygons");
  QJsonArray p0, q0, t0, inv, loc, rim, faces;
  auto ja = [](const Vec3& v) { return QJsonArray{v.x, v.y, v.z}; };
  for (size_t i = 0; i < piece->mesh.pos.size(); i++) {
    p0.append(ja(piece->mesh.pos[i])); q0.append(ja(piece->q0[i])); t0.append(ja(piece->toff0[i])); loc.append(piece->local[i]); rim.append(int(piece->rim[i]));
    const auto& J = piece->inv[i]; inv.append(QJsonArray{J[0].x, J[0].y, J[0].z, J[1].x, J[1].y, J[1].z, J[2].x, J[2].y, J[2].z}); }
  const PolyMesh& M = piece->mesh;
  for (int fi = 0; fi < M.faceCount(); fi++) { QJsonArray f; for (int k = M.faceStart[size_t(fi)]; k < M.faceStart[size_t(fi) + 1]; k++) f.append(M.faceVerts[size_t(k)]); faces.append(f); }
  const QJsonObject E{{"braid", id}, {"seg", seg}, {"level", SB->level}, {"p0", p0}, {"q0", q0}, {"toff0", t0}, {"inv", inv}, {"local", loc}, {"rim", rim}, {"faces", faces}};
  const QString name = tr("Segment %1 · strand %2 (%3) — editing").arg(seg / 2 + 1).arg(seg % 2 + 1).arg(b->name.section(" (", 0, 0));
  int mid = -1; auto pm = std::make_shared<PolyMesh>(M);
  runEdit([&](Scene& s, Selection& sl, const CurveCache&) {
    Item& it = s.addItem(ItemType::IMesh, meshesGroup(s), name); it.base = pm; it.poly = pm;
    it.raw = QJsonObject{{"src", QJsonObject{{"ext", "pmesh"}, {"live", true}}}, {"segEdit", E}}; mid = it.id; sl.items = {mid}; return QString(); }, true);
  if (mid < 0) return "!";
  segSel_ = {}; emit roomRequested("topo");
  if (room() != "topo") return tr("!The Topology room didn't open");
  // (not isolated: the whole hairstyle stays in view — the detail judged against it (the author, 28.11); the braid's own
  // copy of this segment is left out of the hair shown here while it is edited)
  setSelectedItems({mid}); staticRev_++; topoRev_++;
  emit sceneEdited(); requestUpdate();   // (the camera as it was in the Hair room: the same view of the hairstyle)
  const QString msg = tr("Editing segment %1 (strand %2) among the whole hairstyle: its rim is pinned to its neighbours. Apply or Cancel in its settings").arg(seg / 2 + 1).arg(seg % 2 + 1);
  ui::toast(msg); return msg;
}

// back to the Hair room: the edit applied to the braid (or dropped), the temporary mesh gone, the segment selected again
QString Viewport::segEditClose(int mid, bool apply) {
  Item* m = scene_->item(mid); if (!m) return "!";
  const QJsonObject E = m->raw.value("segEdit").toObject(); if (E.isEmpty()) return "!";
  const PolyMesh* bp = m->base ? m->base.get() : m->poly.get(); if (!bp) return "!";
  PolyMesh M = *bp;
  int dropped = 0;
  if (apply) {   // (new points on the border — a cut (PolyPen, a loop cut) that reached it (the author's recording 29.11 18:55:
    // "why did the border change? now I can't apply") — taken out of their polygons: the border as it was, the cut's
    // polygons there triangles; a point of the border that is not one of the old ones would leave a gap with the neighbours)
    std::map<std::pair<int, int>, int> ec0;
    for (int fi = 0; fi < M.faceCount(); fi++) { const int a0 = M.faceStart[size_t(fi)], e0 = M.faceStart[size_t(fi) + 1]; for (int k = a0; k < e0; k++) { const int a = M.faceVerts[size_t(k)], c = M.faceVerts[size_t(k + 1 < e0 ? k + 1 : a0)]; ec0[{std::min(a, c), std::max(a, c)}]++; } }
    std::set<int> bv0; for (auto& [e, n] : ec0) if (n == 1) { bv0.insert(e.first); bv0.insert(e.second); }
    const QJsonArray P0 = E.value("p0").toArray(), R0 = E.value("rim").toArray(); std::vector<Vec3> old;
    for (int i = 0; i < P0.size() && i < R0.size(); i++) if (R0[i].toInt()) { const QJsonArray a = P0[i].toArray(); if (a.size() == 3) old.push_back(Vec3(a[0].toDouble(), a[1].toDouble(), a[2].toDouble())); }
    // (new: a border point that is not one of the old ones by its number — the old points keep theirs, a cut adds at the end;
    // while the segment is edited every border point is held onto an old one, so a new one can't be told by its place)
    std::set<int> extra;
    for (int v : bv0) if (!(v < R0.size() && R0[v].toInt())) extra.insert(v);
    if (extra.empty()) { const double tol = std::max(1e-6, M.bounds().size().length() * 1e-3);   // (numbers changed: by the place)
      for (int v : bv0) { double bd = 1e300; for (const Vec3& p : old) bd = std::min(bd, p.distanceTo(M.pos[size_t(v)])); if (bd > tol) extra.insert(v); } }
    if (!extra.empty() && int(bv0.size()) - int(extra.size()) == int(old.size())) {
      // (each merged into the nearest old border point: the old border edge comes back whole, the cut's inner edge now ends
      // at that point; a polygon left with a point twice loses it, one under three corners goes)
      std::map<int, int> to; for (int v : extra) { int best = -1; double bd = 1e300; for (int u : bv0) if (!extra.count(u)) { const double d = M.pos[size_t(u)].distanceTo(M.pos[size_t(v)]); if (d < bd) { bd = d; best = u; } } to[v] = best; }
      PolyMesh N; N.pos = M.pos;
      for (int fi = 0; fi < M.faceCount(); fi++) { std::vector<int> g; for (int k = M.faceStart[size_t(fi)]; k < M.faceStart[size_t(fi) + 1]; k++) { int v = M.faceVerts[size_t(k)]; if (auto f = to.find(v); f != to.end() && f->second >= 0) v = f->second; if (g.empty() || g.back() != v) g.push_back(v); }
        while (g.size() > 1 && g.front() == g.back()) g.pop_back();
        std::set<int> u(g.begin(), g.end()); if (u.size() >= 3 && u.size() == g.size()) N.addFace(g.data(), int(g.size())); }
      M = std::move(N); dropped = int(extra.size()); }
  }
  if (apply) {   // (checked here first: a rim that changed keeps the room open, the mesh as it is)
    std::map<std::pair<int, int>, int> ec;
    for (int fi = 0; fi < M.faceCount(); fi++) { const int a0 = M.faceStart[size_t(fi)], e0 = M.faceStart[size_t(fi) + 1]; for (int k = a0; k < e0; k++) { const int a = M.faceVerts[size_t(k)], c = M.faceVerts[size_t(k + 1 < e0 ? k + 1 : a0)]; ec[{std::min(a, c), std::max(a, c)}]++; } }
    std::set<int> bv; for (auto& [e, n] : ec) if (n == 1) { bv.insert(e.first); bv.insert(e.second); }
    int rims = 0; for (const QJsonValue& x : E.value("rim").toArray()) rims += x.toInt();
    if (int(bv.size()) != rims) { const QString e = tr("The segment's rim changed: %1 points on its border, it had %2 — its border must stay as it was").arg(bv.size()).arg(rims); ui::toast(e); return "!" + e; }
  }
  const int braid = E.value("braid").toInt(-1), seg = E.value("seg").toInt(-1);
  scene_->iso.reset();
  if (room() != "hair") emit roomRequested("hair");
  if (room() != "hair") return tr("!The Hair room didn't open");
  const Vec3 cen = cam_.sceneCenter; QString out;
  runEdit([&](Scene& s, Selection& sl, const CurveCache& cc) {
    out = apply ? braid::segApplyEdit(s, cc, braid, E, M, cen) : tr("The segment's edit dropped");
    if (s.item(mid)) { std::vector<int> a, an; Network net(s, cc, a, an); net.deleteItem(mid); net.pruneAnchors(); }
    if (apply && !out.startsWith('!') && s.item(braid)) braid::updateConnectors(s, cc, braid, cen);
    sl.items.clear(); if (s.item(braid)) sl.items = {braid};
    return out; }, true);
  liveTubes();
  if (scene_->item(braid)) setSegSel(braid, {seg});
  if (dropped && !out.startsWith('!')) out += tr(" — %1 new point(s) on the segment's border taken off (a cut reached it; the border stays as its neighbours have it)").arg(dropped);
  ui::toast(out.startsWith('!') ? out.mid(1) : out);
  return out;
}

}  // namespace hm
