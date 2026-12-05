#pragma once
// Checking for a newer release: one HTTPS request to GitHub's API for the repository's latest published release
// (api.github.com/repos/Rackta/HairHarpy/releases/latest) — only when the user presses "Check for updates" or has
// ticked "Check automatically" (off by default; then at most once a day, at the start). Nothing is sent but the
// request itself; nothing is downloaded or installed — a newer version is shown with its notes and a link to its page.
#include <QString>
#include <functional>
class QWidget;

namespace hm::updates {

QString currentVersion();            // this build's version (installer/version.txt at build time)
bool autoCheck();                    // "Check automatically" — off unless the user ticked it
void setAutoCheck(bool on);
// manual: the answer is always shown (up to date / could not reach / the newer version); automatic: only a newer
// version not skipped. done(): the check is over — its outcome in a few words (shown beside the button); without it a
// manual check tells it in a toast
void check(QWidget* parent, bool manual, const std::function<void(const QString&)>& done = {});
void autoCheckAtStart(QWidget* parent);   // the automatic check, if ticked and the last one was a day ago or more

}  // namespace hm::updates
