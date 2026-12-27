#pragma once

#include <stdint.h>

#include <vector>


	/// Unpacks raw deflate data (RFC 1951, what zlib makes without its header). It may come
	/// from another player : false if anything is wrong with it, or if it's over most bytes.
bool Inflate( const uint8_t* data, size_t size, size_t most, std::vector<uint8_t>& out );
