"""Run in Blender background mode to rebuild the Meridian counter specimen (metres)."""
from pathlib import Path
from math import cos, exp, pi, sin
import sys

import bpy
import bmesh
from mathutils import Vector, noise


root = Path(__file__).resolve().parents[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
reference = bpy.data.images.load(str(root / "Docs/Images/MeridianVentifactReference.jpg"))
reference.scale(96, 64)
pixels = list(reference.pixels)

# Transverse sections follow the broken base, windward facet and off-centre
# arris in the reference. The unseen back and underside are artist-authored.
vertices, faces = [], []
sections, flank_steps = 56, 21
for section in range(sections + 1):
    t = section / sections
    x = .45 * (t - .5)
    width = .24 * (.45 + .55 * min(1., t / .16)) * (1. - .89 * t ** 1.55)
    height = .15 * (.62 + .38 * min(1., t / .15)) * (1. - .94 * t ** 1.32)
    height *= 1. + .06 * noise.noise(Vector((t * 29., .7, .9)))
    ridge = width * (.10 + .09 * sin(9. * t) + .03 * cos(37. * t))
    width *= 1. + .085 * noise.noise(Vector((t * 20., 2.7, .9)))
    ring = [(x, -.43 * width, .0), (x, .45 * width, .0),
            (x, .50 * width, .15 * height), (x, ridge, height)]
    for step in range(1, flank_steps + 1):
        u = step / flank_steps
        # Three shallow diagonal abrasion flutes, fading at the crest and base.
        grooves = sum(exp(-((t - c - .21 * (1. - u)) / .042) ** 2) for c in (.16, .36, .58))
        relief = .009 * grooves * sin(pi * u)
        offset = 4 * (int(12 + 25 * (1. - u)) * 96 + int(12 + 69 * t))
        fracture = noise.noise(Vector((t * 25., u * 8., 3.2)))
        grain = (.005 * (pixels[offset] - .12) + .0038 * fracture) * sin(pi * u)
        ring.append((x, (1. - u) * ridge - u * .50 * width + relief,
                     height * (1. - .90 * u) + grain + .0008 * cos(43. * t) * u))
    start = len(vertices)
    # The blunt end is a chipped oblique fracture, while the pointed toe is almost planar.
    for vx, vy, vz in ring:
        bevel = .024 * (vy / width + .5) + .011 * (vz / height)
        vertices.append((vx + bevel * (1. - t) ** 6, vy, vz))
    count = len(ring)
    if section:
        for j in range(count):
            a, b = start - count + j, start - count + (j + 1) % count
            faces.extend([(a, b, b + count), (a, b + count, a + count)])
    # Keep cap vertices outside the constant-stride rings.
    if section == 0:
        first_cap = (x + .012, 0., height * .25)
    if section == sections:
        last_cap = (x, 0., height * .25)
for section, center in ((0, first_cap), (sections, last_cap)):
    tip = len(vertices)
    vertices.append(center)
    for j in range(count):
        a, b = section * count + j, section * count + (j + 1) % count
        faces.append((b, a, tip) if section == 0 else (a, b, tip))

mesh = bpy.data.meshes.new("Faceted ventifact")
mesh.from_pydata(vertices, [], faces)
mesh.update()
bm = bmesh.new()
bm.from_mesh(mesh)
bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
assert all(e.is_manifold for e in bm.edges)
assert all(f.calc_area() > 1e-10 for f in bm.faces)
assert bm.calc_volume(signed=True) > 0
bm.to_mesh(mesh)
bm.free()
specimen = bpy.data.objects.new("Meridian wind-faceted basalt", mesh)
bpy.context.collection.objects.link(specimen)
out = root / "Content/SurveyData/MeridianVentifact.obj"
out.parent.mkdir(parents=True, exist_ok=True)
with out.open("w", encoding="ascii", newline="\n") as stream:
    stream.write("# Wind-faceted basalt specimen, metres, +Z up.\n")
    for v in mesh.vertices:
        stream.write("v %.6f %.6f %.6f\n" % tuple(v.co))
    for f in mesh.polygons:
        stream.write("f %d %d %d\n" % tuple(i + 1 for i in f.vertices))
print(f"{out}: {len(mesh.vertices)} vertices, {len(mesh.polygons)} triangles")

if "--render" in sys.argv:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 20
    scene.cycles.use_denoising = True
    mat = bpy.data.materials.new("Basalt")
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = (.07, .063, .062, 1.)
    shader.inputs["Roughness"].default_value = .84
    grain = mat.node_tree.nodes.new("ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 94.
    bump = mat.node_tree.nodes.new("ShaderNodeBump")
    bump.inputs["Distance"].default_value = .0008
    mat.node_tree.links.new(grain.outputs["Fac"], bump.inputs["Height"])
    mat.node_tree.links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    pigment = mat.node_tree.nodes.new("ShaderNodeValToRGB")
    dark, light = pigment.color_ramp.elements
    dark.position, dark.color = .27, (.028, .025, .027, 1.)
    light.position, light.color = .73, (.15, .125, .098, 1.)
    mat.node_tree.links.new(grain.outputs["Fac"], pigment.inputs["Fac"])
    mat.node_tree.links.new(pigment.outputs["Color"], shader.inputs["Base Color"])
    mesh.materials.append(mat)
    bpy.ops.mesh.primitive_plane_add(size=20, location=(0., 0., -.0001))
    ground = bpy.data.materials.new("Neutral inspection bench")
    ground.diffuse_color = (.23, .20, .17, 1.)
    bpy.context.object.data.materials.append(ground)
    scene.world = bpy.data.worlds.new("Soft fill")
    scene.world.color = (.24, .24, .24)
    bpy.ops.object.light_add(type="AREA", location=(-.45, -.28, .60))
    lamp = bpy.context.object
    lamp.data.energy, lamp.data.size = 11., .32
    lamp.rotation_euler = (-lamp.location).to_track_quat("-Z", "Y").to_euler()
    bpy.ops.object.camera_add(location=(-.22, -.80, .52))
    camera = scene.camera = bpy.context.object
    camera.rotation_euler = (Vector((0., 0., .065)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.type, camera.data.ortho_scale = "ORTHO", .55
    scene.render.resolution_x, scene.render.resolution_y = 870, 520
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "JPEG"
    scene.render.filepath = str(root / "Docs/Images/MeridianVentifactModel.jpg")
    bpy.ops.render.render(write_still=True)
