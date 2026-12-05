#pragma once

// A remote player : the snapshots received from them, and which one to show now.
//
// Snapshots are shown a fixed delay behind the newest one received (the playback
// delay), so late, lost or reordered packets don't make the puppet stutter. The
// playback clock runs on this computer's clock and is only nudged towards
// "newest - delay", so the two computers' clocks never need to agree.
//
// Between two snapshots, the puppet is shown blended from one to the next, so it
// moves smoothly at any frame rate however few snapshots per second arrive.

#include "net/snapshot.h"


// The "Auto" playback delay : never shorter than this (two snapshot intervals, so one
// lost snapshot doesn't stop the puppet)...
static const int AUTO_DELAY_MIN_MS = 80;
// ...nor longer. Note : a player shown further behind than this can't be chased (hide
// and seek), so when their snapshots come later still, their puppet stops on the last
// one and jumps ahead when the next comes, rather than being shown seconds late. The
// fixed choices (F1) go up to 3 s, for those who'd rather watch them move smoothly.
static const int AUTO_DELAY_MAX_MS = 500;


class RemotePlayer
{
public:
	RemotePlayer() { Reset(); }

	void Reset();

	// A snapshot that arrived, with its packet's sequence number, when it was read (ms,
	// this computer). timely : read as it came; false when this computer stalled (a
	// level loading, the game paused) and packets piled up, so they don't count as late.
	void Add( const PlayerSnapshot& s, uint32_t sequence, uint32_t nowMs, bool timely );

	// This computer stopped reading for a while (the game paused, a level loading). The
	// next snapshot isn't measured as late : it may only have waited on our side. (Add's
	// timely covers snapshots read after the stall; this, the stall with none coming.)
	void Stalled();

	// Moves the playback clock to now (ms, this computer) and returns the snapshot
	// to show (blended between the two around the playback time), or 0 if there's
	// none yet. Valid until the next Add() or Update().
	const PlayerSnapshot* Update( uint32_t nowMs, int delayMs );

	// The playback delay this player's connection needs (ms), for the "Auto" choice :
	// enough that a new snapshot comes before the last one runs out, so the puppet
	// doesn't stop and start. It goes up as soon as snapshots come later, and comes
	// back down slowly once they've been on time for a while.
	int AutoDelayMs( uint32_t nowMs );

	// Stats.
	uint32_t received;     // Packets kept.
	uint32_t late;         // Arrived after their time was shown : dropped.
	uint32_t reordered;    // Arrived after a newer one.
	uint32_t blended;      // Updates that blended two snapshots.
	uint32_t held;         // Updates with no newer snapshot to blend to (the delay is too short).
	uint32_t Lost() const; // Sequence numbers never received (so far).

private:
	static const int SIZE = 256;   // 4 s at 60 snapshots per second.

	struct Slot
	{
		bool valid;
		uint32_t sequence;
		PlayerSnapshot snapshot;
	};

	Slot m_slots[SIZE];
	bool m_any;
	uint32_t m_firstSequence;
	uint32_t m_newestSequence;
	uint32_t m_newestTime;
	uint32_t m_shownSequence;
	bool m_clockStarted;
	double m_playTime;       // Sender's time being shown.
	uint32_t m_lastNow;
	PlayerSnapshot m_blend;

	// For AutoDelayMs : how late the newest snapshots came, the worst in each of the
	// last few seconds, and the delay chosen from them.
	static const int LATE_SECONDS = 10;
	bool m_lateFrom;                  // A newest snapshot to measure the next one from.
	uint32_t m_lateFromTime;          // Its time (the sender's clock)...
	uint32_t m_lateFromArrival;       // ...and when it was read (ours).
	int m_worstLate[LATE_SECONDS];    // The worst lateness (ms) in each second...
	uint32_t m_lateSecond[LATE_SECONDS];   // ...of these (nowMs / 1000).
	double m_autoDelay;               // ms (a fraction : it comes down a little each tick).
	uint32_t m_autoCalmSince;         // The delay hasn't needed to go up since then.
	uint32_t m_autoLastNow;
};
