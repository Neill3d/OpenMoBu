"""Write the procedural lens textures used by the flare presets and the lens dirt into textures/:
aperture ghost images, lens glass (smudges, specks), smoke, rainbow rings, a star core and lens dirt
maps. Everything is generated here from noise and simple shapes, so the images can be shared freely.
Each image is scaled to a fixed mean brightness, the level the preset gains were tuned for.

    iris_clean.png    disc, bright rim, faint concentric rings
    iris_silk.png     soft disc, slow mottling
    iris_messy.png    disc, ragged rim, rings, blotches and grain (multiplied over ghosts as dirt)
    iris_ghost.png    soft octagon, mottling, small bubble rings
    iris_orb.png      disc with a rim, darker toward the bottom
    smoke.png         soft cloud, faded round
    glass_smudgy.png  dark smudges, fine scratches and soft specks (1920x1080)
    glass_specks.png  sparse dust specks on black (1920x1080)
    rainbow_rays.png  wide spectral ring broken into radial rays
    rainbow_ring.png  thin speckled spectral ring
    core_star.png     white-hot core, fine rays and a blue haze
    dirt/dirt_bokeh.png, dirt/dirt_dust.png   lens dirt maps (1920x1080)

Needs numpy:  python make_lens_textures.py
"""
import os

import numpy as np

from make_glare import write_png

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")
rng = np.random.default_rng(7)


def grid(w, h=None):
    """x right, y up, -1..1 across the height (wider images go past 1 in x)"""
    h = h or w
    y, x = np.mgrid[0:h, 0:w] + 0.5
    x = (x - w / 2) * 2.0 / h
    y = -(y - h / 2) * 2.0 / h
    return x, y, np.hypot(x, y), np.arctan2(y, x)


def smooth(v, lo, hi):
    t = np.clip((v - lo) / (hi - lo), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def upsample(a, w, h):
    """bilinear resize of a small random grid"""
    gy = np.linspace(0, a.shape[0] - 1, h)
    gx = np.linspace(0, a.shape[1] - 1, w)
    y0 = np.floor(gy).astype(int); x0 = np.floor(gx).astype(int)
    y1 = np.minimum(y0 + 1, a.shape[0] - 1); x1 = np.minimum(x0 + 1, a.shape[1] - 1)
    fy = smooth(gy - y0, 0, 1)[:, None]; fx = smooth(gx - x0, 0, 1)[None, :]
    top = a[y0][:, x0] * (1 - fx) + a[y0][:, x1] * fx
    bot = a[y1][:, x0] * (1 - fx) + a[y1][:, x1] * fx
    return top * (1 - fy) + bot * fy


def fbm(w, h, base=4, octaves=5):
    """fractal value noise, about 0..1"""
    out = np.zeros((h, w))
    amp, total = 1.0, 0.0
    for o in range(octaves):
        cells = base * 2 ** o
        out += amp * upsample(rng.random((max(2, cells * h // w + 1), cells + 1)), w, h)
        total += amp
        amp *= 0.5
    return out / total


def spectrum(t):
    """t 0..1 -> RGB, red to violet"""
    nm = 690.0 - 280.0 * np.clip(t, 0, 1)
    rgb = np.stack([np.exp(-0.5 * ((nm - c) / s) ** 2) for c, s in ((600, 40), (545, 40), (450, 30))], -1)
    return rgb / rgb.max()


def specks(w, h, count, rmin, rmax, soft=0.5):
    """soft round dots of random size and brightness, radii in pixels"""
    img = np.zeros((h, w))
    for _ in range(count):
        r = rmin * (rmax / rmin) ** rng.random() ** 2
        cx, cy = rng.random() * w, rng.random() * h
        x0, x1 = int(max(0, cx - r - 2)), int(min(w, cx + r + 3))
        y0, y1 = int(max(0, cy - r - 2)), int(min(h, cy + r + 3))
        if x0 >= x1 or y0 >= y1:
            continue
        yy, xx = np.mgrid[y0:y1, x0:x1] + 0.5
        d = np.hypot(xx - cx, yy - cy) / r
        dot = (1 - smooth(d, 1 - soft, 1.0)) * (0.3 + 0.7 * rng.random())
        img[y0:y1, x0:x1] = np.maximum(img[y0:y1, x0:x1], dot)
    return img


def scratches(w, h, count, angle, spread, length):
    img = np.zeros((h, w))
    for _ in range(count):
        a = np.radians(angle + rng.normal(0, spread))
        n = int(length * (0.3 + rng.random()))
        cx, cy = rng.random() * w, rng.random() * h
        t = np.arange(n) - n / 2
        xs = (cx + t * np.cos(a)).astype(int); ys = (cy + t * np.sin(a)).astype(int)
        ok = (xs >= 0) & (xs < w) & (ys >= 0) & (ys < h)
        img[ys[ok], xs[ok]] = np.maximum(img[ys[ok], xs[ok]], 0.3 + 0.7 * rng.random())
    # soften the 1-pixel lines a little
    return (img + np.roll(img, 1, 0) * 0.5 + np.roll(img, 1, 1) * 0.5) / 2.0


def save(name, img, mean):
    """img grey (h, w) or colour (h, w, 3), scaled to the given mean brightness"""
    if img.ndim == 2:
        img = img[..., None].repeat(3, -1)
    img = np.clip(img * (mean / max(img.mean(), 1e-6)), 0, 1)
    path = os.path.join(OUT_DIR, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    write_png(path, (img * 255 + 0.5).astype(np.uint8))
    print("wrote %s (mean %.3f)" % (name, img.mean()))


def disc(r, radius, edge):
    return 1 - smooth(r, radius - edge, radius)


def iris_clean(n=512):
    _, _, r, _ = grid(n)
    fill = disc(r, 0.9, 0.03) * (0.7 + 0.025 * np.cos(r * 110) + 0.1 * (fbm(n, n, 8) - 0.5))
    rim = np.exp(-((r - 0.88) / 0.025) ** 2)
    save("iris_clean.png", fill + 0.6 * rim, 0.356)


def iris_silk(n=512):
    _, y, r, _ = grid(n)
    fill = disc(r, 0.92, 0.08) * (0.75 + 0.35 * (fbm(n, n, 3) - 0.5) - 0.15 * smooth(y, 0.3, 0.9))
    save("iris_silk.png", fill, 0.41)


def iris_messy(n=512):
    _, _, r, a = grid(n)
    ragged = 0.9 + 0.025 * np.interp(a, np.linspace(-np.pi, np.pi, 90), rng.random(90))
    fill = (1 - smooth(r - ragged, -0.02, 0.0)) * (0.55 + 0.05 * np.cos(r * 90) + 0.45 * (fbm(n, n, 16, 4) - 0.5))
    blotch = 1 - 0.7 * specks(n, n, 25, 4, 18)
    rim = np.exp(-((r - ragged + 0.01) / 0.02) ** 2)
    save("iris_messy.png", np.clip(fill * blotch + 0.4 * rim, 0, 1), 0.293)


def iris_ghost(n=512):
    x, y, r, a = grid(n)
    k = np.pi / 8                                          # octagon: distance to the nearest side
    d = r * np.cos(((a + k) % (2 * k)) - k) / np.cos(k)
    fill = disc(d, 0.88, 0.05) * (0.65 + 0.25 * (fbm(n, n, 6) - 0.5))
    bubbles = specks(n, n, 12, 5, 14, soft=0.2) - specks(n, n, 12, 3, 10, soft=0.2)
    rim = np.exp(-((d - 0.86) / 0.03) ** 2)
    save("iris_ghost.png", np.clip(fill + 0.3 * np.abs(bubbles) * fill + 0.35 * rim, 0, 1), 0.329)


def iris_orb(n=512):
    _, y, r, _ = grid(n)
    fill = disc(r, 0.9, 0.04) * (0.55 + 0.3 * smooth(y, -0.9, 0.5) + 0.2 * (fbm(n, n, 4) - 0.5))
    rim = np.exp(-((r - 0.87) / 0.035) ** 2)
    save("iris_orb.png", fill + 0.5 * rim, 0.268)


def smoke(n=1024):
    _, _, r, _ = grid(n)
    save("smoke.png", (0.3 + fbm(n, n, 4, 6)) ** 2 * (1 - smooth(r, 0.0, 0.95)), 0.079)


def glass_smudgy(w=1920, h=1080):
    base = fbm(w, h, 3, 6) ** 2
    lines = scratches(w, h, 700, 35, 12, 260)
    dots = specks(w, h, 260, 3, 30, soft=0.8)
    grey = 0.5 * base + 0.6 * lines + 0.5 * dots
    tint = np.array([0.88, 0.96, 1.15])
    save("glass_smudgy.png", grey[..., None] * tint, 0.165)


def glass_specks(w=1920, h=1080):
    grey = specks(w, h, 2500, 0.8, 4, soft=0.7) + 0.3 * specks(w, h, 60, 6, 20, soft=0.9)
    tint = np.array([0.75, 0.72, 1.4])
    save("glass_specks.png", grey[..., None] * tint, 0.038)


def rainbow_rays(n=1024):
    _, _, r, a = grid(n)
    t = (r - 0.45) / 0.45                                  # red inside, violet outside
    rays = np.interp(a, np.linspace(-np.pi, np.pi, 181), rng.random(181) ** 0.5)
    shape = smooth(t, -0.05, 0.1) * (1 - smooth(t, 0.5 + 0.5 * rays, 1.05))
    save("rainbow_rays.png", spectrum(t) * (shape * (0.4 + 0.6 * rays))[..., None], 0.136)


def rainbow_ring(n=1024):
    _, _, r, _ = grid(n)
    t = (r - 0.8) / 0.1
    grain = rng.random((n, n)) ** 2
    save("rainbow_ring.png", spectrum(t) * (np.exp(-((t - 0.5) / 0.35) ** 2) * (0.1 + 0.9 * grain))[..., None], 0.044)


def core_star(n=800):
    _, _, r, a = grid(n)
    rays = np.interp(a, np.linspace(-np.pi, np.pi, 721), rng.random(721) ** 6)
    star = rays * np.exp(-r / 0.12) + np.exp(-(r / 0.035) ** 2) * 3
    haze = np.exp(-r / 0.35)
    rgb = star[..., None] * np.array([1.0, 1.0, 1.0]) + haze[..., None] * np.array([0.1, 0.35, 0.5])
    save("core_star.png", rgb, 0.038)


def dirt_bokeh(w=1920, h=1080):
    grey = 0.6 * specks(w, h, 300, 6, 60, soft=0.35) + 0.8 * specks(w, h, 1500, 0.8, 3) + 0.15 * fbm(w, h, 3) ** 3
    save("dirt/dirt_bokeh.png", grey, 0.049)


def dirt_dust(w=1920, h=1080):
    grey = specks(w, h, 5000, 1.0, 6) + 0.6 * scratches(w, h, 150, 0, 90, 90) + 0.08 * fbm(w, h, 2, 6) ** 2
    save("dirt/dirt_dust.png", grey, 0.049)


if __name__ == "__main__":
    for f in (iris_clean, iris_silk, iris_messy, iris_ghost, iris_orb, smoke, glass_smudgy, glass_specks,
              rainbow_rays, rainbow_ring, core_star, dirt_bokeh, dirt_dust):
        f()
