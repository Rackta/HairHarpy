// (07.12) The translation under the pointer: the interface stays in English, and a key (F1, its own in the hotkey manager)
// shows what is under the pointer — a button, a menu item, a label, a list row, its tip — in the language picked in
// ⚙ Interface ▾. Off by default: turning it on warns that it needs the internet. What the program has a ready translation of
// (a built-in or a volunteer's .ts) is shown from it, the rest is asked of Google Translate — that text alone, only at the key
// press — and kept on disk, so the same text is never asked twice.
#pragma once
#include <QPoint>
#include <QString>
#include <vector>

class QWidget;

namespace hm::hovertr {

struct Lang {
  QString code;    // Google's code (zh-CN, ja, iw…)
  QString ts;      // the program's own translation file's code (zh_CN, ja, he…)
  QString own;     // its name in itself
  QString en;      // its English name
  QString also;    // other names it is searched by (nihongo, hangul, tagalog…)
  bool asia = false;
};
const std::vector<Lang>& languages();      // Asia first (the program's main audience), then the rest
const Lang* find(const QString& code);

bool enabled();                            // (off by default)
// where text with no ready translation goes (07.12): none (the built-in translation only, no internet), google (free,
// the default), deepl / claude (the user's own key, kept encrypted for this Windows user)
QString service();
void setService(const QString& id);
QString serviceName(const QString& id);
QString language();                        // the chosen one's code ("" — none chosen yet)
void setLanguage(const QString& code);

// the key and the plaque: an application-wide filter — made after the main window's own, so it sees the key first
void install(QWidget* mainWindow);
void trigger();                            // what is under the pointer translated now

// ⚙ Interface ▾: on / off (on — after the internet warning), the language (a list with a search), the key
QWidget* settingsRow(QWidget* parent);

// (checks) what is at a place on screen: the name and the tip found there, and their ready translation (no internet)
QString probe(const QPoint& global, const QString& code, QWidget* at = nullptr);
QString probeText(const QString& code, const QString& text);   // (checks) one text as F1 would show it, no internet
QString askNow(const QString& code, const QString& text);   // (checks) one text to the chosen service, waited for
// (checks) a picture of a part: plaque (translated at "at" into arg's language; arg "" — the "off" plaque), warn, row, picker (arg typed in its search),
// services (the service menu), key (arg: deepl / claude — its key window)
QString shot(const QString& what, const QString& path, const QPoint& at, const QString& arg);

}  // namespace hm::hovertr
