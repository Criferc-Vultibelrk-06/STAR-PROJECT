"""Run in Unreal Editor Python to author the survey ship's surface finishes."""
import unreal as u

folder = "/Game/Survey/Vessel"
tools = u.AssetToolsHelpers.get_asset_tools()
edit = u.MaterialEditingLibrary
for name, tint, metal, rough, opacity in [
    ("Alloy", (.28, .32, .34), .83, .32, 1),
    ("Composite", (.052, .069, .080), .12, .44, 1),
    ("Laminate", (.065, .22, .27), .05, .13, .15),
]:
    path = f"{folder}/M_{name}"
    if u.EditorAssetLibrary.does_asset_exist(path):
        m = u.load_asset(path)
        edit.delete_all_material_expressions(m)
    else:
        m = tools.create_asset("M_" + name, folder, u.Material, u.MaterialFactoryNew())
    m.set_editor_property("two_sided", True)
    if opacity < 1:
        m.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property("translucency_lighting_mode", u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    color = edit.create_material_expression(m, u.MaterialExpressionConstant3Vector, -300, 0)
    color.set_editor_property("constant", u.LinearColor(*tint, 1))
    edit.connect_material_property(color, "", u.MaterialProperty.MP_BASE_COLOR)
    for index, (prop, value) in enumerate([(u.MaterialProperty.MP_METALLIC, metal),
                                           (u.MaterialProperty.MP_ROUGHNESS, rough),
                                           (u.MaterialProperty.MP_OPACITY, opacity)]):
        if opacity == 1 and prop == u.MaterialProperty.MP_OPACITY:
            continue
        node = edit.create_material_expression(m, u.MaterialExpressionConstant, -300, 100 + index * 70)
        node.set_editor_property("r", value)
        edit.connect_material_property(node, "", prop)
    # A low ambient tint preserves the silhouette on the unlit side in orbit.
    glow = edit.create_material_expression(m, u.MaterialExpressionConstant3Vector, -520, 300)
    ambient = (.010, .014, .017) if name == "Alloy" else (.004, .009, .013)
    if name == "Laminate":
        ambient = (.022, .10, .13)
    glow.set_editor_property("constant", u.LinearColor(*ambient, 1))
    edit.connect_material_property(glow, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m, False)
