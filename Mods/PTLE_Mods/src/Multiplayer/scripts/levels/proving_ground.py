"""The proving ground : one of each thing a level can have that Harry's items, hands or skills act on,
each in a bay of its own.

	python scripts/levels/proving_ground.py tests/levels/proving.level

tests/levels/proving.moves has what's tried at each (suite.sh : proving).
"""
import sys

import drowned_sun as sun
from temple import *
from kit import CLIMBING

BAY    = 40.0     # From one to the next, along X.
ICE    = 0x3D4DA720
COBWEB = 0x94A1DA11

BAYS = ['mine', 'press', 'grab', 'sling', 'torch', 'shield', 'water', 'ice', 'tnt', 'smash', 'crumble', 'chain', 'snow', 'snow2', 'roll', 'rain', 'chase', 'chase2', 'lever']


def at( name ): return BAY * BAYS.index( name )


def ground():
	x0, x1 = -BAY / 2, BAY * len( BAYS ) - BAY / 2
	pool   = at( 'water' )
	for a, b in ((x0, pool - 15), (pool + 15, x1)): kit.quad( FLOOR, (a, -20, 0), (b, -20, 0), (b, 70, 0), (a, 70, 0), scale = 16, cell = 20 )
	kit.quad( FLOOR, (pool - 15, -20, 0), (pool + 15, -20, 0), (pool + 15, 0, 0), (pool - 15, 0, 0), scale = 16, cell = 20 )
	kit.quad( FLOOR, (pool - 15, 50, 0), (pool + 15, 50, 0), (pool + 15, 70, 0), (pool - 15, 70, 0), scale = 16, cell = 20 )
	kit.room( (pool - 15, 0, -14), (pool + 15, 50, 0), CAVEFLOOR, BLOCK )
	for y in (0, 42): kit.box( BLOCK3, (pool - 15, y, -14), (pool + 15, y + 8, -2.5), faces = 'tns', scale = 12 )   # Shallows, to get on a raft and off it.
	kit.room( (x0, -20, 0), (x1, 70, 45), None, BLOCK, BLOCK2 )
	for i in range( len( BAYS ) ):
		kit.lamp( (BAY * i, 10, 25), (3.0, 2.7, 2.2), 3.0, 90 )
		if i: kit.box( BLOCK3, (BAY * i - BAY / 2 - 0.5, 20, 0), (BAY * i - BAY / 2 + 0.5, 70, 12), scale = 12 )
	# The ice, with a ledge over it.
	x = at( 'ice' )
	kit.quad( ICE, (x - 19, 40, 0), (x + 19, 40, 0), (x + 19, 40, 24), (x - 19, 40, 24), scale = 12, solid = False )
	kit.solid( [(x - 19, 40, 0), (x + 19, 40, 0), (x + 19, 40, 24), (x - 19, 40, 24)], [(0, 1, 2), (0, 2, 3)], CLIMBING )
	kit.quad( FLOOR, (x - 19, 40, 24), (x + 19, 40, 24), (x + 19, 55, 24), (x - 19, 55, 24) )
	runway()


def runway():
	"""South of the bays : a deck to run off, and blocks to jump up on."""
	kit.room( (-20, -200, 0), (460, -120, 90), FLOOR, BLOCK, BLOCK2 )
	kit.box( BLOCK3, (-20, -200, 0), (100, -160, 40), top = FLOOR, faces = 'tnsew' )
	for i in range( 7 ): kit.box( BLOCK3, (200 + 35 * i, -200, 0), (230 + 35 * i, -180, 19 + i), top = FLOOR, faces = 'tnsew' )
	# Gaps after a run of 80 : 36 to 60 wide, at the same height.
	for i in range( 7 ):
		y = -480 + 40 * i
		kit.box( BLOCK3, (-20, y, 0), (80, y + 30, 40), top = FLOOR, faces = 'tnsew' )
		kit.box( BLOCK3, (80 + 36 + 4 * i, y, 0), (80 + 36 + 4 * i + 60, y + 30, 40), top = FLOOR, faces = 'tnsew' )
	kit.room( (-20, -490, 0), (260, -200, 90), FLOOR, BLOCK, BLOCK2 )
	for y in (-450, -330): kit.lamp( (100, y, 75), (3.0, 2.7, 2.2), 3.0, 160 )
	for x in range( 40, 460, 80 ): kit.lamp( (x, -150, 60), (3.0, 2.7, 2.2), 3.0, 110 )


CHASM, CHASM_VINES = -635, (62, 64, 66, 68)


def chasm():
	"""Farther south : 80 across, as the well is between the ledges of its last way over, with two vines over it in each of four lanes."""
	kit.room( (-40, -660, 0), (260, -500, 110), FLOOR, BLOCK, BLOCK2 )
	for x0, x1 in ((-40, 70), (150, 260)): kit.box( BLOCK3, (x0, -660, 0), (x1, -500, 40), top = FLOOR, faces = 'tew' )
	for x in (10, 110, 210): kit.lamp( (x, -580, 85), (3.0, 2.7, 2.2), 3.0, 160 )
	for i, top in enumerate( CHASM_VINES ):
		for x in (88, 132): vine( x, CHASM + 35 * i, top )
	zone( 'over', (150, -660, 39), (260, -500, 70) )


def things():
	with kit.model( [(at( 'mine' ), 30, 3, 0)] ) as number: kit.box( BLOCK3, (-5, -5, -5), (5, 5, 5), faces = 'tbnsew' )
	own( 'block', number )
	with kit.model( [(at( 'grab' ), 30, 4, 0)] ) as number: kit.box( GOLD, (-0.8, -0.8, -0.8), (0.8, 0.8, 0.8), faces = 'tbnsew', glow = (1.0, 0.8, 0.3) )
	own( 'gold', number )
	with kit.model( [(at( 'torch' ), 30, 4, 0)] ) as number:
		kit.quad( COBWEB, (-6, 0, 0), (6, 0, 0), (6, 0, 12), (-6, 0, 12), coords = (0, 0, 1, 1), through = True, both = True, solid = False )
		kit.solid_box( (-6, -0.4, 0), (6, 0.4, 12) )
	own( 'web', number )
	with kit.model( [(at( 'smash' ), 30, 4, 0)] ) as number: kit.box( BLOCK3, (-5, -5, -2), (5, 5, 0), top = FLOOR, faces = 'tbnsew' )
	own( 'slab', number )
	lines.append( 'model   mine E6C5D82F' )
	lines.append( 'model   snowball 860A8D81' )

	piece( 'mine', at( 'mine' ), 30, 3, 0, 'hurts' )
	piece( 'block', at( 'press' ), 30, 21, 0, 'move 0 0 -16 4 crushes' )
	for i, z in enumerate( (3.0, 4.5, 6.0) ): piece( 'gold', at( 'grab' ) - 10 + 10 * i, 30, z, 0, 'treasure grab say Got it' )
	piece( 'block', at( 'sling' ), 40, 8, 0, 'by sling gives shot say Hit !' )
	piece( 'block', at( 'sling' ) + 11, 40, 5, 0, 'until shot' )
	piece( 'web', at( 'torch' ), 30, 0, 0, 'by torch gives burnt until burnt after 1' )
	for i in range( 3 ): thrower( 'coconut', at( 'shield' ), 26 + 5 * i, 24, (0, 0, -1), 1.0, i / 3 )
	x, y, z = kit.world( [(at( 'water' ), 25, -2 + 0.9)] )[0]        # (Its top is that far over what one sees : temple.py's cistern.)
	lines.append( 'water   %s 30 50 deadly' % numbers( (x, y, z) ) )
	piece( 'block', at( 'tnt' ), 40, 5, 0, 'by tnt gives boom until boom' )
	piece( 'slab', at( 'smash' ), 30, 6, 0, 'by smash gives smashed until smashed' )
	piece( 'slab', at( 'crumble' ), 30, 3, 0, 'crumble 0.6 4' )
	piece( 'slab', at( 'crumble' ), 45, 3, 0, 'blink 2 3' )
	piece( 'snowball', at( 'snow' ), 34, 6, 0, 'freezes move 0 0 3 2' )
	piece( 'snowball', at( 'snow2' ), 34, 6, 0, 'hurts move 0 0 3 2' )
	# One thing after the other : the shot door, only then the web.
	piece( 'block', at( 'chain' ), 40, 8, 0, 'by sling when ready gives done' )
	zone( 'ready', (at( 'chain' ) - 10, 0, -1), (at( 'chain' ) + 10, 10, 10) )
	# A ball that rolls once he's in its way, and stays where it stops : from then on it's only in the way. (Without the
	# until its signal would be over as he's put back, and the ball at its start again.)
	x = at( 'roll' )
	with kit.model( [(x, 40, 6, 0)] ) as number: kit.ball( BLOCK3, 0, 0, 0, 6, sides = 14, rows = 9 )
	own( 'ball', number )
	for side in (-1, 1): kit.box( BLOCK3, (x + side * 13 - 6, 21, 0), (x + side * 13 + 6, 60, 12), scale = 12 )
	piece( 'ball', x, 62, 6.1, 0, 'when rolls move 0 -32 0 1.5 steady rolls 6 deadly spent' )
	zone( 'rolls', (x - 10, 8, -1), (x + 10, 20, 10) )
	zone( 'safe', (x - 10, -5, -1), (x + 10, 20, 10) )
	lines.append( 'signal  rolls again until safe' )
	# Coconuts at any moment, once he has asked for them : without his shield one always finds him.
	x = at( 'rain' )
	for i in range( 5 ):
		for j in range( 5 ): lines.append( 'thrower coconut %s 0 0 -1 0.9 phase %.2f uneven 1 seeks 18 when rain after 1' % (numbers( (x - 7.2 + 3.6 * j, 30 + 4 * i, 18) ), (0.31 * i + 0.17 * j) % 1) )
	for side in (-1, 1): kit.box( BLOCK3, (x + side * 13 - 4, 21, 0), (x + side * 13 + 4, 60, 12), scale = 12 )
	zone( 'rain', (x - 10, -8, -1), (x + 10, -2, 10) )
	# What comes after him, at 5 a second : faster as he's far ahead of it, and the other only if he were farther than he can get.
	for name, past in (('chase', 0), ('chase2', 70)):
		x = at( name )
		piece( 'block', x, -14, 5.1, 0, 'when %s move 0 70 0 14 steady chases 10 4 %g deadly' % (name, past) )
		zone( name, (x - 10, 20, -1), (x + 10, 60, 10) )
	# Two levers and a gate that only goes down once both are over : from then on they stay as they are.
	x = at( 'lever' )
	lever( x - 7, 28, 0, 0, 'leverA', 'until levers' )
	lever( x + 7, 28, 0, 0, 'leverB', 'until levers metal' )
	lines.append( 'signal  levers when leverA when leverB' )
	piece( 'block', x, 50, 5, 0, 'when levers move 0 0 -11 1' )
	# A shot, and what comes after it.
	shot( 'burnt', (at( 'torch' ) + 8, 12, 9), (at( 'torch' ), 30, 6), 1.5, 'then seen' )
	for kind in SHINE: effect( kind, at( 'grab' ), 34, 6 )
	effect( WEBFIRES[0], at( 'torch' ), 30, 6, 'when burnt for 1' )
	effect( ELECTRIC, at( 'water' ), 25, -1.6 )


def write( path ):
	kit.floor, kit.expose = (0.2, 0.2, 0.22), 2.1
	kit.last = (BEAM, GLOW)
	ground()
	things()
	chasm()
	sun.dome()      # (Its flag was once drawn with the sky's camera.)
	flag( 'start', at( 'mine' ), 0, 0.2, 0 )
	lines.append( 'fall    -30' )
	flag( 'finish', at( 'chain' ), 60, 0.2, 0 )
	kit.finish( 32 )
	head = ['# Made by scripts/levels/proving_ground.py.', 'name    Proving ground', 'base    E411440A', 'sky     20 32 46', 'far     1600']
	with open( path, 'w', newline = '\n' ) as f: f.write( '\n'.join( head + own_names + lines + pieces + place.lines() ) + '\n' )


if __name__ == '__main__': write( sys.argv[1] )
