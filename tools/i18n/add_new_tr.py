#!/usr/bin/env python3
"""Append newly-added tr("...") literals to an existing PO without touching existing entries.

Used after wrapping previously-untranslated button labels in tr().  Reads the current
zh_CN.po (which may contain hand-made corrections), scans src/ for tr() literals, and
appends only the msgids that are not yet present, with empty msgstr for later translation.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract_tr as ex

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PO = os.path.join(ROOT, "i18n", "zh_CN.po")


def po_unescape(s):
    out = []
    i = 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            c = s[i + 1]
            mp = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"'}
            if c in mp:
                out.append(mp[c]); i += 2; continue
        out.append(s[i]); i += 1
    return "".join(out)


def main():
    text = open(PO, encoding="utf-8").read().split("\n")
    existing = set()
    for l in text:
        if l.startswith('msgid "'):
            existing.add(po_unescape(l[len('msgid "'):-1]))

    # scan all tr() literals
    found = {}
    for dp, _, names in os.walk(os.path.join(ROOT, "src")):
        for name in names:
            if not name.endswith((".cpp", ".h", ".hpp", ".inc")):
                continue
            p = os.path.join(dp, name)
            src = open(p, encoding="utf-8", errors="replace").read()
            for m in ex.CALL_RE.finditer(src):
                lit = ex.extract_literal_arg(src, m.end() - 1)
                if not lit:
                    continue
                if lit not in found:
                    found[lit] = os.path.relpath(p, ROOT).replace("\\", "/")

    new = {k: v for k, v in found.items() if k not in existing and k}
    if not new:
        print("No new tr() literals to add.")
        return

    with open(PO, "a", encoding="utf-8", newline="\n") as f:
        f.write("\n")
        for msg, src in sorted(new.items(), key=lambda x: x[1]):
            f.write(f"#: {src}\n")
            f.write(f'msgid "{ex.po_escape(msg)}"\n')
            f.write('msgstr ""\n\n')

    print(f"Added {len(new)} new msgids:")
    for msg, src in sorted(new.items(), key=lambda x: x[1]):
        print(f"  {src}: {msg[:90]!r}")


if __name__ == "__main__":
    main()
