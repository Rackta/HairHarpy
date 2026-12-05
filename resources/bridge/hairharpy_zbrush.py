"""HairHarpy bridge for ZBrush 2026+ (its Python plugins).

Both ways between HairHarpy and ZBrush, through files in a folder on this computer (nothing goes over the network):
%LOCALAPPDATA%\\HairHarpy\\ZBrush.

HairHarpy -> ZBrush (HairHarpy: Bridge -> ZBrush -> Send): HairHarpy writes the objects as OBJ files and a job file
(to_zbrush\\job.json). While ZBrush runs, this plugin looks for that job twice a second - only while ZBrush is idle (no
mouse button held, no dialog open) - and brings the objects into the active tool, each a SubTool in its folder (one
sent again replaces its mesh; its folder kept). The hair comes as one SubTool, a polygroup per lock; the braids and
profile modifiers as another (Braids_Profiles) - to look at only: Send to HairHarpy does not send it back.

ZBrush -> HairHarpy: the "HairHarpy" sub-palette of the Zplugin palette (ZScript, if there is no Zplugin):
  Send to HairHarpy - every SubTool HairHarpy sent, at its lowest subdivision level, back to HairHarpy: the changed
                      meshes updated there, the hair's new shape put onto its curves
  Send SubTool      - the active SubTool (current level, with its polypaint) into HairHarpy's open scene as a mesh
  Send Visible      - every visible SubTool, the same way
HairHarpy picks the files up from inbox\\ (and deletes them once they are in the scene).

How it is installed (HairHarpy: Bridge -> ZBrush -> Install the plugin): this file is copied into
%LOCALAPPDATA%\\HairHarpy\\ZBrush\\plugin, and that folder is added to the ZBRUSH_PLUGIN_PATH variable of your user's
environment - ZBrush runs every .py file found there when it starts. To remove it: delete that folder and the folder's
entry in ZBRUSH_PLUGIN_PATH (Windows: "Edit environment variables for your account").

How the job is watched: ZBrush's Python has no timer of its own, so a Windows timer (SetTimer) of ZBrush's main thread
calls the plugin; it only checks whether to_zbrush\\job.json exists. The folder names are typed into ZBrush's own "New
Folder" field (its key messages queued before the button is pressed - only when that button is enabled).
"""
import builtins
import json
import os
import re
import sys
import time
import traceback

import zbrush.commands as zbc

VERSION = 6
ROOT = os.path.join(os.environ.get("LOCALAPPDATA") or os.path.expanduser("~"), "HairHarpy", "ZBrush")
INBOX = os.path.join(ROOT, "inbox")
TMP = os.path.join(ROOT, "tmp")
JOBS = os.path.join(ROOT, "to_zbrush")
NAMES = os.path.join(ROOT, "zbrush_names.json")       # the SubTools HairHarpy made (their names): what Send to HairHarpy sends
LOG = os.path.join(ROOT, "zbrush_plugin_log.txt")


def _log(*a):
    try:
        os.makedirs(ROOT, exist_ok=True)
        with open(LOG, "a", encoding="utf-8") as f:
            f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + " ".join(str(x) for x in a) + "\n")
    except OSError:
        pass


# ---------------------------------------------------------------- HairHarpy running?
def _alive(pid):
    """Is the process with this id running?"""
    if sys.platform == "win32":
        import ctypes
        k = ctypes.windll.kernel32
        h = k.OpenProcess(0x1000, False, pid)              # PROCESS_QUERY_LIMITED_INFORMATION
        if not h:
            return False
        code = ctypes.c_ulong(0)
        ok = k.GetExitCodeProcess(h, ctypes.byref(code))
        k.CloseHandle(h)
        return bool(ok) and code.value == 259              # STILL_ACTIVE
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def _hairharpy_running():
    """HairHarpy, while it receives from ZBrush, keeps a file running_<its process id>.pid in ROOT."""
    if not os.path.isdir(ROOT):
        return False
    found = False
    for f in os.listdir(ROOT):
        m = re.fullmatch(r"running_(\d+)\.pid", f)
        if not m:
            continue
        if _alive(int(m.group(1))):
            found = True
        else:                                             # (left by a HairHarpy that did not close normally)
            try:
                os.remove(os.path.join(ROOT, f))
            except OSError:
                pass
    return found


def _check():
    if _hairharpy_running():
        return True
    zbc.message_ok("HairHarpy is not open, or it is not receiving.\n\nOpen HairHarpy and turn on\nBridge -> ZBrush -> Receive from ZBrush.", "HairHarpy")
    return False


# ---------------------------------------------------------------- small helpers
def _safe(name):
    name = re.sub(r'[<>:"/\\|?*\x00-\x1f]', "_", name).strip(" .")
    return name or "SubTool"


def _subtool_name(i=None):
    if i is not None:
        zbc.select_subtool(i)
    return zbc.get_active_tool_path().replace("\\", "/").rsplit("/", 1)[-1]


def _names():
    try:
        with open(NAMES, encoding="utf-8-sig") as f:
            d = json.load(f)
        return d if isinstance(d, dict) else {}
    except (OSError, ValueError):
        return {}


def _save_names(d):
    try:
        tmp = NAMES + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(d, f)
        os.replace(tmp, NAMES)
    except OSError:
        pass


def _strip_levels():
    """The active SubTool without its subdivision levels (an OBJ of other points can't go into one that has them)."""
    try:
        if zbc.get_max("Tool:Geometry:SDiv") > 1:
            zbc.set("Tool:Geometry:SDiv", 1)
            if zbc.is_enabled("Tool:Geometry:Del Higher"):
                zbc.press("Tool:Geometry:Del Higher")
    except Exception:
        _log("strip levels:", traceback.format_exc())


def _double():
    """The active SubTool drawn from both sides (the hair's walls are open strips: seen from behind, ZBrush leaves
    them out unless Double is on)."""
    try:
        n = "Tool:Display Properties:Double"
        if zbc.exists(n) and not zbc.get(n):
            zbc.press(n)
    except Exception:
        pass


def _show(i):
    """The SubTool's eye on (set_subtool_status toggles the bits it is given)."""
    try:
        if not zbc.get_subtool_status(i) & 0x01:
            zbc.set_subtool_status(i, 0x01)
    except Exception:
        pass


# ---------------------------------------------------------------- Windows: the timer, the keys, the notes
if sys.platform == "win32":
    import ctypes
    from ctypes import wintypes
    _u32 = ctypes.windll.user32
    _TIMERPROC = ctypes.WINFUNCTYPE(None, wintypes.HWND, wintypes.UINT, ctypes.c_size_t, wintypes.DWORD)
    _ENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    _u32.SetTimer.argtypes = [wintypes.HWND, ctypes.c_size_t, wintypes.UINT, _TIMERPROC]
    _u32.SetTimer.restype = ctypes.c_size_t
    _u32.KillTimer.argtypes = [wintypes.HWND, ctypes.c_size_t]
    _u32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
    _u32.FindWindowW.restype = wintypes.HWND
    _u32.GetAsyncKeyState.restype = ctypes.c_short

    def _main_window():
        pid = os.getpid()
        found = []

        def cb(h, l):
            p = wintypes.DWORD()
            _u32.GetWindowThreadProcessId(h, ctypes.byref(p))
            if p.value == pid:
                c = ctypes.create_unicode_buffer(64)
                _u32.GetClassNameW(h, c, 64)
                if c.value == "ZBrush":
                    found.append(h)
                    return False
            return True
        _u32.EnumWindows(_ENUMPROC(cb), 0)
        return found[0] if found else None

    def _idle():
        """Nothing under way in ZBrush: its window takes input (no dialog over it) and no mouse button is held."""
        h = _main_window()
        if not h or not _u32.IsWindowEnabled(h):
            return False
        for vk in (0x01, 0x02, 0x04):
            if _u32.GetAsyncKeyState(vk) & 0x8000:
                return False
        return True

    def _close_notes():
        """A ZScript that only called the plugin ([Python,...]) - HairHarpy loading it into a ZBrush already running - leaves
        ZBrush's "Incorrect outputs count" note behind: closed."""
        pid = os.getpid()
        found = []

        def cb(h, l):
            p = wintypes.DWORD()
            _u32.GetWindowThreadProcessId(h, ctypes.byref(p))
            if p.value == pid and _u32.IsWindowVisible(h):
                b = ctypes.create_unicode_buffer(256)
                _u32.GetWindowTextW(h, b, 256)
                if b.value.startswith("ZScript Note: Incorrect outputs count"):
                    found.append(h)
            return True
        _u32.EnumWindows(_ENUMPROC(cb), 0)
        for h in found:
            _u32.PostMessageW(h, 0x0111, 2, 0)             # (its OK button is IDCANCEL)

    def _type(text):
        """Keys for ZBrush's text field, queued: it reads a key's code - with the high bit, the character code + 0x80
        (capitals, digits, signs); a letter's own code - the small letter."""
        h = _main_window()
        if not h:
            return False
        for ch in text:
            o = ord(ch)
            if "a" <= ch <= "z":
                vk = o - 32
            elif 0x20 <= o <= 0x5F and ch not in ";<=>?@":
                vk = o + 0x80
            else:
                vk = ord("_") + 0x80
            _u32.PostMessageW(h, 0x0100, vk, 1)
            _u32.PostMessageW(h, 0x0101, vk, 0xC0000001)
        _u32.PostMessageW(h, 0x0100, 0x0D, 1)
        _u32.PostMessageW(h, 0x0101, 0x0D, 0xC0000001)
        return True
else:
    def _idle():
        return True

    def _close_notes():
        pass

    def _type(text):
        return False


def _ascii(name):
    """A folder's name as ZBrush's field can take it (HairHarpy sends them so already)."""
    out = []
    for ch in name:
        o = ord(ch)
        out.append(ch if ("a" <= ch <= "z" or (0x20 <= o <= 0x5F and ch not in ";<=>?@")) else "_")
    return "".join(out).strip() or "HairHarpy"


def _new_folder(name):
    if not zbc.is_enabled("Tool:SubTool:New Folder"):
        return False
    if not _type(_ascii(name)):
        return False
    zbc.press("Tool:SubTool:New Folder")
    return True


# ---------------------------------------------------------------- Tool > Export: Scale and offsets
# HairHarpy sends everything near ZBrush's own size (2 units: a power of ten of the scene's) and asks for an Export Scale
# that takes it back to the scene's units (so ZBrush's own Export gives HairHarpy's sizes). The plugin's own imports
# and exports run at Scale 1 and no offset - the file's numbers as they are - whatever the tool has set.
_EXP = {"scale": ("Tool:Export:Scale", "Tool:Export:Scl"),
        "x": ("Tool:Export:X Offset", "Tool:Export:iX", "Tool:Export:Offset X"),
        "y": ("Tool:Export:Y Offset", "Tool:Export:iY", "Tool:Export:Offset Y"),
        "z": ("Tool:Export:Z Offset", "Tool:Export:iZ", "Tool:Export:Offset Z")}


def _exp_item(key):
    for n in _EXP[key]:
        try:
            if zbc.exists(n):
                return n
        except Exception:
            pass
    return None


def _export_settings():
    """The tool's Export Scale and offsets -> {key: value} (the ones found)."""
    out = {}
    for k in _EXP:
        n = _exp_item(k)
        if n:
            try:
                out[k] = zbc.get(n)
            except Exception:
                pass
    return out


def _set_export(scale=None, offsets=None):
    try:
        if scale is not None and _exp_item("scale"):
            zbc.set(_exp_item("scale"), scale)
        if offsets is not None:
            for k, v in zip(("x", "y", "z"), offsets):
                if _exp_item(k):
                    zbc.set(_exp_item(k), v)
    except Exception:
        _log("export settings:", traceback.format_exc())


class _Plain:
    """The file's numbers as they are while inside: Export Scale 1, offsets 0 - then the tool's own again."""
    def __enter__(self):
        self.was = _export_settings()
        _set_export(1, (0, 0, 0))
        return self

    def __exit__(self, *a):
        if self.was:
            _set_export(self.was.get("scale"), (self.was.get("x", 0), self.was.get("y", 0), self.was.get("z", 0)))
        return False


# ---------------------------------------------------------------- HairHarpy -> ZBrush: the job
def _size():
    try:
        return zbc.get("Tool:Geometry:XYZ Size") if zbc.exists("Tool:Geometry:XYZ Size") else None
    except Exception:
        return None


def _is_polymesh():
    """The active tool an editable PolyMesh with SubTools (not a primitive, not a 2.5D brush)."""
    try:
        if zbc.get_subtool_count() < 1:
            return False
        return bool(zbc.exists("Tool:Geometry:Del Higher"))   # (a primitive, a ZSphere tool, a brush: no such button)
    except Exception:
        return False


def _new_tool(path):
    """A new tool made of this OBJ (from the PolyMesh3D star), drawn on the canvas and in Edit mode."""
    pm = -1
    for i in range(zbc.get_tool_count()):
        if zbc.get_tool_path(i) == "PolyMesh3D":
            pm = i
            break
    if pm < 0:
        return False
    zbc.select_tool(pm)
    _set_export(1, (0, 0, 0))                           # (not 0: with 0 ZBrush fits the import to its size and centres it)
    zbc.set_next_filename(path)
    zbc.press("Tool:Import")
    return True


def _show_tool():
    """The tool worked on shown on the canvas in Edit mode (not in Edit mode, ZBrush leaves the old picture there)."""
    try:
        if zbc.get("Transform:Edit"):
            return
        if zbc.exists("Layer:Clear"):
            zbc.press("Layer:Clear")
        w, h = zbc.get_width("Document"), zbc.get_height("Document")
        if not (w > 0 and h > 0):
            w, h = 1200, 900
        zbc.canvas_click(w * 0.3, h * 0.3, w * 0.7, h * 0.7)
        zbc.press("Transform:Edit")
    except Exception:
        _log("show tool:", traceback.format_exc())


def _template(names):
    """A SubTool to duplicate for a new one: a HairHarpy one if any (light), else the one with the fewest points."""
    count = zbc.get_subtool_count()
    best, best_n = -1, None
    for i in range(count):
        n = _subtool_name(i)
        if n in names:
            return i
    for i in range(count):
        zbc.select_subtool(i)
        try:
            pts = zbc.query_mesh3d(0)[0]
        except Exception:
            pts = 0
        if best_n is None or pts < best_n:
            best, best_n = i, pts
    return best


def _place(obj, names):
    """One object of the job into the active tool -> '' or what went wrong."""
    name, path, folder = obj["name"], obj["file"].replace("\\", "/"), obj.get("folder") or "HairHarpy"
    if not os.path.isfile(path):
        return "missing file " + path
    i = zbc.locate_subtool_by_name(name)
    _log("place", name, "->", folder, "found", i, "count", zbc.get_subtool_count())
    if i >= 0 and name in names:                         # (sent before: its mesh replaced, its folder kept)
        zbc.select_subtool(i)
        _strip_levels()
        zbc.set_next_filename(path)
        zbc.press("Tool:SubTool:Import")
        _show(zbc.get_active_subtool_index())
        if obj.get("kind") == "hair":
            _double()
        return ""
    count = zbc.get_subtool_count()
    last = -1
    for k in range(count):
        if zbc.get_subtool_folder_name(k) == _ascii(folder):
            last = k
    t = last if last >= 0 else _template(names)
    _log("  folder's last", last, "template", t)
    if t < 0:
        return "no SubTool to start from"
    zbc.select_subtool(t)
    zbc.press("Tool:SubTool:Duplicate")
    _strip_levels()
    zbc.set_next_filename(path)
    zbc.press("Tool:SubTool:Import")
    if last < 0:
        # (a new folder: ZBrush's New Folder takes the active SubTool and every one after it in its folder - so the new
        # one goes to the very end of the list first)
        n = zbc.get_subtool_count()
        for _ in range(2 * n + 2):
            a = zbc.get_active_subtool_index()
            if a >= n - 1:
                break
            zbc.press("Tool:SubTool:Move Down")
            if zbc.get_active_subtool_index() == a:
                break
        _new_folder(folder)
    _log("  placed", name, "at", zbc.get_active_subtool_index(), "in", repr(zbc.get_subtool_folder_name(zbc.get_active_subtool_index())))
    _show(zbc.get_active_subtool_index())
    if obj.get("kind") == "hair":
        _double()
    if _subtool_name() != name:
        return "named %s" % _subtool_name()
    return ""


def _run_job(job_path):
    taken = job_path + ".taken"
    os.replace(job_path, taken)                         # (taken first: a failure never repeats it twice a second)
    with open(taken, encoding="utf-8-sig") as f:
        job = json.load(f)
    objs = job.get("objects") or []
    names = _names()
    done, errs = [], []
    start = 0
    _log("job", job.get("id"), "export items", {k: _exp_item(k) for k in _EXP}, "settings", _export_settings())
    if objs and _is_polymesh():
        _set_export(1, (0, 0, 0))
    if objs and not _is_polymesh():                      # (no PolyMesh tool active: a new one, the first object in it)
        o = objs[0]
        if _new_tool(o["file"].replace("\\", "/")):
            _new_folder(o.get("folder") or "HairHarpy")
            if o.get("kind") == "hair":
                _double()
            names[o["name"]] = {"kind": o.get("kind", ""), "job": str(job.get("id", ""))}
            done.append(o["name"])
            start = 1
        else:
            errs.append("could not make a new tool")
            start = len(objs)
    for o in objs[start:]:
        try:
            e = _place(o, names)
        except Exception:
            e = traceback.format_exc()
            _log("place", o.get("name"), e)
        names[o["name"]] = {"kind": o.get("kind", ""), "job": str(job.get("id", ""))}
        (errs.append(o["name"] + ": " + e) if e else done.append(o["name"]))
    _save_names(names)
    try:                                                 # (ZBrush's own Export: the scene's units again)
        es = float(job.get("exportScale") or 0)
        if es > 0:
            _set_export(es, (0, 0, 0))
    except (TypeError, ValueError):
        pass
    _log("  after the job: size", _size(), "export", _export_settings())
    _show_tool()
    res = {"id": job.get("id"), "done": done, "errors": errs, "tool": zbc.get_active_tool_path()}
    tmp = os.path.join(JOBS, "done.tmp")
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(res, f)
    os.replace(tmp, os.path.join(JOBS, "done.json"))
    try:
        os.remove(taken)
    except OSError:
        pass


def _tick(h, m, i, t):
    S = getattr(builtins, "_hairharpy_zb", None)
    if not S or S.get("busy"):
        return
    try:
        _close_notes()
        job = os.path.join(JOBS, "job.json")
        if not os.path.exists(job) or not _idle():
            return
        S["busy"] = True
        try:
            _run_job(job)
        finally:
            S["busy"] = False
    except Exception:
        _log("job:", traceback.format_exc())


def _start_timer():
    """The watch on to_zbrush\\job.json (once per ZBrush: a newer copy of this file loaded takes the place of the older)."""
    if sys.platform != "win32":
        return
    old = getattr(builtins, "_hairharpy_zb", None)
    if old and old.get("timer"):
        _u32.KillTimer(None, old["timer"])
    cb = _TIMERPROC(_tick)
    tid = _u32.SetTimer(None, 0, 500, cb)
    builtins._hairharpy_zb = {"ver": VERSION, "timer": tid, "cb": cb, "busy": False}
    try:                                                 # (HairHarpy's sign that the plugin runs in this ZBrush)
        os.makedirs(ROOT, exist_ok=True)
        with open(os.path.join(ROOT, "zbrush_plugin_%d.alive" % os.getpid()), "w") as f:
            f.write(str(VERSION))
    except OSError:
        pass


# ---------------------------------------------------------------- ZBrush -> HairHarpy
def _export_active():
    """The active SubTool exported into the inbox -> its name ('' - not exported)."""
    name = _safe(_subtool_name())
    level = None                                         # (one HairHarpy sent: its lowest level - the points it was sent with)
    if _subtool_name() in _names():
        try:
            if zbc.get_max("Tool:Geometry:SDiv") > 1:
                level = zbc.get("Tool:Geometry:SDiv")
                zbc.set("Tool:Geometry:SDiv", 1)
        except Exception:
            level = None
    os.makedirs(TMP, exist_ok=True)
    os.makedirs(INBOX, exist_ok=True)
    tmp = os.path.join(TMP, name + ".obj")
    if os.path.exists(tmp):
        os.remove(tmp)
    zbc.set_next_filename(tmp)
    if _subtool_name() in _names():                      # (one HairHarpy sent: in the numbers it was sent in)
        with _Plain():
            zbc.press("Tool:Export")
    else:
        zbc.press("Tool:Export")
    if level is not None:
        zbc.set("Tool:Geometry:SDiv", level)
    if not os.path.isfile(tmp) or os.path.getsize(tmp) == 0:
        return ""
    os.replace(tmp, os.path.join(INBOX, name + ".obj"))  # (whole at once: HairHarpy never sees half a file)
    return name


def send_back(*_):
    """Every SubTool HairHarpy sent - at its lowest level (the points as sent: the hair's shape is read by them) - back."""
    if not _check():
        return
    names = _names()
    # (what the last job brought - HairHarpy keeps that one sending; older ones are not taken back)
    jobs = [v.get("job", "") for v in names.values() if isinstance(v, dict)]
    last = max(jobs) if jobs else ""
    if last:
        names = {k: v for k, v in names.items() if isinstance(v, dict) and v.get("job", "") == last}
    # (the braids and profile modifiers came to be looked at: HairHarpy builds them itself - they are not sent back)
    names = {k: v for k, v in names.items() if not (isinstance(v, dict) and v.get("kind") == "view")}
    count = zbc.get_subtool_count()
    if not names or count == 0:
        zbc.message_ok("Nothing here came from HairHarpy.\n\nSend from HairHarpy first: Bridge -> ZBrush -> Send.", "HairHarpy")
        return
    was = zbc.get_active_subtool_index()
    stamp = time.strftime("%Y%m%d_%H%M%S")
    work = os.path.join(INBOX, "ret_%s.part" % stamp)
    os.makedirs(work, exist_ok=True)
    items = []
    for i in range(count):
        n = _subtool_name(i)
        if n not in names:
            continue
        level = None
        try:
            if zbc.get_max("Tool:Geometry:SDiv") > 1:
                level = zbc.get("Tool:Geometry:SDiv")
                zbc.set("Tool:Geometry:SDiv", 1)
        except Exception:
            level = None
        f = os.path.join(work, _safe(n) + ".obj")
        zbc.set_next_filename(f.replace("\\", "/"))
        with _Plain():
            zbc.press("Tool:Export")
        if level is not None:
            zbc.set("Tool:Geometry:SDiv", level)
        if os.path.isfile(f) and os.path.getsize(f) > 0:
            k = names.get(n, "")
            items.append({"name": n, "file": os.path.basename(f), "kind": k.get("kind", "") if isinstance(k, dict) else k})
    zbc.select_subtool(was)
    if not items:
        zbc.message_ok("None of HairHarpy's SubTools is in the active tool.", "HairHarpy")
        return
    with open(os.path.join(work, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump({"objects": items, "from": "ZBrush"}, f)
    os.replace(work, os.path.join(INBOX, "ret_%s" % stamp))   # (whole at once)


def send_subtool(*_):
    if not _check():
        return
    name = _export_active()
    if not name:
        zbc.message_ok("The SubTool could not be exported.", "HairHarpy")


def send_visible(*_):
    if not _check():
        return
    count = zbc.get_subtool_count()
    if count == 0:
        zbc.message_ok("No SubTools to send.", "HairHarpy")
        return
    was = zbc.get_active_subtool_index()
    sent = []
    for i in range(count):
        zbc.select_subtool(i)
        if zbc.get_subtool_status() & 0x01:              # (visible)
            name = _export_active()
            if name:
                sent.append(name)
    zbc.select_subtool(was)
    if not sent:
        zbc.message_ok("No visible SubTool could be exported.", "HairHarpy")


def create_palette():
    palette = "Zplugin" if zbc.exists("Zplugin") else "ZScript"
    menu = f"{palette}:HairHarpy"
    if zbc.exists(menu):
        # (made by this version: kept; by another - its buttons call that version's code: made again)
        if getattr(builtins, "_hairharpy_zb_palette", None) == VERSION and zbc.exists(f"{menu}:Send to HairHarpy"):
            return
        zbc.delete_interface_item(menu)
    zbc.add_subpalette(menu, 0)
    zbc.add_button(f"{menu}:Send to HairHarpy", "Every SubTool HairHarpy sent, back to HairHarpy at its lowest subdivision level: the changed meshes are updated there, the hair takes its new shape.", send_back, False, 1)
    zbc.add_button(f"{menu}:SubTool as mesh", "The active SubTool into HairHarpy's open scene. One HairHarpy sent goes back as Send to HairHarpy takes it (updated there); any other comes as a mesh (its current level, with its polypaint; sent again - replaced).", send_subtool, False, 0.5)
    zbc.add_button(f"{menu}:Visible as meshes", "Every visible SubTool, the same way: those HairHarpy sent go back to their objects, the others come as meshes.", send_visible, False, 0.5)
    builtins._hairharpy_zb_palette = VERSION


# (made whichever way ZBrush runs this file - as its main script, imported as a plugin, or loaded by HairHarpy)
try:
    create_palette()
except Exception as e:                                    # (in ZBrush's Python output, if anything is off)
    print("HairHarpy plugin:", e)
try:
    _start_timer()
except Exception as e:
    print("HairHarpy plugin timer:", e)
