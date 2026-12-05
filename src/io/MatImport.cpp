#include "io/MatImport.h"
#include "paint/Psd.h"
#include "scene/Toon.h"
#include <QBuffer>
#include <QColor>
#include <QDateTime>
#include <QObject>
#include <QPainter>
#include <QUrl>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <ufbx.h>

namespace hm::matimport {

namespace {

const QRegularExpression& picRe() { static const QRegularExpression r("\\.(png|tga|jpe?g|bmp|tiff?|psd|webp|gif)$", QRegularExpression::CaseInsensitiveOption); return r; }

// a linear colour (glTF's factors, VRM 1.0's) as the sRGB hex the library keeps
double toSrgb(double x) { x = std::clamp(x, 0.0, 1.0); return x <= 0.0031308 ? x * 12.92 : 1.055 * std::pow(x, 1 / 2.4) - 0.055; }
QString hexOf(double r, double g, double b, bool linear) {
  auto c = [&](double x) { return int(std::lround(std::clamp(linear ? toSrgb(x) : x, 0.0, 1.0) * 255)); };
  return QColor(c(r), c(g), c(b)).name(); }
QString hexOf(const QJsonArray& a, bool linear) { return hexOf(a.at(0).toDouble(1), a.at(1).toDouble(1), a.at(2).toDouble(1), linear); }

// the words of a name with where each stands in it: "T_Hair_BaseColor_4K" → T, Hair, Base, Color (camelCase split; the size /
// tile / version words at the end dropped). w — lower case
struct Word { QString w; int at = 0, end = 0; };
std::vector<Word> wordsAt(const QString& stem) {
  std::vector<Word> out; static const QRegularExpression run("[A-Za-z0-9]+");
  for (auto it = run.globalMatch(stem); it.hasNext();) { const auto m = it.next(); const QString s = m.captured(); int from = 0;
    for (int i = 1; i <= s.size(); i++) if (i == s.size() || ((s[i - 1].isLower() || s[i - 1].isDigit()) && s[i].isUpper())) {
      out.push_back({s.mid(from, i - from).toLower(), int(m.capturedStart()) + from, int(m.capturedStart()) + i}); from = i; } }
  // ("DirectX", "OpenGL" written as one word: not split at their capital)
  for (size_t i = 1; i < out.size(); i++) if ((out[i - 1].w == "direct" && out[i].w == "x") || (out[i - 1].w == "open" && out[i].w == "gl")) {
    out[i - 1].w += out[i].w; out[i - 1].end = out[i].end; out.erase(out.begin() + long(i)); i--; }
  static const QRegularExpression junk("^(\\d+k|\\d{3,5}|\\d+px|1\\d{3}|u\\d+v\\d+|v\\d+|lod\\d+|final|new|copy)$");
  while (out.size() > 1 && junk.match(out.back().w).hasMatch()) out.pop_back();
  return out;
}
QString stemOf(const QString& name) { QString n = QFileInfo(name).fileName(); n.remove(picRe()); return n; }
QStringList wordsOf(const QString& name) { QStringList l; for (const Word& w : wordsAt(stemOf(name))) l << w.w; return l; }

// the words that end a picture's name — the role they say
const std::map<QString, QString>& tokens() {
  static const std::map<QString, QString> T = [] {
    std::map<QString, QString> m;
    auto add = [&](const char* role, std::initializer_list<const char*> ws) { for (const char* w : ws) m[w] = role; };
    add("base", {"basecolor", "basecolour", "albedo", "diffuse", "diff", "dif", "col", "color", "colour", "bc", "alb", "maintex", "basemap", "base", "albedotransparency", "d", "c"});
    add("normal", {"normal", "normals", "nrm", "nor", "norm", "nmap", "normalmap", "bumpmap", "normalgl", "normaldx", "normalopengl", "normaldirectx", "n"});
    add("roughness", {"roughness", "rough", "rgh"});
    add("gloss", {"gloss", "glossiness", "smoothness"});
    add("metallic", {"metallic", "metalness", "metal", "met"});
    add("ao", {"ao", "occlusion", "ambientocclusion", "mixedao"});
    add("height", {"height", "heightmap", "displacement", "disp", "displ", "parallax", "bump"});
    add("emission", {"emissive", "emission", "emit", "em", "glow", "illum", "selfillum", "emissionmap", "e"});
    add("opacity", {"opacity", "alpha", "transparency", "cutout"});
    add("specular", {"specular", "spec", "highlight", "highcolor"});
    add("shade", {"shade", "shadecolor", "shadecolour", "shadowcolor", "shadowcolour"});
    add("shadowMask", {"shadowmask", "shadingshift", "shadow"});
    add("rim", {"rim", "rimmask", "rimlight"});
    add("outline", {"outline", "outlinewidth", "outlinemask"});
    add("sdf", {"sdf", "facesdf", "facemap", "faceshadow", "facelightmap"});
    add("matId", {"id", "matid", "materialid", "typemask", "rgid"});
    add("flow", {"flow", "flowmap"});
    add("ramp", {"ramp", "rampmap"});
    add("matcap", {"matcap", "sphere", "spheremap", "sphereadd"});
    add("metalRough", {"orm", "arm", "rma", "mra", "occlusionroughnessmetallic", "metallicroughness"});
    add("metalGloss", {"metallicgloss", "metallicglossmap"});
    add("lightmap", {"ilm", "lightmap"});
    return m; }();
  return T;
}
// the parameters of other programs' shaders, their names without '_' and lower case
const std::map<QString, QString>& paramRoles() {
  static const std::map<QString, QString> P = [] {
    std::map<QString, QString> m;
    auto add = [&](const char* role, std::initializer_list<const char*> ws) { for (const char* w : ws) m[w] = role; };
    add("base", {"maintex", "basemap", "basecolormap", "basecolortexture", "albedomap", "diffusemap", "basetex", "colormap"});
    add("normal", {"bumpmap", "normalmap", "normaltexture", "normaltex"});
    add("emission", {"emissionmap", "emissivetex", "emissivetexture", "emissionmask", "emissivemap", "emissiontex"});
    add("shade", {"shadetexture", "1stshademap", "shadowcolortex", "shadowcolortexture", "shademultiplytexture", "shadowtex", "shademap"});
    add("shadowMask", {"shadingshifttexture", "shadowstrengthmask", "set1stshadeposition", "shadowmask", "shadowmasktex", "shadowbordermask"});
    add("specular", {"sethighcolormask", "highcolortex", "highlightmask", "specularmap", "speculartex"});
    add("rim", {"rimtexture", "setrimlightmask", "rimmultiplytexture", "rimcolortex", "rimmask"});
    add("outline", {"outlinewidthtexture", "outlinesampler", "outlinewidthmask", "outlinewidthmultiplytexture", "outlinetex", "outlinemask"});
    add("metalGloss", {"metallicglossmap"});
    add("metalRough", {"metallicroughnesstexture"});
    add("ao", {"occlusionmap", "occlusiontexture", "aomap"});
    add("height", {"parallaxmap", "heightmap"});
    add("matcap", {"sphereadd", "matcaptexture", "matcapsampler", "matcaptex", "matcap"});
    add("opacity", {"alphamask", "clippingmask", "alphamap", "opacitymap"});
    add("ramp", {"ramp", "ramptex", "rampmap", "shadowramp"});
    add("matId", {"typemask", "idmap", "materialid"});
    add("sdf", {"facesdf", "sdftex", "facemap", "faceshadowmap"});
    return m; }();
  return P;
}
QString flatOf(const QString& s) { QString f = s.toLower(); f.remove(QRegularExpression("[^a-z0-9]")); return f; }
bool directXName(const QString& name) { const QStringList w = wordsOf(name); const QString f = flatOf(QFileInfo(name).completeBaseName());
  return (!w.isEmpty() && (w.last() == "dx" || w.last() == "directx")) || f.endsWith("normaldx") || f.endsWith("normaldirectx") || f.endsWith("nordx"); }

// ---- a TGA (Qt has no reader for it here): true colour, grey, colour-mapped; raw or RLE
QImage readTga(const QByteArray& d) {
  const auto* p = reinterpret_cast<const uchar*>(d.constData()); const size_t n = size_t(d.size());
  if (n < 18) return {};
  const int idLen = p[0], cmType = p[1], type = p[2], cmFirst = p[3] | p[4] << 8, cmLen = p[5] | p[6] << 8, cmBits = p[7];
  const int w = p[12] | p[13] << 8, h = p[14] | p[15] << 8, bpp = p[16], desc = p[17];
  const int base = type & 7; const bool rle = type & 8;
  if (w <= 0 || h <= 0 || (base != 1 && base != 2 && base != 3) || (bpp != 8 && bpp != 15 && bpp != 16 && bpp != 24 && bpp != 32)) return {};
  size_t off = 18 + size_t(idLen);
  auto pix = [](const uchar* q, int bits) -> QRgb {
    switch (bits) {
      case 8: return qRgb(q[0], q[0], q[0]);
      case 15: case 16: { const int v = q[0] | q[1] << 8; return qRgb(((v >> 10) & 31) * 255 / 31, ((v >> 5) & 31) * 255 / 31, (v & 31) * 255 / 31); }
      case 24: return qRgb(q[2], q[1], q[0]);
      default: return qRgba(q[2], q[1], q[0], q[3]); } };
  std::vector<QRgb> cmap;
  if (cmType == 1) { const int cb = (cmBits + 7) / 8; if (off + size_t(cmLen) * cb > n) return {};
    for (int i = 0; i < cmLen; i++) cmap.push_back(pix(p + off + size_t(i) * cb, cmBits == 32 ? 32 : cmBits == 24 ? 24 : 16)); off += size_t(cmLen) * cb; }
  const int B = (bpp + 7) / 8; const size_t total = size_t(w) * size_t(h);
  std::vector<QRgb> px; px.reserve(total);
  auto one = [&](const uchar* q) -> QRgb { if (base == 1) { const int i = (B == 1 ? q[0] : q[0] | q[1] << 8) - cmFirst; return i >= 0 && size_t(i) < cmap.size() ? cmap[size_t(i)] : qRgb(0, 0, 0); }
    if (base == 3) return qRgb(q[0], q[0], q[0]); return pix(q, bpp); };
  if (!rle) { if (off + total * B > n) return {}; for (size_t i = 0; i < total; i++) px.push_back(one(p + off + i * B)); }
  else while (px.size() < total) {
    if (off >= n) return {}; const int hd = p[off++], cnt = (hd & 127) + 1;
    if (hd & 128) { if (off + B > n) return {}; const QRgb c = one(p + off); off += B; for (int k = 0; k < cnt && px.size() < total; k++) px.push_back(c); }
    else { if (off + size_t(cnt) * B > n) return {}; for (int k = 0; k < cnt && px.size() < total; k++) px.push_back(one(p + off + size_t(k) * B)); off += size_t(cnt) * B; } }
  // (a 32-bit file whose alpha is all 0 — written without one: opaque)
  bool anyA = bpp != 32; if (!anyA) for (QRgb c : px) if (qAlpha(c)) { anyA = true; break; }
  QImage img(w, h, QImage::Format_ARGB32); const bool top = desc & 0x20, right = desc & 0x10;
  for (int y = 0; y < h; y++) { auto* row = reinterpret_cast<QRgb*>(img.scanLine(top ? y : h - 1 - y));
    for (int x = 0; x < w; x++) { QRgb c = px[size_t(y) * w + x]; if (!anyA) c |= 0xff000000u; row[right ? w - 1 - x : x] = c; } }
  return img;
}
// a PSD: its pixel layers composed bottom → top (normal blend, opacity, visibility) — a texture's file, not a painting
QImage readPsdFlat(const QString& path, QString* error) {
  int w = 0, h = 0; std::vector<paint::PsdLayer> L;
  if (!paint::readPsd(path, &w, &h, &L, error) || w <= 0 || h <= 0) return {};
  QImage out(w, h, QImage::Format_ARGB32_Premultiplied); out.fill(Qt::transparent);
  { QPainter pt(&out); for (const auto& l : L) { if (!l.visible || !l.pixels || l.image.isNull()) continue; pt.setOpacity(l.opacity); pt.drawImage(0, 0, l.image); } }
  return out.convertToFormat(QImage::Format_ARGB32);
}

}  // namespace

bool isPicture(const QString& path) { return picRe().match(path).hasMatch(); }

QImage loadPicture(const QByteArray& bytes, const QString& hint, QString* error) {
  const QString e = QFileInfo(hint).suffix().toLower();
  if (e == "tga") { QImage i = readTga(bytes); if (i.isNull() && error) *error = QStringLiteral("TGA not read: %1").arg(hint); return i; }
  QImage i; i.loadFromData(bytes); if (i.isNull()) i = readTga(bytes);   // (an embedded picture without a name: try TGA too)
  if (i.isNull() && error) *error = QStringLiteral("picture not read: %1").arg(hint);
  return i;
}
QImage loadPicture(const QString& path, QString* error) {
  const QString e = QFileInfo(path).suffix().toLower();
  if (e == "psd") return readPsdFlat(path, error);
  if (e == "tga") { QFile f(path); if (!f.open(QIODevice::ReadOnly)) { if (error) *error = QStringLiteral("can't open %1").arg(path); return {}; } return loadPicture(f.readAll(), path, error); }
  QImageReader r(path); r.setAutoTransform(true); QImage i = r.read(); if (i.isNull() && error) *error = QStringLiteral("picture not read: %1 (%2)").arg(QFileInfo(path).fileName(), r.errorString());
  return i;
}

QString roleOf(const QString& name) {
  if (name.isEmpty()) return {};
  { const auto& P = paramRoles(); QString f = flatOf(name); if (auto it = P.find(f); it != P.end()) return it->second; }
  const QStringList w = wordsOf(name); if (w.isEmpty()) return {};
  const auto& T = tokens();
  // (several channels named in one: "Normal_Roughness_Metallic" — a packed picture, kept as it is; a base colour with its alpha stays the colour)
  { std::set<QString> rs; bool base = false;
    for (const QString& x : w) if (x.size() >= 3) { const auto it = T.find(x); if (it == T.end()) continue; if (it->second == "base") base = true;
      else if (it->second == "normal" || it->second == "roughness" || it->second == "metallic" || it->second == "ao" || it->second == "height" || it->second == "gloss" || it->second == "emission") rs.insert(it->second); }
    if (rs.size() >= 2 && !base) return "packed"; }
  QString last = w.last();
  if (w.size() >= 2 && (last == "gl" || last == "dx" || last == "opengl" || last == "directx" || last == "ogl")) { const auto it = T.find(w[w.size() - 2]); if (it != T.end() && it->second == "normal") return "normal"; }
  // (one letter — "_D", "_N", "_E", "_C" — only as the last of several words)
  if (last.size() == 1 && w.size() < 2) return {};
  if (auto it = T.find(last); it != T.end()) return it->second;
  if (w.size() >= 2) if (auto it = T.find(w[w.size() - 2] + last); it != T.end()) return it->second;   // ("base color", "ambient occlusion", "shadow mask")
  if (w.size() >= 3) if (auto it = T.find(w[w.size() - 3] + w[w.size() - 2] + last); it != T.end()) return it->second;
  // (written together: "bodybasecolor", "hairnormal" — the longer words only)
  const QString f = w.join(QString());
  QString best; int bl = 0; for (const auto& [k, r] : T) if (k.size() >= 5 && k.size() > bl && f.endsWith(k)) { best = r; bl = int(k.size()); }
  return best;
}

QString roleLabel(const QString& r) {
  static const std::map<QString, QString> L = {{"base", "Base colour"}, {"normal", "Normal"}, {"emission", "Emission"}, {"opacity", "Opacity"},
    {"roughness", "Roughness"}, {"gloss", "Glossiness"}, {"metallic", "Metallic"}, {"metalRough", "AO / rough / metal (packed)"}, {"metalGloss", "Metal / gloss (packed)"},
    {"ao", "Ambient occlusion"}, {"height", "Height"}, {"specular", "Highlight mask"}, {"shade", "Shade colour"}, {"shadowMask", "Shadow mask"}, {"rim", "Rim mask"},
    {"outline", "Outline width"}, {"sdf", "Face SDF"}, {"packed", "Packed channels"}, {"matId", "Material ID"}, {"flow", "Flow"}, {"ramp", "Ramp"}, {"matcap", "Matcap"}, {"lightmap", "Light map (ILM)"}, {"other", "Other"}};
  const auto it = L.find(r); return it == L.end() ? r : it->second;
}
int slotOf(const QString& r) {
  if (r == "base") return toon::SBase; if (r == "shade") return toon::SShade; if (r == "shadowMask") return toon::SShadowMask; if (r == "specular") return toon::SSpec;
  if (r == "rim") return toon::SRim; if (r == "emission") return toon::SEmission; if (r == "normal") return toon::SNormal; if (r == "flow") return toon::SFlow;
  if (r == "sdf") return toon::SSdf; if (r == "outline") return toon::SOutline; if (r == "matId") return toon::SMatId;
  return -1;
}

QString libraryRoot() { if (qEnvironmentVariableIsSet("HH_MATLIB")) return qEnvironmentVariable("HH_MATLIB");   // (checks: a folder of their own)
  return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath("HairHarpy Materials"); }

namespace {

// ---- the pictures a file names, looked for where its program would have them: as written, next to it, in a "textures" /
// "<name>.fbm" folder beside or above it — else by its file name anywhere under the file's folder
struct Finder {
  QString dir; std::map<QString, QString> byName; bool indexed = false;
  explicit Finder(const QString& d) : dir(d) {}
  QString find(const QString& want, const QStringList& extra = {}) {
    if (want.isEmpty()) return {};
    QString w = want; w.replace('\\', '/');
    if (QFileInfo(w).isAbsolute() && QFileInfo::exists(w) && QFileInfo(w).isFile()) return QFileInfo(w).absoluteFilePath();
    const QString base = w.section('/', -1);
    QStringList tries = {QDir(dir).filePath(w), QDir(dir).filePath(base), QDir(dir).filePath("textures/" + base), QDir(dir).filePath("Textures/" + base), QDir(dir).filePath("../textures/" + base), QDir(dir).filePath("../Textures/" + base)};
    for (const QString& e : extra) tries << QDir(e).filePath(base);
    for (const QString& t : tries) if (QFileInfo(t).isFile()) return QFileInfo(t).absoluteFilePath();
    index(); const auto it = byName.find(base.toLower()); return it == byName.end() ? QString() : it->second;
  }
  // (by name without its extension: FModel names "T_Hair_D" — the file is T_Hair_D.png or .tga)
  QString findStem(const QString& stem) { index(); for (const char* e : {".png", ".tga", ".jpg", ".jpeg", ".bmp", ".tif", ".tiff", ".psd", ".webp"}) { const auto it = byName.find((stem + e).toLower()); if (it != byName.end()) return it->second; } return {}; }
  void index() { if (indexed) return; indexed = true; int n = 0;
    for (const QString& root : {dir, QFileInfo(dir).absolutePath()}) {   // (the folder and the one above it: "Materials" beside "Textures")
      QDirIterator it(root, QDir::Files, QDirIterator::Subdirectories);
      while (it.hasNext() && n < 20000) { const QString f = it.next(); n++; if (!isPicture(f)) continue; const QString k = QFileInfo(f).fileName().toLower(); if (!byName.count(k)) byName[k] = f; } } }
};

void addMap(Mat& m, const QString& role, const QString& param, const QString& file, const QString& want, const QByteArray& bytes = {}) {
  Map mp; mp.role = role.isEmpty() ? "other" : role; mp.param = param; mp.file = file; mp.bytes = bytes;
  mp.name = !file.isEmpty() ? QFileInfo(file).fileName() : want.section('/', -1).section('\\', -1);
  mp.missing = file.isEmpty() && bytes.isEmpty();
  if (mp.role == "normal") mp.directX = directXName(mp.name);
  for (const Map& o : m.maps) if (!file.isEmpty() && o.file == file) return;   // (the same picture named twice)
  // (one picture per role: a second one of the same — kept, as "other")
  for (const Map& o : m.maps) if (o.role == mp.role && mp.role != "other") { mp.role = "other"; break; }
  m.maps.push_back(mp);
}

// the values the toon shader takes from a toon material of another program (MToon, UTS, lilToon, Unreal's toon parameters)
void toonFromColours(Mat& m, const std::map<QString, QString>& cols) {
  auto get = [&](std::initializer_list<const char*> keys) { for (const char* k : keys) { const auto it = cols.find(k); if (it != cols.end()) return it->second; } return QString(); };
  const QString base = get({"color", "basecolor", "maincolor", "basecolortint", "tint", "colortint", "diffusecolor", "albedocolor"});
  if (!base.isEmpty()) m.toon["baseTint"] = base;
  const QString shade = get({"shadecolor", "1stshadecolor", "shadowcolor", "shadowcolor1", "shadowtint", "shadowcolortint"});
  if (!shade.isEmpty()) { m.toon["shadeColor"] = shade; m.toon["shadeTint"] = 1.0; m.toon["shadeHue"] = 0.0; m.toon["shadeSat"] = 1.0; m.toon["shadeVal"] = 1.0; }
  const QString rim = get({"rimcolor", "rimlightcolor", "rimtint"}); if (!rim.isEmpty()) { m.toon["rimColor"] = rim; if (QColor(rim).value() < 4) m.toon["rimOn"] = false; }   // (black: no rim)
  const QString ol = get({"outlinecolor", "outlinecolour"}); if (!ol.isEmpty()) m.toon["outlineColor"] = ol;
  const QString em = get({"emissioncolor", "emissivecolor", "emissivecolour", "emissioncolour"}); if (!em.isEmpty()) m.toon["emisColor"] = em;
  const QString hi = get({"highcolor", "speccolor", "specularcolor", "highlightcolor"}); if (!hi.isEmpty()) m.toon["specColor"] = hi;
}

bool isFModel(const QJsonObject& o);
Result readFModel(const QString& path, const QJsonObject& J);

// ---------------------------------------------------------------- FBX / OBJ (ufbx)
Result readUfbx(const QString& path) {
  Result R; R.source = QFileInfo(path).completeBaseName();
  ufbx_load_opts o{}; o.ignore_geometry = true; o.ignore_animation = true; ufbx_error err{};
  const QByteArray p8 = QDir::toNativeSeparators(path).toUtf8();
  ufbx_scene* sc = ufbx_load_file_len(p8.constData(), size_t(p8.size()), &o, &err);
  if (!sc) { R.error = QString::fromUtf8(err.description.data, int(err.description.length)); return R; }
  Finder F(QFileInfo(path).absolutePath()); const QString fbm = QFileInfo(path).absolutePath() + "/" + QFileInfo(path).completeBaseName() + ".fbm";
  auto str = [](const ufbx_string& s) { return QString::fromUtf8(s.data, int(s.length)); };
  for (size_t i = 0; i < sc->materials.count; i++) {
    const ufbx_material* M = sc->materials.data[i]; Mat m; m.name = str(M->name); if (m.name.isEmpty()) m.name = QString("Material %1").arg(i + 1);
    m.kind = M->shader_type == UFBX_SHADER_FBX_LAMBERT || M->shader_type == UFBX_SHADER_FBX_PHONG ? "FBX" : "PBR";
    std::set<const ufbx_texture*> seen;
    auto tex = [&](const ufbx_texture* t, const QString& role, const QString& param) {
      if (!t || seen.count(t)) return; seen.insert(t);
      const ufbx_texture* f = t->type == UFBX_TEXTURE_FILE || !t->file_textures.count ? t : t->file_textures.data[0];
      const QString want = str(f->relative_filename).isEmpty() ? str(f->filename) : str(f->relative_filename);
      QString file; for (const ufbx_string& s : {f->filename, f->absolute_filename, f->relative_filename}) { if (!s.length) continue; file = F.find(str(s), {fbm}); if (!file.isEmpty()) break; }
      QByteArray bytes; if (file.isEmpty() && f->content.size) bytes = QByteArray(static_cast<const char*>(f->content.data), int(f->content.size));
      QString r = role; if (r.isEmpty() || r == "other") { const QString byName = roleOf(want); if (!byName.isEmpty()) r = byName; }
      if (r == "height" && roleOf(want) == "normal") r = "normal";   // (a normal map plugged into Bump — Maya / 3ds Max often do)
      addMap(m, r, param, file, want, bytes); };
    const auto& P = M->pbr; const auto& X = M->fbx;
    tex(P.base_color.texture ? P.base_color.texture : X.diffuse_color.texture, "base", "base_color");
    tex(P.normal_map.texture ? P.normal_map.texture : X.normal_map.texture, "normal", "normal_map");
    tex(X.bump.texture, "height", "bump");
    tex(P.emission_color.texture ? P.emission_color.texture : X.emission_color.texture, "emission", "emission_color");
    tex(P.opacity.texture ? P.opacity.texture : X.transparency_color.texture, "opacity", "opacity");
    tex(P.roughness.texture, "roughness", "roughness"); tex(P.glossiness.texture, "gloss", "glossiness"); tex(P.metalness.texture, "metallic", "metalness");
    tex(P.ambient_occlusion.texture, "ao", "ambient_occlusion"); tex(P.displacement_map.texture ? P.displacement_map.texture : X.displacement.texture, "height", "displacement");
    tex(P.specular_color.texture ? P.specular_color.texture : X.specular_color.texture, "specular", "specular_color");
    for (size_t k = 0; k < M->textures.count; k++) tex(M->textures.data[k].texture, "", str(M->textures.data[k].material_prop));   // (the rest: by the file's name)
    const ufbx_vec4 dc = P.base_color.has_value ? P.base_color.value_vec4 : X.diffuse_color.value_vec4;
    if (P.base_color.has_value || X.diffuse_color.has_value) { const QString h = hexOf(dc.x, dc.y, dc.z, false); m.extra["baseColor"] = h;
      bool hasBaseMap = false; for (const Map& mp : m.maps) hasBaseMap |= mp.role == "base";
      if (!hasBaseMap) m.toon["baseTint"] = h; }   // (a plain colour: the tint; with a picture — the picture, as FBXLoader shows it)
    const ufbx_vec3 ec = (P.emission_color.has_value ? P.emission_color : X.emission_color).value_vec3; const double ef = P.emission_factor.has_value ? P.emission_factor.value_real : 1;
    if (ec.x + ec.y + ec.z > 0.01 && ef > 0) m.toon["emisColor"] = hexOf(ec.x, ec.y, ec.z, false);
    if (P.opacity.has_value && P.opacity.value_real < 1) m.extra["opacity"] = P.opacity.value_real;
    if (P.roughness.has_value) m.extra["roughness"] = P.roughness.value_real;
    if (P.metalness.has_value) m.extra["metallic"] = P.metalness.value_real;
    m.extra["shader"] = str(M->shading_model_name);
    // (a game model's FBX names its materials only — Unreal's written out by FModel beside it: "Materials\<name>.json" gives the pictures)
    if (m.maps.empty()) { const QDir d = QFileInfo(path).absoluteDir();
      for (const QString& c : {d.filePath("Materials/" + m.name + ".json"), d.filePath(m.name + ".json"), d.filePath("../Materials/" + m.name + ".json")}) {
        QFile jf(c); if (!jf.open(QIODevice::ReadOnly)) continue; const QJsonObject J = QJsonDocument::fromJson(jf.readAll()).object(); if (!isFModel(J)) continue;
        Result r2 = readFModel(c, J); if (r2.mats.empty()) continue; const Mat& u = r2.mats.front();
        m.maps = u.maps; m.kind = "Unreal"; for (const QString& k : u.toon.keys()) m.toon[k] = u.toon.value(k); for (const QString& k : u.extra.keys()) m.extra[k] = u.extra.value(k);
        m.extra["materialJson"] = QFileInfo(c).absoluteFilePath(); break; } }
    R.mats.push_back(m); }
  ufbx_free_scene(sc);
  if (R.mats.empty()) R.notes << QStringLiteral("No materials in the file");
  return R;
}

// ---------------------------------------------------------------- glTF / GLB / VRM
Result readGltf(const QString& path) {
  Result R; R.source = QFileInfo(path).completeBaseName();
  QFile f(path); if (!f.open(QIODevice::ReadOnly)) { R.error = QStringLiteral("can't open the file"); return R; }
  const QByteArray data = f.readAll(); QJsonObject G; QByteArray bin;
  if (data.startsWith("glTF")) {
    size_t off = 12; while (off + 8 <= size_t(data.size())) { quint32 len, type; std::memcpy(&len, data.constData() + off, 4); std::memcpy(&type, data.constData() + off + 4, 4);
      if (off + 8 + len > size_t(data.size())) break; const QByteArray chunk = data.mid(int(off + 8), int(len));
      if (type == 0x4E4F534A) G = QJsonDocument::fromJson(chunk).object(); else if (type == 0x004E4942) bin = chunk; off += 8 + len; }
  } else G = QJsonDocument::fromJson(data).object();
  if (G.isEmpty()) { R.error = QStringLiteral("not a glTF file"); return R; }
  const QDir dir = QFileInfo(path).absoluteDir();
  const QJsonArray buffers = G.value("buffers").toArray(), views = G.value("bufferViews").toArray(), images = G.value("images").toArray(), textures = G.value("textures").toArray(), mats = G.value("materials").toArray();
  std::map<int, QByteArray> bufData;
  auto buffer = [&](int i) -> const QByteArray& { auto it = bufData.find(i); if (it != bufData.end()) return it->second; QByteArray b; const QString uri = buffers.at(i).toObject().value("uri").toString();
    if (uri.isEmpty()) b = bin; else if (uri.startsWith("data:")) b = QByteArray::fromBase64(uri.mid(uri.indexOf(',') + 1).toLatin1()); else { QFile bf(dir.filePath(QUrl::fromPercentEncoding(uri.toUtf8()))); if (bf.open(QIODevice::ReadOnly)) b = bf.readAll(); }
    return bufData[i] = b; };
  Finder F(dir.absolutePath());
  // (a texture's picture: a file beside it, or bytes in a buffer / a data URI)
  auto image = [&](int texIndex, QString* file, QByteArray* bytes, QString* name) {
    const QJsonObject t = textures.at(texIndex).toObject(); int src = t.value("source").toInt(-1);
    if (src < 0) { const QJsonObject ex = t.value("extensions").toObject(); for (const QString& k : ex.keys()) { src = ex.value(k).toObject().value("source").toInt(-1); if (src >= 0) break; } }
    const QJsonObject im = images.at(src).toObject(); *name = im.value("name").toString();
    const QString uri = im.value("uri").toString();
    if (im.contains("bufferView")) { const QJsonObject v = views.at(im.value("bufferView").toInt()).toObject(); *bytes = buffer(v.value("buffer").toInt()).mid(v.value("byteOffset").toInt(), v.value("byteLength").toInt());
      const QString mt = im.value("mimeType").toString(); if (name->isEmpty()) *name = QString("image%1").arg(src); if (QFileInfo(*name).suffix().isEmpty()) *name += mt.contains("jpeg") ? ".jpg" : ".png"; }
    else if (uri.startsWith("data:")) { *bytes = QByteArray::fromBase64(uri.mid(uri.indexOf(',') + 1).toLatin1()); if (name->isEmpty()) *name = QString("image%1.png").arg(src); }
    else if (!uri.isEmpty()) { *file = F.find(QUrl::fromPercentEncoding(uri.toUtf8())); *name = uri.section('/', -1); } };
  auto texMap = [&](Mat& m, const QJsonValue& ref, const QString& role, const QString& param, double strength = 1) {
    if (!ref.isObject() && !ref.isDouble()) return; const int ti = ref.isObject() ? ref.toObject().value("index").toInt(-1) : ref.toInt(-1); if (ti < 0 || ti >= textures.size()) return;
    QString file, name; QByteArray bytes; image(ti, &file, &bytes, &name);
    addMap(m, role, param, file, name, bytes); if (!m.maps.empty() && m.maps.back().param == param) { m.maps.back().strength = strength; if (m.maps.back().name.isEmpty()) m.maps.back().name = name; } };
  // VRM 0.x: the MToon values by material name (extensions.VRM.materialProperties)
  std::map<QString, QJsonObject> vrm0; for (const QJsonValue& v : G.value("extensions").toObject().value("VRM").toObject().value("materialProperties").toArray()) vrm0[v.toObject().value("name").toString()] = v.toObject();
  const bool isVrm = !vrm0.empty() || G.value("extensionsUsed").toArray().contains("VRMC_vrm");
  for (int i = 0; i < mats.size(); i++) {
    const QJsonObject M = mats.at(i).toObject(); Mat m; m.name = M.value("name").toString(QString("Material %1").arg(i + 1)); m.kind = "PBR";
    const QJsonObject pbr = M.value("pbrMetallicRoughness").toObject();
    texMap(m, pbr.value("baseColorTexture"), "base", "baseColorTexture");
    if (pbr.contains("baseColorFactor")) { const QJsonArray c = pbr.value("baseColorFactor").toArray(); m.toon["baseTint"] = hexOf(c, true); if (c.at(3).toDouble(1) < 1) m.extra["opacity"] = c.at(3).toDouble(); }
    texMap(m, pbr.value("metallicRoughnessTexture"), "metalRough", "metallicRoughnessTexture");
    if (pbr.contains("metallicFactor")) m.extra["metallic"] = pbr.value("metallicFactor").toDouble(); if (pbr.contains("roughnessFactor")) m.extra["roughness"] = pbr.value("roughnessFactor").toDouble();
    const QJsonObject nt = M.value("normalTexture").toObject(); texMap(m, nt, "normal", "normalTexture", nt.value("scale").toDouble(1));
    if (nt.contains("scale")) m.toon["normalStrength"] = std::clamp(nt.value("scale").toDouble(1), 0.0, 2.0);
    texMap(m, M.value("occlusionTexture"), "ao", "occlusionTexture");
    texMap(m, M.value("emissiveTexture"), "emission", "emissiveTexture");
    { const QJsonArray e = M.value("emissiveFactor").toArray(); if (e.size() >= 3 && e[0].toDouble() + e[1].toDouble() + e[2].toDouble() > 0.001) m.toon["emisColor"] = hexOf(e, true);
      const double s = M.value("extensions").toObject().value("KHR_materials_emissive_strength").toObject().value("emissiveStrength").toDouble(0); if (s > 0) m.toon["emisIntensity"] = std::min(5.0, s); }
    if (M.contains("alphaMode")) m.extra["alphaMode"] = M.value("alphaMode"); if (M.contains("alphaCutoff")) m.extra["alphaCutoff"] = M.value("alphaCutoff"); if (M.contains("doubleSided")) m.extra["doubleSided"] = M.value("doubleSided");
    // VRM 1.0: MToon as the material's extension
    const QJsonObject mt = M.value("extensions").toObject().value("VRMC_materials_mtoon").toObject();
    if (!mt.isEmpty()) { m.kind = "MToon";
      if (mt.contains("shadeColorFactor")) { m.toon["shadeColor"] = hexOf(mt.value("shadeColorFactor").toArray(), true); m.toon["shadeTint"] = 1.0; m.toon["shadeHue"] = 0.0; m.toon["shadeSat"] = 1.0; m.toon["shadeVal"] = 1.0; }
      texMap(m, mt.value("shadeMultiplyTexture"), "shade", "shadeMultiplyTexture");
      texMap(m, mt.value("shadingShiftTexture"), "shadowMask", "shadingShiftTexture");
      // (MToon: lit where N·L + shift passes the toony step — in the half-Lambert the shader uses, the terminator at (1 − shift) / 2)
      const double shift = mt.value("shadingShiftFactor").toDouble(0), toony = mt.value("shadingToonyFactor").toDouble(0.9);
      m.toon["terminator"] = std::clamp((1 - shift) / 2, 0.02, 0.98); m.toon["shadow"] = m.toon["terminator"].toDouble(); m.toon["soft"] = std::clamp((1 - toony) / 4, 0.002, 0.2);
      texMap(m, mt.value("rimMultiplyTexture"), "rim", "rimMultiplyTexture");
      if (mt.contains("parametricRimColorFactor")) { const QJsonArray c = mt.value("parametricRimColorFactor").toArray(); const bool on = c.at(0).toDouble() + c.at(1).toDouble() + c.at(2).toDouble() > 0.001; m.toon["rimOn"] = on; if (on) m.toon["rimColor"] = hexOf(c, true); }
      else m.toon["rimOn"] = false;
      texMap(m, mt.value("matcapTexture"), "matcap", "matcapTexture");
      texMap(m, mt.value("outlineWidthMultiplyTexture"), "outline", "outlineWidthMultiplyTexture");
      const QString owm = mt.value("outlineWidthMode").toString("none"); m.toon["outlineOn"] = owm != "none";
      if (owm == "screenCoordinates") m.toon["outlineWidth"] = std::clamp(mt.value("outlineWidthFactor").toDouble(0) * 1000, 0.0, 12.0);   // (a share of the screen's height → px at 1000 px)
      else if (owm == "worldCoordinates") m.toon["outlineWidth"] = std::clamp(mt.value("outlineWidthFactor").toDouble(0) * 300, 0.3, 12.0);   // (metres: a few mm ≈ 1–2 px at a portrait's distance)
      if (mt.contains("outlineColorFactor")) m.toon["outlineColor"] = hexOf(mt.value("outlineColorFactor").toArray(), true);
      for (const QString& k : mt.keys()) if (!k.endsWith("Texture")) m.extra["mtoon." + k] = mt.value(k); }
    // VRM 0.x: MToon's Unity properties (colours as Unity keeps them — gamma)
    if (const auto v0 = vrm0.find(m.name); v0 != vrm0.end() && v0->second.value("shader").toString().contains("MToon")) { m.kind = "MToon";
      const QJsonObject fl = v0->second.value("floatProperties").toObject(), ve = v0->second.value("vectorProperties").toObject(), tx = v0->second.value("textureProperties").toObject();
      std::map<QString, QString> cols; for (const QString& k : ve.keys()) { const QJsonArray a = ve.value(k).toArray(); if (a.size() >= 3) cols[flatOf(k)] = hexOf(a, false); }
      toonFromColours(m, cols);
      for (const QString& k : tx.keys()) { const QString r = roleOf(k); texMap(m, tx.value(k), r.isEmpty() ? "other" : r, k); }
      const double shift = fl.value("_ShadeShift").toDouble(0), toony = fl.value("_ShadeToony").toDouble(0.9);
      m.toon["terminator"] = std::clamp((1 - shift) / 2, 0.02, 0.98); m.toon["shadow"] = m.toon["terminator"].toDouble(); m.toon["soft"] = std::clamp((1 - toony) / 4, 0.002, 0.2);
      const int olMode = int(fl.value("_OutlineWidthMode").toDouble(0)); m.toon["outlineOn"] = olMode != 0;
      if (olMode == 2) m.toon["outlineWidth"] = std::clamp(fl.value("_OutlineWidth").toDouble(0) * 10, 0.0, 12.0); else if (olMode == 1) m.toon["outlineWidth"] = std::clamp(fl.value("_OutlineWidth").toDouble(0) * 3, 0.3, 12.0);
      if (fl.contains("_BumpScale")) m.toon["normalStrength"] = std::clamp(fl.value("_BumpScale").toDouble(1), 0.0, 2.0);
      if (!cols.count("rimcolor") || QColor(cols["rimcolor"]).value() < 3) m.toon["rimOn"] = false;
      for (const QString& k : fl.keys()) m.extra["mtoon0." + k] = fl.value(k); }
    R.mats.push_back(m); }
  if (isVrm) R.notes << QStringLiteral("VRM: MToon's values turned into the toon shader's — the light steps, the shade colour, rim, outline");
  if (R.mats.empty()) R.notes << QStringLiteral("No materials in the file");
  return R;
}

// ---------------------------------------------------------------- Unity .mat
// (the Assets folder above it: every picture's .meta read for its guid — once per import)
Result readUnityMat(const QString& path) {
  Result R; R.source = QFileInfo(path).completeBaseName();
  QFile f(path); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) { R.error = QStringLiteral("can't open the file"); return R; }
  const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
  Mat m; m.kind = "Unity"; m.name = R.source;
  QString section, curTex; std::map<QString, QString> texGuid; std::map<QString, QString> cols; std::map<QString, double> floats;
  static const QRegularExpression keyRe("^\\s*-\\s*(?:first:\\s*\\{name:\\s*)?(\\w+)\\}?:\\s*(.*)$"), guidRe("guid:\\s*([0-9a-fA-F]+)"), colRe("r:\\s*([-0-9.eE]+),\\s*g:\\s*([-0-9.eE]+),\\s*b:\\s*([-0-9.eE]+)");
  for (const QString& raw : lines) {
    const QString l = raw.trimmed();
    if (l.startsWith("m_Name:")) { const QString n = l.mid(7).trimmed(); if (!n.isEmpty()) m.name = n; continue; }
    if (l.startsWith("m_TexEnvs:")) { section = "tex"; continue; } if (l.startsWith("m_Floats:") || l.startsWith("m_Ints:")) { section = "float"; continue; } if (l.startsWith("m_Colors:")) { section = "col"; continue; }
    if (l.startsWith("m_ShaderKeywords:")) m.extra["keywords"] = l.mid(17).trimmed();
    const auto km = keyRe.match(raw);
    if (km.hasMatch()) { const QString k = km.captured(1), rest = km.captured(2);
      if (section == "tex") { curTex = k; if (const auto g = guidRe.match(rest); g.hasMatch()) texGuid[k] = g.captured(1); }
      else if (section == "float") { bool ok = false; const double v = rest.toDouble(&ok); if (ok) floats[k] = v; }
      else if (section == "col") { if (const auto c = colRe.match(rest); c.hasMatch()) cols[k] = hexOf(c.captured(1).toDouble(), c.captured(2).toDouble(), c.captured(3).toDouble(), false); }
      continue; }
    if (section == "tex" && !curTex.isEmpty() && l.startsWith("m_Texture:")) { if (const auto g = guidRe.match(l); g.hasMatch()) texGuid[curTex] = g.captured(1); }
    if (section == "tex" && l.startsWith("second:")) { if (const auto g = guidRe.match(l); g.hasMatch() && !curTex.isEmpty()) texGuid[curTex] = g.captured(1); }
  }
  // (which shader: by its properties)
  auto has = [&](const char* k) { return floats.count(k) || cols.count(k) || texGuid.count(k); };
  if (has("_ShadeToony") || has("_ShadeTexture")) m.kind = "MToon"; else if (has("_1st_ShadeMap") || has("_BaseColor_Step")) m.kind = "UTS"; else if (has("_ShadowBorder") || has("_lilToonVersion")) m.kind = "lilToon";
  else if (has("_BaseMap")) m.kind = "URP Lit"; else if (has("_MainTex")) m.kind = "Standard";
  // (the pictures by guid: the .meta files under Assets — or around the .mat when it is not in a Unity project)
  QString root = QFileInfo(path).absolutePath(); for (QDir d(root); ; ) { if (d.dirName().compare("Assets", Qt::CaseInsensitive) == 0) { root = d.absolutePath(); break; } if (!d.cdUp()) break; }
  std::map<QString, QString> byGuid; std::set<QString> want; for (const auto& [k, g] : texGuid) if (g != "0000000000000000f000000000000000" && g != "0000000000000000e000000000000000") want.insert(g);
  if (!want.empty()) { QDirIterator it(root, {"*.meta"}, QDir::Files, QDirIterator::Subdirectories); int n = 0;
    while (it.hasNext() && n < 200000 && byGuid.size() < want.size()) { const QString mf = it.next(); n++; const QString asset = mf.left(mf.size() - 5); if (!isPicture(asset)) continue;
      QFile q(mf); if (!q.open(QIODevice::ReadOnly)) continue; const QByteArray head = q.read(400); const auto g = guidRe.match(QString::fromLatin1(head)); if (g.hasMatch() && want.count(g.captured(1))) byGuid[g.captured(1)] = asset; } }
  for (const auto& [k, g] : texGuid) { if (!want.count(g)) continue; const QString file = byGuid.count(g) ? byGuid[g] : QString(); QString r = roleOf(k); if (r.isEmpty()) r = roleOf(file);
    addMap(m, r, k, file, file.isEmpty() ? QString("guid %1 (%2)").arg(g, k) : file); }
  std::map<QString, QString> fc; for (const auto& [k, v] : cols) fc[flatOf(k)] = v; toonFromColours(m, fc);
  auto fl = [&](const char* k, double d) { const auto it = floats.find(k); return it == floats.end() ? d : it->second; };
  if (m.kind == "MToon") { const double shift = fl("_ShadeShift", 0), toony = fl("_ShadeToony", 0.9); m.toon["terminator"] = std::clamp((1 - shift) / 2, 0.02, 0.98); m.toon["shadow"] = m.toon["terminator"].toDouble(); m.toon["soft"] = std::clamp((1 - toony) / 4, 0.002, 0.2);
    m.toon["outlineOn"] = fl("_OutlineWidthMode", 0) != 0; }
  if (m.kind == "UTS") { const double step = fl("_BaseColor_Step", 0.5), feather = fl("_BaseShade_Feather", 0.0001); m.toon["terminator"] = std::clamp(step, 0.02, 0.98); m.toon["soft"] = std::clamp(feather / 2, 0.002, 0.2);
    const double step2 = fl("_ShadeColor_Step", step); m.toon["shadow"] = std::clamp(std::min(step, step2), 0.0, 0.98); m.toon["outlineWidth"] = std::clamp(fl("_Outline_Width", 1), 0.0, 12.0); }
  if (m.kind == "lilToon") { const double border = fl("_ShadowBorder", 0.5), blur = fl("_ShadowBlur", 0.1); m.toon["terminator"] = std::clamp(border, 0.02, 0.98); m.toon["shadow"] = m.toon["terminator"].toDouble(); m.toon["soft"] = std::clamp(blur / 2, 0.002, 0.2);
    m.toon["outlineOn"] = fl("_UseOutline", has("_OutlineWidth") ? 1 : 0) > 0.5 || texGuid.count("_OutlineWidthMask"); if (has("_OutlineWidth")) m.toon["outlineWidth"] = std::clamp(fl("_OutlineWidth", 0.08) * 20, 0.0, 12.0); }
  if (floats.count("_BumpScale")) m.toon["normalStrength"] = std::clamp(fl("_BumpScale", 1), 0.0, 2.0);
  for (const auto& [k, v] : floats) m.extra["f." + k] = v; for (const auto& [k, v] : cols) m.extra["c." + k] = v;
  R.mats.push_back(m);
  if (texGuid.size() && byGuid.empty() && !want.empty()) R.notes << QStringLiteral("Its pictures were not found: Unity names them by guid — the .mat must be inside the Unity project's Assets folder");
  return R;
}

// ---------------------------------------------------------------- Unreal: FModel / UModel material JSON
bool isFModel(const QJsonObject& o) { return o.value("Textures").isObject() && o.value("Parameters").isObject(); }
Result readFModel(const QString& path, const QJsonObject& J) {
  Result R; R.source = QFileInfo(path).completeBaseName();
  Mat m; m.kind = "Unreal"; m.name = R.source; m.name.remove(QRegularExpression("^MI?_"));
  const QJsonObject T = J.value("Textures").toObject(), P = J.value("Parameters").toObject();
  Finder F(QFileInfo(path).absolutePath());
  // (each texture parameter: its asset's name — "…/T_Hair_D.T_Hair_D" → T_Hair_D; the keys that are the asset's own name are
  //  FModel's repeats — a parameter's name is trusted over the picture's)
  struct Cand { QString key, asset, role; int score; };
  std::vector<Cand> cands; std::set<QString> assets;
  for (const QString& k : T.keys()) { const QString asset = T.value(k).toString().section('/', -1).section('.', 0, 0); if (asset.isEmpty()) continue;
    const bool repeat = k == asset; QString r = repeat ? QString() : roleOf(k); int score = r.isEmpty() ? 0 : paramRoles().count(flatOf(k)) ? 3 : r == "packed" ? 1 : 2;
    if (r.isEmpty()) { r = roleOf(asset); score = r.isEmpty() ? 0 : 1; }
    cands.push_back({k, asset, r.isEmpty() ? "other" : r, score}); }
  std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
  for (const Cand& c : cands) { if (assets.count(c.asset)) continue; assets.insert(c.asset);
    const QString file = F.findStem(c.asset); addMap(m, c.role, c.key, file, c.asset); }
  std::map<QString, QString> cols; const QJsonObject C = P.value("Colors").toObject();
  for (const QString& k : C.keys()) { const QJsonObject c = C.value(k).toObject(); cols[flatOf(k)] = hexOf(c.value("R").toDouble(), c.value("G").toDouble(), c.value("B").toDouble(), true); m.extra["color." + k] = cols[flatOf(k)]; }
  toonFromColours(m, cols);
  for (const QString& k : P.value("Scalars").toObject().keys()) m.extra["scalar." + k] = P.value("Scalars").toObject().value(k);
  for (const QString& k : P.value("Switches").toObject().keys()) m.extra["switch." + k] = P.value("Switches").toObject().value(k);
  const QJsonObject over = P.value("Properties").toObject().value("BasePropertyOverrides").toObject();
  if (over.contains("ShadingModel")) m.extra["shadingModel"] = over.value("ShadingModel"); if (P.contains("BlendMode")) m.extra["blendMode"] = P.value("BlendMode");
  R.mats.push_back(m);
  return R;
}

}  // namespace

// ---------------------------------------------------------------- texture files → materials
Result readTextures(const QStringList& files) {
  Result R; if (!files.isEmpty()) R.source = QFileInfo(files.first()).absoluteDir().dirName();
  struct G { QString name; std::vector<std::pair<QString, QString>> maps; };   // (role, file)
  std::map<QString, G> groups; std::vector<QString> order; std::vector<QString> unknown;
  // (the material's name: the file's name up to the words that say the role — "Hair_Body_BaseColor_4K" → "Hair_Body", "T_Hair_D" → "Hair";
  //  key — its words, lower case, to group by)
  auto nameOf = [](const QString& file, int cut, QString* key) {
    const QString stem = stemOf(file); const auto w = wordsAt(stem);
    int from = 0; if (cut > 1 && (w[0].w == "t" || w[0].w == "tex" || w[0].w == "tx")) from = 1;   // (Unreal's "T_")
    QStringList k; for (int i = from; i < cut; i++) k << w[size_t(i)].w; *key = k.join(' ');
    QString n = cut > from ? stem.mid(w[size_t(from)].at, w[size_t(cut - 1)].end - w[size_t(from)].at) : stem;
    return n.isEmpty() ? stem : n; };
  auto cutOf = [](const QString& file, const QString& role) {
    const auto w = wordsAt(stemOf(file)); const auto& T = tokens(); int cut = int(w.size());
    auto is = [&](const QString& s) { const auto it = T.find(s); return it != T.end() && it->second == role; };
    while (cut > 1) { const QString l = w[size_t(cut - 1)].w;
      if (is(l) || (role == "normal" && (l == "gl" || l == "dx" || l == "opengl" || l == "directx" || l == "ogl"))) { cut--; continue; }
      if (cut >= 3 && is(w[size_t(cut - 2)].w + l)) { cut -= 2; continue; }
      break; }
    return cut; };
  std::map<QString, QString> display;
  for (const QString& f : files) { if (!isPicture(f)) continue; const QString r = roleOf(f);
    if (r.isEmpty()) { unknown.push_back(f); continue; }
    QString k; const QString n = nameOf(f, cutOf(f, r), &k);
    if (!groups.count(k)) { order.push_back(k); groups[k].name = n; } groups[k].maps.push_back({r, f}); }
  // (a picture whose last word says nothing — "_FTM", "_HM": a group of its name without that word takes it as "other"; else a material of
  //  its own, the picture its colour)
  for (const QString& f : unknown) { const int n = int(wordsAt(stemOf(f)).size()); QString k2;
    if (n > 1) { nameOf(f, n - 1, &k2); if (groups.count(k2)) { groups[k2].maps.push_back({"other", f}); continue; } }
    QString k; const QString nm = nameOf(f, n, &k); if (!groups.count(k)) { order.push_back(k); groups[k].name = nm; } groups[k].maps.push_back({"base", f}); }
  for (const QString& k : order) { const G& g = groups[k]; Mat m; m.kind = "Textures"; m.name = g.name;
    for (const auto& [r, f] : g.maps) addMap(m, r, QString(), f, f);
    R.mats.push_back(m); }
  if (R.mats.empty()) R.notes << QStringLiteral("No pictures among the files");
  return R;
}
Result readFolder(const QString& dir) {
  // (the same file name in several subfolders — a copy in "<model>.fbm", an older one in "1": the one nearest the top)
  std::vector<std::pair<int, QString>> all; QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
  const int base = int(QDir(dir).absolutePath().count('/'));
  while (it.hasNext()) { const QString f = it.next(); const int depth = int(QFileInfo(f).absolutePath().count('/')) - base; if (depth > 2 || !isPicture(f)) continue; all.push_back({depth, f}); }
  std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second.compare(b.second, Qt::CaseInsensitive) < 0; });
  QStringList files; std::set<QString> names;
  for (const auto& [d, f] : all) if (names.insert(QFileInfo(f).fileName().toLower()).second) files << f;
  Result R = readTextures(files); R.source = QDir(dir).dirName(); return R;
}

Result readFile(const QString& path) {
  const QString e = QFileInfo(path).suffix().toLower();
  if (e == "fbx" || e == "obj") return readUfbx(path);
  if (e == "gltf" || e == "glb" || e == "vrm") return readGltf(path);
  if (e == "mat") return readUnityMat(path);
  if (e == "json") { QFile f(path); if (f.open(QIODevice::ReadOnly)) { const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(); if (isFModel(o)) return readFModel(path, o); }
    Result R; R.error = QStringLiteral("not a material JSON (FModel / UModel: \"Textures\" and \"Parameters\")"); return R; }
  if (e == "mtl") { Result R; R.error = QStringLiteral("open the .obj itself: its .mtl is read with it"); return R; }
  if (isPicture(path)) return readTextures({path});
  Result R; R.error = QStringLiteral("unknown file type: .%1").arg(e); return R;
}

// ---------------------------------------------------------------- written into the library
QJsonObject writeOut(Mat& m, const QString& dirPath, QJsonObject* source, QStringList* notes) {
  QDir dir(dirPath); dir.mkpath(".");
  QJsonObject params = m.toon; QJsonArray mapsJ;
  const QString safeMat = QString(m.name).replace(QRegularExpression("[^\\w.-]+"), "_");
  for (Map& mp : m.maps) {
    QJsonObject mj{{"role", mp.role}, {"param", mp.param}, {"name", mp.name}};
    if (mp.missing) { mj["missing"] = true; mapsJ.append(mj); if (notes) *notes << QObject::tr("%1: %2 not found").arg(m.name, mp.name); continue; }
    QString name = QFileInfo(mp.name).fileName().replace(QRegularExpression("[^\\w.-]+"), "_"); if (name.isEmpty()) name = safeMat + "_" + mp.role + ".png";
    const QString ext = QFileInfo(name).suffix().toLower();
    const bool plain = ext == "png" || ext == "jpg" || ext == "jpeg";
    const bool asPng = mp.directX || !plain;   // (TGA, PSD, TIFF, BMP…: PNG — every part of the program reads it)
    QString out = dir.filePath(asPng ? QFileInfo(name).completeBaseName() + (mp.directX ? "_GL" : "") + ".png" : name);
    const QString srcAbs = mp.file.isEmpty() ? QString() : QFileInfo(mp.file).absoluteFilePath();
    if (!srcAbs.isEmpty() && QFileInfo(srcAbs).absolutePath() == dir.absolutePath() && !asPng) out = srcAbs;   // (already in the library)
    else if (QFileInfo::exists(out)) {
      // (a file of that name there: the same picture imported again — reused; another one — a new name)
      bool same = false;
      if (!mp.bytes.isEmpty()) same = asPng || QFileInfo(out).size() == mp.bytes.size();
      else if (!asPng) same = QFileInfo(out).size() == QFileInfo(srcAbs).size();
      else same = QFileInfo(out).lastModified() >= QFileInfo(srcAbs).lastModified();
      if (!same) { const QString b = QFileInfo(out).completeBaseName(), x = QFileInfo(out).suffix(); for (int k = 2; ; k++) { const QString o2 = dir.filePath(QString("%1_%2.%3").arg(b).arg(k).arg(x)); if (!QFileInfo::exists(o2)) { out = o2; break; } } } }
    if (!QFileInfo::exists(out)) {
      bool ok = false; QString err;
      if (asPng) { QImage img = mp.bytes.isEmpty() ? loadPicture(mp.file, &err) : loadPicture(mp.bytes, mp.name, &err);
        if (!img.isNull()) { if (mp.directX) { img = img.convertToFormat(QImage::Format_ARGB32); for (int y = 0; y < img.height(); y++) { auto* r = reinterpret_cast<QRgb*>(img.scanLine(y)); for (int x = 0; x < img.width(); x++) r[x] = qRgba(qRed(r[x]), 255 - qGreen(r[x]), qBlue(r[x]), qAlpha(r[x])); } }
          ok = img.save(out, "PNG"); if (!ok) err = QObject::tr("can't write %1").arg(out); } }
      else if (!mp.bytes.isEmpty()) { QFile o(out); ok = o.open(QIODevice::WriteOnly) && o.write(mp.bytes) == mp.bytes.size(); }
      else ok = QFile::copy(srcAbs, out);
      if (!ok) { mj["error"] = err.isEmpty() ? QObject::tr("not copied") : err; mapsJ.append(mj); if (notes) *notes << QObject::tr("%1: %2 — %3").arg(m.name, mp.name, err.isEmpty() ? QObject::tr("not copied") : err); continue; } }
    mj["file"] = out; if (!mp.file.isEmpty()) mj["from"] = mp.file; if (mp.directX) mj["directX"] = true; if (mp.strength != 1) mj["strength"] = mp.strength;
    mapsJ.append(mj);
    const int s = slotOf(mp.role);
    if (s >= 0 && !params.contains(toon::slotFileKey(s))) { params[toon::slotFileKey(s)] = out;
      if (s == toon::SSdf) params["sdfOn"] = true; if (s == toon::SEmission) params["emisOn"] = true; if (s == toon::SFlow) params["anisoAxis"] = 0.0; }
  }
  if (source) { *source = QJsonObject{{"kind", m.kind}, {"maps", mapsJ}}; if (!m.extra.isEmpty()) (*source)["values"] = m.extra; }
  return params;
}

}  // namespace hm::matimport
