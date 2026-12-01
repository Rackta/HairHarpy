// Runtime translation from plain-text .po files (edit in Notepad, restart to apply).
// No lrelease / .qm needed: a QTranslator subclass parses gettext PO at startup.
#pragma once
#include <QTranslator>

class QString;

namespace hm::ui {

// Returns the language code stored in settings ("en" or "zh_CN"), "en" by default.
QString currentLanguage();

// Installs the translator for the current language into the application. Call once,
// before any window is constructed. Returns true if a translation was loaded.
bool installTranslator();

// The list of languages offered in the UI: {code, native name}.
struct Language { const char* code; const char* name; };
const Language* languages();
int languageCount();

// Path of the user-editable .po for a language (applicationDirPath()/i18n/<code>.po).
QString poPath(const QString& code);

}  // namespace hm::ui
