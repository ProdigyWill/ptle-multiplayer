#pragma once

#include <stdint.h>
#include <string.h>

#include <vector>


// What the game loads, from memory instead of its own files. It has two kinds of them : files
// (vtable of 5 : read, write, seek, tell), and streams (0x8B0FC4) that read one. A level is
// read from a stream, a model from a file that the game makes a stream of itself.

class GameStream
{
public:
	virtual ~GameStream() { }
	virtual void Unknown1() { }
	virtual void Read( void* out, int size ) = 0;   // Into 0 : skips.
	virtual void Write( const void*, int ) { }
	virtual int  Unknown4() { return 0; }

	// While it reads a file's objects the game keeps their table here (0x6EAEE0) : nothing of
	// ours may be in its place.
	void* m_objects = 0;
};

class GameFile
{
public:
	virtual ~GameFile() { }
	virtual int Read( void* out, int size ) = 0;      // Returns how much.
	virtual int Write( const void*, int ) { return 0; }
	virtual int Seek( int to, int from ) = 0;         // From : 0 the start, 1 where it is. Returns 0.
	virtual int Tell() = 0;
};

class MemoryStream : public GameStream
{
public:
	std::vector<uint8_t> m_data;
	size_t m_at = 0;

	virtual void Read( void* out, int size )
	{
		const size_t left = m_data.size() - m_at;
		const size_t n = (size_t) size < left ? size : left;
		if ( out ) {
			memset( out, 0, size );
			if ( n ) memcpy( out, &m_data[m_at], n );
		}
		m_at += n;
	}

	void Add( const void* what, size_t size )
	{
		m_data.insert( m_data.end(), (const uint8_t*) what, (const uint8_t*) what + size );
	}

	template<typename T> void Add( const T& value ) { Add( &value, sizeof(T) ); }
};

// A stream's data, as a file.
class MemoryFile : public GameFile
{
public:
	MemoryStream& m_stream;

	MemoryFile( MemoryStream& stream ) : m_stream( stream ) { }

	virtual int Read( void* out, int size )
	{
		const size_t from = m_stream.m_at;
		m_stream.Read( out, size );
		return (int) (m_stream.m_at - from);
	}

	virtual int Seek( int to, int from )
	{
		const size_t at = from == 1 ? m_stream.m_at + to : to;
		if ( from > 1 || at > m_stream.m_data.size() ) return -1;
		m_stream.m_at = at;
		return 0;
	}

	virtual int Tell() { return (int) m_stream.m_at; }
};
