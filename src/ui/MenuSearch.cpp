#include "ui/MenuSearch.h"
#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QTimer>
#include <QWidgetAction>

namespace hm::ui {

namespace {

const char* kSearch = "hmMenuSearch";

QString plain(const QAction* a) { QString t = a->text(); t.remove('&'); return t; }

// every word typed is found in the text (a part of a word is enough), any case
bool matches(const QString& text, const QStringList& words) {
  for (const QString& w : words) if (!text.contains(w, Qt::CaseInsensitive)) return false;
  return true;
}
bool actionMatches(QAction* a, const QStringList& words, int depth = 0) {
  if (matches(plain(a), words)) return true;
  if (QMenu* m = a->menu(); m && depth < 3) for (QAction* c : m->actions()) if (!c->isSeparator() && actionMatches(c, words, depth + 1)) return true;   // (a submenu: shown when something in it fits)
  return false;
}
// (an item: an ordinary action — or a widget one that says it is one, "hmMsItem": a row drawn by its owner, found by its text)
bool isItem(QAction* a) { return !a->isSeparator() && (!qobject_cast<QWidgetAction*>(a) || a->property("hmMsItem").toBool()); }
int plainCount(const QMenu* m) {
  int n = 0; for (QAction* a : m->actions()) if (isItem(a) && a->isVisible()) n++;
  return n;
}

void filter(QMenu* m, const QString& text) {
  const QStringList words = text.split(' ', Qt::SkipEmptyParts);
  const bool all = words.isEmpty();
  for (QAction* a : m->actions()) {
    if (a->property(kSearch).toBool()) continue;
    // (what the program itself hid stays hidden: its own visibility is kept aside the first time)
    if (!a->property("hmMsVis").isValid()) a->setProperty("hmMsVis", a->isVisible());
    const bool own = a->property("hmMsVis").toBool();
    if (all) { a->setVisible(own); continue; }
    a->setVisible(own && isItem(a) && actionMatches(a, words));
  }
  if (all) for (QAction* a : m->actions()) a->setProperty("hmMsVis", QVariant());   // (cleared: the menu may change before it opens again)
}

void attach(QMenu* m) {
  for (QAction* a : m->actions()) if (a->property(kSearch).toBool()) {   // (already there — a menu opened again: the line emptied)
    if (auto* wa = qobject_cast<QWidgetAction*>(a)) if (auto* le = qobject_cast<QLineEdit*>(wa->defaultWidget())) { QSignalBlocker b(le); le->clear(); filter(m, {}); QTimer::singleShot(0, le, [le] { le->setFocus(); }); }
    return; }
  auto* le = new QLineEdit; le->setPlaceholderText(QObject::tr("Search…")); le->setClearButtonEnabled(true);
  le->setStyleSheet("QLineEdit{margin:3px 4px;padding:2px 4px}");
  auto* wa = new QWidgetAction(m); wa->setDefaultWidget(le); wa->setProperty(kSearch, true);
  QAction* first = m->actions().isEmpty() ? nullptr : m->actions().first();
  m->insertAction(first, wa);
  if (first) { QAction* sep = new QAction(m); sep->setSeparator(true); sep->setProperty(kSearch, true); m->insertAction(first, sep); }
  QObject::connect(le, &QLineEdit::textChanged, m, [m](const QString& t) { filter(m, t); m->adjustSize(); });
  QObject::connect(le, &QLineEdit::returnPressed, m, [m] {          // (Enter: the first item left)
    for (QAction* a : m->actions()) if (!a->property(kSearch).toBool() && a->isVisible() && a->isEnabled() && !a->isSeparator() && !a->menu()) { m->close(); a->trigger(); return; } });
  QObject::connect(m, &QMenu::aboutToHide, le, [le] { QSignalBlocker b(le); le->clear(); });
  QObject::connect(m, &QMenu::aboutToHide, le, [m] { filter(m, {}); });   // (le as the context: a menu rebuilt each time it opens drops it with its line)
  QTimer::singleShot(0, le, [le] { le->setFocus(); });
}

}  // namespace

namespace {
void hook(QMenu* m) {
  if (m->property("hmMsHook").toBool()) return;
  m->setProperty("hmMsHook", true);
  QObject::connect(m, &QMenu::aboutToShow, m, [m] { if (plainCount(m) >= MenuSearch::MinItems) attach(m); });
}
}  // namespace

void MenuSearch::install() {
  static MenuSearch* s = nullptr; if (s) return; s = new MenuSearch(qApp); qApp->installEventFilter(s);
  for (QWidget* w : QApplication::allWidgets()) if (auto* m = qobject_cast<QMenu*>(w)) hook(m);   // (the menus made before it)
}

// (the line goes in when the menu is about to open — aboutToShow comes before QMenu lays its items out, so the menu is sized with it.
//  Hooked when the menu gets its first item — or is first polished / shown, for one made before this was installed: from its next
//  opening then)
bool MenuSearch::eventFilter(QObject* o, QEvent* e) {
  // (ActionAdded: as the menu is filled — long before it opens; aboutToShow comes before its first Polish)
  if (e->type() == QEvent::ActionAdded || e->type() == QEvent::Polish || e->type() == QEvent::Show) if (auto* m = qobject_cast<QMenu*>(o)) hook(m);
  return false;
}

}  // namespace hm::ui
