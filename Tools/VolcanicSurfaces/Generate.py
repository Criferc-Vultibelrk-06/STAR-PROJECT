"""Generate the seamless volcanic surface tiles (RGBA: colour gain, normal XY, roughness).

Original procedural textures for the volcanic surface material, made only by this script
from a fixed seed; no third-party images. Each tile covers a fixed physical size (TILE_METERS,
also set as the material's tile parameters), so detail keeps one scale on any surface.
Run: python Tools/VolcanicSurfaces/Generate.py  (numpy, Pillow)
"""
from pathlib import Path
import numpy as np
from PIL import Image

root = Path(__file__).parent
SIZE = 1024
TILE_METERS = {'BasaltSide': 6., 'BasaltTop': 6., 'Rubble': 4., 'Dust': 3., 'Scoria': 2.5}
rng = np.random.default_rng(140301)
y, x = np.mgrid[:SIZE, :SIZE].astype(np.float64)


def noise(cells):
    """Periodic value noise with `cells` cells across the tile."""
    seeds = rng.normal(0, 1, (cells, cells))
    px, py = x * cells / SIZE, y * cells / SIZE
    a, b = px.astype(int) % cells, py.astype(int) % cells
    u, v = px - np.floor(px), py - np.floor(py)
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    a1, b1 = (a + 1) % cells, (b + 1) % cells
    return (seeds[b, a] * (1 - u) + seeds[b, a1] * u) * (1 - v) + (seeds[b1, a] * (1 - u) + seeds[b1, a1] * u) * v


def fbm(cells, octaves=4):
    total, amp = 0., 1.
    for i in range(octaves):
        total = total + amp * noise(cells * 2 ** i)
        amp *= .5
    return total / (2 - 2 ** (1 - octaves))


def cells(count, jitter=.85):
    """Periodic jittered-grid Voronoi: nearest and second distances (in cell units) and cell id."""
    pts = rng.random((count, count, 2)) * jitter + (1 - jitter) / 2
    px, py = x * count / SIZE, y * count / SIZE
    cx, cy = np.floor(px).astype(int), np.floor(py).astype(int)
    f1 = np.full(x.shape, 9.)
    f2 = np.full(x.shape, 9.)
    ident = np.zeros(x.shape, int)
    ox = np.zeros(x.shape)
    oy = np.zeros(x.shape)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            nx, ny = cx + dx, cy + dy
            p = pts[ny % count, nx % count]
            d = np.hypot(nx + p[..., 0] - px, ny + p[..., 1] - py)
            closer = d < f1
            f2 = np.where(closer, f1, np.minimum(f2, d))
            ident = np.where(closer, (ny % count) * count + nx % count, ident)
            ox = np.where(closer, px - nx - p[..., 0], ox)
            oy = np.where(closer, py - ny - p[..., 1], oy)
            f1 = np.minimum(f1, d)
    cells.offset = (ox, oy)
    return f1, f2, ident


def save(name, gain, height_m, rough):
    """Normals from a height field in metres, at the tile's physical pixel size."""
    pixel = TILE_METERS[name] / SIZE
    dx = (np.roll(height_m, -1, 1) - np.roll(height_m, 1, 1)) / (2 * pixel)
    dy = (np.roll(height_m, -1, 0) - np.roll(height_m, 1, 0)) / (2 * pixel)
    norm = np.sqrt(1 + dx * dx + dy * dy)
    data = np.stack((gain, .5 - .5 * dx / norm, .5 - .5 * dy / norm, rough), -1)
    Image.fromarray(np.uint8(np.clip(data, 0, 1) * 255 + .5)).save(root / (name + '.png'))


def unit(a):
    return (a - a.min()) / (a.max() - a.min())


# Columnar basalt seen from the side (6 m): columns 0.3-1.2 m across run along the tile's V axis,
# which the material aligns with the local vertical. Each column shows two weathered facets, its
# edges wander slightly, and irregular cross joints break it into blocks.
widths = rng.uniform(.3, 1.2, 12)
widths *= 6. / widths.sum()
edges = np.concatenate(([0.], np.cumsum(widths))) / 6. * SIZE
wander = noise(6) * 7. + noise(23) * 2.  # pixels
xw = (x + wander) % SIZE
column = np.clip(np.searchsorted(edges, xw, side='right') - 1, 0, 11)
s = (xw - edges[column]) / (edges[column + 1] - edges[column])
ridge = rng.uniform(.35, .65, 12)[column]
facet = np.where(s < ridge, s / ridge, (1 - s) / (1 - ridge))  # two flat faces meeting at a ridge
facet_tone = np.where(s < ridge, rng.normal(0, 1, 12)[column], rng.normal(0, 1, 12)[column])
shade = rng.normal(0, 1, 12)[column]
joints = np.zeros(x.shape)
block = np.zeros(x.shape)
jitter = noise(31) * 6.
for c in range(12):
    cuts = np.cumsum(rng.uniform(.4, 1.8, 12)) / 6. * SIZE
    cuts = cuts[cuts < SIZE]
    mask = column == c
    rows = (y[mask] + jitter[mask] + (xw[mask] - edges[c]) * rng.uniform(-.25, .25)) % SIZE
    distance = np.min(np.minimum(np.abs(rows[:, None] - cuts[None, :]), SIZE - np.abs(rows[:, None] - cuts[None, :])), 1)
    joints[mask] = np.exp(-distance ** 2 / 30.)  # open cross joints about 5-8 cm wide
    block[mask] = rng.normal(0, 1, len(cuts) + 1)[np.searchsorted(cuts, rows)]
varnish = unit(fbm(5)) * .6 + unit(np.repeat(fbm(24)[:1, :], SIZE, 0)) * .4  # streaks running down the face
fine = fbm(64, 4)
pits = cells(60, .95)[0]
pits = np.clip(1 - pits / .3, 0, 1) ** 2
groove = np.exp(-np.minimum(s, 1 - s) ** 2 / .004)
height = .06 * facet + .02 * block - .04 * groove - .035 * joints + .006 * fine - .004 * pits
gain = unit(.55 + .10 * shade + .10 * facet_tone + .14 * block + .12 * varnish + .08 * fine
            - .45 * groove - .5 * joints - .08 * pits)
save('BasaltSide', .2 + .8 * gain, height, np.clip(.6 + .12 * fine + .12 * groove + .1 * joints - .1 * varnish, 0, 1))

# Basalt column tops (6 m): polygonal cross sections where the columns meet flat or gently sloping
# ground, with cracked rims and a slight dome.
f1, f2, ident = cells(9)
crack = np.exp(-((f2 - f1) / .05) ** 2)
tone = rng.normal(0, 1, 81)[ident]
fine = fbm(64, 3)
height = .03 * np.clip(1 - f1, 0, 1) - .04 * crack + .006 * fine + .006 * tone
gain = unit(.6 + .08 * tone + .08 * fine - .5 * crack + .08 * fbm(8))
save('BasaltTop', .25 + .75 * gain, height, np.clip(.66 + .1 * fine + .15 * crack, 0, 1))

# Talus rubble (4 m): angular blocks of 0.2-0.9 m with flat, tilted faces; low crevices take
# dust or scoria in the material.
def blocks(count, size_range, tilt):
    """Angular stones: each Voronoi cell shrunk away from its edges by a random gap, with a tilted top."""
    f1, f2, ident = cells(count, .9)
    ox, oy = cells.offset
    n = count * count
    gap = rng.uniform(.04, .22, n)[ident]
    lift = rng.uniform(*size_range, n)[ident]
    gx, gy = rng.normal(0, tilt, n)[ident], rng.normal(0, tilt, n)[ident]
    body = np.clip(((f2 - f1) - gap) / .16, 0, 1) ** .7
    return body * np.clip(lift + gx * ox + gy * oy, .05, None), ident, body

big, ida, body_a = blocks(6, (.6, 1.), .6)
small, idb, body_b = blocks(15, (.3, .7), .45)
grit_f1, _, _ = cells(48, .95)
pebbles = np.clip(1 - grit_f1 / .3, 0, 1) ** .8 * .25
rubble = np.maximum(np.maximum(big, small * .75), pebbles)
fine = fbm(96, 3)
height = .3 * rubble + .004 * fine
on_block = rubble > .08
tone = np.where(big >= small * .75, rng.normal(0, 1, 36)[ida], rng.normal(0, 1, 225)[idb])
gain = unit(.12 + .7 * np.clip(rubble, 0, 1) ** .5 + .1 * tone * on_block + .06 * fine)
save('Rubble', .08 + .92 * gain, height, np.clip(.74 + .1 * fine - .12 * rubble, 0, 1))

# Ochre dust (3 m): fine wind ripples about 0.15 m apart, bent by a low-frequency warp, plus grit.
warp = fbm(4) * 1.6
ripple = np.sin(2 * np.pi * (x + y * .35) / (SIZE / 20.) + warp * 2.5)
grit_f1, _, grit_id = cells(40)
grit = np.clip(1 - grit_f1 / .22, 0, 1) * (rng.random(1600)[grit_id] > .82)
fine = fbm(128, 3)
height = .006 * ripple + .008 * grit + .002 * fine + .02 * fbm(3)
gain = unit(.6 + .05 * ripple + .12 * fbm(6) + .05 * fine - .15 * grit)
save('Dust', .55 + .45 * gain, height, np.clip(.86 + .05 * fine - .05 * grit, 0, 1))

# Red scoria (2.5 m): clinkery lumps riddled with vesicles; rough and dark in the pits.
f1c, _, idc = cells(10, .95)
lumps = np.clip(1 - f1c / .7, 0, 1) ** .5 * rng.uniform(.5, 1, 100)[idc]
v1, _, _ = cells(70, .95)
v2, _, _ = cells(150, .95)
vesicles = np.clip(1 - v1 / .35, 0, 1) ** 2 + .6 * np.clip(1 - v2 / .3, 0, 1) ** 2
fine = fbm(96, 3)
height = .06 * lumps - .02 * vesicles + .003 * fine
gain = unit(.5 + .35 * lumps - .4 * vesicles + .08 * fine + .1 * fbm(5))
save('Scoria', .3 + .7 * gain, height, np.clip(.82 + .1 * vesicles + .05 * fine, 0, 1))
print('wrote', ', '.join(TILE_METERS))
