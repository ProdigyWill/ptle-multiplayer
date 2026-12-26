"""Shapes without hard edges, for what one looks at closely in The Drowned Sun : limbs and heads of its
idols, stone that was cut by masons (bevelled), carvings that stand out of their wall, turned pedestals.
"""
import contextlib
import math

import numpy as np

from temple import *


_detail = 1.0


@contextlib.contextmanager
def detail( share ):
	"""Round things made in here have that share of their sides and rows : for small ones, that there are many of."""
	global _detail
	before, _detail = _detail, share
	try: yield
	finally: _detail = before


def _fewer( count, least = 3 ): return count if _detail == 1.0 else max( min( count, least ), round( count * _detail ) )


def smooth_grid( shader, rows, closed = False, coords = None, scale = 3.0, **more ):
	"""Rows of points, all as long : smooth over their edges. closed : each row's end is its beginning."""
	rows   = [list( row ) + ([row[0]] if closed else []) for row in rows]
	wide   = len( rows[0] )
	points = [p for row in rows for p in row]
	places = coords or [(i / (wide - 1) * 4, j / scale) for j in range( len( rows ) ) for i in range( wide )]
	faces  = [t for j in range( len( rows ) - 1 ) for i in range( wide - 1 ) for k in (j * wide + i,) for t in ((k, k + 1, k + wide + 1), (k, k + wide + 1, k + wide))]
	kit.add( shader, points, places, faces, normals = _normals( points, faces ), solid = False, **more )


def _normals( points, faces ):
	"""Corners in one place share theirs, whatever their picture does there."""
	total, keys = {}, [tuple( round( v, 4 ) for v in p ) for p in points]
	p = np.asarray( points, float )
	for a, b, c in faces:
		n = np.cross( p[b] - p[a], p[c] - p[a] )
		for i in (a, b, c): total[keys[i]] = total.get( keys[i], 0.0 ) + n
	return [total.get( k, np.array( (0.0, 0.0, 1.0) ) ) for k in keys]


def _curve( t, power ):
	"""cos and sin, squarer the higher the power (2 : round)."""
	c, s = math.cos( t ), math.sin( t )
	return math.copysign( abs( c ) ** (2 / power), c ), math.copysign( abs( s ) ** (2 / power), s )


def blob( shader, middle, radii, power = 2.0, sides = 14, rows = 9, **more ):
	"""A ball, wide radii, with corners as soft as one likes : 2 a ball, 4 a cushion, 8 nearly a box."""
	(x, y, z), (rx, ry, rz) = middle, radii
	sides, rows = _fewer( sides, 6 ), _fewer( rows, 4 )
	grid = []
	for j in range( rows + 1 ):
		out, up = _curve( math.pi * (j / rows - 0.5), power )
		out = max( out, 0.0 ) if 0 < j < rows else 0.0
		grid.append( [(x + rx * out * c, y + ry * out * s, z + rz * up) for c, s in (_curve( 2 * math.pi * i / sides, power ) for i in range( sides ))] )
	smooth_grid( shader, grid, closed = True, **more )


def limb( shader, points, radii, sides = 10, steps = 4, ends = True, sawn = None, stands = False, **more ):
	"""A bent, round thing along those points, thick radii there. ends : they're round (or in something else, and not seen).
	sawn : its first end is cut off straight, and that's what one sees there. stands : he can walk on it, as round as it is."""
	points, radii = np.asarray( points, float ), np.asarray( radii, float )
	sides, steps  = _fewer( sides, 5 ), _fewer( steps, 2 )
	path, wide = [], []
	for i in range( len( points ) - 1 ):      # (Through all of them, smoothly.)
		a, b = points[max( i - 1, 0 )], points[min( i + 2, len( points ) - 1 )]
		p, q = points[i], points[i + 1]
		for k in range( steps + (i == len( points ) - 2) ):
			t = k / steps
			path.append( 0.5 * (2 * p + (q - a) * t + (2 * a - 5 * p + 4 * q - b) * t * t + (3 * p - a - 3 * q + b) * t ** 3) )
			wide.append( radii[i] + (radii[i + 1] - radii[i]) * smooth( 0, 1, t ) )
	ways   = np.gradient( np.array( path ), axis = 0 )
	ways  /= np.linalg.norm( ways, axis = 1, keepdims = True )
	across = np.cross( ways[0], (0.3, 0.2, 0.93) if abs( ways[0][2] ) < 0.8 else (0.95, 0.1, 0.2) )
	grid   = []
	def ring( at, way, r ):
		nonlocal across
		across  = across - way * (across @ way)
		across /= np.linalg.norm( across )
		other   = np.cross( way, across )
		grid.append( [tuple( at + (across * math.cos( 2 * math.pi * i / sides ) + other * math.sin( 2 * math.pi * i / sides )) * r) for i in range( sides )] )
	for b in (0.0, 0.6, 0.9) if ends and not sawn else (): ring( path[0] - ways[0] * wide[0] * math.sqrt( 1 - b * b ), ways[0], wide[0] * b )
	for at, way, r in zip( path, ways, wide ): ring( at, way, r )
	if sawn:
		round_it = [2 * math.pi * i / sides for i in range( sides )]
		kit.add( sawn, [tuple( path[0] )] + grid[0], [(0.5, 0.5)] + [(0.5 + 0.47 * math.cos( a ), 0.5 + 0.47 * math.sin( a )) for a in round_it], [(0, 1 + (i + 1) % sides, 1 + i) for i in range( sides )],
			normals = [tuple( -ways[0] )] * (sides + 1), lit = [tuple( np.asarray( p ) - ways[0] * 0.4 ) for p in [path[0]] + grid[0]], solid = False )
	for b in (0.9, 0.6, 0.0) if ends else (): ring( path[-1] + ways[-1] * wide[-1] * math.sqrt( 1 - b * b ), ways[-1], wide[-1] * b )
	smooth_grid( shader, grid, closed = True, **more )
	if stands:
		count = len( grid )
		faces = [t for j in range( count - 1 ) for i in range( sides ) for a, b in ((j * sides + i, j * sides + (i + 1) % sides),) for t in ((a, b, b + sides), (a, b + sides, a + sides))]
		last  = sides * (count - 1)
		faces += [(0, i + 1, i) for i in range( 1, sides - 1 )] + [(last, last + i, last + i + 1) for i in range( 1, sides - 1 )]
		kit.solid( [p for row in grid for p in row], faces )


def leaf( shader, foot, tip, wide, thick, broad = 0.65, rows = 9, sides = 10, **more ):
	"""A feather or a leaf that stands along X : narrow at its foot, broadest that far up, round at its tip."""
	foot, tip = np.asarray( foot, float ), np.asarray( tip, float )
	rows, sides = _fewer( rows, 4 ), _fewer( sides, 6 )
	way       = (tip - foot) / np.linalg.norm( tip - foot )
	across    = np.cross( (0, 1, 0), way )
	other     = np.cross( way, across )
	grid      = []
	for j in range( rows + 1 ):
		t = 1 - (1 - j / rows) ** 1.5
		w = wide * (0.45 + 0.55 * smooth( 0, broad, t )) * math.sqrt( max( 0.0, 1 - max( 0.0, (t - broad) / (1 - broad) ) ** 2 ) )
		grid.append( [tuple( foot + (tip - foot) * t + across * w * math.cos( 2 * math.pi * i / sides ) + other * thick * min( 1, 1.6 * w / wide ) * math.sin( 2 * math.pi * i / sides )) for i in range( sides )] )
	smooth_grid( shader, grid, closed = True, **more )


def ring( shader, middle, r, thick, sides = 16, turn = 0.0, flat = 1.0, round_as = 8, **more ):
	"""A hoop that lies flat, or stands (turn, degrees : tipped over about X). flat : how deep its other way is.
	round_as : how many sides what it's bent from has."""
	c, s = math.cos( math.radians( turn ) ), math.sin( math.radians( turn ) )
	sides, round_as = _fewer( sides, 8 ), _fewer( round_as, 5 )
	grid = []
	for j in range( round_as + 1 ):
		a    = 2 * math.pi * (j % round_as) / round_as
		row  = []
		for i in range( sides ):
			b = 2 * math.pi * i / sides
			x, y, z = (r + thick * math.cos( a )) * math.cos( b ), (r + thick * math.cos( a )) * math.sin( b ) * flat, thick * math.sin( a )
			row.append( (middle[0] + x, middle[1] + y * c - z * s, middle[2] + y * s + z * c) )
		grid.append( row )
	smooth_grid( shader, grid, closed = True, **more )


def turned_stone( shader, x, y, profile, sides = 20, scale = 4.0, **more ):
	"""As if on a potter's wheel : profile, (radius, z) from the bottom up. An edge is where a radius or a height is given twice."""
	# (Out of one stone : the joints of the picture of cut ones ran round it as dark rings, so it's only the middle of one of them, to and fro.)
	whole, done = shader == ASHLAR, 0.0
	def fro( t ): return abs( (t + 1) % 2 - 1 )
	for (r0, z0), (r1, z1) in zip( profile, profile[1:] ):
		if (r0, z0) == (r1, z1): continue
		length = math.hypot( r1 - r0, z1 - z0 )
		done  += length
		normal = ((z1 - z0) / length, (r0 - r1) / length)
		points, normals, places = [], [], []
		turns = max( 1, round( 2 * math.pi * max( r0, r1 ) / scale ) )
		for r, z, v in ((r0, z0, 0.0), (r1, z1, length / scale)):
			for i in range( sides + 1 ):
				a = 2 * math.pi * (i % sides) / sides
				points.append( (x + r * math.cos( a ), y + r * math.sin( a ), z) )
				normals.append( (normal[0] * math.cos( a ), normal[0] * math.sin( a ), normal[1]) )
				if whole: places.append( (0.08 + 0.8 * fro( i / sides * 4 ), 0.07 + 0.35 * fro( (done - length + v * scale) / scale / 0.35 )) )
				else:     places.append( (i / sides * turns, v) )
		faces = [t for i in range( sides ) for t in ((i, i + 1, i + sides + 2), (i, i + sides + 2, i + sides + 1))]
		kit.add( shader, points, places, faces, normals = normals, solid = False, **more )


def cut_stone( shader, low, high, bevel = 0.35, faces = 'tsew', scale = 11.0, solid = True, top = None, **more ):
	"""A block whose edges are cut off, where two of its faces meet : they take the light another way."""
	(x0, y0, z0), (x1, y1, z1) = low, high
	b  = min( bevel, 0.3 * min( x1 - x0, y1 - y0, z1 - z0 ) )
	b_ = lambda face: b if face in faces else 0.0
	X, Y, Z = (x0 + b_( 'w' ), x1 - b_( 'e' )), (y0 + b_( 's' ), y1 - b_( 'n' )), (z0 + b_( 'b' ), z1 - b_( 't' ))
	def quad( face, *points ): kit.quad( (top or shader) if face in 'tb' else shader, *points, scale = scale, solid = False, **more )
	if 's' in faces: quad( 's', (X[0], y0, Z[0]), (X[1], y0, Z[0]), (X[1], y0, Z[1]), (X[0], y0, Z[1]) )
	if 'n' in faces: quad( 'n', (X[1], y1, Z[0]), (X[0], y1, Z[0]), (X[0], y1, Z[1]), (X[1], y1, Z[1]) )
	if 'e' in faces: quad( 'e', (x1, Y[0], Z[0]), (x1, Y[1], Z[0]), (x1, Y[1], Z[1]), (x1, Y[0], Z[1]) )
	if 'w' in faces: quad( 'w', (x0, Y[1], Z[0]), (x0, Y[0], Z[0]), (x0, Y[0], Z[1]), (x0, Y[1], Z[1]) )
	if 't' in faces: quad( 't', (X[0], Y[0], z1), (X[1], Y[0], z1), (X[1], Y[1], z1), (X[0], Y[1], z1) )
	if 'b' in faces: quad( 'b', (X[0], Y[1], z0), (X[1], Y[1], z0), (X[1], Y[0], z0), (X[0], Y[0], z0) )
	ends = {'w' : (x0, X[0]), 'e' : (x1, X[1]), 's' : (y0, Y[0]), 'n' : (y1, Y[1]), 'b' : (z0, Z[0]), 't' : (z1, Z[1])}
	center = np.array( ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2) )
	def facing( points ):      # (Seen from outside, whichever way they were given.)
		n = np.cross( np.subtract( points[1], points[0] ), np.subtract( points[2], points[0] ) )
		return points if n @ (np.mean( points, 0 ) - center) > 0 else points[::-1]
	for i, (one, two, along) in enumerate( (('we', 'sn', Z), ('we', 'bt', Y), ('sn', 'bt', X)) ):
		for p in one:
			for q in two:
				if p not in faces or q not in faces: continue
				at = lambda first, second, k: {0 : (first, second, k), 1 : (first, k, second), 2 : (k, first, second)}[i]
				c  = [at( ends[p][0], ends[q][1], along[0] ), at( ends[p][1], ends[q][0], along[0] ), at( ends[p][1], ends[q][0], along[1] ), at( ends[p][0], ends[q][1], along[1] )]
				kit.quad( shader, *facing( c ), scale = scale, solid = False, **more )
	for p in 'we':
		for q in 'sn':
			for r in 'bt':
				if not all( f in faces for f in (p, q, r) ): continue
				c = facing( [(ends[p][0], ends[q][1], ends[r][1]), (ends[p][1], ends[q][0], ends[r][1]), (ends[p][1], ends[q][1], ends[r][0])] )
				kit.add( shader, c, [(v[0] / scale, v[2] / scale) for v in c], [(0, 1, 2)], solid = False, **more )
	if solid: kit.solid_box( low, high )


def arc_stone( shader, a0, a1, r0, r1, z0, z1, bevel = 0.35, scale = 9.0, side = 7.5 ):
	"""A block that's bent as a round wall is (whose flat sides are side degrees wide, and r0 and r1 from the middle) :
	from a0 to a1, degrees, with its upper edges and its ends' cut off."""
	def at( angle, r, z ):
		away = math.radians( angle - side * round( angle / side ) )
		return round_well( r / math.cos( away ), angle, z )
	b, cut = bevel, math.degrees( bevel / r0 )
	whole  = [(r0, z0), (r0, z1 - b), (r0 + b, z1), (r1 - b, z1), (r1, z1 - b), (r1, z0)]
	less   = [(r0 + b, z0), (r0 + b, z1 - b), (r0 + b, z1 - b), (r1 - b, z1 - b), (r1 - b, z1 - b), (r1 - b, z0)]
	bends  = [side * (k + 0.5) for k in range( math.floor( a0 / side ) - 1, math.ceil( a1 / side ) + 1 ) if a0 + cut < side * (k + 0.5) < a1 - cut]
	angles = [a0, a0 + cut, *bends, a1 - cut, a1]
	shapes = [less] + [whole] * (len( angles ) - 2) + [less]
	middle = np.array( at( (a0 + a1) / 2, (r0 + r1) / 2, (z0 + z1) / 2 ) )
	def face( points ):      # (Seen from outside, and its lowest edge first : that's how a picture stands upright on it. Where the bevels meet, two of its corners are one.)
		n = np.cross( np.subtract( points[2], points[0] ), np.subtract( points[3], points[1] ) )
		if n @ (np.mean( points, 0 ) - middle) < 0: points = points[::-1]
		turns = [points[i:] + points[:i] for i in range( 4 )]
		kit.quad( shader, *min( (p for p in turns if math.dist( p[0], p[1] ) > 1e-6), key = lambda p: p[0][2] + p[1][2] ), scale = scale, solid = False )
	for (a, one), (c, two) in zip( zip( angles, shapes ), zip( angles[1:], shapes[1:] ) ):
		for i in range( len( whole ) ):
			k = (i + 1) % len( whole )
			face( [at( a, *one[i] ), at( a, *one[k] ), at( c, *two[k] ), at( c, *two[i] )] )
	for a in (a0, a1): face( [at( a, *less[i] ) for i in (0, 5, 4, 1)] )
	for a, c in zip( [a0, *bends], [*bends, a1] ):
		p = [at( angle, r, z ) for angle in (a, c) for r, z in ((r0, z0), (r1, z0), (r1, z1), (r0, z1))]
		kit.solid( p, [t for q in ((0, 1, 2, 3), (7, 6, 5, 4), (3, 2, 6, 7), (4, 5, 1, 0), (1, 5, 6, 2), (4, 0, 3, 7)) for t in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))] )


# What stands out of the game's carved face (the right half of FACEBLOCK), as its picture has it : where, how
# wide and high (all of the picture is 1), how far (of its depth). The picture is upside down, so mask() turns it over.
MASK = ((0.50, 0.48, 0.44, 0.50, 0.42), (0.50, 0.24, 0.17, 0.13, 0.32), (0.50, 0.47, 0.09, 0.17, 0.42), (0.35, 0.60, 0.10, 0.09, -0.36), (0.65, 0.60, 0.10, 0.09, -0.36),
	(0.50, 0.82, 0.29, 0.12, 0.34), (0.33, 0.44, 0.11, 0.08, 0.16), (0.67, 0.44, 0.11, 0.08, 0.16))


def mask( middle, wide, high, deep, count = 12, border = 0.4, **more ):
	"""The stone face, carved for real : it bulges out of a wall that looks along -Y there."""
	x, y, z = middle[0], middle[1] - 0.3, middle[2]      # (Its edge isn't in the wall's own plane : they'd flicker.)
	def out( u, v ):
		total = 0.0
		for a, b, w, h, far in MASK:
			d = math.hypot( (u - a) / w, (v - b) / h )
			if d < 1: total += far * (1 - d * d) ** (0.6 if w > 0.4 else 1.0)
		return total * min( 1.0, 9 * min( u, v, 1 - u, 1 - v ) )
	rows, places = [], []
	for j in range( count + 1 ):
		v = j / count
		rows.append( [(x + (i / count - 0.5) * wide, y - deep * out( i / count, v ), z + (v - 0.5) * high) for i in range( count + 1 )] )
		places += [(0.5 + 0.5 * i / count, v) for i in range( count + 1 )]
	smooth_grid( FACEBLOCK, rows, coords = places, **more )
	if border:      # The frame it's set in.
		for a, b, c, d in ((-1, -1, 1, -1), (-1, 1, 1, 1), (-1, -1, -1, 1), (1, -1, 1, 1)):
			px, pz, qx, qz = x + a * wide / 2, z + b * high / 2, x + c * wide / 2, z + d * high / 2
			more_x, more_z = (border, border) if a != c else (border, -border)
			cut_stone( ASHLAR, (min( px, qx ) - more_x, y - deep * 0.35, min( pz, qz ) - more_z), (max( px, qx ) + more_x, y + 0.4 + deep * 0.45, max( pz, qz ) + more_z), 0.18, 'tbsew', solid = False )


def panel( shader, a, b, z0, z1, coords = (0, 0, 1, 1), border = 0.5 ):
	"""A picture on a wall, from a to b (x, y), seen with a on the left, in a frame of stone."""
	length = math.hypot( b[0] - a[0], b[1] - a[1] )
	with kit.turned( *a, 0, math.degrees( math.atan2( b[1] - a[1], b[0] - a[0] ) ) ):
		kit.quad( shader, (0, -0.25, z0), (length, -0.25, z0), (length, -0.25, z1), (0, -0.25, z1), coords = coords, solid = False )
		for x0, x1, h0, h1 in ((-border, length + border, z0 - border, z0 + border * 0.4), (-border, length + border, z1 - border * 0.4, z1 + border), (-border, border * 0.4, z0, z1), (length - border * 0.4, length + border, z0, z1)):
			cut_stone( ASHLAR, (x0, -0.7, h0), (x1, 0.1, h1), 0.2, 'tbsew', solid = False )


def chute( x, y, z, wide, long, rim, slope = 0.0, deep = 7.0 ):
	"""A shaft up into a ceiling (which has to leave it free) : a rim of stone round its mouth, and walls that go up into
	the dark. wide, long : along X and Y, half of each. rim : how wide that is along X and Y. slope : how much the ceiling rises for each unit along Y."""
	since = len( kit.batches )
	corners = ((-1, -1), (1, -1), (1, 1), (-1, 1))
	def ring( more, down ): return [(x + a * (wide + more * rim[0]), y + b * (long + more * rim[1]), z + slope * b * (long + more * rim[1]) - down) for a, b in corners]
	# (From where it leaves the ceiling, round its edge, and a little way in.)
	rings = [ring( 1.0, -0.1 ), ring( 1.0, 0.3 ), ring( 0.8, 0.5 ), ring( 0.2, 0.5 ), ring( 0.0, 0.32 ), ring( 0.0, -0.5 )]
	for j, (low, far) in enumerate( zip( rings, rings[1:] ) ):
		for i in range( 4 ):
			k = (i + 1) % 4
			kit.quad( ASHLAR, far[i], far[k], low[k], low[i], coords = (0.1, 0.1 + 0.05 * j, 0.45, 0.15 + 0.05 * j), cell = 99, solid = False, stops = 0 )
	# Up it, darker and darker : its own colors, whatever light there is.
	heights = [(-0.5, 0.30), (-2.0, 0.13), (-4.0, 0.035), (-deep, 0.0)]
	for (h0, c0), (h1, c1) in zip( heights, heights[1:] ):
		low, far = ring( 0.0, h0 ), ring( 0.0, h1 )
		for i in range( 4 ):
			k = (i + 1) % 4
			points = [low[k], low[i], far[i], far[k]]
			side   = 0.8 if i % 2 else 1.0
			kit.add( ASHLAR, points, [(0.1, 0.1 - h0 / 9), (0.5, 0.1 - h0 / 9), (0.5, 0.1 - h1 / 9), (0.1, 0.1 - h1 / 9)], [(0, 1, 2), (0, 2, 3)], solid = False, stops = 0 )
			kit.batches[-1].colors = [(c * side, c * side * 0.86, c * side * 0.68) for c in (c0, c0, c1, c1)]
	kit.quad( WHITE, *(ring( 0.0, -deep )[i] for i in (3, 2, 1, 0)), glow = (0, 0, 0), cell = 99, solid = False, stops = 0 )


def sill( x0, x1, y, z ):
	"""Where one floor ends and another begins, across the way (along Y) : a long stone."""
	cut_stone( ASHLAR, (x0, y - 1.0, z - 0.4), (x1, y + 1.0, z + 0.16), 0.12, 'tsn', solid = False )


def door_frame( half, y, z, high, wide = 2.0, back = 63.0 ):
	"""Round a doorway in a wall that looks along -Y : two posts on feet, and a lintel longer than the way is wide. y : its front."""
	for side in (-1, 1):
		x0, x1 = sorted( (side * (half - 0.25), side * (half + wide)) )      # (A little into the way : its side isn't in the wall's plane.)
		cut_stone( ASHLAR, (x0, y, z), (x1, back, z + high), 0.3, 'sew', 11 )
		cut_stone( ASHLAR, (x0 - 0.3, y - 0.4, z), (x1 + 0.3, back, z + 2.2), 0.25, 'tsew', 11, solid = False )
	cut_stone( ASHLAR, (-half - wide - 0.7, y - 0.6, z + high - 0.25), (half + wide + 0.7, back, z + high + 2.8), 0.35, 'tbsew', 11 )


def frieze( a, b, z0, z1, row = 3 ):
	"""A band of carving along a wall, from a to b (x, y), seen with a on the left : one row of the game's, whole pictures of it."""
	length = math.hypot( b[0] - a[0], b[1] - a[1] )
	kit.quad( GLYPHS_WARM, (*a, z0), (*b, z0), (*b, z1), (*a, z1), coords = (0, (0.005, 0.25, 0.505, 0.755)[row], max( 1, round( length / (z1 - z0) / 4 ) ), (0.24, 0.495, 0.745, 0.995)[row]), solid = False )
