"""The way out of The Drowned Sun : the water rises in the well, and what one climbs.

Up from its bottom in four stretches, each with two ways to do it or something in the way :
the steps to the hanging ledge; its face of crystal, or slabs that give way round the wall; over
the lower ledges, where a stone from the sling across the well brings the next steps out; and by
the upper ones, rocks (TNT, or a slab round their outside) and falling stones, to the rim.
"""
import math

from kit import CLIMBING
from temple import *


HANG_LOW, HANG_HIGH = 198.75, 251.25          # The hanging ledges, over the south western door : from, to (degrees).
HANG, PERCH = DEEP + 36.0, DEEP + 60.0         # How high they are : before the crystal, and on top of it.
DISC = 172.0                                   # Where on the wall the disc is that brings steps out.
OUT = 71.0                                     # Where a step waits in the wall.


def rises():
	"""Every step that comes out of the wall : angle, height, seconds after what, what, what else."""
	first  = [(118 + 23 * i, DEEP + 7.2 * (i + 1), 0.3 + 0.12 * i, 'sun', '') for i in range( 4 )]
	inside = [(256 + 22 * i, PERCH + 3.5 * (i + 1), 0.6 + 0.12 * i, 'sun', '') for i in range( 5 )]                       # From the perch : they stay.
	round_ = [(263 + 17 * i, HANG + 6.6 * (i + 1), 0.6 + 0.12 * i, 'sun', 'crumble 0.8 4') for i in range( 6 )]           # The other way.
	second = [(113.7 + 18.94 * i, LOWER + 4.4 * (i + 1), 0.2 + 0.18 * i, 'bridge', '') for i in range( 8 )]                # To the upper ledges.
	last   = [(384 + 18.6 * i, UPPER + 6.9 * (i + 1), 0.3 + 0.12 * i, 'sun', 'crumble 1.4 4' if i % 3 == 1 else '') for i in range( 11 )]
	return first, inside, round_, second, last


def climb():
	stretches = rises()
	for stretch in stretches:
		for angle, z, after, signal, rest in stretch:
			radius = 41 if stretch is stretches[2] else 55
			x, y, _   = round_well( radius + 16, angle )
			dx, dy, _ = round_well( -16, angle )
			if rest:   # (One that gives way can't come out of the wall : it's just there, from then on.)
				x, y, _ = round_well( radius, angle )
				pieces.append( 'piece   slab %s from %s %s aside' % (numbers( (x, y, z, (angle - 90) % 360) ), signal, rest) )
			else: pieces.append( 'piece   step %s when %s after %.2f move %s 0.9 aside' % (numbers( (x, y, z, (angle - 90) % 360) ), signal, after, numbers( (dx, dy, 0) )) )
	# The hanging ledge, and the crystal over it with a perch on top.
	kit.ledge( 48, WELL, HANG, 4, HANG_LOW, HANG_HIGH, FLOOR, GLYPH, BLOCK2 )
	with kit.turned( 0, 0, 0, SOUTHWEST - 90 ):
		face, wide = 54.0, 11.0
		kit.box( BLOCK3, (-wide, face, HANG), (wide, WELL, PERCH), top = FLOOR, faces = 'tew', scale = 11, solid = False )
		p = [(-wide, face, HANG), (wide, face, HANG), (wide, face, PERCH), (-wide, face, PERCH)]
		kit.quad( ICE, *p, scale = 11, solid = False, tint = (0.9, 1.35, 1.9), stops = 0 )
		kit.solid( p, [(0, 1, 2), (0, 2, 3)], CLIMBING )
		kit.solid( [(-wide, face, HANG), (-wide, WELL, HANG), (-wide, WELL, PERCH), (-wide, face, PERCH)], [(0, 2, 1), (0, 3, 2)] )
		kit.solid( [(wide, face, HANG), (wide, WELL, HANG), (wide, WELL, PERCH), (wide, face, PERCH)], [(0, 1, 2), (0, 2, 3)] )
		kit.solid_quad( (-wide, face, PERCH), (wide, face, PERCH), (wide, WELL, PERCH), (-wide, WELL, PERCH) )
		kit.lamp( (0, 44, HANG + 14), (0.8, 1.4, 2.2), 1.5, 40 )

	# Across the water from the lower ledge's end : the disc that brings the next steps out.
	x, y, _ = round_well( 59.6, DISC )
	piece( 'target', x, y, LOWER + 4.6, DISC - 90, 'by sling when sun gives bridge until bridge aside say Steps come out of the wall' )
	piece( 'target_hit', x, y, LOWER + 4.6, DISC - 90, 'when bridge aside' )
	with kit.turned( 0, 0, 0, DISC - 90 ):
		kit.box( GLYPH, (-6, 59.8, LOWER - 3), (6, 62, LOWER + 13), faces = 'tbsew', scale = 7, solid = False )
		for side in (-1, 1): torch( side * 8.6, 61.4, LOWER + 6, (0, -1), 0.8, 40 )

	# On the upper ledge : rocks that came down with the water, or a slab round their outside.
	x, y, _ = round_well( 55, 287 )
	piece( 'rocks', x, y, UPPER, 287 - 90, 'by tnt from sun gives blasted until blasted aside' )
	x, y, _ = round_well( 40.5, 288 )
	piece( 'slab', x, y, UPPER, 288 - 90, 'from sun crumble 1.0 4 aside' )
	# And stones, where the last steps begin.
	for i, angle in enumerate( (348, 354.5, 361) ):
		for j, r in enumerate( (51, 57) ):
			x, y, _ = round_well( r, angle )
			piece( 'stone', x, y, UPPER + 34, 0, 'from bridge move 0 0 -37 2.2 phase %.2f loop hurts shield aside' % ((i * 0.29 + j * 0.47) % 1) )


# The water : from where, how far, in how many seconds. The first comes with his first step up; the others
# as he gets to the next ledges, so that it's never far behind who's fast, and there at once for who's put
# back at a flag.
FLOODS = (('flood', DEEP - 3, 82, 31.0), ('flood2', LOWER - 50, 90, 37.0), ('flood3', UPPER - 62, 141, 44.0))


def flood():
	with kit.model( [(0, 0, DEEP - 3, 0), (0, 0, LOWER - 6, 0)] ) as number:
		kit.disc( WHITE, 0, 0, -0.3, WELL + 0.3, 32, glow = (0.015, 0.08, 0.10), rings = 1 )
		kit.disc( CAUSTICS, 0, 0, 0, WELL + 0.3, 32, scale = 28, glow = (0.28, 0.44, 0.46), rings = 2, solid = False, through = True )
		for i in range( 8 ):   # Foam along the wall.
			with kit.turned( 0, 0, 0, 45 * i ): kit.quad( FOAM, (-24, WELL - 8, 0.4), (24, WELL - 8, 0.4), (25, WELL + 1, 1.2), (-25, WELL + 1, 1.2), coords = (0, 0, 4, 1), glow = (0.8, 0.9, 0.95), solid = False, through = True )
	own( 'flood', number )
	for signal, z, high, seconds in FLOODS:
		piece( 'flood', 0, 0, z, 0, 'from %s when %s move 0 0 %g %g steady deadly aside' % (signal, signal, high, seconds) )
		lines.append( 'signal  %s again' % signal )
	zone( 'flood', (-62, 18, DEEP + 5), (-18, 62, DEEP + 24), 'The water is rising!', 'sun' )       # On the first steps.
	zone( 'flood', (-62, -62, HANG - 2), (62, 0, HANG + 20), when = 'sun' )
	zone( 'flood2', (-20, -62, LOWER - 1), (62, 62, LOWER + 22), 'The water surges!', 'sun' )
	zone( 'flood3', (-62, -62, UPPER - 1), (62, 0, UPPER + 22), 'The water surges!', 'bridge' )
