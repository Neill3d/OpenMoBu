"""Write caustic ghost textures into textures/: the shapes inside real ghosts, which the iris
images do not have. Grey images tinted by the ghost colour, except the grain ring (colour).

    ghost_astroid.png   bright rim, four-pointed caustic inside (Statera orange ghost, flattened: its far leaf)
    ghost_bean.png      bright rim, kidney caustic inside (Statera pink ghost)
    ghost_caustic_eye.png     swallowtail: two curves into a cusp and a tail on the left, closed by an arc on the right (Helios small hook)
    ghost_mottleband.png tapered cream band with softly fading edges, drawn 10x squeezed (colour, Ultra Vista band)
    ghost_halfring.png  white band around 200 degrees of a circle, short soft ends, long outer fade, fine radial fibres (Helios big iris, turned to face the centre)
    ghost_grainring.png wide speckled band, rainbow streaks on its inner edge (Statera big ring)
    core_fur.png        dense fine fur of rays from the centre, lengths all over the place, no core (colour, Helios)
    core_rays.png       soft core with ~11 thin uneven rays and a fur of finer ones, tips slightly green (colour;
                        Panavision G, stretched sideways by the star layer's glareAspect)
    core_beams.png      soft core with a few long broad beams in uneven clusters, lengths and widths far apart
                        (blue-white, Statera)
    core_spray.png      no core, sun rays all from the exact centre, chaotic lengths, widths and bunches, one long line
                        through it (blue-white; Kowa,
                        squeezed flat by the star layer's glareAspect)
    ghost_rake.png      disc of soft radial strokes near its rim (Lomo fan and feathers: cut by a copy of itself, see wipeMirror)
    core_hair.png       faint hairlines from the centre to the image edge, for a frame-wide star layer (Lomo)
    ghost_wedge.png     soft leaf of fanned stripes (colour, Lomo top corners)
    ghost_cap.png       soft pale lens with a rainbow top edge (colour, Lomo: melts into ghost_tail)
    ghost_tail.png      soft streak from the image centre downward, orange head, pale tip (colour, Lomo: turns around its head)
    ghost_iris.png      wide disc of fine radial rainbow streaks, speckled outside, thin rim (colour, Varo-Panchro: folded by the fold type)
    ghost_irisflow.png  soft bands of colour, grey 0.5 on average (Varo-Panchro: multiplied over ghost_iris and sliding along it)
    ghost_dome.png      soft half disc, brighter at the top (Lomo, inside the big oval)
    ghost_sparkle.png   seamless, grey 0.5 on average: sparse fine bright grains over thin streaks along v (Angenieux plectrum, like the clip's)
    ghost_matter.png    seamless clouds, grey 0.5 on average: red streaked along v, green and blue round (Angenieux: warped and sliding, the fold's living matter)

Needs numpy: run it with Blender's Python, for example
    "C:\Program Files\Blender Foundation\Blender 5.0\5.0\python\bin\python.exe" make_ghosts.py
"""
import os

import numpy as np

from make_glare import write_png

SIZE = 1024
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")


def grid():
    y, x = (np.mgrid[0:SIZE, 0:SIZE] + 0.5) * 2.0 / SIZE - 1.0
    return x, -y, np.hypot(x, y), np.arctan2(-y, x)


def band(v, width):
    return np.exp(-(v / width) ** 2)


def rimmed(line):
    """soft fill + bright rim + the caustic line"""
    _, _, r, _ = grid()
    fill = 1.0 - np.clip((r - 0.82) / 0.16, 0.0, 1.0)
    return np.clip(0.35 * fill + 0.55 * band(r - 0.86, 0.11) + 0.45 * line * fill, 0.0, 1.0)


def astroid():
    x, y, _, _ = grid()
    return rimmed(band(np.abs(x) ** (2 / 3) + np.abs(y) ** (2 / 3) - 0.62 ** (2 / 3), 0.13))


def smooth(v, lo, hi):
    t = np.clip((v - lo) / (hi - lo), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def caustic_eye():
    """swallowtail: two curves meeting in a cusp on the left with a tail, closed by an arc on the right"""
    x, y, _, _ = grid()
    s = np.clip((x + 0.55) / 1.1, 0.0, None)
    h = 0.55 * s ** 1.5
    rightEdge = 0.55 - 0.45 * (y / 0.5) ** 2
    curves = band(np.abs(y) - h, 0.025) * (x > -0.55) * (x < rightEdge + 0.02)
    arc = band(x - rightEdge, 0.03) * (np.abs(y) < 0.5)
    fill = 0.3 * (np.abs(y) < h) * (x < rightEdge)
    tail = band(y, 0.02) * smooth(x, -0.95, -0.7) * (x < -0.5)
    return np.clip(curves + 0.8 * arc + fill + 0.8 * tail, 0.0, 1.0)


def mottle_band():
    """tapered band, warm cream, its long edges and ends fading out softly (Ultra Vista out-of-frame band; the clumps come from the
    layer's live image). Drawn 10x squeezed across x: the ghost's aspect 10 stretches it back"""
    x, y, _, _ = grid()
    w = np.clip(1.0 - x * x, 0.0, 1.0) ** 0.7   # pointed ends
    d = np.abs(y) / np.maximum(w, 1e-3)
    core = np.exp(-(d / 0.5) ** 2) + 0.35 * np.exp(-(d / 0.9) ** 2)   # bright middle with a long soft falloff
    img = core[..., None] * np.array([1.0, 0.94, 0.84])
    return np.clip(img * (np.clip(1.0 - x * x, 0.0, 1.0) ** 0.75 * (1.0 - np.clip((d - 1.2) / 0.6, 0.0, 1.0)))[..., None], 0.0, 1.0)


def halfring():
    """white band around a circle at r 0.72, 200 degrees with short soft ends (Helios big iris: the ends show its swing): soft
    inside, a long fade outside, fine radial iris fibres and slow mottling, no grain"""
    rng = np.random.default_rng(11)
    _, _, r, a = grid()
    x = r - 0.72
    body = np.where(x < 0.0, band(x, 0.07), 0.55 * band(x, 0.07) + 0.45 * np.exp(-x / 0.09))
    k = np.arange(40, 400, 3)
    fibres = sum(rng.uniform(0.3, 1.0) * np.cos(n * a + p) for n, p in zip(k, rng.uniform(0, 6.28, k.size)))
    k = np.arange(3, 14)
    mottle = sum(np.cos(n * a + p) for n, p in zip(k, rng.uniform(0, 6.28, k.size)))
    detail = (1.0 + 0.3 * fibres / np.abs(fibres).max()) * (1.0 + 0.25 * mottle / np.abs(mottle).max())
    return np.clip(0.55 * body * detail * smooth(np.cos(a), -0.32, -0.1) * (1.0 - smooth(r, 0.9, 1.0)), 0.0, 1.0)


def bean():
    _, _, r, a = grid()
    return rimmed(band(r - 0.42 * (1 + 0.7 * np.cos(a - 0.6)), 0.12))


def blur(img, passes, width):
    for _ in range(passes):
        for axis in (0, 1):
            img = sum(np.roll(img, i, axis) for i in range(-width, width + 1)) / (2 * width + 1)
    return img


def grain_ring():
    rng = np.random.default_rng(3)
    _, _, r, a = grid()
    speck = blur(rng.random((SIZE, SIZE)), 1, 1)
    speck = np.clip((speck - speck.mean()) / speck.std() * 0.35 + 0.5, 0.0, 1.0)
    # radial streaks, seamless around the circle
    k = np.arange(40, 400, 7)
    streak = sum(np.cos(n * a + p) for n, p in zip(k, rng.uniform(0, 6.28, k.size)))
    streak = 0.6 + 0.4 * streak / np.abs(streak).max()
    body = np.clip((r - 0.58) / 0.04, 0.0, 1.0) * (1.0 - np.clip((r - 0.7) / 0.28, 0.0, 1.0)) ** 1.5
    t = 1.0 - np.clip((r - 0.6) / 0.12, 0.0, 1.0)   # 1 rainbow on the inner edge, 0 blue-grey outside
    rainbow = np.stack([np.clip(np.abs(np.modf(c + 0.85 * (1.0 - t))[0] * 6.0 - 3.0) - 1.0, 0.0, 1.0)
                        for c in (0.0, 0.67, 0.33)], axis=-1)
    colour = (1 - t)[..., None] * np.array([0.45, 0.6, 0.8]) + t[..., None] * (0.3 + 0.7 * rainbow)
    return colour * (body * speck * speck * streak * 1.6)[..., None]


def core_rays():
    rng = np.random.default_rng(11)
    _, _, r, a = grid()

    def rays(count, jitter, length, width, amp):
        out = np.zeros_like(r)
        for i, ray in enumerate(2 * np.pi * (np.arange(count) + rng.uniform(-jitter, jitter, count)) / count):
            off = np.mod(a - ray + np.pi, 2 * np.pi) - np.pi
            side = r * np.abs(off)                              # distance across the ray
            ln, wd = rng.uniform(*length), rng.uniform(*width)
            taper = 1.0 - np.clip(r / ln, 0.0, 1.0)             # pointed: thinner toward the tip
            out = np.maximum(out, rng.uniform(*amp) * taper ** 2 * np.exp(-(side / (wd * (0.25 + taper))) ** 2)
                             * (np.abs(off) < 1.5))
        return out

    main = rays(11, 0.28, (0.45, 0.95), (0.004, 0.009), (0.35, 1.0))
    fur = rays(70, 0.5, (0.2, 0.6), (0.002, 0.004), (0.08, 0.3))
    glow = 0.9 * np.exp(-(r / 0.09) ** 2) + 0.25 * np.exp(-(r / 0.28) ** 2)
    tip = np.clip(r / 0.6, 0.0, 1.0)[..., None]
    colour = (1 - tip) * np.array([1.0, 1.0, 1.0]) + tip * np.array([0.8, 1.0, 0.75])
    fade = 1.0 - np.clip((r - 0.8) / 0.2, 0.0, 1.0)
    return (main + fur)[..., None] * colour * fade[..., None] + glow[..., None] * np.array([1.0, 1.0, 0.95])


def core_beams():
    rng = np.random.default_rng(29)
    _, _, r, a = grid()

    def rays(angles, length, width, amp):
        out = np.zeros_like(r)
        for ray in angles:
            off = np.mod(a - ray + np.pi, 2 * np.pi) - np.pi
            ln, wd = rng.uniform(*length), rng.uniform(*width)
            taper = 1.0 - np.clip(r / ln, 0.0, 1.0)
            out = out + rng.uniform(*amp) * taper ** 2 * np.exp(-(r * np.abs(off) / (wd * (0.2 + taper))) ** 2) * (np.abs(off) < 1.5)
        return out

    # angles bunched around a few directions, with gaps between the bunches
    centres = rng.uniform(0, 2 * np.pi, 9)
    bunched = np.concatenate([c + rng.normal(0, 0.2, rng.integers(2, 6)) for c in centres])
    beams = rays(bunched, (0.3, 0.95), (0.005, 0.016), (0.12, 0.55))
    fine = rays(rng.uniform(0, 2 * np.pi, 80), (0.15, 0.7), (0.0015, 0.005), (0.04, 0.25))
    glow = 0.85 * np.exp(-(r / 0.06) ** 2) + 0.2 * np.exp(-(r / 0.24) ** 2)
    fade = 1.0 - np.clip((r - 0.8) / 0.2, 0.0, 1.0)
    return ((beams + fine) * fade)[..., None] * np.array([0.85, 0.92, 1.0]) + glow[..., None]


def core_spray():
    rng = np.random.default_rng(41)
    x, y, r, _ = grid()

    def rays(angles, length, width, amp):
        out = np.zeros_like(r)
        for ray in angles:
            along = x * np.cos(ray) + y * np.sin(ray)
            side = np.abs(y * np.cos(ray) - x * np.sin(ray))
            ln, wd = rng.uniform(*length), rng.uniform(*width)
            taper = 1.0 - np.clip(along / ln, 0.0, 1.0)
            out = out + rng.uniform(*amp) ** 2 * taper ** 1.5 * np.exp(-(side / (wd * (0.3 + along.clip(0.0)))) ** 2) * (along > 0.0)
        return out

    centres = rng.uniform(0, 2 * np.pi, 13)
    bunched = np.concatenate([c + rng.normal(0, 0.14, rng.integers(2, 7)) for c in centres])
    broad = rays(bunched, (0.35, 1.0), (0.012, 0.05), (0.2, 0.75))
    fine = rays(rng.uniform(0, 2 * np.pi, 110), (0.15, 0.85), (0.002, 0.012), (0.1, 0.65))
    # the one long line through the core, stretched to about 30 degrees by the layer's glareAspect
    line = rays(np.radians([131.0, 311.0, 305.0]), (0.9, 1.0), (0.006, 0.01), (0.7, 0.85))
    fade = 1.0 - np.clip((r - 0.75) / 0.25, 0.0, 1.0)
    return ((broad + fine + line) * fade)[..., None] * np.array([0.8, 0.9, 1.0])


def core_fur():
    """dense fine fur of rays from the exact centre, lengths all over the place, no core (Helios)"""
    rng = np.random.default_rng(59)
    _, _, r, a = grid()

    def fur(count, length, width, amp):
        t = (a / (2 * np.pi) % 1.0) * count
        i = np.floor(t).astype(int) % count
        off = rng.uniform(-0.25, 0.25, count)[i]
        wd = rng.uniform(*width, count)[i]
        ln = rng.uniform(*length, count)[i]
        am = rng.uniform(*amp, count)[i] ** 2
        return am * np.exp(-((t - np.floor(t) - 0.5 - off) / wd) ** 2) * (1.0 - np.clip(r / ln, 0.0, 1.0)) ** 2

    v = fur(1400, (0.08, 0.55), (0.08, 0.25), (0.2, 0.9)) + 0.8 * fur(500, (0.3, 0.95), (0.06, 0.18), (0.1, 0.8))
    v = np.clip(v / np.percentile(v[(r > 0.05) & (r < 0.3)], 99.0), 0.0, 1.0) ** 0.8
    return (v * (1.0 - np.clip((r - 0.8) / 0.2, 0.0, 1.0)))[..., None] * np.array([0.85, 0.92, 1.0])


def comb(rng, a, count, sharp):
    """random soft strokes around the circle: a value per angle, seamless"""
    v = rng.random(count) ** sharp
    return np.interp((a + np.pi) / (2 * np.pi), np.linspace(0.0, 1.0, count + 1), np.append(v, v[0]))


def ramp(v, lo, hi):
    return np.clip((v - lo) / (hi - lo), 0.0, 1.0)


def rake():
    rng = np.random.default_rng(5)
    _, _, r, a = grid()
    strokes = 1.2 * comb(rng, a, 340, 3.0) + 0.5 * comb(rng, a, 900, 4.0)
    inner = comb(rng, a, 150, 1.0) * 0.25 + 0.5    # every stroke starts and ends at its own radius
    outer = comb(rng, a, 150, 1.0) * 0.12 + 0.82
    return strokes * ramp(r, inner, inner + 0.2) * (1.0 - ramp(r, outer, outer + 0.1))


def hair():
    rng = np.random.default_rng(8)
    _, _, r, a = grid()
    reach = comb(rng, a, 900, 1.0) * 0.7 + 0.3
    return (comb(rng, a, 900, 4.0) + 0.5 * comb(rng, a, 300, 6.0)) * (1.0 - ramp(r / reach, 0.0, 1.0)) * ramp(r, 0.03, 0.2)


def cap():
    x, y, _, _ = grid()
    top = 0.35 - 0.5 * x * x
    bottom = -0.1 + 0.4 * x * x
    body = (1.0 - ramp(y, top - 0.25, top + 0.05)) * ramp(y, bottom - 0.3, bottom + 0.1) * (1.0 - ramp(np.abs(x), 0.6, 0.95))
    t = ramp(y - top, -0.2, 0.14)[..., None]
    rim = np.where(t < 0.5, (1 - 2 * t) * np.array([0.3, 0.9, 0.6]) + 2 * t * np.array([1.0, 0.85, 0.4]),
                   (2 - 2 * t) * np.array([1.0, 0.85, 0.4]) + (2 * t - 1) * np.array([1.0, 0.4, 0.3]))
    glow = band(y - top, 0.16) * (1.0 - ramp(np.abs(x), 0.6, 0.95))
    return blur(body[..., None] * np.array([0.9, 0.9, 0.95]) * 0.7 + glow[..., None] * rim, 3, 14)


def tail():
    x, y, _, _ = grid()
    s = ramp(-y, 0.0, 0.85)                         # 0 at the image centre (the pivot), 1 at the tip
    body = band(x, 0.09 + 0.05 * s) * (1.0 - s) ** 1.2 * ramp(-y, -0.02, 0.1)
    t = ramp(s, 0.0, 0.35)[..., None]
    return blur(body[..., None] * ((1 - t) * np.array([1.0, 0.55, 0.25]) + t * np.array([0.8, 0.85, 1.0])), 3, 12)


def wedge():
    rng = np.random.default_rng(12)
    x, y, _, _ = grid()
    along, across = 0.77 * x - 0.64 * y, 0.64 * x + 0.77 * y      # the leaf lies 40 degrees below the stripes
    leaf = 1.0 - ramp(np.hypot(along / 0.95, across / 0.55), 0.8, 1.0)
    fan = np.arctan2(y, x + 1.6)                                  # stripes spreading from a point left of the image
    k = (fan + 0.7) / 1.4
    stripes = 0.35 + 0.65 * np.interp(k, np.linspace(0.0, 1.0, 15), rng.random(15) ** 1.5)
    hue = np.interp(k, np.linspace(0.0, 1.0, 9), rng.random(9))[..., None]
    return (leaf * stripes)[..., None] * ((1 - hue) * np.array([0.65, 0.8, 1.0]) + hue * np.array([1.0, 0.97, 0.9]))


def iris():
    rng = np.random.default_rng(17)
    _, _, r, a = grid()
    streak = 0.45 + 0.6 * comb(rng, a, 350, 2.0) + 0.5 * comb(rng, a, 1400, 2.0) + 0.3 * comb(rng, a, 3000, 3.0)
    hue = r * 3.0 + 1.5 * comb(rng, a, 900, 1.0)                  # every streak its own colours
    rainbow = np.stack([np.clip(np.abs(np.modf(hue + c)[0] * 6.0 - 3.0) - 1.0, 0.0, 1.0) for c in (0.0, 0.67, 0.33)], axis=-1)
    speck = blur(rng.random((SIZE, SIZE)), 1, 1)
    speck = np.clip((speck - speck.mean()) / speck.std() * 0.35 + 0.5, 0.0, 1.0) ** 2
    t = ramp(r, 0.72, 0.95)
    body = ramp(r, 0.3, 0.45) * (1.0 - ramp(r, 0.93, 0.995)) * streak * ((1 - t) + 1.5 * t * speck)
    patch = 0.04 + 0.12 * comb(rng, a, 30, 2.0)                   # the colours come stronger in patches around the ring
    colour = np.array([0.45, 0.52, 0.62]) + patch[..., None] * rainbow
    return colour * body[..., None] + (0.5 * band(r - 0.975, 0.012))[..., None] * np.array([0.5, 0.65, 0.8])


def irisflow():
    rng = np.random.default_rng(31)
    _, _, r, a = grid()
    hue = r * 5.0 + 0.8 * comb(rng, a, 40, 1.0) + 0.3 * comb(rng, a, 400, 1.0)
    rainbow = np.stack([np.clip(np.abs(np.modf(hue + c)[0] * 6.0 - 3.0) - 1.0, 0.0, 1.0) for c in (0.0, 0.67, 0.33)], axis=-1)
    bands = 0.5 + 0.5 * np.cos(r * 16.0 + 6.0 * comb(rng, a, 24, 1.0))       # the colours and the light come in soft bands
    strength = comb(rng, a, 25, 2.0) * bands
    streak = 0.75 + 0.5 * comb(rng, a, 900, 2.0)
    return (0.5 + (strength * 0.6)[..., None] * (rainbow - 0.45)) * (streak * (0.75 + 0.5 * bands))[..., None]


def sparkle():
    rng = np.random.default_rng(53)
    fy, fx = np.meshgrid(np.fft.fftfreq(SIZE) * SIZE, np.fft.fftfreq(SIZE) * SIZE, indexing="ij")

    def band(stretch, cut):
        n = np.fft.ifft2(np.fft.fft2(rng.standard_normal((SIZE, SIZE))) * np.exp(-(np.hypot(fx, fy * stretch) / cut) ** 2)).real
        return (n - n.mean()) / n.std()

    grains = np.clip(band(1.0, 150.0) - 1.3, 0.0, None)   # only the peaks: sparse soft bright grains
    streaks = band(40.0, 300.0)                            # thin lines along v
    v = 0.35 * np.tanh(grains / np.percentile(grains[grains > 0], 90)) + 0.035 * streaks
    v = 0.5 + v - v.mean()
    return np.repeat(np.clip(v, 0.0, 1.0)[..., None], 3, axis=-1)


def matter():
    rng = np.random.default_rng(47)
    fy, fx = np.meshgrid(np.fft.fftfreq(SIZE) * SIZE, np.fft.fftfreq(SIZE) * SIZE, indexing="ij")

    def clouds(stretch):
        f = np.hypot(fx, fy * stretch)
        n = np.fft.ifft2(np.fft.fft2(rng.standard_normal((SIZE, SIZE))) * np.exp(-(f / 120.0) ** 2) / (f + 3.0) ** 1.3).real
        return 0.5 + 0.2 * (n - n.mean()) / n.std()

    return np.stack([clouds(4.0), clouds(1.0), clouds(1.0)], axis=-1)


def dome():
    x, y, _, _ = grid()
    d = np.hypot(x, (y + 0.55) / 1.2)
    return (1.0 - ramp(d, 0.75, 0.95)) * ramp(y, -0.6, 0.35) ** 1.5 * (1.0 - ramp(np.abs(x), 0.8, 0.95))


def save(name, img):
    if img.ndim == 2:
        img = np.stack([img] * 3, axis=-1)
    write_png(os.path.join(OUT_DIR, name + ".png"), (np.clip(img, 0.0, 1.0) * 255 + 0.5).astype(np.uint8))
    print("wrote", name)


if __name__ == "__main__":
    save("ghost_astroid", astroid())
    save("ghost_bean", bean())
    save("ghost_caustic_eye", caustic_eye())
    save("ghost_halfring", halfring())
    save("ghost_mottleband", mottle_band())
    save("ghost_grainring", grain_ring())
    save("core_rays", core_rays())
    save("core_beams", core_beams())
    save("core_spray", core_spray())
    save("core_fur", core_fur())
    save("ghost_rake", rake())
    save("core_hair", hair())
    save("ghost_wedge", wedge())
    save("ghost_cap", cap())
    save("ghost_tail", tail())
    save("ghost_dome", dome())
    save("ghost_iris", iris())
    save("ghost_irisflow", irisflow())
    save("ghost_matter", matter())
    save("ghost_sparkle", sparkle())
