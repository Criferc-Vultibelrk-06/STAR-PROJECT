"""Blender 5 background authoring. Pass -- --reference IMAGE [--render PNG]."""
import argparse
import math
from pathlib import Path
import random
import sys

import bpy
from mathutils import Vector


ROOT = Path(__file__).resolve().parents[1]
args = argparse.ArgumentParser(description=__doc__)
args.add_argument("--reference", type=Path, required=True)
args.add_argument("--render", type=Path)
options = args.parse_args(sys.argv[sys.argv.index("--") + 1:])
bpy.ops.wm.read_factory_settings(use_empty=True)
reference = bpy.data.images.load(str(options.reference.resolve()))
reference.scale(96, 64)
pixels = list(reference.pixels)
rng = random.Random(1749)
vertices, faces, colors = [], [], []


def sample_reference(x, y):
    # Linear RGB swatches within the central rock exposure, excluding sky and frame edges.
    u = max(0.15, min(0.85, 0.50 + 0.12 * x))
    v = max(0.14, min(0.54, 0.34 + 0.09 * y))
    offset = 4 * (int(v * 63) * 96 + int(u * 95))
    rgb = pixels[offset:offset + 3]
    value = 0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2]
    return rgb, value


def clip_to_nearest(poly, site, other):
    # Retain the portion of the footprint closer to this cooling centre.
    dx, dy = other[0] - site[0], other[1] - site[1]
    limit = 0.5 * (dx * (other[0] + site[0]) + dy * (other[1] + site[1]))
    result = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        da = a[0] * dx + a[1] * dy - limit
        db = b[0] * dx + b[1] * dy - limit
        if da <= 0:
            result.append(a)
        if (da < 0) != (db < 0):
            t = da / (da - db)
            result.append((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])))
    return result


def rock(poly, height, rgb, column):
    cx = sum(p[0] for p in poly) / len(poly)
    cy = sum(p[1] for p in poly) / len(poly)
    sx, sy = rng.uniform(-.29, .29), rng.uniform(-.28, .28)
    tilted = [sx * (x-cx) + sy * (y-cy) + rng.uniform(-.045, .045) for x, y in poly]
    # Vertical joints develop along distinct cooling directions, then flake
    # at their upper edges. Keep the base footprint aligned with neighbours.
    lean_x, lean_y = rng.uniform(-.055,.055), rng.uniform(-.042,.042)
    chipped = [rng.uniform(.70,.98) if rng.random()<.36 else .985 for _ in poly]
    fracture = rng.uniform(.38, .65)
    profile = [(0., .96), (fracture, .985), (fracture + .012, .945),
               (fracture + .025, .976), (rng.uniform(.89,.97), .967), (1., .945)] if column else [
                   (0., .68), (.38, 1.), (.83, .74), (1., .46)]
    start, n = len(vertices), len(poly)
    for tier, (z, scale) in enumerate(profile):
        ring = len(vertices)
        for k, (x, y) in enumerate(poly):
            width = scale * (chipped[k] if tier == len(profile)-1 else 1.)
            vertices.append((cx + width * (x-cx) + z*height*lean_x,
                             cy + width * (y-cy) + z*height*lean_y,
                             -.035 + z * (height + tilted[k])))
            if tier:
                lo, nxt = ring - n + k, ring - n + (k+1) % n
                faces.extend([(lo, nxt, nxt+n), (lo, nxt+n, lo+n)])
                shade = .82 if tier == 2 and column else rng.uniform(.91,1.06)
                colors.extend([tuple(c*shade for c in rgb)]*2)
    for k in range(1,n-1):
        faces.append((start,start+k+1,start+k))
        colors.append(rgb)
        faces.append((ring,ring+k,ring+k+1))
        colors.append(tuple(c*1.18 for c in rgb))


# Unequally spaced contraction centres generate interlocking five-, six- and
# seven-sided cross-sections. The scarp falls away into freestanding talus.
sites = []
for row in range(-3, 4):
    for col in range(-4, 5):
        x = (col + .5*(row%2))*.66 + rng.uniform(-.13,.13)
        y = row*.55 + rng.uniform(-.12,.12)
        if (x/2.85)**2 + (y/1.68)**2 < 1:
            sites.append((x,y))
outline = [(2.88*math.cos(i*math.tau/20), 1.72*math.sin(i*math.tau/20)) for i in range(20)]
for x,y in sites:
    poly = outline
    for neighbour in sites:
        if neighbour != (x,y):
            poly = clip_to_nearest(poly, (x,y), neighbour)
    rgb, value = sample_reference(x, y)
    prominence = math.exp(-((x+.65)/1.82)**2 - ((y-.48)/.90)**2)
    height = min(2.9, .24 + 2.24*prominence + .48*math.sqrt(value) + rng.uniform(-.10,.14))
    pigment = tuple(.032 + .24*c for c in rgb)
    rock(poly, height, pigment, True)
for _ in range(37):
    azimuth = rng.uniform(math.pi*.84, math.pi*2.15)
    x = 2.93 * math.cos(azimuth) + rng.uniform(-.26,.26)
    y = 1.92 * math.sin(azimuth) + rng.uniform(-.18,.18)
    count, size = rng.randint(4,7), rng.uniform(.105,.35)
    angles = [math.tau*(i+rng.uniform(-.19,.19))/count for i in range(count)]
    poly = [(x+size*math.cos(a),y+.65*size*math.sin(a)) for a in angles]
    rgb, value = sample_reference(x,y)
    rock(poly, size*rng.uniform(.65,1.35), tuple(.045+.27*c for c in rgb), False)

mesh = bpy.data.meshes.new("QuarryBasalt")
mesh.from_pydata(vertices,[],faces)
mesh.update()
obj = bpy.data.objects.new(mesh.name,mesh)
bpy.context.collection.objects.link(obj)
palette = mesh.color_attributes.new(name="BasaltPalette", type="FLOAT_COLOR", domain="CORNER")
for face, color in zip(mesh.polygons, colors):
    for index in face.loop_indices:
        palette.data[index].color = (*color,1.)
mat = bpy.data.materials.new("Quarry basalt")
mat.use_nodes = True
attribute = mat.node_tree.nodes.new("ShaderNodeVertexColor")
attribute.layer_name = palette.name
shader = mat.node_tree.nodes.get("Principled BSDF")
noise = mat.node_tree.nodes.new("ShaderNodeTexNoise")
noise.inputs["Scale"].default_value = 63.
noise.inputs["Detail"].default_value = 4.
grain = mat.node_tree.nodes.new("ShaderNodeBump")
grain.inputs["Distance"].default_value = .014
grain.inputs["Strength"].default_value = .25
tint = mat.node_tree.nodes.new("ShaderNodeMixRGB")
tint.blend_type = "MULTIPLY"
tint.inputs[0].default_value = .52
mat.node_tree.links.new(attribute.outputs["Color"],tint.inputs[1])
mat.node_tree.links.new(noise.outputs["Fac"],tint.inputs[2])
mat.node_tree.links.new(tint.outputs[0],shader.inputs["Base Color"])
mat.node_tree.links.new(noise.outputs["Fac"],grain.inputs["Height"])
mat.node_tree.links.new(grain.outputs[0],shader.inputs["Normal"])
shader.inputs["Roughness"].default_value = .89
obj.data.materials.append(mat)

out = ROOT/"Content"/"SurveyData"/"QuarryBasalt.obj"
out.parent.mkdir(parents=True,exist_ok=True)
with out.open("w",encoding="utf-8",newline="\n") as f:
    f.write("# Quarry basalt. Blender metres, +Z up.\n")
    for x,y,z in vertices:
        f.write(f"v {x:.6f} {y:.6f} {z:.6f}\n")
    for a,b,c in faces:
        f.write(f"f {a+1} {b+1} {c+1}\n")
print(f"{out}: {len(vertices)} vertices, {len(faces)} triangles")

if options.render:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 16
    scene.cycles.use_denoising = True
    scene.world = bpy.data.worlds.new("Field light")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs["Color"].default_value=(.55,.62,.73,1.)
    scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value=.45
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0,0,-.036))
    ground = bpy.data.materials.new("Neutral substrate")
    ground.diffuse_color=(.105,.094,.08,1.)
    bpy.context.object.data.materials.append(ground)
    bpy.ops.object.light_add(type="AREA",location=(-4,-4,8))
    lamp=bpy.context.object
    lamp.data.energy=1800
    lamp.data.shape="DISK"
    lamp.data.size=4.
    lamp.rotation_euler=(-lamp.location).to_track_quat("-Z","Y").to_euler()
    bpy.ops.object.camera_add(location=(4.6,-10.2,5.4))
    scene.camera=bpy.context.object
    scene.camera.data.type="ORTHO"
    scene.camera.data.ortho_scale=8.
    scene.camera.rotation_euler=(Vector((0,0,1.05))-scene.camera.location).to_track_quat("-Z","Y").to_euler()
    scene.render.resolution_x,scene.render.resolution_y=900,550
    scene.render.resolution_percentage=100
    options.render.parent.mkdir(parents=True,exist_ok=True)
    scene.render.filepath=str(options.render.resolve())
    bpy.ops.render.render(write_still=True)
