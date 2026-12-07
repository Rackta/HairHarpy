# Built-in machine translation (F1, Translate under the pointer)

`resources/mtr/<code>.json` — {"English": "translation"} for ja, ko, zh_TW, vi, th, id and zh_CN (only what the
volunteer's .ts lacks), plus the FAQ's paragraphs. Made 07.12 for v2.1.x.

To bring it up to date for a release (work in a scratch folder, copy these files there):
1. `lupdate -silent -locations none -no-obsolete src -ts <scratch>/all.ts`, then the unique sources → `sources.json`;
   the FAQ's lines: `HairHarpy.exe <project> --shot x.png --events "faqlines <scratch>/faq_lines.json"` → `faq_sources.json`.
2. Only strings not yet in `resources/mtr/<code>.json` need translating: split them (`split.py`, ~7000 chars a part).
3. Translators get `BRIEF.md` + `GLOSSARY.md` (put the work folder's path in place of <WORK_FOLDER> in BRIEF.md); `check.py <lang> <part>` must print OK.
4. `assemble.py` writes `resources/mtr/*.json` (from a scratch copy set `HH_MTR_OUT=<Native>/resources/mtr`) (merge with the existing files for an update); rebuild.
`moji.py` repairs UTF-8 text that was decoded as cp1252 ("â€”" for "—").
