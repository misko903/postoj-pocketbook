"""Draws assets/icon.bmp and icon_f.bmp, a folded newspaper. Usage: python tools/make_icon.py (needs Pillow)"""
import os
from PIL import Image, ImageDraw, ImageOps

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 8  # drawn larger, then made smaller
im = Image.new("L", (100 * S, 100 * S), 255)
d = ImageDraw.Draw(im)


def box(x0, y0, x1, y1, **kw):
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], **kw)


box(70, 30, 91, 86, radius=7 * S, outline=0, width=3 * S, fill=255)
box(9, 14, 77, 86, radius=7 * S, outline=0, width=3 * S, fill=255)
box(19, 25, 67, 35, radius=S, fill=0)
box(19, 44, 41, 64, radius=S, outline=0, width=3 * S)
for x0, x1, y in ((48, 67, 45), (48, 67, 54), (48, 67, 63), (19, 67, 74)):
    box(x0, y - 1.5, x1, y + 1.5, radius=S, fill=0)
im = im.resize((100, 100), Image.LANCZOS)
im.save(os.path.join(root, "assets/icon.bmp"))
ImageOps.invert(im).save(os.path.join(root, "assets/icon_f.bmp"))
