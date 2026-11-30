"""Run in the full Unreal Editor after building StarProjectEditor."""
import unreal as u
from pathlib import Path
from runpy import run_path

lib = u.EditorAssetLibrary
level = u.get_editor_subsystem(u.LevelEditorSubsystem)
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
assert level.load_level("/Game/Survey/SurveySystem")
folder = "/Game/Survey/Port"
lib.make_directory(folder)
palette = {
    "Shell": ((.48,.58,.63), .32, .4, 0),
    "Canopy": ((.075,.37,.44), .45, .21, .26),
    "Plaza": ((.20,.26,.28), .08, .79, 0),
    "Concrete": ((.25,.30,.31), .12, .78, 0),
    "Glass": ((.023,.083,.102), .56, .27, 0),
    "Alloy": ((.22,.29,.31), .64, .41, 0),
    "Bronze": ((.37,.16,.059), .60, .45, 0),
    "Asphalt": ((.048,.064,.073), .05, .86, 0),
    "IceLight": ((.10,.68,.89), .15, .5, 3.2),
    "AmberLight": ((.95,.37,.045), .15, .5, 3.4),
    "Paint": ((.76,.73,.53), .06, .72, 0),
}
e = u.MaterialEditingLibrary
for name,(rgb,metal,rough,glow) in palette.items():
    path = folder+"/M_"+name
    if lib.does_asset_exist(path):
        continue
    else:
        mat=u.AssetToolsHelpers.get_asset_tools().create_asset("M_"+name,folder,u.Material,u.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes",True)
    def color(rgb,slot,y):
        expr=e.create_material_expression(mat,u.MaterialExpressionConstant3Vector,-250,y)
        expr.set_editor_property("constant",u.LinearColor(*rgb,1))
        assert e.connect_material_property(expr,"",slot)
    color(rgb,u.MaterialProperty.MP_BASE_COLOR,0)
    for value,slot,y in [(metal,u.MaterialProperty.MP_METALLIC,100),(rough,u.MaterialProperty.MP_ROUGHNESS,200)]:
        expr=e.create_material_expression(mat,u.MaterialExpressionConstant,-250,y)
        expr.set_editor_property("r",value)
        assert e.connect_material_property(expr,"",slot)
    if name=="Glass":
        position=e.create_material_expression(mat,u.MaterialExpressionWorldPosition,-660,370)
        windows=e.create_material_expression(mat,u.MaterialExpressionCustom,-240,360)
        pin=u.CustomInput()
        pin.set_editor_property("input_name","P")
        windows.set_editor_property("inputs",[pin])
        windows.set_editor_property("output_type",u.CustomMaterialOutputType.CMOT_FLOAT3)
        windows.set_editor_property("code","""
float3 n=normalize(cross(ddx(P),ddy(P)));
float2 grid=float2(abs(n.y)>abs(n.z)?P.z:P.y,P.x-150000000.)/float2(260,335);
float2 f=frac(grid);
float seed=frac(sin(dot(floor(grid),float2(12.9898,78.233)))*43758.5453);
float pane=smoothstep(.10,.15,f.x)*(1.-smoothstep(.81,.87,f.x))*smoothstep(.30,.36,f.y)*(1.-smoothstep(.76,.82,f.y));
float3 lamp=lerp(float3(.18,.47,.53),float3(.87,.43,.14),smoothstep(.75,.89,seed));
return float3(.022,.061,.077)+lamp*pane*smoothstep(.32,.63,seed)*(1.-smoothstep(.45,.70,abs(n.x)));
""")
        assert e.connect_material_expressions(position,"XYZ",windows,"P")
        assert e.connect_material_property(windows,"",u.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        ambient=glow if glow else .27
        color(tuple(v*ambient for v in rgb),u.MaterialProperty.MP_EMISSIVE_COLOR,320)
    e.recompile_material(mat)
    assert lib.save_loaded_asset(mat,False)

run_path(str(Path(__file__).with_name("BuildStationMaterials.py")))

ground=u.load_asset("/Game/Survey/M_Regolith")
node=e.get_material_property_input_node(ground,u.MaterialProperty.MP_BASE_COLOR)
code=node.get_editor_property("code")
updated=code.replace("length(P)-25000.","length(P)-150000000.").replace("length(P)-150000.","length(P)-150000000.")
if "float frostRegion" not in updated:
    updated=updated.replace("return color;", """
float frostRegion=(1.-smoothstep(.72,1.12,length((P.yz-float2(850000.,0.))/float2(1550000.,720000.))))*step(0.,P.x);
float snow=saturate(.74+.7*(beds-.45));
return lerp(color,float3(.46,.57,.64)*(.74+.34*beds),frostRegion*snow);
""")
if updated!=code:
    node.set_editor_property("code",updated)
    e.recompile_material(ground)
    assert lib.save_loaded_asset(ground,False)
scene={a.get_actor_label():a for a in actors.get_all_level_actors()}
# Regenerate the two baked procedural shells when upgrading the original small planet.
planet=scene["Survey Planet"]
if planet.get_actor_bounds(False)[1].x<100000000:
    for name,cls in [("Survey Planet",u.SurveyPlanet),("Surface geology",u.SurveyGeology)]:
        old=scene.get(name)
        if old:
            assert actors.destroy_actor(old)
        actor=actors.spawn_actor_from_class(cls,u.Vector(0,0,0))
        actor.set_actor_label(name)
        actor.set_folder_path("System")

# Rebuild native instance batches when revising the district plan.
if "Meridian Port" in scene:
    assert actors.destroy_actor(scene["Meridian Port"])
port=actors.spawn_actor_from_class(u.SurveyPort,u.Vector(150000000,0,0))
rot=u.MathLibrary.make_rot_from_zx(u.Vector(1,0,0),u.Vector(0,1,0))
port.set_actor_location_and_rotation(u.Vector(150000000,0,0),rot,False,True)
layers=port.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent)
counts={layer.get_name():layer.get_instance_count() for layer in layers}
assert counts.get("BlockDeck",0)>1300,counts
print("EXPRESS_GEOMETRY",counts,port.get_actor_location(),port.get_actor_rotation())
port.set_actor_label("Meridian Port")
port.set_folder_path("Survey Sites")
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
world.get_world_settings().set_editor_property("enable_world_bounds_checks",False)
star=scene["Survey Star"]
star.set_editor_property("radius",126000000.)
star.set_actor_location(u.Vector(.58,.72,-.38).normal()*2400000000.,False,True)
scene["Distant Sky"].set_actor_scale3d(u.Vector(100000000,100000000,100000000))
scene["Equatorial Landing"].set_actor_location(u.Vector(150000208,0,0),False,True)
for name,direction in [("Ridge Crest",(1,.34,.09)),("Impact Basin",(.89,.42,-.17))]:
    n=u.Vector(*direction).normal()
    hit=u.SystemLibrary.line_trace_single(world,n*151000000,n*149000000,u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[port],u.DrawDebugTrace.NONE,True)
    assert hit and hit.to_tuple()[0],name
    scene[name].set_actor_location(hit.to_tuple()[5],False,True)
camera=u.Vector(150280000,1110000,-360000)
ed=u.get_editor_subsystem(u.UnrealEditorSubsystem)
ed.set_level_viewport_camera_info(camera,u.MathLibrary.make_rot_from_xz(u.Vector(150000000,1500000,0)-camera,u.Vector(1,0,0)))
assert level.save_current_level()
print("MERIDIAN_PORT_SAVED")

run_path(str(Path(__file__).with_name("RefineSurfaceMaterials.py")))
