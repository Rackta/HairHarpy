// The Hair Guide tool (the Hair room; scene/HairGuide): a guide surface round the head, a mask painted on it with a marker
// in many colours (a colour — a lock), the mask converted into flat locks. Modes: Shape — drag the guide's green points
// (Soft — their neighbours follow, Symmetry — the mirrored point too); Marker — LMB paints the colour, Ctrl+LMB erases,
// Shift+LMB takes the colour under the pointer; Eraser — LMB erases. Ctrl+RMB drag — the marker's size. Enter — Convert. The guide is the active one: the guide
// group selected (or anything inside it), else the last one worked on.
#include "scene/LockExtrude.h"
#include "scene/Collision.h"
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QMouseEvent>
#include <algorithm>
#include <cmath>

namespace hm {

namespace {
// the head: Head Collision's Head (the highest one), else its highest sphere / capsule — the shapes the guide is fitted on
// (as the Crown); none — empty
Box3 headBox(const Scene& sc, const crown::HeadHit&) {
  const Item* best = nullptr; bool bestHead = false; double top = -1e300;
  for (auto& [id, it] : sc.items) if (coll::isShape(it)) {
    const bool head = it.raw.value("preset").isObject(); const double y = it.poly->bounds().max.y;
    if ((head && !bestHead) || (head == bestHead && y > top)) { best = &it; bestHead = head; top = y; } }
  return best ? best->poly->bounds() : Box3();
}
}  // namespace

int Viewport::hgFreeColour() {
  hguide::Guide* g = hgGuide(); if (!g) return 1;
  std::vector<char> used(256, 0); for (int k : hguide::coloursUsed(*g)) used[size_t(k > hguide::TWIN ? k - hguide::TWIN : k)] = 1;
  for (int k = 1; k <= hguide::TWIN; k++) if (!used[size_t(k)]) return k;
  return 1;
}

int Viewport::hgActive() {
  if (!hg_.dirty) {
    for (auto it = sel_.items.rbegin(); it != sel_.items.rend(); ++it) { const int g = hguide::guideOfItem(*scene_, *it); if (g >= 0) { hg_.gid = g; break; } }
    if (!hguide::isGuideGroup(*scene_, hg_.gid)) { hg_.gid = -1; int best = -1, bo = -1; for (auto& [id, it] : scene_->items) if (hguide::isGuideGroup(*scene_, id) && it.order > bo) { bo = it.order; best = id; } hg_.gid = best; }
  }
  return hg_.gid;
}

hguide::Guide* Viewport::hgGuide() {
  const int gid = hgActive(); if (gid < 0) { hg_.G.reset(); return nullptr; }
  if (hg_.dirty && hg_.G) return &*hg_.G;
  const QJsonObject raw = scene_->item(gid)->raw.value("hguide").toObject();
  if (!hg_.G || hg_.loaded != gid || raw != hg_.src) {
    hg_.G = hguide::fromJson(raw); hg_.src = raw; hg_.loaded = gid; hg_.previewOk = false;
    if (hg_.G) hg_.D = hguide::dense(*hg_.G); }
  return hg_.G ? &*hg_.G : nullptr;
}

void Viewport::hgStore(const QString& label) {
  if (!hg_.G || hg_.loaded < 0 || !scene_->item(hg_.loaded)) return;
  hg_.src = hguide::toJson(*hg_.G); scene_->item(hg_.loaded)->raw.insert("hguide", hg_.src); hg_.dirty = false;
  scene_->revision++; stepLabel_ = label; commit(false); topoRev_++; requestUpdate(); emit brushChanged();
}

void Viewport::hgNew(const QString& preset) {
  const Box3 hb = headBox(*scene_, headHitFn());
  if (hb.empty()) { ui::toast(tr("Head Collision has no Sphere, Capsule or Head: the panel is fitted on them — add one there first (＋ Add)")); return; }
  hguide::Params P = hgNewP; P.preset = preset;
  hguide::Guide g = hguide::make(P, headHitFn(), hb);
  static const QMap<QString, QString> NAMES = {{"bangs", "Bangs panel"}, {"sideL", "Side panel L"}, {"sideR", "Side panel R"}, {"back", "Back panel"}};
  QString base = NAMES.value(preset, "Drawing panel"), name = base; int k = 1;
  for (bool taken = true; taken; ) { taken = false; for (auto& [id, it] : scene_->items) if (it.name == name) { taken = true; name = QString("%1 %2").arg(base).arg(++k); break; } }
  Item& grp = scene_->addItem(ItemType::Group, -1, name); grp.raw.insert("hguide", hguide::toJson(g)); const int gid = grp.id;
  sel_.items = {gid}; sel_.anchors.clear(); hg_.gid = gid; hg_.dirty = false; hg_.G.reset();
  hgMode = "shape";
  scene_->revision++; stepLabel_ = tr("New drawing panel"); commit(false); onSelChange(); emit sceneEdited();
  topoRev_++; requestUpdate(); emit brushChanged();
  ui::hud(tr("Drawing Panels: shape it by its green points, then Marker — paint each lock in a colour of its own"), 3000);
}

void Viewport::hgSetParams(const hguide::Params& P, bool done) {
  hguide::Guide* g = hgGuide(); if (!g) return;
  const Box3 hb = headBox(*scene_, headHitFn()); if (hb.empty()) return;
  g->P.cols = P.cols; g->P.rows = P.rows; g->P.span = P.span; g->P.length = P.length; g->P.offset = P.offset;
  hguide::build(*g, headHitFn(), hb); hg_.D = hguide::dense(*g); hg_.previewOk = false; hg_.dirty = true;
  if (done) hgStore(tr("Drawing panel settings")); else { topoRev_++; requestUpdate(); }
}

void Viewport::hgSetLift(double lift, bool done) {
  hguide::Guide* g = hgGuide(); if (!g) return;
  g->lift = lift; hg_.previewOk = false; hg_.dirty = true;
  if (done) hgStore(tr("Drawing panel lift")); else { topoRev_++; requestUpdate(); }
}

void Viewport::hgSetCrown(double crown, bool done) {
  hguide::Guide* g = hgGuide(); if (!g) return;
  g->crown = std::clamp(crown, 0.0, 0.9); hg_.previewOk = false; hg_.dirty = true;
  if (done) hgStore(tr("Panel Crown")); else { topoRev_++; requestUpdate(); }
}

void Viewport::hgMask(const QString& op) {
  hguide::Guide* g = hgGuide(); if (!g || g->M().isNull()) return;
  if (op == "clear") g->M().fill(0);
  else if (op == "clearall") { for (auto& L : g->layers) L.mask.fill(0); }
  else if (op == "fill") g->M().fill(std::clamp(hgColour, 1, hguide::TWIN));
  else if (op == "mirror") hguide::mirrorMask(g->M(), "lr");   // (the left half onto the right, each colour as its twin — what the marker drew without Symmetry)
  else return;
  hg_.previewOk = false; hg_.dirty = true; hgStore(op == "clearall" ? tr("Erase all drawn on the panel") : op == "clear" ? tr("Clear the panel's mask") : op == "fill" ? tr("Fill the panel's mask") : tr("Mirror the panel's mask"));
}

void Viewport::hgPick(int gid) {
  if (!hguide::isGuideGroup(*scene_, gid)) return;
  if (hg_.dirty) hgStore(tr("Drawing panel"));
  sel_.items = {gid}; sel_.anchors.clear(); hg_.gid = gid; hg_.dirty = false; hg_.G.reset();
  onSelChange(); topoRev_++; requestUpdate(); emit brushChanged();
}

void Viewport::hgDeletePanel(int gid) {
  if (!hguide::isGuideGroup(*scene_, gid)) return;
  if (hg_.dirty) hgStore(tr("Drawing panel"));
  const QString name = scene_->item(gid)->name;
  runEdit([gid, name](Scene& s, Selection& sel, const CurveCache&) {
    Item* g = s.item(gid); if (!g) return QString("!");
    sel.items.erase(std::remove(sel.items.begin(), sel.items.end(), gid), sel.items.end()); sel.anchors.clear();
    if (g->children.empty()) { s.removeFromParent(gid); s.items.erase(gid); return QObject::tr("Drawing panel %1 deleted").arg(name); }
    g->raw.remove("hguide");
    return QObject::tr("Drawing panel %1 deleted — its locks stay in the folder").arg(name); });
  hg_.gid = -1; hg_.dirty = false; hg_.G.reset(); hg_.loaded = -1;
  topoRev_++; requestUpdate(); emit brushChanged();
}

// the layers: add (empty, the same size, made active), delete, make active, show / hide, rename, subtract the others (all
// other visible ones — or one)
void Viewport::hgLayer(const QString& op, int i, const QString& arg) {
  hguide::Guide* g = hgGuide(); if (!g) return; g->M(); const int n = int(g->layers.size()); QString label;
  if (op == "add") { QImage m(g->M().size(), QImage::Format_Grayscale8); m.fill(0); int k = n + 1; auto taken = [&](int q) { for (auto& L : g->layers) if (L.name == tr("Layer %1").arg(q)) return true; return false; }; while (taken(k)) k++;
    g->layers.push_back({tr("Layer %1").arg(k), m, true}); g->active = int(g->layers.size()) - 1; label = tr("Panel layer added"); }
  else if (i < 0 || i >= n) return;
  else if (op == "del") { if (n <= 1) { ui::toast(tr("The panel keeps one layer at least")); return; } g->layers.erase(g->layers.begin() + i); if (g->active >= i) g->active = std::max(0, g->active - 1); label = tr("Panel layer deleted"); }
  else if (op == "active") { if (g->active == i) return; g->active = i; g->layers[size_t(i)].visible = true; hg_.previewOk = false; hg_.dirty = true; hgStore(tr("Panel layer picked")); return; }
  else if (op == "clear") { if (!g->layers[size_t(i)].mask.isNull()) g->layers[size_t(i)].mask.fill(0); label = tr("Panel layer cleared"); }
  else if (op == "mirror") { hguide::mirrorMask(g->layers[size_t(i)].mask, arg); label = arg == "flip" ? tr("Panel layer flipped") : tr("Panel layer mirrored"); }
  else if (op == "vis") { g->layers[size_t(i)].visible = !g->layers[size_t(i)].visible; label = tr("Panel layer shown / hidden"); }
  else if (op == "igc") { auto& L = g->layers[size_t(i)]; L.ignoreCrown = arg.isEmpty() ? !L.ignoreCrown : arg == "1"; label = L.ignoreCrown ? tr("Panel layer ignores the Crown") : tr("Panel layer cut at the Crown"); }
  else if (op == "rename") { if (arg.trimmed().isEmpty()) return; g->layers[size_t(i)].name = arg.trimmed(); label = tr("Panel layer renamed"); }
  else if (op == "sub" || op == "subone") {
    std::vector<int> from; if (op == "subone") from = {arg.toInt()}; else for (int j = 0; j < n; j++) if (j != i && g->layers[size_t(j)].visible) from.push_back(j);
    const int px = hguide::subtract(*g, i, from); label = tr("Layers subtracted from %1").arg(g->layers[size_t(i)].name);
    ui::toast(px ? tr("%1: %2 pixels under the other layers cleared — the borders meet").arg(g->layers[size_t(i)].name).arg(px) : tr("Nothing of %1 lies under the other layers").arg(g->layers[size_t(i)].name)); }
  else return;
  hg_.previewOk = false; hg_.dirty = true; hgStore(label);
}

void Viewport::hgConvert() {
  const int gid = hgActive(); if (gid < 0) { ui::toast(tr("Make a drawing panel first (New panel in the tool's panel)")); return; }
  if (hg_.dirty) hgStore(tr("Drawing panel"));
  QString done;
  runEdit([gid, &done](Scene& s, Selection& sel, const CurveCache& cc) {
    std::vector<int> made; QString msg = hguide::convert(s, cc, gid, &made);
    if (!msg.startsWith('!')) { sel.items = {gid}; sel.anchors.clear(); done = msg; }
    return msg; });
  // (thick locks: each flat lock made extruded at once, as Lock Extrude does it — the curves known now, a step of its own)
  if (!done.isEmpty() && std::abs(hgThick) > 1e-6) {
    const lockex::Params P{hgThick, 1, std::clamp(hgRootTaper, 0.0, 1.0), std::clamp(hgTipTaper, 0.0, 1.0)};
    int n = 0;
    runEdit([&](Scene& s, Selection&, const CurveCache& cc) {
      const Item* gi = s.item(gid); if (!gi) return QString("!");
      std::vector<int> folders; for (int c : gi->children) if (const Item* x = s.item(c); x && x->type == ItemType::Group) folders.push_back(c);
      Vec3 head = cam_.sceneCenter; if (auto og = hguide::fromJson(gi->raw.value("hguide").toObject())) head = og->center;
      for (const auto& st : lockex::strips(s, folders)) { auto B = lockex::create(s, cc, st, head, P.segs); if (B.copy.empty()) continue; lockex::apply(s, B, P); n++; }
      return tr("%1 locks made thick (×%2 of their width)").arg(n).arg(hgThick, 0, 'f', 2); });
    reloadHair();
  }
  hg_.G.reset(); topoRev_++; requestUpdate(); emit brushChanged();
}

std::optional<std::pair<Vec3, hguide::UV>> Viewport::hgHit(const QPointF& m) {
  hguide::Guide* g = hgGuide(); if (!g || !hg_.D) return std::nullopt;
  PickMesh pm; pm.itemId = hg_.loaded; pm.pos = &hg_.D->p; pm.trisRef = &hg_.D->tris; for (const Vec3& p : hg_.D->p) pm.box.expand(p);
  auto h = raycast(ray(m), {pm}); if (!h) return std::nullopt;
  return std::make_pair(h->point, hguide::uvOfHit(*hg_.D, h->tri, h->point));
}

void Viewport::hgPaintTo(const Vec3& p, const hguide::UV& uv) {
  hguide::Guide* g = hgGuide(); if (!g || !hg_.D) return;
  const auto M = hguide::metric(*hg_.D, uv[0], uv[1]); const double r = hgBrush * worldPerPixelAt(p);
  const double ru = r / std::max(1e-9, M[0]), rv = r / std::max(1e-9, M[1]);
  const int colour = hg_.erase ? 0 : std::clamp(hgColour, 1, hguide::TWIN); const bool sym = hgSym && g->symmetric();
  const hguide::UV a = hg_.last ? *hg_.last : uv;   // (from the last dab: dabs a third of the radius apart)
  const int n = hg_.last ? std::max(1, int(std::ceil(std::max(std::abs(uv[0] - a[0]) / ru, std::abs(uv[1] - a[1]) / rv) * 3))) : 1;
  for (int k = 1; k <= n; k++) {
    const double t = double(k) / n; const hguide::UV c{a[0] + (uv[0] - a[0]) * t, a[1] + (uv[1] - a[1]) * t};
    hguide::stamp(*g, c, ru, rv, colour); if (sym) hguide::stamp(*g, {1 - c[0], c[1]}, ru, rv, hguide::twinOf(colour));
  }
  hg_.last = uv; hg_.dirty = true; topoRev_++; requestUpdate();
}

bool Viewport::hgPress(QMouseEvent* e) {
  const QPointF m = e->position(); const bool ctrl = e->modifiers() & Qt::ControlModifier;
  // Ctrl + RMB drag: the marker's size — in Shape, Soft's reach (the author, 05.12: "the radius set not only by Soft, but by
  // the shortcut as the brush's")
  if (e->button() == Qt::RightButton && ctrl) { hg_.sizing = true; hg_.m0 = m; hg_.size0 = hgMode == "shape" ? hgSoft : hgBrush; drag_ = Drag::HGuide; return true; }
  // (RMB in the marker: the region under it — bounded by the colours around it — filled with the colour; its twin too with
  // Symmetry (the author, 29.11: "fill the zone on RMB"))
  if (e->button() == Qt::RightButton && hgMode == "marker") { hguide::Guide* g = hgGuide(); if (!g) return false; auto h = hgHit(m); if (!h) return false;
    const QImage& M = g->M(); const int x = std::clamp(int(h->second[0] * M.width()), 0, M.width() - 1), y = std::clamp(int(h->second[1] * M.height()), 0, M.height() - 1);
    // (05.12, the author: "the lock's outline filled" — RMB on its line: the room it closes, in its colour; in an empty room: the
    // room in the marker's colour; small gaps in the line closed, a room open to the panel's sides left as it is)
    const int k = std::clamp(hgColour, 1, hguide::TWIN), gap = std::max(2, M.width() / 100); const int c = M.constScanLine(y)[x];
    int n = hguide::fillOutline(*g, x, y, k, gap);
    if (n >= 0 && hgSym && g->symmetric()) { const int mx = M.width() - 1 - x; if (hguide::twinOf(c) == g->M().constScanLine(y)[mx] || !c) n += std::max(0, hguide::fillOutline(*g, mx, y, hguide::twinOf(k), gap)); }
    if (n > 0) { hg_.previewOk = false; hg_.dirty = true; hgStore(tr("Panel mask: lock filled")); }
    else ui::toast(n < 0 ? (c ? tr("This line closes no room — close the outline (gaps up to %1 px close by themselves)").arg(gap * 2) : tr("This room is not closed — finish the lock's outline, then RMB inside it or on its line"))
                         : tr("Nothing to fill here"));
    return true; }
  if (e->button() != Qt::LeftButton) return false;
  hguide::Guide* g = hgGuide();
  if (!g) { ui::toast(tr("Make a drawing panel first: New panel in the tool's panel (bangs, sides, back)")); return true; }
  hg_.sizing = false; hg_.moved = false; hg_.m0 = m;
  if (hgMode == "shape") {
    Projector P = projector(); double best = 12; hg_.dragI = hg_.dragJ = -1;
    for (int j = 0; j < g->rows(); j++) for (int i = 0; i < g->cols(); i++) { ScreenPt s = P.toScreen(g->ctrl(i, j)); if (s.z > 1) continue; const double dd = std::hypot(s.x - m.x(), s.y - m.y()); if (dd < best) { best = dd; hg_.dragI = i; hg_.dragJ = j; } }
    if (hg_.dragI < 0) return true;
    hg_.d0 = g->d; hg_.p0 = g->ctrl(hg_.dragI, hg_.dragJ); hg_.dirty = true; drag_ = Drag::HGuide; topoRev_++; requestUpdate();
    return true;
  }
  auto h = hgHit(m); if (!h) return true;
  if ((e->modifiers() & Qt::ShiftModifier) && hgMode == "marker") {   // (Shift: the colour under the pointer)
    const QImage& M = g->M(); const int x = std::clamp(int(h->second[0] * M.width()), 0, M.width() - 1), y = std::clamp(int(h->second[1] * M.height()), 0, M.height() - 1);
    const int k = M.constScanLine(y)[x]; if (k) { hgColour = k > hguide::TWIN ? k - hguide::TWIN : k; emit brushChanged(); topoRev_++; requestUpdate(); }
    ui::toast(k ? tr("Colour %1 — painting goes on with this lock").arg(hgColour) : tr("No colour here"));
    return true; }
  hg_.erase = hgMode == "eraser" || ctrl;
  if (!hg_.erase && hgNewEach) { hgColour = hgFreeColour(); emit brushChanged(); } hg_.last.reset(); hg_.painting = true; drag_ = Drag::HGuide;
  hgPaintTo(h->first, h->second);
  return true;
}

void Viewport::hgMove(const QPointF& m) {
  if (hg_.sizing && hgMode == "shape") { hgSetSoft(hg_.size0 + (m.x() - hg_.m0.x()) * 0.01); return; }
  if (hg_.sizing) { hgBrush = std::clamp(hg_.size0 + (m.x() - hg_.m0.x()) * 0.5, 2.0, 300.0); hg_.hoverPx = m; topoRev_++; requestUpdate(); ui::hud(tr("Marker: %1 px").arg(int(std::lround(hgBrush)))); return; }
  hguide::Guide* g = hgGuide(); if (!g) return;
  if (hg_.painting) { if (auto h = hgHit(m)) { hg_.hover = h->second; hg_.hoverP = h->first; hgPaintTo(h->first, h->second); } return; }
  if (hg_.dragI >= 0) {
    if (!hg_.moved && std::hypot(m.x() - hg_.m0.x(), m.y() - hg_.m0.y()) < 2) return;
    hg_.moved = true;
    auto q = planeHit(ray(m), hg_.p0, cam_.dir()); if (!q) return;
    hguide::dragPoint(*g, hg_.dragI, hg_.dragJ, *q - hg_.p0, hg_.d0, hgSoft, hgSym);
    hg_.D = hguide::dense(*g); hg_.previewOk = false; topoRev_++; requestUpdate();   // (the normal's side kept as made: a guide turned inside out stays drawn on — the redraw had fallen into this comment: the drag lagged (29.11))
  }
}

void Viewport::hgRelease() {
  ui::hud({});
  if (hg_.sizing) { hg_.sizing = false; emit brushChanged(); return; }
  if (hg_.painting) { hg_.painting = false; hg_.last.reset(); hg_.previewOk = false; hgStore(hg_.erase ? tr("Panel mask: erase") : tr("Panel mask: marker")); return; }
  if (hg_.dragI >= 0) { hg_.dragI = hg_.dragJ = -1; if (hg_.moved) hgStore(tr("Drawing panel shape")); else { hg_.dirty = false; topoRev_++; requestUpdate(); } }
}

// Soft: 0..4 grid cells (the slider's range, a tenth's step); the circle and the panel follow
void Viewport::hgSetSoft(double s) {
  hgSoft = std::clamp(std::round(s * 10) / 10, 0.0, 4.0); topoRev_++; requestUpdate(); panelsLater();
  ui::hud(hgSoft > 0 ? tr("Soft: %1 grid cells").arg(hgSoft, 0, 'f', 1) : tr("Soft: 0 — the point alone"));
}

// [ / ] in the tool: the marker's size; in Shape — Soft
bool Viewport::hgResize(double k) {
  if (tool_ != "hguide" || room() != "hair") return false;
  if (hgMode == "shape") { const double st = std::max(0.1, hgSoft * 0.15); hgSetSoft(hgSoft + (k > 1 ? st : -st)); return true; }
  hgBrush = std::clamp(hgBrush * k, 2.0, 300.0); topoRev_++; requestUpdate(); panelsLater(); ui::hud(tr("Marker: %1 px").arg(int(std::lround(hgBrush)))); return true;
}

void Viewport::hgHover(const QPointF& m) {
  hg_.hoverPx = m;
  if (hgMode == "shape") {
    if (hg_.hover) hg_.hover.reset();
    // (the point a press would take — the same 12 px rule as hgPress)
    int bi = -1, bj = -1; if (hguide::Guide* g = hgGuide()) { Projector P = projector(); double best = 12;
      for (int j = 0; j < g->rows(); j++) for (int i = 0; i < g->cols(); i++) { ScreenPt s = P.toScreen(g->ctrl(i, j)); if (s.z > 1) continue; const double dd = std::hypot(s.x - m.x(), s.y - m.y()); if (dd < best) { best = dd; bi = i; bj = j; } } }
    if (bi != hg_.hovI || bj != hg_.hovJ) { hg_.hovI = bi; hg_.hovJ = bj; topoRev_++; requestUpdate(); }
    return;
  }
  hg_.hovI = hg_.hovJ = -1;
  auto h = hgHit(m);
  if (h) { hg_.hover = h->second; hg_.hoverP = h->first; } else hg_.hover.reset();
  topoRev_++; requestUpdate();
}

void Viewport::hgDraw(TopoDraw& Dr) {
  if (tool_ != "hguide" || room() != "hair") return;
  // (the other guides: their wire, faint)
  for (auto& [id, it] : scene_->items) {
    if (!hguide::isGuideGroup(*scene_, id) || id == hgActive() || !scene_->isVisible(it)) continue;
    auto og = hguide::fromJson(it.raw.value("hguide").toObject()); if (!og) continue;
    TopoDraw::Lines w; w.c = QColor(200, 200, 200, 90); w.w = 1;
    for (int i = 0; i < og->cols(); i++) { Vec3 pr; for (int s = 0; s <= 24; s++) { Vec3 p = hguide::at(*og, double(i) / (og->cols() - 1), s / 24.0); if (s) { w.p.push_back(pr); w.p.push_back(p); } pr = p; } }
    for (int j = 0; j < og->rows(); j++) { Vec3 pr; for (int s = 0; s <= 24; s++) { Vec3 p = hguide::at(*og, s / 24.0, double(j) / (og->rows() - 1)); if (s) { w.p.push_back(pr); w.p.push_back(p); } pr = p; } }
    Dr.lines.push_back(std::move(w));
  }
  hguide::Guide* g = hgGuide(); if (!g || !hg_.D || !scene_->isVisible(*scene_->item(hg_.loaded))) return;
  const hguide::Dense& D = *hg_.D; const int per = (D.nu - 1) / std::max(1, g->cols() - 1);
  // the surface: faint white, the grid lines through its points white
  { TopoDraw::Tris t; t.c = QColor(235, 235, 240); t.op = 0.10f; for (uint32_t k : D.tris) t.p.push_back(D.p[k]); Dr.tris.push_back(std::move(t)); }
  { TopoDraw::Lines w; w.c = QColor(235, 235, 240); w.w = 1.2f;
    for (int i = 0; i < D.nu; i += per) for (int j = 0; j + 1 < D.nv; j++) { w.p.push_back(D.p[size_t(j) * size_t(D.nu) + size_t(i)]); w.p.push_back(D.p[size_t(j + 1) * size_t(D.nu) + size_t(i)]); }
    for (int j = 0; j < D.nv; j += per) for (int i = 0; i + 1 < D.nu; i++) { w.p.push_back(D.p[size_t(j) * size_t(D.nu) + size_t(i)]); w.p.push_back(D.p[size_t(j) * size_t(D.nu) + size_t(i + 1)]); }
    Dr.lines.push_back(std::move(w)); }
  // the layers' masks: each colour over the surface (a band per few rows of the mask) — the other layers first, fainter and
  // lower, the active one last, on top (the author, 29.11: "the active layer is drawn over the others")
  { std::vector<int> order; for (int i = 0; i < int(g->layers.size()); i++) if (i != g->active && g->layers[size_t(i)].visible) order.push_back(i);
    if (g->active >= 0 && g->active < int(g->layers.size()) && g->layers[size_t(g->active)].visible) order.push_back(g->active);
    for (int li : order) {
      const QImage& Mk = g->layers[size_t(li)].mask; if (Mk.isNull()) continue; const bool act = li == g->active;
      const int W = Mk.width(), H = Mk.height(), step = std::max(1, H / 256); const double lift = g->H * (act ? 0.0022 : 0.0012);
      const auto R = hguide::runs(Mk);
      std::map<int, TopoDraw::Tris> byK;
      auto P = [&](double u, double v) { Vec3 n; Vec3 p = D.at(u, v, &n); return p + n * lift; };
      for (int y = 0; y < H; y += step) {
        const int ys = std::min(H - 1, y + step / 2); const double v0 = double(y) / H, v1 = double(std::min(H, y + step)) / H;
        for (auto& rn : R[size_t(ys)]) {
          const double ua = double(rn[0]) / W, ub = double(rn[1] + 1) / W;
          std::vector<double> us{ua}; for (int c = 1; c < D.nu - 1; c++) { const double u = double(c) / (D.nu - 1); if (u > ua && u < ub) us.push_back(u); } us.push_back(ub);
          TopoDraw::Tris& t = byK[rn[2]]; if (t.p.empty()) { t.c = hguide::colourOf(rn[2]); t.op = act ? 0.78f : 0.38f; }
          for (size_t k = 0; k + 1 < us.size(); k++) { const Vec3 a = P(us[k], v0), b = P(us[k + 1], v0), c = P(us[k + 1], v1), d = P(us[k], v1);
            t.p.insert(t.p.end(), {a, b, c, a, c, d}); }
        }
      }
      for (auto& [k, t] : byK) Dr.tris.push_back(std::move(t));
    } }
  // the Crown's area (the author, 29.11: the slider fills it from the top): pink, over the masks (their locks are cut there); its lower edge — where the
  // locks are cut and their roots go onto the lower connector — a bright line
  if (g->crown > 0) {
    const int MH = g->M().isNull() ? 240 : g->M().height(); const double vC = double(hguide::crownRow(*g, MH)) / MH, lift = g->H * 0.0030;
    auto P = [&](double u, double v) { Vec3 n; Vec3 p = D.at(u, v, &n); return p + n * lift; };
    const int nu = D.nu - 1, nv = std::max(2, int(std::ceil(vC * (D.nv - 1))));
    TopoDraw::Tris t; t.c = QColor(0xf0, 0x7a, 0xb0); t.op = 0.55f;
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { const double u0 = double(i) / nu, u1 = double(i + 1) / nu, v0 = vC * j / nv, v1 = vC * (j + 1) / nv;
      const Vec3 a = P(u0, v0), b = P(u1, v0), c = P(u1, v1), d = P(u0, v1); t.p.insert(t.p.end(), {a, b, c, a, c, d}); }
    Dr.tris.push_back(std::move(t));
    TopoDraw::Lines e; e.c = QColor(0xff, 0x8c, 0xc8); e.w = 3; Vec3 pr;
    for (int i = 0; i <= nu * 2; i++) { const Vec3 q = P(double(i) / (nu * 2), vC); if (i) { e.p.push_back(pr); e.p.push_back(q); } pr = q; }
    Dr.lines.push_back(std::move(e));
  }
  // the locks the mask makes: their edges (what Convert will make)
  if (!hg_.previewOk && !hg_.painting) { hg_.preview = hguide::locks(*g, D); hg_.previewOk = true; }
  { TopoDraw::Lines w; w.c = QColor(0xff, 0xd8, 0x50); w.w = 2;
    for (const auto& L : hg_.preview) for (const auto* E : {&L.L, &L.R}) for (size_t k = 0; k + 1 < E->size(); k++) { w.p.push_back((*E)[k]); w.p.push_back((*E)[k + 1]); }
    for (const auto& L : hg_.preview) if (!L.L.empty() && !L.R.empty()) { w.p.push_back(L.L.front()); w.p.push_back(L.R.front()); }   // (the root's edge)
    if (!w.p.empty()) Dr.lines.push_back(std::move(w)); }
  // (the thickness Convert will give: the extruded side's edges in cyan — the direction and the distance — and a few strokes
  // from the edges to it; narrowing over the tip's share and at the root as set)
  if (std::abs(hgThick) > 1e-6) {
    TopoDraw::Lines w; w.c = QColor(0x50, 0xd8, 0xf0); w.w = 1.6f;
    for (const auto& L : hg_.preview) {
      const size_t n = std::min(L.L.size(), L.R.size()); if (n < 2) continue;
      double wid = 0; for (size_t k = 0; k < n; k++) wid += L.L[k].distanceTo(L.R[k]); wid /= double(n);
      auto off = [&](const std::vector<Vec3>& E, const std::vector<hguide::UV>& uv, size_t k) {
        Vec3 nn; D.at(uv[k][0], uv[k][1], &nn); const double t = double(k) / double(n - 1);
        double f = 1; if (hgTipTaper > 1e-6 && t > 1 - hgTipTaper) f = std::clamp((1 - t) / hgTipTaper, 0.0, 1.0); f *= 1 - std::clamp(hgRootTaper, 0.0, 1.0) * (1 - std::min(1.0, t * 4));
        return E[k] + nn * (hgThick * wid * f); };
      for (const auto* side : {&L.L, &L.R}) { const auto& uv = side == &L.L ? L.uvL : L.uvR; Vec3 pr;
        for (size_t k = 0; k < n && k < uv.size(); k++) { const Vec3 q = off(*side, uv, k); if (k) { w.p.push_back(pr); w.p.push_back(q); } pr = q;
          if (k % std::max<size_t>(1, n / 4) == 0) { w.p.push_back((*side)[k]); w.p.push_back(q); } } }
    }
    if (!w.p.empty()) Dr.lines.push_back(std::move(w));
  }
  // Shape: Soft's reach round the point under the pointer (or the dragged one) — a circle on the panel where a neighbour still
  // follows by about a seventh (twice Soft, in grid cells), the points tinted from green to yellow by how much they follow
  // (the author, 05.12: "show the radius as a circle")
  const int ci = hg_.dragI >= 0 ? hg_.dragI : hg_.hovI, cj = hg_.dragI >= 0 ? hg_.dragJ : hg_.hovJ;
  const bool reach = hgMode == "shape" && ci >= 0 && cj >= 0 && ci < g->cols() && cj < g->rows();
  std::vector<double> wt(size_t(g->cols()) * size_t(g->rows()), 0.0);
  if (reach) {
    const int C = g->cols(), R = g->rows(); auto edge = [&](int a, int b) { return a == 0 || a == C - 1 || b == 0 || b == R - 1; };
    auto add = [&](int pi, int pj) { const bool fromEdge = edge(pi, pj);   // (as hguide::dragPoint: an inner point leaves the outline where it is)
      for (int b = 0; b < R; b++) for (int a = 0; a < C; a++) { if (!(a == pi && b == pj) && !fromEdge && edge(a, b)) continue;
        const double r2 = double((a - pi) * (a - pi) + (b - pj) * (b - pj)); const double w = a == pi && b == pj ? 1 : hgSoft > 0.01 ? std::exp(-r2 / (2 * hgSoft * hgSoft)) : 0;
        double& x = wt[size_t(b) * size_t(C) + size_t(a)]; x = std::max(x, w); } };
    add(ci, cj); const bool sym = hgSym && g->symmetric(); if (sym && C - 1 - ci != ci) add(C - 1 - ci, cj);
    if (hgSoft > 0.01) {
      TopoDraw::Lines w; w.c = QColor(0xff, 0xe0, 0x40); w.w = 2.f; w.xray = 0.6f;
      for (int side = 0; side < (sym && C - 1 - ci != ci ? 2 : 1); side++) {
        const double oi = side ? C - 1 - ci : ci, rr = 2 * hgSoft; bool had = false; Vec3 pr;
        for (int s = 0; s <= 64; s++) { const double an = s * 2 * 3.14159265358979 / 64, gi = oi + rr * std::cos(an), gj = cj + rr * std::sin(an);
          if (gi < 0 || gi > C - 1 || gj < 0 || gj > R - 1) { had = false; continue; }   // (off the panel: the line broken there)
          Vec3 n; Vec3 p = hguide::at(*g, gi / (C - 1), gj / (R - 1), &n); p = p + n * (g->H * 0.003);
          if (had) { w.p.push_back(pr); w.p.push_back(p); } pr = p; had = true; }
      }
      if (!w.p.empty()) Dr.lines.push_back(std::move(w));
    }
  }
  // the points: green (bigger in Shape); the dragged one yellow, those that follow it between
  { TopoDraw::Pts pt; pt.size = hgMode == "shape" ? 10 : 6; pt.xray = hgMode == "shape";
    const QColor G(0x3c, 0xe0, 0x64), Y(0xff, 0xe0, 0x40);
    for (int j = 0; j < g->rows(); j++) for (int i = 0; i < g->cols(); i++) { pt.p.push_back(g->ctrl(i, j));
      const double t = reach ? std::clamp(wt[size_t(j) * size_t(g->cols()) + size_t(i)], 0.0, 1.0) : (i == hg_.dragI && j == hg_.dragJ ? 1.0 : 0.0);
      pt.c.push_back(QColor::fromRgbF(G.redF() + (Y.redF() - G.redF()) * t, G.greenF() + (Y.greenF() - G.greenF()) * t, G.blueF() + (Y.blueF() - G.blueF()) * t)); }
    Dr.pts.push_back(std::move(pt)); }
  // the marker's circle on the surface
  if (hgMode != "shape" && hg_.hover) {
    const auto M = hguide::metric(D, (*hg_.hover)[0], (*hg_.hover)[1]); const double r = hgBrush * worldPerPixelAt(hg_.hoverP);
    const double ru = r / std::max(1e-9, M[0]), rv = r / std::max(1e-9, M[1]);
    TopoDraw::Lines w; w.c = hgMode == "eraser" ? QColor(90, 90, 90) : hguide::colourOf(hgColour).lighter(120); w.w = 2.f; w.xray = 0.6f; Vec3 pr;
    for (int s = 0; s <= 40; s++) { const double a = s * 2 * 3.14159265358979 / 40; Vec3 n; Vec3 p = D.at((*hg_.hover)[0] + ru * std::cos(a), (*hg_.hover)[1] + rv * std::sin(a), &n); p = p + n * (g->H * 0.002);
      if (s) { w.p.push_back(pr); w.p.push_back(p); } pr = p; }
    Dr.lines.push_back(std::move(w));
  }
}

}  // namespace hm

namespace hm {
// (check runs: the tool driven through its own mouse handlers — the points given on the guide, not on the screen)
QString Viewport::hgTest(const QStringList& w) {
  const QString c = w.value(0);
  auto ev = [&](QEvent::Type t, const QPointF& p, Qt::MouseButton b, Qt::KeyboardModifiers mods) { return QMouseEvent(t, p, p, b, t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(b), mods); };
  if (c == "new") { hgNew(w.value(1, "bangs")); return QString("guide %1").arg(hgActive()); }
  if (c == "mode") { hgMode = w.value(1); emit brushChanged(); return hgMode; }
  if (c == "brush") { hgBrush = w.value(1).toDouble(); return QString::number(hgBrush); }
  if (c == "colour") { hgColour = w.value(1) == "free" ? hgFreeColour() : w.value(1).toInt(); emit brushChanged(); return QString::number(hgColour); }
  if (c == "neweach") { hgNewEach = w.value(1) != "0"; return QString::number(hgNewEach); }
  if (c == "sym") { hgSym = w.value(1) != "0"; return QString::number(hgSym); }
  if (c == "mask") { hgMask(w.value(1)); return w.value(1); }
  if (c == "pick") { hgPick(w.value(1).toInt()); return QString("guide %1").arg(hgActive()); }
  if (c == "delete") { hgDeletePanel(w.value(1, QString::number(hgActive())).toInt()); QStringList o; for (auto& [id, it] : scene_->items) if (hguide::isGuideGroup(*scene_, id)) o << QString::number(id); return "panels: " + o.join(','); }
  if (c == "layer") { hgLayer(w.value(1), w.value(2, "-1").toInt(), w.value(3)); hguide::Guide* gg = hgGuide(); QStringList o; if (gg) for (int i = 0; i < int(gg->layers.size()); i++) o << QString("%1%2%3%4").arg(i == gg->active ? "*" : "").arg(gg->layers[size_t(i)].name).arg(gg->layers[size_t(i)].visible ? "" : "(hidden)").arg(gg->layers[size_t(i)].ignoreCrown ? "(ignores crown)" : ""); return o.join(", "); }
  if (c == "thick") { hgThick = w.value(1).toDouble(); if (w.size() > 2) hgTipTaper = w[2].toDouble(); if (w.size() > 3) hgRootTaper = w[3].toDouble(); return QString::number(hgThick); }
  if (c == "crown") { hgSetCrown(w.value(1).toDouble(), true); return QString::number(hgGuide() ? hgGuide()->crown : -1); }
  if (c == "convert") { hgConvert(); QString o = QString("made %1").arg(hgGuide() ? int(hgGuide()->made.size()) : -1);
    for (auto& [id, it] : scene_->items) if (it.type == ItemType::Crown) if (const Item* lw = scene_->item(it.raw.value("low").toInt(-1))) o += QString(" | %1: lower connector %2 anchors").arg(it.name).arg(lw->anchors.size());
    return o; }
  hguide::Guide* g = hgGuide(); if (!g || !hg_.D) return "no guide";
  Projector P = projector();
  auto scr = [&](double u, double v) { ScreenPt s = P.toScreen(hg_.D->at(u, v)); return QPointF(s.x, s.y); };
  if (c == "stroke" && w.size() >= 5) {
    const double u0 = w[1].toDouble(), v0 = w[2].toDouble(), u1 = w[3].toDouble(), v1 = w[4].toDouble(); const auto mods = w.value(5) == "ctrl" ? Qt::ControlModifier : Qt::NoModifier;
    auto e0 = ev(QEvent::MouseButtonPress, scr(u0, v0), Qt::LeftButton, mods); hgPress(&e0);
    for (int k = 1; k <= 40; k++) { const double t = k / 40.0; hgMove(scr(u0 + (u1 - u0) * t, v0 + (v1 - v0) * t)); }
    drag_ = Drag::None; hgRelease();
    return QString("stroke from (%1, %2) to (%3, %4)").arg(scr(u0, v0).x()).arg(scr(u0, v0).y()).arg(scr(u1, v1).x()).arg(scr(u1, v1).y());
  }
  if (c == "drag" && w.size() >= 5) {
    const int i = w[1].toInt(), j = w[2].toInt(); ScreenPt s = P.toScreen(g->ctrl(i, j)); const QPointF a(s.x, s.y), b = a + QPointF(w[3].toDouble(), w[4].toDouble());
    const QString was = hgMode; hgMode = "shape"; auto e0 = ev(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::NoModifier); hgPress(&e0);
    for (int k = 1; k <= 10; k++) hgMove(a + (b - a) * (k / 10.0)); drag_ = Drag::None; hgRelease(); hgMode = was;
    return QString("point %1,%2 dragged").arg(i).arg(j);
  }
  if (c == "fill" && w.size() >= 3) { const QString was = hgMode; hgMode = "marker"; auto e0 = ev(QEvent::MouseButtonPress, scr(w[1].toDouble(), w[2].toDouble()), Qt::RightButton, Qt::NoModifier); hgPress(&e0); hgMode = was;
    long px = 0; for (auto& r : hguide::runs(hgGuide()->M())) for (auto& x : r) px += x[1] - x[0] + 1; return QString("filled: painted pixels now %1").arg(px); }
  if (c == "pts" && w.size() >= 2) { const int j = w[1].toInt(); QStringList o; for (int i = 0; i < g->cols(); i++) { const Vec3 p = g->ctrl(i, j); o << QString("%1:%2,%3,%4").arg(i).arg(p.x, 0, 'f', 4).arg(p.y, 0, 'f', 4).arg(p.z, 0, 'f', 4); } return o.join(' '); }
  if (c == "hover" && w.size() >= 3) { hgHover(scr(w[1].toDouble(), w[2].toDouble())); return "hover"; }
  if (c == "info") {
    long white = 0; for (auto& r : hguide::runs(g->M())) for (auto& x : r) white += x[1] - x[0] + 1;
    const auto L = hguide::locks(*g, *hg_.D);
    QStringList ls; for (auto& k : L) ls << QString("c%3:%1+%2pts").arg(k.L.size()).arg(k.R.size()).arg(k.colour);
    QStringList ht; for (auto& [id, it] : scene_->items) if (coll::isShape(it)) { Box3 b = it.poly->bounds(); ht << QString("%1(%2v y%3..%4 vis%5)").arg(it.name).arg(it.poly->pos.size()).arg(b.min.y).arg(b.max.y).arg(scene_->isVisible(it)); }
    if (w.value(1) == "heads") return ht.join(", ");
    Box3 gb; for (int j = 0; j < g->rows(); j++) for (int i = 0; i < g->cols(); i++) gb.expand(g->ctrl(i, j));
    const Box3 hb = headBox(*scene_, headHitFn());
    return QString("H %10 head [%11 %12 %13 .. %14 %15 %16] guide box [%17 %18 %19 .. %20 %21 %22] ").arg(g->H).arg(hb.min.x).arg(hb.min.y).arg(hb.min.z).arg(hb.max.x).arg(hb.max.y).arg(hb.max.z).arg(gb.min.x).arg(gb.min.y).arg(gb.min.z).arg(gb.max.x).arg(gb.max.y).arg(gb.max.z)
         + QString("guide %1 %2x%3 mask %4x%5 white %6 locks %7 [%8] made %9").arg(hg_.loaded).arg(g->cols()).arg(g->rows()).arg(g->M().width()).arg(g->M().height()).arg(white).arg(L.size()).arg(ls.join(' ')).arg(g->made.size());
  }
  return "?";
}
}  // namespace hm
