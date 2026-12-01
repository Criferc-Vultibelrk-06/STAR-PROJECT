"""Capture the volcanic surface material on the real-scale preview mesa (preview evidence, not the
full-scale terrain). Run in a scratch editor on /Engine/Maps/Entry after BuildVolcanicSurfaceMaterial.py:

  UnrealEditor-Cmd StarProject.uproject /Engine/Maps/Entry -RenderOffscreen -Unattended -NoSound
    -EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities -ExecutePythonScript=<this file>

Both bodies use the same sun, sky and fixed exposure. PNGs go to Saved/VolcanicMaterialCaptures.
Nothing is saved to the level or the material assets.
"""
from pathlib import Path
import math
import traceback
import unreal as ue

editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
world = editor.get_editor_world()
if world.get_path_name().split('.')[0] != '/Engine/Maps/Entry':
    raise RuntimeError('Start a separate editor on /Engine/Maps/Entry to run this capture.')
output = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / 'VolcanicMaterialCaptures'
output.mkdir(parents=True, exist_ok=True)
V = ue.Vector
M = 100.  # cm per metre


def spawn(cls, pos=None, rot=None):
    return actors.spawn_actor_from_class(cls, pos or V(), rot or ue.Rotator(), transient=True)


def finish_png(path):
    # Some UE 5.8 exports keep scratch bytes after the PNG's IEND chunk.
    data = path.read_bytes()
    offset = 8
    while offset + 12 <= len(data):
        size = int.from_bytes(data[offset:offset + 4], 'big')
        kind = data[offset + 4:offset + 8]
        offset += size + 12
        if kind == b'IEND':
            path.write_bytes(data[:offset])
            return
    raise RuntimeError(f'Incomplete PNG export: {path}')


# One sun for both bodies: 28 degrees up, from the +X side, 20 degrees round toward +Y.
# The mesa's +X scarp faces the sun; its -X scarp is in shade.
elevation, azimuth = math.radians(28.), math.radians(20.)
to_sun = V(math.cos(elevation) * math.cos(azimuth), math.cos(elevation) * math.sin(azimuth), math.sin(elevation))
sun = spawn(ue.DirectionalLight, rot=ue.MathLibrary.find_look_at_rotation(V(), to_sun * -1.))
sun_light = sun.get_component_by_class(ue.DirectionalLightComponent)
sun_light.set_mobility(ue.ComponentMobility.MOVABLE)
sun_light.set_intensity(10.)
sun_light.set_editor_property('atmosphere_sun_light', True)
# Cascaded shadows out to 5 km, so upper cliffs shadow the benches in every view.
sun_light.set_editor_property('dynamic_shadow_distance_movable_light', 500000.)
sun_light.set_editor_property('dynamic_shadow_cascades', 5)
lights = [(sun_light, 10.)]
spawn(ue.SkyAtmosphere)
# Sky: a shadowless hemisphere of directional lights (cool zenith at 10% of the sun, four 30-degree
# side lights at 4% each), about 18% of the sun on level ground and 4-7% on cliffs. The sky light
# proved unreliable in offscreen scene captures, so these stand in for it identically on both bodies.
sky_lights = [(V(0., 0., 1.), .10)] + [(V(math.cos(a) * .866, math.sin(a) * .866, .5), .04)
                                       for a in (0., math.pi * .5, math.pi, math.pi * 1.5)]
for vector, share in sky_lights:
    fill = spawn(ue.DirectionalLight, rot=ue.MathLibrary.find_look_at_rotation(V(), vector * -1.))
    light = fill.get_component_by_class(ue.DirectionalLightComponent)
    light.set_mobility(ue.ComponentMobility.MOVABLE)
    light.set_intensity(10. * share)
    light.set_light_color(ue.LinearColor(.88, .93, 1., 1.))
    light.set_cast_shadows(False)
    light.set_editor_property('atmosphere_sun_light', False)
    lights.append((light, 10. * share))

preview = spawn(ue.VolcanicMaterialPreview)
person = spawn(ue.StaticMeshActor)
person.static_mesh_component.set_static_mesh(ue.load_asset('/Engine/BasicShapes/Cylinder'))
person.set_actor_scale3d(V(.5, .5, 1.8))  # a 0.5 m x 1.8 m figure for scale

camera = spawn(ue.SceneCapture2D)
cap = camera.capture_component2d
cap.set_editor_property('capture_source', ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
cap.set_editor_property('capture_every_frame', False)
cap.set_editor_property('capture_on_movement', False)
settings = cap.get_editor_property('post_process_settings')
for name, value in [('override_auto_exposure_method', True), ('auto_exposure_method', ue.AutoExposureMethod.AEM_MANUAL),
                    ('override_auto_exposure_apply_physical_camera_exposure', True),
                    ('auto_exposure_apply_physical_camera_exposure', False),
                    ('override_auto_exposure_bias', True), ('auto_exposure_bias', 0.),
                    ('override_motion_blur_amount', True), ('motion_blur_amount', 0.),
                    # Scene captures don't run Lumen here, so use the standard path: the sky light
                    # then lights shaded faces directly.
                    ('override_dynamic_global_illumination_method', True),
                    ('dynamic_global_illumination_method', ue.DynamicGlobalIlluminationMethod.NONE),
                    ('override_reflection_method', True), ('reflection_method', ue.ReflectionMethod.SCREEN_SPACE)]:
    settings.set_editor_property(name, value)
cap.set_editor_property('post_process_settings', settings)
cap.set_editor_property('post_process_blend_weight', 1.)
target = ue.RenderingLibrary.create_render_target2d(world, 1280, 720, ue.TextureRenderTargetFormat.RTF_RGBA8)
cap.set_editor_property('texture_target', target)

bodies = [('Meridian', 0, '/Game/Survey/Volcanic/MI_VolcanicSurface_Meridian'),
          ('Cinder', 1, '/Game/Survey/Volcanic/MI_VolcanicSurface_Cinder')]
views = ['Overview', 'Transition', 'Shade', 'Cliff', 'CliffPlanar', 'SlopeOnly']
captures = [(b, v) for b in bodies for v in views]
state = {'index': 0, 'frame': 0, 'material': None}
HL, HW = 800., 400.  # crown half-sizes, metres (AVolcanicMaterialPreview::HalfLength/HalfWidth)


def ground(x, y):
    return preview.surface_height(x * M, y * M) / M


def scarp_x(y, side=1.):
    """Rim and cliff-foot X along the line Y = y, metres from the centre (times side), and the
    first bench's start and width. The rim breakup moves these along the scarp, so they are
    measured on the surface rather than taken from the section."""
    nominal = preview.cliff_foot_meters()
    steep, flat = [], None
    x = HL - .7 * nominal
    while x < HL + nominal + 200.:
        drop = ground(side * x, y) - ground(side * (x + .5), y)
        if drop > 1.:  # steeper than about 63 degrees: cliff
            steep.append(x)
        elif steep and flat is None and drop < .05:
            flat = x
        x += .5
    if not steep or flat is None:
        raise RuntimeError(f'No scarp found along y = {y}')
    rim, foot = steep[0], steep[-1]
    bench_end = next(v for v in steep if v > flat)
    return rim, foot, flat, bench_end - flat


def set_body(body, material_path):
    preview.set_editor_property('body', body)
    mid = ue.MaterialLibrary.create_dynamic_material_instance(world, ue.load_asset(material_path))
    # The preview mesa sits on a flat plain at the origin: the planet centre is straight below.
    mid.set_vector_parameter_value('PlanetCenter', ue.LinearColor(0., 0., -150000000., 0.))
    mid.set_vector_parameter_value('TileOrigin', ue.LinearColor(0., 0., 0., 0.))
    preview.set_editor_property('material', mid)
    preview.rebuild()
    state['material'] = mid
    state['mode'] = mid.get_vector_parameter_value('Mode')


def set_view(view):
    relief, foot = preview.relief_meters(), preview.cliff_foot_meters()
    mode = state['mode']
    # CliffPlanar forces top-down projection; SlopeOnly ignores the vertex weights (Mode.x = 0), as
    # when the instances go on a mesh whose vertex colour is not terrain weights.
    planar = view == 'CliffPlanar'
    weights = 0. if view == 'SlopeOnly' else mode.r
    state['material'].set_vector_parameter_value('Mode', ue.LinearColor(weights, 1. if planar else 0., mode.b, mode.a))
    person.set_actor_location(V(0., 0., -100000.), False, False)
    if view in ('Overview', 'SlopeOnly'):
        eye, aim, fov = (HL + 1700., -750., 320.), (HL + 150., 0., relief * .5), 55.
    elif view == 'Transition':
        # Eye height on the talus 45 m out from the cliff foot, looking back at the break.
        _, foot_x, _, _ = scarp_x(40.)
        x = foot_x + 45.
        eye, aim, fov = (x, 60., ground(x, 60.) + 1.7), (foot_x - 4., 20., ground(foot_x + 1., 20.) + 14.), 62.
        px = foot_x + 14.
        person.set_actor_location(V(px * M, 38. * M, ground(px, 38.) * M), False, False)
    elif view == 'Shade':
        # From above the shaded scarp's mid-height, so the bench tops show as ledges.
        eye, aim, fov = (-(HL + foot + 650.), 250., relief * 1.1), (-(HL + foot * .45), 0., relief * .45), 45.
    else:  # Cliff and CliffPlanar: on the first bench, 12 m out from the foot of the caprock cliff
        # Framed where the first bench has its typical width, clear of gullies (benches widen in
        # a gully); the line nearest the centre wins ties, so a scarp without breakup uses y = 0.
        widths = {y: scarp_x(float(y))[3] for y in range(-160, 161, 40)}
        typical = sorted(widths.values())[len(widths) // 2]
        y0 = float(min(widths, key=lambda y: (abs(widths[y] - typical) > .6, abs(y))))
        _, _, start, width = scarp_x(y0)
        x = start + min(12., width * .8)
        base = ground(start + 1., y0)
        eye, aim, fov = (x, y0 - 4., base + 1.7), (start - 2., y0 + 2., base + 7.), 60.
        px = start + 2.5
        person.set_actor_location(V(px * M, (y0 + 2.) * M, ground(px, y0 + 2.) * M), False, False)
    eye = V(*eye) * M
    aim = V(*aim) * M
    cap.set_editor_property('fov_angle', fov)
    # Shade views are exposed 2.5 EV brighter, as an eye adapts looking into shade; the same on both
    # bodies. Scene captures here ignore the exposure bias, so every light (and with the sun, the sky
    # atmosphere) is scaled by 2^2.5 instead, which is the same thing before tone mapping.
    for light, base in lights:
        light.set_intensity(base * (2. ** 2.5 if view == 'Shade' else 1.))
    camera.set_actor_location_and_rotation(eye, ue.MathLibrary.find_look_at_rotation(eye, aim), False, True)


def finish():
    ue.unregister_slate_post_tick_callback(handle)
    ue.EditorPythonScripting.set_keep_python_script_alive(False)


def tick(_dt):
    try:
        (name, body, material), view = captures[state['index']]
        frame = state['frame']
        if frame == 0:
            if view == views[0]:
                set_body(body, material)
            set_view(view)
        elif frame == 10:
            ue.AutomationLibrary.finish_loading_before_screenshot()
        elif frame < 150 and frame % 10 == 0:
            cap.capture_scene()  # repeated so lighting and streaming settle before the export
        elif frame == 150:
            cap.capture_scene()
            filename = f'{name}{view}.png'
            ue.RenderingLibrary.export_render_target(world, target, str(output), filename)
            finish_png(output / filename)
            ue.log(f'Captured {filename}')
            state['index'] += 1
            if state['index'] == len(captures):
                finish()
                return
            state['frame'] = -1
        state['frame'] += 1
    except Exception:
        ue.log_error(traceback.format_exc())
        finish()


ue.EditorPythonScripting.set_keep_python_script_alive(True)
handle = ue.register_slate_post_tick_callback(tick)
