// The viewport's frame: light-grey translucent controls along its top edge, seen only near the pointer (a 100 px zone that
// fades out to its edge). Right to left: the wire-only view, the wire of the meshes, the viewport's grids (the floor), the
// world axes, the room's own (Hair: the display strip; Topology: PDO), Paint: Flat light (no light), then the light: its turn round the model, its height, its
// brightness (a double click — the lighting on / off).
#pragma once
#include <QCoreApplication>
#include "scene/Toon.h"
#include <QImage>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QPoint>
#include <array>
#include <functional>

class QWidget;

namespace hm {
class Viewport;

class ViewFrame : public QObject {
  Q_DECLARE_TR_FUNCTIONS(hm::ViewFrame)   // (no Q_OBJECT: tr() under its own name, as lupdate files it — else the base class's, never translated)
public:
  struct Hooks {
    std::function<QJsonObject()> view;                              // (the project's settings.view)
    std::function<void(const QString&, const QJsonValue&)> setView;
    std::function<void(const QPoint& anchorBottomRight)> openHairDisplay;
    std::function<void(const QPoint& anchorBottomRight)> openTopoDisplay;
    std::function<QWidget*()> strip;                                // (the Hair room's display panel: shown under the buttons)
    std::function<void()> syncStrip;                                // (its values read from the project, as it opens)
    // (the viewport's light — the project's sun: read, set (done — the drag let go: written into the project), its place switched
    //  keeping where it shines from, a line for the HUD)
    std::function<toon::Sun()> light;
    std::function<void(const toon::Sun&, bool done)> setLight;
    std::function<void(int mode)> setLightMode;
    std::function<QString()> lightText;
    std::function<std::array<double, 3>()> lightVec;               // (toward the light in the world: the turn icon shows it as each view sees it)
  };
  ViewFrame(QWidget* host, Viewport* vp, Hooks hooks);
  static QImage lightIcons(const toon::Sun& s);                     // (the light's three icons, Silhouette and Flat light side by side, then Silhouette on, 2× — checks)
  static QImage wireIcons(bool cullOn);                             // (the wire, culling, grid and axes icons as in a view's corner, 2× — checks)
  struct Impl;
private:
  Impl* d_;
};
}  // namespace hm
