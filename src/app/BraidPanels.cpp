// ⌇ The Braid tool's window (Create braid on the selected curves; the selected braid's settings) and a braid's settings
// in the properties panel: the weave, the shape along it (start / middle / end), the stylization, the ends (separate /
// shared / point), each strand's cross-section (the profile editor), the cocoon, the mesh, Convert to locks.
#include "app/BraidPanels.h"
#include "app/GraphBlock.h"
#include "app/PaintPanels.h"
#include "app/ModPanels.h"
#include "app/ToolPanels.h"
#include "scene/Braid.h"
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QMenu>
#include <QMessageBox>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QToolButton>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <tuple>
#include <QVBoxLayout>
#include <cmath>
#include <functional>
#include <memory>

namespace hm {

namespace {
QLabel* h4(const QString& t) { auto* l = new QLabel(t); l->setProperty("h4", true); l->setWordWrap(true); l->setStyleSheet("margin-top:4px"); return l; }
QLabel* muted(const QString& t) { auto* l = new QLabel(t); l->setProperty("mut", true); l->setWordWrap(true); return l; }
QPushButton* button(const QString& t, const QString& tip = {}, bool primary = false) {
  auto* b = new QPushButton(t); b->setToolTip(tip); b->setFocusPolicy(Qt::NoFocus); if (primary) b->setProperty("primary", true); return b;
}
QString pct(double v) { return QString("%1%").arg(int(std::lround(v * 100))); }
QString whole(double v) { return QString::number(int(std::lround(v))); }
QString deg(double v) { return QString("%1°").arg(int(std::lround(v))); }
QString times(double v) { return QString("×%1").arg(v, 0, 'f', 2); }
QString fmtLen(double v) { if (v == 0) return "0"; const int e = int(std::floor(std::log10(std::abs(v)))); return QString::number(v, 'f', std::clamp(2 - e, 0, 6)); }
QJsonObject P(const Item& it) { return it.raw.value("p").toObject(); }
void setP(Scene& sc, int id, const QString& k, const QJsonValue& v) { Item* it = sc.item(id); if (!it) return; QJsonObject p = it->raw.value("p").toObject(); p.insert(k, v); it->raw.insert("p", p); }
// (a setting let go: one undo step, the ends' connectors brought in line with it)
void commitBraid(Viewport* vp, int id) { const Vec3 cen = vp->camera().sceneCenter; vp->runEdit([id, cen](Scene& s, Selection&, const CurveCache& cc) { braid::updateConnectors(s, cc, id, cen); return QString(); }, true); vp->liveTubes(); }
int curStrand = 0;                                        // (the strand whose profile is being edited)
QString curWovenGraph = "g_w";                            // (which of the woven braid's graphs the Graphs block shows)

// a braid's settings onto another (the author, 28.11: "copy the braid's settings onto a curve"): all of them but its own centre
// (each braid keeps the side it faces); the brushed / edited segments' shapes stay its own
void copyBraidP(Scene& s, int from, int to) {
  const Item* f = s.item(from); Item* t = s.item(to); if (!f || !t || from == to) return;
  QJsonObject p = f->raw.value("p").toObject(); const QJsonObject own = t->raw.value("p").toObject();
  if (own.contains("cen")) p.insert("cen", own.value("cen")); else p.remove("cen");
  t->raw.insert("p", p); }
QString braidLabel(const Scene& sc, int bid) { const Item* b = sc.item(bid); if (!b) return {}; const Item* g = b->parent >= 0 ? sc.item(b->parent) : nullptr; return g && g->raw.value("braidGroup").toBool() ? g->name : b->name; }

// ---------- the segments' shape presets (the author, 28.11): cards with a preview, kept by the program for any project in
// Documents/HairHarpy Presets/braid_segments.json — [{"name", "shape"}]; the first card the standard shape, the last a grey
// "+" saving the first picked segment's shape. A click — onto the picked segments; RMB — rename / onto the picked / onto
// every segment / delete
QString shapePresetFile() { return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/HairHarpy Presets/braid_segments.json"; }
QJsonArray loadShapePresets() { QFile f(shapePresetFile()); if (!f.open(QIODevice::ReadOnly)) return {}; return QJsonDocument::fromJson(f.readAll()).array(); }
bool saveShapePresets(const QJsonArray& a) {
  QDir().mkpath(QFileInfo(shapePresetFile()).absolutePath()); QSaveFile f(shapePresetFile());
  if (!f.open(QIODevice::WriteOnly)) return false; f.write(QJsonDocument(a).toJson(QJsonDocument::Indented)); return f.commit(); }
// the preview: the segment seen from its front (orthographic), its polygons back to front, lit by how much they face the eye
QPixmap shapePreview(const PolyMesh& M, bool fromBack, QSize sz) {
  QPixmap pm(sz); pm.fill(Qt::transparent); if (M.pos.empty()) return pm;
  QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing);
  const double dz = fromBack ? -1 : 1; double x0 = 1e300, x1 = -1e300, y0 = 1e300, y1 = -1e300;
  for (auto& p : M.pos) { x0 = std::min(x0, p.x * dz); x1 = std::max(x1, p.x * dz); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
  const double pad = 6, s = std::min((sz.width() - 2 * pad) / std::max(x1 - x0, 1e-9), (sz.height() - 2 * pad) / std::max(y1 - y0, 1e-9));
  const double ox = (sz.width() - (x1 - x0) * s) / 2, oy = (sz.height() - (y1 - y0) * s) / 2;
  auto P = [&](const Vec3& p) { return QPointF(ox + (p.x * dz - x0) * s, sz.height() - (oy + (p.y - y0) * s)); };
  std::vector<std::pair<double, int>> order;
  for (int f = 0; f < M.faceCount(); f++) { double z = 0; const int a = M.faceStart[size_t(f)], e = M.faceStart[size_t(f) + 1]; for (int k = a; k < e; k++) z += M.pos[size_t(M.faceVerts[size_t(k)])].z * dz; order.push_back({z / std::max(1, e - a), f}); }
  std::sort(order.begin(), order.end());
  for (auto& [z, f] : order) {
    const int a = M.faceStart[size_t(f)], e = M.faceStart[size_t(f) + 1]; QPolygonF poly; Vec3 n;
    for (int k = a; k < e; k++) { const Vec3& p = M.pos[size_t(M.faceVerts[size_t(k)])], &q = M.pos[size_t(M.faceVerts[size_t(k + 1 < e ? k + 1 : a)])]; n += p.cross(q); poly << P(p); }
    const double lit = 0.35 + 0.65 * std::abs(n.normalized().z);
    g.setBrush(QColor(int(155 * lit), int(123 * lit), int(214 * lit))); g.setPen(QPen(QColor(40, 32, 56), 0.6)); g.drawPolygon(poly); }
  return pm;
}
// (a preset's actions — the card's menu and the checks share them)
bool renameShapePreset(int index, const QString& name) { QJsonArray l = loadShapePresets(); if (index < 0 || index >= l.size() || name.trimmed().isEmpty()) return false; QJsonObject o = l[index].toObject(); o.insert("name", name.trimmed()); l[index] = o; return saveShapePresets(l); }
bool deleteShapePreset(int index) { QJsonArray l = loadShapePresets(); if (index < 0 || index >= l.size()) return false; l.removeAt(index); return saveShapePresets(l); }
void applyShapePreset(Viewport* vp, int id, const QJsonObject& shape, const std::vector<int>& to) {
  const Vec3 cen = vp->camera().sceneCenter;
  vp->runEdit([id, shape, to, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = braid::segApplyShape(s, cc, id, shape, to, cen); braid::updateConnectors(s, cc, id, cen); return r; }, true); vp->liveTubes(); }
int likeBraid = -1;                                       // (the braid a new one takes its settings from: −1 — the defaults)

// a braid the selection means: a braid, its folder, its curve, one of its connectors
int braidOfSel(Viewport* vp, Scene* sc) { for (int id : vp->selection().items) if (const int b = braid::braidOfItem(*sc, id); b >= 0) return b; return -1; }

// ---------- own braid presets (the author, 29.11): made in the braid tool's Own preset tab from a selected mesh — a short
// braid, a polygroup per segment; kept in the library (braid::customTypesFile) ----------
void customTypeMenu(Viewport* vp, const QString& tid, const QPoint& at) {
  QMenu m; auto* rn = m.addAction(QObject::tr("Rename…")); auto* dl = m.addAction(QObject::tr("Delete from the presets"));
  QAction* got = m.exec(at); if (!got) return;
  QJsonArray lib = braid::loadCustomTypes(); int k = -1; for (int i = 0; i < lib.size(); i++) if (lib[i].toObject().value("id").toString() == tid) k = i;
  if (k < 0) { ui::toast(QObject::tr("This preset is only in this braid now — not in the presets")); return; }
  QJsonObject t = lib[k].toObject();
  if (got == rn) { bool ok = false; const QString nn = QInputDialog::getText(QApplication::activeWindow(), QObject::tr("Rename the preset"), QObject::tr("Name"), QLineEdit::Normal, t.value("name").toString(), &ok).trimmed();
    if (!ok || nn.isEmpty()) return; t.insert("name", nn); lib[k] = t; }
  else { if (QMessageBox::question(QApplication::activeWindow(), QObject::tr("Delete the preset"), QObject::tr("Delete \"%1\" from the presets? Braids already made of it keep their shape.").arg(t.value("name").toString())) != QMessageBox::Yes) return;
    lib.removeAt(k); }
  if (!braid::saveCustomTypes(lib)) ui::toast(QObject::tr("Could not write %1").arg(braid::customTypesFile()));
  emit vp->brushChanged();
}
void createCustomFromSel(Viewport* vp, Scene* sc) {
  int mesh = -1, n = 0; for (int id : vp->selection().items) if (const Item* it = sc->item(id); it && (it->type == ItemType::Mesh || it->type == ItemType::IMesh)) { mesh = id; n++; }
  if (n != 1) { QMessageBox::information(QApplication::activeWindow(), QObject::tr("Own braid preset"), n ? QObject::tr("Select one mesh — %1 are selected").arg(n) : QObject::tr("Select the mesh of the short braid first")); return; }
  bool ok = false; const QString name = QInputDialog::getText(QApplication::activeWindow(), QObject::tr("Own braid preset"), QObject::tr("The preset's name"), QLineEdit::Normal, sc->item(mesh)->name, &ok).trimmed();
  if (!ok || name.isEmpty()) return;
  const braid::CustomBake B = braid::bakeCustomType(*sc, mesh, name);
  if (!B.error.isEmpty()) { QMessageBox::warning(QApplication::activeWindow(), QObject::tr("Own braid preset"), B.error); return; }
  QJsonArray lib = braid::loadCustomTypes(); int same = -1; for (int i = 0; i < lib.size(); i++) if (lib[i].toObject().value("name").toString() == name) same = i;
  if (same >= 0) { if (QMessageBox::question(QApplication::activeWindow(), QObject::tr("Own braid preset"), QObject::tr("A preset named \"%1\" is there already. Replace it? Braids already made of it keep their shape.").arg(name)) != QMessageBox::Yes) return; lib[same] = B.type; }
  else lib.append(B.type);
  if (!braid::saveCustomTypes(lib)) { QMessageBox::warning(QApplication::activeWindow(), QObject::tr("Own braid preset"), QObject::tr("Could not write %1").arg(braid::customTypesFile())); return; }
  QMessageBox::information(QApplication::activeWindow(), QObject::tr("Own braid preset"), QObject::tr("\"%1\" saved — %2.\n\nIt is among the braid's presets now (beside Classic · Scales · Bubble · Rope), in every project.").arg(name, B.report));
  emit vp->brushChanged();
}
// the tab: how to make one, the button, the presets kept
void ownPresetTab(QVBoxLayout* v, Viewport* vp, Scene* sc) {
  v->addWidget(h4(QObject::tr("Own braid preset")));
  // (the instruction shown in the tab itself — the author asked it to open with the tab; a plain label: the tool window
  // moves the long muted ones under its "?")
  { auto* ins = new QLabel(QObject::tr("1. Model a short straight braid: 6 single segments (each next one the previous mirrored) or 3 paired segments (each a pair, repeated by a move).\n"
                                       "2. Give each segment a polygroup of its own.\n"
                                       "3. Weld the seams: the segments' edges must meet point for point.\n"
                                       "4. Select the mesh and press the button below, name the preset.\n\n"
                                       "The preset comes beside Classic · Scales · Bubble · Rope in every project. Its connectors and its density are its mesh's own."));
    ins->setWordWrap(true); ins->setStyleSheet("color:#a8a8a8"); v->addWidget(ins); }
  int n = 0; for (int id : vp->selection().items) if (const Item* it = sc->item(id); it && (it->type == ItemType::Mesh || it->type == ItemType::IMesh)) n++;
  auto* mk = button(QObject::tr("Create preset from the selected mesh"), QObject::tr("The selected mesh — a short braid, a polygroup per segment — becomes a braid preset"), true);
  mk->setEnabled(n == 1); QObject::connect(mk, &QPushButton::clicked, vp, [vp, sc] { createCustomFromSel(vp, sc); }); v->addWidget(mk);
  if (n != 1) v->addWidget(muted(n ? QObject::tr("Select one mesh — %1 are selected").arg(n) : QObject::tr("Select the mesh of the short braid")));
  const QJsonArray lib = braid::loadCustomTypes();
  if (!lib.isEmpty()) { v->addWidget(h4(QObject::tr("Your presets")));
    for (const QJsonValue& x : lib) { const QJsonObject t = x.toObject(); const QString tid = t.value("id").toString();
      auto* row = new QWidget; auto* h = new QHBoxLayout(row); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(3);
      auto* nm = new QLabel(t.value("name").toString()); nm->setToolTip(QObject::tr("%1 polygons a segment").arg(t.value("polys").toInt())); h->addWidget(nm, 1);
      auto* ed = button(QObject::tr("Rename / delete…")); QObject::connect(ed, &QPushButton::clicked, vp, [vp, ed, tid] { customTypeMenu(vp, tid, ed->mapToGlobal(QPoint(0, ed->height()))); }); h->addWidget(ed);
      v->addWidget(row); } }
}
}  // namespace

void segProps(QVBoxLayout* v, Viewport* vp, Scene* sc, int id, const std::function<SliderRow*(QVBoxLayout*, const QString&, double, double, double, const QString&, double, std::function<QString(double)>, const QString&, bool, double)>& slider,
              const std::function<void(QVBoxLayout*, std::vector<std::pair<QString, QString>>, const QString&, const QString&, const QString&)>& choices,
              const std::function<void(QVBoxLayout*, const QString&, bool, const QString&, const QString&)>& check);

void braidProps(QVBoxLayout* v, Viewport* vp, Scene* sc, int id) {
  Item* it = sc->item(id); if (!it) return; const int src = it->raw.value("src").toInt(-1); const Item* c = sc->item(src);
  const braid::Params p = braid::paramsOf(*it);
  if (it->raw.value("connVer").toInt() != 3) QTimer::singleShot(0, vp, [vp, id] { commitBraid(vp, id); });   // (a braid of an earlier version: its connectors made as the end kinds want them now)
  auto live = [vp] { vp->liveTubes(); };
  auto slider = [vp, sc, id, live](QVBoxLayout* box, const QString& label, double lo, double hi, double step, const QString& key, double val, std::function<QString(double)> fmt, const QString& tip = {}, bool rebuild = false, double reset = -1e300) {
    auto* r = new SliderRow(label, lo, hi, step, val, fmt); if (!tip.isEmpty()) r->setTip(tip); if (reset > -1e299) r->setReset(reset);
    QObject::connect(r, &SliderRow::changed, vp, [sc, id, key, live](double x) { setP(*sc, id, key, x); live(); });
    QObject::connect(r, &SliderRow::released, vp, [vp, id, rebuild](double) { commitBraid(vp, id); if (rebuild) emit vp->brushChanged(); });
    box->addWidget(r); return r; };
  auto choices = [vp, sc, id, live](QVBoxLayout* box, std::vector<std::pair<QString, QString>> items, const QString& cur, const QString& key, const QString& tip = {}) {
    auto* w = new QWidget; auto* g = new QGridLayout(w); g->setContentsMargins(0, 0, 0, 0); g->setSpacing(3); int i = 0; const int cols = items.size() > 3 ? 4 : int(items.size());
    for (auto& [k, label] : items) { auto* b = button(label, tip); b->setCheckable(true); b->setChecked(k == cur); const QString kk = k;
      QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, key, kk, live] { setP(*sc, id, key, kk); live(); commitBraid(vp, id); emit vp->brushChanged(); }); g->addWidget(b, i / cols, i % cols); i++; }
    box->addWidget(w); };
  auto check = [vp, sc, id, live](QVBoxLayout* box, const QString& label, bool on, const QString& key, const QString& tip) {
    auto* cb = new QCheckBox(label); cb->setChecked(on); cb->setToolTip(tip);
    QObject::connect(cb, &QCheckBox::toggled, vp, [vp, sc, id, key, live](bool x) { setP(*sc, id, key, x); live(); commitBraid(vp, id); emit vp->brushChanged(); }); box->addWidget(cb); };

  // the mode: strands woven as tubes, or segments (a fake braid of lobes round a core)
  { auto* w = new QWidget; auto* g = new QHBoxLayout(w); g->setContentsMargins(0, 0, 0, 2); g->setSpacing(3); const bool segNow = braid::segMode(*it);
    for (auto [k, label, tip] : {std::tuple<QString, QString, QString>{"weave", QObject::tr("Woven"), QObject::tr("Strands woven along the curve as separate tubes")},
                                 {"segments", QObject::tr("Segments"), QObject::tr("A fake braid of segments in a herringbone — each segment a surface of its own")}}) {
      auto* b = button(label, tip); b->setCheckable(true); b->setChecked((k == "segments") == segNow);
      QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, k = k] { Item* x = sc->item(id); if (!x) return; QJsonObject q = x->raw.value("p").toObject(); q.insert("mode", k);
        if (k == "segments" && !q.contains("pairs")) { double L = 0; auto ci = vp->hair().curves.find(x->raw.value("src").toInt(-1));
          if (ci != vp->hair().curves.end()) for (size_t i = 1; i < ci->second.p.size(); i++) L += ci->second.p[i].distanceTo(ci->second.p[i - 1]);
          const double W = q.value("width").toDouble(0) > 0 ? q.value("width").toDouble() : 0.1; const QJsonObject d = braid::segDefaults(L, W / 2); for (auto e = d.begin(); e != d.end(); ++e) q.insert(e.key(), e.value()); }
        x->raw.insert("p", q); vp->liveTubes(); commitBraid(vp, id); emit vp->brushChanged(); });
      g->addWidget(b, 1); }
    v->addWidget(w); }
  // ◯ closed into a ring (both kinds; the author, 28.11): the curve closed, the end stitched to the start, no connectors
  { auto* rg = new QCheckBox(QObject::tr("Closed ring")); rg->setChecked(braid::loopOf(*it));
    rg->setToolTip(QObject::tr("The braid's curve closed into a ring: its start and end connectors go, the end is stitched to the start. Off — the curve open again, the connectors made anew"));
    QObject::connect(rg, &QCheckBox::toggled, vp, [vp, id](bool on) { const Vec3 cen = vp->camera().sceneCenter;
      vp->runEdit([id, on, cen](Scene& s, Selection&, const CurveCache& cc) { return braid::setLoop(s, cc, id, on, cen); }, true); commitBraid(vp, id); emit vp->brushChanged(); });
    v->addWidget(rg); }
  // ⇋ Mirror (05.12, both kinds): the braid the mirror image along its curve — the weave crosses the other way, as the other
  // braid of a symmetric pair; the ends' connectors carried over with it
  { auto* mr = new QCheckBox(QObject::tr("Mirror")); mr->setChecked(it->raw.value("p").toObject().value("mirror").toVariant().toBool());
    mr->setToolTip(QObject::tr("The braid mirrored along its curve: the weave crosses the other way, its turn goes the other way — as the other braid of a symmetric pair. A symmetric group's mirrored half has it switched over"));
    QObject::connect(mr, &QCheckBox::toggled, vp, [vp, id](bool on) { const Vec3 cen = vp->camera().sceneCenter;
      vp->runEdit([id, on, cen](Scene& s, Selection&, const CurveCache& cc) { setP(s, id, "mirror", on); braid::syncConnectors(s, cc, cen); return QString(); }, true);
      vp->liveTubes(); emit vp->brushChanged(); });
    v->addWidget(mr); }
  if (braid::segMode(*it)) { segProps(v, vp, sc, id, slider, choices, check); return; }
  v->addWidget(muted(QObject::tr("Strands woven along %1 as separate tubes — edit the curve, the braid follows.").arg(c ? c->name : QObject::tr("(deleted curve)"))));

  v->addWidget(h4(QObject::tr("Weave")));
  choices(v, {{"classic", QObject::tr("Classic")}, {"dutch", QObject::tr("Dutch")}, {"fishtail", QObject::tr("Fishtail")}, {"rope", QObject::tr("Rope")}}, p.pattern, "pattern",
          QObject::tr("Classic — the outer strand over to the middle; Dutch — under (the braid stands out); Fishtail — many thin strands, each over half of them; Rope — the strands twisted round each other"));
  slider(v, QObject::tr("Strands"), 2, 16, 1, "strands", p.strands, whole, QObject::tr("How many strands (Fishtail: 6 and more)"), true);
  slider(v, QObject::tr("Crossings"), 1, 120, 1, "cross", p.cross, whole, QObject::tr("How densely it is woven: crossings along the whole length (Rope: half-turns)"));
  const double wr = std::max(p.width, 1e-3);
  slider(v, QObject::tr("Width"), 0, wr * 4, wr / 400, "width", p.width, fmtLen, QObject::tr("Across the braid"));
  slider(v, QObject::tr("Depth"), 0, 3, 0.01, "depth", p.depth, pct, QObject::tr("How far the strands go over / under each other"));
  slider(v, QObject::tr("Strand size"), 0.2, 2.5, 0.01, "size", p.size, pct, QObject::tr("The strands' thickness"));
  slider(v, QObject::tr("Tightness"), 0, 1, 0.01, "tight", p.tight, pct, QObject::tr("0 — loose, the strands just touch; 1 — pressed into each other"));
  slider(v, QObject::tr("Rotation"), -180, 180, 1, "rot", p.rot, deg, QObject::tr("The braid turned round its curve (its flat side outwards from the head at 0°)"));

  // the shape along it: three settings at the start, middle and end, rounded between them
  v->addWidget(h4(QObject::tr("Shape along (start · middle · end)")));
  const QString at[3] = {QObject::tr("start"), QObject::tr("middle"), QObject::tr("end")};
  auto keys = [&](const QString& what, const char* key, const double* val, double lo, double hi, const QString& tip) {
    v->addWidget(muted(what));
    for (int k = 0; k < 3; k++) slider(v, QObject::tr("  at the %1").arg(at[k]), lo, hi, 0.01, QString("%1%2").arg(key).arg(k), val[k], times, tip, false, 1); };
  keys(QObject::tr("Width"), "w", p.wk, 0.1, 3, QObject::tr("How wide the braid is there (× its width) — double-click: ×1"));
  keys(QObject::tr("Density"), "d", p.dk, 0.2, 4, QObject::tr("How densely it is woven there: more — the crossings closer together (the count stays) — double-click: ×1"));
  keys(QObject::tr("Thickness"), "t", p.tk, 0.05, 3, QObject::tr("How thick the strands are there — double-click: ×1"));
  addGraphBlock(v, vp, sc, id, {gk(QObject::tr("Width"), "w"), gk(QObject::tr("Strand size"), "t"), gk(QObject::tr("Weave density"), "d"), gk(QObject::tr("Sharpen"), "sharp")}, curWovenGraph, [vp, id] { commitBraid(vp, id); });
  slider(v, QObject::tr("Rounding"), 0, 1, 0.01, "round", p.round, pct, QObject::tr("Between the start, middle and end: 0 — straight changes (a corner at the middle), 100% — rounded, smooth"));

  v->addWidget(h4(QObject::tr("Stylize")));
  slider(v, QObject::tr("Sharpen"), 0, 1, 0.01, "sharp", p.sharp, pct, QObject::tr("Each lobe sharpened into a triangle: thick where the strand comes out on top, tapering to a point where it goes under"));
  slider(v, QObject::tr("Squash"), 0, 1, 0.01, "squash", p.squash, pct, QObject::tr("Where the strands meet they are flattened against each other, as if pressing in"));

  if (!p.loop) {   // (a ring has no ends)
  v->addWidget(h4(QObject::tr("Ends")));
  const std::vector<std::pair<QString, QString>> ends{{"separate", QObject::tr("Separate")}, {"shared", QObject::tr("Shared")}, {"point", QObject::tr("Point")}};
  const QString endTip = QObject::tr("Separate — a connector round each tube's end (move it — the tube's end follows); Shared — all the tubes gathered into one, one connector round it; Point — no connector, the end comes to a point (rounded or sharp)");
  for (int e = 0; e < 2; e++) {
    const QString kind = e ? p.end1 : p.end0;
    v->addWidget(muted(e ? QObject::tr("End") : QObject::tr("Start")));
    choices(v, ends, kind, e ? "end1" : "end0", endTip);
    if (kind == "point") slider(v, QObject::tr("Tip rounding"), 0, 1, 0.01, e ? "tip1" : "tip0", e ? p.tip1 : p.tip0, pct, QObject::tr("0 — the tubes come to a sharp point, 100% — a round end"));
  }
  if (p.end0 != "separate" || p.end1 != "separate") slider(v, QObject::tr("Gathering"), 0.01, 0.4, 0.005, "conv", p.conv, pct, QObject::tr("The share of the length over which the strands come together (Shared, Point) — and how far a moved connector pulls the tube (Separate)"));
  if (p.end0 == "separate" || p.end1 == "separate") v->addWidget(muted(QObject::tr("Separate: a ring round each tube's end — move it (or its anchors), the tube's end goes with it and takes its shape; drag a lock curve's end onto it to attach the lock.")));
  if (p.end0 == "shared" || p.end1 == "shared") v->addWidget(muted(QObject::tr("Shared: one ring round the gathered tubes — reshape it, the end follows.")));
  { auto* rc = button(QObject::tr("Reset connectors"), QObject::tr("The connectors made anew on the ends' own outline, back in place (attached locks stay on them)"));
    QObject::connect(rc, &QPushButton::clicked, vp, [vp, id] { const Vec3 cen = vp->camera().sceneCenter;
      vp->runEdit([id, cen](Scene& s, Selection&, const CurveCache& cc) { braid::updateConnectors(s, cc, id, cen, true); return QString(); }, true); vp->liveTubes(); });
    v->addWidget(rc); }

  }
  // each strand's cross-section
  v->addWidget(h4(QObject::tr("Strands' cross-section")));
  const int N = std::clamp(p.strands, 2, 16); curStrand = std::clamp(curStrand, 0, N - 1);
  check(v, QObject::tr("One profile for every strand"), p.shared, "shared", QObject::tr("Off: each strand gets a profile of its own (pick it below)"));
  auto Pr = std::make_shared<std::vector<tube::Profile>>(braid::profilesOf(*it, N));
  auto write = [sc, id, Pr, live] { Item* b = sc->item(id); if (!b) return; QJsonArray a; const bool shared = P(*b).value("shared").toBool(true);
    if (shared) a.append(tube::profileJson((*Pr)[0])); else for (auto& x : *Pr) a.append(tube::profileJson(x)); b->raw.insert("profs", a); live(); };
  const int k = p.shared ? 0 : curStrand;
  if (!p.shared) {
    auto* w = new QWidget; auto* g = new QGridLayout(w); g->setContentsMargins(0, 0, 0, 0); g->setSpacing(3);
    for (int i = 0; i < N; i++) { auto* b = button(QString::number(i + 1), QObject::tr("Edit strand %1's profile").arg(i + 1)); b->setCheckable(true); b->setChecked(i == curStrand);
      QObject::connect(b, &QPushButton::clicked, vp, [vp, i] { curStrand = i; emit vp->brushChanged(); }); g->addWidget(b, i / 8, i % 8); }
    v->addWidget(w);
  }
  ProfileEditor::Opts o; o.glue = true;
  auto* ed = new ProfileEditor([Pr, k] { return &(*Pr)[size_t(k)]; }, [write] { write(); }, [vp, id] { commitBraid(vp, id); }, o);
  v->addWidget(ed);
  auto* presets = new QComboBox; presets->addItem(QObject::tr("Profile preset…"), QString());
  for (auto& q : tube::builtinProfiles()) presets->addItem(q.name, q.name);
  for (auto& q : tube::userProfiles()) presets->addItem(q.name, q.name);
  QObject::connect(presets, &QComboBox::activated, vp, [vp, id, presets, Pr, k, write](int) { auto q = tube::profileByName(presets->currentData().toString()); if (!q) return; (*Pr)[size_t(k)] = *q; write(); commitBraid(vp, id); emit vp->brushChanged(); });
  v->addWidget(presets);
  if (!p.shared) { auto* all = button(QObject::tr("This profile to every strand"));
    QObject::connect(all, &QPushButton::clicked, vp, [vp, id, Pr, k, write] { for (auto& x : *Pr) x = (*Pr)[size_t(k)]; write(); commitBraid(vp, id); emit vp->brushChanged(); }); v->addWidget(all); }
  v->addWidget(muted(QObject::tr("LMB — drag a point, RMB — add one, double click — delete. A point brought onto its neighbour glues to it: a hard edge along the strand (Ctrl + drag pulls them apart); pull a point inwards — a dent.")));

  // the cocoon: one round the braid (every tube's rings on its shared levels) or one round each tube (rings across itself)
  v->addWidget(h4(QObject::tr("Cocoon")));
  choices(v, {{"shared", QObject::tr("One shared")}, {"each", QObject::tr("One per tube")}}, p.cocoon, "cocoon",
          QObject::tr("One shared — a cocoon round the whole braid: every tube's rings lie on its levels, across the braid; One per tube — each tube in a cocoon of its own: its rings across the tube itself (even where it runs slanted)"));
  slider(v, QObject::tr("Rings / crossing"), 2, 40, 1, "prev", p.prev, whole, QObject::tr("How many rings each tube has per crossing"));

  // the mesh
  v->addWidget(h4(QObject::tr("Mesh")));
  { const PolyMesh M = braid::tubesMesh(*sc, vp->hair().curves, *it, vp->camera().sceneCenter);
    v->addWidget(muted(QObject::tr("%1 tubes — %2 polygons. A polygroup each; glued profile points — hard edges. Convert to geometry makes the braid a mesh of its own: not welded to the locks or to other braids.").arg(N).arg(M.faceCount()))); }
  check(v, QObject::tr("Close the cut ends"), p.caps, "caps", QObject::tr("An n-gon over each open end of a tube"));
  auto* mk = button(QObject::tr("Make separate tubes"), QObject::tr("This mesh into the scene now (an imported mesh beside the braid)"), true);
  QObject::connect(mk, &QPushButton::clicked, vp, [vp, id] { const Vec3 cen = vp->camera().sceneCenter; vp->runEdit([id, cen](Scene& s, Selection& sl, const CurveCache& cc) { return braid::makeMesh(s, cc, sl, id, cen); }, true); });
  v->addWidget(mk);

  // Convert to locks: each strand a curve with a Tube modifier (the usual pipeline from there)
  v->addWidget(h4(QObject::tr("Convert to locks")));
  v->addWidget(muted(QObject::tr("Each strand becomes a curve along its middle with a Tube modifier of its cross-section and thickness — set them up, then Convert as any lock. The braid is hidden.")));
  slider(v, QObject::tr("Anchors / crossing"), 1, 8, 1, "lockAnchors", p.lockAnchors, whole, QObject::tr("How many anchors each lock's curve gets per crossing"));
  slider(v, QObject::tr("Tube thickness"), 0.2, 2, 0.01, "lockR", p.lockR, times, QObject::tr("The modifiers' radius × the strands' thickness"), false, 1);
  check(v, QObject::tr("Point ends collapse"), p.lockTip, "lockTip", QObject::tr("A Point end: the modifier's tip collapses to a point"));
  auto* lk = button(QObject::tr("Convert to locks"), QObject::tr("Each strand a curve with a Tube modifier, in a group of its own"));
  QObject::connect(lk, &QPushButton::clicked, vp, [vp, id] { const Vec3 cen = vp->camera().sceneCenter; vp->runEdit([id, cen](Scene& s, Selection& sl, const CurveCache& cc) { return braid::toLocks(s, cc, sl, id, cen); }, true); });
  v->addWidget(lk);

  auto* scb = button(QObject::tr("Select curve")); QObject::connect(scb, &QPushButton::clicked, vp, [vp, src, c] { if (c) vp->setSelectedItems({src}); });
  auto* sel = button(QObject::tr("Select connectors"));
  QObject::connect(sel, &QPushButton::clicked, vp, [vp, sc, id] { std::vector<int> l; for (const QJsonValue& x : sc->item(id)->raw.value("conns").toArray()) if (sc->item(x.toInt())) l.push_back(x.toInt()); if (!l.empty()) vp->setSelectedItems(l); });
  auto* bar = new QWidget; auto* bl = new QHBoxLayout(bar); bl->setContentsMargins(0, 4, 0, 0); bl->setSpacing(4); bl->addWidget(scb); bl->addWidget(sel); v->addWidget(bar);
}

QString curGraph = "graph";                               // (which of the braid's graphs the graph block edits)

// ⌇ a braid of segments' settings (shown for its folder too): the segments, the radius and its graph, the shape, the
// density; the brushed shapes reset; the mesh
void segProps(QVBoxLayout* v, Viewport* vp, Scene* sc, int id, const std::function<SliderRow*(QVBoxLayout*, const QString&, double, double, double, const QString&, double, std::function<QString(double)>, const QString&, bool, double)>& slider,
              const std::function<void(QVBoxLayout*, std::vector<std::pair<QString, QString>>, const QString&, const QString&, const QString&)>&,
              const std::function<void(QVBoxLayout*, const QString&, bool, const QString&, const QString&)>&) {
  Item* it = sc->item(id); if (!it) return; const int src = it->raw.value("src").toInt(-1); const Item* c = sc->item(src);
  const braid::SegParams S = braid::segParamsOf(*it);
  auto sl = [&](const QString& label, double lo, double hi, double step, const QString& key, double val, std::function<QString(double)> fmt, const QString& tip, bool rebuild = false, double reset = -1e300) { return slider(v, label, lo, hi, step, key, val, fmt, tip, rebuild, reset); };
  auto* help = new QWidget; help->setFixedHeight(0); v->addWidget(help);
  addHelp(help, QObject::tr("Braid of segments: the curve with the braid modifier, in the braid's folder — select the folder (or the braid) for these settings. Each segment is a surface of its own; the two strands' segments are joined in a herringbone and share their edges, so they always have the same density."));
  addHelp(help, QObject::tr("Brush (M) with the braid or its folder selected: drag — the segments' points under the circle follow (a segment never comes off its neighbours); Shift — smooth; Ctrl — puff up; Ctrl+Alt — sink in. RMB on a segment — its menu: reset its shape."));
  addHelp(help, QObject::tr("Radius graph: the radius from the start (left) to the end (right), × Radius — drag a point, click the empty field for a new one, double-click or RMB deletes one; the presets below it."));
  addHelp(help, QObject::tr("The ends are the herringbone's own diamond-shaped open rings — the connectors. A lock's curve attaches only at their points (the braid's future vertices); on Convert the lock is stitched to the braid there. Connector points: All — every point of the ring; ½ — every second point, slid along the ring to even steps; ⅓ — the ring's four corners and every third point between them, nothing moved (the polygons beside the merged points become triangles)."));
  addHelp(help, QObject::tr("Presets: Classic — the herringbone exemplar (two strands mirrored, half a module apart); Scales — a segment of two identical parts, the second turned through the centre and moved one polygon (the video \"How to Model a Stylize Braid\"). The Stylized density rebuilds the master segment at another number of quads, keeping its shape. Bubble — a segment of two drops with a groove between them, each next segment the mirror of the one before; its density low, medium, high — three retopologies of the segment made by hand. Rope — one lobe of a twisted braid (a half shell), each next lobe the mirror of the one before, a third of its own length further; its density low, medium, high — three retopologies made by hand."));
  addHelp(help, QObject::tr("Fit to radius: each segment's length follows the radius where it is (the exemplar's own proportion), so where the braid narrows the segments get shorter and more of them instead of stretching; a wider braid gets fewer. At 100% the number of pairs comes from the length and the radius graph; at 0 — the Pairs setting, evenly along the curve."));

  addHelp(help, QObject::tr("Picking: Curve — a click on the braid in the viewport selects its curve (as at first); Segments — a click picks that segment (Shift — adds / takes off; the first picked is the one a shape is copied from). In the outliner's scheme of the braid both work: the line — the curve, the circles — the connectors, the leaves — the segments."));
  addHelp(help, QObject::tr("A picked segment: the Brush moves only it, fading to nothing at its rim (it never comes off its neighbours). Edit in the Topology room — it opens there as a mesh of its own, its rim pinned; Apply brings it back (the same polygons — its points' moves; polygons added or removed — the segment keeps that mesh). Copy onto every segment / onto the picked ones — its shape, mirrored for the other strand."));

  // the viewport's click: the curve or a segment (the folder's switch; the author, 28.11)
  { const Item* g = it->parent >= 0 ? sc->item(it->parent) : nullptr; const int gid = g ? g->id : -1; const bool segPick = g && g->raw.value("segPick").toBool();
    auto* w = new QWidget; auto* h = new QHBoxLayout(w); h->setContentsMargins(0, 2, 0, 2); h->setSpacing(3);
    auto* lb = new QLabel(QObject::tr("Click picks")); h->addWidget(lb);
    for (auto [on, label, tip] : {std::tuple<bool, QString, QString>{false, QObject::tr("Curve"), QObject::tr("A click on the braid in the viewport selects its curve")},
                                  {true, QObject::tr("Segments"), QObject::tr("A click on the braid in the viewport picks a segment (Shift — adds)")}}) {
      auto* b = button(label, tip); b->setCheckable(true); b->setChecked(segPick == on); b->setEnabled(gid >= 0);
      QObject::connect(b, &QPushButton::clicked, vp, [vp, gid, on = on] { vp->runEdit([gid, on](Scene& s, Selection&, const CurveCache&) { if (Item* x = s.item(gid)) x->raw.insert("segPick", on); return QString(); }, false); emit vp->brushChanged(); });
      h->addWidget(b, 1); }
    v->addWidget(w); }

  // the picked segments: their menu
  if (vp->segSel().braid == id && !vp->segSel().segs.empty()) {
    const auto segs = vp->segSel().segs; const int s0 = segs[0]; const Vec3 cen = vp->camera().sceneCenter;
    v->addWidget(h4(segs.size() == 1 ? QObject::tr("Segment %1 · strand %2").arg(s0 / 2 + 1).arg(s0 % 2 + 1) : QObject::tr("%1 segments picked · the first: %2 · strand %3").arg(segs.size()).arg(s0 / 2 + 1).arg(s0 % 2 + 1)));
    // (the shape presets: the standard first, the saved ones of this kind of segment, a grey "+" — the first picked segment's shape saved)
    if (auto SB = braid::buildSegments(*sc, vp->hair().curves, *it, cen)) {
      const int level = SB->level, pairs = SB->pairs; const bool back = S.preset == "stylized"; const QJsonArray all = loadShapePresets();
      auto* grid = new QWidget; auto* gl = new QGridLayout(grid); gl->setContentsMargins(0, 2, 0, 4); gl->setSpacing(4); int cell = 0;
      std::vector<int> every; for (int k = 0; k < 2 * pairs; k++) every.push_back(k);
      auto apply = [vp, id](const QJsonObject& shape, const std::vector<int>& to) { applyShapePreset(vp, id, shape, to); };
      auto card = [&](const QString& name, const QJsonObject& shape, int index) {   // (index: its place in the file; −1 — the standard)
        auto* b = new QToolButton; b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon); b->setFocusPolicy(Qt::NoFocus); b->setFixedSize(88, 108);
        b->setIcon(QIcon(shapePreview(braid::segShapeMesh(shape, level), back, QSize(72, 72)))); b->setIconSize(QSize(72, 72));
        b->setText(QFontMetrics(b->font()).elidedText(name, Qt::ElideRight, 80)); b->setContextMenuPolicy(Qt::CustomContextMenu);
        b->setToolTip(QObject::tr("%1 — a click puts it on the picked segments; RMB — its menu").arg(name));
        b->setStyleSheet("QToolButton{background:#26262b;border:1px solid #3a3a42;border-radius:6px;padding:2px;color:#d8d8de} QToolButton:hover{border:1px solid #8a7ad6}");
        QObject::connect(b, &QToolButton::clicked, vp, [apply, shape, segs] { apply(shape, segs); });
        QObject::connect(b, &QWidget::customContextMenuRequested, b, [b, vp, apply, shape, segs, every, index, name](const QPoint& at) {
          QMenu m; QAction* rn = index >= 0 ? m.addAction(QObject::tr("Rename…")) : nullptr;
          QAction* onPicked = m.addAction(QObject::tr("Apply to the picked segments (%1)").arg(segs.size())), *onAll = m.addAction(QObject::tr("Apply to every segment (%1)").arg(every.size()));
          QAction* del = nullptr; if (index >= 0) { m.addSeparator(); del = m.addAction(QObject::tr("Delete the preset")); }
          QAction* a = m.exec(b->mapToGlobal(at)); if (!a) return;
          if (a == onPicked) apply(shape, segs); else if (a == onAll) apply(shape, every);
          else if (a == rn) { bool ok = false; const QString t = QInputDialog::getText(b, QObject::tr("Rename the preset"), QObject::tr("Name:"), QLineEdit::Normal, name, &ok).trimmed();
            if (ok && !t.isEmpty()) { renameShapePreset(index, t); QTimer::singleShot(0, vp, [vp] { emit vp->brushChanged(); }); } }
          else if (a == del) { deleteShapePreset(index); QTimer::singleShot(0, vp, [vp] { emit vp->brushChanged(); }); } });
        gl->addWidget(b, cell / 3, cell % 3); cell++; };
      card(QObject::tr("Standard"), QJsonObject{}, -1);
      for (int k = 0; k < all.size(); k++) { const QJsonObject o = all[k].toObject(); const QJsonObject shape = o.value("shape").toObject(); if (braid::segShapeFits(shape, level)) card(o.value("name").toString(), shape, k); }
      { auto* add = new QToolButton; add->setText("+"); add->setFocusPolicy(Qt::NoFocus); add->setFixedSize(88, 108);
        add->setToolTip(QObject::tr("Save the first picked segment's shape (its brushed points and its own mesh) as a preset — kept by the program for any project"));
        add->setStyleSheet("QToolButton{background:#3a3a3f;border:1px dashed #6a6a72;border-radius:6px;color:#b8b8c0;font-size:30px} QToolButton:hover{border:1px solid #8a7ad6}");
        QObject::connect(add, &QToolButton::clicked, vp, [vp, sc, id, s0, cen] { const Item* bi = sc->item(id); if (!bi) return;
          const QJsonObject shape = braid::segShape(*sc, vp->hair().curves, *bi, s0, cen); if (shape.isEmpty()) return;
          QJsonArray l = loadShapePresets(); QStringList names; for (const QJsonValue& x : l) names << x.toObject().value("name").toString();
          QString nm; for (int n = 1; nm.isEmpty() || names.contains(nm); n++) nm = QObject::tr("Shape %1").arg(n);
          l.append(QJsonObject{{"name", nm}, {"shape", shape}});
          if (!saveShapePresets(l)) ui::toast(QObject::tr("The preset could not be saved: %1").arg(shapePresetFile())); else ui::toast(QObject::tr("Saved as «%1»").arg(nm));
          QTimer::singleShot(0, vp, [vp] { emit vp->brushChanged(); }); });
        gl->addWidget(add, cell / 3, cell % 3); }
      v->addWidget(grid); }
    { auto* ed = button(QObject::tr("Edit in the Topology room…"), QObject::tr("The first picked segment opens there as a mesh of its own, its rim pinned to its neighbours; Apply there brings it back"), true);
      QObject::connect(ed, &QPushButton::clicked, vp, [vp, id, s0] { vp->segEditOpen(id, s0); });
      v->addWidget(ed); }
    { auto* w = new QWidget; auto* h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(3);
      auto* rs = button(QObject::tr("↺ Reset shape"), QObject::tr("The picked segments' brushed offsets and their own meshes taken off"));
      QObject::connect(rs, &QPushButton::clicked, vp, [vp, id, segs, cen] { vp->runEdit([id, segs, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = braid::resetSegments(s, cc, id, segs, cen); braid::updateConnectors(s, cc, id, cen); return r; }, true); vp->liveTubes(); emit vp->brushChanged(); });
      h->addWidget(rs, 1);
      v->addWidget(w); }
    { auto* w = new QWidget; auto* h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(3);
      auto* ca = button(QObject::tr("Copy to all"), QObject::tr("The first picked segment's shape onto every segment of the braid (mirrored for the other strand)"));
      QObject::connect(ca, &QPushButton::clicked, vp, [vp, sc, id, s0, cen] { auto SB = braid::buildSegments(*sc, vp->hair().curves, *sc->item(id), cen); if (!SB) return; std::vector<int> to; for (int x = 0; x < 2 * SB->pairs; x++) if (x != s0) to.push_back(x);
        vp->runEdit([id, s0, to, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = braid::segCopyShape(s, cc, id, s0, to, cen); braid::updateConnectors(s, cc, id, cen); return r; }, true); vp->liveTubes(); emit vp->brushChanged(); });
      auto* cs = button(QObject::tr("Copy to picked"), QObject::tr("The first picked segment's shape onto the other picked ones (pick the source first, then Shift-pick the targets)"));
      cs->setEnabled(segs.size() > 1);
      QObject::connect(cs, &QPushButton::clicked, vp, [vp, id, segs, cen] { std::vector<int> to(segs.begin() + 1, segs.end());
        vp->runEdit([id, s0 = segs[0], to, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = braid::segCopyShape(s, cc, id, s0, to, cen); braid::updateConnectors(s, cc, id, cen); return r; }, true); vp->liveTubes(); emit vp->brushChanged(); });
      h->addWidget(ca, 1); h->addWidget(cs, 1); v->addWidget(w); }
    { auto* cl = button(QObject::tr("Let go of the segments"), QObject::tr("The braid stays selected"));
      QObject::connect(cl, &QPushButton::clicked, vp, [vp, id] { vp->setSegSel(id, {}); });
      v->addWidget(cl, 0, Qt::AlignLeft); }
  }

  // ⇢ another braid's settings onto this one (all but the side it faces; its brushed / edited segments stay)
  { std::vector<int> others; for (int bid : braid::braids(*sc)) if (bid != id) if (const Item* bi = sc->item(bid); bi && braid::segMode(*bi)) others.push_back(bid);
    if (!others.empty()) { auto* from = new QComboBox; from->setToolTip(QObject::tr("This braid takes all the settings of the braid chosen (but the side it faces; its brushed and edited segments stay)"));
      from->addItem(QObject::tr("Settings from…"), -1); for (int bid : others) from->addItem(braidLabel(*sc, bid), bid);
      QObject::connect(from, &QComboBox::activated, vp, [vp, id, from](int) { const int f = from->currentData().toInt(); if (f < 0) return; const Vec3 cen = vp->camera().sceneCenter;
        vp->runEdit([id, f, cen](Scene& s, Selection&, const CurveCache& cc) { copyBraidP(s, f, id); braid::updateConnectors(s, cc, id, cen); return QObject::tr("Settings of %1 taken").arg(braidLabel(s, f)); }, true);
        vp->liveTubes(); emit vp->brushChanged(); });
      v->addWidget(from); } }
  // the preset: Classic (the herringbone exemplar), Scales (the video "How to Model a Stylize Braid"), Bubble (drops), Rope (lobes) — the keys stay herring / stylized / drops / lobes (saved projects)
  { auto* w = new QWidget; auto* g = new QGridLayout(w); g->setContentsMargins(0, 2, 0, 2); g->setSpacing(3); int gi = 0;
    for (auto [k, label, tip] : {std::tuple<QString, QString, QString>{"herring", QObject::tr("Classic"), QObject::tr("Classic: a plain braid — two strands mirrored, half a module apart")},
                                 {"stylized", QObject::tr("Scales"), QObject::tr("Scales: flat plates laid over each other — a segment of two identical parts, the second turned through the centre and moved one polygon")},
                                 {"drops", QObject::tr("Bubble"), QObject::tr("Bubble: a segment of two drops with a groove between them, pointed at both ends; the next segment is its mirror")},
                                 {"lobes", QObject::tr("Rope"), QObject::tr("Rope: one lobe of a twisted braid, pointed at both ends; the next lobe is its mirror, overlapping it")}}) {
      auto* b = button(label, tip); b->setCheckable(true); b->setChecked(S.preset == k);
      QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, k = k] { setP(*sc, id, "preset", k);
        // (the preset's own Inflate: the herringbone is made to be puffed up; the stylized, the drops, the lobes are the
        // author's shapes as modelled — puffed along their normals the drops pressed into each other, the mesh crumpled, 28.11)
        setP(*sc, id, "inflate", k == "herring" ? 0.3 : 0.0);
        // (the drops, the lobes: the pairs set so a segment keeps its own proportion — the other presets' number would squash it)
        if (k == "drops" || k == "lobes") if (const Item* bi = sc->item(id)) if (auto SB = braid::buildSegments(*sc, vp->hair().curves, *bi, vp->camera().sceneCenter)) setP(*sc, id, "pairs", SB->autoPairs);
        vp->liveTubes(); commitBraid(vp, id); emit vp->brushChanged(); });
      g->addWidget(b, gi / 4, gi % 4); gi++; }
    // (the presets made of the author's own segments, shipped as own types: Leaf — braid 1's lobe, Beads — braid 2's half
    // bead; the same in every installation, no menu)
    const QString curId = S.preset == "custom" ? it->raw.value("p").toObject().value("cseg").toObject().value("id").toString() : QString();
    for (const QJsonValue& x : braid::builtinCustomTypes()) { const QJsonObject t = x.toObject(); const QString nm = t.value("name").toString();
      const QString tip = nm == "Leaf" ? QObject::tr("Leaf: leaf-shaped lobes laid in a herringbone; the next segment is its mirror")
                        : nm == "Beads" ? QObject::tr("Beads: round beads of two halves, one after another") : QString();
      auto* b = button(QObject::tr(nm.toUtf8().constData()), tip); b->setCheckable(true); b->setChecked(curId == t.value("id").toString());
      QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, t] { setP(*sc, id, "preset", "custom");
        if (Item* bi = sc->item(id)) { QJsonObject q = bi->raw.value("p").toObject(); q.insert("cseg", t); bi->raw.insert("p", q); }
        setP(*sc, id, "inflate", 0.0);
        if (const Item* bi = sc->item(id)) if (auto SB = braid::buildSegments(*sc, vp->hair().curves, *bi, vp->camera().sceneCenter)) setP(*sc, id, "pairs", SB->autoPairs);
        vp->liveTubes(); commitBraid(vp, id); emit vp->brushChanged(); });
      g->addWidget(b, gi / 4, gi % 4); gi++; }
    v->addWidget(w); }
  // the own types (the braid tool's Own preset tab makes them): the library's, and this braid's own if it is not there
  // any more; a click — this braid built of it (its template copied into the braid: the project opens anywhere); RMB —
  // rename / delete from the library
  { QJsonArray lib = braid::loadCustomTypes(); const QJsonObject own = it->raw.value("p").toObject().value("cseg").toObject(); const bool isCus = S.preset == "custom";
    if (isCus && !own.isEmpty() && !own.value("id").toString().startsWith("builtin-")) { bool there = false; for (const QJsonValue& x : lib) if (x.toObject().value("id") == own.value("id")) there = true; if (!there) lib.append(own); }
    if (!lib.isEmpty()) {
      auto* w = new QWidget; auto* g = new QGridLayout(w); g->setContentsMargins(0, 0, 0, 2); g->setSpacing(3); int i = 0;
      for (const QJsonValue& x : lib) { const QJsonObject t = x.toObject(); const QString tid = t.value("id").toString();
        auto* b = button(t.value("name").toString(), QObject::tr("Own preset: %1 polygons a segment. RMB — rename, delete").arg(t.value("polys").toInt()));
        b->setCheckable(true); b->setChecked(isCus && own.value("id").toString() == tid); b->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, t] { setP(*sc, id, "preset", "custom");
          if (Item* bi = sc->item(id)) { QJsonObject q = bi->raw.value("p").toObject(); q.insert("cseg", t); bi->raw.insert("p", q); }
          setP(*sc, id, "inflate", 0.0);   // (the user's own shape as modelled)
          if (const Item* bi = sc->item(id)) if (auto SB = braid::buildSegments(*sc, vp->hair().curves, *bi, vp->camera().sceneCenter)) setP(*sc, id, "pairs", SB->autoPairs);
          vp->liveTubes(); commitBraid(vp, id); emit vp->brushChanged(); });
        QObject::connect(b, &QPushButton::customContextMenuRequested, vp, [vp, b, tid](const QPoint& at) { customTypeMenu(vp, tid, b->mapToGlobal(at)); });
        g->addWidget(b, i / 4, i % 4); i++; }
      v->addWidget(w); } }
  v->addWidget(h4(QObject::tr("Segments")));
  { auto* pr = sl(QObject::tr("Pairs"), 1, 80, 1, "pairs", S.pairs, whole, QObject::tr("Pairs of segments along the braid (one of each strand); with Fit to radius — blended toward the number the radius wants"), true);
    if (S.fit >= 0.999) { pr->setEnabled(false); pr->setTip(QObject::tr("At Fit to radius 100% the radius sets the pairs — Segment length makes them fewer and longer or more and flatter")); } }
  sl(QObject::tr("Fit to radius"), 0, 1, 0.01, "fit", S.fit, pct, QObject::tr("The weave's density follows the radius: wider — fewer, longer segments; narrower — more, shorter ones, never stretched"), true, 0);
  sl(QObject::tr("Segment length"), 0.25, 4, 0.01, "slen", S.slen, [](double x) { return QString("×%1").arg(x, 0, 'f', 2); },
     QObject::tr("A segment's length × its own proportion: longer — fewer, stretched segments; shorter — more, flatter ones. Works with Fit to radius. Double-click — ×1"), true, 1);
  if (S.preset == "drops" || S.preset == "lobes")
    sl(QObject::tr("Density"), 0, 2, 1, "ddens", S.ddens, [](double x) { const int k = int(std::lround(x)); return k <= 0 ? QObject::tr("low") : k == 1 ? QObject::tr("medium") : QObject::tr("high"); },
       S.preset == "lobes" ? QObject::tr("The polygons' density — three retopologies of the same lobe made by hand: low (47 polygons), medium (72), high (174); each tiles exactly")
                           : QObject::tr("The polygons' density — three retopologies of the same segment made by hand: low (130 polygons), medium (230), high (900); each tiles exactly"), true, 0);
  else if (S.preset == "stylized") {
    sl(QObject::tr("Across"), 2, 32, 1, "sna", S.sna, whole, QObject::tr("Quads across a part, along the seam with the second part (4: the master's own). Rebuilt, not subdivided: the master's surface sampled again, its shape kept; the parts and the segments still meet exactly"), true, 4);
    sl(QObject::tr("Along"), 2, 80, 1, "snl", S.snl, whole, QObject::tr("Quads along a part (10: the master's own)"), true, 10); }
  else if (S.preset == "custom") {}   // (an own type: its mesh's own density)
  else
  sl(QObject::tr("Density"), -3, 2, 1, "density", S.density, [](double x) { const int k = int(std::lround(x)); return k <= -3 ? QObject::tr("lowest") : k == -2 ? QObject::tr("very low") : k < 0 ? QObject::tr("low") : QString("×%1").arg(1 << (2 * k)); },
     QObject::tr("The polygons' density: lowest — the chamfer collapsed into one line, each end three triangles, the long sides at the ends' edge size; very low — each end two triangles and a trapezoid, the long sides at the ends' edge size; low — the end edges collapsed (the chamfer ends in a triangle), the long sides at the ends' spacing; ×1 — the exemplar; ×4, ×16 — every polygon split into 4 per step and smoothed (Catmull-Clark; the seams between the lobes and the rims kept sharp)"), true, 0);
  { auto SB = braid::buildSegments(*sc, vp->hair().curves, *it, vp->camera().sceneCenter);
    if (SB) v->addWidget(muted(QObject::tr("%1 segments · %2 polygons").arg(SB->segs).arg(SB->mesh.faceCount()))); }

  v->addWidget(h4(QObject::tr("Radius")));
  const double r0 = std::max(S.radius, 1e-4);
  sl(QObject::tr("Radius"), 0, r0 * 4, r0 / 400, "radius", S.radius, fmtLen, QObject::tr("The braid's half-width (× its graph along it — Graphs below)"));
  v->addWidget(h4(QObject::tr("Shape")));
  sl(QObject::tr("Flatten"), 0, 0.9, 0.01, "flat", S.flat, pct, QObject::tr("The braid pressed flat from the front and the back"), false, 0);
  sl(QObject::tr("Inflate"), -0.5, 1.5, 0.01, "inflate", S.inflate, pct, QObject::tr("Each segment puffed up from its rim (below 0 — sunk in)"), false, 0.3);
  sl(QObject::tr("Pointed"), 0, 1, 0.01, "sharp", S.sharp, pct, QObject::tr("The segments' bulge: 0 — round, 100% — a pointed ridge down the middle (with Inflate)"), false, 0);
  sl(QObject::tr("Rotation"), -180, 180, 1, "rot", S.rot, deg, QObject::tr("The braid turned round its curve (its front outwards from the head at 0°)"), false, 0);

  // ⌇ the graphs along the braid (the author, 28.11): the radius's and the shape's — Flatten, Inflate, Pointed, Rotation ×
  // the graph where the braid is (e.g. Inflate at the start fading to the end); each with its smoothing
  addGraphBlock(v, vp, sc, id, {{QObject::tr("Radius"), "graph", "graphSm", true, 1.6}, {QObject::tr("Flatten"), "gflat", "gflatSm", false, 2}, {QObject::tr("Inflate"), "ginfl", "ginflSm", false, 2},
                                {QObject::tr("Pointed"), "gsharp", "gsharpSm", false, 2}, {QObject::tr("Rotation"), "grot", "grotSm", false, 2}}, curGraph, [vp, id] { commitBraid(vp, id); });

  if (!S.loop) {   // (a ring has no ends, no connectors)
  v->addWidget(h4(QObject::tr("Connectors")));
  // (the start's and the end's apart — the author, 28.11: "the upper and the lower connector are set separately")
  const auto SB0 = braid::buildSegments(*sc, vp->hair().curves, *it, vp->camera().sceneCenter); const int lines = SB0 ? SB0->straightLines : 0;
  for (int e = 0; e < 2; e++) {
    auto* w = new QWidget; auto* g = new QHBoxLayout(w); g->setContentsMargins(0, 0, 0, 0); g->setSpacing(3);
    auto* lb = new QLabel(e ? QObject::tr("End") : QObject::tr("Start")); lb->setMinimumWidth(36); g->addWidget(lb);
    const int cur = e ? S.cring1 : S.cring0; const QString key = e ? "cring1" : "cring0";
    for (auto [k, label, tip] : {std::tuple<int, QString, QString>{1, QObject::tr("All"), QObject::tr("Every point of the ring")},
                                 {2, QString::fromUtf8("½"), QObject::tr("Every second point, slid along the ring to even steps")},
                                 {3, QString::fromUtf8("⅓"), QObject::tr("The ring's four corners and every third point between them; nothing moved")},
                                 {4, QObject::tr("Point"), QObject::tr("The ring gathered into one point — the braid closed there, no connector (locks can't attach)")},
                                 {5, QObject::tr("Straight"), QObject::tr("The end cut straight across along one of the braid's transverse loops — Cut sets which (only presets that have such loops: Bubble)")}}) {
      if (S.preset == "custom" && (k == 2 || k == 3)) continue;   // (an own type: its connectors as its mesh has them)
      auto* b = button(label, tip); b->setCheckable(true); b->setChecked(cur == k); if (k == 5 && lines == 0) { b->setEnabled(false); b->setToolTip(QObject::tr("This preset has no transverse loops to cut along")); }
      QObject::connect(b, &QPushButton::clicked, vp, [vp, sc, id, k = k, key] { setP(*sc, id, key, k); vp->liveTubes(); commitBraid(vp, id); emit vp->brushChanged(); });
      g->addWidget(b, 1); }
    v->addWidget(w);
    if (cur == 5 && lines > 0) {   // (how much is cut: the n-th transverse loop from this end)
      const int mx = std::max(1, lines - 1);
      sl(e ? QObject::tr("Cut · end") : QObject::tr("Cut · start"), 1, mx, 1, e ? "cut1" : "cut0", std::min(e ? S.cut1 : S.cut0, mx), [](double x) { return QString::number(int(std::lround(x))); },
         QObject::tr("Which transverse loop the end is cut along, counted from the end: 1 — the nearest, more — more of the braid cut off"), true, 1); } }
  { const auto& SB = SB0;
    if (SB) v->addWidget(muted(QObject::tr("%1 points at the start · %2 at the end").arg(SB->endRing[0].size() < 3 ? 1 : SB->endRing[0].size()).arg(SB->endRing[1].size() < 3 ? 1 : SB->endRing[1].size()))); }

  }
  v->addWidget(h4(QObject::tr("Brushed shapes")));
  { auto* rs = button(QObject::tr("↺ Reset every segment"), QObject::tr("Every segment's brushed offsets taken off (one segment: RMB on it in the viewport)"));
    rs->setEnabled(it->raw.contains("soff"));
    QObject::connect(rs, &QPushButton::clicked, vp, [vp, id] { const Vec3 cen = vp->camera().sceneCenter; vp->runEdit([id, cen](Scene& s, Selection&, const CurveCache& cc) { auto r = braid::resetSegment(s, cc, id, -1, cen); braid::updateConnectors(s, cc, id, cen); return r; }, true); vp->liveTubes(); emit vp->brushChanged(); });
    v->addWidget(rs, 0, Qt::AlignLeft); }

  // (no "Make mesh" of its own: Convert to geometry makes the braid a mesh, with its attached locks — the author, 28.11)
  auto* scb = button(QObject::tr("Select curve")); QObject::connect(scb, &QPushButton::clicked, vp, [vp, src, c] { if (c) vp->setSelectedItems({src}); });
  auto* sel = button(QObject::tr("Select connectors"));
  QObject::connect(sel, &QPushButton::clicked, vp, [vp, sc, id] { std::vector<int> l; for (const QJsonValue& x : sc->item(id)->raw.value("conns").toArray()) if (sc->item(x.toInt())) l.push_back(x.toInt()); if (!l.empty()) vp->setSelectedItems(l); });
  auto* bar = new QWidget; auto* bl = new QHBoxLayout(bar); bl->setContentsMargins(0, 4, 0, 0); bl->setSpacing(4); bl->addWidget(scb); bl->addWidget(sel); v->addWidget(bar);
}

QWidget* buildBraidPanel(Viewport* vp, Scene* sc) {
  auto* w = new QWidget; auto* v = new QVBoxLayout(w); v->setContentsMargins(0, 0, 0, 0); v->setSpacing(4);
  v->addWidget(h4(QObject::tr("Braid")));
  int n = 0; for (int id : vp->selection().items) { const Item* it = sc->item(id); if (it && it->type == ItemType::Curve && it->ring < 0 && it->conn.isEmpty() && braid::braidOfCurve(*sc, id) < 0) n++; }
  const QString nm = QSettings().value("braid/newMode", "weave").toString();
  { auto* w = new QWidget; auto* g = new QHBoxLayout(w); g->setContentsMargins(0, 0, 0, 0); g->setSpacing(3);
    for (auto [k, label, tip] : {std::tuple<QString, QString, QString>{"weave", QObject::tr("Woven"), QObject::tr("A new braid: strands woven as separate tubes")},
                                 {"segments", QObject::tr("Segments"), QObject::tr("A new braid: segments in a herringbone, each a surface of its own; its ends are connectors for the locks")},
                                 {"custom", QObject::tr("Own preset"), QObject::tr("Make a braid preset of your own from a mesh — a short braid, a polygroup per segment")}}) {
      auto* b = button(label, tip); b->setCheckable(true); b->setChecked(nm == k);
      QObject::connect(b, &QPushButton::clicked, vp, [vp, k = k] { QSettings().setValue("braid/newMode", k); emit vp->brushChanged(); }); g->addWidget(b, 1); }
    v->addWidget(w); }
  if (nm == "custom") { ownPresetTab(v, vp, sc); v->addStretch(1); return w; }   // (the tab: making a preset — no braid made here)
  auto* cb = button(n > 1 ? QObject::tr("Create braids on %1 curves").arg(n) : QObject::tr("Create braid"), nm == "segments" ? QObject::tr("A braid of segments along the selected curve(s)") : QObject::tr("Strands woven along the selected curve(s) as separate tubes"), true);
  cb->setEnabled(n > 0);
  if (likeBraid >= 0 && !(sc->item(likeBraid) && braid::segMode(*sc->item(likeBraid)))) likeBraid = -1;
  QObject::connect(cb, &QPushButton::clicked, vp, [vp, nm] { const Vec3 cen = vp->camera().sceneCenter; const int like = likeBraid;
    vp->runEdit([cen, nm, like](Scene& s, Selection& sl, const CurveCache& cc) {
      const auto before = braid::braids(s); const QString r = braid::createBraids(s, cc, sl, cen, like >= 0 ? QString("segments") : nm);
      if (like >= 0) for (int b : braid::braids(s)) if (std::find(before.begin(), before.end(), b) == before.end()) { copyBraidP(s, like, b); braid::updateConnectors(s, cc, b, cen); }
      return r; }, true);
    vp->liveTubes(); });
  { auto* row = new QWidget; auto* h = new QHBoxLayout(row); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(4); h->addWidget(cb, 1);
    auto* like = new QComboBox; like->setToolTip(QObject::tr("The new braid's settings: the defaults, or those of a braid of segments already made (all but the side it faces)"));
    like->addItem(QObject::tr("Defaults"), -1);
    for (int bid : braid::braids(*sc)) if (const Item* bi = sc->item(bid); bi && braid::segMode(*bi)) like->addItem(QObject::tr("Like %1").arg(braidLabel(*sc, bid)), bid);
    like->setCurrentIndex(std::max(0, like->findData(likeBraid)));
    QObject::connect(like, &QComboBox::activated, vp, [like](int) { likeBraid = like->currentData().toInt(); });
    h->addWidget(like); v->addWidget(row); }
  const int b = braidOfSel(vp, sc);
  if (b >= 0) { v->addWidget(h4(sc->item(b)->name)); braidProps(v, vp, sc, b); }
  else v->addWidget(muted(QObject::tr("Draw a curve (C) along the braid's middle, select it, press Create braid. Select a braid (or its curve) — its settings show here.")));
  v->addStretch(1);
  return w;
}

}  // namespace hm

namespace hm {
// (checks) a shape preset's menu without the menu: op picked | all | rename <new> | delete — on the braid whose segments are picked
QString braidPresetOp(Viewport* vp, Scene* sc, const QString& op, const QString& name, const QString& arg) {
  const int id = vp->segSel().braid; const Item* b = sc->item(id); if (!b) return "no picked segments";
  int index = -1; QJsonObject shape; const QJsonArray l = loadShapePresets();
  if (name != "Standard") { for (int k = 0; k < l.size(); k++) if (l[k].toObject().value("name").toString() == name) { index = k; shape = l[k].toObject().value("shape").toObject(); }
    if (index < 0) return "no preset " + name; }
  std::vector<int> every; if (auto SB = braid::buildSegments(*sc, vp->hair().curves, *b, vp->camera().sceneCenter)) for (int k = 0; k < SB->segs; k++) every.push_back(k);
  if (op == "picked") applyShapePreset(vp, id, shape, vp->segSel().segs);
  else if (op == "all") applyShapePreset(vp, id, shape, every);
  else if (op == "rename") return renameShapePreset(index, arg) ? "renamed" : "not renamed";
  else if (op == "delete") return deleteShapePreset(index) ? "deleted" : "not deleted";
  else return "op?";
  return QString("%1 → %2").arg(name, op);
}
}  // namespace hm
