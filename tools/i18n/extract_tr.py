#!/usr/bin/env python3
"""Extract tr("...") / QObject::tr("...") string literals from HairHarpy C++ sources.

Produces a gettext-style PO template that is plain text (open/edit in any txt editor).
Only literal arguments are extracted; dynamic tr(variable) calls are intentionally skipped
(the user asked to leave the hard parts out for now). Adjacent C++ string literals and
escape sequences are handled.

Output: i18n/zh_CN.po   (messages with empty msgstr = untranslated)
"""
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "src")
OUT = os.path.join(ROOT, "i18n", "zh_CN.po")

# Matches tr( or QObject::tr( with optional whitespace, capturing the opening paren position.
CALL_RE = re.compile(r"\b(?:QObject::)?tr\s*\(")

# Simple C++ escape sequences (hex/unicode/octal handled separately).
SIMPLE_ESCAPES = {
    "n": "\n", "t": "\t", "r": "\r", "0": "\0", "a": "\a", "b": "\b",
    "f": "\f", "v": "\v", "\\": "\\", '"': '"', "'": "'", "?": "?",
}


def parse_cpp_string(text, i):
    """Parse a C++ string literal starting at text[i] == '"'.
    Returns (decoded_string, index_after_closing_quote) or (None, i) on failure.
    """
    assert text[i] == '"'
    i += 1
    out = []
    n = len(text)
    while i < n:
        c = text[i]
        if c == '"':
            return "".join(out), i + 1
        if c == "\\":
            i += 1
            if i >= n:
                return None, i
            e = text[i]
            if e == "x":  # \xNN...
                j = i + 1
                while j < n and text[j] in "0123456789abcdefABCDEF":
                    j += 1
                if j == i + 1:
                    out.append("\\x")
                    i += 1
                    continue
                try:
                    out.append(chr(int(text[i + 1:j], 16)))
                except ValueError:
                    out.append(text[i:j])
                i = j
                continue
            if e == "u":  # \uNNNN
                if i + 4 < n and all(ch in "0123456789abcdefABCDEF" for ch in text[i + 1:i + 5]):
                    out.append(chr(int(text[i + 1:i + 5], 16)))
                    i += 5
                    continue
            if e in "01234567":  # octal \NNN
                j = i
                while j < n and j < i + 3 and text[j] in "01234567":
                    j += 1
                try:
                    out.append(chr(int(text[i:j], 8)))
                except ValueError:
                    out.append(text[i:j])
                i = j
                continue
            out.append(SIMPLE_ESCAPES.get(e, e))
            i += 1
            continue
        out.append(c)
        i += 1
    return None, i


def extract_literal_arg(text, paren_idx):
    """Given the index of '(', try to read a single string-literal argument.
    Handles adjacent literals ("a" "b") and comments between them.
    Returns decoded literal or None if the argument is a variable/expression.
    """
    i = paren_idx + 1
    n = len(text)
    # skip whitespace and comments until first non-space
    def skip_ws(j):
        while j < n:
            if text[j].isspace():
                j += 1
            elif text.startswith("//", j):
                k = text.find("\n", j)
                j = n if k < 0 else k + 1
            elif text.startswith("/*", j):
                k = text.find("*/", j + 2)
                j = n if k < 0 else k + 2
            else:
                break
        return j

    i = skip_ws(i)
    pieces = []
    while i < n and text[i] == '"':
        s, i = parse_cpp_string(text, i)
        if s is None:
            return None
        pieces.append(s)
        i = skip_ws(i)
    if not pieces:
        return None
    return "".join(pieces)


def po_escape(s):
    out = []
    for ch in s:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\t":
            out.append("\\t")
        elif ch == "\r":
            out.append("\\r")
        else:
            out.append(ch)
    return "".join(out)


def main():
    if not os.path.isdir(SRC):
        print("src not found:", SRC)
        sys.exit(1)
    messages = []  # (literal, [files...])
    index = {}
    files = []
    for dirpath, _, names in os.walk(SRC):
        for name in names:
            if name.endswith((".cpp", ".h", ".hpp", ".inc")):
                files.append(os.path.join(dirpath, name))
    files.sort()
    skipped = 0
    for path in files:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            text = f.read()
        for m in CALL_RE.finditer(text):
            lit = extract_literal_arg(text, m.end() - 1)
            if lit is None or lit == "":
                skipped += 1
                continue
            key = lit
            if key in index:
                if path not in index[key]["files"]:
                    index[key]["files"].append(path)
            else:
                rec = {"msg": lit, "files": [path]}
                index[key] = rec
                messages.append(rec)

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    header = (
        "# HairHarpy translation template (zh_CN)\n"
        "# Extracted from tr(\"...\") literals in src/ by tools/i18n/extract_tr.py\n"
        "# Plain text - open and edit with any text editor.\n"
        'msgid ""\n'
        'msgstr ""\n'
        '"Project-Id-Version: HairHarpy 2.0\\n"\n'
        '"Language: zh_CN\\n"\n'
        '"MIME-Version: 1.0\\n"\n'
        '"Content-Type: text/plain; charset=UTF-8\\n"\n'
        '"Content-Transfer-Encoding: 8bit\\n"\n\n'
    )
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(header)
        for rec in messages:
            # Keep source location comments for translator context.
            locs = " ".join(os.path.relpath(p, ROOT).replace("\\", "/") for p in rec["files"][:6])
            f.write(f"#: {locs}\n")
            f.write(f'msgid "{po_escape(rec["msg"])}"\n')
            f.write('msgstr ""\n\n')

    print(f"Files scanned: {len(files)}")
    print(f"Unique literal messages extracted: {len(messages)}")
    print(f"Non-literal / empty tr() calls skipped: {skipped}")
    print(f"Wrote: {OUT}")


if __name__ == "__main__":
    main()
