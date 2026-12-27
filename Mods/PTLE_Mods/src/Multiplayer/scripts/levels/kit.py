"""Builds a custom level's place from walls, floors, columns, cliffs and plants, and lights it.

	kit = Kit( Place( ambient ) )
	kit.room( (-20, 0, 0), (20, 40, 24), floor = M.FLOOR, wall = M.WALL, ceiling = M.ROOF, openings = { 'n' : [(-6, 6, 0, 14)] } )
	kit.torch( (18, 10, 9), (-1, 0) )
	kit.finish()                     # works out the light (bake.cpp) and writes it all into the place

Sizes are the game's units (Harry is 5.5 tall), Z is up. Everything drawn is cut into pieces of
about `cell` units, as the light is worked out at their corners. What's solid isn't : it stays simple.
A quad's corners go counterclockwise as seen from the front : bottom left, bottom right, top right,
top left.
"""
import math
import os
import struct
import subprocess
import tempfile

import numpy as np

HERE   = os.path.dirname( os.path.abspath( __file__ ) )
VCVARS = r'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat'

# Shaders that aren't drawn, for what's only there to be solid. (A model's shape is drawn otherwise.)
COLLISION   = 0xCD80ADF8   # For Harry, and what he throws (0x1F0F3D51 lets a sling's rock through). The camera goes through it.
CLIMBING    = 0x7E7B8110   # What pickaxes hold on to. (The ice and crystals one sees don't stop him by themselves.)
HARRY_ONLY  = 0xB21EBD02   # Stops him, and nothing else : not the camera, nor what he throws.
GROUND_CELL = 160.0   # Parts of the ground are this wide at most : each is left out when it isn't in view.

# Shaders with a reflection on them (PlaceBuild.cpp gives them normals). The idols' gold is the first.
SHINY = {0x1B2C423C, 0x88EA4E84, 0x723ED044, 0x2798368D, 0x3D4DA720, 0x9CA330A2}


def noise( x, y, z = 0.0, seed = 0 ):
	"""Smooth, about -1 to 1, one bump per unit."""
	def at( i, j, k ):
		n = (i * 374761393 + j * 668265263 + k * 1274126177 + seed * 982451653) & 0xFFFFFFFF
		n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
		return ((n ^ (n >> 16)) & 0xFFFF) / 32767.5 - 1.0
	i, j, k = math.floor( x ), math.floor( y ), math.floor( z )
	f = [v * v * (3 - 2 * v) for v in (x - i, y - j, z - k)]
	total = 0.0
	for a in (0, 1):
		for b in (0, 1):
			for c in (0, 1):
				weight = (f[0] if a else 1 - f[0]) * (f[1] if b else 1 - f[1]) * (f[2] if c else 1 - f[2])
				if weight: total += weight * at( i + a, j + b, k + c )
	return total


def rough( x, y, z = 0.0, seed = 0 ):
	return (noise( x, y, z, seed ) + 0.5 * noise( x * 2.1, y * 2.1, z * 2.1, seed + 1 ) + 0.25 * noise( x * 4.3, y * 4.3, z * 4.3, seed + 2 )) / 1.4


def smooth( a, b, x ):
	t = min( 1.0, max( 0.0, (x - a) / (b - a) ) )
	return t * t * (3 - 2 * t)


class Batch:
	"""Some triangles of one shader : corners, normals, texture places, and where their light is taken."""


class Kit:
	def __init__( self, place, albedo = None ):
		self.place   = place
		self.shape   = place      # What's being made : the ground, or a model (see model()).
		self.at      = None       # Where a model stands, for its light : its places on the ground.
		self.batches = []
		self.lamps   = []
		self.suns    = []
		self.sky     = [(0.2, 0.25, 0.4), (0.2, 0.2, 0.3), (0, 0, 0), (1, 0, 0)]
		self.albedo  = albedo or {}
		self.frame   = np.eye( 4 )
		self.cell    = 7.0
		self.floor   = (0.06, 0.06, 0.08)   # The least light anything gets.
		self.expose  = 1.0
		self.last    = ()                   # Shaders that are drawn after all others.
		self.tones   = {}                   # What a shader's light is multiplied by, so that different stones look like one.
		self.carved  = {}                   # Shaders whose picture is a carving : how much wider than high it is. Shown whole.
		self.plain   = {}                   # The part of a carving's picture without any : (from, to), upwards. For its tops.
		self.grows   = {}                   # Leaves whose foot is at the top of their picture ('down'), or at its left ('along').
		self.hangs   = {}                   # Shaders of what hangs down, by how their picture has it : 'up' (it grows there), 'along' (it lies).
		self.course  = None                 # What a wall has where one stone ends and another begins : a course of this one stands out there.

	# ---- Where things go

	def turned( self, x, y, z, degrees ):
		"""with kit.turned(...) : what's made is moved there, and turned round Z."""
		return _Frame( self, x, y, z, degrees )

	def scaled( self, size ):
		"""with kit.scaled(...) : what's made is that much bigger or smaller, round 0, 0, 0."""
		return _Frame( self, 0, 0, 0, 0, size )

	def model( self, poses ):
		"""with kit.model( [(x, y, z, degrees)...] ) as number : what's made is a model of the place's own."""
		return _Model( self, poses )

	def world( self, points ):
		points = np.asarray( points, float )
		return points @ self.frame[:3, :3].T + self.frame[:3, 3]

	# ---- The base of everything

	def add( self, shader, points, coords, triangles, normals = None, lit = None, tint = (1, 1, 1), glow = None, stops = 1.0, through = False, solid = True, drawn = True, both = False, alpha = 128 ):
		"""lit : where each corner's light is taken (it's the corner itself if left out).
		glow : the color it has whatever the light is (and gives, if stops isn't 0)."""
		points    = self.world( points )
		triangles = np.asarray( triangles, int )
		if solid:
			self._stop( shader, [tuple( p ) for p in points], [tuple( t ) for t in triangles] )
		if not drawn: return
		if normals is None:
			normals = np.zeros_like( points )
			for a, b, c in triangles:
				n = np.cross( points[b] - points[a], points[c] - points[a] )
				for i in (a, b, c): normals[i] += n
		else: normals = np.asarray( normals, float ) @ self.frame[:3, :3].T
		lengths = np.linalg.norm( normals, axis = 1, keepdims = True )
		b = Batch()
		b.shape, b.poses, b.shader  = self.shape, self.at, shader
		b.points, b.coords          = points, np.asarray( coords, float )
		b.triangles, b.normals      = triangles, normals / np.maximum( lengths, 1e-9 )
		b.lit   = points if lit is None else self.world( lit )
		b.tint, b.glow, b.stops     = np.asarray( tint, float ) * self.tones.get( shader, 1.0 ), glow, stops
		b.through, b.both, b.alpha  = through, both, alpha
		b.colors = None           # Its corners' own (0 to 1), instead of the light's.
		self.batches.append( b )

	def _carving( self, shader, long, high, scale ):
		"""How many times a carving's picture goes along something, and up it : whole ones, as wide as they should be."""
		wide = self.carved[shader]
		up   = max( 1, round( high * wide / scale ) )
		each = high / up * wide
		return (max( 1, round( long / each ) ) if long > each * 0.6 else long / each), up

	def _stop( self, shader, points, triangles ):
		# (A model's solids are drawn : only the shaders one doesn't see will do.)
		self.shape.solid( shader if self.shape is self.place or shader == HARRY_ONLY else COLLISION, points, triangles )

	def solid( self, points, triangles, shader = None ):
		"""Something that isn't seen, but there."""
		self._stop( shader or COLLISION, [tuple( p ) for p in self.world( points )], triangles )

	def solid_quad( self, a, b, c, d, shader = None ):
		self.solid( [a, b, c, d], [(0, 1, 2), (0, 2, 3)], shader )

	def solid_box( self, low, high, shader = None ):
		(x0, y0, z0), (x1, y1, z1) = low, high
		p = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
		q = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
		self.solid( p, [t for a, b, c, d in q for t in ((a, b, c), (a, c, d))], shader )

	def quad( self, shader, a, b, c, d, scale = 12.0, coords = None, cell = None, solid = True, shift = 0.0, **more ):
		"""coords : None, the texture lies as on the world, scale units wide; or (u0, v0, u1, v1) of
		its picture over the whole quad, u0 and v0 at a : a picture's v goes up, not down, as on the game's own walls.
		(It was the other way round here until the coins were seen to be on their heads.)"""
		a, b, c, d = (np.asarray( p, float ) for p in (a, b, c, d))
		normal = np.cross( b - a, d - a )
		if np.linalg.norm( normal ) < 1e-6: normal = np.cross( c - b, d - c )
		normal /= np.linalg.norm( normal ) + 1e-12
		cell   = cell or self.cell
		wide   = max( np.linalg.norm( b - a ), np.linalg.norm( c - d ) )
		high   = max( np.linalg.norm( d - a ), np.linalg.norm( c - b ) )
		if shader in self.carved and not coords:
			if abs( normal[2] ) < 0.7:
				along, up = self._carving( shader, wide, high, scale )
				coords = (0, 0, along, up)
			elif shader in self.plain:
				low, far = self.plain[shader]
				coords = (0, low, wide / scale, far) if wide >= high else None
				if not coords:          # (Longer the other way : its picture is turned.)
					a, b, c, d = b, c, d, a
					wide, high = high, wide
					coords = (0, low, wide / scale, far)
		nu, nv = max( 1, int( math.ceil( wide / cell - 0.01 ) ) ), max( 1, int( math.ceil( high / cell - 0.01 ) ) )
		inset  = [min( 0.3, 0.4 / max( wide, 0.01 ) ), min( 0.3, 0.4 / max( high, 0.01 ) )]
		def point( u, v ): return (a * (1 - u) + b * u) * (1 - v) + (d * (1 - u) + c * u) * v
		points, lit, places = [], [], []
		across = b - a if np.linalg.norm( b - a ) > np.linalg.norm( c - d ) else c - d
		across = np.array( [across[0], across[1], 0.0] )
		across /= np.linalg.norm( across ) + 1e-12
		for j in range( nv + 1 ):
			for i in range( nu + 1 ):
				u, v = i / nu, j / nv
				p = point( u, v )
				points.append( p )
				lit.append( point( min( 1 - inset[0], max( inset[0], u ) ), min( 1 - inset[1], max( inset[1], v ) ) ) )
				if coords:                  places.append( (coords[0] + (coords[2] - coords[0]) * u, coords[1] + (coords[3] - coords[1]) * v) )
				elif abs( normal[2] ) > 0.7: places.append( (p[0] / scale, -p[1] / scale) )
				else:                       places.append( ((shift + p @ across) / scale, p[2] / scale) )
		places = np.array( places )
		places -= np.floor( places.min( 0 ) + 1e-6 )      # (The file holds no big ones.)
		triangles = []
		for j in range( nv ):
			for i in range( nu ):
				k = j * (nu + 1) + i
				triangles += [(k, k + 1, k + nu + 2), (k, k + nu + 2, k + nu + 1)]
		self.add( shader, points, places, triangles, normals = [normal] * len( points ), lit = lit, solid = False, **more )
		if solid: self._stop( shader, [tuple( p ) for p in self.world( [a, b, c, d] )], [(0, 1, 2), (0, 2, 3)] )

	def grid( self, shader, rows, scale = 14.0, flat = False, shift = (0, 0), coords = None, **more ):
		"""A bent surface : rows of points, each from left to right as seen from the front, the first at
		the bottom. Smooth. coords : where its picture is at each point, in units, if its middle row and column don't tell
		(one whose columns aren't all as long : the picture is smeared where the middle one stands still)."""
		rows   = np.asarray( rows, float )
		nv, nu = rows.shape[0], rows.shape[1]
		points = rows.reshape( -1, 3 )
		if coords is not None: places = np.asarray( coords, float ).reshape( -1, 2 ) / scale
		elif flat: places = np.stack( [points[:, 0] / scale, -points[:, 1] / scale], 1 )
		else:
			across = np.zeros( (nv, nu) )
			up     = np.zeros( (nv, nu) )
			middle = nv // 2
			steps  = np.linalg.norm( np.diff( rows[middle], axis = 0 ), axis = 1 )
			across[:] = np.concatenate( [[0], np.cumsum( steps )] )
			column = nu // 2
			steps  = np.linalg.norm( np.diff( rows[:, column], axis = 0 ), axis = 1 )
			up[:]  = np.concatenate( [[0], np.cumsum( steps )] )[:, None]
			places = np.stack( [across.reshape( -1 ) / scale + shift[0], up.reshape( -1 ) / scale + shift[1]], 1 )
		places -= np.floor( places.min( 0 ) )
		triangles = []
		for j in range( nv - 1 ):
			for i in range( nu - 1 ):
				k = j * nu + i
				triangles += [(k, k + 1, k + nu + 1), (k, k + nu + 1, k + nu)]
		self.add( shader, points, places, triangles, **more )

	def ribbon( self, shader, rows, scale = 12.0, both = False, **more ):
		"""Along something : its picture goes across it once, and on and on along it. Seen through."""
		rows   = np.asarray( rows, float )
		nv, nu = rows.shape[0], rows.shape[1]
		if nv < 2: return
		along  = np.concatenate( [[0], np.cumsum( np.linalg.norm( np.diff( rows[:, nu // 2], axis = 0 ), axis = 1 ) )] ) / scale
		places = [(along[j], i / (nu - 1)) for j in range( nv ) for i in range( nu )]
		triangles = []
		for j in range( nv - 1 ):
			for i in range( nu - 1 ):
				k = j * nu + i
				triangles += [(k, k + 1, k + nu + 1), (k, k + nu + 1, k + nu)]
		points = rows.reshape( -1, 3 )
		self.add( shader, points, places, triangles, lit = points + (0, 0, 0.5), through = True, both = both, solid = False, stops = 0, **more )

	# ---- Blocks

	def box( self, shader, low, high, top = None, sides = None, faces = 'tnsew', scale = 12.0, solid = True, fit = False, camera = False, **more ):
		"""faces : top, bottom, north (+Y), south, east (+X), west. fit : each side is the whole picture (or that part of it).
		camera : a big one, that the camera has to stay out of."""
		(x0, y0, z0), (x1, y1, z1) = low, high
		quads = {
			's' : ((x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)),
			'e' : ((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)),
			'n' : ((x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)),
			'w' : ((x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)),
			't' : ((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)),
			'b' : ((x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)) }
		for face in faces:
			picture = (top or shader) if face in 'tb' else (sides or shader)
			self.quad( picture, *quads[face], scale = scale, solid = False, coords = (fit if isinstance( fit, tuple ) else (0, 0, 1, 1)) if fit and face not in 'tb' else None, **more )
		if solid: self.solid_box( low, high, shader if camera else None )

	def moulding( self, a, b, caps = (True, True), mitre = 0.0, out = 0.42, high = 0.62 ):
		"""A course of stone that stands out of a wall, from a to b (their z : its middle), seen with a on the left :
		cut off slanting above and below. (It keeps no light off the wall : a band of carving between two was all black.) caps : its ends are seen. mitre : how much longer its front is than its back."""
		a, b   = np.asarray( a, float ), np.asarray( b, float )
		length = np.linalg.norm( b - a )
		if length < 0.1 or not self.course: return
		along  = (b - a) / length
		front  = np.array( (along[1], -along[0], 0.0) ) / math.hypot( along[0], along[1] )
		def end( p, sign ): return [p + front * o + along * sign * mitre * o + (0, 0, h) for o, h in ((0, -high), (out, -high * 0.55), (out, high * 0.55), (0, high))]
		left, right = end( a, -1 ), end( b, 1 )
		for i, (low, far) in enumerate( ((0.06, 0.10), (0.12, 0.20), (0.22, 0.26)) ):
			self.quad( self.course, left[i], right[i], right[i + 1], left[i + 1], coords = (0, low, length / 11, far), solid = False, stops = 0 )
		for p, seen, order in ((left, caps[0], (0, 1, 2, 3)), (right, caps[1], (3, 2, 1, 0))):
			if seen: self.quad( self.course, *(p[k] for k in order), coords = (0.1, 0.1, 0.14, 0.2), solid = False, stops = 0 )

	def wall( self, a, b, z0, z1, shader, openings = (), bands = (), scale = 12.0, around = 0.0, mitre = 0.0, **more ):
		"""From a to b (x, y), seen with a on the left. openings : (from, to, low, high), along it from a.
		bands : (low, high, shader), other pictures at some heights. around : it's one side of something round, so
		long all the way (and shift says how far along) : a carving goes round it without a seam."""
		a, b   = np.asarray( a, float ), np.asarray( b, float )
		length = np.linalg.norm( b - a )
		along  = (b - a) / length
		us = sorted( { 0.0, length, *[min( length, max( 0.0, u ) ) for o in openings for u in o[:2]] } )
		zs = sorted( { z0, z1, *[min( z1, max( z0, z ) ) for o in openings for z in o[2:4]], *[min( z1, max( z0, z ) ) for band in bands for z in band[:2]] } )
		def stone( z ): return next( (band[2] for band in bands if band[0] <= z <= band[1]), shader )
		for z in sorted( { z for band in bands for z in band[:2] if z0 + 0.3 < z < z1 - 0.3 } ):
			if stone( z - 0.01 ) == stone( z + 0.01 ): continue
			free = [(u0, u1) for u0, u1 in zip( us, us[1:] ) if not any( o[0] < (u0 + u1) / 2 < o[1] and o[2] - 0.6 < z < o[3] + 0.6 for o in openings )]
			runs = []
			for u0, u1 in free:
				if runs and abs( runs[-1][1] - u0 ) < 1e-6: runs[-1][1] = u1
				else: runs.append( [u0, u1] )
			for u0, u1 in runs: self.moulding( (*(a + along * u0), z), (*(a + along * u1), z), (u0 > 0.01, u1 < length - 0.01), mitre )
		for v0, v1 in zip( zs, zs[1:] ):
			picture, size, low, high = shader, scale, z0, z1
			for band in bands:
				if band[0] <= (v0 + v1) / 2 <= band[1]: picture, size, low, high = band[2], band[3] if len( band ) > 3 else scale, band[0], band[1]
			places = None
			if picture in self.carved:
				# (By all of the wall : a hole in it cuts a carving, but doesn't move it.)
				whole, up = self._carving( picture, around or length, high - low, size )
				each, base = (around or length) / whole, around and -more.get( 'shift', 0.0 ) - float( a @ along )
				places = lambda u0, u1: ((u0 + base) / each, (v0 - low) / (high - low) * up, (u1 + base) / each, (v1 - low) / (high - low) * up)
			run = None
			for u0, u1 in list( zip( us, us[1:] ) ) + [(length, length)]:
				hole = u1 <= u0 or any( o[0] < (u0 + u1) / 2 < o[1] and o[2] < (v0 + v1) / 2 < o[3] for o in openings )
				if not hole:
					run = (run[0], u1) if run else (u0, u1)
					continue
				if run:
					p, q = a + along * run[0], a + along * run[1]
					self.quad( picture, (*p, v0), (*q, v0), (*q, v1), (*p, v1), scale = size, coords = places and places( *run ), **more )
				run = None

	def room( self, low, high, floor = None, wall = None, ceiling = None, openings = {}, bands = (), scale = 12.0, floor_scale = 12.0, **more ):
		"""Seen from inside. openings : by wall, 'n' : [(from, to, low, high)] in world coordinates."""
		(x0, y0, z0), (x1, y1, z1) = low, high
		if floor:   self.quad( floor, (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), scale = floor_scale, **more )
		if ceiling: self.quad( ceiling, (x0, y1, z1), (x1, y1, z1), (x1, y0, z1), (x0, y0, z1), scale = floor_scale, **more )
		if not wall: return
		sides = { 'n' : ((x0, y1), (x1, y1)), 'e' : ((x1, y1), (x1, y0)), 's' : ((x1, y0), (x0, y0)), 'w' : ((x0, y0), (x0, y1)) }
		for side, (a, b) in sides.items():
			holes = []
			for u0, u1, v0, v1 in openings.get( side, () ):
				if side == 'n': holes.append( (u0 - x0, u1 - x0, v0, v1) )
				if side == 's': holes.append( (x1 - u1, x1 - u0, v0, v1) )
				if side == 'e': holes.append( (y1 - u1, y1 - u0, v0, v1) )
				if side == 'w': holes.append( (u0 - y0, u1 - y0, v0, v1) )
			self.wall( a, b, z0, z1, wall, holes, bands, scale, **more )

	def tunnel( self, low, high, drop = 0.0, floor = None, wall = None, ceiling = None, bands = (), scale = 12.0, **more ):
		"""Along +Y (turn the frame for others) : open at both ends. drop : how much lower it is at the far end."""
		(x0, y0, z0), (x1, y1, z1) = low, high
		if floor:   self.quad( floor, (x0, y0, z0), (x1, y0, z0), (x1, y1, z0 - drop), (x0, y1, z0 - drop), scale = scale, **more )
		if ceiling: self.quad( ceiling, (x0, y1, z1 - drop), (x1, y1, z1 - drop), (x1, y0, z1), (x0, y0, z1), scale = scale, **more )
		if wall:
			for layer in [(0, z1 - z0, wall)] if not bands else bands:
				v0, v1, picture = layer[:3]
				size = layer[3] if len( layer ) > 3 else scale
				self.quad( picture, (x0, y0, z0 + v0), (x0, y1, z0 + v0 - drop), (x0, y1, z0 + v1 - drop), (x0, y0, z0 + v1), scale = size, **more )
				self.quad( picture, (x1, y1, z0 + v0 - drop), (x1, y0, z0 + v0), (x1, y0, z0 + v1), (x1, y1, z0 + v1 - drop), scale = size, **more )
			for lower, upper in zip( bands, bands[1:] ):
				if lower[2] == upper[2]: continue
				self.moulding( (x0, y0, z0 + upper[0]), (x0, y1, z0 + upper[0] - drop) )
				self.moulding( (x1, y1, z0 + upper[0] - drop), (x1, y0, z0 + upper[0]) )

	def stairs( self, x0, x1, y0, y1, z0, z1, shader, steps, scale = 6.0, cheeks = None, foot = None, wide = 1.3 ):
		"""Along Y. What's solid is a slope, for the camera too : he sees them from below otherwise.
		cheeks : low walls on both sides, of that shader, a step higher than the stairs (which go up), down to foot."""
		high, deep = (z1 - z0) / steps, (y1 - y0) / steps
		for i in range( steps ):
			y, z = y0 + deep * i, z0 + high * i
			if high > 0:
				self.quad( shader, (x0, y, z), (x1, y, z), (x1, y, z + high), (x0, y, z + high), scale = scale, solid = False )
				self.quad( shader, (x0, y, z + high), (x1, y, z + high), (x1, y + deep, z + high), (x0, y + deep, z + high), scale = scale, solid = False )
			else:
				self.quad( shader, (x0, y, z), (x1, y, z), (x1, y + deep, z), (x0, y + deep, z), scale = scale, solid = False )
				self.quad( shader, (x1, y + deep, z + high), (x0, y + deep, z + high), (x0, y + deep, z), (x1, y + deep, z), scale = scale, solid = False )
		self.solid_quad( (x0, y0, z0), (x1, y0, z0), (x1, y1, z1), (x0, y1, z1), shader )
		if not cheeks: return
		foot, over = z0 if foot is None else foot, high * 1.25
		for low, far in ((x0 - wide, x0), (x1, x1 + wide)):
			self.quad( cheeks, (far, y0, foot), (far, y1, foot), (far, y1, z1 + over), (far, y0, z0 + over), scale = scale * 1.7 )
			self.quad( cheeks, (low, y1, foot), (low, y0, foot), (low, y0, z0 + over), (low, y1, z1 + over), scale = scale * 1.7 )
			self.quad( cheeks, (low, y0, z0 + over), (far, y0, z0 + over), (far, y1, z1 + over), (low, y1, z1 + over), scale = scale * 1.7 )
			self.quad( cheeks, (low, y0, foot), (far, y0, foot), (far, y0, z0 + over), (low, y0, z0 + over), scale = scale * 1.7 )
			self.quad( cheeks, (far, y1, z1), (low, y1, z1), (low, y1, z1 + over), (far, y1, z1 + over), scale = scale * 1.7 )

	# ---- Round things

	def tube( self, shader, x, y, z0, z1, r0, r1 = None, sides = 10, inside = False, scale = 12.0, solid = True, a0 = 0.0, rows = None, **more ):
		"""Upright : a column, a trunk, a well (inside)."""
		r1   = r0 if r1 is None else r1
		rows = rows or max( 1, int( math.ceil( (z1 - z0) / (self.cell * 1.3) ) ) )
		turns = max( 1, round( 2 * math.pi * max( r0, r1 ) / scale ) )
		if shader in self.carved: turns, up = self._carving( shader, 2 * math.pi * max( r0, r1 ), math.hypot( z1 - z0, r1 - r0 ), scale )
		points, places, normals, lit = [], [], [], []
		for j in range( rows + 1 ):
			t = j / rows
			r, z = r0 + (r1 - r0) * t, z0 + (z1 - z0) * t
			for i in range( sides + 1 ):
				angle = a0 + 2 * math.pi * i / sides * (-1 if inside else 1)
				c, s  = math.cos( angle ), math.sin( angle )
				points.append( (x + r * c, y + r * s, z) )
				normals.append( (-c, -s, 0) if inside else (c, s, (r0 - r1) / (z1 - z0)) )
				low = min( max( z, z0 + 0.4 ), z1 - 0.4 ) if z1 - z0 > 1 else z
				lit.append( (x + r * c, y + r * s, low) )
				places.append( (i / sides * turns, up * t if shader in self.carved else (z - z0) / scale) )
		triangles = []
		for j in range( rows ):
			for i in range( sides ):
				k = j * (sides + 1) + i
				triangles += [(k, k + 1, k + sides + 2), (k, k + sides + 2, k + sides + 1)]
		self.add( shader, points, places, triangles, normals = normals, lit = lit, solid = False, **more )
		if solid:
			p = [(x + r * math.cos( a0 + 2 * math.pi * i / sides ), y + r * math.sin( a0 + 2 * math.pi * i / sides ), z) for r, z in ((r0, z0), (r1, z1)) for i in range( sides )]
			t = []
			for i in range( sides ):
				k = (i + 1) % sides
				t += [(i, k, sides + k), (i, sides + k, sides + i)]
			self._stop( shader, [tuple( q ) for q in self.world( p )], [(a, c, b) for a, b, c in t] if inside else t )

	def disc( self, shader, x, y, z, r, sides = 10, hole = 0.0, scale = 12.0, down = False, coords = None, a0 = 0.0, a1 = 360.0, rings = None, solid = True, whole = False, **more ):
		"""Flat, and round. coords : u goes round it, that many times, and v outwards. whole : the picture once, in its middle."""
		rings = rings or max( 1, int( math.ceil( (r - hole) / self.cell ) ) )
		points, places, lit = [], [], []
		for j in range( rings + 1 ):
			d = hole + (r - hole) * j / rings
			e = min( r - 0.4, max( hole + 0.4, d ) )
			for i in range( sides + 1 ):
				angle = math.radians( a0 + (a1 - a0) * i / sides )
				c, s  = math.cos( angle ), math.sin( angle )
				points.append( (x + d * c, y + d * s, z) )
				lit.append( (x + e * c, y + e * s, z) )
				if whole:    places.append( (0.5 + 0.5 * c * d / r, 0.5 + 0.5 * s * d / r) )
				elif coords: places.append( (i / sides * coords, j / rings) )
				elif shader in self.plain: places.append( (i / sides * max( 1, round( 6.28 * r / scale ) ), self.plain[shader][0] + (self.plain[shader][1] - self.plain[shader][0]) * j / rings) )
				else:        places.append( ((x + d * c) / scale, -(y + d * s) / scale) )
		triangles = []
		for j in range( rings ):
			for i in range( sides ):
				k = j * (sides + 1) + i
				triangles += [(k, k + sides + 1, k + sides + 2), (k, k + sides + 2, k + 1)]
		if down: triangles = [(a, c, b) for a, b, c in triangles]
		places = np.array( places )
		if not coords and not whole and shader not in self.plain: places -= np.floor( places.min( 0 ) )
		self.add( shader, points, places, triangles, normals = [(0, 0, -1 if down else 1)] * len( points ), lit = lit, solid = False, **more )
		if solid:
			p, t = [], []
			for i in range( sides + 1 ):
				angle = math.radians( a0 + (a1 - a0) * i / sides )
				p += [(x + hole * math.cos( angle ), y + hole * math.sin( angle ), z), (x + r * math.cos( angle ), y + r * math.sin( angle ), z)]
			for i in range( sides ): t += [(i * 2, i * 2 + 1, i * 2 + 3), (i * 2, i * 2 + 3, i * 2 + 2)]
			self._stop( shader, [tuple( q ) for q in self.world( p )], [(a, c, b) for a, b, c in t] if down else t )

	def ledge( self, r0, r1, z, thick, a0, a1, top, side, under = None, step = 7.5, x = 0.0, y = 0.0, scale = 12.0 ):
		"""Along the inside of a round wall : r1 is the wall's, r0 its edge."""
		sides = max( 1, int( round( (a1 - a0) / step ) ) )
		self.disc( top, x, y, z, r1, sides, r0, scale, a0 = a0, a1 = a1 )
		self.disc( under or side, x, y, z - thick, r1, sides, r0, scale, down = True, a0 = a0, a1 = a1 )
		for i in range( sides ):
			p, q = (math.radians( a0 + (a1 - a0) * k / sides ) for k in (i, i + 1))
			P, Q = ((x + r0 * math.cos( k ), y + r0 * math.sin( k )) for k in (p, q))
			self.quad( side, (*Q, z - thick), (*P, z - thick), (*P, z), (*Q, z), coords = (i * 0.5, 0, i * 0.5 + 0.5, 1) )
		for angle, back in ((a0, False), (a1, True)):
			c, s = math.cos( math.radians( angle ) ), math.sin( math.radians( angle ) )
			P, Q = (x + r0 * c, y + r0 * s), (x + r1 * c, y + r1 * s)
			if back: P, Q = Q, P
			self.quad( side, (*P, z - thick), (*Q, z - thick), (*Q, z), (*P, z), coords = (0, 0, 1, 1) )

	def ball( self, shader, x, y, z, r, sides = 12, rows = 8, lumps = 0.0, flat = 1.0, scale = 12.0, seed = 0, **more ):
		points, places = [], []
		for j in range( rows + 1 ):
			b = math.pi * j / rows
			for i in range( sides + 1 ):
				a = 2 * math.pi * (i % sides) / sides
				n = (math.sin( b ) * math.cos( a ), math.sin( b ) * math.sin( a ), -math.cos( b ))
				d = r * (1 + lumps * rough( n[0] * 1.5 + 7, n[1] * 1.5, n[2] * 1.5, seed ))
				points.append( (x + n[0] * d, y + n[1] * d, z + n[2] * d * flat) )
				places.append( (i / sides * max( 1, round( 6.28 * r / scale ) ), j / rows * max( 1, round( 3.14 * r / scale ) )) )
		triangles = []
		for j in range( rows ):
			for i in range( sides ):
				k = j * (sides + 1) + i
				if j < rows - 1: triangles.append( (k, k + sides + 2, k + sides + 1) )
				if j > 0:        triangles.append( (k, k + 1, k + sides + 2) )
		points = np.array( points )
		normal = points - (x, y, z)
		self.add( shader, points, np.array( places ) - np.floor( np.min( places, 0 ) ), triangles, normals = normal, lit = points + normal * 0.02, **more )

	# ---- What makes it a place

	def column( self, x, y, z0, z1, r, shaft, block, sides = 10, collar = 1.35, solid = True, band = None, under = False ):
		"""A shaft between a foot and a head. under : its head is under a ceiling or a roof, so nobody sees its top."""
		w, h = r * collar, r * 0.9
		self.box( block, (x - w, y - w, z0), (x + w, y + w, z0 + h), solid = False, scale = w * 2 )
		self.box( block, (x - w, y - w, z1 - h), (x + w, y + w, z1), faces = 'bnsew', solid = False, scale = w * 2 )
		if not under: self.quad( block, (x - w, y - w, z1), (x + w, y - w, z1), (x + w, y + w, z1), (x - w, y + w, z1), scale = w * 2, coords = None if block in self.carved else (0, 0, 1, 1), solid = False )
		self.tube( shaft, x, y, z0 + h, z1 - h, r, sides = sides, solid = False, scale = r * 3 )
		if band:
			middle = (z0 + z1) / 2
			self.tube( band, x, y, middle - r * 0.7, middle + r * 0.7, r * 1.14, sides = sides, solid = False, scale = r * 1.4 )
			for z, down in ((middle + r * 0.7, False), (middle - r * 0.7, True)): self.disc( band, x, y, z, r * 1.14, sides, r * 0.95, r * 1.4, down, rings = 1, solid = False )
		if solid: self.solid_box( (x - r, y - r, z0), (x + r, y + r, z1) )

	def frame_door( self, x0, x1, z0, z1, y, shader, wide = 3.0, deep = 1.6, top = 4.0 ):
		"""Round an opening in a wall that faces -Y, at y."""
		self.box( shader, (x0 - wide, y - deep, z0), (x0, y, z1), faces = 'tsew', scale = wide * 2 )
		self.box( shader, (x1, y - deep, z0), (x1 + wide, y, z1), faces = 'tsew', scale = wide * 2 )
		self.box( shader, (x0 - wide - 1, y - deep - 0.6, z1), (x1 + wide + 1, y, z1 + top), faces = 'tbsew', scale = top * 2 )

	def card( self, shader, points, coords = (0, 0, 1, 1), stops = 0.5, tint = (1, 1, 1), normal = None, cell = 50.0, both = True, **more ):
		"""A picture with holes : a leaf. normal : how it takes the light (a bush is lit from above)."""
		a, b, c, d = (np.asarray( p, float ) for p in points)
		n = np.cross( b - a, d - a ) if normal is None else np.asarray( normal, float )
		u0, v0, u1, v1 = coords
		self.add( shader, [a, b, c, d], [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], [(0, 1, 2), (0, 2, 3)], normals = [n] * 4,
			lit = [p + (0, 0, 0.6) for p in (a, b, c, d)], stops = stops, tint = tint, through = True, solid = False, both = both, **more )

	def hanging( self, shader, points, normal = None, **more ):
		"""What hangs down from an edge, its corners as a card's : its picture is turned so that its strands end in
		points, wherever that is, and none is cut off in a straight line. Each hangs a little farther out or in than
		others there : two in one plane flicker."""
		a, b, c, d = (np.asarray( p, float ) for p in points)
		seed   = int( abs( a @ (17.3, 31.7, 11.1) + c @ (5.9, 13.3, 7.7) ) * 64 )
		def any_of( k ): return ((seed * 7919 + k * 104729) % 9973) / 9973.0
		wide, long = np.linalg.norm( c - d ), np.linalg.norm( d - a )
		out    = np.cross( b - a, d - a )
		out[2] = 0.0
		out   *= any_of( 0 ) * 0.7 / (np.linalg.norm( out ) + 1e-9)
		a, b, c, d = a + out, b + out, c + out, d + out
		if self.hangs.get( shader ) == 'along':
			# (Two strands in its picture, one over the other : each here is one of them, as long as it likes.)
			count = max( 1, int( round( wide / (long / 4.0) ) ) )
			for i in range( count ):
				p, q  = (i - 0.12) / count, (i + 1.12) / count
				far   = 1.0 if i == int( any_of( 1 ) * count ) else 0.55 + 0.4 * any_of( i + 2 )
				left, right = d + (c - d) * p, d + (c - d) * q
				low_l, low_r = left + (a - d) * far, right + (b - c) * far
				v     = 0.5 * ((seed + i) % 2)
				before  = out * (0.35 * (i % 2) / (np.linalg.norm( out ) + 1e-9))      # (They lie over each other at their sides : not in one plane.)
				corners = [p + before for p in (low_l, low_r, right, left)]
				self.add( shader, corners, [(0.97, v + 0.02), (0.97, v + 0.48), (0.04, v + 0.48), (0.04, v + 0.02)], [(0, 1, 2), (0, 2, 3)], normals = [np.cross( b - a, d - a ) if normal is None else np.asarray( normal, float )] * 4,
					lit = [p + (0, 0, 0.6) for p in corners], stops = 0.5, through = True, solid = False, both = True, **more )
			return
		# (Longest somewhere in its middle and short at its sides, where it's only tips : else it's a green rectangle.)
		count = max( 4, int( round( wide / 1.7 ) ) )
		first, points, places, lean = any_of( 1 ), [], [], 0.35 + 0.3 * any_of( 2 )
		for i in range( count + 1 ):
			t   = i / count
			far = 0.3 + 0.7 * math.sin( math.pi * t ** (math.log( 0.5 ) / math.log( lean )) ) * (0.75 + 0.25 * any_of( i + 3 ))
			top = d + (c - d) * t
			points += [top + ((a + (b - a) * t) - top) * far, top]
			places += [(first + t * wide / long, 0.03), (first + t * wide / long, 0.03 + 0.94 * far)]
		normal = np.cross( b - a, d - a ) if normal is None else np.asarray( normal, float )
		self.add( shader, points, places, [t for i in range( 0, 2 * count, 2 ) for t in ((i, i + 2, i + 3), (i, i + 3, i + 1))], normals = [normal] * len( points ),
			lit = [p + (0, 0, 0.6) for p in points], stops = 0.5, through = True, solid = False, both = True, **more )

	def plant( self, shader, x, y, z, size, leaves = 4, lean = 0.45, turn = 0.0, tint = (1, 1, 1), high = 1.0, coords = (0, 0, 1, 1) ):
		"""Leaves out of one point, leaning away from it."""
		grows = self.grows.get( shader )
		for i in range( leaves ):
			angle = turn + math.pi * 2 * i / leaves
			c, s  = math.cos( angle ), math.sin( angle )
			w, h, out = size * 0.5, size * high, size * lean
			foot = np.array( (x + c * size * 0.08, y + s * size * 0.08, z - size * 0.06) )
			side = np.array( (-s * w, c * w, 0) )
			tip  = foot + np.array( (c * out, s * out, h) )
			points = (foot - side, foot + side, tip + side, tip - side)
			# (Not every leaf stands in its picture as it grows : one hung from its tip looks cut off.)
			if   grows == 'down':  points = (tip - side, tip + side, foot + side, foot - side)
			elif grows == 'along': points = (foot + side, tip + side, tip - side, foot - side)
			self.card( shader, points, coords, tint = tint, normal = (c * 0.5, s * 0.5, 1) )

	def tree( self, x, y, z, high, r, bark, leaves, random, crown = 16.0, count = 9, tint = (1, 1, 1), vines = None, solid = True ):
		lean = (random.uniform( -0.08, 0.08 ) * high, random.uniform( -0.08, 0.08 ) * high)
		sides, rows, points, places = *((8, 6) if solid else (5, 3)), [], []      # (One he can't reach is far away.)
		for j in range( rows + 1 ):
			t = j / rows
			for i in range( sides + 1 ):
				a = 2 * math.pi * (i % sides) / sides
				w = r * (1 - 0.45 * t) * (1 + (0.9 + 0.5 * math.cos( a * 3 + x )) * math.exp( -t * 9 ))
				points.append( (x + lean[0] * t + w * math.cos( a ), y + lean[1] * t + w * math.sin( a ), z - 2 + (high + 2) * t) )
				places.append( (i / sides * 2, t * high / (r * 5)) )
		triangles = []
		for j in range( rows ):
			for i in range( sides ):
				k = j * (sides + 1) + i
				triangles += [(k, k + 1, k + sides + 2), (k, k + sides + 2, k + sides + 1)]
		self.add( bark, points, np.array( places ) - np.floor( np.min( places, 0 ) ), triangles, solid = False )
		if solid: self.tube( bark, x, y, z - 2, z + min( high, 40 ), r * 1.1, sides = 6, drawn = False )
		top = np.array( (x + lean[0], y + lean[1], z + high) )
		for i in range( count ):
			a, d  = 2 * math.pi * i / count + random.uniform( -0.3, 0.3 ), crown * random.uniform( 0.25, 0.6 )
			c, s  = math.cos( a ), math.sin( a )
			size  = crown * random.uniform( 0.55, 0.8 )
			mid   = top + (c * d, s * d, random.uniform( -0.3, 0.25 ) * crown)
			side  = np.array( (-s, c, 0) ) * size
			up    = np.array( (c * 0.75, s * 0.75, -0.55 + random.uniform( -0.2, 0.3 )) ) * size
			self.card( leaves, (mid + up - side, mid + up + side, mid - up + side, mid - up - side), tint = tint, normal = (c * 0.4, s * 0.4, 1), stops = 0.6 )
		if vines:
			for i in range( 2 ):
				a = random.uniform( 0, 6.28 )
				c, s, d, w = math.cos( a ), math.sin( a ), crown * 0.4, random.uniform( 2, 4 )
				p = top + (c * d, s * d, 0)
				side, drop = np.array( (-s * w, c * w, 0) ), np.array( (0, 0, -high * random.uniform( 0.35, 0.6 )) )
				self.hanging( vines, (p + drop - side, p + drop + side, p + side, p - side), tint = tint, normal = (0, 0, 1) )

	def lamp( self, at, color, size = 0.6, reach = 60.0, harry = True ):
		"""Light only. harry : it falls on him and the pieces too."""
		at = tuple( self.world( [at] )[0] )
		self.lamps.append( (*at, *color, size, reach) )
		if harry:
			most = max( color )
			self.place.light( at, tuple( min( 1.0, c / most ) for c in color ), reach * 0.18, reach * 0.8 )

	def finish( self, rays = 96, tool = None ):
		"""Lights it all, and writes it into the place."""
		light = self._bake( rays, tool )
		parts, at = {}, 0
		# (Drawn in this order : light over what's seen through as well.)
		for b, first in sorted( zip( self.batches, np.cumsum( [0] + [len( b.points ) for b in self.batches] ) ), key = lambda pair: pair[0].shader in self.last ):
			at     = first
			count  = len( b.points )
			colors = light[at:at + count] if b.glow is None else np.tile( np.asarray( b.glow, float ), (count, 1) )
			if b.colors is not None: colors = np.asarray( b.colors, float )
			colors = np.concatenate( [np.clip( np.round( colors * 255 ), 0, 255 ), np.broadcast_to( np.reshape( b.alpha, (-1, 1) ), (count, 1) )], 1 )
			middles = b.points[b.triangles].mean( 1 )
			cells   = np.floor( middles / GROUND_CELL ).astype( int ) if b.shape is self.place else np.zeros( (len( b.triangles ), 3), int )
			for cell in sorted( set( map( tuple, cells ) ) ):
				key = (id( b.shape ), b.through, cell, b.shader in self.last)
				if key not in parts: parts[key] = b.shape.part( b.through )
				mesh, known = parts[key].mesh( b.shader ), {}
				def corner( i, way = 1 ):
					# (What shines goes by where it faces : its two sides, and both sides of an edge, are kept apart.)
					way = way if b.shader in SHINY else 1
					if (i, way) not in known:
						side = tuple( np.round( b.normals[i] * way * 20 ) ) if b.shader in SHINY else None
						known[i, way] = mesh.vertex( b.points[i], b.coords[i], colors[i], side )
					return known[i, way]
				for t in b.triangles[(cells == cell).all( 1 )]:
					mesh.triangle( *(corner( v ) for v in t) )
					if b.both: mesh.triangle( *(corner( v, -1 ) for v in (t[0], t[2], t[1])) )

	def _bake( self, rays, tool ):
		tool = tool or _tool()
		triangles, points = [], []
		for b in self.batches:
			albedo = np.asarray( self.albedo.get( b.shader, (0.3, 0.3, 0.3) ) ) * b.tint
			glow   = np.zeros( 3 ) if b.glow is None or isinstance( b.shader, str ) else np.asarray( b.glow, float ) * 1.5
			if b.shape is self.place and b.stops > 0:
				corners = b.points[b.triangles].reshape( -1, 9 )
				triangles.append( np.concatenate( [corners, np.tile( np.concatenate( [albedo, glow, [b.stops]] ), (len( corners ), 1) )], 1 ) )
			poses = [(0, 0, 0, 0)] if b.shape is self.place else (b.poses or [])[:4]
			b.takes = len( poses )
			for x, y, z, degrees in poses:
				c, s = math.cos( math.radians( degrees ) ), math.sin( math.radians( degrees ) )
				turn = np.array( ((c, -s, 0), (s, c, 0), (0, 0, 1)) )
				points.append( np.concatenate( [b.lit @ turn.T + (x, y, z), b.normals @ turn.T], 1 ) )
		folder = tempfile.mkdtemp( prefix = 'bake' )
		source, result = os.path.join( folder, 'in' ), os.path.join( folder, 'out' )
		with open( source, 'wb' ) as f:
			for rows, wide in ((np.concatenate( triangles ), 16), (np.array( self.lamps ), 8), (np.array( self.suns ), 7)):
				f.write( struct.pack( '<I', len( rows ) ) )
				f.write( np.asarray( rows, np.float32 ).reshape( -1, wide ).tobytes() )
			f.write( np.asarray( self.sky, np.float32 ).tobytes() )
			points = np.concatenate( points )
			f.write( struct.pack( '<I', len( points ) ) )
			f.write( points.astype( np.float32 ).tobytes() )
		subprocess.run( [tool, source, result, str( rays )], check = True )
		raw = np.fromfile( result, np.float32 ).reshape( -1, 4 ).astype( float )
		for name in (source, result): os.remove( name )
		os.rmdir( folder )

		out, at = [], 0
		for b in self.batches:
			count = len( b.points )
			if not b.takes:
				out.append( np.full( (count, 3), 0.5 ) )
				continue
			taken = raw[at:at + count * b.takes].reshape( b.takes, count, 4 )
			at   += count * b.takes
			seen, hidden = taken[:, :, :3].mean( 0 ), taken[:, :, 3].mean( 0 )
			# Corners inside something else have the light of the nearest that aren't.
			bad = hidden > 0.35
			if bad.any() and not bad.all():
				good = np.where( ~bad )[0]
				for i in np.where( bad )[0]:
					seen[i] = seen[good[np.argmin( ((b.points[good] - b.points[i]) ** 2).sum( 1 ) )]]
			lit = (seen + self.floor) * self.expose * b.tint
			out.append( 1.0 - np.exp( -lit ) )
		return np.concatenate( out )


class _Frame:
	def __init__( self, kit, x, y, z, degrees, size = 1.0 ):
		c, s = math.cos( math.radians( degrees ) ) * size, math.sin( math.radians( degrees ) ) * size
		self.kit, self.move = kit, np.array( ((c, -s, 0, x), (s, c, 0, y), (0, 0, size, z), (0, 0, 0, 1)), float )

	def __enter__( self ):
		self.was = self.kit.frame
		self.kit.frame = self.was @ self.move

	def __exit__( self, *error ):
		self.kit.frame = self.was


class _Model:
	def __init__( self, kit, poses ):
		self.kit, self.poses = kit, poses

	def __enter__( self ):
		kit = self.kit
		self.was  = (kit.shape, kit.at, kit.frame)
		kit.shape = kit.place.model()
		kit.at, kit.frame = self.poses, np.eye( 4 )
		return len( kit.place.models )

	def __exit__( self, *error ):
		self.kit.shape, self.kit.at, self.kit.frame = self.was


def _tool():
	"""bake.exe, made from bake.cpp when that's newer."""
	source, tool = os.path.join( HERE, 'bake.cpp' ), os.path.join( tempfile.gettempdir(), 'ptle-bake.exe' )
	if os.path.exists( tool ) and os.path.getmtime( tool ) > os.path.getmtime( source ): return tool
	folder = tempfile.mkdtemp( prefix = 'bake' )
	script = os.path.join( folder, 'build.bat' )
	with open( script, 'w' ) as f:
		f.write( '@call "%s" >nul\n@cd /d "%s"\n@cl /nologo /O2 /fp:fast /EHsc /std:c++17 /D_CRT_SECURE_NO_WARNINGS /Fe:"%s" "%s"\n' % (VCVARS, folder, tool, source) )
	subprocess.run( ['cmd', '/c', script], check = True, stdout = subprocess.DEVNULL )
	return tool
