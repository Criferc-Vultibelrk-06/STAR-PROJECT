"""Generate the tileable 3-D cloud noise volume used by M_MeridianCloud.

Run with a desktop Python that has numpy and Pillow (not the UE interpreter):

    python Tools/CloudNoise/Generate.py [output.png]

The default output is Saved/CloudNoise/CloudNoise.png, which is not committed. The
result is a 2-D atlas of SIZE x SIZE slices (16 columns x 8 rows for SIZE=128) that
Tools/CreateMeridianCloud.py imports and turns into the volume texture
/Game/Survey/Atmosphere/VT_CloudNoise. The atlas is fully determined by SEED and SIZE,
so regenerating it reproduces the committed asset bit for bit.

Channels (all tile seamlessly on every axis):
  R  Perlin-Worley: gradient-noise fBm dilated by low-frequency Worley cells. Gives
     the rounded, billowing cloud bodies.
  G  inverted Worley fBm, 4 cells per tile   (cloud-body breakup)
  B  inverted Worley fBm, 8 cells per tile   (edge erosion)
  A  inverted Worley fBm, 16 cells per tile  (fine edge erosion)
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

SIZE = 128
COLUMNS = 16
SEED = 20261201


def worley(size, cells, rng):
    """Inverted, periodic Worley noise: 1 at feature points, 0 at cell boundaries."""
    points = rng.random((cells, cells, cells, 3), dtype=np.float32)
    coord = (np.arange(size, dtype=np.float32) + .5) * (cells / size)
    x, y, z = np.meshgrid(coord, coord, coord, indexing="ij")
    cx, cy, cz = (np.floor(a).astype(np.int32) for a in (x, y, z))
    best = np.full(x.shape, 9., dtype=np.float32)
    for ox in (-1, 0, 1):
        for oy in (-1, 0, 1):
            for oz in (-1, 0, 1):
                nx, ny, nz = cx + ox, cy + oy, cz + oz
                p = points[nx % cells, ny % cells, nz % cells]
                dx = nx + p[..., 0] - x
                dy = ny + p[..., 1] - y
                dz = nz + p[..., 2] - z
                np.minimum(best, dx * dx + dy * dy + dz * dz, out=best)
    return 1. - np.clip(np.sqrt(best), 0., 1.)


def gradient(size, cells, rng):
    """Periodic gradient (Perlin) noise in about [-1, 1]."""
    g = rng.normal(size=(cells, cells, cells, 3)).astype(np.float32)
    g /= np.linalg.norm(g, axis=-1, keepdims=True)
    coord = (np.arange(size, dtype=np.float32) + .5) * (cells / size)
    x, y, z = np.meshgrid(coord, coord, coord, indexing="ij")
    ix, iy, iz = (np.floor(a).astype(np.int32) for a in (x, y, z))
    fx, fy, fz = x - ix, y - iy, z - iz

    def fade(t):
        return t * t * t * (t * (t * 6. - 15.) + 10.)

    u, v, w = fade(fx), fade(fy), fade(fz)
    total = np.zeros(x.shape, dtype=np.float32)
    for ox in (0, 1):
        for oy in (0, 1):
            for oz in (0, 1):
                c = g[(ix + ox) % cells, (iy + oy) % cells, (iz + oz) % cells]
                dot = c[..., 0] * (fx - ox) + c[..., 1] * (fy - oy) + c[..., 2] * (fz - oz)
                weight = (u if ox else 1. - u) * (v if oy else 1. - v) * (w if oz else 1. - w)
                total += weight * dot
    return total * 1.6


def fbm(fn, size, base, rng, octaves=3):
    total = np.zeros((size, size, size), dtype=np.float32)
    amp, norm = 1., 0.
    for octave in range(octaves):
        total += amp * fn(size, base << octave, rng)
        norm += amp
        amp *= .5
    return total / norm


def remap(v, lo, hi, a, b):
    return a + (v - lo) / np.maximum(hi - lo, 1e-6) * (b - a)


def build(size=SIZE, seed=SEED):
    rng = np.random.default_rng(seed)
    perlin = np.clip(fbm(gradient, size, 4, rng, 4) * .5 + .5, 0., 1.)
    cells = fbm(worley, size, 4, rng, 3)
    # Perlin-Worley (Schneider 2015): dilate the gradient noise with Worley cells.
    shape = np.clip(remap(perlin, cells - 1., 1., 0., 1.), 0., 1.)
    channels = [shape, fbm(worley, size, 4, rng), fbm(worley, size, 8, rng), fbm(worley, size, 16, rng)]
    out = []
    for c in channels:
        lo, hi = np.percentile(c, .5), np.percentile(c, 99.5)
        out.append(np.clip((c - lo) / (hi - lo), 0., 1.))
    return np.stack(out, axis=-1)


def atlas(volume, columns=COLUMNS):
    size = volume.shape[0]
    rows = size // columns
    image = np.zeros((rows * size, columns * size, 4), dtype=np.uint8)
    for z in range(size):
        r, c = divmod(z, columns)
        # Slice z holds volume[x, y, z] with x along the image columns.
        image[r * size:(r + 1) * size, c * size:(c + 1) * size] = \
            np.round(volume[:, :, z].transpose(1, 0, 2) * 255.).astype(np.uint8)
    return image


def main():
    root = Path(__file__).resolve().parents[2]
    target = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "Saved" / "CloudNoise" / "CloudNoise.png"
    target.parent.mkdir(parents=True, exist_ok=True)
    volume = build()
    Image.fromarray(atlas(volume), "RGBA").save(target, optimize=True)
    means = volume.reshape(-1, 4).mean(axis=0)
    print(f"Wrote {target} ({SIZE}^3, seed {SEED}); channel means {np.round(means, 3).tolist()}")


if __name__ == "__main__":
    main()
