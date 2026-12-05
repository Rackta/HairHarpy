// The people who support the project: their names (resources/supporters/supporters.json — built into the program, no
// network: the list is updated with each release), the block on the start screen and the list over the viewport that the
// chimera opens (held under the pointer). "Join them" — the donation page; the chimera clicked — the author's site.
#pragma once
#include <QStringList>

class QWidget;

namespace hm::supporters {

constexpr const char* kDonateUrl = "https://boosty.to/catarackta/donate";
constexpr const char* kAuthorUrl = "https://catarackta.netlify.app";

QStringList names();                     // (as written in the file, read once)
void openDonate();
void openAuthor();
QWidget* startPanel(int width);          // the start screen's block: the title, the names, "Join them"
QWidget* viewportPopup(QWidget* parent); // a frameless tool window: the same, narrow, the names one to a line

}  // namespace hm::supporters
