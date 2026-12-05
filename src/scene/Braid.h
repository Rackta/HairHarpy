// ⌇ Braids (item 'braid'): strands woven along a source curve — classic (the outer strand over to the middle), Dutch
// (under), fishtail (many thin strands, each over half of them), rope (twisted round each other) — made as separate
// tubes. Each strand has its own cross-section (a Tube profile: glued points — hard edges, dents — concave). Along the
// braid: width, weave density and thickness at the start, middle and end (rounded between them); stylized — each lobe
// sharpened into a triangle, the strands squashed where they press into each other. The ends: Separate (a connector
// round each strand's end — move it, the tube's end follows), Shared (all the strands gathered into one tube, one
// connector round it) or Point (no connector, the end rounded or sharp). The cocoon: one round the whole braid (the
// tubes' rings on its shared levels) or one round each tube (each tube's rings across itself). Convert to geometry makes
// it a mesh of its own (welded to nothing); Convert to locks — each strand a curve with a Tube modifier (the usual
// pipeline).
#pragma once
#include "scene/ParamGraph.h"
#include "scene/Scene.h"
#include "scene/Tubes.h"
#include "scene/Walls.h"
#include <array>
#include <optional>
#include <QHash>
#include <vector>

namespace hm::braid {

struct Params {
  int strands = 3; QString pattern = "classic";          // classic / dutch / fishtail / rope
  double cross = 12;                                     // crossings along the length (rope: half-turns)
  double width = 0;                                      // across the braid (0 — automatic)
  double depth = 1, size = 1, tight = 0.3, rot = 0;      // depth of the weave ×, strand thickness ×, overlap 0…1, turn round the curve (°)
  double wk[3] = {1, 1, 1}, dk[3] = {1, 1, 1}, tk[3] = {1, 1, 1};   // width, weave density, thickness × at the start / middle / end
  double round = 1;                                      // between those: 0 — straight, 1 — rounded
  double sharp = 0, squash = 0;                          // lobes sharpened into triangles; squashed where strands meet (0…1)
  QString end0 = "separate", end1 = "point";             // separate / shared / point
  double conv = 0.08, tip0 = 0.5, tip1 = 0.5;            // gathering length (share); a point end: 0 — sharp, 1 — round
  QString cocoon = "shared";                             // shared — one round the braid; each — one round each tube
  int prev = 10;                                         // rings per crossing
  bool caps = false, shared = true;                      // tubes' cut ends closed; one profile for every strand
  int lockAnchors = 3; bool lockTip = true; double lockR = 1;   // Convert to locks: anchors per crossing, the point ends collapsed, radius ×
  bool loop = false;                                     // its curve closed into a ring: no ends, no connectors — the end stitched to the start
  bool mirror = false;                                   // (05.12) mirrored along its curve: the across axis turned over — the weave crosses the other way (a symmetric pair's other braid)
  pgraph::G gw, gt, gd, gsh;                             // width, thickness, weave density, Sharpen × their graphs along the braid (28.11)
};
Params paramsOf(const Item& b);
std::vector<tube::Profile> profilesOf(const Item& b, int n);   // one per strand (shared — the same one)
std::vector<int> braids(const Scene& sc);
int braidOfCurve(const Scene& sc, int curve);
bool onBraidCurve(const Scene& sc, int anchor);              // an anchor of a braid's own curve: never welded to / attached to other curves (the author, 29.11)              // −1
int braidOfItem(const Scene& sc, int id);                  // a braid, its folder, its curve or connector → the braid (−1)

struct Built {
  struct Strand { std::vector<std::vector<Vec3>> rings; std::vector<double> r; std::vector<Vec3> mid; };   // rings[i][j]: profile point j, ring i; mid — its centre line
  bool loop = false; std::vector<int> next;             // (a ring: strand i's last ring is strand next[i]'s first)
  std::vector<Strand> strands;
  struct Level { Vec3 p, N, B, T; double r; };          // (a shared cocoon's level: its plane — centre, depth, across, along — and how far the strands reach)
  std::vector<Level> lv;
  double width = 0, len = 0; bool each = false;          // (each: a cocoon round each tube)
};
std::optional<Built> build(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center, int ringsPerCross = -1);
PolyMesh tubesMesh(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center);

QString createBraids(Scene& sc, const CurveCache& cc, Selection& sel, const Vec3& center, const QString& mode = "weave");   // (mode: weave / segments)
QString makeMesh(Scene& sc, const CurveCache& cc, Selection& sel, int id, const Vec3& center);
// each strand a curve along its middle with a Tube modifier of its profile and thickness, in a group of its own; the
// braid hidden
QString toLocks(Scene& sc, const CurveCache& cc, Selection& sel, int id, const Vec3& center);
// ---- Segments (p.mode "segments"): a fake braid made of segments — each a surface of its own (the approved exemplar,
// BraidSegTemplate.inc: 42 quads), the two strands mirrors of each other, joined in a herringbone: a strand's next
// segment one module up, the other strand's segment half a module up (BraidSeg.cpp). The segments are welded where they
// meet, so a segment brushed (its own offsets) never comes off its neighbours; they share the mesh density (subdivided
// together, Edge Flow — the seams between the lobes stay straight). Both ends are open rings — the connectors; a lock's
// curve attaches only at their points (the braid's future vertices) and is stitched there on Convert.
struct SegParams {
  QString preset = "herring";                            // herring — the herringbone exemplar; stylized — the video "How to Model a Stylize Braid"; drops — a segment of two drops (BraidSegDrops.inc); lobes — one lobe of braid 2 (BraidSegLobes.inc)
  int pairs = 6, density = 0;                            // pairs of segments along it; subdivisions (0 — the exemplar's own)
  int sna = 4, snl = 10;                                 // stylized: quads across × along a part (4 × 10 — the master itself; rebuilt, not subdivided)
  int ddens = 0;                                         // drops, lobes: the density 0, 1, 2 — the author's retopologies low / medium / high
  int cset = -1;                                         // custom (an own type, p.cseg): its baked set's number (≥ 2), registered when read
  double radius = 0.1;                                  // the braid's half-width
  pgraph::G graph{pgraph::Pts{{0, 1}, {1, 1}}};           // the radius × along it (t 0…1, ×; its smoothing and mode — "graphSm", "graphMode")
  double slen = 1;                                       // a segment's length × (the author, 28.11: "fewer and longer, or more and flatter") — with Fit, the pairs the radius wants ÷ it
  double fit = 0;                                         // the weave fitted to the radius 0…1: a segment's length follows the radius there (none stretched)
  int cring = 1;                                         // the connectors' points: 1 — all, 2 — every second (evened), 3 — every third (the corners kept), 4 — gathered into a point (no connector)
  int cring0 = 1, cring1 = 1;                            // the same for the start's / the end's connector apart ("cring0" / "cring1"; an old braid's "cring" for both); 5 — Straight
  int cut0 = 1, cut1 = 1;                                // Straight: cut along the n-th transverse loop from that end
  double flat = 0, inflate = 0, sharp = 0, rot = 0;       // front–back flattened 0…0.9; the segments puffed up (−0.5…1.5); their bulge pointed 0…1; turn round the curve (°)
  bool loop = false;                                     // a ring: the last pair stitched to the first
  bool mirror = false;                                   // (05.12) mirrored along its curve, as the woven braid's
  // graphs along the braid (the author, 28.11): the radius graph's smoothing (0 — straight lines between its points, 1 — a
  // smooth curve), and the shape's own graphs — Flatten, Inflate, Pointed, Rotation × the graph at that place (empty — ×1)
  pgraph::G gflat, ginfl, gsharp, grot;                  // (empty — ×1)
};
bool segMode(const Item& b);
SegParams segParamsOf(const Item& b);
// ---- own braid types (the author, 29.11): a short braid modelled by the user — a polygroup per segment, 6 single
// segments (each next one the previous mirrored) or 3 paired ones (repeated by a move) — baked into a segment template
// the braid of segments then builds as it builds Bubble / Rope. Kept in a library for every project
// (Documents/HairHarpy Presets/braid_types.json) and copied into each braid that uses it (p.cseg) — the project opens
// anywhere. No connector density, no mesh density: the user's own mesh as it is
struct CustomBake { QJsonObject type; QString error, report; };
CustomBake bakeCustomType(const Scene& sc, int meshId, const QString& name);
CustomBake bakeCustomFromArray(const Scene& sc, int groupId, const QString& name);   // (from an Array group: its step, mirror / turn as set)
QJsonArray builtinCustomTypes();                     // the presets shipped as own types (Leaf, Beads — resources/braids): never renamed or deleted
QString customTypesFile();
QJsonArray loadCustomTypes();
bool saveCustomTypes(const QJsonArray& a);
QString customTypeName(const Item& b);                   // the braid's own type's name (empty — a built-in preset)
bool writeCustomTestObj(int set, int segs, const QString& path, bool plain = false);   // (checks; segs < 0 — that many pairs, a polygroup per pair) a built-in baked set (0 drops, 1 lobes) as a short braid, a polygroup per segment, turned in the world
QJsonObject segDefaults(double len, double radius);       // a new braid of segments' settings: pairs so a segment is about as long as the braid is wide
QString endKindOf(const Item& b, int e);                 // the end's kind: segments — always "shared" (a connector)
double graphAt(const std::vector<std::array<double, 2>>& g, double t, double smooth = 1);   // (smooth: 0 — straight lines between the points, 1 — the monotone cubic; an empty graph — 1)   // the radius graph at t (monotone cubic through its points)
struct GraphPreset { QString name; std::vector<std::array<double, 2>> pts; };
const std::vector<GraphPreset>& graphPresets();
struct SegBuilt {
  int autoPairs = 0;                                    // the pairs the radius wants along the whole length (a segment in its own proportion)
  PolyMesh mesh;                                         // (polygroups: Strand 1, Strand 2)
  std::vector<int> faceSeg;                              // each polygon's segment: pair × 2 + strand
  std::vector<float> t;                                  // each vertex's place along the braid 0…1
  std::vector<int> endRing[2];                           // the open rings at the start / end (the connectors' points), in order
  std::vector<std::vector<std::pair<int, int>>> keys;    // each vertex: (segment, its own point number in that segment) — shared ones several
  std::vector<Vec3> tpos, toff;                          // each vertex in the exemplar's space before its offset; the offset (brushed)
  std::vector<std::array<Vec3, 3>> inv;                  // a move in the world → in the exemplar's space: (d·inv[0], d·inv[1], d·inv[2])
  std::vector<Vec3> nrm;                                 // the normals in the exemplar's space (for inflate strokes)
  std::vector<float> rim;                                // each vertex: 0 on a segment's rim (shared with a neighbour) up to 1 in its middle — the brush on a selected segment fades to its rim
  int straightLines = 0;                                 // transverse loops the braid has (Straight ends cut along them; 0 — no Straight for this preset)
  int pairs = 0, level = 0; double radius = 0, len = 0;
  int segs = 0;                                          // segments in all (pairs × 2; an own type repeated by a move: one a pair)
};
std::optional<SegBuilt> buildSegments(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center);
const QString& segProf();   // (checks: the last build's stages, timed)
// the segments' offsets (raw "soff": {lvl, v: {"seg:point": [x, y, z]}}): read as a map at a density level; written
QHash<QString, Vec3> segOffsets(const Item& b, int level);
void setSegOffsets(Item& b, int level, const QHash<QString, Vec3>& m);
QString resetSegment(Scene& sc, const CurveCache& cc, int braid, int seg, const Vec3& center);   // seg < 0 — every segment
QString resetSegments(Scene& sc, const CurveCache& cc, int braid, const std::vector<int>& segs, const Vec3& center);   // their offsets and their own meshes
QString segCopyShape(Scene& sc, const CurveCache& cc, int braid, int from, const std::vector<int>& to, const Vec3& center);
// a segment's shape as a preset (the author, 28.11: cards of shapes, kept by the program for any project): {"L" — the
// template level it was made at, "kind" — the braid's preset, "off" — its inner points' offsets in the template's own
// space, "mesh" — its own mesh (edited in the Topology room), or none}. Put on segments as Copy shape does (a mirrored
// strand — mirrored); another density of the same kind — the offsets carried over as the density slider does (an own mesh
// only at its own density); {} — the standard shape (the segments reset)
QJsonObject segShape(const Scene& sc, const CurveCache& cc, const Item& b, int seg, const Vec3& center);
QString segApplyShape(Scene& sc, const CurveCache& cc, int braid, const QJsonObject& shape, const std::vector<int>& to, const Vec3& center);
bool segShapeFits(const QJsonObject& shape, int level);   // (the same kind of template: the shape can go on it)
PolyMesh segShapeMesh(const QJsonObject& shape, int level);   // the template's segment with the shape on it, in its own space (previews; {} — the standard at level)
// a segment as a mesh in the world (to edit it in the Topology room): per point — the braid's vertex, its number in the
// segment's template (−1 none), its place in the template's space and its offset, the move world → template there, on the rim
struct SegPiece { PolyMesh mesh; std::vector<int> src, local; std::vector<Vec3> q0, toff0; std::vector<std::array<Vec3, 3>> inv; std::vector<char> rim; };
std::optional<SegPiece> segExtract(const SegBuilt& B, int seg);
// the piece edited, back: E — what segExtract gave, kept on the edited mesh (raw "segEdit"); M — the mesh now (world)
QString segApplyEdit(Scene& sc, const CurveCache& cc, int braid, const QJsonObject& E, const PolyMesh& M, const Vec3& center);
int pickSegment(const SegBuilt& B, const Vec3& from, const Vec3& dir, double* tHit = nullptr);   // the segment the ray hits first (−1)
// a connector end's frame (as before: its centre, along, across, in depth)
struct EndFrame { bool on = false; Vec3 p, T, N, B; double width = 0; int conn = -1; };
std::array<EndFrame, 2> segEnds(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center);
QString segUpdateConnectors(Scene& sc, const CurveCache& cc, int id, const Vec3& center);
std::vector<int> segSyncConnectors(Scene& sc, const CurveCache& cc, int id, const Vec3& center);
bool slotConnector(const Item& k);                       // a connector whose points are a braid's future vertices: attach only at them
// frames along a curve as the Tube modifier makes them (p, T, N, B), `samples` evenly by length
struct CFrame { Vec3 p, T, N, B; };
std::vector<CFrame> framesOnCurve(const std::vector<Vec3>& pts, int samples, const Vec3& center, double rot, bool loop = false, bool mirror = false);   // (loop: the frames' twist spread so the end's is the start's)
bool loopOf(const Item& b);                              // the braid closed into a ring
// a braid closed into a ring / opened: its curve closed / opened with it; its connectors gone / made again
QString setLoop(Scene& sc, const CurveCache& cc, int id, bool on, const Vec3& center);

// every frame: the end connectors carried along with the braid's ends → the anchors moved
std::vector<int> syncConnectors(Scene& sc, const CurveCache& cc, const Vec3& center);
// the ends' connectors made / reshaped / removed as the end kinds and the braid's size want (an edit step's part)
QString updateConnectors(Scene& sc, const CurveCache& cc, int id, const Vec3& center, bool reset = false);   // (reset: each put back on its outline, in place)
QString endReport(const Scene& sc, const CurveCache& cc, const Item& b, const Vec3& center);   // (tests)

}  // namespace hm::braid
