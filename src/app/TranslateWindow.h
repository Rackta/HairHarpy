// (05.12) The 🌐 list's last item — "Add a language as a volunteer…": a volunteer picks their language, gets a file with
// every string of the program in Documents/HairHarpy Translations (lang::makeFile), translates it, sees it in the program
// at the next start (the list reads it as it is) and proposes it on GitHub for the next versions.
#pragma once
#include <functional>

class QWidget;

namespace hm {

void openTranslateWindow(QWidget* parent, std::function<void()> restart);

}  // namespace hm
