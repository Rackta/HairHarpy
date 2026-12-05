// GoZ (GoZ.h). The .GoZ file: "GoZb 1.0 ZBrush GoZ Binary" and six dots, then blocks — a 4-byte tag, a 4-byte length
// (the whole block, its 16 bytes of head included), an 8-byte count, the data — little-endian, ended by 16 zero bytes:
// 0x0001 the name ("GoZMesh_<name>", ended by a zero), 0x1389 flags, 0x2711 points (3 floats), 0x4E21 faces (4 indices;
// a triangle's 4th 0xFFFFFFFF), 0x61A9 UVs (4 corners × u, v a face), 0x88B9 polypaint (B, G, R, 0 a point),
// 0x9C41 polygroups (a 16-bit id a face); others (mask, creases, maps, material) — skipped by their length.
#include "app/GoZ.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace hm::goz {

namespace {
constexpr char MAGIC[] = "GoZb 1.0 ZBrush GoZ Binary";
constexpr quint32 T_NAME = 0x0001, T_FLAGS = 0x1389, T_POINTS = 0x2711, T_FACES = 0x4E21, T_UV = 0x61A9, T_PAINT = 0x88B9, T_GROUPS = 0x9C41;
constexpr quint32 NONE = 0xFFFFFFFFu;

void put32(QByteArray& b, quint32 v) { char c[4]; for (int i = 0; i < 4; i++) c[i] = char((v >> (8 * i)) & 0xff); b.append(c, 4); }
void put64(QByteArray& b, quint64 v) { put32(b, quint32(v & 0xffffffffu)); put32(b, quint32(v >> 32)); }
void putF(QByteArray& b, float f) { quint32 v; std::memcpy(&v, &f, 4); put32(b, v); }
void head(QByteArray& b, quint32 tag, quint64 bytes, quint64 count) { put32(b, tag); put32(b, quint32(bytes + 16)); put64(b, count); }
quint32 get32(const char* p) { quint32 v = 0; for (int i = 0; i < 4; i++) v |= quint32(quint8(p[i])) << (8 * i); return v; }
quint64 get64(const char* p) { return quint64(get32(p)) | (quint64(get32(p + 4)) << 32); }
float getF(const char* p) { const quint32 v = get32(p); float f; std::memcpy(&f, &v, 4); return f; }

// a polygroup's id from its place: ids far apart (ZBrush colours a polygroup by its id), never 0 or 65504 (no group)
quint16 groupId(int i) { quint32 v = (quint32(i) + 1) * 40503u % 65521u; if (v == 0 || v == 65504) v = 4093; return quint16(v); }

bool writeAll(const QString& path, const QByteArray& data, QString* err) {
  QSaveFile f(path); if (!f.open(QIODevice::WriteOnly)) { if (err) *err = f.errorString(); return false; }
  f.write(data); if (!f.commit()) { if (err) *err = f.errorString(); return false; } return true;
}
QString exe() { return QDir::toNativeSeparators(QCoreApplication::applicationFilePath()); }

#ifdef _WIN32
bool elevated(HANDLE proc) {
  HANDLE t = nullptr; if (!OpenProcessToken(proc, TOKEN_QUERY, &t)) return false;
  TOKEN_ELEVATION e{}; DWORD n = 0; const bool r = GetTokenInformation(t, TokenElevation, &e, sizeof e, &n) && e.TokenIsElevated; CloseHandle(t); return r;
}
// the running ZBrush (its window) — and whether it runs as administrator while this program does not: Windows drops what
// a program with fewer rights hands it (05.12: a ZBrush started from a Maxon App running as administrator)
bool zbrushAbove(HWND* win, const QString& exe) {
  struct C { std::vector<HWND> hs; } c;
  EnumWindows([](HWND h, LPARAM l) -> BOOL { wchar_t cls[64]; if (!GetClassNameW(h, cls, 64) || wcscmp(cls, L"ZBrush") != 0 || !IsWindowVisible(h)) return TRUE;
    reinterpret_cast<C*>(l)->hs.push_back(h); return TRUE; }, reinterpret_cast<LPARAM>(&c));
  if (win) *win = nullptr;
  for (HWND h : c.hs) {                                        // (the window of that ZBrush.exe — another version is not the one)
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); if (!p) continue;
    wchar_t buf[1024]; DWORD n = 1024; QString path; if (QueryFullProcessImageNameW(p, 0, buf, &n)) path = QString::fromWCharArray(buf, int(n));
    if (QDir::cleanPath(QDir::fromNativeSeparators(path)).compare(QDir::cleanPath(QDir::fromNativeSeparators(exe)), Qt::CaseInsensitive) != 0) { CloseHandle(p); continue; }
    const bool up = elevated(p); CloseHandle(p);
    if (win) *win = h;
    return up && !elevated(GetCurrentProcess());
  }
  return false;
}
#endif
}  // namespace

QString publicDir() {
  QString p = qEnvironmentVariable("PUBLIC"); if (p.isEmpty()) p = "C:/Users/Public";
  return QDir(QDir::fromNativeSeparators(p)).filePath("Pixologic");
}

QString projectDir() {
  QFile f(QDir(publicDir()).filePath("GoZBrush/GoZ_ProjectPath.txt"));
  QString p; if (f.open(QIODevice::ReadOnly)) p = QString::fromLocal8Bit(f.readAll()).trimmed();
  if (p.isEmpty() || !QFileInfo(p).isDir()) p = QDir(publicDir()).filePath("GoZProjects/Default");
  p = QDir::toNativeSeparators(p); if (!p.endsWith('\\')) p += '\\';
  return p;
}

bool usesPython(const QString& zbrushExe) {
  if (zbrushExe.isEmpty()) return false;
  return !QDir(QFileInfo(zbrushExe).absolutePath()).entryList({"python3*.dll"}, QDir::Files).isEmpty();
}

bool objToGoz(const QByteArray& obj, const QString& name, const QString& gozPath, QString* err) {
  std::vector<std::array<float, 3>> P, C; std::vector<std::array<float, 2>> UV;
  struct Face { std::vector<int> v, t; int g; };
  std::vector<Face> F; std::map<QByteArray, int> groups; int curG = -1; bool anyG = false, allUV = true;
  auto num = [](const QByteArray& w) { return w.toFloat(); };
  for (const QByteArray& raw : obj.split('\n')) {
    const QByteArray l = raw.trimmed(); if (l.isEmpty() || l[0] == '#') continue;
    const QList<QByteArray> w = l.simplified().split(' ');
    if (w[0] == "v" && w.size() >= 4) {
      P.push_back({num(w[1]), num(w[2]), num(w[3])});
      if (w.size() >= 7) C.push_back({num(w[4]), num(w[5]), num(w[6])});
    } else if (w[0] == "vt" && w.size() >= 3) UV.push_back({num(w[1]), num(w[2])});
    else if (w[0] == "g") { const QByteArray g = w.size() > 1 ? l.mid(2).trimmed() : QByteArray("default");
      auto r = groups.emplace(g, int(groups.size())); curG = r.first->second; anyG = true; }
    else if (w[0] == "f" && w.size() >= 4) {
      Face f; f.g = curG;
      for (int k = 1; k < w.size(); k++) {
        const QList<QByteArray> c = w[k].split('/');
        int vi = c[0].toInt(); vi = vi < 0 ? int(P.size()) + vi : vi - 1;
        int ti = c.size() > 1 && !c[1].isEmpty() ? c[1].toInt() : 0; ti = ti < 0 ? int(UV.size()) + ti : ti - 1;
        if (ti < 0) allUV = false;
        f.v.push_back(vi); f.t.push_back(ti);
      }
      F.push_back(std::move(f));
    }
  }
  // (more corners than 4: a fan of triangles — HairHarpy's sends have their n-gons split already)
  struct Rec { std::array<int, 4> v, t; int g; };
  std::vector<Rec> R;
  for (const Face& f : F) {
    const int n = int(f.v.size());
    if (n == 3 || n == 4) { Rec r{{f.v[0], f.v[1], f.v[2], n == 4 ? f.v[3] : -1}, {f.t[0], f.t[1], f.t[2], n == 4 ? f.t[3] : -1}, f.g}; R.push_back(r); }
    else for (int i = 1; i + 1 < n; i++) R.push_back({{f.v[0], f.v[size_t(i)], f.v[size_t(i) + 1], -1}, {f.t[0], f.t[size_t(i)], f.t[size_t(i) + 1], -1}, f.g});
  }
  for (const Rec& r : R) for (int k = 0; k < 4; k++) {
    if (r.v[size_t(k)] >= int(P.size()) || (k < 3 && r.v[size_t(k)] < 0)) { if (err) *err = QObject::tr("a face refers to a point the file doesn't have"); return false; }
    if (allUV && (k < 3 || r.v[3] >= 0) && (r.t[size_t(k)] < 0 || r.t[size_t(k)] >= int(UV.size()))) allUV = false;
  }
  if (P.empty() || R.empty()) { if (err) *err = QObject::tr("no faces"); return false; }

  QByteArray b; b.reserve(int(64 + P.size() * 16 + R.size() * 52));
  b.append(MAGIC); b.append("......");
  const QByteArray nm = "GoZMesh_" + name.toLatin1() + '\0';
  head(b, T_NAME, quint64(nm.size()), 1); b.append(nm);
  head(b, T_FLAGS, 4, 1); put32(b, 0);
  head(b, T_POINTS, P.size() * 12, P.size());
  for (const auto& p : P) { putF(b, p[0]); putF(b, -p[1]); putF(b, -p[2]); }   // (HairHarpy's Y up → GoZ's Y down: Y and Z negated)
  head(b, T_FACES, R.size() * 16, R.size());
  for (const Rec& r : R) for (int k = 0; k < 4; k++) put32(b, r.v[size_t(k)] < 0 ? NONE : quint32(r.v[size_t(k)]));
  if (allUV && !UV.empty()) {
    head(b, T_UV, R.size() * 32, R.size());
    for (const Rec& r : R) for (int k = 0; k < 4; k++) {
      if (r.v[size_t(k)] < 0) { putF(b, 0); putF(b, 1); continue; }
      const auto& t = UV[size_t(r.t[size_t(k)])]; putF(b, t[0]); putF(b, 1 - t[1]); }
  }
  if (C.size() == P.size()) {
    head(b, T_PAINT, P.size() * 4, P.size());
    auto byte = [](float x) { return char(std::clamp(int(std::lround(x * 255)), 0, 255)); };
    for (const auto& c : C) { const char q[4] = {byte(c[2]), byte(c[1]), byte(c[0]), 0}; b.append(q, 4); }
  }
  if (anyG) {
    head(b, T_GROUPS, R.size() * 2, R.size());
    for (const Rec& r : R) { const quint16 id = r.g < 0 ? 65504 : groupId(r.g); const char q[2] = {char(id & 0xff), char(id >> 8)}; b.append(q, 2); }
  }
  b.append(QByteArray(16, '\0'));
  return writeAll(gozPath, b, err);
}

QByteArray gozToObj(const QString& gozPath, QString* meshName, double scale) {
  QFile f(gozPath); if (!f.open(QIODevice::ReadOnly)) return {};
  const QByteArray all = f.readAll(); const char* d = all.constData(); const qint64 n = all.size();
  if (n < 32 || !all.startsWith("GoZb")) return {};
  std::vector<std::array<float, 3>> P; std::vector<std::array<quint32, 4>> F; std::vector<std::array<float, 8>> UV;
  std::vector<std::array<quint8, 3>> C; std::vector<quint16> G; QString name;
  qint64 at = 32;
  while (at + 8 <= n) {
    const quint32 tag = get32(d + at); if (tag == 0) break;
    const quint32 len = get32(d + at + 4); if (len < 8 || at + len > n) break;
    const char* q = d + at + 16; const qint64 body = qint64(len) - 16; const quint64 cnt = len >= 16 ? get64(d + at + 8) : 0;
    if (tag == T_NAME && body > 0) { QByteArray s(q, int(body)); s = s.left(s.indexOf('\0') < 0 ? s.size() : s.indexOf('\0')); if (s.startsWith("GoZMesh_")) s = s.mid(8); name = QString::fromUtf8(s); }
    else if (tag == T_POINTS) { const quint64 m = std::min<quint64>(cnt, quint64(body / 12)); P.resize(size_t(m)); for (quint64 i = 0; i < m; i++) P[size_t(i)] = {float(getF(q + i * 12) * scale), float(-getF(q + i * 12 + 4) * scale), float(-getF(q + i * 12 + 8) * scale)}; }
    else if (tag == T_FACES) { const quint64 m = std::min<quint64>(cnt, quint64(body / 16)); F.resize(size_t(m)); for (quint64 i = 0; i < m; i++) for (int k = 0; k < 4; k++) F[size_t(i)][size_t(k)] = get32(q + i * 16 + k * 4); }
    else if (tag == T_UV) { const quint64 m = std::min<quint64>(cnt, quint64(body / 32)); UV.resize(size_t(m)); for (quint64 i = 0; i < m; i++) for (int k = 0; k < 8; k++) UV[size_t(i)][size_t(k)] = getF(q + i * 32 + k * 4); }
    else if (tag == T_PAINT) { const quint64 m = std::min<quint64>(cnt, quint64(body / 4)); C.resize(size_t(m)); for (quint64 i = 0; i < m; i++) C[size_t(i)] = {quint8(q[i * 4 + 2]), quint8(q[i * 4 + 1]), quint8(q[i * 4])}; }
    else if (tag == T_GROUPS) { const quint64 m = std::min<quint64>(cnt, quint64(body / 2)); G.resize(size_t(m)); for (quint64 i = 0; i < m; i++) G[size_t(i)] = quint16(quint8(q[i * 2]) | (quint8(q[i * 2 + 1]) << 8)); }
    at += len;
  }
  if (P.empty() || F.empty()) return {};
  if (meshName) *meshName = name;
  const bool uv = UV.size() == F.size(), col = C.size() == P.size(), grp = G.size() == F.size();
  QByteArray o; o.reserve(int(P.size() * 40 + F.size() * 40));
  o += "# from ZBrush (GoZ)\n";
  auto fx = [](float v) { return QByteArray::number(double(v), 'g', 9); };
  for (size_t i = 0; i < P.size(); i++) {
    o += "v " + fx(P[i][0]) + ' ' + fx(P[i][1]) + ' ' + fx(P[i][2]);
    if (col) o += ' ' + QByteArray::number(C[i][0] / 255.0, 'g', 4) + ' ' + QByteArray::number(C[i][1] / 255.0, 'g', 4) + ' ' + QByteArray::number(C[i][2] / 255.0, 'g', 4);
    o += '\n';
  }
  if (uv) for (const auto& u : UV) for (int k = 0; k < 4; k++) o += "vt " + fx(u[size_t(k * 2)]) + ' ' + fx(1 - u[size_t(k * 2 + 1)]) + '\n';
  int curG = -1;
  for (size_t i = 0; i < F.size(); i++) {
    if (grp && G[i] != curG) { curG = G[i]; o += "g Group_" + QByteArray::number(curG) + '\n'; }
    const int cn = F[i][3] == NONE ? 3 : 4; bool ok = true; for (int k = 0; k < cn; k++) ok = ok && F[i][size_t(k)] < P.size();
    if (!ok) continue;
    o += 'f';
    for (int k = 0; k < cn; k++) { o += ' ' + QByteArray::number(F[i][size_t(k)] + 1); if (uv) o += '/' + QByteArray::number(qint64(i) * 4 + k + 1); }
    o += '\n';
  }
  return o;
}

QString registerApp() {
  const QDir app(QDir(publicDir()).filePath("GoZApps/HairHarpy"));
  if (!QDir().mkpath(app.path())) return QObject::tr("Could not make %1").arg(QDir::toNativeSeparators(app.path()));
  const QString e = exe(), en = QFileInfo(e).fileName();
  const QByteArray info =
      "NAME\t\t\t=\t\"HairHarpy\"\r\nGOZ_VERSION\t\t=\t1\r\nEXTENSION\t\t=\t\".GoZ\"\r\nTAMPLATE\t\t=\t\"GoZ Complete Binary.GoZ\"\r\n"
      "EDIT_COMMAND\t=\t\"GoZBrushToHairHarpy.bat\"\r\n\r\n"
      "EXPORT_FLIP_Y\t\t\t=\tFALSE\r\nEXPORT_FLIP_Z\t\t\t=\tFALSE\r\nIMPORT_FLIP_Y\t\t\t=\tFALSE\r\nIMPORT_FLIP_Z\t\t\t=\tFALSE\r\n";
  const QByteArray config = "PATH = \"" + QDir::fromNativeSeparators(e).toLocal8Bit() + "\"\r\n";
  // (ZBrush runs it once the objects are written: the list into HairHarpy's inbox — HairHarpy started when not running,
  // through explorer: with the user's own rights even when ZBrush runs as administrator)
  const QByteArray bat =
      "@echo off\r\n"
      "rem HairHarpy's GoZ: ZBrush runs this after its GoZ button wrote the objects - the list goes to HairHarpy's inbox\r\n"
      "set \"HH_IN=%LOCALAPPDATA%\\HairHarpy\\ZBrush\\inbox\"\r\n"
      "if not exist \"%HH_IN%\" mkdir \"%HH_IN%\"\r\n"
      "set \"HH_N=goz_list_%RANDOM%%RANDOM%\"\r\n"
      "copy /y \"%PUBLIC%\\Pixologic\\GoZBrush\\GoZ_ObjectList.txt\" \"%HH_IN%\\%HH_N%.tmp\" >nul\r\n"
      "move /y \"%HH_IN%\\%HH_N%.tmp\" \"%HH_IN%\\%HH_N%.txt\" >nul\r\n"
      "tasklist /FI \"IMAGENAME eq " + en.toLocal8Bit() + "\" 2>nul | find /I \"" + en.toLocal8Bit() + "\" >nul || explorer.exe \"" + e.toLocal8Bit() + "\"\r\n";
  QString err;
  for (const auto& [file, data] : std::vector<std::pair<QString, QByteArray>>{{"GoZ_Info.txt", info}, {"GoZ_Config.txt", config}, {"GoZBrushToHairHarpy.bat", bat}}) {
    QFile cur(app.filePath(file)); if (cur.open(QIODevice::ReadOnly) && cur.readAll() == data) continue; cur.close();
    if (!writeAll(app.filePath(file), data, &err)) return QObject::tr("Could not write %1: %2").arg(QDir::toNativeSeparators(app.filePath(file)), err);
  }
  return {};
}

bool registered() {
  QFile c(QDir(publicDir()).filePath("GoZApps/HairHarpy/GoZ_Config.txt"));
  return c.open(QIODevice::ReadOnly) && c.readAll().contains(QDir::fromNativeSeparators(exe()).toLocal8Bit())
      && QFile::exists(QDir(publicDir()).filePath("GoZApps/HairHarpy/GoZBrushToHairHarpy.bat"));
}

QString send(const std::vector<std::pair<QString, QString>>& nameObj, const QString& zbrushExe) {
  const QString gb = QDir(publicDir()).filePath("GoZBrush");
  if (!QFileInfo(gb).isDir()) return "!" + QObject::tr("GoZ is not installed (%1 is missing) — start ZBrush once, it installs GoZ").arg(QDir::toNativeSeparators(gb));
  if (const QString r = registerApp(); !r.isEmpty()) return "!" + r;
  const QString proj = projectDir(); QDir().mkpath(proj);
  QByteArray list;
  for (const auto& [name, file] : nameObj) {
    QFile in(file); if (!in.open(QIODevice::ReadOnly)) return "!" + QObject::tr("Could not read %1").arg(QDir::toNativeSeparators(file));
    QString err;
    if (!objToGoz(in.readAll(), name, proj + name + ".GoZ", &err)) return "!" + QObject::tr("Could not write %1: %2").arg(name + ".GoZ", err);
    QFile ztn(proj + name + ".ztn"); ztn.open(QIODevice::WriteOnly); ztn.close();   // (an empty one: ZBrush loads the .GoZ, not an older tool of that name)
    list += (proj + name).toLocal8Bit() + "\n";
  }
  QString err;
  if (!writeAll(QDir(gb).filePath("GoZ_ObjectList.txt"), list, &err) || !writeAll(QDir(gb).filePath("GoZ_Application.txt"), "HairHarpy", &err))
    return "!" + QObject::tr("Could not write GoZ's lists: %1").arg(err);
  if (qEnvironmentVariableIsSet("HM_ZBNOLAUNCH")) return QObject::tr(" (checks: ZBrush left alone)");
  // (ZBrush given GoZ's script — the running one takes it, else it starts with it; no ZBrush known: GoZ's own launcher,
  // which starts the ZBrush GoZ last saw)
  const QString zs = QDir(gb).filePath("Scripts/GoZBrushFromAppScript.zsc");
#ifdef _WIN32
  HWND zw = nullptr;
  if (!zbrushExe.isEmpty() && QFile::exists(zs) && zbrushAbove(&zw, zbrushExe)) {
    // (ZBrush as administrator: the script handed over with the same rights — Windows asks once a send)
    const std::wstring file = QDir::toNativeSeparators(zbrushExe).toStdWString(), args = L"\"" + QDir::toNativeSeparators(zs).toStdWString() + L"\"",
                       dir = QDir::toNativeSeparators(QFileInfo(zbrushExe).absolutePath()).toStdWString();
    SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof sei; sei.fMask = SEE_MASK_NOASYNC; sei.lpVerb = L"runas";
    sei.lpFile = file.c_str(); sei.lpParameters = args.c_str(); sei.lpDirectory = dir.c_str(); sei.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&sei)) return "!" + (GetLastError() == ERROR_CANCELLED
        ? QObject::tr("ZBrush runs as administrator, and Windows was not allowed to hand it the objects — allow the request, or start ZBrush not as administrator (from the Start menu or its own shortcut, not from a launcher running as administrator)")
        : QObject::tr("Could not start %1").arg(QDir::toNativeSeparators(zbrushExe)));
    if (IsIconic(zw)) ShowWindow(zw, SW_RESTORE);
    SetForegroundWindow(zw);
    return QObject::tr(" (ZBrush runs as administrator: Windows asks each time — start ZBrush normally to skip it)");
  }
  if (zw) { if (IsIconic(zw)) ShowWindow(zw, SW_RESTORE); SetForegroundWindow(zw); }
#endif
  if (!zbrushExe.isEmpty() && QFile::exists(zs)) {
    if (!QProcess::startDetached(zbrushExe, {QDir::toNativeSeparators(zs)}, QFileInfo(zbrushExe).absolutePath())) return "!" + QObject::tr("Could not start %1").arg(QDir::toNativeSeparators(zbrushExe));
  } else if (!QProcess::startDetached(QDir(gb).filePath("GoZBrushFromApp.exe"), {}, gb)) return "!" + QObject::tr("Could not start GoZBrushFromApp.exe");
  return {};
}

QStringList unpackList(const QString& listFile, const QString& inbox, const std::function<double(const QString&)>& scaleOf) {
  QStringList names; QFile f(listFile); if (!f.open(QIODevice::ReadOnly)) return names;
  for (const QString& raw : QString::fromLocal8Bit(f.readAll()).split('\n')) {
    QString p = raw.trimmed(); if (p.isEmpty()) continue;
    if (!p.endsWith(".GoZ", Qt::CaseInsensitive)) p += ".GoZ";
    const QString name = QFileInfo(p).completeBaseName();
    const QByteArray obj = gozToObj(p, nullptr, scaleOf ? scaleOf(name) : 1.0); if (obj.isEmpty()) continue;
    if (writeAll(QDir(inbox).filePath(name + ".obj"), obj, nullptr)) names << name;
  }
  return names;
}

}  // namespace hm::goz
