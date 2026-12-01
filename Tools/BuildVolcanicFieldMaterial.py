"""Build two complementary coverage masks on the material graphs used by the full-scale field.

Claude's original surface and the native regolith stay intact. On triangles in the overlapping
apron, the same pixel threshold selects one surface. Both render the original triangulation.
Field vertex RGB is authored rock/cover/ejecta and A is volcanic coverage. UV0.rg / UV1.r
carry the interpolated albedo from the native planet's two parent triangles.
"""
import unreal as ue

assets = ue.EditorAssetLibrary
editor = ue.MaterialEditingLibrary
output = "/Game/Prototype/VolcanicField"


def duplicate(source, name):
    target = output + "/" + name
    if assets.does_asset_exist(target):
        return ue.load_asset(target)
    asset = assets.duplicate_asset(source, target)
    assert asset, (source, target)
    return asset


def connect(a, pin_a, b, pin_b):
    assert editor.connect_material_expressions(a, pin_a, b, pin_b), (a, pin_a, b, pin_b)


def custom(material, label, code, inputs, vector):
    result = editor.create_material_expression(material, ue.MaterialExpressionCustom, -600, 1100)
    result.set_editor_property("description", label)
    result.set_editor_property("code", code)
    result.set_editor_property("output_type", ue.CustomMaterialOutputType.CMOT_FLOAT3 if vector else
                               ue.CustomMaterialOutputType.CMOT_FLOAT1)
    pins = []
    for label, _, _ in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", label)
        pins.append(pin)
    result.set_editor_property("inputs", pins)
    for pin, a, out in inputs:
        connect(a, out, result, pin)
    return result


for is_native in (False, True):
    name = "M_VolcanicFieldRegolith" if is_native else "M_VolcanicField"
    source = "/Game/Survey/M_Regolith" if is_native else "/Game/Survey/Volcanic/M_VolcanicSurface"
    m = duplicate(source, name)
    if editor.get_material_property_input_node(m, ue.MaterialProperty.MP_OPACITY_MASK):
        continue
    m.set_editor_property("blend_mode", ue.BlendMode.BLEND_MASKED)
    if is_native:
        rg = editor.create_material_expression(m, ue.MaterialExpressionTextureCoordinate, -1200, 700)
        b = editor.create_material_expression(m, ue.MaterialExpressionTextureCoordinate, -1200, 850)
        b.set_editor_property("coordinate_index", 1)
        rgb = custom(m, "Native parent triangle albedo", "return float3(RG.xy, B.x);",
                     [("RG", rg, ""), ("B", b, "")], True)
        ground = editor.get_material_property_input_node(m, ue.MaterialProperty.MP_BASE_COLOR)
        assert isinstance(ground, ue.MaterialExpressionCustom), "Inspect native regolith graph"
        connect(rgb, "", ground, "Albedo")
    weights = editor.create_material_expression(m, ue.MaterialExpressionVertexColor, -1200, 1200)
    dither = """
float noise = frac(52.9829189 * frac(dot(floor(Parameters.SvPosition.xy), float2(.06711056,.00583715))));
float volcanic = (Coverage >= 1. || (Coverage > 0. && noise < Coverage)) ? 1. : 0.;
"""
    mask = custom(m, "Native apron coverage" if is_native else "Volcanic apron coverage",
                  dither + ("return 1. - volcanic;" if is_native else "return volcanic;"),
                  [("Coverage", weights, "A")], False)
    assert editor.connect_material_property(mask, "", ue.MaterialProperty.MP_OPACITY_MASK)
    editor.recompile_material(m)
    assert assets.save_loaded_asset(m, False)

instance = duplicate("/Game/Survey/Volcanic/MI_VolcanicSurface_Meridian", "MI_VolcanicField_Meridian")
editor.set_material_instance_parent(instance, ue.load_asset(output + "/M_VolcanicField"))
editor.update_material_instance(instance)
assert assets.save_loaded_asset(instance, False)
ue.log("VOLCANIC_FIELD_MATERIAL_BUILT")
