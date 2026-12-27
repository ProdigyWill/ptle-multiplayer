"""The way out of The Drowned Sun : the water rises in the well, and what one climbs.

Up from its bottom in four stretches, one way only, by his items : the steps to the hanging ledge, and
its face of crystal (pickaxes); over the lower ledges, where a stone from the sling across the well
brings the next steps out; by the upper ones, where rocks shut a doorway (TNT); and from a last ledge in
the west on two vines right across the well, to stairs that come up before the altar.
"""
import math

from kit import CLIMBING
from sun_inside import crystal_face
from stonework import *
from sun_models import heap_places, medallion
from temple import *


HANG_LOW, HANG_HIGH = 198.75, 251.25          # The hanging ledges, over the south western door : from, to (degrees).
HANG, PERCH = DEEP + 36.0, DEEP + 60.0         # How high they are : before the crystal, and on top of it.
DISC = 172.0                                   # Where on the wall the disc is that brings steps out.
OUT = 71.0                                     # Where a step waits in the wall.
SWING_FROM, SWING_TO = 30.0, 38.0              # The ledges he swings from, in the west, and to, in the east.
SWINGS = (-21.0, 18.0)                         # Where between them the vines are, along X.


def rises():
	"""Every step that comes out of the wall : angle, height, seconds after what, what, what else."""
	first  = [(118 + 23 * i, DEEP + 7.2 * (i + 1), 0.3 + 0.12 * i, 'sun', '') for i in range( 4 )]
	inside = [(256 + 22 * i, PERCH + 3.5 * (i + 1), 0.6 + 0.12 * i, 'sun', '') for i in range( 5 )]                       # From the perch : they stay.
	second = [(113.7 + 18.94 * i, LOWER + 4.4 * (i + 1), 0.2 + 0.18 * i, 'bridge', '') for i in range( 8 )]                # To the upper ledges.
	last   = [(384 + 19.5 * i, UPPER + 7.5 * (i + 1), 0.3 + 0.12 * i, 'sun', 'crumble 1.4 4' if i % 3 == 1 else '') for i in range( 7 )]      # To the ledge in the west.
	return first, inside, second, last


def climb():
	for stretch in rises():
		for angle, z, after, signal, rest in stretch:
			x, y, _   = round_well( OUT, angle )
			dx, dy, _ = round_well( -16, angle )
			if rest:   # (One that gives way can't come out of the wall : it's just there, from then on.)
				x, y, _ = round_well( 55, angle )
				pieces.append( 'piece   slab %s from %s %s aside' % (numbers( (x, y, z, (angle - 90) % 360) ), signal, rest) )
			else: pieces.append( 'piece   step %s when %s after %.2f move %s 0.9 aside' % (numbers( (x, y, z, (angle - 90) % 360) ), signal, after, numbers( (dx, dy, 0) )) )
	# The hanging ledge, and the crystal over it with a perch on top.
	kit.ledge( 48, WELL, HANG, 4, HANG_LOW, HANG_HIGH, FLOOR, GLYPH, BLOCK2 )
	with kit.turned( 0, 0, 0, SOUTHWEST - 90 ):
		face, wide = 54.0, 11.0
		# (Stone behind the crystal, and the top of both : no two faces in one place.)
		kit.box( ASHLAR, (-wide, face + 1.9, HANG), (wide, WELL, PERCH), faces = 'ew', scale = 11, solid = False )
		kit.quad( FLOOR, (-wide, face, PERCH), (wide, face, PERCH), (wide, WELL, PERCH), (-wide, WELL, PERCH), scale = 11, solid = False )
		p = [(-wide, face, HANG), (wide, face, HANG), (wide, face, PERCH), (-wide, face, PERCH)]
		crystal_face( wide, HANG, PERCH, face, 32 )
		kit.solid( [(-wide, face, HANG), (-wide, WELL, HANG), (-wide, WELL, PERCH), (-wide, face, PERCH)], [(0, 2, 1), (0, 3, 2)] )
		kit.solid( [(wide, face, HANG), (wide, WELL, HANG), (wide, WELL, PERCH), (wide, face, PERCH)], [(0, 1, 2), (0, 2, 3)] )
		kit.solid_quad( (-wide, face, PERCH), (wide, face, PERCH), (wide, WELL, PERCH), (-wide, WELL, PERCH) )
		kit.lamp( (0, 44, HANG + 14), (0.8, 1.4, 2.2), 1.5, 40 )

	# Across the water from the lower ledge's end : the disc that brings the next steps out.
	x, y, _ = round_well( 59.6, DISC )
	medallion( x, y, LOWER + 5.6, DISC - 90, 'when sun gives bridge' )
	shot( 'bridge', (30, -14, LOWER + 18), (-34, 34, LOWER + 13), 2.8, 'after 0.2 to', numbers( (22, -12, LOWER + 20) ) )
	with kit.turned( 0, 0, 0, DISC - 90 ):
		cut_stone( ASHLAR, (-7, 59.6, LOWER - 1.6), (7, 62.5, LOWER + 12.6), 0.4, 'tbsew', 14, solid = False )
		for side in (-1, 1): torch( side * 9.2, 61.2, LOWER + 6, (0, -1), 0.8, 40 )

	# On the upper ledge a wall stands out over the well, with a doorway : rocks came down in it with the water.
	x, y, _ = round_well( 55.2, SPUR )
	piece( 'rocks', x, y, UPPER, SPUR - 90, 'by tnt from sun gives blasted until blasted aside' )
	with kit.turned( 0, 0, 0, SPUR - 90 ):      # Down into the well.
		burst( 'blasted', [(name, 0, 55.2 + along, UPPER + h) for name, along, _, h in heap_places( 11.4, 13, 3.8 )], (-4, -20), 6, (4, 15), UPPER - 62, 7 )
		for h in (3, 9): effect( DUST, 0, 54, UPPER + h, 'when blasted for 0.6' )
	with kit.turned( 0, 0, 0, SPUR - 90 ):
		z, back = UPPER, WELL - 0.1
		kit.box( ASHLAR, (-2.6, 40.5, z - 12), (2.6, 49.5, z + 24), faces = 'tbnsew', scale = 11 )                    # What's outside the ledge...
		kit.box( ASHLAR, (-2.6, 49.5, z + 13), (2.6, back, z + 24), faces = 'tbew', scale = 11 )                      # ...over the door...
		kit.box( ASHLAR, (-2.6, 60.9, z), (2.6, back, z + 13), faces = 'sew', scale = 11 )                             # ...beside it...
		kit.box( ASHLAR, (-2.6, 49.5, z - 12), (2.6, back, z - 4), faces = 'bew', scale = 11 )                        # ...and under it.
		kit.box( BLOCK2, (-2.0, 45.0, z - 18), (2.0, back, z - 12), faces = 'bsew', scale = 9, solid = False )
		kit.box( GLYPH, (-3.2, 39.9, z + 20), (3.2, back, z + 25.5), faces = 'tbsew', scale = 8, solid = False )
		kit.box( ASHLAR, (-3.1, 40.0, z - 13), (3.1, 50.0, z - 9), faces = 'tbnsew', scale = 5, solid = False )
		for side in (-1, 1):
			with kit.turned( side * 2.6, 45, z + 7.5, side * 90 ): mask( (0, 0, 0), 7.4, 8.4, 1.3 )
			kit.box( GOLDTRIM, (side * 2.9 - 0.5, 49.0, z + 12.6), (side * 2.9 + 0.5, 61.4, z + 14.6), faces = 'tbnsew', scale = 4, solid = False )


def rests( points, z ):
	"""What holds one of the fallen trees : at both ends a stone that was made for the well's low wall. It's bent as that is, goes
	over it and stands on both its sides, and the tree lies in it, tied down. In the north its tip is in the foot of the ring of stone."""
	points, WALL = np.array( points ), WELL + 1.65      # (Its middle.)
	for y in (points[1][1], points[5][1]):
		def at( along ): return [float( np.interp( along, points[:, 1], points[:, k] ) ) for k in (0, 2)]
		x, _   = at( y )
		out    = math.copysign( math.sqrt( WALL ** 2 - x * x ), y )         # (Where the wall is, there.)
		x, mid = at( out )
		angle  = math.degrees( math.atan2( out, x ) )
		wide   = (3.2 if y < 0 else 2.15) + 1.6
		for more, r0, r1, low, high in ((1.9, WELL - 0.9, WELL + 4.4, RIM - 1.0, RIM + 3.2), (0.0, WELL - 0.2, WELL + 3.6, RIM + 3.2, mid - 0.3)):
			half = math.degrees( (wide + more) / WALL )
			arc_stone( BLOCK_OUT2, angle - half, angle + half, r0, r1, low, high )
		for along in (-1.1, 0.0, 1.1):      # The ropes : round the tree, and down into the stone.
			cx, cz = at( out + along )
			ring( ROOT, (cx, out + along, cz), wide - 1.42, 0.3, 16, turn = 90 + 5 * along, round_as = 6 )
	x = points[6][0] + (points[7][0] - points[6][0]) * 4 / 7
	cut_stone( BLOCK_OUT2, (x - 3.2, 70.6, z - 3.3), (x + 3.2, 72.4, z + 2.5), 0.4, 'tbsew', 9 )
	ring( GOLDTRIM, (x - 0.02, 70.6, z), 2.15, 0.35, 16, turn = 90, round_as = 6 )


def crossing():
	"""The last of the way out : right across the well on two vines, from the ledge in the west to one in the east,
	where stairs go up to the altar. (Measured, proving_ground.py's chasm : from an edge he jumps to a vine some 19 away
	that ends at his feet, and a leap from one, with a double jump, goes 40.)"""
	for middle, z, near, half in ((180, SWING_FROM, 40, 26.25), (0, SWING_TO, 37, 18.75)):
		kit.ledge( near, WELL, z, 4, middle - half, middle + half, FLOOR, GLYPH, BLOCK2 )
		for angle in (-0.72 * half, 0, 0.72 * half):      # What carries it.
			with kit.turned( 0, 0, 0, middle + angle - 90 ):
				cut_stone( ASHLAR, (-2.2, near + 4, z - 8), (2.2, WELL, z - 4), 0.4, 'bsew', 9, solid = False )
				cut_stone( ASHLAR, (-1.8, near + 11, z - 13), (1.8, WELL, z - 8), 0.4, 'bsew', 9, solid = False )
		with kit.turned( 0, 0, 0, middle - 90 ):
			for side in (-1, 1):
				with kit.turned( 0, 0, 0, side * 15 ): torch( 0, WELL * math.cos( math.radians( 3.75 ) ), z + 9.5, (0, -1), 1.0, 55 )
	with kit.turned( 0, 0, 0, EAST - 90 ):
		kit.stairs( -8, 8, 46.4, 61.9, SWING_TO, RIM, STEPS, 8, 9, cheeks = BLOCK_OUT2, foot = SWING_TO )
	# Two trees fell over the well, long ago. The vines hang from them, and who's up there can run along them. In the south
	# they were sawn off just behind the wall, so that one can walk by.
	for x, lean, seed in ((SWINGS[0], 1.4, 1), (SWINGS[1], -1.2, 2)):
		z      = RIM + 5.3
		points = [(x - 1.75 * lean, -66.6, z + 0.25), (x - 1.6 * lean, -62, z + 0.3), (x - 0.4 * lean, -30, z + 0.5), (x, 0, z), (x + 0.6 * lean, 32, z + 0.4), (x + 1.8 * lean, 60, z + 0.2), (x + 2.2 * lean, 67, z), (x + 2.6 * lean, 74, z - 0.1)]
		thick  = (3.3, 3.2, 2.8, 2.6, 2.4, 2.1, 1.9, 1.7)
		limb( BARK, points, thick, 12, 5, scale = 11, sawn = TREERINGS, stands = True )
		rests( points, z )
		for i in range( 27 ): chance.random()      # (Its roots took so many : without them every tree that comes later would stand somewhere else.)
		for y, side, up in ((-44, 1, 0.8), (22, -1, 0.7), (47, 1, 0.9)):      # What's left of its branches : out to the sides, or they'd be in his way up there.
			limb( BARK, [(x, y, z), (x + side * 4.4, y + 1.6, z + 0.5 * up), (x + side * 8.0, y + 5.0, z + 2.4 * up)], (1.2, 0.8, 0.25), 8, 3, scale = 8 )
		ring( ROOT, (x, 0, z), 2.75, 0.42, 16, turn = 90, round_as = 6 )                    # The vine, round it.
		ring( ROOT, (x + 0.1, 0.8, z), 2.72, 0.36, 16, turn = 84, round_as = 6 )
		for i in range( 9 ):
			y = chance.choice( (-1, 1) ) * chance.uniform( 9, 52 )
			w, long = chance.uniform( 2.0, 4.0 ), chance.uniform( 6, 15 )
			side  = chance.choice( (-1.2, 1.2) )
			# (Out of the log's own side, at both its ends : it leans, and gets thinner.)
			(xa, za), (xb, zb) = [[float( np.interp( at, [p[1] for p in points], [p[k] for p in points] ) ) for k in (0, 2)] for at in (y - w, y + w)]
			kit.hanging( chance.choice( (MOSSVINE, VINES) ), ((xa + side, y - w, za - 1.5 - long), (xb + side, y + w, zb - 1.5 - long), (xb + 0.7 * side, y + w, zb - 0.9), (xa + 0.7 * side, y - w, za - 0.9)), normal = (0, 0, 0.7) )
		vine( x, 0, SWING_FROM + 25 )


# The water : from where, how far, in how many seconds. The first comes with his first step up; the others
# as he gets to the next ledges, and are there at once for who's put back at a flag. Who gets more than CLOSE over it has it
# come faster, up to so many times as fast : but on the ledges they begin at only once he's on his way up again (the last
# number : how far over where it began), as he runs round the well there, and has things to do. The last one stops over the
# last of the steps and under the ends of the vines : he can take his time on the ledge he swings from.
CLOSE  = 14.0
LAST   = SWING_FROM - 6.5
FLOODS = (('flood', DEEP - 3, 82, 31.0, 2.5, 0), ('flood2', LOWER - 50, 90, 37.0, 2.5, 53), ('flood3', UPPER - 62, LAST - (UPPER - 62), 36.1, 2.2, 65))


def flood():
	# (Shots hold it up, as all that's deadly.)
	with kit.model( [(0, 0, DEEP - 3, 0), (0, 0, LOWER - 6, 0)] ) as number:
		kit.disc( WHITE, 0, 0, -0.3, WELL + 0.3, 32, glow = (0.015, 0.08, 0.10), rings = 1 )
		kit.disc( CAUSTICS, 0, 0, 0, WELL + 0.3, 32, scale = 28, glow = (0.28, 0.44, 0.46), rings = 2, solid = False, through = True )
		for i in range( 8 ):   # Foam along the wall.
			with kit.turned( 0, 0, 0, 45 * i ): kit.quad( FOAM, (-24, WELL - 8, 0.4), (24, WELL - 8, 0.4), (25, WELL + 1, 1.2), (-25, WELL + 1, 1.2), coords = (0, 0, 4, 1), glow = (0.8, 0.9, 0.95), solid = False, through = True )
	own( 'flood', number )
	for signal, z, high, seconds, times, past in FLOODS:
		piece( 'flood', 0, 0, z, 0, 'from %s when %s move 0 0 %g %g steady chases %g %g %g deadly aside' % (signal, signal, high, seconds, CLOSE, times, past) )
		lines.append( 'signal  %s again' % signal )
	zone( 'flood', (-62, 18, DEEP + 5), (-18, 62, DEEP + 24), when = 'sun' )       # On the first steps.
	zone( 'flood', (-62, -62, HANG - 2), (62, 0, HANG + 20), when = 'sun' )
	zone( 'flood2', (-20, -62, LOWER - 1), (62, 62, LOWER + 22), when = 'sun' )
	zone( 'flood3', (-62, -62, UPPER - 1), (62, 0, UPPER + 22), when = 'bridge' )
