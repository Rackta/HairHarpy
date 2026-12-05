// The main window, laid out as the HTML version: the top bar (File, Save, Autosave, Reload · Export ▾, Bridge ▾, Send ·
// Display ▾), the second bar (the outliner's head · the viewport bar: Gizmo World / X Y Z, Camera ▾, Reference ▾, Solo,
// Lock select, Floor, Axes, the rooms, Hotkeys), the FAQ picture in the top right corner; below — the outliner, the
// viewport, the right column (the tools; Active Tool, Settings, Convert to geometry). Hotkeys: Keymap, caught for the
// whole window (not while typing in a text field).
#pragma once
#include "scene/Convert.h"
#include "scene/Scene.h"
#include "scene/Toon.h"
#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <functional>
#include <set>
#include <unordered_map>
#include <vector>

class QLabel;
class QPushButton;
class QToolButton;
class QFrame;
class QVulkanInstance;

namespace hm {
class MaraProgress;

class Viewport;
class ReportWindow;
class ConvertPanel;
class Outliner;
namespace ui { class DockColumn; class DockPanel; class ToolBox; class HairToolWin; }

class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit MainWindow(QVulkanInstance* vk);
  bool openProject(const QString& path);
  bool saveProject(bool saveAs);                         // Ctrl+S / Ctrl+Shift+S
  bool saveProjectTo(const QString& path);
  void forgetChanges() { forget_ = true; }               // (checks run from the command line: quit without asking)
  bool saveViewportShot(const QString& png);
  bool saveWindowShot(const QString& png, bool cursor = false);   // the whole window (the panels, its floating windows too; cursor: the pointer drawn in — an annotation)
  QImage windowShot(bool cursor = false);                          // (the same picture, kept in memory — no PNG written and read back)
  void resetView();
  void setView(const QString& v);
  void selectItems(const std::set<int>& ids);
  // checks: events posted to the viewport and commands — see runEvents in MainWindow.cpp; → a report
  QString runEvents(const QString& script);
  bool checkEvent(const QStringList& w, QStringList& log);   // (runEvents' checks kept apart)
  // files (MainWindowFiles.cpp): ＋ New project, a project opened as a copy (an example, an autosave — no file of its own),
  // migration, the start (⟳ Reload's project, else the File window and the recovery offer)
  bool newProject(bool ask = true);
  bool openProjectCopy(const QString& path, const QString& name, bool unsaved);
  bool migrateFile(const QString& path, const QString& name, bool wrap);
  void startup(bool projectGiven);
  void importDropped(const QStringList& files, const QPoint& at = QPoint(-1, -1), bool ask = true);   // (at: where on the screen — pictures go onto the model there; ask: models through the import window — off for the checks)
  void dropPictures(const QStringList& pics, const QPoint& at);

protected:
  void closeEvent(QCloseEvent* e) override;
  void dragEnterEvent(QDragEnterEvent* e) override;
  void dragMoveEvent(QDragMoveEvent* e) override;
  void dropEvent(QDropEvent* e) override;
  QByteArray exportDragItems(const std::vector<int>& ids);   // (items dragged to another HairHarpy: their file's path)
  void importDragItems(const QString& path);                  // (items dropped from another HairHarpy into this project)
  bool eventFilter(QObject* o, QEvent* e) override;
  void resizeEvent(QResizeEvent* e) override;
  void moveEvent(QMoveEvent* e) override;

private:
  void buildUi(QVulkanInstance* vk);
  QWidget* buildTopBar();
  QWidget* buildBar2();
  void paintImportTexture(bool quiet = false);                // (the Paint room: the model's own textures as a layer of the UV set shown — once per set)
  QWidget* buildDisplayStrip();
  void buildActions();
  void runAction(const QString& id);
  void pickTool(const QString& t);
  void openToolPie();
  void openMainPie(const QPoint& global);
  void openTopoPie(const QPoint& global, bool hold = true);
  void openOutlinerPie(const QPoint& global);
  void openTopoOpsPie(const QPoint& global, bool hold = true);   // (Ctrl+RMB in the Topology room: the edits of the selected)
  void endAssign();                                      // (End over anything of the window: the keys for it)
  void openCustomPie(const QString& id);                 // (a pie of one's own, by its key)
  void openIsolatePie();                                 // H held: every hiding / isolating function on a ring
  void openAlphaRing();                                  // the Paint room, A held: the favourite alphas on a ring (released towards one — it stands in for the brush's tip)
  void faqForHovered();                                  // ~: the FAQ at the help of the button under the pointer
  bool hDown_ = false, hPie_ = false;                    // (H: down — a tap hides, held — the ring)
  QPushButton* unhideBtn_ = nullptr;
  void syncUnhide();
  void rebuildOutliner();
  void syncPanels();                                     // (the selection / the project changed: Settings, Convert)
  void updateTitle();
  void waitSave();                                       // (a background save still writing: waited for)
  bool unsavedOk();                                     // unsaved changes: save / discard / cancel
  QString thumbDataUrl();                                // the File window's preview: the middle of the viewport, 240 px JPEG
  void setViewSetting(const QString& key, const QJsonValue& v);   // 👁 Display (settings.view: the project's, not an undo step)
  QString displayName() const;                           // the project's file name (one not saved yet — projName_)
  void openFiles(const QString& tab = QString());        // 📁 File
  void autosaveNow(bool manual);
  void saveRecovery();
  bool handsBusy() const;                                   // (a button held / a stroke going on: the timed saves wait)
  void clearRecovery();
  void offerRecovery();
  void offerBrokenWalls();
  void reloadApp();
  void restartApp();               // (a language picked: ⟳ Reload with a project open, else a plain restart)
  void updateSendBtn();
  void showDropOverlay();
  bool createPreset(const QString& dir);
  QString presetGroupName() const;
  void afterLoad(const QString& path);                   // (recent list, its preview)
  Scene fileScene() const;                               // (what the file keeps: the Hair room's items, the other rooms under P.rooms)
  void applyRoom(const QString& room);
  void goRoom(const QString& room);                        // (the room switched and the window brought to it — once)
  int roomApplies_ = 0;
  QWidget* uiScaleControl();                             // (👁 Display: the interface size — applied by a restart)                   // (the room switched: its panels, tools, the outliner's one tree)

  QHash<QString, std::function<void()>> actions_;
  int savedChanges_ = 0;
  bool viewDirty_ = false, forget_ = false;              // (Display changed since the save; quit without asking)
  bool dirty() const;
  QImage paintSetPicture(const QString& set, const QRect& r);   // (the map shown, of a UV set — shown or not — as the model wears it; r: a part)
  void paintOtherChanged(const QString& set, const QRect& r);
  void paintImportAll();
  qint64 paintOtherRev_ = 0;
  // the shader mode (HairHarpy Toon): on / off, its library read from / written to the project, the toon maps of the UV sets made
  // from the Paint room's layers (all of them, or one set's after a stroke)
  Vec3 toonSunNow() const; void toonSunTo(const Vec3& v); QString toonSunText() const;   // (the shader mode's sun: L + drag, the window's row)
  void toonSetOn(bool on); void toonLoadLib(); void toonLibWrite(); void toonMapsRefresh(const QString& onlySet = {});
  bool toonUsesSmart(const QString& set = {}) const; void matLibMigrate(); void matLibAdoptNow(); void matLibAutoPaintNow(bool create = true);
  QString toonKeyOfSet(const QString& set) const;
  void paintPickAt(const QPoint& global); void pickToolRest(const QString& t); void matLibInspect(bool pop); int matLibAutoFix(); bool paintFromFile(const QString& file, const QString& set, int ch);   // (the material library: SmartTextures worn; the shader mode's assignments onto the polygons)
  bool toonHeadGuess(double c[3], double& size) const; bool toonHeadGuessSet(const QString& set, double c[3], double& sz) const; void toonHeadEnsure(const QString& set);
  // (03.12, the author: "more settings in the shader's export: are textures packed into one, is there a master instance and which
  //  hierarchy of materials — see what is useful and make the work flexible") — what the export window sets, kept in hh_toon.json
  //  "options" for the engines' scripts
  struct ToonExportOpts {
    QStringList targets;                 // (unreal / unity / web; none — all)
    int maxSize = 0;                     // (the maps' longest side at most — 0: as painted)
    bool packMasks = false;              // (Unreal only: shadow mask R, highlight G, rim B, outline width A — one RGBA picture a set)
    QString hierarchy = "full";          // (full: material → model → HairHarpy materials → parts; master: material → model → parts; flat: material → parts)
    QString ueModel, ueFolder;           // (the model's name in Unreal — "" the project's; the folder — "" beside the model's meshes)
    bool ueOutline = true, ueNaniteOff = true, ueRebuild = false;
    double ueOverPull = 3.0;             // (the brows pulled toward the eye, cm)
  };
  QString toonExport(const QString& dir, const ToonExportOpts& o, MaraProgress* pr = nullptr);
  QString toonExport(const QString& dir, const QStringList& targets = {}, MaraProgress* pr = nullptr) { ToonExportOpts o; o.targets = targets; return toonExport(dir, o, pr); }
  void toonExportDialog(QWidget* parent);
  QImage modelTexturePicture(const QString& set, int W, int H, QImage* seeThruOut = nullptr) const;
  bool toonPartSeeThru(const Item& it, const QString& set) const;   // (an object's UV set wears a see-through texture set: drawn blended, else solid)   // (the meshes' own colour maps of a UV set in one picture)   // (the shader for Unreal, the website, Unity: maps, hh_toon.json, the core, the import scripts)
  QTimer* toonTimer_ = nullptr;
  std::set<QString> toonStale_; bool toonAllStale_ = true; int autoEdits_ = 0; QColor lastShadeGround_; std::map<QString, std::array<QByteArray, toon::SlotCount>> toonSig_; std::map<QString, std::array<QByteArray, toon::SlotCount>> toonSigS_; std::set<QString> toonAllDone_; std::map<QString, std::vector<QRect>> toonDirtyRect_; void toonDirtyAdd(const QString& set, const QRect& r); std::set<QString> toonDirtyWhole_; std::map<QString, quint64> flowGen_; std::map<QString, QImage> flowRaw_; bool flowSync_ = false; std::map<QString, quint64> toonPixRev_; std::set<QString> flowTouched_; class QTimer* toonLive_ = nullptr;   /* (01.12: every pixel change of a set counted — the brush's maps are composed again whenever it moved) */   /* (01.12: the flow map smoothed on another thread — its latest job per set; sync: wait for it — exports, checks) */   // (the SmartTextures' make-up when composed: per UV set, per slot)   // (the Paint room's edits when the materials for painting were last looked at: a project read in is not painting)   // (the SmartTextures' sets painted since composed: the library's window composes only those)
  void paintOthersRefresh(); bool othersMore_ = false; qint64 othersPassMax_ = 0, othersTotalMs_ = 0; int othersPasses_ = 0;   // (more sets to make: the next pass is queued; the longest pass — checks)
  std::set<QString> othersFresh_;                        // (the set just left: its picture made as it was left)
  struct OthersStash { QByteArray view; std::map<QString, std::pair<QImage, qint64>> pics; std::map<QString, quint64> sig; }; std::vector<OthersStash> othersStashes_; QByteArray othersView_;   // (the other sets' pictures of the map shown before — 30.11 rec)
  std::map<QString, quint64> othersSig_;               // (each other UV set's picture: what it was made from — made again only when that changed)                 // (the Paint room: the other UV sets' paint composed for the model — every set's paint is seen at once)
  QImage paintWireImage() const;             // (the UV polygons of the set painted — the layered PSD's Wireframe layer)
  int changeTotal() const;                    // (every change that makes the project unsaved: the scene's commits and the Paint room's edits)
  std::function<void()> syncDisplay_;
  QString prevTool_ = "gizmo";
  int propsPin_ = -1;                                    // (📌: the item the Settings keep showing)
  QString projName_ = QStringLiteral("hair-project.hairmesh");
  bool startedOnce_ = false;                             // (the empty project of the program's start made: later ones reset the windows)
  bool forcedDirty_ = false;                           // (opened as a copy with unsaved work: an autosave, a recovery copy)
  int asLastChange_ = -1, recChange_ = -1, recGen_ = 0; bool recBusy_ = false, asBusy_ = false, asyncSave_ = false, saveBusy_ = false;   // (recBusy_: the recovery copy being written in the background; recGen_ — bumped when it is cleared)
  qint64 asLast_ = 0; QString asMsg_;
  QPushButton *sendBtn_ = nullptr, *expBtn_ = nullptr, *brgBtn_ = nullptr; QPointer<QPushButton> sendInBridge_;   // (02.12 rec: the Paint room sends from Bridge ▾, not from the bar)
  QWidget* dropOverlay_ = nullptr;
  class RefBoard* board_ = nullptr;
  class RefCanvas* refCanvas_ = nullptr;                // (✏ a reference plane's drawing: the Paint room's brushes and layers; 📍 markers)

  Scene scene_;
  Viewport* viewport_ = nullptr;
  QWidget* vpBox_ = nullptr;                             // (the viewport's container)
  Outliner* outliner_ = nullptr;
  QWidget* olHead_ = nullptr;
  // the Paint room's docks: moved to any edge, tabbed, floated by the user; the arrangement kept per room
  std::vector<class QDockWidget*> paintDocks_; QPushButton* panelsBtn_ = nullptr; QPushButton* bakeBtn_ = nullptr; class QFrame *bakePop_ = nullptr, *bridgePop_ = nullptr;
  void paintPop(class QFrame*& pop, QPushButton* anchor, const std::function<QWidget*()>& make, const QString& stayTitle = QString());   // (stayTitle: a window that stays open while the model is worked on — not a popup)
  // ---- the hair flows (30.11, VNShader's Flow Coordinates): every hair piece's flow from its root to its tip, baked per UV set into the
  //  toon's FlowCoords map (across the strand, along it, its direction) — the band of the hair highlight stands and is toothed by them ----
  class QFrame* flowsPop_ = nullptr;
  QImage flowCoordsBake(const QString& set, QSize sz, bool field = false) const;   // (field: the strands layer's — r, b the strand's direction in the texture (0.5 + x / 2, y likewise), g root 0 … tip 1, a along in units / 64)     // (null — no flows over that set)
  QByteArray flowSigOf(const QString& set) const;               // (what the set's flows are made of: the meshes' flows and geometry)
  std::vector<int> flowMeshesOf(const QString& set) const;      // (the meshes with polygons in the set)
  Vec3 flowRootHint() const;                                    // (where the roots are: the head locator, else the head's guess)
  void flowsChanged();                                          // (a flow edited: baked again, worn, saved as a change)
  QWidget* makeHairFlowsPanel();
  class QFrame* shapePop_ = nullptr; class HairShapeCanvas* shapeCanvas_ = nullptr;
  QWidget* makeHairShapePanel();                                // (01.12: the highlight's shape painted in flow space)
  int hairShapeWear(const QString& path);
  int flowWearAll();                                            // (the materials on polygons with flows wear the flow coordinates — any material, not only the painted instances)                       // (the materials with the flow coordinates wear the shape; empty: taken off) → how many
  std::function<void()> flowsRefill_;                           // (the panel's list made again)
  void flowFromCurve(const std::vector<Vec3>& pts, const std::vector<QPointF>& scr);   // (a hand-drawn flow: the selected polygons, else the UV islands under the curve)
  std::vector<int> flowIslandFaces(const PolyMesh& B, int face) const;                  // (the UV island of a polygon: its neighbours across edges whose UV is the same)   // (a Paint panel opened from the top bar, kept while the program runs)
  bool paintDocksOn_ = false, paintDocksMade_ = false;
  void paintDocksDefault(); void paintDocksEnter(); void paintDocksLeave(); void paintDocksSave();
public:
  QDockWidget* paintDock(const QString& name) const;   // (checks)
private:
  ui::DockColumn* dock_ = nullptr;
  ui::ToolBox* tools_ = nullptr; ui::HairToolWin* htools_ = nullptr;   // (the Hair room's tools float in their own window, as the Topology room's)
  ui::DockPanel *dpTool_ = nullptr, *dpProps_ = nullptr, *dpConv_ = nullptr;
  ConvertPanel* convPanel_ = nullptr;
  ReportWindow* report_ = nullptr;
  class InspectorWindow* insp_ = nullptr;
  class HistoryBar* hist_ = nullptr;
  QPushButton* inspBtn_ = nullptr;
  int panelBuilds_ = 0;   // (testing: how many times the panels were made)
  bool pendRefresh_ = false, pendOutliner_ = false, pendAll_ = false;   // (the outliner / panels to be made again, once; pendAll_: not only for a selection click)
  QString lastSelSig_;                                   // (the selection the panels were last made for)
  QPushButton *faq_ = nullptr, *dispBtn_ = nullptr, *gzSpace_ = nullptr, *gzAx_[3] = {}, *soloBtn_ = nullptr, *lockSelBtn_ = nullptr;
#ifdef HM_DEVTOOLS
  class DevSession* dev_ = nullptr; QPushButton *recBtn_ = nullptr, *noteBtn_ = nullptr;   // (development: the session's record, its annotations)
#endif
  QFrame* dispStrip_ = nullptr;
  QHash<QString, QPushButton*> dispToggles_;
  // the Topology room
  class TopoModes* tmodes_ = nullptr;
  class TopoTools* ttools_ = nullptr;
  class UvTools* uvtools_ = nullptr;
  void syncUvTools();
  class TransformTable* ttab_ = nullptr;
  ui::DockPanel* dpTtab_ = nullptr;
  // the Paint room: its session, the right column's panels, the texture canvas window
  class PaintSession* paint_ = nullptr; std::vector<ui::DockPanel*> dpPaint_; QWidget* paintCanvas_ = nullptr; class PaintLeft* paintLeft_ = nullptr; class PaintProj* paintProj_ = nullptr; QWidget *paintTop_ = nullptr, *paintMode_ = nullptr; QPushButton* roomPaint_ = nullptr;
  QFrame* dispTopo_ = nullptr;
  QToolButton* ctrlBtn_ = nullptr; void ctrlBtnSync();
  QWidget* modesRow_ = nullptr; void modesRowSync();   // (the Paint room's drawing modes that are on — icons on the bar)   // (the controls' preset — the camera and the brush on the mouse / pen)
  QWidget* cornerBg_ = nullptr; QPushButton *roomHair_ = nullptr, *roomTopo_ = nullptr, *keysBtn_ = nullptr, *srBtn_ = nullptr, *ccBtn_ = nullptr, *wireBtn_ = nullptr;
  qint64 lastQ_ = 0; QString qFrom_;
  bool panelsPending_ = false;
  int paintTubeId_ = -1;   // (checks: the last test tube made — pv thicktube)
};

}  // namespace hm
