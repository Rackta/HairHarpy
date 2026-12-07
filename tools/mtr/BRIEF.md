# Your job: translate HairHarpy UI strings

Folder (absolute): <WORK_FOLDER>

1. Read GLOSSARY.md in that folder first — it explains the program, the rules and the fixed terms. Follow it exactly.
2. For each part you were given (e.g. p07): read parts/p07.json — a JSON list of [id, "English source"].
   Write out/<LANG>/p07.json — ONE JSON object mapping every id (as a string) to its translation:
   {"680": "…", "681": "…", …}   Every id of the part, nothing else.
   Use proper JSON escaping: \" for quotes inside text, \n for line breaks (a source line break must stay \n), \ for backslashes.
3. Check it:  cd "<WORK_FOLDER>" && PYTHONIOENCODING=utf-8 py -3 check.py <LANG> p07
   It must print "OK …". If it lists problems, fix the file (Edit or rewrite) and check again.
4. Do the parts in order, one file per part. Don't stop until all your parts print OK.
   If a part is already written and prints OK (you were restarted), skip it.

Notes
- Strings are pieces of the UI: button captions, menu items, tooltips, status messages, long help/FAQ texts.
- %1, %2 … are filled in by the program (names, numbers). A %N right after an English word with no space
  (e.g. "curve%2", "part%2") is usually the English plural ending "s" or nothing: keep that %N, put it right
  after the translated word — it does no harm.
- " · %1 curve%2" style strings with a leading space or " — " must keep the leading space.
- Do not write any other files. Do not run anything except check.py. Final reply: one line, "LANG parts X–Y OK" or what failed.
