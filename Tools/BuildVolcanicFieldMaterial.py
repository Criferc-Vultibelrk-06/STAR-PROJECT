"""Build the opaque pure-volcanic and mixed-apron materials for the full-scale Meridian fixture.

Both use the donor cliff/talus shader and one physically scaled fine-detail filter. Pure native
triangles retain M_Regolith. The mixed section separately preserves its native albedo in UV0/1.
"""
from pathlib import Path
import unreal as ue

assets = ue.EditorAssetLibrary
edit = ue.MaterialEditingLibrary
prop = ue.MaterialProperty
out = "/Game/Prototype/VolcanicField"
native = ue.load_asset("/Game/Survey/M_Regolith")
authored = "/Game/Survey/Volcanic/M_VolcanicSurface"
source_mi = "/Game/Survey/Volcanic/MI_VolcanicSurface_Meridian"
mat_path = out + "/M_VolcanicApron"
mi_path = out + "/MI_VolcanicApron_Meridian"


def connect(source, pin, dest, dest_pin):
    assert edit.connect_material_expressions(source, pin, dest, dest_pin), (source, pin, dest, dest_pin)


def build():
    m = assets.duplicate_asset(authored, mat_path)
    assert m and m.get_blend_mode() == ue.BlendMode.BLEND_OPAQUE
    assert not m.get_editor_property("tangent_space_normal")
    def node(kind):
        return edit.create_material_expression(m, kind, 300, 1000)

    coverage = node(ue.MaterialExpressionVertexColor)
    rg = node(ue.MaterialExpressionTextureCoordinate)
    blue_uv = node(ue.MaterialExpressionTextureCoordinate)
    blue_uv.set_editor_property("coordinate_index", 1)
    blue = node(ue.MaterialExpressionComponentMask)
    blue.set_editor_property("r", True)
    blue.set_editor_property("g", False)
    blue.set_editor_property("b", False)
    blue.set_editor_property("a", False)
    connect(blue_uv, "", blue, "")
    rgb = node(ue.MaterialExpressionAppendVector)
    connect(rg, "", rgb, "A")
    connect(blue, "", rgb, "B")
    copied = {}

    def clone(old):
        if isinstance(old, ue.MaterialExpressionVertexColor):
            return rgb
        if old in copied:
            return copied[old]
        new = edit.duplicate_material_expression(m, None, old)
        copied[old] = new
        for child, pin in zip(edit.get_inputs_for_material_expression(native, old),
                              edit.get_material_expression_input_names(old)):
            if child:
                output = edit.get_input_node_output_name_for_material_expression(old, child)
                connect(clone(child), "" if isinstance(child,ue.MaterialExpressionVertexColor) else output, new, str(pin))
        return new

    def scalar(value):
        n = node(ue.MaterialExpressionConstant)
        n.set_editor_property("r", value)
        return n

    def default_normal():
        n=node(ue.MaterialExpressionCustom)
        n.set_editor_property("inputs", [])
        n.set_editor_property("code","return normalize(Parameters.TangentToWorld[2]);")
        n.set_editor_property("output_type",ue.CustomMaterialOutputType.CMOT_FLOAT3)
        return n

    for label, slot, stock_default, art_default in [
        ("BaseColor",prop.MP_BASE_COLOR,None,None),
        ("Emissive",prop.MP_EMISSIVE_COLOR,None,0.),
        ("Normal",prop.MP_NORMAL,"normal",None),
        ("Roughness",prop.MP_ROUGHNESS,.5,.5),
        ("Specular",prop.MP_SPECULAR,.5,.5),
    ]:
        stock = edit.get_material_property_input_node(native,slot)
        stock_pin = edit.get_material_property_input_node_output_name(native,slot)
        art = edit.get_material_property_input_node(m,slot)
        art_pin = edit.get_material_property_input_node_output_name(m,slot)
        if stock:
            left = clone(stock)
        elif stock_default == "normal":
            left = default_normal()
        else:
            assert stock_default is not None,label
            left = scalar(stock_default)
        right = art if art else scalar(art_default)
        blend = node(ue.MaterialExpressionLinearInterpolate)
        connect(left,stock_pin if stock else "",blend,"A")
        connect(right,art_pin if art else "",blend,"B")
        connect(coverage,"A",blend,"Alpha")
        if label=="Normal":
            unit = node(ue.MaterialExpressionNormalize)
            connect(blend,"",unit,"VectorInput")
            blend = unit
        assert edit.connect_material_property(blend,"",slot),label
    edit.recompile_material(m)
    assert assets.save_loaded_asset(m,False)
    return m



def bind_fixture_material(material, source_path, path, mixed):
    base_color = edit.get_material_property_input_node(material, prop.MP_BASE_COLOR)
    surface = edit.get_inputs_for_material_expression(material, base_color)[1] if mixed else base_color
    assert isinstance(surface,ue.MaterialExpressionCustom)
    donor = ue.load_asset(authored)
    source_node = edit.get_material_property_input_node(donor,prop.MP_BASE_COLOR)
    source = source_node.get_editor_property("code")
    shaders = Path(__file__).parent / "SurfaceShaders"
    # Reuse the PR8 TileOrigin parameter already connected to the relative position subgraph.
    inputs = list(surface.get_editor_property("inputs"))
    names = [str(pin.get_editor_property("input_name")) for pin in inputs]
    nodes = edit.get_inputs_for_material_expression(material, surface)
    relative = nodes[names.index("P")]
    tile_origin = next(n for n in edit.get_inputs_for_material_expression(material, relative)
                       if isinstance(n, ue.MaterialExpressionVectorParameter)
                       and str(n.get_editor_property("parameter_name")) == "TileOrigin")
    if "FieldTileOrigin" not in names:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", "FieldTileOrigin")
        inputs.append(pin)
        surface.set_editor_property("inputs", inputs)
    connect(tile_origin, "RGB", surface, "FieldTileOrigin")
    # Subtract the constant world translations before adding the camera-relative position.
    anchor = "float3 q = P * .01;"
    assert source.count(anchor) == 1
    code = source.replace(anchor, "float3 translatedOrigin = WSSubtractDemote("
                          "WSNegate(GetPreViewTranslation(Parameters)), WSPromote(FieldTileOrigin.xyz));\n"
                          "float3 q = (GetTranslatedWorldPosition(Parameters) + translatedOrigin) * .01;")
    for anchor, snippet in [("// Rock: column sides", "VolcanicFieldProjection.ush"),
                            ("// Large-scale variation", "VolcanicFieldFilter.ush")]:
        assert code.count(anchor) == 1
        code = code.replace(anchor, (shaders / snippet).read_text(encoding="utf-8-sig") + "\n" + anchor)
    if "FieldDetail" not in names:
        pin=ue.CustomInput()
        pin.set_editor_property("input_name","FieldDetail")
        surface.set_editor_property("inputs",inputs+[pin])
        param=edit.create_material_expression(material,ue.MaterialExpressionVectorParameter,-750,860)
        param.set_editor_property("parameter_name","FieldDetail")
        param.set_editor_property("group","Field")
        # Original fine texture up to 20 tile widths, fully averaged by 64.
        param.set_editor_property("default_value",ue.LinearColor(20.,64.,0.,0.))
        connect(param,"RGBA",surface,"FieldDetail")
    surface.set_editor_property("code",code)
    edit.recompile_material(material)
    assert assets.save_loaded_asset(material,False)
    instance = ue.load_asset(path) if assets.does_asset_exist(path) else assets.duplicate_asset(source_path,path)
    assert instance
    edit.set_material_instance_parent(instance,material)
    edit.update_material_instance(instance)
    assert assets.save_loaded_asset(instance,False)
    assert instance.get_blend_mode()==ue.BlendMode.BLEND_OPAQUE

material = ue.load_asset(mat_path) if assets.does_asset_exist(mat_path) else build()
bind_fixture_material(material,source_mi,mi_path,True)
pure_path = out + "/M_VolcanicField"
pure = ue.load_asset(pure_path) if assets.does_asset_exist(pure_path) else assets.duplicate_asset(authored,pure_path)
bind_fixture_material(pure,source_mi,out + "/MI_VolcanicField_Meridian",False)
ue.log("VOLCANIC_FIELD_DISTANCE_MATERIALS_BUILT")
