"""The sky of The Drowned Sun : night in the west, dawn in the east. It's of several models, each round the
camera (LevelFile.h : dome) : what stays, the light of the brightest stars that comes and goes, a star that
falls now and then, and two layers of cloud that drift. All in degrees : across, 0 is where the sun comes up (+X),
and up, 0 is the horizon.
"""
from temple import *


DAWN = (math.cos( math.radians( 6 ) ), 0.0, math.sin( math.radians( 6 ) ))

LIGHT                = 0x17E7BC13      # What shines : its corners fade. (Not every shader does that in a sky : particle_dot_flare and white_light are solid there.)
MIST, PUFFS, STREAKS = 0x898D532A, 0x18F4C01A, 0x4F2B506E

TWINKLES = 5

# How far off each is. One sees no difference, as the camera is always in the middle, but they're drawn so small that things
# less than some 8 apart would show through each other.
FAR, MILKY, STARS, TWINKLING, HALOS, DISCS, RANGES, HIGH_CLOUDS, LOW_CLOUDS = 400, 375, 355, 340, 325, 310, (295, 280), 262, 245

random_sky = random.Random( 5 )      # (Its own : the level's is for what's on the ground.)


def at( across, up, r = 400.0 ):
	a, b = math.radians( across ), math.radians( up )
	return (r * math.cos( b ) * math.cos( a ), r * math.cos( b ) * math.sin( a ), r * math.sin( b ))


def eastern( across ): return math.cos( math.radians( across ) ) * 0.5 + 0.5       # 1 : where the sun is, 0 : opposite.


def mix( a, b, t ): return [p + (q - p) * t for p, q in zip( a, b )]


def sky_color( to ):
	if to[2] < -0.12: return (0.02, 0.03, 0.045)            # Under the ground : what shows where two walls meet.
	up, east = max( 0.0, to[2] ), sum( a * b for a, b in zip( to, DAWN ) )
	flat  = to[0] / (math.hypot( to[0], to[1] ) + 1e-6) * 0.5 + 0.5       # 1 : east.
	night, dusk = (0.035, 0.055, 0.15), (0.12, 0.16, 0.33)
	low   = mix( (0.08, 0.11, 0.22), (0.72, 0.36, 0.18), flat )
	color = mix( low, mix( night, dusk, flat ), up ** 0.55 )
	rose  = max( 0.0, 1 - abs( up - 0.16 ) / 0.22 ) * flat ** 2
	glow  = max( 0.0, east ) ** 24
	disc  = max( 0.0, east ) ** 300
	return [min( 1.0, c + rose * r + glow * g + disc * d ) for c, r, g, d in zip( color, (0.20, 0.07, 0.09), (0.30, 0.20, 0.08), (0.30, 0.26, 0.14) )]


def sheet( shader, acrosses, ups, color, r = FAR, coords = None, alpha = None, through = True ):
	"""A piece of the sky, seen from inside : color, coords and alpha (0 to 1) of a place (across, up)."""
	places = [(a, b) for b in ups for a in acrosses]
	wide   = len( acrosses )
	faces  = [t for j in range( len( ups ) - 1 ) for i in range( wide - 1 ) for k in (j * wide + i,) for t in ((k + 1, k, k + wide), (k + 1, k + wide, k + wide + 1))]
	kit.add( shader, [at( a, b, r ) for a, b in places], [coords( a, b ) if coords else (0, 0) for a, b in places], faces, normals = [(0, 0, 1)] * len( places ), solid = False, stops = 0, through = through,
		alpha = [128 * min( 1.0, max( 0.0, alpha( a, b ) ) ) for a, b in places] if alpha else 128 )
	kit.batches[-1].colors = [color( a, b ) for a, b in places]


def light( across, up, size, color, strength, r, sides = 6, rings = ((0.0, 1.0), (1.0, 0.0)), rim = None ):
	"""A soft round light, that many degrees from its middle to its side. rings : how far out, and how bright there. rim : its color
	at its side, the sky's (what's hardly seen isn't drawn at all, and a big one had an edge)."""
	c = max( 0.05, math.cos( math.radians( up ) ) )
	points, seen = [at( across, up, r )], [strength * rings[0][1]]
	for far, bright in rings[1:]:
		for i in range( sides ):
			a = 2 * math.pi * i / sides
			points.append( at( across - size * far * math.cos( a ) / c, up + size * far * math.sin( a ), r ) )
			seen.append( strength * bright )
	around = [(i, (i + 1) % sides) for i in range( sides )]
	faces  = [(0, 1 + i, 1 + k) for i, k in around]
	for j in range( len( rings ) - 2 ):
		a, b   = 1 + j * sides, 1 + (j + 1) * sides
		faces += [t for i, k in around for t in ((a + i, b + i, b + k), (a + i, b + k, a + k))]
	shine( points, color, seen, faces )
	if rim: kit.batches[-1].colors = [[0.5 * v for v in mix( color, rim, far ** 0.7 )] for far in [0] + [far for far, _ in rings[1:] for i in range( sides )]]


def shine( points, color, seen, faces, both = False ):
	"""One color, and how much of it is seen at each corner (0 to 1)."""
	kit.add( LIGHT, points, [(0.5, 0.5)] * len( points ), faces, normals = [(0, 0, 1)] * len( points ), solid = False, stops = 0, through = True, both = both, alpha = [128 * min( 1.0, s ) for s in seen] )
	kit.batches[-1].colors = [[0.5 * v for v in color]] * len( points )      # (Half : as it is.)


def rays( across, up, long, color, strength, r, turn = 0.0 ):
	"""The four thin points of a bright star."""
	c, wide = max( 0.05, math.cos( math.radians( up ) ) ), 0.045
	points, seen, faces = [], [], []
	for i in range( 4 ):
		a = math.radians( turn + 90 * i )
		for far, side, bright in ((0, -wide, 1), (0, wide, 1), (long * (1.0 if i % 2 else 0.75), 0, 0)):
			points.append( at( across + (far * math.cos( a ) - side * math.sin( a )) / c, up + far * math.sin( a ) + side * math.cos( a ), r ) )
			seen.append( strength * bright )
		faces.append( (3 * i, 3 * i + 1, 3 * i + 2) )
	shine( points, color, seen, faces )


def soft( rings ):
	"""A glow, brightest in its middle."""
	return tuple( (k / rings, (math.exp( -(k / rings * 2.1) ** 2 ) - 0.0122) / 0.9878) for k in range( rings + 1 ) )


# ---- The stars

# Some that are really there : how far across and up from the middle of their constellation, and how bright (as
# astronomers have it : less is brighter). The hunter with his belt and Sirius at his heel, and the Southern Cross
# with its two pointers, as they stand over Peru.
WARM, COLD = (1.0, 0.72, 0.5), (0.72, 0.84, 1.0)
HUNTER = ((4.8, 8.6, 0.5, WARM), (-5.4, -7.0, 0.1, COLD), (-2.7, 7.5, 1.6, COLD), (2.9, -8.5, 2.0, COLD), (1.2, -0.7, 1.7, COLD), (0.05, 0.0, 1.7, COLD), (-1.0, 0.9, 2.2, COLD), (-0.2, -4.2, 2.8, COLD), (17.3, -15.5, -1.4, (0.9, 0.95, 1.0)))
CROSS  = ((-1.7, -3.1, 0.8, COLD), (1.0, 0.3, 1.2, COLD), (-1.1, 2.9, 1.6, WARM), (-3.1, 1.3, 2.8, COLD), (-2.3, -0.4, 3.6, WARM), (15.0, -0.8, -0.2, (1.0, 0.95, 0.85)), (10.5, -0.4, 0.6, COLD))

# The Milky Way goes through these two places, right round the sky.
RIVER_FROM, RIVER_BY = at( 100, 42, 1.0 ), at( 172, 66, 1.0 )
RIVER_POLE = np.cross( RIVER_FROM, RIVER_BY )
RIVER_POLE = RIVER_POLE / np.linalg.norm( RIVER_POLE )


def from_river( across, up ):
	"""How far it is from the Milky Way's middle."""
	return math.degrees( math.asin( max( -1.0, min( 1.0, float( RIVER_POLE @ at( across, up, 1.0 ) ) ) ) ) )


def is_dark( across, up ):
	"""How well stars are seen there : not in the dawn, nor in the mist over the ground."""
	return smooth( 0.97, 0.45, eastern( across ) - 0.22 * smooth( 25, 80, up ) ) * smooth( 3, 20, up )


def star_places():
	"""All of them : across, up, how bright (0 to 1), color."""
	stars = []
	for places, across, up in ((HUNTER, 146, 37), (CROSS, 243, 27)):
		stars += [(across + x / math.cos( math.radians( up + y ) ), up + y, min( 1.0, 0.95 - 0.17 * bright ), color) for x, y, bright, color in places]
	while len( stars ) < 1900:
		a, b   = random_sky.uniform( -180, 180 ), math.degrees( math.asin( random_sky.uniform( 0.05, 1 ) ) )
		bright = 0.05 + 0.8 * random_sky.random() ** 7
		if random_sky.random() > 0.45 + 0.55 * math.exp( -(from_river( a, b ) / 11) ** 2 ): continue
		if bright > 0.4 and any( abs( b - up ) < 12 and abs( a - across ) < 16 for across, up in ((146, 37), (243 - 360, 27)) ): continue       # (Nothing that spoils those two.)
		tint = random_sky.random()
		stars.append( (a, b, bright, mix( COLD, (1, 1, 1), tint * 2 ) if tint < 0.5 else mix( (1, 1, 1), WARM, tint * 2 - 1 )) )
	return stars


def star( across, up, bright, color, twinkle = False ):
	"""How bright it is one sees by its size, as well as by its light."""
	seen = is_dark( across, up )
	if seen < 0.05: return
	size = 0.11 + 0.26 * bright ** 1.3
	if twinkle:
		light( across, up, size * 1.5, color, 0.5 * seen, TWINKLING )
		if bright > 0.6: rays( across, up, 3.2 * bright ** 2, color, 0.4 * seen, TWINKLING, 45 )
		return
	if bright < 0.35:      # (Most of them : a point of light.)
		light( across, up, size, color, seen * (0.35 + 1.8 * bright), STARS, 4 if bright < 0.12 else 6 )
		return
	light( across, up, size, mix( color, (1, 1, 1), 0.5 ), seen, STARS, 8, ((0, 1.0), (0.45, 0.8), (1, 0.0)) )
	if bright > 0.55:      # Its glow, and its points.
		light( across, up, size * 5.0, color, 0.30 * seen * bright, HALOS, 10, soft( 3 ) )
		rays( across, up, 2.6 * bright ** 2, color, 0.7 * seen, HALOS )


def night():
	# The Milky Way : mist, denser here and there, with a dark rift along it.
	along = np.cross( RIVER_POLE, RIVER_FROM )
	points, places, colors, alphas, wide = [], [], [], [], 11
	for i in range( 61 ):
		t = math.radians( -60 + 4 * i )
		for j in range( wide ):
			off    = -17 + 34 * j / (wide - 1)
			p      = (np.array( RIVER_FROM ) * math.cos( t ) + along * math.sin( t )) * math.cos( math.radians( off ) ) + RIVER_POLE * math.sin( math.radians( off ) )
			across, up = math.degrees( math.atan2( p[1], p[0] ) ), math.degrees( math.asin( p[2] ) )
			points.append( p * MILKY )
			places.append( (i * 4 / 31 + 0.12 * noise( i / 5.0, off / 9.0, seed = 84 ), 0.47 + off / 27 + 0.16 * noise( i / 4.0, off / 8.0, seed = 85 )) )
			rift   = 0.55 * math.exp( -((off - 2.5 * noise( i / 4.0, 1.0, seed = 81 )) / 2.6) ** 2 ) * smooth( -0.4, 0.4, noise( i / 6.0, 5.0, seed = 82 ) )
			alphas.append( 128 * 0.50 * math.exp( -(off / 8.0) ** 2 ) * (0.75 + 0.4 * noise( i / 3.0, off / 7.0, seed = 83 )) * (1 - rift) * is_dark( across, up ) * (abs( off ) < 16.9) )
			colors.append( mix( (0.20, 0.25, 0.42), (0.36, 0.31, 0.36), math.exp( -(off / 5.0) ** 2 ) ) )
	faces = [t for i in range( 60 ) for j in range( wide - 1 ) for k in (i * wide + j,) for t in ((k, k + 1, k + wide + 1), (k, k + wide + 1, k + wide))]
	kit.add( MIST, points, places, faces, normals = [(0, 0, 1)] * len( points ), solid = False, stops = 0, through = True, both = True, alpha = np.maximum( 0, alphas ) )
	kit.batches[-1].colors = colors


# ---- The moon, the sun, and the mountains far away

def moon( a, b, size ):
	light( a, b, size * 4.2, (0.66, 0.74, 1.0), 0.42, HALOS, 32, soft( 6 ), rim = sky_color( at( a, b, 1.0 ) ) )
	# (Its picture is a square piece of the moon's ground.)
	p, places, colors = [at( a, b, DISCS )], [(0.5, 0.5)], [(0.62, 0.62, 0.60)]
	for r, bright in ((0.8, 0.6), (0.95, 0.5), (1.0, 0.3)):
		for i in range( 28 ):
			c, s = r * math.cos( 2 * math.pi * i / 28 ), r * math.sin( 2 * math.pi * i / 28 )
			p.append( at( a - size * c / math.cos( math.radians( b ) ), b + size * s, DISCS ) )
			places.append( (0.5 + 0.48 * c, 0.5 - 0.48 * s) )
			colors.append( (bright, bright, bright * 0.97) )
	around = [(i, (i + 1) % 28) for i in range( 28 )]
	faces  = [(0, 1 + i, 1 + k) for i, k in around]
	for j in (1, 29): faces += [t for i, k in around for t in ((j + i, j + 28 + i, j + 28 + k), (j + i, j + 28 + k, j + k))]
	kit.add( MOON, p, places, faces, solid = False, through = True, both = True, stops = 0 )
	kit.batches[-1].colors = colors


def sun():
	light( 0, 6, 21.0, (1.0, 0.72, 0.36), 0.50, HALOS, 32, soft( 6 ) )
	light( 0, 6, 7.5, (1.0, 0.90, 0.60), 0.85, HALOS - 8, 32, soft( 5 ) )
	light( 0, 6, 2.5, (1.0, 0.99, 0.90), 1.0, DISCS, 32, ((0, 1.0), (0.8, 0.95), (0.92, 0.6), (1.0, 0.0)) )


def mountains():
	"""Two ranges, blue with distance, and snow on the far one, pink in the dawn."""
	def ridge( a, wild, seed ):
		c, s = math.cos( math.radians( a ) ) * wild, math.sin( math.radians( a ) ) * wild
		return sum( (1 - 2 * abs( noise( c * f, s * f, seed = seed + k ) )) / f ** 0.9 for k, f in enumerate( (1, 2.1, 4.3, 8.9) ) ) / 2.0
	for r, high, more, wild, seed, near in ((RANGES[0], 4.6, 4.4, 5.0, 91, 0.45), (RANGES[1], 3.4, 2.6, 7.0, 96, 0.72)):
		rows = []
		for i in range( 289 ):
			a    = -180 + 1.25 * (i % 288)
			top  = max( 1.0, high + more * ridge( a, wild, seed ) )
			haze = sky_color( at( a, 3, 1.0 ) )
			rock = mix( haze, mix( (0.028, 0.042, 0.095), (0.22, 0.13, 0.16), eastern( a ) ), near )
			snow = smooth( high + 0.10 * more, high + 0.75 * more, top ) * (0.45 if near < 0.6 else 0.0)
			lit  = mix( rock, mix( (0.20, 0.24, 0.38), (0.66, 0.44, 0.40), smooth( 0.2, 0.8, eastern( a ) ) ), snow )
			rows.append( [(a, -9.0, haze), (a, 0.5, mix( rock, haze, 0.55 )), (a, 0.5 + (top - 0.5) * 0.62, rock), (a, top, lit)] )
		points = [at( a, b, r ) for row in rows for a, b, _ in row]
		faces  = [t for i in range( 288 ) for j in range( 3 ) for k in (i * 4 + j,) for t in ((k + 4, k, k + 1), (k + 4, k + 1, k + 5))]
		kit.add( WHITE, points, [(0, 0)] * len( points ), faces, normals = [(0, 0, 1)] * len( points ), solid = False, stops = 0 )
		kit.batches[-1].colors = [color for row in rows for _, _, color in row]


# ---- The clouds

def clouds():
	"""Low ones that the dawn lights from under, and thin streaks high up."""
	round_it = [-180 + 7.5 * i for i in range( 49 )]
	def low_color( a, b ): return mix( mix( (0.11, 0.12, 0.23), (0.30, 0.20, 0.30), smooth( 0.1, 0.6, eastern( a ) ) ), (0.95, 0.56, 0.36), smooth( 0.45, 1.0, eastern( a ) ) * smooth( 34, 8, b ) )
	def patches( a, b, seed ): return smooth( -0.35, 0.45, noise( 2.6 * math.cos( math.radians( a ) ), 2.6 * math.sin( math.radians( a ) ), b / 14, seed = seed ) )
	with kit.model( [] ) as number:
		sheet( STREAKS, round_it, (16, 21, 27, 34, 42, 51, 61, 72), lambda a, b: mix( (0.17, 0.19, 0.34), (0.85, 0.48, 0.42), smooth( 0.3, 1.0, eastern( a ) ) ), HIGH_CLOUDS,
			lambda a, b: (a / 45, b / 26), lambda a, b: 1.0 * patches( a, b, 86 ) * smooth( 15, 27, b ) * smooth( 72, 48, b ) )
	own( 'sky_streaks', number )
	with kit.model( [] ) as number:
		sheet( PUFFS, round_it, (5, 8, 11.5, 15, 19, 24, 30), low_color, LOW_CLOUDS,
			lambda a, b: (a / 36, b / 22), lambda a, b: 0.80 * patches( a, b, 88 ) * smooth( 5, 11, b ) * smooth( 30, 17, b ) )
	own( 'sky_clouds', number )


def falling_star():
	"""Its head is at 0, 0, and its tail goes along +Y : the mod turns it to where it falls."""
	with kit.model( [] ) as number:
		steps, points, seen = 8, [], []
		for i in range( steps + 1 ):
			t = i / steps
			for side in (-1, 0, 1):
				points.append( at( 11.0 * t, side * 0.24 * (1 - t) ** 0.8, STARS ) )
				seen.append( 0.9 * (1 - t) ** 1.6 * (side == 0) )
		shine( points, (0.85, 0.93, 1.0), seen, [t for i in range( steps ) for j in (0, 1) for k in (3 * i + j,) for t in ((k, k + 1, k + 4), (k, k + 4, k + 3))], both = True )
		light( 0, 0, 0.42, (1, 1, 1), 1.0, TWINKLING, 10 )
		light( 0, 0, 1.8, (0.7, 0.85, 1.0), 0.25, HALOS, 16, soft( 4 ) )
	own( 'sky_falling', number )


def dome():
	stars = star_places()
	with kit.model( [] ) as number:
		sheet( WHITE, [-180 + 5 * i for i in range( 73 )], (-90, -30, -8, -3, 0, 2, 4, 6, 8, 10, 13, 16, 20, 25, 31, 38, 47, 58, 72, 90), lambda a, b: sky_color( at( a, b, 1.0 ) ), through = False )
		night()
		for one in stars: star( *one )
		moon( 205, 34, 6.5 )
		sun()
		mountains()
	own( 'sky', number )
	lines.append( 'dome    sky' )
	# What the brightest of them have more than the others comes and goes : each has it from two of these.
	bright = sorted( stars, key = lambda one: -one[2] )[:150]
	for k in range( TWINKLES ):
		with kit.model( [] ) as number:
			for i, one in enumerate( bright ):
				if k in (i % TWINKLES, (i + 1 + i // TWINKLES % (TWINKLES - 1)) % TWINKLES): star( *one, twinkle = True )
		own( 'sky_twinkle%d' % k, number )
		lines.append( 'dome    sky_twinkle%d twinkles' % k )
	falling_star()
	lines.append( 'dome    sky_falling falls 24 95 265' )
	clouds()
	lines.append( 'dome    sky_streaks sways 9 900' )
	lines.append( 'dome    sky_clouds sways -8 520' )
