"""The Drowned Sun's own pieces that are used more than once : slabs, targets, relics, webs, rocks."""
import math
import random

import numpy as np

from temple import *


SHEEN = np.array( (-0.35, -0.72, 0.60) )            # Where the light on a relic comes from : its own, wherever it is.
TURQUOISE, RUBY = (0.10, 0.85, 0.80), (0.95, 0.12, 0.08)


# Polished metal is dark next to bright : brown in its folds, deep yellow, and nearly white where it shines.
# How much light, and its color. (WHITE shows a color twice as bright.)
GILT = ((0.0, (0.15, 0.065, 0.005)), (0.35, (0.36, 0.19, 0.01)), (0.70, (0.50, 0.35, 0.04)), (0.88, (0.52, 0.43, 0.13)), (1.0, (0.54, 0.51, 0.36)))


def gild( since, bright = 1.0 ):
	"""What was made since then is polished gold : the more a face looks at the light, the brighter, both ways.
	(No picture of the game's shines like that : what's plain GOLD loses its own, GOLDTRIM keeps its glyphs.)"""
	for b in kit.batches[since:]:
		if b.shader == GOLD: b.shader = WHITE
		points, triangles, places, colors = [], [], [], []
		for t in b.triangles:
			p = b.points[t]
			n = np.cross( p[1] - p[0], p[2] - p[0] )
			long = np.linalg.norm( n )
			if long < 1e-9: continue
			n    = kit.frame[:3, :3].T @ (n / long)
			lit  = abs( float( n @ SHEEN ) )
			for corner in t:
				# (A little of the smooth light too, or it's all facets.)
				m     = b.normals[corner]
				share = min( 1.0, 0.85 * lit + 0.45 * abs( float( m @ SHEEN ) ) ** 8 )
				colors.append( np.array( [np.interp( share, [at for at, _ in GILT], [color[i] for _, color in GILT] ) for i in range( 3 )] ) * bright )
				points.append( b.points[corner] )
				places.append( b.coords[corner] )
			triangles.append( (len( points ) - 3, len( points ) - 2, len( points ) - 1) )
		b.points, b.coords, b.triangles = np.array( points ), np.array( places ), np.array( triangles )
		b.normals, b.lit = np.tile( (0.0, 0.0, 1.0), (len( points ), 1) ), b.points
		b.glow, b.colors, b.stops = (1, 1, 1), colors, 0


def gem( x, y, z, r, color, face ):
	"""A cut stone, in a wall that looks along Y (face : -1 or 1)."""
	points = [(x, y + face * r * 0.75, z)] + [(x + r * math.cos( math.pi / 3 * i ), y, z + r * math.sin( math.pi / 3 * i )) for i in range( 6 )]
	for i in range( 6 ):
		light = (0.45, 0.75, 1.15, 1.35, 0.9, 0.55)[i]
		t = (0, 2 + i if i < 5 else 1, 1 + i)
		kit.add( WHITE, [points[k] for k in t], [(0, 0)] * 3, [(0, 1, 2)], glow = tuple( min( 1.0, c * light ) for c in color ), both = True, solid = False, stops = 0 )


def lathe( shader, profile, sides = 24, scale = 4.0 ):
	"""A shape turned round Y : profile, (radius, y) from its middle out."""
	points, places, triangles = [], [], []
	for j, (r, y) in enumerate( profile ):
		for i in range( sides + 1 ):
			a = 2 * math.pi * (i % sides) / sides
			points.append( (r * math.cos( a ), y, r * math.sin( a )) )
			places.append( (i / sides * 6, j * 0.35) )
	for j in range( len( profile ) - 1 ):
		for i in range( sides ):
			k = j * (sides + 1) + i
			triangles += [(k, k + 1, k + sides + 2), (k, k + sides + 2, k + sides + 1)]
	kit.add( shader, points, places, triangles, solid = False, both = True )


def relic( r ):
	"""The golden sun : a face in a ring of glyphs, stones set in its rim, and sixteen rays, straight ones and
	ones that bend like flames. r : its disc's radius."""
	since = len( kit.batches )
	for face in (-1, 1):
		# The bowl of it, and the rings one sees round the face.
		lathe( GOLD, [(0.0, 0.16 * r * face), (0.52 * r, 0.16 * r * face), (0.56 * r, 0.24 * r * face), (0.63 * r, 0.24 * r * face), (0.66 * r, 0.14 * r * face), (0.84 * r, 0.12 * r * face), (0.88 * r, 0.22 * r * face), (0.97 * r, 0.20 * r * face), (1.0 * r, 0.0)] )
	for i in range( 16 ):
		a      = 2 * math.pi * i / 16
		bends  = i % 2 == 1
		long   = (1.62 if bends else 1.95) * r if i % 4 else 2.15 * r
		spine, left, right = [], [], []
		for j in range( 6 ):
			t    = j / 5
			out  = 0.94 * r + (long - 0.94 * r) * t
			sway = 0.13 * r * math.sin( t * 2 * math.pi ) * (1 - t * 0.4) if bends else 0.0
			wide = 0.17 * r * (1 - t) ** (0.7 if bends else 1.0) + 0.003
			def at( side ): return (out * math.cos( a ) - (sway + side) * math.sin( a ), out * math.sin( a ) + (sway + side) * math.cos( a ))
			spine.append( at( 0 ) ); left.append( at( wide ) ); right.append( at( -wide ) )
		for face in (-1, 1):
			points = [(x, 0.0, z) for x, z in left] + [(x, 0.13 * r * face * (1 - j / 5.5), z) for j, (x, z) in enumerate( spine )] + [(x, 0.0, z) for x, z in right]
			t = [q for k in range( 5 ) for m in (0, 6) for q in ((m + k, m + k + 1, m + k + 7), (m + k, m + k + 7, m + k + 6))]
			kit.add( GOLD, points, [(j % 6 / 5, j // 6 * 0.3) for j in range( 18 )], t, solid = False, both = True )
	gild( since )
	for face in (-1, 1):
		# Its face, a little domed : the picture of the sun stone, warm in the middle.
		points, places, colors, triangles = [(0, 0.27 * r * face, 0)], [(0.5, 0.5)], [(1.0, 0.95, 0.75)], []
		for ring, (d, y) in enumerate( ((0.30, 0.25), (0.53, 0.17)) ):
			for i in range( 24 ):
				a = 2 * math.pi * i / 24
				points.append( (d * r * math.cos( a ), y * r * face, d * r * math.sin( a )) )
				places.append( (0.5 + 0.5 * d / 0.53 * math.cos( a ), 0.5 - 0.5 * d / 0.53 * math.sin( a )) )
				colors.append( (1.0, 0.86, 0.5) if ring == 0 else (0.8, 0.55, 0.22) )
		for i in range( 24 ):
			k = (i + 1) % 24
			triangles += [(0, 1 + i, 1 + k), (1 + i, 25 + i, 25 + k), (1 + i, 25 + k, 1 + k)]
		kit.add( SUNSTONE, points, places, triangles, glow = (1, 1, 1), both = True, solid = False, stops = 0 )
		kit.batches[-1].colors = colors
		for i in range( 8 ):
			a = 2 * math.pi * (i + 0.5) / 8
			gem( 0.75 * r * math.cos( a ), 0.13 * r * face, 0.75 * r * math.sin( a ), 0.085 * r, TURQUOISE if i % 2 else RUBY, face )
	w = 2.9 * r   # (One card only : another across it would cut its face in two.)
	kit.card( GLOW, ((-w, 0, -w), (w, 0, -w), (w, 0, w), (-w, 0, w)), glow = (0.52, 0.25, 0.06), stops = 0, alpha = 60 )


def figure():
	"""The treasure one finds five of : somebody sitting, his hands on his knees, with a crown of feathers."""
	since = len( kit.batches )
	def box( low, high ): kit.box( GOLD, low, high, scale = 3, faces = 'tbnsew', solid = False )
	kit.box( GOLDTRIM, (-1.25, -0.85, 0.35), (1.25, 0.85, 0.85), scale = 3, faces = 'tbnsew', solid = False )      # What he sits on.
	box( (-1.05, -0.95, 0.75), (1.05, 0.35, 1.25) )                        # Legs.
	kit.tube( GOLD, 0, 0.0, 1.2, 2.45, 0.62, 0.86, sides = 10, scale = 3, solid = False )
	for side in (-1, 1):
		kit.tube( GOLD, side * 1.0, -0.05, 1.45, 2.4, 0.26, 0.34, sides = 6, scale = 2, solid = False )
		box( (side * 0.95 - 0.24, -0.9, 1.2), (side * 0.95 + 0.24, 0.1, 1.55) )
		kit.tube( GOLD, side * 1.02, -0.05, 2.75, 3.25, 0.12, 0.34, sides = 8, scale = 2, solid = False )      # Ear rings.
	kit.tube( GOLD, 0, 0.0, 2.45, 2.62, 1.0, 0.8, sides = 12, scale = 3, solid = False )                       # A collar.
	kit.ball( GOLD, 0, -0.05, 3.25, 0.84, sides = 12, rows = 8, scale = 3, solid = False )
	box( (-0.16, -1.05, 3.0), (0.16, -0.7, 3.4) )                          # His nose.
	kit.tube( GOLD, 0, 0.0, 3.72, 4.05, 0.86, 0.98, sides = 12, scale = 3, solid = False )
	for i in range( 7 ):
		a = math.radians( -66 + 22 * i )
		c, s = math.sin( a ), math.cos( a )
		long = 1.55 - 0.25 * abs( i - 3 ) / 3
		for face in (-1, 1):
			p = [(c * 0.7 - s * 0.2, 0.1, 3.85 + s * 0.35 + c * 0.2), (c * 0.7 + s * 0.2, 0.1, 3.85 + s * 0.35 - c * 0.2), (c * (0.7 + long) + s * 0.24, 0.1, 3.85 + s * (0.35 + long) - c * 0.24), (c * (0.9 + long), 0.1, 3.85 + s * (0.55 + long)), (c * (0.7 + long) - s * 0.24, 0.1, 3.85 + s * (0.35 + long) + c * 0.24), (c * (0.7 + long * 0.5), 0.1 + 0.2 * face, 3.85 + s * (0.35 + long * 0.5))]
			kit.add( GOLD, p, [(0, 1), (0.3, 1), (0.3, 0.2), (0.15, 0), (0, 0.2), (0.15, 0.5)], [(5, k, (k + 1) % 5) for k in range( 5 )], both = True, solid = False )
	gild( since )
	for side in (-1, 1): gem( side * 0.33, -0.76, 3.42, 0.17, TURQUOISE, -1 )
	gem( 0, -0.92, 2.1, 0.24, RUBY, -1 )
	gem( 0, -0.96, 3.9, 0.2, TURQUOISE, -1 )


def disc_target( lit ):
	"""What a stone from the sling is for : a disc of gold on the wall, that looks along -Y."""
	since = len( kit.batches )
	lathe( GOLD, [(0.0, -0.7), (2.6, -0.7), (2.9, -1.1), (3.4, -1.1), (3.7, -0.7), (4.1, 0.0)], sides = 20 )
	for i in range( 12 ):
		a = 2 * math.pi * i / 12
		c, s = math.cos( a ), math.sin( a )
		kit.add( GOLD, [(c * 3.9 - s * 0.7, 0, s * 3.9 + c * 0.7), (c * 3.9 + s * 0.7, 0, s * 3.9 - c * 0.7), (c * 5.2, 0, s * 5.2), (c * 4.2, -0.5, s * 4.2)], [(0, 1), (1, 1), (0.5, 0), (0.5, 0.5)], [(0, 3, 2), (3, 1, 2), (0, 1, 3)], both = True, solid = False )
	gild( since, 1.0 if lit else 0.6 )
	points = [(0, -1.0, 0)] + [(2.6 * math.cos( math.pi * i / 10 ), -0.75, 2.6 * math.sin( math.pi * i / 10 )) for i in range( 20 )]
	places = [(0.5, 0.5)] + [(0.5 + 0.5 * math.cos( math.pi * i / 10 ), 0.5 - 0.5 * math.sin( math.pi * i / 10 )) for i in range( 20 )]
	kit.add( SUNSTONE, points, places, [(0, 1 + i, 1 + (i + 1) % 20) for i in range( 20 )], glow = (1.0, 0.75, 0.35) if lit else (0.62, 0.5, 0.36), both = True, solid = False, stops = 0 )
	if lit: kit.card( GLOW, ((-9, -1.6, -9), (9, -1.6, -9), (9, -1.6, 9), (-9, -1.6, 9)), glow = (0.52, 0.25, 0.06), stops = 0, alpha = 70 )
	kit.solid_box( (-4.2, -1.1, -4.4), (4.2, 0.6, 4.4) )


def heap( wide, deep, high, seed, size = 4.2 ):
	"""Rocks that came down : enough of them to shut a passage. Middle of its foot at 0, 0, 0."""
	wild = random.Random( seed )
	across, up = max( 2, round( wide / size ) ), max( 2, round( high / size ) )
	for j in range( up ):
		for i in range( across ):
			x, z = (-0.5 + (i + 0.5 + 0.25 * (j % 2 * 2 - 1)) / across) * wide * 0.94, (j + 0.45) * high / up
			r = size * wild.uniform( 0.62, 0.8 )
			kit.ball( wild.choice( (GREYROCK, CAVEROCK, GREYROCK, ROCK) ), max( -wide / 2 + r * 0.7, min( wide / 2 - r * 0.7, x ) ), wild.uniform( -0.18, 0.18 ) * deep, z, r, sides = 7, rows = 5, lumps = 0.35, scale = 8, seed = wild.randrange( 99 ), solid = False )
	kit.solid_box( (-wide / 2, -deep * 0.38, 0), (wide / 2, deep * 0.38, high) )


def shared_models():
	with kit.model( [(0, -266, 6, 0), (-120, 120, LOWER - 14, 0), (*round_well( 55, 60 )[:2], LOWER, 0)] ) as number:
		kit.box( BLOCK3, (-5.5, -4.6, -2.6), (5.5, 4.6, 0), top = SCORPION, faces = 'tbnsew', scale = 9.2 )
		kit.box( GOLDTRIM, (-5.8, -4.9, -1.9), (5.8, 4.9, -0.9), faces = 'nsewtb', scale = 4, solid = False )
	own( 'slab', number )
	with kit.model( [(*round_well( 55, a )[:2], z, a - 90) for a, z in ((118, -142), (278, -86), (190, -48), (20, -16), (130, 25))] ) as number:
		kit.box( BLOCK3, (-6.2, -7, -3), (6.2, 8, 0), top = SUNBLOCK, faces = 'tbnsew', scale = 12.4 )
		kit.box( GOLDTRIM, (-6.5, -7.3, -2.2), (6.5, 8, -1.0), faces = 'nsewtb', scale = 4, solid = False )
	own( 'step', number )
	with kit.model( [(110, 0, UPPER + 24, 90)] ) as number:
		kit.box( EDGE2, (-0.8, -0.5, -16), (0.8, 0.5, 0), faces = 'nsew', scale = 4 )
		blade = [(-6.5, 0, -17), (-3.4, 0, -21.6), (0, 0, -23.2), (3.4, 0, -21.6), (6.5, 0, -17), (0, 0, -14.6)]
		for face in (-1, 1):
			p = [(x, 0.45 * face if z > -17.5 else 0.05 * face, z) for x, _, z in blade]
			t = [(5, 0, 1), (5, 1, 2), (5, 2, 3), (5, 3, 4)]
			kit.add( GOLD, p, [(x / 8 + 1, -z / 8) for x, _, z in p], t if face < 0 else [(a, c, b) for a, b, c in t], tint = (1.1, 1.05, 1.0) )
	own( 'blade', number )
	with kit.model( [(110, 0, LOWER + 20, 90), (110, 0, LOWER + 6, 90)] ) as number:
		kit.box( BLOCK3, (-10.6, -5.5, -4.5), (10.6, 5.5, 6), sides = TOONGLYPHS, faces = 'bnsew', scale = 10 )
	own( 'press', number )
	with kit.model( [(0, far, 0, 0) for far in (GATE - 43, GATE)] + [(-115, 78.6, LOWER - 46, 0)] ) as number:
		kit.box( SUNBLOCK, (-9.2, -1.2, 0), (9.2, 1.2, 17.2), scale = 9.2, fit = True )
	own( 'gate', number )
	for name, lit in (('target', False), ('target_hit', True)):
		with kit.model( [(27, GATE - 47, 6, 0)] ) as number: disc_target( lit )
		own( name, number )
	with kit.model( [(17, -248, 0, 0), (0, 191, LOWER + 2, 0)] ) as number: figure()
	own( 'idol', number )
	with kit.model( [(0, 0, DEEP + 12, 0)] ) as number: relic( 1.75 )
	own( 'sun', number )
	with kit.model( [(0, 0, DEEP + 12, 0)] ) as number: relic( 4.0 )
	own( 'great_sun', number )
	with kit.model( [(-170, 120, LOWER - 10, 0)] ) as number:      # One of the two suns that open the wheel's door.
		since = len( kit.batches )
		lathe( GOLD, [(0.55, -0.2), (0.7, -0.32), (1.0, -0.32), (1.15, 0.0), (1.0, 0.32), (0.7, 0.32), (0.55, 0.2), (0.55, -0.2)], sides = 16 )
		for i in range( 8 ):
			a = 2 * math.pi * i / 8
			c, s = math.cos( a ), math.sin( a )
			for face in (-1, 1): kit.add( GOLD, [(c * 1.05 - s * 0.32, 0, s * 1.05 + c * 0.32), (c * 1.05 + s * 0.32, 0, s * 1.05 - c * 0.32), (c * 1.9, 0, s * 1.9), (c * 1.25, 0.25 * face, s * 1.25)], [(0, 1), (1, 1), (0.5, 0), (0.5, 0.5)], [(0, 3, 2), (3, 1, 2), (0, 1, 3)], both = True, solid = False )
		gild( since )
		for face in (-1, 1): gem( 0, 0.05 * face, 0, 0.55, RUBY, face )
		kit.card( GLOW, ((-3.4, 0, -3.4), (3.4, 0, -3.4), (3.4, 0, 3.4), (-3.4, 0, 3.4)), glow = (0.52, 0.25, 0.06), stops = 0, alpha = 45 )
	own( 'key', number )

	# Fires that take.
	with kit.model( [(0, 0, 0, 0)] ) as number:
		flames( 0, 0, 0.4, 4.2, 1.4 )
		kit.disc( LAVA, 0, 0, 0.15, 3.1, 10, solid = False, glow = (1.0, 0.7, 0.4), stops = 0, scale = 8 )
		kit.card( GLOW, ((-9, -3.0, -5), (9, -3.0, -5), (9, -3.0, 12), (-9, -3.0, 12)), glow = (0.52, 0.25, 0.06), stops = 0, alpha = 75 )
	own( 'eye', number )
	with kit.model( [(0, 0, 0, 0)] ) as number:
		flames( 0, 0, 0, 3.0 )
		kit.card( GLOW, ((-6, 0, -4), (6, 0, -4), (6, 0, 9), (-6, 0, 9)), glow = (0.52, 0.25, 0.06), stops = 0, alpha = 60 )
	own( 'bigfire', number )

	# Webs : over a cold fire, and across a passage.
	with kit.model( [(23, GATE - 22, 10, 0)] ) as number:
		for i in range( 6 ):
			a = math.pi * i / 6
			c, s = math.cos( a ) * 3.4, math.sin( a ) * 3.4
			kit.card( WEB, ((-c, -s, 0.2), (c, s, 0.2), (c * 0.55, s * 0.55, 8.0), (-c * 0.55, -s * 0.55, 8.0)), tint = (1.7, 1.7, 1.75), stops = 0 )
		kit.solid_box( (-2.8, -2.8, 0), (2.8, 2.8, 7.6) )
	own( 'cocoon', number )
	with kit.model( [(GALLERY, -226, DEEP, 0)] ) as number:
		for y, turn in ((-0.5, 0), (0.0, 1), (0.6, 2)):
			for x0, x1 in ((-11, 0), (0, 11)):
				for z0, z1 in ((0, 10), (10, 20)):
					# (Its threads run together in the middle of the picture's foot : one from every corner, and one over all of it.)
					u = (0, 0, 1, 1) if z0 == 0 else (0, 1, 1, 0)
					if turn != 1: kit.card( WEB, ((x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)), u, tint = (1.6, 1.6, 1.65), stops = 0 )
			if turn == 1: kit.card( WEB, ((-11, y, 0), (11, y, 0), (11, y, 20), (-11, y, 20)), (0, 0, 1, 1), tint = (1.9, 1.9, 1.95), stops = 0 )
		kit.solid_box( (-11, -0.7, 0), (11, 0.7, 20) )
	own( 'web', number )

	# What falls, and what's in the way until it's blown up or broken.
	with kit.model( [(0, -98, 0, 0)] ) as number:
		kit.ball( GREYROCK, 0, 0, 0, 1.7, sides = 8, rows = 6, lumps = 0.3, scale = 5 )
	own( 'stone', number )
	with kit.model( [(GALLERY, -190, DEEP, 0)] ) as number: heap( 22, 9, 20, 3, 5.0 )
	own( 'rubble', number )
	with kit.model( [(*round_well( 55, 287 )[:2], UPPER, 197)] ) as number:
		with kit.turned( 0, 0, 0, 90 ): heap( 15, 8, 13, 5, 4.0 )
	own( 'rocks', number )
	with kit.model( [(-60, 172, LOWER - 6, 90)] ) as number:      # Seen from +X.
		for j in range( 3 ):
			for i in range( 3 ):
				y, z = -6 + 4.1 * i + (j % 2) * 0.6 - 0.3, -6.6 + 4.4 * j
				kit.box( MOSS2, (-1.2 - 0.25 * ((i + j) % 2), max( -6.4, y ), z), (1.2 + 0.35 * ((i * 2 + j) % 3) / 2, min( 6.4, y + 3.9 ), z + 4.2), faces = 'tbnse', scale = 9, solid = False )
		for k in range( 5 ):   # Water comes through already.
			y, z = -5 + 2.4 * k, (-2.4, 2.0, -2.3, 2.1, -2.2)[k]
			fall( FOAM, (1.7, y + 0.5, -6.6 - 4), (1.7, y - 0.5, -6.6 - 4), (1.5, y - 0.3, z), (1.5, y + 0.3, z), scale = 3 )
		kit.solid_box( (-1.6, -6.6, -6.8), (1.5, 6.6, 7.0) )
	own( 'plug', number )
	with kit.model( [(-13.5, 174.5, LOWER, 0)] ) as number:       # The cracked slab.
		kit.box( BLOCK3, (-5.45, -5.45, -1.4), (5.45, 5.45, 0.02), top = CRACKED, faces = 'tbnsew', scale = 11, tint = (2.1, 1.9, 1.7) )
		for a, b in (((-5, 1), (-0.5, -0.4)), ((-0.5, -0.4), (1.2, 4.8)), ((-0.5, -0.4), (3.0, -1.8)), ((3.0, -1.8), (5.1, -0.6)), ((3.0, -1.8), (2.2, -5.0)), ((-0.5, -0.4), (-2.6, -4.9))):   # Gold shines through the cracks.
			a, b = np.array( a, float ), np.array( b, float )
			n = np.array( (-(b - a)[1], (b - a)[0]) ) / np.linalg.norm( b - a ) * 0.17
			kit.quad( WHITE, (*(a - n), 0.06), (*(b - n), 0.06), (*(b + n), 0.06), (*(a + n), 0.06), glow = (0.95, 0.62, 0.16), solid = False, stops = 0 )
	own( 'cracked', number )
