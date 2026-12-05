// Importing materials made in other programs into the library (Materials & Shader): the ways in (a model / scene / material file —
// FBX, OBJ, glTF / GLB, VRM, Unity .mat, Unreal's material JSON from FModel; texture files; a folder), the list of what was found —
// each material with its pictures and what each is for — to pick from, then the pictures written into Documents\HairHarpy Materials
// and a material with an instance of it made for each one picked.
#pragma once
#include <QPoint>
#include <QString>
#include <QStringList>
#include <functional>
#include <vector>

class QWidget;

namespace hm {
namespace toon { struct Lib; }
namespace matimport { struct Result; }

// the materials of a reading put into the library (take: which; empty — all): a material each with its values and pictures, and an
// instance of it. The new instances' ids; notes — what could not be done; progress(done, of) — false: stop
QStringList importIntoLib(toon::Lib& L, matimport::Result& R, const std::vector<bool>& take, QStringList* notes,
                          const std::function<bool(int, int)>& progress = {});
// what a list of paths holds, read (files of materials / models, pictures, folders)
std::vector<matimport::Result> readForImport(const QStringList& paths);

void materialImportGrab(QWidget* parent, const QString& png, const QStringList& paths, toon::Lib* lib);   // (checks: the list drawn into a picture)
// the menu of the ways in, at `at`; added — after the materials are in the library (the new instances, the notes)
void materialImportMenu(QWidget* parent, const QPoint& at, toon::Lib* lib, std::function<void(const QStringList& newInsts, const QStringList& notes)> added);

}  // namespace hm
