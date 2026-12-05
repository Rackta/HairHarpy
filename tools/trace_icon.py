# The app icon from a painted hairstyle on a dark rounded plate (Icons\HairAppIcon.*): tone-traced like trace_tones.py, then
# clean cel shading (shadows, one mid tone, highlights; the blotchy mid bands merged) and the hair scaled into a margin.
# usage: py tools/trace_icon.py in.png out.svg [N=800] [K=6] [blur=1.4] [scale=0.88]; then tools/icon_svg2png.py out.svg out.png 2000
import sys, numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter
from scipy.cluster.vq import kmeans2

src, dst = sys.argv[1], sys.argv[2]
N = int(sys.argv[3]) if len(sys.argv) > 3 else 800
K = int(sys.argv[4]) if len(sys.argv) > 4 else 6
im = Image.open(src).convert("RGBA").resize((N, N), Image.LANCZOS)
a = np.asarray(im).astype(np.float32)
rgb, al = a[..., :3], a[..., 3] / 255.0
lum = rgb @ np.array([0.299, 0.587, 0.114], np.float32)

# background: the dark navy of the plate
from scipy.ndimage import binary_erosion as _er
inside = _er(al > 0.5, iterations=5)
bg_px = rgb[inside & (lum < 60)]
bg = np.median(bg_px, axis=0)
# the plate's corner radius, from the alpha along the diagonal
diag = next(i for i in range(N) if al[i, i] > 0.5)
R = diag / (1 - 1 / np.sqrt(2))

# tone bands on the light (hair) pixels
fg = inside & (lum >= 60)
px = rgb[fg].reshape(-1, 3)
np.random.seed(1)
samp = px[np.random.choice(len(px), min(60000, len(px)), replace=False)]
cent, lab = kmeans2(samp, K, minit="++", seed=1)
cl = cent @ np.array([0.299, 0.587, 0.114])
order = np.argsort(cl); cent, cl = cent[order], cl[order]
bgl = float(np.dot(bg, [0.299, 0.587, 0.114]))
thr = [(bgl + cl[1]) / 2] + [(cl[i] + cl[i + 1]) / 2 for i in range(K - 1)]   # (silhouette halfway bg->main pink: no dark rim)
print("bands", [round(t) for t in thr], "colors", [tuple(int(v) for v in c) for c in cent], file=sys.stderr)

SIG = float(sys.argv[5]) if len(sys.argv) > 5 else 1.4
L0 = gaussian_filter(np.where(inside, lum, 0), SIG)          # the silhouette only
# the tones: outside the silhouette, the nearest hair pixel's tone (no dark rings where the hair meets the plate);
# the tone layers are clipped by the silhouette
from scipy.ndimage import distance_transform_edt
sil = L0 >= thr[0]
from scipy.ndimage import binary_erosion
core = binary_erosion(sil, iterations=3)   # (the edge pixels are half plate: take the tone from a little deeper)
_, (iy, ix) = distance_transform_edt(~core, return_indices=True)
L = gaussian_filter(lum[iy, ix], SIG)
Lhi = gaussian_filter(lum[iy, ix], SIG * 1.6)   # (the light tones: smoother, the painterly mottling out)

def contours(g, t):
    """marching squares on a numpy grid at level t -> closed loops (sub-pixel)"""
    h, w = g.shape
    G = np.zeros((h + 2, w + 2), np.float64); G[1:-1, 1:-1] = g
    b = G >= t
    v0, v1, v2, v3 = G[:-1, :-1], G[:-1, 1:], G[1:, 1:], G[1:, :-1]
    idx = b[:-1, :-1] * 1 + b[:-1, 1:] * 2 + b[1:, 1:] * 4 + b[1:, :-1] * 8
    ys, xs = np.nonzero((idx != 0) & (idx != 15))
    segs = []
    def lerp(p, q, va, vb):
        s = (t - va) / (vb - va) if vb != va else 0.5
        return (p[0] + (q[0] - p[0]) * s, p[1] + (q[1] - p[1]) * s)
    for y, x in zip(ys.tolist(), xs.tolist()):
        p = [(x, y), (x + 1, y), (x + 1, y + 1), (x, y + 1)]
        v = [G[y, x], G[y, x + 1], G[y + 1, x + 1], G[y + 1, x]]
        e = {}
        for i in range(4):
            j = (i + 1) % 4
            if (v[i] >= t) != (v[j] >= t):
                e[i] = lerp(p[i], p[j], v[i], v[j])
        ks = sorted(e)
        if len(ks) == 2:
            segs.append((e[ks[0]], e[ks[1]]))
        else:
            c = sum(v) / 4
            if (c >= t) == (v[0] >= t):
                segs += [(e[0], e[1]), (e[2], e[3])]
            else:
                segs += [(e[0], e[3]), (e[1], e[2])]
    key = lambda q: (round(q[0], 5), round(q[1], 5))
    adj = {}
    for i, (p, q) in enumerate(segs):
        adj.setdefault(key(p), []).append(i); adj.setdefault(key(q), []).append(i)
    used = [False] * len(segs); loops = []
    for i0 in range(len(segs)):
        if used[i0]:
            continue
        used[i0] = True; p, q = segs[i0]; loop = [p, q]; cur = q
        while True:
            nxt = None
            for j in adj[key(cur)]:
                if not used[j]:
                    nxt = j; break
            if nxt is None:
                break
            used[nxt] = True; s0, s1 = segs[nxt]
            cur = s1 if key(s0) == key(cur) else s0
            if key(cur) == key(loop[0]):
                break
            loop.append(cur)
        if len(loop) >= 4:
            loops.append([(x - 1 + 0.5, y - 1 + 0.5) for x, y in loop])
    return loops

def chaikin(pts, n):
    for _ in range(n):
        P = np.array(pts); Q = np.roll(P, -1, axis=0)
        out = np.empty((len(P) * 2, 2)); out[0::2] = P * 0.75 + Q * 0.25; out[1::2] = P * 0.25 + Q * 0.75
        pts = out.tolist()
    return pts

def dp(pts, eps):
    P = np.asarray(pts); keep = np.zeros(len(P), bool); keep[0] = keep[-1] = True
    stack = [(0, len(P) - 1)]
    while stack:
        i, j = stack.pop()
        if j - i < 2:
            continue
        a, b = P[i], P[j]; d = b - a; Ln = np.hypot(*d) or 1e-12
        dist = np.abs((P[i + 1:j, 0] - a[0]) * d[1] - (P[i + 1:j, 1] - a[1]) * d[0]) / Ln
        k = int(np.argmax(dist))
        if dist[k] > eps:
            m = i + 1 + k; keep[m] = True; stack += [(i, m), (m, j)]
    return P[keep].tolist()

def area(p):
    P = np.asarray(p); Q = np.roll(P, -1, axis=0)
    return float((P[:, 0] * Q[:, 1] - Q[:, 0] * P[:, 1]).sum() / 2)

S = 1000.0 / N
def path_d(loops, amin=6):
    out = []
    for lp in loops:
        if abs(area(lp)) < amin:
            continue
        sm = chaikin(lp, 2); h = len(sm) // 2
        sm = dp(sm[:h + 1], 0.25)[:-1] + dp(sm[h:] + [sm[0]], 0.25)[:-1]
        if len(sm) < 3:
            continue
        out.append("M" + " ".join("%.1f %.1f" % (x * S, y * S) for x, y in sm) + "Z")
    return out

hexc = lambda c: "#%02x%02x%02x" % tuple(int(round(v)) for v in c)
parts = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 1000" width="1000" height="1000">',
         '<rect x="0" y="0" width="1000" height="1000" rx="%.1f" fill="%s"/>' % (R * S, hexc(bg)),
         '<clipPath id="plate"><rect x="0" y="0" width="1000" height="1000" rx="%.1f"/></clipPath>' % (R * S),
         '<g clip-path="url(#plate)" fill-rule="evenodd">']
d0 = "".join(path_d(contours(L0, thr[0])))
stats = [d0.count("M")]
parts.insert(3, '<clipPath id="hair"><path clip-rule="evenodd" d="%s"/></clipPath>' % d0)
MARGIN = float(sys.argv[6]) if len(sys.argv) > 6 else 0.88
off = 500 * (1 - MARGIN)
dark = lambda c, k: c * k
light = lambda c, k: c + (255 - c) * k
cols = {0: dark(cent[0], 0.82), 1: dark(cent[1], 0.90), 2: (cent[3] + cent[4]) / 2, 5: light(cent[5], 0.45)}
parts.append('<g transform="translate(%.1f %.1f) scale(%.3f)">' % (off, off, MARGIN))
parts.append('<path id="silhouette" fill="%s" d="%s"/>' % (hexc(cols[0]), d0))
parts.append('<g clip-path="url(#hair)">')
for i in (1, 2, 5):
    src = L if i < 2 else Lhi
    d = path_d(contours(src, thr[i]), 6 if i < 2 else (30 if i < 5 else 60))
    stats.append(len(d))
    parts.append('<path fill="%s" d="%s"/>' % (hexc(cols[i]), "".join(d)))
parts += ["</g>", "</g>", "</g>", "</svg>"]
open(dst, "w", encoding="utf-8", newline="\n").write("\n".join(parts) + "\n")
print("loops per band", stats, file=sys.stderr)
