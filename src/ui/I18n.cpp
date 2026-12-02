#include "ui/I18n.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>
#include <QVector>

namespace hm::ui {

namespace {

// A QTranslator that reads gettext .po files directly. Qt calls translate() for every
// tr("...") at widget construction; we answer from the msgid -> msgstr map.
class PoTranslator : public QTranslator {
public:
    explicit PoTranslator(QObject* parent = nullptr) : QTranslator(parent) {}

    bool loadPo(const QString& path) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        entries_.clear();
        QString msgid, msgstr;
        enum class State { None, Id, Str } state = State::None;
        auto flush = [&] {
            if (!msgid.isEmpty() && !msgstr.isEmpty()) entries_.insert(msgid, msgstr);
            msgid.clear(); msgstr.clear();
        };
        // Custom delimiter "PO": the pattern itself contains a )" sequence (a closing
        // group followed by a quote), which would end a plain R"(...)" literal early.
        const QRegularExpression quoted(R"PO(^\s*"((?:[^"\\]|\\.)*)"\s*$)PO");
        while (!f.atEnd()) {
            QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.isEmpty() || line.startsWith('#')) continue;
            if (line.startsWith("msgid ")) {
                flush();
                state = State::Id;
                auto m = quoted.match(line.mid(6));   // strip "msgid "
                if (m.hasMatch()) msgid = unescape(m.captured(1));
            } else if (line.startsWith("msgstr ")) {
                state = State::Str;
                auto m = quoted.match(line.mid(7));   // strip "msgstr "
                if (m.hasMatch()) msgstr = unescape(m.captured(1));
            } else if (line.startsWith('"')) {
                auto m = quoted.match(line);
                if (m.hasMatch()) {
                    if (state == State::Id) msgid += unescape(m.captured(1));
                    else if (state == State::Str) msgstr += unescape(m.captured(1));
                }
            }
        }
        flush();
        return !entries_.isEmpty();
    }

    QString translate(const char* context, const char* sourceText,
                      const char* disambiguation = nullptr, int n = -1) const override {
        Q_UNUSED(context); Q_UNUSED(disambiguation); Q_UNUSED(n);
        if (!sourceText) return {};
        return entries_.value(QString::fromUtf8(sourceText));
    }

    bool isEmpty() const override { return entries_.isEmpty(); }

private:
    static QString unescape(const QString& s) {
        QString out; out.reserve(s.size());
        for (int i = 0; i < s.size(); ++i) {
            if (s[i] != '\\' || i + 1 >= s.size()) { out += s[i]; continue; }
            QChar c = s[++i];
            switch (c.unicode()) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                default: out += c; break;
            }
        }
        return out;
    }
    QHash<QString, QString> entries_;
};

PoTranslator* theTranslator() {
    static PoTranslator t;
    return &t;
}

// A name for a language code we know. Anything else shows its code, which is still
// enough for a user who added the .po themselves.
QString knownName(const QString& code) {
    static QHash<QString, QString> names;
    if (names.isEmpty()) {
        names.insert(QStringLiteral("zh_CN"), QStringLiteral("中文 (简体)"));
        names.insert(QStringLiteral("zh_TW"), QStringLiteral("中文 (繁體)"));
        names.insert(QStringLiteral("ja"), QStringLiteral("日本語"));
        names.insert(QStringLiteral("ko"), QStringLiteral("한국어"));
        names.insert(QStringLiteral("fr"), QStringLiteral("Français"));
        names.insert(QStringLiteral("de"), QStringLiteral("Deutsch"));
        names.insert(QStringLiteral("es"), QStringLiteral("Español"));
        names.insert(QStringLiteral("ru"), QStringLiteral("Русский"));
    }
    return names.value(code, code);
}

// A .po may carry "# Language-Name: ..." in its header to override the display name.
QString nameFromPo(const QString& path, const QString& fallback) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return fallback;
    const QString marker = QStringLiteral("# Language-Name:");
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith("msgid ")) break;   // header comments only
        if (line.startsWith(marker)) {
            const QString name = line.mid(marker.size()).trimmed();
            if (!name.isEmpty()) return name;
        }
    }
    return fallback;
}

QVector<Language> scanLanguages() {
    QVector<Language> out;
    out.push_back({QStringLiteral("en"), QStringLiteral("English")});   // the source language needs no .po
    const QDir dir(QCoreApplication::applicationDirPath() + QStringLiteral("/i18n"));
    for (const QString& file : dir.entryList({QStringLiteral("*.po")}, QDir::Files, QDir::Name)) {
        const QString code = QFileInfo(file).completeBaseName();
        if (code.isEmpty() || code == QLatin1String("en")) continue;
        out.push_back({code, nameFromPo(dir.filePath(file), knownName(code))});
    }
    return out;
}

}  // namespace

const QVector<Language>& languages() {
    static const QVector<Language> list = scanLanguages();
    return list;
}

int languageCount() { return languages().size(); }

QString poPath(const QString& code) {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QString("i18n/%1.po").arg(code));
}

QString currentLanguage() {
    QSettings s("Catarackta", "HairHarpy");
    const QString code = s.value("i18n/language", "en").toString();
    if (code.isEmpty() || code == QLatin1String("en")) return QStringLiteral("en");
    // Only use the language when its .po is actually there; otherwise English.
    for (const Language& l : languages())
        if (l.code == code) return code;
    return QStringLiteral("en");
}

bool installTranslator() {
    const QString code = currentLanguage();
    if (code == QLatin1String("en")) return false;
    const QString path = poPath(code);
    if (!QFile::exists(path)) return false;   // no built-in fallback: no .po -> English
    if (!theTranslator()->loadPo(path)) return false;
    QCoreApplication::installTranslator(theTranslator());
    return true;
}

}  // namespace hm::ui
