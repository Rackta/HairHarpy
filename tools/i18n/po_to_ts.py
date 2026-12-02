#!/usr/bin/env python3
"""Convert i18n/zh_CN.po to i18n/zh_CN.ts (Qt Linguist format) for submission to the author.

.ts is the standard Qt translation format: the author can open it in Qt Linguist,
review/edit translations, and compile it to .qm with lrelease. Plain text XML.
"""
import os
import re
import sys
from xml.sax.saxutils import escape

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PO = os.path.join(ROOT, "i18n", "zh_CN.po")
TS = os.path.join(ROOT, "i18n", "zh_CN.ts")


def po_unescape(s):
    out = []
    i = 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            nxt = s[i + 1]
            mp = {"n": "\n", "t": "\t", "r": "\r", '"': '"', "\\": "\\"}
            if nxt in mp:
                out.append(mp[nxt]); i += 2; continue
        out.append(s[i]); i += 1
    return "".join(out)


def main():
    if not os.path.exists(PO):
        print("PO not found:", PO); sys.exit(1)
    lines = open(PO, encoding="utf-8", newline="").read().split("\n")
    entries = []
    msgid = msgstr = None
    for line in lines:
        if line.startswith("msgid \""):
            if msgid is not None:
                entries.append((msgid, msgstr or ""))
            msgid = po_unescape(line[len('msgid "'):-1]); msgstr = ""
        elif line.startswith("msgstr \"") and msgid is not None:
            msgstr = po_unescape(line[len('msgstr "'):-1])
    if msgid is not None:
        entries.append((msgid, msgstr or ""))
    entries = [(m, t) for m, t in entries if m]  # drop header

    out = [
        '<?xml version="1.0" encoding="utf-8"?>',
        '<!DOCTYPE TS>',
        '<!-- Generated from zh_CN.po by tools/i18n/po_to_ts.py. All messages use the QObject',
        '     context because the PO extractor keeps msgid only. For lrelease compilation,',
        '     regenerate the skeleton with: lupdate src -ts zh_CN.ts   then merge these',
        '     translations into it (Qt Linguist: File > Merge). The program itself reads',
        '     zh_CN.po directly at runtime, so no compilation is needed to use it. -->',
        '<TS version="2.1" language="zh_CN">',
    ]
    for msg, trans in entries:
        out.append('  <context>')
        out.append('    <name>QObject</name>')
        out.append(f'    <message>')
        out.append(f'      <source>{escape(msg)}</source>')
        if trans:
            out.append(f'      <translation type="finished">{escape(trans)}</translation>')
        else:
            out.append('      <translation type="unfinished"></translation>')
        out.append('    </message>')
        out.append('  </context>')
    out.append('</TS>')
    with open(TS, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")

    done = sum(1 for _, t in entries if t)
    print(f"Converted {len(entries)} messages ({done} translated) -> {TS}")


if __name__ == "__main__":
    main()
