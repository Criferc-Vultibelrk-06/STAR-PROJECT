import unreal as u
import math
le=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
path="/Game/Survey/SurveySystem"
if u.EditorAssetLibrary.does_asset_exist(path):
    raise RuntimeError("SurveySystem already exists. Keep the authored level.")
else:
    assert le.new_level(path,False)
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
def place(cls,label,pos,folder):
    existing=[a for a in actors.get_all_level_actors() if a.get_actor_label()==label]
    a=existing[0] if existing else actors.spawn_actor_from_class(cls,pos)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a
def vector(x,y,z,r):
    s=r/math.sqrt(x*x+y*y+z*z)
    return u.Vector(x*s,y*s,z*s)
planet=place(u.SurveyPlanet,"Survey Planet",u.Vector(0,0,0),"System")
star=place(u.SurveyStar,"Survey Star",vector(.58,.72,-.38,2400000000),"System")
place(u.PlayerStart,"Equatorial Landing",u.Vector(150000208,0,0),"Survey Sites")
for label,d in [("Ridge Crest",(1,.34,.09)),("Impact Basin",(.89,.42,-.17))]:
    hit=u.SystemLibrary.line_trace_single(world,vector(*d,151000000),vector(*d,149000000),u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[],u.DrawDebugTrace.NONE,True)
    assert hit is not None,label
    fields=hit.to_tuple(); assert fields[0]; point=fields[5]
    place(u.TargetPoint,label,point,"Survey Sites")
ed=u.get_editor_subsystem(u.UnrealEditorSubsystem)
pos=u.Vector(327000000,-171000000,106800000)
ed.set_level_viewport_camera_info(pos,u.MathLibrary.find_look_at_rotation(pos,u.Vector(0,0,0)))
existing=next((a for a in actors.get_all_level_actors() if a.get_actor_label()=="Distant Sky"),None)
s=existing or actors.spawn_actor_from_class(u.StaticMeshActor,u.Vector(0,0,0))
s.set_actor_label("Distant Sky");s.set_folder_path("System")
sm=s.static_mesh_component
sm.set_static_mesh(u.load_asset('/Engine/BasicShapes/Sphere'))
sm.set_material(0,u.load_asset("/Game/Survey/M_DeepSky"))
sm.set_cast_shadow(False)
sm.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
s.set_actor_scale3d(u.Vector(100000000,100000000,100000000))
assert le.save_current_level()
print("SURVEY_WORLD_SAVED",world.get_path_name())
