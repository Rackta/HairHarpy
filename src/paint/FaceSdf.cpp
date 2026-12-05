#include "paint/FaceSdf.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <thread>

namespace hm::paint {
namespace {

void parallelFor(int n, const std::function<void(int, int)>& fn) {   // fn(from, to)
  const int T = std::clamp(int(std::thread::hardware_concurrency()), 1, 32);
  if (n < 64 || T == 1) { fn(0, n); return; }
  std::vector<std::thread> th; const int step = (n + T - 1) / T;
  for (int a = 0; a < n; a += step) th.emplace_back(fn, a, std::min(n, a + step));
  for (auto& t : th) t.join();
}

constexpr double BIG = 1e20;

// Felzenszwalb–Huttenlocher: the squared distance transform of a sampled function, with the sample each answer comes from
void edt1d(const double* f, int n, double* d, int* arg, int* v, double* z) {
  // (z[0] = −4·BIG: an s is never below −BIG/2 with the costs 0 … BIG, so the scan never runs past the first parabola)
  int k = 0; v[0] = 0; z[0] = -4 * BIG; z[1] = 4 * BIG;
  for (int q = 1; q < n; q++) {
    auto sOf = [&](int p) { return ((f[q] + double(q) * q) - (f[p] + double(p) * p)) / (2.0 * q - 2.0 * p); };
    double s = sOf(v[k]);
    while (s <= z[k]) { k--; s = sOf(v[k]); }
    k++; v[k] = q; z[k] = s; z[k + 1] = 4 * BIG;
  }
  k = 0;
  for (int q = 0; q < n; q++) { while (z[k + 1] < q) k++; const double dq = q - v[k]; d[q] = dq * dq + f[v[k]]; if (arg) arg[q] = v[k]; }
}

// the distance (in texels) of every texel to the nearest one of `in`; near (optional): that texel's index. An empty set — BIG.
void edt2d(const std::vector<uint8_t>& in, int W, int H, std::vector<float>& out, std::vector<int>* near) {
  std::vector<float> col(size_t(W) * H); std::vector<int> colArg; if (near) colArg.resize(size_t(W) * H);
  parallelFor(W, [&](int x0, int x1) {
    std::vector<double> f(H), d(H), z(H + 1); std::vector<int> v(H), a(H);
    for (int x = x0; x < x1; x++) {
      for (int y = 0; y < H; y++) f[y] = in[size_t(y) * W + x] ? 0.0 : BIG;
      edt1d(f.data(), H, d.data(), a.data(), v.data(), z.data());
      for (int y = 0; y < H; y++) { col[size_t(y) * W + x] = float(std::min(d[y], BIG)); if (near) colArg[size_t(y) * W + x] = a[y]; }
    } });
  out.assign(size_t(W) * H, 0.f); if (near) near->assign(size_t(W) * H, -1);
  parallelFor(H, [&](int y0, int y1) {
    std::vector<double> f(W), d(W), z(W + 1); std::vector<int> v(W), a(W);
    for (int y = y0; y < y1; y++) {
      for (int x = 0; x < W; x++) f[x] = col[size_t(y) * W + x];
      edt1d(f.data(), W, d.data(), a.data(), v.data(), z.data());
      for (int x = 0; x < W; x++) { const size_t i = size_t(y) * W + x; out[i] = d[x] >= BIG * 0.5 ? float(BIG) : float(std::sqrt(d[x]));
        if (near) { const int nx = a[x]; (*near)[i] = d[x] >= BIG * 0.5 ? -1 : colArg[size_t(y) * W + nx] * W + nx; } }
    } });
}

// a picture's lit texels: the gray of the colour over its alpha (transparent — dark)
std::vector<uint8_t> litOf(const QImage& im0, int W, int H) {
  QImage im = im0.size() == QSize(W, H) ? im0 : im0.scaled(W, H, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  im = im.convertToFormat(QImage::Format_ARGB32);
  std::vector<uint8_t> o(size_t(W) * H);
  parallelFor(H, [&](int y0, int y1) { for (int y = y0; y < y1; y++) { const QRgb* r = reinterpret_cast<const QRgb*>(im.constScanLine(y));
      for (int x = 0; x < W; x++) { const QRgb c = r[x]; const int g = (qRed(c) * 299 + qGreen(c) * 587 + qBlue(c) * 114) / 1000; o[size_t(y) * W + x] = g * qAlpha(c) / 255 > 127; } } });
  return o;
}

}  // namespace

std::vector<QImage> sortStepsByLight(std::vector<QImage> pics) {
  std::vector<std::pair<long long, size_t>> n;
  for (size_t i = 0; i < pics.size(); i++) { const int W = std::max(1, pics[i].width() / 8), H = std::max(1, pics[i].height() / 8);
    const auto l = litOf(pics[i], W, H); long long c = 0; for (uint8_t b : l) c += b; n.push_back({c, i}); }
  std::stable_sort(n.begin(), n.end(), [](auto& a, auto& b) { return a.first > b.first; });
  std::vector<QImage> o; for (auto& [c, i] : n) o.push_back(pics[i]); return o;
}

FaceSdfResult faceSdf(const std::vector<QImage>& lit, const QImage& faceIm, double a0, double a1) {
  std::vector<double> at; const int K = std::max(1, int(lit.size()) - 1); for (size_t k = 0; k < lit.size(); k++) at.push_back(a0 + (a1 - a0) * double(k) / K);
  return faceSdf(lit, faceIm, at);
}
FaceSdfResult faceSdf(const std::vector<QImage>& lit, const QImage& faceIm, const std::vector<double>& at) {
  FaceSdfResult R;
  if (at.size() != lit.size()) { R.err = "Every light step needs its angle"; return R; }
  if (lit.size() < 2) { R.err = "Two light steps at least are needed"; return R; }
  const int W = lit[0].width(), H = lit[0].height(); if (W <= 0 || H <= 0) { R.err = "An empty picture"; return R; }
  const size_t N = size_t(W) * H; const int K = int(lit.size()) - 1;
  std::vector<uint8_t> face = faceIm.isNull() ? litOf(lit[0], W, H) : litOf(faceIm, W, H);
  // the step each texel goes dark at for good (K + 1 — never): the one after its last lit step. A texel dark for a step and lit again
  // later counts as lit till then — the steps saved one by one from 3D-Coat differ by a texel or two at the UV islands' edges, and
  // "dark from the first time" cut thin dark spikes into an island's border (Moon Enchanter's neck, 26.11)
  std::vector<int16_t> dark(N, int16_t(0)); std::vector<uint8_t> was(N, 0);
  for (int k = 0; k <= K; k++) { const auto L = litOf(lit[size_t(k)], W, H);
    for (size_t i = 0; i < N; i++) { if (!face[i]) continue; if (L[i]) { if (was[i] == 1) { was[i] = 2; R.relit++; } dark[i] = int16_t(k + 1); } else if (!was[i] && dark[i] == k) was[i] = 1; } }
  for (size_t i = 0; i < N; i++) R.face += face[i];
  if (!R.face) { R.err = "No face: nothing is lit in the first step"; return R; }
  // the biggest step: the most of the face gone dark at once
  { std::vector<long long> c(size_t(K) + 2, 0); for (size_t i = 0; i < N; i++) if (face[i]) c[size_t(dark[i])]++;
    long long best = 0; for (int k = 1; k <= K; k++) if (c[size_t(k)] > best) { best = c[size_t(k)]; R.jumpAt = k; }
    R.jumpShare = double(best) / double(R.face); if (R.jumpShare < 1.8 / K) R.jumpAt = -1; }
  auto t = [&](int k) { return at[size_t(k)]; };
  std::vector<float> T(N, 1.f);
  for (size_t i = 0; i < N; i++) if (face[i] && dark[i] == 0) T[i] = float(t(0));
  std::vector<uint8_t> setA(N), setB(N); std::vector<float> dA, dB;
  for (int k = 0; k < K; k++) {
    bool any = false; for (size_t i = 0; i < N && !any; i++) any = face[i] && dark[i] == k + 1; if (!any) continue;
    // A: dark by step k — the edge the shadow leaves from; B: still lit at step k + 1 — the edge it reaches. None — the face's border
    bool hasA = false, hasB = false;
    for (size_t i = 0; i < N; i++) { setA[i] = face[i] && dark[i] <= k; setB[i] = face[i] && dark[i] > k + 1; hasA |= setA[i] != 0; hasB |= setB[i] != 0; }
    if (!hasA) for (size_t i = 0; i < N; i++) setA[i] = !face[i];
    if (!hasB) for (size_t i = 0; i < N; i++) setB[i] = !face[i];
    edt2d(setA, W, H, dA, nullptr); edt2d(setB, W, H, dB, nullptr);
    const double tk = t(k), tn = t(k + 1);
    for (size_t i = 0; i < N; i++) if (face[i] && dark[i] == k + 1) { const double a = dA[i], b = dB[i]; T[i] = float(a + b > 0 ? tk + (tn - tk) * a / (a + b) : tn); }
  }
  // the islands' rims and outside the face: the value of the island's inside. The steps saved one by one differ at the rim (3D-Coat's
  // padding: Moon Enchanter's neck rim lit in the first step only — 0.05 against 0.46 inside), and the rim spread outwards drew
  // dark spikes; outside the face the nearest inside texel's value, so the texture's filtering at the seams finds no dark rim
  { constexpr float RIM = 3.f; std::vector<float> dOut; edt2d([&] { std::vector<uint8_t> o(N); for (size_t i = 0; i < N; i++) o[i] = !face[i]; return o; }(), W, H, dOut, nullptr);
    std::vector<uint8_t> inner(N); for (size_t i = 0; i < N; i++) inner[i] = face[i] && dOut[i] > RIM;
    std::vector<float> dI, dF; std::vector<int> nearI, nearF; edt2d(inner, W, H, dI, &nearI); edt2d(face, W, H, dF, &nearF);
    const std::vector<float> T0 = T;
    for (size_t i = 0; i < N; i++) {
      if (face[i]) { if (!inner[i] && nearI[i] >= 0 && dI[i] <= RIM + 1.5f) T[i] = T0[size_t(nearI[i])]; continue; }   // (an island thinner than the rim keeps its own)
      if (nearI[i] >= 0 && dI[i] <= dF[i] + RIM + 1.5f) T[i] = T0[size_t(nearI[i])]; else if (nearF[i] >= 0) T[i] = T0[size_t(nearF[i])]; } }
  R.sdf = QImage(W, H, QImage::Format_Grayscale16);
  for (int y = 0; y < H; y++) { auto* r = reinterpret_cast<quint16*>(R.sdf.scanLine(y)); for (int x = 0; x < W; x++) r[x] = quint16(std::lround(std::clamp(T[size_t(y) * W + x], 0.f, 1.f) * 65535.0)); }
  R.mask = QImage(W, H, QImage::Format_Grayscale8);
  for (int y = 0; y < H; y++) { uchar* r = R.mask.scanLine(y); for (int x = 0; x < W; x++) r[x] = face[size_t(y) * W + x] ? 255 : 0; }
  R.steps = K + 1;
  return R;
}

}  // namespace hm::paint
