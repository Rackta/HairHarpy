// HairHarpy Toon — the project's own toon shader, kept so it can be carried into Unreal, the website and Unity (Release V2\Shader
// Plan\Shader_Plan.md). Plain data here: the parameters by module, the materials (a full set of parameters each), the instances (a
// material and the parameters changed from it), which instance each object's UV set wears — an object and a UV set, not the set alone:
// the face and the eyes may share one texture and still want two materials — the parts' roles (hair; drawn over the hair — brows,
// lashes) and the head locator (where the head is and which way it faces: no joints in HairHarpy). Kept in the project (fileRaw "toon").
// The GPU reads the parameters packed as std140 vec4s (ubo) — shaders/toon_core.glsl's Params block, the same order.
#pragma once
#include <QColor>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <array>
#include <vector>

namespace hm::toon {

// the maps a toon material reads (each optional: without it the module takes its plain value — ShadowMask 50 % gray, Highlight, Rim and
// Over hair everywhere, no Emission, the shade made from the base colour, the mesh's own normals, the strand along the UV)
enum Slot { SBase = 0, SShade, SShadowMask, SSpec, SRim, SEmission, SNormal, SFlow, SSdf, SOutline, SOverHair, SMatId, SRoughness, SMetallic, SOpacity, SFlowUV, SHairShape, SGlitter, SHeadBall, SlotCount };   // (01.12: SGlitter — the Glitter mask, where the sequins are)   // (30.11: SFlowUV — the hair flow coordinates, VNShader's UV3, baked into the set)   // (29.11: Roughness, Metallic — the Standard shader's maps; appended)
const char* slotName(int s);                  // (the exported file's suffix: BaseColor, ShadeColor, …)
// a material's own picture for a slot (a file: imported with the material or picked) — its parameter; a map painted in the UV set
// (the Paint room's layers) is used over it
const char* slotFileKey(int s);
// a SmartTexture: the Paint room's layers of a UV set for one map, composed (Photoshop's Smart Object as a texture) — "smart:<set>|<slot>"
QString smartRefOf(const QString& set, int slot);
bool smartRef(const QString& v, QString* set = nullptr, int* slot = nullptr);
bool slotSrgb(int s);                         // (colour maps read as sRGB; masks, normals, directions as they are)

// one parameter: its key in the JSON, its label, the module it belongs to, its kind and range
// kind: 'f' float, 'c' colour (colorDef), 'b' bool, 'e' a choice (enumOpts: its labels; the value — the index), 's' a file's path
struct ParamDef { const char* key; const char* label; const char* module; char kind; double lo, hi, def; const char* tip; };
const std::vector<ParamDef>& params();
QColor colorDef(const char* key);
QStringList enumOpts(const char* key);
// (29.11: the blocks in the order of the Paint room's map list, each under its group — the group's maps are painted in that order too:
//  Base colour · Relief · Shadows · Highlights · Rim · Emission · Outline · Over the hair · Surface · Light)
struct ModuleDef { const char* key; const char* name; const char* tip; const char* group = ""; };
const std::vector<ModuleDef>& modules();
// the material library (27.11): a material's shader — "standard" (lit as the viewport lights the model: colour, map, roughness, metal,
// specular — the presets clay, gold, silver… are its values) or "toon" (HairHarpy Toon: each block switched on or off by its own key —
// a new toon material has them all off but the base colour: a flat shade). A material made before the library has none: toon, its
// blocks as they were
QString shaderOf(const QJsonObject& eff);
bool moduleFor(const char* module, const QString& shader);   // (the blocks a shader shows: standard — base, surface; toon — the rest)
const char* moduleOnKey(const char* module);                  // (the block's switch: "" — none, always on)
struct Preset { const char* key; const char* label; const char* shader; QJsonObject vals; };
const std::vector<Preset>& presets();
QJsonObject applyPreset(const QJsonObject& params, const QString& key);   // (its values over the material's; the maps and the colour kept where it sets none)

// parameters: a JSON object key → value (a colour as "#rrggbb", a bool, a number, a path); missing keys — the defaults
QJsonObject defaults();
QJsonObject merged(const QJsonObject& base, const QJsonObject& over);   // (an instance's overrides over its material's)
double num(const QJsonObject& p, const char* key);
QColor col(const QJsonObject& p, const char* key);
bool flag(const QJsonObject& p, const char* key);
QString str(const QJsonObject& p, const char* key);

// the head locator: where the head is, where it faces (yaw — about Y, 0 = +Z, the front view's; pitch — up), how far it is drawn
struct Head { bool on = false; double pos[3] = {0, 0, 0}; double yaw = 0, pitch = 0, size = 20;
  void axes(double fwd[3], double up[3], double right[3]) const; };

// the viewport's light (the sun — every room, the plain shading and the shader mode alike; set by the icons at the views' top right
// corner since 27.11): 0 — behind the camera, its angles in the camera's own axes (it turns with the view); 1 — fixed in the world,
// the model turned under it shows its shadow from every side; 2 — fixed to the head locator (turns with the head; without the
// locator — the world's). yaw — about the up axis (0 — from the front, +Z / the camera; 90 — from +X / the camera's right), pitch —
// up from the horizon; bright — the source's strength (1 — as before); on — off: the colours as they are, no lighting
struct Sun { int mode = 0; double yaw = 35, pitch = 30, bright = 1; bool on = true;
  // (toward the light, unit; mode 0 needs the camera's axes — toward the camera, its up, its right — else it is the world's)
  void dir(const Head& head, double out[3], const double* camF = nullptr, const double* camU = nullptr, const double* camR = nullptr) const; };

// source: where an imported material came from — its program, file, every picture with its role, the values the shader has no
// place for (kept for the library and the export; empty — made here)
struct Material { QString id, name; QJsonObject params; QJsonObject source; };
struct Instance { QString id, name, material; QJsonObject over; QJsonObject source = {}; };   // (source: an imported material's, as Material's — 29.11 imports are instances)
struct Lib {
  std::vector<Material> mats; std::vector<Instance> insts;
  QJsonObject assign;                       // "<object id>:<UV set>" or "<object id>" → instance id
  QJsonObject roles;                        // "<object id>:<UV set>" → "hair" | "over" (absent — an ordinary part)
  QString def;                              // the instance worn where nothing is assigned
  Head head;
  Sun sun;
  QStringList textures;                     // (pictures added to the texture library by hand — the ones the materials use are listed anyway)
  static Lib fromJson(const QJsonObject& o);
  QJsonObject toJson() const;
  void ensureDefault();                     // (a material "Toon" and its instance "Toon" when there is none)
  // the base material (29.11): one Standard material, M_Default, every made or imported look its instance — the UV sets painted on a
  // model with no materials (MI_<set>), the materials an import brings, a model's own slots. Made when missing; its id
  QString baseMaterial();
  static QJsonObject baseParams();          // (its parameters: Standard, no highlight — the colour as painted)
  // an instance of the base material made from a whole set of parameters: only what differs from the base kept as its changes
  QString instanceOf(const QString& name, const QJsonObject& params, const QJsonObject& source = {});
  int unstalePainted();                     // (02.12: the instances made for painting take the base material's settings — the old frozen ones taken off; how many fixed)
  const Material* mat(const QString& id) const; Material* mat(const QString& id);
  const Instance* inst(const QString& id) const; Instance* inst(const QString& id);
  QString instFor(int obj, const QString& set) const;   // (the object's set, else the object, else the default)
  QString roleFor(int obj, const QString& set) const;   // ("hair", "over" or "")
  QJsonObject paramsOf(const QString& instId) const;    // (the material's with the instance's changes)
  QString newId(const QString& prefix) const;
  // the library's keys: "m:<id>" — a material, "i:<id>" — an instance (what a polygon wears)
  QJsonObject paramsOfKey(const QString& key) const;
  QString nameOfKey(const QString& key) const;
  bool hasKey(const QString& key) const;
  static QString prefixed(QString name, bool instance);  // (M_name / MI_name: spaces → _, the prefix added where missing)
  void normalizeNames();                                 // (every material M_…, every instance MI_…)
};

constexpr int UboVec4 = 36;   // (01.12: 32 → 36 — the glitter's P[32…34], P[35] spare)
// the std140 block: the parameters, which maps the set has (has[slot]) and the head locator's axes
std::array<float, UboVec4 * 4> ubo(const QJsonObject& p, const std::array<bool, SlotCount>& has, const Head& head);
// (02.12) ubo()'s packing as text, for the engines to pack the same parameters by name: per vec4 four expressions over a parameter's key
// ("soft"), a colour's channel ("baseTint.r", linear), "has_<slot name>" (the map is there), the head locator ("headPos.x", "headFwd.y",
// "headRight.z", "headUp.x", "headOn", "headSize"), a number, "a ? b : c" (a — a flag, on above 0.5) or "a * b". KEEP IN STEP WITH ubo()
QJsonArray uboLayout();

}  // namespace hm::toon
