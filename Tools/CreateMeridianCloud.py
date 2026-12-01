"""Build the Meridian cloud volume material in the full Unreal Editor.

    python Tools/CloudNoise/Generate.py              # desktop Python with numpy + Pillow
    UnrealEditor-Cmd StarProject.uproject -run=pythonscript -script=Tools/CreateMeridianCloud.py

Creates or rebuilds, under /Game/Survey/Atmosphere:
  T_CloudNoiseAtlas   2-D import of Saved/CloudNoise/CloudNoise.png (editor-only source)
  VT_CloudNoise       128^3 volume texture made from the atlas, wrap addressing
  M_MeridianCloud     volumetric cloud material; density from Tools/SurfaceShaders/MeridianCloud.ush

Rerunning replaces the material graph and the textures in place (no duplicate nodes or
assets) and touches nothing else. M_BasinCloud is left as it was for A/B comparison.
Parameter defaults below are the Meridian look. At runtime UAtmosphereVisualComponent
(Source/StarProject/AtmosphereVisuals.cpp) drives every parameter through a dynamic instance.
"""
from pathlib import Path

import unreal as u

folder = "/Game/Survey/Atmosphere"
here = Path(__file__).resolve().parent
root = here.parent
assets = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
SIZE = 128  # must match Tools/CloudNoise/Generate.py

# --- Noise volume ---------------------------------------------------------------------
atlas_png = root / "Saved" / "CloudNoise" / "CloudNoise.png"
if not atlas_png.exists():
    raise RuntimeError(f"Run Tools/CloudNoise/Generate.py first; missing {atlas_png}")
task = u.AssetImportTask()
task.filename = str(atlas_png)
task.destination_path = folder
task.destination_name = "T_CloudNoiseAtlas"
task.automated = True
task.replace_existing = True
task.save = False
tools.import_asset_tasks([task])
atlas = u.load_asset(folder + "/T_CloudNoiseAtlas")
assert atlas, "atlas import failed"
atlas.set_editor_property("srgb", False)
atlas.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
atlas.set_editor_property("mip_gen_settings", u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
atlas.set_editor_property("never_stream", True)
assert assets.save_loaded_asset(atlas, False)

volume_path = folder + "/VT_CloudNoise"
if assets.does_asset_exist(volume_path):
    volume = u.load_asset(volume_path)
else:
    # The factory's initial texture is not exposed to Python; the source is assigned below.
    volume = tools.create_asset("VT_CloudNoise", folder, u.VolumeTexture, u.VolumeTextureFactory())
assert volume, "volume texture creation failed"
volume.set_editor_property("srgb", False)
volume.set_editor_property("compression_settings", u.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
volume.set_editor_property("address_mode", u.TextureAddress.TA_WRAP)
# Each property change runs UVolumeTexture::PostEditChangeProperty, which re-reads the atlas.
volume.set_editor_property("source2d_texture", atlas)
volume.set_editor_property("source2d_tile_size_x", SIZE)
volume.set_editor_property("source2d_tile_size_y", SIZE)
assert volume.get_editor_property("source2d_tile_size_x") == SIZE, "tile size"  # dimensions: StarProject.Atmosphere.Visual.Configuration
assert assets.save_loaded_asset(volume, False)

# --- Material ---------------------------------------------------------------------------
name = "M_MeridianCloud"
path = folder + "/" + name
# delete_all_material_expressions keeps the volumetric advanced output node, so a rerun would
# add a second one. Recreate the material instead; nothing else references it on disk.
if assets.does_asset_exist(path):
    assert assets.delete_asset(path), path
m = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
m.set_editor_property("material_domain", u.MaterialDomain.MD_VOLUME)
m.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE)
m.set_editor_property("used_with_volumetric_cloud", True)


def node(cls, x, y):
    return edit.create_material_expression(m, cls, x, y)


def link(a, a_out, b, b_in):
    assert edit.connect_material_expressions(a, a_out, b, b_in), (a_out, b_in)


def vector(param, value, y, group="Cloud"):
    n = node(u.MaterialExpressionVectorParameter, -1100, y)
    n.set_editor_property("parameter_name", param)
    n.set_editor_property("default_value", u.LinearColor(*value))
    n.set_editor_property("group", group)
    return n


def scalar(param, value, y, group="Lighting"):
    n = node(u.MaterialExpressionScalarParameter, -300, y)
    n.set_editor_property("parameter_name", param)
    n.set_editor_property("default_value", value)
    n.set_editor_property("group", group)
    return n


# Planet-relative kilometres. World position and centre are both large-world (double)
# values; the subtraction happens before the result is demoted to float.
world = node(u.MaterialExpressionWorldPosition, -1500, -300)
center = node(u.MaterialExpressionDoubleVectorParameter, -1500, -180)
center.set_editor_property("parameter_name", "PlanetCenter")
center.set_editor_property("group", "Placement")
relative = node(u.MaterialExpressionSubtract, -1300, -260)
link(world, "XYZ", relative, "A")
link(center, "", relative, "B")
km = node(u.MaterialExpressionMultiply, -1180, -260)
link(relative, "", km, "A")
km.set_editor_property("const_b", 1e-5)

density = node(u.MaterialExpressionCustom, -700, 0)
density.set_editor_property("description", "Meridian cloud extinction")
density.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT1)
density.set_editor_property("code", (here / "SurfaceShaders" / "MeridianCloud.ush").read_text(encoding="utf-8"))
pins = []
for key in ["P", "Body", "Layer", "Cover", "Wind", "Scale", "Sun", "Noise"]:
    pin = u.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)
density.set_editor_property("inputs", pins)
outs = []
for key, kind in [("HeightFraction", "CMOT_FLOAT1"), ("Ambient", "CMOT_FLOAT3")]:
    pin = u.CustomOutput()
    pin.set_editor_property("output_name", key)
    pin.set_editor_property("output_type", getattr(u.CustomMaterialOutputType, kind))
    outs.append(pin)
density.set_editor_property("additional_outputs", outs)

link(km, "", density, "P")
defaults = [
    ("Body", (0., 0., 0., 1.)),              # planet local-to-world rotation quaternion
    ("Layer", (1500., 3., 7., .7)),          # datum radius km, base km, top km, base softness km
    ("Cover", (.5, .0055, .55, .75)),        # coverage, extinction 1/m, cumuliform, erosion
    ("Wind", (0., 0., 0., 0.)),              # displacement km (planet frame), evolution phase
    ("Scale", (190., 13., 2.1, 1.)),         # weather km, shape tile km, detail tile km, detail on
    ("Sun", (.58, .72, -.38, .22)),          # unit vector to the star (body frame), ambient luminance per lux
]
y = 0
for key, value in defaults:
    link(vector(key, value, y), "RGBA", density, key)  # all packed inputs are float4
    y += 130
noise = node(u.MaterialExpressionTextureObjectParameter, -1100, y)
noise.set_editor_property("parameter_name", "Noise")
noise.set_editor_property("texture", volume)
noise.set_editor_property("sampler_type", u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
link(noise, "", density, "Noise")

# Extinction drives the volume; a sky-ambient source term proportional to it stands in for
# the missing SkyLight. Albedo is a slightly warm, mineral-tinted condensate.
assert edit.connect_material_property(density, "", u.MaterialProperty.MP_SUBSURFACE_COLOR)
albedo = vector("Albedo", (.93, .91, .875, 1.), -260, "Lighting")
assert edit.connect_material_property(albedo, "", u.MaterialProperty.MP_BASE_COLOR)
fill = node(u.MaterialExpressionMultiply, -300, 520)
link(density, "", fill, "A")
link(density, "Ambient", fill, "B")
fill_tint = node(u.MaterialExpressionMultiply, -150, 520)
link(fill, "", fill_tint, "A")
link(albedo, "RGB", fill_tint, "B")
assert edit.connect_material_property(fill_tint, "", u.MaterialProperty.MP_EMISSIVE_COLOR)

out = node(u.MaterialExpressionVolumetricAdvancedMaterialOutput, 0, 200)
# Self-shadowing from the cloud shadow map instead of a secondary ray march per sample, and no
# ground bounce: together they halve the cloud cost on the reference iGPU (Docs §8).
out.set_editor_property("ray_march_volume_shadow", False)
out.set_editor_property("ground_contribution", False)
out.set_editor_property("gray_scale_material", False)
out.set_editor_property("clamp_multi_scattering_contribution", True)
out.set_editor_property("multi_scattering_approximation_octave_count", 1)
out.set_editor_property("per_sample_phase_evaluation", False)
# Two-lobe Henyey-Greenstein: a strong forward lobe for silver linings toward the star and a
# weak back lobe for the sun-facing side. Multiple-scattering octaves brighten dense cores.
y = 200
for key, value, pin in [("PhaseForward", .62, "PhaseG"), ("PhaseBackward", -.22, "PhaseG2"),
                        ("PhaseBlend", .28, "PhaseBlend"),
                        ("MultiScatterContribution", .5, "MultiScatteringContribution"),
                        ("MultiScatterOcclusion", .5, "MultiScatteringOcclusion"),
                        ("MultiScatterEccentricity", .55, "MultiScatteringEccentricity")]:
    link(scalar(key, value, y), "", out, pin)
    y += 90

edit.recompile_material(m)
assert assets.save_loaded_asset(m, False)
u.log("MERIDIAN_CLOUD_SAVED")
