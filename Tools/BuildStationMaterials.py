"""Author station materials in the full UE editor. Source textures carry linear surface data."""
from pathlib import Path
import unreal as u

out='/Game/Survey/Port'
assets=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
editor=u.MaterialEditingLibrary
prop=u.MaterialProperty
def node(m,t,x,y):
    return editor.create_material_expression(m,t,x,y)
def constant(m,v,y):
    n=node(m,u.MaterialExpressionConstant,-400,y)
    n.set_editor_property('r',v)
    return n
def color(m,v,y):
    n=node(m,u.MaterialExpressionConstant3Vector,-400,y)
    n.set_editor_property('constant',u.LinearColor(*v,1))
    return n
def wire(n,p,slot=''):
    assert editor.connect_material_property(n,slot,p)
def finish(m):
    editor.recompile_material(m)
    assert assets.save_loaded_asset(m,False)
def material(name):
    path=out+'/M_'+name
    if assets.does_asset_exist(path):
        return None
    m=tools.create_asset('M_'+name,out,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('used_with_instanced_static_meshes',True)
    return m
def tile(name):
    texname='T_Station'+name
    path=out+'/'+texname
    if not assets.does_asset_exist(path):
        task=u.AssetImportTask()
        task.filename=str(Path(__file__).with_name('StationSurfaces')/(name+'.png'))
        task.destination_path=out
        task.destination_name=texname
        task.automated=True
        task.save=True
        tools.import_asset_tasks([task])
    tex=u.load_asset(path)
    assert tex
    tex.set_editor_property('srgb',False)
    tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
    assets.save_loaded_asset(tex,False)
    return tex

for name,tint,metal in [('Terrazzo',(.32,.32,.27),0.),('Steel',(.48,.54,.56),.95),('Enamel',(.10,.32,.30),0.)]:
    m=material(name)
    if not m: continue
    tex=tile(name)
    samp=node(m,u.MaterialExpressionTextureObject,-600,-180)
    samp.set_editor_property('texture',tex)
    samp.set_editor_property('sampler_type',u.MaterialSamplerType.SAMPLERTYPE_MASKS)
    world=node(m,u.MaterialExpressionWorldPosition,-880,0)
    origin=color(m,(150000000.,0.,0.),140)
    rel=node(m,u.MaterialExpressionSubtract,-550,30)
    assert editor.connect_material_expressions(world,'XYZ',rel,'A')
    assert editor.connect_material_expressions(origin,'',rel,'B')
    surf=node(m,u.MaterialExpressionCustom,-120,-120)
    pins=[]
    for label in ('Tile','P','Tint'):
        i=u.CustomInput();i.set_editor_property('input_name',label);pins.append(i)
    surf.set_editor_property('inputs',pins)
    outs=[]
    for label,kind in [('GrainNormal','CMOT_FLOAT3'),('Rough','CMOT_FLOAT1')]:
        i=u.CustomOutput();i.set_editor_property('output_name',label);i.set_editor_property('output_type',getattr(u.CustomMaterialOutputType,kind));outs.append(i)
    surf.set_editor_property('additional_outputs',outs)
    surf.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    surf.set_editor_property('code',"""
float2 uv=float2(dot(P,Parameters.TangentToWorld[0]),dot(P,Parameters.TangentToWorld[1]))*.005;
float4 s=Texture2DSampleGrad(Tile,TileSampler,uv,ddx(uv),ddy(uv));
float2 xy=(s.gb*2.-1.)*(1.-smoothstep(.06,.32,length(fwidth(uv))));
GrainNormal=float3(xy,sqrt(saturate(1.-dot(xy,xy))));
Rough=s.a;
return Tint*s.r;
""")
    for src,label in [(rel,'P'),(samp,'Tile'),(color(m,tint,300),'Tint')]:
        assert editor.connect_material_expressions(src,'',surf,label)
    wire(surf,prop.MP_BASE_COLOR)
    wire(surf,prop.MP_NORMAL,'GrainNormal')
    wire(surf,prop.MP_ROUGHNESS,'Rough')
    wire(constant(m,metal,500),prop.MP_METALLIC)
    wire(color(m,tuple(c*.11 for c in tint),630),prop.MP_EMISSIVE_COLOR)
    finish(m)
# World-scale mineral variation and fine rolled-metal grain stay consistent across scaled instances.
for name,tint,metal,rough,grain in [
    ('CastStone',(.21,.235,.23),.015,.78,.14),
    ('ZincCladding',(.24,.29,.30),.72,.38,.075),
]:
    m=material(name)
    if not m:
        m=u.load_asset(out+'/M_'+name)
        if assets.get_metadata_tag(m,'CivicSurfaceVersion')=='2': continue
        editor.delete_all_material_expressions(m)
    pos=node(m,u.MaterialExpressionWorldPosition,-900,0)
    relative=node(m,u.MaterialExpressionSubtract,-660,0)
    assert editor.connect_material_expressions(pos,'XYZ',relative,'A')
    assert editor.connect_material_expressions(color(m,(150000000.,0.,0.),140),'',relative,'B')
    field=node(m,u.MaterialExpressionCustom,-390,0)
    arg=u.CustomInput()
    arg.set_editor_property('input_name','P')
    field.set_editor_property('inputs',[arg])
    field.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT1)
    assert editor.connect_material_expressions(relative,'',field,'P')
    field.set_editor_property('code',"""
float3 p=P*.01;
float3 cell=floor(p*.38), f=frac(p*.38);
f=f*f*(3.-2.*f);
float cloud=0.;
[unroll] for(int i=0;i<8;++i){
    float3 v=float3(i&1,(i>>1)&1,(i>>2)&1);
    float3 w=lerp(1.-f,f,v);
    float3 h=frac((cell+v)*float3(.1031,.11369,.13787));
    h+=dot(h,h.yzx+19.19);
    cloud+=w.x*w.y*w.z*frac((h.x+h.y)*h.z);
}
float fine=sin(dot(p,float3(58.,79.,103.)));
return .5+(cloud-.5)*1.05+fine*.16*(1.-smoothstep(.15,1.5,length(fwidth(p))*80.));
""")
    for target,low,high in [
        (prop.MP_BASE_COLOR,color(m,tuple(v*(1-grain) for v in tint),0),color(m,tuple(v*(1+grain) for v in tint),110)),
        (prop.MP_ROUGHNESS,constant(m,rough-.10,250),constant(m,rough+.10,330))
    ]:
        mix=node(m,u.MaterialExpressionLinearInterpolate,-110,0)
        assert editor.connect_material_expressions(low,'',mix,'A')
        assert editor.connect_material_expressions(high,'',mix,'B')
        assert editor.connect_material_expressions(field,'',mix,'Alpha')
        wire(mix,target)
    wire(constant(m,metal,420),prop.MP_METALLIC)
    wire(color(m,tuple(v*.105 for v in tint),510),prop.MP_EMISSIVE_COLOR)
    assets.set_metadata_tag(m,'CivicSurfaceVersion','2')
    finish(m)
m=material('CivicFacade')
if m:
    pos=node(m,u.MaterialExpressionWorldPosition,-880,0)
    rel=node(m,u.MaterialExpressionSubtract,-620,0)
    assert editor.connect_material_expressions(pos,'XYZ',rel,'A')
    assert editor.connect_material_expressions(color(m,(150000000.,0.,0.),145),'',rel,'B')
    facade=node(m,u.MaterialExpressionCustom,-240,0)
    pin=u.CustomInput();pin.set_editor_property('input_name','P')
    facade.set_editor_property('inputs',[pin])
    outputs=[]
    for label,kind in [('Finish','CMOT_FLOAT1'),('Rooms','CMOT_FLOAT3')]:
        outpin=u.CustomOutput();outpin.set_editor_property('output_name',label)
        outpin.set_editor_property('output_type',getattr(u.CustomMaterialOutputType,kind))
        outputs.append(outpin)
    facade.set_editor_property('additional_outputs',outputs)
    facade.set_editor_property('output_type',u.CustomMaterialOutputType.CMOT_FLOAT3)
    facade.set_editor_property('code',"""
float3 n=normalize(cross(ddx(P),ddy(P)));
float2 uv=float2(abs(n.y)>abs(n.z)?P.z:P.y,P.x)/float2(310.,370.);
float2 cell=floor(uv),f=frac(uv),aa=max(fwidth(uv),.012);
float2 edge=min(f,1.-f);
float2 frame=smoothstep(float2(.055,.12)-aa,float2(.055,.12)+aa,edge);
float vertical=1.-smoothstep(.45,.8,abs(n.x));
float pane=lerp(frame.x*frame.y,.67,saturate(max(aa.x,aa.y)))*vertical;
float3 h=frac(cell.xyx*float3(.1031,.11369,.13787));
h+=dot(h,h.yzx+19.19);
float seed=frac((h.x+h.y)*h.z);
float visible=1.-smoothstep(.12,.8,max(aa.x,aa.y));
float r=lerp(.5,seed,visible);
float3 glass=lerp(float3(.034,.072,.085),float3(.09,.155,.164),r);
float3 base=lerp(float3(.132,.155,.158),glass,pane);
Finish=lerp(.53,.19+.12*r,pane);
float lit=lerp(.17,smoothstep(.74,.93,seed),visible);
Rooms=.09*base+pane*lit*lerp(float3(.105,.136,.13),float3(.26,.164,.077),smoothstep(.65,.91,r));
return base;
""")
    assert editor.connect_material_expressions(rel,'',facade,'P')
    wire(facade,prop.MP_BASE_COLOR)
    wire(facade,prop.MP_ROUGHNESS,'Finish')
    wire(facade,prop.MP_EMISSIVE_COLOR,'Rooms')
    wire(constant(m,.32,410),prop.MP_METALLIC)
    finish(m)
m=material('Pane')
if m:
    m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('two_sided',True)
    wire(color(m,(.09,.26,.28),0),prop.MP_BASE_COLOR)
    wire(color(m,(.035,.085,.09),100),prop.MP_EMISSIVE_COLOR)
    wire(constant(m,.19,210),prop.MP_OPACITY)
    finish(m)
m=material('CurtainGlass')
if m:
    m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property('two_sided',True)
    m.set_editor_property('translucency_lighting_mode',u.TranslucencyLightingMode.TLM_SURFACE)
    wire(color(m,(.11,.21,.24),0),prop.MP_BASE_COLOR)
    wire(constant(m,.21,120),prop.MP_ROUGHNESS)
    angle=node(m,u.MaterialExpressionFresnel,-550,300)
    opacity=node(m,u.MaterialExpressionLinearInterpolate,-170,260)
    opacity.set_editor_property('const_a',.075)
    opacity.set_editor_property('const_b',.37)
    assert editor.connect_material_expressions(angle,'',opacity,'Alpha')
    wire(opacity,prop.MP_OPACITY)
    finish(m)
m=material('Rubber')
if m:
    wire(color(m,(.32,.19,.044),0),prop.MP_BASE_COLOR)
    wire(constant(m,.85,130),prop.MP_ROUGHNESS)
    finish(m)
print('STATION_SURFACES_READY')

# Preserve the lettering, housing, fasteners and screen as one authored mesh per pylon.
pylon_path=out+'/SM_RoutePylon'
if not assets.does_asset_exist(pylon_path):
    u.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
    task=u.AssetImportTask()
    task.filename=str(Path(__file__).resolve().parents[1]/'ArtSource/Transit/SM_RoutePylon.fbx')
    task.destination_path=out
    task.automated=True
    opts=u.FbxImportUI()
    opts.set_editor_property('import_materials',False)
    opts.set_editor_property('import_textures',False)
    opts.static_mesh_import_data.set_editor_property('auto_generate_collision',True)
    task.options=opts
    tools.import_asset_tasks([task])
    mesh=u.load_asset(pylon_path)
    assert mesh
    for idx,slot in enumerate(mesh.get_editor_property('static_materials')):
        name=str(slot.get_editor_property('imported_material_slot_name'))
        mat=u.load_asset(out+'/M_'+name)
        assert mat,name
        mesh.set_material(idx,mat)
    finish_mesh=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
    options=u.StaticMeshReductionOptions()
    settings=[]
    for percent,screen in [(1.,1.),(.42,.15),(.08,.045)]:
        entry=u.StaticMeshReductionSettings()
        entry.percent_triangles=percent
        entry.screen_size=screen
        settings.append(entry)
    options.reduction_settings=settings
    options.auto_compute_lod_screen_size=False
    assert finish_mesh.set_lods(mesh,options)>=0
    assert assets.save_loaded_asset(mesh,False)
    print('ROUTE_PYLON',mesh.get_bounds().box_extent)
