# Can I trust the installer?

HairHarpy is made by one person. A code-signing certificate costs hundreds of dollars a year, so the installer and the
program are **not signed**. Because of that, Windows SmartScreen shows "Windows protected your PC" the first time you
run them. That warning means "unknown publisher", not "a virus was found".

You don't have to take our word for anything. This page lists what you can check yourself, from a quick look to
building the program from source.

## 1. Check that the file is the one we published (1 minute)

Every release has a `SHA256SUMS.txt` file next to the downloads. Compare it with the hash of the file you downloaded:

```powershell
Get-FileHash "HairHarpy-<version>-Setup.exe" -Algorithm SHA256
```

(Use the name of the file you downloaded. The 2.0.0 installer is `HairHarpy.Setup.2.0.0.exe`; GitHub put the dots in
place of spaces. Later installers are named `HairHarpy-<version>-Setup.exe`. On Linux: `sha256sum -c SHA256SUMS-linux.txt`.)

The hash must match the line in `SHA256SUMS.txt` exactly. If it doesn't, the file was changed or damaged on the way:
don't run it.

## 2. Scan it (1 minute)

Upload the installer to [VirusTotal](https://www.virustotal.com/) — it checks the file with about 70 antivirus engines.
The release notes link the report for each release. An unsigned program from a small author usually gets a few
detections from smaller engines that judge by machine learning or by how new and rare a file is: "Unsafe",
"Malicious", "ml.score", or a "name" that is just the file's hash. The 2.0.0 installer got 6 of 64 of this kind, with
every major engine clean. That is common for new unsigned files and fades as more people download them. A named threat
from several major engines (Microsoft, Kaspersky, ESET, Bitdefender and the like) is not.

## 3. Don't install anything: use the portable version

`HairHarpy-<version>-portable.zip` is the same program without an installer. Unpack it anywhere and run
`HairHarpy.exe`. It doesn't touch the registry outside its own settings key (see below) and doesn't create shortcuts.
To remove it, delete the folder and, if you want, its settings (section 5).

## 4. Read the code, or build it yourself

The full source code is in this repository. Everything the release does is built from it:

- `src/` — the program (C++ / Qt / Vulkan);
- `installer/src/` — the installer and the uninstaller (C#, about 600 lines: easy to read in full);
- `installer/build-installer.ps1` — the script that packs the release.

[BUILDING.md](BUILDING.md) explains how to build the program and the installer on your own computer with free tools.
Your build is a program you made yourself from code you can read. You don't have to trust our files at all.

## 5. What the installer and the program do on your computer

**The installer**
- Needs no administrator rights and asks for none. It installs into a folder in your user profile (by default
  `Documents\HairHarpy`).
- Writes only:
  - the program folder you chose (`System\` — the program, its libraries, your Projects, Presets, Autosaves;
    `Uninstall.exe`; a shortcut);
  - a Start menu shortcut and a desktop shortcut, if you tick them;
  - these registry keys, all in your own user's part of the registry (`HKEY_CURRENT_USER`):
    - `Software\HairHarpy` — the install folder, the version, your choices in the installer;
    - `Software\Microsoft\Windows\CurrentVersion\Uninstall\HairHarpy` — the entry in "Installed apps";
    - `Software\Classes\.hairmesh`, `Software\Classes\HairHarpy.Project`, `Software\Classes\Applications\HairHarpy.exe` —
      opening `.hairmesh` projects with a double-click, if you tick it.
- Doesn't install services, drivers, scheduled tasks, startup entries or background processes. Doesn't touch system
  folders.
- `Uninstall.exe` removes the folder, the shortcuts and the keys above. It warns you first if your projects are inside.

**The program**
- **Doesn't connect to the internet by itself.** No telemetry, no statistics, no accounts.
- **The update check** is the one exception, and it is yours to start: **Check for updates** in the start screen's
  bottom left corner, or **Check for updates automatically** beside it (off by default; then at most once a day, at the
  start). It is one HTTPS request to `api.github.com/repos/Rackta/HairHarpy/releases/latest` that reads the number and
  the notes of the latest release. It sends nothing about you or your work: GitHub sees only what any request carries —
  your IP address and `HairHarpy/<version>` as the program's name. Nothing is downloaded or installed: a newer version
  is shown with a link to its page, which opens in your browser only when you click it.
- **Translate under the pointer** (in **⚙ Interface ▾**) is the other exception, also yours to turn on: it is off by
  default, and turning it on first tells you it needs the internet. Then, when you press its key (F1) over a button, a
  menu item or a label, the text there is shown in the language you picked. Text the program has a ready translation of
  (a volunteer's file in `Documents/HairHarpy Translations`, a built-in one, or the program's built-in machine
  translation of its own text — Japanese, Korean, Chinese, Vietnamese, Thai, Indonesian, Russian, Ukrainian, French,
  German) is shown from it, with no
  connection. Any other text — **only the text under the pointer, only at that key press** — goes to the service picked
  next to the language: **Built-in only** sends nothing at all; **Google Translate** (the default) sends it over HTTPS to
  Google Translate's web service (`translate.googleapis.com`); **DeepL** and **Claude** are used only with your own key,
  and send it to `api.deepl.com` / `api-free.deepl.com` or to Anthropic's `api.anthropic.com` (model `claude-opus-5-5`,
  with a short note that the text is HairHarpy's interface). The service sees the text and your IP address (and your
  key, which is how it bills you); nothing about you or your project goes with it. Your key is kept in the settings
  encrypted for your Windows user (Windows' own DPAPI — another user or computer cannot read it; on Linux it is stored
  as is in the settings file), and **Forget the key** removes it. The translations received are kept in
  `%APPDATA%\Catarackta\HairHarpy\HoverTranslate` and never asked for again. While it is off, nothing is sent.
- Its only other network use is **Bridge → Send**: when you press it, the meshes go over HTTP to `127.0.0.1` — your own
  computer — where the Blender or Maya bridge add-on receives them. Nothing leaves your computer.
- The chimera button in the viewport's corner (the author's site), "Join them" under the list of supporters (the support
  page), the art in the start screen's corner (its artist's page on X) and the links in the FAQ open in your browser **only when you click them**. The list of
  supporters is built into the program and updated with each release: nothing is downloaded to show it.
- It starts other programs only when you ask it to: RizomUV (UV editing, the path you set), itself (Reload) and, in
  the Paint room, the editor you send a layer, the view or a mesh to with the Bridge panel's buttons — Photoshop, Krita,
  PaintTool SAI, 3D-Coat or another program whose path you set. Unless you set the path, it looks for these editors by
  folder name in `Program Files`.
- It reads the screen outside its own window in one case only: the Paint room's pipette with **From: The screen** chosen
  takes the colour of the single pixel under the pointer when you press `V`. Nothing else of the screen is read and
  nothing of it is kept or written. With the other pipette settings (the default) the screen is not read at all.
- It reads the clipboard only when you paste (Ctrl+V or a Paste button: a picture for a reference or a canvas, a camera
  position) and writes to it only when you press a command that copies something (the camera position, the selection's
  description). Stopping a session recording puts the path of its folder there.
- It writes:
  - the files you save or export, where you save them. Two folders can appear next to a saved project file: the Paint
    room's layers in `<project file>.paint`, and meshes kept as files of their own in `<project name>_files`;
  - **only when you press "Unload to files…" in a group's settings**: that group's meshes as `.pmesh` files in a folder
    `<group name>_meshes`, made in the place you pick. They are written again only when you answer "Write the files" on
    saving, or choose "Write the changes into the files" or "Unload the new meshes too". "Load back into the project"
    doesn't delete them;
  - autosaves, presets and projects into `System\` in the program folder (the portable version:
    `%APPDATA%\Catarackta\HairHarpy`);
  - a copy of unsaved work, so that it can be restored after a crash: `recovery.hairmesh` in
    `%APPDATA%\Catarackta\HairHarpy`, written about once a minute while there are unsaved changes and removed when you
    save or discard them;
  - its settings into `HKEY_CURRENT_USER\Software\Catarackta\HairHarpy`;
  - your own brushes (the ones you keep or import from an ABR file) into `%APPDATA%\Catarackta\HairHarpy\Brushes`;
  - with Translate under the pointer turned on, the translations the service sent: `%APPDATA%\Catarackta\HairHarpy\HoverTranslate\<language>.json`
    (Google's; DeepL's and Claude's are `deepl-<language>.json` and `claude-<language>.json`), and your DeepL / Claude key, if you
    entered one, encrypted, in the settings below;
  - the alphas you add in the Paint room's brush panel: copies of the pictures you pick, in
    `Documents\HairHarpy Brushes\Alphas` (the program also reads a brush preset pack from `Documents\HairHarpy Brushes`,
    if you put one there, and never changes it);
  - a picture you paste or drop into the Paint room's Reference panel: `Documents\HairHarpy References\pasted_<time>.png`;
  - the braid presets you make yourself, when you save one: the segments' shapes in
    `Documents\HairHarpy Presets\braid_segments.json`, your own braid presets in `Documents\HairHarpy Presets\braid_types.json`;
  - exchange files for RizomUV into `%TEMP%\HairHarpy`, when you send a mesh there;
  - exchange files of the Paint room's Bridge into `%TEMP%\HairHarpyBridge`, when you send something to Photoshop,
    Krita, SAI or 3D-Coat: the layer or the view as a PNG or PSD, the UV islands' map, for 3D-Coat the mesh as an OBJ
    with its maps. The program watches these files — and the "return folder", if you chose one — to take back what you
    save in the editor;
  - small pictures of your favourite alphas into `%TEMP%\HairHarpyAlphas`, when you open the alpha ring;
  - **only when outliner rows are dragged into another open HairHarpy**: the dragged items as a file in `%TEMP%\HairHarpy\Drag`,
    written at the moment that program asks for them; the program that takes them in deletes the file once it has read it;
  - **only while Bridge → ZBrush → "Receive from ZBrush" is on**: the folder `%LOCALAPPDATA%\HairHarpy\ZBrush` with
    `running_<process id>.pid` (the ZBrush plugin's sign that the program is open; removed when it closes) and `inbox\`,
    where the plugin puts the SubTools you send from ZBrush — each is loaded into the open scene and its file deleted
    (with GoZ: a copy of GoZ's object list, `goz_list_*.txt`, whose `.GoZ` files are turned into OBJ files there first);
  - **only when you send to ZBrush by GoZ (ZBrush 2021–2025) or press Bridge → ZBrush → "Register HairHarpy in GoZ"**:
    GoZ's own files in `C:\Users\Public\Pixologic`, as every GoZ program writes them — `GoZApps\HairHarpy\` with
    `GoZ_Info.txt`, `GoZ_Config.txt` (the path of `HairHarpy.exe`) and `GoZBrushToHairHarpy.bat`, the command ZBrush
    runs when its GoZ button sends to HairHarpy (a few lines you can read: it copies GoZ's object list into the `inbox`
    above and starts HairHarpy if it is not running); on a send, the objects as `.GoZ` files (and empty `.ztn` ones) in
    GoZ's project folder (`GoZProjects\Default` unless GoZ names another), `GoZBrush\GoZ_ObjectList.txt` and
    `GoZBrush\GoZ_Application.txt`; then ZBrush is started with GoZ's own script `GoZBrushFromAppScript.zsc` (a ZBrush
    already running takes it). Remove `GoZApps\HairHarpy` to take HairHarpy out of GoZ;
  - **only when you press Bridge → ZBrush → "Install the plugin in ZBrush"**: the plugin file into
    `%LOCALAPPDATA%\HairHarpy\ZBrush\plugin` and that folder added to the `ZBRUSH_PLUGIN_PATH` variable of your user's
    environment (`HKEY_CURRENT_USER\Environment`), so ZBrush loads the plugin when it starts;
  - **only while a session is being recorded** (the **● Rec** button, pressed again to stop — or from the program's
    start to its end, if you yourself have put the settings file `Documents\HairHarpy Sessions\recorder.json` with
    `"auto": true`; there is no such file by default): a folder `Documents\HairHarpy Sessions\session_<date>` (or in the
    folder that settings file names) with a log of the session:
    - the tools, actions, buttons, menu items, lists and sliders you used; the keys pressed in the program's windows
      (so also what you type into its fields — a layer's name, for one) and how long a key was held;
    - every mouse press and release with its place in the program's window and the part of the window under it, the
      pointer's path inside the program's windows and the pen's pressure;
    - the room's settings as they change (in the Paint room: the tool, the drawing mode, the layer's name, the UV set,
      the brush's size, opacity and colour);
    - presses on buttons that are switched off; the program's own warnings (Qt's messages); every two seconds the
      processor's load, the program's share of it and the program's memory;
    - how long the program's operations took (a stroke, an undo, a save, a room opened), how many frames a second it
      drew, the moments the window froze and the names of the functions (the program's own, Qt's and the system's) it stood in at such a moment;
    - the list of the program's actions with their keys, the system's and desktop's names and the Qt version, the
      program's messages, the project's name and path, the camera, the names and polygon counts of the selected and
      shown meshes;
    - your notes (**✎ Note** / F9): your text, the tags you tick and a picture of the program's window with your drawing
      over it;
    - **pictures of the program's window every few seconds — only if that settings file asks for them**
      (`"frames": true`);
    - when the Topology room's Scissors refuse a cut: the active mesh's vertex positions and polygons (meshes of up to
      20 000 vertices) with the selection and the reason, once per selection — so the very case can be run again.

    No other mesh data and no other files go into it; the recording reads nothing outside the program's own windows;
  - **only while the separate Stroke Recorder is running on the same computer** (the author's own development tool
    `stroke_rec.exe`; it is not part of the program and not installed or shipped with it — someone starts it by hand; it signals
    that it runs by the file `Documents\HairHarpy Sessions\stroke_rec.json`): the file `hairharpy_trace.jsonl` in the
    recorder's session folder, which that file names — every pen and mouse event the Paint room's views got (its place
    on the screen, pressure, tilt, buttons, time), each stroke's brush settings and colour, the points the stroke went
    through and every dab the brush laid (its place on the texture, size, angle, pressure, flow, opacity, colour). The
    program checks for that file about once a second and writes nothing when it is missing or older than a few seconds;
  - **if the program crashes**: a crash dump `crash_<time>.dmp` into `Documents\HairHarpy Sessions` (into the session's
    folder while recording). It is a snapshot of the program's memory at that moment, so it can hold parts of the open
    project.

  The program sends none of this anywhere. The folder appears only when something is written into it; you decide
  whether to send a session folder to the author, and you can delete it at any time.

- The checks used in development are off unless you yourself start the program with their command-line options
  (`--shot`, `--events`) or set one of the `HM_…` environment variables. They write pictures and logs into the file you
  name or into `%TEMP%`, and keep their settings apart, in `HKEY_CURRENT_USER\Software\Catarackta\HairHarpyCheck`.

**The bridge add-ons** (optional, `resources/bridge/`) are plain Python files you can read before installing. The
Blender add-on listens on `127.0.0.1` only. The Maya bridge copies itself into your Maya scripts folder and adds one
line to `userSetup.py` so it starts with Maya — the file says so at its top. The ZBrush plugin (`hairharpy_zbrush.py`) only exports
the SubTool you send into the `inbox` folder above — no network; its top says how to remove it.

## 6. Checking it yourself while it runs

If you want to see it with your own eyes:
- [Process Monitor](https://learn.microsoft.com/sysinternals/downloads/procmon) shows every file and registry key the
  installer and the program touch;
- [TCPView](https://learn.microsoft.com/sysinternals/downloads/tcpview) or Resource Monitor → Network shows that the
  program makes no internet connections — apart from the update check, when you press it or have ticked it, and
  Translate under the pointer, when you have turned it on and press its key;
- Windows Firewall can block `HairHarpy.exe` from the network entirely. The program works the same, only Bridge →
  Send stops (it needs the local connection to Blender or Maya), the update check says it could not reach GitHub, and
  Translate under the pointer shows only the ready and built-in translations.

## 7. Linux

The Linux files (`HairHarpy-<version>-x86_64.AppImage`, `HairHarpy-<version>-linux-x86_64.tar.gz`) are built on
GitHub from this repository by [`.github/workflows/linux.yml`](.github/workflows/linux.yml) with
`installer/linux/build-linux.sh`; the full build log is public on the repository's **Actions** page. Check the hashes
with `sha256sum -c SHA256SUMS-linux.txt`.

- Neither needs root. The **AppImage** is the program in one file: run it, delete it to remove it.
- The AppImage carries update information (`gh-releases-zsync|Rackta|HairHarpy|latest|…`), and each release has its
  `.AppImage.zsync` next to it. HairHarpy itself never reads it: only an updater you run yourself (AppImageUpdate,
  Gear Lever and the like) uses it, to download the newest release from this repository's Releases page.
- The **tar.gz** is the same program as a folder. Its `install.sh` (a short shell script, read it first) writes only:
  the program folder (by default `~/.local/share/HairHarpy`), a menu entry `~/.local/share/applications/hairharpy.desktop`,
  its icon `~/.local/share/icons/hicolor/256x256/apps/hairharpy.png` and, for opening `.hairmesh` files,
  `~/.local/share/mime/packages/hairharpy.xml`. `uninstall.sh` removes exactly these.
- The program behaves as described in section 5, with Linux places: settings in `~/.config/Catarackta/HairHarpy.conf`;
  projects, presets, autosaves, the recovery copy, your brushes and the received translations in `~/.local/share/Catarackta/HairHarpy`; exchange
  files in `/tmp/HairHarpy`, `/tmp/HairHarpyBridge` and `/tmp/HairHarpyAlphas`; the ZBrush bridge's folder, if you
  switch it on, is `~/HairHarpy/ZBrush`, and no environment variable is set; session recordings in `~/Documents/HairHarpy Sessions` (in `~/HairHarpy Sessions` where there is no Documents folder). The Linux build writes no crash dumps.
- To see it yourself: `strace -f -e trace=network` or `ss -tp` show that its only connections are the bridge's
  `127.0.0.1`, the update check to `api.github.com` (only when you press it or have ticked it) and Translate under the
  pointer to the service you picked — `translate.googleapis.com`, DeepL or `api.anthropic.com` (only when you have turned
  it on and press its key; none with Built-in only).

## Questions

If something here doesn't match what you see, please open an issue in this repository. A wrong statement on this page
is a bug, and we'll fix it.
