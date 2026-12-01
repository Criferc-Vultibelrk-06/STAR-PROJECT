"""Create the cooked Meridian volume material. Run in the full Unreal Editor."""
import unreal as u

name = "M_BasinCloud"
folder = "/Game/Survey/Atmosphere"
asset = folder + "/" + name
edit = u.MaterialEditingLibrary
m = u.load_asset(asset) if u.EditorAssetLibrary.does_asset_exist(asset) else None
fresh = m is None
if fresh:
    m = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
m.set_editor_property("used_with_volumetric_cloud", True)
m.set_editor_property("blend_mode", u.BlendMode.BLEND_ADDITIVE)
m.set_editor_property("material_domain", u.MaterialDomain.MD_VOLUME)

def node(cls, x, y):
    return edit.create_material_expression(m, cls, x, y)

if fresh:
    position = node(u.MaterialExpressionWorldPosition, -600, 0)
    time = node(u.MaterialExpressionTime, -600, 140)
    density = node(u.MaterialExpressionCustom, -300, 0)
    pins = []
    for key in ["P", "Seconds"]:
        pin = u.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    density.set_editor_property("inputs", pins)
    density.set_editor_property("output_type", u.CustomMaterialOutputType.CMOT_FLOAT1)
else:
    density = edit.get_material_property_input_node(m, u.MaterialProperty.MP_SUBSURFACE_COLOR)
    assert isinstance(density, u.MaterialExpressionCustom)
density.set_editor_property("code", """
// Kilometres, in a planet-centred frame. Continuous 3-D fields have no polar seam.
float3 km = P * .00001;
float h = saturate((length(km) - 1503.) * .25);
float3 basin = normalize(float3(.89,.42,-.17));
float3 q = (km - basin*1505.) + float3(-.008,.003,0.) * Seconds;
struct Noise {
    float hash(float3 p) {
        p = frac(p*.1031);
        p += dot(p,p.yzx+33.33);
        return frac((p.x+p.y)*p.z);
    }
    float val(float3 p) {
        float3 a=floor(p), f=frac(p); f=f*f*(3.-2.*f);
        return lerp(lerp(lerp(hash(a), hash(a+float3(1,0,0)), f.x),
                         lerp(hash(a+float3(0,1,0)), hash(a+float3(1,1,0)), f.x), f.y),
                    lerp(lerp(hash(a+float3(0,0,1)), hash(a+float3(1,0,1)), f.x),
                         lerp(hash(a+float3(0,1,1)), hash(a+1.), f.x), f.y), f.z);
    }
};
Noise n;
float cover = n.val(q*.032+float3(5.2,8.1,2.7));
float clump = n.val(q*.23+3.4);
float edge = n.val(q*.79+7.6);
float body = smoothstep(.42,.68,cover*.61+clump*.30+edge*.09);
return .00072 * body * smoothstep(.015,.22,h) * (1.-smoothstep(.6,.98,h));
""")
if fresh:
    for src, key in [(position,"P"), (time,"Seconds")]:
        assert edit.connect_material_expressions(src,"",density,key)
    assert edit.connect_material_property(density,"",u.MaterialProperty.MP_SUBSURFACE_COLOR)
    color = node(u.MaterialExpressionConstant3Vector, -300, -160)
    color.set_editor_property("constant", u.LinearColor(.98,.985,.995,1))
    assert edit.connect_material_property(color,"",u.MaterialProperty.MP_BASE_COLOR)
    advanced = node(u.MaterialExpressionVolumetricAdvancedMaterialOutput, 0, 180)
    advanced.set_editor_property("ray_march_volume_shadow", False)
# A weak diffuse fill in dense cloud compensates for the survey scene's open sky.
# Scale the source term with extinction so clear air stays transparent.
ambient = edit.get_material_property_input_node(m, u.MaterialProperty.MP_EMISSIVE_COLOR)
if ambient is None:
    ambient = node(u.MaterialExpressionMultiply, -60, 340)
    tint = node(u.MaterialExpressionConstant3Vector, -300, 360)
    tint.set_editor_property("constant", u.LinearColor(.13,.18,.24,1))
    assert edit.connect_material_expressions(density,"",ambient,"A")
    assert edit.connect_material_expressions(tint,"",ambient,"B")
    assert edit.connect_material_property(ambient,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
edit.recompile_material(m)
assert u.EditorAssetLibrary.save_loaded_asset(m,False)
u.log("MERIDIAN_CLOUD_SAVED")
