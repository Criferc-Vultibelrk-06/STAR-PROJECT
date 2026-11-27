"""Run with Blender in background mode to create the FBX inputs for the survey rocks."""
from pathlib import Path
from math import cos, sin, tau
import random
import bpy
import bmesh
from mathutils import Vector, noise

out = Path(__file__).resolve().parents[1] / "ArtSource" / "Landforms"
out.mkdir(parents=True, exist_ok=True)
# Profile heights and widths are in metres. Successive narrow lips model bedding planes.
forms = {
    "BasaltBlock": (12, 1.18, .84, [(-.16,.68),(.02,.92),(.24,1.),(.79,.85),(1.08,.63),(1.15,.24)]),
    "BrokenSlab": (13, 1.65, .75, [(-.13,.82),(.03,.91),(.15,1.),(.19,.90),(.31,.92),(.38,.70),(.42,.28)]),
    "BeddedLedge": (17, 2.4, 1.28, [(-.28,.81),(.02,.95),(.33,1.),(.37,.82),(.66,.90),(.69,.77),(1.04,.86),(1.12,.68),(1.22,.42)]),
    "Blade": (10,.91,.48,[(-.19,.75),(.05,1.),(.67,.81),(1.44,.53),(1.81,.21),(1.89,.09)]),
    "Talus": (10,.70,.54,[(-.13,.65),(.05,.93),(.26,1.),(.52,.67),(.67,.23)]),
    "Chip": (8,.42,.28,[(-.06,.66),(.01,.97),(.12,.87),(.19,.48),(.21,.24)])
}
for seed,(name,(sides,xscale,yscale,profile)) in enumerate(forms.items(),105):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    rng=random.Random(seed)
    ang=[tau*(i+rng.uniform(-.20,.20))/sides for i in range(sides)]
    corners=[rng.uniform(.74,1.22) for _ in ang]
    faults=[rng.uniform(-1.,1.) for _ in ang]
    lean_x,lean_y=rng.uniform(-.25,.25),rng.uniform(-.2,.2)
    vertices=[]; faces=[]
    for row,(height,width) in enumerate(profile):
        for i,a in enumerate(ang):
            r=width*corners[i]*(1+rng.uniform(-.046,.046))
            x=xscale*r*cos(a)+lean_x*height
            y=yscale*r*sin(a)+lean_y*height
            z=height+.085*x-.07*y+(.03+.045*width)*faults[i]+rng.uniform(-.013,.013)
            vertices.append((x,y,z))
            if row:
                low=(row-1)*sides+i; right=(row-1)*sides+(i+1)%sides
                faces.extend([(low,right,right+sides),(low,right+sides,low+sides)])
    faces.append(tuple(reversed(range(sides))))
    top=len(vertices)
    vertices.append((lean_x*profile[-1][0],lean_y*profile[-1][0],profile[-1][0]+.018))
    for i in range(sides):
        faces.append((top-sides+i,top-sides+(i+1)%sides,top))
    mesh=bpy.data.meshes.new(name); mesh.from_pydata(vertices,[],faces);mesh.update()
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active=obj;obj.select_set(True)
    bevel=obj.modifiers.new("Weathered fracture edges","BEVEL")
    bevel.width=.025 if name!="Chip" else .008
    bevel.segments=2
    bevel.limit_method="ANGLE"
    bpy.ops.object.modifier_apply(modifier=bevel.name)
    # Break up the planar faces while preserving the long fracture planes and thin beds.
    bm=bmesh.new()
    bm.from_mesh(obj.data)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bmesh.ops.subdivide_edges(bm,edges=list(bm.edges),cuts=1 if name=="Chip" else 2,use_grid_fill=True)
    bm.normal_update()
    offset=Vector((seed*.77,seed*.13,seed*.39))
    displacements=[]
    for v in bm.verts:
        q=v.co+offset
        erosion=.039*noise.noise_vector(q*3.1).x+.013*noise.noise_vector(q*9.7).y
        displacements.append((v,v.normal.copy()*erosion*min(1.,xscale)))
    for v,delta in displacements:
        v.co+=delta
    bm.to_mesh(obj.data);bm.free();obj.data.update()
    for face in obj.data.polygons: face.use_smooth=True
    obj.data.set_sharp_from_angle(angle=.62)
    bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")),use_selection=True,add_leaf_bones=False,
        axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE",bake_anim=False)
print("Created",len(forms),"rock meshes in",out)
