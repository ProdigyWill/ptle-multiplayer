#pragma once

// How packets leave and arrive. Used by one thread at a time (NetLock, in Network.cpp),
// except where it says otherwise : reading PlayerId(), Refusal() or RoundTripMs() is fine from any.

#include <stdint.h>


// Milliseconds on a steady clock (the snapshots' timestamps).
uint32_t NetNowMs();

// Where the network code logs (set by the plugin).
extern void (*g_netLog)( const char* fmt, ... );


class Transport
{
public:
	virtual ~Transport() {}

	// Sends one packet to the other players (unreliable, like UDP).
	virtual void Send( const uint8_t* data, int length ) = 0;

	// Next packet that arrived : its length, or 0 when there's none.
	virtual int Receive( uint8_t* buffer, int capacity ) = 0;

	// Called every tick (joining, keep-alive...).
	virtual void Update() {}

	// Whether the server can send a packet to one player only (skin transfers).
	virtual bool RoutesSkins() const { return false; }

	// Our player id, or -1 while not in a room yet.
	virtual int PlayerId() const = 0;

	// Why the server turned us down (protocol.h, REJECT_*), or 0. It's asked again now and then.
	virtual int Refusal() const { return 0; }

	// Round trip to the server (ms), or -1 if unknown.
	virtual int RoundTripMs() const { return -1; }

	// True if every packet we send also comes back to us (the puppet shows us).
	virtual bool Echoes() const = 0;

	// Tells the server we leave (the game is closing, or another room), so the others
	// drop our puppet at once. Safe from any thread; only the first call sends.
	virtual void Leave() {}

	// False while another thread still uses it (looking up the server's address) :
	// not to be deleted yet. Leave() makes that thread stop.
	virtual bool CanDelete() const { return true; }
};

// Network conditions to simulate on top of the transport.
struct NetSimulation
{
	int latencyMs;   // One way.
	int jitterMs;    // Each packet gets a random extra 0 .. jitterMs (so they can arrive out of order).
	float loss;      // Fraction of packets dropped (0 .. 1).
};

// Every packet sent comes back to us (as if the server echoed it), after the
// simulated delay : the puppet then replays the local player through the network
// code. Testing without a server.
Transport* CreateLoopbackTransport( const NetSimulation& sim );

// Through the relay server (server/relay.py) : joins the room, then exchanges
// packets with its other players. echo : the server sends ours back too (testing
// alone over the internet). server : "host:port".
Transport* CreateUdpTransport( const char* server, const char* room, const char* name, bool echo );
