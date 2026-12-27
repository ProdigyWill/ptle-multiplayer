"""What The Drowned Sun (drowned_sun.py) is made with, and the proving ground too : its paints, what a
level file says beside its place, and the things there are more of (fires, falls, plants, relics).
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
ASHLAR                  = SCORPION         # What masons cut : big plain blocks.
GOLD, GOLDWALL, GOLDWALL2, GOLDTRIM = 0x08F99654, 0x421A7FA8, 0xDB132E12, 0x62331D1C
SUNSTONE, GOLDFACE      = 0x4491D64D, 0xFEC52033
TOONGLYPHS, DECOR, FACEBLOCK, FACEPAINT = 0x98590A3B, 0x8B3C5881, 0x969F5979, 0x00F3F317
IDOLGOLD                = 0x1B2C423C       # What the game's own idols are made of : it shines as one goes round it.
STATUEFACE, FACE        = 0x0465F448, 0x1AE10F16
ROCK, GREYROCK, CLIFF, CAVEROCK, CAVEFLOOR = 0x778530AD, 0x753FF291, 0xF0786EBE, 0x47D338A1, 0x67D0B5B4
DIRT, GRASSGROUND, GROUNDCOVER, CLIFFTOP, DIRTPATH = 0xE37333BA, 0x7F076AAD, 0x45A36DD4, 0xA9FEDB1B, 0x51CD26FF
PLANTWALL, LEAFCLUSTER, TREELEAVES, TREELEAVES2 = 0x26A79D56, 0x4BA1B1E9, 0x24E54F08, 0x70D79BE1
PLANTA, GRASS, FIGLEAF, ELEPHANT, FERN, FERN2 = 0x2A8CFF38, 0x37B5BEBB, 0x004371B2, 0x2E5907F8, 0x158DAB71, 0x6FA0DB0A
VINES, HANGVINES, MOSSVINE, FLOWER = 0x67124CF4, 0x94A1DA11, 0x5E09916A, 0x594898A4
BARK, BARK2, ROOT       = 0x21FB340D, 0x7A338683, 0x6087A714
TREERINGS               = 0x254B7CE0       # Where a trunk was sawn off : the picture's a whole one.
WATERFALL, FOAM, WATER, WATER2 = 0x26DFA557, 0xD2AAF892, 0x97B84973, 0x53D74E1C
CAUSTICS, CHARCOAL      = 0xC7BC71DA, 0xCC847109
BEAM, GLOW, WHITE, MOON = 0xE10A0B72, 0xAC9D3355, 0xA5B5FFD9, 0x20E70857
FIRE, LAVA              = 0x7B1A4C85, 0xCFB808E5
TARGET                  = 0x994760C0       # What the sling is for in the Great Tree : a mask, and a ring under it.
GOLDMONKEY, SUNSIGN     = 0xFEC52033, 0xFA05B890      # Signs of the temples, each a whole square picture.
CLEARWEB                = 0xB1FDC08A       # The game's web that burns. It's only seen where it's bright.
ARCS                    = 0x6A2A787C       # Lightning that runs over something : the eels'.
ICE, WEB, CRACKS        = 0x3D4DA720, 0xB94ECFBA, 0x4B97FA02       # (The cracks are seen through between them : they go over a floor.)

ALBEDO = {}
for s in (GOLD, GOLDWALL, GOLDWALL2, GOLDTRIM, SUNSTONE, GOLDFACE, TRIM): ALBEDO[s] = (0.75, 0.52, 0.2)
for s in (GRASSGROUND, GROUNDCOVER, MOSS, MOSS2, MOSS3, CLIFFTOP): ALBEDO[s] = (0.22, 0.3, 0.16)
for s in (TREELEAVES, TREELEAVES2, PLANTA, GRASS, FIGLEAF, ELEPHANT, FERN, FERN2, LEAFCLUSTER, PLANTWALL): ALBEDO[s] = (0.15, 0.3, 0.1)

# The game's stones are of many colors : some nearly black, some orange. Side by side they looked like patches,
# so each is brought near one of them here (its picture's own color without the moss on it, 0 to 255, red, green, blue).
STONE  = (51, 47, 35)
COLORS = {
	BLOCK_OUT : (57, 54, 31), BLOCK_OUT2 : (60, 57, 35), BRICKS3 : (37, 36, 28), BRICKS6 : (42, 39, 29), BRICKS7 : (59, 55, 32), FLOOR2 : (31, 29, 24),
	STEPS : (28, 28, 25), EDGE : (44, 43, 22), GLYPH : (26, 25, 20), GLYPH2 : (34, 32, 24), GLYPHS_WARM : (36, 36, 22), TOONGLYPHS : (34, 30, 13),
	MOSS : (70, 50, 21), MOSS2 : (54, 51, 36), MOSS3 : (70, 50, 21), FACE : (47, 41, 21), CAVEROCK : (43, 37, 26), CAVEFLOOR : (57, 46, 24) }

# Heights and sizes that more than one part of it goes by.
WELL, RIM        = 62.0, 50.0
UPPER, LOWER, DEEP = -30.0, -70.0, -150.0
SOUTH, EAST, NORTH, SOUTHWEST = 270, 0, 90, 225
DOOR             = 12.1             # Half as wide as the well's doors.
GATE             = -130.0           # The pyramid's front.
RAVINE_NEAR, RAVINE_FAR, RIVER = -318.0, -215.0, -62.0
CANYON_END       = -578.0
SPUR             = 289.0            # Where on the well's wall (degrees) one stands out over the upper ledge, with a doorway in it.
CRACKED          = (-13.5, 174.5)   # The slab that the Smash Strike breaks : its middle, as the hall of blades is turned.
GALLERY          = -114.5           # The way back from the crystal cavern : its middle, along Y, 11 to both sides.

chance = random.Random( 1 )
place  = Place( ambient = (0.42, 0.44, 0.55) )
kit    = Kit( place, ALBEDO )
kit.carved = {**dict.fromkeys( (GLYPH, GLYPH2, GLYPHS_WARM, TOONGLYPHS, EDGE, EDGE2, SUNBLOCK), 1 ), **dict.fromkeys( (TRIM, GOLDWALL, GOLDWALL2, GOLDTRIM, FACEBLOCK), 2 ), GOLD : 1}
kit.tones  = {s : tuple( (to / of) ** 0.8 for to, of in zip( STONE, color )) for s, color in COLORS.items()}
kit.course = ASHLAR
kit.grows  = {ELEPHANT : 'down', PLANTA : 'down', FIGLEAF : 'down', FERN2 : 'along'}
kit.hangs  = {VINES : 'along', HANGVINES : 'up', MOSSVINE : 'up'}
kit.plain  = {GOLDTRIM : (0.58, 0.9), TRIM : (0.4, 0.62), GOLDWALL : (0.9, 0.99), GOLDWALL2 : (0.3, 0.36)}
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


def effect( kind, x, y, z, *words ):
	"""One of the game's particle effects (those under here)."""
	lines.append( 'effect  %08X %s %s' % (kind, numbers( kit.world( [(x, y, z)] )[0] ), ' '.join( words )) )


def burst( signal, places, push, spread, up, floor, seed ):
	"""What's left of a wall that's blown up : pieces (name, x, y, z) that fly that way, and fall to that height."""
	wild = random.Random( seed )
	for name, x, y, z in places:
		way = move( push[0] + wild.uniform( -spread, spread ), push[1] + wild.uniform( -spread, spread ), wild.uniform( *up ) )
		piece( name, x, y, max( z, floor + 0.1 ), wild.uniform( 0, 360 ), 'from %s flies %s %g aside' % (signal, way, floor) )


def shot( signal, eye, target, seconds, *words ):
	"""The camera shows what has just happened."""
	lines.append( 'shot    %s %s %g %s' % (signal, numbers( [*kit.world( [eye] )[0], *kit.world( [target] )[0]] ), seconds, ' '.join( words )) )


def thrower( what, x, y, z, way, seconds, phase, *words ):
	lines.append( ('thrower %s %s %s %g phase %.2f %s' % (what, numbers( kit.world( [(x, y, z)] )[0] ), move( *way ), seconds, phase, ' '.join( words ))).rstrip() )


def vine( x, y, z, look = 0 ):
	"""One of the game's vines, hung up there. It's 25 long."""
	lines.append( 'vine    %s%s' % (numbers( kit.world( [(x, y, z)] )[0] ), look and ' look %d' % look or '') )


def lever( x, y, z, turn, gives, *words ):
	"""One of the game's levers, its foot there. He stands before it (its -Y) or behind it."""
	turn += math.degrees( math.atan2( kit.frame[1, 0], kit.frame[0, 0] ) )
	lines.append( ('lever   %s gives %s %s' % (numbers( [*kit.world( [(x, y, z)] )[0], turn % 360] ), gives, ' '.join( words ))).rstrip() )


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


def mood( called, a, b, color, distance, music = None, when = '' ):
	lines.append( 'mood    %s %s %g%s%s called %s' % (box_of( a, b ), numbers( color ), distance, ' %08X' % music if music else '', when and ' when ' + when, called) )


def go( how, *points ):
	"""The way through : how (test_levelway.cpp has the words), to each."""
	for p in points:
		x, y, z = kit.world( [p] )[0]
		way.append( '%-7s %s' % (how, numbers( (x, y, z) )) )


def round_well( r, degrees, z = 0.0 ):
	a = math.radians( degrees )
	return (r * math.cos( a ), r * math.sin( a ), z)


# --------------------------------------------------------------------------------
# Things there are more of.
# --------------------------------------------------------------------------------

FIRELIGHT = (3.4, 1.75, 0.55)


# The game's particle effects.
SHINE        = (0x16433C26, 0x62A97916, 0x167969DA, 0x3EA85EC8)      # What lies there to be taken : a glow, rays, sparkles, more rays.
WEBFIRES     = (0x81FE755F, 0x18F724E5, 0x689DD06A, 0xF6F945C9)      # Some 9 wide each. (0x43383C6E is all of them, 40 wide.)
ASHES        = 0xD621DCD9
GLINT        = 0xEC35C6B7      # A blue star that twinkles : on crystals.
ELECTRIC     = 0x995A586D
DUST         = 0x8B024F82


def flames( x, y, z, size, scale = 1.0 ):
	"""Tongues of fire, size wide and some two sizes high. The game's wall of fire moves along its
	picture, which has no end that way : it's stood on that side here, so that it burns upwards."""
	TONGUE = ((0.0, 0.62, 1.0), (0.18, 0.80, 1.0), (0.42, 0.66, 0.9), (0.68, 0.40, 0.65), (0.88, 0.20, 0.3), (1.0, 0.06, 0.0))   # How high, how wide, how thick.
	for i, turn in enumerate( (0.3, 1.35, 2.4) ):
		c, s = math.cos( turn ) * size, math.sin( turn ) * size
		high = size * (2.1, 1.75, 1.95)[i]
		points, places, colors, alpha, triangles = [], [], [], [], []
		for j, (up, wide, thick) in enumerate( TONGUE ):
			for k in range( 5 ):
				side = (k / 2 - 1) * wide
				points.append( (x + c * side, y + s * side, z - 0.3 + high * up) )
				places.append( (1.0 - up * high / (5.5 * scale) + 0.37 * i + 4, 0.08 + 0.12 * k) )
				colors.append( (1.0, 1.0 - 0.25 * up, 0.8 - 0.4 * up) )
				alpha.append( 128 * thick * (0.0, 1.0, 1.0, 1.0, 0.0)[k] )
				if j and k:
					q = len( points ) - 1
					triangles += [(q - 6, q - 5, q), (q - 6, q, q - 1)]
		kit.add( FIRE, points, places, triangles, glow = (1, 1, 1), stops = 0, through = True, solid = False, both = True, alpha = alpha )
		kit.batches[-1].colors = colors


def torch( x, y, z, out, light = 1.0, reach = 58.0 ):
	"""On a wall : out is where the wall faces (x, y)."""
	ox, oy = out
	# (Its arm goes into the wall a little : a bent wall isn't quite where it's said to be.)
	ends = [(x + ox * t + oy * w, y + oy * t + ox * w) for t, w in ((-0.4, -0.5), (1.5, 0.5))]
	low, high = np.min( ends, axis = 0 ), np.max( ends, axis = 0 )
	kit.box( ASHLAR, (*low, z - 2.4), (*high, z - 0.4), faces = 'nsewbt', solid = False, scale = 3 )
	kit.box( GOLDTRIM, (x + ox * 1.75 - 1.1, y + oy * 1.75 - 1.1, z - 0.5), (x + ox * 1.75 + 1.1, y + oy * 1.75 + 1.1, z + 0.4), faces = 'nsewbt', solid = False, scale = 3 )
	flames( x + ox * 1.75, y + oy * 1.75, z + 0.3, 1.9 )
	kit.lamp( (x + ox * 2.6, y + oy * 2.6, z + 2.0), tuple( c * light for c in FIRELIGHT ), 0.7, reach )


def coals( x, y, z, r, sides, burns ):
	"""What a fire lies on. (The game's picture of them is red : cold ones are grey rock.)"""
	if burns: kit.disc( CHARCOAL, x, y, z, r, sides, solid = False, scale = 4, glow = (0.75, 0.35, 0.15) )
	else:     kit.disc( GREYROCK, x, y, z, r, sides, solid = False, scale = 6, tint = (0.3, 0.3, 0.32) )


def bowl( x, y, z, burns = True ):
	"""What a brazier is without its light : a foot, a gold bowl with a rim, coals."""
	kit.tube( EDGE2, x, y, z, z + 3.0, 1.3, 0.8, sides = 8, scale = 4 )
	kit.tube( GOLDTRIM, x, y, z + 3.0, z + 4.2, 0.9, 2.2, sides = 8, scale = 4 )
	kit.tube( GOLDTRIM, x, y, z + 4.2, z + 4.7, 2.4, sides = 8, scale = 4, solid = False )
	kit.disc( GOLDTRIM, x, y, z + 4.2, 2.4, 8, 2.1, down = True, solid = False )
	kit.disc( GOLDTRIM, x, y, z + 4.7, 2.4, 8, 1.8, solid = False )
	coals( x, y, z + 4.45, 2.4, 8, burns )


def brazier( x, y, z, light = 1.3, reach = 75.0 ):
	bowl( x, y, z )
	flames( x, y, z + 4.6, 3.0 )
	kit.lamp( (x, y, z + 7.4), tuple( c * light for c in FIRELIGHT ), 1.0, reach )


def rubble( x, y, z, size, shader = MOSS2, turn = None ):
	"""A block that fell off something."""
	with kit.turned( x, y, z, chance.uniform( 0, 90 ) if turn is None else turn ):
		w, d, h = size * chance.uniform( 0.8, 1.2 ), size * chance.uniform( 0.7, 1.1 ), size * chance.uniform( 0.5, 0.9 )
		kit.box( shader, (-w / 2, -d / 2, -0.6), (w / 2, d / 2, h), scale = 9 )


def bush( x, y, z, size = 4.0 ):
	kind = chance.choice( (FERN, FERN2, ELEPHANT, FIGLEAF, PLANTA, FERN, GRASS) )
	kit.plant( kind, x, y, z, size * chance.uniform( 0.75, 1.3 ), leaves = chance.choice( (4, 5, 6) ), lean = chance.uniform( 0.35, 0.75 ), turn = chance.uniform( 0, 6 ), high = chance.uniform( 0.6, 0.95 ) )


def water( x0, y0, x1, y1, z, deep = (0.012, 0.05, 0.06), light = 0.30, scale = 30.0, cell = 60.0, east = False ):
	"""Deep water : a dark face, and the light that plays on it. That drifts along -X, slowly; east : along +X."""
	kit.quad( WHITE, (x0, y0, z - 0.25), (x1, y0, z - 0.25), (x1, y1, z - 0.25), (x0, y1, z - 0.25), glow = deep, stops = 0, solid = False, cell = cell )
	kit.quad( CAUSTICS, (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z), coords = ((x1 - x0) / scale, 0, 0, (y1 - y0) / scale) if east else None, scale = scale, glow = (light * 0.6, light * 0.95, light), stops = 0, solid = False, through = True, cell = cell )


def fall( shader, a, b, c, d, **more ):
	"""Water that falls down a quad."""
	kit.quad( shader, a, b, c, d, solid = False, through = True, both = True, stops = 0, **more )


def cascade( shader, x, wide, line, scale, seed, alpha = 128, soft = 0.22, **more ):
	"""Water that runs along line, (y, z, how much of it is seen : 0 to 1) from where it comes from to its foot, x its
	middle : it bends over the edge of a rock, wanders, and has no hard sides."""
	line, count = np.asarray( line, float ), 10 if wide > 15 else 6
	gone   = np.concatenate( [[0], np.cumsum( np.linalg.norm( np.diff( line[:, :2], axis = 0 ), axis = 1 ) )] )
	points, places, fades = [], [], []
	for (y, z, seen), far in zip( line, gone ):
		for i in range( count + 1 ):
			u = i / count
			points.append( (x + (u - 0.5) * wide * (1 + 0.12 * noise( far / 13, u * 2, seed = seed )) + 1.2 * noise( far / 9, 0.5, seed = seed + 1 ), y + 1.1 * noise( u * 5, far / 17, seed = seed + 2 ), z) )
			places.append( (u * wide / scale, (gone[-1] - far) / scale) )
			fades.append( alpha * seen * smooth( 0.0, soft, min( u, 1 - u ) + 0.02 ) )
	faces = [t for j in range( len( line ) - 1 ) for i in range( count ) for k in (j * (count + 1) + i,) for t in ((k, k + count + 1, k + count + 2), (k, k + count + 2, k + 1))]
	kit.add( shader, points, places, faces, solid = False, through = True, both = True, stops = 0, alpha = fades, **more )


def curtain( x0, x1, y, z0, z1, wide = 14.0 ):
	"""Falling water that's seen from -Y."""
	fall( WATERFALL, (x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1), scale = wide, tint = (0.95, 1.05, 1.15) )
	fall( FOAM, (x0, y - 0.3, z0), (x1, y - 0.3, z0), (x1, y - 0.3, z1), (x0, y - 0.3, z1), scale = wide * 0.8, alpha = 90 )
	fall( FOAM, (x0 - 1, y - 0.8, z0), (x1 + 1, y - 0.8, z0), (x1, y - 0.3, z0 + 6), (x0, y - 0.3, z0 + 6), coords = (0, 0, (x1 - x0) / 8, 1) )


def beam( low, high, wide_low, wide_high, glow, turns, soft = 16.0 ):
	"""Light that falls from high to low : sheets of it, at these turns, that fade out at their sides. Over
	what they fall on they fade too, soft high : one saw them end there in straight lines. (pool : the light on it.)"""
	low, high = np.asarray( low, float ), np.asarray( high, float )
	levels    = [(up * soft / (high[2] - low[2]), bright) for up, bright in ((0.0, 0.0), (0.3, 0.2), (0.65, 0.75), (1.0, 1.0))] + [(1.0, 1.0)]      # How far up, how bright.
	for turn in turns:
		side, points, places, colors = np.array( (math.cos( turn ), math.sin( turn ), 0.0) ), [], [], []
		for up, bright in levels:
			for i in range( 9 ):
				points.append( low + (high - low) * up + side * (wide_low + (wide_high - wide_low) * up) * (i / 4 - 1) )
				places.append( (i / 8 + turn, 0.95 - 0.4 * up) )
				colors.append( [c * bright * math.cos( math.pi / 2 * (i / 4 - 1) ) ** 2 for c in glow] )
		triangles = [t for j in range( len( levels ) - 1 ) for i in range( 9 * j, 9 * j + 8 ) for t in ((i, i + 1, i + 10), (i, i + 10, i + 9))]
		kit.add( BEAM, points, places, triangles, glow = glow, through = True, solid = False, both = True, stops = 0 )
		kit.batches[-1].colors = colors


def pool( x, y, z, r, glow ):
	"""Where light falls on water or a floor : round, and soft at its edge."""
	kit.card( GLOW, ((x - r, y - r, z), (x + r, y - r, z), (x + r, y + r, z), (x - r, y + r, z)), glow = glow, stops = 0 )


def halo( r, glow, alpha = 60, flat = False ):
	"""A glow round something that stands along X (or flat, seen from above), wide r : none left at its edge."""
	ring   = [(math.cos( math.pi * i / 10 ), math.sin( math.pi * i / 10 )) for i in range( 20 )]
	points = [(0, 0, 0)] + [(r * c, r * s, 0) if flat else (r * c, 0, r * s) for c, s in ring]
	kit.add( GLOW, points, [(0.5, 0.5)] + [(0.5 + 0.35 * c, 0.5 + 0.35 * s) for c, s in ring], [(0, 1 + i, 1 + (i + 1) % 20) for i in range( 20 )], glow = glow, stops = 0, through = True, both = True, solid = False, alpha = [alpha] + [0] * 20 )
	kit.batches[-1].colors = [glow] + [(0, 0, 0)] * 20


class Rock:
	"""What was made by these batches, for what grows on it : how far out it stands."""
	def __init__( self, batches ):
		t = np.concatenate( [b.points[b.triangles] for b in batches] )
		self.a, self.ab, self.ac = t[:, 0], t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]

	def out( self, at, way, most = 40.0 ):
		"""How far from there, that way (level), it still is, seen from most away. None : it isn't there."""
		eye, look = np.asarray( at, float ) + np.asarray( way ) * most, -np.asarray( way, float )
		h, q = np.cross( look, self.ac ), eye - self.a
		with np.errstate( all = 'ignore' ):
			size = (self.ab * h).sum( 1 )
			u    = (q * h).sum( 1 ) / size
			k    = np.cross( q, self.ab )
			v    = (k @ look) / size
			far  = (self.ac * k).sum( 1 ) / size
			far  = far[(u >= 0) & (v >= 0) & (u + v <= 1) & (far > 0)]
		return most - far.min() if len( far ) else None


creepers = 0


def creeper( shader, rock, top, way, half, long ):
	"""A curtain of vines down a rock, from top (in the world), that looks along way (level) : it comes out of the rock and stays
	before it all the way down, or hangs from where that stands out most. (A flat one cut through the rock at a slant, and
	flickered there.) Each keeps another distance : two in one plane flicker too."""
	global creepers
	creepers += 1
	top, way = np.asarray( top, float ), np.array( (way[0], way[1], 0.0) ) / math.hypot( way[0], way[1] )
	aside    = np.array( (-way[1], way[0], 0.0) )
	stands   = 0.7 + 0.45 * (creepers % 4)
	columns, downs = max( 3, round( half / 1.2 ) ), (0.0, 0.07, 0.3, 0.53, 0.76, 1.0)
	seed     = int( abs( top @ (17.3, 31.7, 11.1) ) * 64 )
	def any_of( k ): return ((seed * 7919 + k * 104729) % 9973) / 9973.0
	def reach( u, down ):      # (The most of what's round there : it's straight from one of its corners to the next.)
		found = [rock.out( top + aside * (u + du) - (0, 0, min( long, max( 0.0, down + dz ) )), way ) for du in (-0.9, 0.0, 0.9) for dz in (-0.1 * long, 0.0, 0.1 * long)]
		return max( (f for f in found if f is not None), default = 0.0 )
	points, places, wide = [], [], len( downs )
	for i in range( columns + 1 ):
		t, most = i / columns, -40.0
		far = 0.35 + 0.65 * math.sin( math.pi * t ) ** 0.7 * (0.7 + 0.3 * any_of( i + 3 ))
		u   = (t * 2 - 1) * half
		for j, s in enumerate( downs ):
			most = max( most, reach( u, s * far * long ) )
			points.append( top + aside * u + way * (most + stands if j else most - 1.2) - (0, 0, s * far * long) )
			places.append( (any_of( 1 ) + t * 2 * half / long, 0.03 + 0.94 * far * (1 - s)) )
	faces = [t for i in range( columns ) for j in range( wide - 1 ) for k in (i * wide + j,) for t in ((k, k + 1, k + wide + 1), (k, k + wide + 1, k + wide))]
	was, kit.frame = kit.frame, np.eye( 4 )
	kit.add( shader, points, places, faces, normals = [(way[0], way[1], 0.6)] * len( points ), lit = [p + (0, 0, 0.6) for p in points], stops = 0.5, through = True, solid = False )
	kit.frame = was


LEAVES = (TREELEAVES, TREELEAVES2, PLANTA, GRASS, FIGLEAF, ELEPHANT, FERN, FERN2, VINES, HANGVINES, MOSSVINE)


def untangle( low, high ):
	"""Leaves in that part of the ground that lie nearly in one plane with something else, over it : they flicker. Each is
	moved out of it, straight to its front or back, by as little as will do. (The farther from the way, the more : there
	the game can't tell which of two things is nearer.)"""
	ways, triangles, owners = [], [], []
	low, high = np.array( low, float ), np.array( high, float )
	for i, b in enumerate( kit.batches ):
		if b.shape is not place or b.shader in (FIRE, BEAM, GLOW, WATERFALL, FOAM): continue
		t  = b.points[b.triangles]
		t  = t[(t.min( 1 ) < high).all( 1 ) & (t.max( 1 ) > low).all( 1 )]
		n  = np.cross( t[:, 1] - t[:, 0], t[:, 2] - t[:, 0] )
		l  = np.linalg.norm( n, axis = 1 )
		ok = l > 1e-3
		triangles.append( t[ok] ); ways.append( n[ok] / l[ok, None] ); owners += [i] * int( ok.sum() )
	triangles, ways, owners = np.concatenate( triangles ), np.concatenate( ways ), np.array( owners )
	least, most = triangles.min( 1 ), triangles.max( 1 )
	first = np.searchsorted( owners, np.arange( len( kit.batches ) + 1 ) )
	def overlap( p, q ):      # Two triangles in a plane : how much, and the middle of it.
		def area( p ): return 0.5 * sum( p[i - 1][0] * p[i][1] - p[i][0] * p[i - 1][1] for i in range( len( p ) ) )
		p = [tuple( v ) for v in p]
		q = [tuple( v ) for v in (q if area( q ) > 0 else q[::-1])]
		for a, b in zip( q, q[1:] + q[:1] ):
			side = [(b[0] - a[0]) * (v[1] - a[1]) - (b[1] - a[1]) * (v[0] - a[0]) for v in p]
			left = []
			for i in range( len( p ) ):
				k = (i + 1) % len( p )
				if side[i] >= 0: left.append( p[i] )
				if side[i] * side[k] < 0:
					f = side[i] / (side[i] - side[k])
					left.append( (p[i][0] + (p[k][0] - p[i][0]) * f, p[i][1] + (p[k][1] - p[i][1]) * f) )
			p = left
			if len( p ) < 3: return 0.0, None
		return abs( area( p ) ), np.mean( p, 0 )
	moved = 0
	for i, b in enumerate( kit.batches ):
		if b.shader not in LEAVES or b.shape is not place: continue
		mine = np.arange( first[i], first[i + 1] )
		if not len( mine ): continue
		normal = ways[mine].mean( 0 )
		if np.linalg.norm( normal ) < 0.9: continue      # (A bent one has been fitted to its rock.)
		apart = 0.15 + max( 0.0, abs( triangles[mine][:, :, 0].mean() ) - 20 ) / 250
		near  = np.where( abs( ways @ normal ) > 0.985 )[0]
		near  = near[(least[near] < most[mine].max( 0 ) + 5 * apart).all( 1 ) & (most[near] > least[mine].min( 0 ) - 5 * apart).all( 1 ) & (owners[near] != i)]
		if not len( near ): continue
		axis  = int( np.argmax( abs( normal ) ) )
		flat_ = [a for a in range( 3 ) if a != axis]
		gaps  = []      # How far each thing in the way is before (or behind) it.
		for m in mine:
			for k in near:
				much, at = overlap( triangles[m][:, flat_], triangles[k][:, flat_] )
				if much < 0.3: continue
				high_at = lambda j: (ways[j] @ triangles[j][0] - ways[j][flat_] @ at) / ways[j][axis]
				gaps.append( (high_at( k ) - high_at( m )) * normal[axis] )
		if not gaps: continue
		steps = sorted( (apart * s / 2 for s in range( -10, 11 )), key = abs )
		best  = max( steps, key = lambda s: (min( apart, min( abs( g - s ) for g in gaps ) ), -abs( s )) )
		if best == 0.0: continue
		b.points = b.points + normal * best
		b.lit    = b.lit + normal * best
		for known in (triangles, least, most): known[mine] += normal * best
		moved += 1
	print( 'untangled %d leaves' % moved )


def flat( shader, a, b, c, d = None ):
	"""A piece of floor (three corners, or four) whose picture lies as on the world, however the frame is turned :
	floors that meet at an angle are one floor."""
	corners = kit.world( [a, b, c, d or c] )
	was, kit.frame = kit.frame, np.eye( 4 )
	kit.quad( shader, *corners )
	kit.frame = was


def stand( x, y, z0, z1, r = 1.15 ):
	"""What a treasure stands on : a foot, a waist and a round table, turned out of one stone, with gold round its edge."""
	from stonework import turned_stone
	h = z1 - z0
	turned_stone( ASHLAR, x, y, [(r * a, z0 + h * b) for a, b in ((1.12, 0.0), (1.12, 0.12), (1.0, 0.18), (1.0, 0.18), (0.74, 0.30), (0.62, 0.48), (0.68, 0.64), (0.96, 0.78), (0.96, 0.78))] )
	turned_stone( GOLDTRIM, x, y, [(r * 0.96, z0 + h * 0.78), (r * 1.06, z0 + h * 0.82), (r * 1.06, z1 - 0.06), (r * 0.98, z1)], scale = 2.0 )
	kit.disc( ASHLAR, x, y, z1, r * 0.98, 20, solid = False, scale = 4 )
	kit.solid_box( (x - r, y - r, z0), (x + r, y + r, z1) )


def idol( number, x, y, z ):
	"""One of the five treasures, as big as the game's own, on a stand (z : what that's on) : in the reach of his arm."""
	stand( x, y, z, z + 2.5 )
	kit.lamp( (x, y, z + 6.5), (1.5, 1.05, 0.35), 0.8, 24.0 )
	for kind in SHINE: effect( kind, x, y, z + 2.8, 'until idol%d' % number )
	piece( 'idol', x, y, z + 2.55, 0, 'spin 5 treasure grab gives idol%d aside' % number )
