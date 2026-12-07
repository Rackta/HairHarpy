// The interface language (GitHub #5): the program's strings go through tr(); a language's translation is
// translations/hairharpy_<code>.ts in the source (made by lupdate, translated in Qt Linguist), built into the exe as
// :/i18n/hairharpy_<code>.qm together with Qt's own (qtbase_<code>.qm: its standard dialogs). The choice is kept in the
// settings (ui/language) and read once, at the start: a change restarts the program (the project stays open).
// (05.12) A volunteer's own translation lives in Documents/HairHarpy Translations: hairharpy_<code>.ts, read as it is —
// no build, no Qt Linguist release step — or a .qm made from it. It is used instead of the built-in one of that language,
// and a language the program doesn't have yet is listed from it ("your translation").
#pragma once
#include <QHash>
#include <QString>
#include <vector>

class QCoreApplication;

namespace hm::lang {

struct Language {
  QString code, name;        // name: in its own language (as the menu shows it)
  QString by, link;          // who translated it, and where their nickname leads (none — English, the original)
  bool own = false;          // only in Documents/HairHarpy Translations: a volunteer's, not built in yet
};
std::vector<Language> all();               // English first, then the ones built in, then the volunteer's own
QString current();                         // the saved choice ("en" — none)
void setCurrent(const QString& code);
bool translated(const QString& code);      // its translation has anything in it yet (English: always)
void install(QCoreApplication& app);       // the saved language's translations — before any window is made

// (07.12) the program's English strings → their translation into a language (its volunteer's .ts, else the built-in .ts;
// none — empty): what the translation under the pointer (F1) looks up before it asks the internet
QHash<QString, QString> phrases(const QString& code);

QString userDir();                         // Documents/HairHarpy Translations
// a volunteer's file for a language: Documents/HairHarpy Translations/hairharpy_<code>.ts — every string of the program,
// the built-in translation of that language when there is one, else empty; an existing file is kept as it is.
// The path ("" — it could not be written); *made — it is new
QString makeFile(const QString& code, bool* made = nullptr);

}  // namespace hm::lang
