// ⌇ The Brush on a braid of segments (its braid or its folder selected): the braid's points under the circle follow the
// pointer — each segment's own offsets (in the exemplar's space: they follow the curve, the radius and Flatten), the
// points two segments share moved for both, so a segment never comes off its neighbours. Shift — smooth, Ctrl — puff up,
// Ctrl+Alt — sink in. RMB on a segment: its menu (reset its shape / every segment's).
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QMenu>
#include <cmath>

namespace hm {

int Viewport::segBraidSel() const {
  if (segSel_.braid >= 0) if (const Item* bi = scene_->item(segSel_.braid); bi && braid::segMode(*bi) && scene_->isVisible(*bi)) return segSel_.braid;
  for (int id : sel_.items) { const Item* it = scene_->item(id); if (!it) continue;
    if (it->type == ItemType::Braid || (it->type == ItemType::Group && it->raw.value("braidGroup").toBool())) {
      const int b = braid::braidOfItem(*scene_, id); if (const Item* bi = b >= 0 ? scene_->item(b) : nullptr; bi && braid::segMode(*bi) && scene_->isVisible(*bi)) return b; } }
  return -1;
}

bool Viewport::segBrushStart(const QPointF& m, int mode) {
  const int id = segBraidSel(); if (id < 0) return false;
  auto B = braid::buildSegments(*scene_, hair_.curves, *scene_->item(id), cam_.sceneCenter); if (!B) return false;
  sb_ = {}; sb_.braid = id; sb_.mode = mode; sb_.B = std::make_shared<braid::SegBuilt>(std::move(*B)); const braid::SegBuilt& S = *sb_.B;
  sb_.base = braid::segOffsets(*scene_->item(id), S.level); sb_.cur = S.toff;
  // (the points facing the camera, under the circle on the screen)
  const size_t n = S.mesh.pos.size(); std::vector<Vec3> nw(n); sb_.nb.assign(n, {});
  for (int f = 0; f < S.mesh.faceCount(); f++) { const int a = S.mesh.faceStart[size_t(f)], e = S.mesh.faceStart[size_t(f) + 1];
    Vec3 nn; for (int k = a; k < e; k++) nn += S.mesh.pos[size_t(S.mesh.faceVerts[size_t(k)])].cross(S.mesh.pos[size_t(S.mesh.faceVerts[size_t(a + (k - a + 1) % (e - a))])]);
    for (int k = a; k < e; k++) { const int v = S.mesh.faceVerts[size_t(k)], u = S.mesh.faceVerts[size_t(a + (k - a + 1) % (e - a))]; nw[size_t(v)] += nn;
      if (std::find(sb_.nb[size_t(v)].begin(), sb_.nb[size_t(v)].end(), u) == sb_.nb[size_t(v)].end()) sb_.nb[size_t(v)].push_back(u);
      if (std::find(sb_.nb[size_t(u)].begin(), sb_.nb[size_t(u)].end(), v) == sb_.nb[size_t(u)].end()) sb_.nb[size_t(u)].push_back(v); } }
  Projector P = projector(); bd_ = {}; bd_.last = m; bd_.n = cam_.dir(); bd_.sign = mode == 3 ? -1 : 1;
  // (a sphere round the point the brush touches on the braid — its front and its back inside it alike, so nothing tears;
  // nothing touched — the circle on the screen)
  const Ray r = ray(m); double tHit = 0; const bool hit = braid::pickSegment(S, r.o, r.d, &tHit) >= 0; const Vec3 at = r.o + r.d * tHit;
  const double R3 = hit ? brushR * worldPerPixelAt(at) : 0; const auto h0 = planeHit(r, hit ? at : Vec3(), bd_.n);
  for (size_t v = 0; v < n; v++) {
    const Vec3& p = S.mesh.pos[v]; double d;
    if (hit) { d = p.distanceTo(at) / R3 * brushR; if (d >= brushR) continue; }
    else { const ScreenPt s2 = P.toScreen(p); if (s2.z >= 1) continue; d = std::hypot(s2.x - m.x(), s2.y - m.y()); if (d >= brushR) continue; }
    double fade = 1;   // (segments picked: only theirs move, fading to nothing at their rims — they never come off their neighbours)
    if (segSel_.braid == id && !segSel_.segs.empty()) { bool mine = false; for (auto& [s, l] : S.keys[v]) if (std::find(segSel_.segs.begin(), segSel_.segs.end(), s) != segSel_.segs.end()) mine = true;
      if (!mine) continue; fade = v < S.rim.size() ? double(S.rim[v]) : 0; if (fade <= 0) continue; fade = fade * fade * (3 - 2 * fade); }
    sb_.v.push_back(int(v)); sb_.w.push_back(brushWeight(d) * fade); sb_.start.push_back(hit ? at : p); sb_.off0.push_back(S.toff[v]); sb_.hit0.push_back(hit ? h0 : planeHit(r, p, bd_.n)); }
  (void)nw;
  drag_ = mode == 1 ? Drag::BrushSmooth : mode >= 2 ? Drag::Inflate : Drag::Brush;
  ui::hud(sb_.v.empty() ? tr("Braid: no segment under the brush") : mode == 1 ? tr("Braid segments: smooth") : mode == 2 ? tr("Braid segments: puff up") : mode == 3 ? tr("Braid segments: sink in") : tr("Braid segments: move"));
  return true;
}

void Viewport::segBrushMove(const QPointF& m) {
  Item* b = scene_->item(sb_.braid); if (!b || !sb_.B || sb_.v.empty()) return;
  const braid::SegBuilt& S = *sb_.B;
  auto toT = [&](int v, const Vec3& d) { const auto& J = S.inv[size_t(v)]; return Vec3(d.dot(J[0]), d.dot(J[1]), d.dot(J[2])); };
  if (sb_.mode == 0) {
    for (size_t i = 0; i < sb_.v.size(); i++) { const auto h = planeHit(ray(m), sb_.start[i], bd_.n); if (!h || !sb_.hit0[i]) continue;
      sb_.cur[size_t(sb_.v[i])] = sb_.off0[i] + toT(sb_.v[i], (*h - *sb_.hit0[i]) * sb_.w[i]); }
  } else if (sb_.mode == 1) {   // (toward the middle of its neighbours, in the exemplar's space — a little each step)
    std::vector<Vec3> nx = sb_.cur;
    for (size_t i = 0; i < sb_.v.size(); i++) { const int v = sb_.v[i]; const auto& N = sb_.nb[size_t(v)]; if (N.empty()) continue; Vec3 c; for (int u : N) c += S.tpos[size_t(u)] + sb_.cur[size_t(u)]; c = c / double(N.size());
      nx[size_t(v)] = sb_.cur[size_t(v)] + (c - (S.tpos[size_t(v)] + sb_.cur[size_t(v)])) * (0.25 * sb_.w[i]); }
    sb_.cur = nx;
  } else {                      // (along its normal, the longer the stroke the more)
    const double step = std::hypot(m.x() - bd_.last.x(), m.y() - bd_.last.y()) / 250 * 0.4 * bd_.sign;
    for (size_t i = 0; i < sb_.v.size(); i++) { const int v = sb_.v[i]; sb_.cur[size_t(v)] += S.nrm[size_t(v)] * (step * sb_.w[i]); }
  }
  bd_.last = m;
  QHash<QString, Vec3> map = sb_.base;
  for (int v : sb_.v) for (auto& [s, l] : S.keys[size_t(v)]) map.insert(QString("%1:%2").arg(s).arg(l), sb_.cur[size_t(v)]);
  if (sb_.mode != 0) sb_.base = map;   // (smooth / inflate: each step from the last)
  braid::setSegOffsets(*b, S.level, map);
  bd_.moved = true; scene_->revision++;
}

bool Viewport::segMenu(const QPointF& m) {
  int id = segBraidSel();
  if (id < 0 && tool_ == "brush") for (int b : braid::braids(*scene_)) if (const Item* bi = scene_->item(b); bi && braid::segMode(*bi) && scene_->isVisible(*bi)) { id = b; break; }
  if (id < 0) return false;
  auto B = braid::buildSegments(*scene_, hair_.curves, *scene_->item(id), cam_.sceneCenter); if (!B) return false;
  const Ray r = ray(m); const int seg = braid::pickSegment(*B, r.o, r.d); if (seg < 0) return false;
  QMenu menu; const QString nm = tr("Segment %1 · strand %2").arg(seg / 2 + 1).arg(seg % 2 + 1);
  menu.addSection(nm);
  QAction* edt = menu.addAction(tr("Edit in the Topology room…")); edt->setToolTip(tr("The segment opens as a mesh of its own in the Topology room; its rim is pinned to its neighbours. Apply there — back here, the segment changed"));
  QAction* one = menu.addAction(tr("↺ Reset its shape")); one->setToolTip(tr("Its brushed offsets and its own mesh taken off"));
  QAction* all = menu.addAction(tr("↺ Reset every segment"));
  menu.addSeparator();
  QAction* cpAll = menu.addAction(tr("Copy its shape onto every segment"));
  std::vector<int> others; if (segSel_.braid == id) for (int x : segSel_.segs) if (x != seg) others.push_back(x);
  QAction* cpSel = menu.addAction(tr("Copy its shape onto the picked segments (%1)").arg(others.size())); cpSel->setEnabled(!others.empty());
  menu.addSeparator(); QAction* pick = menu.addAction(tr("Pick this segment")); QAction* sel = menu.addAction(tr("Select the braid's folder"));
  QAction* got = menu.exec(toGlobal(m)); if (!got) return true;
  const Vec3 cen = cam_.sceneCenter;
  if (got == sel) { const Item* bi = scene_->item(id); setSelectedItems({bi && bi->parent >= 0 ? bi->parent : id}); return true; }
  if (got == pick) { setSegSel(id, {seg}); return true; }
  if (got == edt) { segEditOpen(id, seg); return true; }
  if (got == cpAll || got == cpSel) { std::vector<int> to; if (got == cpAll) { for (int x = 0; x < 2 * B->pairs; x++) if (x != seg) to.push_back(x); } else to = others;
    runEdit([id, seg, to, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = braid::segCopyShape(s, cc, id, seg, to, cen); braid::updateConnectors(s, cc, id, cen); return r; }, true); liveTubes(); return true; }
  const int which = got == one ? seg : -1;
  runEdit([id, which, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = which >= 0 ? braid::resetSegments(s, cc, id, {which}, cen) : braid::resetSegment(s, cc, id, -1, cen);
    if (which < 0) if (Item* bi = s.item(id)) bi->raw.remove("segcust"); return r; }, true);
  liveTubes();
  return true;
}

}  // namespace hm
