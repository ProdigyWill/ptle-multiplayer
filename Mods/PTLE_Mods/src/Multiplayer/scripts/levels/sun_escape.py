"""The way out of The Drowned Sun : the water rises in the well, and what one climbs.

Up from its bottom in four stretches, one way only, by his items : the steps to the hanging ledge, and
its face of crystal (pickaxes); over the lower ledges, where a stone from the sling across the well
brings the next steps out; and by the upper ones, where rocks shut a doorway (TNT), to the rim.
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


def rises():
	"""Every step that comes out of the wall : angle, height, seconds after what, what, what else."""
	first  = [(118 + 23 * i, DEEP + 7.2 * (i + 1), 0.3 + 0.12 * i, 'sun', '') for i in range( 4 )]
	inside = [(256 + 22 * i, PERCH + 3.5 * (i + 1), 0.6 + 0.12 * i, 'sun', '') for i in range( 5 )]                       # From the perch : they stay.
	second = [(113.7 + 18.94 * i, LOWER + 4.4 * (i + 1), 0.2 + 0.18 * i, 'bridge', '') for i in range( 8 )]                # To the upper ledges.
	last   = [(384 + 18.6 * i, UPPER + 6.9 * (i + 1), 0.3 + 0.12 * i, 'sun', 'crumble 1.4 4' if i % 3 == 1 else '') for i in range( 11 )]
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
		kit.box( BLOCK3, (-wide, face + 1.9, HANG), (wide, WELL, PERCH), faces = 'ew', scale = 11, solid = False )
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
		kit.box( BLOCK3, (-6, 59.8, LOWER - 3), (6, 62, LOWER + 13), faces = 'tbsew', scale = 16, solid = False )
		for side in (-1, 1): torch( side * 8.6, 61.4, LOWER + 6, (0, -1), 0.8, 40 )

	# On the upper ledge a wall stands out over the well, with a doorway : rocks came down in it with the water.
	x, y, _ = round_well( 55.2, SPUR )
	piece( 'rocks', x, y, UPPER, SPUR - 90, 'by tnt from sun gives blasted until blasted aside' )
	with kit.turned( 0, 0, 0, SPUR - 90 ):      # Down into the well.
		burst( 'blasted', [(name, 0, 55.2 + along, UPPER + h) for name, along, _, h in heap_places( 11.4, 13, 3.8 )], (-4, -20), 6, (4, 15), UPPER - 62, 7 )
		for h in (3, 9): effect( DUST, 0, 54, UPPER + h, 'when blasted for 0.6' )
	with kit.turned( 0, 0, 0, SPUR - 90 ):
		z, back = UPPER, WELL - 0.1
		kit.box( BLOCK3, (-2.6, 40.5, z - 12), (2.6, 49.5, z + 24), faces = 'tbnsew', scale = 11 )                    # What's outside the ledge...
		kit.box( BLOCK3, (-2.6, 49.5, z + 13), (2.6, back, z + 24), faces = 'tbew', scale = 11 )                      # ...over the door...
		kit.box( BLOCK3, (-2.6, 60.9, z), (2.6, back, z + 13), faces = 'sew', scale = 11 )                             # ...beside it...
		kit.box( BLOCK3, (-2.6, 49.5, z - 12), (2.6, back, z - 4), faces = 'bew', scale = 11 )                        # ...and under it.
		kit.box( BLOCK2, (-2.0, 45.0, z - 18), (2.0, back, z - 12), faces = 'bsew', scale = 9, solid = False )
		kit.box( GLYPH, (-3.2, 39.9, z + 20), (3.2, back, z + 25.5), faces = 'tbsew', scale = 8, solid = False )
		kit.box( ASHLAR, (-3.1, 40.0, z - 13), (3.1, 50.0, z - 9), faces = 'tbnsew', scale = 5, solid = False )
		for side in (-1, 1):
			with kit.turned( side * 2.6, 45, z + 7.5, side * 90 ): mask( (0, 0, 0), 7.4, 8.4, 1.3 )
			kit.box( GOLDTRIM, (side * 2.9 - 0.5, 49.0, z + 12.6), (side * 2.9 + 0.5, 61.4, z + 14.6), faces = 'tbnsew', scale = 4, solid = False )


# The water : from where, how far, in how many seconds. The first comes with his first step up; the others
# as he gets to the next ledges, so that it's never far behind who's fast, and there at once for who's put
# back at a flag. (Up to just under the rim : its foam was seen outside the wall round it.)
FLOODS = (('flood', DEEP - 3, 82, 31.0), ('flood2', LOWER - 50, 90, 37.0), ('flood3', UPPER - 62, 138.8, 43.3))


def flood():
	# (Shots hold it up, as all that's deadly.)
	with kit.model( [(0, 0, DEEP - 3, 0), (0, 0, LOWER - 6, 0)] ) as number:
		kit.disc( WHITE, 0, 0, -0.3, WELL + 0.3, 32, glow = (0.015, 0.08, 0.10), rings = 1 )
		kit.disc( CAUSTICS, 0, 0, 0, WELL + 0.3, 32, scale = 28, glow = (0.28, 0.44, 0.46), rings = 2, solid = False, through = True )
		for i in range( 8 ):   # Foam along the wall.
			with kit.turned( 0, 0, 0, 45 * i ): kit.quad( FOAM, (-24, WELL - 8, 0.4), (24, WELL - 8, 0.4), (25, WELL + 1, 1.2), (-25, WELL + 1, 1.2), coords = (0, 0, 4, 1), glow = (0.8, 0.9, 0.95), solid = False, through = True )
	own( 'flood', number )
	for signal, z, high, seconds in FLOODS:
		piece( 'flood', 0, 0, z, 0, 'from %s when %s move 0 0 %g %g steady deadly aside' % (signal, signal, high, seconds) )
		lines.append( 'signal  %s again' % signal )
	zone( 'flood', (-62, 18, DEEP + 5), (-18, 62, DEEP + 24), when = 'sun' )       # On the first steps.
	zone( 'flood', (-62, -62, HANG - 2), (62, 0, HANG + 20), when = 'sun' )
	zone( 'flood2', (-20, -62, LOWER - 1), (62, 62, LOWER + 22), when = 'sun' )
	zone( 'flood3', (-62, -62, UPPER - 1), (62, 0, UPPER + 22), when = 'bridge' )
