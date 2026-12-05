// Materials made in other programs, read into HairHarpy's material library (the toon shader's materials): their name, their
// values and the pictures they use — each picture with what it is for (its role: base colour, normal, shadow…). Read from
//   · a model / scene: FBX and OBJ + MTL (through ufbx), glTF / GLB, VRM 0.x / 1.0 (MToon);
//   · Unity's .mat (Standard / URP Lit, MToon, UTS, lilToon — the pictures found by their .meta's guid);
//   · Unreal's material instances written out as JSON by FModel / UModel ("Textures" + "Parameters");
//   · texture files / a folder (Substance Painter, 3DCoat, Quixel, Poly Haven, game exports): grouped by name, the role from
//     the name's last word (_BaseColor, _Normal, _D, _N, _SDF…).
// A picture's role is known from its program's parameter where it has one, else from its file's name. The pictures are then
// written into the library's folder (Documents\HairHarpy Materials\<source>): copied, TGA / PSD turned into PNG, a DirectX
// normal map turned into OpenGL's (the shader's), the model file's embedded pictures saved.
#pragma once
#include <QByteArray>
#include <QImage>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <vector>

namespace hm::matimport {

// a picture a material uses: its role ("base", "normal", "emission", "opacity", "roughness", "gloss", "metallic", "metalRough",
// "metalGloss", "ao", "height", "specular", "shade", "shadowMask", "rim", "outline", "sdf", "matId", "flow", "ramp", "matcap",
// "lightmap", "other"), the program's parameter that named it, and where it is — a file or the bytes the model file carries
struct Map {
  QString role, param, file, name;   // name: the picture's own (a file name), for the list and the written file
  QByteArray bytes;                  // (embedded)
  bool directX = false;              // (a normal map with green down: turned into OpenGL's when written)
  double strength = 1;               // (a normal map's scale)
  bool missing = false;              // (named, not found: `name` says what was looked for)
};
struct Mat {
  QString name, kind;                // kind: "PBR", "MToon", "UTS", "lilToon", "Unity", "Unreal", "Textures"…
  QJsonObject toon;                  // the toon shader's values its own give (colours, switches, the light steps…)
  std::vector<Map> maps;
  QJsonObject extra;                 // everything else it had: colours, numbers, switches — kept with the material
};
struct Result { QString source, error; std::vector<Mat> mats; QStringList notes; };

Result readFile(const QString& path);              // by extension: fbx obj gltf glb vrm mat json
Result readTextures(const QStringList& files);     // pictures → materials by name
Result readFolder(const QString& dir);             // the pictures in a folder (and its subfolders, two levels)
bool isPicture(const QString& path);

QString roleOf(const QString& name);               // by a file's or a parameter's name; "" — not known
QString roleLabel(const QString& role);            // (for the list: "Base colour", "Normal"…)
int slotOf(const QString& role);                   // the toon slot (toon::Slot) it goes into; -1 — kept only

// a picture from a file or from bytes: what QImage reads, and TGA, PSD (its layers composed)
QImage loadPicture(const QString& path, QString* error = nullptr);
QImage loadPicture(const QByteArray& bytes, const QString& nameHint, QString* error = nullptr);

QString libraryRoot();                             // Documents\HairHarpy Materials
// the material's pictures written into dir and its parameters for the library: the toon values with each slot's picture
// (toon::slotFileKey); source — what it was (its program, its maps, its other values); notes — what could not be done
QJsonObject writeOut(Mat& m, const QString& dir, QJsonObject* source, QStringList* notes);

}  // namespace hm::matimport
