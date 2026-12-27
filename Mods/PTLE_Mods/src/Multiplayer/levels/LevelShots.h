#pragma once


class EIHarry;
class Vector3f;
struct CustomLevel;


// Short looks at what has just happened somewhere else : a gate that opens, a boulder that comes
// loose (LevelFile.h : shot). The camera is there for a moment, in wide screen as in the game's
// own cutscenes, Harry stands still and nothing touches him, and the button that skips those skips it.
// Each is only shown once : who comes back to a flag has seen it.

	/// None has been shown. (He starts over.)
void ForgetShown();

	/// Every tick, after the signals : begins those whose signal has just come, and ends them.
void LevelShotsTick( const CustomLevel& level );

	/// Is one shown now ? From any thread.
bool LevelShotShown();

	/// Where the camera is for it, and what it looks at. False : there's none. From any thread.
bool LevelShotCamera( Vector3f* eye, Vector3f* target );

	/// It's over at once (another level loads).
void EndLevelShot();
