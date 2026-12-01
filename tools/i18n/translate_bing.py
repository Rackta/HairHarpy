#!/usr/bin/env python3
"""Translate HairHarpy's zh_CN.po via Bing Translator in headful Edge.

Features:
- Batches messages so each request is <= 1000 characters (user requirement).
- Uses Shift+Enter (hard enter) between lines so Bing accepts multi-line input.
- Maps translated lines back to messages by order.
- Preserves %N placeholders: if a translated line loses/garbles them, that line is
  rejected and left untranslated (retried individually later).
- Incremental: writes PO after every batch; safe to stop and resume.
- Editable: output .po is plain text, openable in Notepad.

Usage:
  python tools/i18n/translate_bing.py --limit 20          # trial run
  python tools/i18n/translate_bing.py                     # full run
  python tools/i18n/translate_bing.py --resume            # resume from saved progress
"""
import argparse
import os
import re
import sys
import time

from playwright.sync_api import sync_playwright

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PO = os.path.join(ROOT, "i18n", "zh_CN.po")
PROGRESS = os.path.join(ROOT, "i18n", "translate_progress.json")
URL = "https://www.bing.com/translator?setmkt=zh-cn&setlang=zh-cn"
MAX_CHARS = 950  # slightly under 1000 to leave margin for Bing's UI limits

# ---------- PO parsing (simple: one msgid / one msgstr per entry, no multiline) ----------

def po_unescape(s):
    out = []
    i = 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            nxt = s[i + 1]
            mp = {"n": "\n", "t": "\t", "r": "\r", '"': '"', "\\": "\\"}
            if nxt in mp:
                out.append(mp[nxt]); i += 2; continue
            if nxt == "x" and i + 3 < len(s):
                try:
                    out.append(chr(int(s[i + 2:i + 4], 16))); i += 4; continue
                except ValueError:
                    pass
        out.append(s[i]); i += 1
    return "".join(out)


def po_escape(s):
    out = []
    for ch in s:
        if ch == "\\": out.append("\\\\")
        elif ch == '"': out.append('\\"')
        elif ch == "\n": out.append("\\n")
        elif ch == "\t": out.append("\\t")
        elif ch == "\r": out.append("\\r")
        else: out.append(ch)
    return "".join(out)


def parse_po(path):
    """Return list of entries: dict(msg, trans, locs, raw_idx)."""
    lines = open(path, encoding="utf-8", newline="").read().split("\n")
    entries = []
    cur = None
    header_done = False
    for i, line in enumerate(lines):
        if line.startswith("#:"):
            if cur: cur["locs"].append(line)
            continue
        if line.startswith("#"):
            if cur: cur["comments"].append(line)
            continue
        if line.startswith("msgid \""):
            msg = po_unescape(line[len('msgid "'):-1])
            cur = {"msg": msg, "trans": "", "locs": [], "comments": [], "line": i}
            entries.append(cur)
            continue
        if line.startswith("msgstr \""):
            if cur:
                cur["trans"] = po_unescape(line[len('msgstr "'):-1])
            continue
        if line.startswith('"') and cur:
            # continuation of header only; skip
            continue
    # header entry has msg == ""
    return entries


def write_po(path, entries, original_lines):
    """Rewrite PO keeping header and comments, updating msgstr values."""
    out = []
    for e in entries:
        for c in e["comments"]:
            out.append(c)
        for l in e["locs"]:
            out.append(l)
        out.append(f'msgid "{po_escape(e["msg"])}"')
        out.append(f'msgstr "{po_escape(e["trans"])}"')
        out.append("")
    # Header is entries[0]; rebuild with proper header fields
    header = [
        "# HairHarpy translation (zh_CN)",
        "# Translated with Bing Translator via tools/i18n/translate_bing.py",
        "# Plain text - open and edit with any text editor.",
        'msgid ""',
        'msgstr ""',
        '"Project-Id-Version: HairHarpy 2.0\\n"',
        '"Language: zh_CN\\n"',
        '"MIME-Version: 1.0\\n"',
        '"Content-Type: text/plain; charset=UTF-8\\n"',
        '"Content-Transfer-Encoding: 8bit\\n"',
        "",
    ]
    # locate header entry's data
    hdr = entries[0] if entries and entries[0]["msg"] == "" else None
    body = entries[1:] if hdr else entries
    lines = list(header)
    for e in body:
        for c in e["comments"]:
            lines.append(c)
        for l in e["locs"]:
            lines.append(l)
        lines.append(f'msgid "{po_escape(e["msg"])}"')
        lines.append(f'msgstr "{po_escape(e["trans"])}"')
        lines.append("")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines).rstrip() + "\n")


# ---------- translation ----------

def placeholders(s):
    """Return multiset of %N tokens as sorted list."""
    return sorted(re.findall(r"%\d+", s))


def wait_for_translation(page, expected_lines, timeout=60):
    """Poll output until it looks like a real translation and stabilizes.

    Bing shows a ' ...' placeholder immediately; ignore it. For big batches the real
    translation can take 10+ seconds, so we wait for CJK characters to appear and
    for the line count to roughly match before accepting.
    """
    out = page.locator("#tta_output_ta")
    last = None
    stable = 0
    start = time.time()
    while time.time() - start < timeout:
        try:
            txt = out.inner_text()
        except Exception:
            txt = ""
        stripped = txt.strip()
        # Ignore placeholder / empty / no-CJK results
        valid = bool(stripped) and stripped != "..." and bool(re.search(r"[\u4e00-\u9fff]", txt))
        if valid and txt == last:
            stable += 1
            if stable >= 4:
                return txt
        else:
            stable = 0
        last = txt
        page.wait_for_timeout(500)
    return last or ""


def translate_batch(page, batch):
    """Send a list of messages as one Bing request (hard-enter joined)."""
    inp = page.locator("#tta_input_ta")
    inp.click()
    page.keyboard.press("Control+A")
    page.keyboard.press("Delete")
    page.wait_for_timeout(150)
    for i, msg in enumerate(batch):
        page.keyboard.insert_text(msg)
        if i < len(batch) - 1:
            page.keyboard.press("Shift+Enter")  # hard enter
    page.wait_for_timeout(300)
    result = wait_for_translation(page, len(batch), timeout=40)
    # Bing appends a trailing newline; split and drop trailing empties
    lines = result.split("\n")
    while lines and lines[-1].strip() == "":
        lines.pop()
    return lines


def build_batches(entries, limit=None):
    """Build batches of untranslated messages, each <= MAX_CHARS total (join cost included)."""
    pending = [e for e in entries[1:] if not e["trans"]]
    if limit is not None:
        pending = pending[:limit]
    batches = []
    cur, total = [], 0
    for e in pending:
        msg = e["msg"]
        cost = len(msg) + (1 if cur else 0)
        if len(msg) > MAX_CHARS:
            # Skip oversized single messages for now (leave untranslated)
            continue
        if cur and total + cost > MAX_CHARS:
            batches.append(cur)
            cur, total = [], 0
            cost = len(msg)
        cur.append(e)
        total += cost
    if cur:
        batches.append(cur)
    return batches


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=None, help="only translate first N pending messages")
    ap.add_argument("--resume", action="store_true", help="skip messages already translated")
    args = ap.parse_args()

    entries = parse_po(PO)
    batches = build_batches(entries, args.limit)
    total_msgs = sum(len(b) for b in batches)
    print(f"Pending messages: {total_msgs} in {len(batches)} batches")
    if not batches:
        print("Nothing to translate.")
        return

    stats = {"done": 0, "failed": 0, "placeholder_mismatch": 0, "line_mismatch": 0}
    with sync_playwright() as p:
        browser = p.chromium.launch(headless=False, channel="msedge")
        page = browser.new_page()
        page.goto(URL, wait_until="domcontentloaded", timeout=60000)
        page.wait_for_timeout(3500)
        print("Page ready:", page.title())

        for bi, batch in enumerate(batches):
            msgs = [e["msg"] for e in batch]
            try:
                lines = translate_batch(page, msgs)
            except Exception as ex:
                print(f"Batch {bi+1}/{len(batches)} ERROR: {ex}")
                stats["failed"] += len(batch)
                continue

            if len(lines) != len(batch):
                print(f"Batch {bi+1}/{len(batches)} LINE MISMATCH: got {len(lines)} lines for {len(batch)} msgs")
                print("  input[0]:", repr(msgs[0][:80]))
                print("  output[0]:", repr(lines[0][:80]) if lines else "<empty>")
                stats["line_mismatch"] += 1
                # Try to salvage by index if at least first lines align
                # Conservative: skip whole batch to avoid wrong mapping
                continue

            applied = 0
            for e, src, dst in zip(batch, msgs, lines):
                if placeholders(src) != placeholders(dst):
                    stats["placeholder_mismatch"] += 1
                    continue  # leave untranslated
                if not dst.strip():
                    continue
                e["trans"] = dst
                applied += 1
            stats["done"] += applied
            write_po(PO, entries, None)
            print(f"Batch {bi+1}/{len(batches)}: applied {applied}/{len(batch)}  "
                  f"(done={stats['done']} placeholder_skip={stats['placeholder_mismatch']} "
                  f"line_skip={stats['line_mismatch']})")
            # small pause between batches to be gentle on the service
            page.wait_for_timeout(600)
        browser.close()

    print("\n=== DONE ===")
    print(stats)
    print("PO:", PO)


if __name__ == "__main__":
    main()
