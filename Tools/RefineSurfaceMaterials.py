"""Update the live materials in place. Run in UE's full editor; safe to rerun."""
from pathlib import Path
import unreal as u

root=Path(__file__).with_name("SurfaceShaders")
e=u.MaterialEditingLibrary
def shader(name):
    return (root/name).read_text(encoding="utf-8-sig")
def node(m,cls,x,y):
    return e.create_material_expression(m,cls,x,y)
def local_position(m):
    wp=node(m,u.MaterialExpressionWorldPosition,-920,390)
    off=node(m,u.MaterialExpressionConstant3Vector,-920,550)
    off.set_editor_property("constant",u.LinearColor(150000000,0,0,0))
    sub=node(m,u.MaterialExpressionSubtract,-660,450)
    assert e.connect_material_expressions(wp,"XYZ",sub,"A")
    assert e.connect_material_expressions(off,"",sub,"B")
    return sub
def plug(source,out,dest,pin):
    assert e.connect_material_expressions(source,out,dest,pin)
def finish(m):
    e.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)
def code(m,prop,filename,extra):
    n=e.get_material_property_input_node(m,prop)
    text=shader(filename)
    if isinstance(n,u.MaterialExpressionCustom) and n.get_editor_property("code")==text:
        return
    if extra=="Tint" and not isinstance(n,u.MaterialExpressionCustom):
        tint=n
        n=node(m,u.MaterialExpressionCustom,-170,130)
        pins=[]
        for name in ("P","Tint"):
            pin=u.CustomInput();pin.set_editor_property("input_name",name);pins.append(pin)
        n.set_editor_property("inputs",pins)
        n.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
        plug(tint,"",n,"Tint")
        assert e.connect_material_property(n,"",prop)
        plug(local_position(m),"",n,"P")
    elif extra=="Q":
        pins=list(n.get_editor_property("inputs"))
        if not any(str(i.get_editor_property("input_name"))=="Q" for i in pins):
            pin=u.CustomInput();pin.set_editor_property("input_name","Q");pins.append(pin);n.set_editor_property("inputs",pins)
            plug(local_position(m),"",n,"Q")
    elif extra != "Tint":
        plug(local_position(m),"",n,"P")
    n.set_editor_property("code",text)
    finish(m)
# The geology and port generators can run independently on a fresh checkout.
for asset,prop,file,extra in [
    ("/Game/Survey/Port/M_Glass",u.MaterialProperty.MP_EMISSIVE_COLOR,"Facade.ush",""),
    *(("/Game/Survey/Port/"+name,u.MaterialProperty.MP_BASE_COLOR,"Cladding.ush","Tint")
      for name in ("M_Alloy","M_Shell","M_Plaza")),
    ("/Game/Survey/M_Regolith",u.MaterialProperty.MP_BASE_COLOR,"Regolith.ush","Q"),
]:
    if u.EditorAssetLibrary.does_asset_exist(asset):
        code(u.load_asset(asset),prop,file,extra)
print("SURFACE_REFINEMENT_SAVED")
