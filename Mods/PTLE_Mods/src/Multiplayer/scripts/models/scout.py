"""Bake Scout's painted panels and flexible joints for the Debug renderer."""

import argparse
import math
import struct
from pathlib import Path

from PIL import Image, ImageDraw

from preview import HERE, harry


def paint():
	atlas = Image.new('RGB', (512, 512))
	ink, teal, gold, ivory = '#112337', '#12bbaf', '#ffac22', '#fff3cc'
	for tile, color in enumerate([gold, ink, teal, ivory, '#96ffef', ink, gold, ivory, teal, ink]):
		panel = Image.new('RGB', (128, 128), color)
		d = ImageDraw.Draw(panel)
		if tile == 5:
			# Woven undersuit and bright cuffs. The centre bands cross the joint.
			for y in range(0, 128, 12):
				d.line((0, y, 127, y), '#385366', 2)
			for y in [7, 18, 108, 119]:
				d.line((0, y, 127, y), teal, 6)
			for y in [50, 62, 74]:
				d.line((0, y, 127, y), gold, 4)
		elif tile == 6:
			# A racing stripe and a compass on the back of the helmet.
			d.rectangle((0, 43, 127, 83), ink)
			d.rectangle((0, 52, 127, 74), teal)
			d.ellipse((36, 20, 92, 106), ink, ivory, 4)
			d.polygon([(64, 29), (72, 58), (84, 64), (72, 69), (64, 96),
				(56, 69), (44, 64), (56, 58)], ivory)
			d.ellipse((59, 56, 69, 72), gold)
		elif tile == 7:
			d.rounded_rectangle((12, 7, 116, 120), 15, ink, teal, 5)
			for y in [27, 44, 61]:
				d.rounded_rectangle((28, y, 100, y + 8), 3, '#576f82')
			for x in [34, 54, 74]:
				d.rectangle((x, 87, x + 12, 99), gold)
		elif tile == 9:
			for y in range(0, 128, 14):
				d.line((0, y, 127, y), '#204459', 2)
			d.line((6, 11, 121, 11), teal, 3)
		elif tile != 4:
			d.rounded_rectangle((5, 5, 122, 122), 12, outline=ink, width=3)
			d.line((14, 12, 114, 12), '#ffe299' if tile == 0 else '#91d9d8', 3)
			for x in (16, 112):
				for y in (19, 108):
					d.ellipse((x-4, y-4, x+4, y+4), ink)
					d.point((x, y), ivory)
			if tile in (2, 8):
				for y in (31, 64):
					d.line((28, y, 64, y+19, 100, y), ivory, 11)
			elif tile == 0:
				for x in range(24, 105, 20):
					d.line((x, 92, x+12, 66), ink, 8)
		atlas.paste(panel, ((tile % 4)*128, (tile // 4)*128))
	return atlas


def vertex(p, tile, u, v, bone, other=0, weight=0):
	# Sample inside the tile so bilinear filtering never reaches its neighbour.
	uv = ((tile % 4 * 128 + 2 + 124*u)/512, (tile // 4 * 128 + 2 + 124*v)/512)
	return (*p, *uv, bone, other, 0, 0, 1-weight, weight, 0, 0)


def shell(bones):
	colors = ['FFAA33', '24374A', '29C6AE', 'F0EAD4', '9EFFF0']
	names = [b[0] for b in bones]
	points = []
	part = -1
	for line in (HERE / 'Scout.obj').read_text().splitlines():
		op, args = line.split(' ', 1)
		if op == 'g':
			part += 1
			bone = names.index(args)
		elif op == 'usemtl':
			base = colors.index(args)
		elif op == 'v':
			points.append(tuple(map(float, args.split())))
		elif op == 'f':
			# Replace the old upper/lower limbs with one continuous tube per limb.
			if part in (12, 14, 16, 17, 18, 23, 25, 27, 28, 29):
				continue
			face = [points[int(i)-1] for i in args.split()]
			lo = list(map(min, zip(*face)))
			hi = list(map(max, zip(*face)))
			width = [b-a for a, b in zip(lo, hi)]
			axis = min(range(3), key=width.__getitem__)
			x, y = [(1, 2), (0, 2), (0, 1)][axis]
			tile = base
			if axis == 1 and width[0] > .7 and width[2] > .5:
				tile = {0: 6, 1: 9, 5: 7}.get(part, base)
			# Tiny bevels and trim need a quiet material to avoid shimmering.
			if min(width[x], width[y]) < .28 or width[axis] > .001:
				corners = [vertex(p, base, .5, .36, bone) for p in face]
			else:
				corners = [vertex(p, tile, (p[x]-lo[x])/width[x], (hi[y]-p[y])/width[y], bone)
					for p in face]
			for j in range(2, len(face)):
				yield from (corners[0], corners[j-1], corners[j])


def limb(bones, start, arm):
	# The joint sits halfway along the strip. Several adjacent rings share both bones.
	rings = []
	for k in range(21):
		t = k/10
		i = start if k < 10 else start + 1
		f = t if k < 10 else t-1
		a, b = bones[i][2], bones[i+1][2]
		center = [x+(y-x)*f for x, y in zip(a, b)]
		radius = (.224 if arm else .258) + .054 * math.sin(math.pi*t)**2
		w = min(1, max(0, (t-.67)/.66))
		w = w*w*(3-2*w)
		ring = []
		for j in range(17):
			angle = j * math.pi/8
			x, y = radius*math.cos(angle), radius*math.sin(angle)
			offset = (0, x, y if start == 22 else -y) if arm else (x, -y, 0)
			p = tuple(c+d for c, d in zip(center, offset))
			ring.append(vertex(p, 5, j/16, t/2, start, start+1, w))
		rings.append(ring)
	for a, b in zip(rings, rings[1:]):
		for j in range(16):
			yield from (a[j], a[j+1], b[j], a[j+1], b[j+1], b[j])


def mesh(bones):
	yield from shell(bones)
	for start in (22, 56, 4, 9):
		yield from limb(bones, start, start in (22, 56))


def bake(path, corners, atlas):
	data = bytearray(struct.pack('<4sI', b'SKN1', len(corners)))
	for corner in corners:
		data.extend(struct.pack('<5f4B4f', *corner))
	data.extend(atlas.convert('RGBA').tobytes('raw', 'BGRA'))
	path.write_bytes(data)
	print(len(corners)//3, 'triangles,', sum(0 < c[10] < 1 for c in corners), 'blended corners')


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('archive', type=Path)
	parser.add_argument('output', type=Path)
	args = parser.parse_args()
	bones = harry(args.archive.read_bytes())
	atlas = paint()
	atlas.save(args.output.with_suffix('.png'))
	bake(args.output, list(mesh(bones)), atlas)
