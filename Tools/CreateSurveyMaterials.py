import unreal as u
tools=u.AssetToolsHelpers.get_asset_tools()
edit=u.MaterialEditingLibrary
def material(name):
    return tools.create_asset(name,"/Game/Survey",u.Material,u.MaterialFactoryNew())
def expr(m,cls,x,y):
    return edit.create_material_expression(m,cls,x,y)
def connect(node,output,other,input_name):
    assert edit.connect_material_expressions(node,output,other,input_name), input_name
def save(m):
    edit.recompile_material(m)
    assert u.EditorAssetLibrary.save_loaded_asset(m,False)
E=u.MaterialEditingLibrary
def make(m,cls,x,y): return E.create_material_expression(m,cls,x,y)
def custom(m,code,ins,x,y):
    c=make(m,u.MaterialExpressionCustom,x,y)
    inputs=[]
    for key,node,out in ins:
        i=u.CustomInput(); i.set_editor_property("input_name",key); inputs.append(i)
    c.set_editor_property("inputs",inputs)
    c.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code",code)
    for key,node,out in ins: assert E.connect_material_expressions(node,out,c,key) or E.connect_material_expressions(node,"",c,key), (key,out)
    return c
if not u.EditorAssetLibrary.does_asset_exist("/Game/Survey/M_Photosphere"):
    m=material("M_Photosphere")
    m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
    n=expr(m,u.MaterialExpressionPixelNormalWS,-600,0)
    eye=expr(m,u.MaterialExpressionCameraVectorWS,-600,180)
    t=expr(m,u.MaterialExpressionTime,-600,360)
    c=expr(m,u.MaterialExpressionCustom,-320,0)
    inputs=[]
    for key in ["N","ViewDir","Seconds"]:
        i=u.CustomInput()
        i.set_editor_property("input_name",key)
        inputs.append(i)
    c.set_editor_property("inputs",inputs)
    c.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
    c.set_editor_property("code","""
float3 p=normalize(N);
float v=0, amplitude=0.55;
float3 q=p*8 + Seconds*float3(.013,-.009,.006);
for(int octave=0;octave<4;octave++){
    float3 cell=floor(q), f=frac(q);
    f=f*f*(3-2*f);
    float wave=0;
    for(int k=0;k<8;k++){
        float3 b=float3(k&1,(k>>1)&1,(k>>2)&1);
        float h=frac(sin(dot(cell+b,float3(17.13,53.17,97.31)))*4375.23);
        float3 w=lerp(1-f,f,b);
        wave+=w.x*w.y*w.z*h;
    }
    v+=amplitude*wave;
    q=q*2.08+float3(7,11,3);
    amplitude*=.5;
}
float limb=.34+.66*pow(saturate(dot(p,normalize(ViewDir))),.55);
return lerp(float3(1.7,.27,.025),float3(7.6,3.3,.72),smoothstep(.26,.78,v))*limb;
""")
    for node,key in [(n,"N"),(eye,"ViewDir"),(t,"Seconds")]: connect(node,"",c,key)
    edit.connect_material_property(c,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    save(m)

if not u.EditorAssetLibrary.does_asset_exist("/Game/Survey/M_Regolith"):
    m=material("M_Regolith")
    v=make(m,u.MaterialExpressionVertexColor,-650,-300)
    p=make(m,u.MaterialExpressionWorldPosition,-650,0)
    color=custom(m,"""
    float3 q=P*.0018;
    float tone=0, amp=.55;
    for(int o=0;o<4;o++){
        float3 cell=floor(q), f=frac(q); f=f*f*(3-2*f);
        float value=0;
        for(int k=0;k<8;k++){
            float3 b=float3(k&1,(k>>1)&1,(k>>2)&1);
            float h=frac(sin(dot(cell+b,float3(12.3,51.9,83.7)))*5386.25);
            float3 w=lerp(1-f,f,b); value+=h*w.x*w.y*w.z;
        }
        tone+=amp*value; amp*=.5; q=q*2.17+4.7;
    }
    return Albedo*(.53+1.12*tone);
    """,[("P",p,"XYZ"),("Albedo",v,"")],-300,-100)
    assert E.connect_material_property(color,"",u.MaterialProperty.MP_BASE_COLOR)
    ambient=custom(m,"return Albedo*float3(.048,.063,.092);",[("Albedo",color,"")],-120,110)
    assert E.connect_material_property(ambient,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    r=make(m,u.MaterialExpressionConstant,-120,280);r.set_editor_property("r",.94)
    E.connect_material_property(r,"",u.MaterialProperty.MP_ROUGHNESS)
    E.recompile_material(m);assert u.EditorAssetLibrary.save_loaded_asset(m,False)

if not u.EditorAssetLibrary.does_asset_exist("/Game/Survey/M_DeepSky"):
    m=material("M_DeepSky")
    m.set_editor_property("shading_model",u.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided",True)
    m.set_editor_property("is_sky",True)
    d=make(m,u.MaterialExpressionCameraVectorWS,-500,0)
    sky=custom(m,"""
    float3 n=normalize(-Ray);
    float3 a=abs(n);
    float2 uv; float face;
    if(a.x>a.y && a.x>a.z){ uv=n.yz/a.x; face=sign(n.x); }
    else if(a.y>a.z){ uv=n.xz/a.y; face=2*sign(n.y); }
    else{ uv=n.xy/a.z; face=3*sign(n.z); }
    float2 p=uv*75.;
    float2 cell=floor(p)+face*177.;
    float3 h=frac(sin(float3(dot(cell,float2(18.17,79.9)),dot(cell,float2(55.3,11.1)),dot(cell,float2(7.13,61.23))))*4376.53);
    float2 offset=frac(p)-(.18+.64*h.xy);
    float dist=length(offset);
    float aa=clamp(length(fwidth(p))*.55,.022,.14);
    float star=exp(-dist*dist/(aa*aa)) * smoothstep(.94,.995,h.z);
    return float3(.0015,.0026,.006)+lerp(float3(.6,.75,1.),float3(1.,.86,.66),h.x)*star*(.3+h.y*.7);
    """,[("Ray",d,"")],-200,0)
    assert E.connect_material_property(sky,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    E.recompile_material(m); assert u.EditorAssetLibrary.save_loaded_asset(m,False)
