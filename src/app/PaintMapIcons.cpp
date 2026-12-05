#include "app/PaintMapIcons.h"
#include "app/PaintSession.h"
#include <QColorDialog>
#include <QFrame>
#include <QPushButton>
#include <QGridLayout>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QToolButton>
#include <QWidgetAction>
#include <cmath>

namespace hm {
using namespace paint;

QPixmap paintMapIcon(Channel ch, int px, bool tile) {
  const qreal dpr = 2; QPixmap pm(int(px * dpr), int(px * dpr)); pm.setDevicePixelRatio(dpr); pm.fill(Qt::transparent);
  QPainter p(&pm); p.setRenderHint(QPainter::Antialiasing);
  const double s = px; const QRectF R(0, 0, s, s);
  if (tile) { p.setPen(Qt::NoPen); p.setBrush(QColor(0x2a, 0x2c, 0x31)); p.drawRoundedRect(R.adjusted(0.5, 0.5, -0.5, -0.5), s * 0.2, s * 0.2); }
  const double m = tile ? s * 0.18 : s * 0.06; const QRectF A = R.adjusted(m, m, -m, -m); const double w = A.width(), cx = A.center().x(), cy = A.center().y();
  const QPen line(QColor(220, 222, 228), std::max(1.0, s / 14), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
  switch (ch) {
    case Channel::Color: {                                       // (three dots: red, green, blue)
      const double r = w * 0.27; p.setPen(Qt::NoPen);
      p.setBrush(QColor(235, 80, 80, 230)); p.drawEllipse(QPointF(cx, A.top() + r), r, r);
      p.setBrush(QColor(90, 205, 110, 230)); p.drawEllipse(QPointF(A.left() + r, A.bottom() - r), r, r);
      p.setBrush(QColor(90, 140, 240, 230)); p.drawEllipse(QPointF(A.right() - r, A.bottom() - r), r, r); break; }
    case Channel::Opacity: {                                     // (a checker half covered)
      const double c = w / 4; for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) p.fillRect(QRectF(A.left() + x * c, A.top() + y * c, c, c), (x + y) % 2 ? QColor(190, 190, 195) : QColor(95, 95, 100));
      p.fillRect(QRectF(A.left(), A.top(), w / 2, w), QColor(230, 230, 235)); break; }
    case Channel::Height: case Channel::BakeMask: {             // (a bump; the bake mask — the bump in a dashed frame)
      QPainterPath b; b.moveTo(A.left(), A.bottom() - w * 0.2); b.cubicTo(A.left() + w * 0.3, A.bottom() - w * 0.2, cx - w * 0.15, A.top() + w * 0.1, cx, A.top() + w * 0.1);
      b.cubicTo(cx + w * 0.15, A.top() + w * 0.1, A.right() - w * 0.3, A.bottom() - w * 0.2, A.right(), A.bottom() - w * 0.2);
      QPainterPath f = b; f.lineTo(A.right(), A.bottom()); f.lineTo(A.left(), A.bottom()); f.closeSubpath();
      QLinearGradient g(A.topLeft(), A.bottomRight()); g.setColorAt(0, QColor(170, 190, 255)); g.setColorAt(1, QColor(70, 80, 130)); p.setPen(Qt::NoPen); p.setBrush(g); p.drawPath(f);
      p.setPen(line); p.setBrush(Qt::NoBrush); p.drawPath(b);
      if (ch == Channel::BakeMask) { QPen d = line; d.setStyle(Qt::DashLine); d.setColor(QColor(255, 200, 90)); p.setPen(d); p.drawRect(A.adjusted(-m * 0.4, -m * 0.4, m * 0.4, m * 0.4)); } break; }
    case Channel::Shade: {                                       // (a ball, its dark side violet)
      p.setPen(Qt::NoPen); p.setBrush(QColor(235, 225, 215)); p.drawEllipse(A);
      QPainterPath h; h.addEllipse(A); QPainterPath cut; cut.addEllipse(A.translated(-w * 0.32, -w * 0.12)); p.setBrush(QColor(125, 112, 184)); p.drawPath(h.subtracted(cut)); break; }
    case Channel::ShadowMask: {                                  // (a ball split: lit / dark, the line between them)
      p.setPen(Qt::NoPen); p.setBrush(QColor(230, 230, 232)); p.drawEllipse(A);
      p.setBrush(QColor(60, 60, 66)); p.drawPie(A, 90 * 16 + 300, -180 * 16); p.setPen(line); p.setBrush(Qt::NoBrush); p.drawEllipse(A); break; }
    case Channel::MatId: {                                       // (four zones)
      const double c = w / 2 - 0.5; p.setPen(Qt::NoPen);
      p.setBrush(QColor(230, 70, 70)); p.drawRoundedRect(QRectF(A.left(), A.top(), c, c), 1.5, 1.5); p.setBrush(QColor(80, 200, 100)); p.drawRoundedRect(QRectF(A.right() - c, A.top(), c, c), 1.5, 1.5);
      p.setBrush(QColor(80, 130, 235)); p.drawRoundedRect(QRectF(A.left(), A.bottom() - c, c, c), 1.5, 1.5); p.setBrush(QColor(150, 150, 155)); p.drawRoundedRect(QRectF(A.right() - c, A.bottom() - c, c, c), 1.5, 1.5); break; }
    case Channel::Specular: {                                    // (a four-pointed star)
      QPainterPath st; const double r1 = w * 0.5, r2 = w * 0.13; for (int k = 0; k < 8; k++) { const double a = k * M_PI / 4 - M_PI / 2, r = k % 2 ? r2 : r1; const QPointF q(cx + std::cos(a) * r, cy + std::sin(a) * r); if (!k) st.moveTo(q); else st.lineTo(q); }
      st.closeSubpath(); p.setPen(Qt::NoPen); p.setBrush(QColor(255, 250, 225)); p.drawPath(st); break; }
    case Channel::Flow: {                                        // (three strands' arrows)
      p.setPen(line); for (int k = 0; k < 3; k++) { const double y = A.top() + w * (0.2 + 0.3 * k); QPainterPath a; a.moveTo(A.left(), y + w * 0.08); a.quadTo(cx, y - w * 0.1, A.right(), y); p.drawPath(a); } break; }
    case Channel::Rim: {                                         // (a dark ball with a lit edge)
      p.setPen(Qt::NoPen); p.setBrush(QColor(70, 72, 82)); p.drawEllipse(A); p.setPen(QPen(QColor(255, 240, 200), std::max(1.5, s / 8), Qt::SolidLine, Qt::RoundCap)); p.drawArc(A.adjusted(1, 1, -1, -1), -60 * 16, 130 * 16); break; }
    case Channel::Emission: {                                    // (a sun)
      p.setPen(QPen(QColor(255, 205, 90), std::max(1.0, s / 12), Qt::SolidLine, Qt::RoundCap)); for (int k = 0; k < 8; k++) { const double a = k * M_PI / 4; p.drawLine(QPointF(cx + std::cos(a) * w * 0.34, cy + std::sin(a) * w * 0.34), QPointF(cx + std::cos(a) * w * 0.5, cy + std::sin(a) * w * 0.5)); }
      p.setPen(Qt::NoPen); p.setBrush(QColor(255, 220, 120)); p.drawEllipse(QPointF(cx, cy), w * 0.24, w * 0.24); break; }
    case Channel::Outline: {                                     // (a shape in a thick dark line)
      p.setPen(QPen(QColor(20, 18, 24), std::max(2.0, s / 6))); p.setBrush(QColor(210, 200, 225)); p.drawEllipse(A.adjusted(w * 0.08, w * 0.08, -w * 0.08, -w * 0.08)); break; }
    case Channel::OverHair: {                                    // (an eye and a brow over strands)
      p.setPen(QPen(QColor(170, 150, 120), std::max(1.0, s / 14))); for (int k = 0; k < 3; k++) p.drawLine(QPointF(A.left() + w * (0.15 + 0.3 * k), A.top()), QPointF(A.left() + w * (0.05 + 0.3 * k), A.bottom()));
      p.setPen(QPen(QColor(240, 240, 245), std::max(1.2, s / 11), Qt::SolidLine, Qt::RoundCap)); QPainterPath e; e.moveTo(A.left(), cy + w * 0.1); e.quadTo(cx, cy - w * 0.25, A.right(), cy + w * 0.1); p.drawPath(e);
      p.setPen(Qt::NoPen); p.setBrush(QColor(90, 140, 240)); p.drawEllipse(QPointF(cx, cy + w * 0.12), w * 0.13, w * 0.13); break; }
    case Channel::Roughness: {                                   // (a rough line)
      p.setPen(line); QPainterPath z; z.moveTo(A.left(), cy); for (int k = 1; k <= 8; k++) z.lineTo(A.left() + w * k / 8, cy + (k % 2 ? -1 : 1) * w * (0.12 + 0.1 * ((k * 7) % 3))); p.drawPath(z); break; }
    case Channel::FaceSdf: {                                     // (a face half in shadow)
      p.setPen(Qt::NoPen); p.setBrush(QColor(245, 225, 205)); p.drawEllipse(A); QPainterPath half; half.moveTo(cx, A.top()); half.arcTo(A, 90, 180); half.closeSubpath();
      p.setBrush(QColor(95, 85, 120)); p.drawPath(half); break; }
    case Channel::Metallic: {                                    // (a shining metal ball)
      QRadialGradient g(QPointF(cx - w * 0.15, cy - w * 0.18), w * 0.6); g.setColorAt(0, QColor(255, 255, 255)); g.setColorAt(0.35, QColor(185, 190, 200)); g.setColorAt(1, QColor(70, 75, 85));
      p.setPen(Qt::NoPen); p.setBrush(g); p.drawEllipse(A); break; }
    case Channel::HeadBall: {                                    // (03.12: a head and a bun — the bun its own ball)
      p.setPen(Qt::NoPen); p.setBrush(QColor(200, 200, 210)); p.drawEllipse(QPointF(cx - w * 0.08, cy + w * 0.08), w * 0.36, w * 0.36);
      p.setBrush(QColor(60, 62, 72)); p.drawEllipse(QPointF(cx + w * 0.26, cy - w * 0.26), w * 0.2, w * 0.2); break; }
    case Channel::Glitter: {                                     // (sparkles: a big four-pointed star and small dots)
      auto star = [&](double x, double y, double r1) { QPainterPath st; const double r2 = r1 * 0.22; for (int k = 0; k < 8; k++) { const double a = k * M_PI / 4 - M_PI / 2, r = k % 2 ? r2 : r1; const QPointF q(x + std::cos(a) * r, y + std::sin(a) * r); if (!k) st.moveTo(q); else st.lineTo(q); } st.closeSubpath(); p.drawPath(st); };
      p.setPen(Qt::NoPen); p.setBrush(QColor(255, 246, 215)); star(cx - w * 0.12, cy - w * 0.1, w * 0.38); p.setBrush(QColor(215, 225, 255)); star(A.right() - w * 0.14, A.bottom() - w * 0.16, w * 0.17);
      p.setBrush(QColor(255, 235, 190)); p.drawEllipse(QPointF(A.right() - w * 0.12, A.top() + w * 0.14), w * 0.07, w * 0.07); p.drawEllipse(QPointF(A.left() + w * 0.12, A.bottom() - w * 0.1), w * 0.06, w * 0.06); break; }
    default: { p.setPen(line); p.drawRect(A); break; }
  }
  return pm;
}

namespace {
QString inkText(PaintSession* s, Channel c) {
  const MapInfo& mi = mapInfo(c); const auto f = s->inks.find(c); const PaintSession::MapInk k = f == s->inks.end() ? PaintSession::MapInk{} : f->second;
  if (c == Channel::Color || c == s->paletteMap()) return QObject::tr("the palette's colour");
  if (c == Channel::Height) return QObject::tr("depth %1 %").arg(int(std::lround(k.val * 100)));
  if (mi.gray) return QObject::tr("value %1 %").arg(int(std::lround(k.val * 100)));
  return k.col.name();
}
}  // namespace

// a map's ink: "only this one", its value / colour, the Normal's bump or partial bake — the right click on its switch
void inkMenu(PaintSession* s, Channel c, QWidget* anchor, const QPoint& global) {
      QMenu m; const MapInfo& mi = mapInfo(c);
      QAction* only = m.addAction(QObject::tr("Only %1").arg(c == Channel::Height ? QObject::tr("Normal") : QObject::tr(mi.name)));
      if (c == Channel::Height) { QAction* bu = m.addAction(QObject::tr("Normal: paint the bump")); bu->setCheckable(true); bu->setChecked(!s->normalBake);
        QAction* bk = m.addAction(QObject::tr("Normal: partial bake (where the high-poly's normals are taken)")); bk->setCheckable(true); bk->setChecked(s->normalBake);
        QObject::connect(bu, &QAction::triggered, s, [s] { s->normalBake = false; s->enterSolo(); emit s->brushChanged(); }); QObject::connect(bk, &QAction::triggered, s, [s] { s->normalBake = true; s->enterSolo(); emit s->brushChanged(); }); m.addSeparator(); }
      QObject::connect(only, &QAction::triggered, s, [s, c] { for (auto& [k, v] : s->inks) v.on = false; s->setInk(c, true); });
      if (c != Channel::Color) {
        if (c == Channel::Height || mi.gray) {                 // (a value: the relief's depth −100…100, a gray map's 0…100)
          auto* wa = new QWidgetAction(&m); auto* box = new QWidget; auto* bh = new QHBoxLayout(box); bh->setContentsMargins(10, 4, 10, 4);
          auto* lab = new QLabel; auto* sl = new QSlider(Qt::Horizontal); sl->setMinimumWidth(180);
          const bool rel = c == Channel::Height; sl->setRange(rel ? -100 : 0, 100); sl->setValue(int(std::lround(s->inks[c].val * 100)));
          auto show = [lab, rel](int v) { lab->setText(rel ? QObject::tr("Depth %1 %").arg(v) : QObject::tr("Value %1 %").arg(v)); }; show(sl->value());
          QObject::connect(sl, &QSlider::valueChanged, box, [s, c, show](int v) { s->inks[c].val = v / 100.f; show(v); s->saveInks(); emit s->brushChanged(); });
          bh->addWidget(lab); bh->addWidget(sl, 1); wa->setDefaultWidget(box); m.addAction(wa);
          if (!rel) { for (int v : {0, 25, 50, 75, 100}) QObject::connect(m.addAction(QObject::tr("%1 %").arg(v)), &QAction::triggered, s, [s, c, v] { s->inks[c].val = v / 100.f; s->saveInks(); emit s->brushChanged(); }); }
        } else {
          QObject::connect(m.addAction(QObject::tr("Colour… (%1)").arg(s->inks[c].col.name())), &QAction::triggered, s, [s, c, anchor] {
            const QColor col = QColorDialog::getColor(s->inks[c].col, anchor, QObject::tr("%1 — the brush's colour").arg(QObject::tr(mapInfo(c).name))); if (!col.isValid()) return;
            s->inks[c].col = col; s->saveInks(); emit s->brushChanged(); });
          if (c == Channel::MatId) for (const auto& [name, col] : std::vector<std::pair<const char*, QColor>>{{QT_TRANSLATE_NOOP("QObject", "Red zone"), QColor(255, 0, 0)}, {QT_TRANSLATE_NOOP("QObject", "Green zone"), QColor(0, 255, 0)}, {QT_TRANSLATE_NOOP("QObject", "Blue zone"), QColor(0, 0, 255)}, {QT_TRANSLATE_NOOP("QObject", "None (black)"), QColor(0, 0, 0)}})
            QObject::connect(m.addAction(QObject::tr(name)), &QAction::triggered, s, [s, c, col = col] { s->inks[c].col = col; s->saveInks(); emit s->brushChanged(); });
        } }
      m.exec(global);
}

// (30.11 — the author: "the list of maps double: the maps on the left, their icons and the boxes that turn the brush's modes on at the
//  right") the Map picker: a button with the map shown and the brush's maps on; its list — the groups as the toon shader's blocks, a row a
//  map: its name (a click — that map shown, its mode on by itself), its icon, its box (on / off — what the stroke writes besides; a right
//  click — its value)
QWidget* makeMapPicker(PaintSession* s) {
  auto* btn = new QToolButton; btn->setFocusPolicy(Qt::NoFocus); btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); btn->setMinimumWidth(190); btn->setObjectName("mapPicker");
  btn->setStyleSheet("QToolButton#mapPicker{text-align:left;padding:2px 18px 2px 6px;border:1px solid #3a3d44;border-radius:4px;background:#1f2126}QToolButton#mapPicker::menu-indicator{image:none}");
  auto keyOf = [](Channel c) { return c == Channel::Height ? QStringLiteral("normalBump") : QString::fromLatin1(mapInfo(c).key); };
  auto nameOf = [](Channel c) { return c == Channel::Height ? QObject::tr("Normal") : QObject::tr(mapInfo(c).name); };
  auto sync = [s, btn, nameOf] {
    const Channel v = s->modeChannel(); QString t = s->view.startsWith("bake:") ? QObject::tr("Baked: %1").arg(s->view.mid(5)) : nameOf(v);
    QStringList also; for (Channel c : s->brushMaps()) if (c != v && !(v == Channel::Height && c == Channel::BakeMask)) also << nameOf(c);
    btn->setText(t + (also.isEmpty() ? QString() : QString(" + %1").arg(also.join(", ")))); btn->setIcon(QIcon(paintMapIcon(v, 16)));
    btn->setToolTip(QObject::tr("The map shown — and the brush's maps: a click opens the list (a name — that map shown and painted; the box at the right — what the stroke writes besides; a right click on a box — its value)")); };
  QObject::connect(s, &PaintSession::viewChanged, btn, sync); QObject::connect(s, &PaintSession::brushChanged, btn, sync); sync();
  QObject::connect(btn, &QToolButton::clicked, btn, [s, btn, keyOf, nameOf] {
    auto* pop = new QFrame(btn, Qt::Popup); pop->setAttribute(Qt::WA_DeleteOnClose); pop->setObjectName("mapPop");
    pop->setStyleSheet("QFrame#mapPop{background:#1e2025;border:1px solid #3a3d44;border-radius:6px}QPushButton#mapRow{text-align:left;border:none;padding:3px 10px 3px 14px;color:#d8d9de;background:transparent}"
                       "QPushButton#mapRow:hover{background:#2c3038}QPushButton#mapRow[cur=\"true\"]{background:#2b3a55;color:#fff}QLabel#mapGrp{color:#8a8f9c;font-size:10px;font-weight:700;letter-spacing:1px;padding:6px 8px 1px 8px}");
    auto* g = new QGridLayout(pop); g->setContentsMargins(4, 4, 6, 6); g->setHorizontalSpacing(4); g->setVerticalSpacing(0); g->setColumnStretch(0, 1);
    int row = 0; QString grp; const Channel cur = s->modeChannel();
    for (const MapInfo& m : maps()) {
      if (m.ch == Channel::BakeMask) continue;                    // (inside the Normal mode)
      if (const QString gt = QObject::tr(m.group); !gt.isEmpty() && gt != grp) { grp = gt; auto* gl = new QLabel(gt.toUpper()); gl->setObjectName("mapGrp"); g->addWidget(gl, row++, 0, 1, 3); }
      auto* name = new QPushButton(nameOf(m.ch)); name->setObjectName("mapRow"); name->setFocusPolicy(Qt::NoFocus); name->setCursor(Qt::PointingHandCursor);
      name->setProperty("cur", !s->view.startsWith("bake:") && m.ch == cur); name->setToolTip(QObject::tr(m.about));
      QObject::connect(name, &QPushButton::clicked, pop, [s, pop, k = keyOf(m.ch)] { s->setView(k); pop->close(); });
      auto* ic = new QLabel; ic->setPixmap(paintMapIcon(m.ch, 16)); ic->setFixedSize(20, 20); ic->setAlignment(Qt::AlignCenter);
      g->addWidget(name, row, 0); g->addWidget(ic, row, 1);
      if (std::find(PaintSession::inkMaps().begin(), PaintSession::inkMaps().end(), m.ch) != PaintSession::inkMaps().end()) {
        auto* cb = new QCheckBox; cb->setFocusPolicy(Qt::NoFocus); const auto f = s->inks.find(m.ch); cb->setChecked(f != s->inks.end() && f->second.on); cb->setContextMenuPolicy(Qt::CustomContextMenu);
        cb->setToolTip(QObject::tr("%1: the brush writes it (%2) · right click — its value, only this one").arg(nameOf(m.ch), inkText(s, m.ch)));
        const Channel c = m.ch; QObject::connect(cb, &QCheckBox::toggled, pop, [s, c](bool on) { s->setInk(c, on); });
        QObject::connect(cb, &QWidget::customContextMenuRequested, pop, [s, c, cb](const QPoint& at) { inkMenu(s, c, cb, cb->mapToGlobal(at)); });
        g->addWidget(cb, row, 2); }
      else { auto* no = new QLabel; no->setFixedWidth(16); no->setToolTip(QObject::tr("Combed in its own mode")); g->addWidget(no, row, 2); }
      row++;
      // (01.12 — the author: "now Flow coordinates is needed, but there is no such mode": the hair highlight's coordinates and its shape are
      //  made, not painted — their windows opened from here, the model shown as they need)
      if (m.ch == Channel::Flow && s->openHairPanel) {
        const std::pair<QString, QString> extra[] = {{QObject::tr("Flow coordinates"), "flows"}, {QObject::tr("Highlight shape"), "shape"}};
        for (const auto& [label, key] : extra) {
          auto* b = new QPushButton(label + QString::fromUtf8("  …")); b->setObjectName("mapRow"); b->setFocusPolicy(Qt::NoFocus); b->setCursor(Qt::PointingHandCursor);
          b->setToolTip(key == "flows" ? QObject::tr("The hair flows — VNShader's flow coordinates: made by the strands' pieces, or drawn by hand, root → tip. Opens their window, the model shown with the flow grid")
                                       : QObject::tr("The highlight's shape painted in flow space — one picture repeated over every strip of every strand. Opens its window, the model shown without textures"));
          QObject::connect(b, &QPushButton::clicked, pop, [s, pop, k = key] { pop->close(); if (s->openHairPanel) s->openHairPanel(k); });
          auto* ic = new QLabel; ic->setPixmap(paintMapIcon(Channel::Flow, 16)); ic->setFixedSize(20, 20); ic->setAlignment(Qt::AlignCenter);
          g->addWidget(b, row, 0); g->addWidget(ic, row, 1); row++; } } }
    for (auto it = s->baked.begin(); it != s->baked.end(); ++it) { auto* name = new QPushButton(QObject::tr("Baked: %1").arg(it.key())); name->setObjectName("mapRow"); name->setFocusPolicy(Qt::NoFocus);
      name->setProperty("cur", s->view == "bake:" + it.key()); QObject::connect(name, &QPushButton::clicked, pop, [s, pop, k = "bake:" + it.key()] { s->setView(k); pop->close(); }); g->addWidget(name, row++, 0, 1, 3); }
    pop->adjustSize(); pop->move(btn->mapToGlobal(QPoint(0, btn->height() + 2))); pop->show(); });
  return btn;
}
}  // namespace hm
