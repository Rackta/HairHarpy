#include <QElapsedTimer>
#include <memory>
#include <mutex>
#include <QJsonDocument>
#include "paint/PaintDoc.h"
#include <map>
#include <set>
#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSaveFile>
#include "paint/FaceSdf.h"
#include <QSet>
#include <QUrl>
#include <QFile>
#include <atomic>
#include <thread>
#include <algorithm>
#include <cmath>

#include <QRegularExpression>
#include <QStringList>
#include <cstring>

namespace hm::paint {

namespace {
struct BlendInfo { Blend b; const char* key; const char* name; };
const BlendInfo kBlends[] = {{Blend::Normal, "normal", "Normal"}, {Blend::Multiply, "multiply", "Multiply"}, {Blend::Screen, "screen", "Screen"},
  {Blend::Overlay, "overlay", "Overlay"}, {Blend::Add, "add", "Add"}, {Blend::Subtract, "subtract", "Subtract"},
  {Blend::SoftLight, "softlight", "Soft Light"}, {Blend::Darken, "darken", "Darken"}, {Blend::Lighten, "lighten", "Lighten"},
  {Blend::ColorBurn, "colorburn", "Color Burn"}, {Blend::LinearBurn, "linearburn", "Linear Burn"}, {Blend::ColorDodge, "colordodge", "Color Dodge"},
  {Blend::HardLight, "hardlight", "Hard Light"}, {Blend::VividLight, "vividlight", "Vivid Light"}, {Blend::LinearLight, "linearlight", "Linear Light"}, {Blend::PinLight, "pinlight", "Pin Light"},
  {Blend::Difference, "difference", "Difference"}, {Blend::Exclusion, "exclusion", "Exclusion"}, {Blend::Divide, "divide", "Divide"},
  {Blend::Hue, "hue", "Hue"}, {Blend::Saturation, "saturation", "Saturation"}, {Blend::Color, "color", "Color"}, {Blend::Luminosity, "luminosity", "Luminosity"}};
struct AdjInfo { AdjustKind a; const char* key; const char* name; };
const AdjInfo kAdj[] = {{AdjustKind::BrightContrast, "bc", "Brightness / Contrast"}, {AdjustKind::HueSat, "hs", "Hue / Saturation"},
  {AdjustKind::Levels, "levels", "Levels"}, {AdjustKind::Invert, "invert", "Invert"}, {AdjustKind::Threshold, "threshold", "Threshold"},
  {AdjustKind::Posterize, "posterize", "Posterize"}, {AdjustKind::GradientMap, "gradmap", "Gradient Map"}, {AdjustKind::Curves, "curves", "Curves"}};

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
}  // namespace

const std::vector<MapInfo>& maps() {
  static const std::vector<MapInfo> M = {
    {Channel::Color, "color", QT_TRANSLATE_NOOP("QObject", "Base colour"), "BaseColor", Storage::Colour, false, qRgba(128, 128, 128, 0), QT_TRANSLATE_NOOP("QObject", "The lit colour of the surface â€” what every toon shader starts from. Its alpha can carry the cut-out (hair tips, lashes)."), QT_TRANSLATE_NOOP("QObject", "Base colour")},
    {Channel::Opacity, "opacity", QT_TRANSLATE_NOOP("QObject", "Opacity"), QT_TRANSLATE_NOOP("QObject", "Opacity"), Storage::Colour, true, qRgb(255, 255, 255), QT_TRANSLATE_NOOP("QObject", "A cut-out of its own, when it is not kept in the colour's alpha: white â€” solid, black â€” gone."), QT_TRANSLATE_NOOP("QObject", "Base colour")},
    {Channel::Height, "height", QT_TRANSLATE_NOOP("QObject", "Normal (painted as a bump)"), QT_TRANSLATE_NOOP("QObject", "Normal"), Storage::Relief, true, qRgb(128, 128, 128), QT_TRANSLATE_NOOP("QObject", "The relief painted as a bump â€” raise and lower, 50% gray is flat â€” and turned into the normal map (with the baked normals where the Bake mask lets them through). Folds, seams, stitches."), QT_TRANSLATE_NOOP("QObject", "Relief")},
    {Channel::BakeMask, "bakemask", QT_TRANSLATE_NOOP("QObject", "Bake mask"), "BakeMask", Storage::Colour, true, qRgb(0, 0, 0), QT_TRANSLATE_NOOP("QObject", "Where the normals come from the high-poly: paint white over the folds of the cloth and only they are baked and used â€” the rest of the model keeps its own smooth normals."), QT_TRANSLATE_NOOP("QObject", "Relief")},
    {Channel::Shade, "shade", QT_TRANSLATE_NOOP("QObject", "Shade colour"), "ShadeColor", Storage::Colour, false, qRgba(128, 128, 128, 0), QT_TRANSLATE_NOOP("QObject", "The shadows' tint (as Guilty Gear's SSS map): the shadow is the base colour darkened, then tinted by this map so it is not gray â€” skin warm, cloth cool. Its bottom layer is the Tint of the material the UV set wears; colours painted here tint the shadow locally."), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {Channel::ShadowMask, "shadow", QT_TRANSLATE_NOOP("QObject", "Shadow mask"), "ShadowMask", Storage::Colour, true, qRgb(128, 128, 128), QT_TRANSLATE_NOOP("QObject", "Where the light turns to shadow sooner or later (ILM green, the light map's AO, MToon's shading shift): darker â€” always in shadow (under the chin, creases), lighter â€” hard to shade. 50% gray â€” the light decides."), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {Channel::MatId, "matid", QT_TRANSLATE_NOOP("QObject", "Material ID"), QT_TRANSLATE_NOOP("QObject", "ID"), Storage::Colour, false, qRgba(0, 0, 0, 0), QT_TRANSLATE_NOOP("QObject", "Flat colours that tell the surfaces apart (skin / cloth / metal / hair): the shader picks a shadow ramp or a material by them (the light map's alpha in Genshin), other programs select by them."), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {Channel::Specular, "spec", QT_TRANSLATE_NOOP("QObject", "Highlight mask"), QT_TRANSLATE_NOOP("QObject", "Specular"), Storage::Colour, true, qRgb(0, 0, 0), QT_TRANSLATE_NOOP("QObject", "Where a highlight may show and how strong (ILM red / blue, the light map's specular): black â€” none. Metal, eyes, lips, the hair's band."), QT_TRANSLATE_NOOP("QObject", "Highlights")},
    {Channel::Flow, "flow", QT_TRANSLATE_NOOP("QObject", "Flow (hair highlight)"), QT_TRANSLATE_NOOP("QObject", "Flow"), Storage::Direction, false, qRgba(128, 128, 128, 0), QT_TRANSLATE_NOOP("QObject", "The direction the anisotropic highlight runs across â€” the stroke's own direction is written. The hair's band of light, satin."), QT_TRANSLATE_NOOP("QObject", "Highlights")},
    {Channel::Glitter, "glitter", QT_TRANSLATE_NOOP("QObject", "Glitter mask"), QT_TRANSLATE_NOOP("QObject", "Glitter"), Storage::Colour, true, qRgb(0, 0, 0), QT_TRANSLATE_NOOP("QObject", "Where the sequins and the glitter are (the material's Glitter block): white â€” flakes, black â€” none. Gray â€” fewer of them shine."), QT_TRANSLATE_NOOP("QObject", "Highlights")},
    {Channel::HeadBall, "headball", QT_TRANSLATE_NOOP("QObject", "Head ball mask"), "HeadBall", Storage::Colour, true, qRgb(255, 255, 255), QT_TRANSLATE_NOOP("QObject", "Where the shader's Round the head holds (white) — and where a part keeps the normals Topology gave it (black): a bun (Sphere), a ponytail or a braid (Tube) shaded round on its own, its own band of light, not the head's ball over it."), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {Channel::Rim, "rim", QT_TRANSLATE_NOOP("QObject", "Rim mask"), "RimMask", Storage::Colour, true, qRgb(255, 255, 255), QT_TRANSLATE_NOOP("QObject", "Where the rim light shows (MToon's rim multiply, UTS / lilToon rim mask): black â€” no rim (inside the mouth, under the hair)."), QT_TRANSLATE_NOOP("QObject", "Rim")},
    {Channel::Emission, "emission", QT_TRANSLATE_NOOP("QObject", "Emission"), QT_TRANSLATE_NOOP("QObject", "Emission"), Storage::Colour, false, qRgba(0, 0, 0, 0), QT_TRANSLATE_NOOP("QObject", "What glows by itself: eyes' sparks, lamps, magic. Black â€” nothing."), QT_TRANSLATE_NOOP("QObject", "Emission")},
    {Channel::Outline, "outline", QT_TRANSLATE_NOOP("QObject", "Outline width"), "OutlineWidth", Storage::Colour, true, qRgb(255, 255, 255), QT_TRANSLATE_NOOP("QObject", "The outline's thickness over the mesh (UTS outline width map, MToon outline width multiply, Guilty Gear's vertex alpha): black â€” no line (the lips' inside, eyelashes), white â€” the full width."), QT_TRANSLATE_NOOP("QObject", "Outline")},
    {Channel::OverHair, "overhair", QT_TRANSLATE_NOOP("QObject", "Over hair"), "OverHair", Storage::Colour, true, qRgb(255, 255, 255), QT_TRANSLATE_NOOP("QObject", "Where a part whose role is Over the hair (brows, lashes, the eyes) shows through the hair in the shader mode, and how much: white â€” fully, black â€” the hair hides it as always. Not painted â€” the whole part shows through."), QT_TRANSLATE_NOOP("QObject", "Over the hair")},
    {Channel::Roughness, "roughness", QT_TRANSLATE_NOOP("QObject", "Roughness"), QT_TRANSLATE_NOOP("QObject", "Roughness"), Storage::Colour, true, qRgb(153, 153, 153), QT_TRANSLATE_NOOP("QObject", "How rough the surface is for the Standard shader: white â€” matte, no highlight; black â€” a mirror. The ground (60 % gray) is the material's own Roughness."), QT_TRANSLATE_NOOP("QObject", "Surface")},
    {Channel::Metallic, "metallic", QT_TRANSLATE_NOOP("QObject", "Metallic"), QT_TRANSLATE_NOOP("QObject", "Metallic"), Storage::Colour, true, qRgb(0, 0, 0), QT_TRANSLATE_NOOP("QObject", "Where the surface is metal for the Standard shader: white â€” metal (the highlight takes the colour), black â€” not."), QT_TRANSLATE_NOOP("QObject", "Surface")},
    {Channel::FaceSdf, "sdf", QT_TRANSLATE_NOOP("QObject", "Face SDF"), "FaceSDF", Storage::Colour, true, qRgb(0, 0, 0), QT_TRANSLATE_NOOP("QObject", "The face's shadow as Genshin's: the base â€” the face lit, and the shadow painted at a few light angles (the slider of its list); the SDF made of them turns the shadow smoothly with the light. Painted alone."), QT_TRANSLATE_NOOP("QObject", "Face shadow")},
  };
  return M;
}
const MapInfo& mapInfo(Channel ch) { for (const MapInfo& m : maps()) if (m.ch == ch) return m; return maps().front(); }
Channel channelFromKey(const QString& key, bool* ok) { for (const MapInfo& m : maps()) if (key == QLatin1String(m.key)) { if (ok) *ok = true; return m.ch; } if (ok) *ok = false; return Channel::Color; }
QImage::Format formatOf(Channel ch) { const Storage s = mapInfo(ch).storage; return s == Storage::Colour ? QImage::Format_ARGB32 : s == Storage::Relief ? QImage::Format_Grayscale16 : QImage::Format_RGBA8888; }

namespace {
float blendCh(Blend b, float d, float s) {
  switch (b) {
    case Blend::Multiply: return d * s;
    case Blend::Screen: return 1 - (1 - d) * (1 - s);
    case Blend::Overlay: return d < 0.5f ? 2 * d * s : 1 - 2 * (1 - d) * (1 - s);
    case Blend::Add: return clamp01(d + s);
    case Blend::Subtract: return clamp01(d - s);
    case Blend::SoftLight: return s < 0.5f ? d - (1 - 2 * s) * d * (1 - d) : d + (2 * s - 1) * (std::sqrt(d) - d);
    case Blend::Darken: return std::min(d, s);
    case Blend::Lighten: return std::max(d, s);
    case Blend::ColorBurn: return d >= 1 ? 1 : s <= 0 ? 0 : 1 - std::min(1.f, (1 - d) / s);
    case Blend::LinearBurn: return clamp01(d + s - 1);
    case Blend::ColorDodge: return d <= 0 ? 0 : s >= 1 ? 1 : std::min(1.f, d / (1 - s));
    case Blend::HardLight: return s < 0.5f ? 2 * d * s : 1 - 2 * (1 - d) * (1 - s);
    case Blend::VividLight: return s < 0.5f ? blendCh(Blend::ColorBurn, d, 2 * s) : blendCh(Blend::ColorDodge, d, 2 * s - 1);
    case Blend::LinearLight: return clamp01(d + 2 * s - 1);
    case Blend::PinLight: return s < 0.5f ? std::min(d, 2 * s) : std::max(d, 2 * s - 1);
    case Blend::Difference: return std::abs(d - s);
    case Blend::Exclusion: return d + s - 2 * d * s;
    case Blend::Divide: return s <= 0 ? 1 : std::min(1.f, d / s);
    default: return s;
  }
}
// the modes that work on a colour as a whole (the W3C compositing formulas: the tone, the saturation and the lightness told apart)
inline float lumOf(const float c[3]) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }
inline float satOf(const float c[3]) { return std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]}); }
void setLum(float c[3], float l) {
  const float d = l - lumOf(c); for (int i = 0; i < 3; i++) c[i] += d;
  const float L = lumOf(c), n = std::min({c[0], c[1], c[2]}), x = std::max({c[0], c[1], c[2]});
  if (n < 0) for (int i = 0; i < 3; i++) c[i] = L + (c[i] - L) * L / std::max(1e-6f, L - n);
  if (x > 1) for (int i = 0; i < 3; i++) c[i] = L + (c[i] - L) * (1 - L) / std::max(1e-6f, x - L);
}
void setSat(float c[3], float s) {
  int mx = 0, mn = 0; for (int i = 1; i < 3; i++) { if (c[i] > c[mx]) mx = i; if (c[i] < c[mn]) mn = i; } if (mx == mn) { c[0] = c[1] = c[2] = 0; return; }
  const int md = 3 - mx - mn; const float lo = c[mn], hi = c[mx];
  c[md] = (c[md] - lo) * s / (hi - lo); c[mx] = s; c[mn] = 0;
}
void blendPx(Blend b, const float d[3], const float s[3], float o[3]) {
  switch (b) {
    case Blend::Hue: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; setSat(o, satOf(d)); setLum(o, lumOf(d)); break;
    case Blend::Saturation: o[0] = d[0]; o[1] = d[1]; o[2] = d[2]; setSat(o, satOf(s)); setLum(o, lumOf(d)); break;
    case Blend::Color: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; setLum(o, lumOf(d)); break;
    case Blend::Luminosity: o[0] = d[0]; o[1] = d[1]; o[2] = d[2]; setLum(o, lumOf(s)); break;
    default: for (int i = 0; i < 3; i++) o[i] = blendCh(b, d[i], s[i]);
  }
}

void rgb2hsl(float r, float g, float b, float& h, float& s, float& l) {
  const float mx = std::max({r, g, b}), mn = std::min({r, g, b}); l = (mx + mn) / 2; const float d = mx - mn;
  if (d < 1e-6f) { h = 0; s = 0; return; }
  s = l > 0.5f ? d / (2 - mx - mn) : d / (mx + mn);
  h = mx == r ? (g - b) / d + (g < b ? 6 : 0) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4; h /= 6;
}
float hue2c(float p, float q, float t) { if (t < 0) t += 1; if (t > 1) t -= 1; if (t < 1.f / 6) return p + (q - p) * 6 * t; if (t < 0.5f) return q; if (t < 2.f / 3) return p + (q - p) * (2.f / 3 - t) * 6; return p; }
void hsl2rgb(float h, float s, float l, float& r, float& g, float& b) {
  if (s < 1e-6f) { r = g = b = l; return; }
  const float q = l < 0.5f ? l * (1 + s) : l + s - l * s, p = 2 * l - q; r = hue2c(p, q, h + 1.f / 3); g = hue2c(p, q, h); b = hue2c(p, q, h - 1.f / 3);
}
}  // namespace

const std::vector<Blend>& blendOrder() {
  static const std::vector<Blend> o = {Blend::Normal, Blend::Darken, Blend::Multiply, Blend::ColorBurn, Blend::LinearBurn, Blend::Subtract, Blend::Lighten, Blend::Screen, Blend::ColorDodge, Blend::Add,
    Blend::Overlay, Blend::SoftLight, Blend::HardLight, Blend::VividLight, Blend::LinearLight, Blend::PinLight, Blend::Difference, Blend::Exclusion, Blend::Divide, Blend::Hue, Blend::Saturation, Blend::Color, Blend::Luminosity};
  return o;
}
float Layer::toneAt(const std::vector<QPointF>& P, float x) {
  x = clamp01(x); const size_t n = P.size(); if (n < 2) return x;
  if (x <= P.front().x()) return clamp01(float(P.front().y())); if (x >= P.back().x()) return clamp01(float(P.back().y()));
  // (monotone cubic, Fritschâ€“Carlson: through every point, no overshoot between them)
  std::vector<double> d(n - 1), m(n);
  for (size_t i = 0; i + 1 < n; i++) d[i] = (P[i + 1].y() - P[i].y()) / std::max(1e-6, P[i + 1].x() - P[i].x());
  m[0] = d[0]; m[n - 1] = d[n - 2]; for (size_t i = 1; i + 1 < n; i++) m[i] = d[i - 1] * d[i] <= 0 ? 0 : (d[i - 1] + d[i]) / 2;
  for (size_t i = 0; i + 1 < n; i++) { if (std::abs(d[i]) < 1e-9) { m[i] = m[i + 1] = 0; continue; } const double a = m[i] / d[i], b = m[i + 1] / d[i], h = a * a + b * b; if (h > 9) { const double t = 3 / std::sqrt(h); m[i] = t * a * d[i]; m[i + 1] = t * b * d[i]; } }
  size_t k = 0; while (k + 2 < n && x > P[k + 1].x()) k++;
  const double h = std::max(1e-6, P[k + 1].x() - P[k].x()), t = (x - P[k].x()) / h, t2 = t * t, t3 = t2 * t;
  return clamp01(float((2 * t3 - 3 * t2 + 1) * P[k].y() + (t3 - 2 * t2 + t) * h * m[k] + (-2 * t3 + 3 * t2) * P[k + 1].y() + (t3 - t2) * h * m[k + 1]));
}
std::vector<float> Document::gradientLut(const std::vector<std::pair<float, QColor>>& stopsIn) {
  std::vector<std::pair<float, QColor>> st = stopsIn; if (st.empty()) st = {{0.f, QColor(0, 0, 0)}, {1.f, QColor(255, 255, 255)}};
  std::stable_sort(st.begin(), st.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  std::vector<float> lut(256 * 3);
  for (int i = 0; i < 256; i++) { const float t = i / 255.f; size_t k = 0; while (k + 1 < st.size() && st[k + 1].first <= t) k++;
    QColor c = st[k].second;
    if (t < st.front().first) c = st.front().second;
    else if (k + 1 < st.size()) { const float span = st[k + 1].first - st[k].first, u = span > 1e-6f ? (t - st[k].first) / span : 0; const QColor &a = st[k].second, &b = st[k + 1].second;
      lut[size_t(i) * 3] = float(a.redF() + (b.redF() - a.redF()) * u); lut[size_t(i) * 3 + 1] = float(a.greenF() + (b.greenF() - a.greenF()) * u); lut[size_t(i) * 3 + 2] = float(a.blueF() + (b.blueF() - a.blueF()) * u); continue; }
    lut[size_t(i) * 3] = float(c.redF()); lut[size_t(i) * 3 + 1] = float(c.greenF()); lut[size_t(i) * 3 + 2] = float(c.blueF()); }
  return lut;
}
QString blendName(Blend b) { for (auto& i : kBlends) if (i.b == b) return QString::fromLatin1(i.name); return "Normal"; }
QString blendKey(Blend b) { for (auto& i : kBlends) if (i.b == b) return QString::fromLatin1(i.key); return "normal"; }
Blend blendFromKey(const QString& k) { for (auto& i : kBlends) if (k == QLatin1String(i.key)) return i.b; return Blend::Normal; }
QString adjustName(AdjustKind a) { for (auto& i : kAdj) if (i.a == a) return QString::fromLatin1(i.name); return "Adjustment"; }
QString adjustKey(AdjustKind a) { for (auto& i : kAdj) if (i.a == a) return QString::fromLatin1(i.key); return "bc"; }
AdjustKind adjustFromKey(const QString& k) { for (auto& i : kAdj) if (k == QLatin1String(i.key)) return i.a; return AdjustKind::BrightContrast; }

void Document::adjustDefaults(AdjustKind k, float& p1, float& p2, float& p3) {
  p1 = p2 = p3 = 0;
  switch (k) {
    case AdjustKind::Levels: p1 = 0; p2 = 1; p3 = 1; break;
    case AdjustKind::Threshold: p1 = 0.5f; break;
    case AdjustKind::Posterize: p1 = 4; break;
    default: break;
  }
}

void Document::reset(int w, int h) { w_ = w; h_ = h; layers_.clear(); nextId_ = 1; saved_.clear(); set_.clear(); sets_.clear(); dir_.clear(); loaded_.clear(); }

Layer* Document::layer(int id) { for (auto& l : layers_) if (l.id == id) return &l; return nullptr; }
const Layer* Document::layer(int id) const { for (auto& l : layers_) if (l.id == id) return &l; return nullptr; }
int Document::indexOf(int id) const { for (size_t i = 0; i < layers_.size(); i++) if (layers_[i].id == id) return int(i); return -1; }

// a blank picture of a map at a size (a sheet in a set that is not shown)
static QImage blankOf(Channel ch, int w, int h) {
  QImage im;
  if (mapInfo(ch).storage == Storage::Colour) { im = QImage(w, h, QImage::Format_ARGB32); im.fill(Qt::transparent); }
  else if (ch == Channel::Height) { im = QImage(w, h, QImage::Format_Grayscale16); for (int y = 0; y < h; y++) { quint16* p = reinterpret_cast<quint16*>(im.scanLine(y)); std::fill(p, p + w, quint16(32768)); } }
  else { im = QImage(w, h, QImage::Format_RGBA8888); im.fill(QColor(128, 128, 128, 0)); }
  return im;
}
// (a picture with nothing in it: colour â€” every texel clear; the relief â€” every texel at 32768; a direction â€” no coverage)
static bool emptyImg(const QImage& im) {
  if (im.isNull()) return true;
  if (im.format() == QImage::Format_ARGB32) { for (int y = 0; y < im.height(); y++) { const QRgb* p = reinterpret_cast<const QRgb*>(im.constScanLine(y)); for (int x = 0; x < im.width(); x++) if (qAlpha(p[x])) return false; } return true; }
  if (im.format() == QImage::Format_Grayscale16) { for (int y = 0; y < im.height(); y++) { const quint16* p = reinterpret_cast<const quint16*>(im.constScanLine(y)); for (int x = 0; x < im.width(); x++) if (p[x] != 32768) return false; } return true; }
  if (im.format() == QImage::Format_RGBA8888) { for (int y = 0; y < im.height(); y++) { const uchar* p = im.constScanLine(y); for (int x = 0; x < im.width(); x++) if (p[x * 4 + 3]) return false; } return true; }
  return false;
}
QImage Document::blank(Channel ch) const {
  QImage im;
  if (mapInfo(ch).storage == Storage::Colour) { im = QImage(w_, h_, QImage::Format_ARGB32); im.fill(Qt::transparent); }
  else if (ch == Channel::Height) { im = QImage(w_, h_, QImage::Format_Grayscale16); for (int y = 0; y < h_; y++) { quint16* p = reinterpret_cast<quint16*>(im.scanLine(y)); std::fill(p, p + w_, quint16(32768)); } }
  else { im = QImage(w_, h_, QImage::Format_RGBA8888); im.fill(QColor(128, 128, 128, 0)); }
  return im;
}

Layer& Document::push(Layer l, int above) {
  l.id = nextId_++;
  size_t at = layers_.size();
  if (above >= 0) { const int i = indexOf(above); if (i >= 0) { at = size_t(i) + 1; l.parent = layers_[i].parent; } }
  return *layers_.insert(layers_.begin() + at, std::move(l));
}

// a name not taken yet: "<base><sep><n>" with the smallest n free â€” a layer deleted gives its number back (Layer 3 deleted: the next
// new one is Layer 3 again, not Layer 4)
QString Document::freeName(const QString& base, const QString& sep) const {
  for (int n = 1;; n++) { const QString name = base + sep + QString::number(n); bool taken = false; for (const Layer& l : layers_) if (l.name == name) { taken = true; break; } if (!taken) return name; }
}
// a name from where the layer lies and what it is: the layers under it in its group give the stem â€” what their names begin with alike
// (Sleeves + SleevesColor â†’ Sleeves), or the nearest named one's name; its blend or kind gives the tag (Overlay â†’ Over, a Gradient Map â†’
// GM); then _n, the first free: SleevesOver_1
QString Document::smartName(int id) const {
  const int at = indexOf(id); if (at < 0) return {}; const Layer& me = layers_[size_t(at)];
  static const QRegularExpression plain("^(Layer|Fill|Group|Bump|Flow|Paint) ?\\d*$");   // (a name the program gave: it says nothing)
  QStringList under;
  for (int i = at - 1; i >= 0 && under.size() < 2; i--) { const Layer& l = layers_[size_t(i)]; if (l.parent != me.parent || (l.kind != LayerKind::Group && l.channel != me.channel)) continue;
    if (l.name.isEmpty() || plain.match(l.name).hasMatch()) continue; under << l.name; }
  QString stem;
  if (under.size() == 2) { int n = 0; while (n < under[0].size() && n < under[1].size() && under[0][n] == under[1][n]) n++; if (n >= 3) stem = under[0].left(n); }
  if (stem.isEmpty() && !under.isEmpty()) stem = under[0];
  if (stem.isEmpty()) stem = set_.isEmpty() ? QStringLiteral("Layer") : set_;      // (nothing named under it: the UV set painted)
  stem.remove(QRegularExpression("[\\s_\\-]*\\d*$"));          // (no number at its end)
  { QString s; bool up = false; for (const QChar c : stem) { if (c.isSpace()) { up = true; continue; } s += up ? c.toUpper() : c; up = false; } stem = s; }   // (its words joined: Model texture â†’ ModelTexture)
  for (const char* t : {"Over", "Soft", "Hard", "Mult", "Screen", "Add", "Color", "Hue", "Sat", "Lum", "GM", "HS", "BC", "Levels", "Fill", "Grp", "Paint"}) if (stem.size() > int(std::strlen(t)) + 2 && stem.endsWith(QLatin1String(t))) { stem.chop(int(std::strlen(t))); break; }
  QString tag;
  if (me.kind == LayerKind::Group) tag = "Grp";
  else if (me.kind == LayerKind::Adjust) tag = me.adjust == AdjustKind::GradientMap ? "GM" : me.adjust == AdjustKind::HueSat ? "HS" : me.adjust == AdjustKind::BrightContrast ? "BC" : me.adjust == AdjustKind::Levels ? "Levels" : "Adj";
  else switch (me.blend) {
    case Blend::Overlay: tag = "Over"; break; case Blend::SoftLight: tag = "Soft"; break; case Blend::HardLight: tag = "Hard"; break; case Blend::Multiply: tag = "Mult"; break;
    case Blend::Screen: tag = "Screen"; break; case Blend::Add: tag = "Add"; break; case Blend::Color: tag = "Color"; break; case Blend::Hue: tag = "Hue"; break;
    case Blend::Saturation: tag = "Sat"; break; case Blend::Luminosity: tag = "Lum"; break; case Blend::Normal: tag = me.kind == LayerKind::Fill ? "Fill" : "Paint"; break;
    default: tag = blendName(me.blend).remove(' '); break; }
  for (int n = 1;; n++) { const QString name = stem + tag + "_" + QString::number(n); bool taken = false; for (const Layer& l : layers_) if (l.id != id && l.name == name) { taken = true; break; } if (!taken) return name; }
}
// the topmost shown paint layer of the map that has paint at a texel (its mask counted) â€” what a click on the model means; âˆ’1: none
int Document::layerAt(Channel ch, int x, int y) const {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return -1;
  for (int i = int(layers_.size()) - 1; i >= 0; i--) { const Layer& l = layers_[size_t(i)];
    const QImage* im = l.kind == LayerKind::Paint ? l.mapImg(ch) : nullptr;   // (its own map or a sheet of it)
    if (!im || !l.visible || im->isNull() || im->format() != QImage::Format_ARGB32 || im->width() <= x || im->height() <= y) continue;
    bool shown = true; for (int p = l.parent; p >= 0;) { const Layer* g = layer(p); if (!g) break; if (!g->visible) { shown = false; break; } p = g->parent; } if (!shown) continue;
    int a = qAlpha(reinterpret_cast<const QRgb*>(im->constScanLine(y))[x]); if (l.maskOn && !l.mask.isNull()) a = a * l.mask.constScanLine(y)[x] / 255;
    if (a * l.opacity >= 8) return l.id; }
  return -1;
}
// a paint layer with nothing painted in the UV set shown (no pixels at all, or every one of them clear) â€” asked often: kept by the picture's key
bool Document::isBlank(const Layer& l) const {
  if (l.kind != LayerKind::Paint) return false; if (l.image.isNull()) return true;
  if (l.image.format() != QImage::Format_ARGB32) return false;
  const qint64 key = l.image.cacheKey(); auto f = blank_.find(l.id); if (f != blank_.end() && f->second.first == key) return f->second.second;
  bool any = false; for (int y = 0; y < l.image.height() && !any; y++) { const QRgb* p = reinterpret_cast<const QRgb*>(l.image.constScanLine(y)); for (int x = 0; x < l.image.width(); x++) if (qAlpha(p[x])) { any = true; break; } }
  blank_[l.id] = {key, !any}; return !any;
}
// one layer shown alone (solo): it, the groups it lies in, what lies in it
bool Document::soloLets(const Layer& l) const {
  if (solo < 0 || l.id == solo) return true;
  for (int p = l.parent; p >= 0;) { if (p == solo) return true; const Layer* g = layer(p); p = g ? g->parent : -1; }
  const Layer* s = layer(solo); for (int p = s ? s->parent : -1; p >= 0;) { if (p == l.id) return true; const Layer* g = layer(p); p = g ? g->parent : -1; }
  return false;
}

int Document::addPaint(Channel ch, const QString& name, int above) {
  Layer l; l.kind = LayerKind::Paint; l.channel = ch; l.image = blank(ch);
  if (ch == Channel::Height) l.blend = Blend::Add;
  l.name = name.isEmpty() ? freeName(QString(ch == Channel::Color ? "Layer" : ch == Channel::Height ? "Bump" : ch == Channel::Flow ? "Flow" : mapInfo(ch).name)) : name;
  return push(std::move(l), above).id;
}
int Document::addFill(Channel ch, const QColor& c, const QString& name, int above) {
  Layer l; l.kind = LayerKind::Fill; l.channel = ch; l.fill = c; if (ch == Channel::Height) l.blend = Blend::Add;
  l.name = name.isEmpty() ? freeName("Fill") : name;
  return push(std::move(l), above).id;
}
int Document::addAdjust(AdjustKind k, const QString& name, int above, Channel ch) {
  Layer l; l.kind = LayerKind::Adjust; l.channel = mapInfo(ch).storage == Storage::Colour ? ch : Channel::Color; l.adjust = k; adjustDefaults(k, l.p1, l.p2, l.p3);
  l.name = name.isEmpty() ? adjustName(k) : name;
  return push(std::move(l), above).id;
}
int Document::addGroup(const QString& name, int above) {
  Layer l; l.kind = LayerKind::Group; l.name = name.isEmpty() ? freeName("Group") : name;
  return push(std::move(l), above).id;
}

int Document::duplicate(int id) {
  const Layer* s = layer(id); if (!s || s->kind == LayerKind::Group) return -1;
  Layer l = *s; l.name += " copy"; if (!l.image.isNull()) l.image = l.image.copy(); if (!l.mask.isNull()) l.mask = l.mask.copy();
  for (auto& [k, p] : l.other) { if (!p.image.isNull()) p.image = p.image.copy(); if (!p.mask.isNull()) p.mask = p.mask.copy(); }
  for (auto& [c, sh] : l.sheets) { if (!sh.image.isNull()) sh.image = sh.image.copy(); for (auto& [k, im] : sh.other) if (!im.isNull()) im = im.copy(); }
  return push(std::move(l), id).id;
}

void Document::remove(int id) {
  std::vector<int> kill{id};
  for (size_t i = 0; i < kill.size(); i++) for (auto& l : layers_) if (l.parent == kill[i]) kill.push_back(l.id);
  layers_.erase(std::remove_if(layers_.begin(), layers_.end(), [&](const Layer& l) { return std::find(kill.begin(), kill.end(), l.id) != kill.end(); }), layers_.end());
  if (solo >= 0 && !layer(solo)) solo = -1;   // (the layer shown alone is gone: everything is shown again, not nothing)
}

void Document::restoreLayers(std::vector<Layer> ls) {
  // (a UV set read from the folder since the list was kept: a layer in both keeps those pixels â€” the kept list has none there)
  for (Layer& l : ls) if (const Layer* now = layer(l.id)) { for (const auto& [k, p] : now->other) if (k != set_ && !l.other.count(k)) l.other.emplace(k, p);
    for (const auto& [c, sh] : now->sheets) { const auto mine = l.sheets.find(c); if (mine == l.sheets.end()) continue; for (const auto& [k, im] : sh.other) if (k != set_ && !mine->second.other.count(k)) mine->second.other.emplace(k, im); } }
  layers_ = std::move(ls);
  if (solo >= 0 && !layer(solo)) solo = -1;
  cacheTiles_.clear(); cacheLayer_ = -1;
}

void Document::move(int id, int delta) {
  int i = indexOf(id); if (i < 0 || !delta) return;
  const int par = layers_[i].parent, dir = delta > 0 ? 1 : -1;
  for (int n = 0; n < std::abs(delta); n++) {
    int j = i + dir; while (j >= 0 && j < int(layers_.size()) && layers_[j].parent != par) j += dir;   // (the neighbour on the same level)
    if (j < 0 || j >= int(layers_.size())) break;
    std::swap(layers_[i], layers_[j]); i = j;
  }
}

bool Document::mergeDown(int id, int* into) {
  const int i = indexOf(id); if (i <= 0) return false;
  Layer& top = layers_[i]; int j = i - 1; while (j >= 0 && layers_[j].parent != top.parent) j--;
  if (j < 0) return false;
  Layer& low = layers_[j];
  if (top.kind != LayerKind::Paint || low.kind != LayerKind::Paint || top.channel != low.channel || mapInfo(top.channel).storage != Storage::Colour || top.image.isNull() || low.image.isNull()) return false;
  // (the upper picture b â€” by its mask m, when it has one â€” onto the lower one a, in place: a is the layer's own image, so
  // what is merged stays in it. It was a copy before, and the merged picture was dropped with it)
  auto onto = [&top](QImage& a, const QImage& b, const QImage& m) {
    const int W = std::min(a.width(), b.width()), H = std::min(a.height(), b.height());
    const bool masked = top.maskOn && !m.isNull() && m.width() >= W && m.height() >= H;
    for (int y = 0; y < H; y++) { QRgb* d = reinterpret_cast<QRgb*>(a.scanLine(y)); const QRgb* s = reinterpret_cast<const QRgb*>(b.constScanLine(y)); const uchar* mk = masked ? m.constScanLine(y) : nullptr;
      for (int x = 0; x < W; x++) {
        float sa = qAlpha(s[x]) / 255.f * top.opacity; if (mk) sa *= mk[x] / 255.f;
        const float da = qAlpha(d[x]) / 255.f, oa = sa + da * (1 - sa); if (oa < 1e-6f) continue;
        float c[3] = {qRed(s[x]) / 255.f, qGreen(s[x]) / 255.f, qBlue(s[x]) / 255.f}, dc[3] = {qRed(d[x]) / 255.f, qGreen(d[x]) / 255.f, qBlue(d[x]) / 255.f}, o[3];
        float bl[3]; blendPx(top.blend, dc, c, bl);
        for (int k = 0; k < 3; k++) o[k] = ((1 - sa) * da * dc[k] + sa * ((1 - da) * c[k] + da * bl[k])) / oa;
        d[x] = qRgba(int(o[0] * 255 + 0.5f), int(o[1] * 255 + 0.5f), int(o[2] * 255 + 0.5f), int(oa * 255 + 0.5f));
      } } };
  onto(low.image, top.image, top.mask);
  for (auto& [set, px] : top.other) {     // (the other UV sets' pixels of the upper layer: merged the same way, not thrown away with it)
    if (px.image.isNull()) continue;
    Layer::Pixels& lp = low.other[set];
    if (lp.image.isNull()) { lp.image = QImage(px.image.size(), px.image.format()); lp.image.fill(Qt::transparent); }
    if (lp.image.format() == px.image.format()) onto(lp.image, px.image, px.mask);
  }
  // (the upper layer's other maps: onto the lower one's â€” its own map or a sheet, made where it has none; Normal, the relief added)
  auto sheetOnto = [&top](QImage& a, const QImage& b, const QImage& m) {
    const int W = std::min(a.width(), b.width()), H = std::min(a.height(), b.height()); const bool masked = top.maskOn && !m.isNull() && m.width() >= W && m.height() >= H;
    if (a.format() == QImage::Format_Grayscale16 && b.format() == QImage::Format_Grayscale16) { for (int y = 0; y < H; y++) { quint16* d = reinterpret_cast<quint16*>(a.scanLine(y)); const quint16* s = reinterpret_cast<const quint16*>(b.constScanLine(y)); const uchar* mk = masked ? m.constScanLine(y) : nullptr;
        for (int x = 0; x < W; x++) { const float k = top.opacity * (mk ? mk[x] / 255.f : 1.f); d[x] = quint16(std::clamp(int(d[x]) + int((int(s[x]) - 32768) * k), 0, 65535)); } } return; }
    if (a.format() != QImage::Format_ARGB32 || b.format() != QImage::Format_ARGB32) return;
    for (int y = 0; y < H; y++) { QRgb* d = reinterpret_cast<QRgb*>(a.scanLine(y)); const QRgb* s = reinterpret_cast<const QRgb*>(b.constScanLine(y)); const uchar* mk = masked ? m.constScanLine(y) : nullptr;
      for (int x = 0; x < W; x++) { float sa = qAlpha(s[x]) / 255.f * top.opacity; if (mk) sa *= mk[x] / 255.f; const float da = qAlpha(d[x]) / 255.f, oa = sa + da * (1 - sa); if (oa < 1e-6f) continue;
        auto mix = [&](int sc, int dc) { return int(((sc / 255.f) * sa + (dc / 255.f) * da * (1 - sa)) / oa * 255 + 0.5f); };
        d[x] = qRgba(mix(qRed(s[x]), qRed(d[x])), mix(qGreen(s[x]), qGreen(d[x])), mix(qBlue(s[x]), qBlue(d[x])), int(oa * 255 + 0.5f)); } } };
  for (auto& [c, sh] : top.sheets) {
    if (!sh.image.isNull()) { QImage* a = low.mapImg(c); if (!a) a = &low.sheets[c].image; if (a->isNull()) *a = blankOf(c, sh.image.width(), sh.image.height()); sheetOnto(*a, sh.image, top.mask); }
    for (auto& [set, im] : sh.other) { if (im.isNull()) continue; QImage* a = nullptr;
      if (c == low.channel) { Layer::Pixels& lp = low.other[set]; if (lp.image.isNull()) lp.image = blankOf(c, im.width(), im.height()); a = &lp.image; }
      else { QImage& t = low.sheets[c].other[set]; if (t.isNull()) t = blankOf(c, im.width(), im.height()); a = &t; }
      const auto tm = top.other.find(set); sheetOnto(*a, im, tm != top.other.end() ? tm->second.mask : QImage()); } }
  if (into) *into = low.id;
  if (solo == top.id) solo = -1;
  layers_.erase(layers_.begin() + i);
  return true;
}

void Document::addMask(int id, bool white) {
  Layer* l = layer(id); if (!l || !l->mask.isNull()) return;
  l->mask = QImage(w_, h_, QImage::Format_Grayscale8); l->mask.fill(white ? 255 : 0); l->maskOn = true;
}
void Document::removeMask(int id) { if (Layer* l = layer(id)) l->mask = QImage(); }
void Document::invertMask(int id) { if (Layer* l = layer(id); l && !l->mask.isNull()) l->mask.invertPixels(); }
void Document::applyMask(int id) {
  Layer* l = layer(id); if (!l || l->mask.isNull() || l->kind != LayerKind::Paint || mapInfo(l->channel).storage != Storage::Colour || l->image.isNull()) return;
  for (int y = 0; y < h_; y++) { QRgb* d = reinterpret_cast<QRgb*>(l->image.scanLine(y)); const uchar* m = l->mask.constScanLine(y);
    for (int x = 0; x < w_; x++) d[x] = qRgba(qRed(d[x]), qGreen(d[x]), qBlue(d[x]), qAlpha(d[x]) * m[x] / 255); }
  for (auto& [c, sh] : l->sheets) { QImage& im = sh.image; if (im.isNull() || im.size() != l->mask.size()) continue;   // (its other maps: the mask burned into them too)
    for (int y = 0; y < im.height(); y++) { const uchar* m = l->mask.constScanLine(y);
      if (im.format() == QImage::Format_ARGB32) { QRgb* d = reinterpret_cast<QRgb*>(im.scanLine(y)); for (int x = 0; x < im.width(); x++) d[x] = qRgba(qRed(d[x]), qGreen(d[x]), qBlue(d[x]), qAlpha(d[x]) * m[x] / 255); }
      else if (im.format() == QImage::Format_Grayscale16) { quint16* d = reinterpret_cast<quint16*>(im.scanLine(y)); for (int x = 0; x < im.width(); x++) d[x] = quint16(32768 + (int(d[x]) - 32768) * m[x] / 255); } } }
  l->mask = QImage();
}

QJsonObject Layer::strandDefaults() {
  return QJsonObject{{"count", 9}, {"width", 0.8}, {"taper", 0.6}, {"wave", 0.25}, {"waveLen", 3.0}, {"contrast", 0.5}, {"vary", 0.3}, {"fine", 0.15}, {"soft", 0.5}, {"len", 0.3}, {"seed", 1}, {"gaps", false}};
}

bool Document::rasterize(int id) {
  Layer* l = layer(id); if (!l || l->kind != LayerKind::Fill || mapInfo(l->channel).storage != Storage::Colour) return false;
  QStringList sets = l->onlySets; if (sets.isEmpty()) { sets << set_; for (const SetInfo& x : sets_) if (!sets.contains(x.key)) sets << x.key; }
  const int wasSolo = solo; const float op = l->opacity; const bool vis = l->visible; const Channel ch = l->channel;
  solo = id; l->opacity = 1; l->visible = true;
  std::map<QString, QImage> px; for (const QString& st : sets) { const QImage im = composeSet(st, ch); if (!im.isNull()) px[st] = im.convertToFormat(formatOf(ch)); }
  l = layer(id); solo = wasSolo; l->opacity = op; l->visible = vis;
  l->kind = LayerKind::Paint; l->gradLive = false; l->gradT.clear(); l->spheres.clear(); l->onlySets.clear(); l->mask = QImage(); l->maskOn = true;
  for (auto& [k, p] : l->other) p.mask = QImage();
  for (auto& [st, im] : px) { if (st == set_) l->image = im; else l->other[st].image = im; }
  if (l->image.isNull()) l->image = blank(ch);
  return true;
}

// ---- composition ----

void Document::composeScope(Channel ch, int parent, const QRect& r, std::vector<Px>& out, int startAt, int stopAt) const {
  const int W = r.width(), H = r.height();
  // (clipped layers: the alpha of the last layer that is not clipped â€” what the clipped ones above it are shown through)
  std::vector<float> baseA; for (const Layer& l : layers_) if (l.parent == parent && l.clip && l.visible && (l.kind == LayerKind::Group || l.channel == ch || l.sheets.count(ch))) { baseA.assign(size_t(W) * H, 0.f); break; }
  // (30.11 rec 21:58: a gray map of 36 layers composed in 2.4 s â€” every layer's shape was laid into baseA texel by texel, though only the
  //  clipped layers right over a layer read it. A layer's shape is made only when such a clipped layer of this map lies over it)
  std::vector<char> clipOver(layers_.size(), 0);
  if (!baseA.empty()) for (size_t i = 0; i < layers_.size(); i++) { if (layers_[i].parent != parent || layers_[i].clip) continue;
    for (size_t j = i + 1; j < layers_.size(); j++) { const Layer& u = layers_[j]; if (u.parent != parent) continue; if (!u.clip) break;
      if (u.visible && (u.kind == LayerKind::Group || u.channel == ch || u.sheets.count(ch))) { clipOver[i] = 1; break; } } }
  auto under = [&](const Layer& L) { const size_t i = size_t(&L - layers_.data()); return i < clipOver.size() && clipOver[i]; };
  bool started = startAt < 0;
  // (30.11, the author: "will clipping work for the shade map â€” a clipped fill over the metal layer, so only the metal is filled?" A
  //  layer with nothing of this map under clipped layers that have: they are seen through its own shape â€” its picture's alpha (the
  //  colour it is painted with), its mask â€” as Photoshop's clipping. Before: its pixels in this map only; none â€” the clipped fill was
  //  hidden, or took the shape of the layer before it)
  auto baseFromOwn = [&](const Layer& L) {
    if (L.clip || baseA.empty() || !under(L)) return;
    const QImage* own = L.kind == LayerKind::Paint ? &L.image : nullptr; const bool has = own && !own->isNull(), alpha = has && own->format() == QImage::Format_ARGB32;
    const bool mk = L.maskOn && !L.mask.isNull();
    for (int y = 0; y < H; y++) { const int iy = r.y() + y; const QRgb* p = alpha ? reinterpret_cast<const QRgb*>(own->constScanLine(iy)) : nullptr; const uchar* mm = mk ? L.mask.constScanLine(iy) : nullptr;
      for (int x = 0; x < W; x++) { const int ix = r.x() + x; float a = L.kind == LayerKind::Paint ? (p ? qAlpha(p[ix]) / 255.f : has ? 1.f : 0.f) : 1.f; if (mm) a *= mm[ix] / 255.f; baseA[size_t(y) * W + x] = a; } } };
  for (const Layer& l : layers_) {
    if (l.id == stopAt) break;
    if (!started) { if (l.id != startAt) continue; started = true; }
    if (l.parent != parent || !l.visible || !soloLets(l)) continue;
    if (!l.onlySets.isEmpty() && !l.onlySets.contains(set_)) continue;   // (a layer of other UV sets)
    const bool grp = l.kind == LayerKind::Group, adj = l.kind == LayerKind::Adjust;
    const bool sheet = l.kind == LayerKind::Paint && l.channel != ch;   // (a paint layer of another map: its sheet of this one, if it has it)
    const QImage* srcImg = &l.image;
    const bool baseFill = l.kind == LayerKind::Fill && l.base && l.channel != ch && Document::baseFills(ch);   // (the base: its fill of this map)
    if (sheet) { const auto f = l.sheets.find(ch); if (f == l.sheets.end() || f->second.image.isNull()) { baseFromOwn(l); continue; } srcImg = &f->second.image; }
    else if (!grp && l.channel != ch && !baseFill) { if (l.kind == LayerKind::Fill) baseFromOwn(l); continue; }   // (an adjustment too: it changes the map it was made in)
    const QImage& img = *srcImg; const Blend blend = sheet || baseFill ? Blend::Normal : l.blend;
    // (30.11, the author: "every map clips by the same mask as the colour" â€” a paint layer's picture of another map (its sheet) is not its
    //  shape: what is clipped over it in the shade, roughness, metalâ€¦ is seen through the layer's own picture and mask, as in the colour)
    const bool ownBase = sheet && !l.clip && !baseA.empty() && under(l); if (ownBase) baseFromOwn(l);
    // (a paint layer with no pixels in this set: nothing of it to mix â€” passed over at once, not texel by texel (26.11: 70 layers of
    //  five sets' PSDs, a 4K set composed in 6 s on every undo); unclipped, it still hides what is clipped over it)
    if (l.kind == LayerKind::Paint && img.isNull()) { if (!l.clip && !baseA.empty() && under(l)) std::fill(baseA.begin(), baseA.end(), 0.f); continue; }
    const bool masked = l.maskOn && !l.mask.isNull();
    const float fillNeutral = blend == Blend::ColorBurn || blend == Blend::LinearBurn ? 1.f : blend == Blend::ColorDodge || blend == Blend::Add || blend == Blend::Difference ? 0.f
                            : blend == Blend::VividLight || blend == Blend::LinearLight ? 0.5f : -1.f;   // (the modes whose opacity is a Fill: their neutral colour; âˆ’1 â€” an ordinary mix)
    const QColor fillC = baseFill ? (l.fills.count(ch) ? l.fills.at(ch) : baseFillOf(ch)) : l.fill;
    const float fr = fillC.redF(), fg = fillC.greenF(), fb = fillC.blueF();   // (a fill layer's colour: once, not every pixel)
    const std::vector<float> lut = adj && l.adjust == AdjustKind::GradientMap ? gradientLut(l.grad) : std::vector<float>();
    std::vector<float> clut;                                    // (Curves: 3 Ã— 1024 â€” a channel's curve, then the common one)
    if (adj && l.adjust == AdjustKind::Curves) { clut.resize(3 * 1024); for (int c = 0; c < 3; c++) for (int i = 0; i < 1024; i++) clut[size_t(c) * 1024 + i] = Layer::toneAt(l.tones[0], Layer::toneAt(l.tones[size_t(c) + 1], i / 1023.f)); }
    // (a live gradient: its colours by 256 steps, read through the texels' places between its points â€” none known: nothing shown)
    const bool gl = !baseFill && l.kind == LayerKind::Fill && l.gradLive && ch != Channel::Height && ch != Channel::Flow;
    const bool gsph = gl && (l.liveKind == QLatin1String("spheres") || l.liveKind == QLatin1String("strands") || l.liveKind == QLatin1String("ring"));   // (both made as colours over the texels)
    const QImage* gt = nullptr;
    if (gl) { const auto f = l.gradT.find(set_); if (f == l.gradT.end()) continue; gt = gsph ? &f->second.rgba : &f->second.t; if (gt->size() != QSize(w_, h_)) continue; }
    const std::vector<float> glut = gl ? gradientLut(l.grad.empty() ? std::vector<std::pair<float, QColor>>{{0.f, l.fill}, {1.f, QColor(0, 0, 0)}} : l.grad) : std::vector<float>();
    std::vector<Px> sub; if (grp) { sub.assign(size_t(W) * H, ch == Channel::Height ? Px{0.5f, 0.5f, 0.5f, 0} : Px{0, 0, 0, 0}); composeScope(ch, l.id, r, sub); }
    for (int y = 0; y < H; y++) {
      const int iy = r.y() + y;
      const QRgb* c32 = (l.kind == LayerKind::Paint && ch != Channel::Height && !img.isNull() && img.format() == QImage::Format_ARGB32) ? reinterpret_cast<const QRgb*>(img.constScanLine(iy)) : nullptr;
      const uchar* px8 = (l.kind == LayerKind::Paint && ch == Channel::Flow && !img.isNull()) ? img.constScanLine(iy) : nullptr;
      const quint16* h16 = (l.kind == LayerKind::Paint && ch == Channel::Height && !img.isNull() && img.format() == QImage::Format_Grayscale16) ? reinterpret_cast<const quint16*>(img.constScanLine(iy)) : nullptr;
      const uchar* mk = masked ? l.mask.constScanLine(iy) : nullptr;
      for (int x = 0; x < W; x++) {
        const int ix = r.x() + x; Px& d = out[size_t(y) * W + x];
        const float m = (mk ? mk[ix] / 255.f : 1.f) * l.opacity;
        if (ch == Channel::Height) {
          float delta = 0;
          if (grp) delta = sub[size_t(y) * W + x].r - 0.5f;
          else if (l.kind == LayerKind::Fill) delta = l.fillHeight;
          else if (h16) delta = (int(h16[ix]) - 32768) / 32768.f;
          delta *= m;
          if (!baseA.empty()) { float& ba = baseA[size_t(y) * W + x]; if (l.clip) delta *= ba; else if (!ownBase) ba = (l.kind == LayerKind::Fill || grp || (h16 && h16[ix] != 32768)) ? m : 0.f; }   // (the relief clipped too)
          d.r = clamp01(d.r + (blend == Blend::Subtract ? -delta : delta)); continue;
        }
        if (ch == Channel::Flow) {
          float sx, sy, sa;
          if (grp) { const Px& s = sub[size_t(y) * W + x]; sx = s.r; sy = s.g; sa = s.a * m; }
          else if (l.kind == LayerKind::Fill) { sx = l.fill.redF() * 2 - 1; sy = l.fill.greenF() * 2 - 1; sa = m; }
          else if (px8) { const uchar* p = px8 + ix * 4; sx = p[0] / 127.5f - 1; sy = p[1] / 127.5f - 1; sa = p[3] / 255.f * m; }
          else continue;
          d.r = d.r * (1 - sa) + sx * sa; d.g = d.g * (1 - sa) + sy * sa; d.a = sa + d.a * (1 - sa); continue;
        }
        // colour
        if (adj) {
          float c[3] = {d.r, d.g, d.b}, o[3] = {d.r, d.g, d.b};
          switch (l.adjust) {
            case AdjustKind::BrightContrast: { const float k = l.p2 >= 0 ? 1 / (1 - l.p2 * 0.999f) : 1 + l.p2; for (int i = 0; i < 3; i++) o[i] = clamp01((c[i] - 0.5f) * k + 0.5f + l.p1 * 0.5f); break; }
            case AdjustKind::HueSat: { float h, s, li; rgb2hsl(c[0], c[1], c[2], h, s, li); h += l.p1 / 360; h -= std::floor(h);
              s = clamp01(l.p2 >= 0 ? s * (1 + l.p2 * 2) : s * (1 + l.p2)); li = clamp01(l.p3 >= 0 ? li + (1 - li) * l.p3 : li * (1 + l.p3)); hsl2rgb(h, s, li, o[0], o[1], o[2]); break; }
            case AdjustKind::Levels: { const float span = std::max(l.p2 - l.p1, 1e-4f), ig = 1 / std::max(l.p3, 0.05f); for (int i = 0; i < 3; i++) o[i] = std::pow(clamp01((c[i] - l.p1) / span), ig); break; }
            case AdjustKind::Invert: for (int i = 0; i < 3; i++) o[i] = 1 - c[i]; break;
            case AdjustKind::Threshold: { const float v = (0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]) >= l.p1 ? 1.f : 0.f; o[0] = o[1] = o[2] = v; break; }
            case AdjustKind::Posterize: { const float n = std::max(2.f, std::round(l.p1)) - 1; for (int i = 0; i < 3; i++) o[i] = std::round(c[i] * n) / n; break; }
            case AdjustKind::Curves: for (int i = 0; i < 3; i++) o[i] = clut[size_t(i) * 1024 + size_t(std::clamp(int(c[i] * 1023 + 0.5f), 0, 1023))]; break;
            case AdjustKind::GradientMap: { const int li = std::clamp(int((0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]) * 255 + 0.5f), 0, 255); o[0] = lut[size_t(li) * 3]; o[1] = lut[size_t(li) * 3 + 1]; o[2] = lut[size_t(li) * 3 + 2]; break; }
          }
          const float ma = l.clip && !baseA.empty() ? m * baseA[size_t(y) * W + x] : m;   // (clipped: only where the layer under it has something)
          d.r += (o[0] - d.r) * ma; d.g += (o[1] - d.g) * ma; d.b += (o[2] - d.b) * ma; continue;
        }
        float sr, sg, sb, sa;
        if (grp) { const Px& s = sub[size_t(y) * W + x]; sr = s.r; sg = s.g; sb = s.b; sa = s.a * m; }
        else if (gsph) { const QRgb p = reinterpret_cast<const QRgb*>(gt->constScanLine(iy))[ix];
          if (!qAlpha(p)) { if (!baseA.empty() && !l.clip && !ownBase) baseA[size_t(y) * W + x] = 0; continue; }
          sr = qRed(p) / 255.f; sg = qGreen(p) / 255.f; sb = qBlue(p) / 255.f; sa = qAlpha(p) / 255.f * m; }
        else if (gl) { const int v = reinterpret_cast<const quint16*>(gt->constScanLine(iy))[ix];
          if (!v) { if (!baseA.empty() && !l.clip && !ownBase) baseA[size_t(y) * W + x] = 0; continue; }   // (no surface under the texel)
          const size_t li = size_t(std::clamp((v - 1) * 255 / 65534, 0, 255)) * 3; sr = glut[li]; sg = glut[li + 1]; sb = glut[li + 2]; sa = m; }
        else if (l.kind == LayerKind::Fill) { sr = fr; sg = fg; sb = fb; sa = m; }
        else if (c32) { const QRgb p = c32[ix]; sr = qRed(p) / 255.f; sg = qGreen(p) / 255.f; sb = qBlue(p) / 255.f; sa = qAlpha(p) / 255.f * m; }
        else { if (!baseA.empty() && !l.clip && !ownBase) baseA[size_t(y) * W + x] = 0; continue; }
        if (!baseA.empty()) { float& ba = baseA[size_t(y) * W + x]; if (l.clip) sa *= ba; else if (!ownBase) ba = sa; }
        if (sa <= 0) continue;
        const float oa = sa + d.a * (1 - sa), da = d.a;
        if (fillNeutral >= 0 && m > 1e-6f) {
          // (the burns, dodges, lights and Difference: their opacity as Photoshop's Fill and as 3D-Coat â€” the colour moved toward the
          //  mode's neutral by it, then the mode at the pixel's own strength. 26.11: Hair_Blend, Color Burn 24 %, came out darker and
          //  greyer than in 3D-Coat â€” the plain mix gave 18 levels off its merged picture, this way 1.6)
          const float aP = sa / m, n = fillNeutral;
          const float dc[3] = {d.r, d.g, d.b}, sc[3] = {n + (sr - n) * m, n + (sg - n) * m, n + (sb - n) * m}; float bl[3]; blendPx(blend, dc, sc, bl);
          d.r = ((1 - aP) * da * d.r + aP * da * bl[0] + sa * (1 - da) * sr) / oa;
          d.g = ((1 - aP) * da * d.g + aP * da * bl[1] + sa * (1 - da) * sg) / oa;
          d.b = ((1 - aP) * da * d.b + aP * da * bl[2] + sa * (1 - da) * sb) / oa;
          d.a = oa; continue; }
        const float dc[3] = {d.r, d.g, d.b}, sc[3] = {sr, sg, sb}; float bl[3]; blendPx(blend, dc, sc, bl);
        d.r = ((1 - sa) * da * d.r + sa * ((1 - da) * sr + da * bl[0])) / oa;
        d.g = ((1 - sa) * da * d.g + sa * ((1 - da) * sg + da * bl[1])) / oa;
        d.b = ((1 - sa) * da * d.b + sa * ((1 - da) * sb + da * bl[2])) / oa;
        d.a = oa;
      }
    }
  }
}

// (03.12) the strands layer's picture. The flows' own "across" can't serve: on a thick lock unwrapped round its section it runs
// 0 → 1 → 0 over the island (the first try: chevrons and rings), and averaged noise along the flows gave blobs (the second). So the
// across is found in the texture itself: every texel's streamline — along the strands' direction there, swaying by Wave — followed back
// to the root, and the root's place across the strand there is the texel's "across". Constant along a streamline, so a strand drawn by
// it follows the lock as it lies in the UV. The tracing at ≤ 2048, the strands drawn at the full size (crisp edges)
static QString strandsProf;

// ---- (03.12) the ring highlight as a live layer — after Anime Hair HM Toolkit's Ring Marks: a halo of any shape round the head,
// worked out by where each texel lies seen from the head's centre (its turn round the head and its height on it, in degrees — any
// head size), so the ring is one piece over every lock that crosses it. Pieces put by hand (a rectangle dragged over the hair) add to it ----
QJsonObject Layer::ringDefaults() {
  return QJsonObject{{"shape", "fangs"}, {"around", true}, {"pos", 32.0}, {"height", 9.0}, {"segments", 14}, {"gap", 0.15}, {"turn", 0.0}, {"tilt", 0.0},
    {"arc", 360.0}, {"facing", 0.0}, {"ends", 0.25}, {"len", 1.0}, {"sharp", 1.4}, {"bend", 0.0}, {"spikes", 0.0}, {"jag", 0.25}, {"wave", 0.0},
    {"thick", 0.45}, {"soft", 0.15}, {"amount", 1.0}, {"outer", true}, {"seed", 1}, {"pieces", QJsonArray()}};
}
// one shape's segment: u 0…1 across it, y 0 at the band's top … 1 at its foot (more — below it); how far inside, in the band's heights
static float ringShapeSd(int shape, float u, float y, float len, float sharp, float bend, float spikes, float thick) {
  u += bend * y * y * 0.5f;                                        // (the teeth bend aside toward their points)
  const float c = std::clamp(1.f - std::abs(2 * u - 1), 0.f, 1.f);  // (1 at the segment's middle, 0 at its sides)
  switch (shape) {
    case 1: return std::min(y, 1 - y) * (c > 0 ? 1.f : -1.f);      // band
    case 2: { const float dx = 2 * u - 1, dy = 2 * y - 1; return (1 - std::sqrt(dx * dx + dy * dy)) * 0.5f; }   // oval
    case 3: { const float yc = 0.5f + (len * 0.5f) * (2 * std::abs(2 * u - 1) - 1); return thick * 0.5f - std::abs(y - yc); }   // zigzag
    case 4: return (1 - (std::abs(2 * u - 1) + std::abs(2 * y - 1))) * 0.5f;   // diamonds
    default: {                                                     // fangs: a straight top, a tooth hanging from it to a point
      const float top = -spikes * 0.6f * std::pow(std::clamp(1.f - std::abs(2 * u - 1) * 2.f, 0.f, 1.f), 2.f);
      const float foot = 0.3f + len * std::pow(c, sharp);
      return std::min(y - top, foot - y) * (c > 0 ? 1.f : -1.f); } }
}
static int ringShapeOf(const QString& s) { return s == "band" ? 1 : s == "oval" ? 2 : s == "zigzag" ? 3 : s == "diamonds" ? 4 : 0; }
static QImage ringPicture(int w, int h, const float* P, const float* N, const double C[3], const double U[3], const double R[3], const double F[3], const QJsonObject& J, const QColor& col) {
  QImage o(w, h, QImage::Format_ARGB32); o.fill(0);
  const QJsonObject D = Layer::ringDefaults(); auto f = [&](const char* k) { return float(J.value(k).toDouble(D.value(k).toDouble())); };
  const int shape = ringShapeOf(J.value("shape").toString("fangs")); const bool around = J.value("around").toBool(true), outer = J.value("outer").toBool(true);
  const float pos = f("pos"), hgt = std::max(0.5f, f("height")), gap = std::clamp(f("gap"), 0.f, 0.95f), turn = f("turn"), tilt = f("tilt"), arc = std::clamp(f("arc"), 5.f, 360.f), facing = f("facing"),
    ends = std::clamp(f("ends"), 0.f, 1.f), len = f("len"), sharp = std::max(0.2f, f("sharp")), bend = f("bend"), spikes = f("spikes"), jag = std::clamp(f("jag"), 0.f, 1.f), wave = f("wave"),
    thick = std::max(0.05f, f("thick")), soft = std::max(0.01f, f("soft")), amount = std::clamp(f("amount"), 0.f, 1.f);
  const int segs = std::clamp(J.value("segments").toInt(14), 1, 64), seed = J.value("seed").toInt(1);
  struct Piece { float a0, a1, e0, e1, r0 = 0, r1 = 1e30f; }; std::vector<Piece> pcs;
  for (const QJsonValue& v : J.value("pieces").toArray()) { const QJsonArray a = v.toArray(); if (a.size() >= 4) pcs.push_back({float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble()), float(a[3].toDouble()), a.size() >= 6 ? float(a[4].toDouble()) : 0.f, a.size() >= 6 ? float(a[5].toDouble()) : 1e30f}); }
  if (!around && pcs.empty()) return o;
  auto rnd = [seed](int i, int k) { quint32 x = quint32(i) * 747796405u + quint32(k) * 2891336453u + quint32(seed) * 1181783497u; x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return float(x & 0xffffff) / float(0xffffff); };
  const float rad = float(180.0 / M_PI); const int tall = shape == 0 || shape == 3 ? 1 : 0;
  auto rows = [&](int y0, int y1) { for (int y = y0; y < y1; y++) { QRgb* out = reinterpret_cast<QRgb*>(o.scanLine(y));
    for (int x = 0; x < w; x++) { const size_t q = (size_t(y) * size_t(w) + size_t(x)) * 3; if (N[q] == 0 && N[q + 1] == 0 && N[q + 2] == 0) continue;
      const double dx = P[q] - C[0], dy = P[q + 1] - C[1], dz = P[q + 2] - C[2];
      const double lx = dx * R[0] + dy * R[1] + dz * R[2], ly = dx * U[0] + dy * U[1] + dz * U[2], lz = dx * F[0] + dy * F[1] + dz * F[2], hr = std::hypot(lx, lz), dl = std::sqrt(lx * lx + ly * ly + lz * lz);
      if (dl < 1e-9) continue;
      if (outer && (N[q] * dx + N[q + 1] * dy + N[q + 2] * dz) / dl < -0.15) continue;   // (the lock's inner side, toward the head: no ring)
      const float az = float(std::atan2(lx, lz)) * rad, el = float(std::atan2(ly, hr)) * rad;   // (0° — the face; + to the head's right)
      float v = 0;
      if (around) {
        float a = az - turn; a -= 360.f * std::floor((a + 180.f) / 360.f);                    // (−180…180 from the facing)
        float fa = az - facing; fa -= 360.f * std::floor((fa + 180.f) / 360.f);
        float arcK = 1; if (arc < 359.5f) { const float half = arc * 0.5f, e = std::max(1.f, half * ends); arcK = std::clamp((half - std::abs(fa)) / e, 0.f, 1.f); arcK = arcK * arcK * (3 - 2 * arcK); }
        if (arcK > 0) {
          const float sw = 360.f / segs, sa = (a + 180.f) / sw; const int si = int(std::floor(sa)); const float s = sa - si;
          const float u = (s - gap * 0.5f) / std::max(0.05f, 1 - gap);
          const float r1 = rnd(si, 1), r2 = rnd(si, 2);
          const float top = pos + tilt * float(std::cos((az - facing) / rad)) + wave * hgt * 0.5f * float(std::sin(az * 3 / rad)) + (r2 - 0.5f) * jag * hgt * 0.5f + hgt * 0.5f;
          const float yy = (top - el) / hgt, ln = len * (1 - jag * r1);
          if (u > -0.2f && u < 1.2f && yy > -1.5f && yy < 1.5f + ln) { const float sd = ringShapeSd(shape, u, yy, ln, sharp, bend, spikes, thick) - (u < 0 || u > 1 ? 1.f : 0.f);
            float k = std::clamp(sd / soft + 0.5f, 0.f, 1.f); k = k * k * (3 - 2 * k); v = std::max(v, k * arcK); } } }
      for (const Piece& p : pcs) {                                    // (by hand: one segment of the shape over the rectangle — only as far from the head as the hair it covered: not the locks behind it or hanging below)
        if (dl < p.r0 || dl > p.r1) continue;
        float a = az - p.a0; a -= 360.f * std::floor(a / 360.f); const float wa = std::max(0.5f, p.a1 - p.a0); if (a > wa * 1.2f + 2) continue;
        if (a > wa) continue;                                          // (a piece of the ring: as many of its segments as fit the width)
        const int ns = std::max(1, int(std::lround(wa / (360.f / segs)))); const float us = a / wa * ns; const int si = std::min(ns - 1, int(us));
        const float u = (us - si - gap * 0.5f) / std::max(0.05f, 1 - gap), ph = std::max(0.5f, p.e0 - p.e1), ln = len * (1 - jag * rnd(si + 7919, 1));
        const float yy = (p.e0 - el) / ph * (tall ? 0.3f + len : 1.f);
        const float sd = ringShapeSd(shape, u, yy, ln, sharp, bend, spikes, thick) - (u < 0 || u > 1 ? 1.f : 0.f);
        float k = std::clamp(sd / soft + 0.5f, 0.f, 1.f); k = k * k * (3 - 2 * k); v = std::max(v, k); }
      if (v <= 0) continue;
      out[x] = qRgba(col.red(), col.green(), col.blue(), int(std::clamp(v * amount, 0.f, 1.f) * 255 + 0.5f)); } } };
  const int nt = std::clamp(int(std::thread::hardware_concurrency()), 1, 12); std::vector<std::thread> ts; const int step = (h + nt - 1) / nt;
  for (int k = 1; k < nt; k++) ts.emplace_back(rows, std::min(h, k * step), std::min(h, (k + 1) * step)); rows(0, std::min(h, step)); for (auto& th : ts) th.join();
  return o;
}
QString strandsProfOf() { return strandsProf; }
static QImage strandsPicture(const QImage& F, const QJsonObject& P, const std::vector<float>& lut) {
  QElapsedTimer pt; pt.start(); QStringList prof;
  const int W = F.width(), H = F.height(); QImage o(W, H, QImage::Format_ARGB32); o.fill(0);
  const QJsonObject D = Layer::strandDefaults(); auto num = [&](const char* k) { return float(P.value(k).toDouble(D.value(k).toDouble())); };
  const float count = std::clamp(num("count"), 1.f, 200.f), width = std::clamp(num("width"), 0.05f, 1.f), taper = std::clamp(num("taper"), 0.f, 1.f), wave = std::clamp(num("wave"), 0.f, 1.f),
              waveLen = std::max(0.05f, num("waveLen")), contrast = std::clamp(num("contrast"), 0.f, 1.f), vary = std::clamp(num("vary"), 0.f, 1.f), fine = std::clamp(num("fine"), 0.f, 1.f),
              soft = std::clamp(num("soft"), 0.f, 1.f), lenV = std::clamp(num("len"), 0.f, 1.f);
  const quint32 seed = quint32(std::max(0, int(num("seed")))); const bool gaps = P.value("gaps").toBool(false);
  const float sFull = float(std::max(W, H)) / (16.f * count);   // (a strand's share across, in texels: `count` strands to a sixteenth of the texture)
  const int down = std::max(1, (std::max(W, H) + 2047) / 2048), w = (W + down - 1) / down, h = (H + down - 1) / down;
  const int nt = std::clamp(int(std::thread::hardware_concurrency()), 1, 12);
  auto par = [&](int n, const std::function<void(int, int)>& f) { std::vector<std::thread> ts; const int step = (n + nt - 1) / nt; for (int k = 1; k < nt; k++) ts.emplace_back(f, std::min(n, k * step), std::min(n, (k + 1) * step)); f(0, std::min(n, step)); for (auto& th : ts) th.join(); };
  // the across (in working texels) and how fast it changes — kept by the field and the wave: the strands' count, width, colours… change
  // only the drawing
  struct Across { float wave = -1, waveLen = -1; std::vector<float> C, G; };
  static std::mutex acM; static std::map<qint64, std::shared_ptr<const Across>> acK;
  std::shared_ptr<const Across> AC;
  { std::lock_guard<std::mutex> lk(acM); const auto f = acK.find(F.cacheKey()); if (f != acK.end() && f->second->wave == wave && f->second->waveLen == waveLen && f->second->C.size() == size_t(w) * h) AC = f->second; }
  if (!AC) { auto A = std::make_shared<Across>(); A->wave = wave; A->waveLen = waveLen;
  std::vector<float> dx(size_t(w) * h, 0.f), dy(size_t(w) * h, 0.f), vu(size_t(w) * h, 0.f), al(size_t(w) * h, 0.f); std::vector<uchar> on(size_t(w) * h, 0);
  for (int y = 0; y < h; y++) { const int sy = std::min(H - 1, y * down + down / 2); const quint16* f = reinterpret_cast<const quint16*>(F.constScanLine(sy));
    for (int x = 0; x < w; x++) { const int sx = std::min(W - 1, x * down + down / 2); const quint16* q = f + sx * 4; if (!q[2]) continue; const size_t i = size_t(y) * w + x;
      const float a = q[0] / 65535.f * 2 - 1, b = q[2] / 65535.f * 2 - 1, l = std::hypot(a, b); if (l < 1e-4f) continue; dx[i] = a / l; dy[i] = b / l; vu[i] = q[3] / 65535.f * 64.f; al[i] = q[1] / 65535.f; on[i] = 1; } }
  prof << QString("read %1").arg(pt.restart());
  // (the direction smoothed over about 12 texels — as an orientation, the angle doubled: a quad whose side was taken the wrong way
  //  round among its neighbours is outvoted; the sign kept from the flow)
  { const int R = std::max(2, 12 / down); std::vector<float> cx(size_t(w) * h, 0.f), cy(size_t(w) * h, 0.f);
    for (size_t i = 0; i < cx.size(); i++) if (on[i]) { cx[i] = dx[i] * dx[i] - dy[i] * dy[i]; cy[i] = 2 * dx[i] * dy[i]; }
    for (int pass = 0; pass < 2; pass++) { std::vector<float> tx(cx.size()), ty(cy.size());
      par(h, [&](int y0, int y1) { for (int y = y0; y < y1; y++) { float sx = 0, sy = 0; for (int x = -R; x <= R; x++) if (x >= 0 && x < w) { sx += cx[size_t(y) * w + x]; sy += cy[size_t(y) * w + x]; }
        for (int x = 0; x < w; x++) { tx[size_t(y) * w + x] = sx; ty[size_t(y) * w + x] = sy; const int a = x - R, b = x + R + 1; if (a >= 0) { sx -= cx[size_t(y) * w + a]; sy -= cy[size_t(y) * w + a]; } if (b < w) { sx += cx[size_t(y) * w + b]; sy += cy[size_t(y) * w + b]; } } } });
      par(w, [&](int x0, int x1) { for (int x = x0; x < x1; x++) { float sx = 0, sy = 0; for (int y = -R; y <= R; y++) if (y >= 0 && y < h) { sx += tx[size_t(y) * w + x]; sy += ty[size_t(y) * w + x]; }
        for (int y = 0; y < h; y++) { const size_t i = size_t(y) * w + x; if (on[i]) { cx[i] = sx; cy[i] = sy; } else { cx[i] = cy[i] = 0; } const int a = y - R, b = y + R + 1; if (a >= 0) { sx -= tx[size_t(a) * w + x]; sy -= ty[size_t(a) * w + x]; } if (b < h) { sx += tx[size_t(b) * w + x]; sy += ty[size_t(b) * w + x]; } } } }); }
    for (size_t i = 0; i < cx.size(); i++) { if (!on[i]) continue; const float l = std::hypot(cx[i], cy[i]); if (l < 1e-6f) continue; const float th = 0.5f * std::atan2(cy[i], cx[i]); float ex = std::cos(th), ey = std::sin(th);
      if (ex * dx[i] + ey * dy[i] < 0) { ex = -ex; ey = -ey; } dx[i] = ex; dy[i] = ey; } }
  prof << QString("smooth %1").arg(pt.restart());
  // (the UV islands at the working size: each one's across measured on one line — the streamlines' own directions at their roots, far
  //  from the texture's corner, made the strands wobble. An island clearly long one way whose flow runs the other way (a piece's flow across
  //  its locks) takes its long axis, root → tip by the flow's length along)
  std::vector<int> comp(size_t(w) * h, -1); std::vector<std::array<float, 2>> nref;
  { std::vector<int> stack; int nc = 0;
    for (size_t s0 = 0; s0 < on.size(); s0++) { if (!on[s0] || comp[s0] >= 0) continue; std::vector<size_t> mem; stack.assign(1, int(s0)); comp[s0] = nc;
      while (!stack.empty()) { const size_t i = size_t(stack.back()); stack.pop_back(); mem.push_back(i); const int x = int(i % size_t(w)), y = int(i / size_t(w));
        for (const auto& [ox, oy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { const int nx = x + ox, ny = y + oy; if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue; const size_t j = size_t(ny) * w + nx; if (on[j] && comp[j] < 0) { comp[j] = nc; stack.push_back(int(j)); } } }
      double mx = 0, my = 0; for (size_t i : mem) { mx += double(i % size_t(w)); my += double(i / size_t(w)); } mx /= double(mem.size()); my /= double(mem.size());
      double xx = 0, xy = 0, yy = 0, ox = 0, oy = 0; for (size_t i : mem) { const double px = double(i % size_t(w)) - mx, py = double(i / size_t(w)) - my; xx += px * px; xy += px * py; yy += py * py; ox += dx[i] * dx[i] - dy[i] * dy[i]; oy += 2.0 * dx[i] * dy[i]; }
      const double th = 0.5 * std::atan2(2 * xy, xx - yy), tr = xx + yy, det = xx * yy - xy * xy, disc = std::sqrt(std::max(0.0, tr * tr / 4 - det)), l1 = tr / 2 + disc, l2 = std::max(1e-9, tr / 2 - disc);
      const double lax = std::cos(th), lay = std::sin(th), ot = 0.5 * std::atan2(oy, ox); double fx = std::cos(ot), fy = std::sin(ot);
      if (mem.size() > 40 && std::sqrt(l1 / l2) > 1.8 && std::abs(fx * lax + fy * lay) < 0.64) {   // (the flow across a long island: the island's own axis)
        double g = 0; for (size_t i : mem) { const int x = int(i % size_t(w)), y = int(i / size_t(w)); if (x + 1 < w && y + 1 < h && on[i + 1] && on[i + size_t(w)]) g += (al[i + 1] - al[i]) * lax + (al[i + size_t(w)] - al[i]) * lay; }
        const double sg = g < 0 ? -1.0 : g > 0 ? 1.0 : (lay >= 0 ? 1.0 : -1.0); fx = lax * sg; fy = lay * sg;
        for (size_t i : mem) { dx[i] = float(fx); dy[i] = float(fy); } }
      nref.push_back({float(-fy), float(fx)}); nc++; } }
  prof << QString("islands %1").arg(pt.restart());
  // (the across carried from the root down each streamline: the texels taken root → tip by the flow's length along, each one's across read
  //  a step up its streamline — between the four texels there already made — a root (nothing made above it) takes its own place on the
  //  island's line across. One pass, not a walk to the root from every texel: 9 s → a tenth of a second at 4K)
  const float waveA = wave * 0.45f; std::vector<float> rx = dx, ry = dy;
  if (waveA > 0) for (size_t i = 0; i < rx.size(); i++) if (on[i]) { const float t = waveA * std::sin(vu[i] / waveLen * 6.2831853f), c = std::cos(t), sn = std::sin(t); rx[i] = dx[i] * c - dy[i] * sn; ry[i] = dx[i] * sn + dy[i] * c; }
  std::vector<int> order; { std::vector<int> cnt(65538, 0); for (size_t i = 0; i < on.size(); i++) if (on[i]) cnt[size_t(std::clamp(int(al[i] * 65535 + 0.5f), 0, 65535)) + 1]++;
    for (size_t k = 1; k < cnt.size(); k++) cnt[k] += cnt[k - 1]; order.resize(size_t(cnt.back()));
    for (size_t i = 0; i < on.size(); i++) if (on[i]) order[size_t(cnt[size_t(std::clamp(int(al[i] * 65535 + 0.5f), 0, 65535))]++)] = int(i); }
  std::vector<float>& C = A->C; C.assign(size_t(w) * h, 0.f); std::vector<uchar> done(size_t(w) * h, 0);
  for (const int ii : order) { const size_t i = size_t(ii); const int x = int(i % size_t(w)), y = int(i / size_t(w)); const int ci = comp[i];
    const float ux = x + 0.5f - rx[i] * 1.25f - 0.5f, uy = y + 0.5f - ry[i] * 1.25f - 0.5f; const int x0 = int(std::floor(ux)), y0 = int(std::floor(uy)); const float tx = ux - x0, ty = uy - y0;
    float sum = 0, ws = 0;
    for (int k = 0; k < 4; k++) { const int cx = x0 + (k & 1), cy = y0 + (k >> 1); if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue; const size_t j = size_t(cy) * w + cx;
      if (!done[j] || comp[j] != ci) continue; const float wt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty); sum += wt * C[j]; ws += wt; }
    const auto& nr = nref[size_t(ci)]; C[i] = ws > 0.25f ? sum / ws : nr[0] * (x + 0.5f) + nr[1] * (y + 0.5f); done[i] = 1; }
  prof << QString("carry %1").arg(pt.restart());
  // (how fast the across changes: where the streams crowd together the strands get thinner than a texel — there they fade to their mean
  //  instead of flickering; a jump of more than 24 texels is two streams meeting, not crowding)
  std::vector<float>& G = A->G; G.assign(size_t(w) * h, 0.f); const float J = 24.f / down;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const size_t i = size_t(y) * w + x; if (!on[i]) continue; float g = 0;
    if (x + 1 < w && on[i + 1]) { const float d = std::abs(C[i + 1] - C[i]); if (d < J) g = std::max(g, d); }
    if (y + 1 < h && on[i + w]) { const float d = std::abs(C[i + w] - C[i]); if (d < J) g = std::max(g, d); }
    G[i] = g; }
  // (the islands' edges: a working texel with no flow takes a neighbour's across — the full size reads between them)
  for (int pass = 0; pass < 2; pass++) { std::vector<uchar> on2 = on; const std::vector<float> C0 = C;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const size_t i = size_t(y) * w + x; if (on[i]) continue;
      for (const auto& [ox, oy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { const int nx = x + ox, ny = y + oy; if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue; const size_t j = size_t(ny) * w + nx; if (on[j]) { C[i] = C0[j]; G[i] = G[j]; on2[i] = 1; break; } } }
    on.swap(on2); }
    AC = A; std::lock_guard<std::mutex> lk(acM); acK[F.cacheKey()] = AC; while (acK.size() > 6) acK.erase(acK.begin()); }
  const std::vector<float>& C = AC->C; const std::vector<float>& G = AC->G; const float S0 = sFull / down;
  auto hash = [](quint32 x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; };
  auto rnd = [&](qint32 i, quint32 salt) { return float(hash(quint32(i) * 0x9E3779B1U ^ hash(seed * 0x85EBCA77U + salt))) / 4294967295.f; };
  const float S = S0;   // (a strand's share, in working texels — the across is in them)
  auto rowsOut = [&](int y0, int y1) { for (int y = y0; y < y1; y++) { const quint16* f = reinterpret_cast<const quint16*>(F.constScanLine(y)); QRgb* out = reinterpret_cast<QRgb*>(o.scanLine(y));
    const float fy = std::clamp((y + 0.5f) / down - 0.5f, 0.f, float(h - 1)); const int y0i = int(fy), y1i = std::min(h - 1, y0i + 1); const float ty = fy - y0i;
    for (int x = 0; x < W; x++) { const quint16* q = f + x * 4; if (!q[2]) continue;
      const float fx = std::clamp((x + 0.5f) / down - 0.5f, 0.f, float(w - 1)); const int x0i = int(fx), x1i = std::min(w - 1, x0i + 1); const float tx = fx - x0i;
      // (the four neighbours' across: when they part by more than a strand — two streams meet — the nearest one, not a blend)
      const float c00 = C[size_t(y0i) * w + x0i], c10 = C[size_t(y0i) * w + x1i], c01 = C[size_t(y1i) * w + x0i], c11 = C[size_t(y1i) * w + x1i];
      const float cmin = std::min({c00, c10, c01, c11}), cmax = std::max({c00, c10, c01, c11});
      const float c = cmax - cmin < S ? (c00 * (1 - tx) + c10 * tx) * (1 - ty) + (c01 * (1 - tx) + c11 * tx) * ty : (tx < 0.5f ? (ty < 0.5f ? c00 : c01) : (ty < 0.5f ? c10 : c11));
      const float al = q[1] / 65535.f, xs = c / S; const int i = int(std::floor(xs)); const float fr = xs - i - 0.5f;
      const float r1 = rnd(i, 1), r2 = rnd(i, 2), r3 = rnd(i, 3);
      // (each strand its own width and length: narrower to the tip, a short one ends before the lock does)
      const float ends = 1.f - lenV * r3, fade = al <= ends ? 1.f : std::max(0.f, 1.f - (al - ends) / std::max(0.04f, 1.f - ends));
      const float hw = std::max(0.f, 0.5f * width * (0.7f + 0.6f * r1) * (1.f - taper * al * al) * fade);
      const float px = 1.f / S * 0.75f;   // (a full-size texel, across: the edge never sharper than it)
      const float e0 = std::max(0.f, hw * (1.f - soft) - px * 0.5f), e1 = std::max(hw + px * 0.5f, e0 + 1e-4f), d = std::abs(fr);
      float in = d <= e0 ? 1.f : d >= e1 ? 0.f : 1.f - (d - e0) / (e1 - e0); in = in * in * (3 - 2 * in);
      const float x4 = xs * 4 - 0.5f; const int j4 = int(std::floor(x4)); float t4 = x4 - j4; t4 = t4 * t4 * (3 - 2 * t4);
      const float fn = 1.f - fine * 0.7f * (rnd(j4 + 1000003, 4) * (1 - t4) + rnd(j4 + 1000004, 4) * t4);   // (the finer hairs inside a strand, smooth between)
      const float gq = (G[size_t(y0i) * w + x0i] + G[size_t(y0i) * w + x1i] + G[size_t(y1i) * w + x0i] + G[size_t(y1i) * w + x1i]) * 0.25f / (S * down);   // (strands per full texel)
      const float aa = std::clamp(1.f - (gq - 0.22f) / 0.2f, 0.f, 1.f);
      const float val = aa * in * (1.f - vary * r2) * fn + (1.f - aa) * width * (1.f - vary * 0.5f) * (1.f - fine * 0.35f), k = 1.f - contrast * (1.f - val);
      if (gaps) { const float a = std::clamp(1.f - k, 0.f, 1.f); if (a > 0) out[x] = qRgba(0, 0, 0, int(a * 255 + 0.5f)); continue; }
      const size_t li = size_t(std::clamp(int(al * 255 + 0.5f), 0, 255)) * 3;
      out[x] = qRgba(int(std::clamp(lut[li] * k, 0.f, 1.f) * 255 + 0.5f), int(std::clamp(lut[li + 1] * k, 0.f, 1.f) * 255 + 0.5f), int(std::clamp(lut[li + 2] * k, 0.f, 1.f) * 255 + 0.5f), 255); } } };
  par(H, rowsOut); prof << QString("draw %1").arg(pt.restart()); strandsProf = prof.join(' ');
  return o;
}

void Document::readyGradients(Channel ch) const {
  for (const Layer& l : layers_) {
    if (!l.visible || l.kind != LayerKind::Fill || !l.gradLive || l.channel != ch || (!l.onlySets.isEmpty() && !l.onlySets.contains(set_))) continue;
    Layer::GradT& G = l.gradT[set_]; const qint64 rev = geomRevOf ? geomRevOf(set_) : 0;
    if (l.liveKind == QLatin1String("spheres")) {                // (the spheres: their colours over the texels, made again when any of them or the geometry changed)
      quint64 key = 1469598103934665603ULL ^ quint64(rev); auto mix = [&](const void* p, size_t n) { const uchar* b = static_cast<const uchar*>(p); for (size_t i = 0; i < n; i++) { key ^= b[i]; key *= 1099511628211ULL; } };
      for (const Layer::Sphere& sp : l.spheres) { mix(sp.c, sizeof sp.c); mix(&sp.r, sizeof sp.r); mix(&sp.hard, sizeof sp.hard); const QRgb cc = sp.col.rgb(); mix(&cc, sizeof cc); }
      mix(&w_, sizeof w_); mix(&h_, sizeof h_);
      if (G.rgba.size() == QSize(w_, h_) && G.skey == key) continue;
      QImage o(w_, h_, QImage::Format_ARGB32); o.fill(0);
      const float *P = nullptr, *N = nullptr;
      if (!l.spheres.empty() && positionsOf && positionsOf(set_, w_, h_, P, N) && P && N) {
        struct S { float x, y, z, r2, r, h; float cr, cg, cb; }; std::vector<S> ss;
        for (const Layer::Sphere& sp : l.spheres) if (sp.r > 0) ss.push_back({sp.c[0], sp.c[1], sp.c[2], sp.r * sp.r, sp.r, std::clamp(sp.hard, 0.f, 0.999f), float(sp.col.redF()), float(sp.col.greenF()), float(sp.col.blueF())});
        auto rows = [&](int y0, int y1) { for (int y = y0; y < y1; y++) { QRgb* out = reinterpret_cast<QRgb*>(o.scanLine(y));
          for (int x = 0; x < w_; x++) { const size_t q = (size_t(y) * size_t(w_) + size_t(x)) * 3; if (N[q] == 0 && N[q + 1] == 0 && N[q + 2] == 0) continue;
            float keep = 1, W = 0, R = 0, Gc = 0, B = 0;
            for (const S& e : ss) { const float dx = P[q] - e.x, dy = P[q + 1] - e.y, dz = P[q + 2] - e.z, d2 = dx * dx + dy * dy + dz * dz; if (d2 >= e.r2) continue;
              const float d = std::sqrt(d2) / e.r; float w = d <= e.h ? 1.f : 1.f - (d - e.h) / (1.f - e.h); w = w * w * (3 - 2 * w);   // (full to the hardness, then a smooth fall to the radius)
              keep *= 1 - w; W += w; R += e.cr * w; Gc += e.cg * w; B += e.cb * w; }
            if (W <= 0) continue; const float a = 1 - keep;
            out[x] = qRgba(int(R / W * 255 + 0.5f), int(Gc / W * 255 + 0.5f), int(B / W * 255 + 0.5f), int(std::clamp(a, 0.f, 1.f) * 255 + 0.5f)); } } };
        const int nt = std::clamp(int(std::thread::hardware_concurrency()), 1, 12); std::vector<std::thread> ts; const int step = (h_ + nt - 1) / nt;
        for (int k = 1; k < nt; k++) ts.emplace_back(rows, std::min(h_, k * step), std::min(h_, (k + 1) * step)); rows(0, std::min(h_, step)); for (auto& th : ts) th.join(); }
      G.rgba = o; G.skey = key; continue; }
    if (l.liveKind == QLatin1String("strands")) {               // (strokes along the flows: made again when a setting, the colours or the flows changed)
      const QImage F = flowFieldOf ? flowFieldOf(set_, w_, h_) : QImage();
      quint64 key = 1469598103934665603ULL; auto mix = [&](const void* p, size_t n) { const uchar* b = static_cast<const uchar*>(p); for (size_t i = 0; i < n; i++) { key ^= b[i]; key *= 1099511628211ULL; } };
      const QByteArray pj = QJsonDocument(l.strandP).toJson(QJsonDocument::Compact); mix(pj.constData(), size_t(pj.size()));
      for (const auto& [at, c] : l.grad) { mix(&at, sizeof at); const QRgb cc = c.rgb(); mix(&cc, sizeof cc); } { const QRgb fc = l.fill.rgb(); mix(&fc, sizeof fc); }
      const qint64 fk = F.isNull() ? 0 : F.cacheKey(); mix(&fk, sizeof fk); mix(&w_, sizeof w_); mix(&h_, sizeof h_);
      if (G.rgba.size() == QSize(w_, h_) && G.skey == key) continue;
      QImage o(w_, h_, QImage::Format_ARGB32); o.fill(0);
      if (!F.isNull() && F.size() == QSize(w_, h_) && F.format() == QImage::Format_RGBA64)
        o = strandsPicture(F, l.strandP.isEmpty() ? Layer::strandDefaults() : l.strandP, gradientLut(l.grad.empty() ? std::vector<std::pair<float, QColor>>{{0.f, l.fill}, {1.f, l.fill.darker(160)}} : l.grad));
      G.rgba = o; G.skey = key; continue; }
    if (l.liveKind == QLatin1String("ring")) {                  // (the ring highlight: made again when a setting, the head, the colour or the shapes changed)
      double C[3] = {0, 0, 0}, U[3] = {0, 1, 0}, R[3] = {1, 0, 0}, F[3] = {0, 0, 1}; const bool hf = headFrameOf && headFrameOf(C, U, R, F);
      quint64 key = 1469598103934665603ULL ^ quint64(rev); auto mix = [&](const void* p, size_t n) { const uchar* b = static_cast<const uchar*>(p); for (size_t i = 0; i < n; i++) { key ^= b[i]; key *= 1099511628211ULL; } };
      const QByteArray pj = QJsonDocument(l.ringP).toJson(QJsonDocument::Compact); mix(pj.constData(), size_t(pj.size())); mix(C, sizeof C); mix(U, sizeof U); mix(R, sizeof R);
      { const QRgb fc = l.fill.rgb(); mix(&fc, sizeof fc); } mix(&w_, sizeof w_); mix(&h_, sizeof h_);
      if (G.rgba.size() == QSize(w_, h_) && G.skey == key) continue;
      const float *P = nullptr, *N = nullptr; QImage o(w_, h_, QImage::Format_ARGB32); o.fill(0);
      if (hf && positionsOf && positionsOf(set_, w_, h_, P, N) && P && N) o = ringPicture(w_, h_, P, N, C, U, R, F, l.ringP.isEmpty() ? Layer::ringDefaults() : l.ringP, l.fill);
      G.rgba = o; G.skey = key; continue; }
    if (l.liveKind == QLatin1String("curve")) {                 // (along a drawn curve: the nearest place on it, by its length â€” only where the mask lets it show)
      quint64 key = 1469598103934665603ULL ^ quint64(rev); auto mix = [&](const void* p, size_t n) { const uchar* b = static_cast<const uchar*>(p); for (size_t i = 0; i < n; i++) { key ^= b[i]; key *= 1099511628211ULL; } };
      for (const auto& c : l.curve) mix(c.data(), sizeof(float) * 3); mix(&w_, sizeof w_); mix(&h_, sizeof h_); const qint64 mk = l.mask.isNull() ? 0 : l.mask.cacheKey(); mix(&mk, sizeof mk);
      if (G.t.size() == QSize(w_, h_) && G.skey == key) continue;
      const float *P = nullptr, *N = nullptr;
      if (l.curve.size() < 2 || !positionsOf || !positionsOf(set_, w_, h_, P, N) || !P || !N) { G.t = QImage(); G.skey = key; continue; }
      std::vector<float> cum(l.curve.size(), 0.f); for (size_t i = 1; i < l.curve.size(); i++) { const auto& a = l.curve[i - 1]; const auto& b = l.curve[i]; cum[i] = cum[i - 1] + std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2])); }
      const float total = std::max(cum.back(), 1e-9f);
      const QImage* M = !l.mask.isNull() && l.mask.size() == QSize(w_, h_) && l.mask.format() == QImage::Format_Grayscale8 ? &l.mask : nullptr;
      QImage t(w_, h_, QImage::Format_Grayscale16);
      auto rows = [&](int y0, int y1) { for (int y = y0; y < y1; y++) { quint16* o = reinterpret_cast<quint16*>(t.scanLine(y)); const uchar* mr = M ? M->constScanLine(y) : nullptr;
        for (int x = 0; x < w_; x++) { const size_t q = (size_t(y) * size_t(w_) + size_t(x)) * 3;
          if ((N[q] == 0 && N[q + 1] == 0 && N[q + 2] == 0) || (mr && !mr[x])) { o[x] = 0; continue; }
          float best = 1e30f, at = 0;
          for (size_t i = 1; i < l.curve.size(); i++) { const auto& a = l.curve[i - 1]; const auto& b = l.curve[i];
            const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], L2 = dx * dx + dy * dy + dz * dz;
            float k = L2 > 1e-12f ? ((P[q] - a[0]) * dx + (P[q + 1] - a[1]) * dy + (P[q + 2] - a[2]) * dz) / L2 : 0.f; k = std::clamp(k, 0.f, 1.f);
            const float ex = a[0] + dx * k - P[q], ey = a[1] + dy * k - P[q + 1], ez = a[2] + dz * k - P[q + 2], d2 = ex * ex + ey * ey + ez * ez;
            if (d2 < best) { best = d2; at = cum[i - 1] + (cum[i] - cum[i - 1]) * k; } }
          o[x] = quint16(1 + int(std::clamp(at / total, 0.f, 1.f) * 65534 + 0.5f)); } } };
      const int nt = std::clamp(int(std::thread::hardware_concurrency()), 1, 12); std::vector<std::thread> ts; const int step = (h_ + nt - 1) / nt;
      for (int k = 1; k < nt; k++) ts.emplace_back(rows, std::min(h_, k * step), std::min(h_, (k + 1) * step)); rows(0, std::min(h_, step)); for (auto& th : ts) th.join();
      G.t = t; G.skey = key; G.rev = rev; continue; }
    if (G.t.size() == QSize(w_, h_) && G.rev == rev && std::equal(l.g0, l.g0 + 3, G.a) && std::equal(l.g1, l.g1 + 3, G.b)) continue;
    const float *P = nullptr, *N = nullptr;
    if (!positionsOf || !positionsOf(set_, w_, h_, P, N) || !P || !N) { G.t = QImage(); continue; }
    QImage t(w_, h_, QImage::Format_Grayscale16);
    const float dx = l.g1[0] - l.g0[0], dy = l.g1[1] - l.g0[1], dz = l.g1[2] - l.g0[2], L2 = std::max(dx * dx + dy * dy + dz * dz, 1e-12f);
    auto rows = [&](int y0, int y1) { for (int y = y0; y < y1; y++) { quint16* o = reinterpret_cast<quint16*>(t.scanLine(y));
      for (int x = 0; x < w_; x++) { const size_t q = (size_t(y) * size_t(w_) + size_t(x)) * 3;
        if (N[q] == 0 && N[q + 1] == 0 && N[q + 2] == 0) { o[x] = 0; continue; }
        const float k = std::clamp(((P[q] - l.g0[0]) * dx + (P[q + 1] - l.g0[1]) * dy + (P[q + 2] - l.g0[2]) * dz) / L2, 0.f, 1.f);
        o[x] = quint16(1 + int(k * 65534 + 0.5f)); } } };
    const int nt = std::clamp(int(std::thread::hardware_concurrency()), 1, 12); std::vector<std::thread> ts; const int step = (h_ + nt - 1) / nt;
    for (int k = 1; k < nt; k++) ts.emplace_back(rows, std::min(h_, k * step), std::min(h_, (k + 1) * step)); rows(0, std::min(h_, step)); for (auto& th : ts) th.join();
    G.t = t; G.rev = rev; std::copy(l.g0, l.g0 + 3, G.a); std::copy(l.g1, l.g1 + 3, G.b);
  }
}

void Document::cacheBelow(int layerId) {
  cacheTiles_.clear(); cacheLayer_ = -1;
  const Layer* l = layer(layerId); if (!l || l->kind != LayerKind::Paint || l->parent != -1 || solo >= 0) return;
  for (const Layer& x : layers_) if (x.parent == -1 && x.clip) return;   // (clipped layers read what lies under them layer by layer: not kept)
  cacheLayer_ = layerId; cacheCh_ = l->channel; cacheSet_ = set_;
}

QByteArray Document::sigJson() const { return QJsonDocument(toJson()).toJson(QJsonDocument::Compact); }
QByteArray Document::composeSig(Channel ch, bool pixels) const { return composeSig(ch, pixels, sigJson()); }
QByteArray Document::composeSig(Channel ch, bool pixels, const QByteArray& docJson) const {
  QByteArray s = docJson;
  s += '|' + set_.toUtf8() + '|' + QByteArray::number(int(ch)) + '|' + QByteArray::number(solo);
  if (ch == Channel::FaceSdf) { s += '|' + QByteArray::number(double(sdfView)) + '|' + QByteArray::number(sdfOf() ? sdfOf()->cacheKey() : 0); }
  if (!pixels) return s;
  // (02.12: a paint layer's own picture counts for another map only as the shape of what is clipped over it there â€” the base of a clipped
  //  layer of this map; a colour stroke recomposed the shade, the masks, the rim, the flow too)
  std::set<int> baseOf; { std::map<int, int> lastBase; for (const Layer& l : layers_) { if (!l.clip) { lastBase[l.parent] = l.id; continue; }
      if (l.channel == ch || l.sheets.count(ch)) if (const auto b = lastBase.find(l.parent); b != lastBase.end()) baseOf.insert(b->second); } }
  for (const Layer& l : layers_) {
    // (02.12 rec, "drawing with a long delay": a colour stroke on a paint layer changed the flow's signature too â€” the flow composed, its
    //  islands found and smoothed again at every pause, 0.9 s. A paint layer's own picture counts for its own map only)
    const bool own = l.kind != LayerKind::Paint || l.channel == ch || baseOf.count(l.id);   // (a layer of this map clipped over it: its picture is the clip's shape)
    s += ' '; s += own ? QByteArray::number(l.image.cacheKey()) : QByteArray("-"); s += ','; s += QByteArray::number(l.mask.cacheKey());
    if (const auto f = l.sheets.find(ch); f != l.sheets.end()) { s += ','; s += QByteArray::number(f->second.image.cacheKey()); }
    if (const auto g = l.gradT.find(set_); g != l.gradT.end()) { s += ','; s += QByteArray::number(g->second.t.cacheKey()); s += ','; s += QByteArray::number(g->second.rgba.cacheKey()); }
    if (l.gradLive && l.liveKind == QLatin1String("strands") && l.visible && flowFieldOf && l.channel == ch) { s += ",f"; s += QByteArray::number(flowFieldOf(set_, w_, h_).cacheKey()); }   // (the flows edited: the strands follow)
    if (l.gradLive && l.liveKind == QLatin1String("ring") && l.visible && headFrameOf && l.channel == ch) { double C[3], U[3], R[3], F[3]; if (headFrameOf(C, U, R, F)) for (const double* v : {C, U, R}) for (int k = 0; k < 3; k++) { s += ','; s += QByteArray::number(v[k], 'g', 9); } } }   // (the head locator moved: the ring follows)
  return s;
}
QImage Document::compose(Channel ch, const QRect& rect) const {
  const QRect r = rect.isNull() ? QRect(0, 0, w_, h_) : rect.intersected(QRect(0, 0, w_, h_));
  if (r.isEmpty()) return {};
  if (ch == Channel::FaceSdf) return sdfPreview(r);            // (the shadow at the angle shown â€” not the layers mixed)
  readyGradients(ch);                                         // (here, once, before the bands go to the threads)
  // (a stroke going: the mix under the layer painted, by tiles â€” made the first time a tile is asked for, before the threads below)
  const bool cached = cacheLayer_ >= 0 && ch == cacheCh_ && set_ == cacheSet_ && !rect.isNull() && layer(cacheLayer_);
  constexpr int T = 64; auto keyOf = [&](int tx, int ty) { return (qint64(tx) << 32) | qint64(ty); };
  if (cached) for (int ty = r.top() / T; ty <= r.bottom() / T; ty++) for (int tx = r.left() / T; tx <= r.right() / T; tx++) {
    auto& t = cacheTiles_[keyOf(tx, ty)]; if (!t.empty()) continue;
    const QRect tr = QRect(tx * T, ty * T, T, T).intersected(QRect(0, 0, w_, h_)); t.assign(size_t(tr.width()) * tr.height(), ch == Channel::Height ? Px{0.5f, 0.5f, 0.5f, 0} : Px{0, 0, 0, 0});
    composeScope(ch, -1, tr, t, -1, cacheLayer_); }
  const Storage stg = mapInfo(ch).storage;
  QImage out(r.size(), formatOf(ch));
  uchar* const base = out.bits(); const qsizetype bpl = out.bytesPerLine();   // (the rows by hand: the bands below write them from several threads)
  // a band of rows composed into its own buffer and written out â€” the bands are independent: a big picture is split over the cores
  // (a band goes strip by strip â€” about a million pixels of working floats at a time, 16 MB a thread: a whole 8K map composed in one
  // piece took a gigabyte of them, and as much again for every group)
  const int strip = std::clamp(int((1 << 20) / std::max(1, r.width())), 8, 1024);
  auto band = [&](int b0, int b1) { for (int y0 = b0; y0 < b1; y0 += strip) { const int y1 = std::min(b1, y0 + strip);
    const QRect br(r.x(), r.y() + y0, r.width(), y1 - y0); if (br.height() <= 0) return;
    std::vector<Px> buf(size_t(br.width()) * br.height(), ch == Channel::Height ? Px{0.5f, 0.5f, 0.5f, 0} : Px{0, 0, 0, 0});
    if (cached) { for (int y = 0; y < br.height(); y++) { const int gy = br.y() + y; for (int x = 0; x < br.width(); x++) { const int gx = br.x() + x;   // (the kept mix under the layer, then the layer and those above)
          const auto f = cacheTiles_.find(keyOf(gx / T, gy / T)); if (f == cacheTiles_.end()) continue; const int tw = std::min(T, w_ - (gx / T) * T);
          buf[size_t(y) * br.width() + x] = f->second[size_t(gy % T) * tw + (gx % T)]; } }
      composeScope(ch, -1, br, buf, cacheLayer_); }
    else composeScope(ch, -1, br, buf);
    for (int y = 0; y < br.height(); y++) {
      uchar* line = base + bpl * (y0 + y); const Px* src = buf.data() + size_t(y) * br.width();
      for (int x = 0; x < br.width(); x++) {
        const Px& p = src[x];
        if (stg == Storage::Colour) reinterpret_cast<QRgb*>(line)[x] = qRgba(int(clamp01(p.r) * 255 + 0.5f), int(clamp01(p.g) * 255 + 0.5f), int(clamp01(p.b) * 255 + 0.5f), int(clamp01(p.a) * 255 + 0.5f));
        else if (ch == Channel::Height) reinterpret_cast<quint16*>(line)[x] = quint16(clamp01(p.r) * 65535 + 0.5f);
        else { uchar* q = line + x * 4; q[0] = uchar(clamp01(p.r * 0.5f + 0.5f) * 255 + 0.5f); q[1] = uchar(clamp01(p.g * 0.5f + 0.5f) * 255 + 0.5f); q[2] = 128; q[3] = uchar(clamp01(p.a) * 255 + 0.5f); }
      }
    }
  } };
  const int H = r.height(), n = qint64(r.width()) * H >= 512 * 512 ? std::clamp(int(std::thread::hardware_concurrency()), 1, 12) : 1;
  if (n <= 1) band(0, H);
  else { std::vector<std::thread> ts; const int step = (H + n - 1) / n; for (int i = 0; i < n; i++) ts.emplace_back(band, i * step, std::min(H, (i + 1) * step)); for (auto& t : ts) t.join(); }
  return out;
}

// ---- file ----

QJsonObject Document::toJson() const {
  QJsonObject o; o["w"] = w_; o["h"] = h_; o["next"] = nextId_; QJsonArray a;
  for (const Layer& l : layers_) {
    QJsonObject j; j["id"] = l.id; j["name"] = l.name; j["kind"] = int(l.kind); j["ch"] = int(l.channel); j["blend"] = blendKey(l.blend);
    j["op"] = l.opacity; j["vis"] = l.visible; j["lock"] = l.locked; j["parent"] = l.parent; j["maskOn"] = l.maskOn; if (l.clip) j["clip"] = true; if (l.lockAlpha) j["lockA"] = true; j["hasMask"] = !l.mask.isNull();
    j["fill"] = l.fill.name(); j["fillH"] = l.fillHeight; j["adj"] = adjustKey(l.adjust); j["p1"] = l.p1; j["p2"] = l.p2; j["p3"] = l.p3;
    if (!l.grad.empty()) { QJsonArray g; for (const auto& [at, c] : l.grad) g.append(QJsonArray{double(at), c.name()}); j["grad"] = g; }
    if (!l.fx.isEmpty()) j["fx"] = l.fx;
    { QJsonArray tn; bool any = false; for (const auto& pts : l.tones) { QJsonArray a; for (const QPointF& q : pts) a.append(QJsonArray{q.x(), q.y()}); any |= !pts.empty(); tn.append(a); } if (any) j["tones"] = tn; }
    if (l.gradLive) { j["gLive"] = true; j["g0"] = QJsonArray{l.g0[0], l.g0[1], l.g0[2]}; j["g1"] = QJsonArray{l.g1[0], l.g1[1], l.g1[2]}; j["liveKind"] = l.liveKind;
      if (!l.curve.empty()) { QJsonArray ca; for (const auto& c : l.curve) ca.append(QJsonArray{c[0], c[1], c[2]}); j["curve"] = ca; }
      QJsonArray sa; for (const Layer::Sphere& sp : l.spheres) sa.append(QJsonArray{sp.c[0], sp.c[1], sp.c[2], sp.r, sp.hard, sp.col.name(), sp.link}); if (!sa.isEmpty()) j["spheres"] = sa;
      if (!l.strandP.isEmpty()) j["strands"] = l.strandP; if (!l.ringP.isEmpty()) j["ring"] = l.ringP; }
    if (!l.onlySets.isEmpty()) j["onlySets"] = QJsonArray::fromStringList(l.onlySets);
    if (l.sdfAngle >= 0) j["sdfA"] = double(l.sdfAngle);
    if (l.base) { j["base"] = true; QJsonObject fo; for (const auto& [c, col] : l.fills) fo[QString::fromLatin1(mapInfo(c).key)] = col.name(); if (!fo.isEmpty()) j["fills"] = fo; }
    { QJsonArray sh; for (const auto& [c, s] : l.sheets) if (l.hasSheet(c)) sh.append(int(c)); if (!sh.isEmpty()) j["sheets"] = sh; }   // (its other maps â€” their pixels in sheet<key>_<id>@<set>.png)
    a.push_back(j);
  }
  o["layers"] = a;
  if (!set_.isEmpty() || !sets_.empty()) { o["set"] = set_; QJsonArray ss; for (const SetInfo& x : sets_) ss.push_back(QJsonObject{{"key", x.key}, {"w", x.w}, {"h", x.h}}); o["sets"] = ss; }
  return o;
}

bool Document::fromJson(const QJsonObject& o) {
  droppedHairGen = 0;
  reset(o.value("w").toInt(2048), o.value("h").toInt(2048)); nextId_ = o.value("next").toInt(1);
  for (const QJsonValue& v : o.value("layers").toArray()) {
    const QJsonObject j = v.toObject(); Layer l; l.id = j.value("id").toInt(); l.name = j.value("name").toString(); l.kind = LayerKind(std::clamp(j.value("kind").toInt(), 0, 3)); l.channel = Channel(std::clamp(j.value("ch").toInt(), 0, int(Channel::Count) - 1));
    l.blend = blendFromKey(j.value("blend").toString()); l.opacity = float(j.value("op").toDouble(1)); l.visible = j.value("vis").toBool(true); l.locked = false;   // (no Locked any more â€” the author, 17.11: kept flags of older files no longer stop the brush)
    l.parent = j.value("parent").toInt(-1); l.maskOn = j.value("maskOn").toBool(true); l.clip = j.value("clip").toBool(); l.lockAlpha = false; l.fill = QColor(j.value("fill").toString("#808080")); l.fillHeight = float(j.value("fillH").toDouble());   // (lockAlpha: no lock of the transparency any more â€” the author, 17.11)
    l.adjust = adjustFromKey(j.value("adj").toString()); l.p1 = float(j.value("p1").toDouble()); l.p2 = float(j.value("p2").toDouble()); l.p3 = float(j.value("p3").toDouble());
    for (const QJsonValue& g : j.value("grad").toArray()) { const QJsonArray a = g.toArray(); if (a.size() == 2) l.grad.push_back({float(a[0].toDouble()), QColor(a[1].toString())}); }
    l.fx = j.value("fx").toObject();
    { const QJsonArray tn = j.value("tones").toArray(); for (int c = 0; c < 4 && c < tn.size(); c++) for (const QJsonValue& q : tn[c].toArray()) { const QJsonArray a = q.toArray(); if (a.size() == 2) l.tones[size_t(c)].push_back(QPointF(a[0].toDouble(), a[1].toDouble())); } }
    l.gradLive = j.value("gLive").toBool(); { const QJsonArray a0 = j.value("g0").toArray(), a1 = j.value("g1").toArray(); for (int k = 0; k < 3 && k < a0.size() && k < a1.size(); k++) { l.g0[k] = float(a0[k].toDouble()); l.g1[k] = float(a1[k].toDouble()); } }
    for (const QJsonValue& x : j.value("onlySets").toArray()) l.onlySets << x.toString(); l.sdfAngle = float(j.value("sdfA").toDouble(-1));
    l.liveKind = j.value("liveKind").toString("linear"); l.strandP = j.value("strands").toObject(); l.ringP = j.value("ring").toObject();
    for (const QJsonValue& x : j.value("curve").toArray()) { const QJsonArray a = x.toArray(); if (a.size() == 3) l.curve.push_back({float(a[0].toDouble()), float(a[1].toDouble()), float(a[2].toDouble())}); }
    for (const QJsonValue& x : j.value("spheres").toArray()) { const QJsonArray a = x.toArray(); if (a.size() < 7) continue; Layer::Sphere sp;
      for (int k = 0; k < 3; k++) sp.c[k] = float(a[k].toDouble()); sp.r = float(a[3].toDouble()); sp.hard = float(a[4].toDouble()); sp.col = QColor(a[5].toString()); sp.link = a[6].toInt(); l.spheres.push_back(sp); }
    if (l.kind == LayerKind::Paint) l.image = blank(l.channel);
    l.base = j.value("base").toBool(); { const QJsonObject fo = j.value("fills").toObject(); for (auto it = fo.begin(); it != fo.end(); ++it) { bool ok = false; const Channel c = channelFromKey(it.key(), &ok); if (ok && baseFills(c)) l.fills[c] = QColor(it.value().toString()); } }
    if (l.kind == LayerKind::Paint) for (const QJsonValue& x : j.value("sheets").toArray()) { const int c = x.toInt(-1); if (c >= 0 && c < int(Channel::Count) && Channel(c) != l.channel) l.sheets[Channel(c)]; }
    if (j.value("hasMask").toBool()) { l.mask = QImage(w_, h_, QImage::Format_Grayscale8); l.mask.fill(255); }
    // (05.12, the author: "take this generator out of the program — the results are very bad": a Hair strands layer of an older project is
    //  dropped on opening — the count is said once the project is open)
    if (l.kind == LayerKind::Fill && l.gradLive && l.liveKind == QLatin1String("hairgen")) { droppedHairGen++; nextId_ = std::max(nextId_, l.id + 1); continue; }
    layers_.push_back(std::move(l)); nextId_ = std::max(nextId_, layers_.back().id + 1);
  }
  baseLayer();                                                   // (an older project: its bottom colour fill becomes the base)
  set_ = o.value("set").toString();
  for (const QJsonValue& v : o.value("sets").toArray()) { const QJsonObject j = v.toObject(); sets_.push_back({j.value("key").toString(), j.value("w").toInt(), j.value("h").toInt()}); }
  return true;
}

// ---- the UV sets ----

void Document::noteSet(const QString& key, int w, int h) { for (SetInfo& x : sets_) if (x.key == key) { x.w = w; x.h = h; return; } sets_.push_back({key, w, h}); }

void Document::setActiveSet(const QString& key, int w, int h) {
  if (w <= 0 || h <= 0) return;
  if (key != set_) {
    if (w_ > 0) noteSet(set_, w_, h_);
    if (!dir_.isEmpty() && !loaded_[key]) loadSet(key, true);       // (its pixels in the project's folder: read once, into the parked places)
    for (Layer& l : layers_) {
      if (!l.image.isNull() || !l.mask.isNull()) { Layer::Pixels& p = l.other[set_]; p.image = std::move(l.image); p.mask = std::move(l.mask); }
      l.image = {}; l.mask = {};
      if (auto f = l.other.find(key); f != l.other.end()) { l.image = std::move(f->second.image); l.mask = std::move(f->second.mask); l.other.erase(f); }
      for (auto& [c, sh] : l.sheets) { if (!sh.image.isNull()) sh.other[set_] = std::move(sh.image); sh.image = {};
        if (auto f = sh.other.find(key); f != sh.other.end()) { sh.image = std::move(f->second); sh.other.erase(f); } }
    }
    set_ = key;
  }
  // (the set's texture was given another size since: its layers follow)
  // (every picture not of that size â€” not only "when the size differs from the set shown before": a set resized to that very size kept its old pictures, read past their end)
  for (Layer& l : layers_) {
    if (!l.image.isNull() && l.image.size() != QSize(w, h)) l.image = l.image.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(formatOf(l.channel));
    if (!l.mask.isNull() && l.mask.size() != QSize(w, h)) l.mask = l.mask.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    for (auto& [c, sh] : l.sheets) if (!sh.image.isNull() && sh.image.size() != QSize(w, h)) sh.image = sh.image.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(formatOf(c));
  }
  w_ = w; h_ = h; noteSet(key, w, h); loaded_[key] = true;
}

QSize Document::setSize(const QString& key) const { if (key == set_) return QSize(w_, h_); for (const SetInfo& x : sets_) if (x.key == key) return QSize(x.w, x.h); return {}; }
void Document::declareSet(const QString& key, int w, int h) { if (key == set_ || w <= 0 || h <= 0) return; for (const SetInfo& x : sets_) if (x.key == key) return; sets_.push_back({key, w, h}); }
QImage* Document::pixelsIn(int id, const QString& set, bool make, int chi) {
  Layer* l = layer(id); if (!l || l->kind != LayerKind::Paint) return nullptr;
  if (chi >= 0 && Channel(chi) != l->channel) {                  // (a sheet: its picture in that set â€” a blank one made when asked)
    const Channel c = Channel(chi); if (mapInfo(c).storage == Storage::Direction) return nullptr;
    if (set == set_) return ensureMapOr(id, c, make);
    const QSize sz = setSize(set); if (sz.isEmpty()) return nullptr;
    if (!dir_.isEmpty() && !loaded_[set]) loadSet(set, true);
    loaded_[set] = true; l = layer(id);
    auto f = l->sheets.find(c); if (f == l->sheets.end()) { if (!make) return nullptr; f = l->sheets.emplace(c, Layer::Sheet{}).first; }
    auto o = f->second.other.find(set);
    if (o == f->second.other.end() || o->second.isNull()) { if (!make) return nullptr; QImage& im = f->second.other[set]; im = blankOf(c, sz.width(), sz.height()); return &im; }
    if (o->second.size() != sz) o->second = o->second.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(formatOf(c));
    return &o->second; }
  if (set == set_) { if (l->image.isNull() && make) ensurePixels(id); return l->image.isNull() ? nullptr : &l->image; }
  const QSize sz = setSize(set); if (sz.isEmpty()) return nullptr;
  if (!dir_.isEmpty() && !loaded_[set]) loadSet(set, true);       // (its pixels in the project's folder: read once)
  loaded_[set] = true;
  Layer::Pixels& p = l->other[set];
  if (!p.image.isNull() && p.image.size() != sz) p.image = p.image.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(formatOf(l->channel));
  if (p.image.isNull()) { if (!make || mapInfo(l->channel).storage != Storage::Colour) return nullptr; p.image = QImage(sz, QImage::Format_ARGB32); p.image.fill(Qt::transparent); }
  return &p.image;
}
void Document::ensureLoaded(const QString& set) { if (set == set_ || dir_.isEmpty() || loaded_[set]) return; loadSet(set, true); }
bool Document::paintedIn(const QString& set, Channel ch) const {
  const QDir d(dir_); const auto ld = loaded_.find(set); const bool read = set == set_ || (ld != loaded_.end() && ld->second);
  for (const Layer& l : layers_) { if (l.kind != LayerKind::Paint) continue;
    if (l.channel != ch) { const auto s = l.sheets.find(ch); if (s == l.sheets.end()) continue;   // (a sheet of that map)
      if (set == set_) { if (!s->second.image.isNull()) return true; continue; }
      const auto f = s->second.other.find(set); if (f != s->second.other.end() && !f->second.isNull()) return true;
      if (!read && !dir_.isEmpty() && QFileInfo::exists(d.filePath(fileOf(sheetKind(ch), l.id, set)))) return true; continue; }
    if (set == set_) { if (!l.image.isNull()) return true; continue; }
    const auto f = l.other.find(set); if (f != l.other.end() && !f->second.image.isNull()) return true;
    if (!read && !dir_.isEmpty() && QFileInfo::exists(d.filePath(fileOf("layer", l.id, set)))) return true; }
  return false;
}
bool Document::hasPixelsIn(const QString& set) const {
  for (const Layer& l : layers_) { for (const auto& [c, sh] : l.sheets) { if (set == set_ ? !sh.image.isNull() : (sh.other.count(set) && !sh.other.at(set).isNull())) return true; }
    if (set == set_) { if (!l.image.isNull()) return true; continue; } const auto f = l.other.find(set); if (f != l.other.end() && !f->second.image.isNull()) return true; }
  return false;
}
// (the set shown for the time of the composing only: its pictures change places with the shown one's and back â€” no pixel is copied)
QImage Document::composeSet(const QString& set, Channel ch, const QRect& r) {
  if (set == set_) return compose(ch, r); const QSize sz = setSize(set); if (sz.isEmpty()) return {};
  const QString cur = set_; const int cw = w_, chh = h_;
  setActiveSet(set, sz.width(), sz.height()); QImage c = compose(ch, r); setActiveSet(cur, cw, chh);
  return c;
}

void Document::ensurePixels(int id) { Layer* l = layer(id); if (l && l->kind == LayerKind::Paint && l->image.isNull() && w_ > 0) l->image = blank(l->channel); }

bool Document::hasLayers(Channel ch) const { for (const Layer& l : layers_) { if (!l.visible) continue; if (l.channel == ch && (l.kind == LayerKind::Fill || (l.kind == LayerKind::Paint && !l.image.isNull()))) return true;
    if (l.kind == LayerKind::Paint && l.channel != ch) { const auto s = l.sheets.find(ch); if (s != l.sheets.end() && !s->second.image.isNull()) return true; } } return false; }
QImage* Document::ensureMap(int id, Channel ch) { return ensureMapOr(id, ch, true); }
QImage* Document::ensureMapOr(int id, Channel ch, bool make) {
  Layer* l = layer(id); if (!l || l->kind != LayerKind::Paint || w_ <= 0) return nullptr;
  if (ch == l->channel) { if (l->image.isNull() && make) l->image = blank(ch); return l->image.isNull() ? nullptr : &l->image; }
  if (mapInfo(ch).storage == Storage::Direction) return nullptr;  // (the flow: a layer of its own, combed in its mode)
  auto f = l->sheets.find(ch); if (f == l->sheets.end()) { if (!make) return nullptr; f = l->sheets.emplace(ch, Layer::Sheet{}).first; }
  if (f->second.image.isNull()) { if (!make) return nullptr; f->second.image = blank(ch); }
  return &f->second.image;
}
std::vector<Channel> Document::mapsOf(const Layer& l) const {
  std::vector<Channel> out; if (l.kind != LayerKind::Paint) { if (l.kind != LayerKind::Group) out.push_back(l.channel); return out; }
  auto filled = [this](const QImage& im) { if (im.isNull()) return false; const qint64 k = im.cacheKey(); auto f = empty_.find(k); if (f == empty_.end()) { if (empty_.size() > 4000) empty_.clear(); f = empty_.emplace(k, emptyImg(im)).first; } return !f->second; };
  { bool any = filled(l.image); for (const auto& [k, p] : l.other) any = any || !p.image.isNull(); if (any) out.push_back(l.channel); }
  for (const auto& [c, sh] : l.sheets) { bool any = filled(sh.image); for (const auto& [k, im] : sh.other) any = any || filled(im); if (any) out.push_back(c); }   // (a sheet undone to blank in another set: no mark)
  if (out.empty()) out.push_back(l.channel);                      // (nothing painted yet: the map it was made for)
  return out;
}
bool Document::holdsPaint(const QString& set, Channel ch) const {
  const QDir d(dir_); const auto ld = loaded_.find(set); const bool read = set == set_ || (ld != loaded_.end() && ld->second);
  auto filled = [this](const QImage& im) { if (im.isNull()) return false; const qint64 k = im.cacheKey(); auto f = empty_.find(k); if (f == empty_.end()) { if (empty_.size() > 4000) empty_.clear(); f = empty_.emplace(k, emptyImg(im)).first; } return !f->second; };
  for (const Layer& l : layers_) {
    if (!l.onlySets.isEmpty() && !l.onlySets.contains(set)) continue;
    if (l.kind == LayerKind::Fill && l.channel == ch && !l.base) return true;   // (a fill of that map covers the set â€” the base fill is the ground, not paint)
    if (l.kind != LayerKind::Paint) continue;
    if (l.channel == ch) { if (set == set_) { if (filled(l.image)) return true; continue; }
      const auto f = l.other.find(set); if (f != l.other.end()) { if (filled(f->second.image)) return true; continue; }
      if (!read && !dir_.isEmpty() && QFileInfo::exists(d.filePath(fileOf("layer", l.id, set)))) return true; continue; }
    const auto s = l.sheets.find(ch); if (s == l.sheets.end()) continue;
    if (set == set_) { if (filled(s->second.image)) return true; continue; }
    const auto f = s->second.other.find(set); if (f != s->second.other.end()) { if (filled(f->second)) return true; continue; }
    if (!read && !dir_.isEmpty() && QFileInfo::exists(d.filePath(fileOf(sheetKind(ch), l.id, set)))) return true; }
  return false;
}
bool Document::baseFills(Channel ch) {
  // (30.11: only a map with a solid ground â€” the gray masks, roughness, metal, opacity. A map whose empty texel means "made by the shader"
  //  or "none" â€” the Shade colour (the shade is made from the base colour, the material's tint), emission, the Material ID â€” is left clear:
  //  an opaque Shade fill had put one flat colour over every shadow of the set)
  const MapInfo& mi = mapInfo(ch); return mi.storage == Storage::Colour && qAlpha(mi.ground) == 255;
}
QColor Document::baseFillOf(Channel ch) {
  const MapInfo& mi = mapInfo(ch); return QColor(qRed(mi.ground), qGreen(mi.ground), qBlue(mi.ground));
}
Layer* Document::baseLayer() {
  for (Layer& l : layers_) if (l.base) return &l;
  for (Layer& l : layers_) { if (l.parent != -1) continue; if (l.kind == LayerKind::Fill && l.channel == Channel::Color && !l.gradLive) { l.base = true; return &l; } return nullptr; }   // (the bottom one only)
  return nullptr;
}
void Document::pruneSheets() {
  const QDir d(dir_);
  for (Layer& l : layers_) for (auto it = l.sheets.begin(); it != l.sheets.end();) {
    Layer::Sheet& sh = it->second; const Channel c = it->first;
    if (!sh.image.isNull() && emptyImg(sh.image)) sh.image = QImage();
    for (auto o = sh.other.begin(); o != sh.other.end();) { if (o->second.isNull() || emptyImg(o->second)) o = sh.other.erase(o); else ++o; }
    bool onDisk = false;                                            // (a set not read yet may hold it in its file)
    if (!dir_.isEmpty()) for (const SetInfo& x : sets_) { if (x.key == set_) continue; const auto ld = loaded_.find(x.key); if (ld != loaded_.end() && ld->second) continue;
      if (QFileInfo::exists(d.filePath(fileOf(sheetKind(c), l.id, x.key)))) { onDisk = true; break; } }
    if (sh.image.isNull() && sh.other.empty() && !onDisk) it = l.sheets.erase(it); else ++it; }
}
bool Document::clearMap(int id, Channel ch) {
  Layer* l = layer(id); if (!l || l->kind != LayerKind::Paint) return false;
  if (ch == l->channel) { if (!l->image.isNull()) l->image = blank(ch); for (auto& [k, p] : l->other) p.image = QImage(); return true; }
  return l->sheets.erase(ch) > 0;
}

QImage Document::flatten(Channel ch, bool keepAlpha) const {
  const MapInfo& mi = mapInfo(ch); QImage c = compose(ch); if (c.isNull() || mi.storage != Storage::Colour) return c;
  const int gr = qRed(mi.ground), gg = qGreen(mi.ground), gb = qBlue(mi.ground);
  if (keepAlpha && !mi.gray) return c;
  QImage out(c.size(), mi.gray ? QImage::Format_Grayscale8 : QImage::Format_RGB888);
  for (int y = 0; y < c.height(); y++) { const QRgb* p = reinterpret_cast<const QRgb*>(c.constScanLine(y)); uchar* o = out.scanLine(y);
    for (int x = 0; x < c.width(); x++) { const int a = qAlpha(p[x]); const int r = (qRed(p[x]) * a + gr * (255 - a) + 127) / 255, g = (qGreen(p[x]) * a + gg * (255 - a) + 127) / 255, b = (qBlue(p[x]) * a + gb * (255 - a) + 127) / 255;
      if (mi.gray) o[x] = uchar((r * 299 + g * 587 + b * 114 + 500) / 1000); else { o[x * 3] = uchar(r); o[x * 3 + 1] = uchar(g); o[x * 3 + 2] = uchar(b); } } }
  return out;
}

namespace {
// jobs spread over the cores (each a picture of its own: nothing shared between them)
// (bytesEach â€” what one job holds while it works: as many at once as fit in about 1.5 GB, so a set of 8K layers is not all in
// memory a second time while it is written or read)
template <class F> void inParallel(size_t n, qint64 bytesEach, F fn) {
  if (n <= 1) { if (n) fn(size_t(0)); return; }
  std::atomic<size_t> next{0}; auto work = [&] { for (;;) { const size_t i = next.fetch_add(1); if (i >= n) return; fn(i); } };
  const size_t room = size_t(std::clamp<qint64>((qint64(3) << 29) / std::max<qint64>(bytesEach, 1), 2, 8));
  const size_t nt = std::min({n, room, std::clamp<size_t>(std::thread::hardware_concurrency(), 1, 8)});
  std::vector<std::thread> ts; for (size_t i = 1; i < nt; i++) ts.emplace_back(work); work(); for (auto& t : ts) t.join();
}
// (written beside the file and put in its place when whole: a save cut short leaves the layer as it was saved before. PNG at a light
// compression â€” a big layer is written several times faster, a little larger)
bool savePng(const QImage& im, const QString& path) {
  QSaveFile f(path); if (!f.open(QIODevice::WriteOnly)) return false;
  if (!im.save(&f, "PNG", 80)) { f.cancelWriting(); return false; }
  return f.commit();
}
}  // namespace

// a layer's file: layer_<id>.png in the project's single texture, layer_<id>@<set>.png in a named UV set (the name made safe for a file)
QString Document::sheetKind(Channel ch) { return QStringLiteral("sheet") + QString::fromLatin1(mapInfo(ch).key); }   // (a sheet's file: sheet<map key>_<id>[@<set>].png)
QString Document::fileOf(const QString& kind, int id, const QString& set) {
  return set.isEmpty() ? QString("%1_%2.png").arg(kind).arg(id) : QString("%1_%2@%3.png").arg(kind).arg(id).arg(QString::fromLatin1(QUrl::toPercentEncoding(set)));
}

// only what changed since it was last written to (or read from) this folder: a layer is known by its picture's key, which Qt
// changes at every edit â€” a set of twenty 8K layers with one of them painted on writes that one. Every UV set's pixels are written;
// the files of layers that are no longer in the list are removed (a deleted layer's megabytes don't stay in the project for good)
// In three steps, so the slow one can run off the UI thread while painting goes on: savePlan â€” what has to be written (the pictures
// held as they are now: a layer painted on meanwhile parts from its copy by itself); saveWrite â€” the PNGs made and written (any
// thread); saveFinish â€” what was written noted, the files no layer owns removed (the thread of the document again)
Document::SavePlan Document::savePlan(const QString& dir) const {
  SavePlan p; p.dir = dir; p.set = set_; QDir d(dir); if (!d.mkpath(".")) return p; p.ok = true;
  Document* self = const_cast<Document*>(this);
  p.sameDir = !dir_.isEmpty() && QDir(dir_) == d;
  // (saved elsewhere: the sets not looked at yet go along — their files copied as they are, off the UI thread (saveWrite); reading
  // them all in first stood the program 2.3 s at an autosave in the Hair room, session 05.12)
  if (!dir_.isEmpty() && !p.sameDir) {
    static const QRegularExpression fre("^(layer|mask|sheet[a-z]+)_(\\d+)(@(.*))?\\.png$"); const QDir src(dir_);
    for (const QString& f : src.entryList({"layer_*.png", "mask_*.png", "sheet*_*.png"}, QDir::Files)) {
      const auto m = fre.match(f); if (!m.hasMatch()) continue; const QString set = QUrl::fromPercentEncoding(m.captured(4).toLatin1());
      if (set == set_) continue; const auto lf = loaded_.find(set); if (lf != loaded_.end() && lf->second) continue;
      p.copies.push_back({src.filePath(f), d.filePath(f)}); p.keep.insert(f); } }
  p.bytesEach = qint64(w_) * h_ * 4; p.loaded = loaded_;   // (the sets read by now: one first read while the files are being written keeps its files â€” they are not in keep)
  auto want = [&](const QImage& im, const QString& name) { p.keep.insert(name); const QString path = d.filePath(name); auto f = saved_.find(path);
    if (f != saved_.end() && f->second == im.cacheKey() && QFileInfo::exists(path)) return; p.jobs.push_back({im, path, im.cacheKey()}); };
  for (const Layer& l : layers_) {
    if (l.kind == LayerKind::Paint && !l.image.isNull()) want(l.image, fileOf("layer", l.id, set_));
    if (!l.mask.isNull()) want(l.mask, fileOf("mask", l.id, set_));
    for (const auto& [k, px] : l.other) { if (l.kind == LayerKind::Paint && !px.image.isNull()) want(px.image, fileOf("layer", l.id, k)); if (!px.mask.isNull()) want(px.mask, fileOf("mask", l.id, k)); }
    if (l.kind == LayerKind::Paint) for (const auto& [c, sh] : l.sheets) { if (!sh.image.isNull()) want(sh.image, fileOf(sheetKind(c), l.id, set_)); for (const auto& [k, im] : sh.other) if (!im.isNull()) want(im, fileOf(sheetKind(c), l.id, k)); }
  }
  return p;
}
std::vector<char> Document::saveWrite(const SavePlan& p) {
  std::vector<char> ok(p.jobs.size() + p.copies.size(), 0);
  inParallel(p.jobs.size(), p.bytesEach, [&](size_t i) { ok[i] = savePng(p.jobs[i].im, p.jobs[i].path); });
  for (size_t i = 0; i < p.copies.size(); i++) { const auto& [a, b] = p.copies[i]; QFile::remove(b); ok[p.jobs.size() + i] = QFile::copy(a, b) ? 1 : 0; }   // (the sets not read: their files as they are)
  return ok;
}
bool Document::saveFinish(const SavePlan& p, const std::vector<char>& ok) const {
  if (!p.ok) return false; Document* self = const_cast<Document*>(this); QDir d(p.dir);
  bool all = true; for (size_t i = 0; i < p.jobs.size(); i++) { if (i < ok.size() && ok[i]) saved_[p.jobs[i].path] = p.jobs[i].key; else all = false; }
  for (size_t i = 0; i < p.copies.size(); i++) if (p.jobs.size() + i >= ok.size() || !ok[p.jobs.size() + i]) all = false;
  // (a set not read from this folder yet keeps its files; of the others â€” what no layer owns goes)
  static const QRegularExpression re("^(layer|mask|sheet[a-z]+)_(\\d+)(@(.*))?\\.png$");
  if (all) for (const QString& f : d.entryList({"layer_*.png", "mask_*.png", "sheet*_*.png"}, QDir::Files)) { const auto m = re.match(f); if (!m.hasMatch() || p.keep.contains(f)) continue;
    const QString set = QUrl::fromPercentEncoding(m.captured(4).toLatin1()); const auto lf = p.loaded.find(set);
    if (set == p.set || !p.sameDir || (lf != p.loaded.end() && lf->second)) QFile::remove(d.filePath(f)); }
  if (p.mine) { self->dir_ = p.dir; self->loaded_[p.set] = true; }   // (the project's own folder: where the other sets are read from. A copy written elsewhere â€” an autosave â€” changes nothing of that)
  return all;
}
bool Document::saveTo(const QString& dir) const { const SavePlan p = savePlan(dir); return saveFinish(p, saveWrite(p)); }

void Document::loadSet(const QString& key, bool parked) {
  loaded_[key] = true; if (dir_.isEmpty()) return; const QDir d(dir_);
  QSize sz(w_, h_); if (parked) { sz = QSize(); for (const SetInfo& x : sets_) if (x.key == key) sz = QSize(x.w, x.h); }
  struct Job { Layer* l; bool mask; QString path; qint64 key = 0; QImage out; int sheet = -1; };
  std::vector<Job> jobs;
  for (Layer& l : layers_) {
    if (l.kind == LayerKind::Paint && QFileInfo::exists(d.filePath(fileOf("layer", l.id, key)))) jobs.push_back({&l, false, d.filePath(fileOf("layer", l.id, key))});
    if (QFileInfo::exists(d.filePath(fileOf("mask", l.id, key)))) jobs.push_back({&l, true, d.filePath(fileOf("mask", l.id, key))});
    if (l.kind == LayerKind::Paint) for (auto& [c, sh] : l.sheets) if (QFileInfo::exists(d.filePath(fileOf(sheetKind(c), l.id, key)))) { Job j{&l, false, d.filePath(fileOf(sheetKind(c), l.id, key))}; j.sheet = int(c); jobs.push_back(j); }
  }
  // (each put into its layer as it is read â€” the blank picture it replaces let go at once, not when all are in)
  inParallel(jobs.size(), qint64(std::max(1, sz.width())) * std::max(1, sz.height()) * 4, [&](size_t i) { Job& j = jobs[i]; QImage im(j.path); if (im.isNull() || (sz.isValid() && im.size() != sz)) return;
    im = im.convertToFormat(j.mask ? QImage::Format_Grayscale8 : formatOf(j.sheet >= 0 ? Channel(j.sheet) : j.l->channel)); j.key = im.cacheKey();
    if (parked || j.sheet >= 0) j.out = std::move(im); else (j.mask ? j.l->mask : j.l->image) = std::move(im); });
  for (Job& j : jobs) { if (!j.key) continue; saved_[j.path] = j.key;   // (as in the file: not written again until it changes)
    if (j.sheet >= 0) { Layer::Sheet& sh = j.l->sheets[Channel(j.sheet)]; if (parked) sh.other[key] = std::move(j.out); else sh.image = std::move(j.out); continue; }
    if (parked) { Layer::Pixels& p = j.l->other[key]; (j.mask ? p.mask : p.image) = std::move(j.out); } }
}

bool Document::loadFrom(const QString& dir) {
  const QDir d(dir); if (!d.exists()) return false;
  // (a paint layer has pixels only in the sets it was painted in: what has no file here stays empty until the brush comes)
  for (Layer& l : layers_) if (l.kind == LayerKind::Paint) { l.image = {}; for (auto& [c, sh] : l.sheets) { sh.image = {}; sh.other.clear(); } }
  dir_ = dir; loaded_.clear(); loadSet(set_, false);
  return true;
}

}  // namespace hm::paint

namespace hm::paint {

// the document with its pixels in one record (a reference plane's âœ drawing is kept inside the project file): the layers' records
// and each paint layer / mask as a PNG in base64
static QString pngB64(const QImage& im) { QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return QString::fromLatin1(b.toBase64()); }
QJsonObject Document::packJson() const {
  QJsonObject o = toJson(), px;
  for (const Layer& l : layers_) {
    if (l.kind == LayerKind::Paint && !l.image.isNull()) px[QString::number(l.id)] = pngB64(l.image);
    if (!l.mask.isNull()) px["m" + QString::number(l.id)] = pngB64(l.mask);
    for (const auto& [c, sh] : l.sheets) if (!sh.image.isNull()) px[QString("s%1_%2").arg(int(c)).arg(l.id)] = pngB64(sh.image);
  }
  o["px"] = px; return o;
}
bool Document::unpackJson(const QJsonObject& o) {
  if (!o.contains("layers")) return false;
  fromJson(o); const QJsonObject px = o.value("px").toObject();
  auto img = [&](const QString& k) { return QImage::fromData(QByteArray::fromBase64(px.value(k).toString().toLatin1()), "PNG"); };
  for (Layer& l : layers_) {
    if (l.kind == LayerKind::Paint) { QImage im = img(QString::number(l.id));
      if (!im.isNull() && im.size() == QSize(w_, h_)) l.image = im.convertToFormat(formatOf(l.channel)); }
    if (!l.mask.isNull()) { QImage m = img("m" + QString::number(l.id)); if (!m.isNull() && m.size() == QSize(w_, h_)) l.mask = m.convertToFormat(QImage::Format_Grayscale8); }
    for (auto& [c, sh] : l.sheets) { QImage im = img(QString("s%1_%2").arg(int(c)).arg(l.id)); if (!im.isNull() && im.size() == QSize(w_, h_)) sh.image = im.convertToFormat(formatOf(c)); }
  }
  return true;
}

}  // namespace hm::paint

namespace hm::paint {
// ---- the Face SDF map ----
namespace {
inline bool litPx(QRgb p) { return (qRed(p) * 299 + qGreen(p) * 587 + qBlue(p) * 114) / 1000 * qAlpha(p) / 255 > 127; }
template <class F> void sdfRows(int H, F f) { const int nt = std::clamp(int(std::thread::hardware_concurrency()), 1, 12); if (H < 64 || nt == 1) { f(0, H); return; }
  std::vector<std::thread> ts; const int step = (H + nt - 1) / nt; for (int k = 1; k < nt; k++) ts.emplace_back(f, std::min(H, k * step), std::min(H, (k + 1) * step)); f(0, std::min(H, step)); for (auto& t : ts) t.join(); }
}
std::vector<Document::SdfStep> Document::sdfSteps() const {
  std::vector<SdfStep> o;
  for (const Layer& l : layers_) if (l.kind == LayerKind::Paint && l.channel == Channel::FaceSdf && l.visible && l.sdfAngle >= 0 && !l.image.isNull() && l.image.size() == QSize(w_, h_) && (l.onlySets.isEmpty() || l.onlySets.contains(set_)))
    o.push_back({double(l.sdfAngle), l.image.format() == QImage::Format_ARGB32 ? l.image : l.image.convertToFormat(QImage::Format_ARGB32), l.id});
  std::stable_sort(o.begin(), o.end(), [](const SdfStep& a, const SdfStep& b) { return a.angle < b.angle; });
  return o;
}
QByteArray Document::sdfSig() const {
  QByteArray s = set_.toUtf8();
  for (const Layer& l : layers_) if (l.kind == LayerKind::Paint && l.channel == Channel::FaceSdf && l.sdfAngle >= 0)
    s += ' ' + QByteArray::number(l.id) + ':' + QByteArray::number(double(l.sdfAngle)) + ':' + QByteArray::number(int(l.visible)) + ':' + QByteArray::number(l.image.cacheKey());
  return s;
}
const QImage* Document::sdfOf() const {
  const auto f = sdf_.find(set_); if (f == sdf_.end() || f->second.second.size() != QSize(w_, h_) || f->second.first != sdfSig()) return nullptr;
  return &f->second.second;
}
int Document::sdfLayerAt(double angle, double tol) const {
  int best = -1; double bd = tol + 1e-9;
  for (const Layer& l : layers_) if (l.kind == LayerKind::Paint && l.channel == Channel::FaceSdf && l.sdfAngle > 0 && std::abs(l.sdfAngle - angle) <= bd) { bd = std::abs(l.sdfAngle - angle); best = l.id; }
  return best;
}
int Document::sdfBase() const { for (const Layer& l : layers_) if (l.kind == LayerKind::Paint && l.channel == Channel::FaceSdf && l.sdfAngle == 0.f) return l.id; return -1; }
QImage Document::sdfMake(const std::vector<SdfStep>& steps) {
  if (steps.size() < 2) return {};
  std::vector<QImage> lit; std::vector<double> at; for (const SdfStep& s : steps) { lit.push_back(s.img); at.push_back(std::clamp(s.angle / 180.0, 0.0, 1.0)); }
  for (size_t k = 1; k < at.size(); k++) if (at[k] <= at[k - 1]) at[k] = std::min(1.0, at[k - 1] + 1e-4);   // (two steps of one angle: kept apart)
  const FaceSdfResult R = faceSdf(lit, {}, at); return R.err.isEmpty() ? R.sdf : QImage();
}
// what is shown: on the face (the base) â€” lit white / the shadow dark at the angle shown: a step of that angle as painted, else the SDF's
// threshold there, else (not made yet) the nearest step below; off the face â€” nothing
QImage Document::sdfPreview(const QRect& r) const {
  QImage out(r.size(), QImage::Format_ARGB32); out.fill(0);
  const std::vector<SdfStep> st = sdfSteps(); if (st.empty() || st.front().angle > 0.5) return out;
  const QImage& base = st.front().img; const QImage* ex = nullptr; const QImage* low = nullptr;
  for (const SdfStep& x : st) { if (x.angle > 0.5 && std::abs(x.angle - sdfView) < 0.5) ex = &x.img; if (x.angle > 0.5 && x.angle <= sdfView + 0.5) low = &x.img; }
  const QImage* T = ex ? nullptr : sdfOf(); const int thr = int(std::clamp(double(sdfView) / 180.0, 0.0, 1.0) * 65535.0);
  uchar* const ob = out.bits(); const qsizetype obpl = out.bytesPerLine();
  sdfRows(r.height(), [&](int y0, int y1) { for (int y = y0; y < y1; y++) { const int iy = r.y() + y; QRgb* o = reinterpret_cast<QRgb*>(ob + obpl * y);
      const QRgb* b = reinterpret_cast<const QRgb*>(base.constScanLine(iy)); const QRgb* e = ex ? reinterpret_cast<const QRgb*>(ex->constScanLine(iy)) : nullptr;
      const QRgb* lw = low ? reinterpret_cast<const QRgb*>(low->constScanLine(iy)) : nullptr; const quint16* t = T ? reinterpret_cast<const quint16*>(T->constScanLine(iy)) : nullptr;
      for (int x = 0; x < r.width(); x++) { const int ix = r.x() + x; if (!litPx(b[ix])) continue;
        const bool lit = e ? litPx(e[ix]) : t ? int(t[ix]) > thr : lw ? litPx(lw[ix]) : true;
        o[x] = lit ? qRgb(255, 255, 255) : qRgb(52, 52, 66); } } });
  return out;
}
QImage Document::sdfStepInit(double angle) const {
  const float keep = sdfView; const_cast<Document*>(this)->sdfView = float(angle);
  QImage pv = sdfPreview(QRect(0, 0, w_, h_)); const_cast<Document*>(this)->sdfView = keep;
  sdfRows(pv.height(), [&](int y0, int y1) { for (int y = y0; y < y1; y++) { QRgb* p = reinterpret_cast<QRgb*>(pv.scanLine(y)); for (int x = 0; x < pv.width(); x++) if (qAlpha(p[x]) && qRed(p[x]) < 128) p[x] = qRgb(0, 0, 0); } });
  return pv;   // (white lit, black in shadow, clear off the face)
}
QImage Document::sdfPicture() const {
  const QImage* T = sdfOf(); if (!T) return {};
  QImage o(T->size(), QImage::Format_ARGB32); uchar* const ob = o.bits(); const qsizetype obpl = o.bytesPerLine();
  sdfRows(o.height(), [&](int y0, int y1) { for (int y = y0; y < y1; y++) { const quint16* t = reinterpret_cast<const quint16*>(T->constScanLine(y)); QRgb* p = reinterpret_cast<QRgb*>(ob + obpl * y);
      for (int x = 0; x < o.width(); x++) { const int v = t[x] >> 8; p[x] = qRgb(v, v, v); } } });
  return o;
}
}  // namespace hm::paint
