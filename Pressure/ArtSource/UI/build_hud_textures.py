"""
Builds the HUD's two textures from the reference render (HudReference.png, 2172x724):
  T_HudChrome.png  the frames, glow and fixed lettering, drawn additively (the dark background is subtracted away, and the big health
                   number and its maximum are painted out so the game can draw the live value).
  T_HudGlass.png   a soft black silhouette of the panels, drawn normally under the chrome so the HUD reads on bright scenes.
  uv run --with pillow --with numpy --with scipy python ArtSource/UI/build_hud_textures.py
"""
import os

import numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
src = np.array(Image.open(os.path.join(HERE, "HudReference.png")).convert("RGB")).astype(np.float32)

# Paint out the number: near-white glyph pixels in the health cell, grown a little to take the anti-aliasing.
R, G, B = src[..., 0], src[..., 1], src[..., 2]
glyphs = (R > 185) & (G > 185) & (B > 185)
region = np.zeros(glyphs.shape, bool)
region[350:490, 170:640] = True
mask = ndimage.binary_dilation(glyphs & region, iterations=4)
chrome = src.copy()
chrome[mask] = 0
chrome[414:466, 474:524] = 0  # the little slash between the number and its maximum: the game draws its own

# Additive art: subtract the backdrop so only the frames and glow remain.
chrome = np.clip((chrome - 45.0) * (255.0 / 210.0), 0, 255)
# Take the gold out by hue; the red blocks, purple bars and white lettering stay.
hsv = np.array(Image.fromarray(chrome.astype(np.uint8)).convert("HSV")).astype(np.float32)
hue, sat = hsv[..., 0] * 360.0 / 255.0, hsv[..., 1] / 255.0


def smooth(lo, hi, x):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


gold_w = smooth(9, 17, hue) * (1 - smooth(52, 64, hue)) * smooth(0.12, 0.32, sat)
gold = chrome * gold_w[..., None]
rest = chrome - gold
Image.fromarray(rest.astype(np.uint8)).save(os.path.join(HERE, "T_HudChrome.png"))

# Glass: anything that is not backdrop, closed up and filled, softened.
lit = src.max(axis=2) > 70
lit[:118] = False  # keep to the panels, not the backdrop streaks around them
lit[598:] = False
lit[:, :40] = False
lit[:, 2115:] = False
lit = ndimage.binary_closing(lit, iterations=10)
lit = ndimage.binary_fill_holes(lit)
lit = ndimage.binary_opening(lit, iterations=3)
alpha = Image.fromarray((lit * 190).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3))
glass = Image.new("RGBA", alpha.size, (4, 2, 2, 0))
glass.putalpha(alpha)
glass.save(os.path.join(HERE, "T_HudGlass.png"))
print("built")
