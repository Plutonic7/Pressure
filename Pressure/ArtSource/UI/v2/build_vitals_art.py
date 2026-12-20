"""
Art for the vector-drawn vitals panel (the boxes, bars and text are drawn by the HUD code, so they stay sharp):
  T_HudPlate.png      the brush backdrop only (dark brush mass + bright red slashes), plate coords x -30..706, y 0..305 at 2 texels per unit
  T_HudIcons.png      dash / grapple / shoto icons cut from Mock_B, 3 cells of 128 x 128
Fixed seeds: reproducible.
  uv run --system-certs --with pillow --with numpy --with scipy python build_vitals_art.py
"""
import os
import numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..")
Z = 2
W, H = 736 * Z, 305 * Z
rng = np.random.default_rng(21)
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)

def stroke(x0, y0, x1, y1, width, rough=0.35):
    """A brush slash in plate coords: pointed ends, ragged edges, dry streaks along its length."""
    x0, x1 = (x0 + 30) * Z, (x1 + 30) * Z; y0, y1 = y0 * Z, y1 * Z; width *= Z
    dx, dy = x1 - x0, y1 - y0; L = np.hypot(dx, dy) + 1e-6; ux, uy = dx / L, dy / L
    t = ((xx - x0) * ux + (yy - y0) * uy) / L          # 0..1 along
    d = (-(xx - x0) * uy + (yy - y0) * ux)              # across
    half = width * 0.5 * np.clip(np.sin(np.pi * np.clip(t, 0, 1)) * 1.8, 0, 1) ** 0.7
    edge = (ndimage.gaussian_filter(rng.standard_normal((H, W)), 3 * Z) * 6 + ndimage.gaussian_filter(rng.standard_normal((H, W)), 0.8 * Z) * 1.2) * width * rough
    # bristles: fine lines along the stroke, gaps between them only near the edges
    along = t * L / Z
    bristle = np.sin(d / (1.6 * Z) + ndimage.gaussian_filter(rng.standard_normal((H, W)), 6 * Z) * 4) > 0.35
    m = (np.abs(d) < half + edge) & (t > 0) & (t < 1)
    streak = ~bristle | (np.abs(d) < half * 0.55)
    return m & streak

dark = np.zeros((H, W), bool)
# the dark mass behind the panels: long slashes rising to the right
for _ in range(16):
    y = rng.uniform(55, 245); x = rng.uniform(-40, 40)
    dark |= stroke(x, y + rng.uniform(10, 30), rng.uniform(560, 690), y - rng.uniform(20, 60), rng.uniform(30, 62), 0.3)
red = np.zeros((H, W), bool)
for _ in range(18):
    y = rng.uniform(30, 270); x = rng.uniform(-40, 120)
    red |= stroke(x, y + rng.uniform(10, 40), x + rng.uniform(250, 720), y - rng.uniform(30, 90), rng.uniform(3, 10), 0.5)
# keep the red mostly around the edges of the mass, not over the panel middle
core = ndimage.gaussian_filter(dark.astype(np.float32), 10 * Z) > 0.8
red &= ~core | (rng.random((H, W)) < 0.0)
img = np.zeros((H, W, 4), np.float32)
img[dark] = [22, 3, 3, 235]
img[red] = [215, 18, 14, 255]
a = ndimage.gaussian_filter(img[..., 3], 0.6)
img[..., 3] = a
Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT, "T_HudPlate.png"))
Image.fromarray(np.zeros((8, 8, 4), np.uint8), "RGBA").save(os.path.join(OUT, "T_HudPlateRed.png"))
prev = img[..., :3] * (a[..., None] / 255) + 90 * (1 - a[..., None] / 255)
Image.fromarray(prev.astype(np.uint8)).save(os.path.join(HERE, "preview_vitals_art.png"))

# icons from Mock_B (plate boxes measured on the 1672-wide scale; plate x = scaled x - 30)
SC = 1672 / 1227
mock = Image.open(os.path.join(HERE, "Mock_B.png")).convert("RGB")
icons = []
for (px0, py0, px1, py1) in ((58, 196, 114, 250), (254, 186, 304, 240), (443, 182, 497, 238)):
    box = ((px0 + 30) / SC, 460 + py0 / SC, (px1 + 30) / SC, 460 + py1 / SC)
    c = mock.crop(tuple(round(v) for v in box)).resize((128, 128), Image.LANCZOS).filter(ImageFilter.UnsharpMask(2, 160, 2))
    c = np.array(c).astype(np.float32)
    mx = c.max(axis=2); mn = c.min(axis=2)
    al = np.clip((mx - 110) / 70, 0, 1) * np.clip((mx - mn + (mn > 150) * 120 - 40) / 60, 0, 1)  # bright and coloured, or white
    al *= ~((c[..., 0] > 120) & (c[..., 1] < 70) & (c[..., 2] < 70))  # not the red brush around them
    icons.append(np.dstack([c, al * 255]))
Image.fromarray(np.concatenate(icons, axis=1).astype(np.uint8), "RGBA").save(os.path.join(OUT, "T_HudIcons.png"))

print("ok")
