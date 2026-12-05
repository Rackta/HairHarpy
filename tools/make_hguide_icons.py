# The Hair Guide tool's icons (2000×2000, the program's style: dark rounded tile, light-grey strokes, the kind's accent):
#   tool_hguide — the guide's curved grid with a painted lock on it (hair pink), green control points
#   hg_new      — the guide's grid with a plus (hair pink)
#   hg_shape    — the grid bent by a dragged green point (modelling green)
#   hg_marker   — a marker drawing a white stroke (drawing lilac)
#   hg_eraser   — an eraser leaving a black stroke (drawing lilac)
#   hg_mask     — the mask: white locks with black gaps (grey)
# Run:  py tools\make_hguide_icons.py   (then py tools\recolor_icons.py — idempotent, the colours are already the kinds')
import math, os
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'resources', 'images')
S = 2000
BG, LINE, HAIR, GREEN, DRAW = (31, 31, 31, 255), (207, 207, 207, 255), (224, 96, 154, 255), (88, 184, 92, 255), (148, 102, 190, 255)
W = 70  # stroke width

def tile():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, S - 1, S - 1), radius=300, fill=BG)
    return im, d

def grid_pt(u, v, bend=0.0, drag=None):
    # a dome patch seen from the front: columns fan out, rows bow down
    x = 1000 + (u - 0.5) * (900 + 500 * v)
    y = 420 + v * 1150 + math.sin(u * math.pi) * 170 * (1 - 0.3 * v)
    if drag:
        (du, dv, dx, dy) = drag; w = math.exp(-((u - du) ** 2 + (v - dv) ** 2) / 0.06)
        x += dx * w; y += dy * w
    return (x, y)

def poly(d, pts, col, w=W):
    d.line(pts, fill=col, width=w, joint='curve')
    for p in (pts[0], pts[-1]): d.ellipse((p[0] - w / 2, p[1] - w / 2, p[0] + w / 2, p[1] + w / 2), fill=col)

def draw_grid(d, cols=4, rows=3, drag=None, col=LINE, w=45):
    for i in range(cols):
        u = i / (cols - 1); poly(d, [grid_pt(u, k / 40, drag=drag) for k in range(41)], col, w)
    for j in range(rows):
        v = j / (rows - 1); poly(d, [grid_pt(k / 40, v, drag=drag) for k in range(41)], col, w)

def dots(d, cols, rows, drag=None, r=62, col=GREEN, only=None):
    for j in range(rows):
        for i in range(cols):
            if only and (i, j) not in only: continue
            x, y = grid_pt(i / (cols - 1), j / (rows - 1), drag=drag); d.ellipse((x - r, y - r, x + r, y + r), fill=col)

def lock_shape(u0, u1, v0, v1, tipu):
    L = [grid_pt(u0 + (tipu - u0) * (t ** 2.2), v0 + (v1 - v0) * t) for t in [k / 30 for k in range(31)]]
    R = [grid_pt(u1 + (tipu - u1) * (t ** 2.2), v0 + (v1 - v0) * t) for t in [k / 30 for k in range(31)]]
    return L + R[::-1]

def save(im, name): im.save(os.path.join(OUT, name + '.png'))

# tool_hguide
im, d = tile(); draw_grid(d, 4, 3)
d.polygon(lock_shape(0.36, 0.62, 0.02, 0.98, 0.46), fill=HAIR)
dots(d, 4, 3)
save(im, 'tool_hguide')

# hg_new
im, d = tile(); draw_grid(d, 4, 3)
cx, cy, a = 1450, 1450, 300
d.ellipse((cx - a - 40, cy - a - 40, cx + a + 40, cy + a + 40), fill=BG)
d.line((cx - a, cy, cx + a, cy), fill=HAIR, width=150); d.line((cx, cy - a, cx, cy + a), fill=HAIR, width=150)
save(im, 'hg_new')

# hg_shape
drag = (0.66, 0.5, 260, 210)
im, d = tile(); draw_grid(d, 4, 3, drag=drag)
dots(d, 4, 3, drag=drag, col=(150, 150, 150, 255), r=48)
x, y = grid_pt(0.66, 0.5, drag=drag); d.ellipse((x - 110, y - 110, x + 110, y + 110), fill=GREEN)
x0, y0 = grid_pt(0.66, 0.5)
save(im, 'hg_shape')

def pen(d, tip, ang, body, nib):
    ca, sa = math.cos(ang), math.sin(ang)
    def P(a, b): return (tip[0] + ca * a - sa * b, tip[1] + sa * a + ca * b)
    d.polygon([P(0, 0), P(260, -110), P(260, 110)], fill=nib)
    d.polygon([P(260, -150), P(880, -150), P(880, 150), P(260, 150)], fill=body)
    d.polygon([P(880, -150), P(1060, -150), P(1060, 150), P(880, 150)], outline=body, width=55)

# hg_marker: a white stroke and the marker
im, d = tile()
poly(d, [(240 + k * 21, 1560 - 160 * math.sin(k / 46 * math.pi)) for k in range(47)], (245, 245, 245, 255), 150)
pen(d, (1240, 1500), -math.pi / 3, DRAW, (245, 245, 245, 255))
save(im, 'hg_marker')

# hg_eraser: a white patch with a black stroke through it, the eraser on it
im, d = tile()
d.rounded_rectangle((220, 1250, 1500, 1720), radius=90, fill=(235, 235, 235, 255))
poly(d, [(330 + k * 20, 1490 + 60 * math.sin(k / 10)) for k in range(50)], BG, 140)
ca, sa = math.cos(-math.pi / 4), math.sin(-math.pi / 4); t0 = (1080, 1440)
def E(a, b): return (t0[0] + ca * a - sa * b, t0[1] + sa * a + ca * b)
d.polygon([E(0, -190), E(760, -190), E(760, 190), E(0, 190)], fill=BG)
d.polygon([E(0, -190), E(760, -190), E(760, 190), E(0, 190)], outline=DRAW, width=70)
d.line([E(330, -190), E(330, 190)], fill=DRAW, width=70)
save(im, 'hg_eraser')

# hg_mask: white locks, black gaps, in a frame
im, d = tile()
d.rounded_rectangle((330, 330, 1670, 1670), radius=80, fill=(14, 14, 14, 255), outline=LINE, width=55)
for u0, u1, tip in [(0.05, 0.3, 0.17), (0.36, 0.64, 0.5), (0.7, 0.95, 0.83)]:
    def M(u, v): return (400 + u * 1200, 420 + v * 1150)
    L = [M(u0 + (tip - u0) * (t ** 2), t) for t in [k / 20 for k in range(21)]]
    R = [M(u1 + (tip - u1) * (t ** 2), t) for t in [k / 20 for k in range(21)]]
    d.polygon(L + R[::-1], fill=(240, 240, 240, 255))
save(im, 'hg_mask')
print('ok')
