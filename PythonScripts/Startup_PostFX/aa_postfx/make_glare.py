"""Write diffraction glare images (the fine rays around a bright light) into textures/, for the
glare part of the AA Star & Crown flare.

The glare of a lens is the far-field diffraction of its aperture: |FFT(aperture)|^2. Straight blade edges
give the spikes (N blades: N spikes if N is even, 2N if odd), uneven blade edges, dust and scratches give
the fine fur of rays. White light is summed over 24 wavelengths, each the same pattern scaled by its
wavelength (red spreads more): that turns the rings and speckle of one wavelength into radial rays with
coloured fringes.

Needs numpy: run it with Blender's Python, for example
    "C:\\Program Files\\Blender Foundation\\Blender 5.0\\5.0\\python\\bin\\python.exe" make_glare.py
"""
import os
import struct
import zlib

import numpy as np

N = 2048            # FFT grid
PUPIL = 300.0       # aperture radius in grid pixels: bigger = smaller central spot (~ 0.61 N / PUPIL px)
OUT = 1024          # output image size
DECADES = 7.0       # dynamic range kept: rays down to 1e-7 of the peak (longer rays vs the central spot)
STRIDE = 2.0        # grid pixels per output pixel
WAVES = np.linspace(410.0, 690.0, 24)   # nm
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")

# name: blades (0 = round), rotation (degrees), roundness (0 straight blades, 1 circle),
#       edge (blade edge unevenness), dust (specks), scratches, seed. Sizes in % of the aperture radius.
GLARES = {
    # 10 uneven spikes, as on the Laowa Nanomorph clip
    "glare_5blade_dusty": dict(blades=5, rotation=90.0, roundness=0.1, edge=0.6, dust=60, scratches=2, seed=4),
    "glare_9blade_dusty": dict(blades=9, rotation=0.0, roundness=0.15, edge=0.6, dust=60, scratches=3, seed=1),
    "glare_6blade_clean": dict(blades=6, rotation=0.0, roundness=0.0, edge=0.2, dust=10, scratches=0, seed=2),
    "glare_round_fur": dict(blades=0, rotation=0.0, roundness=1.0, edge=0.8, dust=120, scratches=6, seed=3),
}


def aperture(blades, rotation, roundness, edge, dust, scratches, seed):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:N, 0:N].astype(np.float64) - N / 2
    r = np.hypot(x, y)
    th = np.arctan2(y, x)
    d = r - PUPIL                                       # signed distance to the circle, px
    if blades:
        a = np.radians(rotation) + 2 * np.pi * np.arange(blades) / blades
        apothem = PUPIL * np.cos(np.pi / blades)
        poly = np.max([x * np.cos(t) + y * np.sin(t) for t in a], axis=0) - apothem
        d = (1 - roundness) * poly + roundness * d
    # uneven blade edges: a few hundred random bumps around the rim
    k = np.arange(1, 400)
    bumps = np.zeros_like(th)
    for kk, ph, amp in zip(k, rng.uniform(0, 2 * np.pi, k.size), rng.normal(0, 1, k.size) / np.sqrt(k)):
        bumps += amp * np.cos(kk * th + ph)
    u = PUPIL / 100.0
    d += edge * u * bumps / np.abs(bumps).max()
    p = np.clip(0.5 - d, 0.0, 1.0)                      # anti-aliased edge
    for _ in range(dust):
        c = rng.uniform(-PUPIL, PUPIL, 2)
        s = rng.uniform(0.6, 2.5) * u
        p *= 1 - rng.uniform(0.4, 1.0) * np.clip(s + 0.5 - np.hypot(x - c[0], y - c[1]), 0, 1)
    for _ in range(scratches):
        t = rng.uniform(0, np.pi)
        off = rng.uniform(-0.8, 0.8) * PUPIL
        dist = np.abs(x * np.cos(t) + y * np.sin(t) - off)
        p *= 1 - rng.uniform(0.3, 0.7) * np.clip(u - dist, 0, 1)
    return p


def psf(p):
    f = np.fft.fftshift(np.abs(np.fft.fft2(p)) ** 2)
    return f / f.max()


def sample(img, scale):
    """img resampled around its centre, coordinates divided by scale (bilinear), OUT x OUT."""
    c = N / 2
    v = (np.arange(OUT) - OUT / 2) * STRIDE / scale + c
    x0 = np.clip(np.floor(v).astype(int), 0, N - 2)
    fx = np.clip(v - x0, 0, 1)
    rows = img[x0][:, x0] * (1 - fx)[None, :] + img[x0][:, x0 + 1] * fx[None, :]
    rows1 = img[x0 + 1][:, x0] * (1 - fx)[None, :] + img[x0 + 1][:, x0 + 1] * fx[None, :]
    return rows * (1 - fx)[:, None] + rows1 * fx[:, None]


def tone(i):
    """log encoding: 1 at the peak, 0 at 10^-DECADES. The shader raises it to glareContrast."""
    return np.clip(1.0 + np.log10(np.maximum(i, 1e-12)) / DECADES, 0.0, 1.0)


def write_png(path, rgb):
    h, w, _ = rgb.shape
    raw = b"".join(b"\x00" + rgb[row].tobytes() for row in range(h))
    chunk = lambda tag, data: (struct.pack(">I", len(data)) + tag + data
                               + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))
    with open(path, "wb") as fh:
        fh.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                 + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def make(name, **kw):
    f = psf(aperture(**kw))
    lin = np.zeros((OUT, OUT, 3))
    for nm in WAVES:
        # rough eye / sensor response of R G B to this wavelength
        wt = np.exp(-0.5 * ((nm - np.array([600.0, 545.0, 450.0])) / np.array([40.0, 40.0, 30.0])) ** 2)
        lin += sample(f, nm / 550.0)[..., None] * wt
    rgb = tone(lin / lin.max(axis=(0, 1)))
    yy, xx = (np.mgrid[0:OUT, 0:OUT] - OUT / 2) / (OUT / 2)
    rr = np.hypot(xx, yy)
    rgb *= (1 - np.clip((rr - 0.7) / 0.3, 0, 1) ** 2)[..., None]   # fade out before the image edge
    write_png(os.path.join(OUT_DIR, name + ".png"), (rgb * 255 + 0.5).astype(np.uint8))
    print("wrote", name)


if __name__ == "__main__":
    for lName, lArgs in GLARES.items():
        make(lName, **lArgs)
