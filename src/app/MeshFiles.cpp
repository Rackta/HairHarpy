#include "app/MeshFiles.h"
#include "io/ProjectIO.h"
#include "scene/Topo.h"
#include "view/Viewport.h"
#include "ui/Pie.h"
#include <QApplication>
#include <map>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <functional>

namespace hm::meshfiles {

std::vector<int> groupMeshes(const Scene& s, int gid) {
  std::vector<int> out;
  std::function<void(int)> walk = [&](int id) { const Item* x = s.item(id); if (!x) return;
    if (x->type == ItemType::IMesh) out.push_back(id);
    if (x->type == ItemType::Group) for (int c : x->children) walk(c); };
  if (const Item* g = s.item(gid)) for (int c : g->children) walk(c);
  return out;
}

bool linked(const Item& it) { return it.type == ItemType::IMesh && !it.raw.value("xfile").toString().isEmpty(); }

const PolyMesh* geometry(const Item& it) { return it.base ? it.base.get() : it.poly.get(); }

quint64 signature(const PolyMesh& m) {
  quint64 h = 1469598103934665603ull;   // (FNV-1a over the counts and the positions as floats)
  auto mix = [&h](const void* p, size_t n) { const auto* b = static_cast<const unsigned char*>(p); for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; } };
  const quint64 nv = m.pos.size(), nf = quint64(m.faceCount()), nc = m.faceVerts.size(); mix(&nv, 8); mix(&nf, 8); mix(&nc, 8);
  for (const Vec3& p : m.pos) { const float f[3] = {float(p.x), float(p.y), float(p.z)}; mix(f, sizeof f); }
  mix(m.faceVerts.data(), m.faceVerts.size() * sizeof(m.faceVerts[0]));
  return h;
}

bool changed(const Item& it, bool askedOnly) {
  if (!linked(it)) return false; const PolyMesh* g = geometry(it); if (!g) return false;   // (its file missing: nothing to compare)
  const QString s = QString::number(signature(*g));
  if (s == it.raw.value("xsig").toString()) return false;
  return !(askedOnly && s == it.raw.value("xkeep").toString());
}

static QString safeName(QString n) {
  n.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"), "_"); n = n.trimmed();
  while (n.endsWith('.')) n.chop(1);
  return n.isEmpty() ? QStringLiteral("mesh") : n.left(80);
}

QString folderFor(const QString& parentDir, const QString& groupName) { return QDir(parentDir).filePath(safeName(groupName) + "_meshes"); }

QString fileFor(const QString& dir, const Item& it, const QStringList& taken) {
  const QString stem = safeName(it.name); QString f = QDir(dir).filePath(stem + ".pmesh");
  for (int k = 2; taken.contains(f, Qt::CaseInsensitive) || QFileInfo::exists(f); k++) f = QDir(dir).filePath(QString("%1_%2.pmesh").arg(stem).arg(k));
  return f;
}

bool writeFile(const PolyMesh& g, const QString& file, QString* err) {
  QSaveFile f(file);
  if (!f.open(QIODevice::WriteOnly)) { if (err) *err = f.errorString(); return false; }
  const QByteArray b = topo::packPMesh(g);
  if (f.write(b) != b.size() || !f.commit()) { if (err) *err = f.errorString(); return false; }
  return true;
}

void link(Item& it, const QString& file, const PolyMesh& g) {
  bakeOwnMaps(it.raw, g);
  QJsonObject ref{{"file", QDir::cleanPath(QFileInfo(file).absoluteFilePath())}, {"where", "ext"}};
  if (const QString p = it.raw.value("src").toObject().value("ref").toObject().value("prel").toString(); !p.isEmpty() && QFileInfo(file).fileName() == QFileInfo(p).fileName()) ref.insert("prel", p);
  it.raw.insert("src", QJsonObject{{"ext", "pmesh"}, {"ref", ref}, {"blobKind", "ref"}});
  it.raw.insert("xfile", ref.value("file")); it.raw.insert("xsig", QString::number(signature(g))); it.raw.remove("xkeep");
}

bool adoptFile(Item& it) {
  if (!linked(it)) return false; const QJsonObject src = it.raw.value("src").toObject();
  if (!src.value("ref").isObject() || src.value("live").toBool()) return false;   // (read from the project, or edited here: not the file's)
  const PolyMesh* g = geometry(it); if (!g) return false;
  const QString s = QString::number(signature(*g)); if (s == it.raw.value("xsig").toString()) return false;
  it.raw.insert("xsig", s); it.raw.remove("xkeep"); return true;
}

bool embed(Item& it) {
  const PolyMesh* g = geometry(it); if (!g) return false;
  if (it.base) it.raw.insert("src", QJsonObject{{"ext", "pmesh"}, {"live", true}});   // (packed from the geometry at the next save, as an edited mesh is)
  else { it.raw.insert("src", QJsonObject{{"ext", "pmesh"}, {"b64", QString::fromLatin1(topo::packPMesh(*g).toBase64())}, {"blobKind", "b64"}}); bakeOwnMaps(it.raw, *g); }
  it.raw.remove("xfile"); it.raw.remove("xsig"); it.raw.remove("xkeep");
  return true;
}

void setProjectRel(Item& it, const QString& projectPath) {
  if (!linked(it) || projectPath.isEmpty()) return;
  QJsonObject src = it.raw.value("src").toObject(); QJsonObject ref = src.value("ref").toObject();
  if (ref.value("where").toString() != "ext") return;
  const QString file = ref.value("file").toString(); if (file.isEmpty()) return;
  const QString rel = QFileInfo(projectPath).dir().relativeFilePath(file);
  if (ref.value("prel").toString() == rel) return;
  ref.insert("prel", rel); src.insert("ref", ref); it.raw.insert("src", src);
}

QString unloadGroup(Viewport* vp, int gid, const QString& dir) {
  const Scene* sc = vp->scene(); QString msg;
  if (!QDir().mkpath(dir)) { msg = QObject::tr("Could not make the folder %1").arg(QDir::toNativeSeparators(dir)); ui::toast(msg); return msg; }
  std::vector<std::pair<int, QString>> done; QStringList taken; QString err; int fails = 0;
  QApplication::setOverrideCursor(Qt::WaitCursor);
  for (int id : groupMeshes(*sc, gid)) { const Item* x = sc->item(id); if (!x || linked(*x)) continue; const PolyMesh* G = geometry(*x); if (!G) continue;
    const QString f = fileFor(dir, *x, taken); if (!writeFile(*G, f, &err)) { fails++; continue; } taken << f; done.push_back({id, f}); }
  QApplication::restoreOverrideCursor();
  if (done.empty()) { msg = fails ? QObject::tr("Could not write the mesh files: %1").arg(err) : QObject::tr("No meshes to put into files"); ui::toast(msg); return msg; }
  const QString folder = QDir::cleanPath(dir);
  msg = QObject::tr("%1 mesh(es) put into the folder %2 — save the project to make its file smaller").arg(done.size()).arg(QFileInfo(folder).fileName())
        + (fails ? QObject::tr("; %1 could not be written: %2").arg(fails).arg(err) : QString());
  vp->runEdit([gid, folder, done, msg](Scene& s, Selection&, const CurveCache&) {
    for (auto& [id, f] : done) if (Item* x = s.item(id)) if (const PolyMesh* G = geometry(*x)) link(*x, f, *G);
    if (Item* g = s.item(gid)) g->raw.insert("meshDir", folder);
    return msg; }, false);
  return msg;
}

QString loadBack(Viewport* vp, int gid) {
  QString msg;
  vp->runEdit([gid, &msg](Scene& s, Selection&, const CurveCache&) {
    int n = 0, miss = 0; for (int id : groupMeshes(s, gid)) if (Item* x = s.item(id); x && linked(*x)) { if (embed(*x)) n++; else miss++; }
    if (Item* g = s.item(gid); g && !miss) g->raw.remove("meshDir");
    msg = QObject::tr("%1 mesh(es) back inside the project — the files stay in the folder").arg(n) + (miss ? QObject::tr("; %1 not loaded (their files are missing) — kept as links").arg(miss) : QString());
    return msg; }, false);
  return msg;
}

std::set<int> changedIds(Viewport* vp, bool askedOnly) {
  std::set<int> out; vp->eachRoomItem([&](Item& it) { if (changed(it, askedOnly)) out.insert(it.id); }); return out;
}

QStringList namesOf(Viewport* vp, const std::set<int>& ids) {
  QStringList n; std::set<int> seen; vp->eachRoomItem([&](Item& it) { if (ids.count(it.id) && seen.insert(it.id).second) n << it.name; }); return n;
}

int updateFiles(Viewport* vp, const std::set<int>& ids, QString* err) {
  // (one copy of each: the shown room's first — eachRoomItem goes through it first)
  std::map<int, Item*> one; std::map<QString, std::set<int>> users;
  vp->eachRoomItem([&](Item& it) { if (!linked(it)) return; one.emplace(it.id, &it); users[it.raw.value("xfile").toString().toLower()].insert(it.id); });
  std::map<int, QString> wrote; QStringList taken; int n = 0;
  for (int id : ids) {
    auto f = one.find(id); if (f == one.end()) continue; Item& it = *f->second; const PolyMesh* g = geometry(it); if (!g) continue;
    QString file = it.raw.value("xfile").toString();
    bool shared = false; for (int o : users[file.toLower()]) if (o != id && !ids.count(o)) shared = true;   // (another mesh still reads this file as it is)
    if (shared || taken.contains(file, Qt::CaseInsensitive)) file = fileFor(QFileInfo(file).absolutePath(), it, taken);
    if (!QDir().mkpath(QFileInfo(file).absolutePath()) || !writeFile(*g, file, err)) continue;
    taken << file; wrote[id] = file; n++;
  }
  vp->eachRoomItem([&](Item& it) { auto w = wrote.find(it.id); if (w != wrote.end()) if (const PolyMesh* g = geometry(it)) link(it, w->second, *g); });
  return n;
}

void keepInProject(Viewport* vp, const std::set<int>& ids) {
  vp->eachRoomItem([&](Item& it) { if (ids.count(it.id) && linked(it)) if (const PolyMesh* g = geometry(it)) it.raw.insert("xkeep", QString::number(signature(*g))); });
}

}  // namespace hm::meshfiles
