#pragma once


class EIHarry;
class Vector3f;
struct CustomLevel;


// In a level with a place of its own the game's camera sometimes ends up behind a wall, or behind a
// door that's shut (a piece : the camera goes through those). One sees everything from there, as
// walls are only drawn from their front. So it's brought back in, towards Harry.

	/// Every tick : where Harry is, and which doors are shut.
void LevelCameraTick( const CustomLevel& level, EIHarry* harry );

	/// How much room there is over that place, up to most.
float RoomOver( const Vector3f& place, float most );

	/// Another level, or none : the camera is the game's own again.
void ForgetCameraWalls();

	/// Moves the camera in, if it's somewhere it shouldn't be (true : it was). From any thread.
bool KeepCameraIn( Vector3f* eye );
