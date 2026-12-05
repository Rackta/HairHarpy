// The bridge to ZBrush and back (its plugin: resources/bridge/hairharpy_zbrush.py; the folder: ZBrushLink::root()).
//
// Send (Bridge → ZBrush, ⇪ ZBrush): the objects chosen — all / selected / visible, meshes and / or hair — written as OBJ
// files with a job (to_zbrush\job.json) the plugin takes while ZBrush is idle: each object a SubTool in its folder (the
// meshes of a group — one SubTool named so, a polygroup per mesh, in the folder of the group above; the hair — "Hair");
// one sent again replaces its mesh there. Every mesh cleaned first so ZBrush has nothing to ask or mend (n-gons split,
// unused points left out). All of it scaled near ZBrush's 2 units (a power of ten for the whole scene; ZBrush's Export
// Scale set back to the scene's units). The hair is one object: each lock one surface, its walls sharing the points of
// the stretches between the anchors they run along, a polygroup per lock (a symmetric lock's mirrored copy — a
// polygroup of its own). ZBrush is started when it is not
// running, brought to the front when it is.
//
// Back (ZBrush: Zplugin → HairHarpy → Send to HairHarpy): the SubTools sent, at their lowest level, in inbox\ret_*\ with
// a manifest. A mesh with as many points as sent takes the new positions (its topology, UVs, groups kept — its own
// space: the Transform undone); another number — it comes as a new mesh beside it. The hair: each anchor of the locks'
// curves found on the hair as it was sent (the nearest point of its lock's triangles — or of its mirrored copy) and put
// where that point is now, with the same offset in the triangle's frame; the curves' frozen handles turned with it. All
// of it one step of the history. What was sent is kept in zb_session.json (the project it came from: a return into
// another project is refused).
#pragma once
#include <QString>
#include <QStringList>
#include <utility>
#include <vector>

class QWidget;

namespace hm {

class Viewport;
class Scene;

namespace zb {

// the settings (Bridge → ZBrush): scope all | sel | vis; kind both | mesh | hair; hair density 0.05…1 (the triangles kept)
QString scope();
QString kind();
double hairDensity();
void setScope(const QString& s);
void setKind(const QString& k);
void setHairDensity(double d);
// the meshes of one group (an imported model's parts) as one SubTool, a polygroup each (off — a SubTool each)
bool mergeGroups();
void setMergeGroups(bool on);

// → the message ('!' — nothing sent)
QString send(QWidget* win, Viewport* vp, Scene* sc);
// a return folder (inbox\ret_*: manifest.json + OBJ files) put into the scene → the message ('' — nothing to say)
// (*keep — not taken: it belongs to another project than the one open — it waits till that one is)
QString applyReturn(const QString& dir, Viewport* vp, Scene* sc, bool* keep = nullptr);
// these files (a name each — the SubTool's) put into the scene as the way back, when the last send from this project
// had objects of those names (a SubTool sent back with Send SubTool / Send Visible — not only Send to HairHarpy)
QString applyFiles(const std::vector<std::pair<QString, QString>>& nameFile, Viewport* vp, Scene* sc);
bool sentFromHere(const QString& name, const Scene* sc);
// the project the last send came from, when it had an object of this name ('' — not sent)
QString sentProject(const QString& name);
// a GoZ list waiting in the inbox (ZBrush's GoZ button started this program): the last send's project to open ('' — none)
QString gozWaitingProject();
// (05.12) the way to ZBrush: auto | plugin (its Python plugin — ZBrush 2026+) | goz (GoZ — 2021…2025); viaGoZ — the one
// this send takes (auto: GoZ when that ZBrush has no Python)
QString via();
void setVia(const QString& v);
bool viaGoZ();
// a mesh from ZBrush that was not sent from here: the scale into the scene's units (1 / the last send's — GoZ can't set
// ZBrush's export scale as the plugin does)
double foreignScale(const Scene* sc);
// ZBrush.exe: the one picked, the one running, GoZ's, or the newest found in the usual places ('' — none)
QString zbrushExe();
// (05.12) several ZBrush versions side by side: every one known — found in the usual places, GoZ's, running, added by
// hand (kept) — the one picked ('' — auto), its name ("ZBrush 2023")
QStringList zbrushList();
QString zbrushChosen();
void setZbrushChosen(const QString& exe);
QString zbrushLabel(const QString& exe);

}  // namespace zb
}  // namespace hm
