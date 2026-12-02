// Runtime translation from plain-text .po files (edit in Notepad, restart to apply).
// No lrelease / .qm needed: a QTranslator subclass parses gettext PO at startup.
#pragma once
#include <QString>
#include <QTranslator>
#include <QVector>

namespace hm::ui {

// Language code from settings. "en" when unset, and also when no i18n/<code>.po exists
// beside the exe — a removed/renamed translation quietly falls back to English.
QString currentLanguage();

// Installs the translator for the current language into the application. Call once,
// before any window is constructed. Returns true if a translation was loaded.
bool installTranslator();

// Languages offered in the UI: English, plus one entry per i18n/<code>.po found beside
// the exe. A user adds a language by dropping a .po file into that folder (restart needed).
struct Language { QString code; QString name; };
const QVector<Language>& languages();
int languageCount();

// Path of the user-editable .po for a language (applicationDirPath()/i18n/<code>.po).
QString poPath(const QString& code);

}  // namespace hm::ui
