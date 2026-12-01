"""Build the volcanic surface material and its Meridian and Cinder instances in the full UE editor.

Imports the generated tiles in Tools/VolcanicSurfaces (run Generate.py there first), builds
/Game/Survey/Volcanic/M_VolcanicSurface from Tools/SurfaceShaders/Volcanic.ush, and creates
MI_VolcanicSurface_Meridian and MI_VolcanicSurface_Cinder. Rebuilding replaces the material graph
and resets the instances to the values below.
"""
from pathlib import Path
import unreal as u

out = '/Game/Survey/Volcanic'
here = Path(__file__).parent
assets = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
editor = u.MaterialEditingLibrary
prop = u.MaterialProperty

# Physical tile sizes, metres. They must match TILE_METERS in Tools/VolcanicSurfaces/Generate.py.
TILE_METERS = {'BasaltSide': 6., 'BasaltTop': 6., 'Rubble': 4., 'Dust': 3., 'Scoria': 2.5}


def tile(name):
    texname = 'T_Volcanic' + name
    path = out + '/' + texname
    task = u.AssetImportTask()
    task.filename = str(here / 'VolcanicSurfaces' / (name + '.png'))
    task.destination_path = out
    task.destination_name = texname
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    tex = u.load_asset(path)
    assert tex, path
    tex.set_editor_property('srgb', False)
    tex.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_MASKS)
    assert assets.save_loaded_asset(tex, False)
    return tex


textures = {name: tile(name) for name in TILE_METERS}

path = out + '/M_VolcanicSurface'
if assets.does_asset_exist(path):
    m = u.load_asset(path)
    editor.delete_all_material_expressions(m)
else:
    m = tools.create_asset('M_VolcanicSurface', out, u.Material, u.MaterialFactoryNew())
m.set_editor_property('tangent_space_normal', False)


def node(kind, x, y):
    return editor.create_material_expression(m, kind, x, y)


def link(a, a_out, b, b_in):
    assert editor.connect_material_expressions(a, a_out, b, b_in), (a_out, b_in)


def vector(name, value, y, group='Volcanic'):
    n = node(u.MaterialExpressionVectorParameter, -900, y)
    n.set_editor_property('parameter_name', name)
    n.set_editor_property('default_value', u.LinearColor(*value))
    n.set_editor_property('group', group)
    return n


def texture(name, tex, y):
    n = node(u.MaterialExpressionTextureObjectParameter, -900, y)
    n.set_editor_property('parameter_name', name)
    n.set_editor_property('texture', tex)
    n.set_editor_property('sampler_type', u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    n.set_editor_property('group', 'Textures')
    return n


# Positions. TileOrigin keeps texture coordinates small (cm relative to it) at planet scale;
# PlanetCenter gives the local vertical. Defaults match the survey world: planet at the origin,
# Meridian port at +X on the 1,500 km mean radius.
world = node(u.MaterialExpressionWorldPosition, -1300, -300)
origin = vector('TileOrigin', (150000000., 0., 0., 0.), -420, 'Placement')
relative = node(u.MaterialExpressionSubtract, -1100, -360)
link(world, 'XYZ', relative, 'A')
link(origin, '', relative, 'B')
center = vector('PlanetCenter', (0., 0., 0., 0.), -240, 'Placement')
radial = node(u.MaterialExpressionSubtract, -1100, -260)
link(world, 'XYZ', radial, 'A')
link(center, '', radial, 'B')
up = node(u.MaterialExpressionNormalize, -1000, -260)
link(radial, '', up, 'VectorInput')
weights = node(u.MaterialExpressionVertexColor, -1100, -160)

surface = node(u.MaterialExpressionCustom, -350, 0)
names = ['P', 'Up', 'W', 'SideRock', 'TopRock', 'Talus', 'Cover', 'Tiles', 'Slopes', 'Blend', 'Mode',
         'RockTint', 'RockTint2', 'TalusTint', 'CoverTint', 'CoverTint2', 'EjectaTint', 'Rough']
pins = []
for label in names:
    pin = u.CustomInput()
    pin.set_editor_property('input_name', label)
    pins.append(pin)
surface.set_editor_property('inputs', pins)
outs = []
for label, kind in [('NormalWS', 'CMOT_FLOAT3'), ('Roughness', 'CMOT_FLOAT1')]:
    pin = u.CustomOutput()
    pin.set_editor_property('output_name', label)
    pin.set_editor_property('output_type', getattr(u.CustomMaterialOutputType, kind))
    outs.append(pin)
surface.set_editor_property('additional_outputs', outs)
surface.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT3)
surface.set_editor_property('description', 'Volcanic surface')
surface.set_editor_property('code', (here / 'SurfaceShaders' / 'Volcanic.ush').read_text(encoding='utf-8'))

link(relative, '', surface, 'P')
link(up, '', surface, 'Up')
link(weights, '', surface, 'W')
y = 0
for label, tex in [('SideRock', 'BasaltSide'), ('TopRock', 'BasaltTop'), ('Talus', 'Rubble'), ('Cover', 'Dust')]:
    link(texture(label, textures[tex], y), '', surface, label)
    y += 120
# Defaults are the Meridian look; the instances set every value explicitly.
packed = [
    ('Tiles', (6., 4., 3., 90.)), ('Slopes', (18., 30., 42., 55.)), ('Blend', (.8, .55, .3, 1.)),
    ('Mode', (1., 0., 0., 0.)), ('Rough', (0., 0., .02, 0.)),
]
for label, value in packed:
    link(vector(label, value, y), 'RGBA', surface, label)
    y += 120
tints = [
    ('RockTint', (.045, .04, .037, 1.)), ('RockTint2', (.075, .063, .054, 1.)), ('TalusTint', (.27, .2, .14, 1.)),
    ('CoverTint', (.61, .365, .15, 1.)), ('CoverTint2', (.5, .3, .13, 1.)), ('EjectaTint', (.35, .32, .285, 1.)),
]
for label, value in tints:
    link(vector(label, value, y, 'Colour'), '', surface, label)
    y += 120

assert editor.connect_material_property(surface, '', prop.MP_BASE_COLOR)
assert editor.connect_material_property(surface, 'NormalWS', prop.MP_NORMAL)
assert editor.connect_material_property(surface, 'Roughness', prop.MP_ROUGHNESS)
spec = node(u.MaterialExpressionConstant, -350, 400)
spec.set_editor_property('r', .35)
assert editor.connect_material_property(spec, '', prop.MP_SPECULAR)
editor.recompile_material(m)
assert assets.save_loaded_asset(m, False)

# The two instances: the same landform on an older, dusty body and a young, almost airless one.
looks = {
    'Meridian': {
        'textures': {'Cover': 'Dust'},
        'vectors': {
            'Tiles': (TILE_METERS['BasaltSide'], TILE_METERS['Rubble'], TILE_METERS['Dust'], 90.),
            'Slopes': (18., 30., 42., 55.),     # soft, dusty talus transition
            'Blend': (.8, .55, .3, 1.),          # benches and crowns dusted; dust fills the talus
            'Mode': (1., 0., 0., 0.),
            'Rough': (0., 0., .02, 0.),
            'RockTint': (.045, .04, .037, 1.), 'RockTint2': (.075, .063, .054, 1.),
            'TalusTint': (.27, .2, .14, 1.),
            'CoverTint': (.61, .365, .15, 1.), 'CoverTint2': (.5, .3, .13, 1.),
            'EjectaTint': (.35, .32, .285, 1.),
        },
    },
    'Cinder': {
        'textures': {'Cover': 'Scoria'},
        'vectors': {
            'Tiles': (TILE_METERS['BasaltSide'], TILE_METERS['Rubble'], TILE_METERS['Scoria'], 70.),
            'Slopes': (26., 31., 45., 52.),     # short, sharp talus transition
            'Blend': (.45, .2, .12, 1.25),       # young dark flow rock shows on crowns and benches
            'Mode': (1., 0., 0., 0.),
            'Rough': (-.15, -.1, 0., 0.),         # fresh rock with a glassy sheen, not a mirror
            'RockTint': (.03, .027, .03, 1.), 'RockTint2': (.055, .04, .038, 1.),
            'TalusTint': (.075, .045, .04, 1.),
            'CoverTint': (.37, .095, .044, 1.), 'CoverTint2': (.25, .065, .035, 1.),
            'EjectaTint': (.185, .142, .14, 1.),
        },
    },
}
for body, look in looks.items():
    name = 'MI_VolcanicSurface_' + body
    path = out + '/' + name
    if assets.does_asset_exist(path):
        mi = u.load_asset(path)
    else:
        mi = tools.create_asset(name, out, u.MaterialInstanceConstant, u.MaterialInstanceConstantFactoryNew())
    editor.set_material_instance_parent(mi, m)
    editor.clear_all_material_instance_parameters(mi)
    for label, tex in look['textures'].items():
        # UE 5.8's setter reports false even on success, so check the stored value instead.
        editor.set_material_instance_texture_parameter_value(mi, label, textures[tex])
        assert editor.get_material_instance_texture_parameter_value(mi, label) == textures[tex], label
    for label, value in look['vectors'].items():
        editor.set_material_instance_vector_parameter_value(mi, label, u.LinearColor(*value))
        stored = editor.get_material_instance_vector_parameter_value(mi, label)
        assert abs(stored.r - value[0]) + abs(stored.a - value[3]) < 1e-3, label
    editor.update_material_instance(mi)
    assert assets.save_loaded_asset(mi, False)
u.log('Built M_VolcanicSurface, MI_VolcanicSurface_Meridian and MI_VolcanicSurface_Cinder')
