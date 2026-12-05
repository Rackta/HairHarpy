# Renders an icon SVG made by trace_icon.py to PNG (2x supersampled): usage: py tools/icon_svg2png.py in.svg out.png 2000
import sys, re
from PIL import Image, ImageDraw, ImageChops
svg, out, size = sys.argv[1], sys.argv[2], int(sys.argv[3])
T = open(svg, encoding="utf-8").read(); SS = 2; Z = size * SS; k = Z / 1000.0
m = re.search(r'translate\(([\d.]+) ([\d.]+)\) scale\(([\d.]+)\)', T)
tx, ty, sc = (float(m.group(1)), float(m.group(2)), float(m.group(3))) if m else (0, 0, 1)
rx = float(re.search(r'<rect[^>]*rx="([\d.]+)"', T).group(1)); bgc = re.search(r'<rect[^>]*fill="(#\w+)"', T).group(1)
img = Image.new("RGBA", (Z, Z), (0, 0, 0, 0))
plate = Image.new("L", (Z, Z), 0); ImageDraw.Draw(plate).rounded_rectangle((0, 0, Z - 1, Z - 1), radius=rx * k, fill=255)
img.paste(Image.new("RGBA", (Z, Z), bgc), (0, 0), plate)
def maskof(d):
    m = Image.new("1", (Z, Z), 0)
    for sub in d.split("Z"):
        nums = [float(v) for v in re.findall(r"-?[\d.]+", sub)]
        if len(nums) < 6: continue
        pts = [((x * sc + tx) * k, (y * sc + ty) * k) for x, y in zip(nums[0::2], nums[1::2])]
        one = Image.new("1", (Z, Z), 0); ImageDraw.Draw(one).polygon(pts, fill=1)
        m = ImageChops.logical_xor(m, one)
    return ImageChops.multiply(m.convert("L"), plate)
sc_, sd = re.search(r'<path id="silhouette" fill="(#\w+)" d="([^"]*)"', T).groups()
sil = maskof(sd); img.paste(Image.new("RGBA", (Z, Z), sc_), (0, 0), sil)
for col, d in re.findall(r'<path fill="(#\w+)" d="([^"]*)"', T):
    img.paste(Image.new("RGBA", (Z, Z), col), (0, 0), ImageChops.multiply(maskof(d), sil))
img.resize((size, size), Image.LANCZOS).save(out); print("ok", out)
