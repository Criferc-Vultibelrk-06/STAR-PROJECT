"""Unreal Editor Python: import Blender meshes and author the airless planet's surface materials."""
from pathlib import Path
import unreal as u
E = u.MaterialEditingLibrary
folder = "/Game/Survey/Geology"
u.EditorAssetLibrary.make_directory(folder)
assets = u.AssetToolsHelpers.get_asset_tools()
inputs = Path(__file__).resolve().parents[1] / "ArtSource" / "Landforms"

noise = """
struct FieldNoise {
 float hash(float3 p) {p=frac(p*.1031);p+=dot(p,p.yzx+33.33);return frac((p.x+p.y)*p.z);}
 float value(float3 p) {
   float3 i=floor(p),f=frac(p);f=f*f*(3.-2.*f);
   float4 a=float4(hash(i),hash(i+float3(1,0,0)),hash(i+float3(0,1,0)),hash(i+float3(1,1,0)));
   i.z+=1.;float4 b=float4(hash(i),hash(i+float3(1,0,0)),hash(i+float3(0,1,0)),hash(i+float3(1,1,0)));
   float4 c=lerp(a,b,f.z);return lerp(lerp(c.x,c.y,f.x),lerp(c.z,c.w,f.x),f.y);
 }
}; FieldNoise g;
"""
terrain = noise + """
float3 d=normalize(P);
float beds=g.value(P*.0025)*.62+g.value(P*.008)*.38;
float ridge=smoothstep(450.,2450.,length(P)-150000000.);
float basin=1.-smoothstep(.105,.23,distance(d,normalize(float3(.89,.42,-.17))));
float3 dust=lerp(Albedo*float3(.81,.68,.62),float3(.19,.155,.135),basin*.88);
float layer=length(P)*.038+g.value(P*.009)*1.7+d.z*23.;
float strata=smoothstep(.70,.92,sin(layer))*(1.-smoothstep(.35,1.4,fwidth(layer)));
float3 color=dust*(.52+.87*beds)*(1.-.32*ridge*strata);
float footprint=max(length(ddx(P)),length(ddy(P)));
float close=1.-smoothstep(.8,5.,footprint);
if(close>.001) {
  float grit=g.value(P*.42)*.68+g.value(P*1.13)*.32;
  float fleck=smoothstep(.69,.84,grit);
  color*=1.+close*((grit-.5)*.87+fleck*.62);
  float chips=g.value(P*.082);
  color*=1.-.37*close*smoothstep(.61,.81,chips);
  if(basin>.002){
    // Crack edges of a local Voronoi tessellation, projected in the basin's tangent plane.
    float2 uv=float2(dot(P,float3(-.426,.905,0)),dot(P,float3(.154,.072,.985)))*.027;
    float2 id=floor(uv),f=frac(uv); float first=10.,second=10.;
    for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++) {
      float2 off=float2(x,y), k=id+off;
      float2 v=off+.16+.68*float2(g.hash(float3(k,3)),g.hash(float3(k,8)))-f;
      float v2=dot(v,v);
      second=min(second,max(first,v2));first=min(first,v2);
    }
    color*=1.-.60*close*basin*(1.-smoothstep(.009,.061,second-first));
  }
}
float frostRegion=(1.-smoothstep(.72,1.12,length((P.yz-float2(850000.,0.))/float2(1550000.,720000.))))*step(0.,P.x);
float snow=saturate(.74+.7*(beds-.45));
return lerp(color,float3(.46,.57,.64)*(.74+.34*beds),frostRegion*snow);
"""
rock_code = noise + """
float h=length(P);
float blot=g.value(P*.021)*.52+g.value(P*.083)*.31+g.value(P*.32)*.17;
float bed=h*.17+g.value(P*.014)*5.;
float band=smoothstep(.45,.94,sin(bed))*(1.-smoothstep(.3,1.6,fwidth(bed)));
float pale=pow(saturate(1.-abs(sin(bed*.24+blot*.87))*6.),2.);
return Tint*(.53+.85*blot)*(1.-.34*Bedding*band)+Bedding*pale*float3(.052,.043,.032);
"""
def expression(m,cls,x,y):
    return E.create_material_expression(m,cls,x,y)
def custom(m,code,pins,x,y):
    node=expression(m,u.MaterialExpressionCustom,x,y)
    fields=[]
    for name,_,_ in pins:
        field=u.CustomInput();field.set_editor_property("input_name",name);fields.append(field)
    node.set_editor_property("inputs",fields)
    node.set_editor_property("code",code)
    node.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
    for name,src,out in pins:
        assert E.connect_material_expressions(src,out,node,name) or E.connect_material_expressions(src,"",node,name),name
    return node
def save(asset):
    assert u.EditorAssetLibrary.save_loaded_asset(asset,False)
def parameter(m,cls,name,val,x,y):
    n=expression(m,cls,x,y)
    n.set_editor_property("parameter_name",name); n.set_editor_property("default_value",val)
    return n
ground=u.load_asset("/Game/Survey/M_Regolith")
base=E.get_material_property_input_node(ground,u.MaterialProperty.MP_BASE_COLOR)
assert isinstance(base,u.MaterialExpressionCustom)
base.set_editor_property("code",terrain)
# Tangent-space micro relief is derived from the same grains and cracks as the colour.
normal_code="""
float3 dx=ddx(P),dy=ddy(P),n=normalize(Parameters.TangentToWorld[2].xyz);
float nearMask=1.-smoothstep(1.,6.,max(length(dx),length(dy)));
float b=dot(C,float3(.3,.54,.16))*4.;
float3 sx=cross(dy,n),sy=cross(n,dx);
float det=dot(dx,sx);
return normalize(n-nearMask*sign(det)*(sx*ddx(b)+sy*ddy(b))/max(abs(det),1.e-4));
"""
relief=E.get_material_property_input_node(ground,u.MaterialProperty.MP_NORMAL)
if relief:
    relief.set_editor_property("code",normal_code)
else:
    wp=expression(ground,u.MaterialExpressionWorldPosition,-570,390)
    relief=custom(ground,normal_code,[("P",wp,"XYZ"),("C",base,"")],0,340)
    ground.set_editor_property("tangent_space_normal",False)
    assert E.connect_material_property(relief,"",u.MaterialProperty.MP_NORMAL)
E.recompile_material(ground);save(ground)
master=u.load_asset(folder+"/M_Fracture") if u.EditorAssetLibrary.does_asset_exist(folder+"/M_Fracture") else None
if not master:
    master=assets.create_asset("M_Fracture",folder,u.Material,u.MaterialFactoryNew())
    wp=expression(master,u.MaterialExpressionWorldPosition,-580,0)
    tint=parameter(master,u.MaterialExpressionVectorParameter,"Tint",u.LinearColor(.08,.07,.06,1),-580,180)
    bedding=parameter(master,u.MaterialExpressionScalarParameter,"Bedding",.5,-580,360)
    c=custom(master,rock_code,[("P",wp,"XYZ"),("Tint",tint,""),("Bedding",bedding,"")],-190,0)
    E.connect_material_property(c,"",u.MaterialProperty.MP_BASE_COLOR)
    dim=custom(master,"return C*float3(.044,.054,.078);",[("C",c,"")],20,230)
    E.connect_material_property(dim,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    rough=expression(master,u.MaterialExpressionConstant,-130,410); rough.set_editor_property("r",.90)
    E.connect_material_property(rough,"",u.MaterialProperty.MP_ROUGHNESS)
    E.recompile_material(master);save(master)
master.set_editor_property("used_with_instanced_static_meshes",True)
E.recompile_material(master);save(master)
palettes={
    "BasaltBlock":((.069,.067,.065),.19), "BeddedLedge":((.21,.122,.080),1.),
    "BrokenSlab":((.17,.124,.099),.91), "Blade":((.12,.080,.061),.68),
    "Talus":((.12,.098,.081),.42), "Chip":((.171,.146,.114),.31)}
u.SystemLibrary.execute_console_command(None,"Interchange.FeatureFlags.Import.FBX 0")
for name,(tint,bedding) in palettes.items():
    material_name="MI_"+name
    mat=u.EditorAssetLibrary.load_asset(folder+"/"+material_name) if u.EditorAssetLibrary.does_asset_exist(folder+"/"+material_name) else assets.create_asset(material_name,folder,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    E.set_material_instance_parent(mat,master)
    E.set_material_instance_vector_parameter_value(mat,"Tint",u.LinearColor(*tint,1.))
    E.set_material_instance_scalar_parameter_value(mat,"Bedding",bedding)
    E.update_material_instance(mat);save(mat)
    task=u.AssetImportTask()
    task.set_editor_property("filename",str(inputs/(name+".fbx")))
    task.set_editor_property("destination_path",folder)
    task.set_editor_property("automated",True);task.set_editor_property("replace_existing",True)
    opts=u.FbxImportUI();opts.set_editor_property("import_materials",False);opts.set_editor_property("import_textures",False)
    data=opts.static_mesh_import_data
    data.set_editor_property("auto_generate_collision",True)
    task.set_editor_property("options",opts);assets.import_asset_tasks([task])
    mesh=u.load_asset(folder+"/"+name)
    assert mesh,name
    mesh.set_material(0,mat)
    options=u.StaticMeshReductionOptions()
    options.set_editor_property("auto_compute_lod_screen_size",False)
    levels=[]
    for fraction,screen in [(1.,1.),(.30,.13),(.065,.037)]:
        level=u.StaticMeshReductionSettings()
        level.set_editor_property("percent_triangles",fraction)
        level.set_editor_property("screen_size",screen)
        levels.append(level)
    options.set_editor_property("reduction_settings",levels)
    editor=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    assert editor.set_lods(mesh,options)>=0
    assert editor.get_lod_count(mesh)==3
    save(mesh)
    print("ROCK",name,mesh.get_bounds().box_extent)
print("GEOLOGY_ASSETS_READY")

from runpy import run_path
from pathlib import Path
run_path(str(Path(__file__).with_name("RefineSurfaceMaterials.py")))
