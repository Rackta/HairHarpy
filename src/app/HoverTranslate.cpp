#include "app/HoverTranslate.h"
#include "app/Language.h"
#include "app/PaintPanels.h"
#include "ui/Keymap.h"
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QPlainTextEdit>
#include <QTabBar>
#include <QTextBlock>
#include <QTextEdit>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QActionGroup>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

namespace hm::hovertr {

// ---- the languages: Asia first — the program's main audience (Japan, Korea, China, South-East Asia) — then the rest ----
const std::vector<Lang>& languages() {
  static const std::vector<Lang> L = [] {
    auto u = [](const char* s) { return QString::fromUtf8(s); };
    std::vector<Lang> v{
      {"ja", "ja", u("日本語"), "Japanese", u("nihongo nihon japan 日本"), true},
      {"ko", "ko", u("한국어"), "Korean", u("hangugeo hanguk hangul korea 韓国語 조선말"), true},
      {"zh-CN", "zh_CN", u("简体中文"), "Chinese (Simplified)", u("zhongwen putonghua mandarin china 中文 汉语 中国"), true},
      {"zh-TW", "zh_TW", u("繁體中文"), "Chinese (Traditional)", u("zhongwen taiwan hong kong 中文 國語 台灣 香港"), true},
      {"vi", "vi", u("Tiếng Việt"), "Vietnamese", u("tieng viet vietnam"), true},
      {"th", "th", u("ไทย"), "Thai", u("thai thailand phasa"), true},
      {"id", "id", u("Bahasa Indonesia"), "Indonesian", u("bahasa indonesia"), true},
      {"ms", "ms", u("Bahasa Melayu"), "Malay", u("bahasa melayu malaysia"), true},
      {"tl", "fil", u("Filipino"), "Filipino", u("tagalog pilipino philippines"), true},
      {"hi", "hi", u("हिन्दी"), "Hindi", u("hindi india"), true},
      {"bn", "bn", u("বাংলা"), "Bengali", u("bangla bangladesh"), true},
      {"ta", "ta", u("தமிழ்"), "Tamil", u("tamil"), true},
      {"te", "te", u("తెలుగు"), "Telugu", u("telugu"), true},
      {"mr", "mr", u("मराठी"), "Marathi", u("marathi"), true},
      {"gu", "gu", u("ગુજરાતી"), "Gujarati", u("gujarati"), true},
      {"kn", "kn", u("ಕನ್ನಡ"), "Kannada", u("kannada"), true},
      {"ml", "ml", u("മലയാളം"), "Malayalam", u("malayalam"), true},
      {"pa", "pa", u("ਪੰਜਾਬੀ"), "Punjabi", u("punjabi panjabi"), true},
      {"ur", "ur", u("اردو"), "Urdu", u("urdu pakistan"), true},
      {"ne", "ne", u("नेपाली"), "Nepali", u("nepali nepal"), true},
      {"si", "si", u("සිංහල"), "Sinhala", u("sinhala sinhalese sri lanka"), true},
      {"km", "km", u("ខ្មែរ"), "Khmer", u("khmer cambodia"), true},
      {"lo", "lo", u("ລາວ"), "Lao", u("lao laos"), true},
      {"my", "my", u("မြန်မာ"), "Burmese", u("burmese myanmar"), true},
      {"mn", "mn", u("Монгол"), "Mongolian", u("mongol mongolia"), true},
      {"kk", "kk", u("Қазақ тілі"), "Kazakh", u("kazakh qazaq kazakhstan"), true},
      {"ky", "ky", u("Кыргызча"), "Kyrgyz", u("kyrgyz kirghiz kyrgyzstan"), true},
      {"uz", "uz", u("Oʻzbekcha"), "Uzbek", u("uzbek ozbek uzbekistan"), true},
      {"tg", "tg", u("Тоҷикӣ"), "Tajik", u("tajik tojiki"), true},
      {"tk", "tk", u("Türkmençe"), "Turkmen", u("turkmen"), true},
      {"az", "az", u("Azərbaycanca"), "Azerbaijani", u("azeri azerbaijan"), true},
      {"ka", "ka", u("ქართული"), "Georgian", u("kartuli georgia"), true},
      {"hy", "hy", u("Հայերեն"), "Armenian", u("hayeren armenia"), true},
      {"tr", "tr", u("Türkçe"), "Turkish", u("turkce turkey"), true},
      {"ar", "ar", u("العربية"), "Arabic", u("arabi"), true},
      {"fa", "fa", u("فارسی"), "Persian", u("farsi iran"), true},
      {"iw", "he", u("עברית"), "Hebrew", u("ivrit israel"), true},
      {"ru", "ru", u("Русский"), "Russian", u("russkiy russia"), false},
      {"uk", "uk", u("Українська"), "Ukrainian", u("ukrainska ukraine"), false},
      {"be", "be", u("Беларуская"), "Belarusian", u("belarus"), false},
      {"es", "es", u("Español"), "Spanish", u("espanol castellano"), false},
      {"pt", "pt", u("Português"), "Portuguese", u("portugues brasil brazil"), false},
      {"fr", "fr", u("Français"), "French", u("francais"), false},
      {"de", "de", u("Deutsch"), "German", u("deutsch"), false},
      {"it", "it", u("Italiano"), "Italian", u("italiano"), false},
      {"pl", "pl", u("Polski"), "Polish", u("polski"), false},
      {"nl", "nl", u("Nederlands"), "Dutch", u("nederlands flemish"), false},
      {"sv", "sv", u("Svenska"), "Swedish", u("svenska"), false},
      {"no", "nb", u("Norsk"), "Norwegian", u("norsk bokmal"), false},
      {"da", "da", u("Dansk"), "Danish", u("dansk"), false},
      {"fi", "fi", u("Suomi"), "Finnish", u("suomi"), false},
      {"cs", "cs", u("Čeština"), "Czech", u("cestina"), false},
      {"sk", "sk", u("Slovenčina"), "Slovak", u("slovencina"), false},
      {"hu", "hu", u("Magyar"), "Hungarian", u("magyar"), false},
      {"ro", "ro", u("Română"), "Romanian", u("romana moldova"), false},
      {"bg", "bg", u("Български"), "Bulgarian", u("balgarski"), false},
      {"sr", "sr", u("Српски"), "Serbian", u("srpski"), false},
      {"hr", "hr", u("Hrvatski"), "Croatian", u("hrvatski"), false},
      {"bs", "bs", u("Bosanski"), "Bosnian", u("bosanski"), false},
      {"sl", "sl", u("Slovenščina"), "Slovenian", u("slovenscina"), false},
      {"mk", "mk", u("Македонски"), "Macedonian", u("makedonski"), false},
      {"sq", "sq", u("Shqip"), "Albanian", u("shqip"), false},
      {"el", "el", u("Ελληνικά"), "Greek", u("ellinika"), false},
      {"lt", "lt", u("Lietuvių"), "Lithuanian", u("lietuviu"), false},
      {"lv", "lv", u("Latviešu"), "Latvian", u("latviesu"), false},
      {"et", "et", u("Eesti"), "Estonian", u("eesti"), false},
      {"ca", "ca", u("Català"), "Catalan", u("catala"), false},
      {"eu", "eu", u("Euskara"), "Basque", u("euskara"), false},
      {"gl", "gl", u("Galego"), "Galician", u("galego"), false},
      {"ga", "ga", u("Gaeilge"), "Irish", u("gaeilge"), false},
      {"is", "is", u("Íslenska"), "Icelandic", u("islenska"), false},
      {"sw", "sw", u("Kiswahili"), "Swahili", u("swahili"), false},
      {"af", "af", u("Afrikaans"), "Afrikaans", u("afrikaans"), false},
      {"am", "am", u("አማርኛ"), "Amharic", u("amharic ethiopia"), false},
      {"ha", "ha", u("Hausa"), "Hausa", u("hausa"), false},
      {"yo", "yo", u("Yorùbá"), "Yoruba", u("yoruba"), false},
      {"zu", "zu", u("isiZulu"), "Zulu", u("zulu"), false},
      {"eo", "eo", u("Esperanto"), "Esperanto", u("esperanto"), false},
    };
    return v; }();
  return L;
}

const Lang* find(const QString& code) {
  for (const Lang& l : languages()) if (l.code == code) return &l;
  return nullptr;
}

namespace {
// the system's language as one of the list (an English system — none: the user picks)
QString systemGuess() {
  const QLocale sys = QLocale::system(); const QString name = sys.name(); QString c = name.section('_', 0, 0).toLower();
  if (c == "zh") c = (sys.territory() == QLocale::Taiwan || sys.territory() == QLocale::HongKong || sys.territory() == QLocale::Macau || sys.script() == QLocale::TraditionalChineseScript) ? "zh-TW" : "zh-CN";
  else if (c == "he") c = "iw"; else if (c == "nb" || c == "nn") c = "no"; else if (c == "fil") c = "tl";
  return c == "en" || !find(c) ? QString() : c;
}

QString keyLabel() { const QString k = ui::Keymap::get().key("hoverTranslate"); return k.isEmpty() ? QString() : ui::Keymap::label(k); }

// a ready translation of the language is in the program (built in) or in the volunteer's folder
bool hasReady(const Lang& l) {
  return QFile::exists(QString(":/i18n/src/hairharpy_%1.ts").arg(l.ts)) || QFile::exists(QString(":/mtr/%1.json").arg(l.ts))
      || QFile::exists(QDir(lang::userDir()).filePath(QString("hairharpy_%1.ts").arg(l.ts)));
}
QString readyBy(const Lang& l) {
  for (const auto& x : lang::all()) if (x.code == l.ts) return x.by.isEmpty() ? (x.own ? QObject::tr("your translation") : QString()) : x.by;
  return {};
}

QString stripAmp(QString s) { static const QRegularExpression re("&(?!&)"); s.remove(re); s.replace("&&", "&"); return s; }
QString plainOf(const QString& s) { return Qt::mightBeRichText(s) ? QTextDocumentFragment::fromHtml(s).toPlainText() : s; }
int latinLetters(const QString& s) { int n = 0; for (QChar c : s) if (c.unicode() < 128 && c.isLetter()) n++; return n; }

// ---- the ready translation: the English → the language's, the exact string first, then the ones with %1… in them ----
// the signs around a name — "💾 Save", "Bridge ▾": the program draws some of them as icons, the button's text is left without
QString bare(const QString& s) {
  int a = 0, b = int(s.size());
  while (a < b && !s[a].isLetterOrNumber()) a++;
  while (b > a && !s[b - 1].isLetterOrNumber() && s[b - 1] != ')' && s[b - 1] != '.' && s[b - 1] != QChar(0x2026)) b--;
  return s.mid(a, b - a);
}

struct Ready {
  QString code; QHash<QString, QString> exact, loose;   // (loose: both without the signs around them)
  struct Pat { QRegularExpression re; QString tr; QStringList args; int lit = 0; QList<bool> plural; };   // (plural: a %N stuck to a word — "mesh%2", the English "s" / "es")
  std::vector<Pat> pats;
};
void buildReady(Ready& r);
// a volunteer's / the program's .ts (a person's translation — goes first)
const Ready& readyFor(const QString& ts) {
  static std::map<QString, Ready> all;
  if (auto it = all.find(ts); it != all.end()) return it->second;
  Ready& r = all[ts]; r.code = ts; r.exact = lang::phrases(ts); buildReady(r); return r;
}
// (07.12) the program's own machine translation of its strings, made from the sources each release: :/mtr/<code>.json
const Ready& machineFor(const QString& ts) {
  static std::map<QString, Ready> all;
  if (auto it = all.find(ts); it != all.end()) return it->second;
  Ready& r = all[ts]; r.code = ts;
  QFile f(QString(":/mtr/%1.json").arg(ts));
  if (f.open(QIODevice::ReadOnly)) { const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto k = o.begin(); k != o.end(); ++k) if (const QString v = k.value().toString(); !v.isEmpty()) r.exact.insert(k.key(), v); }
  buildReady(r); return r;
}
void buildReady(Ready& r) {
  static const QRegularExpression arg("%L?(\\d|n)");
  for (auto it = r.exact.cbegin(); it != r.exact.cend(); ++it)
    if (const QString k = bare(it.key()); k.size() >= 2 && k.size() < it.key().size() && !r.loose.contains(k)) r.loose.insert(k, bare(it.value()));
  for (auto it = r.exact.cbegin(); it != r.exact.cend(); ++it) {
    const QString src = it.key().trimmed(); if (!src.contains('%')) continue;   // (the text under the pointer comes trimmed: " (%1 mesh%2 …)" too)
    auto m = arg.globalMatch(src); if (!m.hasNext()) continue;
    QString rx = "^"; int last = 0, lit = 0; QStringList args; QList<bool> plural;
    while (m.hasNext()) { const auto x = m.next(); const QString part = src.mid(last, x.capturedStart() - last); lit += latinLetters(part);
      // (a word's ending: "curve%2" — empty for one; or not an ending at all: "the file%1" — ": no access")
      const bool pl = x.capturedStart() > 0 && src[x.capturedStart() - 1].isLetter();
      rx += QRegularExpression::escape(part) + (pl ? "([a-z]{0,3}|[^\n]{1,80}?)" : "([^\n]{1,80}?)"); args << x.captured(1); plural << pl; last = x.capturedEnd(); }   // (a number, a name — one line, short: a whole paragraph never "fills" a %1)
    const QString tail = src.mid(last); lit += latinLetters(tail); rx += QRegularExpression::escape(tail) + "$";
    if (lit < 4) continue;   // ("%1 %2" — anything would match it)
    lit = lit * 1000 + int(src.size() - args.join("").size() - args.size());   // (on a tie the one with more of its own signs: "· %1 curve%2" before "%1 curve%2")
    r.pats.push_back({QRegularExpression(rx), it.value().trimmed(), args, lit, plural});
  }
  std::sort(r.pats.begin(), r.pats.end(), [](const Ready::Pat& a, const Ready::Pat& b) { return a.lit > b.lit; });   // (the most particular first)
}
QString lookup(const Ready& r, const QString& text) {
  if (text.trimmed().isEmpty()) return {};
  if (auto e = r.exact.find(text); e != r.exact.end()) return *e;
  if (auto e = r.exact.find(text.trimmed()); e != r.exact.end()) return *e;
  if (auto e = r.loose.find(bare(text)); e != r.loose.end()) return *e;
  for (const auto& p : r.pats) {
    const auto m = p.re.match(text.trimmed()); if (!m.hasMatch()) continue;
    QString out = p.tr;
    for (int i = 0; i < p.args.size(); i++) {
      QString v = m.captured(i + 1);
      // (the English plural ending a translation has no use for: "3 meshes" → "3 меш", not "3 мешes")
      // (French alone takes the same "s": "3 courbes", so there it stays)
      if (p.plural.value(i) && (v == "s" || v == "es")) v = r.code.startsWith("fr") ? "s" : "";
      out.replace(QRegularExpression("%L?" + p.args[i] + (p.args[i] == "n" ? "" : "(?!\\d)")), v);
    }
    return out;
  }
  return {};
}

// ---- what a service gave, kept on disk: the same text is never asked twice (a file a service and language: <code>.json —
// Google's, deepl-<code>.json, claude-<code>.json) ----
QString cacheId(const QString& svc, const QString& code) { return svc == "google" ? code : svc + "-" + code; }
QString cachePath(const QString& code) {
  return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QString("HoverTranslate/%1.json").arg(code)); }
QHash<QString, QString>& cache(const QString& code) {
  static QHash<QString, QHash<QString, QString>> all;
  auto it = all.find(code);
  if (it == all.end()) {
    it = all.insert(code, {});
    QFile f(cachePath(code));
    if (f.open(QIODevice::ReadOnly)) { const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object(); for (auto k = o.begin(); k != o.end(); ++k) it->insert(k.key(), k.value().toString()); }
  }
  return *it;
}
void saveCache(const QString& code) {
  const auto& c = cache(code); QJsonObject o; for (auto k = c.cbegin(); k != c.cend(); ++k) o.insert(k.key(), k.value());
  QDir().mkpath(QFileInfo(cachePath(code)).absolutePath());
  QSaveFile f(cachePath(code)); if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)); f.commit(); }
}

QNetworkAccessManager* net() { static QNetworkAccessManager* n = new QNetworkAccessManager(qApp); return n; }

// one text to Google Translate (its free web service, no key): the text in the request's body, not its address
void askGoogle(const QString& code, const QString& text, QObject* ctx, std::function<void(const QString& out, const QString& err)> done) {
  QUrl url("https://translate.googleapis.com/translate_a/single");
  QUrlQuery q; q.addQueryItem("client", "gtx"); q.addQueryItem("sl", "auto"); q.addQueryItem("tl", code); q.addQueryItem("dt", "t"); url.setQuery(q);
  QNetworkRequest rq(url); rq.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded;charset=UTF-8"); rq.setTransferTimeout(15000);
  QNetworkReply* rep = net()->post(rq, "q=" + QUrl::toPercentEncoding(text));
  QObject::connect(rep, &QNetworkReply::finished, ctx, [rep, done] {
    rep->deleteLater();
    const int status = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 429) { done({}, QObject::tr("Google is limiting requests right now — try again in a while")); return; }
    if (rep->error() != QNetworkReply::NoError) { done({}, rep->errorString()); return; }
    const QJsonArray parts = QJsonDocument::fromJson(rep->readAll()).array().at(0).toArray(); QString out;
    for (const QJsonValue& p : parts) out += p.toArray().at(0).toString();
    if (out.isEmpty()) done({}, QObject::tr("Google Translate gave nothing back")); else done(out, {});
  });
}

// ---- a paid service's key: the user's own, kept encrypted for this Windows user (DPAPI); on Linux in the settings file ----
QString keyOf(const QString& svc) {
  const QString v = QSettings().value("hoverTr/key/" + svc).toString();
  const QByteArray raw = QByteArray::fromBase64(v.section(':', 1).toLatin1());
#ifdef Q_OS_WIN
  if (v.startsWith("dpapi:")) {
    DATA_BLOB in{DWORD(raw.size()), reinterpret_cast<BYTE*>(const_cast<char*>(raw.data()))}, out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    const QString k = QString::fromUtf8(reinterpret_cast<const char*>(out.pbData), int(out.cbData)); LocalFree(out.pbData); return k;
  }
#endif
  return v.startsWith("plain:") ? QString::fromUtf8(raw) : QString();
}
void setKeyOf(const QString& svc, const QString& key) {
  QSettings s; const QString k = key.trimmed();
  if (k.isEmpty()) { s.remove("hoverTr/key/" + svc); return; }
#ifdef Q_OS_WIN
  const QByteArray b = k.toUtf8(); DATA_BLOB in{DWORD(b.size()), reinterpret_cast<BYTE*>(const_cast<char*>(b.data()))}, out{};
  if (CryptProtectData(&in, L"HairHarpy translation key", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
    s.setValue("hoverTr/key/" + svc, "dpapi:" + QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(out.pbData), int(out.cbData)).toBase64()));
    LocalFree(out.pbData); return; }
#endif
  s.setValue("hoverTr/key/" + svc, "plain:" + QString::fromLatin1(k.toUtf8().toBase64()));
}

// the reply's own words of a failed request (the services put them in JSON: DeepL "message", Anthropic error.message)
QString replyError(QNetworkReply* rep, const QByteArray& body) {
  const QJsonObject o = QJsonDocument::fromJson(body).object();
  QString m = o.value("message").toString(); if (m.isEmpty()) m = o.value("error").toObject().value("message").toString();
  return m.isEmpty() ? rep->errorString() : m;
}

// DeepL (the user's key; a free key ends in ":fx" and has its own address): the language codes are DeepL's
QString deeplLang(const QString& code) {
  if (code == "zh-CN") return "ZH-HANS"; if (code == "zh-TW") return "ZH-HANT"; if (code == "pt") return "PT-BR";
  if (code == "no") return "NB"; if (code == "iw") return "HE"; return code.toUpper();
}
void askDeepL(const QString& key, const QString& code, const QString& text, QObject* ctx, std::function<void(const QString&, const QString&)> done) {
  QNetworkRequest rq(QUrl(key.endsWith(":fx") ? "https://api-free.deepl.com/v2/translate" : "https://api.deepl.com/v2/translate"));
  rq.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); rq.setRawHeader("Authorization", "DeepL-Auth-Key " + key.toUtf8()); rq.setTransferTimeout(20000);
  QJsonObject b{{"text", QJsonArray{text}}, {"source_lang", "EN"}, {"target_lang", deeplLang(code)},
                {"context", "Interface text of HairHarpy, a desktop 3D program for making stylized (anime / game) hair meshes, with rooms for hair, retopology and texture painting."}};
  QNetworkReply* rep = net()->post(rq, QJsonDocument(b).toJson(QJsonDocument::Compact));
  QObject::connect(rep, &QNetworkReply::finished, ctx, [rep, done] {
    rep->deleteLater(); const QByteArray body = rep->readAll();
    const int status = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 403) { done({}, QObject::tr("DeepL did not accept the key")); return; }
    if (status == 456) { done({}, QObject::tr("the DeepL key's characters for this month are used up")); return; }
    if (status == 429) { done({}, QObject::tr("DeepL is limiting requests right now — try again in a while")); return; }
    if (rep->error() != QNetworkReply::NoError) { done({}, replyError(rep, body)); return; }
    const QString out = QJsonDocument::fromJson(body).object().value("translations").toArray().at(0).toObject().value("text").toString();
    if (out.isEmpty()) done({}, QObject::tr("DeepL gave nothing back")); else done(out, {});
  });
}

// Claude (the user's Anthropic API key): one text, the translation alone back
void askClaude(const QString& key, const QString& code, const QString& text, QObject* ctx, std::function<void(const QString&, const QString&)> done) {
  const Lang* L = find(code); const QString langName = L ? (L->own == L->en ? L->en : QString("%1 (%2)").arg(L->en, L->own)) : code;
  QNetworkRequest rq(QUrl("https://api.anthropic.com/v1/messages"));
  rq.setHeader(QNetworkRequest::ContentTypeHeader, "application/json"); rq.setRawHeader("x-api-key", key.toUtf8());
  rq.setRawHeader("anthropic-version", "2026-10-21"); rq.setRawHeader("anthropic-beta", "server-side-fallback-2026-07-01"); rq.setTransferTimeout(60000);
  const QString system = QString(
    "You translate the interface text of HairHarpy, a desktop 3D program for making stylized (anime / game) hair meshes, "
    "with rooms for hair (curves, walls, cocoons, locks), retopology and UVs, and texture painting. Translate the text in the user's "
    "message from English into %1, the way a native-speaking 3D artist expects to read it in their software. Reply with the "
    "translation only: no quotes, notes or explanations. Keep %%1-style placeholders, key names (Ctrl, Shift, Alt, F1, LMB…), "
    "product names (ZBrush, Blender, Maya, 3D-Coat…), numbers, signs and emoji as they are. If the text is only a name, a number "
    "or a sign, reply with it unchanged.").arg(langName);
  QJsonObject b{{"model", "claude-opus-5-5"}, {"max_tokens", 4000}, {"output_config", QJsonObject{{"effort", "low"}}}, {"fallbacks", "default"},
                {"system", system}, {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", text}}}}};
  QNetworkReply* rep = net()->post(rq, QJsonDocument(b).toJson(QJsonDocument::Compact));
  QObject::connect(rep, &QNetworkReply::finished, ctx, [rep, done] {
    rep->deleteLater(); const QByteArray body = rep->readAll();
    const int status = rep->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403) { done({}, QObject::tr("Anthropic did not accept the key")); return; }
    if (status == 429 || status == 529) { done({}, QObject::tr("Claude is busy right now — try again in a while")); return; }
    if (rep->error() != QNetworkReply::NoError) { done({}, replyError(rep, body)); return; }
    const QJsonObject o = QJsonDocument::fromJson(body).object();
    if (o.value("stop_reason").toString() == "refusal") { done({}, QObject::tr("Claude declined this text")); return; }
    QString out; for (const QJsonValue& c : o.value("content").toArray()) if (c.toObject().value("type").toString() == "text") out += c.toObject().value("text").toString();
    out = out.trimmed();
    if (out.isEmpty()) done({}, QObject::tr("Claude gave nothing back")); else done(out, {});
  });
}

// (key: one being tried in the key window; else the saved one)
void askOnline(const QString& svc, const QString& code, const QString& text, QObject* ctx, std::function<void(const QString&, const QString&)> done, QString key = {}) {
  if ((svc == "deepl" || svc == "claude") && key.isEmpty()) key = keyOf(svc);
  if ((svc == "deepl" || svc == "claude") && key.isEmpty()) { done({}, QObject::tr("no %1 key — enter it in ⚙ Interface ▾ → the service button").arg(serviceName(svc))); return; }
  if (svc == "deepl") askDeepL(key, code, text, ctx, done);
  else if (svc == "claude") askClaude(key, code, text, ctx, done);
  else if (svc == "google") askGoogle(code, text, ctx, done);
  else done({}, QObject::tr("online translation is off"));
}

// ---- what is under the pointer: a name (a button's text, a menu item, a list row, a label) and its tip ----
struct Found { QString name, tip; };
Found grab(const QPoint& g, QWidget* at = nullptr) {   // (at: the widget there — checks, whose window lies under the others)
  Found f;
  if (QToolTip::isVisible()) f.tip = QToolTip::text();   // (a tip on screen: what the user is looking at)
  QWidget* w = at ? at : QApplication::widgetAt(g);
  if (!w || w->inherits("QTipLabel")) return f;
  if (auto* m = qobject_cast<QMenu*>(w)) {
    if (QAction* a = m->actionAt(m->mapFromGlobal(g))) { f.name = a->text(); if (stripAmp(a->toolTip()) != stripAmp(a->text()) && f.tip.isEmpty()) f.tip = a->toolTip(); }
    return f;
  }
  // (07.12, the author: "over the ? only the sign was translated, not the text under it") a ? that shows notes: the notes themselves
  for (QWidget* x = w; x && x != w->window(); x = x->parentWidget()) {
    QString h = x->property("helpText").toString();
    if (h.isEmpty()) if (auto* body = qobject_cast<QWidget*>(x->property("helpBody").value<QObject*>())) h = helpOf(body);
    if (h.isEmpty()) continue;
    f.name = x->property("helpTitle").toString(); f.tip = h; QToolTip::hideText(); return f;
  }
  // (07.12, the author: "in the FAQ, over the text — nothing to translate") a text view: the paragraph under the pointer
  if (auto* te = w->parentWidget() ? qobject_cast<QTextEdit*>(w->parentWidget()) : nullptr; te && te->viewport() == w) {
    const QTextBlock b = te->cursorForPosition(w->mapFromGlobal(g)).block(); f.name = b.text().trimmed(); if (!f.name.isEmpty()) return f; }
  if (auto* pe = w->parentWidget() ? qobject_cast<QPlainTextEdit*>(w->parentWidget()) : nullptr; pe && pe->viewport() == w) {
    const QTextBlock b = pe->cursorForPosition(w->mapFromGlobal(g)).block(); f.name = b.text().trimmed(); if (!f.name.isEmpty()) return f; }
  auto* view = w->parentWidget() ? qobject_cast<QAbstractItemView*>(w->parentWidget()) : nullptr;
  if (view && view->viewport() == w) {
    if (auto* hv = qobject_cast<QHeaderView*>(view)) { const int s = hv->logicalIndexAt(hv->mapFromGlobal(g)); if (s >= 0 && hv->model()) f.name = hv->model()->headerData(s, hv->orientation()).toString(); }
    else if (const QModelIndex i = view->indexAt(w->mapFromGlobal(g)); i.isValid()) { f.name = i.data(Qt::DisplayRole).toString(); if (f.tip.isEmpty()) f.tip = i.data(Qt::ToolTipRole).toString(); }
  } else if (auto* tb = qobject_cast<QTabBar*>(w)) {
    if (const int i = tb->tabAt(tb->mapFromGlobal(g)); i >= 0) { f.name = tb->tabText(i); if (f.tip.isEmpty()) f.tip = tb->tabToolTip(i); }
  } else if (auto* b = qobject_cast<QAbstractButton*>(w)) f.name = b->text();
  else if (auto* l = qobject_cast<QLabel*>(w)) f.name = l->text();
  else if (auto* gb = qobject_cast<QGroupBox*>(w)) f.name = gb->title();
  else if (auto* cb = qobject_cast<QComboBox*>(w)) f.name = cb->currentText();
  else if (auto* le = qobject_cast<QLineEdit*>(w)) { if (le->text().isEmpty()) f.name = le->placeholderText(); else if (auto* cb2 = qobject_cast<QComboBox*>(le->parentWidget())) f.name = cb2->currentText(); }
  // the tip: the widget's own, else the one it shows for this very place (an outliner's cell, a pie's item), else its parents'
  if (f.tip.isEmpty()) {
    if (!w->toolTip().isEmpty()) f.tip = w->toolTip();
    else { QHelpEvent he(QEvent::ToolTip, w->mapFromGlobal(g), g); QApplication::sendEvent(w, &he); if (QToolTip::isVisible()) f.tip = QToolTip::text(); }
    for (QWidget* p = w->parentWidget(); f.tip.isEmpty() && p; p = p->parentWidget()) f.tip = p->toolTip();
  }
  QToolTip::hideText();
  if (plainOf(stripAmp(f.tip)).trimmed() == plainOf(stripAmp(f.name)).trimmed()) f.tip.clear();
  return f;
}

// ---- the plaque by the pointer ----
class Plaque : public QFrame {
public:
  explicit Plaque(const QPoint& at) : QFrame(nullptr, Qt::ToolTip | Qt::FramelessWindowHint), at_(at) {
    setAttribute(Qt::WA_ShowWithoutActivating); setAttribute(Qt::WA_TransparentForMouseEvents); setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("hoverTr");
    setStyleSheet("#hoverTr{background:#1d232c;border:1px solid #5b7bb0;border-radius:6px} QLabel{background:transparent}");
    auto* v = new QVBoxLayout(this); v->setContentsMargins(12, 9, 12, 8); v->setSpacing(5);
    name_ = new QLabel; name_->setStyleSheet("color:#f2f5fa;font-size:14px;font-weight:600"); v->addWidget(name_);
    tip_ = new QLabel; tip_->setStyleSheet("color:#d6dce6;font-size:13px"); v->addWidget(tip_);
    foot_ = new QLabel; foot_->setStyleSheet("color:#7f8a9a;font-size:10px"); v->addWidget(foot_);
  }
  void set(const QString& name, bool nameRich, const QString& tip, bool tipRich, const QString& foot) {
    fit(name_, name, nameRich); fit(tip_, tip, tipRich); fit(foot_, foot, false);
    adjustSize(); place(); if (!isVisible()) show();
  }
private:
  static void fit(QLabel* l, const QString& text, bool rich) {
    l->setVisible(!text.trimmed().isEmpty()); if (text.trimmed().isEmpty()) return;
    l->setTextFormat(rich ? Qt::RichText : Qt::PlainText); l->setText(rich ? text : QString(text).replace('\t', "  "));
    // (as wide as the longest line, at most 460 — longer lines wrap)
    int w = 0;
    if (rich) { QTextDocument d; d.setDefaultFont(l->font()); d.setHtml(text); w = int(d.idealWidth()) + 4; }
    else for (const QString& line : text.split('\n')) w = std::max(w, l->fontMetrics().horizontalAdvance(line) + 4);
    l->setWordWrap(w > 460); l->setFixedWidth(std::clamp(w, 40, 460));
  }
  void place() {
    const QRect A = (QApplication::screenAt(at_) ? QApplication::screenAt(at_) : QApplication::primaryScreen())->availableGeometry();
    QPoint p = at_ + QPoint(16, 22);
    if (p.y() + height() > A.bottom()) p.setY(at_.y() - height() - 12);
    p.setX(std::clamp(p.x(), A.left() + 4, std::max(A.left() + 4, A.right() - width() - 4)));
    p.setY(std::clamp(p.y(), A.top() + 4, std::max(A.top() + 4, A.bottom() - height() - 4)));
    move(p);
  }
  QPoint at_; QLabel *name_, *tip_, *foot_;
};

// a piece of the text: one line of the name or the tip — from the ready translation, Google's cache, Google, or left as it is
struct Piece { QString en, out; int how = 0; };   // how: 0 as it is, 1 a person's ready translation, 2 the service, 3 waiting for it,
                                                 //      4 it failed, 5 the program's machine translation, 6 none (online translation off)
struct Unit { QString raw; bool rich = false; std::vector<Piece> pieces; };

class Ctl : public QObject {
public:
  Ctl() {   // (the pointer gone far from where the key was pressed: the plaque goes — moves aren't sent to every widget, so watched)
    poll_.setInterval(100);
    connect(&poll_, &QTimer::timeout, this, [this] { if (!plaque_) { poll_.stop(); return; } if (!pinned_ && (QCursor::pos() - start_).manhattanLength() > 160) close(); });
  }
  bool eventFilter(QObject*, QEvent* e) override {
    switch (e->type()) {
      case QEvent::KeyPress: case QEvent::KeyRelease: {
        auto* k = static_cast<QKeyEvent*>(e);
        if (isOurKey(k)) { if (e->type() == QEvent::KeyPress && !k->isAutoRepeat()) { if (plaque_) close(); else QTimer::singleShot(0, this, [this] { run(); }); } return true; }
        if (e->type() == QEvent::KeyPress && plaque_) close();
        return false; }
      case QEvent::MouseButtonPress: case QEvent::Wheel: case QEvent::ApplicationDeactivate: if (plaque_) close(); return false;
      default: return false;
    }
  }
  void close() { gen_++; poll_.stop(); if (plaque_) plaque_->close(); plaque_ = nullptr; }
  void message(const QString& head, const QString& body) {
    close(); start_ = QCursor::pos(); plaque_ = new Plaque(start_); plaque_->set(head, false, body, false, {}); poll_.start(); }
  void run(const QPoint* at = nullptr);   // (at: the place — checks; else the pointer)
  QWidget* plaque() const { return plaque_; }
  bool waiting() const { for (const Unit* u : {&name_, &tip_}) for (const Piece& p : u->pieces) if (p.how == 3) return true; return false; }
private:
  bool isOurKey(QKeyEvent* k) const {
    const QString key = ui::Keymap::get().key("hoverTranslate"); if (key.isEmpty() || ui::Keymap::comboOf(k) != key) return false;
    for (QWidget* t : QApplication::topLevelWidgets()) if (auto* d = qobject_cast<ui::HotkeyDialog*>(t); d && d->isVisible() && d->capturing()) return false;
    return true;
  }
  void show();
  QPointer<Plaque> plaque_; QPoint start_; int gen_ = 0; QTimer poll_; bool pinned_ = false;   // (pinned: put at a place by a check — the real pointer is elsewhere)
  Unit name_, tip_; QString code_, by_, err_, svc_;
};
Ctl* g_ctl = nullptr;

Unit makeUnit(const QString& raw, const Ready& r, const Ready& m, const QString& svc, const QString& code) {
  Unit u; u.raw = raw; if (raw.trimmed().isEmpty()) return u;
  // (the whole string first — as the program has it, then without the menu's &; a person's translation, then the program's machine one)
  for (const Ready* R : {&r, &m}) for (const QString& t : {raw, stripAmp(raw)})
    if (QString x = lookup(*R, t); !x.isEmpty()) { u.rich = Qt::mightBeRichText(x); u.pieces.push_back({raw, u.rich ? x : stripAmp(x), R == &r ? 1 : 5}); return u; }
  const QString plain = plainOf(stripAmp(raw));
  const auto& c = cache(cacheId(svc, code));
  for (const QString& line : plain.split('\n')) {
    Piece p{line, line, 0};
    if (QString x = lookup(r, line.trimmed()); !x.isEmpty()) { p.out = stripAmp(plainOf(x)); p.how = 1; }
    else if (QString y = lookup(m, line.trimmed()); !y.isEmpty()) { p.out = stripAmp(plainOf(y)); p.how = 5; }
    else if (latinLetters(line) < 2) p.how = 0;                       // (numbers, signs: as they are)
    else if (svc == "none") p.how = 6;
    else if (auto h = c.find(line.trimmed()); h != c.end()) { p.out = *h; p.how = 2; }
    else p.how = 3;
    u.pieces.push_back(p);
  }
  return u;
}

void Ctl::run(const QPoint* at) {
  close();
  start_ = at ? *at : QCursor::pos(); pinned_ = at != nullptr;
  const QString key = keyLabel();
  if (!enabled()) { message(QObject::tr("Translation under the pointer is off"), QObject::tr("Turn it on in ⚙ Interface ▾ → Translate under the pointer, and pick your language there")); return; }
  const Lang* L = find(language());
  if (!L) { message(QObject::tr("No language chosen"), QObject::tr("Pick your language in ⚙ Interface ▾ → Translate under the pointer")); return; }
  const Found f = grab(start_);
  if (f.name.trimmed().isEmpty() && f.tip.trimmed().isEmpty()) { message(QObject::tr("Nothing to translate here"), QObject::tr("Point at a button, a menu item, a list row or a label and press %1").arg(key)); return; }
  code_ = L->code; by_ = readyBy(*L); err_.clear(); svc_ = service();
  const Ready& r = readyFor(L->ts); const Ready& m = machineFor(L->ts);
  name_ = makeUnit(f.name, r, m, svc_, code_); tip_ = makeUnit(f.tip, r, m, svc_, code_);
  plaque_ = new Plaque(start_); show(); poll_.start();
  // what has no translation yet: to the chosen service, a line each (the lines put back where they were)
  const int gen = gen_;
  for (Unit* u : {&name_, &tip_}) for (size_t i = 0; i < u->pieces.size(); i++) if (u->pieces[i].how == 3) {
    const QString en = u->pieces[i].en.trimmed(), cid = cacheId(svc_, code_);
    askOnline(svc_, code_, en, this, [this, gen, u, i, en, cid](const QString& out, const QString& err) {
      if (!out.isEmpty()) { cache(cid).insert(en, out); saveCache(cid); }
      if (gen != gen_ || i >= u->pieces.size()) return;   // (closed, or another one asked since)
      Piece& p = u->pieces[i]; if (out.isEmpty()) { p.how = 4; err_ = err; } else { p.out = out; p.how = 2; }
      show(); });
  }
}

void Ctl::show() {
  if (!plaque_) return;
  bool ready = false, machine = false, online = false, offline = false;
  auto text = [&](const Unit& u) { QStringList lines;
    for (const Piece& p : u.pieces) { lines << (p.how == 3 ? QString::fromUtf8("…") : p.out);
      ready = ready || p.how == 1; machine = machine || p.how == 5; online = online || p.how == 2; offline = offline || p.how == 6; }
    return lines.join('\n'); };
  const QString n = text(name_), t = text(tip_);
  QStringList foot;
  if (ready) foot << (by_.isEmpty() ? QObject::tr("The program's translation") : QObject::tr("Translation by %1").arg(by_));
  if (machine) foot << QObject::tr("Built-in machine translation");
  if (online) foot << serviceName(svc_);
  if (offline) foot << QObject::tr("Not in the built-in translation — online translation is off");
  if (!err_.isEmpty()) foot << QObject::tr("Could not reach %1: %2").arg(serviceName(svc_), err_);
  plaque_->set(n, name_.rich, t, tip_.rich, foot.join(QString::fromUtf8(" · ")));
}

// ---- turning it on: the internet warning, in English and in the user's language when there is a text of it ----
QString warningIn(const QString& code) {
  static const QHash<QString, const char*> T{
    {"ja", "ボタン・メニュー項目・リストの行などの上で %1 を押すと、その場で日本語訳が表示されます。プログラム自体は英語のままです。\n\nこの機能にはインターネット接続が必要です。プログラムに用意された翻訳がない文は Google 翻訳に送られます。送られるのはポインターの下の文だけで、キーを押したときだけです。一度受け取った翻訳はこのコンピューターに保存され、再び問い合わせることはありません。オフの間は何も送信されません。"},
    {"ko", "버튼, 메뉴 항목, 목록 줄 등 위에서 %1 키를 누르면 그 자리에 한국어 번역이 표시됩니다. 프로그램 자체는 영어로 유지됩니다.\n\n이 기능은 인터넷 연결이 필요합니다. 프로그램에 준비된 번역이 없는 문장은 Google 번역으로 전송됩니다. 포인터 아래의 문장만, 키를 눌렀을 때만 전송됩니다. 한 번 받은 번역은 이 컴퓨터에 저장되어 다시 요청하지 않습니다. 꺼져 있는 동안에는 아무것도 전송되지 않습니다."},
    {"zh-CN", "将指针放在按钮、菜单项、列表行或任何文字上并按 %1，旁边就会显示中文翻译。程序本身仍保持英文。\n\n此功能需要联网。程序中没有现成翻译的文字会发送到 Google 翻译——只发送指针下的文字，且仅在按下按键时发送。收到的翻译会保存在本机，不会重复请求。关闭此功能时不会发送任何内容。"},
    {"zh-TW", "將指標放在按鈕、選單項目、清單列或任何文字上並按 %1，旁邊就會顯示中文翻譯。程式本身仍維持英文。\n\n此功能需要連網。程式中沒有現成翻譯的文字會傳送到 Google 翻譯——只傳送指標下的文字，且僅在按下按鍵時傳送。收到的翻譯會儲存在本機，不會重複要求。關閉此功能時不會傳送任何內容。"},
    {"vi", "Đặt con trỏ lên nút, mục menu, dòng danh sách hoặc bất kỳ chữ nào rồi nhấn %1 — bản dịch tiếng Việt sẽ hiện ngay bên cạnh. Bản thân chương trình vẫn bằng tiếng Anh.\n\nTính năng này cần Internet. Những đoạn chữ chưa có bản dịch sẵn trong chương trình sẽ được gửi tới Google Dịch — chỉ đoạn chữ dưới con trỏ, và chỉ khi bạn nhấn phím. Bản dịch đã nhận được lưu trên máy này và không hỏi lại. Khi tắt, không có gì được gửi đi."},
    {"th", "วางเคอร์เซอร์บนปุ่ม รายการเมนู แถวในรายการ หรือข้อความใดก็ได้ แล้วกด %1 คำแปลภาษาไทยจะแสดงอยู่ข้าง ๆ ตัวโปรแกรมยังคงเป็นภาษาอังกฤษ\n\nฟีเจอร์นี้ต้องใช้อินเทอร์เน็ต ข้อความที่โปรแกรมไม่มีคำแปลสำเร็จรูปจะถูกส่งไปยัง Google แปลภาษา — เฉพาะข้อความใต้เคอร์เซอร์ และเฉพาะตอนที่กดปุ่มเท่านั้น คำแปลที่ได้รับแล้วจะเก็บไว้ในเครื่องนี้และจะไม่ขอซ้ำ เมื่อปิดฟีเจอร์นี้ จะไม่มีการส่งข้อมูลใด ๆ"},
    {"id", "Arahkan penunjuk ke tombol, item menu, baris daftar, atau teks apa pun lalu tekan %1 — terjemahannya dalam bahasa Indonesia muncul di sebelahnya. Programnya sendiri tetap berbahasa Inggris.\n\nFitur ini memerlukan internet. Teks yang belum memiliki terjemahan siap di program dikirim ke Google Terjemahan — hanya teks di bawah penunjuk, dan hanya saat Anda menekan tombol. Terjemahan yang sudah diterima disimpan di komputer ini dan tidak diminta lagi. Selama fitur ini mati, tidak ada yang dikirim."},
    {"ru", "Наведите курсор на кнопку, пункт меню, строку списка или любой текст и нажмите %1 — рядом появится перевод на русский. Сама программа остаётся на английском.\n\nДля этого нужен интернет. Текст, для которого в программе нет готового перевода, отправляется в Google Переводчик — только текст под курсором и только при нажатии клавиши. Полученные переводы сохраняются на этом компьютере и повторно не запрашиваются. Пока функция выключена, ничего не отправляется."},
  };
  const auto it = T.find(code); return it == T.end() ? QString() : QString::fromUtf8(*it);
}

QDialog* makeWarning(QWidget* parent) {
  auto* dp = new QDialog(parent); QDialog& d = *dp; d.setWindowTitle(QObject::tr("Translate under the pointer")); d.setObjectName("hoverTrWarn");
  auto* v = new QVBoxLayout(&d); v->setContentsMargins(18, 16, 18, 14); v->setSpacing(10);
  const QString key = keyLabel().isEmpty() ? QStringLiteral("F1") : keyLabel();
  auto* en = new QLabel(QObject::tr("Press %1 over a button, a menu item, a list row or any text, and its translation into your language shows next to it. The program itself stays in English.\n\n"
                                    "This needs the internet. Text the program has no ready translation of is sent to Google Translate (or to the service picked next to the language: DeepL or Claude with your own key, or none — built-in only) — only the text under the pointer, and only when you press the key. "
                                    "Translations once received are kept on this computer and not asked again. While this is off, nothing is sent.").arg(key));
  en->setWordWrap(true); en->setFixedWidth(480); v->addWidget(en);
  const QString own = warningIn(language().isEmpty() ? systemGuess() : language());
  if (!own.isEmpty()) { auto* line = new QFrame; line->setFrameShape(QFrame::HLine); line->setStyleSheet("color:#444"); v->addWidget(line);
    auto* l = new QLabel(own.arg(key)); l->setWordWrap(true); l->setFixedWidth(480); l->setStyleSheet("color:#c8d2e0"); v->addWidget(l); }
  auto* bar = new QHBoxLayout; v->addLayout(bar); bar->addStretch(1);
  auto* no = new QPushButton(QObject::tr("Cancel")); auto* yes = new QPushButton(QObject::tr("Turn on")); yes->setDefault(true); yes->setProperty("primary", true);
  bar->addWidget(no); bar->addWidget(yes);
  QObject::connect(no, &QPushButton::clicked, &d, &QDialog::reject); QObject::connect(yes, &QPushButton::clicked, &d, &QDialog::accept);
  return dp;
}
bool confirmInternet(QWidget* parent) { std::unique_ptr<QDialog> d(makeWarning(parent)); return d->exec() == QDialog::Accepted; }

QString langText(const Lang& l) { return l.own == l.en ? l.own : QString("%1  —  %2").arg(l.own, l.en); }

// the language list: a search on top (by its own name, its English one, its code, other names), Asia first
QWidget* openPicker(QWidget* anchor, std::function<void(const QString&)> picked) {
  auto* pop = new QFrame(anchor, Qt::Popup); pop->setAttribute(Qt::WA_DeleteOnClose); pop->setObjectName("hoverTrLangs");
  pop->setStyleSheet("#hoverTrLangs{background:#262626;border:1px solid #555;border-radius:6px}");
  auto* v = new QVBoxLayout(pop); v->setContentsMargins(8, 8, 8, 8); v->setSpacing(6);
  auto* search = new QLineEdit; search->setClearButtonEnabled(true);
  search->setPlaceholderText(QString::fromUtf8("🔍 日本語 · 한국어 · 中文 · Tiếng Việt · ไทย · Bahasa…"));
  v->addWidget(search);
  auto* list = new QListWidget; list->setMinimumSize(360, 420); list->setObjectName("hoverTrList"); v->addWidget(list);
  const QString cur = language();
  auto fill = [list, cur](const QString& filter) {
    list->clear(); const QString q = filter.trimmed().toLower(); bool asiaHead = false, restHead = false; QListWidgetItem* first = nullptr;
    for (const Lang& l : languages()) {
      if (!q.isEmpty() && !(l.own + ' ' + l.en + ' ' + l.code + ' ' + l.ts + ' ' + l.also).toLower().contains(q)) continue;
      bool& head = l.asia ? asiaHead : restHead;
      if (!head && q.isEmpty()) { head = true; auto* h = new QListWidgetItem(l.asia ? QObject::tr("Asia") : QObject::tr("Other languages")); h->setFlags(Qt::NoItemFlags);
        h->setForeground(QColor("#8a8f99")); QFont f = h->font(); f.setPointSizeF(f.pointSizeF() * 0.9); h->setFont(f); list->addItem(h); }
      auto* it = new QListWidgetItem(langText(l) + (hasReady(l) ? QString::fromUtf8("   ✓") : QString()));
      it->setData(Qt::UserRole, l.code);
      if (hasReady(l)) it->setToolTip(QObject::tr("Has a ready translation in the program — most of the text is shown without the internet"));
      if (l.code == cur) { QFont f = it->font(); f.setBold(true); it->setFont(f); }
      list->addItem(it); if (!first || l.code == cur) first = it;
    }
    if (first) list->setCurrentItem(first);
  };
  fill({});
  QObject::connect(search, &QLineEdit::textChanged, list, fill);
  auto take = [pop, picked](QListWidgetItem* it) { if (!it || !(it->flags() & Qt::ItemIsSelectable)) return; const QString c = it->data(Qt::UserRole).toString(); pop->close(); picked(c); };
  QObject::connect(list, &QListWidget::itemClicked, pop, take);
  QObject::connect(list, &QListWidget::itemActivated, pop, take);
  QObject::connect(search, &QLineEdit::returnPressed, pop, [list, take] { take(list->currentItem()); });
  // (↑ ↓ from the search line move in the list)
  struct Arrows : QObject { QListWidget* l; bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() != QEvent::KeyPress) return false; const int k = static_cast<QKeyEvent*>(e)->key();
    if (k != Qt::Key_Down && k != Qt::Key_Up) return false;
    int r = l->currentRow(); const int step = k == Qt::Key_Down ? 1 : -1;
    for (int i = r + step; i >= 0 && i < l->count(); i += step) if (l->item(i)->flags() & Qt::ItemIsSelectable) { l->setCurrentRow(i); break; }
    return true; } };
  auto* ar = new Arrows; ar->l = list; ar->setParent(search); search->installEventFilter(ar);
  pop->adjustSize();
  const QRect A = anchor->screen()->availableGeometry(); QPoint p = anchor->mapToGlobal(QPoint(0, anchor->height() + 2));
  if (p.y() + pop->height() > A.bottom()) p.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - pop->height() - 2);
  p.setX(std::clamp(p.x(), A.left(), std::max(A.left(), A.right() - pop->width())));
  pop->move(p); pop->show(); search->setFocus();
  if (QListWidgetItem* c = list->currentItem()) list->scrollToItem(c, QAbstractItemView::PositionAtCenter);
  return pop;
}

// (07.12) a paid service's key: where to get one, the key itself (hidden), a check — one text translated with it — and Save
QDialog* makeKeyDialog(QWidget* parent, const QString& svc, std::function<void()> saved) {
  auto* d = new QDialog(parent); d->setObjectName("hoverTrKey"); d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(QObject::tr("%1 key").arg(serviceName(svc)));
  auto* v = new QVBoxLayout(d); v->setContentsMargins(18, 16, 18, 14); v->setSpacing(10);
  auto* about = new QLabel(svc == "deepl"
    ? QObject::tr("Your own DeepL API key. Its free plan translates 500,000 characters a month; the key is made at <a href=\"https://www.deepl.com/pro-api\">deepl.com/pro-api</a>.")
    : QObject::tr("Your own Anthropic API key — paid by use, a fraction of a cent a line. The key is made at <a href=\"https://console.anthropic.com/settings/keys\">console.anthropic.com</a>."));
  about->setWordWrap(true); about->setFixedWidth(440); about->setOpenExternalLinks(true); about->setTextFormat(Qt::RichText); v->addWidget(about);
  const bool had = !keyOf(svc).isEmpty();
  auto* edit = new QLineEdit; edit->setEchoMode(QLineEdit::Password); edit->setObjectName("hoverTrKeyEdit");
  edit->setPlaceholderText(had ? QObject::tr("A key is saved — paste a new one to replace it") : QObject::tr("Paste the key here"));
  v->addWidget(edit);
#ifdef Q_OS_WIN
  auto* where = new QLabel(QObject::tr("Kept on this computer, encrypted for your Windows user. Only the text under the pointer is sent, and only when you press the key."));
#else
  auto* where = new QLabel(QObject::tr("Kept on this computer, in the program's settings file. Only the text under the pointer is sent, and only when you press the key."));
#endif
  where->setWordWrap(true); where->setFixedWidth(440); where->setStyleSheet("color:#8a8f99"); v->addWidget(where);
  auto* status = new QLabel; status->setWordWrap(true); status->setFixedWidth(440); status->setVisible(false); v->addWidget(status);
  auto* bar = new QHBoxLayout; v->addLayout(bar);
  auto* forget = new QPushButton(QObject::tr("Forget the key")); forget->setVisible(had); bar->addWidget(forget);
  bar->addStretch(1);
  auto* check = new QPushButton(QObject::tr("Check")); auto* no = new QPushButton(QObject::tr("Cancel")); auto* yes = new QPushButton(QObject::tr("Save"));
  yes->setDefault(true); yes->setProperty("primary", true);
  bar->addWidget(check); bar->addWidget(no); bar->addWidget(yes);
  QObject::connect(no, &QPushButton::clicked, d, &QDialog::reject);
  QObject::connect(forget, &QPushButton::clicked, d, [d, svc, saved] {
    setKeyOf(svc, {}); if (service() == svc) setService("google"); if (saved) saved(); d->accept(); });
  QObject::connect(check, &QPushButton::clicked, d, [d, svc, edit, status, check] {
    const QString key = edit->text().trimmed().isEmpty() ? keyOf(svc) : edit->text().trimmed();
    if (key.isEmpty()) { status->setText(QObject::tr("Paste the key first")); status->setVisible(true); return; }
    const QString code = find(language()) ? language() : QStringLiteral("ja");
    check->setEnabled(false); status->setStyleSheet("color:#c8d2e0"); status->setText(QObject::tr("Asking %1…").arg(serviceName(svc))); status->setVisible(true);
    QPointer<QDialog> g(d);
    askOnline(svc, code, QStringLiteral("Translate under the pointer"), d, [g, status, check](const QString& out, const QString& err) {
      if (!g) return; check->setEnabled(true);
      status->setStyleSheet(out.isEmpty() ? "color:#e08a8a" : "color:#8fd18f");
      status->setText(out.isEmpty() ? QString::fromUtf8("✗ ") + err : QString::fromUtf8("✓ ") + out); }, key);
  });
  QObject::connect(yes, &QPushButton::clicked, d, [d, svc, edit, saved] {
    if (!edit->text().trimmed().isEmpty()) setKeyOf(svc, edit->text());
    if (!keyOf(svc).isEmpty()) setService(svc);
    if (saved) saved(); d->accept(); });
  return d;
}

// the service button's menu: where text with no built-in translation goes; a paid one with no key asks for it first
QMenu* makeServiceMenu(QWidget* anchor, std::function<void()> changed) {
  auto* m = new QMenu(anchor); m->setAttribute(Qt::WA_DeleteOnClose); m->setObjectName("hoverTrServices");
  auto* g = new QActionGroup(m); g->setExclusive(true);
  const QString cur = service();
  // (07.12, the author: a language with no built-in translation is offered the online services only)
  const Lang* L = find(language()); const bool builtIn = L && hasReady(*L);
  auto item = [&](const QString& id, const QString& text, const QString& tip) {
    QAction* a = m->addAction(text); a->setCheckable(true); a->setChecked(id == cur); a->setToolTip(tip); g->addAction(a);
    QObject::connect(a, &QAction::triggered, anchor, [anchor, id, changed] {
      if ((id == "deepl" || id == "claude") && keyOf(id).isEmpty()) { QDialog* d = makeKeyDialog(anchor->window(), id, changed); d->open(); return; }
      setService(id); if (changed) changed(); });
  };
  if (builtIn) item("none", QObject::tr("Built-in only — no internet"), QObject::tr("Only the program's own translation; text it has none of stays in English"));
  item("google", QObject::tr("Google Translate — free"), QObject::tr("The free web service, no key"));
  item("deepl", QObject::tr("DeepL — your key"), QObject::tr("More natural sentences; a free DeepL key translates 500,000 characters a month"));
  item("claude", QObject::tr("Claude — your key"), QObject::tr("Knows the 3D terms best; an Anthropic API key, paid by use"));
  m->setToolTipsVisible(true);
  m->addSeparator();
  for (const QString id : {QStringLiteral("deepl"), QStringLiteral("claude")})
    QObject::connect(m->addAction(QObject::tr("%1 key…").arg(serviceName(id))), &QAction::triggered, anchor, [anchor, id, changed] {
      QDialog* d = makeKeyDialog(anchor->window(), id, changed); d->open(); });
  return m;
}
}  // namespace

bool enabled() { return QSettings().value("hoverTr/on", false).toBool(); }
QString service() { const QString s = QSettings().value("hoverTr/service", "google").toString(); return s == "none" || s == "deepl" || s == "claude" ? s : QStringLiteral("google"); }
void setService(const QString& id) { QSettings().setValue("hoverTr/service", id); }
QString serviceName(const QString& id) {
  if (id == "none") return QObject::tr("Built-in only"); if (id == "deepl") return QStringLiteral("DeepL"); if (id == "claude") return QStringLiteral("Claude");
  return QObject::tr("Google Translate");
}
QString language() { QSettings s; return s.contains("hoverTr/lang") ? s.value("hoverTr/lang").toString() : systemGuess(); }
void setLanguage(const QString& code) {
  QSettings().setValue("hoverTr/lang", code);
  // (a language the program has no built-in translation of: "Built-in only" would show nothing — Google instead)
  if (const Lang* L = find(code); L && !hasReady(*L) && service() == "none") setService("google");
}

void install(QWidget* mainWindow) {
  if (g_ctl) return;
  g_ctl = new Ctl; g_ctl->setParent(mainWindow);
  qApp->installEventFilter(g_ctl);   // (after the main window's own filter: this one sees the key first)
}

void trigger() { if (g_ctl) g_ctl->run(); }

QWidget* settingsRow(QWidget* parent) {
  auto* w = new QWidget(parent); auto* h = new QHBoxLayout(w); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(8);
  auto* on = new QCheckBox(QObject::tr("Translate under the pointer")); on->setChecked(enabled()); on->setObjectName("hoverTrOn");
  on->setToolTip(QObject::tr("The program stays in English; the key shows what is under the pointer in your language. Needs the internet for text with no ready translation — off by default"));
  auto* lb = new QPushButton; lb->setObjectName("hoverTrLang"); lb->setCursor(Qt::PointingHandCursor);
  lb->setToolTip(QObject::tr("The language to translate into"));
  auto syncLb = [lb] { const Lang* l = find(language()); lb->setText((l ? l->own : QObject::tr("Language")) + QString::fromUtf8(" ▾")); };
  syncLb();
  auto* svcBtn = new QPushButton; svcBtn->setObjectName("hoverTrService"); svcBtn->setCursor(Qt::PointingHandCursor);
  svcBtn->setToolTip(QObject::tr("Where text with no built-in translation goes: nowhere (built-in only), Google Translate, or DeepL / Claude with your own key"));
  auto syncSvc = [svcBtn] { svcBtn->setText(serviceName(service()) + QString::fromUtf8(" ▾")); };
  syncSvc();
  QObject::connect(svcBtn, &QPushButton::clicked, svcBtn, [svcBtn, syncSvc] {
    QMenu* m = makeServiceMenu(svcBtn, syncSvc); m->popup(svcBtn->mapToGlobal(QPoint(0, svcBtn->height() + 2))); });
  auto* key = new QLabel; key->setStyleSheet("color:#8a8f99"); key->setToolTip(QObject::tr("The key — another one can be set in the hotkey manager (View)"));
  auto syncKey = [key] { const QString k = keyLabel(); key->setText(k.isEmpty() ? QObject::tr("no key") : k); };
  syncKey();
  h->addWidget(on); h->addWidget(lb); h->addWidget(svcBtn); h->addWidget(key); h->addStretch(1);
  auto pick = [lb, syncLb, syncSvc](std::function<void()> then) { openPicker(lb, [syncLb, syncSvc, then](const QString& c) { setLanguage(c); syncLb(); syncSvc(); if (then) then(); }); };
  QObject::connect(lb, &QPushButton::clicked, lb, [pick] { pick({}); });
  QObject::connect(on, &QCheckBox::toggled, on, [on, lb, pick](bool v) {
    if (!v) { QSettings().setValue("hoverTr/on", false); if (g_ctl) g_ctl->close(); return; }
    QPointer<QCheckBox> guard(on); QPointer<QPushButton> lbg(lb);
    const bool yes = confirmInternet(on->window()->parentWidget() ? on->window()->parentWidget() : on->window());
    if (!guard) return;
    if (!yes) { QSignalBlocker b(on); on->setChecked(false); return; }
    QSettings().setValue("hoverTr/on", true);
    if (!find(language()) && lbg) { if (QWidget* pw = lbg->window(); pw && !pw->isVisible()) pw->show(); pick({}); }
  });
  // (the key may have been changed in the hotkey manager since: shown again each time the row is shown)
  struct OnShow : QObject { std::function<void()> f; bool eventFilter(QObject*, QEvent* e) override { if (e->type() == QEvent::Show) f(); return false; } };
  auto* os = new OnShow; os->f = [syncKey, syncLb, syncSvc, on] { syncKey(); syncLb(); syncSvc(); QSignalBlocker b(on); on->setChecked(enabled()); }; os->setParent(w); w->installEventFilter(os);
  return w;
}

QString askNow(const QString& code, const QString& text) {
  QEventLoop loop; QString res; QObject ctx;
  askOnline(service(), code, text, &ctx, [&](const QString& out, const QString& err) { res = out.isEmpty() ? "ERROR " + err : out; loop.quit(); });
  QTimer::singleShot(20000, &loop, &QEventLoop::quit); loop.exec();
  return res;
}

QString shot(const QString& what, const QString& path, const QPoint& at, const QString& arg) {
  QWidget* w = nullptr; std::unique_ptr<QWidget> own;
  if (what == "plaque") {
    QSettings().setValue("hoverTr/on", !arg.isEmpty()); if (!arg.isEmpty()) setLanguage(arg);
    if (!g_ctl) return "no translator";
    g_ctl->run(&at); QElapsedTimer t; t.start();
    while (g_ctl->waiting() && t.elapsed() < 15000) QApplication::processEvents(QEventLoop::AllEvents, 50);
    QApplication::processEvents(); w = g_ctl->plaque();
  } else if (what == "warn") { if (!arg.isEmpty()) setLanguage(arg); own.reset(makeWarning(nullptr)); own->adjustSize(); own->show(); QApplication::processEvents(); w = own.get(); }
  else if (what == "row") { own.reset(new QWidget); auto* v = new QVBoxLayout(own.get()); v->addWidget(settingsRow(own.get())); own->setStyleSheet("background:#262626"); own->adjustSize(); own->show(); QApplication::processEvents(); w = own.get(); }
  else if (what == "services") {
    if (!arg.isEmpty()) setLanguage(arg);
    auto* anchor = new QPushButton("anchor"); own.reset(anchor); anchor->move(at); anchor->show(); QApplication::processEvents();
    QMenu* m = makeServiceMenu(anchor, {}); m->popup(anchor->mapToGlobal(QPoint(0, anchor->height() + 2))); QApplication::processEvents(); w = m;
  } else if (what == "key") { QDialog* d = makeKeyDialog(nullptr, arg.isEmpty() ? QStringLiteral("deepl") : arg, {}); d->setAttribute(Qt::WA_DeleteOnClose, false); own.reset(d); d->adjustSize(); d->show(); QApplication::processEvents(); w = d; }
  else if (what == "picker") {
    auto* anchor = new QPushButton("anchor"); own.reset(anchor); anchor->move(at); anchor->show(); QApplication::processEvents();
    QWidget* pop = openPicker(anchor, [](const QString&) {});
    if (!arg.isEmpty()) if (auto* le = pop->findChild<QLineEdit*>()) le->setText(arg);
    QApplication::processEvents(); w = pop;
  }
  if (!w) return "nothing to shoot";
  const bool ok = w->grab().save(path);
  if (what == "plaque" && g_ctl) g_ctl->close(); else if ((what == "picker" || what == "services") && w) w->close();
  return QString("%1 %2x%3 %4").arg(ok ? "saved" : "FAILED").arg(w ? w->width() : 0).arg(w ? w->height() : 0).arg(path);
}

QString probeText(const QString& code, const QString& text) {
  const Lang* L = find(code); if (!L) return "no language " + code;
  const Unit u = makeUnit(text, readyFor(L->ts), machineFor(L->ts), service(), L->code);
  QStringList p; for (const Piece& x : u.pieces) p << QString("%1:%2").arg(x.how).arg(x.how == 3 ? QStringLiteral("?") : x.out); return p.join(" | ");
}

QString probe(const QPoint& global, const QString& code, QWidget* at) {
  const Found f = grab(global, at); const Lang* L = find(code.isEmpty() ? language() : code);
  QString out = QString("name=[%1] tip=[%2]").arg(f.name, f.tip);
  if (!L) return out + " (no language)";
  const Ready& r = readyFor(L->ts); const Ready& m = machineFor(L->ts);
  auto one = [&](const QString& s) { const Unit u = makeUnit(s, r, m, service(), L->code); QStringList p; for (const Piece& x : u.pieces) p << QString("%1:%2").arg(x.how).arg(x.how == 3 ? QStringLiteral("?") : x.out); return p.join(" | "); };
  return out + QString(" → name {%1} tip {%2} (ready strings: %3, patterns: %4; machine: %5; service %6)").arg(one(f.name), one(f.tip)).arg(r.exact.size()).arg(r.pats.size()).arg(m.exact.size()).arg(service());
}

}  // namespace hm::hovertr
