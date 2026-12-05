# The Pose lock tool's icon (2000×2000, the program's style: dark rounded tile, light-grey strokes, the kind's accent):
#   tool_pose — a bent lock (hair pink) with its core through the middle (light grey) and the core's anchors (green)
# Run:  py tools\make_pose_icon.py   (then py tools\recolor_icons.py — idempotent)
import math, os
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'resources', 'images')
S = 2000
BG, LINE, HAIR, GREEN = (31, 31, 31, 255), (207, 207, 207, 255), (224, 96, 154, 255), (88, 184, 92, 255)

def core(t):   # the core: from the root (top left) bending down and to the right
    x = 560 + 820 * t + 260 * math.sin(t * math.pi * 1.1)
    y = 300 + 1350 * t - 120 * math.sin(t * math.pi)
    return x, y

def normal(t):
    e = 1e-3; (x0, y0), (x1, y1) = core(max(t - e, 0)), core(min(t + e, 1)); dx, dy = x1 - x0, y1 - y0; l = math.hypot(dx, dy) or 1
    return -dy / l, dx / l

im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
d.rounded_rectangle((0, 0, S - 1, S - 1), radius=300, fill=BG)
# the lock: wide at the root, a point at the tip
L, R = [], []
for k in range(61):
    t = k / 60; w = 260 * (1 - t) ** 0.8 + 6; (x, y), (nx, ny) = core(t), normal(t)
    L.append((x + nx * w, y + ny * w)); R.append((x - nx * w, y - ny * w))
d.polygon(L + R[::-1], fill=HAIR)
# the core and its anchors
pts = [core(k / 60) for k in range(61)]
d.line(pts, fill=LINE, width=70, joint='curve')
for t in (0.0, 0.33, 0.66, 1.0):
    x, y = core(t); r = 95; d.ellipse((x - r, y - r, x + r, y + r), fill=GREEN, outline=BG, width=28)
im.save(os.path.join(OUT, 'tool_pose.png'))
