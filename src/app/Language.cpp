#include "app/Language.h"
#include "core/Plural.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSettings>
#include <QTranslator>
#include <QXmlStreamReader>

namespace hm::lang {

namespace {
// the languages built in (a new one: its .ts in translations/, its code in CMakeLists.txt's HM_LANGS, and a line here —
// its translator's nickname and link as they asked to be shown)
const std::vector<Language>& known() {
  static const std::vector<Language> L{
    {"en", "English", {}, {}},
    {"zh_CN", QString::fromUtf8("简体中文"), "mayloglog", "https://github.com/mayloglog"},   // (GitHub #5, PR #8)
  };
  return L;
}

QString userFile(const QString& code, const char* ext) { return QDir(userDir()).filePath(QString("hairharpy_%1.%2").arg(code, ext)); }

// a volunteer's .ts read as it is: every message with a translation in it — finished or not (Linguist marks a string done
// only when asked: a half-done file is shown as far as it goes); plural messages give their first form
class TsTranslator : public QTranslator {
public:
  bool read(const QString& path) {
    QFile f(path); if (!f.open(QIODevice::ReadOnly)) return false;
    QXmlStreamReader x(&f); QString ctx;
    while (!x.atEnd()) {
      x.readNext();
      if (!x.isStartElement()) continue;
      if (x.name() == u"name") ctx = x.readElementText();
      else if (x.name() == u"message") {
        QString src, cmt, tr; bool skip = false;
        while (!(x.isEndElement() && x.name() == u"message") && !x.atEnd()) {
          x.readNext();
          if (!x.isStartElement()) continue;
          if (x.name() == u"source") src = x.readElementText();
          else if (x.name() == u"comment") cmt = x.readElementText();
          else if (x.name() == u"translation") {
            const auto t = x.attributes().value("type"); skip = t == u"obsolete" || t == u"vanished";
            // (plain text — or numerus forms inside: the first one)
            QString text;
            while (!(x.isEndElement() && x.name() == u"translation") && !x.atEnd()) {
              x.readNext();
              if (x.isCharacters()) text += x.text();
              else if (x.isStartElement() && x.name() == u"numerusform") { if (text.trimmed().isEmpty()) text = x.readElementText(); else x.skipCurrentElement(); }
            }
            tr = text;
          }
        }
        if (skip || src.isEmpty() || tr.isEmpty()) continue;
        exact_.insert(ctx + QChar(0x1f) + src + QChar(0x1f) + cmt, tr);
        if (!any_.contains(src)) any_.insert(src, tr);
      }
    }
    return !x.hasError() && !exact_.isEmpty();
  }
  bool isEmpty() const override { return exact_.isEmpty(); }
  QString translate(const char* context, const char* sourceText, const char* disambiguation, int) const override {
    if (!sourceText || !*sourceText) return {};
    const QString src = QString::fromUtf8(sourceText);
    const auto e = exact_.find(QString::fromUtf8(context) + QChar(0x1f) + src + QChar(0x1f) + QString::fromUtf8(disambiguation ? disambiguation : ""));
    if (e != exact_.end()) return *e;
    const auto a = any_.find(src); return a != any_.end() ? *a : QString();   // (the same English in another context: its translation)
  }
  const QHash<QString, QString>& bySource() const { return any_; }   // (the English → its translation, whatever the context)
private:
  QHash<QString, QString> exact_, any_;
};

// the translation of a language: the volunteer's .ts (when it is newer than their .qm, or there is no .qm), their .qm, the built-in one
QTranslator* translatorFor(const QString& code, QObject* parent) {
  const QFileInfo ts(userFile(code, "ts")), qm(userFile(code, "qm"));
  if (ts.exists() && (!qm.exists() || ts.lastModified() >= qm.lastModified())) {
    auto* t = new TsTranslator; t->setParent(parent); if (t->read(ts.filePath())) return t; delete t; }
  auto* t = new QTranslator(parent);
  if ((qm.exists() && t->load(qm.filePath()) && !t->isEmpty()) || (t->load(QString(":/i18n/hairharpy_%1.qm").arg(code)) && !t->isEmpty())) return t;
  delete t; return nullptr;
}

QString nativeName(const QString& code) {
  QString n = QLocale(code).nativeLanguageName();
  if (n.isEmpty() || QLocale(code).language() == QLocale::C) return code;
  return n.left(1).toUpper() + n.mid(1);
}
}  // namespace

// (07.12) the English strings of the program and their translation into a language: the volunteer's .ts, else the built-in one
QHash<QString, QString> phrases(const QString& code) {
  if (code.isEmpty() || code == "en") return {};
  for (const QString& path : {userFile(code, "ts"), QString(":/i18n/src/hairharpy_%1.ts").arg(code)}) {
    if (!QFile::exists(path)) continue;
    TsTranslator t; if (t.read(path)) return t.bySource();
  }
  return {};
}

QString userDir() {   // (HM_TRANSLATIONS_DIR: another folder for one run — checks that must not touch the user's Documents)
  if (qEnvironmentVariableIsSet("HM_TRANSLATIONS_DIR")) return qEnvironmentVariable("HM_TRANSLATIONS_DIR");
  return QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)).filePath("HairHarpy Translations"); }

std::vector<Language> all() {
  std::vector<Language> out;
  for (const Language& l : known()) if (l.code == "en" || translated(l.code) || QFile::exists(QString(":/i18n/hairharpy_%1.qm").arg(l.code))) out.push_back(l);
  // (the volunteer's own: a language not built in, from its file in Documents/HairHarpy Translations)
  static const QRegularExpression re("^hairharpy_([A-Za-z]{2,3}(?:_[A-Za-z0-9]{2,4})?)\\.(ts|qm)$");
  for (const QString& f : QDir(userDir()).entryList({"hairharpy_*.ts", "hairharpy_*.qm"}, QDir::Files, QDir::Name)) {
    const auto m = re.match(f); if (!m.hasMatch()) continue; const QString code = m.captured(1);
    bool have = false; for (const Language& l : out) have = have || l.code == code;
    if (!have) out.push_back({code, nativeName(code), {}, {}, true});
  }
  return out;
}

QString current() {
  // (HM_LANG=<code>: that language for this run — checks, screenshots for translators)
  const QString c = qEnvironmentVariableIsSet("HM_LANG") ? qEnvironmentVariable("HM_LANG") : QSettings().value("ui/language", "en").toString();
  for (const Language& l : all()) if (l.code == c) return c;
  return "en";
}

void setCurrent(const QString& code) { QSettings().setValue("ui/language", code); }

bool translated(const QString& code) {
  if (code == "en") return true;
  QObject holder; return translatorFor(code, &holder) != nullptr;
}

void install(QCoreApplication& app) {
  const QString c = current(); if (c == "en") return;
  QTranslator* own = translatorFor(c, &app); if (!own) return;
  app.installTranslator(own);
  hm::g_plural = false;                                   // (the hand-made English plural endings off: see core/Plural.h)
  auto* qt = new QTranslator(&app);                       // (Qt's own: the standard dialogs' buttons — OK, Cancel, Open…)
  if (qt->load(QString(":/i18n/qtbase_%1.qm").arg(c)) || qt->load(QString(":/i18n/qtbase_%1.qm").arg(c.section('_', 0, 0)))) app.installTranslator(qt); else delete qt;
  // (the number format stays the program's own — QLocale untouched: fields read "0.5" in every language)
}

QString makeFile(const QString& code, bool* made) {
  if (made) *made = false;
  const QString path = userFile(code, "ts");
  if (QFile::exists(path)) return path;
  // (every string of the program: the .ts files built in carry them all — that language's own as it is, else one emptied)
  QString src = QString(":/i18n/src/hairharpy_%1.ts").arg(code); bool same = QFile::exists(src);
  if (!same) { const QStringList b = QDir(":/i18n/src").entryList({"hairharpy_*.ts"}, QDir::Files, QDir::Name); if (b.isEmpty()) return {}; src = ":/i18n/src/" + b.first(); }
  QFile in(src); if (!in.open(QIODevice::ReadOnly)) return {};
  QString t = QString::fromUtf8(in.readAll());
  if (!same) {
    static const QRegularExpression msg("<translation[^>]*?(/>|>.*?</translation>)", QRegularExpression::DotMatchesEverythingOption);
    t.replace(msg, "<translation type=\"unfinished\"></translation>");
    static const QRegularExpression lng("(<TS[^>]*\\blanguage=\")[^\"]*(\")");
    t.replace(lng, QString("\\1%1\\2").arg(code));
  }
  QDir().mkpath(userDir());
  QFile out(path); if (!out.open(QIODevice::WriteOnly)) return {};
  out.write(t.toUtf8()); out.close();
  if (made) *made = true;
  return path;
}

}  // namespace hm::lang
