"""Makes assets/icon.bmp and icon_f.bmp from tools/icon_postoj.png, the icon of Postoj in Google Play (it belongs to Postoj).
Usage: python tools/make_icon.py (needs Pillow)"""
import os
from PIL import Image, ImageDraw, ImageOps

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S, EDGE = 8, 7  # drawn larger, then made smaller; the white edge around the square
side = (100 - 2 * EDGE) * S
letter = Image.open(os.path.join(root, "tools/icon_postoj.png")).convert("L")
letter = ImageOps.autocontrast(letter).resize((side, side), Image.LANCZOS)  # the blue becomes black
mask = Image.new("L", (side, side), 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, side - 1, side - 1], radius=12 * S, fill=255)
im = Image.new("L", (100 * S, 100 * S), 255)
im.paste(letter, (EDGE * S, EDGE * S), mask)
im = im.resize((100, 100), Image.LANCZOS)
im.save(os.path.join(root, "assets/icon.bmp"))
ImageOps.invert(im).save(os.path.join(root, "assets/icon_f.bmp"))
