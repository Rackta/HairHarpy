#include "ui/I18n.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>
#include <QVector>

namespace hm::ui {

namespace {

const Language LANGUAGES[] = {
    {"en",    "English"},
    {"zh_CN", "中文 (简体)"},
};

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

}  // namespace

QString currentLanguage() {
    QSettings s("Catarackta", "HairHarpy");
    QString code = s.value("i18n/language", "en").toString();
    if (code != "zh_CN") code = "en";
    return code;
}

const Language* languages() { return LANGUAGES; }
int languageCount() { return int(sizeof(LANGUAGES) / sizeof(LANGUAGES[0])); }

QString poPath(const QString& code) {
    return QDir(QCoreApplication::applicationDirPath()).filePath(QString("i18n/%1.po").arg(code));
}

bool installTranslator() {
    const QString code = currentLanguage();
    if (code == "en") return false;
    // 1) user-editable file next to the exe; 2) compiled-in resource fallback
    QString path = poPath(code);
    if (!QFile::exists(path)) path = QString(":/i18n/%1.po").arg(code);
    if (!theTranslator()->loadPo(path)) return false;
    QCoreApplication::installTranslator(theTranslator());
    return true;
}

}  // namespace hm::ui
