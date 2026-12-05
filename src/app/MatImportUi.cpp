#include "app/MatImportUi.h"
#include "io/MatImport.h"
#include "scene/Toon.h"
#include "ui/Pie.h"
#include <QApplication>
#include <QCheckBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <set>

namespace hm {

namespace {
// a small picture of a material's base colour for the list (a big TGA / PSD is not opened only for that)
QIcon thumbOf(const matimport::Mat& m) {
  for (const auto& mp : m.maps) { if (mp.role != "base" || mp.missing) continue;
    QImage img;
    if (!mp.bytes.isEmpty()) img = matimport::loadPicture(mp.bytes, mp.name);
    else { const QString e = QFileInfo(mp.file).suffix().toLower();
      if (e == "png" || e == "jpg" || e == "jpeg" || e == "bmp" || e == "webp") { QImageReader r(mp.file); const QSize s = r.size(); if (s.isValid()) r.setScaledSize(s.scaled(48, 48, Qt::KeepAspectRatio)); img = r.read(); }
      else if (QFileInfo(mp.file).size() < 24 * 1024 * 1024) img = matimport::loadPicture(mp.file); }
    if (!img.isNull()) return QIcon(QPixmap::fromImage(img.scaled(48, 48, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    break; }
  return {};
}
QString& grabTo() { static QString s; return s; }
QString safeDir(QString s) { s.replace(QRegularExpression("[\\\\/:*?\"<>|]+"), "_"); s = s.trimmed(); return s.isEmpty() ? QStringLiteral("Imported") : s; }
}  // namespace

QStringList importIntoLib(toon::Lib& L, matimport::Result& R, const std::vector<bool>& take, QStringList* notes, const std::function<bool(int, int)>& progress) {
  QStringList made; const QString dir = QDir(matimport::libraryRoot()).filePath(safeDir(R.source));
  int total = 0, done = 0; for (size_t i = 0; i < R.mats.size(); i++) if (take.empty() || (i < take.size() && take[i])) total += int(R.mats[i].maps.size()) + 1;
  for (size_t i = 0; i < R.mats.size(); i++) { if (!take.empty() && (i >= take.size() || !take[i])) continue;
    matimport::Mat& m = R.mats[i];
    if (progress && !progress(done, total)) break;
    QJsonObject source; const QJsonObject over = matimport::writeOut(m, dir, &source, notes); done += int(m.maps.size()) + 1;
    source["from"] = R.source; source["imported"] = QDateTime::currentDateTime().toString(Qt::ISODate); source["name"] = m.name;
    // (the shader: a toon one's program (MToon, UTS, lilToon, a game's Unreal toon) — Toon cel with the blocks it has data for; else Standard
    //  with its colour, its map, its roughness and metal)
    const bool toonK = m.kind == "MToon" || m.kind == "UTS" || m.kind == "lilToon" || m.kind == "Unreal";
    QJsonObject pm = toon::applyPreset(toon::defaults(), toonK ? "toonCel" : "standard");
    for (auto it = over.begin(); it != over.end(); ++it) pm[it.key()] = it.value();
    if (toonK) { pm["normalOn"] = !toon::str(pm, "mapNormal").isEmpty(); pm["emisOn"] = !toon::str(pm, "mapEmission").isEmpty(); pm["sdfOn"] = !toon::str(pm, "sdfPath").isEmpty();
      pm["maskOn"] = !toon::str(pm, "mapMask").isEmpty(); if (!over.contains("rimOn")) pm["rimOn"] = false; if (!over.contains("outlineOn")) pm["outlineOn"] = false; }
    else { const QJsonObject X = source.value("values").toObject(); if (X.contains("roughness")) pm["roughness"] = X.value("roughness").toDouble(); if (X.contains("metallic")) pm["metallic"] = X.value("metallic").toDouble(); }
    // (29.11: an imported material is an instance of the base material, M_Default — what differs from it are its changes: its maps,
    //  colour, surface, a toon one's shader and blocks)
    made << L.instanceOf(m.name, toon::merged(pm, {}), source); }
  if (progress) progress(total, total);
  return made;
}

std::vector<matimport::Result> readForImport(const QStringList& paths) {
  std::vector<matimport::Result> out; QStringList pics;
  for (const QString& p : paths) {
    const QFileInfo fi(p);
    if (fi.isDir()) {
      // (a folder of material files — Unity's .mat, FModel's JSON — read as those; else its pictures)
      QStringList matFiles; for (const QString& f : QDir(p).entryList({"*.mat", "*.json", "*.vrm", "*.glb", "*.gltf"}, QDir::Files, QDir::Name)) matFiles << QDir(p).filePath(f);
      std::vector<matimport::Result> got; for (const QString& f : matFiles) { auto r = matimport::readFile(f); if (r.error.isEmpty() && !r.mats.empty()) got.push_back(std::move(r)); }
      if (!got.empty()) { for (auto& r : got) { r.source = QDir(p).dirName() == "Materials" ? QFileInfo(QFileInfo(p).absolutePath()).fileName() : QDir(p).dirName(); out.push_back(std::move(r)); } }
      else out.push_back(matimport::readFolder(p));
      continue; }
    if (matimport::isPicture(p)) { pics << p; continue; }
    out.push_back(matimport::readFile(p));
  }
  if (!pics.isEmpty()) out.push_back(matimport::readTextures(pics));
  // (several material files of one model — FModel's MI_*.json, Unity's .mat — one source folder: the model's)
  if (out.size() > 1) { QString src = QFileInfo(paths.first()).absoluteDir().dirName(); if (src == "Materials") src = QFileInfo(QFileInfo(paths.first()).absolutePath()).absoluteDir().dirName();
    for (auto& r : out) if (QFileInfo(paths.first()).suffix().toLower() == "json" || QFileInfo(paths.first()).suffix().toLower() == "mat") r.source = src; }
  return out;
}

namespace {

// the list of what was found: each material (ticked — taken) with its pictures under it — what each is for, its file
void pickAndImport(QWidget* parent, std::vector<matimport::Result> res, toon::Lib* lib, std::function<void(const QStringList&, const QStringList&)> added) {
  QStringList errors; std::vector<std::pair<size_t, size_t>> rows;
  for (size_t r = 0; r < res.size(); r++) { if (!res[r].error.isEmpty()) errors << res[r].error; for (size_t i = 0; i < res[r].mats.size(); i++) rows.push_back({r, i}); }
  if (rows.empty()) { ui::toast(QObject::tr("No materials found%1").arg(errors.isEmpty() ? QString() : ": " + errors.join("; "))); return; }
  QDialog dlg(parent); dlg.setWindowTitle(QObject::tr("Import materials")); dlg.resize(760, 560);
  auto* v = new QVBoxLayout(&dlg);
  auto* tree = new QTreeWidget; tree->setColumnCount(3); tree->setHeaderLabels({QObject::tr("Material / picture"), QObject::tr("What for"), QObject::tr("From")});
  tree->setIconSize(QSize(40, 40)); tree->header()->setSectionResizeMode(0, QHeaderView::Stretch); tree->setObjectName("matImportTree");
  v->addWidget(tree, 1);
  int nMaps = 0, nMissing = 0;
  for (auto [r, i] : rows) { const auto& m = res[r].mats[i];
    auto* t = new QTreeWidgetItem(tree, {m.name, m.kind, res[r].source}); t->setFlags(t->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsEditable); t->setCheckState(0, Qt::Checked);
    t->setIcon(0, thumbOf(m)); QFont f = t->font(0); f.setBold(true); t->setFont(0, f);
    int toShader = 0;
    for (const auto& mp : m.maps) { nMaps++;
      const int slot = matimport::slotOf(mp.role); toShader += slot >= 0 && !mp.missing;
      auto* c = new QTreeWidgetItem(t, {mp.name + (mp.directX ? QObject::tr("  (DirectX → OpenGL)") : QString()), matimport::roleLabel(mp.role) + (slot < 0 && mp.role != "other" ? QObject::tr(" — kept") : QString()),
                                        mp.param.isEmpty() ? QString() : mp.param});
      c->setToolTip(0, mp.missing ? QObject::tr("Not found: %1").arg(mp.name) : mp.bytes.isEmpty() ? mp.file : QObject::tr("In the model's file"));
      c->setToolTip(1, slot >= 0 ? QObject::tr("Goes into the shader's %1 map").arg(toon::slotName(slot)) : QObject::tr("The shader has no place for it: kept with the material"));
      if (mp.missing) { nMissing++; c->setForeground(0, QColor(0xe0, 0x70, 0x60)); c->setText(1, QObject::tr("%1 — not found").arg(matimport::roleLabel(mp.role))); }
      else if (slot < 0) c->setForeground(1, QColor(0x90, 0x90, 0x90)); }
    t->setToolTip(0, QObject::tr("%1 picture(s), %2 into the shader's maps; double click — rename").arg(m.maps.size()).arg(toShader));
    t->setExpanded(rows.size() <= 6); }
  auto* info = new QLabel; info->setProperty("mut", true); info->setWordWrap(true);
  QStringList notes; for (const auto& r : res) notes << r.notes;
  info->setText(QObject::tr("%1 material(s), %2 picture(s)%3. The pictures are copied into %4")
                  .arg(rows.size()).arg(nMaps).arg(nMissing ? QObject::tr(", %1 not found").arg(nMissing) : QString())
                  .arg(QDir::toNativeSeparators(matimport::libraryRoot())) + (notes.isEmpty() && errors.isEmpty() ? QString() : "\n" + (errors + notes).join("\n")));
  v->addWidget(info);
  auto* bb = new QDialogButtonBox; auto* ok = bb->addButton(QObject::tr("Import"), QDialogButtonBox::AcceptRole); bb->addButton(QDialogButtonBox::Cancel);
  auto* all = new QPushButton(QObject::tr("All / none")); bb->addButton(all, QDialogButtonBox::ActionRole);
  QObject::connect(all, &QPushButton::clicked, &dlg, [tree] { bool any = false; for (int a = 0; a < tree->topLevelItemCount(); a++) any |= tree->topLevelItem(a)->checkState(0) == Qt::Checked;
    for (int a = 0; a < tree->topLevelItemCount(); a++) tree->topLevelItem(a)->setCheckState(0, any ? Qt::Unchecked : Qt::Checked); });
  auto count = [tree, ok] { int n = 0; for (int a = 0; a < tree->topLevelItemCount(); a++) n += tree->topLevelItem(a)->checkState(0) == Qt::Checked; ok->setText(QObject::tr("Import %1").arg(n)); ok->setEnabled(n > 0); };
  QObject::connect(tree, &QTreeWidget::itemChanged, &dlg, [count](QTreeWidgetItem*, int c) { if (c == 0) count(); }); count();
  QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept); QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  v->addWidget(bb);
  if (!grabTo().isEmpty()) { dlg.show(); QApplication::processEvents(); dlg.grab().save(grabTo()); grabTo().clear(); return; }   // (checks: the list as it opens)
  if (dlg.exec() != QDialog::Accepted) return;
  // (the names as edited, the ticks)
  std::vector<std::vector<bool>> take(res.size());
  for (size_t r = 0; r < res.size(); r++) take[r].assign(res[r].mats.size(), false);
  for (int a = 0; a < tree->topLevelItemCount(); a++) { const auto [r, i] = rows[size_t(a)]; QTreeWidgetItem* t = tree->topLevelItem(a);
    take[r][i] = t->checkState(0) == Qt::Checked; const QString n = t->text(0).trimmed(); if (!n.isEmpty()) res[r].mats[i].name = n; }
  QProgressDialog pd(QObject::tr("Copying the pictures…"), QObject::tr("Stop"), 0, 100, parent); pd.setWindowModality(Qt::WindowModal); pd.setMinimumDuration(400);
  QStringList made, out;
  for (size_t r = 0; r < res.size(); r++) {
    made << importIntoLib(*lib, res[r], take[r], &out, [&](int d, int of) { pd.setMaximum(std::max(1, of)); pd.setValue(d); QApplication::processEvents(); return !pd.wasCanceled(); });
    if (pd.wasCanceled()) break; }
  pd.close();
  if (added) added(made, out);
}

}  // namespace

void materialImportGrab(QWidget* parent, const QString& png, const QStringList& paths, toon::Lib* lib) {
  grabTo() = png; pickAndImport(parent, readForImport(paths), lib, {}); grabTo().clear(); }

void materialImportMenu(QWidget* parent, const QPoint& at, toon::Lib* lib, std::function<void(const QStringList&, const QStringList&)> added) {
  QMenu m(parent);
  QAction* fromFile = m.addAction(QObject::tr("From model or material files…"));
  fromFile->setToolTip(QObject::tr("FBX, OBJ (+ MTL), glTF / GLB, VRM (MToon), Unity .mat (Standard, URP, MToon, UTS, lilToon), Unreal's material JSON from FModel / UModel"));
  QAction* fromPics = m.addAction(QObject::tr("From texture files…"));
  fromPics->setToolTip(QObject::tr("Pictures exported from Substance Painter, 3DCoat, Quixel, Poly Haven, a game: grouped into materials by name, each one's role from its name's ending (_BaseColor, _Normal, _D, _N, _SDF…)"));
  QAction* fromDir = m.addAction(QObject::tr("From a folder…"));
  fromDir->setToolTip(QObject::tr("A folder of textures — or of material files (Unity .mat, FModel's JSON): every material in it"));
  m.setToolTipsVisible(true);
  QAction* a = m.exec(at); if (!a) return;
  QSettings S; const QString last = S.value("matImport/lastDir").toString(); QStringList paths;
  if (a == fromFile) paths = QFileDialog::getOpenFileNames(parent, QObject::tr("Import materials"), last, QObject::tr("Materials and models (*.fbx *.obj *.gltf *.glb *.vrm *.mat *.json);;All files (*)"));
  else if (a == fromPics) paths = QFileDialog::getOpenFileNames(parent, QObject::tr("Texture files"), last, QObject::tr("Pictures (*.png *.tga *.jpg *.jpeg *.bmp *.tif *.tiff *.psd *.webp)"));
  else { const QString d = QFileDialog::getExistingDirectory(parent, QObject::tr("A folder of textures or materials"), last); if (!d.isEmpty()) paths << d; }
  if (paths.isEmpty()) return;
  S.setValue("matImport/lastDir", QFileInfo(paths.first()).isDir() ? paths.first() : QFileInfo(paths.first()).absolutePath());
  QApplication::setOverrideCursor(Qt::WaitCursor); auto res = readForImport(paths); QApplication::restoreOverrideCursor();
  pickAndImport(parent, std::move(res), lib, std::move(added));
}

}  // namespace hm
