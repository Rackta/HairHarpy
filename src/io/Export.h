// Export of the converted meshes (the HTML version's exportText): OBJ and PLY keep the quads, glTF (one .gltf, the buffer
// inside as a data: URI — positions, smooth normals, uint32 triangles; a node per mesh) and STL are triangles. Numbers as
// the HTML version writes them (6 decimals, trailing zeros dropped).
#pragma once
#include "scene/Scene.h"
#include <QByteArray>
#include <QString>
#include <array>
#include <map>
#include <memory>
#include <vector>

namespace hm {

// flow: the hair flows' coordinates per corner (01.12, VNShader's UV3) — u across the strand 0…1, v along it from the root 0…1 (less the
// flow's phase); (−1, −1) where no flow is. Written as the FBX's second UV set "FlowCoords"
struct ExportMesh { QString name; const PolyMesh* mesh = nullptr; std::vector<std::array<float, 2>> flow = {}; std::shared_ptr<const PolyMesh> keep = {}; };   // (keep: a copy mesh points at — its material slots parted, see exportSlotOf)
// fmt: obj / gltf / ply / stl / fbx (fbxGroups — the normals type: on, 3ds Max smoothing groups; off, Maya normals:
// per corner, split at the hard edges — FBX smoothing per edge, OBJ vn)
QByteArray exportText(const QString& fmt, const std::vector<ExportMesh>& list, double scale = 1, bool fbxGroups = false);
// binary FBX 7.4 (FbxExport.cpp): polygons, edges, normals (custom / split at hard edges), smoothing, creases, UVs, materials
QByteArray exportFbx(const std::vector<ExportMesh>& list, double scale, bool smoothGroups);
// the material slot a polygon goes to in the FBX: the UV set it shows (else the first set it is in); a mesh with no sets — "" (its own
// slot: defaultUvSetName). The toon export names its parts by it, so the engines find the slots (02.12)
QString exportSlotName(const PolyMesh& m, int f);
// (02.12, the author: "a separate mesh is no way to keep a character — after the rig it is one model anyway") a UV set whose polygons
// wear more than one library instance (the brows' MI_Brows in the hair's set): the instance most of the set's polygons wear in the
// project keeps the set's name as its slot, each other one gets a slot of its own — "<set>_<instance without MI_>" (Hair_UVSet_Brows) —
// so one mesh can carry a material per instance. exportMeshes parts the slots so; the toon export names its parts the same way
std::map<QString, QString> exportSetOwners(const Scene& sc);            // (UV set → the library key most of its polygons wear)
QString exportSlotOf(const Scene& sc, const Item& it, int f, const std::map<QString, QString>& owners);   // (polygon f of it.poly; "" — no UV set)
QString exportExt(const QString& fmt);
QString exportLabel(const QString& fmt);                      // "OBJ — quads"…
// 'sel' — the selected meshes and those in the selected groups; 'all' — every visible mesh (the Topology room: its meshes
// — imported ones too, as shown, in world space)
std::vector<ExportMesh> exportMeshes(const Scene& sc, const std::vector<int>& sel, const QString& what);
// the live bridge's objects: [{ name, pos (flat), faces }]
QByteArray bridgePayload(const std::vector<ExportMesh>& list, double scale, bool replace);

}  // namespace hm
