#include "app/TranslateWindow.h"
#include "app/Language.h"
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <algorithm>
#include <set>

namespace hm {

namespace {
constexpr const char* kGuide = "https://github.com/Rackta/HairHarpy/blob/main/translations/README.md";
constexpr const char* kIssues = "https://github.com/Rackta/HairHarpy/issues/new";

struct Lang { QString code, label; };
// every language Qt knows: its own name, its English name, its code — the built-in ones first (they can be improved too)
std::vector<Lang> languages() {
  std::vector<Lang> out; std::set<QString> seen;
  auto add = [&](const QString& code, QString own, const QString& en) {
    if (code.isEmpty() || seen.count(code)) return; seen.insert(code);
    if (!own.isEmpty()) own = own.left(1).toUpper() + own.mid(1);
    out.push_back({code, own.isEmpty() || own == en ? QString("%1 (%2)").arg(en, code) : QString("%1 — %2 (%3)").arg(own, en, code)}); };
  // (Chinese: the two scripts apart — the simplified one is built in)
  add("zh_CN", QString::fromUtf8("简体中文"), "Chinese, Simplified");
  add("zh_TW", QString::fromUtf8("繁體中文"), "Chinese, Traditional");
  std::vector<Lang> rest;
  for (int i = int(QLocale::Abkhazian); i <= int(QLocale::LastLanguage); i++) {
    const auto L = QLocale::Language(i); if (L == QLocale::English || L == QLocale::Chinese) continue;
    QString code = QLocale::languageToCode(L, QLocale::ISO639Part1); if (code.isEmpty()) code = QLocale::languageToCode(L, QLocale::ISO639Part2);
    if (code.isEmpty() || seen.count(code)) continue; seen.insert(code);
    QString own = QLocale(L).nativeLanguageName(); const QString en = QLocale::languageToString(L);
    if (QLocale(L).language() != L) own.clear();             // (no locale data for it: its English name alone)
    if (!own.isEmpty()) own = own.left(1).toUpper() + own.mid(1);
    rest.push_back({code, own.isEmpty() || own == en ? QString("%1 (%2)").arg(en, code) : QString("%1 — %2 (%3)").arg(own, en, code)});
  }
  std::sort(rest.begin(), rest.end(), [](const Lang& a, const Lang& b) { return a.label.localeAwareCompare(b.label) < 0; });
  out.insert(out.end(), rest.begin(), rest.end());
  return out;
}
}  // namespace

void openTranslateWindow(QWidget* parent, std::function<void()> restart) {
  auto* d = new QDialog(parent); d->setAttribute(Qt::WA_DeleteOnClose); d->setObjectName("translateWin");
  d->setWindowTitle(QObject::tr("Translate HairHarpy"));
  d->setMinimumWidth(560);
  auto* v = new QVBoxLayout(d); v->setContentsMargins(18, 16, 18, 14); v->setSpacing(10);
  auto* head = new QLabel(QObject::tr("Translate the interface into your language. Your translation can be built into the next versions, with your nickname next to the language in this list."));
  head->setWordWrap(true); v->addWidget(head);

  auto* row = new QHBoxLayout; row->setSpacing(8); v->addLayout(row);
  row->addWidget(new QLabel(QObject::tr("Language")));
  auto* box = new QComboBox; box->setEditable(true); box->setInsertPolicy(QComboBox::NoInsert); box->setMaxVisibleItems(18);
  for (const Lang& l : languages()) box->addItem(l.label, l.code);
  box->completer()->setFilterMode(Qt::MatchContains); box->completer()->setCompletionMode(QCompleter::PopupCompletion);
  { const QString sys = QLocale::system().name(); int at = box->findData(sys); if (at < 0) at = box->findData(sys.section('_', 0, 0));
    if (at >= 0 && !sys.startsWith("en")) box->setCurrentIndex(at); else box->setCurrentIndex(-1);
    if (box->currentIndex() < 0) box->lineEdit()->setPlaceholderText(QObject::tr("Type to find your language…")); }
  row->addWidget(box, 1);
  auto* make = new QPushButton(QObject::tr("Create my translation file")); make->setDefault(true); row->addWidget(make);

  auto* where = new QLabel; where->setWordWrap(true); where->setTextInteractionFlags(Qt::TextSelectableByMouse); where->setStyleSheet("color:#9fb6d8"); where->hide(); v->addWidget(where);

  auto* steps = new QLabel(QObject::tr(
      "<ol style='margin-left:-20px'>"
      "<li>Translate the file in <b>Qt Linguist</b> (free) or any tool for Qt <i>.ts</i> files — the guide below tells how. Lines you haven't translated stay in English.</li>"
      "<li>Restart HairHarpy and pick your language in the 🌐 list: it reads your file as it is, nothing to build.</li>"
      "<li>Propose it: send the file on GitHub, with the nickname and link to show next to the language.</li></ol>"));
  steps->setWordWrap(true); steps->setTextFormat(Qt::RichText); steps->setStyleSheet("color:#b8b8b8"); v->addWidget(steps);

  auto* btns = new QHBoxLayout; btns->setSpacing(8); v->addLayout(btns);
  auto* folder = new QPushButton(QObject::tr("📁 Open the folder")); auto* guide = new QPushButton(QObject::tr("How to translate"));
  auto* propose = new QPushButton(QObject::tr("Propose it on GitHub…")); auto* again = new QPushButton(QObject::tr("Restart in it"));
  auto* close = new QPushButton(QObject::tr("Close"));
  btns->addWidget(folder); btns->addWidget(guide); btns->addStretch(1); btns->addWidget(propose); btns->addWidget(again); btns->addWidget(close);
  propose->setToolTip(QObject::tr("Opens a new GitHub issue in your browser with the language filled in. Zip your .ts file and attach it there (GitHub doesn't take .ts files as they are), or open a pull request adding it to translations/"));
  again->setToolTip(QObject::tr("The program restarts in this language, from your file — an open project stays open"));
  folder->setToolTip(QObject::tr("Documents/HairHarpy Translations — your translation files"));

  auto code = [box]() -> QString {
    if (box->currentIndex() >= 0 && box->itemText(box->currentIndex()) == box->currentText()) return box->currentData().toString();
    const int at = box->findText(box->currentText(), Qt::MatchContains); return at >= 0 ? box->itemData(at).toString() : QString(); };
  auto sync = [=] {
    const QString c = code(); const bool has = !c.isEmpty() && QFileInfo::exists(QDir(lang::userDir()).filePath(QString("hairharpy_%1.ts").arg(c)));
    make->setText(has ? QObject::tr("Use my translation file") : QObject::tr("Create my translation file")); make->setEnabled(!c.isEmpty());
    propose->setEnabled(has); again->setEnabled(has && c != lang::current());
    if (has) { where->setText(QObject::tr("Your file: %1").arg(QDir::toNativeSeparators(QDir(lang::userDir()).filePath(QString("hairharpy_%1.ts").arg(c))))); where->show(); }
    else where->hide(); };
  QObject::connect(box, &QComboBox::currentIndexChanged, d, [sync](int) { sync(); });
  QObject::connect(box, &QComboBox::currentTextChanged, d, [sync](const QString&) { sync(); });
  QObject::connect(make, &QPushButton::clicked, d, [=] {
    const QString c = code(); if (c.isEmpty()) return; bool made = false;
    const QString p = lang::makeFile(c, &made);
    if (p.isEmpty()) { where->setText(QObject::tr("Could not write the file into %1").arg(QDir::toNativeSeparators(lang::userDir()))); where->show(); return; }
    sync(); if (made) where->setText(QObject::tr("Made: %1").arg(QDir::toNativeSeparators(p)));
    QDesktopServices::openUrl(QUrl::fromLocalFile(lang::userDir())); });
  QObject::connect(folder, &QPushButton::clicked, d, [] { QDir().mkpath(lang::userDir()); QDesktopServices::openUrl(QUrl::fromLocalFile(lang::userDir())); });
  QObject::connect(guide, &QPushButton::clicked, d, [] { QDesktopServices::openUrl(QUrl(kGuide)); });
  QObject::connect(propose, &QPushButton::clicked, d, [=] {
    const QString c = code(); if (c.isEmpty()) return; const QString name = box->itemText(box->findData(c));
    QUrl u(kIssues); QUrlQuery q;
    q.addQueryItem("title", QString("Translation: %1").arg(name));
    q.addQueryItem("body", QString("**Language:** %1\n\n**Nickname to show next to the language:** \n\n**Link for the nickname** (GitHub profile or your site): \n\n"
                                   "The translation is attached: `hairharpy_%2.ts`, zipped (GitHub doesn't take .ts files as they are).\n").arg(name, c));
    u.setQuery(q); QDesktopServices::openUrl(u); });
  QObject::connect(again, &QPushButton::clicked, d, [=] { const QString c = code(); if (c.isEmpty()) return; lang::setCurrent(c); d->close(); if (restart) restart(); });
  QObject::connect(close, &QPushButton::clicked, d, &QDialog::close);
  sync();
  d->show();
}

}  // namespace hm
