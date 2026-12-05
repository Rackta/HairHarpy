// ⟆ Posing a lock by its core (the author, 28.11: "pick a lock, the tool makes a core curve for it; change the curve —
// the lock follows it; the lock's curves must not get so distorted they need redoing; anchors may be added, e.g. where
// the lock turns").
//
// The core is an ordinary curve (conn "pose", at the root of the outliner, outside the lock: the lock's walls, cocoons
// and conversion never take it in) through the middle of the lock's strands. Every anchor of the lock is bound to it: a
// place along it (x — the core's own sample index, so moving one anchor of the core moves only the part of the lock
// around it) and an offset in the core's frame there (rotation-minimising frames: no twist of their own). The frozen
// handles of the lock's curves (Alt-dragged, ovr) are bound the same way. The core changes — every bound anchor and
// handle is put back from its binding (nothing accumulates: the same core gives the same lock). Where the core turns
// the piece between two neighbouring anchors of a lock curve by more than "bend" degrees, an anchor is added in its
// middle (along the lock's own course in the core's frame), so the curve bends with the core instead of cutting the
// corner. Anchors attached to a connector or shared with a curve outside the lock are not bound: they stay.
// An anchor of the lock moved by hand while the core stays: bound again where it is now. The core's anchors added or
// taken off: the lock bound to it anew as it is now. The binding lives in the core's raw "pose" (saved, undone).
#pragma once
#include "scene/Scene.h"
#include "scene/Walls.h"
#include <QString>
#include <vector>

namespace hm::pose {

bool isCore(const Item& c);
int lockOf(const Scene& sc, int item);                    // the lock (its group) an item belongs to — a core: its lock; −1 none
int coreOf(const Scene& sc, int lock);                    // the lock's core curve, −1 none
std::vector<int> cores(const Scene& sc);
QString makeCore(Scene& sc, const CurveCache& cc, int lock, const Vec3& center, int* core = nullptr);   // ("!…" — refused; center — the head's middle the frames face out from)
QString rebind(Scene& sc, const CurveCache& cc, int core);   // the lock as it is now becomes its rest
// (the frames: as the profile modifier sweeps its profile — the start's normal out from the head's vertical axis through the
// centre kept in the core, then carried along without twisting; worked out afresh for every shape of the core, so the lock's
// cross-sections face the way the modifier's rings would — the author, 28.11: "the curves behave as the profile modifier's preview")
void setOption(Scene& sc, int core, const QString& key, const QJsonValue& v);
// the anchors the lock's curves can do without taken off: each one whose curves (every curve of the lock through it, welded
// ones together) stay within tol of themselves along their whole length without it — not the ends, the pinned, those
// with frozen handles, those an edge curve runs from or to. Returns how many went
int simplify(Scene& sc, int lock, double tol);
QString debugPieces(const Scene& sc, const CurveCache& cc, int core, const QString& curveName);   // (checks: each piece's deviation / turn, as the anchors' adding judges them)
double coreLength(const Scene& sc, const CurveCache& cc, int core);
// every frame: the cores' locks brought in line with them. Returns the anchors moved; *relinked — curves that got new
// anchors (their anchor lists changed: the scene reindexed)
// (settled: nothing is being dragged — only then are anchors added where the core bends, for the pose it was left in, not
// for the kinks it passed through on the way)
// (more: set when the anchors' adding is not finished for the pose the core stands in — the caller draws another frame)
std::vector<int> sync(Scene& sc, const CurveCache& cc, std::vector<int>* relinked = nullptr, bool settled = true, bool* more = nullptr);
// the lock's thickness at the core's anchors given (×, 1 — as bound): the cross-section round the core scaled there,
// smoothly to the next anchors
void setWidth(Scene& sc, int core, const std::vector<int>& anchors, double w);
double widthOf(const Scene& sc, int core, int anchor);       // (1 — not set)

}  // namespace hm::pose
