#include "app/MaraProgress.h"
#include "app/Extras.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace hm {

MaraProgress::MaraProgress(QWidget* parent, const QString& title, int total) : QFrame(parent ? parent->window() : nullptr, Qt::Tool | Qt::FramelessWindowHint), total_(std::max(1, total)) {
  setObjectName("maraProg"); setAttribute(Qt::WA_DeleteOnClose); setWindowModality(Qt::ApplicationModal);   // (nothing edited under the job)
  setStyleSheet("#maraProg{background:#111725;border:2px solid #5a8dee;border-radius:16px}"
                "#maraProg QPushButton{background:#1f2638;border:1px solid #3a4568;color:#dde;border-radius:6px;padding:5px 12px;min-width:68px}"
                "#maraProg QPushButton[blue=\"true\"]{background:#3b6fd8;border-color:#5a8dee;color:#fff;min-width:84px}"
                "#maraProg QProgressBar{background:#1a2135;border:1px solid #3a4568;border-radius:5px;color:#dde;text-align:center;height:16px}"
                "#maraProg QProgressBar::chunk{background:#3b6fd8;border-radius:4px}");
  auto* h = new QHBoxLayout(this); h->setContentsMargins(14, 14, 14, 14); h->setSpacing(16);
  mara_ = new QLabel; mara_->setFixedSize(130, 130); mara_->setScaledContents(true); mara_->setPixmap(ui::image("mara_2")); h->addWidget(mara_, 0, Qt::AlignVCenter);
  extras::attachMara(mara_);                                     // (petted while she works too)
  auto* mid = new QVBoxLayout; mid->setSpacing(8);
  title_ = new QLabel(title); title_->setStyleSheet("font-weight:600;font-size:14px;color:#fff"); title_->setWordWrap(true);
  text_ = new QLabel; text_->setStyleSheet("color:#c8cbd8;font-size:12px"); text_->setWordWrap(true); text_->setMinimumWidth(320);
  bar_ = new QProgressBar; bar_->setRange(0, total_); bar_->setValue(0); bar_->setFormat(QString("%v / %m"));
  mid->addWidget(title_); mid->addWidget(text_); mid->addWidget(bar_); mid->addStretch(1);
  auto* bb = new QHBoxLayout; bb->addStretch(1);
  stop_ = new QPushButton(tr("Stop")); open_ = new QPushButton(tr("Open folder")); ok_ = new QPushButton(tr("OK")); ok_->setProperty("blue", true);
  open_->hide(); ok_->hide(); bb->addWidget(stop_); bb->addWidget(open_); bb->addWidget(ok_); mid->addLayout(bb);
  h->addLayout(mid, 1);
  connect(stop_, &QPushButton::clicked, this, [this] { stopped_ = true; stop_->setEnabled(false); text_->setText(tr("Stopping after this file…")); });
  connect(open_, &QPushButton::clicked, this, [this] { if (!folder_.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(folder_)); });
  connect(ok_, &QPushButton::clicked, this, &QWidget::close);
  setFixedWidth(560); adjustSize(); placeOver(); show(); raise(); QApplication::processEvents();
}
void MaraProgress::placeOver() {
  if (QWidget* w = parentWidget()) { const QRect r = w->geometry(); move(r.center().x() - width() / 2, r.center().y() - height() / 2); }
}
void MaraProgress::setTotal(int total) { total_ = std::max(1, total); bar_->setRange(0, total_); }
bool MaraProgress::step(int done, const QString& what) {
  bar_->setValue(std::clamp(done, 0, total_)); text_->setText(stopped_ ? tr("Stopping after this file…") : what);
  QApplication::processEvents(); return !stopped_;
}
void MaraProgress::finish(const QString& title, const QString& text, bool good, const QString& folder) {
  folder_ = folder; mara_->setPixmap(ui::image(good ? "mara_3" : "mara"));   // (as the Report: mara_3 — all well, mara — something wrong)
  title_->setText(title); text_->setText(text); bar_->setValue(total_); bar_->setVisible(good);
  stop_->hide(); open_->setVisible(!folder.isEmpty()); ok_->show(); ok_->setDefault(true); ok_->setFocus();
  adjustSize(); QApplication::processEvents();
}

}  // namespace hm
