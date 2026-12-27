"""The Drowned Sun inside the pyramid : the well, its wings, and the long way down."""
import math
import random

from kit import CLIMBING, HARRY_ONLY, noise, rough, smooth
from stonework import *
from sun_models import SUNS, SUNS_HIGH, heap_places, medallion
from temple import *


# --------------------------------------------------------------------------------
# D. The well.
# --------------------------------------------------------------------------------

WELL_DOORS = ((SOUTH, UPPER, 20), (EAST, UPPER, 22), (EAST, LOWER, 20), (NORTH, LOWER, 24), (SOUTHWEST, DEEP, 20))   # Where, how low, how high.


def well():
	bands = ((DEEP, DEEP + 3, ASHLAR, 8), (DEEP + 3, DEEP + 16, GOLDWALL, 13), (DEEP + 16, DEEP + 20, GOLDTRIM, 6), (-108, -102, GLYPH, 12), (LOWER - 9, LOWER - 4, GLYPH, 10), (LOWER - 4, UPPER - 9, ASHLAR, 14),
		(UPPER - 9, UPPER - 4, GLYPH, 10), (UPPER - 4, 8, ASHLAR, 14), (8, 13, TRIM, 10), (13, 42, BLOCK_OUT, 14), (42, RIM, GLYPH, 12))
	for i in range( 48 ):
		middle = i * 7.5
		p, q   = round_well( WELL, middle + 3.75 ), round_well( WELL, middle - 3.75 )
		holes  = []
		for angle, z, high in WELL_DOORS:
			if abs( (middle - angle + 180) % 360 - 180 ) < 8: holes.append( (-1, 99, z, z + high) )
		length = math.hypot( q[0] - p[0], q[1] - p[1] )
		along  = ((q[0] - p[0]) / length, (q[1] - p[1]) / length)
		kit.wall( p[:2], q[:2], DEEP, RIM, MOSS, holes, bands, 14, around = 48 * length, shift = -i * length - (p[0] * along[0] + p[1] * along[1]), cell = 8.2, mitre = -math.tan( math.radians( 3.75 ) ) )
	# Doorways through its wall, and what shuts them once the water comes.
	with kit.model( [(*round_well( WELL + 2, a )[:2], z + 26, a - 90) for a, z, h in WELL_DOORS] ) as number:
		kit.box( SUNBLOCK, (-DOOR - 0.6, -1.0, 0), (DOOR + 0.6, 1.0, 24.5), scale = 12, fit = True )
	own( 'shutter', number )
	for angle, z, high in WELL_DOORS:
		with kit.turned( 0, 0, 0, angle - 90 ):
			inner = WELL * math.cos( math.radians( 11.25 ) )
			kit.tunnel( (-DOOR, inner - 0.05, z), (DOOR, 70, z + high), wall = ASHLAR, ceiling = ASHLAR )
			door_frame( DOOR, 58.8, z, high )
			# Its floor begins where the round one ends, and that has corners.
			lip, half = WELL * math.cos( math.radians( 3.75 ) ), WELL * math.sin( math.radians( 3.75 ) )
			flat( FLOOR, (-DOOR, lip, z), (DOOR, lip, z), (DOOR, 70, z), (-DOOR, 70, z) )
			flat( FLOOR, (half, lip, z), (DOOR, inner, z), (DOOR, lip, z) )
			flat( FLOOR, (-DOOR, inner, z), (-half, lip, z), (-DOOR, lip, z) )
			# (The eastern ones are over each other : the lower one comes up out of the floor.)
			from_below = (angle, z) == (EAST, LOWER)
			piece( 'shutter', 0, 65.5, z - 25 if from_below else z + high + 0.5, 0, 'when sun move', move( 0, 0, 24.8 if from_below else -24.8 ), '1.2 aside' )
			if z > DEEP:
				for side in (-15, 15):      # (Flat on the wall, which is bent : one stone of it farther round.)
					with kit.turned( 0, 0, 0, side ): torch( 0, lip, z + 10, (0, -1), 0.9, 55 )
	# Its ledges : what's left of them.
	for a0, a1 in ((258.75, 296.25), (307.5, 326.25), (341.25, 371.25)):
		kit.ledge( 48, WELL, UPPER, 4, a0, a1, FLOOR, GLYPH, BLOCK2 )
	for a0, a1 in ((-11.25, 26.25), (37.5, 48.75), (71.25, 101.25)):
		kit.ledge( 48, WELL, LOWER, 4, a0, a1, FLOOR, GLYPH, BLOCK2 )
	x, y, z = round_well( 55, 333.5, UPPER )
	piece( 'slab', x, y, z + 0.2, 333.5 - 90, 'crumble 1.2 3' )
	x, y, z = round_well( 55, 60, LOWER )
	piece( 'slab', x, y, z + 0.2, 60 - 90, 'move 0 0 5 5' )
	# Vines and water down its side.
	for i in range( 30 ):
		a, z, long = chance.uniform( 0, 360 ), chance.choice( (RIM, RIM, RIM, 10, UPPER - 4, LOWER - 4) ), chance.uniform( 18, 42 )
		if z != RIM and not (258 < a or a < 100): z = RIM
		if z == UPPER - 4 or z == LOWER - 4 or z == 10:   # (Not in front of the doors.)
			if min( abs( (a - door + 180) % 360 - 180 ) for door in (0, 90, 180, 270) ) < 22: continue
		if z == RIM and (148 < a < 212 or not 24 < a < 336): continue      # (Nor where he swings across at the end.)
		r = WELL - 0.8
		# (Those on the rim come over the low wall there : all but the thin ones are cut off straight where they begin.)
		lip, up = (WELL - 0.2, 2.75) if z == RIM else (r, 0.4)
		w     = chance.uniform( 3, 7 )
		plant = chance.choice( (HANGVINES, VINES, MOSSVINE) ) if z != 10 else VINES
		if z < 0: continue      # (None from the ledges any more : they hung in the air where a ledge has a gap, and before its edge where it hasn't.)
		with kit.turned( 0, 0, 0, a - 90 ): kit.hanging( plant, ((-w, r, z - long), (w, r, z - long), (w, lip, z + up), (-w, lip, z + up)), normal = (0, -1, 0.4) )
	# (Each out of a mouth of stone, where nothing's in its way down : no ledge, and none of the steps that come out later. One
	# went right through the upper ledge.)
	for a, z, w in ((33.7, 6.0, 2.6), (311, UPPER - 8, 3.4)):
		with kit.turned( 0, 0, 0, a - 90 ):
			fall( WATERFALL, (-w, WELL - 5, DEEP), (w, WELL - 5, DEEP), (w * 0.85, WELL - 1.6, z + 0.3), (-w * 0.85, WELL - 1.6, z + 0.3), scale = 12, tint = (0.9, 1.0, 1.1) )
			kit.box( FACEBLOCK, (-w - 1.2, WELL - 3.0, z + 0.8), (w + 1.2, WELL + 1, z + 4.0), faces = 'tbsew', scale = 7, solid = False )
			kit.box( GOLDTRIM, (-w - 1.6, WELL - 3.4, z), (w + 1.6, WELL + 1, z + 0.8), faces = 'tbsew', scale = 4, solid = False )


def sun_chamber():
	kit.disc( FLOOR, 0, 0, DEEP, WELL, 48, 30, a0 = 3.75, a1 = 363.75 )      # (Its corners are the wall's.)
	kit.disc( GLYPH, 0, 0, DEEP, 30, 48, 16, coords = 16, a0 = 0, rings = 2 )
	for r, z, top in ((17, DEEP + 1.5, SUNBLOCK), (12, DEEP + 3.0, FLOOR2)):
		kit.tube( GOLDTRIM, 0, 0, z - 1.5, z, r, sides = 24, scale = 5 )
		if r > 15: kit.disc( ASHLAR, 0, 0, z, r, 24, scale = 10 )
		else:      kit.disc( SUNSTONE, 0, 0, z, r, 24, whole = True )
	# What the sun stands in : a bowl on a foot. Its lowest rays are in that, so it's seen to stand from above too.
	turned_stone( ASHLAR, 0, 0, [(r, DEEP + z) for r, z in ((3.0, 3.0), (3.0, 3.5), (3.0, 3.5), (2.7, 3.7), (1.7, 4.0), (1.15, 4.5), (1.2, 4.9), (1.8, 5.35))], 24 )
	turned_stone( GOLDTRIM, 0, 0, [(r, DEEP + z) for r, z in ((1.8, 5.35), (2.15, 5.5), (2.15, 5.5), (2.15, 5.95), (2.15, 5.95), (1.8, 6.0), (1.8, 6.0), (1.2, 5.6), (0.0, 5.45))], 24, scale = 3.0 )
	kit.solid_box( (-1.4, -1.4, DEEP + 3), (1.4, 1.4, DEEP + 5.4) )
	for i in range( 8 ):
		a = 22.5 + 45 * i
		if i == 4: a = 197
		if i == 5: a = 253
		x, y, z = round_well( 44, a, DEEP )
		kit.column( x, y, z, z + 26, 2.6, GOLDWALL2, GOLDTRIM, sides = 10, band = SUNSTONE )
		kit.ball( GOLD, x, y, z + 28.4, 2.6, sides = 10, rows = 6, solid = False )
	for a in (0, 72, 144, 288): brazier( *round_well( 30, a + 20, DEEP ), 1.0, 80 )
	kit.lamp( (0, 0, DEEP + 12), (4.2, 2.8, 0.9), 2.5, 120 )
	# The light that falls on it from above.
	# It goes out when he takes the sun.
	with kit.model( [(0, 0, DEEP, 0)] ) as number:
		beam( (0, 0, 3.0), (0, 0, RIM + 260 - DEEP), 14, 24, (0.16, 0.16, 0.12), [math.pi * i / 3 for i in range( 3 )] )
		pool( 0, 0, 3.2, 15, (0.18, 0.165, 0.10) )
	own( 'shaft', number )
	piece( 'shaft', 0, 0, DEEP, 0, 'until sun aside' )
	piece( 'sun', 0, 0, DEEP + 7.5, 0, 'spin 6 grab gives sun' )
	for kind in SHINE: effect( kind, 0, 0, DEEP + 6.2, 'until sun' )
	# The doors shut, water comes in, and steps come out of the wall.
	# (It falls from two spouts, a stretch at a time, and then runs over the floor.)
	with kit.model( [(*round_well( 58, 60 )[:2], DEEP + 20, 330)] ) as number:
		fall( WATERFALL, (-6, 0, 0), (6, 0, 0), (6, 0, 12), (-6, 0, 12), scale = 12, tint = (0.95, 1.05, 1.15) )
		fall( FOAM, (-6, -0.3, 0), (6, -0.3, 0), (6, -0.3, 12), (-6, -0.3, 12), scale = 12, alpha = 90 )
	own( 'pour', number )
	with kit.model( [(*round_well( 58, 60 )[:2], DEEP + 3, 330)] ) as number: fall( FOAM, (-7, -0.8, 0), (7, -0.8, 0), (6, -0.3, 6), (-6, -0.3, 6), coords = (0, 0, 1.5, 1) )
	own( 'pour_foot', number )
	for a in (62, 94):
		for k in range( 6 ): piece( 'pour', *round_well( WELL - 2.4, a, DEEP + 60 - 12 * k ), a - 90, 'from sun after %.2f aside' % (0.3 + 0.17 * k) )
		piece( 'pour_foot', *round_well( WELL - 2.4, a, DEEP ), a - 90, 'from sun after 1.35 aside' )
		with kit.turned( 0, 0, 0, a - 90 ):
			kit.box( FACEBLOCK, (-7.4, WELL - 4.6, DEEP + 71), (7.4, WELL + 1, DEEP + 75.5), faces = 'tbsew', scale = 9, solid = False )
			kit.box( GOLDTRIM, (-7.8, WELL - 5.0, DEEP + 70), (7.8, WELL + 1, DEEP + 71), faces = 'tbsew', scale = 4, solid = False )
	# The water on the floor is highest under the spouts, by less than one sees : as it rises, its edge runs over the floor.
	slope, sides, rings = 0.010, 48, 12
	sx, sy, _ = round_well( 60, 78 )
	points = [(0, 0, 0)] + [round_well( (WELL + 0.3) * j / rings, 360 * i / sides ) for j in range( 1, rings + 1 ) for i in range( sides )]
	points = [(x, y, 0.2 * noise( x / 9, y / 9, seed = 61 ) - slope * math.hypot( x - sx, y - sy )) for x, y, _ in points]
	faces  = [(0, 1 + i, 1 + (i + 1) % sides) for i in range( sides )]
	for j in range( rings - 1 ):
		for i in range( sides ):
			p, q = 1 + j * sides + i, 1 + j * sides + (i + 1) % sides
			faces += [(p, p + sides, q + sides), (p, q + sides, q)]
	with kit.model( [(0, 0, DEEP + 1, 0)] ) as number:
		kit.add( WHITE, [(x, y, z - 0.12) for x, y, z in points], [(0, 0)] * len( points ), faces, glow = (0.015, 0.08, 0.10), stops = 0, solid = False )
		kit.add( CAUSTICS, points, [(x / 28, -y / 28) for x, y, _ in points], faces, glow = (0.28, 0.44, 0.46), stops = 0, solid = False, through = True )
	own( 'puddle', number )
	piece( 'puddle', 0, 0, DEEP - 0.4, 0, 'from sun when sun after 1.2 move 0 0 %.2f 5 steady aside' % (slope * 122 + 0.7) )
	shot( 'sun', (24, -24, DEEP + 26), (-20, 40, DEEP + 14), 3.2, 'after 0.5 to', numbers( (19, -19, DEEP + 23) ) )


# --------------------------------------------------------------------------------
# E. East, upstairs : the hall of blades. Then down the shaft, and back under it.
# --------------------------------------------------------------------------------

BLADES = (84, 110, 135)


def blades():
	with kit.turned( 0, 0, 0, EAST - 90 ):
		z, pit, top = UPPER, UPPER - 11, UPPER + 27
		bands = ((pit, z - 1, MOSS, 13), (z + 13, z + 17, TOONGLYPHS, 16))
		# (Slits in its walls, for the blades to swing into.)
		slits = [(y - 1.4, y + 1.4, z + 6.5, z + 24.5) for y in BLADES]
		kit.room( (-17, 70, pit), (17, 150, top), CAVEFLOOR, ASHLAR, ASHLAR, { 's' : [(-DOOR, DOOR, z, z + 22)], 'n' : [(-DOOR, DOOR, z, z + 20)], 'e' : slits, 'w' : slits }, bands )
		for y0, y1, z0, z1 in slits:
			for a, b, out in ((-22.5, -17, 'e'), (17, 22.5, 'w')):
				kit.room( (a, y0, z0), (b, y1, z1), ASHLAR, ASHLAR, ASHLAR, { out : [(y0, y1, z0, z1)] } )
				kit.solid_box( (max( a, -17.6 ), y0, z0), (min( b, 17.6 ), y1, z1), HARRY_ONLY )
		for y0, y1 in ((70, 93), (102, 118), (127, 143), (147, 150)):
			kit.box( ASHLAR, (-5.5, y0, pit), (5.5, y1, z), top = FLOOR, scale = 11 )
			for side in (-1, 1): kit.box( GOLDTRIM, (side * 5.5 - 0.3, y0 + 0.2, z - 1.4), (side * 5.5 + 0.3, y1 - 0.2, z - 0.3), solid = False, scale = 4 )
		with kit.model( [(0, 110, pit, 0)] ) as number:
			for i in range( 5 ):
				for j in range( 11 ):
					x, y = -14 + 7 * i, -37 + 7.4 * j
					kit.tube( EDGE2, x, y, 0, 5.5, 0.9, 0.05, sides = 4, solid = False, scale = 4, tint = (1.2, 1.1, 1.0), rows = 1 )
			kit.solid_box( (-17, -40, 0), (17, 40, 4.4) )
		own( 'spikes', number )
		piece( 'spikes', 0, 110, pit, 0, 'deadly aside' )
		for y, phase in zip( BLADES, (0.0, 0.35, 0.7) ):
			kit.box( EDGE2, (-3, y - 2.2, top - 3), (3, y + 2.2, top), faces = 'bnsew', scale = 5, solid = False )
			piece( 'blade', 0, y, top - 3, 0, 'swing 58 3.4 phase %g deadly' % phase )
		for y in (78, 97, 122.5, 141):
			for side in (-1, 1): torch( side * 17, y, z + 8, (-side, 0), 0.85, 50 )
		for y in (90.6, 116.6, 128.4):
			for side in (-1, 1):
				with kit.turned( side * 17, y, z + 7, -side * 90 ): mask( (0, 0, 0), 8.0, 8.4, 1.5 )

		# The shaft.
		low, under = LOWER, 15.0       # (under : how high the presses' passage is.)
		kit.room( (-21, 154, low), (21, 196, top), None, MOSS, ASHLAR, { 's' : [(-DOOR, DOOR, z, z + 20), (-DOOR, DOOR, low, low + under)] }, ((low, low + 3, ASHLAR, 9), (z - 6, z - 1, GLYPH, 10)), 13 )
		kit.tunnel( (-DOOR, 150, z), (DOOR, 154, z + 20), floor = FLOOR, wall = ASHLAR, ceiling = ASHLAR )
		kit.box( BLOCK2, (-14, 154, z - 4), (14, 165, z), top = FLOOR, faces = 'tbnsew', scale = 11 )
		for x0, y0, x1, y1, h in ((7, 172, 21, 188, z - 12), (-14, 180, 2, 196, z - 24), (-21, 155, -10, 167, z - 17)):
			kit.box( ASHLAR, (x0, y0, h - 3.5), (x1, y1, h), top = FLOOR, faces = 'tbnsew', scale = 11 )
		# Under a cracked slab in its floor there's a hole, with gold in it.
		x0, y0, x1, y1, deep = CRACKED[0] - 5.5, CRACKED[1] - 5.5, CRACKED[0] + 5.5, CRACKED[1] + 5.5, 9.0
		for a, b, c, d in ((-21, 154, 21, y0), (-21, y1, 21, 196), (-21, y0, x0, y1), (x1, y0, 21, y1)):
			kit.quad( FLOOR, (a, b, low), (c, b, low), (c, d, low), (a, d, low), scale = 12 )
		kit.room( (x0, y0, low - deep), (x1, y1, low), MOSS3, ASHLAR, None, bands = ((low - 1.6, low, ASHLAR, 4),) )
		idol( 3, x0 + 3, y1 - 3, low - deep )
		kit.lamp( ((x0 + x1) / 2, (y0 + y1) / 2, low - 3), (1.3, 0.85, 0.25), 1.0, 16 )
		piece( 'cracked', (x0 + x1) / 2, (y0 + y1) / 2, low, 0, 'by smash gives dug until dug aside' )
		effect( DUST, (x0 + x1) / 2, (y0 + y1) / 2, low, 'when dug for 0.5' )
		burst( 'dug', [('shard', (x0 + x1) / 2 + dx, (y0 + y1) / 2 + dy, low - 0.7) for dx, dy in ((-3, -3), (3, -3), (-3, 3), (3, 3), (0, 0))], (0, 0), 2, (-2, 7), low - deep + 0.7, 8 )
		for dx, dy in ((-9, -2), (8, 4), (4, -8)): rubble( (x0 + x1) / 2 + dx, (y0 + y1) / 2 + dy, low, 1.6 )
		curtain( 9, 18, 195, low + 1.7, top - 2, 12 )
		# It falls into a basin, runs over its edge, and away through a grate in the floor.
		water( 5.5, 184.5, 20.9, 195.9, low + 1.7, light = 0.3, scale = 18 )
		for a, b, c, d in ((4, 183, 10.4, 184.6), (15.6, 183, 21, 184.6), (4, 184.6, 5.6, 196)): kit.box( ASHLAR, (a, b, low), (c, d, low + 2.4), top = ASHLAR, faces = 'tnsew', scale = 6 )
		kit.box( ASHLAR, (10.4, 183.4, low), (15.6, 184.6, low + 1.6), top = ASHLAR, faces = 'tnsew', scale = 6 )
		fall( WATERFALL, (10.6, 182.7, low + 0.1), (15.4, 182.7, low + 0.1), (15.4, 183.3, low + 1.9), (10.6, 183.3, low + 1.9), scale = 6, tint = (0.95, 1.05, 1.15) )
		fall( FOAM, (10.5, 182.2, low + 0.1), (15.5, 182.2, low + 0.1), (15.4, 182.9, low + 1.3), (10.6, 182.9, low + 1.3), coords = (0, 0, 1, 1) )
		kit.quad( WHITE, (9.4, 178.6, low + 0.25), (16.6, 178.6, low + 0.25), (16.6, 182.9, low + 0.25), (9.4, 182.9, low + 0.25), glow = (0.004, 0.012, 0.016), stops = 0, solid = False )
		for a, b, c, d in ((9.0, 178.2, 17.0, 178.8), (9.0, 178.8, 9.6, 183), (16.4, 178.8, 17.0, 183)): kit.box( EDGE2, (a, b, low), (c, d, low + 0.6), faces = 'tnsew', scale = 4, solid = False )
		for i in range( 6 ): kit.box( EDGE2, (10.3 + i * 1.04, 178.8, low), (10.62 + i * 1.04, 182.9, low + 0.75), faces = 'tnsew', scale = 4, solid = False )
		kit.lamp( (0, 175, top - 5), (0.9, 1.25, 1.7), 3, 95 )
		torch( -21, 184, z - 14, (1, 0), 0.9 )
		torch( 21, 164, z + 9, (-1, 0), 0.9 )
		torch( -13.5, 154, low + 9, (0, 1), 0.9 )
		torch( 13.5, 154, low + 9, (0, 1), 0.9 )
		for i in range( 9 ): bush( chance.uniform( -19, 3 ), chance.uniform( 184, 194 ), low, chance.uniform( 3, 5 ) )

		# The presses.
		bands = ((0, 2.5, ASHLAR), (2.5, 11, ASHLAR), (11, under, TOONGLYPHS, 16))
		kit.quad( ASHLAR, (-DOOR, 70, low + under), (DOOR, 70, low + under), (DOOR, 70, low + 20), (-DOOR, 70, low + 20) )
		kit.tunnel( (-DOOR, 70, low), (DOOR, 154, low + under), floor = SCORPION, wall = ASHLAR, ceiling = ASHLAR, bands = bands, scale = 11 )
		for y in (70, 154): sill( -DOOR, DOOR, y, low )
		for y, phase in ((134, 0.0), (110, 0.4), (86, 0.75)):
			piece( 'press', 0, y, low + under, 0, 'move 0 0 -13.3 3.2 phase %g crushes' % phase )
			for side in (-1, 1): cut_stone( ASHLAR, (side * 11.5 - 0.6, y - 6, low), (side * 11.5 + 0.6, y + 6, low + under), 0.3, 'nsew', 11, solid = False )
		for y in (146, 122, 98, 74):
			for side in (-1, 1): torch( side * DOOR, y, low + 9, (-side, 0), 0.75, 42 )


# --------------------------------------------------------------------------------
# F. North, downstairs : the cistern.
# --------------------------------------------------------------------------------

CISTERN_WATER = LOWER - 10


def cistern():
	"""Its water bites : he crosses it on his raft. A low wall with thorns on it cuts it in two, and
	the sluice in that wall only opens for a while after the disc in the east has been hit. Behind it
	a wall that TNT brings down : the water that was behind it is what opens the way out."""
	low, top, z, w = LOWER - 22, LOWER + 38, LOWER, CISTERN_WATER
	SHALLOW, DRY = w - 0.5, w + 4.0
	FLASHES_UNDER = 0.7
	LIT_AS        = '9D6149E1 DDF232AF'      # One of the waters of Underground Dam.
	bands = ((z - 3, z - 0.5, ASHLAR, 9), (z + 14, z + 19, GLYPH, 11), (top - 5, top, TRIM, 9))
	kit.room( (-64, 70, low), (64, 196, top), CAVEFLOOR, MOSS, None, { 's' : [(-DOOR, DOOR, z, z + 24)], 'w' : [(98, 122, z, z + 20), (166, 178, DRY, DRY + 13)] }, bands, 14 )
	# Its roof has fallen in, in two places.
	for x0, x1, y0, y1 in ((-64, -30, 70, 196), (-30, 30, 70, 104), (-30, 30, 128, 196), (30, 64, 70, 140), (52, 64, 140, 196), (30, 52, 164, 196)):
		kit.quad( ASHLAR, (x0, y1, top), (x1, y1, top), (x1, y0, top), (x0, y0, top), scale = 14, cell = 12 )
	for x0, x1, y0, y1 in ((-30, 30, 104, 128), (30, 52, 140, 164)):   # Up to the light.
		for a, b in (((x0, y0), (x0, y1)), ((x0, y1), (x1, y1)), ((x1, y1), (x1, y0)), ((x1, y0), (x0, y0))): kit.wall( a, b, top, top + 14, CAVEROCK, scale = 16 )
		x, y = (x0 + x1) / 2, (y0 + y1) / 2
		kit.quad( WHITE, (x0, y1, top + 14), (x1, y1, top + 14), (x1, y0, top + 14), (x0, y0, top + 14), glow = (0.55, 0.72, 0.95), solid = False, stops = 1, cell = 60 )
		kit.lamp( (x, y, top + 8), (1.5, 2.1, 2.9), 7, 130 )
		beam( (x, y, w), (x, y, top + 12), 14.4, 9, (0.10, 0.14, 0.18), (0.4, 1.45, 2.5) )
		# What grows over its edges : from all four, some of it long and most of it short.
		for i in range( 18 ):
			long, wide = chance.choice( (8, 11, 15, 22, 28) ) * chance.uniform( 0.85, 1.15 ), chance.uniform( 1.6, 3.6 )
			high = top + chance.uniform( 1, 9 )
			if i % 3:
				vx, vy = chance.choice( (x0 + 0.6, x1 - 0.6) ), chance.uniform( y0 + 4, y1 - 4 )
				a, b   = (vx, vy - wide), (vx, vy + wide)
			else:
				vx, vy = chance.uniform( x0 + 4, x1 - 4 ), chance.choice( (y0 + 0.6, y1 - 0.6) )
				a, b   = (vx - wide, vy), (vx + wide, vy)
			kit.hanging( VINES, ((*a, high - long), (*b, high - long), (*b, high), (*a, high)), normal = (0, 0, 1) )
	# The game draws and moves this itself, its waves and what floats on it too. It's of the kind that's under current :
	# who falls in is thrown out again. It looks as it does in Underground Dam, and here and there lightning lights it up
	# from just under its face. (That's the eels' there, but some 6 down : from 2 on there's nothing of it to be seen.)
	lines.append( 'water   0 133 %g 128 126 deadly lit %s' % (w + 0.9, LIT_AS) )
	for x, y in ((-34, 134), (22, 126), (36, 172), (-24, 164), (-4, 104), (48, 98)): effect( ELECTRIC, x, y, w + 0.9 - FLASHES_UNDER )
	for x, y in ((-14, 130), (14, 130), (-42, 190), (26, 168), (52, 180), (-52, 88), (52, 92)):
		kit.column( x, y, low, top, 3.1, BRICKS5, ASHLAR, sides = 10, band = GLYPH, under = y != 130 )      # (Those two are where the roof is open.)

	def landing( x0, y0, x1, y1, z1, wade = 11, behind = 0.0 ):
		"""Dry ground, its long side y0..y1 : steps go down from its front (-Y) into water he can stand in, that far. It all
		stands on a foot just under the water, that goes round its sides too (and behind it, so far). The raft catches on the
		low end of the steps' side walls and he gets off it there : beside them he went under before."""
		kit.box( ASHLAR, (x0, y0, low), (x1, y1, z1), top = FLOOR, camera = True )
		deep = (z1 - SHALLOW) * 1.3      # (Steeper, and he can't walk up.)
		kit.stairs( x0 + 1, x1 - 1, y0 - deep, y0, SHALLOW, z1, STEPS2, max( 3, int( (z1 - SHALLOW) / 1.4 ) ), cheeks = ASHLAR, foot = low, wide = 1.0 )
		aside = 4.5
		kit.box( ASHLAR, (x0 - aside, y0 - deep - wade, low), (x1 + aside, y1 + behind, SHALLOW), top = STEPS2, faces = 'tnsew' if behind else 'tsew', scale = 11 )

	# Where he comes in.
	with kit.turned( 0, 76, 0, 180 ): landing( -15, 0, 15, 6, z )
	for side in (-1, 1): kit.lamp( (side * 14, 80, z + 9), FIRELIGHT, 0.7, 50 )
	brazier( -12.4, 73, z, 0.8 )
	brazier( 12.4, 73, z, 0.8 )

	# In the east an island, and a disc of gold on the wall across from it : too far to reach but with the sling.
	with kit.turned( 33, 112, 0, -90 ): landing( -8, 0, 8, 16, DRY, 8, 4.5 )
	# (It comes out again as the sluice shuts.)
	medallion( 63.4, 112, DRY + 11, 270, 'gives sluice' )
	shot( 'sluice', (4, 106, w + 15), (0, 148, w + 4), 2.4, 'after 0.3 to', numbers( (2, 113, w + 12) ) )
	with kit.turned( 64, 112, DRY + 11, -90 ):      # (What it's set in.)
		cut_stone( ASHLAR, (-7, -0.6, -7), (7, 0.2, 7), 0.4, 'tbsew', 14, solid = False )
	for y in (102, 122): torch( 64, y, DRY + 11, (-1, 0), 0.9, 45 )

	# The wall, and its sluice.
	wall, thick = 146.0, 4.0
	for x0, x1 in ((-64, -9), (9, 64)): kit.box( MOSS, (x0, wall, low), (x1, wall + thick, w + 14), top = MOSS3, faces = 'tnsew', scale = 13 )
	for side in (-1, 1): kit.box( ASHLAR, (side * 11 - 2.4, wall - 1.5, low), (side * 11 + 2.4, wall + thick + 1.5, w + 19), top = GOLDTRIM, scale = 9 )
	with kit.model( [(0, wall + 2, w + 14, 0)] ) as number:
		for x0, x1 in ((-64, -14), (14, 64)):
			for i in range( 17 ):
				x = x0 + (i + 0.5) * (x1 - x0) / 17
				for y in (-1, 1): kit.tube( EDGE2, x + y * 0.7, y, 0, 3.6, 0.7, 0.05, sides = 4, solid = False, scale = 4, rows = 1, tint = (1.2, 1.1, 1.0) )
			kit.solid_box( (x0, -2, 0), (x1, 2, 3.0) )
	own( 'thorns', number )
	piece( 'thorns', 0, wall + 2, w + 14, 0, 'deadly aside' )
	with kit.model( [(0, wall + 2, w, 0)] ) as number:
		for i in range( 7 ): kit.box( GOLDTRIM, (-8.4 + 2.8 * i - 0.5, -0.5, -9), (-8.4 + 2.8 * i + 0.5, 0.5, 14), faces = 'tnsew', scale = 4, solid = False )
		for h in (-1.5, 4, 9.5): kit.box( EDGE2, (-9, -0.8, h), (9, 0.8, h + 1.2), faces = 'tbns', scale = 4, solid = False )
		kit.box( SUNSTONE, (-2.6, -1.1, 3), (2.6, 1.1, 8.2), faces = 'ns', fit = True, solid = False )
		kit.box( GOLDTRIM, (-2.6, -1.1, 3), (2.6, 1.1, 8.2), faces = 'tbew', scale = 4, solid = False )
		kit.solid_box( (-9, -0.8, -9), (9, 0.8, 14) )
	own( 'sluice', number )
	piece( 'sluice', 0, wall + 2, w, 0, 'when sluice move 0 0 -15.6 1.6 aside' )
	lines.append( 'signal  sluice lasts 22' )
	zone( 'sluice', (-9, wall - 7, low), (9, wall + thick + 7, z + 10), when = 'sluice' )          # (Not while he's in it.)
	zone( 'sluice', (-64, wall - 7, low), (64, 196, top), when = 'dam' )                            # He's done in there : it lets him out.

	# In the north an island before a wall with cracks in it : as far as he throws his TNT. Behind that wall
	# there are bars, so nobody takes the hole for the way on.
	with kit.turned( -33, 172, 0, 90 ): landing( -8, 0, 8, 16, DRY, 8, 4.5 )
	piece( 'plug', -63.4, 172, DRY + 6.4, 0, 'by tnt gives dam until dam' )
	burst( 'dam', [('brick', -63, 172 - 4.1 + 4.1 * i, DRY + 2.0 + 4.4 * j) for i in range( 3 ) for j in range( 3 )], (17, 0), 6, (3, 15), w - 3, 9 )
	for h in (3, 9): effect( DUST, -62, 172, DRY + h, 'when dam for 0.6' )
	kit.room( (-78, 166, DRY), (-64, 178, DRY + 13), CAVEFLOOR, CAVEROCK, CAVEROCK, { 'e' : [(166, 178, DRY, DRY + 13)] }, scale = 12 )
	for i in range( 5 ): kit.box( EDGE2, (-66.6, 167.1 + 2.2 * i, DRY), (-65.6, 168.1 + 2.2 * i, DRY + 13), faces = 'nsew', scale = 4, solid = False )
	for h in (3.4, 9.2): kit.box( EDGE2, (-66.8, 166, DRY + h), (-65.0, 178, DRY + h + 1.0), faces = 'tbe', scale = 4, solid = False )
	kit.solid_box( (-66.8, 166, DRY), (-65.4, 178, DRY + 13), HARRY_ONLY )
	with kit.model( [(-62, 172, DRY, 90)] ) as number:
		with kit.turned( 0, 0, 0, 90 ):   # Seen from +X.
			curtain( -5.9, 5.9, 5.4, 0, 12.8, 9 )
	own( 'torrent', number )
	piece( 'torrent', -64, 172, DRY, 0, 'when dam aside' )
	torch( -64, 162, DRY + 9, (1, 0), 0.8, 45 )
	torch( -64, 182, DRY + 9, (1, 0), 0.8, 45 )

	# The way out in the west, between two faces that wake when it opens.
	with kit.turned( -46, 110, 0, 90 ): landing( -12, 0, 12, 18, z )
	with kit.model( [(-65.2, 110, z, 90)] ) as number:
		kit.box( SUNBLOCK, (-12.4, -1.1, 0), (12.4, 1.1, 20.2), scale = 12, fit = True )
	own( 'watergate', number )
	with kit.turned( -65.2, 110, z, 90 ): piece( 'watergate', 0, 0, 0, 0, 'when dam after 1.6 move 0 0 -20.4 3.2 aside' )
	shot( 'dam', (-22, 122, z + 13), (-65, 110, z + 10), 3.2, 'after 1.3 to', numbers( (-28, 119, z + 11) ) )
	for y in (91, 129):
		with kit.turned( -63.4, y, z + 9.5, 90 ): mask( (0, 0, 0), 9.4, 10.0, 2.4, 22, 0.6 )
		piece( 'bigfire', -61.4, y, z + 16, 90, 'when dam aside' )      # (Its glow along the wall, not into it.)
		kit.box( ASHLAR, (-64, y - 5.5, z + 15), (-58.8, y + 5.5, z + 16), faces = 'tbnse', scale = 5, solid = False )
	# The back : a fall of water, and an idol behind it.
	curtain( -13, 13, 184, w, top, 15 )
	kit.box( MOSS3, (-9, 187, low), (9, 196, DRY), top = FLOOR, scale = 11 )
	kit.box( MOSS3, (-9, 176, low), (9, 187, SHALLOW), top = STEPS2, faces = 'tsew', scale = 11 )
	idol( 4, 0, 193, DRY )
	for i in range( 8 ): bush( chance.uniform( -62, -58 ), chance.choice( (100, 101, 119, 120) ), z, chance.uniform( 2.5, 4 ) )


# --------------------------------------------------------------------------------
# G. West : the wheel, and the long way down.
# --------------------------------------------------------------------------------

WHEEL = (-140.0, 120.0)
WHEELS = [LOWER - 2.5 - 9 * i for i in range( 5 )]   # How high its slabs are : he gets up again, too.
SHELF = LOWER - 46
SLOPE = 30.0 / 180.0          # The boulder's corridor goes down from y 80 to its end.
RUN_END = -262.0
CAVERN  = -174.0              # The crystal cavern's floor, where it ends.
CORNER  = -102.0              # Where the way back turns towards the well.
BOULDER_SPEED = 36.0          # Who's good at it gets through in 8.4 s : it's there a second after him.


IN_PILLAR, PILLAR = 216, 8.0      # Which way the pillar's opening looks (degrees) : one sees it only on the way round. And how thick the pillar is.


def in_pillar( out ):
	"""In the middle of what's in the pillar, that far towards its opening."""
	x, y, _ = round_well( out, IN_PILLAR )
	return WHEEL[0] + x, WHEEL[1] + y


def pillar( x, y, low, top, floor, high ):
	"""The wheel's pillar, and a room in it that's open on one side, four of its twenty stones wide."""
	sides, first, inner = 20, 10, PILLAR - 1.5       # (The opening : from its tenth stone on.)
	def shell( r, z0, z1, a, b, inside = False ):
		rows   = max( 1, math.ceil( (z1 - z0) / 9 ) )
		around = [2 * math.pi * i / sides for i in range( a, b + 1 )]
		points = [(x + r * math.cos( t ), y + r * math.sin( t ), z0 + (z1 - z0) * j / rows) for j in range( rows + 1 ) for t in around]
		places = [(i / 5, (z0 + (z1 - z0) * j / rows - low) / 14) for j in range( rows + 1 ) for i in range( a, b + 1 )]
		ways   = [(math.cos( t ) * (-1 if inside else 1), math.sin( t ) * (-1 if inside else 1), 0) for j in range( rows + 1 ) for t in around]
		n      = b - a + 1
		faces  = [t for j in range( rows ) for i in range( b - a ) for k in (j * n + i,) for t in ((k, k + 1, k + n + 1), (k, k + n + 1, k + n))]
		kit.add( BRICKS4, points, places, [(p, r, q) for p, q, r in faces] if inside else faces, normals = ways )
	last = first + 4
	shell( PILLAR, low, floor, 0, sides )
	shell( PILLAR, floor, floor + high, last - sides, first )
	shell( PILLAR, floor + high, top, 0, sides )
	shell( inner, floor, floor + high, last - sides, first, inside = True )
	for z, down, shader in ((floor, False, FLOOR), (floor + high, True, ASHLAR)):
		kit.disc( shader, x, y, z, inner, sides, down = down, scale = 11 )
		kit.disc( shader, x, y, z, PILLAR, 4, inner, 11, down, a0 = first * 18, a1 = last * 18 )
	with kit.turned( x, y, floor, IN_PILLAR - 90 ):      # Its door frame, a plain one : from the front it's seen soon enough.
		half, edge = PILLAR * math.sin( math.radians( 36 ) ), PILLAR * math.cos( math.radians( 36 ) )
		for side in (-1, 1): cut_stone( ASHLAR, (min( side * (half - 0.7), side * (half + 1.0) ), edge - 1.9, 0), (max( side * (half - 0.7), side * (half + 1.0) ), edge + 0.7, high), 0.25, 'tnsew', 6 )
		cut_stone( GOLDTRIM, (-half - 1.4, edge - 0.4, high - 0.3), (half + 1.4, PILLAR + 0.6, high + 1.5), 0.25, 'tbnew', 4, solid = False )
		cut_stone( ASHLAR, (-half - 0.6, edge - 0.4, -1.6), (half + 0.6, PILLAR + 0.5, -0.12), 0.25, 'tbnew', 6, solid = False )


LEVERS = ((-179.0, 120), in_pillar( -3.4 ), (-140, 159.0))        # In the order one comes to them.


def lever_lights( levers ):
	"""Over the way out of the wheel's room, in its lintel : a sun for each of its levers, that shines while that one is
	over. (So low that who stands before the door sees them : it goes down behind the lintel.)"""
	h, y = SUNS_HIGH, -1.0
	with kit.turned( -115, 80, SHELF, 180 ):
		cut_stone( ASHLAR, (-11.6, y, h - 2.5), (11.6, 1.0, h + 2.5), 0.3, 'tbnsew', 11 )
		for z0, z1 in ((h - 2.9, h - 2.3), (h + 2.3, h + 2.9)): cut_stone( GOLDTRIM, (-11.9, y - 0.4, z0), (11.9, 0.4, z1), 0.2, 'tbnsew', 4, solid = False )
		for x, name in zip( SUNS, levers ):
			piece( 'sunring', x, y, h, 0, 'aside' )
			piece( 'sundark', x, y, h, 0, 'until %s aside' % name )
			piece( 'sunlit',  x, y, h, 0, 'from %s aside' % name )


def wheel():
	"""Down round a pillar, over thorns. The way out has three levers, and a light over it for each : two of them are on
	ledges of the walls, for who gets off the slabs at the right time, the third is in the pillar itself."""
	x, y = WHEEL
	z, low, top = LOWER, LOWER - 62, LOWER + 34
	bands = ((z - 4, z - 1, ASHLAR, 9), (z - 30, z - 25, GLYPH, 11), (z + 14, z + 19, GLYPH, 11))
	with kit.turned( -64, 110, z, 90 ): kit.tunnel( (-12, 0, 0), (12, 34, 20), floor = FLOOR, wall = ASHLAR, ceiling = ASHLAR )
	kit.room( (-182, 80, low), (-98, 162, top), CAVEFLOOR, ASHLAR, ASHLAR, { 'e' : [(98, 122, z, z + 20)], 's' : [(-124, -106, SHELF, SHELF + 17)] }, bands, 14 )
	kit.box( ASHLAR, (-113, 98, z - 5), (-98, 122, z), top = FLOOR, faces = 'tbnsew', scale = 11 )
	# The pillar it all goes round, broken off at the top.
	pillar( x, y, low, z + 4, WHEELS[2], 13.0 )      # (So high that he can jump in there.)
	kit.disc( SUNSTONE, x, y, z + 4, 8, 20, whole = True )
	for h in (z - 48, z - 32, z - 4):
		kit.tube( GOLDTRIM, x, y, h - 1.5, h + 1.5, 8.5, sides = 20, scale = 6, solid = False )
		for rim, down in ((h + 1.5, False), (h - 1.5, True)): kit.disc( GOLDTRIM, x, y, rim, 8.5, 20, 7.8, 6, down, rings = 1, solid = False )
	idol( 5, x, y, z + 4 )
	for i, h in enumerate( WHEELS ):
		for k in range( 2 ): piece( 'slab', x, y, h, 0, 'orbit 21 %d phase %g' % (16 if i % 2 == 0 else -14, (0.5 * k + 0.13 * i) % 1) )
	# The three levers. (Once the way's open they stay as they are.)
	def pull( name, sx, sy, h, turn, light = (1.6, 1.1, 0.4) ):
		lever( sx, sy, h, turn, name, 'until opened' )
		kit.lamp( (sx, sy, h + 5), light, 0.8, 28, harry = False )
	def ledge( name, a, b, c, d, h, sx, sy ):
		kit.box( ASHLAR, (a, b, h - 4), (c, d, h), top = FLOOR, faces = 'tbnsew', scale = 11 )
		kit.box( GOLDTRIM, (a - 0.3, b - 0.3, h - 3), (c + 0.3, d + 0.3, h - 1.6), faces = 'tbnsew', scale = 4, solid = False )
		pull( name, sx, sy, h, 0 if d - b < 12 else 90 )
	pull( 'lever2', *LEVERS[1], WHEELS[2], IN_PILLAR + 90, (0.75, 0.33, 0.08) )
	kit.lamp( (*in_pillar( 1.0 ), WHEELS[2] + 8.5), (0.6, 0.25, 0.06), 1.0, 40 )      # (It shines out of there.)
	ledge( 'lever1', -182, 112, -172, 128, WHEELS[1], *LEVERS[0] )
	ledge( 'lever3', -148, 152, -132, 162, WHEELS[3], *LEVERS[2] )
	for a, b, turn, h in ((-181.7, 120, 90, WHEELS[1]), (-140, 161.7, 0, WHEELS[3])):
		with kit.turned( a, b, h, turn ): panel( SUNSTONE, (-5, 0), (5, 0), 7.5, 17.5 )
	kit.box( ASHLAR, (-128, 80, SHELF - 5), (-102, 92, SHELF), top = FLOOR, faces = 'tbnsew', scale = 11 )
	lines.append( 'signal  opened when lever1 when lever2 when lever3' )
	lever_lights( ('lever1', 'lever2', 'lever3') )
	piece( 'gate', -115, 78.6, SHELF, 0, 'when opened after 1.4 move 0 0 -17.6 2.5 aside' )
	shot( 'opened', (-107, 121, SHELF + 14), (-115, 80, SHELF + 11), 3.2, 'after 0.8 to', numbers( (-109, 116, SHELF + 13) ) )
	with kit.model( [(x, y, low, 0)] ) as number:
		for i in range( 9 ):
			for j in range( 9 ):
				if abs( i - 4 ) < 2 and abs( j - 4 ) < 2: continue
				kit.tube( EDGE2, -38 + 9.4 * i, -36 + 9.0 * j, 0, 9, 1.5, 0.05, sides = 4, solid = False, scale = 4, rows = 1, tint = (1.5, 1.2, 1.0) )
		kit.solid_box( (-42, -40, 0), (42, 41, 7) )
	own( 'spikes2', number )
	piece( 'spikes2', x, y, low, 0, 'deadly aside' )
	kit.quad( LAVA, (-182, 80, low + 0.4), (-98, 80, low + 0.4), (-98, 162, low + 0.4), (-182, 162, low + 0.4), scale = 22, glow = (0.75, 0.38, 0.2), stops = 0, solid = False, cell = 60 )
	for a, b, out in ((-182, 100, (1, 0)), (-182, 142, (1, 0)), (-98, 90, (-1, 0)), (-98, 140, (-1, 0)), (-160, 162, (0, -1)), (-120, 162, (0, -1)), (-160, 80, (0, 1))):
		torch( a, b, z + 8, out, 1.0, 65 )
	for a, b, out in ((-182, 106, (1, 0)), (-155, 162, (0, -1)), (-98, 120, (-1, 0)), (-155, 80, (0, 1)), (-101, 80, (0, 1))):
		torch( a, b, z - 34, out, 1.0, 65 )
	kit.lamp( (x, y - 22, low + 6), (4.2, 1.1, 0.2), 6, 75 )
	kit.lamp( (x, y + 22, low + 6), (4.2, 1.1, 0.2), 6, 75 )


def slope_z( y ):
	return SHELF - (80 - y) * SLOPE


GAPS = ((-8, -17), (-70, -82), (-148, -160), (-206, -223))      # In the corridor's floor.
WALLS = ((-44, -151, -129, 3.4), (-104, -151, -137, 13), (-122, -143, -129, 13), (-182, -151, -138, 13), (-242, -151, -138, 13))   # Across it : where, from, to, how high.


DOOR_WAITS, DOOR_TAKES = 0.4, 1.7            # The stone face before it : how long until it goes down, and how long that takes.
SHOT_LASTS = DOOR_WAITS + DOOR_TAKES + 1.5   # The look at it, and at the ball that comes out.
BOULDER_FROM, BOULDER_WAITS = 60, 0.4       # When it's where : as if it had stood there that long as he can run again, and then gone at its speed.
BOULDER_CUT, BOULDER_ROLLS  = 61.4, 10.0    # Where it really is then, and how fast it's rolling already. It has caught up with that by
BOULDER_GATHERS = 1.0                       # so many seconds : before it could get to anyone.
BOULDER_TO  = RUN_END + 8.0                 # Where it's stuck in the end : against the two pillars it doesn't fit through.
CAVERN_ROOM = ((-168, -326, CAVERN - 2), (-84, -264, CAVERN + 30))      # He's past it there.


def boulder_at( y ):
	"""How long after he can run it's there, in seconds."""
	return BOULDER_WAITS + (BOULDER_FROM - y) / BOULDER_SPEED


def boulder():
	x = WHEEL[0]
	# From the wheel, beside the corridor, and into it from the side.
	with kit.turned( -115, 80, 0, 180 ):
		kit.tunnel( (-9, 0, SHELF), (9, 44, SHELF + 18), drop = 44 * SLOPE, floor = ASHLAR, ceiling = ASHLAR, scale = 11 )
	def side( px, y0, y1, facing, z_up = 18.0, shader = BRICKS7 ):
		"""A wall along the slope : facing +1, it's seen from +X."""
		a, b = (y0, y1) if facing > 0 else (y1, y0)      # From left to right.
		kit.quad( shader, (px, a, slope_z( a )), (px, b, slope_z( b )), (px, b, slope_z( b ) + z_up), (px, a, slope_z( a ) + z_up) )
	sill( -124, -106, 79.6, SHELF )
	kit.quad( ASHLAR, (-124, 79.8, SHELF + 16.9), (-106, 79.8, SHELF + 16.9), (-106, 79.8, SHELF + 18), (-124, 79.8, SHELF + 18), scale = 11, solid = False )      # (Its ceiling's a little higher than the door.)
	side( -106, 36, 80, -1 )
	side( -124, 55, 80, 1 )
	kit.quad( BRICKS7, (-106, 36, slope_z( 36 )), (-129, 36, slope_z( 36 )), (-129, 36, slope_z( 36 ) + 18), (-106, 36, slope_z( 36 ) + 18) )
	kit.quad( BRICKS7, (-129, 55, slope_z( 55 )), (-124, 55, slope_z( 55 )), (-124, 55, slope_z( 55 ) + 18), (-129, 55, slope_z( 55 ) + 18) )
	kit.quad( ASHLAR, (-129, 36, slope_z( 36 )), (-124, 36, slope_z( 36 )), (-124, 55, slope_z( 55 )), (-129, 55, slope_z( 55 )), scale = 11 )
	kit.quad( ASHLAR, (-129, 55, slope_z( 55 ) + 18), (-124, 55, slope_z( 55 ) + 18), (-124, 36, slope_z( 36 ) + 18), (-129, 36, slope_z( 36 ) + 18) )
	# The corridor, with holes in its floor.
	y0, y1 = 79.7, RUN_END
	edges = [y0] + [y for gap in GAPS for y in gap] + [y1]
	for a, b in zip( edges[::2], edges[1::2] ):
		kit.quad( SCORPION, (-151, b, slope_z( b )), (-129, b, slope_z( b )), (-129, a, slope_z( a )), (-151, a, slope_z( a )), scale = 11 )
	for a, b in GAPS:
		za, zb = slope_z( a ), slope_z( b )
		kit.quad( CAVEROCK, (-151, a, za - 16), (-129, a, za - 16), (-129, a, za), (-151, a, za) )
		kit.quad( CAVEROCK, (-129, b, za - 16), (-151, b, za - 16), (-151, b, zb), (-129, b, zb) )
		for px, facing in ((-151, 1), (-129, -1)):
			kit.quad( CAVEROCK, *(((px, b, za - 16), (px, a, za - 16), (px, a, za), (px, b, zb)) if facing > 0 else ((px, a, za - 16), (px, b, za - 16), (px, b, zb), (px, a, za))) )
		kit.lamp( (-140, (a + b) / 2, za - 10), (3.6, 1.1, 0.25), 2.5, 50 )
		for y in ((a + b) / 2,) if a - b < 10 else (a - 4.6, b + 4.6): piece( 'embers', -140, y, za - 14, 0, 'deadly aside' )
		kit.quad( CAVEFLOOR, (-151, b, za - 16), (-129, b, za - 16), (-129, a, za - 16), (-151, a, za - 16), solid = False )
	with kit.model( [] ) as number:
		kit.quad( LAVA, (-11, -4.6, 0), (11, -4.6, 0), (11, 4.6, 0), (-11, 4.6, 0), glow = (0.9, 0.55, 0.35), solid = False, scale = 14 )
		kit.solid_box( (-11, -4.6, -1), (11, 4.6, 1) )
	own( 'embers', number )
	# What's in the way : old walls, that the boulder goes through.
	shapes = {}
	for y, xa, xb, high in WALLS:
		wide, z = xb - xa, slope_z( y )
		if (wide, high) not in shapes:
			shapes[wide, high] = 'block%d' % len( shapes )
			with kit.model( [((xa + xb) / 2, y, z, 0)] ) as number:
				kit.box( ASHLAR if high < 5 else FACEBLOCK, (-wide / 2, -1.6, -1), (wide / 2, 1.6, high), top = MOSS2, scale = 9, fit = high > 5 and (0.5, 0, 1, 1) )
				kit.box( ASHLAR, (-wide / 2 - 0.2, -2.0, high - 1.2), (wide / 2 + 0.2, 2.0, high + 0.3), top = MOSS2, faces = 'tbnsew', scale = 5 )
			own( shapes[wide, high], number )
		piece( shapes[wide, high], (xa + xb) / 2, y, z, 0, 'until chase after %.2f' % (boulder_at( y ) - 9.4 / BOULDER_SPEED) )
		kit.lamp( (-140, y + 6, z + 14), (1.0, 0.55, 0.2), 1.0, 30 )
	kit.quad( ASHLAR, (-151, y0, slope_z( y0 ) + 24), (-129, y0, slope_z( y0 ) + 24), (-129, y1, slope_z( y1 ) + 24), (-151, y1, slope_z( y1 ) + 24), scale = 12 )
	side( -151, y1, y0, 1, 24 )
	side( -129, 55, y0, -1, 24 )
	side( -129, y1, 36, -1, 24 )
	kit.quad( BRICKS7, (-129, 55, slope_z( 55 ) + 18), (-129, 36, slope_z( 36 ) + 18), (-129, 36, slope_z( 36 ) + 24), (-129, 55, slope_z( 55 ) + 24), solid = False )
	kit.quad( BRICKS7, (-151, y0, slope_z( y0 )), (-129, y0, slope_z( y0 )), (-129, y0, slope_z( y0 ) + 24), (-151, y0, slope_z( y0 ) + 24) )
	for y in (66, 20, -30, -60, -94, -134, -170, -196, -232, -254):
		torch( -151, y, slope_z( y ) + 9, (1, 0), 0.95, 52 )
	# What waits in it : a ball of stone behind a face.
	with kit.model( [(x, 69, slope_z( 69 ) + 9.6, 0)] ) as number:
		kit.ball( GREYROCK, 0, 0, 0, 9.4, sides = 16, rows = 10, lumps = 0.05, scale = 10 )
	own( 'boulder', number )
	# One sees the face go down into the floor and the ball come out from behind it (shot), then it's after him.
	# (It gathers speed all through the shot, and goes on at the same speed from the same place after it : it never stops.)
	seconds = 2 * (69 - BOULDER_CUT) / BOULDER_ROLLS                 # From rest to the cut.
	longer  = 0.4                                                    # (Its move goes on past the cut : no tick is without one.)
	out     = BOULDER_CUT - 69 - longer * BOULDER_ROLLS
	piece( 'boulder', x, 69, slope_z( 69 ) + 9.7, 0, 'until chase when run after %.3f move 0 %g %.4f %.3f steady gathers 0 %.3f rolls 9.4 aside' % (SHOT_LASTS - seconds, out, out * SLOPE, seconds + longer, seconds) )
	far  = BOULDER_TO - BOULDER_CUT
	late = boulder_at( BOULDER_TO )
	assert abs( boulder_at( BOULDER_CUT - BOULDER_GATHERS * (BOULDER_ROLLS + BOULDER_SPEED) / 2 ) - BOULDER_GATHERS ) < 0.001
	piece( 'boulder', x, BOULDER_CUT, slope_z( BOULDER_CUT ) + 9.7, 0, 'from chase when chase move 0 %g %.4f %.3f steady gathers %.4f %g rolls 9.4 deadly spent aside' % (far, far * SLOPE, late, BOULDER_ROLLS / BOULDER_SPEED, BOULDER_GATHERS) )
	# There it stays, for good once he's in the cavern : only a big stone in the way by then, and what it brought down with it
	# shuts the corners it leaves. (Nobody gets back up.)
	stops = late
	with kit.model( [(x, BOULDER_TO, slope_z( BOULDER_TO ), 0)] ) as number:
		for px, py, h, r in ((-9.3, 1.5, 1.2, 2.3), (-8.6, -3.6, 0.8, 1.6), (9.0, 0.6, 1.4, 2.6), (8.3, -4.2, 0.7, 1.5), (9.6, -2.6, 3.9, 1.5)): kit.ball( GREYROCK, px, py, h, r, sides = 7, rows = 5, lumps = 0.35, scale = 8, seed = int( px * 3 + 40 ), solid = False )
		kit.solid_box( (-11, -1.5, -1), (11, 1.5, 24), HARRY_ONLY )
	own( 'wedge', number )
	piece( 'wedge', x, BOULDER_TO, slope_z( BOULDER_TO ), 0, 'from chase after %.2f aside' % stops )
	for side_x, h in ((-7, 3), (7, 3), (0, 14)): effect( DUST, x + side_x, BOULDER_TO - 6, slope_z( BOULDER_TO ) + h, 'when chase after %.2f for 0.6' % stops )
	shot( 'run', (-132, -2, slope_z( -2 ) + 9), (-140, 58, slope_z( 58 ) + 9), SHOT_LASTS, 'to', numbers( (-133, 4, slope_z( 4 ) + 9) ), 'then chase' )
	for side_x in (-9, 9): effect( DUST, x + side_x, 56.5, slope_z( 56.5 ) + 0.5, 'when run after %g for 0.4' % DOOR_WAITS )
	kit.lamp( (x, 44, slope_z( 44 ) + 17), (3.0, 1.6, 0.6), 2.0, 50 )
	# (It's nearer to him than the camera likes to be.)
	lines.append( 'closeup %s 17' % box_of( (-152, RUN_END - 2, -200), (-128, 60, -90) ) )
	with kit.model( [(x, 59, slope_z( 59 ), 0)] ) as number:
		kit.box( FACEBLOCK, (-11.1, -1, -1), (11.1, 1, 24.5), fit = (0.5, 0, 1, 1) )
	own( 'facade', number )
	# (Who has seen it before, or skips it, is chased at once : then it's just not there any more, or the ball would be in it.)
	piece( 'facade', x, 58.3, slope_z( 58.3 ), 0, 'when run after %g until chase move 0 0 -25.8 %g aside' % (DOOR_WAITS, DOOR_TAKES) )
	# What it slides in : a slot in the floor between two sills, posts and a lintel before it.
	low, over = slope_z( 58.3 ), slope_z( 56.4 )
	kit.quad( WHITE, (x - 11, 57.2, low + 0.12), (x + 11, 57.2, low + 0.12), (x + 11, 59.4, low + 0.12), (x - 11, 59.4, low + 0.12), glow = (0.012, 0.009, 0.006), stops = 0, solid = False, cell = 60 )
	for ya, yb in ((56.3, 57.2), (59.4, 60.2)): cut_stone( ASHLAR, (x - 11, ya, low - 1), (x + 11, yb, low + 0.3), 0.12, 'tsn', solid = False )
	for side_x in (-1, 1): cut_stone( ASHLAR, (min( x + side_x * 9.9, x + side_x * 11 ), 55.6, over - 0.5), (max( x + side_x * 9.9, x + side_x * 11 ), 57.2, over + 24), 0.25, 'sew', 9, solid = False )
	cut_stone( ASHLAR, (x - 11, 55.3, over + 21.6), (x + 11, 57.2, over + 24.6), 0.3, 'bs', 9, solid = False )
	zone( 'run', (-151, 6, -160), (-129, 33, -100) )
	# (Back at an earlier flag it all begins again. Not once he has got through.)
	zone( 'safe', *CAVERN_ROOM )
	for signal in ('run', 'chase'): lines.append( 'signal  %s again until safe' % signal )


def crystal( x, y, z, long, r, lean, turn, color = (0.55, 0.85, 1.25), spin = 0.0 ):
	"""Six sides and a point, leaning over that way (degrees)."""
	a, b = math.radians( lean ), math.radians( turn )
	up     = np.array( (math.sin( a ) * math.cos( b ), math.sin( a ) * math.sin( b ), math.cos( a )) )
	across = np.cross( up, (0.31, 0.95, 0.05) ); across /= np.linalg.norm( across )
	other  = np.cross( up, across )
	spin   = math.radians( spin )
	across, other = across * math.cos( spin ) + other * math.sin( spin ), other * math.cos( spin ) - across * math.sin( spin )
	foot   = np.array( (x, y, z), float ) - up * r
	ring   = lambda along, wide: [foot + up * along + (across * math.cos( math.pi / 3 * i ) + other * math.sin( math.pi / 3 * i )) * wide for i in range( 7 )]
	low, high, tip = ring( 0, r ), ring( long * 0.78, r * 0.86 ), foot + up * long
	for i in range( 6 ):
		light = 0.55 + 0.45 * abs( math.sin( i * 1.7 + turn ) )
		points = [low[i], low[i + 1], high[i + 1], high[i], tip]
		kit.add( ICE, points, [(i * 0.4, long / 9), (i * 0.4 + 0.4, long / 9), (i * 0.4 + 0.4, 0.2), (i * 0.4, 0.2), (i * 0.4 + 0.2, 0)], [(0, 1, 2), (0, 2, 3), (3, 2, 4)], tint = [c * light * 1.5 for c in color], solid = False, stops = 0.3 )


def crystal_face( wide, z0, z1, y, seed ):
	"""A wall of crystals to climb, seen from -Y : what his pickaxes hold is flat, at y, and none of them stands
	out farther than his hands."""
	wild, deep = random.Random( seed ), 1.9
	kit.quad( ICE, (-wide, y + deep, z0), (wide, y + deep, z0), (wide, y + deep, z1), (-wide, y + deep, z1), scale = 12, solid = False, tint = (0.35, 0.55, 0.9), stops = 0 )
	# (One sees through it, and out of the level where nothing's behind : rock, blue as deep ice is, a little farther in on all sides.)
	low, back, tint = z0 - 0.5, y + deep + 0.3, (0.42, 0.62, 1.05)
	kit.quad( CAVEROCK, (-wide - 0.2, back, low), (wide + 0.2, back, low), (wide + 0.2, back, z1 - 0.05), (-wide - 0.2, back, z1 - 0.05), scale = 9, solid = False, tint = tint )
	for side in (-1, 1): kit.quad( CAVEROCK, *(((side * (wide + 0.2), back if (k == 0) == (side < 0) else y - 0.05, h) for k, h in ((0, low), (1, low), (1, z1 - 0.05), (0, z1 - 0.05)))), scale = 9, solid = False, tint = tint, both = True )
	kit.quad( CAVEROCK, (-wide - 0.2, back, z1 - 0.05), (wide + 0.2, back, z1 - 0.05), (wide + 0.2, y, z1 - 0.05), (-wide - 0.2, y, z1 - 0.05), scale = 9, solid = False, tint = tint )
	kit.quad( CAVEROCK, (-wide - 0.2, y - 0.05, z0 - 0.02), (wide + 0.2, y - 0.05, z0 - 0.02), (wide + 0.2, back, z0 - 0.02), (-wide - 0.2, back, z0 - 0.02), scale = 9, solid = False, tint = tint )
	for side in (-1, 1): kit.quad( ICE, *(((side * wide, y + deep * (0 if (k == 0) == (side < 0) else 1), h) for k, h in ((0, z0), (1, z0), (1, z1), (0, z1)))), scale = 12, solid = False, tint = (0.5, 0.75, 1.1), stops = 0 )
	# (Its top is the floor over it, from y on : two of them in nearly one place flickered.)
	across, step = round( 2 * wide / 2.5 ), 5.2
	for j in range( int( (z1 - z0) / step ) ):
		for i in range( across ):
			r     = wild.uniform( 1.5, 2.1 )
			long  = min( wild.uniform( 6.5, 10.5 ), z1 - z0 - j * step - 0.2 )
			x     = max( r - wide, min( wide - r, (i + 0.5 + 0.5 * (j % 2) + wild.uniform( -0.25, 0.25 )) * 2 * wide / across - wide ) )
			crystal( x, y + r - wild.uniform( 0.1, 0.75 ), z0 + j * step + 1.0, long, r, wild.uniform( 0, 13 ), wild.choice( (0, 180) ), wild.choice( ((0.6, 0.9, 1.3), (0.5, 0.8, 1.25), (0.7, 0.75, 1.3), (0.55, 1.05, 1.2)) ),
				spin = (i * 20 + j * 10) % 60 )      # (Not turned as those beside it : their sides would flicker where they touch.)
	kit.solid( [(-wide, y, z0), (wide, y, z0), (wide, y, z1), (-wide, y, z1)], [(0, 1, 2), (0, 2, 3)], CLIMBING )


def cavern():
	"""Where the boulder ends : between two pillars it doesn't fit through. A cavern of crystal, and
	the way on is up a face of it, with his pickaxes."""
	x, y, z, top = WHEEL[0], RUN_END, CAVERN, CAVERN + 54
	x0, x1, south = -168.0, -84.0, -326.0
	left, right = GALLERY - 11, GALLERY + 11
	mouth = slope_z( y )
	wall  = CAVEROCK
	kit.room( (x0, south, z), (x1, y, top), CAVEFLOOR, None, None )
	kit.wall( (x0, y), (x1, y), z, top, wall, [(-151 - x0, -129 - x0, z, mouth + 24), (left - x0, right - x0, z, DEEP + 20)], scale = 17 )
	# Its other walls and its roof are bent, as rock is.
	def rock( a, b, bulge, seed ):
		a, b = np.array( a, float ), np.array( b, float )
		n = np.array( ((b - a)[1], -(b - a)[0]) ) / np.linalg.norm( b - a )       # Into the cavern.
		rows = []
		for j in range( 8 ):
			t = j / 7
			rows.append( [(*(a + (b - a) * i / 9 + n * (bulge * t ** 2 + 3.5 * rough( i * 0.9, j * 0.8, seed = seed ) * math.sin( math.pi * i / 9 ))), z - 1 + (top - z + 1) * t) for i in range( 10 )] )
		kit.grid( wall, rows, scale = 17 )
	rock( (x0, south), (x0, y), 7, 51 )
	rock( (x1, south), (x0, south), 9, 52 )
	rock( (x1, y), (x1, south), 7, 53 )
	kit.grid( wall, [[(x0 + (x1 - x0) * i / 7, y - (y - south) * j / 6, top - 1 - 5 * abs( rough( i * 0.7, j * 0.7, seed = 54 ) ) * (0 < i < 7 and 0 < j < 6)) for i in range( 8 )] for j in range( 7 )][::-1], scale = 17, flat = True, both = True )
	kit.solid_quad( (x0, y, top), (x1, y, top), (x1, south, top), (x0, south, top) )
	# The end of the run.
	for side_ in (-1, 1): kit.box( ASHLAR, (x + side_ * 9 - 2.6, y - 4.5, z - 1), (x + side_ * 9 + 2.6, y + 1, mouth + 25), top = BLOCK2, scale = 10 )
	kit.stairs( -151, -129, y - 6, y, z, mouth, STEPS, 2 ) if mouth > z + 0.3 else None
	# The face he climbs.
	with kit.turned( GALLERY, 0, 0, 0 ): crystal_face( 11, z, DEEP, y - 0.3, 31 )
	kit.quad( FLOOR, (left, y - 0.3, DEEP), (right, y - 0.3, DEEP), (right, y, DEEP), (left, y, DEEP) )
	for side_, px in ((1, left), (-1, right)):
		for i, (h, long, r, lean) in enumerate( ((0, 17, 2.4, 10), (0, 10, 1.8, 28), (4, 8, 1.3, 50)) ): crystal( px - side_ * (1.5 + i), y - 2.0 - 1.4 * i, z + h, long, r, lean, 180 if side_ > 0 else 0 )
	wild = random.Random( 21 )
	for px, py, n in ((-160, -312, 7), (-92, -314, 7), (-126, -320, 6), (-161, -280, 5), (-91, -285, 6)):
		for i in range( n ): crystal( px + wild.uniform( -5, 5 ), py + wild.uniform( -5, 5 ), z, wild.uniform( 6, 22 ), wild.uniform( 1.0, 2.8 ), wild.uniform( 3, 38 ), wild.uniform( 0, 360 ), wild.choice( ((0.55, 0.85, 1.25), (0.75, 0.6, 1.25), (0.5, 1.1, 1.1)) ), spin = 17 * i )
		kit.solid_box( (px - 6, py - 6, z), (px + 6, py + 6, z + 40) )
		kit.lamp( (px, py, z + 12), (0.7, 1.3, 2.3), 2.5, 62 )
		effect( GLINT, px, py, z + 13 )
	for i in range( 26 ):   # And down from its roof.
		px, py = wild.uniform( x0 + 8, x1 - 8 ), wild.uniform( south + 8, y - 8 )
		crystal( px, py, top - 1, wild.uniform( 5, 17 ), wild.uniform( 0.8, 2.2 ), 180 + wild.uniform( -14, 14 ), wild.uniform( 0, 360 ) )
	kit.lamp( (GALLERY, y - 16, z + 22), (1.4, 2.2, 3.4), 3.0, 80 )
	kit.lamp( (-140, y - 16, z + 14), (2.2, 1.2, 0.5), 1.5, 50 )


def gallery():
	"""From the cavern back towards the well : webs, and what has come down from the roof."""
	left, right = GALLERY - 11, GALLERY + 11
	bands = ((0, 2.5, ASHLAR), (2.5, 14, BRICKS7), (14, 20, GOLDWALL))
	kit.tunnel( (left, RUN_END, DEEP), (right, -150, DEEP + 20), floor = FLOOR, wall = BRICKS7, ceiling = ASHLAR, bands = bands )
	for y in (-240, -200, -164):
		for px, out in ((left, 1), (right, -1)): torch( px, y, DEEP + 9, (out, 0), 0.8 )
	for y in (-226, -180):
		for px, a, b in ((left, y - 4.5, y + 4.5), (right, y + 4.5, y - 4.5)):
			panel( GOLDMONKEY if y > -200 else SUNSIGN, (px, a), (px, b), DEEP + 3.7, DEEP + 12.7 )
	# The web first : it has no other way past it. Then the rubble.
	piece( 'web', GALLERY, -226, DEEP, 0, 'by torch gives spun until spun after 0.9 aside' )
	piece( 'web_burning', GALLERY, -226, DEEP, 0, 'from spun until spun after 1.6 aside' )
	for i, (px, h) in enumerate( ((-7, 4), (6, 5), (0, 10), (-6, 15), (7, 16)) ): effect( WEBFIRES[i % 4], GALLERY + px, -226, DEEP + h, 'when spun for 1.2' )
	piece( 'rubble', GALLERY, -190, DEEP, 0, 'by tnt gives cleared until cleared aside' )
	burst( 'cleared', [(name, GALLERY + px, -190, DEEP + h) for name, px, _, h in heap_places( 22, 20, 5.0 )], (0, 13), 7, (0, 12), DEEP + 1.2, 10 )
	for px in (-6, 0, 6): effect( DUST, GALLERY + px, -190, DEEP + 7, 'when cleared for 0.6' )
	for i in range( 7 ): rubble( chance.uniform( left + 2, right - 2 ), -190 - chance.choice( (-1, 1) ) * chance.uniform( 5, 9 ), DEEP, chance.uniform( 1.2, 2.2 ), ROCK )
	# Round the corner.
	cut = CORNER - DOOR * math.sqrt( 2 )              # The last passage's mouth.
	kit.room( (left - 1.5, -150, DEEP), (CORNER, CORNER, DEEP + 30), FLOOR, BRICKS7, ASHLAR, { 's' : [(left, right, DEEP, DEEP + 20)], 'n' : [(cut, CORNER, DEEP, DEEP + 30)], 'e' : [(cut, CORNER, DEEP, DEEP + 30)] }, ((DEEP, DEEP + 2.5, ASHLAR, 6),) )
	torch( left - 1.5, -128, DEEP + 10, (1, 0) )


def last_passage():
	"""From there to the well's bottom : north east."""
	with kit.turned( 0, 0, 0, SOUTHWEST - 90 ):
		mouth = -CORNER * math.sqrt( 2 ) + DOOR
		kit.quad( BRICKS7, (DOOR, mouth, DEEP + 20), (-DOOR, mouth, DEEP + 20), (-DOOR, mouth, DEEP + 30), (DOOR, mouth, DEEP + 30) )
		# (Its floor ends in a corner, where that of the room before begins.)
		corner = -CORNER * math.sqrt( 2 )
		flat( FLOOR, (-DOOR, 70, DEEP), (DOOR, 70, DEEP), (DOOR, corner, DEEP), (-DOOR, corner, DEEP) )
		flat( FLOOR, (0, corner, DEEP), (DOOR, corner, DEEP), (DOOR, mouth, DEEP) )
		flat( FLOOR, (-DOOR, corner, DEEP), (0, corner, DEEP), (-DOOR, mouth, DEEP) )
		kit.tunnel( (-DOOR, 70, DEEP), (DOOR, mouth, DEEP + 20), wall = BRICKS7, ceiling = ASHLAR, bands = ((0, 2.5, ASHLAR), (2.5, 14, BRICKS7), (14, 20, GOLDWALL)) )
		for y in (90, 118):
			for side in (-1, 1): torch( side * DOOR, y, DEEP + 9, (-side, 0), 0.9 )
