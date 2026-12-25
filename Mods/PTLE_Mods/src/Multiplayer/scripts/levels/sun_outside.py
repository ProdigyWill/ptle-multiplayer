"""The Drowned Sun under the sky : the canyon, the ravine, the pyramid and its mouth, the summit, the jungle."""
import math
import random

from kit import HARRY_ONLY, noise, rough, smooth
from stonework import *
from sun_models import medallion
from temple import *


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


def stone_head():
	"""A head on a foot, as high as two men, cut out of one stone : round where a head is, its face carved for real."""
	cut_stone( MOSS2, (-4.7, -4.7, -1), (4.7, 4.7, 1.6), 0.5, scale = 10 )
	cut_stone( MOSS2, (-4.0, -4.0, 1.6), (4.0, 4.0, 3.4), 0.4, scale = 10 )
	blob( BLOCK_OUT, (0, 1.0, 8.2), (4.1, 3.6, 5.0), 4.5, 20, 12 )
	mask( (0, -3.1, 7.9), 6.8, 7.8, 2.0, border = 0.45 )
	for side in (-1, 1):      # Its ears.
		blob( BLOCK_OUT, (side * 4.1, -0.6, 7.6), (0.9, 1.5, 2.3), 2.6, 14, 8 )
		blob( BLOCK_OUT, (side * 4.6, -0.9, 6.2), (0.6, 0.9, 0.9), 2.0, 12, 6 )
	blob( BLOCK_OUT2, (0, 0.2, 12.9), (4.9, 4.6, 0.9), 4.0, 24, 6 )      # A band round its brow, and a crown.
	for i in range( 5 ):
		a = (i - 2) * 0.42
		leaf( BLOCK_OUT2, (3.4 * math.sin( a ), -1.2, 12.6), (7.0 * math.sin( a ), -0.6, 12.4 + 5.2 * math.cos( a )), 1.15, 0.45 )
	kit.solid_box( (-4.0, -4.0, 3.4), (4.0, 4.0, 14.5) )


def canyon_things():
	# A paved way that was, and is still there in places.
	for y in range( -562, int( RAVINE_NEAR ), 7 ):
		if -458 < y < -428 or -403 < y < -390 or -506 < y < -494: continue
		for side in (-1, 0, 1):
			if chance.random() < 0.35: continue
			x, z = canyon_middle( y ) + side * 5.6 + chance.uniform( -0.2, 0.2 ), canyon_floor( y )
			with kit.turned( x, y + chance.uniform( -0.4, 0.4 ), z, chance.uniform( -5, 5 ) ):
				kit.box( PAVING, (-2.45, -2.9, -0.5), (2.45, 2.9, 0.75 + chance.uniform( 0, 0.25 )), faces = 'tnsew', scale = 7, solid = False )
	# The first wall, fallen in the middle.
	y, m = -500.0, canyon_middle( -500 )
	kit.box( MOSS, (m - 34, y - 3, -2), (m - 8, y + 3, 13), scale = 13 )
	kit.box( MOSS2, (m - 8, y - 3, -2), (m + 6, y + 3, 4.6), scale = 13 )
	kit.box( MOSS, (m + 6, y - 3, -2), (m + 34, y + 3, 10), scale = 13 )
	kit.box( BLOCK_OUT, (m - 24, y - 3.6, 13), (m - 9, y + 3.6, 16), scale = 12 )
	for x, dy, size in ((-5, -7, 3.4), (3, -9.8, 2.6), (7, 7, 4.0), (-9, 8, 3.0), (12, -7, 4.4)): rubble( m + x, y + dy, 0, size )
	# Heads of stone beside the way.
	for y, side in ((-530, 1), (-478, -1), (-416, 1), (-350, -1)):
		m, z = canyon_middle( y ), canyon_floor( y )
		x = m + side * 16
		with kit.turned( x, y, z, -side * 28 ): stone_head()      # (They look at who comes.)
	# The stream, and stones over it.
	m = canyon_middle( -443 )
	water( m - 60, -456, m + 32, -430, -2.4, light = 0.22, scale = 22 )
	for dy, dx in ((-7.5, 1.5), (0.5, -1.5), (8.5, 1.0)):
		kit.tube( MOSS3, m + dx, -443 + dy, -6, -0.2, 3.6, 3.1, sides = 9, scale = 8 )
		kit.disc( PAVING, m + dx, -443 + dy, -0.2, 3.1, 9, scale = 8 )
	# The waterfall, and what's behind it.
	x = m - 37
	fall( WATERFALL, (x, -433, -3), (x, -455, -3), (x - 1, -455, 60), (x - 1, -433, 60), scale = 16, tint = (0.9, 1.0, 1.1) )
	fall( FOAM, (x + 0.6, -433, -3), (x + 0.6, -455, -3), (x - 0.4, -455, 60), (x - 0.4, -433, 60), scale = 13, alpha = 90 )
	fall( FOAM, (x + 2, -432, -2.6), (x + 2, -456, -2.6), (x + 0.3, -455, 4), (x + 0.3, -433, 4), coords = (0, 0, 3, 1) )
	kit.box( MOSS3, (x - 15, -449, -5), (x - 5, -439, 0.6), scale = 10 )
	idol( 1, x - 11, -444, 0.6 )
	# Up to the ravine : two steps of old blocks.
	m = canyon_middle( -398 )
	kit.box( MOSS, (m - 13, -404, -1), (m + 11, -396, 4.2), top = PAVING, scale = 11 )
	kit.box( MOSS2, (m - 15, -396, -1), (m + 13, -388, 8.7), top = PAVING, scale = 11 )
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
	# (Its top goes down behind its edge, under the ground there.)
	rows.append( [(x, y0 - side * back, height( x ) - 2.5 + 2 * noise( x / 14, 3.0, seed = 4 ) * min( 1, abs( height( x ) - height( 0 ) ) / 9 )) for x in xs] )
	if side > 0: rows = [row[::-1] for row in rows]
	kit.grid( CLIFF, rows, scale = 30 )


STONES = ((-296, 7.0), (-282, 6.2), (-268, 5.4))      # The slabs that give way.


def near_top( x ):
	left, right = canyon_middle( RAVINE_NEAR ) - canyon_half( RAVINE_NEAR, -1 ), canyon_middle( RAVINE_NEAR ) + canyon_half( RAVINE_NEAR, 1 )
	return 7.3 + 56 * max( 1 - smooth( left - 11, left - 1, x ), smooth( right + 1, right + 11, x ) )


def near_cliff_things():
	"""What one sees looking back over the river : two guardians beside the way one came, and what grows
	on a rock face. (Only seen : nothing here is solid, he could get up on it.)"""
	wild = random.Random( 11 )
	face = RAVINE_NEAR + 1.0
	def shelf( x, z, wide, deep ):
		"""A step in the rock, grown over."""
		low  = [(x + wide * (i / 6 - 0.5) * 0.7, face - 3 + 3.0 * math.sin( math.pi * i / 6 ), z - 7 + wild.uniform( -1, 1 )) for i in range( 7 )]
		lip  = [(x + wide * (i / 6 - 0.5), face + 1.5 + deep * math.sin( math.pi * i / 6 ) ** 0.6 + wild.uniform( -0.6, 0.6 ), z + wild.uniform( -0.5, 0.3 )) for i in range( 7 )]
		back = [(x + wide * (i / 6 - 0.5), face - 6, z + 1.5) for i in range( 7 )]
		kit.grid( GREYROCK, [low[::-1], lip[::-1]], scale = 16, solid = False, both = True )
		kit.grid( MOSS3, [lip[::-1], back[::-1]], scale = 12, solid = False, both = True )
		for i in range( int( wide / 4 ) ):
			bush( x + wide * wild.uniform( -0.42, 0.42 ), face + deep * wild.uniform( 0.0, 0.7 ), z + 0.6, wild.uniform( 3.5, 7.0 ) )
		for i in range( int( wide / 5 ) ):
			at, w, long = x + wide * wild.uniform( -0.42, 0.42 ), wild.uniform( 2, 4.5 ), wild.uniform( 9, 20 )
			out = face + deep * 0.7 + 1.6
			kit.card( wild.choice( (VINES, HANGVINES, MOSSVINE) ), ((at + w, out, z - long), (at - w, out, z - long), (at - w, out, z + 0.6), (at + w, out, z + 0.6)), normal = (0, 1, 0.5) )
	for x, z, wide, deep in ((-104, 41, 34, 5), (-132, 19, 26, 5), (-154, 45, 30, 6), (-92, 12, 16, 4), (100, 45, 30, 5), (116, 20, 34, 6), (152, 38, 34, 6), (-190, 24, 40, 6), (188, 22, 36, 6)):
		shelf( x, z, wide, deep )
	# The guardians, cut out of the rock : a face as high as five men, its brow and its crown.
	for x in (-60, 68):
		with kit.turned( x, face, 24, 180 ):   # (As one looks at them, from the north.)
			front = -5.0
			cut_stone( BLOCK_OUT, (-16, front + 1.4, -24), (16, 4, -6.4), 1.0, 'tsew', 13, solid = False )
			cut_stone( BLOCK_OUT2, (-17, front + 0.2, -6.4), (17, 4, -2.6), 0.9, 'tbsew', 11, solid = False )
			blob( BLOCK_OUT, (0, 4.0, 8), (13.0, 7.2, 12.5), 5.0, 28, 14, scale = 12 )
			mask( (0, front, 8), 21, 19.5, 5.0, 26, border = 1.0 )
			blob( BLOCK_OUT2, (0, 2.0, 20.0), (14.6, 9.4, 2.2), 4.5, 32, 8, scale = 11 )
			for i in range( 7 ):   # Its crown : feathers of stone, and a smaller one before every gap.
				a = (i - 3) * 0.27
				c, up = math.sin( a ), math.cos( a )
				leaf( BLOCK_OUT2, (c * 8, front + 1.6, 19 + up * 1.5), (c * 24, front + 2.4, 18 + up * 19), 3.2, 1.0, rows = 12, sides = 12, scale = 9 )
				if i < 6:
					c, up = math.sin( a + 0.135 ), math.cos( a + 0.135 )
					leaf( BLOCK_OUT, (c * 8, front + 0.8, 19 + up * 1.5), (c * 17, front + 1.2, 18 + up * 12), 2.2, 0.8, rows = 10, sides = 12, scale = 9 )
			for side_ in (-1, 1):      # Its ears, with rings.
				blob( BLOCK_OUT2, (side_ * 14.2, front + 2.6, 7), (2.6, 3.2, 7.0), 3.0, 18, 12, scale = 8 )
				ring( BLOCK_OUT2, (side_ * 14.4, front - 0.4, 1.0), 2.0, 0.8, 22, turn = 90 )
				blob( BLOCK_OUT2, (side_ * 14.4, front - 0.4, 1.0), (1.1, 0.8, 1.1), 2.0, 14, 8 )
			for i in range( 6 ):   # Roots over its brow, and leaves.
				at, w, long = wild.choice( (-1, 1) ) * wild.uniform( 6, 14 ), wild.uniform( 1.5, 3.0 ), wild.uniform( 6, 11 )
				kit.card( wild.choice( (VINES, MOSSVINE, HANGVINES) ), ((at - w, front - 3.2, 21 - long), (at + w, front - 3.2, 21 - long), (at + w, front - 2.9, 21.5), (at - w, front - 2.9, 21.5)), normal = (0, -1, 0.5) )
		for i in range( 6 ): bush( x + wild.uniform( -15, 15 ), face + 2.0, 20.6, wild.uniform( 3, 5 ) )
		kit.lamp( (x, face + 24, 24), (2.2, 2.6, 3.4), 4.0, 70, harry = False )
	# Roots of the trees on top, down the rock.
	for i in range( 26 ):
		side = wild.choice( (-1, 1) )
		x    = side * wild.uniform( 46, 170 ) + (4 if side > 0 else 0)
		if min( abs( x + 60 ), abs( x - 68 ) ) < 19: continue
		w, z, long = wild.uniform( 1.0, 2.4 ), near_top( x ) + 1, wild.uniform( 14, 38 )
		rows, along = [], x
		for j in range( 7 ):
			t = j / 6
			along += wild.uniform( -1.6, 1.6 )
			wide   = w * (1 - 0.75 * t)
			rows.append( [(along + wide, face + 3.2 * (1 - t) + 2.4 * t, z - long * t), (along, face + 4.4 * (1 - t) + 3.0 * t, z - long * t), (along - wide, face + 3.2 * (1 - t) + 2.4 * t, z - long * t)] )
		kit.grid( ROOT, rows[::-1], scale = 7, solid = False )
	for i in range( 16 ):
		side = -1 if i % 2 else 1
		x    = side * (50 + 7.5 * i + wild.uniform( -3, 3 )) + (6 if side > 0 else 0)
		kit.tree( x, face - wild.uniform( 3, 10 ), near_top( x ) - 1, wild.uniform( 15, 30 ), 2.0, BARK, wild.choice( (TREELEAVES, TREELEAVES2) ), wild, crown = wild.uniform( 18, 26 ), count = 7, solid = False, vines = VINES if i % 3 == 0 else None )


def post( x, y, z ):
	"""Where a way begins or ends : a short pillar with a foot, a head and a point."""
	cut_stone( ASHLAR, (x - 1.15, y - 1.15, z), (x + 1.15, y + 1.15, z + 0.9), 0.18, scale = 6, solid = False )
	cut_stone( ASHLAR, (x - 0.8, y - 0.8, z + 0.9), (x + 0.8, y + 0.8, z + 4.5), 0.18, 'nsew', scale = 6, solid = False )
	cut_stone( ASHLAR, (x - 1.15, y - 1.15, z + 4.5), (x + 1.15, y + 1.15, z + 5.2), 0.18, 'tbnsew', scale = 6, solid = False )
	kit.tube( ASHLAR, x, y, z + 5.2, z + 6.2, 1.2, 0.08, sides = 4, a0 = math.pi / 4, solid = False, scale = 6 )
	kit.solid_box( (x - 1.0, y - 1.0, z), (x + 1.0, y + 1.0, z + 5.5) )


def ravine():
	cliff_face( RAVINE_NEAR, 1, near_top, 34 )
	near_cliff_things()
	cliff_face( RAVINE_FAR, -1, lambda x: -0.6, 9 )
	for x, way_out in ((-228, 1), (228, -1)):   # Its ends, far in the mist.
		rows = [[(x + 5 * rough( y / 15, z / 15, seed = 8 ), y, z) for y in (range( -330, -199, 13 ) if way_out < 0 else range( -200, -331, -13 ))] for z in range( -65, 61, 14 )]
		kit.grid( CLIFF, rows, scale = 30 )
		# The river comes down one and leaves under the other : great falls, and the jungle over them.
		wild = random.Random( 5 )
		with kit.turned( x, -266, 0, 90 * way_out ):
			for x0, x1, forward, top in ((-24, 20, 9, 47), (-48, -31, 7.5, 46), (32, 42, 7.5, 47)): curtain( x0, x1, -forward, RIVER, top, 18 )
			for i in range( 7 ): kit.tree( -60 + 20 * i, wild.uniform( 6, 18 ), 38, wild.uniform( 16, 30 ), 1.8, BARK, wild.choice( (TREELEAVES, TREELEAVES2) ), wild, crown = wild.uniform( 20, 28 ), count = 6, solid = False )
	for x, wide in ((-150, 26), (118, 20), (176, 14)):
		fall( WATERFALL, (x - wide / 2, RAVINE_FAR - 11, RIVER), (x + wide / 2, RAVINE_FAR - 11, RIVER), (x + wide / 2, RAVINE_FAR - 1, 1), (x - wide / 2, RAVINE_FAR - 1, 1), scale = 18, tint = (0.95, 1.05, 1.15) )
	with kit.model( [(0, -266, RIVER, 0)] ) as number:
		water( -230, -64, 230, 64, 0, (0.02, 0.055, 0.085), 0.34, 44 )
		kit.solid_box( (-230, -64, -1), (230, 64, 0) )
	own( 'river', number )
	piece( 'river', 0, -266, RIVER, 0, 'deadly aside' )

	# The causeway : what's left of it.
	def stretch( y0, y1, z, half = 7.0, legs = True ):
		kit.box( BLOCK_OUT, (-half, y0, z - 3.4), (half, y1, z), top = PAVING, faces = 'tbnsew', scale = 11 )
		for side in (-1, 1): kit.box( GLYPH2, (side * half - 0.5, y0 + 0.4, z - 2.6), (side * half + 0.5, min( y1, RAVINE_FAR - 1.2 ) - 0.4, z - 0.6), faces = 'nsewtb', scale = 5, solid = False )
		if legs:
			middle = (y0 + y1) / 2
			kit.box( MOSS, (-half + 1.6, middle - 3.4, RIVER - 4), (half - 1.6, middle + 3.4, z - 3.4), faces = 'nsew', scale = 13 )
			kit.box( BLOCK_OUT2, (-half + 0.6, middle - 4.4, z - 8), (half - 0.6, middle + 4.4, z - 3.4), faces = 'bnsew', scale = 11, solid = False )
	stretch( -319, -306, 7.8 )
	stretch( -254, -240, 4.2 )
	stretch( -222, -209, 0.4 )
	# (52 from the first stretch to the next : more than he jumps with a dash, so it takes these.)
	for y, z in STONES: piece( 'slab', 0, y, z, 0, 'crumble 0.9 3' )
	piece( 'slab', 0, -231, 2.4, 0, 'move 0 0 -3 5' )
	for y, z in ((-307.5, 7.8), (-242, 4.2), (-219, 0.4)):
		for side in (-1, 1): post( side * 5.6, y, z )
	# Under it, on a pier that broke off : another idol.
	kit.box( MOSS2, (13, -253, RIVER - 4), (21, -243, -2.5), top = PAVING, scale = 11 )
	idol( 2, 18.5, -248, -2.5 )
	bush( 19.8, -244, -2.5, 3 )
	kit.lamp( (0, -266, 26), (0.3, 0.42, 0.7), 4, 120, harry = False )


# --------------------------------------------------------------------------------
# C. The plaza, the pyramid and its mouth.
# --------------------------------------------------------------------------------

def cornice( a, b, z, deep = 4.0, corners = False ):
	"""What a wall ends in, along it from a to b (x, y), seen with a on the left : three courses, each
	farther out. corners : at its ends too, as nothing goes on from there."""
	length = math.hypot( b[0] - a[0], b[1] - a[1] )
	with kit.turned( *a, z, math.degrees( math.atan2( b[1] - a[1], b[0] - a[0] ) ) ):
		for out, z0, z1 in ((0.7, -0.4, 0.8), (1.5, 0.8, 2.0), (2.3, 2.0, 3.6)):
			cut_stone( BLOCK_OUT2 if out > 2 else ASHLAR, (-out * corners, -out, z0), (length + out * corners, deep, z1), 0.25, 'tbsew', 11, solid = False )


def broken_column( x, y, high ):
	"""What's left of a round one : a square foot, a round one on it, drums, and none of its head."""
	cut_stone( ASHLAR, (x - 3.6, y - 3.6, -0.5), (x + 3.6, y + 3.6, 1.3), 0.3, scale = 8, solid = False )
	turned_stone( ASHLAR, x, y, [(3.1, 1.3), (3.3, 1.8), (3.1, 2.4), (2.6, 2.7)], scale = 8 )
	drums = max( 2, round( high / 5.5 ) )
	for i in range( drums ):
		z0, z1 = 2.6 + (high - 2.6) * i / drums, 2.6 + (high - 2.6) * (i + 1) / drums
		turned_stone( ASHLAR, x, y, [(2.3, z0), (2.5, z0 + 0.25), (2.5, z0 + 0.25), (2.5, z1 - 0.25), (2.5, z1 - 0.25), (2.3, z1)], 20, 8 )
	kit.disc( MOSS2, x, y, high, 2.35, 20, solid = False, scale = 8 )
	kit.solid_box( (x - 2.6, y - 2.6, 0), (x + 2.6, y + 2.6, high) )


def plaza():
	# The causeway's paving goes on to the door, between two kerbs, and there's one floor on both sides of it.
	path, front = 7.0, GATE - 45
	kit.quad( PAVING, (-path, RAVINE_FAR - 1, 0), (path, RAVINE_FAR - 1, 0), (path, front, 0), (-path, front, 0), scale = path * 2, coords = (0, 0, 1, 3) )
	for side in (-1, 1):
		for near, y0, y1 in ((58, -216, GATE + 1), (129, GATE + 1, 215)):
			a, b = (near, 230) if side > 0 else (-230, -near)
			kit.quad( GRASSGROUND, (a, y0, -0.3), (b, y0, -0.3), (b, y1, -0.3), (a, y1, -0.3), scale = 18, cell = 24 )
		a, b = (path, 58) if side > 0 else (-58, -path)
		kit.quad( ASHLAR, (a, RAVINE_FAR - 1, 0), (b, RAVINE_FAR - 1, 0), (b, front, 0), (a, front, 0), scale = 14, cell = 9 )
		cut_stone( ASHLAR, (side * path - 0.6, RAVINE_FAR + 6.4, -0.5), (side * path + 0.6, front - 5.4, 0.35), 0.15, 'tnsew', scale = 7, solid = False )
		a, b = (34, 58) if side > 0 else (-58, -34)
		kit.quad( ASHLAR, (a, front, 0), (b, front, 0), (b, GATE, 0), (a, GATE, 0), scale = 14 )
		# Broken walls on both sides, and nothing gets past them.
		x = side * 52
		for y0, y1, high in ((-214, -203, 13), (-203, -190, 8), (-190, -172, 15), (-172, -150, 11), (-150, -131, 16)):
			kit.box( BLOCK_OUT, (x - 2.5, y0, -1), (x + 2.5, y1, high), faces = 'nsew', scale = 14 )
			cut_stone( BLOCK_OUT2, (x - 3.0, y0 - 0.1, high), (x + 3.0, y1 + 0.1, high + 1.8), 0.35, 'tbnsew', 11 )
		kit.solid_box( (x - 2.5 if side > 0 else x - 5, -218, 0), (x + 5 if side > 0 else x + 2.5, -128, 90) )
		# Beside the gatehouse a wall of the temple's own goes on to them, and nothing gets over that either :
		# from the pyramid's first step he could walk in behind the front.
		a, b = (33, 55) if side > 0 else (-55, -33)
		kit.wall( (a, GATE - 3), (b, GATE - 3), 0, 27, ASHLAR, scale = 14 )
		cut_stone( ASHLAR, (a, GATE - 4.1, 0), (b, GATE - 3, 3.4), 0.3, 'tsew', 11, solid = False )
		frieze( (a, GATE - 3.35), (b, GATE - 3.35), 20.5, 23.7 )
		cornice( (a - 0.3, GATE - 3), (b + 0.3, GATE - 3), 27 )
		kit.solid_box( (a, GATE - 3, 0), (b, GATE + 3, 90) )
		brazier( side * 24, -204, 0 )
		for y in (-196, -184):   # What's left of a row of columns.
			broken_column( side * 38, y, chance.uniform( 11, 22 ) )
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
				kit.wall( (-half, -half), (half, -half), z0, z1, BLOCK_OUT, holes, bands = ((z1 - 2.6, z1, BLOCK_OUT2, 9),), scale = 14 )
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
	kit.wall( (-34, front), (34, front), 0, high, ASHLAR, [(25, 43, 0, 17)], scale = 14 )
	for side in (-1, 1):   # (Back to the pyramid's fourth step, as its roof.)
		a, b = ((34, front), (34, back + 33)) if side > 0 else ((-34, back + 33), (-34, front))
		kit.wall( a, b, 0, high, ASHLAR, scale = 14 )
		cornice( *(((34, front + 4), b) if side > 0 else (a, (-34, front + 4))), high, 1.0 )
		kit.solid_box( (side * 34 - 0.5, front, high), (side * 34 + 0.5, back + 33, 90) )
	kit.quad( MOSS3, (-34, front, high), (34, front, high), (34, back + 33, high), (-34, back + 33, high), scale = 14 )
	cornice( (-34, front), (34, front), high, corners = True )
	for i in range( 7 ):      # Its battlements : stepped, as the pyramid is.
		x = (i - 3) * 11.0
		for wide, z0, z1 in ((3.2, 0.0, 1.9), (1.7, 1.9, 3.5)): cut_stone( ASHLAR, (x - wide, front - 1.6, high + 3.6 + z0), (x + wide, front + 1.2, high + 3.6 + z1), 0.25, scale = 8, solid = False )
	kit.solid_box( (-36, front - 2, high), (36, front + 1.5, 90) )
	# Stairs that nobody uses any more, from its roof to the summit.
	kit.stairs( -15, 15, -110, -86, high - 6, RIM, STEPS, 12, 9, cheeks = BLOCK_OUT2 )

	# One doorway : three frames, each farther out than the one in it, and a face of stone over them. A stone from the
	# sling at each of the gold discs beside it, and the bowl under that disc takes fire. With both the door opens.
	y, inner, top = front, 9.0, 17.0
	for wide, up, out in ((2.2, 2.2, 1.0), (2.4, 2.2, 2.2), (2.8, 2.8, 3.6)):
		for side in (-1, 1): cut_stone( ASHLAR, (min( side * inner, side * (inner + wide) ), y - out, 0), (max( side * inner, side * (inner + wide) ), y, top), 0.3, 'sew', 11 )
		cut_stone( ASHLAR, (-inner - wide, y - out, top), (inner + wide, y, top + up), 0.3, 'tbsew', 11 )
		inner, top = inner + wide, top + up
	mask( (0, y - 1.2, top + 5.6), 10.4, 10.4, 2.6, 24, border = 0.7 )
	cut_stone( ASHLAR, (-6.6, y - 1.2, top), (6.6, y, top + 11.4), 0.3, 'tsew', 11, solid = False )
	for side in (-1, 1):
		frieze( *((((-32, y - 0.35), (-6.6, y - 0.35)) if side < 0 else ((6.6, y - 0.35), (32, y - 0.35)))), 29.0, 32.6 )
		a, b = (inner, 35) if side > 0 else (-35, -inner)
		cut_stone( ASHLAR, (a, y - 1.0, 0), (b, y, 3.0), 0.3, 'tsew', 11, solid = False )            # A foot all along it.
		for x in (20.2, 33.4):      # Pilasters, and between them the disc and its bowl.
			cut_stone( ASHLAR, (side * x - 2.1, y - 2.0, 0), (side * x + 2.1, y, 3.6), 0.3, 'tsew', 9 )
			cut_stone( ASHLAR, (side * x - 1.6, y - 1.4, 3.6), (side * x + 1.6, y, 26.4), 0.3, 'sew', 11 )
			cut_stone( ASHLAR, (side * x - 2.1, y - 2.0, 26.4), (side * x + 2.1, y, 28.4), 0.3, 'tbsew', 9 )
		medallion( side * 27, y, 17.5, 0, 'gives eye%s' % 'LR'[side > 0] )      # (Over his head : nobody tries to reach them by hand.)
		fx, fy = side * 27, y - 4.2
		turned_stone( ASHLAR, fx, fy, [(2.4, 0), (2.4, 0.7), (2.1, 1.0), (1.3, 1.5), (1.1, 2.4), (1.5, 3.0), (3.0, 3.9), (3.3, 4.2), (3.3, 4.2), (3.3, 4.8), (3.3, 4.8), (2.8, 4.8), (2.8, 4.8), (2.6, 4.4)], 24, 7 )
		coals( fx, fy, 4.45, 2.75, 16, False )
		kit.solid_box( (fx - 3.0, fy - 3.0, 0), (fx + 3.0, y, 4.8) )
		piece( 'eye', fx, fy, 4.5, 0, 'when eye%s aside' % 'LR'[side > 0] )
		torch( side * 20.2, y - 1.4, 9.5, (0, -1) )
		for x, w, long in ((31.0, 3.0, 9.0), (24.5, 2.4, 6.0)):      # A little of the jungle, over its edge.
			kit.card( MOSSVINE if w > 2.5 else VINES, ((side * x - w, y - 2.45, high + 3.4 - long), (side * x + w, y - 2.45, high + 3.4 - long), (side * x + w, y - 2.4, high + 3.4), (side * x - w, y - 2.4, high + 3.4)), normal = (0, -0.7, 0.7) )
	piece( 'gate', 0, front + 2, 0, 0, 'when eyeL when eyeR after 0.8 move 0 0 -17.6 2.5' )
	shot( 'eyeL+eyeR', (9, front - 26, 9), (0, front, 9), 2.8, 'after 0.4 to', numbers( (5, front - 22, 8) ) )

	# The hall inside : a door, and two fires that were let go out. They're webbed over, and burn again
	# if he holds his torch to them.
	low, far, top = front + 4, GATE - 2, 25.0
	bands = ((0, 2.4, ASHLAR, 9), (22, 25, TRIM, 8))
	with kit.turned( 0, front, 0, 0 ): kit.tunnel( (-9, 0, 0), (9, 4, 17), floor = FLOOR, wall = BLOCK, ceiling = BLOCK2 )
	kit.room( (-28, low, 0), (28, far, top), FLOOR, BLOCK, BLOCK2, { 's' : [(-9, 9, 0, 17)], 'n' : [(-9, 9, 0, 17)] }, bands )
	kit.frame_door( -9, 9, 0, 17, far, ASHLAR )
	for side in (-1, 1):
		name = 'fire' + 'LR'[side > 0]
		for y in (low + 9, far - 10): kit.column( side * 12.5, y, 0, top, 1.9, GLYPH, BLOCK2, band = GOLDTRIM )
		kit.box( BLOCK2, (side * 23 - 5, low + 1, 0), (side * 23 + 5, low + 12, 4.4), top = FLOOR, scale = 11, camera = True )
		kit.box( BLOCK3, (side * 23 - 5, low + 12, 0), (side * 23 + 5, low + 24, 9.0), top = FLOOR, scale = 11, camera = True )
		kit.quad( MURAL if side < 0 else MURAL2, *(((-27.6, low + 6, 12.5), (-27.6, low + 30, 12.5), (-27.6, low + 30, 21.5), (-27.6, low + 6, 21.5)) if side < 0 else ((27.6, low + 30, 12.5), (27.6, low + 6, 12.5), (27.6, low + 6, 21.5), (27.6, low + 30, 21.5))), coords = (0, 0, 2, 1), solid = False )
		bowl( side * 24, low + 19, 9.0, burns = False )
		kit.solid_box( (side * 24 - 2.6, low + 16.4, 9.0), (side * 24 + 2.6, low + 21.6, top), HARRY_ONLY )      # (No rim for him to hang on.)
		piece( 'cocoon', side * 24, low + 19, 9.0, 0, 'by torch gives %s until %s after 0.9 aside' % (name, name) )
		piece( 'cocoon_burning', side * 24, low + 19, 9.0, 0, 'from %s until %s after 1.5 aside' % (name, name) )
		for i, h in enumerate( (11.0, 15.0) ): effect( WEBFIRES[i], side * 24, low + 19, h, 'when %s for 1.2' % name )
		piece( 'bigfire', side * 24, low + 19, 9.0 + 4.6, 0, 'when %s aside' % name )
		torch( side * 28, far - 6, 10, (-side, 0) )
	torch( -15, far, 12, (0, -1), 0.8 )
	torch( 15, far, 12, (0, -1), 0.8 )
	piece( 'gate', 0, far + 2, 0, 0, 'when fireL when fireR after 1.8 move 0 0 -17.6 2.5' )
	shot( 'fireL+fireR', (6, low + 5, 12), (0, far, 8), 2.8, 'after 1.4 to', numbers( (3, low + 9, 10) ) )

	# Down to the well, and coconuts come down, so thick that nobody gets through without his shield.
	y0 = far
	kit.tunnel( (-9, y0, 0), (9, y0 + 6, 17), floor = FLOOR, wall = BLOCK, ceiling = BLOCK2 )
	kit.stairs( -9, 9, y0 + 6, -74, 0, UPPER, STEPS, 25 )
	kit.tunnel( (-9, y0 + 6, 0), (9, -74, 17), drop = -UPPER, wall = BLOCK, ceiling = BLOCK2, bands = ((0, 13, BLOCK), (13, 17, ASHLAR)) )
	kit.tunnel( (-9, -74, UPPER), (9, -70, UPPER + 17), floor = FLOOR, wall = BLOCK, ceiling = BLOCK2 )
	kit.wall( (DOOR, -70), (-DOOR, -70), UPPER, UPPER + 20, BLOCK3, [(DOOR - 9, DOOR + 9, UPPER, UPPER + 17)] )
	def stairs_z( y ): return -30 * (y - y0 - 6) / (-74 - y0 - 6)
	for y in (-119, -80):
		for side in (-1, 1): torch( side * 9, y, stairs_z( y ) + 9.5, (-side, 0), 0.8, 48 )
	for i, y in enumerate( [-114 + 4.5 * k for k in range( 9 )] ):
		z = stairs_z( y )
		for j, x in enumerate( (-5.4, 0, 5.4) ):
			kit.quad( WHITE, (x - 2.0, y + 1.6, z + 16.7 - 0.95), (x + 2.0, y + 1.6, z + 16.7 - 0.95), (x + 2.0, y - 1.6, z + 16.7 + 0.95), (x - 2.0, y - 1.6, z + 16.7 + 0.95), glow = (0.012, 0.01, 0.01), solid = False, stops = 0 )   # Where it comes out.
			thrower( 'coconut', x, y, z + 16.2, (0, 0, -1), 0.9, (i * 0.41 + j * 0.34) % 1 )
	kit.lamp( (0, -98, stairs_z( -98 ) + 9), (1.6, 0.9, 0.35), 1.0, 45 )


# --------------------------------------------------------------------------------
# The summit.
# --------------------------------------------------------------------------------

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
			near, far, slope = WELL + 0.3, WELL + 3.0, math.tan( math.radians( 3.75 ) )      # (As wide as its neighbours leave it.)
			p, q, high = near * slope, far * slope, z + 2.6
			kit.quad( BLOCK_OUT2, (-p, near, z), (p, near, z), (p, near, high), (-p, near, high), scale = 9, solid = False )
			kit.quad( BLOCK_OUT2, (q, far, z), (-q, far, z), (-q, far, high), (q, far, high), scale = 9, solid = False )
			kit.quad( BLOCK_OUT2, (-p, near, high), (p, near, high), (q, far, high), (-q, far, high), scale = 9, solid = False )
			kit.quad( BLOCK_OUT2, (p, near, z), (q, far, z), (q, far, high), (p, near, high), scale = 9, solid = False )
			kit.quad( BLOCK_OUT2, (-q, far, z), (-p, near, z), (-p, near, high), (-q, far, high), scale = 9, solid = False )
			kit.solid_box( (-4.2, near, z), (4.2, far, high) )
	for degrees in (0, 90, 180, 270):
		with kit.turned( 0, 0, 0, degrees ):
			half = 86
			kit.box( BLOCK_OUT2, (-half, -half, z), (-18, -half + 3, z + 3.4), scale = 10 )
			kit.box( BLOCK_OUT2, (18, -half, z), (half - 3, -half + 3, z + 3.4), scale = 10 )       # (The corner is the next side's.)
			if degrees: kit.box( BLOCK_OUT2, (-18, -half, z), (18, -half + 3, z + 3.4), scale = 10 )
			kit.solid_box( (-half, -half - 1, z), (half, -half + 0.5, z + 40) )
			kit.column( -77, -77, z, z + 24, 3.4, GLYPH, BLOCK_OUT2, band = GOLDTRIM )
			brazier( -66, -78, z, 1.2 )
	# The altar, where the sun comes up.
	with kit.turned( 0, 0, 0, EAST - 90 ):
		kit.box( BLOCK_OUT2, (-15, 66.5, z), (15, 83, z + 1.6), top = FLOOR2, scale = 11 )
		kit.box( BLOCK_OUT2, (-10.1, 69, z + 1.6), (10.1, 82.5, z + 3.2), top = SUNBLOCK, scale = 11 )
		for x in (-12.5, 12.5):
			for y in (68.7, 80.7): kit.column( x, y, z + 1.6, z + 21, 1.7, GOLDWALL2, GOLDTRIM, sides = 8 )
		kit.box( GOLDWALL, (-15.5, 66.2, z + 21), (15.5, 83.4, z + 24), faces = 'tbnsew', scale = 10 )
		kit.box( GOLDTRIM, (-12.5, 69, z + 24), (12.5, 80.6, z + 26), faces = 'tnsew', scale = 7 )
		# The sun he brought comes home, on a pillar.
		stand( 0, 80.6, z + 3.2, z + 8.4, 1.8 )
		piece( 'sun', 0, 80.6, z + 10.0, 0, 'when home spin 12 aside' )
		kit.lamp( (0, 76, z + 12), (1.4, 1.05, 0.5), 0.8, 26 )
		# Before it a place for each of the five idols : empty, if he didn't find it.
		for i in range( 5 ):
			x, y = (i - 2) * 3.5, 77.8 - 0.35 * (i - 2) ** 2
			stand( x, y, z + 3.2, z + 5.6 )
			piece( 'idol_home', x, y, z + 5.55, 0, 'when idol%d aside' % (i + 1) )
			kit.lamp( (x, y - 3, z + 9), (0.7, 0.5, 0.2), 0.6, 14, harry = False )
	zone( 'home', (56, -32, z - 1), (88, 32, z + 20) )
	sun_ring( 77, z )
	for i in range( 40 ):
		a = chance.uniform( 0, 360 )
		x, y, _ = round_well( chance.uniform( 67, 82 ), a )
		if abs( y ) < 24 and x > 0: continue
		bush( x, y, z, chance.uniform( 2, 4.5 ) )


# --------------------------------------------------------------------------------
# The jungle all round.
# --------------------------------------------------------------------------------

def jungle_all_round():
	"""The canopy, as far as the mist : only seen, from the ravine and the summit. It comes down to the
	pyramid's foot : from the top one looks right down there."""
	kit.cell = 40.0
	foot = -GATE + 1.0
	def is_bare( x, y ):
		if abs( x ) < foot - 11 and abs( y ) < foot - 11: return True      # The pyramid.
		if -190 < y < -foot + 11 and abs( x ) < 160: return True            # The plaza, and the trees beside it.
		if -345 < y < -190 and abs( x ) < 250: return True                  # The ravine.
		return y < -300 and abs( x ) < 77                                   # The canyon.
	step, reach = 23.0, 640
	count = int( reach * 2 / step )
	def high( x, y ):
		far = max( abs( x ), abs( y ) )
		canopy = 26 + 13 * rough( x / 60, y / 60, seed = 40 ) + 7 * noise( x / 19, y / 19, seed = 44 ) + 60 * smooth( 380, 640, far ) * (0.6 + 0.6 * noise( x / 150, y / 150, seed = 46 ))
		# (Low beside the plaza as well.)
		beside = math.hypot( max( 0.0, abs( x ) - 160 ), max( 0.0, y + foot - 11, -190 - y ) )
		return -0.8 + (canopy + 0.8) * smooth( foot + 4, foot + 70, far ) * smooth( 5, 60, beside )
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
			if is_bare( x, y ): continue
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
		kit.quad( GRASSGROUND, (*p[:2], -2), (*q[:2], -2), q, p, scale = 30, solid = False, tint = (0.4, 0.55, 0.4) )
	for i in range( 260 ):
		a, r = chance.uniform( 0, 2 * math.pi ), chance.uniform( 145, 270 ) if i < 130 else chance.uniform( 270, 420 )
		x, y = r * math.cos( a ), r * math.sin( a )
		if is_bare( x, y ) or max( abs( x ), abs( y ) ) < foot + 14: continue
		kit.tree( x, y, high( x, y ) - 14, chance.uniform( 14, 28 ), 2, BARK, chance.choice( (TREELEAVES, TREELEAVES2) ), chance, crown = chance.uniform( 24, 38 ), count = 6, solid = False )
	# What grows at the pyramid's foot.
	for i in range( 150 ):
		side, along, out = chance.randrange( 3 ), chance.uniform( -foot, foot ), foot + chance.uniform( 1, 14 )
		x, y = ((out, along), (along, out), (-out, along))[side]
		bush( x, y, high( x, y ) - 0.5, chance.uniform( 7, 13 ) )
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
