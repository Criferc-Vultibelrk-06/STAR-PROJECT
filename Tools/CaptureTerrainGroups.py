"""Capture the two terrain presets in a scratch UE editor process on /Engine/Maps/Entry."""
from pathlib import Path
import math
import os
import traceback
import unreal as ue

editor = ue.get_editor_subsystem(ue.UnrealEditorSubsystem)
actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
world = editor.get_editor_world()
if world.get_path_name().split(".")[0] != "/Engine/Maps/Entry":
    raise RuntimeError("Start a separate editor on /Engine/Maps/Entry to run this capture.")

output = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "TerrainGroupCaptures"
output.mkdir(parents=True, exist_ok=True)
V = ue.Vector


def unit(v):
    return v / math.sqrt(v.x**2 + v.y**2 + v.z**2)


def spawn(cls, pos=None, rot=None):
    return actors.spawn_actor_from_class(cls, pos or V(), rot or ue.Rotator(), transient=True)


def finish_png(path):
    # Some UE 5.8 exports retain scratch-buffer bytes after the final PNG chunk.
    data = path.read_bytes()
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise RuntimeError(f"Invalid PNG signature: {path}")
    offset = 8
    while offset + 12 <= len(data):
        size = int.from_bytes(data[offset:offset + 4], "big")
        kind = data[offset + 4:offset + 8]
        offset += size + 12
        if offset > len(data):
            break
        if kind == b"IEND" and size == 0:
            if offset < len(data):
                path.write_bytes(data[:offset])
            return
    raise RuntimeError(f"Incomplete PNG export: {path}")


# Shared mesa, site 0 in the seed-1403 body frame (see the Sampling automation).
up = unit(V(.281885831, .959443921, .002782138))
east = unit(V(-up.y, up.x, 0.))
north = unit(V(up.y * east.z - up.z * east.y, up.z * east.x - up.x * east.z, up.x * east.y - up.y * east.x))
for vector, lux in ((up * .55 + east * .55 + north * .8, 8.), (up * .45 - east * .8 - north * .1, 2.5)):
    pointing = ue.MathLibrary.find_look_at_rotation(V(), vector * -1.)
    light = spawn(ue.DirectionalLight, rot=pointing)
    component = light.get_component_by_class(ue.DirectionalLightComponent)
    component.set_mobility(ue.ComponentMobility.MOVABLE)
    component.set_intensity(lux)

sphere = spawn(ue.TerrainGroupSphere)
camera = spawn(ue.SceneCapture2D)
cap = camera.capture_component2d
cap.set_editor_property("capture_source", ue.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
cap.set_editor_property("projection_type", ue.CameraProjectionMode.ORTHOGRAPHIC)
cap.set_editor_property("capture_every_frame", False)
cap.set_editor_property("capture_on_movement", False)
target = ue.RenderingLibrary.create_render_target2d(world, 1152, 768, ue.TextureRenderTargetFormat.RTF_RGBA8)
cap.set_editor_property("texture_target", target)

presets = (("Meridian", 12000.), ("Cinder", 16000.))
views = ("Globe", "Tableland")
captures = [(i, view) for i in range(len(presets)) for view in views]
# Set STAR_COMPARE_SCARP=1 to compare the same Cinder scarp before and after refinement.
compare_scarp = os.environ.get("STAR_COMPARE_SCARP") == "1"
if compare_scarp:
    captures = [(1, "ScarpCoarse"), (1, "ScarpRefined")]
capture_index = 0
frame = 0


def set_view(i, view):
    radius = presets[i][1]
    sphere.set_editor_property("planet_index", i)
    if compare_scarp:
        sphere.set_editor_property("refinement_levels", 0 if view == "ScarpCoarse" else 2)
    sphere.rebuild_surface()
    if view == "Globe":
        aim = V()
        eye = (up + east * .25 + north * .13) * (radius * 3)
        rotation = ue.MathLibrary.find_look_at_rotation(eye, aim)
        width = radius * 3.42
    else:
        aim = up * (radius * 1.015)
        eye = (up * 1.34 + east * .75 - north * .16) * radius
        # Align screen vertical with the mesa's local up, even on the equator.
        rotation = ue.MathLibrary.make_rot_from_xz(aim - eye, up)
        width = radius * 1.05
        if compare_scarp:
            # Inspect the near side of the same matched mesa, above its apron.
            aim = unit(up + east * .19 - north * .04) * (radius * 1.024)
            rotation = ue.MathLibrary.make_rot_from_xz(aim - eye, up)
            width = radius * .51
    cap.set_editor_property("ortho_width", width)
    camera.set_actor_location_and_rotation(eye, rotation, False, True)


def finish():
    ue.unregister_slate_post_tick_callback(handle)
    ue.EditorPythonScripting.set_keep_python_script_alive(False)


def tick(_dt):
    global capture_index, frame
    try:
        i, view = captures[capture_index]
        if frame == 0:
            set_view(i, view)
        elif frame == 4:
            # Submit this procedural mesh and material before waiting on the shader jobs.
            cap.capture_scene()
        elif frame == 24:
            ue.AutomationLibrary.finish_loading_before_screenshot()
        elif frame == 90:
            cap.capture_scene()
        elif frame == 96:
            name = presets[i][0] + view + ".png"
            middle = ue.RenderingLibrary.read_render_target_pixel(world, target, 576, 384)
            if middle.r - middle.b < 4:
                raise RuntimeError(f"{name} lacks the warm body material at the view centre: {middle}")
            ue.RenderingLibrary.export_render_target(world, target, str(output), name)
            finish_png(output / name)
            ue.log(f"Captured {name}")
            capture_index += 1
            if capture_index == len(captures):
                finish()
                return
            frame = -1
        frame += 1
    except Exception:
        ue.log_error(traceback.format_exc())
        finish()


ue.EditorPythonScripting.set_keep_python_script_alive(True)
handle = ue.register_slate_post_tick_callback(tick)
