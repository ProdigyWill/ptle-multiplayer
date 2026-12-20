"""Use Blender in background mode to fit a textured OBJ to the Scout rig."""

import argparse
import sys
from pathlib import Path

import bpy


def transfer(source, target):
	# Interpolate across the closest face so seams do not depend on vertex order.
	for group in source.vertex_groups:
		target.vertex_groups.new(name=group.name)
	bpy.context.view_layer.objects.active = target
	copy = target.modifiers.new('Scout weights', 'DATA_TRANSFER')
	copy.object = source
	copy.use_vert_data = True
	copy.data_types_verts = {'VGROUP_WEIGHTS'}
	copy.vert_mapping = 'POLYINTERP_NEAREST'
	copy.layers_vgroup_select_src = 'ALL'
	copy.layers_vgroup_select_dst = 'NAME'
	bpy.ops.object.modifier_apply(modifier=copy.name)
	bpy.ops.object.vertex_group_limit_total(group_select_mode='ALL', limit=4)
	bpy.ops.object.vertex_group_normalize_all(lock_active=False)
	for v in target.data.vertices:
		if abs(sum(g.weight for g in v.groups) - 1) > .0001:
			raise ValueError(f'No usable weights on vertex {v.index}')
	target.parent = source.find_armature()
	target.modifiers.new('Harry', 'ARMATURE').object = source.find_armature()


def material(target, path):
	image = bpy.data.images.load(str(path))
	if tuple(image.size) != (512, 512) or image.file_format != 'PNG':
		raise ValueError('Supply a 512 x 512 PNG')
	mat = bpy.data.materials.new('Atlas')
	tree = mat.node_tree
	texture = tree.nodes.new('ShaderNodeTexImage')
	texture.image = image
	shader = tree.nodes.get('Principled BSDF')
	tree.links.new(texture.outputs['Color'], shader.inputs['Base Color'])
	shader.inputs['Metallic'].default_value = 0
	target.data.materials.clear()
	target.data.materials.append(mat)


def fit(args):
	if args.output.suffix.lower() != '.glb' or args.output.exists():
		raise ValueError('Choose a new .glb output path')
	bpy.ops.wm.read_factory_settings(use_empty=True)
	bpy.ops.import_scene.gltf(filepath=str(args.reference))
	source, = [o for o in bpy.context.scene.objects if o.type == 'MESH' and o.find_armature()]
	bpy.ops.wm.obj_import(filepath=str(args.model), forward_axis='Y', up_axis='Z',
		use_split_objects=False, use_split_groups=False)
	target, = bpy.context.selected_objects
	bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
	if not target.data.uv_layers or not 0 < len(target.data.loop_triangles) <= 10000:
		raise ValueError('Use a UV mapped mesh with 1 to 10000 triangles')
	material(target, args.atlas)
	transfer(source, target)
	bpy.data.objects.remove(source, do_unlink=True)
	bpy.ops.export_scene.gltf(filepath=str(args.output), export_format='GLB', export_animations=False)


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	for name in ('reference', 'model', 'atlas', 'output'):
		parser.add_argument(name, type=lambda path: Path(path).resolve())
	fit(parser.parse_args(sys.argv[sys.argv.index('--')+1:]))
