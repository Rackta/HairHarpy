#include "scene/Toon.h"
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <map>
#include <set>
#include <algorithm>
#include <cmath>

namespace hm::toon {

const char* slotName(int s) {
  static const char* N[SlotCount] = {"BaseColor", "ShadeColor", "ShadowMask", "Specular", "RimMask", "Emission", "Normal", "Flow", "FaceSDF", "OutlineWidth", "OverHair", "ID", "Roughness", "Metallic", "Opacity", "FlowCoords", "HairShape", "Glitter", "HeadBall"};
  return s >= 0 && s < SlotCount ? N[s] : "";
}
const char* slotFileKey(int s) {
  static const char* K[SlotCount] = {"mapBase", "mapShade", "mapMask", "mapSpec", "mapRim", "mapEmission", "mapNormal", "mapFlow", "sdfPath", "mapOutline", "mapOverHair", "mapId", "mapRoughness", "mapMetallic", "mapOpacity", "mapFlowUV", "mapHairShape", "mapGlitter", "mapHeadBall"};
  return s >= 0 && s < SlotCount ? K[s] : "";
}
QString smartRefOf(const QString& set, int slot) { return QString("smart:%1|%2").arg(set).arg(slot); }
bool smartRef(const QString& v, QString* set, int* slot) {
  if (!v.startsWith("smart:")) return false; const int bar = v.lastIndexOf('|'); if (bar < 6) return false;
  if (set) *set = v.mid(6, bar - 6); if (slot) *slot = v.mid(bar + 1).toInt(); return true;
}
bool slotSrgb(int s) { return s == SBase || s == SShade || s == SEmission; }

const std::vector<ModuleDef>& modules() {
  static const std::vector<ModuleDef> M = {
    {"base", QT_TRANSLATE_NOOP("QObject", "Base colour"), QT_TRANSLATE_NOOP("QObject", "The lit colour: the Base colour map (or the model's own texture) times the tint"), QT_TRANSLATE_NOOP("QObject", "Base colour")},
    {"normal", QT_TRANSLATE_NOOP("QObject", "Normals"), QT_TRANSLATE_NOOP("QObject", "The Normal map of the Paint room (the painted bump, the bake through its mask) bending the light"), QT_TRANSLATE_NOOP("QObject", "Relief")},
    {"bands", QT_TRANSLATE_NOOP("QObject", "Light steps"), QT_TRANSLATE_NOOP("QObject", "The light cut into steps by the angle to the light: lit, the terminator, the penumbra, the shadow (Guilty Gear's / your MF_MainShader's 1-2-3)"), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {"line", QT_TRANSLATE_NOOP("QObject", "Terminator line"), QT_TRANSLATE_NOOP("QObject", "A coloured line where the light turns into the penumbra — the warm edge of a cel shadow"), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {"shade", QT_TRANSLATE_NOOP("QObject", "Shade colour"), QT_TRANSLATE_NOOP("QObject", "The colour in the shadow: the base colour darkened — its hue turned, saturation and value changed — and tinted: by the Tint, and where the Shade colour map is painted by its colours over it"), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {"mask", QT_TRANSLATE_NOOP("QObject", "Shadow mask"), QT_TRANSLATE_NOOP("QObject", "How far the Shadow mask (50 % gray — no change) moves the place where the light turns"), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {"sdf", QT_TRANSLATE_NOOP("QObject", "Face shadow (SDF)"), QT_TRANSLATE_NOOP("QObject", "The face's shadow from a signed-distance picture as Genshin's: the light's turn about the head (the head locator) against the picture — a clean nose / cheek shadow at every angle"), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {"matid", QT_TRANSLATE_NOOP("QObject", "Material ID"), QT_TRANSLATE_NOOP("QObject", "The Material ID map's zones (red, green, blue, the rest) each tint the shadow its own way"), QT_TRANSLATE_NOOP("QObject", "Shadows")},
    {"spec", QT_TRANSLATE_NOOP("QObject", "Highlight"), QT_TRANSLATE_NOOP("QObject", "A hard highlight where the surface faces the light and the eye, through the Highlight mask"), QT_TRANSLATE_NOOP("QObject", "Highlights")},
    {"aniso", QT_TRANSLATE_NOOP("QObject", "Hair highlight"), QT_TRANSLATE_NOOP("QObject", "The anisotropic band across the strands (Kajiya-Kay): along the Flow map, or along the UV's V / U; a second band shifted"), QT_TRANSLATE_NOOP("QObject", "Highlights")},
    {"glitter", QT_TRANSLATE_NOOP("QObject", "Glitter"), QT_TRANSLATE_NOOP("QObject", "Sequins, glitter: tiny flakes scattered over the cloth, each turned its own way — it flashes where its face mirrors the light into the eye, so they twinkle as the camera or the light moves. Where: the Glitter mask"), QT_TRANSLATE_NOOP("QObject", "Highlights")},
    {"rim", QT_TRANSLATE_NOOP("QObject", "Rim light"), QT_TRANSLATE_NOOP("QObject", "A rim on the edge seen from the camera, through the Rim mask"), QT_TRANSLATE_NOOP("QObject", "Rim")},
    {"emission", QT_TRANSLATE_NOOP("QObject", "Emission"), QT_TRANSLATE_NOOP("QObject", "What glows by itself: the Emission map times its colour"), QT_TRANSLATE_NOOP("QObject", "Emission")},
    {"outline", QT_TRANSLATE_NOOP("QObject", "Outline"), QT_TRANSLATE_NOOP("QObject", "The inverted hull: the mesh pushed out along its normals by the width (screen pixels) times the Outline width map, its back faces in the line's colour"), QT_TRANSLATE_NOOP("QObject", "Outline")},
    {"over", QT_TRANSLATE_NOOP("QObject", "Over the hair"), QT_TRANSLATE_NOOP("QObject", "For the parts whose role is Over the hair (brows, lashes): how strongly they show through the hair (times the Over hair map), and between which angles of the face to the camera (the head locator) — none from the side and the back"), QT_TRANSLATE_NOOP("QObject", "Over the hair")},
    {"surface", QT_TRANSLATE_NOOP("QObject", "Surface"), QT_TRANSLATE_NOOP("QObject", "How the standard material takes the light: rough or glossy, metal or not"), QT_TRANSLATE_NOOP("QObject", "Surface")},
    {"light", QT_TRANSLATE_NOOP("QObject", "Light"), QT_TRANSLATE_NOOP("QObject", "The light's strength and the ambient added everywhere"), QT_TRANSLATE_NOOP("QObject", "Light")},
  };
  return M;
}

#define MAPTIP QT_TRANSLATE_NOOP("QObject", "The picture: a file, or a SmartTexture — the layers painted in the Paint room (the texture library on the right: drag one onto the slot)")
const std::vector<ParamDef>& params() {
  static const std::vector<ParamDef> P = {
    {"baseTint", QT_TRANSLATE_NOOP("QObject", "Tint"), "base", 'c', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "Multiplies the base colour")},
    {"mapBase", QT_TRANSLATE_NOOP("QObject", "Map"), "base", 's', 0, 0, 0, MAPTIP},
    {"mapOpacity", QT_TRANSLATE_NOOP("QObject", "Opacity map"), "base", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "Where it is see-through: the picture's gray (white — solid)")},
    {"alphaFromBase", QT_TRANSLATE_NOOP("QObject", "Map's alpha"), "base", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "The base map's own alpha is its opacity")},
    {"roughness", QT_TRANSLATE_NOOP("QObject", "Roughness"), "surface", 'f', 0, 1, 0.6, QT_TRANSLATE_NOOP("QObject", "0 — a mirror's sharp highlight, 1 — none: a matte surface")},
    {"metallic", QT_TRANSLATE_NOOP("QObject", "Metallic"), "surface", 'f', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "1 — a metal: the highlights take the base colour, no diffuse light")},
    {"specular", QT_TRANSLATE_NOOP("QObject", "Specular"), "surface", 'f', 0, 1, 0.5, QT_TRANSLATE_NOOP("QObject", "How strong a non-metal's highlights are")},
    {"clay", QT_TRANSLATE_NOOP("QObject", "Sculpting clay"), "surface", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "The light wrapped round the forms, the edges darker — as a sculpting program shows clay")},
    {"mapRoughness", QT_TRANSLATE_NOOP("QObject", "Roughness map"), "surface", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "Where it is rough and where glossy, texel by texel (white — matte, black — a mirror): in place of the Roughness above. ") MAPTIP},
    {"mapMetallic", QT_TRANSLATE_NOOP("QObject", "Metallic map"), "surface", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "Where it is metal (white) and where not (black), texel by texel: in place of the Metallic above. ") MAPTIP},
    {"bandsOn", QT_TRANSLATE_NOOP("QObject", "On"), "bands", 'b', 0, 1, 1, ""},
    {"terminator", QT_TRANSLATE_NOOP("QObject", "Terminator"), "bands", 'f', 0, 1, 0.55, QT_TRANSLATE_NOOP("QObject", "Where the light turns: above — lit, below — the penumbra")},
    {"shadow", QT_TRANSLATE_NOOP("QObject", "Shadow"), "bands", 'f', 0, 1, 0.35, QT_TRANSLATE_NOOP("QObject", "Below it: the full shadow (between it and the terminator — the penumbra)")},
    {"soft", QT_TRANSLATE_NOOP("QObject", "Softness"), "bands", 'f', 0, 0.2, 0.015, QT_TRANSLATE_NOOP("QObject", "How soft the steps' edges are")},
    {"lineOn", QT_TRANSLATE_NOOP("QObject", "On"), "line", 'b', 0, 1, 1, ""},
    {"lineColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "line", 'c', 0, 0, 0, ""},
    {"lineWidth", QT_TRANSLATE_NOOP("QObject", "Width"), "line", 'f', 0, 0.2, 0.02, ""},
    {"lineIntensity", QT_TRANSLATE_NOOP("QObject", "Opacity"), "line", 'f', 0, 1, 0.3, QT_TRANSLATE_NOOP("QObject", "How much the line shows: 0 — not at all, 1 — its colour in full")},
    {"shadeOn", QT_TRANSLATE_NOOP("QObject", "On"), "shade", 'b', 0, 1, 1, ""},
    {"shadeColor", QT_TRANSLATE_NOOP("QObject", "Tint"), "shade", 'c', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "The shadows' tint — the bottom layer of the Shade colour map: where nothing is painted on it, this colour tints the darkened base colour; on export it is merged with the painted colours into one map")},
    {"shadeTint", QT_TRANSLATE_NOOP("QObject", "Tint amount"), "shade", 'f', 0, 1, 0.35, QT_TRANSLATE_NOOP("QObject", "How strongly the tint — the Tint and the colours painted on the Shade colour map — colours the shadow")},
    {"shadeHue", QT_TRANSLATE_NOOP("QObject", "Hue turn"), "shade", 'f', -0.5, 0.5, 0.03, QT_TRANSLATE_NOOP("QObject", "The base colour's hue turned in the shadow (of a full turn)")},
    {"shadeSat", QT_TRANSLATE_NOOP("QObject", "Saturation"), "shade", 'f', 0, 3, 1.25, ""},
    {"shadeVal", QT_TRANSLATE_NOOP("QObject", "Value"), "shade", 'f', 0, 1.5, 0.62, ""},
    {"penumbraMix", QT_TRANSLATE_NOOP("QObject", "Penumbra mix"), "shade", 'f', 0, 1, 0.5, QT_TRANSLATE_NOOP("QObject", "The penumbra between the shade (0) and the lit colour (1)")},
    {"mapShade", QT_TRANSLATE_NOOP("QObject", "Map"), "shade", 's', 0, 0, 0, MAPTIP},
    {"maskOn", QT_TRANSLATE_NOOP("QObject", "On"), "mask", 'b', 0, 1, 1, ""},
    {"maskShift", QT_TRANSLATE_NOOP("QObject", "Strength"), "mask", 'f', 0, 1, 0.5, QT_TRANSLATE_NOOP("QObject", "How far the Shadow mask moves the terminator")},
    {"mapMask", QT_TRANSLATE_NOOP("QObject", "Map"), "mask", 's', 0, 0, 0, MAPTIP},
    {"normalOn", QT_TRANSLATE_NOOP("QObject", "On"), "normal", 'b', 0, 1, 1, ""},
    {"normalStrength", QT_TRANSLATE_NOOP("QObject", "Strength"), "normal", 'f', 0, 2, 1, ""},
    {"mapNormal", QT_TRANSLATE_NOOP("QObject", "Map"), "normal", 's', 0, 0, 0, MAPTIP},
    {"specOn", QT_TRANSLATE_NOOP("QObject", "On"), "spec", 'b', 0, 1, 1, ""},
    {"specColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "spec", 'c', 0, 0, 0, ""},
    {"specSize", QT_TRANSLATE_NOOP("QObject", "Size"), "spec", 'f', 0, 1, 0.05, QT_TRANSLATE_NOOP("QObject", "How wide the highlight is")},
    {"specSoft", QT_TRANSLATE_NOOP("QObject", "Softness"), "spec", 'f', 0, 0.2, 0.01, ""},
    {"specIntensity", QT_TRANSLATE_NOOP("QObject", "Strength"), "spec", 'f', 0, 2, 0.25, ""},
    {"mapSpec", QT_TRANSLATE_NOOP("QObject", "Map"), "spec", 's', 0, 0, 0, MAPTIP},
    {"anisoOn", QT_TRANSLATE_NOOP("QObject", "On"), "aniso", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "Usually on the hair's materials only")},
    {"anisoAxis", QT_TRANSLATE_NOOP("QObject", "Strands run"), "aniso", 'e', 0, 2, 1, QT_TRANSLATE_NOOP("QObject", "Along the Flow map where it is painted; along the UV's V (the hair cards' usual) or U elsewhere")},
    {"anisoColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "aniso", 'c', 0, 0, 0, ""},
    {"anisoStrength", QT_TRANSLATE_NOOP("QObject", "Strength"), "aniso", 'f', 0, 2, 0.6, ""},
    {"anisoWidth", QT_TRANSLATE_NOOP("QObject", "Sharpness"), "aniso", 'f', 1, 300, 80, QT_TRANSLATE_NOOP("QObject", "Higher — a thinner band")},
    {"anisoShift", QT_TRANSLATE_NOOP("QObject", "Shift"), "aniso", 'f', -1, 1, 0, QT_TRANSLATE_NOOP("QObject", "Moves the band along the strand")},
    {"aniso2", QT_TRANSLATE_NOOP("QObject", "Second band"), "aniso", 'f', 0, 1, 0.3, QT_TRANSLATE_NOOP("QObject", "The second, shifted band's strength")},
    {"aniso2Shift", QT_TRANSLATE_NOOP("QObject", "Second shift"), "aniso", 'f', -1, 1, 0.15, ""},
    {"anisoHead", QT_TRANSLATE_NOOP("QObject", "Round the head"), "aniso", 'f', 0, 1, 1, QT_TRANSLATE_NOOP("QObject", "The band as on a ball round the head locator: one ring round the head, not a spot on every card of the hairdo. 0 — each card's own normal")},
    {"hairRound", QT_TRANSLATE_NOOP("QObject", "Round the head: shadows too"), "aniso", 'f', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "The hair lit by smooth normals — a ball round the head locator — instead of every card's own: the shadow's edge one clean line over the whole hairdo, as the games do it (spherical normals copied onto the hair: Genshin, Wuthering Waves). The Shadow mask then draws the strands' shadows over it. 0 — each card's own normal")},
    {"anisoJag", QT_TRANSLATE_NOOP("QObject", "Jagged edge"), "aniso", 'f', 0, 0.6, 0.15, QT_TRANSLATE_NOOP("QObject", "Every strand moves the band a little its own way: a toothed edge along the strands, as drawn")},
    {"anisoStrands", QT_TRANSLATE_NOOP("QObject", "Strands across"), "aniso", 'f', 4, 200, 60, QT_TRANSLATE_NOOP("QObject", "How many strands the jagged edge counts across the texture (along its U)")},
    {"anisoWave", QT_TRANSLATE_NOOP("QObject", "Waves"), "aniso", 'f', 0, 1, 0.5, QT_TRANSLATE_NOOP("QObject", "The teeth's lengths swell and die away round the head in waves of three lengths laid over each other — bunches of long spikes, quiet stretches between, as a sound wave")},
    {"anisoVary", QT_TRANSLATE_NOOP("QObject", "Spikes"), "aniso", 'f', 0, 1, 0.5, QT_TRANSLATE_NOOP("QObject", "Each strand's tooth its own length — mostly short, now and then a long one — pointed, the strands wider and narrower: a hand-drawn edge, not one tooth stamped over and over")},
    {"anisoHard", QT_TRANSLATE_NOOP("QObject", "Toon edge"), "aniso", 'f', 0, 1, 0.7, QT_TRANSLATE_NOOP("QObject", "0 — the band fades out softly; 1 — a crisp drawn edge")},
    {"anisoView", QT_TRANSLATE_NOOP("QObject", "Follows the camera"), "aniso", 'f', 0, 1, 1, QT_TRANSLATE_NOOP("QObject", "1 — the ring stands where the eye sees it, from any side and in the shade too, as the anime ring (Unity Toon Shader's Angel Ring); 0 — by the light, gone on the shadow side")},
    {"anisoLit", QT_TRANSLATE_NOOP("QObject", "Hidden in the shadow"), "aniso", 'f', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "The band shows only where the hair is lit — in the shadow it goes out, as the games' hair maps do it. 0 — seen in the shade too")},
    {"mapFlow", QT_TRANSLATE_NOOP("QObject", "Flow map"), "aniso", 's', 0, 0, 0, MAPTIP},
    {"anisoFlows", QT_TRANSLATE_NOOP("QObject", "Placed by the hair flows"), "aniso", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "Off — one ring round the head, its shape painted in the Highlight mask (the games' way). On — the band stands along each strand by the flow coordinates below (Paint: Map - Flow coordinates), VNShader's way")},
    {"mapFlowUV", QT_TRANSLATE_NOOP("QObject", "Flow coordinates"), "aniso", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "The hair flows' coordinates (Paint → Panels → Hair flows): where they are, the band stands at its place along each strand from the root, toothed by each strand's strips — VNShader's way")},
    {"anisoSlide", QT_TRANSLATE_NOOP("QObject", "Slides with the view"), "aniso", 'f', 0, 1, 0.25, QT_TRANSLATE_NOOP("QObject", "With the flow coordinates: how far the band moves along the strands as the camera looks from above or below")},
    {"mapHairShape", QT_TRANSLATE_NOOP("QObject", "Highlight shape"), "aniso", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "With the flow coordinates: the band's shape painted in a picture (Paint -> Panels -> Highlight shape) - across one strip of a strand (repeated over every strip) and along the band, the root at the top; white is the highlight. Any shader can read it by the flow coordinates (UV3)")},
    {"anisoShapeH", QT_TRANSLATE_NOOP("QObject", "Shape height"), "aniso", 'f', 0.2, 4, 1, QT_TRANSLATE_NOOP("QObject", "With a highlight shape: how much of the strand's length its picture covers")},
    {"anisoStrips", QT_TRANSLATE_NOOP("QObject", "Strips per strand"), "aniso", 'f', 1, 80, 5, QT_TRANSLATE_NOOP("QObject", "With the flow coordinates: the teeth across each strand")},
    {"glitterOn", QT_TRANSLATE_NOOP("QObject", "On"), "glitter", 'b', 0, 1, 0, ""},
    {"glitterColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "glitter", 'c', 0, 0, 0, ""},
    {"glitterStrength", QT_TRANSLATE_NOOP("QObject", "Strength"), "glitter", 'f', 0, 6, 2, QT_TRANSLATE_NOOP("QObject", "How bright a flash is")},
    {"glitterDensity", QT_TRANSLATE_NOOP("QObject", "Density"), "glitter", 'f', 20, 4000, 500, QT_TRANSLATE_NOOP("QObject", "How many flakes across the texture (along its U): more — smaller and closer")},
    {"glitterSize", QT_TRANSLATE_NOOP("QObject", "Size"), "glitter", 'f', 0.05, 1, 0.45, QT_TRANSLATE_NOOP("QObject", "A flake's size in its place: 1 — the flakes touch")},
    {"glitterAmount", QT_TRANSLATE_NOOP("QObject", "Amount"), "glitter", 'f', 0, 1, 0.7, QT_TRANSLATE_NOOP("QObject", "How many of the places hold a flake")},
    {"glitterTilt", QT_TRANSLATE_NOOP("QObject", "Scatter"), "glitter", 'f', 0, 1, 0.5, QT_TRANSLATE_NOOP("QObject", "How far each flake is turned from the cloth: 0 — all lie flat and flash together in the highlight; 1 — every way, flashes all over the cloth")},
    {"glitterSharp", QT_TRANSLATE_NOOP("QObject", "Sparkle"), "glitter", 'f', 0, 1, 0.6, QT_TRANSLATE_NOOP("QObject", "How narrow the angle a flake flashes at: higher — fewer flash at once, each brief")},
    {"glitterShade", QT_TRANSLATE_NOOP("QObject", "In the shadow"), "glitter", 'f', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "0 — only on the lit side; 1 — they flash in the shadow too")},
    {"glitterBase", QT_TRANSLATE_NOOP("QObject", "Takes the colour"), "glitter", 'f', 0, 1, 0.25, QT_TRANSLATE_NOOP("QObject", "The flashes tinted by the cloth's colour: 0 — the Colour alone")},
    {"mapHeadBall", QT_TRANSLATE_NOOP("QObject", "Head ball mask"), "aniso", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "Where Round the head holds (white) and where a part keeps its own normals (black) — a bun, a ponytail, a braid given their normals in Topology (Normals: Sphere, Tube) stay round on their own, the head's ball does not override them. Paint room: the Head ball mask map. ") MAPTIP},
    {"mapGlitter", QT_TRANSLATE_NOOP("QObject", "Glitter mask"), "glitter", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "Where the sequins are (white) and where none (black); none — over the whole material. ") MAPTIP},
    {"rimOn", QT_TRANSLATE_NOOP("QObject", "On"), "rim", 'b', 0, 1, 1, ""},
    {"rimColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "rim", 'c', 0, 0, 0, ""},
    {"rimWidth", QT_TRANSLATE_NOOP("QObject", "Width"), "rim", 'f', 0, 1, 0.3, QT_TRANSLATE_NOOP("QObject", "How far in from the edge")},
    {"rimSoft", QT_TRANSLATE_NOOP("QObject", "Softness"), "rim", 'f', 0, 0.3, 0.04, ""},
    {"rimIntensity", QT_TRANSLATE_NOOP("QObject", "Strength"), "rim", 'f', 0, 2, 0.35, ""},
    {"rimLitOnly", QT_TRANSLATE_NOOP("QObject", "Lit side only"), "rim", 'b', 0, 1, 1, QT_TRANSLATE_NOOP("QObject", "Only where the light falls")},
    {"mapRim", QT_TRANSLATE_NOOP("QObject", "Map"), "rim", 's', 0, 0, 0, MAPTIP},
    {"sdfOn", QT_TRANSLATE_NOOP("QObject", "On"), "sdf", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "Usually on the face's material only; needs the head locator")},
    {"sdfPath", QT_TRANSLATE_NOOP("QObject", "Picture"), "sdf", 's', 0, 0, 0, QT_TRANSLATE_NOOP("QObject", "The face shadow's signed-distance picture (its red: the light's angle where each texel turns dark, lit from the left)")},
    {"sdfSoft", QT_TRANSLATE_NOOP("QObject", "Softness"), "sdf", 'f', 0, 0.2, 0.02, ""},
    {"sdfFlip", QT_TRANSLATE_NOOP("QObject", "Flip U"), "sdf", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "The picture made for light from the right")},
    {"emisOn", QT_TRANSLATE_NOOP("QObject", "On"), "emission", 'b', 0, 1, 1, ""},
    {"emisColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "emission", 'c', 0, 0, 0, ""},
    {"emisIntensity", QT_TRANSLATE_NOOP("QObject", "Strength"), "emission", 'f', 0, 5, 1, ""},
    {"mapEmission", QT_TRANSLATE_NOOP("QObject", "Map"), "emission", 's', 0, 0, 0, MAPTIP},
    {"outlineOn", QT_TRANSLATE_NOOP("QObject", "On"), "outline", 'b', 0, 1, 1, ""},
    {"outlineColor", QT_TRANSLATE_NOOP("QObject", "Colour"), "outline", 'c', 0, 0, 0, ""},
    {"outlineWidth", QT_TRANSLATE_NOOP("QObject", "Width"), "outline", 'f', 0, 12, 1.5, QT_TRANSLATE_NOOP("QObject", "Pixels at 1.5 m from the camera when Fixed on the model, else pixels on the screen at any distance; times the Outline width map")},
    {"outlineFixed", QT_TRANSLATE_NOOP("QObject", "Fixed on the model"), "outline", 'b', 0, 1, 1, QT_TRANSLATE_NOOP("QObject", "The line keeps its width on the model: thinner as the camera goes away, as the model itself (02.12). Off — the same pixels at any distance")},
    {"outlineScreen", QT_TRANSLATE_NOOP("QObject", "Lines at the joins"), "outline", 'b', 0, 1, 0, QT_TRANSLATE_NOOP("QObject", "Drawn from the picture instead of the pushed-out mesh: the same width everywhere, and the line also runs where parts meet — a strand lying on the head, the fringe on the face. Exported: the web draws it in hh.render, Unity with the HH Toon Screen Outline renderer feature, Unreal as a post process (there the parts of one mesh get a line only where the depth jumps)")},
    {"mapOutline", QT_TRANSLATE_NOOP("QObject", "Width map"), "outline", 's', 0, 0, 0, MAPTIP},
    {"overOn", QT_TRANSLATE_NOOP("QObject", "On"), "over", 'b', 0, 1, 1, ""},
    {"role", QT_TRANSLATE_NOOP("QObject", "Role"), "over", 'e', 0, 2, 0, QT_TRANSLATE_NOOP("QObject", "Hair — the hair (the parts over the hair show through it); Over the hair — brows, lashes, the eyes: seen through the hair where the face looks at the camera (the head locator)")},
    {"overStrength", QT_TRANSLATE_NOOP("QObject", "Strength"), "over", 'f', 0, 1, 1, QT_TRANSLATE_NOOP("QObject", "Times the Over hair map")},
    {"faceFrom", QT_TRANSLATE_NOOP("QObject", "Fades from"), "over", 'f', -1, 1, 0.15, QT_TRANSLATE_NOOP("QObject", "The face turned this far from the camera (1 — straight at it, 0 — the side): nothing through the hair")},
    {"faceTo", QT_TRANSLATE_NOOP("QObject", "Full at"), "over", 'f', -1, 1, 0.55, QT_TRANSLATE_NOOP("QObject", "From here on: fully through the hair")},
    {"mapOverHair", QT_TRANSLATE_NOOP("QObject", "Map"), "over", 's', 0, 0, 0, MAPTIP},
    {"idOn", QT_TRANSLATE_NOOP("QObject", "On"), "matid", 'b', 0, 1, 0, ""},
    {"idTint1", QT_TRANSLATE_NOOP("QObject", "Red zone"), "matid", 'c', 0, 0, 0, ""},
    {"idTint2", QT_TRANSLATE_NOOP("QObject", "Green zone"), "matid", 'c', 0, 0, 0, ""},
    {"idTint3", QT_TRANSLATE_NOOP("QObject", "Blue zone"), "matid", 'c', 0, 0, 0, ""},
    {"idTint4", QT_TRANSLATE_NOOP("QObject", "The rest"), "matid", 'c', 0, 0, 0, ""},
    {"mapId", QT_TRANSLATE_NOOP("QObject", "Map"), "matid", 's', 0, 0, 0, MAPTIP},
    {"lightOn", QT_TRANSLATE_NOOP("QObject", "On"), "light", 'b', 0, 1, 1, ""},
    {"lightIntensity", QT_TRANSLATE_NOOP("QObject", "Light"), "light", 'f', 0, 3, 1, ""},
    {"ambientColor", QT_TRANSLATE_NOOP("QObject", "Ambient colour"), "light", 'c', 0, 0, 0, ""},
    {"ambientI", QT_TRANSLATE_NOOP("QObject", "Ambient"), "light", 'f', 0, 1, 0.08, ""},
  };
  return P;
}

QColor colorDef(const char* key) {
  const QString k = QString::fromLatin1(key);
  if (k == "lineColor") return QColor(255, 138, 92);
  if (k == "shadeColor") return QColor(125, 112, 184);
  if (k == "ambientColor") return QColor(60, 66, 80);
  if (k == "outlineColor") return QColor(30, 22, 32);
  if (k == "anisoColor") return QColor(255, 250, 235);
  return QColor(255, 255, 255);
}
QStringList enumOpts(const char* key) { const QString k = QString::fromLatin1(key); if (k == "anisoAxis") return {"Flow map", "Along V", "Along U"}; if (k == "role") return {"Ordinary", "Hair", "Over the hair"}; return {}; }

QJsonObject defaults() {
  QJsonObject o;
  for (const ParamDef& d : params()) {
    if (d.kind == 'c') o[d.key] = colorDef(d.key).name(); else if (d.kind == 'b') o[d.key] = d.def > 0.5; else if (d.kind == 's') o[d.key] = QString(); else o[d.key] = d.def; }
  return o;
}
QJsonObject merged(const QJsonObject& base, const QJsonObject& over) { QJsonObject o = defaults(); for (auto it = base.begin(); it != base.end(); ++it) o[it.key()] = it.value(); for (auto it = over.begin(); it != over.end(); ++it) o[it.key()] = it.value(); return o; }
double num(const QJsonObject& p, const char* key) { const QJsonValue v = p.value(key); if (v.isDouble()) return v.toDouble(); for (const ParamDef& d : params()) if (!qstrcmp(d.key, key)) return d.def; return 0; }
QColor col(const QJsonObject& p, const char* key) { const QColor c(p.value(key).toString()); return c.isValid() ? c : colorDef(key); }
bool flag(const QJsonObject& p, const char* key) { const QJsonValue v = p.value(key); if (v.isBool()) return v.toBool(); for (const ParamDef& d : params()) if (!qstrcmp(d.key, key)) return d.def > 0.5; return false; }
QString str(const QJsonObject& p, const char* key) { return p.value(key).toString(); }

void Head::axes(double f[3], double u[3], double r[3]) const {
  const double cy = std::cos(yaw * M_PI / 180), sy = std::sin(yaw * M_PI / 180), cp = std::cos(pitch * M_PI / 180), sp = std::sin(pitch * M_PI / 180);
  f[0] = sy * cp; f[1] = sp; f[2] = cy * cp;
  u[0] = -sy * sp; u[1] = cp; u[2] = -cy * sp;
  r[0] = u[1] * f[2] - u[2] * f[1]; r[1] = u[2] * f[0] - u[0] * f[2]; r[2] = u[0] * f[1] - u[1] * f[0];   // (up × forward: the head's own right — the viewer's left when it faces them)
}

void Sun::dir(const Head& head, double o[3], const double* camF, const double* camU, const double* camR) const {
  const double cy = std::cos(yaw * M_PI / 180), sy = std::sin(yaw * M_PI / 180), cp = std::cos(pitch * M_PI / 180), sp = std::sin(pitch * M_PI / 180);
  if (mode == 0 && camF && camU && camR) {                      // (behind the camera: the angles in its axes — it turns with the view)
    for (int i = 0; i < 3; i++) o[i] = camF[i] * cy * cp + camR[i] * sy * cp + camU[i] * sp;
  } else if (mode == 2 && head.on) {                                   // (on the head: the same angles in its own axes — forward, its left-right, up)
    double f[3], u[3], r[3]; head.axes(f, u, r);
    // (r = up × forward: +X while it faces +Z — so a head facing the front is lit exactly as the world's sun lights it)
    for (int i = 0; i < 3; i++) o[i] = f[i] * cy * cp + r[i] * sy * cp + u[i] * sp;
  } else { o[0] = sy * cp; o[1] = sp; o[2] = cy * cp; }      // (in the world: as the head's forward is built)
  const double n = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]); if (n > 1e-12) for (int i = 0; i < 3; i++) o[i] /= n;
}

Lib Lib::fromJson(const QJsonObject& o) {
  Lib L;
  for (const QJsonValue& v : o.value("materials").toArray()) { const QJsonObject m = v.toObject(); L.mats.push_back({m.value("id").toString(), m.value("name").toString(), m.value("params").toObject(), m.value("source").toObject()}); }
  for (const QJsonValue& v : o.value("instances").toArray()) { const QJsonObject m = v.toObject(); L.insts.push_back({m.value("id").toString(), m.value("name").toString(), m.value("material").toString(), m.value("over").toObject(), m.value("source").toObject()}); }
  L.assign = o.value("assign").toObject(); L.roles = o.value("roles").toObject(); L.def = o.value("default").toString();
  const QJsonObject h = o.value("head").toObject(); L.head.on = h.value("on").toBool(); const QJsonArray p = h.value("pos").toArray();
  for (int i = 0; i < 3 && i < p.size(); i++) L.head.pos[i] = p[i].toDouble();
  L.head.yaw = h.value("yaw").toDouble(); L.head.pitch = h.value("pitch").toDouble(); L.head.size = h.value("size").toDouble(20);
  const QJsonObject sn = o.value("sun").toObject(); L.sun.mode = std::clamp(sn.value("mode").toInt(0), 0, 2); L.sun.yaw = sn.value("yaw").toDouble(35); L.sun.pitch = sn.value("pitch").toDouble(30);
  L.sun.bright = std::clamp(sn.value("bright").toDouble(1), 0.0, 4.0); L.sun.on = sn.value("on").toBool(true);
  for (const QJsonValue& v : o.value("textures").toArray()) L.textures << v.toString();
  L.normalizeNames();
  return L;
}
QJsonObject Lib::toJson() const {
  QJsonArray ms, is; for (const Material& m : mats) { QJsonObject j{{"id", m.id}, {"name", m.name}, {"params", m.params}}; if (!m.source.isEmpty()) j["source"] = m.source; ms.append(j); }
  for (const Instance& i : insts) { QJsonObject j{{"id", i.id}, {"name", i.name}, {"material", i.material}, {"over", i.over}}; if (!i.source.isEmpty()) j["source"] = i.source; is.append(j); }
  const QJsonObject h{{"on", head.on}, {"pos", QJsonArray{head.pos[0], head.pos[1], head.pos[2]}}, {"yaw", head.yaw}, {"pitch", head.pitch}, {"size", head.size}};
  return QJsonObject{{"materials", ms}, {"instances", is}, {"assign", assign}, {"roles", roles}, {"default", def}, {"head", h},
                     {"sun", QJsonObject{{"mode", sun.mode}, {"yaw", sun.yaw}, {"pitch", sun.pitch}, {"bright", sun.bright}, {"on", sun.on}}}, {"textures", QJsonArray::fromStringList(textures)}};
}
QJsonObject Lib::baseParams() { QJsonObject p = applyPreset(defaults(), "standard"); p["roughness"] = 1.0; p["specular"] = 0.0; p["metallic"] = 0.0; return merged(p, {}); }
QString Lib::baseMaterial() {
  for (const Material& m : mats) if (m.source.value("kind").toString() == "Base") return m.id;
  QString nm = "M_Default"; for (int k = 2; std::any_of(mats.begin(), mats.end(), [&](const Material& x) { return x.name == nm; }); k++) nm = QString("M_Default_%1").arg(k);
  Material M{newId("m"), nm, baseParams(), QJsonObject{{"kind", "Base"}}}; mats.insert(mats.begin(), M); return M.id;
}
QString Lib::instanceOf(const QString& name, const QJsonObject& params, const QJsonObject& source) {
  const QString base = baseMaterial(); const QJsonObject B = paramsOfKey("m:" + base); QJsonObject over;
  for (auto it = params.begin(); it != params.end(); ++it) if (B.value(it.key()) != it.value()) over[it.key()] = it.value();
  QString nm = prefixed(name, true); auto taken = [&](const QString& n) { return std::any_of(insts.begin(), insts.end(), [&](const Instance& x) { return x.name == n; }) || std::any_of(mats.begin(), mats.end(), [&](const Material& x) { return x.name == n; }); };
  if (taken(nm)) for (int k = 2;; k++) { const QString c = QString("%1_%2").arg(nm).arg(k); if (!taken(c)) { nm = c; break; } }
  Instance I{newId("i"), nm, base, over, source}; insts.push_back(I); return I.id;
}
// (02.12, the author: "the new instance made by itself has none of the parent material's settings" — an instance made for a painted set was
//  its map over baseParams(), the Standard look M_Default was born with; once M_Default was made toon, every new instance carried the whole
//  Standard preset as its own changes. Those changes — equal to baseParams() and not the base material's own — are taken off such
//  instances; what the author changed on them stays)
int Lib::unstalePainted() {
  const QJsonObject std0 = baseParams(); int n = 0;
  for (Instance& I : insts) { if (I.source.value("kind").toString() != "Painted") continue; const Material* M = mat(I.material); if (!M) continue;
    const QJsonObject P = merged(M->params, {}); QJsonObject o = I.over; bool ch = false;
    // (only the instances that carry the frozen Standard preset itself — its shader and preset names — while the base material is
    //  another: a setting the author turned on by hand on an instance (a highlight, an outline) is not touched)
    if (I.over.value("shader").toString() != std0.value("shader").toString() || I.over.value("preset").toString() != std0.value("preset").toString() || P.value("shader") == I.over.value("shader")) continue;
    for (const QString& k : I.over.keys()) { if (k.startsWith("map")) continue; if (std0.contains(k) && std0.value(k) == I.over.value(k) && P.value(k) != I.over.value(k)) { o.remove(k); ch = true; } }
    if (ch) { I.over = o; n++; } }
  return n;
}
void Lib::ensureDefault() {
  if (mats.empty()) mats.push_back({"m1", "Toon", defaults()});
  if (insts.empty()) insts.push_back({"i1", "Toon", mats.front().id, {}});
  if (!inst(def)) def = insts.front().id;
}
const Material* Lib::mat(const QString& id) const { for (const Material& m : mats) if (m.id == id) return &m; return nullptr; }
Material* Lib::mat(const QString& id) { for (Material& m : mats) if (m.id == id) return &m; return nullptr; }
const Instance* Lib::inst(const QString& id) const { for (const Instance& i : insts) if (i.id == id) return &i; return nullptr; }
Instance* Lib::inst(const QString& id) { for (Instance& i : insts) if (i.id == id) return &i; return nullptr; }
QString Lib::instFor(int obj, const QString& set) const {
  for (const QString& k : {QString("%1:%2").arg(obj).arg(set), QString::number(obj)}) { const QString v = assign.value(k).toString(); if (inst(v)) return v; }
  return inst(def) ? def : (insts.empty() ? QString() : insts.front().id);
}
QString Lib::roleFor(int obj, const QString& set) const { return roles.value(QString("%1:%2").arg(obj).arg(set)).toString(); }
QJsonObject Lib::paramsOf(const QString& instId) const {
  const Instance* i = inst(instId); if (!i) return defaults(); const Material* m = mat(i->material);
  return merged(m ? m->params : QJsonObject(), i->over);
}
QString Lib::newId(const QString& prefix) const {
  QSet<QString> used; for (const Material& m : mats) used.insert(m.id); for (const Instance& i : insts) used.insert(i.id);
  for (int n = 1;; n++) { const QString id = prefix + QString::number(n); if (!used.contains(id)) return id; }
}
QJsonObject Lib::paramsOfKey(const QString& key) const {
  if (key.startsWith("i:")) return paramsOf(key.mid(2));
  if (key.startsWith("m:")) { const Material* m = mat(key.mid(2)); return merged(m ? m->params : QJsonObject(), {}); }
  return defaults();
}
QString Lib::nameOfKey(const QString& key) const {
  if (key.startsWith("i:")) { const Instance* i = inst(key.mid(2)); return i ? i->name : QString(); }
  if (key.startsWith("m:")) { const Material* m = mat(key.mid(2)); return m ? m->name : QString(); }
  return {};
}
bool Lib::hasKey(const QString& key) const { return key.startsWith("i:") ? inst(key.mid(2)) != nullptr : key.startsWith("m:") && mat(key.mid(2)) != nullptr; }
QString Lib::prefixed(QString n, bool instance) {
  n = n.trimmed(); n.replace(QRegularExpression("\\s+"), "_"); if (n.isEmpty()) n = instance ? "Instance" : "Material";
  if (instance) { if (n.startsWith("MI_")) return n; if (n.startsWith("M_")) n = n.mid(2); return "MI_" + n; }
  if (n.startsWith("MI_")) n = n.mid(3); return n.startsWith("M_") ? n : "M_" + n;
}
void Lib::normalizeNames() {
  for (Material& m : mats) m.name = prefixed(m.name, false); for (Instance& i : insts) i.name = prefixed(i.name, true);
  // (one name, one material: a second of a name — renamed before the rename checked it — takes _2, _3…)
  std::set<QString> seen; auto uniq = [&](QString& n) { if (seen.insert(n).second) return; for (int k = 2;; k++) { const QString c = QString("%1_%2").arg(n).arg(k); if (seen.insert(c).second) { n = c; return; } } };
  for (Material& m : mats) uniq(m.name); for (Instance& i : insts) uniq(i.name);
}

// ---- the shaders and their presets
QString shaderOf(const QJsonObject& eff) { return eff.value("shader").toString("toon"); }
bool moduleFor(const char* module, const QString& shader) {
  const QString m = QString::fromLatin1(module);
  if (shader == "standard") return m == "base" || m == "surface";
  return m != "surface";
}
const char* moduleOnKey(const char* module) {
  static const std::map<QString, const char*> K = {{"bands", "bandsOn"}, {"line", "lineOn"}, {"shade", "shadeOn"}, {"mask", "maskOn"}, {"normal", "normalOn"},
    {"spec", "specOn"}, {"aniso", "anisoOn"}, {"glitter", "glitterOn"}, {"rim", "rimOn"}, {"sdf", "sdfOn"}, {"emission", "emisOn"}, {"outline", "outlineOn"}, {"over", "overOn"},
    {"matid", "idOn"}, {"light", "lightOn"}};
  const auto it = K.find(QString::fromLatin1(module)); return it == K.end() ? "" : it->second;
}
const std::vector<Preset>& presets() {
  static const std::vector<Preset> P = [] {
    std::vector<Preset> v;
    auto toonAll = [](bool on) { QJsonObject o{{"shader", "toon"}}; for (const ModuleDef& m : modules()) { const char* k = moduleOnKey(m.key); if (*k) o[k] = on; } return o; };
    v.push_back({"standard", QT_TRANSLATE_NOOP("QObject", "Standard"), "standard", QJsonObject{{"shader", "standard"}, {"roughness", 0.6}, {"metallic", 0.0}, {"specular", 0.5}, {"clay", false}}});
    v.push_back({"clay", QT_TRANSLATE_NOOP("QObject", "Clay"), "standard", QJsonObject{{"shader", "standard"}, {"baseTint", "#a8968a"}, {"roughness", 0.8}, {"metallic", 0.0}, {"specular", 0.35}, {"clay", true}}});
    v.push_back({"gold", QT_TRANSLATE_NOOP("QObject", "Gold"), "standard", QJsonObject{{"shader", "standard"}, {"baseTint", "#ffc65c"}, {"roughness", 0.28}, {"metallic", 1.0}, {"specular", 0.5}, {"clay", false}}});
    v.push_back({"silver", QT_TRANSLATE_NOOP("QObject", "Silver"), "standard", QJsonObject{{"shader", "standard"}, {"baseTint", "#e9e9ea"}, {"roughness", 0.22}, {"metallic", 1.0}, {"specular", 0.5}, {"clay", false}}});
    v.push_back({"copper", QT_TRANSLATE_NOOP("QObject", "Copper"), "standard", QJsonObject{{"shader", "standard"}, {"baseTint", "#f3a37c"}, {"roughness", 0.32}, {"metallic", 1.0}, {"specular", 0.5}, {"clay", false}}});
    v.push_back({"plastic", QT_TRANSLATE_NOOP("QObject", "Plastic"), "standard", QJsonObject{{"shader", "standard"}, {"baseTint", "#3f7fd9"}, {"roughness", 0.3}, {"metallic", 0.0}, {"specular", 0.7}, {"clay", false}}});
    v.push_back({"rubber", QT_TRANSLATE_NOOP("QObject", "Rubber"), "standard", QJsonObject{{"shader", "standard"}, {"baseTint", "#3a3a3d"}, {"roughness", 0.95}, {"metallic", 0.0}, {"specular", 0.15}, {"clay", false}}});
    QJsonObject flat = toonAll(false); v.push_back({"toon", QT_TRANSLATE_NOOP("QObject", "Toon (flat)"), "toon", flat});
    QJsonObject cel = toonAll(false); cel["bandsOn"] = true; cel["shadeOn"] = true; cel["lightOn"] = true; v.push_back({"toonCel", QT_TRANSLATE_NOOP("QObject", "Toon cel"), "toon", cel});
    QJsonObject hair = cel; hair["anisoOn"] = true; hair["rimOn"] = true; hair["role"] = 1.0; v.push_back({"toonHair", QT_TRANSLATE_NOOP("QObject", "Toon hair"), "toon", hair});
    // (01.12, the author's satin, by a photo of a satin top: one broad soft sheen along the folds, by the light — no ring round a head, no
    //  second band, no teeth, no crisp edge; the strands run by the painted Flow, along U where none)
    QJsonObject satin = cel; satin["anisoOn"] = true; satin["anisoAxis"] = 0.0; satin["anisoHead"] = 0.0; satin["hairRound"] = 0.0; satin["anisoView"] = 0.0;
    satin["anisoJag"] = 0.0; satin["aniso2"] = 0.0; satin["anisoHard"] = 0.0; satin["anisoWidth"] = 10.0; satin["anisoStrength"] = 0.45; satin["anisoShift"] = 0.0; satin["anisoLit"] = 0.0;
    satin["anisoFlows"] = false; satin["role"] = 0.0; satin["anisoWave"] = 0.0; satin["anisoVary"] = 0.0; v.push_back({"toonSatin", QT_TRANSLATE_NOOP("QObject", "Toon satin"), "toon", satin});
    QJsonObject face = cel; face["sdfOn"] = true; face["rimOn"] = true; v.push_back({"toonFace", QT_TRANSLATE_NOOP("QObject", "Toon face"), "toon", face});
    QJsonObject full = toonAll(true); full["sdfOn"] = false; full["anisoOn"] = false; full["idOn"] = false; full["glitterOn"] = false; v.push_back({"toonFull", QT_TRANSLATE_NOOP("QObject", "Toon full"), "toon", full});
    return v; }();
  return P;
}
QJsonObject applyPreset(const QJsonObject& params, const QString& key) {
  QJsonObject o = params; for (const Preset& p : presets()) if (key == p.key) { for (auto it = p.vals.begin(); it != p.vals.end(); ++it) o[it.key()] = it.value(); o["preset"] = key; }
  return o;
}

QJsonArray uboLayout() {
  auto c3 = [](const char* k, const char* w) { const QString s(k); return QStringList{s + ".r", s + ".g", s + ".b", w}; };
  auto hs = [](int s) { return QString("has_") + slotName(s); };
  const std::vector<QStringList> L = {
    c3("baseTint", "0"),                                                                    // 0
    {"bandsOn ? terminator : -1", "bandsOn ? shadow : -1", "soft", "0"},                    // 1
    c3("lineColor", "lineIntensity"),                                                       // 2
    {"lineWidth", "bandsOn ? lineOn : 0", "anisoSlide", "anisoStrips"},                     // 3
    c3("shadeColor", "penumbraMix"),                                                        // 4
    {"shadeOn ? shadeHue : 0", "shadeOn ? shadeSat : 1", "shadeOn ? shadeVal : 1", "maskOn ? maskShift : 0"},   // 5
    c3("specColor", "specIntensity"),                                                       // 6
    {"specSize", "specSoft", "specOn", "shadeOn ? shadeTint : 0"},                          // 7
    c3("rimColor", "rimIntensity"),                                                         // 8
    {"rimWidth", "rimSoft", "rimOn", "rimLitOnly"},                                         // 9
    c3("emisColor", "emisIntensity"),                                                       // 10
    {"emisOn", "normalOn", "normalStrength", "hairRound"},                                  // 11
    {"lightOn ? lightIntensity : 1", "lightOn ? ambientI : 0", "lightOn ? 0 : 1", "anisoLit"},   // 12
    c3("ambientColor", "outlineScreen"),                                                    // 13 (w, 06.12: the screen outline)
    {hs(SBase), hs(SShade), hs(SShadowMask), hs(SSpec)},                                    // 14
    {hs(SRim), hs(SEmission), hs(SNormal), hs(SFlow)},                                      // 15
    {hs(SSdf), hs(SOutline), hs(SOverHair), hs(SMatId)},                                    // 16
    c3("outlineColor", "outlineWidth"),                                                     // 17
    {"outlineOn", "headPos.x", "headPos.y", "headPos.z"},                                   // 18
    c3("anisoColor", "anisoStrength"),                                                      // 19
    {"anisoOn", "anisoWidth", "anisoShift", "aniso2"},                                      // 20
    {"anisoAxis", "aniso2Shift", "anisoHead", "anisoJag"},                                  // 21
    {"headFwd.x", "headFwd.y", "headFwd.z", "headOn"},                                      // 22
    {"headRight.x", "headRight.y", "headRight.z", "headSize"},                              // 23
    {"headUp.x", "headUp.y", "headUp.z", "anisoView"},                                      // 24
    {"bandsOn ? sdfOn : 0", "sdfSoft", "sdfFlip", hs(SHairShape)},                          // 25
    {"overOn ? overStrength : 0", "faceFrom", "faceTo", "anisoShapeH"},                     // 26
    {"idOn", "anisoStrands", "anisoHard", hs(SFlowUV) + " ? anisoFlows : 0"},               // 27
    c3("idTint1", "0"), c3("idTint2", "0"), c3("idTint3", "0"), c3("idTint4", "0"),        // 28 … 31
    c3("glitterColor", "glitterOn * glitterStrength"),                                      // 32
    {"glitterDensity", "glitterSize", "glitterTilt", "glitterSharp"},                       // 33
    {"glitterAmount", "glitterShade", "glitterBase", hs(SGlitter)},                         // 34
    {"anisoWave", "anisoVary", "outlineFixed", hs(SHeadBall)},                               // 35 (w, 03.12: the Head ball mask map is there)
  };
  QJsonArray a; for (const QStringList& r : L) a.append(QJsonArray::fromStringList(r));
  return a;
}

std::array<float, UboVec4 * 4> ubo(const QJsonObject& p, const std::array<bool, SlotCount>& has, const Head& head) {
  std::array<float, UboVec4 * 4> u{}; int k = 0;
  auto v4 = [&](float a, float b, float c, float d) { u[size_t(k)] = a; u[size_t(k) + 1] = b; u[size_t(k) + 2] = c; u[size_t(k) + 3] = d; k += 4; };
  auto lin = [](double c) { return float(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4)); };   // (colours given in sRGB, worked in linear as the textures are read)
  auto c3 = [&](const char* key, float w) { const QColor c = col(p, key); v4(lin(c.redF()), lin(c.greenF()), lin(c.blueF()), w); };
  auto f = [&](const char* key) { return float(num(p, key)); };
  auto b = [&](const char* key) { return flag(p, key) ? 1.f : 0.f; };
  double F[3], U[3], R[3]; head.axes(F, U, R);
  // (a block switched off is packed as the values that make it do nothing — the core stays one text for every engine: the light steps
  //  off — lit everywhere; the shade off — the base colour; the mask off — no shift; the light off — the colour as it is, no ambient)
  const bool bands = flag(p, "bandsOn"), shadeB = flag(p, "shadeOn"), maskB = flag(p, "maskOn"), lightB = flag(p, "lightOn");
  c3("baseTint", 0);                                                              // 0
  v4(bands ? f("terminator") : -1.f, bands ? f("shadow") : -1.f, f("soft"), 0);   // 1
  c3("lineColor", f("lineIntensity"));                                           // 2
  v4(f("lineWidth"), bands ? b("lineOn") : 0.f, f("anisoSlide"), f("anisoStrips"));   // 3 (zw: the flow band's slide with the view, its strips per strand)
  c3("shadeColor", f("penumbraMix"));                                            // 4
  v4(shadeB ? f("shadeHue") : 0.f, shadeB ? f("shadeSat") : 1.f, shadeB ? f("shadeVal") : 1.f, maskB ? f("maskShift") : 0.f);   // 5
  c3("specColor", f("specIntensity"));                                           // 6
  v4(f("specSize"), f("specSoft"), b("specOn"), shadeB ? f("shadeTint") : 0.f);  // 7
  c3("rimColor", f("rimIntensity"));                                             // 8
  v4(f("rimWidth"), f("rimSoft"), b("rimOn"), b("rimLitOnly"));                 // 9
  c3("emisColor", f("emisIntensity"));                                           // 10
  v4(b("emisOn"), b("normalOn"), f("normalStrength"), f("hairRound"));          // 11 (w: the hair's shading normal smoothed round the head)
  v4(lightB ? f("lightIntensity") : 1.f, lightB ? f("ambientI") : 0.f, lightB ? 0.f : 1.f, f("anisoLit"));   // 12 (w: the hair band hidden in the shadow) (z: the light off — the viewport's brightness not applied)
  c3("ambientColor", b("outlineScreen"));                                        // 13 (w, 06.12: the outline drawn on the screen — outline_id / outline_comp)
  v4(has[SBase], has[SShade], has[SShadowMask], has[SSpec]);                     // 14
  v4(has[SRim], has[SEmission], has[SNormal], has[SFlow]);                       // 15
  v4(has[SSdf], has[SOutline], has[SOverHair], has[SMatId]);                     // 16
  c3("outlineColor", f("outlineWidth"));                                         // 17
  v4(b("outlineOn"), float(head.pos[0]), float(head.pos[1]), float(head.pos[2]));   // 18 (yzw: the head locator's place — the hair band's ball)
  c3("anisoColor", f("anisoStrength"));                                          // 19
  v4(b("anisoOn"), f("anisoWidth"), f("anisoShift"), f("aniso2"));              // 20
  v4(f("anisoAxis"), f("aniso2Shift"), f("anisoHead"), f("anisoJag"));          // 21
  v4(float(F[0]), float(F[1]), float(F[2]), head.on ? 1.f : 0.f);               // 22
  v4(float(R[0]), float(R[1]), float(R[2]), float(head.size));                  // 23 (w: the head's size — how far the hair band's ball reaches)
  v4(float(U[0]), float(U[1]), float(U[2]), f("anisoView"));                    // 24
  v4(bands ? b("sdfOn") : 0.f, f("sdfSoft"), b("sdfFlip"), has[SHairShape]);   // 25 (w: the highlight shape map)                   // 25
  v4(flag(p, "overOn") ? f("overStrength") : 0.f, f("faceFrom"), f("faceTo"), f("anisoShapeH"));   // 26 (w: the shape's height)   // 26
  v4(b("idOn"), f("anisoStrands"), f("anisoHard"), has[SFlowUV] ? b("anisoFlows") : 0.f);               // 27 (w: the flow coordinates baked)
  c3("idTint1", 0); c3("idTint2", 0); c3("idTint3", 0); c3("idTint4", 0);       // 28 … 31
  // (01.12: the glitter — its colour and strength, 0 when off; density, size, scatter, sparkle; amount, in the shadow, takes the colour, its mask there)
  c3("glitterColor", b("glitterOn") * f("glitterStrength"));                      // 32
  v4(f("glitterDensity"), f("glitterSize"), f("glitterTilt"), f("glitterSharp")); // 33
  v4(f("glitterAmount"), f("glitterShade"), f("glitterBase"), has[SGlitter]);   // 34
  v4(f("anisoWave"), f("anisoVary"), b("outlineFixed"), has[SHeadBall]);                      // 35 (01.12: the hair band's waves and uneven strands; z: the outline's width fixed on the model; w spare)
  return u;
}

}  // namespace hm::toon
