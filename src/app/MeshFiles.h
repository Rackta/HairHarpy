// A group's meshes kept in files of their own, in a folder the user picks (the group's settings: Unload to files…): the
// project then holds only the link, the geometry is read from the file as the project opens — a project with heavy
// references (the high-poly models retopologised over) is saved, autosaved and opened much faster. Load back — the
// geometry inside the project again (the files stay on the disk). A linked mesh changed in the program: the manual save
// asks whether its file is written anew (no — the project keeps its own version, the file stays as it is).
//
// The record of a linked mesh: src {ext: "pmesh", ref: {file, where: "ext", prel}, blobKind: "ref"} (prel — the file from
// the project's folder, written at every save), xfile — its file, xsig — the geometry's signature when it was written,
// xkeep — the signature the user chose to keep in the project instead. The group: meshDir — the folder.
#pragma once
#include "scene/Scene.h"
#include <QString>
#include <QStringList>
#include <set>
#include <vector>

namespace hm { class Viewport; }
namespace hm::meshfiles {

std::vector<int> groupMeshes(const Scene& s, int gid);      // the imported meshes inside the group (nested groups too)
bool linked(const Item& it);                                 // its geometry kept in a file of its own
const PolyMesh* geometry(const Item& it);                    // what is written: the file's geometry as edited (base), else as shown
quint64 signature(const PolyMesh& m);                        // (as the packed file keeps it: floats)
bool changed(const Item& it, bool askedOnly);                // linked, its geometry not what the file holds (askedOnly: and not kept in the project on purpose)

QString folderFor(const QString& parentDir, const QString& groupName);   // <parent>/<group>_meshes
QString fileFor(const QString& dir, const Item& it, const QStringList& taken);   // <name>.pmesh, numbered when taken
bool writeFile(const PolyMesh& g, const QString& file, QString* err);   // the packed geometry, written whole or not at all
void link(Item& it, const QString& file, const PolyMesh& g);  // the record pointed at the file (its own textures put into the look)
bool adoptFile(Item& it);                                     // read from its file, which changed since it was written: taken as the file's version (true)
bool embed(Item& it);                                       // the geometry inside the project again (false: none loaded — the file missing)
void setProjectRel(Item& it, const QString& projectPath);    // ref.prel from the project's folder

// ---- the group's buttons (an edit of the shown room: undone with Ctrl+Z; the files written stay) ----
QString unloadGroup(Viewport* vp, int gid, const QString& dir);   // the meshes not in files yet → dir (made); the message shown
QString loadBack(Viewport* vp, int gid);                          // every linked mesh inside the project again

// ---- across the rooms (every room keeps its own copy of an item) ----
std::set<int> changedIds(Viewport* vp, bool askedOnly);
QStringList namesOf(Viewport* vp, const std::set<int>& ids);
// their files written anew (a file another linked mesh reads too — a duplicate edited — : a new file beside it), every
// room's copy pointed at it; the count written (err: the last failure)
int updateFiles(Viewport* vp, const std::set<int>& ids, QString* err);
void keepInProject(Viewport* vp, const std::set<int>& ids);   // (no — the project keeps its version: not asked again till they change again)

}  // namespace hm::meshfiles
