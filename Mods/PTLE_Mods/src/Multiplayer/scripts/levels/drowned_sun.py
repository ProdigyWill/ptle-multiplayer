"""Builds The Drowned Sun (levels/files/the-drowned-sun.level) : python -I drowned_sun.py <out.level> [rays]

A stepped pyramid in the jungle, built round a well. The way leads up a canyon and over a ravine,
through the pyramid's mouth, round the well and through its wings down to the sun at the bottom.
Taking the sun lets the water in : up the inside of the well then, to the summit and the dawn.

North is +Y. The well's middle is x 0, y 0. Heights : the jungle 0, the well's bottom -150, the
summit 50. The wings are built as seen from the well, looking out : +Y is outwards (kit.turned).
sun_outside.py, sun_inside.py, sun_escape.py, sun_sky.py and sun_models.py have its parts, temple.py what they're
made with. Beside the level it writes <out>.way, the way through it for the robot in
tests/test_levelway.cpp.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
from sun_escape import *
from sun_inside import *
from sun_models import *
from sun_outside import *
from sun_sky import *
from temple import *


# --------------------------------------------------------------------------------
# Its flags. A flag's box fills the way he comes by : who runs past the flag has it all the same,
# and with it the fall height of what comes next.
# --------------------------------------------------------------------------------

def checkpoint( x, y, z, turn, falls, low, high, when = '' ):
	"""All of them are quiet : no flag to see and no sound. The user found they were everywhere, and wants nobody to notice them here."""
	flag( 'checkpoint', x, y, z, turn, 'fall %g%s quiet room %s' % (falls, when and ' when ' + when, box_of( low, high )) )


def flags():
	flag( 'start', canyon_middle( -556 ), -556, 0.6, 0 )
	lines.append( 'fall    -30' )
	checkpoint( 2, -327, 8.1, 0, -33, (-60, -336, 2), (60, -319, 60) )
	checkpoint( 0, -204, 0.2, 0, -33, (-56, -213, -3), (56, -196, 60) )
	# (Who drops from the upper ledge before he has crossed the hall of blades comes back to this one : he'd have
	# left out all of it. The one behind the blades lets him down.)
	with kit.turned( 0, 0, 0, EAST - 90 ):
		checkpoint( 0, 75, UPPER + 0.2, 0, UPPER - 14, (-DOOR, 62, UPPER - 2), (DOOR, 84, UPPER + 22) )
		checkpoint( 0, 159, UPPER + 0.2, 0, LOWER - 30, (-DOOR, 147, UPPER - 2), (DOOR, 166, UPPER + 20) )
	# (On the ledges he looks along them : with the wall behind him the camera has no room.)
	checkpoint( 55, 0, LOWER + 0.2, 0, LOWER - 30, (46, -13, LOWER - 2), (72, 13, LOWER + 20) )
	# (Between its two fires, looking over the water : who goes under in the cistern comes back here, wherever that was.)
	checkpoint( 0, 73, LOWER + 0.2, 0, LOWER - 30, (-DOOR, 64, LOWER - 2), (DOOR, 79, LOWER + 20) )
	checkpoint( -105, 110, LOWER + 0.2, 90, LOWER - 70, (-114, 97, LOWER - 6), (-66, 123, LOWER + 20) )
	checkpoint( -115, 70, slope_z( 70 ) + 0.2, 180, CAVERN - 21, (-125, 34, SHELF - 12), (-105, 77, SHELF + 18) )
	checkpoint( -121, -276, CAVERN + 0.2, 0, CAVERN - 21, *CAVERN_ROOM )
	with kit.turned( 0, 0, 0, SOUTHWEST + 90 ): x, y, z = kit.world( [(0, -56, DEEP + 0.2)] )[0]
	checkpoint( x, y, z, 315, DEEP - 10, (-66, -66, DEEP - 2), (-28, -28, DEEP + 20) )
	checkpoint( *round_well( 55, 14, LOWER + 0.2 ), 14, DEEP - 10, (44, -13, LOWER - 2), (72, 32, LOWER + 20), 'sun' )      # (He passes it on his way down.)
	checkpoint( *round_well( 55, 266, UPPER + 0.2 ), 270 - 4, DEEP - 10, (-16, -64, UPPER - 2), (30, -44, UPPER + 16), 'bridge' )
	# (At the foot of the last stairs, not before the altar : nothing's in the way of the idols there. Only falling into the
	# water brings him back to it : he can swing over the well as often as he likes.)
	flag( 'finish', 42, 0, SWING_TO + 0.2, 270, 'fall %g when sun gives done' % (LAST - 1.5) )


# --------------------------------------------------------------------------------
# The way through all of it, idols too, as test_levelway.cpp reads it.
# --------------------------------------------------------------------------------

def section( n ): way.append( 'section %d' % n )
def note( *words ): way.append( ' '.join( str( w ) for w in words ) )
def round_to( how, angle, z, r = 55 ): go( how, round_well( r, angle, z ) )


def way_outside():
	m = canyon_middle
	section( 1 )
	go( 'run', (m( -530 ), -530, 0), (m( -508 ) - 1, -511, 0) )
	go( 'jump', (m( -500 ) - 1, -500, 4.6) )
	go( 'run', (m( -485 ), -485, 0), (m( -456 ), -458, 0), (m( -443 ) - 36, -444, -4.6) )
	go( 'jump', (m( -443 ) - 43.8, -444, 0.6) )
	go( 'grab', (m( -443 ) - 48, -444, 0.6) )
	note( 'take', 1 )
	go( 'run', (m( -443 ) - 36, -444, -4.6), (m( -430 ) - 4, -426, 0), (m( -408 ), -408, 0) )
	go( 'jump', (m( -398 ), -400.5, 4.2), (m( -398 ), -391.5, 8.3) )
	go( 'run', (m( -370 ), -370, 8), (m( -345 ), -345, 8), (6, -329, 8) )
	section( 2 )
	go( 'run', (0, -315, 7.8), (0, -308, 7.8) )
	go( 'jump', *((0, y, z) for y, z in STONES), (0, -251, 4.2) )
	go( 'jump', (14.6, -248, -2.5) )
	go( 'grab', (18.5, -248, -2.5) )
	note( 'take', 2 )
	go( 'double', (4, -248, 4.2) )
	go( 'run', (0, -245, 4.2) )
	go( 'jump', (0, -231, 2.4), (0, -217, 0.4) )
	go( 'run', (6, -206, 0) )
	section( 3 )
	for side in (-1, 1):
		go( 'run', (side * 14, -196, 0), (side * 27, -197, 0) )
		go( 'sling', (side * 27, GATE - 46, 17.5) )
	go( 'run', (12, -188, 0), (0, -184, 0) )
	note( 'wait', 3 )
	go( 'run', (0, -167, 0) )
	for side in (1, -1):
		go( 'run', (side * 15, -167, 0) )
		go( 'jump', (side * 23, -165, 4.4), (side * 23, -156.5, 9) )
		go( 'torch', (side * 24, -152, 9) )
		go( 'run', (side * 9, -155, 0), (0, -166, 0) )
	go( 'run', (0, -140, 0) )
	note( 'wait', 3 )
	go( 'run', (0, -126, 0) )
	go( 'shield', (0, -76, UPPER) )
	go( 'run', (0, -57, UPPER) )
	round_to( 'run', 291, UPPER )
	round_to( 'double', 313, UPPER )
	round_to( 'run', 321, UPPER )
	round_to( 'jump', 333.5, UPPER + 0.2 )
	round_to( 'jump', 347, UPPER )
	round_to( 'run', 358, UPPER )
	go( 'run', (75, 4, UPPER) )


def way_inside():
	section( 4 )
	with kit.turned( 0, 0, 0, EAST - 90 ):
		z, low = UPPER, LOWER
		go( 'run', (0, 77, z), (0, 90.5, z) )
		go( 'jump', (0, 104.5, z) )
		go( 'run', (0, 115.5, z) )
		go( 'jump', (0, 129.5, z) )
		go( 'run', (0, 140.5, z) )
		go( 'jump', (0, 149, z) )
		section( 5 )
		go( 'run', (0, 160, z), (-12, 161, z), (-16.5, 162, z - 17), (-13.5, 174.5, low) )
		go( 'smash', (-13.5, 174.5, low) )
		go( 'grab', (-16, 177, low - 9) )
		note( 'take', 3 )
		go( 'double', (-4.5, 173, low) )
		go( 'run', (0, 160, low), (0, 147, low), (0, 122, low), (0, 98, low), (0, 76, low), (4, 55, low) )
	section( 6 )
	round_to( 'run', 3, LOWER )
	round_to( 'run', 22, LOWER )
	round_to( 'double', 41, LOWER )
	round_to( 'run', 46, LOWER )
	round_to( 'jump', 60, LOWER + 0.2 )
	round_to( 'jump', 76, LOWER )
	round_to( 'run', 89, LOWER )
	go( 'run', (4, 74, LOWER) )
	w = CISTERN_WATER - 0.5
	dry = CISTERN_WATER + 4
	go( 'run', (0, 74, LOWER) )
	section( 7 )
	go( 'run', (2, 101, w) )
	go( 'raft', (24, 112, w) )
	go( 'run', (41, 112, dry) )
	go( 'sling', (62, 112, dry + 11) )
	go( 'run', (20, 112, w) )         # (Some way off the steps, or the raft runs aground on them as it turns.)
	go( 'raft', (0, 138, w), (0, 157, w), (-24, 172, w) )
	go( 'run', (-46, 172, dry) )
	go( 'tnt', (-62, 172, dry) )
	go( 'run', (-20, 172, w) )
	go( 'raft', (0, 181, w) )
	go( 'jump', (0, 189, dry) )
	go( 'grab', (0, 193, dry) )
	note( 'take', 4 )
	go( 'run', (0, 181, w) )
	go( 'raft', (0, 157, w), (0, 138, w), (-26, 110, w) )
	go( 'run', (-50, 110, LOWER), (-85, 113, LOWER), (-105, 113, LOWER) )
	section( 8 )
	x, y = WHEEL
	go( 'jump', (x, y, WHEELS[0]) )
	go( 'double', (x + 3.4, y, LOWER + 4) )
	go( 'grab', (x, y, LOWER + 4) )
	note( 'take', 5 )
	go( 'jump', (x, y, WHEELS[0]), (x, y, WHEELS[1]), (-175.6, 120, WHEELS[1]) )
	go( 'lever', (*LEVERS[0], WHEELS[1]) )
	go( 'jump', (x, y, WHEELS[1]), (x, y, WHEELS[2]), (*in_pillar( 1.5 ), WHEELS[2]) )
	go( 'lever', (*LEVERS[1], WHEELS[2]) )
	go( 'jump', (x, y, WHEELS[2]), (x, y, WHEELS[3]), (-140, 155.4, WHEELS[3]) )
	go( 'lever', (*LEVERS[2], WHEELS[3]) )
	go( 'jump', (x, y, WHEELS[3]), (x, y, WHEELS[4]), (-115, 87, SHELF) )
	note( 'wait', 1 )
	go( 'run', (-119, 70, slope_z( 70 )) )
	section( 9 )
	def along( how, *points ): go( how, *((x, y, slope_z( y )) for x, y in points) )
	along( 'run', (-115, 47), (-134, 44), (-140, 34) )
	note( 'mash', 1 )
	along( 'run', (-140, 0) )
	along( 'jump', (-140, -21) )
	along( 'jump', (-140, -51) )
	along( 'double', (-138, -87) )
	along( 'run', (-132, -101), (-134, -109), (-147, -119), (-147, -126) )
	along( 'double', (-140, -165) )
	along( 'run', (-133, -178), (-133, -187) )
	along( 'double', (-134, -229) )
	along( 'run', (-133, -242), (-133, -249), (-140, -263) )
	go( 'run', (-140, -272, CAVERN) )
	note( 'mash', 0 )
	go( 'run', (-126, -279, CAVERN) )
	section( 10 )
	go( 'run', (GALLERY, -270, CAVERN) )
	go( 'climb', (GALLERY, -254, DEEP) )
	go( 'run', (GALLERY, -237, DEEP) )
	go( 'torch', (GALLERY, -226, DEEP) )
	go( 'run', (GALLERY, -206, DEEP) )
	go( 'tnt', (GALLERY, -190, DEEP) )
	go( 'run', (GALLERY, -160, DEEP), (GALLERY, -128, DEEP), round_well( 163, SOUTHWEST, DEEP ), round_well( 57, SOUTHWEST - 5, DEEP ) )


def way_out():
	first, inside, second, last = rises()
	section( 11 )
	go( 'run', round_well( 20, SOUTHWEST, DEEP ) )
	go( 'jump', round_well( 14.5, SOUTHWEST, DEEP + 1.5 ), round_well( 8, SOUTHWEST, DEEP + 3 ) )
	go( 'grab', (0, 0, DEEP + 4) )
	go( 'run', round_well( 14, 110, DEEP + 1.5 ), round_well( 44, 108, DEEP ) )
	for step in first: round_to( 'double', *step[:2] )
	round_to( 'double', 204, HANG )
	round_to( 'run', 222, HANG, 50.5 )
	round_to( 'climb', 225, PERCH, 58 )
	round_to( 'run', 234, PERCH, 57 )
	for step in inside: round_to( 'double', *step[:2] )
	round_to( 'double', 354, LOWER )
	round_to( 'run', 368, LOWER )
	section( 12 )
	note( 'give', 'sun' )
	round_to( 'run', 22, LOWER )
	round_to( 'double', 41, LOWER )
	round_to( 'run', 46, LOWER )
	round_to( 'jump', 60, LOWER + 0.2 )
	round_to( 'jump', 76, LOWER )
	round_to( 'run', 97, LOWER )
	go( 'sling', round_well( 59.6, DISC, LOWER + 5.6 ) )
	note( 'wait', 1.2 )
	for step in second: round_to( 'jump', *step[:2] )
	round_to( 'double', 263, UPPER )
	section( 13 )
	note( 'give', 'sun' )
	note( 'give', 'bridge' )
	round_to( 'run', 272.5, UPPER )
	go( 'tnt', round_well( 55, SPUR, UPPER ) )
	round_to( 'run', 294, UPPER )
	round_to( 'double', 313, UPPER )
	round_to( 'run', 321, UPPER )
	round_to( 'jump', 333.5, UPPER + 0.2 )
	round_to( 'jump', 343.5, UPPER )
	round_to( 'run', 367.5, UPPER )
	for step in last: round_to( 'double', *step[:2] )
	round_to( 'double', 158, SWING_FROM, 52 )
	round_to( 'run', 180, SWING_FROM, 50 )      # (The robot can't swing on vines : its way ends here.)


# --------------------------------------------------------------------------------
# All of it.
# --------------------------------------------------------------------------------

# The user's choice : jungle go, jungle 3 explore, Penguin Boss, Pitfall Harry Theme.
NIGHT, TEMPLE, ESCAPE, DONE = 0xB968A56C, 0x6AA55FE2, 0xB05ADA8F, 0x486AD460


def moods():
	"""The fog and the music of each place. (Their names are for the music tool, levels/LevelMusic.h.) The last that fits is the one :
	from the sun on the well has the music of the way out (its doors are shut by then), and from the flag on that of the end.
	So the first ones are all there is on this side of the ravine : what's between two rooms, as the stairs are, is still the temple."""
	shaft, bottom = ((-WELL - 4, -WELL - 4, -110), (WELL + 4, WELL + 4, 12), (18, 32, 44), 300), ((-WELL - 4, -WELL - 4, DEEP - 10), (WELL + 4, WELL + 4, -110), (52, 36, 14), 260)
	ledges, top   = ((-WELL - 4, -WELL - 4, 12), (WELL + 4, WELL + 4, RIM), (70, 58, 66), 420), ((-130, -130, RIM - 1), (130, 130, 200), (176, 118, 92), 1100)
	lines.append( 'fog     20 32 46 330' )
	lines.append( 'music   %08X called The canyon' % NIGHT )
	for called, a, b in (('Between the rooms', (-300, RAVINE_FAR, -250), (300, 300, 200)), ('Under the canyon', (-300, -340, -250), (300, RAVINE_FAR, -105))):
		for music, when in ((TEMPLE, ''), (ESCAPE, 'sun'), (DONE, 'done')):
			mood( called + {'' : '', 'sun' : ', once he has the sun', 'done' : ', once he has the flag'}[when], a, b, (20, 32, 46), 330, music, when )
	mood( 'The bridge', (-300, RAVINE_NEAR - 4, -100), (300, RAVINE_FAR, 200), (34, 48, 68), 420 )
	mood( 'The plaza', (-300, RAVINE_FAR, -100), (300, -176, 200), (34, 48, 68), 420, TEMPLE )
	mood( 'The dark hall and the coconuts', (-34, -175, -1), (34, -60, 34), (22, 17, 14), 210, TEMPLE )
	mood( 'The well, on the way down', *shaft, TEMPLE )
	mood( 'The well, with the water rising', *shaft, ESCAPE, when = 'sun' )
	mood( 'The hall of blades', (66, -24, LOWER - 12), (200, 24, 0), (26, 15, 10), 190, TEMPLE )
	mood( 'The cistern', (-66, 66, LOWER - 30), (66, 200, 0), (10, 40, 46), 200, TEMPLE )
	mood( 'The wheel', (-190, 76, -140), (-66, 166, 0), (38, 20, 8), 220, TEMPLE )
	mood( 'The boulder', (-152, RUN_END, CAVERN - 20), (-104, 79, -98), (34, 12, 5), 230, TEMPLE )
	mood( 'The crystal cavern', (-170, -330, CAVERN - 10), (-82, RUN_END, CAVERN + 60), (12, 24, 48), 190, TEMPLE )
	mood( 'The way back to the well', (-128, RUN_END, DEEP - 4), (-101, -101, DEEP + 32), (30, 22, 14), 210, TEMPLE )
	mood( 'The golden sun', *bottom, TEMPLE )
	mood( 'The golden sun, once he has it', *bottom, ESCAPE, when = 'sun' )
	mood( 'The last ledges, before the sun', *ledges, TEMPLE )
	mood( 'The last ledges and the vines', *ledges, ESCAPE, when = 'sun' )
	mood( 'The last ledges, once he has the flag', *ledges, DONE, when = 'done' )
	mood( 'The summit, before the flag', *top, ESCAPE )
	mood( 'The summit', *top, DONE, when = 'done' )


def write( path, rays ):
	kit.floor  = (0.085, 0.095, 0.125)
	kit.expose = 2.1
	kit.last   = (FIRE, BEAM, GLOW)
	kit.suns   = [(-0.55, -0.45, 0.70, 0.26, 0.36, 0.62, 0.03), (*DAWN, 2.3, 1.25, 0.6, 0.02)]
	kit.sky    = [(0.16, 0.22, 0.42), (0.34, 0.32, 0.42), (1.2, 0.65, 0.35), DAWN]
	parts = (canyon, canyon_things, ravine, plaza, pyramid, gatehouse, well, sun_chamber, blades, cistern, wheel, boulder, cavern, gallery, last_passage,
		climb, crossing, flood, summit, jungle_all_round, shared_models, dome, flags, moods, way_outside, way_inside, way_out)
	for part in parts: part()
	untangle( (-330, -600, -70), (330, -128, 130) )      # What grows in the canyon and round the ravine.
	kit.finish( rays )
	head = ['name    The Drowned Sun', 'author  ProdigyWill', 'base    E411440A', 'sky     20 32 46', 'far     1600']
	text = place.lines()
	with open( path, 'w', newline = '\n' ) as f: f.write( '\n'.join( head + own_names + lines + pieces + text ) + '\n' )
	with open( os.path.splitext( path )[0] + '.way', 'w', newline = '\n' ) as f: f.write( '\n'.join( way ) + '\n' )
	drawn   = sum( len( m.triangles ) for s in [place] + place.models for p in s.parts for m in p.meshes.values() )
	corners = sum( len( m.positions ) for s in [place] + place.models for p in s.parts for m in p.meshes.values() )
	solid   = sum( len( m.triangles ) for s in [place] + place.models for m in s.solids.values() )
	print( '%s : %d KB, %d triangles, %d corners, %d solid, %d parts, %d lamps, %d pieces' % (path, os.path.getsize( path ) // 1024, drawn, corners, solid, len( place.parts ), len( kit.lamps ), len( pieces )) )


if __name__ == '__main__': write( sys.argv[1], int( sys.argv[2] ) if len( sys.argv ) > 2 else 96 )
