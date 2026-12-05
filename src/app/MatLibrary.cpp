#include <QCoreApplication>
#include "core/Plural.h"
#include "app/MatLibrary.h"
#include "app/MatImportUi.h"
#include "app/MatPreview.h"
#include "app/ToonUi.h"
#include "io/MatImport.h"
#include "scene/Scene.h"
#include "scene/Toon.h"
#include "ui/Pie.h"
#include "view/Viewport.h"
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSet>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QSplitter>
#include <QTimer>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#include <map>
#include <set>

namespace hm {

namespace {

constexpr int kDie = 78;          // (a tile's die, px)
const char* kMime = "application/x-hh-texture";

QImage pictureOf(const QString& ref) { auto* hub = ToonHub::get(); return hub->picture && !ref.isEmpty() ? hub->picture(ref) : QImage(); }

// ---- a tile: the die, the name under it, the polygons wearing it under the name
class Tile : public QWidget {
public:
  enum Kind { Mat, Inst, AddMat, AddInst, Preset };
  Tile(Kind k, QString key, int dpx = kDie, QWidget* parent = nullptr) : QWidget(parent), kind(k), key(std::move(key)), dp(dpx) {
    setFixedSize(dp + 18, dp + (k == Preset ? 22 : 40)); setCursor(Qt::PointingHandCursor); setMouseTracking(true); }
  int dp = kDie;                                               // (the die's size: the presets' second row is smaller)
  Kind kind; QString key, name, count; QImage die; bool picked = false, hover = false, faded = false;
  std::function<void()> click; std::function<void(const QPoint&)> menu;
protected:
  void paintEvent(QPaintEvent*) override {
    QPainter p(this); p.setRenderHint(QPainter::Antialiasing);
    if (picked || hover) { p.setPen(picked ? QPen(QColor(0xe8, 0x9a, 0x3c), 1.6) : Qt::NoPen); p.setBrush(QColor(255, 255, 255, picked ? 26 : 14)); p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 7, 7); }
    const QRectF dr((width() - dp) / 2.0, 4, dp, dp);
    if (kind == AddMat || kind == AddInst) {                    // (a faded die with a plus)
      p.setOpacity(0.32); if (!die.isNull()) p.drawImage(dr, die); p.setOpacity(1);
      QPen pen(QColor(0xe0, 0xe0, 0xe0, 200), 3, Qt::SolidLine, Qt::RoundCap); p.setPen(pen); const QPointF c = dr.center();
      p.drawLine(c + QPointF(-11, 0), c + QPointF(11, 0)); p.drawLine(c + QPointF(0, -11), c + QPointF(0, 11));
    } else if (!die.isNull()) { if (faded) p.setOpacity(0.55); p.drawImage(dr, die); p.setOpacity(1); }
    QFont f = font(); f.setPixelSize(11); f.setBold(kind == Mat); p.setFont(f); p.setPen(QColor(0xdd, 0xdd, 0xdd));
    const QRect tr(2, dp + 5, width() - 4, 16); p.drawText(tr, Qt::AlignHCenter | Qt::AlignVCenter, QFontMetrics(f).elidedText(name, Qt::ElideMiddle, tr.width()));
    if (!count.isEmpty()) { f.setBold(false); f.setPixelSize(10); p.setFont(f); p.setPen(QColor(0x90, 0x90, 0x90)); p.drawText(QRect(2, dp + 21, width() - 4, 14), Qt::AlignHCenter, count); }
  }
  void enterEvent(QEnterEvent*) override { hover = true; update(); }
  void leaveEvent(QEvent*) override { hover = false; update(); }
  // (30.11 rec — a crash: a click often builds the window anew — a preset applied, a material or an instance made, its material changed — and
  //  so deletes this very tile, its click's closure with it, while still inside the click; the preset's apply then read its window from
  //  freed memory. The click and the menu run a moment later, out of the tile's own event, on copies of their functions — queued on the window, which stays)
  void mousePressEvent(QMouseEvent* e) override {
    if (e->button() == Qt::LeftButton && click) { auto f = click; QTimer::singleShot(0, window(), [f] { f(); }); }
    else if (e->button() == Qt::RightButton && menu) { auto f = menu; const QPoint g = e->globalPosition().toPoint(); QTimer::singleShot(0, window(), [f, g] { f(g); }); } }
};

// ---- a map's slot: its picture, its name; a texture dragged from the library onto it, or picked from a file / the library
class TexSlot : public QWidget {
public:
  std::function<void(const QString&)> set; std::function<QMenu*(QWidget*)> libMenu;
  TexSlot(const QString& ref, QWidget* parent = nullptr) : QWidget(parent), ref_(ref) {
    setAcceptDrops(true); auto* h = new QHBoxLayout(this); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(6);
    pic_ = new QLabel; pic_->setFixedSize(52, 52); pic_->setAlignment(Qt::AlignCenter); pic_->setStyleSheet("background:#1d1d1d;border:1px solid #444;border-radius:4px;color:#777"); h->addWidget(pic_);
    auto* v = new QVBoxLayout; v->setSpacing(2); name_ = new QLabel; name_->setProperty("mut", true); v->addWidget(name_);
    auto* bh = new QHBoxLayout; bh->setSpacing(3);
    auto mk = [&](const QString& t, const QString& tip) { auto* b = new QToolButton; b->setText(t); b->setToolTip(tip); b->setFocusPolicy(Qt::NoFocus); bh->addWidget(b); return b; };
    auto* file = mk(QString::fromUtf8("…"), QObject::tr("A picture from a file"));
    auto* lib = mk(QString::fromUtf8("▦"), QObject::tr("From the texture library: a SmartTexture or a picture"));
    auto* clr = mk(QString::fromUtf8("✕"), QObject::tr("None"));
    bh->addStretch(1); v->addLayout(bh); v->addStretch(1); h->addLayout(v, 1);
    QObject::connect(file, &QToolButton::clicked, this, [this] { const QString f = QFileDialog::getOpenFileName(this, QObject::tr("Picture"), QSettings().value("toon/lastDir").toString(), QObject::tr("Images (*.png *.tga *.jpg *.jpeg *.bmp *.tif *.tiff *.psd)"));
      if (f.isEmpty()) return; QSettings().setValue("toon/lastDir", QFileInfo(f).absolutePath()); put(f); });
    QObject::connect(lib, &QToolButton::clicked, this, [this, lib] { if (!libMenu) return; QMenu* m = libMenu(this); if (!m) return; QAction* a = m->exec(lib->mapToGlobal(QPoint(0, lib->height()))); if (a) put(a->data().toString()); m->deleteLater(); });
    QObject::connect(clr, &QToolButton::clicked, this, [this] { put(QString()); });
    show_();
  }
  void put(const QString& r) { ref_ = r; show_(); if (set) set(r); }
protected:
  void dragEnterEvent(QDragEnterEvent* e) override { if (e->mimeData()->hasFormat(kMime)) { e->acceptProposedAction(); setStyleSheet("background:#3a3020"); } }
  void dragLeaveEvent(QDragLeaveEvent*) override { setStyleSheet({}); }
  void dropEvent(QDropEvent* e) override { setStyleSheet({}); put(QString::fromUtf8(e->mimeData()->data(kMime))); e->acceptProposedAction(); }
private:
  QString ref_; QLabel* pic_; QLabel* name_;
  void show_() {
    QString set; int slot = -1; const bool smart = toon::smartRef(ref_, &set, &slot);
    name_->setText(ref_.isEmpty() ? QObject::tr("none — drop a texture here") : smart ? QObject::tr("SmartTexture: %1 · %2").arg(toon::slotName(slot), set) : QFileInfo(ref_).fileName());
    setToolTip(ref_);
    const QImage img = pictureOf(ref_);
    if (img.isNull()) { pic_->setPixmap({}); pic_->setText(ref_.isEmpty() ? QString() : "?"); }
    else pic_->setPixmap(QPixmap::fromImage(matpreview::small(img, 50)));
  }
};

// ---- the texture library: the SmartTextures and the pictures — dragged onto a map slot
class TexList : public QListWidget {
public:
  explicit TexList(QWidget* parent = nullptr) : QListWidget(parent) {
    // (as the files' window shows pictures: each one whole, a tile, its name under it)
    setViewMode(QListView::IconMode); setIconSize(QSize(96, 96)); setGridSize(QSize(112, 132)); setResizeMode(QListView::Adjust); setMovement(QListView::Static);
    setUniformItemSizes(true); setWordWrap(true); setTextElideMode(Qt::ElideMiddle);
    setStyleSheet("QListWidget::item { height: 126px; width: 108px; border-radius: 4px; } QListWidget::item:selected { background: #4a3a22; }");   // (the program's lists have 23 px rows)
     setDragEnabled(true); setDragDropMode(QAbstractItemView::DragOnly); setSpacing(4); }
protected:
  QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override {
    auto* m = new QMimeData; if (!items.isEmpty()) m->setData(kMime, items.first()->data(Qt::UserRole).toString().toUtf8()); return m; }
};

// a picture as a tile: the whole of it fitted into a square (nothing cut off), on a dark ground
QIcon tileIcon(const QImage& img) {
  QImage c(96, 96, QImage::Format_ARGB32_Premultiplied); c.fill(QColor(0x1d, 0x1d, 0x1d)); QPainter p(&c);
  if (!img.isNull()) { const QImage s = matpreview::small(img, 96); p.drawImage((96 - s.width()) / 2, (96 - s.height()) / 2, s); }
  return QIcon(QPixmap::fromImage(c));
}
// a SmartTexture's icon: its picture with a small "S" badge (as Photoshop marks a Smart Object)
QIcon smartIcon(const QImage& img) {
  QImage c(96, 96, QImage::Format_ARGB32_Premultiplied); c.fill(QColor(0x1d, 0x1d, 0x1d)); QPainter p(&c); p.setRenderHint(QPainter::Antialiasing);
  if (!img.isNull()) { const QImage s = matpreview::small(img, 96); p.drawImage((96 - s.width()) / 2, (96 - s.height()) / 2, s); }
  p.setBrush(QColor(0xe8, 0x9a, 0x3c)); p.setPen(QPen(QColor(30, 30, 30), 2)); p.drawRoundedRect(QRectF(66, 66, 26, 26), 6, 6);
  QFont f; f.setPixelSize(17); f.setBold(true); p.setFont(f); p.setPen(QColor(30, 30, 30)); p.drawText(QRectF(66, 66, 26, 26), Qt::AlignCenter, "S");
  return QIcon(QPixmap::fromImage(c));
}

class LibWin : public QWidget {
  Q_DECLARE_TR_FUNCTIONS(hm::LibWin)   // (no Q_OBJECT: tr() under its own name, as lupdate files it — else the base class's, never translated)
public:
  LibWin(Scene* sc, Viewport* vp, std::function<void()> changed, QWidget* parent) : QWidget(parent, Qt::Tool), sc_(sc), vp_(vp), changed_(std::move(changed)) {
    setWindowTitle(tr("Material Library")); setObjectName("matLibrary"); resize(1240, 740);
    auto* v = new QVBoxLayout(this); v->setContentsMargins(6, 6, 6, 6); v->setSpacing(6);
    auto* split = new QSplitter(Qt::Horizontal); v->addWidget(split, 1);
    // ---- left: the materials, their instances in a row beside each
    auto* left = new QWidget; auto* lv = new QVBoxLayout(left); lv->setContentsMargins(0, 0, 0, 0); lv->setSpacing(4);
    { auto* hb = new QHBoxLayout; auto* t = new QLabel(tr("Materials")); t->setStyleSheet("font-weight:600"); hb->addWidget(t); hb->addSpacing(10);
      // (what the materials are shown on: a ball, a flat tile, the die, a head, a cylinder — every preview at once, remembered)
      const QString names[5] = {tr("Ball"), tr("Flat tile — the picture whole"), tr("Die"), tr("Head"), tr("Cylinder")};
      const QJsonObject grey = toon::merged(newParams(), {});
      for (int s = 0; s < 5; s++) { auto* b = new QToolButton; b->setCheckable(true); b->setChecked(matpreview::shape() == s); b->setAutoRaise(true); b->setFocusPolicy(Qt::NoFocus);
        b->setObjectName(QString("matLibShape%1").arg(s)); b->setIcon(QIcon(QPixmap::fromImage(matpreview::dice(grey, 44, {}, s)))); b->setIconSize(QSize(22, 22)); b->setToolTip(tr("Previews on: %1").arg(names[s]));
        shapeBtns_.push_back(b); hb->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, s] { matpreview::setShape(s); for (size_t i = 0; i < shapeBtns_.size(); i++) shapeBtns_[i]->setChecked(int(i) == s); dies_.clear(); buildLeft(); buildSettings(); }); }
      hb->addStretch(1);
      auto* imp = new QToolButton; imp->setText(QString::fromUtf8("⤓")); imp->setObjectName("matLibImport"); imp->setFocusPolicy(Qt::NoFocus);
      imp->setToolTip(tr("Import materials made in other programs: FBX, OBJ, glTF / GLB, VRM, Unity .mat, Unreal (FModel's JSON), texture files or a folder"));
      connect(imp, &QToolButton::clicked, this, [this, imp] { materialImportMenu(this, imp->mapToGlobal(QPoint(0, imp->height())), &lib(), [this](const QStringList& made, const QStringList& notes) {
        if (made.isEmpty()) { if (!notes.isEmpty()) QMessageBox::warning(this, tr("Import materials"), notes.join("\n")); return; }
        commit(); pickKey("i:" + made.first());
        ui::toast(tr("%1 material(s) imported").arg(made.size()) + (notes.isEmpty() ? QString() : tr(" — %1 problem(s): %2").arg(notes.size()).arg(notes.mid(0, 3).join("; ")))); }); });
      hb->addWidget(imp); lv->addLayout(hb); }
    leftScroll_ = new QScrollArea; leftScroll_->setWidgetResizable(true); lv->addWidget(leftScroll_, 1);
    split->addWidget(left);
    // ---- the middle: the picked one's settings
    auto* mid = new QWidget; auto* mv = new QVBoxLayout(mid); mv->setContentsMargins(0, 0, 0, 0); mv->setSpacing(4);
    title_ = new QLabel; title_->setStyleSheet("font-weight:600;font-size:13px"); mv->addWidget(title_);
    // (the blocks fold; a search leaves the settings whose name, block or tip holds every word typed — the blocks with them unfolded)
    { auto* fr = new QHBoxLayout; fr->setSpacing(3);
      find_ = new QLineEdit; find_->setObjectName("matLibFind"); find_->setPlaceholderText(tr("Search settings…")); find_->setClearButtonEnabled(true); fr->addWidget(find_, 1);
      auto* fold = new QToolButton; fold->setText(QString::fromUtf8("▸▸")); fold->setToolTip(tr("Fold every block")); fold->setFocusPolicy(Qt::NoFocus); fr->addWidget(fold);
      auto* unfold = new QToolButton; unfold->setText(QString::fromUtf8("▾▾")); unfold->setToolTip(tr("Unfold every block")); unfold->setFocusPolicy(Qt::NoFocus); fr->addWidget(unfold);
      mv->addLayout(fr);
      connect(find_, &QLineEdit::textChanged, this, [this] { applyFold(); });
      connect(fold, &QToolButton::clicked, this, [this] { for (auto& s : secs_) folded().insert(s.key); saveFolded(); applyFold(); });
      connect(unfold, &QToolButton::clicked, this, [this] { folded().clear(); saveFolded(); applyFold(); }); }
    setScroll_ = new QScrollArea; setScroll_->setWidgetResizable(true); mv->addWidget(setScroll_, 1);
    split->addWidget(mid);
    // ---- right: the texture library
    auto* right = new QWidget; auto* rv = new QVBoxLayout(right); rv->setContentsMargins(0, 0, 0, 0); rv->setSpacing(4);
    { auto* hb = new QHBoxLayout; auto* t = new QLabel(tr("Textures")); t->setStyleSheet("font-weight:600"); hb->addWidget(t); hb->addStretch(1);
      auto* add = new QToolButton; add->setText(QString::fromUtf8("＋")); add->setToolTip(tr("Add pictures to the library")); add->setFocusPolicy(Qt::NoFocus);
      auto* re = new QToolButton; re->setText(QString::fromUtf8("⟳")); re->setToolTip(tr("Compose the SmartTextures anew from the Paint room's layers")); re->setFocusPolicy(Qt::NoFocus);
      hb->addWidget(add); hb->addWidget(re); rv->addLayout(hb);
      connect(add, &QToolButton::clicked, this, [this] { const QStringList fs = QFileDialog::getOpenFileNames(this, tr("Pictures"), QSettings().value("toon/lastDir").toString(), tr("Images (*.png *.tga *.jpg *.jpeg *.bmp *.tif *.tiff *.psd)"));
        if (fs.isEmpty()) return; QSettings().setValue("toon/lastDir", QFileInfo(fs.first()).absolutePath()); for (const QString& f : fs) if (!lib().textures.contains(f)) lib().textures << f; commit(); buildTextures(); });
      connect(re, &QToolButton::clicked, this, [this] { auto* hub = ToonHub::get(); if (hub->refreshSmart) { QApplication::setOverrideCursor(Qt::WaitCursor); hub->refreshSmart(); QApplication::restoreOverrideCursor(); } buildTextures(); refreshDies(); }); }
    tex_ = new TexList; tex_->setObjectName("matLibTextures"); rv->addWidget(tex_, 1);
    split->addWidget(right);
    split->setSizes({400, 450, 330});
    // ---- the head locator (where the head is and where it faces — the face SDF and the over-the-hair parts turn by it) and the export
    auto* hb = new QHBoxLayout; hb->setSpacing(4);
    headOn_ = new QCheckBox(tr("Head locator")); headOn_->setToolTip(tr("Where the head is and where it faces: the over-the-hair parts fade by it from the side and the back, the face SDF turns by it. Drawn in the view: forward blue, up green"));
    hb->addWidget(headOn_);
    auto spin = [&](double lo, double hi, int dec, const QString& tip) { auto* sp = new QDoubleSpinBox; sp->setRange(lo, hi); sp->setDecimals(dec); sp->setToolTip(tip); sp->setFixedWidth(78); hb->addWidget(sp); return sp; };
    auto cap = [&](const QString& t) { auto* l = new QLabel(t); l->setProperty("mut", true); hb->addWidget(l); };   // (each number named: what it is, at a glance)
    for (int i = 0; i < 3; i++) { cap(QString("XYZ")[i]); hpos_[i] = spin(-1e6, 1e6, 2, tr("Its place: %1").arg(QString("XYZ")[i])); }
    cap(tr("Yaw")); hyaw_ = spin(-180, 180, 1, tr("Its turn about the up axis (0 — facing the front view)")); cap(tr("Pitch")); hpitch_ = spin(-89, 89, 1, tr("Its tilt up (+) / down (−)"));
    auto* place = new QPushButton(tr("On the head")); place->setToolTip(tr("Put it in the head's middle (Head Collision, else the parts over the hair, else the Head object)")); hb->addWidget(place);
    auto* face = new QPushButton(tr("Facing the camera")); face->setToolTip(tr("Turn it to face the view's camera (as the model faces you)")); hb->addWidget(face);
    hb->addStretch(1);
    auto* exp = new QPushButton(tr("Export…")); exp->setToolTip(tr("Write the toon materials for Unreal, the website and Unity into a folder: their maps, the materials, the shader's code and the import scripts")); hb->addWidget(exp);
    v->addLayout(hb);
    auto headSet = [this] { if (syncing_) return; auto& H = lib().head; H.on = headOn_->isChecked(); for (int i = 0; i < 3; i++) H.pos[i] = hpos_[i]->value(); H.yaw = hyaw_->value(); H.pitch = hpitch_->value(); paramsChanged(); };
    connect(headOn_, &QCheckBox::toggled, this, headSet);
    for (QDoubleSpinBox* sp : {hpos_[0], hpos_[1], hpos_[2], hyaw_, hpitch_}) connect(sp, qOverload<double>(&QDoubleSpinBox::valueChanged), this, headSet);
    connect(place, &QPushButton::clicked, this, [this] { double c[3], sz = 20; auto* hub = ToonHub::get(); if (!hub->headGuess || !hub->headGuess(c, sz)) { ui::toast(tr("No head found: Head Collision, the parts over the hair or an object named Head")); return; }
      auto& H = lib().head; H.on = true; for (int i = 0; i < 3; i++) H.pos[i] = c[i]; H.size = sz; syncHead(); paramsChanged(); });
    connect(face, &QPushButton::clicked, this, [this] { const Vec3 d = vp_->camera().dir() * -1.0; auto& H = lib().head;
      H.yaw = std::atan2(d.x, d.z) * 180 / M_PI; H.pitch = std::asin(std::clamp(d.y, -1.0, 1.0)) * 180 / M_PI; H.on = true; syncHead(); paramsChanged(); });
    connect(exp, &QPushButton::clicked, this, [this] { if (auto* hub = ToonHub::get(); hub->exportDialog) hub->exportDialog(this); });
    dieTimer_ = new QTimer(this); dieTimer_->setSingleShot(true); dieTimer_->setInterval(140); connect(dieTimer_, &QTimer::timeout, this, [this] { refreshDies(); });
    connect(ToonHub::get(), &ToonHub::changed, this, [this] { if (isVisible() && !busy_) rebuild(); });
    connect(vp, &Viewport::topoState, this, [this] { if (isVisible()) QTimer::singleShot(0, this, [this] { updateCounts(); }); });
    // (01.12, the author: "I painted a flow map for the hair, but the map was not made" — it was; this window, open meanwhile, showed
    //  the SmartTextures as they were when it opened: no Flow · Hair_UVSet in the list, a "?" in the slot. Followed now: a map that
    //  came or went — the list and the material's slots made again; a map only repainted — the list's pictures, at most every 1.5 s)
    auto* live = new QTimer(this); live->setInterval(1500);
    connect(live, &QTimer::timeout, this, [this] { if (!isVisible() || busy_ || sc_->toonView.mapsRev == seenRev_) return; seenRev_ = sc_->toonView.mapsRev;
      QStringList refs; auto* hub = ToonHub::get(); if (hub->smartTextures) for (const auto& [ref, label] : hub->smartTextures()) refs << ref;
      if (refs != seenRefs_) { seenRefs_ = refs; buildSettings(); } buildTextures(); });
    live->start();
  }
  void rebuild() { syncHead(); dies_.clear(); if (!lib().hasKey(picked_)) picked_ = firstKey(); buildLeft(); buildSettings(); buildTextures();
    seenRev_ = sc_->toonView.mapsRev; seenRefs_.clear(); if (auto* hub = ToonHub::get(); hub->smartTextures) for (const auto& [ref, label] : hub->smartTextures()) seenRefs_ << ref; }
  void pickKey(const QString& k) { picked_ = k; for (Tile* t : tiles_) t->picked = (t->kind == Tile::Mat || t->kind == Tile::Inst) && t->key == k; for (Tile* t : tiles_) t->update(); buildSettings(); }

private:
  Scene* sc_; Viewport* vp_; std::function<void()> changed_; bool busy_ = false, syncing_ = false; qint64 seenRev_ = -1; QStringList seenRefs_;   // (the SmartTextures last shown — 01.12)
  QScrollArea* leftScroll_; QScrollArea* setScroll_; QLabel* title_; TexList* tex_;
  QCheckBox* headOn_; QDoubleSpinBox* hpos_[3]; QDoubleSpinBox* hyaw_; QDoubleSpinBox* hpitch_;
  // the settings' blocks: the arrow that folds one, its rows (each with the words a search looks in)
  struct Sec { QString key, name; QFrame* box = nullptr; QToolButton* arrow = nullptr; QLabel* label = nullptr; std::vector<std::pair<QWidget*, QString>> rows; };
  std::vector<Sec> secs_; QLineEdit* find_ = nullptr;
  static QSet<QString>& folded() { static QSet<QString> f = [] { QSet<QString> s; for (const QString& k : QSettings().value("matLib/folded").toStringList()) s.insert(k); return s; }(); return f; }
  static void saveFolded() { QSettings().setValue("matLib/folded", QStringList(folded().begin(), folded().end())); }
  void applyFold() {
    const QStringList words = find_ ? find_->text().split(' ', Qt::SkipEmptyParts) : QStringList();
    auto has = [&](const QString& t) { for (const QString& w : words) if (!t.contains(w, Qt::CaseInsensitive)) return false; return true; };
    for (auto& s : secs_) {
      const bool open = !words.isEmpty() || !folded().contains(s.key); int shown = 0;
      for (auto& [w, text] : s.rows) { const bool on = open && (words.isEmpty() || has(text + ' ' + s.name)); w->setVisible(on); shown += on; }
      s.box->setVisible(words.isEmpty() || shown > 0 || has(s.name));
      s.arrow->setText(QString::fromUtf8(open ? "▾" : "▸")); s.label->setText(s.name + (words.isEmpty() ? QString() : QString("  (%1)").arg(shown))); }
  }
  std::vector<QToolButton*> shapeBtns_;
  QString picked_, builtFor_; std::vector<Tile*> tiles_; std::vector<Tile*> presetTiles_; std::map<QString, QImage> dies_; QTimer* dieTimer_;
  toon::Lib& lib() { return sc_->toonView.lib; }
  void commit() { busy_ = true; changed_(); busy_ = false; }
  void paramsChanged() { commit(); dieTimer_->start(); }
  QString firstKey() { return lib().mats.empty() ? QString() : "m:" + lib().mats.front().id; }
  void syncHead() { syncing_ = true; const auto& H = lib().head; headOn_->setChecked(H.on); for (int i = 0; i < 3; i++) hpos_[i]->setValue(H.pos[i]); hyaw_->setValue(H.yaw); hpitch_->setValue(H.pitch); syncing_ = false; }
  QImage dieOf(const QJsonObject& eff) { return matpreview::dice(eff, kDie, [](const QString& r) { return pictureOf(r); }); }
  QImage dieOfKey(const QString& k) { auto f = dies_.find(k); if (f != dies_.end()) return f->second; return dies_[k] = dieOf(lib().paramsOfKey(k)); }
  // (the picked material and its instances drawn anew — a value changed; the presets with its colour)
  void refreshDies() {
    QString mat = picked_; if (picked_.startsWith("i:")) if (const auto* i = lib().inst(picked_.mid(2))) mat = "m:" + i->material;
    for (Tile* t : tiles_) { if (t->kind != Tile::Mat && t->kind != Tile::Inst) continue; bool mine = t->key == mat;
      if (t->kind == Tile::Inst) if (const auto* i = lib().inst(t->key.mid(2))) mine |= "m:" + i->material == mat;
      if (mine || dies_.find(t->key) == dies_.end()) { dies_.erase(t->key); t->die = dieOfKey(t->key); t->update(); } }
    if (picked_.startsWith("m:")) { const QJsonObject cur = lib().paramsOfKey(picked_); for (Tile* t : presetTiles_) { t->die = dieOf(toon::merged(toon::applyPreset(cur, t->key), {})); t->update(); } }
  }
  void updateCounts() { const auto C = vp_->matLibCounts(); for (Tile* t : tiles_) if (t->kind == Tile::Mat || t->kind == Tile::Inst) { const int n = C.count(t->key) ? C.at(t->key) : 0; t->count = tr("%1 polygon%2").arg(n).arg(n == 1 ? "" : hm::pl("s")); t->update(); } }

  // ---------- the left column
  void buildLeft() {
    tiles_.clear(); auto* w = new QWidget; auto* col = new QVBoxLayout(w); col->setContentsMargins(4, 4, 4, 4); col->setSpacing(6);
    const auto C = vp_->matLibCounts(); auto cnt = [&](const QString& k) { const int n = C.count(k) ? C.at(k) : 0; return tr("%1 polygon%2").arg(n).arg(n == 1 ? "" : hm::pl("s")); };
    for (const auto& m : lib().mats) {
      auto* row = new QHBoxLayout; row->setSpacing(4);
      auto* t = new Tile(Tile::Mat, "m:" + m.id); t->name = m.name; t->count = cnt(t->key); t->die = dieOfKey(t->key); hook(t); row->addWidget(t);
      auto* sep = new QFrame; sep->setFrameShape(QFrame::VLine); sep->setStyleSheet("color:#3a3a3a"); row->addWidget(sep);
      for (const auto& i : lib().insts) if (i.material == m.id) { auto* ti = new Tile(Tile::Inst, "i:" + i.id); ti->name = i.name; ti->count = cnt(ti->key); ti->die = dieOfKey(ti->key); hook(ti); row->addWidget(ti); }
      auto* add = new Tile(Tile::AddInst, "m:" + m.id); add->name = tr("instance"); add->die = t->die; add->setToolTip(tr("A new instance of %1: its values, only the ones changed in it its own").arg(m.name));
      add->click = [this, id = m.id] { newInstance(id); }; row->addWidget(add); tiles_.push_back(add);
      row->addStretch(1); col->addLayout(row);
      auto* line = new QFrame; line->setFrameShape(QFrame::HLine); line->setStyleSheet("color:#333"); col->addWidget(line); }
    { auto* row = new QHBoxLayout; auto* add = new Tile(Tile::AddMat, {}); add->name = tr("new material"); add->die = dieOf(toon::merged(newParams(), {}));
      add->setToolTip(tr("A new material: Standard, grey")); add->click = [this] { newMaterial(); }; tiles_.push_back(add); row->addWidget(add); row->addStretch(1); col->addLayout(row); }
    col->addStretch(1); leftScroll_->setWidget(w);
  }
  void hook(Tile* t) {
    tiles_.push_back(t); t->picked = (t->kind == Tile::Mat || t->kind == Tile::Inst) && t->key == picked_;
    t->click = [this, k = t->key] { pickKey(k); };
    t->menu = [this, k = t->key](const QPoint& at) { pickKey(k); actions(k, at); };
    t->setToolTip(t->kind == Tile::Mat ? tr("Material %1 — click: its settings; right click: rename, put on the selected, take off, select what wears it, delete").arg(t->name)
                                       : tr("Instance %1 — its own values where changed, the rest its material's; right click: the actions").arg(t->name));
  }
  QJsonObject newParams() { QJsonObject p = toon::Lib::baseParams(); p["baseTint"] = "#9a9a9a"; return p; }   // (30.11: a new material has no highlight — matte, as M_Default; "why are the highlights on in an empty material")
  void newMaterial() { auto& L = lib(); int n = int(L.mats.size()) + 1; QString nm; do nm = QString("M_Material%1").arg(n++); while (std::any_of(L.mats.begin(), L.mats.end(), [&](const toon::Material& m) { return m.name == nm; }));
    toon::Material m{L.newId("m"), nm, newParams(), {}}; L.mats.push_back(m); commit(); picked_ = "m:" + m.id; rebuild(); }
  void newInstance(const QString& matId) { auto& L = lib(); const toon::Material* m = L.mat(matId); if (!m) return;
    const QString base = toon::Lib::prefixed(m->name, true); QString nm = base; int n = 2; while (std::any_of(L.insts.begin(), L.insts.end(), [&](const toon::Instance& i) { return i.name == nm; })) nm = QString("%1_%2").arg(base).arg(n++);
    toon::Instance i{L.newId("i"), nm, matId, {}}; L.insts.push_back(i); commit(); picked_ = "i:" + i.id; rebuild(); }
  // (rename — the menu's, F2 while the window is in front or under the pointer: the picked one)
public:
  void renameKey(const QString& k) { auto& L = lib(); const bool isMat = k.startsWith("m:"); const QString name = L.nameOfKey(k); if (name.isEmpty()) return;
    bool ok = false; const QString n = QInputDialog::getText(this, tr("Rename"), tr("Name"), QLineEdit::Normal, name, &ok); if (!ok || n.trimmed().isEmpty()) return;
    const QString nn = toon::Lib::prefixed(n, !isMat); if (nn == name) return;
    if (std::any_of(L.mats.begin(), L.mats.end(), [&](const toon::Material& x) { return x.name == nn; }) || std::any_of(L.insts.begin(), L.insts.end(), [&](const toon::Instance& x) { return x.name == nn; })) { ui::toast(tr("%1 — that name is taken").arg(nn)); return; }   // (two of one name: which one an export's slot means — 29.11, two M_Skin)
    if (isMat) L.mat(k.mid(2))->name = nn; else L.inst(k.mid(2))->name = nn; commit(); vp_->matLibRename(k, nn); rebuild(); }
  void renamePicked() { if (!picked_.isEmpty()) renameKey(picked_); }
private:
  // the right click's actions on a material / an instance
  void actions(const QString& k, const QPoint& at) {
    auto& L = lib(); const bool isMat = k.startsWith("m:"); QMenu m(this);
    QAction* ren = m.addAction(tr("Rename"));
    QAction* put = m.addAction(tr("Put on the selected polygons or objects"));
    QAction* off = m.addAction(tr("Take the material off the selected polygons"));
    QAction* sel = m.addAction(isMat ? tr("Select the polygons wearing it (its instances too)") : tr("Select the polygons wearing it"));
    m.addSeparator();
    QAction* inst = isMat ? m.addAction(tr("New instance")) : nullptr;
    QAction* dup = m.addAction(tr("Duplicate"));
    m.addSeparator(); QAction* del = m.addAction(isMat ? tr("Delete (with its instances)") : tr("Delete"));
    QAction* a = m.exec(at); if (!a) return;
    const QString name = L.nameOfKey(k);
    if (a == ren) renameKey(k);
    else if (a == put) { vp_->matLibAssign(k, name); updateCounts(); }
    else if (a == off) { vp_->matLibRemove(); updateCounts(); }
    else if (a == sel) { std::set<QString> ks{k}; if (isMat) for (const auto& i : L.insts) if (i.material == k.mid(2)) ks.insert("i:" + i.id); vp_->matLibSelect(ks); }
    else if (a == inst) newInstance(k.mid(2));
    else if (a == dup) {
      if (isMat) { const toon::Material* s = L.mat(k.mid(2)); toon::Material c = *s; c.id = L.newId("m"); c.name = s->name + "_copy"; L.mats.push_back(c); picked_ = "m:" + c.id; }
      else { const toon::Instance* s = L.inst(k.mid(2)); toon::Instance c = *s; c.id = L.newId("i"); c.name = s->name + "_copy"; L.insts.push_back(c); picked_ = "i:" + c.id; }
      commit(); rebuild(); }
    else if (a == del) {
      std::set<QString> ks{k}; if (isMat) for (const auto& i : L.insts) if (i.material == k.mid(2)) ks.insert("i:" + i.id);
      const auto C = vp_->matLibCounts(); int worn = 0; for (const QString& x : ks) worn += C.count(x) ? C.at(x) : 0;
      if (worn && QMessageBox::question(this, tr("Delete"), tr("%1 polygon(s) wear it — they go back to their plain look. Delete %2?").arg(worn).arg(name)) != QMessageBox::Yes) return;
      vp_->matLibForget(ks);
      if (isMat) { const QString id = k.mid(2); L.mats.erase(std::remove_if(L.mats.begin(), L.mats.end(), [&](const toon::Material& x) { return x.id == id; }), L.mats.end());
        L.insts.erase(std::remove_if(L.insts.begin(), L.insts.end(), [&](const toon::Instance& x) { return x.material == id; }), L.insts.end()); }
      else { const QString id = k.mid(2); L.insts.erase(std::remove_if(L.insts.begin(), L.insts.end(), [&](const toon::Instance& x) { return x.id == id; }), L.insts.end()); }
      picked_.clear(); commit(); rebuild(); }
  }

  // ---------- the middle: the settings
  void buildSettings() {
    // (30.11 rec: "a reset scrolls the whole list back to the top" — the same material built again keeps where the list was)
    const int keepScroll = picked_ == builtFor_ && setScroll_ ? setScroll_->verticalScrollBar()->value() : 0; builtFor_ = picked_;
    presetTiles_.clear(); secs_.clear();
    auto& L = lib(); toon::Material* M = picked_.startsWith("m:") ? L.mat(picked_.mid(2)) : nullptr; toon::Instance* I = picked_.startsWith("i:") ? L.inst(picked_.mid(2)) : nullptr;
    auto* w = new QWidget; auto* form = new QVBoxLayout(w); form->setContentsMargins(4, 4, 8, 4); form->setSpacing(3);
    if (!M && !I) { title_->setText(tr("No material picked")); setScroll_->setWidget(w); return; }
    const toon::Material* base = I ? L.mat(I->material) : M;
    const QJsonObject eff = L.paramsOfKey(picked_); const QString shader = toon::shaderOf(eff);
    title_->setText(I ? tr("%1 — an instance of %2").arg(I->name, base ? base->name : QString()) : tr("%1 — %2").arg(M->name, shader == "toon" ? tr("Toon shader") : [&] { const QString pk = eff.value("preset").toString(); for (const auto& pr : toon::presets()) if (pk == pr.key && pk != "standard" && QString(pr.shader) == "standard") return tr("Library · %1").arg(QObject::tr(pr.label)); return tr("Standard"); }()));
    // (the top: a material's shader as dice — the presets with its own colour; an instance's material to be made from)
    auto* gal = new QWidget; auto* gl = new QHBoxLayout(gal); gl->setContentsMargins(0, 0, 0, 0); gl->setSpacing(2);
    auto* galScroll = new QScrollArea; galScroll->setWidgetResizable(true); galScroll->setFixedHeight(kDie + 44); galScroll->setFrameShape(QFrame::NoFrame);
    galScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded); galScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget* presetRow = nullptr;
    if (M) {
      // (three shaders: Standard; a material of the library — clay, gold, silver… — one of them picked under it; Toon — its presets under it)
      static const QStringList LIB = {"clay", "gold", "silver", "copper", "plastic", "rubber"}, TOON = {"toon", "toonCel", "toonHair", "toonFace", "toonFull"};
      auto labelOf = [](const QString& k) { for (const auto& p : toon::presets()) if (k == p.key) return QObject::tr(p.label); return k; };
      const QString cur = eff.value("preset").toString();
      const QString cat = shader == "toon" ? "toon" : LIB.contains(cur) ? "library" : "standard";
      const QString libKey = LIB.contains(cur) ? cur : M->params.value("libPreset").toString("clay"), toonKey = TOON.contains(cur) ? cur : QString("toon");
      auto apply = [this, M](const QString& key) { M->params = toon::applyPreset(M->params, key); if (LIB.contains(key)) M->params["libPreset"] = key; commit(); dies_.clear(); QTimer::singleShot(0, this, [this] { buildSettings(); refreshDies(); }); };
      struct Cat { QString cat, label, key, tip; };
      const Cat cats[3] = {{"standard", tr("Standard"), "standard", tr("Standard: lit as the viewport lights the model — its colour, map, roughness, metal, specular")},
                           {"library", tr("Library"), libKey, tr("A material of the library: clay, gold, silver, copper, plastic, rubber — picked under it (now: %1)").arg(labelOf(libKey))},
                           {"toon", tr("Toon"), toonKey, tr("The toon shader: each block on or off; its presets under it (now: %1)").arg(labelOf(toonKey))}};
      for (const Cat& c : cats) {
        auto* t = new Tile(Tile::Preset, c.key); t->name = c.label; t->die = dieOf(toon::merged(toon::applyPreset(eff, c.key), {})); t->picked = cat == c.cat; t->setToolTip(c.tip);
        t->click = [apply, key = c.key] { apply(key); }; presetTiles_.push_back(t); gl->addWidget(t); }
      if (cat != "standard") {
        presetRow = new QWidget; auto* pl = new QHBoxLayout(presetRow); pl->setContentsMargins(0, 0, 0, 0); pl->setSpacing(2);
        for (const QString& k : cat == "library" ? LIB : TOON) {
          auto* t = new Tile(Tile::Preset, k, 52); t->name = labelOf(k); t->die = dieOf(toon::merged(toon::applyPreset(eff, k), {})); t->picked = cur == k;
          t->setToolTip(cat == "library" ? tr("%1: the library's material").arg(labelOf(k)) : tr("%1: the toon shader with these blocks on").arg(labelOf(k)));
          t->click = [apply, k] { apply(k); }; presetTiles_.push_back(t); pl->addWidget(t); }
        pl->addStretch(1); }
    } else {
      for (const auto& m : L.mats) {
        auto* t = new Tile(Tile::Preset, "m:" + m.id); t->name = m.name; t->die = dieOfKey("m:" + m.id); t->picked = m.id == I->material;
        t->setToolTip(tr("Make the instance of %1 (its own values kept)").arg(m.name));
        t->click = [this, I, id = m.id] { I->material = id; commit(); dies_.clear(); rebuild(); };
        gl->addWidget(t); }
    }
    gl->addStretch(1); galScroll->setWidget(gal);
    auto* gh = new QLabel(M ? tr("Shader") : tr("Made from")); gh->setStyleSheet("font-weight:600;color:#bbb"); form->addWidget(gh); form->addWidget(galScroll);
    if (presetRow) form->addWidget(presetRow);
    // (the blocks)
    QString lastGroup;                                            // (the blocks under their groups — as the Paint room's map list: Relief, Shadows, Highlights…)
    for (const auto& mod : toon::modules()) {
      if (!toon::moduleFor(mod.key, shader)) continue;
      if (const QString g = QObject::tr(mod.group); g != lastGroup) { lastGroup = g;
        if (g != QObject::tr(mod.name)) { auto* gl2 = new QLabel(g.toUpper()); gl2->setStyleSheet("color:#8a8f9c;font-size:10px;font-weight:700;letter-spacing:1px;padding:8px 0 1px 2px"); form->addWidget(gl2); } }
      const char* onKey = toon::moduleOnKey(mod.key); const bool hasOn = *onKey && shader == "toon";
      const bool on = !hasOn || toon::flag(eff, onKey);
      auto* box = new QFrame; box->setObjectName("blk"); box->setStyleSheet("#blk{border:none;background:transparent}");   // (a block: the section's bar — the theme's — its rows under it)
      auto* bv = new QVBoxLayout(box); bv->setContentsMargins(0, 2, 0, 6); bv->setSpacing(3);
      auto* headW = new QWidget; headW->setObjectName("hhSectionBar"); headW->setAttribute(Qt::WA_StyledBackground); auto* head = new QHBoxLayout(headW); head->setSpacing(6); head->setContentsMargins(4, 3, 6, 3);
      if (hasOn) { auto* cb = new QCheckBox; cb->setChecked(on); cb->setToolTip(tr("This block on / off")); head->addWidget(cb);
        connect(cb, &QCheckBox::toggled, this, [this, M, I, k = QString::fromLatin1(onKey)](bool v) { setValue(M, I, k, v); QTimer::singleShot(0, this, [this] { buildSettings(); }); }); }
      auto* ar = new QToolButton; ar->setAutoRaise(true); ar->setFocusPolicy(Qt::NoFocus); ar->setToolTip(tr("Fold / unfold the block")); head->insertWidget(0, ar);
      ar->setStyleSheet("QToolButton{border:none;background:transparent;color:#9a9a9a;padding:0 2px} QToolButton:hover{color:#fff}"); ar->setFixedWidth(16);
      const QString mkey = QString::fromLatin1(mod.key);
      connect(ar, &QToolButton::clicked, this, [this, mkey] { if (find_ && !find_->text().isEmpty()) return; if (!folded().remove(mkey)) folded().insert(mkey); saveFolded(); applyFold(); });
      auto* hl = new QLabel(QObject::tr(mod.name)); hl->setToolTip(QObject::tr(mod.tip)); QFont hf = hl->font(); hf.setBold(true); hl->setFont(hf); if (!on) hl->setStyleSheet("color:#888"); head->addWidget(hl);
      secs_.push_back({mkey, QObject::tr(mod.name), box, ar, hl, {}});
      if (hasOn && I && I->over.contains(onKey)) head->addWidget(resetBtn(I, onKey));
      head->addStretch(1);
      bv->addWidget(headW);
      if (on) for (const auto& d : toon::params()) { if (qstrcmp(d.module, mod.key) || !qstrcmp(d.key, onKey)) continue; QWidget* rw = row(d, eff, M, I); bv->addWidget(rw);
        secs_.back().rows.push_back({rw, QObject::tr(d.label) + ' ' + QString::fromLatin1(d.key) + ' ' + QObject::tr(d.tip)}); }
      form->addWidget(box); }
    form->addStretch(1); setScroll_->setWidget(w); applyFold();
    if (keepScroll > 0) QTimer::singleShot(0, this, [this, keepScroll] { if (setScroll_) setScroll_->verticalScrollBar()->setValue(keepScroll); });
  }
  void setValue(toon::Material* M, toon::Instance* I, const QString& key, const QJsonValue& v) { if (I) I->over[key] = v; else if (M) M->params[key] = v; paramsChanged(); }
  QToolButton* resetBtn(toon::Instance* I, const QString& key) {
    auto* rs = new QToolButton; rs->setText(QString::fromUtf8("↺")); rs->setToolTip(tr("Back to the material's value")); rs->setFocusPolicy(Qt::NoFocus);
    connect(rs, &QToolButton::clicked, this, [this, I, key] { I->over.remove(key); paramsChanged(); QTimer::singleShot(0, this, [this] { buildSettings(); }); }); return rs; }
  QWidget* row(const toon::ParamDef& d, const QJsonObject& eff, toon::Material* M, toon::Instance* I) {
    auto* rowW = new QWidget; auto* row = new QHBoxLayout(rowW); row->setContentsMargins(0, 0, 0, 0); row->setSpacing(6);
    auto* lab = new QLabel(QObject::tr(d.label)); lab->setFixedWidth(104); if (*d.tip) lab->setToolTip(QObject::tr(d.tip));
    const bool own = I && I->over.contains(d.key); if (own) { QFont f = lab->font(); f.setBold(true); lab->setFont(f); }
    row->addWidget(lab);
    const QString key = QString::fromLatin1(d.key);
    // (↺ at every value: an instance's — back to the material's; a material's — back to the default. 30.11 rec: it came only when the
    //  window was built again, so a value just moved had none — "no button to go back to the default". Seen as soon as the value changes)
    const QJsonObject D = toon::defaults(); const QJsonValue dv = D.value(key);
    QToolButton* rs = nullptr;
    if (I || (M && d.kind != 's' && D.contains(key))) {
      rs = new QToolButton; rs->setText(QString::fromUtf8("↺")); rs->setAutoRaise(true); rs->setFocusPolicy(Qt::NoFocus);
      QSizePolicy sp = rs->sizePolicy(); sp.setRetainSizeWhenHidden(true); rs->setSizePolicy(sp);
      rs->setToolTip(I ? tr("Back to the material's value") : tr("Back to the default value"));
      connect(rs, &QToolButton::clicked, this, [this, M, I, key, dv] { if (I) I->over.remove(key); else if (M) M->params[key] = dv; paramsChanged(); QTimer::singleShot(0, this, [this] { buildSettings(); }); }); }
    auto changed = [M, I, key, dv] { return I ? I->over.contains(key) : (M && M->params.contains(key) && M->params.value(key) != dv); };
    auto set = [this, M, I, key, rs, lab, changed](const QJsonValue& v) { setValue(M, I, key, v); if (rs) rs->setVisible(changed());
      if (I) { QFont f = lab->font(); f.setBold(true); lab->setFont(f); } };
    if (d.kind == 'f') {
      auto* sl = new QSlider(Qt::Horizontal); sl->setRange(0, 1000); auto* sp = new QDoubleSpinBox; sp->setRange(d.lo, d.hi); sp->setDecimals(3); sp->setSingleStep((d.hi - d.lo) / 100); sp->setFixedWidth(76);
      const double val = toon::num(eff, d.key); sp->setValue(val); sl->setValue(int((val - d.lo) / (d.hi - d.lo) * 1000)); const double lo = d.lo, hi = d.hi;
      connect(sl, &QSlider::valueChanged, sp, [sp, lo, hi](int x) { sp->setValue(lo + (hi - lo) * x / 1000.0); });
      connect(sp, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [sl, set, lo, hi](double x) { QSignalBlocker b(sl); sl->setValue(int((x - lo) / (hi - lo) * 1000)); set(x); });
      row->addWidget(sl, 1); row->addWidget(sp);
    } else if (d.kind == 'b') { auto* cb = new QCheckBox; cb->setChecked(toon::flag(eff, d.key)); connect(cb, &QCheckBox::toggled, this, [set](bool on) { set(on); }); row->addWidget(cb); row->addStretch(1);
    } else if (d.kind == 'e') { auto* cb = new QComboBox; for (const QString& o : toon::enumOpts(d.key)) cb->addItem(tr(o.toUtf8().constData())); cb->setCurrentIndex(int(toon::num(eff, d.key) + 0.5));
      connect(cb, qOverload<int>(&QComboBox::activated), this, [set](int i) { set(double(i)); }); row->addWidget(cb, 1);
    } else if (d.kind == 's') { auto* ts = new TexSlot(toon::str(eff, d.key)); ts->set = [set](const QString& r) { set(r); }; ts->libMenu = [this](QWidget* p) { return libraryMenu(p); }; row->addWidget(ts, 1);
    } else {
      auto* cb = new QPushButton; cb->setFixedSize(60, 20); const QColor c0 = toon::col(eff, d.key); cb->setStyleSheet(QString("background:%1;border:1px solid #555").arg(c0.name()));
      // (30.11: seen on the model while it is picked — live; Cancel puts the colour back)
      connect(cb, &QPushButton::clicked, this, [this, cb, set, c0] { QColorDialog dlg(c0, this); dlg.setWindowTitle(tr("Colour"));
        connect(&dlg, &QColorDialog::currentColorChanged, this, [cb, set](const QColor& c) { if (!c.isValid()) return; cb->setStyleSheet(QString("background:%1;border:1px solid #555").arg(c.name())); set(c.name()); });
        const bool ok = dlg.exec() == QDialog::Accepted; const QColor c = ok ? dlg.selectedColor() : c0; cb->setStyleSheet(QString("background:%1;border:1px solid #555").arg(c.name())); set(c.name()); });
      row->addWidget(cb); row->addStretch(1); }
    if (rs) { row->addWidget(rs); rs->setVisible(changed()); }
    return rowW;
  }
  // the library's textures as a menu (a map slot's ▦)
  QMenu* libraryMenu(QWidget* parent) {
    auto* m = new QMenu(parent); const auto items = textures();
    if (items.empty()) { m->addAction(tr("The library is empty"))->setEnabled(false); return m; }
    for (const auto& [ref, label, smart] : items) { QAction* a = m->addAction(label); a->setData(ref); const QImage img = pictureOf(ref); if (!img.isNull()) a->setIcon(smart ? smartIcon(img) : QIcon(QPixmap::fromImage(matpreview::small(img, 32)))); }
    return m;
  }
  // ---------- the right: the texture library — the SmartTextures, then the pictures the materials use and the ones added
  std::vector<std::tuple<QString, QString, bool>> textures() {
    std::vector<std::tuple<QString, QString, bool>> out; auto* hub = ToonHub::get();
    if (hub->smartTextures) for (const auto& [ref, label] : hub->smartTextures()) out.push_back({ref, label, true});
    std::set<QString> seen;
    auto add = [&](const QString& r) { if (r.isEmpty() || toon::smartRef(r) || !seen.insert(r).second) return; out.push_back({r, QFileInfo(r).fileName(), false}); };
    for (const auto& m : lib().mats) for (int s = 0; s < toon::SlotCount; s++) add(toon::str(m.params, toon::slotFileKey(s)));
    for (const auto& m : lib().mats) add(toon::str(m.params, "mapOpacity")); for (const auto& i : lib().insts) add(toon::str(i.over, "mapOpacity"));
    for (const auto& i : lib().insts) for (int s = 0; s < toon::SlotCount; s++) add(toon::str(i.over, toon::slotFileKey(s)));
    for (const QString& f : lib().textures) add(f);
    return out;
  }
  void buildTextures() {
    tex_->clear();
    for (const auto& [ref, label, smart] : textures()) { const QImage img = pictureOf(ref);
      auto* it = new QListWidgetItem(smart ? smartIcon(img) : tileIcon(img), label);
      it->setData(Qt::UserRole, ref); it->setToolTip(smart ? tr("SmartTexture — the Paint room's layers composed; it follows the painting. Drag it onto a map slot") : tr("%1 — drag it onto a map slot").arg(ref)); tex_->addItem(it); }
  }
};

QPointer<LibWin>& theWin() { static QPointer<LibWin> w; return w; }

}  // namespace

QWidget* materialLibrary(Scene* sc, Viewport* vp, std::function<void()> libChanged, QWidget* parent) {
  auto& w = theWin(); if (!w) w = new LibWin(sc, vp, std::move(libChanged), parent);
  auto* hub = ToonHub::get(); if (hub->refreshSmartStale) hub->refreshSmartStale(); else if (hub->refreshSmart) hub->refreshSmart();   // (only what was painted since: 2.7 s on every opening before, 29.11)
  w->rebuild(); w->show(); w->raise(); w->activateWindow(); return w;
}
bool materialLibraryShot(const QString& png) { auto& w = theWin(); if (!w) return false; QApplication::processEvents(); return w->grab().save(png); }
bool materialLibraryRename() {
  auto& w = theWin(); if (!w || !w->isVisible()) return false;
  const bool front = QApplication::activeWindow() == w.data(), under = w->frameGeometry().contains(QCursor::pos());
  if (!front && !under) return false; w->renamePicked(); return true;
}
void materialLibraryPick(const QString& key) { auto& w = theWin(); if (w && !key.isEmpty()) w->pickKey(key); }
bool materialLibraryClickTile(const QString& name) {
  auto& w = theWin(); if (!w) return false;
  for (QWidget* c : w->findChildren<QWidget*>()) if (auto* t = dynamic_cast<Tile*>(c); t && t->isVisible() && t->name == name) {
    const QPointF p(t->width() / 2.0, t->height() / 2.0);
    QMouseEvent pr(QEvent::MouseButtonPress, p, t->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent(t, &pr);
    QMouseEvent rl(QEvent::MouseButtonRelease, p, t->mapToGlobal(p), Qt::LeftButton, Qt::NoButton, Qt::NoModifier); if (QPointer<QWidget> alive = t; alive) QApplication::sendEvent(t, &rl);
    QApplication::processEvents(); return true; }
  return false;
}
bool materialLibraryGrab(const QString& png, const QString& pick) {
  auto& w = theWin(); if (!w) return false; if (!pick.isEmpty()) w->pickKey(pick);
  QApplication::processEvents(); return w->grab().save(png);
}

MatLibButton::MatLibButton(int px, QWidget* parent) : QPushButton(parent) {
  setProperty("tool", true); setFixedSize(36, 36); setFocusPolicy(Qt::NoFocus); setObjectName("matLibButton");
  QJsonObject gold = toon::merged(toon::applyPreset(toon::defaults(), "gold"), {});
  setIcon(QIcon(QPixmap::fromImage(matpreview::dice(gold, px * 2)))); setIconSize(QSize(px, px));
  setToolTip(tr("Material Library: the project's materials and their instances — put on polygons or objects; Standard, clay, metals, Toon; the textures, the SmartTextures painted in the Paint room"));
  connect(this, &QPushButton::clicked, this, [] { auto* hub = ToonHub::get(); if (hub->openMenu) hub->openMenu(); });
}

}  // namespace hm
