#!/usr/bin/env python3
"""Translate the remaining untranslated PO messages in batches of <=1000 chars.

Improvements over translate_bing.py:
- If a batch's line count mismatches (Bing merged/split lines), fall back to
  translating each message of that batch individually instead of discarding it.
- Auto-reopen the browser if it was closed unexpectedly.
- Incremental save after every batch; safe to stop/resume.

Usage: python tools/i18n/translate_remaining.py
"""
import os
import re
import sys
import time
import argparse
from playwright.sync_api import sync_playwright

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PO = os.path.join(ROOT, "i18n", "zh_CN.po")
URL = "https://www.bing.com/translator?setmkt=zh-cn&setlang=zh-cn"
MAX = 980
MAX_SINGLE = 900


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


def split_long(s, limit=MAX_SINGLE):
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


def placeholders(s):
    return re.findall(r"%\d+", s)


class Browser:
    def __init__(self, pw):
        self.pw = pw
        self.browser = None
        self.page = None
        self.open()

    def open(self):
        if self.browser:
            try: self.browser.close()
            except Exception: pass
        self.browser = self.pw.chromium.launch(headless=False, channel="msedge")
        self.page = self.browser.new_page()
        self.page.goto(URL, wait_until="domcontentloaded", timeout=60000)
        self.page.wait_for_timeout(3000)
        self.inp = self.page.locator("#tta_input_ta")

    def alive(self):
        try:
            return self.page and not self.page.is_closed()
        except Exception:
            return False

    def ensure(self):
        if not self.alive():
            print("  [browser closed] reopening...")
            self.open()
            return False
        return True

    def wait_out(self, timeout=45):
        out = self.page.locator("#tta_output_ta")
        last = None; stable = 0; start = time.time()
        while time.time() - start < timeout:
            if not self.alive(): return None
            try: txt = out.inner_text()
            except Exception: return None
            valid = txt.strip() and txt.strip() != "..." and bool(re.search(r"[\u4e00-\u9fff]", txt))
            if valid and txt == last:
                stable += 1
                if stable >= 3: return txt
            else: stable = 0
            last = txt
            try: self.page.wait_for_timeout(350)
            except Exception: return None
        return last or ""

    def send(self, lines):
        """Send a list of lines (each <=900 chars) as one request; return output lines."""
        if not self.ensure(): return None
        try:
            self.inp.click()
            self.page.keyboard.press("Control+A")
            self.page.keyboard.press("Delete")
            self.page.wait_for_timeout(120)
            for i, line in enumerate(lines):
                self.page.keyboard.insert_text(line)
                if i < len(lines) - 1:
                    self.page.keyboard.press("Shift+Enter")  # hard enter
            self.page.wait_for_timeout(250)
            out = self.wait_out()
        except Exception:
            return None
        if out is None: return None
        res = [x.strip() for x in out.split("\n") if x.strip()]
        return res

    def translate_single(self, msg):
        chunks = split_long(msg)
        results = []
        for chunk in chunks:
            out = self.send([chunk])
            if not out: return None
            results.append(" ".join(out))
            if not self.ensure(): return None
            self.page.wait_for_timeout(200)
        return " ".join(results)


def build_batches(targets):
    batches = []; cur = []; total = 0
    for li, msg in targets:
        if not msg: continue
        cost = len(msg) + (1 if cur else 0)
        if len(msg) > MAX_SINGLE:
            if cur: batches.append(cur); cur = []; total = 0
            batches.append([(li, msg)])   # long one alone (split in translate_single)
            continue
        if cur and total + cost > MAX:
            batches.append(cur); cur = []; total = 0
            cost = len(msg)
        cur.append((li, msg)); total += cost
    if cur: batches.append(cur)
    return batches


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--limit", type=int, default=None, help="only process first N remaining messages")
    args = ap.parse_args()

    text = open(PO, encoding="utf-8", newline="").read()
    lines = text.split("\n")
    targets = []
    for i, l in enumerate(lines):
        if l.startswith('msgid "'):
            msg = po_unescape(l[len('msgid "'):-1])
            nxt = lines[i + 1] if i + 1 < len(lines) else ""
            if msg and nxt.startswith('msgstr "') and not po_unescape(nxt[len('msgstr "'):-1]):
                targets.append((i, msg))
    if args.limit is not None:
        targets = targets[:args.limit]
    batches = build_batches(targets)
    n_targets = sum(len(b) for b in batches)
    print(f"Remaining: {n_targets} messages in {len(batches)} batches")
    if not batches: return

    stats = {"batch_ok": 0, "fallback": 0, "done": 0, "ph_skip": 0, "fail": 0}
    def save():
        with open(PO, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines).rstrip() + "\n")

    with sync_playwright() as pw:
        br = Browser(pw)
        for bi, batch in enumerate(batches):
            msgs = [m for _, m in batch]
            if not br.ensure():
                try: br.open()
                except Exception as ex:
                    print(f"[{bi+1}] cannot reopen browser: {str(ex)[:60]}"); stats["fail"] += len(batch); continue
            out = br.send(msgs)
            applied = 0
            if out is not None and len(out) == len(batch):
                # clean 1:1 mapping
                for (li, src), dst in zip(batch, out):
                    if placeholders(src) == placeholders(dst) and dst.strip():
                        lines[li + 1] = f'msgstr "{po_escape(dst)}"'; applied += 1
                    else: stats["ph_skip"] += 1
                stats["batch_ok"] += 1
            else:
                # mismatch or closed: fall back to per-message translation
                reason = "closed" if out is None else f"lines {len(out) if out else 0}/{len(batch)}"
                print(f"[{bi+1}/{len(batches)}] fallback ({reason}) for {len(batch)} msgs")
                stats["fallback"] += 1
                for li, src in batch:
                    if not br.ensure():
                        try: br.open()
                        except Exception: stats["fail"] += 1; continue
                    dst = br.translate_single(src)
                    if dst and dst.strip() and placeholders(src) == placeholders(dst):
                        lines[li + 1] = f'msgstr "{po_escape(dst)}"'; applied += 1
                    elif dst: stats["ph_skip"] += 1
                    else: stats["fail"] += 1
            stats["done"] += applied
            save()
            print(f"[{bi+1}/{len(batches)}] applied {applied}/{len(batch)}  total_done={stats['done']}")
            if br.alive():
                try: br.page.wait_for_timeout(400)
                except Exception: pass
        try: br.browser.close()
        except Exception: pass

    save()
    print("\n=== DONE ===")
    print(stats)


if __name__ == "__main__":
    main()
