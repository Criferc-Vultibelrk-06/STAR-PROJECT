"""Build the three permanently lit district identifiers in the port material library."""
import unreal as u

edit = u.MaterialEditingLibrary
for district, rgb in [("Civic", (6.0, 5.6, 4.6)), ("Market", (.24, 5.8, 2.0)), ("Home", (3.6, .85, 5.8))]:
    name = "M_" + district + "Beacon"
    folder = "/Game/Survey/Port"
    if u.EditorAssetLibrary.does_asset_exist(folder + "/" + name):
        material = u.load_asset(folder + "/" + name)
        material.set_editor_property("used_with_instanced_static_meshes", True)
        edit.recompile_material(material)
        assert u.EditorAssetLibrary.save_loaded_asset(material, False)
        continue
    material = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    material.set_editor_property("used_with_instanced_static_meshes", True)
    material.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT)
    glow = edit.create_material_expression(material, u.MaterialExpressionConstant3Vector, -240, 0)
    glow.set_editor_property("constant", u.LinearColor(*rgb, 1))
    edit.connect_material_property(glow, "", u.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(material)
    assert u.EditorAssetLibrary.save_loaded_asset(material, False)
