#include "PlaceBuild.h"

#include "LevelFile.h"

#include <float.h>
#include <math.h>
#include <string.h>

#include <algorithm>
#include <vector>


static const uint8_t OBJECT_END = 0xB7;    // After each object in a file.

struct Box
{
	float low[3], high[3];

	Box()
	{
		for ( int i = 0; i < 3; i++ ) { low[i] = FLT_MAX; high[i] = -FLT_MAX; }
	}

	void Add( const float point[3] )
	{
		for ( int i = 0; i < 3; i++ ) {
			low[i]  = std::min( low[i], point[i] );
			high[i] = std::max( high[i], point[i] );
		}
	}

	void Add( const Box& other ) { Add( other.low ); Add( other.high ); }

	void Add( const PlaceMesh& mesh )
	{
		for ( size_t i = 0; i < mesh.positions.size(); i += 3 ) Add( &mesh.positions[i] );
	}
};

static Box PartBox( const PlacePart& part )
{
	Box box;
	for ( const PlaceMesh& mesh : part.meshes ) box.Add( mesh );
	return box;
}

// The ball round a box : x y z, radius.
static void WriteSphere( const Box& box, MemoryStream& out )
{
	float sphere[4], sum = 0.0F;
	for ( int i = 0; i < 3; i++ ) {
		const float half = (box.high[i] - box.low[i]) / 2.0F;
		sphere[i] = box.low[i] + half;
		sum += half * half;
	}
	sphere[3] = sqrtf( sum );
	out.Add( sphere );
}


// --------------------------------------------------------------------------------
// What's drawn.
// --------------------------------------------------------------------------------

// Triangles as one strip (the game has nothing else), joined by empty ones.
static void MakeStrip( const std::vector<uint16_t>& triangles, std::vector<uint16_t>& strip )
{
	strip.clear();
	for ( size_t t = 0; t < triangles.size(); t += 3 ) {
		const uint16_t* v = &triangles[t];
		if ( v[0] == v[1] || v[1] == v[2] || v[2] == v[0] ) continue;
		const size_t n = strip.size();
		if ( n >= 3 ) {
			// Goes on from the last edge ? Every other triangle in a strip is turned over.
			const uint16_t a = strip[(n & 1) ? n - 1 : n - 2], b = strip[(n & 1) ? n - 2 : n - 1];
			int with = -1;
			for ( int i = 0; i < 3; i++ )
				if ( v[i] == a && v[(i + 1) % 3] == b ) with = (i + 2) % 3;
			if ( with >= 0 ) {
				strip.push_back( v[with] );
				continue;
			}
			strip.push_back( strip.back() );
			strip.push_back( v[0] );
			if ( strip.size() & 1 ) strip.push_back( v[0] );   // It has to begin the right way up.
		}
		strip.insert( strip.end(), v, v + 3 );
	}
}

// Shaders with a second picture, a reflection : the game lays it by the way each corner faces, so
// these need normals. The idols' gold and silver take the light of the lamps with them as well
// (no colors) : that's how the game's own idols are made.
struct ShinyShader { uint32_t crc; bool ownLight; };
static const ShinyShader SHINY[] = {
	{ 0x1B2C423C, true  },    // kh_idol
	{ 0x88EA4E84, true  },    // kh_idol_silver
	{ 0x723ED044, false },    // jungle_rt_gold_01
	{ 0x2798368D, false },    // s_aj_ice crystal
	{ 0x3D4DA720, false },    // s_aj_ice crystal_climbing
	{ 0x9CA330A2, false },    // a_ls_saphire_crystal_climbing
};

static const ShinyShader* FindShiny( uint32_t shader )
{
	for ( const ShinyShader& s : SHINY )
		if ( s.crc == shader ) return &s;
	return 0;
}

// 11, 11 and 10 bits.
static uint32_t PackNormal( const float normal[3] )
{
	const float length = sqrtf( normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2] );
	if ( length < 1e-9F ) return 511U << 22;    // Up.
	const int x = (int) roundf( normal[0] / length * 1023.0F ), y = (int) roundf( normal[1] / length * 1023.0F ), z = (int) roundf( normal[2] / length * 511.0F );
	return ((uint32_t) x & 0x7FF) | ((uint32_t) y & 0x7FF) << 11 | ((uint32_t) z & 0x3FF) << 22;
}

// Where each corner faces : what its triangles do, the big ones more. (An edge is sharp where the
// triangles on both sides of it don't share their corners.)
static void WriteNormals( const PlaceMesh& mesh, MemoryStream& out )
{
	std::vector<float> normals( mesh.positions.size(), 0.0F );
	for ( size_t t = 0; t < mesh.triangles.size(); t += 3 ) {
		const float* p[3];
		for ( int i = 0; i < 3; i++ ) p[i] = &mesh.positions[mesh.triangles[t + i] * 3];
		for ( int k = 0; k < 3; k++ ) {
			const int a = (k + 1) % 3, b = (k + 2) % 3;
			const float n = (p[1][a] - p[0][a]) * (p[2][b] - p[0][b]) - (p[1][b] - p[0][b]) * (p[2][a] - p[0][a]);
			for ( int i = 0; i < 3; i++ ) normals[mesh.triangles[t + i] * 3 + k] += n;
		}
	}
	for ( size_t i = 0; i < normals.size(); i += 3 ) out.Add( PackNormal( &normals[i] ) );
}

static void WriteMesh( const PlaceMesh& mesh, MemoryStream& out )
{
	static const uint32_t COORDS = 0x2, COLORS = 0x4, NORMALS = 0x8, INDICES = 0x20, LIT = 0x20000000;    // (LIT : all of the game's with normals have it.)
	static const uint8_t  VERTICES = 0, END = 6;      // What the bytes before each chunk mean.
	static const uint8_t  GREY[4] = { 128, 128, 128, 128 };

	const uint32_t count = (uint32_t) mesh.positions.size() / 3;
	std::vector<uint16_t> strip;
	MakeStrip( mesh.triangles, strip );

	out.Add( mesh.shader );
	const ShinyShader* shiny = mesh.coords.empty() ? 0 : FindShiny( mesh.shader );    // (Not a solid.)
	const bool colored = !shiny || !shiny->ownLight;
	out.Add( COORDS | (colored ? COLORS : 0) | (shiny ? NORMALS | LIT : 0) | INDICES );
	out.Add( (uint32_t) 1 );
	out.Add( VERTICES );
	out.Add( count );
	for ( uint32_t i = 0; i < count; i++ ) {
		out.Add( &mesh.positions[i * 3], 12 );
		out.Add( 0.0F );
	}
	for ( uint32_t i = 0; i < count; i++ ) {
		const float none[2] = { 0.0F, 0.0F };
		out.Add( mesh.coords.empty() ? none : &mesh.coords[i * 2], 8 );
	}
	for ( uint32_t i = 0; i < count && colored; i++ ) out.Add( mesh.colors.empty() ? GREY : &mesh.colors[i * 4], 4 );
	if ( shiny ) WriteNormals( mesh, out );
	out.Add( (uint32_t) strip.size() );
	if ( !strip.empty() ) out.Add( &strip[0], strip.size() * 2 );
	out.Add( END );
}


// --------------------------------------------------------------------------------
// What's solid : an octree over the solids' triangles. Each leaf has the places of its faces
// in a stream of them.
// --------------------------------------------------------------------------------

struct SolidFace
{
	float    corners[3][3];
	uint32_t vertices[3];    // Counted through all the solids.
	int      solid;
	uint32_t at;             // In the stream.
};

struct Octree
{
	struct Leaf { uint32_t first, count; };
	struct Node { uint16_t children[8]; };   // 0 : nothing there.

	std::vector<SolidFace> faces;
	std::vector<uint32_t>  places;      // The leaves', of their faces.
	std::vector<Leaf>      leaves;
	std::vector<Node>      nodes;
	float                  corner[3], size;
	size_t                 mostInLeaf;
	size_t                 tests;       // Left.
};

static const int      DEEPEST     = 9;
static const float    SMALLEST    = 3.0F;       // A cell is never smaller.
static const uint16_t LEAF        = 0x8000;     // While it's made : a leaf's number, not a node's.
static const size_t   MOST_LEAVES = 0x7FF0;
static const size_t   MOST_PLACES = 1000000;
static const size_t   MOST_TESTS  = 15000000;   // Of a face against a cell, for a whole level (half a second). The Drowned Sun takes 1.1 million.

// The separating axis test.
static bool Touches( const SolidFace& face, const float middle[3], float half )
{
	float v[3][3], edges[3][3];
	for ( int i = 0; i < 3; i++ )
		for ( int k = 0; k < 3; k++ ) v[i][k] = face.corners[i][k] - middle[k];
	for ( int k = 0; k < 3; k++ ) {
		if ( std::min( v[0][k], std::min( v[1][k], v[2][k] ) ) > half || std::max( v[0][k], std::max( v[1][k], v[2][k] ) ) < -half ) return false;
		for ( int i = 0; i < 3; i++ ) edges[i][k] = v[(i + 1) % 3][k] - v[i][k];
	}

	float axes[10][3];
	for ( int i = 0; i < 3; i++ ) {
		const float* e = edges[i];
		const float crossed[3][3] = { { 0.0F, -e[2], e[1] }, { e[2], 0.0F, -e[0] }, { -e[1], e[0], 0.0F } };
		memcpy( axes[i * 3], crossed, sizeof(crossed) );
	}
	for ( int k = 0; k < 3; k++ ) axes[9][k] = edges[0][(k + 1) % 3] * edges[1][(k + 2) % 3] - edges[0][(k + 2) % 3] * edges[1][(k + 1) % 3];

	for ( const float* axis : axes ) {
		float low = FLT_MAX, high = -FLT_MAX;
		for ( int i = 0; i < 3; i++ ) {
			const float along = v[i][0] * axis[0] + v[i][1] * axis[1] + v[i][2] * axis[2];
			low  = std::min( low, along );
			high = std::max( high, along );
		}
		const float reach = half * (fabsf( axis[0] ) + fabsf( axis[1] ) + fabsf( axis[2] ));
		if ( low > reach || high < -reach ) return false;
	}
	return true;
}

// Returns what its parent keeps. 0 : nothing in it.
static uint16_t MakeCell( Octree& tree, const std::vector<uint32_t>& faces, const float corner[3], float size, int depth, bool& tooMuch )
{
	if ( faces.empty() ) return 0;
	if ( tree.leaves.size() >= MOST_LEAVES || tree.nodes.size() >= MOST_LEAVES || tree.places.size() + faces.size() > MOST_PLACES ) tooMuch = true;
	if ( tooMuch ) return 0;

	if ( depth > 0 && (faces.size() <= tree.mostInLeaf || depth >= DEEPEST || size / 2.0F < SMALLEST) ) {
		// A leaf with one face says itself where it is.
		const bool one = faces.size() == 1;
		const Octree::Leaf leaf = { one ? tree.faces[faces[0]].at : (uint32_t) tree.places.size(), (uint32_t) faces.size() };
		for ( size_t i = 0; i < faces.size() && !one; i++ ) tree.places.push_back( tree.faces[faces[i]].at );
		tree.leaves.push_back( leaf );
		return (uint16_t) (LEAF | (tree.leaves.size() - 1));
	}

	if ( tree.tests < faces.size() * 8 ) {
		tree.tests = 0;
		tooMuch = true;
		return 0;
	}
	tree.tests -= faces.size() * 8;

	const size_t index = tree.nodes.size();
	tree.nodes.push_back( Octree::Node() );
	const float half = size / 2.0F;
	for ( int child = 0; child < 8; child++ ) {
		// (Its x's half is the third bit, its z's the first.)
		const float low[3] = { corner[0] + ((child & 4) ? half : 0.0F), corner[1] + ((child & 2) ? half : 0.0F), corner[2] + ((child & 1) ? half : 0.0F) };
		const float middle[3] = { low[0] + half / 2.0F, low[1] + half / 2.0F, low[2] + half / 2.0F };
		std::vector<uint32_t> inside;
		for ( uint32_t face : faces )
			if ( Touches( tree.faces[face], middle, half / 2.0F + 0.02F ) ) inside.push_back( face );
		const uint16_t made = MakeCell( tree, inside, low, half, depth + 1, tooMuch );
		tree.nodes[index].children[child] = made;
	}
	return (uint16_t) index;
}

// tests : how many it may still do, for all the shapes of a level.
static bool MakeOctree( const PlaceShape& shape, size_t& tests, Octree& tree )
{
	tree.tests = tests;
	Box box;
	uint32_t vertex = 0;
	for ( size_t s = 0; s < shape.solids.size(); s++ ) {
		const PlaceMesh& solid = shape.solids[s];
		for ( size_t t = 0; t < solid.triangles.size(); t += 3 ) {
			SolidFace face;
			face.solid = (int) s;
			face.at    = 0;
			for ( int i = 0; i < 3; i++ ) {
				face.vertices[i] = vertex + solid.triangles[t + i];
				memcpy( face.corners[i], &solid.positions[solid.triangles[t + i] * 3], 12 );
				box.Add( face.corners[i] );
			}
			tree.faces.push_back( face );
		}
		vertex += (uint32_t) solid.positions.size() / 3;
	}

	// A cube, a bit bigger than what's in it.
	tree.size = 0.0F;
	for ( int i = 0; i < 3; i++ ) {
		tree.corner[i] = box.low[i] - 1.0F;
		tree.size = std::max( tree.size, box.high[i] - box.low[i] + 2.0F );
	}

	static const uint32_t FACE_SIZE = 12;   // In the stream.
	std::vector<uint32_t> all;
	for ( uint32_t i = 0; i < tree.faces.size(); i++ ) {
		tree.faces[i].at = i * FACE_SIZE;
		all.push_back( i );
	}
	for ( tree.mostInLeaf = 8; tree.mostInLeaf < 200; tree.mostInLeaf *= 2 ) {   // Coarser, if it's too much.
		tree.places.clear();
		tree.leaves.clear();
		tree.nodes.clear();
		bool tooMuch = false;
		MakeCell( tree, all, tree.corner, tree.size, 0, tooMuch );
		tests = tree.tests;
		if ( !tooMuch && tree.nodes.size() + tree.leaves.size() < 0xFFFF ) return true;
	}
	return false;
}

bool PlaceCanBeMade( const LevelPlace& place )
{
	size_t tests = MOST_TESTS;
	Octree ground;
	if ( !MakeOctree( place.ground, tests, ground ) ) return false;
	for ( const PlaceShape& model : place.models ) {
		Octree tree;
		if ( !model.solids.empty() && !MakeOctree( model, tests, tree ) ) return false;
	}
	return true;
}

static void WriteBigEndian24( uint32_t value, MemoryStream& out )
{
	const uint8_t bytes[3] = { (uint8_t) (value >> 16), (uint8_t) (value >> 8), (uint8_t) value };
	out.Add( bytes );
}

static void WriteOctree( const Octree& tree, MemoryStream& out )
{
	static const uint8_t CORNERS_AS_24_BITS = 5;

	// The table of a file's objects, for one.
	out.Add( (uint32_t) 1 );
	out.Add( NameCRC( "EStorable" ) );
	out.Add( (uint16_t) 0 );
	out.Add( (uint32_t) 0 );
	out.Add( NameCRC( "EColOctree" ) );
	out.Add( (uint16_t) 0 );
	out.Add( (uint32_t) 1 );

	const size_t start = out.m_data.size();
	out.Add( (uint32_t) 0 );    // Its bytes, filled in below.
	for ( const SolidFace& face : tree.faces ) {
		out.Add( (uint16_t) 0 );   // The game marks the faces it has looked at.
		out.Add( (uint8_t) (3 << 3 | CORNERS_AS_24_BITS) );
		for ( uint32_t vertex : face.vertices ) WriteBigEndian24( vertex, out );
	}
	const uint32_t bytes = (uint32_t) (out.m_data.size() - start - 4);
	memcpy( &out.m_data[start], &bytes, 4 );

	out.Add( (uint32_t) tree.places.size() );
	if ( !tree.places.empty() ) out.Add( &tree.places[0], tree.places.size() * 4 );
	out.Add( (uint32_t) tree.nodes.size() );
	for ( const Octree::Node& node : tree.nodes )
		for ( uint16_t child : node.children )
			out.Add( (uint16_t) ((child & LEAF) ? tree.nodes.size() + (child & ~LEAF) : child) );
	out.Add( (uint32_t) tree.leaves.size() );
	out.Add( &tree.leaves[0], tree.leaves.size() * sizeof(Octree::Leaf) );
	out.Add( tree.corner );
	for ( float low : tree.corner ) out.Add( low + tree.size );
	out.Add( OBJECT_END );
	out.Add( (uint32_t) 0 );    // The first object is the one.
}


// --------------------------------------------------------------------------------
// The model.
// --------------------------------------------------------------------------------

static void WriteModelPart( const std::vector<PlaceMesh>& meshes, MemoryStream& out )
{
	out.Add( (int32_t) -1 );    // No bone.
	out.Add( (uint32_t) meshes.size() );
	for ( const PlaceMesh& mesh : meshes ) WriteMesh( mesh, out );
}

bool WritePlaceModel( const PlaceShape& shape, float scale, MemoryStream& out )
{
	const bool solid = !shape.solids.empty();
	size_t tests = MOST_TESTS;
	Octree tree;
	if ( solid && !MakeOctree( shape, tests, tree ) ) return false;

	out.Add( (uint32_t) 0 );
	out.Add( (uint16_t) 0 );
	out.Add( "place", 6 );
	out.Add( (uint8_t) 0 );
	out.Add( scale );

	// The solids are parts too, after the ones that are drawn : the level just has none of them seen.
	Box box;
	out.Add( (uint32_t) (shape.parts.size() + shape.solids.size()) );
	for ( const PlacePart& part : shape.parts ) {
		WriteModelPart( part.meshes, out );
		box.Add( PartBox( part ) );
	}
	for ( const PlaceMesh& solid : shape.solids ) {
		WriteModelPart( std::vector<PlaceMesh>( 1, solid ), out );
		box.Add( solid );
	}

	WriteSphere( box, out );
	for ( int i = 0; i < 2; i++ ) {
		out.Add( box.low );
		out.Add( box.high );
	}
	out.Add( (uint32_t) 0 );             // Four switches, all off.
	out.Add( (uint32_t) (solid ? 0x2000010F : 0x20000000) );    // What may bump into it, as the game's own have it.
	out.Add( (uint32_t) 0 );             // No shape of its own for the physics.

	// Which vertices are whose (last, first, chunk, part, mesh) : only the solids' are asked for.
	out.Add( (uint32_t) shape.solids.size() );
	uint32_t vertex = 0;
	for ( size_t s = 0; s < shape.solids.size(); s++ ) {
		const uint32_t count = (uint32_t) shape.solids[s].positions.size() / 3;
		const uint32_t group[5] = { vertex + count - 1, vertex, 0, (uint32_t) (shape.parts.size() + s), 0 };
		out.Add( group );
		vertex += count;
	}

	out.Add( (uint32_t) (solid ? 1 : 0) );
	if ( !solid ) return true;
	WriteOctree( tree, out );
	out.Add( (uint32_t) shape.solids.size() );
	size_t face = 0;
	for ( size_t s = 0; s < shape.solids.size(); s++ ) {
		const size_t first = face;
		while ( face < tree.faces.size() && tree.faces[face].solid == (int) s ) face++;
		const uint32_t group[3] = { tree.faces[face - 1].at, tree.faces[first].at, shape.solids[s].shader };
		out.Add( group );
	}
	out.Add( (uint32_t) 0 );
	return true;
}


// --------------------------------------------------------------------------------
// The level.
// --------------------------------------------------------------------------------

struct ObjectClass { const char* name; uint32_t count; };

// The parts, halved again and again : the game looks at a box, then only if it's in view at
// the two in it. A part is a leaf.
struct Tree
{
	struct Node { Box box; int up, children[2]; };   // children : a node, or -1 - a part.
	std::vector<Node> nodes;
};

static int MakeTree( Tree& tree, const std::vector<Box>& boxes, std::vector<int> parts, int up )
{
	if ( parts.size() == 1 ) return -1 - parts[0];
	Tree::Node node;
	node.up = up;
	for ( int part : parts ) node.box.Add( boxes[part] );
	int axis = 0;
	for ( int i = 1; i < 3; i++ )
		if ( node.box.high[i] - node.box.low[i] > node.box.high[axis] - node.box.low[axis] ) axis = i;
	std::sort( parts.begin(), parts.end(), [&]( int a, int b ) {
		const float middleA = boxes[a].low[axis] + boxes[a].high[axis], middleB = boxes[b].low[axis] + boxes[b].high[axis];
		return middleA != middleB ? middleA < middleB : a < b;
	} );
	const size_t half = parts.size() / 2;
	const int index = (int) tree.nodes.size();
	tree.nodes.push_back( node );
	const int first  = MakeTree( tree, boxes, std::vector<int>( parts.begin(), parts.begin() + half ), index );
	const int second = MakeTree( tree, boxes, std::vector<int>( parts.begin() + half, parts.end() ), index );
	tree.nodes[index].children[0] = first;
	tree.nodes[index].children[1] = second;
	return index;
}

static const float EVERYWHERE = 1.7014117E38F;   // As the game's lights without an end have it.

static void WriteInstance( uint32_t kind, uint32_t level, uint32_t flags, const Box& box, uint32_t unknown, MemoryStream& out )
{
	out.Add( (uint32_t) 0 );   // Its id : none.
	out.Add( kind );
	out.Add( level );
	out.Add( flags );
	out.Add( box.low );
	out.Add( box.high );
	out.Add( unknown );
	out.Add( (uint32_t) 0 );
}

static void WriteLight( uint32_t level, const Box& box, const float color[3], MemoryStream& out )
{
	static const uint8_t SWITCHES[3] = { 1, 0, 0 };
	WriteInstance( 0, level, 0x200010, box, 0x10000, out );
	out.Add( SWITCHES );
	out.Add( 1.0F );
	out.Add( color, 12 );
	out.Add( (uint32_t) 0 );
}

// Which lights reach where. The game takes no more than 4 in one place : everywhere the
// ambient one, and the strongest three.
struct LightTree
{
	std::vector<std::vector<uint32_t>> leaves;   // The lights in each, by number (0 : the ambient one).
	std::vector<Octree::Node> nodes;
};

static uint16_t LightLeaf( LightTree& tree, const std::vector<uint32_t>& lights )
{
	for ( size_t i = 0; i < tree.leaves.size(); i++ )
		if ( tree.leaves[i] == lights ) return (uint16_t) (LEAF | i);
	tree.leaves.push_back( lights );
	return (uint16_t) (LEAF | (tree.leaves.size() - 1));
}

static uint16_t MakeLightCell( LightTree& tree, const LevelPlace& place, const float corner[3], float size )
{
	static const float  SMALLEST_LIT = 12.0F;
	static const size_t MOST_NODES   = 8000, MOST_LIGHTS = 3;

	struct Near { float strength; uint32_t light; };
	std::vector<Near> near;
	bool edge = false;    // Of a light : what's here isn't the same everywhere in it.
	for ( size_t i = 0; i < place.lights.size(); i++ ) {
		const PlaceLight& light = place.lights[i];
		float closest = 0.0F, middle = 0.0F;
		for ( int k = 0; k < 3; k++ ) {
			const float beyond = std::max( 0.0F, std::max( corner[k] - light.position[k], light.position[k] - corner[k] - size ) );
			const float away   = corner[k] + size / 2.0F - light.position[k];
			closest += beyond * beyond;
			middle  += away * away;
		}
		if ( closest > light.none * light.none ) continue;
		const Near n = { (light.color[0] + light.color[1] + light.color[2]) * (light.none - sqrtf( middle )) / light.none, (uint32_t) i + 1 };
		near.push_back( n );
		edge = true;
	}
	if ( !edge || size / 2.0F < SMALLEST_LIT || tree.nodes.size() >= MOST_NODES ) {
		std::sort( near.begin(), near.end(), []( const Near& a, const Near& b ) { return a.strength > b.strength; } );
		std::vector<uint32_t> lights( 1, 0 );
		for ( size_t i = 0; i < near.size() && i < MOST_LIGHTS; i++ )
			if ( near[i].strength > 0.0F || i == 0 ) lights.push_back( near[i].light );
		std::sort( lights.begin(), lights.end() );
		return LightLeaf( tree, lights );
	}

	const size_t index = tree.nodes.size();
	tree.nodes.push_back( Octree::Node() );
	const float half = size / 2.0F;
	for ( int child = 0; child < 8; child++ ) {
		// Note : x is the lowest bit here (0x6B7490), not the highest as in the solids' tree.
		const float low[3] = { corner[0] + ((child & 1) ? half : 0.0F), corner[1] + ((child & 2) ? half : 0.0F), corner[2] + ((child & 4) ? half : 0.0F) };
		const uint16_t made = MakeLightCell( tree, place, low, half );
		tree.nodes[index].children[child] = made;
	}
	return (uint16_t) index;
}

// What can be seen from where, for a level that's all one room : one box, of six planes,
// round everything (as in the game's own levels with one).
static void WriteOneRoom( MemoryStream& out )
{
	static const float  FAR_AWAY = 50000.0F;
	static const uint32_t HEAD[] = {
		0x5053424A,    // "JBSP"
		6, 1, 6, 1, 0, 0, 8, 0, 0, 0, 0, 0, 0,
		1, 0xFFFFFFFF, 2, 2, 0xFFFFFFFF, 4, 3, 0xFFFFFFFF, 6, 4, 0xFFFFFFFF, 8, 5, 0xFFFFFFFF, 11,
		0, 0xFFFFFFFF, 0, 0, 0xFFFFFFFF, 0, 0,
	};
	static const float NORMALS[6][3] = { { 0, 0, -1 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, -1, 0 }, { -1, 0, 0 }, { 1, 0, 0 } };
	out.Add( (uint32_t) (sizeof(HEAD) + sizeof(NORMALS) + 6 * 4) );
	out.Add( HEAD );
	for ( const float* normal : NORMALS ) {
		out.Add( normal, 12 );
		out.Add( FAR_AWAY );
	}
}

void WritePlaceLevel( const LevelPlace& place, const char* name, MemoryStream& out )
{
	std::vector<Box> boxes;
	std::vector<int> parts, plain, through;
	Box all;
	for ( size_t i = 0; i < place.ground.parts.size(); i++ ) {
		boxes.push_back( PartBox( place.ground.parts[i] ) );
		all.Add( boxes.back() );
		parts.push_back( (int) i );
	}
	Tree tree;
	const int top = MakeTree( tree, boxes, parts, -1 );

	// The objects : the tree's boxes, the level, the parts, the ambient light, the others, their tree.
	const uint32_t numNodes = (uint32_t) tree.nodes.size(), numParts = (uint32_t) parts.size(), numLights = (uint32_t) place.lights.size();
	const uint32_t level = numNodes + 1, firstPart = level + 1, firstLight = firstPart + numParts;   // Counted from 1.
	const ObjectClass classes[] = {
		{ "EStorable", 0 }, { "EInstance", 0 }, { "EResource", 0 }, { "ELightOctree", 0 }, { "EILight", 0 }, { "EIGameInstance", 0 },
		{ "EBoundTreeNode", numNodes }, { "ERLevel", 1 }, { "EIStaticSubModel", numParts }, { "EIAmbLight", 1 }, { "EIPointLight", numLights }, { "ELightOctreeSmall", 1 },
	};
	out.Add( (uint32_t) 0 );      // The size of all this, filled in below.
	out.Add( numNodes + 1 + numParts + 1 + numLights + 1 );
	for ( const ObjectClass& c : classes ) {
		out.Add( NameCRC( c.name ) );
		out.Add( (uint16_t) 0 );
		out.Add( c.count );
	}

	const auto child = [&]( int index ) { return index < 0 ? firstPart + (uint32_t) (-1 - index) : (uint32_t) index + 1; };
	for ( const Tree::Node& node : tree.nodes ) {
		out.Add( node.box.low );
		out.Add( node.box.high );
		out.Add( (uint32_t) (node.up + 1) );
		out.Add( child( node.children[0] ) );
		out.Add( child( node.children[1] ) );
		out.Add( OBJECT_END );
	}

	out.Add( name, strlen( name ) + 1 );
	out.Add( (uint32_t) 0 );
	out.Add( numLights + 1 );
	for ( uint32_t i = 0; i <= numLights; i++ ) out.Add( firstLight + i );
	const uint32_t room[5] = { 1, child( top ), 0, 0, 0 };   // One room, what's in it, and two empty lists.
	out.Add( room );
	out.Add( firstLight + numLights + 1 );
	out.Add( OBJECT_END );

	for ( uint32_t i = 0; i < numParts; i++ ) {
		WriteInstance( 1, level, 0xF, boxes[i], 0, out );
		out.Add( NameCRC( name ) );
		out.Add( i );
		WriteSphere( boxes[i], out );
		// The solids (first, last) that are this part's : what bumps into one asks whose it is.
		// Any will do, so the first part has them all.
		out.Add( (int32_t) (i == 0 ? 0 : -1) );
		out.Add( (int32_t) (i == 0 ? place.ground.solids.size() - 1 : -1) );
		out.Add( OBJECT_END );
	}

	Box everywhere;
	for ( int i = 0; i < 3; i++ ) { everywhere.low[i] = -EVERYWHERE; everywhere.high[i] = EVERYWHERE; }
	WriteLight( level, everywhere, place.ambient, out );
	out.Add( OBJECT_END );
	for ( const PlaceLight& light : place.lights ) {
		Box box;
		for ( int i = 0; i < 3; i++ ) { box.low[i] = light.position[i] - light.none; box.high[i] = light.position[i] + light.none; }
		WriteLight( level, box, light.color, out );
		out.Add( light.position );
		out.Add( light.full );
		out.Add( light.none );
		out.Add( (uint8_t) 1 );    // It ends.
		out.Add( OBJECT_END );
	}

	float size = 0.0F, corner[3];
	for ( int i = 0; i < 3; i++ ) {
		corner[i] = all.low[i];
		size = std::max( size, all.high[i] - all.low[i] );
	}
	LightTree lights;
	MakeLightCell( lights, place, corner, size );
	out.Add( (uint32_t) lights.nodes.size() );
	for ( const Octree::Node& node : lights.nodes )
		for ( uint16_t c : node.children ) out.Add( (uint16_t) ((c & LEAF) ? lights.nodes.size() + (c & ~LEAF) : c) );
	out.Add( (uint32_t) lights.leaves.size() );
	for ( const std::vector<uint32_t>& leaf : lights.leaves ) {
		out.Add( (uint32_t) leaf.size() );
		for ( uint32_t light : leaf ) out.Add( firstLight + light );
	}
	out.Add( corner );
	for ( float low : corner ) out.Add( low + size );
	out.Add( OBJECT_END );
	out.Add( numNodes );      // Which object is the level (counted from 0).

	WriteOneRoom( out );
	const uint32_t bytes = (uint32_t) out.m_data.size() - 4;
	memcpy( &out.m_data[0], &bytes, 4 );
}
