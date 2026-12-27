#pragma once

#include <stdint.h>

#include <memory>
#include <string>
#include <vector>


struct LevelPlace;


// A custom level : one of the game's levels with objects taken out and pieces of our own
// put in. It's a text file, one thing per line, # for comments :
//
//	name        Pusca's climb
//	author      Willster                    who made it (may be left out)
//	base        CFD2FE10                    the game's level (its CRC)
//	remove      EIPusca EIPuscaMinion       these classes' objects aren't made
//	start       x y z turn                  where Harry starts (turn : degrees, 0 faces +Y)
//	fall        z                           below this height, back to the last checkpoint
//	model       crate 042B3759              a short name for one of the game's models
//	piece       crate x y z turn            a solid piece, then maybe :
//	            tilt pitch roll             (degrees)
//	            move dx dy dz seconds       goes that far and back, over and over
//	            spin seconds                a full turn in that long (negative : clockwise)
//	            orbit radius seconds        circles round its place, flat (negative seconds : clockwise)
//	            wheel radius seconds        the same upright, along its turn, like a Ferris wheel's seat
//	            blink there gone            there for so many seconds, gone for so many, over and over
//	            crumble holds gone          gives way that long after Harry steps on it, and comes back
//	            phase 0..1                  how far into all that it is at first (not crumble)
//	            loop                        that move starts over instead of coming back, faster and
//	                                        faster (or steady) : something that falls again and again
//	            deadly                      touching it is like falling
//	            hurts                       touching it costs him a heart and throws him back
//	            freezes                     touching it costs him a heart and puts him in a block of ice,
//	                                        that falls down where he stood a moment before
//	            crushes                     solid, and like falling only when it comes down on him
//	            shield                      his shield, held over his head, keeps it off him
//	            aside                       not part of the route (which is the pieces in their order)
//	            swing degrees seconds       from side to side round its own middle, like a pendulum
//	            when <signal>               its move is only once that has happened, one way, and it
//	                                        stays there (up to 3 of them : all have to). Without a
//	                                        move it isn't there before
//	            from <signal>               it isn't there before that has happened, whatever else it does
//	            until <signal>              it isn't there any more once that has happened
//	            after seconds               that long after the signal (the when's, or the until's without one, or
//	                                        the from's without either)
//	            flies x y z floor           once its from has happened it's thrown that way (units a second), turns
//	                                        over, falls to that height, lies there a moment and is gone
//	            steady                      that move at one speed (or it's slower towards both ends)
//	            gathers share seconds       a steady one that begins at that share of its speed (0 to 1), and is only up
//	                                        to it after so many seconds : something that begins to roll
//	            chases close times past     that move (a steady one) goes faster the farther he is ahead of it : up to so
//	                                        many times as fast, once he's twice as far as close. Not before he's as far as
//	                                        past from where it began
//	            spent                       deadly only on its way there : once that move is over it's just solid
//	            rolls radius                turns over as it goes, like a ball that big
//	            gives <signal>              stepping on it (or taking it) makes that happen
//	            by <what>                   only being hit by this does : sling, torch, tnt, smash (the
//	                                        smash strike, on it) or strike (any of his blows)
//	            take                        touching it takes it away
//	            treasure                    the same, and they're counted : the level's secrets
//	            grab                        it's taken with his hand (the right stick), not by a touch
//	            say <text>                  shown when it's stepped on or taken (the rest of the line). An @
//	                                        in it is how many with that same text he has by now
//	checkpoint  x y z turn                  a flag : falling brings Harry back to the last one, then maybe :
//	            fall z                      the fall height from this flag on (a tower : falling
//	                                        onto the floors below counts too)
//	            when <signal>               it's only there once that has happened
//	            quiet                       no flag is seen and nothing is heard : for where a level goes on
//	                                        in a way its next flag has to know of, as down a shaft
//	            room x y z x y z            being anywhere in that box is as good as touching it. A
//	                                        level that goes down needs it : who misses a flag would
//	                                        still have the fall height of the one before
//	finish      x y z turn                  the last flag, then maybe fall z and when <signal>, as above,
//	                                        and gives <signal> : reaching it makes that happen (other music,
//	                                        for instance). Once he has, that's where falling brings him back
//	sky         r g b                       the color behind everything (0 to 255 each)
//	far         distance                    how far one sees
//	zone        <signal> x y z x y z        a box : being in it makes that happen, then maybe
//	                                        when <signal> (only from then on), say <text>
//	signal      <signal>                    more about one, then :
//	            lasts seconds               it's over that long after he left the plate or the box
//	            when <signal>               it happens by itself once that has, and stays (up to 3 of them : all at once)
//	            again                       it's over when he's brought back to a flag. Then maybe until <signal> :
//	                                        not any more once that has happened
//	fog         r g b distance              everything fades to that color, wholly so far away
//	music       <CRC>                       what plays (one of the game's streams), then maybe called <text>, as a mood
//	water       x y z wide deep             the game's own water, its middle there : he swims in it, or
//	                                        crosses it on the raft. Then maybe :
//	            deadly                      it's under current : who swims in it is flipped up into the air
//	                                        and lands at his last flag, a heart poorer
//	            kind 0..9                   how it looks, as the game's own (0 : temple pools, 6 : jungle)
//	            lit <level> <water>         the light on it is that of one of the game's own waters : its level's
//	                                        CRC and its id (left out : full light everywhere)
//	vine        x y z                       one of the game's vines, hung up there : 25 long, he swings and climbs on it.
//	                                        Then maybe look 0..2 : green, or two others of the game's
//	lever       x y z turn gives <signal>   one of the game's levers, its foot there : he goes up to it and flips it with
//	                                        the right stick. The signal is there as long as it's flipped, and he can flip
//	                                        it back. (Turn 0 : he stands south of it or north of it.) Then maybe :
//	            until <signal>              it can't be flipped any more once that has happened
//	            metal                       the other one the game has
//	mood        x y z x y z r g b distance  the fog in a box. The last one he's in counts. Then maybe :
//	            <CRC>                       its music (first)
//	            when <signal>               it's only there once that has happened
//	            called <text>               its name, for the music tool (LevelMusic.h; the rest of the line)
//	place       <base 64>                   the level's own ground and walls, instead of the base's :
//	                                        LevelPlace.h, in as many lines as it takes, in order
//	effect      <CRC> x y z                 one of the game's particle effects, there, then maybe :
//	            turn pitch roll             (after the word turn, degrees)
//	            when <signal>               only from then on
//	            after seconds               that long after it
//	            for seconds                 and only so long
//	            until <signal>              not any more once that has happened
//	shot        <signal> x y z x y z seconds   when that happens (one+another, up to 3 : all) the camera shows it, once : from there, looking
//	                                        there. Harry stands still meanwhile, what's deadly and waited for a
//	                                        signal does too, and nothing touches him. Then maybe :
//	            after seconds               only that long after it
//	            to x y z                    the camera goes there meanwhile
//	            then <signal>               happens when it's over (at once, if he has seen it before)
//	thrower     <what> x y z dx dy dz seconds   throws one of the game's things that way, every so often, for
//	                                        his shield : melon or coconut. It takes no heart, but throws him back if he
//	                                        hasn't the shield up. Then maybe :
//	            phase 0..1                  how far into that it is at first
//	            uneven 0..1                 not like a clock : each up to that much of its time late (everyone's the same)
//	            seeks high                  and one at the right time for him who runs under it without his shield (high :
//	                                        how far over the floor it is)
//	            when <signal>               only once that has happened (up to 3 of them : all have to)
//	            after seconds               that long after it
//	closeup     x y z x y z distance        in that box the camera follows him no farther off than that
//	own         door 3                      a short name for the place's third model
//	dome        sky                         the one that's the sky : seen from its middle, 400 away. A sky can be made of
//	                                        up to 12, each drawn over those before it. Then maybe one of :
//	            sways degrees seconds       it turns that far to and fro, and is back in so long (clouds)
//	            twinkles                    it's gone for a blink now and then (the light some stars have more than others)
//	            falls seconds from to       a falling star, every so many seconds or so, between those two directions
//	                                        (degrees, 0 : along X). Its head is at 400 0 0, and its tail goes along +Y
//
// A signal is a word, and happens for one player only (the others have their own doors).
//
// Distances are the game's units (Harry is about 5.5 tall), Z is up. Pieces keep their
// model's own size : no platform in the game is scaled, and one that is gets a broken box.

static const int MAX_PIECES      = 1000;
static const int MAX_MODELS      = 500;
static const int MAX_SKIES       = 12;
static const int MAX_CHECKPOINTS = 100;
static const int MAX_REMOVED     = 200;
static const int MAX_SIGNALS     = 100;
static const int MAX_ZONES       = 200;
static const int MAX_MOODS       = 100;
static const int MAX_WHENS       = 3;
static const int MAX_WATERS      = 16;
static const int MAX_VINES       = 16;
static const int VINE_LOOKS      = 3;
static const int MAX_LEVERS      = 16;
static const int MAX_EFFECTS     = 200;
static const int MAX_SHOTS       = 30;
static const int MAX_THROWERS    = 60;
static const int MAX_CLOSEUPS    = 30;
static const int MAX_SAID        = 79;    // Characters.
static const int MAX_LEVEL_NAME  = 63, MAX_LEVEL_AUTHOR = 31;   // Characters; longer is cut short.
static const uint32_t MAX_LEVEL_SIZE = 3 * 1024 * 1024;          // Bytes, of the whole file.

	/// What a piece can be hit by to give its signal.
enum HitBy { HIT_NOTHING, HIT_SLING, HIT_TORCH, HIT_TNT, HIT_SMASH, HIT_STRIKE };

struct LevelPiece
{
	uint32_t model;
	float    position[3];
	float    turn, pitch, roll;   // Degrees.
	float    move[3], moveSeconds;   // 0 seconds : it stays put.
	float    spinSeconds;            // 0 : it doesn't.
	float    circleRadius, circleSeconds;   // Its orbit or wheel. 0 seconds : none.
	bool     upright;                // A wheel.
	float    thereSeconds, goneSeconds;     // Its blink. 0 : always there.
	float    holdsSeconds, backSeconds;     // Crumbles. 0 : it holds.
	float    phase;
	bool     loops;                  // Its move starts over.
	bool     deadly, hurts, freezes, crushes;
	bool     shielded;               // His shield stops it.
	bool     aside;                  // Not on the way from one flag to the next (for the tools and tests).
	int      own;                    // Which of the place's models it is (from 1). 0 : the game's.
	float    swingDegrees, swingSeconds;    // 0 seconds : it doesn't.
	int      when[MAX_WHENS], whens;        // Signals, by number.
	int      from, until, gives;            // -1 : none.
	float    afterSeconds;
	bool     steady;
	float    gathersFrom, gathersSeconds;   // The share of its speed it begins at, and how long until it has all of it. 0 seconds : at once.
	float    chasesFrom, chasesTimes, chasesPast;   // It hurries once he's that far ahead, up to so many times as fast. Times 0 : it doesn't.
	bool     spent;                  // It harms nobody any more once its move is over.
	float    rollRadius;             // 0 : it doesn't.
	bool     flies;                  // Thrown, once its from has happened.
	float    flight[3], floor;       // How fast at first, and the height it falls to.
	bool     taken, treasure;        // (A treasure is taken too.)
	bool     grabbed;                // Taken by hand.
	HitBy    by;                     // HIT_NOTHING : it's stepped on.
	std::string says;

	bool Harms() const   { return deadly || hurts || freezes; }          // A touch does.
	bool Waits() const   { return whens > 0; }
	bool Goes() const    { return Waits() && moveSeconds != 0.0F; }      // Once, when its signals say so.
	bool Travels() const { return (moveSeconds != 0.0F && !Waits()) || circleSeconds != 0.0F; }
	bool Moves() const   { return Travels() || Goes() || flies || spinSeconds != 0.0F || swingSeconds != 0.0F; }
	bool Vanishes() const { return goneSeconds != 0.0F || holdsSeconds != 0.0F; }
	bool Appears() const { return (Waits() && moveSeconds == 0.0F) || from >= 0 || until >= 0 || taken; }   // Or goes away, by the signals.
};

struct LevelBox
{
	float low[3], high[3];

	bool Has( const float at[3] ) const
	{
		for ( int i = 0; i < 3; i++ )
			if ( at[i] < low[i] || at[i] > high[i] ) return false;
		return true;
	}
};

struct LevelSignal
{
	std::string name;
	float lasts;             // Seconds. 0 : for good.
	bool  again;
	int   againUntil;        // A signal (-1 : none).
	int   when[MAX_WHENS], whens;   // It happens by itself once these all have.
};

struct LevelZone
{
	LevelBox    box;
	int         signal;
	std::string says;
	int         waits;   // It only counts once this has happened (-1 : always).
};

struct LevelFog
{
	float color[3];          // 0 to 1.
	float distance;          // 0 : none.
};

struct LevelSky
{
	int   model;                     // Which of the place's (from 1).
	float swaysBy, swaySeconds;      // Degrees. 0 : it doesn't.
	bool  twinkles;
	float fallsEvery, from, to;      // Seconds, and degrees. 0 : it isn't a falling star.
};

struct LevelMood
{
	LevelBox box;
	LevelFog fog;
	uint32_t music;          // 0 : whatever plays.
	int      waits;          // It's only there once this has happened (-1 : always).
	std::string called;
};

struct LevelWater
{
	float position[3];
	float size[2];           // Along X and Y.
	bool  deadly;
	int   kind;              // The game's.
	uint32_t litAs[2];       // The game's level and water it has the light of (0 : none).
};

struct LevelVine
{
	float position[3];       // Its top.
	int   look;
};

struct LevelLever
{
	float position[3];       // Its foot.
	float turn;              // Degrees.
	int   gives, until;      // Signals (until -1 : none).
	bool  metal;
};

struct LevelEffect
{
	uint32_t type;
	float    position[3];
	float    turn, pitch, roll;        // Degrees.
	int      when, until;              // Signals (-1 : none).
	float    afterSeconds, forSeconds; // For 0 : for good.
};

struct LevelShot
{
	int   signal[MAX_WHENS], then;     // -1 : none.
	float eye[3], target[3], to[3];    // To : where the camera is in the end.
	float seconds, afterSeconds;
};

struct LevelThrower
{
	uint32_t type;                     // A projectile's.
	float    position[3], way[3];
	float    seconds, phase, uneven;
	float    seeksFrom;                // How high over the floor it is. 0 : it doesn't seek him.
	int      when[MAX_WHENS], whens;   // Signals.
	float    afterSeconds;
};

struct LevelCloseup
{
	LevelBox box;
	float    distance;
};

struct LevelFlag
{
	float position[3];
	float turn;
};

struct CustomLevel
{
	char     name[MAX_LEVEL_NAME + 1];
	char     author[MAX_LEVEL_AUTHOR + 1];   // Empty : it doesn't say.
	uint32_t base;
	std::string text;    // The whole file, as it's read : no '\r' (git may add them).
	uint32_t hash;       // The text's CRC : the same level for everyone in the room.
	std::vector<uint32_t> removed;   // Class name CRCs.
	LevelFlag start;
	float    fall;
	std::vector<LevelPiece> pieces;
	std::vector<LevelFlag>  checkpoints;
	std::vector<float>      falls;   // Each checkpoint's fall height, once it's the last one grabbed.
	std::vector<int>        waits;   // The signal each is only there after (-1 : none).
	std::vector<bool>       quiet;   // Those that aren't shown.
	std::vector<LevelBox>   rooms;   // Where he counts as having touched it (nowhere : low above high).
	bool      hasFinish;
	LevelFlag finish;
	int       finishWaits;                     // The same for the finish...
	int       finishGives;                     // ...the signal it gives (-1 : none)...
	float     finishFall;                      // ...and its fall height.
	std::shared_ptr<const LevelPlace> place;   // None : the base's own.
	bool      hasSky;
	float     sky[3];                          // 0 to 1.
	float     farPlane;                        // 0 : the game's.
	LevelFog  fog;
	uint32_t  music;                           // 0 : none.
	std::string musicCalled;                   // Where it plays : anywhere without a mood of its own.
	std::vector<LevelSky>    skies;            // The first is the farthest. None : the base's own.
	std::vector<LevelSignal> signals;
	std::vector<LevelZone>   zones;
	std::vector<LevelMood>   moods;
	std::vector<LevelWater>  waters;
	std::vector<LevelVine>   vines;
	std::vector<LevelLever>  levers;
	std::vector<LevelEffect>  effects;
	std::vector<LevelShot>    shots;
	std::vector<LevelThrower> throwers;
	std::vector<LevelCloseup> closeups;
	int       treasures;                       // How many there are to find.
	bool      freezes;                         // One of the pieces does.
};

	/// Reads a level file. False : error says what's wrong and on which line.
bool ReadLevelFile( const char* path, CustomLevel& out, char* error, int errorSize );

	/// The same for a file's text. It may come from another player : nothing in it is
	/// believed (LevelLibrary.h has the checks a file we were sent has to pass as well).
bool ReadLevelText( const std::string& text, CustomLevel& out, char* error, int errorSize );

	/// A name to show : what our fonts have (printable ASCII), at most size - 1 of it.
void CleanLevelName( const char* in, int length, char* out, int size );

	/// The CRC the game gives a name (its classes, for instance).
uint32_t NameCRC( const char* name, int length = -1 );

	/// What the game knows one of a place's own models by (from 1; 0 : its ground). In capitals :
	/// that's how it makes a CRC of a name.
void PlaceModelName( uint32_t levelHash, int model, char* name, int size );
uint32_t PlaceModelCRC( uint32_t levelHash, int model );
