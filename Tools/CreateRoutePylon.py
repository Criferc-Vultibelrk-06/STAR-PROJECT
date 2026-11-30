"""Build the shared two-stop passenger information pylon. Run with Blender --background --python."""
from pathlib import Path
from math import radians
import bpy

bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete(use_global=False)
parts=[]
materials={name:bpy.data.materials.new(name) for name in ('Enamel','Steel','Glass','IceLight','AmberLight','Paint')}
def assign(obj,mat):
    obj.data.materials.append(materials[mat])
    parts.append(obj)
    return obj
def box(name,pos,dim,mat,radius):
    bpy.ops.mesh.primitive_cube_add(size=1,location=pos)
    obj=bpy.context.object
    obj.name=name
    obj.dimensions=dim
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    if radius:
        bevel=obj.modifiers.new('Rolled edge','BEVEL')
        bevel.width=radius
        bevel.segments=4
        bpy.ops.object.modifier_apply(modifier=bevel.name)
        normal=obj.modifiers.new('Face normals','WEIGHTED_NORMAL')
        bpy.ops.object.modifier_apply(modifier=normal.name)
    return assign(obj,mat)
def label(value,x,y,z,height):
    bpy.ops.object.text_add(location=(x,y,z),rotation=(radians(90),0,0))
    obj=bpy.context.object
    obj.data.body=value
    obj.data.align_x='CENTER'
    obj.data.size=height
    obj.data.extrude=.0007
    bpy.ops.object.convert(target='MESH')
    assign(bpy.context.object,'Paint')
box('Anchored foot',(0,0,.07),(1.35,.56,.14),'Steel',.052)
box('Plinth',(0,0,.33),(1.09,.37,.49),'Enamel',.045)
box('Housing',(0,0,1.53),(1.18,.35,2.22),'Enamel',.073)
box('Inset bezel',(0,-.18,1.68),(1.04,.056,1.46),'Steel',.035)
box('Display',(0,-.212,1.68),(.96,.019,1.36),'Glass',.015)
label('MERIDIAN',0,-.225,2.13,.135)
label('EXPRESS LINE',0,-.225,1.95,.075)
box('Line',(-.30,-.227,1.53),(.018,.01,.51),'IceLight',.003)
for z,title in [(1.72,'SPACEPORT'),(1.34,'CIVIC HALL')]:
    box('Stop',(-.30,-.235,z),(.062,.012,.062),'AmberLight',.018)
    label(title,.075,-.228,z-.025,.073)
for x in (-.54,.54):
    box('Edge guard',(x,0,1.5),(.048,.377,1.78),'Steel',.02)
    for z in (.65,2.37):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=12,ring_count=6,radius=.021,location=(x,-.177,z))
        assign(bpy.context.object,'Steel')
for z in range(8):
    box('Recess',(0,.18,.83+z*.041),(.76,.016,.018),'Glass',.006)
bpy.ops.object.select_all(action='DESELECT')
for obj in parts:
    obj.select_set(True)
bpy.context.view_layer.objects.active=parts[0]
bpy.ops.object.join()
obj=bpy.context.object
bpy.context.scene.cursor.location=(0,0,0)
bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
obj.name='SM_RoutePylon'
dest=Path(__file__).resolve().parents[1]/'ArtSource'/'Transit'/'SM_RoutePylon.fbx'
bpy.ops.export_scene.fbx(filepath=str(dest),use_selection=True,add_leaf_bones=False,axis_forward='-Y',axis_up='Z')
