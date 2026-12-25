"""The Drowned Sun's own pieces that are used more than once : slabs, targets, relics, webs, rocks."""
import math
import random

import numpy as np

from kit import HARRY_ONLY
from temple import *


TURQUOISE, RUBY = (0.10, 0.85, 0.80), (0.95, 0.12, 0.08)


def gild( since ):
	"""What was made since then is gold, that of the game's idols : the plain part of its picture."""
	made   = [b for b in kit.batches[since:] if b.shader in (GOLD, GOLDTRIM)]
	points = np.concatenate( [b.points for b in made] )
	low, wide = points.min( 0 ), np.ptp( points, 0 ).max()
	for b in made:
		at       = (b.points - low) / wide
		b.shader = IDOLGOLD
		b.coords = np.stack( [0.72 + 0.23 * (at[:, 0] + at[:, 1]) / 2, 0.44 + 0.32 * at[:, 2]], 1 )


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
	halo( 3.4 * r, (0.6, 0.32, 0.08) )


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


STANDS_OUT, GOES_IN = 3.6, 2.6        # The medallion : how far out of the wall it stands, and how much of that it's pushed in.


def round_face( shader, r, y, dome, glow, coords = True ):
	"""A disc that looks along -Y, its middle out a little."""
	ring   = [(math.cos( math.pi * i / 10 ), math.sin( math.pi * i / 10 )) for i in range( 20 )]
	points = [(0, y - dome, 0)] + [(r * c, y, r * s) for c, s in ring]
	places = [(0.5, 0.5)] + [(0.5 + 0.5 * c, 0.5 - 0.5 * s) for c, s in ring] if coords else [(0, 0)] * 21
	kit.add( shader, points, places, [(0, 1 + i, 1 + (i + 1) % 20) for i in range( 20 )], glow = glow, both = True, solid = False, stops = 0 )


def sun_ring_of_target():
	"""Round the medallion, on the wall : it stays where it is. y 0 is the wall."""
	since = len( kit.batches )
	lathe( GOLD, [(2.85, 0.0), (2.85, -1.0), (3.2, -1.4), (3.6, -1.4), (3.95, -1.0), (4.1, 0.0)], sides = 20 )
	for i in range( 12 ):
		a = 2 * math.pi * i / 12
		c, s = math.cos( a ), math.sin( a )
		kit.add( GOLD, [(c * 3.9 - s * 0.8, -0.1, s * 3.9 + c * 0.8), (c * 3.9 + s * 0.8, -0.1, s * 3.9 - c * 0.8), (c * 5.6, -0.1, s * 5.6), (c * 4.3, -0.8, s * 4.3)], [(0, 1), (1, 1), (0.5, 0), (0.5, 0.5)], [(0, 3, 2), (3, 1, 2), (0, 1, 3)], both = True, solid = False )
	gild( since )
	round_face( WHITE, 2.9, -0.12, 0.0, (0.03, 0.025, 0.02), False )       # Dark behind the medallion.
	kit.solid_box( (-4.0, -1.2, -4.0), (4.0, 0.6, 4.0) )


def disc_target( lit ):
	"""What a stone from the sling is for : a round medallion that stands out of its ring like a button."""
	front, since = -STANDS_OUT, len( kit.batches )
	lathe( GOLD, [(2.35, front), (2.6, front + 0.25), (2.6, 0.0)], sides = 20 )
	gild( since )
	round_face( SUNSTONE, 2.4, front, 0.3, (1.0, 0.8, 0.4) if lit else (0.75, 0.6, 0.42) )
	# (As wide as the ring : a stone that hits that counts too.)
	kit.solid_box( (-4.2, front, -4.2), (4.2, -1.2, 4.2) )


def medallion( x, y, z, turn, hit ):
	"""On a wall there that looks along -Y (turned) : hit is the signal it gives, and any words before it."""
	signal = hit.split()[-1]
	dx, dy = -GOES_IN * math.sin( math.radians( turn ) ), GOES_IN * math.cos( math.radians( turn ) )
	piece( 'target_ring', x, y, z, turn )
	piece( 'target', x, y, z, turn, 'by sling %s until %s aside' % (hit, signal) )
	piece( 'target_hit', x, y, z, turn, 'from %s when %s move %s 0.5 aside' % (signal, signal, numbers( (dx, dy, 0) )) )


def heap_places( wide, high, size ):
	"""Where the rocks of a heap are, for when it's blown up."""
	across, up = max( 2, round( wide / size ) ), max( 2, round( high / size ) )
	return [('rock%d' % ((i + 2 * j) % 3), (-0.5 + (i + 0.5) / across) * wide * 0.9, 0, (j + 0.5) * high / up) for j in range( up ) for i in range( across )]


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
		# (Higher than it goes down : its top never comes out of the ceiling, so there's no edge to grab.)
		kit.box( BLOCK3, (-10.6, -5.5, -0.8), (10.6, 5.5, 13.6), sides = TOONGLYPHS, faces = 'bnsew', scale = 10 )
	own( 'press', number )
	with kit.model( [(0, far, 0, 0) for far in (GATE - 43, GATE)] + [(-115, 78.6, LOWER - 46, 0)] ) as number:
		kit.box( SUNBLOCK, (-9.2, -1.2, 0), (9.2, 1.2, 17.2), scale = 9.2, fit = True )
	own( 'gate', number )
	with kit.model( [(27, GATE - 47, 6, 0)] ) as number: sun_ring_of_target()
	own( 'target_ring', number )
	for name, lit in (('target', False), ('target_hit', True)):      # (As it goes in its face lights up.)
		with kit.model( [(27, GATE - 47, 6, 0)] ) as number: disc_target( lit )
		own( name, number )
	with kit.model( [(17, -248, 0, 0), (0, 191, LOWER + 2, 0)] ) as number:
		with kit.scaled( 0.37 ): figure()        # (The game's idols are 2.2 high.)
	own( 'idol', number )
	with kit.model( [(0, 0, DEEP + 12, 0)] ) as number: relic( 0.62 )
	own( 'sun', number )
	with kit.model( [(-170, 120, LOWER - 10, 0)] ) as number, kit.scaled( 0.6 ):      # One of the two suns that open the wheel's door.
		since = len( kit.batches )
		lathe( GOLD, [(0.55, -0.2), (0.7, -0.32), (1.0, -0.32), (1.15, 0.0), (1.0, 0.32), (0.7, 0.32), (0.55, 0.2), (0.55, -0.2)], sides = 16 )
		for i in range( 8 ):
			a = 2 * math.pi * i / 8
			c, s = math.cos( a ), math.sin( a )
			for face in (-1, 1): kit.add( GOLD, [(c * 1.05 - s * 0.32, 0, s * 1.05 + c * 0.32), (c * 1.05 + s * 0.32, 0, s * 1.05 - c * 0.32), (c * 1.9, 0, s * 1.9), (c * 1.25, 0.25 * face, s * 1.25)], [(0, 1), (1, 1), (0.5, 0), (0.5, 0.5)], [(0, 3, 2), (3, 1, 2), (0, 1, 3)], both = True, solid = False )
		gild( since )
		for face in (-1, 1): gem( 0, 0.05 * face, 0, 0.55, RUBY, face )
		halo( 3.4, (0.5, 0.26, 0.06) )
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
	# Then the same as they burn, for a moment : the threads glow.
	for burning in (False, True):
		color = (1.0, 0.42, 0.10) if burning else (0.62, 0.62, 0.66)
		with kit.model( [(23, GATE - 22, 10, 0)] ) as number:
			for i in range( 5 ):
				a = math.pi * i / 5
				c, s = math.cos( a ) * 3.7, math.sin( a ) * 3.7
				kit.card( CLEARWEB, ((-c, -s, 0.2), (c, s, 0.2), (c * 0.6, s * 0.6, 8.4), (-c * 0.6, -s * 0.6, 8.4)), glow = color, stops = 0 )
			if not burning: kit.solid_box( (-2.8, -2.8, 0), (2.8, 2.8, 7.6) )
		own( 'cocoon_burning' if burning else 'cocoon', number )
		with kit.model( [(GALLERY, -226, DEEP, 0)] ) as number:
			# One over all of the passage, one before it that sags, and smaller ones in the corners.
			def sheet( x0, x1, z0, z1, y, sag, shade ):
				points = [(x0 + (x1 - x0) * i / 6, y - sag * math.sin( math.pi * i / 6 ) * math.sin( math.pi * j / 6 ), z0 + (z1 - z0) * j / 6) for j in range( 7 ) for i in range( 7 )]
				places = [(i / 6, 1 - j / 6) for j in range( 7 ) for i in range( 7 )]
				t = [q for j in range( 6 ) for i in range( 6 ) for k in (7 * j + i,) for q in ((k, k + 1, k + 8), (k, k + 8, k + 7))]
				kit.add( CLEARWEB, points, places, t, glow = [c * shade for c in color], stops = 0, solid = False, through = True, both = True )
			sheet( -11, 11, 0, 20, 0.0, 0.8, 1.0 )
			sheet( -12.5, 9.5, -2, 21, -0.9, 1.6, 0.6 )
			for x0, x1, z0, z1 in ((-11, -1, 0, 9), (11, 2, 0, 8), (-11, -2, 20, 11), (11, 1, 20, 10)): sheet( x0, x1, z0, z1, 0.7, 0.4, 0.8 )
			if not burning: kit.solid_box( (-11, -0.7, 0), (11, 0.7, 20) )
		own( 'web_burning' if burning else 'web', number )

	# What falls, and what's in the way until it's blown up or broken.
	with kit.model( [(GALLERY, -190, DEEP, 0)] ) as number: heap( 22, 9, 20, 3, 5.0 )
	own( 'rubble', number )
	with kit.model( [(*round_well( 55.2, SPUR )[:2], UPPER, SPUR - 90)] ) as number:
		with kit.turned( 0, 0, 0, 90 ): heap( 11.4, 6, 13, 5, 3.8 )
		# (And nobody jumps round it over the well, or over its top.)
		kit.solid_box( (-1, -49, -16), (1, -13, 44), HARRY_ONLY )
		kit.solid_box( (-1, -13, 24), (1, 7, 44), HARRY_ONLY )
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
	# And what they break into.
	with kit.model( [(-50, 172, LOWER - 2, 90)] ) as number: kit.box( MOSS2, (-1.3, -1.9, -2.0), (1.3, 1.9, 2.0), faces = 'tbnsew', scale = 9, solid = False )
	own( 'brick', number )
	for i, (shader, r) in enumerate( ((GREYROCK, 3.1), (CAVEROCK, 2.5), (ROCK, 1.9)) ):
		with kit.model( [(GALLERY, -186, DEEP + 6, 0), (*round_well( 50, SPUR )[:2], UPPER + 4, 0)] ) as number: kit.ball( shader, 0, 0, 0, r, sides = 7, rows = 5, lumps = 0.35, scale = 8, seed = 60 + i, solid = False )
		own( 'rock%d' % i, number )
	with kit.model( [(174.5, 13.5, LOWER - 3, 270)] ) as number: kit.box( BLOCK3, (-2.2, -1.9, -0.7), (2.2, 1.9, 0.7), top = FLOOR, faces = 'tbnsew', scale = 12, solid = False )
	own( 'shard', number )
	with kit.model( [(174.5, 13.5, LOWER, 270)] ) as number:       # The cracked slab.
		kit.box( BLOCK3, (-5.5, -5.5, -1.4), (5.5, 5.5, 0), faces = 'bnsew', scale = 12 )
		# (Its picture goes on where the floor's stops, and the cracks run out over that : no edge to see.)
		x, y = CRACKED
		kit.quad( FLOOR, (-5.5, -5.5, 0), (5.5, -5.5, 0), (5.5, 5.5, 0), (-5.5, 5.5, 0), coords = ((x - 5.5) / 12, -(y + 5.5) / 12, (x + 5.5) / 12, -(y - 5.5) / 12), solid = False )
		wide, n = 7.4, 8
		points = [(wide * (2 * i / n - 1), wide * (2 * j / n - 1), 0.12) for j in range( n + 1 ) for i in range( n + 1 )]
		fades  = [128 * smooth( 1.0, 0.55, math.hypot( px, py ) / wide ) for px, py, _ in points]
		kit.add( CRACKS, points, [(i / n, 1 - j / n) for j in range( n + 1 ) for i in range( n + 1 )], [t for j in range( n ) for i in range( n ) for k in (j * (n + 1) + i,) for t in ((k, k + 1, k + n + 2), (k, k + n + 2, k + n + 1))], alpha = fades, stops = 0, solid = False, through = True, tint = (1.5, 1.5, 1.5) )
	own( 'cracked', number )
