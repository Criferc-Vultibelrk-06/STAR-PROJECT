"""Place the reproducible geology layer into the authored level; preserve other actors."""
import unreal as u
level=u.get_editor_subsystem(u.LevelEditorSubsystem)
assert level.load_level("/Game/Survey/SurveySystem")
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
beds=[a for a in actors.get_all_level_actors() if isinstance(a,u.SurveyGeology)]
if not beds:
    beds=[actors.spawn_actor_from_class(u.SurveyGeology,u.Vector(0,0,0))]
assert len(beds)==1
beds[0].set_actor_label("Surface geology")
beds[0].set_folder_path("System")
components=beds[0].get_components_by_class(u.HierarchicalInstancedStaticMeshComponent)
counts={c.get_name(): c.get_instance_count() for c in components}
assert len(counts)==6 and min(counts.values())>0,counts
print("GEOLOGY_PLACED",counts)
assert level.save_current_level()
