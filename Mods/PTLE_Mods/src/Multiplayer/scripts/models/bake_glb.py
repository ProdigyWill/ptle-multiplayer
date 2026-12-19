"""Convert one trusted GLB already fitted to the Scout reference rig to SKN1."""

import argparse
import io
import json
import math
import struct
from pathlib import Path

from PIL import Image

from scout import bake, harry


def require(condition, message):
	if not condition:
		raise ValueError(message)


def read_glb(data, bones):
	magic, version, total, length, kind = struct.unpack_from('<4sIII4s', data)
	require((magic, version, total, kind) == (b'glTF', 2, len(data), b'JSON'), 'Expected GLB 2')
	doc = json.loads(data[20:20+length])
	size, kind = struct.unpack_from('<I4s', data, 20+length)
	buffer = data[28+length:]
	require(kind == b'BIN\0' and size == len(buffer) and len(doc['buffers']) == 1, 'Use one embedded buffer')

	def view(index):
		v = doc['bufferViews'][index]
		start, n = v.get('byteOffset', 0), v['byteLength']
		require(v['buffer'] == 0 and 0 <= start <= start+n <= size, 'Bad buffer range')
		return buffer[start:start+n]

	def values(index, shape, allowed):
		a = doc['accessors'][index]
		code = a['componentType']
		require(a['type'] == shape and code in allowed and 'sparse' not in a, 'Unsupported attribute format')
		fmt = {5121:'B', 5123:'H', 5125:'I', 5126:'f'}[code]
		width = {'SCALAR':1, 'VEC2':2, 'VEC3':3, 'VEC4':4}[shape]
		record = struct.Struct('<'+str(width)+fmt)
		block = view(a['bufferView'])
		stride = doc['bufferViews'][a['bufferView']].get('byteStride', record.size)
		offset = a.get('byteOffset', 0)
		n = a['count']
		require(0 < n <= 30000 and offset >= 0 and stride >= record.size, 'Bad accessor range')
		require(offset+(n-1)*stride+record.size <= len(block), 'Truncated accessor')
		result = [record.unpack_from(block, offset+i*stride) for i in range(n)]
		if a.get('normalized'):
			require(code in (5121,5123) and shape in ('VEC2','VEC4'), 'Bad normalized attribute')
			scale = 255 if code == 5121 else 65535
			result = [tuple(x/scale for x in row) for row in result]
		return result

	node, = [v for v in doc['nodes'] if 'mesh' in v]
	primitive, = doc['meshes'][node['mesh']]['primitives']
	require(primitive.get('mode', 4) == 4 and 'targets' not in primitive, 'Export triangles without morphs')
	attrs = primitive['attributes']
	require('WEIGHTS_1' not in attrs and 'JOINTS_1' not in attrs, 'Limit to four weights')
	names = [b[0] for b in bones]
	joints = [names.index(doc['nodes'][j]['name']) for j in doc['skins'][node['skin']]['joints']]
	pos = values(attrs['POSITION'], 'VEC3', [5126])
	uv = values(attrs['TEXCOORD_0'], 'VEC2', [5126])
	ids = values(attrs['JOINTS_0'], 'VEC4', [5121,5123])
	weights = values(attrs['WEIGHTS_0'], 'VEC4', [5126,5121,5123])
	require(len(pos) == len(uv) == len(ids) == len(weights), 'Inconsistent vertex counts')
	indices = values(primitive['indices'], 'SCALAR', [5121,5123,5125])
	require(len(indices) % 3 == 0, 'Incomplete triangles')
	corners = []
	for i, in indices:
		x, y, z = pos[i]
		require(all(abs(q) <= 12 for q in pos[i]) and all(0 <= q <= 1 for q in uv[i]), 'Check scale and UVs')
		w = weights[i]
		require(all(0 <= q <= 1 for q in w) and math.isclose(sum(w), 1, abs_tol=.0001), 'Bad weights')
		corners.append((x, -z, y, *uv[i], *(joints[j] for j in ids[i]), *w))

	mat = doc['materials'][primitive['material']]['pbrMetallicRoughness']
	texture = mat['baseColorTexture']
	require(texture.get('texCoord', 0) == 0 and not texture.get('extensions'), 'Use untransformed UV0')
	image = doc['images'][doc['textures'][texture['index']]['source']]
	require(image['mimeType'] == 'image/png', 'Embed one PNG')
	atlas = Image.open(io.BytesIO(view(image['bufferView'])), formats=['PNG'])
	require(atlas.size == (512,512), 'Use a 512 x 512 atlas')
	return corners, atlas.convert('RGB')


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('archive', type=Path)
	parser.add_argument('model', type=Path)
	parser.add_argument('output', type=Path)
	args = parser.parse_args()
	bones = harry(args.archive.read_bytes())
	bake(args.output, *read_glb(args.model.read_bytes(), bones))
