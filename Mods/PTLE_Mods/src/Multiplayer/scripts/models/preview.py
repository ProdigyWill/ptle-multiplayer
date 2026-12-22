"""Build a local OBJ fitting bench from the retail PC character archive."""

import argparse
import json
import re
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent


def harry(data):
	# Other outfits have the same bone count. Match the whole character header.
	header = b'Harry\0' + struct.pack('<I', 76)
	if data.count(header) != 1:
		raise ValueError('Expected one retail PC Harry skeleton')
	offset = data.index(header) + len(header)
	bones = []
	for index in range(76):
		parent, children = struct.unpack_from('<iI', data, offset)
		valid_parent = parent == -1 if index == 0 else 0 <= parent < index
		if not valid_parent or children > 75:
			raise ValueError(f'Bad hierarchy at bone {index}')
		offset += 8 + 4 * children
		position = struct.unpack_from('<3f', data, offset)
		# Skip translation, quaternion, flag and two matrices.
		offset += 28 + 1 + 128
		end = data.index(0, offset)
		name = data[offset:end].decode('ascii')
		bones.append([name, parent, position])
		offset = end + 1

	listing = HERE.parents[5] / 'Memory Research/PC/Skeletons/Harry.txt'
	names = re.findall(r'- \d+ : (.+)', listing.read_text())
	if [bone[0] for bone in bones] != names:
		raise ValueError('Skeleton differs from the CheatLab listing')
	return bones


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('archive', type=Path)
	parser.add_argument('output', type=Path)
	args = parser.parse_args()
	bones = harry(args.archive.read_bytes())
	page = (HERE / 'preview.html').read_text(encoding='utf8')
	page = page.replace('/*BONES*/', json.dumps(bones, allow_nan=False))
	page = page.replace('/*SAMPLE*/', json.dumps((HERE / 'Scout.obj').read_text()))
	args.output.write_text(page, encoding='utf8')
	print(f'{len(bones)} bones verified. Open {args.output}')
