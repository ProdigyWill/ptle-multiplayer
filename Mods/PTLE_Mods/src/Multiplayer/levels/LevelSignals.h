#pragma once


class EIHarry;
struct CustomLevel;
struct LevelPiece;


// What has happened in a custom level so far : plates stepped on, boxes he has been in, things
// taken (LevelFile.h : signal, zone, gives, when). It's all our own Harry's : each player has his
// own doors and treasures.

	/// Nothing has. (He starts over.)
void ForgetSignals();

	/// He's back at a flag : what's to happen again is forgotten.
void ForgetRepeatedSignals( const CustomLevel& level );

	/// Whether that's one of them (some are only until something else has happened).
bool IsRepeated( const CustomLevel& level, int signal );

	/// Every tick, before the pieces move : the boxes he's in, and what's over.
void SignalsTick( const CustomLevel& level, EIHarry* harry );

	/// It happens, or goes on happening. True : it hadn't yet.
bool GiveSignal( int signal );

	/// It isn't so any more.
void TakeSignalBack( int signal );

bool SignalIsOn( int signal );

	/// For how many seconds it has been. -1 : it isn't.
float SignalAge( int signal );

	/// What takes a piece away has happened, long enough ago.
bool SignalsEnd( const LevelPiece& piece );

	/// All a piece waits for has happened, long enough ago.
bool SignalsLetGo( const LevelPiece& piece );
bool SignalsLetGo( const int* when, int whens, float afterSeconds );
