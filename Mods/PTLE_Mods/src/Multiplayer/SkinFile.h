#pragma once

#include <stdint.h>


// The renderer and the download checks must accept the same SKN1 geometry.
namespace SkinFile
{
	struct Point { float x, y, z; };

	// Matches the little-endian layout written by scout.py.
	struct WeightedCorner
	{
		Point rest;
		float u, v;
		uint8_t bones[4];
		float weights[4];
	};
	static_assert( sizeof(WeightedCorner) == 40, "Unexpected skin layout" );

	static const int MAX_CORNERS = 30000;
	static const int TEXTURE_BYTES = 512 * 512 * 4;
	static const int MAX_BYTES = 8 + MAX_CORNERS * sizeof(WeightedCorner) + TEXTURE_BYTES;
	static const int MIN_BYTES = 8 + 3 * sizeof(WeightedCorner) + TEXTURE_BYTES;

	static inline bool ValidCount( uint32_t count )
	{
		return count && count <= MAX_CORNERS && count % 3 == 0;
	}

	// Returns zero on invalid data. Positive range checks reject NaNs too.
	static inline int Influences( const WeightedCorner& c )
	{
		if ( !(c.rest.x >= -12 && c.rest.x <= 12 && c.rest.y >= -12 && c.rest.y <= 12 &&
			c.rest.z >= -12 && c.rest.z <= 12) ) return 0;
		if ( !(c.u >= 0 && c.u <= 1 && c.v >= 0 && c.v <= 1) ) return 0;
		float sum = 0;
		int influences = 0;
		for ( int j = 0; j < 4; j++ ) {
			if ( c.bones[j] >= 76 || !(c.weights[j] >= 0 && c.weights[j] <= 1) ) return 0;
			sum += c.weights[j];
			if ( c.weights[j] > 0 ) influences++;
		}
		return sum - 1 >= -0.0001F && sum - 1 <= 0.0001F ? influences : 0;
	}
}
