// (05.12) GoZ — ZBrush's own way to and from other programs, for the ZBrush versions without Python (2021…2025: the
// plugin bridge needs 2026's Python). The files are ZBrush's: C:\Users\Public\Pixologic (GoZBrush — its lists and its
// launcher, GoZProjects — the meshes, GoZApps\HairHarpy — HairHarpy made known to it).
//
// To ZBrush: each object a <name>.GoZ in GoZ's project folder (with an empty <name>.ztn), their paths in
// GoZ_ObjectList.txt, "HairHarpy" in GoZ_Application.txt, then GoZBrushFromApp.exe — it starts ZBrush, or hands the
// list to the one running, which loads them as SubTools.
// Back (in ZBrush the GoZ button — GoZ / All / Visible): ZBrush writes the .GoZ files and the list and runs HairHarpy's
// EDIT_COMMAND (GoZApps\HairHarpy\GoZBrushToHairHarpy.bat): it copies the list into HairHarpy's inbox (and starts
// HairHarpy when it is not running); the inbox turns each listed .GoZ into an OBJ of its name and takes it as the
// plugin's returns are taken (zb::applyFiles: a mesh sent from here — updated; another — a new mesh).
// The space: GoZ's Y and Z are the other way round from HairHarpy's (Y down) — both negated each way (a turn, the faces'
// order unchanged); UVs: v = 1 − v.
#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>
#include <utility>
#include <vector>

namespace hm::goz {

QString publicDir();                         // C:/Users/Public/Pixologic
QString projectDir();                        // GoZ's project folder (GoZBrush/GoZ_ProjectPath.txt), with a slash at the end
bool usesPython(const QString& zbrushExe);   // that ZBrush has Python (2026+): the plugin bridge; else GoZ

// an OBJ (v [r g b], vt, f with up to any corners — n-gons fanned, g — polygroups) → a .GoZ; false — not written
bool objToGoz(const QByteArray& obj, const QString& name, const QString& gozPath, QString* err = nullptr);
// a .GoZ → an OBJ (points, UVs, polygroups as g, polypaint as the points' colours); empty — not readable
QByteArray gozToObj(const QString& gozPath, QString* meshName = nullptr, double scale = 1);

// GoZApps/HairHarpy written (its GoZ_Info, GoZ_Config with this exe, the EDIT_COMMAND) → '' or the error
QString registerApp();
bool registered();
// these objects (name, its OBJ file) to ZBrush (that ZBrush.exe given GoZ's script; '' — GoZ's own launcher)
// → '' or a note to add ('!' — nothing sent)
QString send(const std::vector<std::pair<QString, QString>>& nameObj, const QString& zbrushExe);
// a copy of GoZ's object list (the EDIT_COMMAND's, in the inbox): each listed .GoZ written into the inbox as <name>.obj
// (scaleOf: the points' scale for a name) → the names
QStringList unpackList(const QString& listFile, const QString& inbox, const std::function<double(const QString&)>& scaleOf = {});

}  // namespace hm::goz
