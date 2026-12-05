# Translating HairHarpy

The interface is translated with Qt's standard tools. Each language has one file here:
`hairharpy_<language>.ts` (for example `hairharpy_zh_CN.ts`, Simplified Chinese). You don't need to build the program to translate it.

| Language | Translated by |
|---|---|
| English | the original |
| 简体中文 (Simplified Chinese) | [mayloglog](https://github.com/mayloglog) |

The translator's nickname is shown next to the language in the program's language list (🌐 on the start screen) and
leads to the link they gave.

## Starting a translation

The easiest way is from the program itself: on the start screen press 🌐 (next to **Check for updates**) and choose
**＋ Add a language as a volunteer…** at the bottom of the list. Pick your language and press
**Create my translation file**. It writes `hairharpy_<language>.ts` with every string of the program into the folder
`Documents/HairHarpy Translations` and opens that folder. For a language that is already built in, the file starts
from its current translation, so you can improve it.

You can also take a `.ts` file from this folder: an existing language's, or a copy of one with the translations removed.

## Translating

1. Install **Qt Linguist** — it is free. It comes with Qt, and standalone builds exist too
   (for example the `qt6-tools` / `linguist` packages on Linux, or "Qt Linguist" installers for Windows and macOS).
   Any tool that reads Qt `.ts` files works too: Weblate, Crowdin, POEditor and others.
2. Open `hairharpy_<language>.ts`. On the left are the *contexts* — the window or panel a string belongs to. In the middle
   are the strings, and at the bottom you type the translation.
3. Save. Marking a string as done (Ctrl+Enter in Linguist) helps you keep track; the program shows every translated
   string either way.

There are about 7,300 strings. A good order is:

1. menus and panel titles;
2. buttons and short labels;
3. messages (the status line, the toasts);
4. tooltips — the long explanations.

## Seeing your translation in the program

Keep the file in `Documents/HairHarpy Translations` and restart HairHarpy. Your language is in the 🌐 list
(marked "your translation"); pick it and the program restarts in it. It reads the `.ts` as it is — there is nothing
to compile, and strings you haven't translated yet stay in English. A `.qm` made with Linguist's **File → Release** works
too; the newer of the two files is used.

For a language that is built in, your file is used instead of the built-in translation, so you can check that your
text fits the panels.

## Proposing it for the next versions

In the same window press **Propose it on GitHub…**. It opens a new issue on GitHub with your language filled in. Zip
your `.ts` file and attach it (GitHub doesn't accept `.ts` files as they are), and write the nickname and the link
(your GitHub profile or your site) to show next to the language. A pull request that adds or updates the file in this
folder works just as well.

## Notes for the text

- **Placeholders** `%1`, `%2`, … are filled by the program: a name, a number. Keep each of them in the translation;
  their order may change.
- **Plurals.** Many English strings build the plural as `curve%2`, where `%2` becomes `"s"` or nothing. Keep that `%2`
  in the translation, right after the noun: in every language but English the program makes it empty. Don't drop it —
  the values after it would then land in the wrong places.
- **Symbols** at the start of a string (◍ ⛓ ▦ ＋ 🌐 …) are icons — keep them.
- `…` at the end of a menu item means a dialog opens. Keep it.
- `Ctrl`, `Shift`, `Alt`, `RMB` / `LMB` (right / left mouse button) and key names: keep them as they are.
- Words in a tooltip in double quotes or capitals (**Cocoon**, **Convert to geometry**) are names of buttons and tools.
  Translate them the same way as the button itself.

## For developers

- The `.ts` files are brought up to date from the sources with
  `cmake --build <build dir> --target update_translations` (lupdate). Finished translations are kept, and new strings
  are added as unfinished.
- The build compiles them (lrelease) into the exe as `:/i18n/hairharpy_<language>.qm`, together with Qt's own
  `qtbase_<language>.qm`.
- **A new language:** add its code to `HM_LANGS` in `CMakeLists.txt`, add its name, its translator's nickname and link
  to `known()` in `src/app/Language.cpp` and to the table above, and run `update_translations`. When the volunteer's
  commit goes in, add `Co-authored-by: <nickname> <id+nickname@users.noreply.github.com>` so GitHub shows them as an author.
- The `.ts` files are built into the program too (`:/i18n/src`): a volunteer's file for a new language starts from one
  of them with the translations removed. `HM_TRANSLATIONS_DIR=<folder>` puts the volunteers' folder elsewhere for one run.
- Every visible string goes through `tr()`. A class that calls `tr()` without `Q_OBJECT` needs
  `Q_DECLARE_TR_FUNCTIONS(hm::ClassName)`. Otherwise its strings are looked up under its Qt base class and are never
  translated.
- A string kept in a table and translated where it is shown: mark it `QT_TRANSLATE_NOOP("QObject", "…")` in the table
  and show it with `QObject::tr(value)` — lupdate does not see a string that reaches `tr()` only through a variable.
- A hand-made English plural ending: `n == 1 ? "" : hm::pl("s")` (`core/Plural.h`) — empty in every other language.
- `HM_LANG=<language>` in the environment starts the program in that language for one run.
