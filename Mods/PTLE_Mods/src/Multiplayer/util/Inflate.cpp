#include "Inflate.h"

#include <string.h>


static const int MAX_BITS    = 15;    // Of a code.
static const int LENGTHS     = 286;   // Literals, the end and lengths.
static const int DISTANCES   = 30;
static const int END_OF_BLOCK = 256;

// The data, bit by bit.
struct Bits
{
	const uint8_t* data;
	size_t   size, at;
	uint32_t held;
	int      count;
	bool     bad;        // Read past its end : the rest are zeros.

	int Take( int n )
	{
		while ( count < n ) {
			if ( at >= size ) bad = true;
			held |= (uint32_t) (at < size ? data[at] : 0) << count;
			at++;
			count += 8;
		}
		const int value = (int) (held & ((1U << n) - 1));
		held >>= n;
		count -= n;
		return value;
	}
};

// A Huffman code : how many codes there are of each length, and their symbols in order.
struct Code
{
	uint16_t counts[MAX_BITS + 1];
	uint16_t symbols[288];

	// False : more codes than fit.
	bool Make( const uint8_t* lengths, int n )
	{
		memset( counts, 0, sizeof(counts) );
		for ( int i = 0; i < n; i++ ) counts[lengths[i]]++;
		int left = 1;
		for ( int length = 1; length <= MAX_BITS; length++ ) {
			left = left * 2 - counts[length];
			if ( left < 0 ) return false;
		}
		uint16_t offsets[MAX_BITS + 1];
		offsets[1] = 0;
		for ( int length = 1; length < MAX_BITS; length++ ) offsets[length + 1] = offsets[length] + counts[length];
		for ( int i = 0; i < n; i++ )
			if ( lengths[i] ) symbols[offsets[lengths[i]]++] = (uint16_t) i;
		return true;
	}

	// The next symbol, or -1.
	int Read( Bits& bits ) const
	{
		int code = 0, first = 0, index = 0;
		for ( int length = 1; length <= MAX_BITS; length++ ) {
			code |= bits.Take( 1 );
			const int count = counts[length];
			if ( code - count < first ) return symbols[index + code - first];
			index += count;
			first = (first + count) * 2;
			code *= 2;
		}
		return -1;
	}
};

static bool ReadBlock( Bits& bits, const Code& lengths, const Code& distances, size_t most, std::vector<uint8_t>& out )
{
	static const uint16_t LENGTH_BASE[29]    = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
	static const uint8_t  LENGTH_BITS[29]    = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
	static const uint16_t DISTANCE_BASE[30]  = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
	static const uint8_t  DISTANCE_BITS[30]  = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

	for ( ;; ) {
		const int symbol = lengths.Read( bits );
		if ( symbol < 0 || bits.bad ) return false;
		if ( symbol == END_OF_BLOCK ) return true;
		if ( symbol < END_OF_BLOCK ) {
			if ( out.size() >= most ) return false;
			out.push_back( (uint8_t) symbol );
			continue;
		}
		const int l = symbol - 257;
		if ( l >= 29 ) return false;
		const int length = LENGTH_BASE[l] + bits.Take( LENGTH_BITS[l] );
		const int d = distances.Read( bits );
		if ( d < 0 || d >= DISTANCES ) return false;
		const size_t back = DISTANCE_BASE[d] + bits.Take( DISTANCE_BITS[d] );
		if ( bits.bad || back > out.size() || out.size() + length > most ) return false;
		for ( int i = 0; i < length; i++ ) {
			const uint8_t byte = out[out.size() - back];
			out.push_back( byte );
		}
	}
}

static bool ReadCodes( Bits& bits, Code& lengths, Code& distances )
{
	static const uint8_t ORDER[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };

	const int numLengths   = bits.Take( 5 ) + 257;
	const int numDistances = bits.Take( 5 ) + 1;
	const int numCodes     = bits.Take( 4 ) + 4;
	if ( numLengths > LENGTHS || numDistances > DISTANCES ) return false;

	uint8_t all[LENGTHS + DISTANCES] = { 0, };
	for ( int i = 0; i < numCodes; i++ ) all[ORDER[i]] = (uint8_t) bits.Take( 3 );
	Code code;
	if ( !code.Make( all, 19 ) ) return false;

	memset( all, 0, sizeof(all) );
	const int total = numLengths + numDistances;
	for ( int i = 0; i < total; ) {
		const int symbol = code.Read( bits );
		if ( symbol < 0 || symbol > 18 || bits.bad ) return false;
		if ( symbol < 16 ) {
			all[i++] = (uint8_t) symbol;
			continue;
		}
		if ( symbol == 16 && i == 0 ) return false;
		const uint8_t again = symbol == 16 ? all[i - 1] : 0;
		int times = symbol == 16 ? 3 + bits.Take( 2 ) : symbol == 17 ? 3 + bits.Take( 3 ) : 11 + bits.Take( 7 );
		if ( i + times > total ) return false;
		while ( times-- ) all[i++] = again;
	}
	if ( !all[END_OF_BLOCK] ) return false;
	return lengths.Make( all, numLengths ) && distances.Make( all + numLengths, numDistances );
}

static void FixedCodes( Code& lengths, Code& distances )
{
	uint8_t all[288];
	for ( int i = 0; i < 288; i++ ) all[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
	lengths.Make( all, 288 );
	memset( all, 5, DISTANCES );
	distances.Make( all, DISTANCES );
}

// A packer starts one every 16 KB or so. Empty ones could go on for very long.
static const int MOST_BLOCKS = 10000;

bool Inflate( const uint8_t* data, size_t size, size_t most, std::vector<uint8_t>& out )
{
	out.clear();
	Bits bits = { data, size, 0, 0, 0, false };
	for ( int blocks = 0; blocks < MOST_BLOCKS; blocks++ ) {
		const bool last = bits.Take( 1 ) != 0;
		const int  type = bits.Take( 2 );
		if ( type == 0 ) {   // As it is.
			bits.held = 0;
			bits.count = 0;
			const int length = bits.Take( 16 ), check = bits.Take( 16 );
			if ( bits.bad || length != (check ^ 0xFFFF) || bits.at + length > size || out.size() + length > most ) return false;
			out.insert( out.end(), data + bits.at, data + bits.at + length );
			bits.at += length;
		}
		else {
			Code lengths, distances;
			if ( type == 1 ) FixedCodes( lengths, distances );
			else if ( type != 2 || !ReadCodes( bits, lengths, distances ) ) return false;
			if ( !ReadBlock( bits, lengths, distances, most, out ) ) return false;
		}
		if ( bits.bad ) return false;
		if ( last ) return true;
	}
	return false;
}
