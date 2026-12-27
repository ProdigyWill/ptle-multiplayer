// Works out the light that falls on a custom level's ground and walls (kit.py runs it, and
// builds it the first time). It isn't part of the mod.
//
//	bake <in> <out> <rays>
//
// in  : u32 triangles, then f32 x 16 each : three corners, albedo, emission, how much it stops (0..1)
//       u32 lamps,     then f32 x 8 each  : place, color, how big, none beyond
//       u32 suns,      then f32 x 7 each  : towards it, color, how wide (radians)
//       f32 x 12                          : the sky : overhead, at the horizon, its glow, towards the glow
//       u32 points,    then f32 x 6 each  : place, normal
// out : f32 x 4 a point : the light there, and how much of what it sees is the back of something
//       (it's inside a wall then).

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>


struct Vec
{
	float x, y, z;
};

static Vec operator+( Vec a, Vec b )    { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static Vec operator-( Vec a, Vec b )    { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static Vec operator*( Vec a, float b )  { return { a.x * b, a.y * b, a.z * b }; }
static Vec operator*( Vec a, Vec b )    { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
static float Dot( Vec a, Vec b )        { return a.x * b.x + a.y * b.y + a.z * b.z; }
static Vec Cross( Vec a, Vec b )        { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static Vec Normal( Vec a )              { return a * (1.0F / sqrtf( Dot( a, a ) + 1e-20F )); }

struct Triangle { Vec at[3], albedo, emission; float stops; };
struct Lamp     { Vec at, color; float size, range; };
struct Sun      { Vec to, color; float wide; };
struct Sky      { Vec above, horizon, glow, glowTo; };
struct Point    { Vec at, normal; };

struct Node
{
	Vec low, high;
	int first, count;   // Leaves : triangles. Others : count 0, children at first and first + 1.
};

static std::vector<Triangle> g_triangles;
static std::vector<Lamp>     g_lamps;
static std::vector<Sun>      g_suns;
static Sky                   g_sky;
static std::vector<Point>    g_points;
static std::vector<Node>     g_nodes;

static float Axis( Vec v, int axis )
{
	return axis == 0 ? v.x : axis == 1 ? v.y : v.z;
}

static void Split( int node, int first, int last )
{
	static const int LEAF = 4;
	Vec low = { 1e30F, 1e30F, 1e30F }, high = { -1e30F, -1e30F, -1e30F };
	for ( int i = first; i < last; i++ )
		for ( const Vec& p : g_triangles[i].at ) {
			low  = { (std::min)( low.x, p.x ), (std::min)( low.y, p.y ), (std::min)( low.z, p.z ) };
			high = { (std::max)( high.x, p.x ), (std::max)( high.y, p.y ), (std::max)( high.z, p.z ) };
		}
	g_nodes[node] = { low, high, first, last - first };
	if ( last - first <= LEAF ) return;

	const Vec size = high - low;
	const int axis = size.x > size.y && size.x > size.z ? 0 : size.y > size.z ? 1 : 2;
	const int middle = (first + last) / 2;
	std::nth_element( g_triangles.begin() + first, g_triangles.begin() + middle, g_triangles.begin() + last, [axis]( const Triangle& a, const Triangle& b ) {
		return Axis( a.at[0], axis ) + Axis( a.at[1], axis ) + Axis( a.at[2], axis ) < Axis( b.at[0], axis ) + Axis( b.at[1], axis ) + Axis( b.at[2], axis );
	} );
	const int children = (int) g_nodes.size();
	g_nodes.resize( children + 2 );
	g_nodes[node].first = children;
	g_nodes[node].count = 0;
	Split( children, first, middle );
	Split( children + 1, middle, last );
}

struct Random
{
	uint32_t state;
	float Next()
	{
		state ^= state << 13; state ^= state >> 17; state ^= state << 5;
		return (state >> 8) / 16777216.0F;
	}
};

static bool HitsBox( const Node& node, Vec from, Vec inverse, float nearest )
{
	const float x0 = (node.low.x - from.x) * inverse.x, x1 = (node.high.x - from.x) * inverse.x;
	const float y0 = (node.low.y - from.y) * inverse.y, y1 = (node.high.y - from.y) * inverse.y;
	const float z0 = (node.low.z - from.z) * inverse.z, z1 = (node.high.z - from.z) * inverse.z;
	const float in  = (std::max)( (std::max)( (std::min)( x0, x1 ), (std::min)( y0, y1 ) ), (std::min)( z0, z1 ) );
	const float out = (std::min)( (std::min)( (std::max)( x0, x1 ), (std::max)( y0, y1 ) ), (std::max)( z0, z1 ) );
	return out >= (std::max)( in, 0.0F ) && in < nearest;
}

// The first triangle on the way (-1 : none), or any at all.
static int Trace( Vec from, Vec to, float& distance, bool any, Random& random )
{
	const Vec inverse = { 1.0F / (to.x ? to.x : 1e-12F), 1.0F / (to.y ? to.y : 1e-12F), 1.0F / (to.z ? to.z : 1e-12F) };
	int stack[64], depth = 0, found = -1;
	stack[depth++] = 0;
	while ( depth ) {
		const Node& node = g_nodes[stack[--depth]];
		if ( !HitsBox( node, from, inverse, distance ) ) continue;
		if ( !node.count ) {
			stack[depth++] = node.first;
			stack[depth++] = node.first + 1;
			continue;
		}
		for ( int i = node.first; i < node.first + node.count; i++ ) {
			const Triangle& t = g_triangles[i];
			const Vec a = t.at[1] - t.at[0], b = t.at[2] - t.at[0], p = Cross( to, b );
			const float det = Dot( a, p );
			if ( fabsf( det ) < 1e-9F ) continue;
			const Vec s = from - t.at[0], q = Cross( s, a );
			const float u = Dot( s, p ) / det, v = Dot( to, q ) / det, away = Dot( b, q ) / det;
			if ( u < 0.0F || v < 0.0F || u + v > 1.0F || away < 0.001F || away >= distance ) continue;
			if ( t.stops < 1.0F && random.Next() > t.stops ) continue;
			distance = away;
			found    = i;
			if ( any ) return found;
		}
	}
	return found;
}

static Vec SkyLight( Vec to )
{
	if ( to.z < 0.0F ) return g_sky.horizon * 0.3F;
	const float up = sqrtf( to.z ), glow = powf( (std::max)( 0.0F, Dot( to, g_sky.glowTo ) ), 6.0F );
	return g_sky.horizon * (1.0F - up) + g_sky.above * up + g_sky.glow * glow;
}

static Vec Around( Vec to, float wide, Random& random )
{
	const Vec side = Normal( Cross( to, fabsf( to.z ) < 0.9F ? Vec{ 0, 0, 1 } : Vec{ 1, 0, 0 } ) ), up = Cross( side, to );
	const float angle = random.Next() * 6.2832F, r = sqrtf( random.Next() ) * wide;
	return Normal( to + side * (cosf( angle ) * r) + up * (sinf( angle ) * r) );
}

// Straight from the lamps and the suns.
static Vec Direct( Vec at, Vec normal, int tries, Random& random )
{
	Vec sum = { 0, 0, 0 };
	for ( const Sun& sun : g_suns ) {
		if ( Dot( normal, sun.to ) <= 0.0F ) continue;
		for ( int i = 0; i < tries; i++ ) {
			float distance = 1e30F;
			if ( Trace( at, Around( sun.to, sun.wide, random ), distance, true, random ) < 0 ) sum = sum + sun.color * (Dot( normal, sun.to ) / tries);
		}
	}
	for ( const Lamp& lamp : g_lamps ) {
		const Vec way = lamp.at - at;
		const float squared = Dot( way, way );
		if ( squared > lamp.range * lamp.range || Dot( way, normal ) <= 0.0F ) continue;
		const float part = squared / (lamp.range * lamp.range), window = (1.0F - part) * (1.0F - part);
		for ( int i = 0; i < tries; i++ ) {
			const Vec jitter = { random.Next() - 0.5F, random.Next() - 0.5F, random.Next() - 0.5F };
			const Vec to = way + jitter * (lamp.size * 2.0F);
			const float far = sqrtf( Dot( to, to ) );
			float distance = far - lamp.size;
			if ( distance > 0.0F && Trace( at, to * (1.0F / far), distance, true, random ) >= 0 ) continue;
			sum = sum + lamp.color * (window * (std::max)( 0.0F, Dot( normal, to ) / far ) / (1.0F + squared / 100.0F) / tries);
		}
	}
	return sum;
}

static Vec Spread( Vec normal, Random& random )
{
	const Vec side = Normal( Cross( normal, fabsf( normal.z ) < 0.9F ? Vec{ 0, 0, 1 } : Vec{ 1, 0, 0 } ) ), up = Cross( side, normal );
	const float angle = random.Next() * 6.2832F, squared = random.Next(), r = sqrtf( squared );
	return side * (cosf( angle ) * r) + up * (sinf( angle ) * r) + normal * sqrtf( 1.0F - squared );
}

static void Light( const Point& point, int rays, Random& random, float out[4] )
{
	static const int BOUNCES = 3;
	const Vec start = point.at + point.normal * 0.05F;
	Vec sum = Direct( start, point.normal, 8, random ) * (float) rays;
	int behind = 0;
	for ( int i = 0; i < rays; i++ ) {
		Vec at = start, normal = point.normal, kept = { 1, 1, 1 };
		for ( int bounce = 0; bounce < BOUNCES; bounce++ ) {
			const Vec to = Spread( normal, random );
			float distance = 1e30F;
			const int hit = Trace( at, to, distance, false, random );
			if ( hit < 0 ) {
				sum = sum + kept * SkyLight( to );
				break;
			}
			const Triangle& t = g_triangles[hit];
			Vec face = Normal( Cross( t.at[1] - t.at[0], t.at[2] - t.at[0] ) );
			if ( Dot( face, to ) > 0.0F ) {
				if ( t.stops >= 1.0F ) {   // The back of a wall : dark, and maybe we're in one.
					if ( bounce == 0 ) behind++;
					break;
				}
				face = face * -1.0F;
			}
			at     = at + to * distance + face * 0.02F;
			normal = face;
			sum    = sum + kept * t.emission;
			kept   = kept * t.albedo;
			sum    = sum + kept * Direct( at, normal, 1, random );
		}
	}
	out[0] = sum.x / rays;
	out[1] = sum.y / rays;
	out[2] = sum.z / rays;
	out[3] = (float) behind / rays;
}

template <typename T> static void ReadAll( FILE* file, std::vector<T>& out )
{
	uint32_t count = 0;
	if ( fread( &count, 4, 1, file ) != 1 ) exit( 1 );
	out.resize( count );
	if ( count && fread( out.data(), sizeof(T), count, file ) != count ) exit( 1 );
}

int main( int count, char** words )
{
	if ( count < 4 ) return 1;
	FILE* in = fopen( words[1], "rb" );
	if ( !in ) return 1;
	ReadAll( in, g_triangles );
	ReadAll( in, g_lamps );
	ReadAll( in, g_suns );
	if ( fread( &g_sky, sizeof(g_sky), 1, in ) != 1 ) return 1;
	ReadAll( in, g_points );
	fclose( in );

	g_nodes.resize( 1 );
	Split( 0, 0, (int) g_triangles.size() );

	const int rays = atoi( words[3] ), points = (int) g_points.size();
	std::vector<float> light( points * 4 );
	std::atomic<int> next( 0 );
	std::vector<std::thread> threads;
	const int workers = (std::max)( 1, (int) std::thread::hardware_concurrency() - 2 );
	for ( int i = 0; i < workers; i++ )
		threads.emplace_back( [&]() {
			static const int BATCH = 256;
			for ( ;; ) {
				const int first = next.fetch_add( BATCH );
				if ( first >= points ) return;
				for ( int p = first; p < (std::min)( points, first + BATCH ); p++ ) {
					Random random = { (uint32_t) p * 2654435761U + 12345U };
					Light( g_points[p], rays, random, &light[p * 4] );
				}
			}
		} );
	for ( std::thread& thread : threads ) thread.join();

	FILE* out = fopen( words[2], "wb" );
	if ( !out ) return 1;
	fwrite( light.data(), 16, points, out );
	fclose( out );
	return 0;
}
