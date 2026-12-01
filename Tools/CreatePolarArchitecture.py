"""Author panelled ceramic, solar glazing and botanical finishes for Meridian."""
import unreal as u

library = u.MaterialEditingLibrary
folder = "/Game/Survey/Port"
# Port tangent frame uses world X for elevation. Distances are in centimetres.
panel = """
float3 q = P/float3(300,450,450);
float2 uv=float2(abs(N.y)>abs(N.z)?q.z:q.y,q.x);
if(abs(N.x)>.78) uv=q.yz;
float2 edge=abs(frac(uv+.5)-.5);
float seam=1.-smoothstep(.002,.010,min(edge.x,edge.y));
return float3(.65,.75,.84)*(1.-.32*seam);
"""
window = """
float height=P.x/390.;
float across=(abs(N.y)>abs(N.z)?P.z:P.y)/235.;
float2 uv=float2(across,height);
float2 border=abs(frac(uv+.5)-.5);
float pane=smoothstep(.012,.034,border.x)*smoothstep(.035,.095,border.y);
float variation=frac(sin(dot(floor(uv),float2(19.31,7.95)))*4837.31);
return lerp(float3(.082,.13,.18),float3(.017,.084,.158)*(.8+.36*variation),pane);
"""
for name, code, tint, metallic, roughness in [
    ("PolarCeramic", panel, None,.34,.33), ("SolarRibbon", window,None,.50,.20),
    ("LeafBlade",None,(.034,.21,.075),.03,.54),
    ("LeafVein",None,(.094,.34,.12),.03,.47), ("PalmBark",None,(.123,.078,.038),.02,.81)]:
    asset = "M_" + name
    if u.EditorAssetLibrary.does_asset_exist(folder + "/" + asset):
        mat=u.load_asset(folder + "/" + asset)
        library.delete_all_material_expressions(mat)
    else:
        mat=u.AssetToolsHelpers.get_asset_tools().create_asset(asset,folder,u.Material,u.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes",True)
    mat.set_editor_property("two_sided",name.startswith("Leaf"))
    def node(kind,x,y):
        return library.create_material_expression(mat,kind,x,y)
    if code:
        base=node(u.MaterialExpressionCustom,-200,0)
        pins=[]
        position=node(u.MaterialExpressionWorldPosition,-1050,0)
        local=node(u.MaterialExpressionSubtract,-700,0)
        offset=node(u.MaterialExpressionConstant3Vector,-1050,150)
        offset.set_editor_property("constant",u.LinearColor(150000000.,0,0,1))
        library.connect_material_expressions(position,"XYZ",local,"A")
        library.connect_material_expressions(offset,"",local,"B")
        sources=[("P",local),("N",node(u.MaterialExpressionPixelNormalWS,-700,260))]
        for title,_ in sources:
            pin=u.CustomInput();pin.set_editor_property("input_name",title);pins.append(pin)
        base.set_editor_property("inputs",pins)
        for title,expr in sources:
            assert library.connect_material_expressions(expr,"",base,title)
        base.set_editor_property("code",code)
        base.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
    else:
        base=node(u.MaterialExpressionConstant3Vector,-200,0)
        base.set_editor_property("constant",u.LinearColor(*tint,1))
    library.connect_material_property(base,"",u.MaterialProperty.MP_BASE_COLOR)
    if code:
        indirect=node(u.MaterialExpressionMultiply,-190,-190)
        indirect.set_editor_property("const_b",.22 if name=="SolarRibbon" else .085)
        library.connect_material_expressions(base,"",indirect,"A")
        library.connect_material_property(indirect,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    for prop,val,y in [(u.MaterialProperty.MP_METALLIC,metallic,160),(u.MaterialProperty.MP_ROUGHNESS,roughness,260)]:
        c=node(u.MaterialExpressionConstant,-200,y);c.set_editor_property("r",val)
        library.connect_material_property(c,"",prop)
    library.recompile_material(mat)
    assert u.EditorAssetLibrary.save_loaded_asset(mat,False)

# Fresnel strengthens the silhouette at grazing angles while sightlines stay open.
name = "M_ArcadeGlass"
if not u.EditorAssetLibrary.does_asset_exist(folder+"/"+name):
    mat=u.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,u.Material,u.MaterialFactoryNew())
    mat.set_editor_property("blend_mode",u.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode",u.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("two_sided",True)
    tint=library.create_material_expression(mat,u.MaterialExpressionConstant3Vector,-400,0)
    tint.set_editor_property("constant",u.LinearColor(.095,.34,.52,1))
    library.connect_material_property(tint,"",u.MaterialProperty.MP_BASE_COLOR)
    fresnel=library.create_material_expression(mat,u.MaterialExpressionFresnel,-480,180)
    fresnel.set_editor_property("exponent",2.6)
    fresnel.set_editor_property("base_reflect_fraction",.27)
    opacity=library.create_material_expression(mat,u.MaterialExpressionMultiply,-200,180)
    opacity.set_editor_property("const_b",.56)
    library.connect_material_expressions(fresnel,"",opacity,"A")
    library.connect_material_property(opacity,"",u.MaterialProperty.MP_OPACITY)
    rough=library.create_material_expression(mat,u.MaterialExpressionConstant,-200,310)
    rough.set_editor_property("r",.16)
    library.connect_material_property(rough,"",u.MaterialProperty.MP_ROUGHNESS)
    library.recompile_material(mat)
    assert u.EditorAssetLibrary.save_loaded_asset(mat,False)
