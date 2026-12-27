"""The Drowned Sun's own pieces that are used more than once : slabs, targets, relics, webs, rocks."""
import math
import random

import numpy as np

from kit import HARRY_ONLY
from stonework import *
from temple import *


TURQUOISE, RUBY = (0.10, 0.85, 0.80), (0.95, 0.12, 0.08)

SUNS, SUNS_HIGH = (-5.8, 0.0, 5.8), 16.3      # Over the wheel's door, one for each lever : where in its frame (from the room, from left to right), and how high over the floor.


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
				places.append( (0.5 + 0.5 * d / 0.53 * math.cos( a ), 0.5 + 0.5 * d / 0.53 * math.sin( a )) )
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
	"""The treasure one finds five of : somebody sitting with crossed legs, his hands on his knees, with a crown of feathers.
	All of it is round, as gold that was cast."""
	since = len( kit.batches )
	def ball( middle, radii, power = 2.0, sides = 8, rows = 4 ): blob( GOLD, middle, radii, power, sides, rows )
	ball( (0, -0.15, 0.55), (1.45, 1.1, 0.2), 5, 20, 4 )                    # What he sits on : two steps, their edges soft.
	ball( (0, -0.15, 0.82), (1.25, 0.95, 0.16), 5, 20, 4 )
	ball( (0, 0.02, 1.7), (0.74, 0.56, 0.86), 2.4, 14, 7 )                 # Belly and chest.
	ball( (0, 0.0, 2.2), (0.9, 0.52, 0.42), 2.6, 14, 6 )
	for side in (-1, 1):
		limb( GOLD, [(side * 0.45, 0.1, 1.2), (side * 1.1, -0.5, 1.18), (side * 0.75, -0.95, 1.1), (-side * 0.22, -1.0, 1.06)], (0.34, 0.33, 0.25, 0.15), 8, 2 )
		ball( (-side * 0.38, -1.05, 1.02), (0.27, 0.16, 0.12) )
		limb( GOLD, [(side * 0.86, 0.0, 2.36), (side * 1.24, 0.02, 1.85), (side * 1.08, -0.52, 1.56)], (0.27, 0.22, 0.17), 8, 2 )
		ball( (side * 1.04, -0.72, 1.5), (0.2, 0.25, 0.12) )
		ring( GOLD, (side * 1.13, 0.0, 2.05), 0.25, 0.07, 10, round_as = 5 )
		# His ears : discs with a rim, as big as his cheeks.
		ring( GOLD, (side * 1.0, -0.12, 3.1), 0.27, 0.09, 14, turn = 90, round_as = 6 )
		ball( (side * 1.0, -0.1, 3.1), (0.2, 0.1, 0.2), rows = 5 )
		ball( (side * 1.0, -0.1, 2.66), (0.09, 0.09, 0.16), rows = 5 )
	ring( GOLD, (0, -0.02, 2.62), 0.66, 0.13, 18, flat = 0.85, round_as = 6 )             # A collar, with beads.
	ring( GOLD, (0, -0.04, 2.48), 0.86, 0.1, 18, flat = 0.8, round_as = 6 )
	for i in range( 11 ):
		a = math.radians( 180 + 18 * i )
		ball( (0.98 * math.cos( a ), -0.06 + 0.76 * math.sin( a ), 2.36), (0.1, 0.1, 0.1), sides = 6, rows = 4 )
	ball( (0, -0.05, 3.25), (0.84, 0.72, 0.74), 2.8, 18, 10 )               # His head, and his face.
	ball( (0, -0.42, 2.86), (0.5, 0.4, 0.28), 2.4, 12, 6 )
	limb( GOLD, [(-0.62, -0.60, 3.52), (-0.3, -0.76, 3.62), (0, -0.78, 3.52), (0.3, -0.76, 3.62), (0.62, -0.60, 3.52)], (0.07, 0.11, 0.12, 0.11, 0.07), 6, 2 )
	limb( GOLD, [(0, -0.76, 3.52), (0, -0.88, 3.28), (0, -0.93, 3.12)], (0.09, 0.12, 0.16), 8, 2 )
	for side in (-1, 1):
		ball( (side * 0.14, -0.86, 3.09), (0.1, 0.1, 0.08), sides = 6, rows = 4 )
		ball( (side * 0.45, -0.58, 3.06), (0.26, 0.2, 0.2), rows = 5 )
		ring( GOLD, (side * 0.36, -0.72, 3.36), 0.18, 0.05, 12, turn = 90, round_as = 4 )
	ball( (0, -0.80, 2.9), (0.3, 0.12, 0.065), rows = 5 )
	ball( (0, -0.78, 2.77), (0.24, 0.12, 0.065), rows = 5 )
	ball( (0, -0.04, 3.86), (0.98, 0.84, 0.17), 3.2, 18, 4 )                # A band round it, and the feathers.
	ball( (0, 0.1, 4.05), (0.62, 0.3, 0.42) )
	ring( GOLD, (0, -0.04, 4.02), 0.86, 0.07, 18, flat = 0.86, round_as = 5 )
	for i in range( 7 ):
		a = math.radians( -69 + 23 * i )
		c, s, long = math.sin( a ), math.cos( a ), 1.95 - 0.3 * abs( i - 3 ) / 3
		at = lambda far, y: (c * far, y, 3.85 + s * far * 0.98)
		leaf( GOLD, at( 0.5, 0.12 ), at( 0.5 + long, 0.12 ), 0.36, 0.11, rows = 7, sides = 6 )
		limb( GOLD, [at( 0.6, 0.0 ), at( 0.45 + long * 0.8, 0.0 )], (0.06, 0.04), sides = 4, steps = 1, ends = False )       # (Its quill.)
		ball( at( 0.5 + long * 0.72, 0.0 ), (0.16, 0.07, 0.16), sides = 8, rows = 4 )
	for i in range( 6 ):
		a = math.radians( -57.5 + 23 * i )
		leaf( GOLD, (math.sin( a ) * 0.5, -0.1, 3.85 + math.cos( a ) * 0.5), (math.sin( a ) * 1.45, -0.02, 3.85 + math.cos( a ) * 1.4), 0.24, 0.1, rows = 5, sides = 6 )
	gild( since )
	def stone( middle, r, color ): blob( WHITE, middle, (r, r * 0.55, r), sides = 8, rows = 4, glow = color, stops = 0 )
	for side in (-1, 1): stone( (side * 0.36, -0.72, 3.36), 0.13, TURQUOISE )
	for x, y, z, r, color in ((0, -0.62, 2.12, 0.2, RUBY), (0, -0.88, 3.88, 0.17, TURQUOISE), (-0.42, -0.79, 3.87, 0.1, RUBY), (0.42, -0.79, 3.87, 0.1, RUBY)):
		stone( (x, y, z), r, color )
		ring( GOLD, (x, y + 0.02, z), r * 1.12, 0.05, 10, turn = 90, round_as = 4 )
	gild( since )


STANDS_OUT, GOES_IN = 3.6, 2.6        # The medallion : how far out of the wall it stands, and how much of that it's pushed in.


OLD_GOLD    = (1.7, 1.5, 1.05)
PLAIN_GOLD  = (0.87, 0.98)            # The gold in GOLDWALL's picture : a bar of it...
CARVED_GOLD = (0.46, 0.84)            # ...and a row of carving.


def bent_gold( profile, part, times = 5, sides = 32, inward = False ):
	"""A band round Y, between two of (radius, y), with that part of the picture on it. It looks along -Y, or outwards."""
	(r0, y0), (r1, y1) = profile
	points = [(r * math.cos( 2 * math.pi * i / sides ), y, r * math.sin( 2 * math.pi * i / sides )) for r, y in ((r0, y0), (r1, y1)) for i in range( sides + 1 )]
	places = [(i / sides * times, v) for v in part for i in range( sides + 1 )]
	faces  = [t for i in range( sides ) for t in ((i, i + 1, i + sides + 2), (i, i + sides + 2, i + sides + 1))]
	normal = np.array( (y0 - y1, r1 - r0) ) / math.hypot( r1 - r0, y1 - y0 )
	if normal[1] > 1e-6 or (abs( normal[1] ) < 1e-6 and (normal[0] < 0) != inward): normal = -normal
	normals = [(normal[0] * math.cos( 2 * math.pi * i / sides ), normal[1], normal[0] * math.sin( 2 * math.pi * i / sides )) for _ in (0, 1) for i in range( sides + 1 )]
	kit.add( GOLDWALL, points, places, faces, normals = normals, tint = OLD_GOLD, both = True, solid = False )


def round_face( shader, r, y, dome, glow, coords = True ):
	"""A disc that looks along -Y, its middle out a little."""
	ring   = [(math.cos( math.pi * i / 16 ), math.sin( math.pi * i / 16 )) for i in range( 32 )]
	points = [(0, y - dome, 0)] + [(r * c, y, r * s) for c, s in ring]
	places = [(0.5, 0.5)] + [(0.5 + 0.5 * c, 0.5 + 0.5 * s) for c, s in ring] if coords else [(0, 0)] * 33
	kit.add( shader, points, places, [(0, 1 + i, 1 + (i + 1) % 32) for i in range( 32 )], glow = glow, both = True, solid = False, stops = 0 )


def sun_ring_of_target():
	"""Round the medallion, on the wall : it stays where it is. y 0 is the wall."""
	# (Of the game's old, carved gold, as the medallion's own picture. What its idols are made of looked like plastic here.)
	bent_gold( [(2.85, 0.0), (2.85, -1.0)], PLAIN_GOLD, inward = True )
	bent_gold( [(2.85, -1.0), (2.98, -1.4)], PLAIN_GOLD )
	bent_gold( [(2.98, -1.4), (4.0, -1.4)], CARVED_GOLD )
	bent_gold( [(4.0, -1.4), (4.2, -1.1)], PLAIN_GOLD )
	bent_gold( [(4.2, -1.1), (4.2, 0.0)], PLAIN_GOLD )
	for i in range( 16 ):      # Its rays, beaten to an edge along their middle.
		a, far, wide = 2 * math.pi * i / 16, 5.5 if i % 2 else 6.2, 0.55 if i % 2 else 0.75
		c, s = math.cos( a ), math.sin( a )
		at = lambda along, aside, y: (c * along - s * aside, y, s * along + c * aside)
		foot, tip = at( 4.1, 0, -0.95 ), at( far, 0, -0.35 )
		for side in (-1, 1):
			points = [foot, at( 4.1, side * wide, -0.3 ), tip, at( 4.1, side * wide, 0.0 ), at( far, 0, 0.0 )]
			kit.add( GOLDWALL, points, [(0.1 * i, 0.88), (0.1 * i, 0.97), (0.1 * i + 0.25, 0.92), (0.1 * i, 0.98), (0.1 * i + 0.25, 0.98)], [(0, 1, 2), (1, 3, 4), (1, 4, 2)], tint = OLD_GOLD, both = True, solid = False )
	round_face( WHITE, 2.9, -0.12, 0.0, (0.03, 0.025, 0.02), False )       # Dark behind the medallion.
	kit.solid_box( (-4.0, -1.2, -4.0), (4.0, 0.6, 4.0) )


def disc_target( lit ):
	"""What a stone from the sling is for : a round medallion that stands out of its ring like a button."""
	front = -STANDS_OUT
	bent_gold( [(2.35, front), (2.6, front + 0.25)], PLAIN_GOLD )
	bent_gold( [(2.6, front + 0.25), (2.6, 0.0)], CARVED_GOLD, 6 )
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
			kit.add( GOLD, p, [(x / 8 + 1, z / 8) for x, _, z in p], t if face < 0 else [(a, c, b) for a, b, c in t], tint = (1.1, 1.05, 1.0) )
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
		with kit.scaled( 0.37 ), detail( 0.8 ): figure()        # (The game's idols are 2.2 high.)
	own( 'idol', number )
	with kit.model( [(80, 0, RIM + 6, 270)] ) as number:                # The same, come home : it glows a little, as the sun does.
		with kit.scaled( 0.37 ), detail( 0.8 ): figure()
		with kit.turned( 0, 0.12, 1.3, 0 ): halo( 2.1, (0.34, 0.19, 0.05) )
	own( 'idol_home', number )
	with kit.model( [(0, 0, DEEP + 12, 0)] ) as number:
		# (One glow, that stands as it does. Another lay flat, for who looks from above : from beside it that was a line right through it.)
		relic( 0.95 )
	own( 'sun', number )

	# The suns over the wheel's door : a ring of old gold, and what's in it, dark or shining.
	at = [(-115 - x, 81.0, LOWER - 46 + SUNS_HIGH, 180) for x in SUNS]
	with kit.model( at ) as number:
		bent_gold( [(1.64, 0.0), (1.64, -0.55)], PLAIN_GOLD, inward = True )
		bent_gold( [(1.64, -0.55), (1.72, -0.75)], PLAIN_GOLD )
		bent_gold( [(1.72, -0.75), (2.2, -0.75)], CARVED_GOLD )
		bent_gold( [(2.2, -0.75), (2.28, 0.0)], PLAIN_GOLD )
	own( 'sunring', number )
	with kit.model( at ) as number: round_face( SUNSTONE, 1.68, -0.15, 0.2, (0.20, 0.175, 0.15) )
	own( 'sundark', number )
	with kit.model( at ) as number:
		round_face( SUNSTONE, 1.68, -0.15, 0.2, (1.6, 1.15, 0.55) )
		with kit.turned( 0, -0.4, 0, 0 ):  halo( 3.2, (0.75, 0.42, 0.10), 95 )
		with kit.turned( 0, -0.45, 0, 0 ): halo( 1.7, (0.55, 0.36, 0.12), 80 )
	own( 'sunlit', number )

	# Fires that take.
	with kit.model( [(0, 0, 0, 0)] ) as number:
		flames( 0, 0, 0.4, 4.2, 1.4 )
		kit.disc( LAVA, 0, 0, 0.15, 2.6, 14, solid = False, glow = (1.0, 0.7, 0.4), stops = 0, scale = 8 )
		# (Before all of its bowl : what stood out of the glow looked black.)
		kit.card( GLOW, ((-9, -3.7, -5), (9, -3.7, -5), (9, -3.7, 12), (-9, -3.7, 12)), glow = (0.42, 0.2, 0.05), stops = 0, alpha = 75 )
	own( 'eye', number )
	with kit.model( [(0, 0, 0, 0)] ) as number:
		flames( 0, 0, 0, 3.0 )
		# (All of its glow is over what it burns on, and none left at its edge : it hung down through the ledge, and stopped there like a cut.)
		with kit.turned( 0, 0, 4.9, 0 ): halo( 5.0, (0.60, 0.29, 0.07), 70 )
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
		kit.quad( FLOOR, (-5.5, -5.5, 0), (5.5, -5.5, 0), (5.5, 5.5, 0), (-5.5, 5.5, 0), coords = ((x - 5.5) / 12, -(y - 5.5) / 12, (x + 5.5) / 12, -(y + 5.5) / 12), solid = False )
		wide, n = 7.4, 8
		points = [(wide * (2 * i / n - 1), wide * (2 * j / n - 1), 0.12) for j in range( n + 1 ) for i in range( n + 1 )]
		fades  = [128 * smooth( 1.0, 0.55, math.hypot( px, py ) / wide ) for px, py, _ in points]
		kit.add( CRACKS, points, [(i / n, 1 - j / n) for j in range( n + 1 ) for i in range( n + 1 )], [t for j in range( n ) for i in range( n ) for k in (j * (n + 1) + i,) for t in ((k, k + 1, k + n + 2), (k, k + n + 2, k + n + 1))], alpha = fades, stops = 0, solid = False, through = True, tint = (1.5, 1.5, 1.5) )
	own( 'cracked', number )
