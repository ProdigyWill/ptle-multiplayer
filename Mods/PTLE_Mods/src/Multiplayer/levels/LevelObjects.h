#pragma once

#include <stdint.h>


class EInstance;
class ERLevel;
struct CustomLevel;
struct LevelWater;


// A level's objects, as the game reads them while it loads the level. For a custom level
// the list is changed on the way : objects taken out, ours added. The game then makes them
// all itself, so our pieces are real platforms, and its own files are never touched.

	/// The id of piece number index's object in the level (Gizmod's getLevel()'s m_entitiesByID).
unsigned int PieceID( int index );

	/// One of the level's objects, by its id. 0 : it isn't there.
EInstance* FindObject( ERLevel* level, unsigned int id );

	/// The level's own water that has this id in the game. 0 : it's none of them.
const LevelWater* FindWater( const CustomLevel& level, uint32_t id );

	/// A rotation as the game's objects keep it : about X (pitch), Y (roll), then Z (turn), degrees.
void Quaternion( float turn, float pitch, float roll, float out[4] );

	/// How many levels were loaded so far, the game's own too. The only sure sign of a new one :
	/// a custom level has the CRC of the level it's built on, and the game puts it at the same
	/// address as the one before.
extern volatile long g_levelsLoaded;

	/// Is the game's code still calling that function there ? False : the log says so.
bool IsCallTo( uint32_t at, const void* function );

void InstallLevelObjectHooks();

	/// All that a custom level can't do without is there : its objects, its place, and what keeps its hearts
	/// and items out of Harry's save. False : another mod is in the way, and there are no custom levels.
bool CustomLevelsWork();
