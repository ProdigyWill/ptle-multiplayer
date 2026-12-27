"""Writes a custom level's own place (levels/LevelPlace.h : the format) from meshes.

	place = Place( ambient = (0.4, 0.4, 0.5) )
	floor = place.part().mesh( SHADER )
	floor.vertex( (x, y, z), (u, v), (r, g, b, a) )    # its number
	floor.triangle( a, b, c )                          # counterclockwise from the front
	place.solid( SHADER, points, triangles )
	door = place.model()                               # its own part, solid : a piece's model
	place.lines()                                      # for the level file

SHADER is the CRC of one of the game's shaders. Colors are 0 to 255, 128 : as the texture is.
"""
import base64
import struct
import zlib

import numpy as np

POSITION_UNIT = 64      # To one of the game's units.
COORD_UNIT    = 512
LINE          = 4000    # Characters in a place line.


def lists( values ):
	"""Numbers of 16 bits, one column after the other, as differences : low bytes, then high ones."""
	values = np.asarray( values, np.int64 ).T
	steps  = np.diff( values, axis = 1, prepend = 0 ).astype( np.int64 ) & 0xFFFF
	flat   = steps.reshape( -1 ).astype( np.uint16 )
	return (flat & 0xFF).astype( np.uint8 ).tobytes() + (flat >> 8).astype( np.uint8 ).tobytes()


class Mesh:
	def __init__( self, material ):
		self.material  = material
		self.positions = []
		self.coords    = []
		self.colors    = []
		self.triangles = []
		self.known     = {}

	def vertex( self, position, coord = (0, 0), color = (128, 128, 128, 128), side = None ):
		"""side : two corners in one place that only differ in this are kept apart (a sharp edge that shines)."""
		at    = tuple( int( round( p * POSITION_UNIT ) ) for p in position )
		uv    = tuple( int( round( c * COORD_UNIT ) ) for c in coord )
		color = tuple( int( min( 255, max( 0, round( c ) ) ) ) for c in color )
		key   = (at, uv, color, side)
		if key not in self.known:
			if max( map( abs, uv ) ) > 32767: raise ValueError( 'texture coordinate too big : %r' % (coord,) )
			self.known[key] = len( self.positions )
			self.positions.append( at )
			self.coords.append( uv )
			self.colors.append( color )
		return self.known[key]

	def triangle( self, a, b, c ):
		if a != b and b != c and c != a: self.triangles.append( (a, b, c) )

	def write( self, solid = False ):
		positions = np.array( self.positions, np.int64 )
		if len( positions ) > 65535 or len( self.triangles ) > 65535: raise ValueError( 'a mesh is too big' )
		origin = (positions.min( 0 ) + positions.max( 0 )) // 2
		offset = positions - origin
		if abs( offset ).max() > 32767: raise ValueError( 'a mesh is too wide' )
		out  = struct.pack( '<BHH3f', self.material, len( positions ), len( self.triangles ), *(origin / POSITION_UNIT) )
		out += lists( offset )
		if not solid:
			out += lists( self.coords )
			out += np.array( self.colors, np.uint8 ).T.tobytes()
		return out + lists( self.triangles )


class Part:
	def __init__( self, place, through ):
		self.place, self.through, self.meshes = place, through, {}

	def mesh( self, shader ):
		if shader not in self.meshes: self.meshes[shader] = Mesh( self.place.material( shader ) )
		return self.meshes[shader]


class Shape:
	"""Something drawn, and solid or not : the ground, or a model of the place's own."""

	def __init__( self, place ):
		self.place, self.parts, self.solids = place, [], {}

	def part( self, through = False ):
		self.parts.append( Part( self.place, through ) )
		return self.parts[-1]

	def solid( self, shader, points, triangles ):
		if shader not in self.solids: self.solids[shader] = Mesh( self.place.material( shader ) )
		mesh = self.solids[shader]
		at   = [mesh.vertex( p ) for p in points]
		for a, b, c in triangles: mesh.triangle( at[a], at[b], at[c] )

	def write( self ):
		parts = [(part.through, [m for m in part.meshes.values() if m.triangles]) for part in self.parts]
		parts = [(through, meshes) for through, meshes in parts if meshes]
		out = struct.pack( '<H', len( parts ) )
		for through, meshes in parts:
			out += struct.pack( '<BB', through, len( meshes ) )
			for mesh in meshes: out += mesh.write()
		solids = [m for m in self.solids.values() if m.triangles]
		out += struct.pack( '<H', len( solids ) )
		for mesh in solids: out += mesh.write( solid = True )
		return out


class Place( Shape ):
	def __init__( self, ambient = (0.4, 0.4, 0.4) ):
		Shape.__init__( self, self )
		self.ambient   = ambient
		self.materials = []
		self.lights    = []
		self.models    = []

	def material( self, shader ):
		if shader not in self.materials: self.materials.append( shader )
		return self.materials.index( shader )

	def light( self, position, color, full, none ):
		self.lights.append( (*position, *color, full, none) )

	def model( self ):
		"""One of its own, round its own middle : the level file knows it by its number (own), from 1."""
		self.models.append( Shape( self ) )
		return self.models[-1]

	def data( self ):
		shapes = [Shape.write( shape ) for shape in [self] + self.models]
		out  = b'PLC1' + struct.pack( '<H', len( self.materials ) ) + struct.pack( '<%dI' % len( self.materials ), *self.materials )
		out += struct.pack( '<3f', *self.ambient ) + struct.pack( '<H', len( self.lights ) )
		for light in self.lights: out += struct.pack( '<8f', *light )
		return out + shapes[0] + struct.pack( '<H', len( self.models ) ) + b''.join( shapes[1:] )

	def lines( self ):
		packer = zlib.compressobj( 9, zlib.DEFLATED, -15 )
		text   = base64.b64encode( packer.compress( self.data() ) + packer.flush() ).decode()
		return ['place ' + text[i:i + LINE] for i in range( 0, len( text ), LINE )]
