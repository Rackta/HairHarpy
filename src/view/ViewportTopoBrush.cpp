// The Topology room's brush, as the Hair room's: its circle (radius) and its hard core (hardness) — Ctrl+RMB drag: ←→
// the radius, ↑↓ the hardness; Ctrl + wheel the radius. RMB — the same stroke along the normals (Move: each vertex along its own
// normal, not the screen's plane; Smooth / Relax: only the part along the normal). Its mode (Tool Options): Move (what lies within the circle
// dragged — Screen: in the view's plane; Surface: sliding along each mesh's own surface; Topology surface: as Surface,
// only the mesh under the centre), Smooth (each vertex towards its neighbours' middle), Relax (the same, kept on the
// surface: the shape stays, the polygons even out; the stars — vertices of other than four edges — evened too or left),
// Inflate / Shrink (along the surface's normal). Shift — Smooth, Shift+Ctrl — Relax whatever the mode; Ctrl — what lies
// within the circle moved along the surface's normals by the drag. With a
// selection in a component mode only the selected vertices move. Symmetry: only the side the stroke is on is brushed —
// the other side follows mirrored. Snap acts as on any edit; a stroke is one undo step.
#include "scene/MeshMods.h"
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QApplication>
#include <QCursor>
#include <cmath>

namespace hm {

namespace {
const PolyMesh* baseOf(const Item& m) { return m.base ? m.base.get() : m.poly.get(); }
std::shared_ptr<PolyMesh> baseSp(const Item& m) { return m.base ? m.base : m.poly; }
// (full strength inside the hard core, then a smooth fall to the rim)
double falloff(double d, double R, double hard) {
  const double r0 = R * std::clamp(hard, 0.0, 0.98); if (d <= r0) return 1;
  double t = std::clamp(1 - (d - r0) / std::max(1e-12, R - r0), 0.0, 1.0); return t * t * (3 - 2 * t);
}
// (Connected only: of the vertices inside the circle, those joined by edges — through vertices inside too — to the seed)
std::vector<char> connectedIn(const topo::TTopo& T, const std::vector<char>& in, int seed) {
  std::vector<char> r(in.size(), 0); if (seed < 0 || size_t(seed) >= in.size() || !in[size_t(seed)]) return r;
  std::vector<int> st{seed}; r[size_t(seed)] = 1;
  while (!st.empty()) { const int v = st.back(); st.pop_back(); if (v >= T.n) continue;
    for (int j = T.voff[size_t(v)]; j < T.voff[size_t(v) + 1]; j++) { const int w = T.other(T.vE[size_t(j)], v); if (size_t(w) < in.size() && in[size_t(w)] && !r[size_t(w)]) { r[size_t(w)] = 1; st.push_back(w); } } }
  return r;
}
// (the LMB modes — ZBrush's brushes: Move, Move Topological, Smooth, Relax, Inflate, Shrink, Pinch, Standard, DamStandard,
//  Anchors; 6 — along the normals, by Ctrl / RMB)
int kindOf(const QString& k) { return k == "smooth" ? 1 : k == "relax" ? 2 : k == "inflate" ? 3 : k == "shrink" ? 4 : k == "pinch" ? 5 : k == "standard" ? 7 : k == "dam" ? 8 : k == "anchors" ? 9 : 0; }
}  // namespace

void Viewport::tbPress(const QPointF& mp, bool shift, bool ctrl, int kind, double radPx, int only, bool alongN) {
  const int am = topoMesh();
  const bool selOnly = topoMode != "object" && am >= 0 && tsel_.id == am && (tsel_.f.size() + tsel_.e.size() + tsel_.v.size()) > 0;   // (with the selection: only it)
  std::vector<int> cands;
  if (only >= 0) cands = {only}; else if (selOnly || (!tset.brushAll && am >= 0)) cands = {am}; else for (int m : topoMeshes()) cands.push_back(m);   // (All meshes off: the active one only)
  const QString bk = tset.brushKind;
  auto hit = tPick(mp, cands); if (!hit) { ui::hud(tr("Start the stroke on a mesh"), 900); return; }
  if (!selOnly && only < 0 && tset.brushMode == "topo") cands = {hit->m};   // (Topology surface: the mesh under the centre only)
  tb_ = {};
  if (kind >= 0) tb_.kind = kind;
  else tb_.kind = shift && ctrl ? 2 : shift ? 1 : ctrl ? 6 : kindOf(bk);   // (Ctrl: moved along the surface's normals)
  tb_.conn = tset.brushConn || (kind < 0 && bk == "movetopo"); tb_.hitM = hit->m;
  tb_.hit0 = hit->point; tb_.n = cam_.dir(); tb_.p0 = mp;
  tb_.alongN = alongN; if (alongN && tb_.kind == 0) tb_.kind = 6;   // (RMB: Move along each vertex's own normal, not the screen's plane)
  { Projector P = projector(); ScreenPt a = P.toScreen(hit->point); const double u = cam_.sceneScale * 0.01; ScreenPt b = P.toScreen(hit->point + cam_.upVec() * u);   // (the circle's radius in the world, at the centre's depth)
    tb_.Rw = (radPx > 0 ? radPx : brushR) * u / std::max(1e-9, std::hypot(b.x - a.x, b.y - a.y)); }
  for (int m : cands) {
    if (tb_.conn && m != hit->m) continue;   // (Connected only: nothing of another mesh is joined to it)
    Item* it = scene_->item(m); if (!it || !baseOf(*it)) continue;
    TBM t; t.M = meshmods::meshMatrix(*scene_, *it); t.Mi = t.M.inverse(); t.base = baseOf(*it)->pos; t.uv0 = baseOf(*it)->cornerUV;
    if (tset.sym) { t.pairs = symFirstPairs(m, t.base); t.side = t.Mi.apply(hit->point).x >= 0 ? 1 : -1; }
    if (tb_.kind < 9 && (tset.brushMode != "screen" || tb_.kind == 2 || tb_.kind == 5)) t.surf = bvhOf(m, false);   // (the surface as it is now: slid along / kept on)
    std::vector<int> allow; if (selOnly) allow = tSelVerts(m);
    if (tb_.kind == 0 || tb_.kind == 6 || tb_.kind == 9) {        // (the move / the turn: who and how much, once — at the press)
      std::vector<char> ok(t.base.size(), allow.empty() ? 1 : 0); for (int v : allow) ok[size_t(v)] = 1;
      std::vector<double> dist(t.base.size(), -1); int seed = -1; double sd = 1e300;
      for (size_t v = 0; v < t.base.size(); v++) { if (!ok[v] || t.offSide(int(v))) continue; double d = t.M.apply(t.base[v]).distanceTo(hit->point); if (d < tb_.Rw) { dist[v] = d; if (d < sd) { sd = d; seed = int(v); } } }
      std::vector<char> keep(t.base.size(), 0); for (size_t v = 0; v < t.base.size(); v++) keep[v] = dist[v] >= 0;
      if (tb_.conn) keep = connectedIn(*topo::ttopo(baseSp(*it)), keep, seed);   // (a finger next to a finger stays)
      for (size_t v = 0; v < t.base.size(); v++) if (keep[v]) { t.vs.push_back(int(v)); t.w.push_back(falloff(dist[v], tb_.Rw, brushHard)); }
      if (t.vs.empty()) continue;
      // (Surface Move too: each one's normal — the drag kept along its surface)
      if (tb_.kind == 6 || (tb_.kind == 0 && t.surf)) { const PolyMesh& G = *baseOf(*it); t.nrm.assign(t.vs.size(), Vec3()); std::vector<Vec3> vn(G.pos.size());   // (each one's normal, from its polygons — as at the press)
        for (int fc = 0; fc < G.faceCount(); fc++) { const int s = G.faceStart[size_t(fc)], e = G.faceStart[size_t(fc) + 1]; Vec3 n;
          for (int k = s; k < e; k++) { const Vec3& a = G.pos[size_t(G.faceVerts[size_t(k)])]; const Vec3& b = G.pos[size_t(G.faceVerts[size_t(k + 1 < e ? k + 1 : s)])]; n.x += (a.y - b.y) * (a.z + b.z); n.y += (a.z - b.z) * (a.x + b.x); n.z += (a.x - b.x) * (a.y + b.y); }
          for (int k = s; k < e; k++) vn[size_t(G.faceVerts[size_t(k)])] += n; }
        for (size_t i = 0; i < t.vs.size(); i++) { Vec3 n = t.M.lin(vn[size_t(t.vs[i])]); t.nrm[i] = n.lengthSq() > 0 ? n.normalized() : Vec3(); if (tb_.kind == 6) tb_.nC += t.nrm[i] * t.w[i]; } }
    } else t.vs = allow;                                          // (the others: the selection, else all — under the circle)
    tb_.meshes[m] = std::move(t);
  }
  if (tb_.meshes.empty()) { ui::hud(tb_.kind == 9 ? tr("Anchors: nothing under the brush") : tr("Nothing under the brush"), 900); if (tb_.kind != 9) return; }
  td_ = {}; td_.type = 8; drag_ = Drag::Topo;
  const char* names[] = {"", QT_TRANSLATE_NOOP("QObject", "Smooth"), QT_TRANSLATE_NOOP("QObject", "Relax"), QT_TRANSLATE_NOOP("QObject", "Inflate"), QT_TRANSLATE_NOOP("QObject", "Shrink"), QT_TRANSLATE_NOOP("QObject", "Pinch"), QT_TRANSLATE_NOOP("QObject", "Along the normals"),
                         QT_TRANSLATE_NOOP("QObject", "Standard"), QT_TRANSLATE_NOOP("QObject", "DamStandard"), QT_TRANSLATE_NOOP("QObject", "Anchors")};
  if (alongN && tb_.kind != 6) ui::hud(tr("%1 — along the normals").arg(QObject::tr(names[tb_.kind]))); else
  ui::hud(tb_.kind ? QObject::tr(names[tb_.kind]) : tb_.conn ? tr("Move Topological") : tset.brushMode == "screen" ? tr("Move (screen)") : tset.brushMode == "surface" ? tr("Move along the surface") : tr("Move along the surface — this mesh only"));
  if (tb_.kind && tb_.kind != 6 && tb_.kind != 9) tbMove(mp);
}

void Viewport::tbMove(const QPointF& mp) {
  overlayRev_++;                                                // (the brush's circles follow the pointer)
  const bool softWas = tset.soft; tset.soft = false;            // (the brush's own falloff — not the soft selection's)
  if (tb_.kind == 9) {                                           // (Anchors: what is under the circle turned round the anchor, in the view's plane)
    if (!tbAnchor_) { tset.soft = softWas; ui::hud(tr("Anchors: click the mesh first — the point it turns round")); return; }
    const Vec3 A = *tbAnchor_, n = cam_.dir().normalized();
    auto h0 = planeHit(ray(tb_.p0), A, n), h1 = planeHit(ray(mp), A, n);
    if (!h0 || !h1) { tset.soft = softWas; return; }
    const Vec3 a0 = *h0 - A, a1 = *h1 - A; if (a0.lengthSq() < 1e-12 || a1.lengthSq() < 1e-12) { tset.soft = softWas; return; }
    const double ang = std::atan2(n.dot(a0.cross(a1)), a0.dot(a1));
    for (auto& [m, t] : tb_.meshes) { std::vector<Vec3> P = t.base;
      for (size_t i = 0; i < t.vs.size(); i++) { const int v = t.vs[i]; const double th = ang * t.w[i], c = std::cos(th), s = std::sin(th);
        const Vec3 q = t.M.apply(t.base[size_t(v)]) - A; const Vec3 r = q * c + n.cross(q) * s + n * (n.dot(q) * (1 - c)); P[size_t(v)] = t.Mi.apply(A + r); }
      topoAfterMove(m, P, t.vs, t.base, tset.sym ? &t.pairs : nullptr); topoLive(m, P); }
    tset.soft = softWas; tb_.moved = true; requestUpdate(); ui::hud(tr("Turned round the anchor: %1°").arg(ang * 180 / M_PI, 0, 'f', 1)); return; }
  if (tb_.kind == 6) {                                           // (Ctrl: the drag along the normal under the centre — each vertex out along its own)
    // (the drag on the screen along where the normal points there; the normal turned to the view — up: out of the surface)
    const Vec3 nc = tb_.nC.lengthSq() > 0 ? tb_.nC.normalized() : Vec3(); Projector Pr = projector(); const ScreenPt s0 = Pr.toScreen(tb_.hit0), s1 = Pr.toScreen(tb_.hit0 + nc * tb_.Rw);
    const double dx = mp.x() - tb_.p0.x(), dy = mp.y() - tb_.p0.y(), sx = s1.x - s0.x, sy = s1.y - s0.y, sl = std::hypot(sx, sy), rpx = std::max(1e-9, tb_.Rw / std::max(1e-12, worldPerPixelAt(tb_.hit0)));
    double amt = 0; if (sl > rpx * 0.35) amt = (dx * sx + dy * sy) / sl / sl * tb_.Rw;
    else { const double toward = nc.dot(cam_.ortho() ? cam_.dir() * -1.0 : (cam_.pos - tb_.hit0)); amt = -dy * worldPerPixelAt(tb_.hit0) * (toward >= 0 ? 1 : -1); }
    for (auto& [m, t] : tb_.meshes) { std::vector<Vec3> P = t.base;
      for (size_t i = 0; i < t.vs.size(); i++) { const int v = t.vs[i]; P[size_t(v)] = t.Mi.apply(t.M.apply(t.base[size_t(v)]) + t.nrm[i] * (amt * t.w[i])); }
      { const bool s0 = tset.snap; tset.snap = false; topoAfterMove(m, P, t.vs, t.base, tset.sym ? &t.pairs : nullptr); tset.snap = s0; } topoLive(m, P); }   // (off the surface on purpose: no snap back onto it)
    tset.soft = softWas; tb_.moved = true; requestUpdate(); ui::hud(tr("Along the normals: %1").arg(amt, 0, 'g', 3)); return; }
  if (tb_.kind == 0) {
    auto h = planeHit(ray(mp), tb_.hit0, tb_.n); if (!h) { tset.soft = softWas; return; }
    const Vec3 delta = *h - tb_.hit0;
    for (auto& [m, t] : tb_.meshes) {
      std::vector<Vec3> P = t.base;
      for (size_t i = 0; i < t.vs.size(); i++) { const int v = t.vs[i]; Vec3 dl = delta * t.w[i];
        // (Surface: slid along it — 07.12 rec: only the drag's part along the vertex's own surface; the whole drag taken
        //  across a sheet seen edge-on put a vertex onto the nearest other sheet — the rim notched, the rows crossed)
        if (t.surf && i < t.nrm.size() && t.nrm[i].lengthSq() > 0) dl = dl - t.nrm[i] * dl.dot(t.nrm[i]);
        Vec3 w = t.M.apply(t.base[size_t(v)]) + dl;
        if (t.surf) { double d; if (auto q = t.surf->closest(w, nullptr, &d)) w = *q; }
        P[size_t(v)] = t.Mi.apply(w); }
      topoAfterMove(m, P, t.vs, t.base, tset.sym ? &t.pairs : nullptr);
      if (tset.keepUv && !t.uv0.empty()) { auto U = uvKeep(m, t.base, t.uv0, P); topoLive(m, P, &U); } else topoLive(m, P);
    }
  } else {
    std::vector<int> ids; for (auto& [m, t] : tb_.meshes) ids.push_back(m);
    auto hit = tPick(mp, ids);
    if (hit) for (auto& [m, t] : tb_.meshes) {
      Item* it = scene_->item(m); if (!it || !baseOf(*it)) continue;
      auto T = topo::ttopo(baseSp(*it)); const std::vector<Vec3> Pc = baseOf(*it)->pos; std::vector<Vec3> P = Pc;
      std::vector<char> ok(Pc.size(), t.vs.empty() ? 1 : 0); for (int v : t.vs) ok[size_t(v)] = 1;
      std::vector<Vec3> vn;                                       // (inflate / shrink / standard: the vertices' normals, from their polygons)
      if (tb_.kind >= 2 || tb_.alongN) { vn.assign(Pc.size(), Vec3());
        for (int f = 0; f < T->nf; f++) { const int s = T->fo[size_t(f)], e = T->fo[size_t(f) + 1]; Vec3 n;
          for (int k = s; k < e; k++) { const Vec3& a = Pc[size_t(T->fv[size_t(k)])]; const Vec3& b = Pc[size_t(T->fv[size_t(k + 1 < e ? k + 1 : s)])];
            n.x += (a.y - b.y) * (a.z + b.z); n.y += (a.z - b.z) * (a.x + b.x); n.z += (a.x - b.x) * (a.y + b.y); }
          for (int k = s; k < e; k++) vn[size_t(T->fv[size_t(k)])] += n; } }
      std::vector<int> moved; const double str = std::clamp(tset.brushStr, 0.02, 1.0);
      if (tb_.conn) {                                             // (Connected only: what is joined to the point under the centre)
        std::vector<char> in(Pc.size(), 0); int seed = -1; double sd = 1e300;
        for (int v = 0; v < T->n; v++) { if (!ok[size_t(v)] || t.offSide(v)) continue; const double d = t.M.apply(Pc[size_t(v)]).distanceTo(hit->point); if (d < tb_.Rw) { in[size_t(v)] = 1; if (d < sd) { sd = d; seed = v; } } }
        if (m != hit->m) seed = -1;
        ok = connectedIn(*T, in, seed); }
      Vec3 nA;                                                    // (Standard / DamStandard: the normal of the patch under the circle)
      if (tb_.kind == 7 || tb_.kind == 8) { for (int v = 0; v < T->n; v++) { if (!ok[size_t(v)] || t.offSide(v)) continue; const double d = t.M.apply(Pc[size_t(v)]).distanceTo(hit->point); if (d < tb_.Rw) nA += t.M.lin(vn[size_t(v)]).normalized() * falloff(d, tb_.Rw, brushHard); }
        if (nA.lengthSq() <= 0) continue; nA = nA.normalized(); }
      for (int v = 0; v < T->n; v++) {
        if (!ok[size_t(v)] || t.offSide(v)) continue;
        const Vec3 wv = t.M.apply(Pc[size_t(v)]); const double d = wv.distanceTo(hit->point); if (d >= tb_.Rw) continue;
        const int s = T->voff[size_t(v)], e = T->voff[size_t(v) + 1]; if (e - s < 2) continue;
        const double f = falloff(d, tb_.Rw, brushHard);
        Vec3 w;
        if (tb_.kind == 3 || tb_.kind == 4) {                      // (along the normal, a little per step)
          Vec3 n = t.M.lin(vn[size_t(v)]); if (n.lengthSq() <= 0) continue; n = n.normalized();
          w = wv + n * ((tb_.kind == 3 ? 1 : -1) * f * str * tb_.Rw * 0.04);
        } else if (tb_.kind == 7 || tb_.kind == 8) {               // (Standard: the patch raised along its normal; DamStandard: a crease — pressed in and drawn to the stroke)
          Vec3 dl = nA * ((tb_.kind == 7 ? 1 : -f) * f * str * tb_.Rw * 0.03);
          if (tb_.kind == 8) { Vec3 q = hit->point - wv; q = q - nA * q.dot(nA); dl += q * (0.25 * f * str); }
          w = wv + dl;
        } else {
          bool rim = false; for (int j = s; j < e; j++) if (T->ef1[size_t(T->vE[size_t(j)])] < 0) rim = true;
          if (rim) continue;                                      // (the mesh's border stays — else it shrinks)
          if (tb_.kind == 2 && !tset.relaxStars && e - s != 4) continue;   // (relax, the stars left in place)
          Vec3 avg; for (int j = s; j < e; j++) avg += t.M.apply(Pc[size_t(T->other(T->vE[size_t(j)], v))]); avg = avg * (1.0 / (e - s));
          Vec3 dl = tb_.kind == 5 ? (hit->point - wv) * 0.15 : avg - wv;   // (pinch: towards the centre)
          if (tb_.alongN) {                                       // (RMB: only the part along the normal — the bumps flattened, nothing slides along the surface)
            Vec3 n = t.M.lin(vn[size_t(v)]); if (n.lengthSq() <= 0) continue; n = n.normalized();
            if (tb_.kind == 2 || tb_.kind == 5) dl = avg - wv;    // (relax / pinch along the normal: the neighbours' middle, its height off the surface)
            dl = n * dl.dot(n);
          } else if (tb_.kind >= 2) { Vec3 n = t.M.lin(vn[size_t(v)]); if (n.lengthSq() > 0) { n = n.normalized(); dl = dl - n * dl.dot(n); } }   // (relax / pinch: along the surface only — not off it)
          w = wv + dl * (f * str);
          if ((tb_.kind == 2 || tb_.kind == 5) && t.surf && !tb_.alongN) { double dd; if (auto q = t.surf->closest(w, nullptr, &dd)) w = *q; }   // (relax: kept on the surface)
        }
        P[size_t(v)] = t.Mi.apply(w); moved.push_back(v);
      }
      if (moved.empty()) continue;
      topoAfterMove(m, P, moved, Pc, tset.sym ? &t.pairs : nullptr);
      topoLive(m, P);
    }
  }
  tset.soft = softWas;
  tb_.moved = true;
  requestUpdate();
}

void Viewport::tbRelease() {
  overlayRev_++; ui::hud({});
  if (tb_.kind == 9 && !tb_.moved) {                             // (Anchors: a click puts the point the next drags turn round)
    const bool on = tb_.hitM >= 0; if (on) tbAnchor_ = tb_.hit0; tb_ = {}; topoRev_++; requestUpdate();
    if (on) ui::hud(tr("Anchor put — drag elsewhere on the mesh to turn round it"), 1500); return; }
  const bool moved = tb_.moved; std::vector<int> ids; for (auto& [m, t] : tb_.meshes) ids.push_back(m);
  tb_ = {};
  if (!moved) return;
  for (int m : ids) if (Item* it = scene_->item(m); it && baseOf(*it)) topoWrite(m, baseSp(*it));
  commit(false); emit topoState();
}

}  // namespace hm
