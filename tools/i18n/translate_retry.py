#!/usr/bin/env python3
"""Retry untranslated PO messages one at a time (avoids Bing's line-merging issues).

Also handles over-long messages by splitting into chunks. Preserves %N placeholders.
Safe to stop/resume: writes PO after each message.
"""
import os
import re
import time
from playwright.sync_api import sync_playwright

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PO = os.path.join(ROOT, "i18n", "zh_CN.po")
URL = "https://www.bing.com/translator?setmkt=zh-cn&setlang=zh-cn"
MAX = 900


def po_unescape(s):
    out = []; i = 0
    while i < len(s):
        if s[i] == "\\" and i + 1 < len(s):
            nxt = s[i + 1]
            mp = {"n": "\n", "t": "\t", "r": "\r", '"': '"', "\\": "\\"}
            if nxt in mp: out.append(mp[nxt]); i += 2; continue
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


def split_long(s, limit=MAX):
    parts = re.split(r"(?<=[.;:!?。；：！？])\s+", s)
    chunks = []; cur = ""
    for p in parts:
        if len(p) > limit:
            if cur: chunks.append(cur); cur = ""
            for i in range(0, len(p), limit): chunks.append(p[i:i + limit])
        elif len(cur) + len(p) + 1 <= limit:
            cur = (cur + " " + p).strip()
        else:
            if cur: chunks.append(cur)
            cur = p
    if cur: chunks.append(cur)
    return chunks


def wait_out(page, timeout=45):
    out = page.locator("#tta_output_ta"); last = None; stable = 0; start = time.time()
    while time.time() - start < timeout:
        try: txt = out.inner_text()
        except Exception: txt = ""
        valid = txt.strip() and txt.strip() != "..." and bool(re.search(r"[\u4e00-\u9fff]", txt))
        if valid and txt == last:
            stable += 1
            if stable >= 3: return txt
        else: stable = 0
        last = txt; page.wait_for_timeout(350)
    return last or ""


def translate_one(page, inp, msg):
    """Translate a single message; returns translation or None."""
    chunks = split_long(msg)
    results = []
    for chunk in chunks:
        inp.click(); page.keyboard.press("Control+A"); page.keyboard.press("Delete")
        page.wait_for_timeout(100)
        page.keyboard.insert_text(chunk)
        page.wait_for_timeout(200)
        out = wait_out(page)
        lines = [x.strip() for x in out.split("\n") if x.strip()]
        if not lines: return None
        results.append(" ".join(lines))
        page.wait_for_timeout(300)
    return " ".join(results)


def main():
    text = open(PO, encoding="utf-8", newline="").read()
    lines = text.split("\n")
    targets = []
    for i, l in enumerate(lines):
        if l.startswith('msgid "'):
            msg = po_unescape(l[len('msgid "'):-1])
            nxt = lines[i + 1] if i + 1 < len(lines) else ""
            if nxt.startswith('msgstr "') and not po_unescape(nxt[len('msgstr "'):-1]):
                if msg: targets.append((i, msg))
    print(f"Untranslated messages: {len(targets)}")
    if not targets: return

    done = skipped = 0
    with sync_playwright() as p:
        browser = p.chromium.launch(headless=False, channel="msedge")
        page = browser.new_page()
        page.goto(URL, wait_until="domcontentloaded", timeout=60000)
        page.wait_for_timeout(3000)
        inp = page.locator("#tta_input_ta")
        for n, (li, msg) in enumerate(targets):
            try:
                trans = translate_one(page, inp, msg)
            except Exception as ex:
                print(f"[{n+1}/{len(targets)}] error: {str(ex)[:60]}")
                continue
            if trans is None or not trans.strip():
                print(f"[{n+1}/{len(targets)}] no result: {msg[:50]!r}")
                continue
            if re.findall(r"%\d+", msg) != re.findall(r"%\d+", trans):
                skipped += 1
                print(f"[{n+1}/{len(targets)}] placeholder mismatch: {msg[:50]!r} -> {trans[:50]!r}")
                continue
            lines[li + 1] = f'msgstr "{po_escape(trans)}"'
            done += 1
            if done % 10 == 0 or n == len(targets) - 1:
                with open(PO, "w", encoding="utf-8", newline="\n") as f:
                    f.write("\n".join(lines).rstrip() + "\n")
                print(f"[{n+1}/{len(targets)}] done={done} skipped={skipped} saved")
        with open(PO, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines).rstrip() + "\n")
        browser.close()
    print(f"\nDONE: translated={done} placeholder_skipped={skipped}")


if __name__ == "__main__":
    main()
