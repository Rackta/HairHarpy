// The program's own line icons (27.11, the interface brought to one look): drawn, not typed — every "＋", "✕", "⧉", "⤓", "↺", "▾",
// "📁" a button used to show as text becomes the same thin-lined picture, one stroke width and colour everywhere. A button whose text
// is such a sign (or starts with one and a space: "📁 File", "▾  Snapping") gets the icon in its place by itself — the panels keep
// writing their signs, the look is decided here.
#pragma once
#include <QIcon>
#include <QString>

class QApplication;

namespace hm::ui {

// an icon by name: add, close, trash, duplicate, import, export, folder, save, reset, refresh, more, chevronRight, chevronDown, foldAll,
// unfoldAll, texture, apply, select, up, down, rename, star, clock, gear, eye, lock, scissors, check, expand, swap, clear, hex, search, crown
QIcon lineIcon(const QString& name);
QString glyphIconName(const QString& glyph);    // (the icon a typed sign stands for; "" — none)
void installGlyphIcons(QApplication& app);      // (the buttons' signs turned into the icons as they are shown)

}  // namespace hm::ui
