"""Export a local, editable glTF 2.0 reference rig and textured Scout mesh."""

import io
import json
import struct

from pathlib import Path
import argparse

from scout import harry, mesh, paint


def xyz(p):
	# Y up in glTF. The fitting bench uses Z up and the game's units.
	return [p[0], p[2], -p[1]]


def export(path, bones, corners, atlas):
	buffer = bytearray()
	views, accessors = [], []

	def view(data):
		buffer.extend(bytes(-len(buffer) % 4))
		views.append(dict(buffer=0, byteOffset=len(buffer), byteLength=len(data)))
		buffer.extend(data)
		return len(views)-1

	def accessor(rows, kind, fmt, component=5126, bounds=False):
		data = b''.join(struct.pack('<'+fmt, *row) for row in rows)
		item = dict(bufferView=view(data), componentType=component, type=kind, count=len(rows))
		if bounds:
			item.update(min=list(map(min, zip(*rows))), max=list(map(max, zip(*rows))))
		accessors.append(item)
		return len(accessors)-1

	# Use translation-only joint frames. These pivots are for editing weights.
	# The engine applies its own live skinning matrices in game.
	nodes, inverse = [], []
	for i, (name, parent, p) in enumerate(bones):
		x, y, z = xyz(p)
		origin = xyz(bones[parent][2]) if parent >= 0 else [0, 0, 0]
		local = [v-o for v, o in zip((x, y, z), origin)]
		nodes.append(dict(name=name, translation=local))
		if parent >= 0:
			nodes[parent].setdefault('children', []).append(i)
		inverse.append([1,0,0,0, 0,1,0,0, 0,0,1,0, -x,-y,-z,1])

	# Share vertices within each UV island so painted weights can cross edges.
	unique = {}
	indices = [(unique.setdefault(v, len(unique)),) for v in corners]
	attrs = dict(
		POSITION=accessor([xyz(v) for v in unique], 'VEC3', '3f', bounds=True),
		TEXCOORD_0=accessor([v[3:5] for v in unique], 'VEC2', '2f'),
		JOINTS_0=accessor([v[5:9] for v in unique], 'VEC4', '4B', 5121),
		WEIGHTS_0=accessor([v[9:13] for v in unique], 'VEC4', '4f'))
	primitive = dict(attributes=attrs, indices=accessor(indices, 'SCALAR', 'H', 5123), material=0)
	skin = dict(joints=list(range(len(nodes))), skeleton=0, inverseBindMatrices=accessor(inverse, 'MAT4', '16f'))
	nodes.append(dict(name='Scout', mesh=0, skin=0))
	image = io.BytesIO()
	atlas.save(image, format='PNG')
	texture = dict(bufferView=view(image.getvalue()), mimeType='image/png')
	pbr = dict(baseColorTexture=dict(index=0), metallicFactor=0, roughnessFactor=.8)
	doc = dict(asset=dict(version='2.0'), scene=0, scenes=[dict(nodes=[0, len(nodes)-1])],
		nodes=nodes, skins=[skin], meshes=[dict(primitives=[primitive])],
		materials=[dict(doubleSided=True, pbrMetallicRoughness=pbr)],
		images=[texture], textures=[dict(source=0)], buffers=[dict(byteLength=len(buffer))],
		bufferViews=views, accessors=accessors)
	meta = json.dumps(doc, separators=(',', ':')).encode()
	meta += b' ' * (-len(meta) % 4)
	buffer.extend(bytes(-len(buffer) % 4))
	header = struct.pack('<4sII', b'glTF', 2, 28+len(meta)+len(buffer))
	path.write_bytes(header + struct.pack('<I4s', len(meta), b'JSON') + meta
		+ struct.pack('<I4s', len(buffer), b'BIN\0') + buffer)
	print(len(unique), 'vertices,', len(corners)//3, 'triangles')


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('archive', type=Path)
	parser.add_argument('output', type=Path)
	args = parser.parse_args()
	bones = harry(args.archive.read_bytes())
	export(args.output, bones, list(mesh(bones)), paint())
