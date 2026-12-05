// The shader mode's controls (HairHarpy Toon): one switch for the program — its button in the Topology room's modes (under UV Mats) and
// in the Paint room's tools; a click switches the mode, a double click opens the Materials & Shader window (materials, their instances,
// the parameters by module, who wears which instance — an object's UV set).
#pragma once
#include <QObject>
#include <QPushButton>
#include <functional>

namespace hm {
class Viewport; struct Scene;

class ToonHub : public QObject {
  Q_OBJECT
public:
  static ToonHub* get();
  std::function<bool()> isOn; std::function<void(bool)> setOn; std::function<void()> openMenu;
  std::function<void(QWidget*)> exportDialog;   // (the shader export's window: for Unreal / Unity / the website, the folder — then Mara's progress)
  std::function<QString(const QString& set, const QString& path)> useFaceSdf;   // (Paint → Face SDF: the picture worn by the UV set's own instance — what was done)
  std::function<bool(double[3], double&)> headGuess;  // (where the head is: its middle and a size — from Head Collision or the parts over the hair)
  // (the material library, 27.11: a map's picture by its reference — a file or a SmartTexture; the SmartTextures composed anew; the ones
  //  there are — the Paint room's layers per UV set and map: their reference and label)
  std::function<QImage(const QString&)> picture;
  std::function<void()> refreshSmart;
  std::function<void()> refreshSmartStale;   // (only the UV sets painted since they were composed — the library's window opening)
  std::function<std::vector<std::pair<QString, QString>>()> smartTextures;
signals:
  void changed();                       // (the mode switched, the library edited: the buttons and the window follow)
};

class ToonButton : public QPushButton {
  Q_OBJECT
public:
  explicit ToonButton(int px, QWidget* parent = nullptr);
protected:
  void mouseDoubleClickEvent(QMouseEvent* e) override;
};

// the Materials & Shader window (one, reused); libChanged — the library written back to the project and drawn again
QWidget* toonWindow(Scene* sc, Viewport* vp, std::function<void()> libChanged, QWidget* parent);

}  // namespace hm
