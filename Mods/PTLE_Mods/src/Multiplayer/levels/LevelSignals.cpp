#include "LevelSignals.h"

#include "LevelFile.h"
#include "Multiplayer.h"

#include "ptle/EIHarry.h"

#include <string.h>

#include <Windows.h>


struct SignalState
{
	bool     on;
	uint32_t since, last;   // GetTickCount : when it began, and when it was last given.
};

static SignalState g_signals[MAX_SIGNALS];


void ForgetSignals()
{
	memset( g_signals, 0, sizeof(g_signals) );
}

void ForgetRepeatedSignals( const CustomLevel& level )
{
	for ( size_t i = 0; i < level.signals.size(); i++ )
		if ( IsRepeated( level, (int) i ) ) g_signals[i].on = false;
}

bool IsRepeated( const CustomLevel& level, int signal )
{
	const LevelSignal& s = level.signals[signal];
	return s.again && (s.againUntil < 0 || !SignalIsOn( s.againUntil ));
}

bool GiveSignal( int signal )
{
	SignalState& s = g_signals[signal];
	const uint32_t now = GetTickCount();
	const bool isNew = !s.on;
	if ( isNew ) s.since = now;
	s.on   = true;
	s.last = now;
	return isNew;
}

void TakeSignalBack( int signal )
{
	g_signals[signal].on = false;
}

bool SignalIsOn( int signal )
{
	return g_signals[signal].on;
}

float SignalAge( int signal )
{
	const SignalState& s = g_signals[signal];
	return s.on ? (GetTickCount() - s.since) / 1000.0F : -1.0F;
}

bool SignalsEnd( const LevelPiece& piece )
{
	if ( piece.until < 0 ) return false;
	const SignalState& s = g_signals[piece.until];
	const uint32_t after = piece.whens ? 0 : (uint32_t) (piece.afterSeconds * 1000.0F);
	return s.on && GetTickCount() - s.since >= after;
}

bool SignalsLetGo( const LevelPiece& piece )
{
	return SignalsLetGo( piece.when, piece.whens, piece.afterSeconds );
}

bool SignalsLetGo( const int* when, int whens, float afterSeconds )
{
	const uint32_t now = GetTickCount(), after = (uint32_t) (afterSeconds * 1000.0F);
	for ( int i = 0; i < whens; i++ ) {
		const SignalState& s = g_signals[when[i]];
		if ( !s.on || now - s.since < after ) return false;
	}
	return true;
}

void SignalsTick( const CustomLevel& level, EIHarry* harry )
{
	const uint32_t now = GetTickCount();
	for ( size_t i = 0; i < level.signals.size(); i++ ) {
		const uint32_t lasts = (uint32_t) (level.signals[i].lasts * 1000.0F);
		if ( lasts && now - g_signals[i].last > lasts ) g_signals[i].on = false;
		const LevelSignal& s = level.signals[i];
		if ( !s.whens || !SignalsLetGo( s.when, s.whens, 0.0F ) || !GiveSignal( (int) i ) ) continue;
		mp_log( "[LV] Signal \"%s\" : all it waits for has happened.\n", s.name.c_str() );
	}
	for ( const LevelZone& zone : level.zones ) {
		if ( zone.waits >= 0 && !SignalIsOn( zone.waits ) ) continue;
		if ( !zone.box.Has( &harry->m_position.x ) || !GiveSignal( zone.signal ) ) continue;
		mp_log( "[LV] Signal \"%s\" : he's in its box.\n", level.signals[zone.signal].name.c_str() );
		if ( !zone.says.empty() ) Toast( "%s", zone.says.c_str() );
	}
}
