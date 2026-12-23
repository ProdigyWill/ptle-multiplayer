#pragma once


struct CustomLevel;


// A level's objects, as the game reads them while it loads the level. For a custom level
// the list is changed on the way : objects taken out, ours added. The game then makes them
// all itself, so our pieces are real platforms, and its own files are never touched.

	/// The custom level the next loads are for (0 : the game's levels as they are).
	/// Kept by the caller for as long as it's set.
void SetLevelObjects( const CustomLevel* level );

	/// The id of piece number index's object in the level (Gizmod's getLevel()'s m_entitiesByID).
unsigned int PieceID( int index );

	/// A rotation as the game's objects keep it : about X (pitch), Y (roll), then Z (turn), degrees.
void Quaternion( float turn, float pitch, float roll, float out[4] );

void InstallLevelObjectHooks();
