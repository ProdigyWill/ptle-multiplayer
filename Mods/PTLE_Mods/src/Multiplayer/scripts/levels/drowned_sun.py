"""Builds The Drowned Sun (levels/files/the-drowned-sun.level) : python -I drowned_sun.py <out.level> [rays]

A stepped pyramid in the jungle, built round a well. The way leads up a canyon and over a ravine,
through the pyramid's mouth, round the well and through its wings down to the sun at the bottom.
Taking the sun lets the water in : up the inside of the well then, to the summit and the dawn.

North is +Y. The well's middle is x 0, y 0. Heights : the jungle 0, the well's bottom -150, the
summit 50. The wings are built as seen from the well, looking out : +Y is outwards (kit.turned).
Beside the level it writes <out>.way, the way through it for the robot in tests/test_levelway.cpp.
"""
import math
import os
import random
import sys

import numpy as np

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )
from kit import Kit, noise, rough, smooth
from place import Place


# The game's shaders it's painted with (CRCs of their names).
BLOCK, BLOCK2, BLOCK3, SUNBLOCK = 0x3B9498BB, 0xA29DC901, 0xD59AF997, 0x4BFE6C34
BLOCK_OUT, BLOCK_OUT2   = 0x503E8231, 0x69B3BEF4
BRICKS3, BRICKS4, BRICKS5, BRICKS6, BRICKS7 = 0xE9850D6C, 0x77E198CF, 0x00E6A859, 0x99EFF9E3, 0xEEE8C975
FLOOR, FLOOR2           = 0x78CE566F, 0x91ADF35A
STONEWALL, ORANGEWALL   = 0x736D386B, 0x9D635947
STEPS, STEPS2           = 0x6354C15F, 0xFA5D90E5
EDGE, EDGE2             = 0x3A59DD51, 0x2D0C6466
GLYPH, GLYPH2, GLYPHS_WARM = 0x3C983E59, 0xA5916FE3, 0x443043BC
TRIM                    = 0xB5C2F740
MOSS, MOSS2, MOSS3      = 0x0CCA17A6, 0x95C3461C, 0xE2C4768A
PAVING, SCORPION        = 0xD2D50FB7, 0x14C37673
GOLD, GOLDWALL, GOLDWALL2, GOLDTRIM = 0x08F99654, 0x421A7FA8, 0xDB132E12, 0x62331D1C
SUNSTONE, GOLDFACE      = 0x4491D64D, 0xFEC52033
TOONGLYPHS, DECOR, FACEBLOCK, FACEPAINT, MURAL, MURAL2 = 0x98590A3B, 0x8B3C5881, 0x969F5979, 0x00F3F317, 0xC8B11F20, 0x21732FDA
STATUEFACE, FACE        = 0x0465F448, 0x1AE10F16
ROCK, GREYROCK, CLIFF, CAVEROCK, CAVEFLOOR = 0x778530AD, 0x753FF291, 0xF0786EBE, 0x47D338A1, 0x67D0B5B4
DIRT, GRASSGROUND, GROUNDCOVER, CLIFFTOP, DIRTPATH = 0xE37333BA, 0x7F076AAD, 0x45A36DD4, 0xA9FEDB1B, 0x51CD26FF
PLANTWALL, LEAFCLUSTER, TREELEAVES, TREELEAVES2 = 0x26A79D56, 0x4BA1B1E9, 0x24E54F08, 0x70D79BE1
PLANTA, GRASS, FIGLEAF, ELEPHANT, FERN, FERN2 = 0x2A8CFF38, 0x37B5BEBB, 0x004371B2, 0x2E5907F8, 0x158DAB71, 0x6FA0DB0A
VINES, HANGVINES, MOSSVINE, FLOWER = 0x67124CF4, 0x94A1DA11, 0x5E09916A, 0x594898A4
BARK, BARK2, ROOT       = 0x21FB340D, 0x7A338683, 0x6087A714
WATERFALL, FOAM, WATER, WATER2 = 0x26DFA557, 0xD2AAF892, 0x97B84973, 0x53D74E1C
CAUSTICS, CHARCOAL      = 0xC7BC71DA, 0xCC847109
BEAM, GLOW, WHITE, MOON = 0xE10A0B72, 0xDCE95CA1, 0xA5B5FFD9, 0x20E70857
FLAME, FLAME2, LAVA     = 0x9822B0D1, 0x287F2889, 0xCFB808E5

ALBEDO = {}
for s in (GOLD, GOLDWALL, GOLDWALL2, GOLDTRIM, SUNSTONE, GOLDFACE, TRIM): ALBEDO[s] = (0.75, 0.52, 0.2)
for s in (GRASSGROUND, GROUNDCOVER, MOSS, MOSS2, MOSS3, CLIFFTOP): ALBEDO[s] = (0.22, 0.3, 0.16)
for s in (TREELEAVES, TREELEAVES2, PLANTA, GRASS, FIGLEAF, ELEPHANT, FERN, FERN2, LEAFCLUSTER, PLANTWALL): ALBEDO[s] = (0.15, 0.3, 0.1)

# Heights and sizes that more than one part of it goes by.
WELL, RIM        = 62.0, 50.0
UPPER, LOWER, DEEP = -30.0, -70.0, -150.0
SOUTH, EAST, NORTH, SOUTHWEST = 270, 0, 90, 225
DOOR             = 12.1             # Half as wide as the well's doors.
GATE             = -130.0           # The pyramid's front.
RAVINE_NEAR, RAVINE_FAR, RIVER = -318.0, -215.0, -62.0
CANYON_END       = -578.0

chance = random.Random( 1 )
place  = Place( ambient = (0.42, 0.44, 0.55) )
kit    = Kit( place, ALBEDO )
lines, pieces, own_names, way = [], [], [], []


# --------------------------------------------------------------------------------
# What the level file says, beside its place.
# --------------------------------------------------------------------------------

def numbers( values ):
	return ' '.join( ('%.2f' % v).rstrip( '0' ).rstrip( '.' ) if abs( v ) > 0.004 else '0' for v in values )


def own( name, number ):
	own_names.append( 'own     %s %d' % (name, number) )


def piece( name, x, y, z, turn = 0, *words ):
	x, y, z = kit.world( [(x, y, z)] )[0]
	turn   += math.degrees( math.atan2( kit.frame[1, 0], kit.frame[0, 0] ) )
	pieces.append( 'piece   %s %s %s' % (name, numbers( (x, y, z, turn % 360) ), ' '.join( words )) )


def move( x, y, z ):
	"""A move, as it is in the world."""
	return numbers( kit.frame[:3, :3] @ (x, y, z) )


def flag( word, x, y, z, turn, rest = '' ):
	x, y, z = kit.world( [(x, y, z)] )[0]
	turn   += math.degrees( math.atan2( kit.frame[1, 0], kit.frame[0, 0] ) )
	lines.append( '%-10s %s%s' % (word, numbers( (x, y, z, turn % 360) ), rest and ' ' + rest) )


def box_of( a, b ):
	a, b = kit.world( [a, b] )
	return numbers( [*(min( p, q ) for p, q in zip( a, b )), *(max( p, q ) for p, q in zip( a, b ))] )


def zone( signal, a, b, says = '', when = '' ):
	lines.append( 'zone    %s %s%s%s' % (signal, box_of( a, b ), when and ' when ' + when, says and ' say ' + says) )


def mood( a, b, color, distance, music = None ):
	lines.append( 'mood    %s %s %g%s' % (box_of( a, b ), numbers( color ), distance, ' %08X' % music if music else '') )


def go( how, *points ):
	"""The way through : run, jump (once) or double, to each."""
	for p in points:
		x, y, z = kit.world( [p] )[0]
		way.append( '%-7s %s' % (how, numbers( (x, y, z) )) )


def round_well( r, degrees, z = 0.0 ):
	a = math.radians( degrees )
	return (r * math.cos( a ), r * math.sin( a ), z)


# --------------------------------------------------------------------------------
# Things there are more of.
# --------------------------------------------------------------------------------

FIRE = (3.4, 1.75, 0.55)


def flames( x, y, z, size ):
	for turn in (0.3, 1.35, 2.4):
		c, s = math.cos( turn ) * size * 0.75, math.sin( turn ) * size * 0.75
		kit.card( FLAME, ((x - c, y - s, z - 0.3), (x + c, y + s, z - 0.3), (x + c * 0.7, y + s * 0.7, z + size * 1.9), (x - c * 0.7, y - s * 0.7, z + size * 1.9)), glow = (1.0, 0.95, 0.85), stops = 0, alpha = (128, 128, 0, 0) )
	for turn in (0.9, 2.5):
		c, s = math.cos( turn ) * size * 0.9, math.sin( turn ) * size * 0.9
		kit.card( FLAME2, ((x - c, y - s, z - 0.2), (x + c, y + s, z - 0.2), (x + c, y + s, z + size * 1.5), (x - c, y - s, z + size * 1.5)), (0.2, 0.0, 0.85, 0.62), glow = (1.0, 0.95, 0.8), stops = 0 )


def torch( x, y, z, out, light = 1.0, reach = 58.0 ):
	"""On a wall : out is where the wall faces (x, y)."""
	ox, oy = out
	kit.box( EDGE, (x + ox * 1.0 - 0.5, y + oy * 1.0 - 0.5, z - 2.4), (x + ox * 1.0 + 0.5, y + oy * 1.0 + 0.5, z - 0.4), faces = 'nsewb', solid = False, scale = 3 )
	kit.box( GOLDTRIM, (x + ox * 1.6 - 1.1, y + oy * 1.6 - 1.1, z - 0.5), (x + ox * 1.6 + 1.1, y + oy * 1.6 + 1.1, z + 0.4), faces = 'nsewbt', solid = False, scale = 3 )
	flames( x + ox * 1.6, y + oy * 1.6, z + 0.3, 1.9 )
	kit.lamp( (x + ox * 2.6, y + oy * 2.6, z + 2.0), tuple( c * light for c in FIRE ), 0.7, reach )


def brazier( x, y, z, light = 1.3, reach = 75.0 ):
	kit.tube( EDGE2, x, y, z, z + 3.0, 1.3, 0.8, sides = 8, scale = 4 )
	kit.tube( GOLDTRIM, x, y, z + 3.0, z + 4.2, 0.9, 2.2, sides = 8, scale = 4 )
	kit.disc( DIRT, x, y, z + 4.0, 2.1, 8, solid = False )
	flames( x, y, z + 3.9, 3.0 )
	kit.lamp( (x, y, z + 7.0), tuple( c * light for c in FIRE ), 1.0, reach )


def rubble( x, y, z, size, shader = MOSS, turn = None ):
	"""A block that fell off something."""
	with kit.turned( x, y, z, chance.uniform( 0, 90 ) if turn is None else turn ):
		w, d, h = size * chance.uniform( 0.8, 1.2 ), size * chance.uniform( 0.7, 1.1 ), size * chance.uniform( 0.5, 0.9 )
		kit.box( shader, (-w / 2, -d / 2, -0.6), (w / 2, d / 2, h), scale = 9 )


def bush( x, y, z, size = 4.0 ):
	kind = chance.choice( (FERN, FERN2, ELEPHANT, FIGLEAF, PLANTA, FERN, GRASS) )
	kit.plant( kind, x, y, z, size * chance.uniform( 0.75, 1.3 ), leaves = chance.choice( (4, 5, 6) ), lean = chance.uniform( 0.35, 0.75 ), turn = chance.uniform( 0, 6 ), high = chance.uniform( 0.6, 0.95 ) )


def water( x0, y0, x1, y1, z, deep = (0.012, 0.05, 0.06), light = 0.30, scale = 30.0, cell = 60.0 ):
	"""Deep water : a dark face, and the light that plays on it."""
	kit.quad( WHITE, (x0, y0, z - 0.25), (x1, y0, z - 0.25), (x1, y1, z - 0.25), (x0, y1, z - 0.25), glow = deep, stops = 0, solid = False, cell = cell )
	kit.quad( CAUSTICS, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), scale = scale, glow = (light * 0.6, light * 0.95, light), stops = 0, solid = False, through = True, cell = cell )


def curtain( x0, x1, y, z0, z1, wide = 14.0 ):
	"""Falling water that's seen from -Y."""
	kit.quad( WATERFALL, (x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), scale = wide, solid = False, through = True, both = True, tint = (0.95, 1.05, 1.15), stops = 0 )
	kit.quad( FOAM, (x0, y - 0.3, z0), (x1, y - 0.3, z0), (x1, y - 0.3, z1), (x0, y - 0.3, z1), scale = wide * 0.8, solid = False, through = True, both = True, stops = 0, alpha = 90 )
	kit.quad( FOAM, (x0 - 1, y - 0.8, z0), (x1 + 1, y - 0.8, z0), (x1, y - 0.3, z0 + 6), (x0, y - 0.3, z0 + 6), coords = (0, 0, (x1 - x0) / 8, 1), solid = False, through = True, both = True, stops = 0 )


def beam( low, high, wide_low, wide_high, glow, turns ):
	"""Light that falls from high to low : sheets of it, at these turns, that fade out at their sides."""
	for turn in turns:
		side, rows = np.array( (math.cos( turn ), math.sin( turn ), 0.0) ), []
		for middle, wide in ((low, wide_low), (high, wide_high)): rows.append( [np.asarray( middle, float ) + side * wide * (i / 4 - 1) for i in range( 9 )] )
		fades     = [math.cos( math.pi / 2 * (i / 4 - 1) ) ** 2 for i in range( 9 )]
		triangles = [t for i in range( 8 ) for t in ((i, i + 1, i + 10), (i, i + 10, i + 9))]
		kit.add( BEAM, rows[0] + rows[1], [(i / 8 + turn, v) for v in (0.95, 0.55) for i in range( 9 )], triangles, glow = glow, through = True, solid = False, both = True, stops = 0 )
		kit.batches[-1].colors = [[c * fade for c in glow] for _ in range( 2 ) for fade in fades]


def idol( x, y, z ):
	"""One of the five treasures, over a small stand (z : what that's on)."""
	kit.box( EDGE, (x - 1.4, y - 1.4, z), (x + 1.4, y + 1.4, z + 1.4), scale = 3 )
	kit.lamp( (x, y, z + 5.0), (1.5, 1.05, 0.35), 0.8, 24.0, harry = False )
	piece( 'idol', x, y, z + 1.5, 0, 'spin 5 treasure aside' )


# --------------------------------------------------------------------------------
# A. The canyon : up +Y from y -560 to the ravine.
# --------------------------------------------------------------------------------

def canyon_middle( y ): return 16.0 * math.sin( (y - RAVINE_NEAR) / 42.0 ) * smooth( RAVINE_NEAR, RAVINE_NEAR - 45, y )
def canyon_floor( y ):  return 8.0 * smooth( -399, -394, y ) - 5.0 * smooth( -455, -449, y ) * (1 - smooth( -437, -431, y ))


def canyon_half( y, side ):
	half = 23.0 + 5.0 * noise( y / 37.0, side * 5.0, seed = 3 )
	if side < 0: half += 24.0 * smooth( -468, -459, y ) * (1 - smooth( -431, -422, y ))     # The waterfall's hollow.
	if side > 0: half += 13.0 * smooth( -385, -372, y )
	return half * (0.25 + 0.75 * smooth( CANYON_END, CANYON_END + 22, y ))


def canyon():
	ys = [CANYON_END + 6.5 * i for i in range( int( (RAVINE_NEAR + 2 - CANYON_END) / 6.5 ) + 1 )] + [RAVINE_NEAR + 2]
	walls = { -1 : [], 1 : [] }
	ground = []
	for y in ys:
		middle, z = canyon_middle( y ), canyon_floor( y )
		left, right = middle - canyon_half( y, -1 ), middle + canyon_half( y, 1 )
		row = []
		for i in range( 11 ):
			t = i / 10
			x = left + (right - left) * t
			row.append( (x, y, z + 0.5 * rough( x / 9, y / 9, seed = 5 ) + 2.6 * abs( t * 2 - 1 ) ** 5) )
		ground.append( row )
		for side, foot in ((-1, row[0]), (1, row[-1])):
			column = [foot]
			high   = 62 + 12 * noise( y / 40, side * 3.0, seed = 9 )
			for j in range( 1, 9 ):
				t = j / 8
				out = 3.0 + 9.0 * t + 6.5 * rough( y / 17, t * high / 15, side * 7, seed = 11 ) * min( 1, t * 2.5 )
				column.append( (foot[0] + side * out, y + 2.5 * rough( y / 12, t * 5, side, seed = 14 ), foot[2] + high * t) )
			for back in (14, 40): column.append( (foot[0] + side * (14 + back), y, foot[2] + high + 3 * noise( y / 15, back, seed = 2 )) )
			walls[side].append( column )
	kit.grid( GRASSGROUND, ground, flat = True, scale = 15 )
	# A path of trodden earth, and leaves along the foot of the cliffs.
	rows = []
	for y in ys:
		if y < CANYON_END + 14: continue
		x, z = canyon_middle( y ), canyon_floor( y )
		rows.append( [(x + 7.5 * t, y, z + 0.32 + 0.5 * rough( (x + 7.5 * t) / 9, y / 9, seed = 5 )) for t in (-1, -0.4, 0.4, 1)] )
	kit.ribbon( DIRTPATH, rows, 18 )
	for side in (-1, 1):
		rows = []
		for i, y in enumerate( ys ):
			x, z = canyon_middle( y ) + side * canyon_half( y, side ), canyon_floor( y )
			if side < 0 and -462 < y < -426: continue
			rows.append( [(x - side * (6 + 2 * noise( y / 9, side, seed = 6 )), y, z + 0.5), (x - side * 2.2, y, z + 3.4 + noise( y / 5, side, seed = 7 )), (x + side * 1.0, y, z + 6.5 + 2 * noise( y / 7, side, seed = 8 ))][::side * -1 if side > 0 else 1] )
			if len( rows ) > 1 and rows[-1][0][1] - rows[-2][0][1] > 8:
				kit.ribbon( GROUNDCOVER, rows[:-1], 10, both = True )
				rows = rows[-1:]
		kit.ribbon( GROUNDCOVER, rows, 10, both = True )
	kit.grid( CLIFF, [column[::-1] for column in walls[-1]], scale = 26 )
	kit.grid( CLIFF, walls[1], scale = 26 )
	# Behind the start.
	kit.grid( CLIFF, [[(x, CANYON_END + 3 + 2 * rough( x / 9, z / 9, seed = 21 ), z) for x in range( 40, -41, -8 )] for z in range( -2, 72, 8 )][::1], scale = 26 )


def canyon_things():
	# A paved way that was, and is still there in places.
	for y in range( -562, int( RAVINE_NEAR ), 7 ):
		if -458 < y < -428 or -403 < y < -390 or -506 < y < -494: continue
		for side in (-1, 0, 1):
			if chance.random() < 0.35: continue
			x, z = canyon_middle( y ) + side * 5.6 + chance.uniform( -0.6, 0.6 ), canyon_floor( y )
			with kit.turned( x, y + chance.uniform( -1, 1 ), z, chance.uniform( -9, 9 ) ):
				kit.box( PAVING, (-2.5, -3.0, -0.5), (2.5, 3.0, 0.75 + chance.uniform( 0, 0.25 )), faces = 'tnsew', scale = 7, solid = False )
	# The first wall, fallen in the middle.
	y, m = -500.0, canyon_middle( -500 )
	kit.box( MOSS, (m - 34, y - 3, -2), (m - 8, y + 3, 13), scale = 13 )
	kit.box( MOSS2, (m - 8, y - 3, -2), (m + 6, y + 3, 4.6), scale = 13 )
	kit.box( MOSS, (m + 6, y - 3, -2), (m + 34, y + 3, 10), scale = 13 )
	kit.box( BLOCK_OUT, (m - 24, y - 3.6, 13), (m - 9, y + 3.6, 16), scale = 12 )
	for x, dy, size in ((-5, -7, 3.4), (3, -8.5, 2.6), (7, 7, 4.0), (-9, 8, 3.0), (12, -7, 4.4)): rubble( m + x, y + dy, 0, size )
	# Heads of stone beside the way.
	for y, side in ((-530, 1), (-478, -1), (-416, 1), (-350, -1)):
		m, z = canyon_middle( y ), canyon_floor( y )
		x = m + side * 16
		kit.box( MOSS2, (x - 4.5, y - 4.5, z - 1), (x + 4.5, y + 4.5, z + 4), scale = 10 )
		kit.box( FACEBLOCK, (x - 3.6, y - 3.6, z + 4), (x + 3.6, y + 3.6, z + 12.5), top = MOSS2, fit = True )
		kit.box( BLOCK_OUT2, (x - 4.3, y - 4.3, z + 12.5), (x + 4.3, y + 4.3, z + 14.5), faces = 'tbnsew', scale = 9 )
	# The stream, and stones over it.
	m = canyon_middle( -443 )
	water( m - 60, -456, m + 32, -430, -2.4, light = 0.22, scale = 22 )
	for dy, dx in ((-7.5, 1.5), (0.5, -1.5), (8.5, 1.0)):
		kit.tube( MOSS3, m + dx, -443 + dy, -6, -0.2, 3.6, 3.1, sides = 9, scale = 8 )
		kit.disc( PAVING, m + dx, -443 + dy, -0.2, 3.1, 9, scale = 8 )
	# The waterfall, and what's behind it.
	x = m - 37
	kit.quad( WATERFALL, (x, -433, -3), (x, -455, -3), (x - 1, -455, 60), (x - 1, -433, 60), scale = 16, solid = False, through = True, both = True, stops = 0, tint = (0.9, 1.0, 1.1) )
	kit.quad( FOAM, (x + 0.6, -433, -3), (x + 0.6, -455, -3), (x - 0.4, -455, 60), (x - 0.4, -433, 60), scale = 13, solid = False, through = True, both = True, stops = 0, alpha = 90 )
	kit.quad( FOAM, (x + 2, -432, -2.6), (x + 2, -456, -2.6), (x + 0.3, -455, 4), (x + 0.3, -433, 4), coords = (0, 0, 3, 1), solid = False, through = True, both = True, stops = 0 )
	kit.box( MOSS3, (x - 15, -449, -5), (x - 5, -439, 0.6), scale = 10 )
	idol( x - 10, -444, 0.6 )
	# Up to the ravine : two steps of old blocks.
	m = canyon_middle( -398 )
	kit.box( MOSS, (m - 13, -404, -1), (m + 11, -396, 4.2), top = PAVING, scale = 11 )
	kit.box( MOSS2, (m - 15, -396, -1), (m + 13, -388, 8.3), top = PAVING, scale = 11 )
	rubble( m + 15, -402, 0, 5 )
	rubble( m - 18, -405, 0, 6 )
	# A gate without its door, where the canyon opens.
	m, z = canyon_middle( -340 ), 8.0
	for side in (-1, 1): kit.column( m + side * 13, -340, z, z + 20, 2.6, GLYPH, BLOCK_OUT, sides = 8, band = TRIM )
	kit.box( BLOCK_OUT2, (m - 19, -343.4, z + 20), (m + 8, -336.6, z + 25), faces = 'tbnsew', scale = 10 )
	brazier( m - 13, -350, z, 1.1, 60 )
	brazier( m + 13, -350, z, 1.1, 60 )
	for y in range( -560, -320, 40 ): kit.lamp( (canyon_middle( y ) + 10 * math.sin( y ), y, 40), (5.0, 7.2, 9.4), 6.0, 105, harry = False )
	# Everything that grows.
	for i in range( 170 ):
		y    = chance.uniform( CANYON_END + 14, RAVINE_NEAR - 6 )
		side = chance.choice( (-1, 1) )
		half = canyon_half( y, side )
		if side < 0 and -462 < y < -426: continue
		x = canyon_middle( y ) + side * (half - chance.uniform( 0.5, 9.0 ))
		bush( x, y, canyon_floor( y ) + 0.8, chance.uniform( 4.0, 8.0 ) )
	for i in range( 22 ):
		y, side = CANYON_END + 18 + i * 11.5, -1 if i % 2 else 1
		if side < 0 and -470 < y < -418: continue
		x = canyon_middle( y ) + side * (canyon_half( y, side ) - 3.5)
		kit.tree( x, y, canyon_floor( y ), chance.uniform( 36, 58 ), chance.uniform( 1.7, 2.8 ), chance.choice( (BARK, BARK2) ), chance.choice( (TREELEAVES, TREELEAVES2) ), chance, crown = chance.uniform( 17, 26 ), vines = VINES )
	for i in range( 46 ):
		y, side = chance.uniform( CANYON_END, RAVINE_NEAR - 4 ), chance.choice( (-1, 1) )
		x = canyon_middle( y ) + side * (canyon_half( y, side ) + chance.uniform( 14, 34 ))
		kit.tree( x, y, canyon_floor( y ) + 58, chance.uniform( 12, 24 ), 1.6, BARK, chance.choice( (TREELEAVES, TREELEAVES2) ), chance, crown = chance.uniform( 16, 24 ), count = 7, solid = False )
	for i in range( 26 ):
		y, side = chance.uniform( CANYON_END + 10, RAVINE_NEAR - 10 ), chance.choice( (-1, 1) )
		x    = canyon_middle( y ) + side * (canyon_half( y, side ) + 1.0)
		z, w = canyon_floor( y ) + chance.uniform( 26, 50 ), chance.uniform( 4, 8 )
		kit.card( chance.choice( (HANGVINES, VINES, MOSSVINE) ), ((x, y - w, z - 26), (x, y + w, z - 26), (x + side * 4, y + w, z), (x + side * 4, y - w, z)), normal = (-side, 0, 0.6) )


# --------------------------------------------------------------------------------
# B. The ravine, and the causeway over it.
# --------------------------------------------------------------------------------

def cliff_face( y0, side, height, back ):
	"""Along X. side 1 : it faces +Y (the near one), -1 : -Y. height( x ) : its top."""
	xs   = [-230 + 9.2 * i for i in range( 51 )]
	rows = []
	for j in range( 11 ):
		row = []
		for x in xs:
			top = height( x )
			t   = j / 10
			z   = RIVER - 3 + (top - RIVER + 3) * t
			out = side * (7.0 * (1 - t) + 7.0 * rough( x / 19, z / 17, seed = 30 + side ) * (1 - t ** 6))
			row.append( (x, y0 + out, z) )
		rows.append( row )
	rows.append( [(x, y0 - side * back, height( x ) + 2 * noise( x / 14, 3.0, seed = 4 ) * min( 1, abs( height( x ) - height( 0 ) ) / 9 )) for x in xs] )
	if side > 0: rows = [row[::-1] for row in rows]
	kit.grid( CLIFF, rows, scale = 30 )


def near_top( x ):
	left, right = canyon_middle( RAVINE_NEAR ) - canyon_half( RAVINE_NEAR, -1 ), canyon_middle( RAVINE_NEAR ) + canyon_half( RAVINE_NEAR, 1 )
	return 7.6 + 56 * max( 1 - smooth( left - 11, left - 1, x ), smooth( right + 1, right + 11, x ) )


def ravine():
	cliff_face( RAVINE_NEAR, 1, near_top, 34 )
	cliff_face( RAVINE_FAR, -1, lambda x: -0.4, 9 )
	for x, way_out in ((-228, 1), (228, -1)):   # Its ends, far in the mist.
		rows = [[(x + 5 * rough( y / 15, z / 15, seed = 8 ), y, z) for y in (range( -330, -199, 13 ) if way_out < 0 else range( -200, -331, -13 ))] for z in range( -65, 61, 14 )]
		kit.grid( CLIFF, rows, scale = 30 )
		# The river comes down one and leaves under the other : great falls, and the jungle over them.
		wild = random.Random( 5 )
		with kit.turned( x, -266, 0, 90 * way_out ):
			for x0, x1, forward, top in ((-24, 20, 9, 47), (-48, -31, 7.5, 46), (32, 42, 7.5, 47)): curtain( x0, x1, -forward, RIVER, top, 18 )
			for i in range( 7 ): kit.tree( -60 + 20 * i, wild.uniform( 6, 18 ), 38, wild.uniform( 16, 30 ), 1.8, BARK, wild.choice( (TREELEAVES, TREELEAVES2) ), wild, crown = wild.uniform( 20, 28 ), count = 6, solid = False )
	for x, wide in ((-150, 26), (118, 20), (176, 14)):
		kit.quad( WATERFALL, (x - wide / 2, RAVINE_FAR - 11, RIVER), (x + wide / 2, RAVINE_FAR - 11, RIVER), (x + wide / 2, RAVINE_FAR - 1, 1), (x - wide / 2, RAVINE_FAR - 1, 1), scale = 18, solid = False, through = True, both = True, stops = 0, tint = (0.95, 1.05, 1.15) )
	with kit.model( [(0, -266, RIVER, 0)] ) as number:
		water( -230, -64, 230, 64, 0, (0.02, 0.055, 0.085), 0.34, 44 )
		kit.solid_box( (-230, -64, -1), (230, 64, 0) )
	own( 'river', number )
	piece( 'river', 0, -266, RIVER, 0, 'deadly aside' )

	# The causeway : what's left of it.
	def stretch( y0, y1, z, half = 7.0, legs = True ):
		kit.box( BLOCK_OUT, (-half, y0, z - 3.4), (half, y1, z), top = PAVING, faces = 'tbnsew', scale = 11 )
		for side in (-1, 1): kit.box( GLYPH2, (side * half - 0.5, y0 + 0.4, z - 2.6), (side * half + 0.5, y1 - 0.4, z - 0.6), faces = 'nsewtb', scale = 5, solid = False )
		if legs:
			middle = (y0 + y1) / 2
			kit.box( MOSS, (-half + 1.6, middle - 3.4, RIVER - 4), (half - 1.6, middle + 3.4, z - 3.4), faces = 'nsew', scale = 13 )
			kit.box( BLOCK_OUT2, (-half + 0.6, middle - 4.4, z - 8), (half - 0.6, middle + 4.4, z - 3.4), faces = 'bnsew', scale = 11, solid = False )
	z = 7.8
	stretch( -319, -299, z )
	stretch( -290, -278, 6.8 )
	stretch( -255, -240, 4.2 )
	stretch( -222, -209, 0.4 )
	piece( 'slab', 0, -271.5, 5.8, 0, 'crumble 0.9 3' )
	piece( 'slab', 0, -261.5, 5.0, 0, 'crumble 0.9 3' )
	piece( 'slab', 0, -231, 2.4, 0, 'move 0 0 -3 5' )
	for y, z in ((-300, 7.8), (-242, 4.2), (-219, 0.4)):
		for side in (-1, 1):
			if (y, side) == (-300, 1): continue
			kit.box( EDGE2, (side * 5.8 - 0.9, y - 0.9, z), (side * 5.8 + 0.9, y + 0.9, z + 5.5), scale = 4 )
	# Under it, on a pier that broke off : another idol.
	kit.box( MOSS2, (13, -253, RIVER - 4), (21, -243, -2.5), top = PAVING, scale = 11 )
	idol( 17.5, -248, -2.5 )
	bush( 19.8, -244, -2.5, 3 )
	kit.lamp( (0, -266, 26), (0.3, 0.42, 0.7), 4, 120, harry = False )


# --------------------------------------------------------------------------------
# C. The plaza, the pyramid and its mouth.
# --------------------------------------------------------------------------------

def plaza():
	kit.quad( FLOOR2, (-58, RAVINE_FAR - 1, 0), (58, RAVINE_FAR - 1, 0), (58, GATE - 45, 0), (-58, GATE - 45, 0), scale = 16, cell = 9 )
	for side in (-1, 1):
		for near, y0, y1 in ((58, -216, GATE + 1), (129, GATE + 1, 215)):
			a, b = (near, 230) if side > 0 else (-230, -near)
			kit.quad( GRASSGROUND, (a, y0, -0.3), (b, y0, -0.3), (b, y1, -0.3), (a, y1, -0.3), scale = 18, cell = 24 )
		kit.quad( FLOOR2, *(((34, GATE - 45, 0), (58, GATE - 45, 0), (58, GATE, 0), (34, GATE, 0)) if side > 0 else ((-58, GATE - 45, 0), (-34, GATE - 45, 0), (-34, GATE, 0), (-58, GATE, 0))), scale = 16 )
		# Broken walls on both sides, and nothing gets past them.
		x = side * 52
		for y0, y1, high in ((-214, -203, 13), (-203, -190, 7), (-190, -172, 15), (-172, -150, 11), (-150, -131, 16)):
			kit.box( MOSS if high > 10 else MOSS2, (x - 2.5, y0, -1), (x + 2.5, y1, high), scale = 13 )
		kit.solid_box( (x - 2.5 if side > 0 else x - 5, -218, 0), (x + 5 if side > 0 else x + 2.5, -128, 90) )
		brazier( side * 24, -204, 0 )
		for y in (-196, -184):   # What's left of a row of columns.
			kit.column( side * 38, y, 0, chance.uniform( 11, 24 ), 2.6, GLYPH, BLOCK_OUT, sides = 8 )
		rubble( side * 33, -190, 0, 5 )
	for i in range( 34 ):
		side = chance.choice( (-1, 1) )
		bush( side * chance.uniform( 41, 48.5 ), chance.uniform( -212, -134 ), 0, chance.uniform( 3, 6 ) )
	for i in range( 26 ):
		side = chance.choice( (-1, 1) )
		kit.tree( side * chance.uniform( 64, 120 ), chance.uniform( -208, -140 ), 0, chance.uniform( 26, 46 ), 2.0, BARK, chance.choice( (TREELEAVES, TREELEAVES2) ), chance, crown = chance.uniform( 17, 25 ), count = 7, solid = False, vines = VINES if i % 3 == 0 else None )


def pyramid():
	kit.cell = 13.0
	tiers = 5
	halves = [-GATE - 11 * i for i in range( tiers )]
	for i, half in enumerate( halves ):
		z0, z1 = i * 10.0, i * 10.0 + 10
		inner  = halves[i + 1] if i + 1 < tiers else None
		for degrees in (0, 90, 180, 270):
			with kit.turned( 0, 0, 0, degrees ):
				holes = [(half - 30, half + 30, 0, 40)] if degrees == 0 and i < 3 else ()
				kit.wall( (-half, -half), (half, -half), z0, z1, BLOCK_OUT, holes, bands = ((z1 - 2.6, z1, GLYPH2 if i % 2 else BLOCK_OUT2, 9),), scale = 14 )
				if inner and degrees == 0 and i < 2:   # (The gatehouse goes through these.)
					for side in (-1, 1): kit.quad( MOSS3, *((p if side > 0 else (-p[0], *p[1:])) for p in ((30, -half, z1), (half, -half, z1), (inner, -inner, z1), (30, -inner, z1))[::side]), scale = 14 )
				elif inner: kit.quad( MOSS3, (-half, -half, z1), (half, -half, z1), (inner, -inner, z1), (-inner, -inner, z1), scale = 14 )
	# The summit : from the well's round rim out to a square.
	half = halves[-1]
	for i in range( 48 ):
		p, q = ((i + k - 0.5) * 7.5 for k in (0, 1))
		def edge( degrees ):
			c, s = math.cos( math.radians( degrees ) ), math.sin( math.radians( degrees ) )
			far = half / max( abs( c ), abs( s ) )
			return (c * far, s * far, RIM)
		kit.quad( FLOOR2, round_well( WELL, q, RIM ), round_well( WELL, p, RIM ), edge( p ), edge( q ), scale = 16, cell = 8 )
	kit.cell = 7.0


def gatehouse():
	front, back, high = GATE - 45, GATE, 36
	kit.wall( (-34, front), (34, front), 0, high, BLOCK_OUT, [(25, 43, 0, 17)], bands = ((0, 4, MOSS, 12), (30, 36, GLYPH, 10)), scale = 14 )
	for side in (-1, 1):
		a, b = ((34, front), (34, back)) if side > 0 else ((-34, back), (-34, front))
		kit.wall( a, b, 0, high, BLOCK_OUT, bands = ((0, 4, MOSS, 12), (30, 36, GLYPH, 10)), scale = 14 )
	kit.quad( MOSS3, (-34, front, high), (34, front, high), (34, back + 24, high), (-34, back + 24, high), scale = 14 )
	kit.box( BLOCK_OUT2, (-36, front - 2, high), (36, front + 1.5, high + 3.5), faces = 'tbnsew', scale = 11 )
	# Stairs that nobody uses any more, from its roof to the summit.
	kit.stairs( -15, 15, -110, -86, high - 6, RIM, STEPS, 12, 9 )
	# The face : its mouth is the door.
	y = front
	for side in (-1, 1):
		kit.box( BLOCK_OUT2, (side * 14 - 6, y - 4.5, 21), (side * 14 + 6, y, 24), faces = 'tbsew', scale = 9 )          # Brows.
		kit.box( EDGE, (side * 13 - 4.5, y - 2, 25 - 9), (side * 13 + 4.5, y, 21), faces = 'tbsew', scale = 6, solid = False )
		kit.disc( WHITE, 0, 0, 0, 0.1, 6, solid = False, drawn = False )
		kit.ball( CHARCOAL, side * 13, y - 1.7, 18.4, 2.2, sides = 12, rows = 8, glow = (1.0, 0.95, 0.8), solid = False, scale = 5 )
		kit.lamp( (side * 13, y - 6.5, 18.4), (2.0, 1.0, 0.25), 1.0, 40 )
		kit.box( STATUEFACE, (side * 27 - 5, y - 3, 3), (side * 27 + 5, y, 15), faces = 'tbsew', fit = True )
		kit.tube( BLOCK_OUT2, side * 7.2, y - 2.2, 10.5, 17, 0.15, 1.7, sides = 4, solid = False, a0 = 0.78, scale = 6, tint = (1.5, 1.45, 1.3) )   # Fangs.
		kit.tube( BLOCK_OUT2, side * 7.2, y - 2.2, 0, 4.5, 1.7, 0.2, sides = 4, solid = False, a0 = 0.78, scale = 6, tint = (1.5, 1.45, 1.3) )
		torch( side * 19.5, y, 9, (0, -1) )
	for x in (-3.9, 0, 3.9): kit.tube( BLOCK_OUT2, x, y - 1.8, 13, 17, 0.12, 1.4, sides = 4, solid = False, a0 = 0.78, scale = 6, tint = (1.5, 1.45, 1.3) )
	kit.box( BLOCK_OUT2, (-10, y - 4, 17), (10, y, 20), faces = 'tbsew', scale = 8 )
	kit.box( BLOCK_OUT, (-3.5, y - 5.5, 20), (3.5, y, 27), faces = 'tbsew', scale = 8 )
	kit.quad( SUNSTONE, (-4.5, y - 0.3, 26.5), (4.5, y - 0.3, 26.5), (4.5, y - 0.3, 35.5), (-4.5, y - 0.3, 35.5), coords = (0, 0, 1, 1), solid = False )

	# The hall inside : a door, and two stones that open it.
	low, far, top = front + 4, GATE - 2, 25.0
	bands = ((0, 2.4, EDGE, 6), (14, 18, GLYPH, 10), (22, 25, TRIM, 8))
	with kit.turned( 0, front, 0, 0 ): kit.tunnel( (-9, 0, 0), (9, 4, 17), floor = FLOOR, wall = BLOCK, ceiling = BLOCK2 )
	kit.room( (-28, low, 0), (28, far, top), FLOOR, BLOCK, BLOCK2, { 's' : [(-9, 9, 0, 17)], 'n' : [(-9, 9, 0, 17)] }, bands )
	kit.frame_door( -9, 9, 0, 17, far, EDGE2 )
	for side in (-1, 1):
		for y in (low + 9, far - 10): kit.column( side * 12.5, y, 0, top, 1.9, GLYPH, BLOCK2, band = GOLDTRIM )
		kit.box( BLOCK2, (side * 23 - 5, low + 1, 0), (side * 23 + 5, low + 12, 4.4), top = FLOOR, scale = 11 )
		kit.box( BLOCK3, (side * 23 - 5, low + 12, 0), (side * 23 + 5, low + 24, 9.0), top = FLOOR, scale = 11 )
		kit.quad( MURAL if side < 0 else MURAL2, *(((-27.8, low + 6, 11), (-27.8, low + 30, 11), (-27.8, low + 30, 21), (-27.8, low + 6, 21)) if side < 0 else ((27.8, low + 30, 11), (27.8, low + 6, 11), (27.8, low + 6, 21), (27.8, low + 30, 21))), coords = (0, 0, 2, 1), solid = False )
		piece( 'plate', side * 23, low + 18, 9.0, 0, 'gives %s say %s' % (('left', 'The left eye opens') if side < 0 else ('right', 'The right eye opens')) )
		torch( side * 28, far - 6, 10, (-side, 0) )
	torch( -15, far, 12, (0, -1), 0.8 )
	torch( 15, far, 12, (0, -1), 0.8 )
	with kit.model( [(0, far + 2, 0, 0)] ) as number:
		kit.box( SUNBLOCK, (-9.2, -1.2, 0), (9.2, 1.2, 17.2), scale = 9.2, fit = True )
	own( 'gate', number )
	piece( 'gate', 0, far + 2, 0, 0, 'when left when right move 0 0 -17.6 2.5' )

	# Down to the well.
	y0, y1 = far, -61.0
	kit.tunnel( (-9, y0, 0), (9, y0 + 6, 17), floor = FLOOR, wall = BLOCK, ceiling = BLOCK2 )
	kit.stairs( -9, 9, y0 + 6, -74, 0, UPPER, STEPS, 25 )
	kit.tunnel( (-9, y0 + 6, 0), (9, -74, 17), drop = -UPPER, wall = BLOCK, ceiling = BLOCK2, bands = ((0, 13, BLOCK), (13, 17, GLYPH)) )
	kit.tunnel( (-9, -74, UPPER), (9, -70, UPPER + 17), floor = FLOOR, wall = BLOCK, ceiling = BLOCK2 )
	kit.wall( (DOOR, -70), (-DOOR, -70), UPPER, UPPER + 20, BLOCK3, [(DOOR - 9, DOOR + 9, UPPER, UPPER + 17)] )
	for y in (-112, -90):
		z = -30 * (y - y0 - 6) / (-74 - y0 - 6)
		for side in (-1, 1): torch( side * 9, y, z + 9.5, (-side, 0), 0.8, 48 )


# --------------------------------------------------------------------------------
# D. The well.
# --------------------------------------------------------------------------------

WELL_DOORS = ((SOUTH, UPPER, 20), (EAST, UPPER, 22), (EAST, LOWER, 20), (NORTH, LOWER, 24), (SOUTHWEST, DEEP, 20))   # Where, how low, how high.


def well():
	bands = ((DEEP, DEEP + 3, EDGE, 8), (DEEP + 3, DEEP + 16, GOLDWALL, 13), (DEEP + 16, DEEP + 20, GOLDTRIM, 6), (-108, -102, GLYPH, 12), (LOWER - 9, LOWER - 4, GLYPH2, 10), (LOWER - 4, LOWER + 26, BLOCK2, 14),
		(UPPER - 9, UPPER - 4, GLYPH, 10), (UPPER - 4, 0, BLOCK, 14), (8, 13, TRIM, 10), (13, 42, BLOCK_OUT, 14), (42, RIM, GLYPH, 12))
	for i in range( 48 ):
		middle = i * 7.5
		p, q   = round_well( WELL, middle + 3.75 ), round_well( WELL, middle - 3.75 )
		holes  = []
		for angle, z, high in WELL_DOORS:
			if abs( (middle - angle + 180) % 360 - 180 ) < 8: holes.append( (-1, 99, z, z + high) )
		length = math.hypot( q[0] - p[0], q[1] - p[1] )
		along  = ((q[0] - p[0]) / length, (q[1] - p[1]) / length)
		kit.wall( p[:2], q[:2], DEEP, RIM, MOSS if (i * 7) % 5 else BLOCK3, holes, bands, 14, shift = -i * length - (p[0] * along[0] + p[1] * along[1]), cell = 8.2 )
	# Doorways through its wall, and what shuts them once the water comes.
	with kit.model( [(*round_well( WELL + 2, a )[:2], z + 26, a - 90) for a, z, h in WELL_DOORS] ) as number:
		kit.box( SUNBLOCK, (-DOOR - 0.6, -1.0, 0), (DOOR + 0.6, 1.0, 24.5), scale = 12, fit = True )
	own( 'shutter', number )
	for angle, z, high in WELL_DOORS:
		with kit.turned( 0, 0, 0, angle - 90 ):
			inner = WELL * math.cos( math.radians( 11.25 ) )
			kit.tunnel( (-DOOR, inner - 0.05, z), (DOOR, 70, z + high), floor = FLOOR, wall = BLOCK3, ceiling = BLOCK2 )
			kit.quad( FLOOR, (-DOOR, inner - 2.5, z - 0.02), (DOOR, inner - 2.5, z - 0.02), (DOOR, inner, z - 0.02), (-DOOR, inner, z - 0.02) )
			# (The eastern ones are over each other : the lower one comes up out of the floor.)
			from_below = (angle, z) == (EAST, LOWER)
			piece( 'shutter', 0, 65.5, z - 25 if from_below else z + high + 0.5, 0, 'when sun move', move( 0, 0, 24.8 if from_below else -24.8 ), '1.2 aside' )
			if z > DEEP:
				for side in (-1, 1): torch( side * 15.5, inner - 1.0, z + 10, (0, -1), 0.9, 55 )
	# Its ledges : what's left of them.
	for a0, a1 in ((258.75, 296.25), (307.5, 326.25), (341.25, 371.25)):
		kit.ledge( 48, WELL, UPPER, 4, a0, a1, FLOOR, GLYPH, BLOCK2 )
	for a0, a1 in ((-11.25, 26.25), (37.5, 48.75), (71.25, 101.25)):
		kit.ledge( 48, WELL, LOWER, 4, a0, a1, FLOOR, GLYPH2, BLOCK2 )
	x, y, z = round_well( 55, 333.5, UPPER )
	piece( 'slab', x, y, z + 0.2, 333.5 - 90, 'crumble 1.2 3' )
	x, y, z = round_well( 55, 60, LOWER )
	piece( 'slab', x, y, z + 0.2, 60 - 90, 'move 0 0 5 5' )
	# The way north opens once he has been under the hall of blades : or he could just drop to it from the ledge above.
	piece( 'shutter', 0, 68.4, LOWER, 0, 'when crossed move 0 0 -24.9 3 aside' )
	zone( 'crossed', (148, -14, LOWER - 2), (176, 22, LOWER + 9), 'Stone grinds in the north' )
	# Vines and water down its side.
	for i in range( 30 ):
		a, z, long = chance.uniform( 0, 360 ), chance.choice( (RIM, RIM, RIM, 10, UPPER - 4, LOWER - 4) ), chance.uniform( 18, 42 )
		if z != RIM and not (258 < a or a < 100): z = RIM
		if z == UPPER - 4 or z == LOWER - 4 or z == 10:   # (Not in front of the doors.)
			if min( abs( (a - door + 180) % 360 - 180 ) for door in (0, 90, 180, 270) ) < 22: continue
		r = 47.8 if z < 0 else WELL - 0.8
		if z == RIM: r = WELL - 0.8
		with kit.turned( 0, 0, 0, a - 90 ):
			w = chance.uniform( 3, 7 )
			kit.card( chance.choice( (HANGVINES, VINES, MOSSVINE) ), ((-w, r, z - long), (w, r, z - long), (w, r, z + 0.4), (-w, r, z + 0.4)), normal = (0, -1, 0.4) )
	for a in (140, 200, 312):
		with kit.turned( 0, 0, 0, a - 90 ):
			kit.quad( WATERFALL, (-4, WELL - 5, DEEP), (4, WELL - 5, DEEP), (3, WELL - 1.3, 6), (-3, WELL - 1.3, 6), scale = 12, solid = False, through = True, both = True, stops = 0, tint = (0.9, 1.0, 1.1) )


def sun_chamber():
	kit.disc( FLOOR, 0, 0, DEEP, WELL, 48, 30, scale = 14 )
	kit.disc( GLYPH, 0, 0, DEEP, 30, 48, 16, coords = 16, a0 = 0, rings = 2 )
	for r, z, top in ((17, DEEP + 1.5, SUNBLOCK), (12, DEEP + 3.0, FLOOR2)):
		kit.tube( GOLDTRIM, 0, 0, z - 1.5, z, r, sides = 24, scale = 5 )
		kit.disc( EDGE if r > 15 else GOLD, 0, 0, z, r, 24, scale = 10 )
	kit.tube( GOLDWALL, 0, 0, DEEP + 3, DEEP + 7, 3.4, 2.6, sides = 8, scale = 8 )
	kit.disc( GOLD, 0, 0, DEEP + 7, 2.6, 8, scale = 6 )
	for i in range( 8 ):
		a = 22.5 + 45 * i
		if i == 4: a = 197
		if i == 5: a = 253
		x, y, z = round_well( 44, a, DEEP )
		kit.column( x, y, z, z + 26, 2.6, GOLDWALL2, GOLDTRIM, sides = 10, band = SUNSTONE )
		kit.ball( GOLD, x, y, z + 28.4, 2.6, sides = 10, rows = 6, solid = False )
	for a in (0, 72, 144, 288): brazier( *round_well( 30, a + 20, DEEP ), 1.0, 80 )
	kit.lamp( (0, 0, DEEP + 13), (4.2, 2.8, 0.9), 2.5, 120 )
	# The light that falls on it from above.
	turns = [math.pi * i / 3 for i in range( 3 )]
	beam( (0, 0, RIM), (0, 0, RIM + 260), 13, 24, (0.12, 0.11, 0.07), turns )
	beam( (0, 0, DEEP + 2), (0, 0, RIM), 15, 13, (0.17, 0.17, 0.14), turns )
	piece( 'sun', 0, 0, DEEP + 12.4, 0, 'spin 6 take gives sun say The sun is yours. Now climb!' )


# --------------------------------------------------------------------------------
# E. East, upstairs : the hall of blades. Then down the shaft, and back under it.
# --------------------------------------------------------------------------------

def blades():
	with kit.turned( 0, 0, 0, EAST - 90 ):
		z, pit, top = UPPER, UPPER - 13, UPPER + 27
		bands = ((z - 13, z - 1, BLOCK3, 13), (z - 1, z + 1.5, EDGE, 5), (z + 13, z + 17, GLYPH2, 10))
		kit.room( (-17, 70, pit), (17, 150, top), CAVEFLOOR, BLOCK, BLOCK2, { 's' : [(-DOOR, DOOR, z, z + 22)], 'n' : [(-DOOR, DOOR, z, z + 20)] }, bands )
		for y0, y1 in ((70, 93), (102, 118), (127, 143), (147, 150)):
			kit.box( BLOCK3, (-5.5, y0, pit), (5.5, y1, z), top = FLOOR, scale = 11 )
			for side in (-1, 1): kit.box( GOLDTRIM, (side * 5.5 - 0.3, y0, z - 1.4), (side * 5.5 + 0.3, y1, z - 0.3), solid = False, scale = 4 )
		with kit.model( [(0, 110, pit, 0)] ) as number:
			for i in range( 5 ):
				for j in range( 11 ):
					x, y = -14 + 7 * i, -37 + 7.4 * j
					kit.tube( EDGE2, x, y, 0, 5.5, 0.9, 0.05, sides = 4, solid = False, scale = 4, tint = (1.2, 1.1, 1.0), rows = 1 )
			kit.solid_box( (-17, -40, 0), (17, 40, 4.4) )
		own( 'spikes', number )
		piece( 'spikes', 0, 110, pit, 0, 'deadly aside' )
		for y, phase in ((84, 0.0), (110, 0.35), (135, 0.7)):
			kit.box( EDGE2, (-3, y - 2.2, top - 3), (3, y + 2.2, top), faces = 'bnsew', scale = 5, solid = False )
			piece( 'blade', 0, y, top - 3, 0, 'swing 58 3.4 phase %g deadly' % phase )
		for y in (78, 97, 122.5, 141):
			for side in (-1, 1): torch( side * 17, y, z + 8, (-side, 0), 0.85, 50 )
		for y in (90, 116, 129):
			for side in (-1, 1): kit.quad( FACEPAINT, *(((-16.8, y - 5, z + 2), (-16.8, y + 5, z + 2), (-16.8, y + 5, z + 12), (-16.8, y - 5, z + 12)) if side < 0 else ((16.8, y + 5, z + 2), (16.8, y - 5, z + 2), (16.8, y - 5, z + 12), (16.8, y + 5, z + 12))), coords = (0, 0, 1, 1), solid = False )

		# The shaft.
		low = LOWER
		kit.room( (-21, 154, low), (21, 196, top), FLOOR, MOSS, BLOCK2, { 's' : [(-DOOR, DOOR, z, z + 20), (-DOOR, DOOR, low, low + 20)] }, ((low, low + 3, EDGE, 6), (z - 6, z - 1, GLYPH, 10)), 13 )
		kit.tunnel( (-DOOR, 150, z), (DOOR, 154, z + 20), floor = FLOOR, wall = BLOCK3, ceiling = BLOCK2 )
		kit.box( BLOCK2, (-14, 154, z - 4), (14, 165, z), top = FLOOR, faces = 'tbnsew', scale = 11 )
		for x0, y0, x1, y1, h in ((7, 172, 21, 188, z - 12), (-14, 180, 2, 196, z - 24), (-21, 155, -10, 167, z - 17)):
			kit.box( BLOCK3, (x0, y0, h - 3.5), (x1, y1, h), top = FLOOR, faces = 'tbnsew', scale = 11 )
		idol( -16.5, 160, z - 17 )
		curtain( 9, 18, 195, low, top - 2, 12 )
		water( 5, 184, 20.9, 195.9, low + 0.5, light = 0.3, scale = 18 )
		kit.lamp( (0, 175, top - 5), (0.9, 1.25, 1.7), 3, 95 )
		torch( -21, 184, z - 14, (1, 0), 0.9 )
		torch( 21, 164, z + 9, (-1, 0), 0.9 )
		torch( -13.5, 154, low + 9, (0, 1), 0.9 )
		torch( 13.5, 154, low + 9, (0, 1), 0.9 )
		for i in range( 9 ): bush( chance.uniform( -19, 3 ), chance.uniform( 178, 194 ), low, chance.uniform( 3, 5 ) )

		# The presses.
		bands = ((0, 2.5, EDGE), (2.5, 14, BLOCK3), (14, 20, TOONGLYPHS))
		kit.tunnel( (-DOOR, 70, low), (DOOR, 154, low + 20), floor = SCORPION, wall = BLOCK, ceiling = BLOCK2, bands = bands, scale = 11 )
		for y, phase in ((134, 0.0), (110, 0.4), (86, 0.75)):
			piece( 'press', 0, y, low + 20, 0, 'move 0 0 -14.6 3.2 phase %g deadly' % phase )
			for side in (-1, 1): kit.box( EDGE2, (side * 11.5 - 0.6, y - 6, low), (side * 11.5 + 0.6, y + 6, low + 20), faces = 'nsew', scale = 6, solid = False )
		for y in (146, 122, 98, 74):
			for side in (-1, 1): torch( side * DOOR, y, low + 9, (-side, 0), 0.75, 42 )


# --------------------------------------------------------------------------------
# F. North, downstairs : the cistern.
# --------------------------------------------------------------------------------

CISTERN_WATER = LOWER - 10


def cistern():
	low, top, z = LOWER - 22, LOWER + 38, LOWER
	bands = ((z - 3, z - 0.5, EDGE, 6), (z + 14, z + 19, GLYPH2, 11), (top - 5, top, TRIM, 9))
	kit.room( (-64, 70, low), (64, 196, top), CAVEFLOOR, MOSS, None, { 's' : [(-DOOR, DOOR, z, z + 24)], 'w' : [(98, 122, z, z + 20)] }, bands, 14 )
	# Its roof has fallen in, in two places.
	for x0, x1, y0, y1 in ((-64, -30, 70, 196), (-30, 30, 70, 104), (-30, 30, 128, 196), (30, 64, 70, 140), (52, 64, 140, 196), (30, 52, 164, 196)):
		kit.quad( BLOCK2, (x0, y1, top), (x1, y1, top), (x1, y0, top), (x0, y0, top), scale = 14, cell = 12 )
	for x0, x1, y0, y1 in ((-30, 30, 104, 128), (30, 52, 140, 164)):   # Up to the light.
		for a, b in (((x0, y0), (x0, y1)), ((x0, y1), (x1, y1)), ((x1, y1), (x1, y0)), ((x1, y0), (x0, y0))): kit.wall( a, b, top, top + 14, CAVEROCK, scale = 16 )
		x, y = (x0 + x1) / 2, (y0 + y1) / 2
		kit.quad( WHITE, (x0, y1, top + 14), (x1, y1, top + 14), (x1, y0, top + 14), (x0, y0, top + 14), glow = (0.55, 0.72, 0.95), solid = False, stops = 1, cell = 60 )
		kit.lamp( (x, y, top + 8), (1.5, 2.1, 2.9), 7, 130 )
		beam( (x, y, CISTERN_WATER), (x, y, top + 12), 14.4, 9, (0.10, 0.14, 0.18), (0.4, 1.45, 2.5) )
		for i in range( 7 ):
			vx, vy, w = chance.choice( (x0 + 0.6, x1 - 0.6) ), chance.uniform( y0 + 3, y1 - 3 ), chance.uniform( 2.5, 5 )
			kit.card( chance.choice( (HANGVINES, VINES) ), ((vx, vy - w, top - 24), (vx, vy + w, top - 24), (vx, vy + w, top + 10), (vx, vy - w, top + 10)), normal = (0, 0, 1) )
	with kit.model( [(0, 133, CISTERN_WATER, 0)] ) as number:
		water( -64, -63, 64, 63, 0, (0.01, 0.065, 0.07), 0.4, 30 )
		kit.solid_box( (-64, -63, -1), (64, 63, 0) )
	own( 'pool', number )
	piece( 'pool', 0, 133, CISTERN_WATER, 0, 'deadly aside' )
	for x in (-40, -14, 14, 40):
		for y in (96, 126, 156, 180):
			if (x, y) in ((-40, 126), (40, 126), (-40, 156), (40, 156), (14, 96), (-14, 96)): continue
			kit.column( x, y, low, top, 3.1, BRICKS5, BLOCK3, sides = 10, band = GLYPH )

	def stump( x, y, z, half = 4.5, broken = False ):
		kit.box( BLOCK3, (x - half, y - half, low), (x + half, y + half, z), top = FLOOR, scale = 11 )
		kit.box( EDGE, (x - half - 0.5, y - half - 0.5, z - 2.2), (x + half + 0.5, y + half + 0.5, z - 0.8), faces = 'tbnsew', scale = 4, solid = False )
	kit.box( BLOCK3, (-15, 70, low), (15, 83, z), top = FLOOR, scale = 11 )
	for side in (-1, 1): kit.lamp( (side * 14, 82, z + 9), FIRE, 0.7, 50 )
	brazier( -12, 80, z, 0.8 )
	brazier( 12, 80, z, 0.8 )
	# To the right : stepping stones. To the left : a slab that comes and goes.
	stump( 21, 95, z )
	stump( 33, 107, z + 2 )
	piece( 'slab', 44, 120, z + 2, 0, 'move 0 0 -7 4.5' )
	stump( 46, 134, z + 1, 5 )
	piece( 'plate', 46, 134, z + 1, 0, 'gives east say Water moves behind the wall' )
	brazier( 58, 143, z - 8, 0.7 )
	kit.box( BLOCK3, (54, 139, low), (62, 147, z - 8), top = FLOOR, scale = 11 )
	stump( -21, 95, z )
	piece( 'slab', -30, 104, z + 0.5, 0, 'move', move( 0, 26, 0 ), '7' )
	stump( -34, 143, z + 1, 5 )
	piece( 'plate', -34, 143, z + 1, 0, 'gives west say Water moves behind the wall' )
	# The way out, once both are pressed.
	kit.box( BLOCK3, (-64, 98, low), (-46, 122, z), top = FLOOR, scale = 11 )
	with kit.model( [(-65.2, 110, z, 90)] ) as number:
		kit.box( SUNBLOCK, (-12.4, -1.1, 0), (12.4, 1.1, 20.2), scale = 12, fit = True )
	own( 'watergate', number )
	with kit.turned( -65.2, 110, z, 90 ): piece( 'watergate', 0, 0, 0, 0, 'when east when west move 0 0 -20.4 3' )
	for y in (95, 125): torch( -64, y, z + 10, (1, 0) )
	# The back : a fall of water, and an idol behind it for who jumps well.
	curtain( -13, 13, 184, CISTERN_WATER, top, 15 )
	kit.box( MOSS3, (-9, 187, low), (9, 196, z + 1), top = FLOOR, scale = 11 )
	idol( 0, 191.5, z + 1 )
	stump( 28, 146, z + 0.5, 3.6 )
	stump( 13, 168, z + 1, 3.6 )
	stump( -16, 172, z + 1, 3.6 )
	stump( -28, 158, z + 0.5, 3.6 )
	for i in range( 14 ): bush( chance.uniform( -62, -48 ), chance.uniform( 99, 104 ) if i % 2 else chance.uniform( 117, 121 ), z, chance.uniform( 2.5, 4 ) )


# --------------------------------------------------------------------------------
# G. West : the wheel, and the long way down.
# --------------------------------------------------------------------------------

WHEEL = (-140.0, 120.0)
SLOPE = 30.0 / 180.0          # The boulder's corridor, from y 80 to -100.
SHELF = LOWER - 46
CORNER = -102.0               # The room where the boulder ends : its corner towards the well.


def wheel():
	x, y = WHEEL
	z, low, top = LOWER, LOWER - 62, LOWER + 34
	bands = ((z - 4, z - 1, EDGE, 6), (z - 30, z - 25, GLYPHS_WARM, 11), (z + 14, z + 19, GLYPH, 11))
	with kit.turned( -64, 110, z, 90 ): kit.tunnel( (-12, 0, 0), (12, 34, 20), floor = FLOOR, wall = ORANGEWALL, ceiling = BLOCK2 )
	kit.room( (-182, 80, low), (-98, 162, top), CAVEFLOOR, ORANGEWALL, BLOCK2, { 'e' : [(98, 122, z, z + 20)], 's' : [(-124, -106, SHELF, SHELF + 18)] }, bands, 14 )
	kit.box( BLOCK3, (-113, 98, z - 5), (-98, 122, z), top = FLOOR, faces = 'tbnsew', scale = 11 )
	# The pillar it all goes round, broken off at the top.
	kit.tube( BRICKS4, x, y, low, z + 4, 8, sides = 12, scale = 14 )
	kit.disc( SUNSTONE, x, y, z + 4, 8, 12, whole = True )
	for h in (z - 48, z - 32, z - 16): kit.tube( GOLDTRIM, x, y, h - 1.5, h + 1.5, 8.5, sides = 12, scale = 6, solid = False )
	idol( x, y, z + 4 )
	for i, h in enumerate( (z - 2.5, z - 14, z - 26, z - 37) ):
		for k in range( 2 ):
			piece( 'slab', x, y, h, 0, 'orbit 21 %d phase %g' % (16 if i % 2 == 0 else -14, 0.5 * k + 0.13 * i) )
	kit.box( BLOCK3, (-128, 80, SHELF - 5), (-102, 92, SHELF), top = FLOOR, faces = 'tbnsew', scale = 11 )
	with kit.model( [(x, y, low, 0)] ) as number:
		for i in range( 9 ):
			for j in range( 9 ):
				if abs( i - 4 ) < 2 and abs( j - 4 ) < 2: continue
				kit.tube( EDGE2, -38 + 9.4 * i, -36 + 9.0 * j, 0, 7, 1.1, 0.05, sides = 4, solid = False, scale = 4, rows = 1, tint = (1.2, 1.1, 1.0) )
		kit.solid_box( (-42, -40, 0), (42, 41, 5.5) )
	own( 'spikes2', number )
	piece( 'spikes2', x, y, low, 0, 'deadly aside' )
	for a, b, out in ((-182, 100, (1, 0)), (-182, 142, (1, 0)), (-98, 90, (-1, 0)), (-98, 140, (-1, 0)), (-160, 162, (0, -1)), (-120, 162, (0, -1)), (-160, 80, (0, 1))):
		torch( a, b, z + 8, out, 1.0, 65 )
	for a, b, out in ((-182, 120, (1, 0)), (-140, 162, (0, -1)), (-98, 120, (-1, 0)), (-155, 80, (0, 1)), (-101, 80, (0, 1))):
		torch( a, b, z - 34, out, 1.0, 65 )
	kit.lamp( (x, y, low + 10), (2.6, 0.7, 0.15), 5, 80 )


def slope_z( y ):
	return SHELF - (80 - y) * SLOPE


def boulder():
	x = WHEEL[0]
	# From the wheel, beside the corridor, and into it from the side.
	with kit.turned( -115, 80, 0, 180 ):
		kit.tunnel( (-9, 0, SHELF), (9, 44, SHELF + 18), drop = 44 * SLOPE, floor = FLOOR2, ceiling = BLOCK2, scale = 12 )
	def side( px, y0, y1, facing, z_up = 18.0, shader = BRICKS7 ):
		"""A wall along the slope : facing +1, it's seen from +X."""
		a, b = (y0, y1) if facing > 0 else (y1, y0)      # From left to right.
		kit.quad( shader, (px, a, slope_z( a )), (px, b, slope_z( b )), (px, b, slope_z( b ) + z_up), (px, a, slope_z( a ) + z_up) )
	side( -106, 36, 80, -1 )
	side( -124, 55, 80, 1 )
	kit.quad( BRICKS7, (-106, 36, slope_z( 36 )), (-129, 36, slope_z( 36 )), (-129, 36, slope_z( 36 ) + 18), (-106, 36, slope_z( 36 ) + 18) )
	kit.quad( BRICKS7, (-129, 55, slope_z( 55 )), (-124, 55, slope_z( 55 )), (-124, 55, slope_z( 55 ) + 18), (-129, 55, slope_z( 55 ) + 18) )
	kit.quad( FLOOR2, (-129, 36, slope_z( 36 )), (-124, 36, slope_z( 36 )), (-124, 55, slope_z( 55 )), (-129, 55, slope_z( 55 )) )
	kit.quad( BLOCK2, (-129, 55, slope_z( 55 ) + 18), (-124, 55, slope_z( 55 ) + 18), (-124, 36, slope_z( 36 ) + 18), (-129, 36, slope_z( 36 ) + 18) )
	# The corridor, with holes in its floor.
	gaps, y0, y1 = ((-6, -14), (-44, -53), (-78, -87)), 79.7, -102.0
	edges = [y0] + [y for gap in gaps for y in gap] + [y1]
	for a, b in zip( edges[::2], edges[1::2] ):
		kit.quad( SCORPION, (-151, b, slope_z( b )), (-129, b, slope_z( b )), (-129, a, slope_z( a )), (-151, a, slope_z( a )), scale = 11 )
	for a, b in gaps:
		za, zb = slope_z( a ), slope_z( b )
		kit.quad( CAVEROCK, (-151, a, za - 16), (-129, a, za - 16), (-129, a, za), (-151, a, za) )
		kit.quad( CAVEROCK, (-129, b, za - 16), (-151, b, za - 16), (-151, b, zb), (-129, b, zb) )
		for px, facing in ((-151, 1), (-129, -1)):
			kit.quad( CAVEROCK, *(((px, b, za - 16), (px, a, za - 16), (px, a, za), (px, b, zb)) if facing > 0 else ((px, a, za - 16), (px, b, za - 16), (px, b, zb), (px, a, za))) )
		kit.lamp( (-140, (a + b) / 2, za - 10), (3.0, 0.9, 0.2), 2.5, 45 )
		piece( 'embers', -140, (a + b) / 2, za - 14, 0, 'deadly aside' )
		kit.quad( CAVEFLOOR, (-151, b, za - 16), (-129, b, za - 16), (-129, a, za - 16), (-151, a, za - 16), solid = False )
	with kit.model( [] ) as number:
		kit.quad( 0xCFB808E5, (-11, -4.6, 0), (11, -4.6, 0), (11, 4.6, 0), (-11, 4.6, 0), glow = (0.9, 0.55, 0.35), solid = False, scale = 14 )
		kit.solid_box( (-11, -4.6, -1), (11, 4.6, 1) )
	own( 'embers', number )
	kit.quad( BLOCK2, (-151, y0, slope_z( y0 ) + 24), (-129, y0, slope_z( y0 ) + 24), (-129, y1, slope_z( y1 ) + 24), (-151, y1, slope_z( y1 ) + 24), scale = 12 )
	side( -151, y1, y0, 1, 24 )
	side( -129, 55, y0, -1, 24 )
	side( -129, y1, 36, -1, 24 )
	kit.quad( BRICKS7, (-129, 55, slope_z( 55 ) + 18), (-129, 36, slope_z( 36 ) + 18), (-129, 36, slope_z( 36 ) + 24), (-129, 55, slope_z( 55 ) + 24), solid = False )
	kit.quad( BRICKS7, (-151, y0, slope_z( y0 )), (-129, y0, slope_z( y0 )), (-129, y0, slope_z( y0 ) + 24), (-151, y0, slope_z( y0 ) + 24) )
	for y in (66, 20, -30, -66):
		torch( -151, y, slope_z( y ) + 9, (1, 0), 0.95, 52 )
	# What waits in it : a ball of stone behind a face.
	with kit.model( [(x, 69, slope_z( 69 ) + 9.6, 0)] ) as number:
		kit.ball( GREYROCK, 0, 0, 0, 9.4, sides = 16, rows = 10, lumps = 0.05, scale = 10 )
	own( 'boulder', number )
	piece( 'boulder', x, 69, slope_z( 69 ) + 9.7, 0, 'when run move 0 -165 %g 9 steady rolls 9.4 deadly aside' % (-165 * SLOPE) )
	with kit.model( [(x, 59, slope_z( 59 ), 0)] ) as number:
		kit.box( FACEBLOCK, (-11.1, -1, -1), (11.1, 1, 24.5), fit = True )
	own( 'facade', number )
	piece( 'facade', x, 58.3, slope_z( 58.3 ), 0, 'until run aside' )
	zone( 'run', (-151, 6, -160), (-129, 33, -100), 'RUN!' )
	lines.append( 'signal  run again' )

	# Where it ends : between two pillars it doesn't fit through.
	z = slope_z( y1 )
	low = DEEP
	cut = CORNER - DOOR * math.sqrt( 2 )              # Its north eastern corner is the last passage's mouth.
	kit.room( (-164, -148, low), (CORNER, CORNER, low + 30), FLOOR2, BRICKS7, BLOCK2, { 'n' : [(-151, -129, z - 9, z + 24), (cut, CORNER, low, low + 30)], 'e' : [(cut, CORNER, low, low + 30)] }, ((low, low + 2.5, EDGE, 6),) )
	for side_ in (-1, 1): kit.box( BLOCK3, (x + side_ * 9 - 2.6, -106, low), (x + side_ * 9 + 2.6, -101, low + 30), top = BLOCK2, scale = 10 )
	kit.stairs( -151, -129, -112, -102, low, z, STEPS, 4 )
	torch( -164, -128, low + 10, (1, 0) )
	torch( -140, -148, low + 10, (0, 1) )


def last_passage():
	"""From there to the well's bottom : north east."""
	with kit.turned( 0, 0, 0, SOUTHWEST - 90 ):
		mouth = -CORNER * math.sqrt( 2 ) + DOOR
		kit.quad( BRICKS7, (DOOR, mouth, DEEP + 20), (-DOOR, mouth, DEEP + 20), (-DOOR, mouth, DEEP + 30), (DOOR, mouth, DEEP + 30) )
		kit.quad( FLOOR, (-DOOR, mouth - 14, DEEP + 0.05), (DOOR, mouth - 14, DEEP + 0.05), (DOOR, mouth, DEEP + 0.05), (-DOOR, mouth, DEEP + 0.05) )
		kit.tunnel( (-DOOR, 70, DEEP), (DOOR, mouth, DEEP + 20), floor = FLOOR, wall = BRICKS7, ceiling = BLOCK2, bands = ((0, 2.5, EDGE), (2.5, 14, BRICKS7), (14, 20, GOLDWALL)) )
		for y in (90, 118):
			for side in (-1, 1): torch( side * DOOR, y, DEEP + 9, (-side, 0), 0.9 )


# --------------------------------------------------------------------------------
# H. The flood : out of the well, and the summit.
# --------------------------------------------------------------------------------

def climb():
	"""Slabs come out of the wall : their angles go up from one door's ledge to the next."""
	steps = []
	for i in range( 12 ): steps.append( (120 + 20 * i, DEEP + 6.6 * (i + 1)) )              # To the lower ledge (360 : east).
	for i in range( 8 ):  steps.append( (113.7 + 18.94 * i, LOWER + 4.4 * (i + 1)) )        # To the upper one (270 : south).
	for i in range( 11 ): steps.append( (380 + 19 * i, UPPER + 6.8 * (i + 1)) )             # To the rim.
	for i, (angle, z) in enumerate( steps ):
		x, y, _ = round_well( 71, angle )
		dx, dy, _ = round_well( -16, angle )
		pieces.append( 'piece   step %s when sun after %.2f move %s 0.9' % (numbers( (x, y, z, (angle - 90) % 360) ), 0.3 + 0.12 * i, numbers( (dx, dy, 0) )) )
	return steps


def flood():
	with kit.model( [(0, 0, DEEP - 3, 0), (0, 0, LOWER - 6, 0)] ) as number:
		kit.disc( WHITE, 0, 0, -0.3, WELL + 0.3, 32, glow = (0.015, 0.08, 0.10), rings = 1 )
		kit.disc( CAUSTICS, 0, 0, 0, WELL + 0.3, 32, scale = 28, glow = (0.28, 0.44, 0.46), rings = 2, solid = False, through = True )
		for i in range( 8 ):   # Foam along the wall.
			with kit.turned( 0, 0, 0, 45 * i ): kit.quad( FOAM, (-24, WELL - 8, 0.4), (24, WELL - 8, 0.4), (25, WELL + 1, 1.2), (-25, WELL + 1, 1.2), coords = (0, 0, 4, 1), glow = (0.8, 0.9, 0.95), solid = False, through = True )
	own( 'flood', number )
	piece( 'flood', 0, 0, DEEP - 3, 0, 'when sun when flood move 0 0 77 46 steady deadly aside' )
	piece( 'flood', 0, 0, DEEP - 4, 0, 'when sun when flood2 move 0 0 197 100 steady deadly aside' )
	zone( 'flood', (-62, 18, DEEP + 5), (-18, 62, DEEP + 24), 'The water is rising!', 'sun' )      # On the first slabs.
	lines.append( 'signal  flood again' )
	zone( 'flood2', (-62, -5, LOWER + 3.5), (62, 62, LOWER + 22), when = 'sun' )      # (He has been here before.)
	zone( 'flood2', (-62, -62, LOWER + 3.5), (-20, 62, LOWER + 22), when = 'sun' )
	lines.append( 'signal  flood2 again' )


def sun_ring( y, z ):
	"""A ring of stone as big as a house, on the summit's north side : one sees it from the ravine on."""
	inner, outer, deep, middle = 17.0, 25.0, 3.0, z + 25.5
	count = 32
	for i in range( count ):
		a, b = (2 * math.pi * k / count for k in (i, i + 1))
		def at( angle, r, side ): return (r * math.cos( angle ), y + side * deep, middle + r * math.sin( angle ))
		for side in (-1, 1):
			p, q = (a, b) if side < 0 else (b, a)
			for r0, r1, shader in ((inner, inner + 2, GOLDTRIM), (inner + 2, outer - 1.5, FACEBLOCK), (outer - 1.5, outer, BLOCK_OUT2)):
				kit.quad( shader, at( q, r0, side ), at( p, r0, side ), at( p, r1, side ), at( q, r1, side ), coords = (0, 0, 1, 1), stops = 1 )
		kit.quad( BLOCK_OUT2, at( a, outer, -1 ), at( a, outer, 1 ), at( b, outer, 1 ), at( b, outer, -1 ), coords = (0, 0, 1, 1) )
		kit.quad( GOLDWALL, at( a, inner, 1 ), at( a, inner, -1 ), at( b, inner, -1 ), at( b, inner, 1 ), coords = (0, 0, 1, 1) )
	for i in range( 16 ):   # Its rays.
		a = 2 * math.pi * (i + 0.5) / 16
		if math.sin( a ) < -0.75: continue
		c, s = math.cos( a ), math.sin( a )
		for side in (-1, 1):
			points = [(c * outer - s * 3 * side, y + side * 1.6, middle + s * outer + c * 3 * side), (c * outer + s * 3 * side, y + side * 1.6, middle + s * outer - c * 3 * side), (c * (outer + 8), y, middle + s * (outer + 8))]
			kit.add( GOLDTRIM, points, [(0, 1), (1, 1), (0.5, 0)], [(0, 1, 2)] if side > 0 else [(0, 1, 2)], both = True, solid = False )
	for side in (-1, 1): kit.box( BLOCK_OUT2, (side * 17 - 7, y - 5, z), (side * 17 + 7, y + 5, z + 8), scale = 10 )


def summit():
	z = RIM
	for i in range( 48 ):   # A low wall round the well, open where the way goes.
		a = i * 7.5
		if 195 < a < 235: continue
		with kit.turned( 0, 0, 0, a - 90 ):
			kit.box( BLOCK_OUT2, (-4.4, WELL + 0.3, z), (4.4, WELL + 3.0, z + 2.6), scale = 9 )
	for degrees in (0, 90, 180, 270):
		with kit.turned( 0, 0, 0, degrees ):
			half = 86
			kit.box( BLOCK_OUT2, (-half, -half, z), (-18, -half + 3, z + 3.4), scale = 10 )
			kit.box( BLOCK_OUT2, (18, -half, z), (half, -half + 3, z + 3.4), scale = 10 )
			if degrees: kit.box( BLOCK_OUT2, (-18, -half, z), (18, -half + 3, z + 3.4), scale = 10 )
			kit.solid_box( (-half, -half - 1, z), (half, -half + 0.5, z + 40) )
			kit.column( -77, -77, z, z + 24, 3.4, GLYPH, BLOCK_OUT2, band = GOLDTRIM )
			brazier( -66, -78, z, 1.2 )
	# The altar, where the sun comes up.
	with kit.turned( 0, 0, 0, EAST - 90 ):
		kit.box( BLOCK_OUT2, (-15, 66.5, z), (15, 83, z + 1.6), top = FLOOR2, scale = 11 )
		kit.box( BLOCK_OUT2, (-11, 69, z + 1.6), (11, 82.5, z + 3.2), top = SUNBLOCK, scale = 11 )
		for x in (-12.5, 12.5):
			for y in (68.7, 80.7): kit.column( x, y, z + 1.6, z + 21, 1.7, GOLDWALL2, GOLDTRIM, sides = 8 )
		kit.box( GOLDWALL, (-15.5, 66.2, z + 21), (15.5, 83.4, z + 24), faces = 'tbnsew', scale = 10 )
		kit.box( GOLDTRIM, (-12.5, 69, z + 24), (12.5, 80.6, z + 26), faces = 'tnsew', scale = 7 )
		kit.box( GOLDWALL, (-3, 78.5, z + 3.2), (3, 82, z + 7.5), scale = 6, top = GOLD )
		piece( 'sun', 0, 80.2, z + 12.8, 0, 'when home spin 8 aside' )
	zone( 'home', (56, -32, z - 1), (88, 32, z + 20) )
	sun_ring( 77, z )
	for i in range( 40 ):
		a = chance.uniform( 0, 360 )
		x, y, _ = round_well( chance.uniform( 67, 82 ), a )
		if abs( y ) < 24 and x > 0: continue
		bush( x, y, z, chance.uniform( 2, 4.5 ) )


def jungle_all_round():
	"""The canopy, as far as the mist : only seen, from the ravine and the summit."""
	kit.cell = 40.0
	step, reach = 23.0, 640
	count = int( reach * 2 / step )
	def high( x, y ):
		far = max( abs( x ), abs( y ) )
		return 26 + 13 * rough( x / 60, y / 60, seed = 40 ) + 7 * noise( x / 19, y / 19, seed = 44 ) + 60 * smooth( 380, 640, far ) * (0.6 + 0.6 * noise( x / 150, y / 150, seed = 46 ))
	points, places, triangles, index = [], [], [], {}
	def corner( i, j ):
		if (i, j) not in index:
			x, y = -reach + i * step, -reach + j * step
			index[i, j] = len( points )
			points.append( (x + 7 * noise( i * 0.7, j * 0.7, seed = 41 ), y + 7 * noise( i * 0.7, j * 0.7, seed = 42 ), high( x, y )) )
			places.append( (i * step / 34, -j * step / 34) )
		return index[i, j]
	for j in range( count ):
		for i in range( count ):
			x, y = -reach + (i + 0.5) * step, -reach + (j + 0.5) * step
			if abs( x ) < 160 and abs( y ) < 175: continue              # The pyramid.
			if -345 < y < -190 and abs( x ) < 250: continue            # The ravine.
			if y < -300 and abs( x ) < 74: continue                     # The canyon.
			a, b, c, d = corner( i, j ), corner( i + 1, j ), corner( i + 1, j + 1 ), corner( i, j + 1 )
			triangles += [(a, b, c), (a, c, d)]
	places = [(u, v + 40) for u, v in places]
	kit.add( GRASSGROUND, points, places, triangles, solid = False, tint = (0.62, 0.8, 0.6) )
	# Where it stops, the edge of the forest.
	seen = {}
	for t in triangles:
		for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])): seen[a, b] = True
	for a, b in seen:
		if (b, a) in seen: continue
		p, q = points[a], points[b]
		if max( abs( p[0] ), abs( p[1] ) ) > reach - 40: continue
		kit.quad( GRASSGROUND, (*p[:2], -4), (*q[:2], -4), q, p, scale = 30, solid = False, tint = (0.4, 0.55, 0.4) )
	for i in range( 150 ):
		a, r = chance.uniform( 0, 2 * math.pi ), chance.uniform( 175, 420 )
		x, y = r * math.cos( a ), r * math.sin( a )
		if (abs( x ) < 160 and abs( y ) < 175) or (-345 < y < -190 and abs( x ) < 250) or (y < -300 and abs( x ) < 80): continue
		kit.tree( x, y, high( x, y ) - 14, chance.uniform( 14, 28 ), 2, BARK, chance.choice( (TREELEAVES, TREELEAVES2) ), chance, crown = chance.uniform( 24, 38 ), count = 6, solid = False )
	kit.cell = 7.0


# --------------------------------------------------------------------------------
# The sky : night in the west, dawn in the east.
# --------------------------------------------------------------------------------

DAWN = (math.cos( math.radians( 6 ) ), 0.0, math.sin( math.radians( 6 ) ))


def sky_color( to ):
	if to[2] < -0.12: return (0.02, 0.03, 0.045)            # Under the ground : what shows where two walls meet.
	up, east = max( 0.0, to[2] ), sum( a * b for a, b in zip( to, DAWN ) )
	flat  = to[0] / (math.hypot( to[0], to[1] ) + 1e-6) * 0.5 + 0.5       # 1 : east.
	night, dusk = (0.035, 0.055, 0.15), (0.12, 0.16, 0.33)
	low   = [n + (d - n) * flat for n, d in zip( (0.08, 0.11, 0.22), (0.72, 0.36, 0.18) )] if True else dusk
	t     = up ** 0.55
	color = [l * (1 - t) + (n * (1 - flat) + d * flat) * t for l, n, d in zip( low, night, dusk )]
	rose  = max( 0.0, 1 - abs( up - 0.16 ) / 0.22 ) * flat ** 2
	glow  = max( 0.0, east ) ** 24
	disc  = max( 0.0, east ) ** 300
	return [min( 1.0, c + rose * r + glow * g + disc * d ) for c, r, g, d in zip( color, (0.20, 0.07, 0.09), (0.30, 0.20, 0.08), (0.5, 0.5, 0.35) )]


def dome():
	with kit.model( [] ) as number:
		def at( across, up, r = 400.0 ):
			a, b = math.radians( across ), math.radians( up )
			return (r * math.cos( b ) * math.cos( a ), r * math.cos( b ) * math.sin( a ), r * math.sin( b ))
		ups = (-90, -30, -8, -3, 0, 2, 4, 6, 8, 10, 13, 16, 20, 25, 31, 38, 47, 58, 72, 90)
		across = [-180 + 7.5 * i for i in range( 49 )]
		for j in range( len( ups ) - 1 ):
			for i in range( 48 ):
				corners = [at( across[i + 1], ups[j] ), at( across[i], ups[j] ), at( across[i], ups[j + 1] ), at( across[i + 1], ups[j + 1] )]
				if j == 0: corners[1] = corners[0] = at( 0, -90 )
				colors  = [sky_color( [v / 400 for v in p] ) for p in corners]
				for tri in ((0, 1, 2), (0, 2, 3)):
					kit.add( WHITE, [corners[k] for k in tri], [(0, 0)] * 3, [(0, 1, 2)], solid = False, glow = None, stops = 0 )
					kit.batches[-1].colors = [colors[k] for k in tri]
		for i in range( 420 ):   # Stars, fewer towards the dawn.
			a, b = chance.uniform( -180, 180 ), math.degrees( math.asin( chance.uniform( 0.06, 1 ) ) )
			flat = math.cos( math.radians( a ) ) * 0.5 + 0.5
			if chance.random() < flat * 1.15 - 0.1: continue
			size, light = chance.uniform( 0.10, 0.27 ), chance.uniform( 0.35, 1.0 )
			c = max( 0.2, math.cos( math.radians( b ) ) )
			p = [at( a + size / c, b - size, 396 ), at( a - size / c, b - size, 396 ), at( a, b + size, 396 )]
			kit.add( WHITE, p, [(0, 0)] * 3, [(0, 1, 2)], solid = False, stops = 0 )
			kit.batches[-1].colors = [(light, light, light)] * 3
		a, b, size = 205, 34, 6.5
		p = [at( a + size, b - size, 390 ), at( a - size, b - size, 390 ), at( a - size, b + size, 390 ), at( a + size, b + size, 390 )]
		kit.add( MOON, p, [(0, 1), (1, 1), (1, 0), (0, 0)], [(0, 1, 2), (0, 2, 3)], solid = False, through = True, stops = 0 )
		kit.batches[-1].colors = [(1.0, 1.0, 1.0)] * 4
	own( 'sky', number )
	lines.append( 'dome    sky' )


# --------------------------------------------------------------------------------
# Pieces of its own that are used more than once.
# --------------------------------------------------------------------------------

def shared_models( steps ):
	with kit.model( [(0, -266, 6, 0), (44, 120, LOWER, 0), (-120, 120, LOWER - 14, 0), (*round_well( 55, 60 )[:2], LOWER, 0)] ) as number:
		kit.box( BLOCK3, (-5.5, -4.6, -2.6), (5.5, 4.6, 0), top = SCORPION, faces = 'tbnsew', scale = 9.2 )
		kit.box( GOLDTRIM, (-5.8, -4.9, -1.9), (5.8, 4.9, -0.9), faces = 'nsewtb', scale = 4, solid = False )
	own( 'slab', number )
	with kit.model( [(*round_well( 55, a )[:2], z, a - 90) for a, z in steps[::8]] ) as number:
		kit.box( BLOCK3, (-6.2, -7, -3), (6.2, 8, 0), top = SUNBLOCK, faces = 'tbnsew', scale = 12.4 )
		kit.box( GOLDTRIM, (-6.5, -7.3, -2.2), (6.5, 8, -1.0), faces = 'nsewtb', scale = 4, solid = False )
	own( 'step', number )
	with kit.model( [(-23, GATE - 23, 9.2, 0), (46, 134, LOWER + 2, 0)] ) as number:
		kit.box( GOLD, (-3.4, -3.4, 0), (3.4, 3.4, 0.5), top = SUNSTONE, scale = 6.8, fit = True )
	own( 'plate', number )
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
	with kit.model( [(17, -248, 0, 0), (0, 191, LOWER + 2, 0)] ) as number:
		g = (1.0, 0.78, 0.3)
		kit.box( GOLD, (-0.9, -0.7, 0.4), (0.9, 0.7, 2.2), glow = g, scale = 3, faces = 'tbnsew' )
		kit.ball( GOLD, 0, 0, 3.1, 1.15, sides = 10, rows = 6, glow = g, scale = 3, solid = False )
		kit.box( GOLD, (-1.9, -0.3, 1.3), (1.9, 0.3, 1.9), glow = g, scale = 3, solid = False, faces = 'tbnsew' )
		for i in range( 7 ):
			a = math.radians( 15 + 25 * i )
			c, s = math.cos( a ), math.sin( a )
			kit.add( GOLD, [(c * 1.0 - s * 0.35, 0, 3.3 + s * 1.0 + c * 0.35), (c * 1.0 + s * 0.35, 0, 3.3 + s * 1.0 - c * 0.35), (c * 2.3, 0, 3.3 + s * 2.3)], [(0, 0), (1, 0), (0.5, 1)], [(0, 1, 2)], glow = g, both = True, solid = False )
	own( 'idol', number )
	with kit.model( [(0, 0, DEEP + 12, 0)] ) as number:
		g = (1.0, 0.86, 0.42)
		for face in (-1, 1):
			points, places, triangles = [(0, 0.9 * face, 0)], [(0.5, 0.5)], []
			for i in range( 24 ):
				a = 2 * math.pi * i / 24
				points.append( (3.0 * math.cos( a ), 0.35 * face, 3.0 * math.sin( a )) )
				places.append( (0.5 + 0.5 * math.cos( a ), 0.5 - 0.5 * math.sin( a )) )
				triangles.append( (0, i + 1, (i + 1) % 24 + 1) if face < 0 else (0, (i + 1) % 24 + 1, i + 1) )
			kit.add( SUNSTONE, points, places, triangles, glow = g )
		for i in range( 12 ):
			a, long = 2 * math.pi * i / 12, 5.2 if i % 2 else 4.3
			c, s = math.cos( a ), math.sin( a )
			kit.add( GOLD, [(c * 2.9 - s * 0.7, 0, s * 2.9 + c * 0.7), (c * 2.9 + s * 0.7, 0, s * 2.9 - c * 0.7), (c * long, 0, s * long)], [(0, 0), (1, 0), (0.5, 1)], [(0, 1, 2)], glow = g, both = True, solid = False )
		kit.card( GLOW, ((-8, 0, -8), (8, 0, -8), (8, 0, 8), (-8, 0, 8)), glow = (0.9, 0.55, 0.14), stops = 0, alpha = 45 )
		kit.card( GLOW, ((0, -8, -8), (0, 8, -8), (0, 8, 8), (0, -8, 8)), glow = (0.9, 0.55, 0.14), stops = 0, alpha = 45 )
	own( 'sun', number )


# --------------------------------------------------------------------------------
# All of it.
# --------------------------------------------------------------------------------

NIGHT, TEMPLE, ESCAPE, DAWNING = 0xB968A56C, 0x6AA55FE2, 0x0739EF59, 0x921DC91E


def flags():
	flag( 'start', canyon_middle( -556 ), -556, 0.6, 0 )
	lines.append( 'fall    -30' )
	flag( 'checkpoint', 2, -327, 8.1, 0, 'fall -40' )
	flag( 'checkpoint', 0, -204, 0.2, 0, 'fall -40' )
	with kit.turned( 0, 0, 0, EAST - 90 ): flag( 'checkpoint', 0, 75, UPPER + 0.2, 0, 'fall %g' % (LOWER - 30) )
	# (On the ledges he looks along them : with the wall behind him the camera has no room.)
	flag( 'checkpoint', 55, 0, LOWER + 0.2, 0, 'fall %g' % (LOWER - 30) )
	flag( 'checkpoint', 0, 75, LOWER + 0.2, 0, 'fall %g' % (LOWER - 30) )
	flag( 'checkpoint', -105, 110, LOWER + 0.2, 90, 'fall %g' % (LOWER - 70) )
	flag( 'checkpoint', -115, 70, slope_z( 70 ) + 0.2, 180, 'fall %g' % (DEEP - 10) )
	with kit.turned( 0, 0, 0, SOUTHWEST + 90 ): flag( 'checkpoint', 0, -56, DEEP + 0.2, 0, 'fall %g' % (DEEP - 10) )
	flag( 'checkpoint', *round_well( 55, 14, LOWER + 0.2 ), 14, 'fall %g when sun' % (DEEP - 10) )   # (He passes it on his way down.)
	flag( 'finish', 73, 0, RIM + 3.4, 270, 'when sun' )


def the_way( steps ):
	"""Through all of it, idols too, as test_levelway.cpp reads it."""
	def section( n ): way.append( 'section %d' % n )
	def round_to( how, angle, z, r = 55 ): go( how, round_well( r, angle, z ) )
	m = canyon_middle
	section( 1 )
	go( 'run', (m( -530 ), -530, 0), (m( -508 ) - 1, -511, 0) )
	go( 'jump', (m( -500 ) - 1, -500, 4.6) )
	go( 'run', (m( -485 ), -485, 0), (m( -456 ), -458, 0), (m( -443 ) - 36, -444, -4.6) )
	go( 'jump', (m( -443 ) - 44.5, -444, 0.6) )
	way.append( 'take    1' )
	go( 'run', (m( -443 ) - 36, -444, -4.6), (m( -430 ) - 4, -426, 0), (m( -408 ), -408, 0) )
	go( 'jump', (m( -398 ), -400.5, 4.2), (m( -398 ), -391.5, 8.3) )
	go( 'run', (m( -370 ), -370, 8), (m( -345 ), -345, 8), (2, -327, 8) )
	section( 2 )
	go( 'run', (0, -315, 7.8) )
	go( 'jump', (0, -286, 6.8), (0, -271.5, 5.8), (0, -261.5, 5.0), (0, -251, 4.2) )
	go( 'jump', (15, -248, -2.5) )
	way.append( 'take    2' )
	go( 'double', (4, -248, 4.2) )
	go( 'run', (0, -245, 4.2) )
	go( 'jump', (0, -231, 2.4), (0, -217, 0.4) )
	go( 'run', (0, -204, 0) )
	section( 3 )
	go( 'run', (0, -180, 0), (0, -167, 0), (15, -167, 0) )
	go( 'jump', (23, -165, 4.4), (23, -153, 9.5) )
	go( 'run', (9, -152, 0), (0, -166, 0), (-15, -167, 0) )
	go( 'jump', (-23, -165, 4.4), (-23, -153, 9.5) )
	go( 'run', (-8, -150, 0), (0, -140, 0) )
	way.append( 'wait    2' )
	go( 'run', (0, -126, 0), (0, -73, UPPER), (0, -57, UPPER) )
	round_to( 'run', 291, UPPER )
	round_to( 'double', 313, UPPER )
	round_to( 'run', 321, UPPER )
	round_to( 'jump', 333.5, UPPER + 0.2 )
	round_to( 'jump', 347, UPPER )
	round_to( 'run', 358, UPPER )
	go( 'run', (75, 0, UPPER) )
	section( 4 )
	with kit.turned( 0, 0, 0, EAST - 90 ):
		z, low = UPPER, LOWER
		go( 'run', (0, 77, z), (0, 90.5, z) )
		go( 'jump', (0, 104.5, z) )
		go( 'run', (0, 115.5, z) )
		go( 'jump', (0, 129.5, z) )
		go( 'run', (0, 140.5, z) )
		go( 'jump', (0, 149, z) )
		go( 'run', (0, 160, z), (-12, 161, z), (-16.5, 162, z - 17) )
		way.append( 'take    3' )
		go( 'run', (-8, 168, low), (0, 160, low), (0, 147, low), (0, 122, low), (0, 98, low), (0, 76, low), (0, 55, low) )
	section( 5 )
	way.append( 'give    crossed' )
	round_to( 'run', 3, LOWER )
	round_to( 'run', 22, LOWER )
	round_to( 'double', 41, LOWER )
	round_to( 'run', 46, LOWER )
	round_to( 'jump', 60, LOWER + 0.2 )
	round_to( 'jump', 76, LOWER )
	round_to( 'run', 89, LOWER )
	go( 'run', (0, 75, LOWER) )
	section( 6 )
	z = LOWER
	go( 'run', (9, 78, z) )
	go( 'jump', (21, 95, z), (33, 107, z + 2), (44, 120, z + 2), (46, 134, z + 1.5) )
	go( 'double', (28, 146, z + 0.5), (13, 168, z + 1), (3.5, 190.5, z + 1) )
	way.append( 'take    4' )
	go( 'double', (-16, 172, z + 1), (-28, 158, z + 0.5), (-34, 143, z + 1.5) )
	go( 'jump', (-30, 104, z + 0.5) )
	go( 'double', (-51, 110, z) )
	go( 'run', (-59, 110, z) )
	way.append( 'wait    2.5' )
	go( 'run', (-85, 110, z), (-105, 110, z) )
	section( 7 )
	x, y = WHEEL
	go( 'jump', (x, y, z - 2.5) )
	go( 'double', (x + 2.8, y, z + 4) )
	way.append( 'take    5' )
	go( 'jump', (x, y, z - 2.5), (x, y, z - 14), (x, y, z - 26), (x, y, z - 37), (-115, 87, SHELF) )
	go( 'run', (-115, 70, slope_z( 70 )) )
	section( 8 )
	go( 'run', (-115, 47, slope_z( 47 )), (-134, 44, slope_z( 44 )), (-140, 25, slope_z( 25 )) )
	go( 'jump', *((-140, y, slope_z( y )) for y in (-19, -58, -92)) )
	go( 'run', (-140, -104, slope_z( -102 )), (-140, -120, DEEP), round_well( 163, SOUTHWEST, DEEP ), round_well( 57, SOUTHWEST, DEEP ) )
	section( 9 )
	go( 'run', round_well( 20, SOUTHWEST, DEEP ) )
	go( 'jump', round_well( 14.5, SOUTHWEST, DEEP + 1.5 ), round_well( 8, SOUTHWEST, DEEP + 3 ) )
	go( 'run', round_well( 14, 130, DEEP + 1.5 ), round_well( 43, 132, DEEP ) )
	for angle, z in steps[:12]: round_to( 'jump', angle, z )
	round_to( 'double', 354, LOWER )
	round_to( 'run', 368, LOWER )
	section( 10 )
	way.append( 'give    sun' )
	round_to( 'run', 22, LOWER )
	round_to( 'double', 41, LOWER )
	round_to( 'run', 46, LOWER )
	round_to( 'jump', 60, LOWER + 0.2 )
	round_to( 'jump', 76, LOWER )
	round_to( 'run', 98, LOWER )
	for angle, z in steps[12:20]: round_to( 'jump', angle, z )
	round_to( 'double', 263, UPPER )
	round_to( 'run', 291, UPPER )
	round_to( 'double', 313, UPPER )
	round_to( 'run', 321, UPPER )
	round_to( 'jump', 333.5, UPPER + 0.2 )
	round_to( 'jump', 347, UPPER )
	round_to( 'run', 366, UPPER )
	for angle, z in steps[20:]: round_to( 'jump', angle, z )
	round_to( 'double', 215, RIM, 67 )
	for angle in (240, 270, 300, 330): round_to( 'run', angle, RIM, 75 )
	go( 'run', (75, -21, RIM) )
	go( 'jump', (75, -13, RIM + 1.6), (73, -7, RIM + 3.2) )
	go( 'run', (73, 0, RIM + 3.2) )


def moods():
	everywhere = (-700, -700, -200), (700, 700, 300)
	lines.append( 'fog     20 32 46 330' )
	lines.append( 'music   %08X' % NIGHT )
	mood( (-300, RAVINE_NEAR - 4, -100), (300, -176, 200), (34, 48, 68), 420 )
	mood( (-34, -175, -1), (34, -60, 34), (22, 17, 14), 210, TEMPLE )
	mood( (-WELL - 4, -WELL - 4, -110), (WELL + 4, WELL + 4, 12), (18, 32, 44), 300, TEMPLE )
	mood( (66, -24, LOWER - 5), (200, 24, 0), (26, 15, 10), 190, TEMPLE )
	mood( (-66, 66, LOWER - 30), (66, 200, 0), (10, 40, 46), 200, TEMPLE )
	mood( (-190, 76, -140), (-66, 166, 0), (38, 20, 8), 220, TEMPLE )
	mood( (-170, -150, DEEP - 10), (-100, 79, -104), (34, 12, 5), 200, ESCAPE )
	mood( (-WELL - 4, -WELL - 4, DEEP - 10), (WELL + 4, WELL + 4, -110), (52, 36, 14), 260, ESCAPE )
	mood( (-WELL - 4, -WELL - 4, 12), (WELL + 4, WELL + 4, RIM), (70, 58, 66), 420, ESCAPE )
	mood( (-130, -130, RIM - 1), (130, 130, 200), (176, 118, 92), 1100, DAWNING )


def write( path, rays ):
	kit.floor  = (0.085, 0.095, 0.125)
	kit.expose = 2.1
	kit.last   = (BEAM, GLOW)
	kit.suns   = [(-0.55, -0.45, 0.70, 0.26, 0.36, 0.62, 0.03), (*DAWN, 2.3, 1.25, 0.6, 0.02)]
	kit.sky    = [(0.16, 0.22, 0.42), (0.34, 0.32, 0.42), (1.2, 0.65, 0.35), DAWN]
	canyon()
	canyon_things()
	ravine()
	plaza()
	pyramid()
	gatehouse()
	well()
	sun_chamber()
	blades()
	cistern()
	wheel()
	boulder()
	last_passage()
	steps = climb()
	flood()
	summit()
	jungle_all_round()
	shared_models( steps )
	dome()
	flags()
	moods()
	the_way( steps )
	kit.finish( rays )
	head = ['name    The Drowned Sun', 'author  ProdigyWill', 'base    E411440A', 'sky     20 32 46', 'far     1600']
	text = place.lines()
	with open( path, 'w', newline = '\n' ) as f: f.write( '\n'.join( head + own_names + lines + pieces + text ) + '\n' )
	with open( os.path.splitext( path )[0] + '.way', 'w', newline = '\n' ) as f: f.write( '\n'.join( way ) + '\n' )
	drawn = sum( len( m.triangles ) for s in [place] + place.models for p in s.parts for m in p.meshes.values() )
	corners = sum( len( m.positions ) for s in [place] + place.models for p in s.parts for m in p.meshes.values() )
	solid = sum( len( m.triangles ) for s in [place] + place.models for m in s.solids.values() )
	print( '%s : %d KB, %d triangles, %d corners, %d solid, %d parts, %d lamps, %d pieces' % (path, os.path.getsize( path ) // 1024, drawn, corners, solid, len( place.parts ), len( kit.lamps ), len( pieces )) )


if __name__ == '__main__': write( sys.argv[1], int( sys.argv[2] ) if len( sys.argv ) > 2 else 96 )
