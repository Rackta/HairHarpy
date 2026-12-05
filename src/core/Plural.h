// English plurals built by hand ("%1 curve%2" with "s" for %2): in another language the ending is empty, so a translation
// keeps %2 where it stands (it shows nothing) and the .arg() after it still lands in its place. hm::lang::install turns it off.
#pragma once

namespace hm {
inline bool g_plural = true;                                   // (English: the endings on)
inline const char* pl(const char* s) { return g_plural ? s : ""; }
}  // namespace hm
