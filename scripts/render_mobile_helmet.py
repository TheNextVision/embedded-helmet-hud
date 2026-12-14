"""Background Blender: render the original helmet into a mobile image sequence.
No .blend file is saved. Only generated PNGs under .pio/mobile-renders are written.
"""
import bpy, pathlib, math
from mathutils import Vector, Matrix
root=pathlib.Path(__file__).resolve().parents[1]
out=root/'.pio/mobile-renders'
out.mkdir(parents=True,exist_ok=True)
scene=bpy.context.scene
names=['Helmet','FacePlate','BackPlate','Ear left','Ear right','Eyes']
objects=[bpy.data.collections['Helmet (Pieces)'].all_objects[n] for n in names]
# Freeze evaluated geometry before changing material slots: Boolean operands must
# not inherit the temporary eye-mask materials on subsequent renders.
deps=bpy.context.evaluated_depsgraph_get()
meshes=[bpy.data.meshes.new_from_object(o.evaluated_get(deps),depsgraph=deps) for o in objects]
for ob,mesh in zip(objects,meshes):
 ob.modifiers.clear();ob.data=mesh
# Keep the red/gold finish legible in a small UI render; preserve normal maps.
for name,color,metal,rough in [('Gold',(.53,.28,.065,1),.8,.34),('Metallic Red',(.24,.009,.018,1),.72,.34)]:
 material=bpy.data.materials.get(name)
 if material and material.use_nodes:
  for node in material.node_tree.nodes:
   if node.type=='BSDF_PRINCIPLED':
    for socket,value in [('Base Color',color),('Metallic',metal),('Roughness',rough)]:
     for link in list(node.inputs[socket].links):material.node_tree.links.remove(link)
     node.inputs[socket].default_value=value
for ob in scene.objects: ob.hide_render=ob not in objects
scene.render.engine='CYCLES'
scene.cycles.samples=24
scene.cycles.use_denoising=True
scene.render.resolution_x=600
scene.render.resolution_y=720
scene.render.resolution_percentage=100
scene.render.film_transparent=True
scene.render.image_settings.file_format='PNG'
scene.render.image_settings.color_mode='RGBA'
scene.world.use_nodes=True
scene.world.node_tree.nodes.get('Background').inputs[0].default_value=(.12,.16,.23,1)
scene.world.node_tree.nodes.get('Background').inputs[1].default_value=.45
camdata=bpy.data.cameras.new('AI_Mobile_Camera')
cam=bpy.data.objects.new('AI_Mobile_Camera',camdata)
scene.collection.objects.link(cam)
cam.location=(.30,-.65,.17)
target=Vector((0,0,.045))
cam.rotation_euler=(target-cam.location).to_track_quat('-Z','Y').to_euler()
camdata.type='ORTHO'
camdata.ortho_scale=.41
scene.camera=cam
for name,pos,power,size,color in [
 ('Key',(.15,-.4,.5),55,.35,(1,.87,.7)),
 ('Fill',(-.35,-.15,.15),35,.3,(.5,.75,1)),
 ('Rim',(.2,.25,.4),65,.3,(.7,.85,1))]:
 data=bpy.data.lights.new('AI_Mobile_'+name,'AREA');data.energy=power;data.shape='DISK';data.size=size;data.color=color
 light=bpy.data.objects.new(data.name,data);scene.collection.objects.link(light);light.location=pos
 light.rotation_euler=(Vector((0,0,0))-light.location).to_track_quat('-Z','Y').to_euler()
dark=bpy.data.materials.new('AI_Mobile_EyesOff');dark.use_nodes=True
dark.node_tree.nodes.clear();dark_out=dark.node_tree.nodes.new('ShaderNodeOutputMaterial');dark_em=dark.node_tree.nodes.new('ShaderNodeEmission');dark_em.inputs[0].default_value=(.038,.046,.058,1);dark.node_tree.links.new(dark_em.outputs[0],dark_out.inputs[0])
glow=bpy.data.materials.new('AI_Mobile_EyeMask');glow.use_nodes=True
glow.node_tree.nodes.clear();output=glow.node_tree.nodes.new('ShaderNodeOutputMaterial');em=glow.node_tree.nodes.new('ShaderNodeEmission');em.inputs[0].default_value=(1,1,1,1);glow.node_tree.links.new(em.outputs[0],output.inputs[0])
holdout=bpy.data.materials.new('AI_Mobile_Occluder');holdout.use_nodes=True
holdout.node_tree.nodes.clear();output=holdout.node_tree.nodes.new('ShaderNodeOutputMaterial');node=holdout.node_tree.nodes.new('ShaderNodeHoldout');holdout.node_tree.links.new(node.outputs[0],output.inputs[0])
originals={o.name:list(o.data.materials) for o in objects}
transforms={o.name:o.matrix_world.copy() for o in objects}
pivot=Vector((0,-.09,.025))
def smooth(value):
 value=max(0,min(1,value))
 return value*value*(3-2*value)
FRAMES=21
for frame in range(FRAMES):
 # Compound lift/slide inspired by linked faceplates, not a fixed brow hinge.
 # These are visual model-space offsets, never servo travel or calibrated limits.
 t=frame/(FRAMES-1)
 release=smooth(t/.2)
 lift=smooth((t-.12)/.88)
 offset=Vector((0,-.012*release+.055*lift,.14*lift))
 transform=Matrix.Translation(offset) @ Matrix.Translation(pivot) @ Matrix.Rotation(-math.radians(26)*lift,4,'X') @ Matrix.Translation(-pivot)
 for ob in objects:
  ob.matrix_world=transform @ transforms[ob.name] if ob.name in ('FacePlate','Eyes') else transforms[ob.name]
  for i,mat in enumerate(originals[ob.name]): ob.data.materials[i]=dark if ob.name=='Eyes' else mat
 bpy.context.view_layer.update()
 scene.render.filepath=str(out/f'helmet-{frame}.png')
 bpy.ops.render.render(write_still=True)
 # Holdout geometry occludes eye pixels so overlays cannot shine through the shell.
 for ob in objects:
  for i,mat in enumerate(originals[ob.name]): ob.data.materials[i]=glow if ob.name=='Eyes' and mat.name=='Blue Glow' else holdout
 scene.render.filepath=str(out/f'eyes-{frame}.png')
 bpy.ops.render.render(write_still=True)
print('AI_MOBILE_RENDERS_DONE '+str(out))
