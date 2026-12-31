#!/usr/bin/env python3
"""PTLE multiplayer relay server.

Players join a room over UDP; each normal gameplay packet a player sends is forwarded to
the other players of the room (and back to the sender too in "echo" mode, for
testing alone). No port forwarding is needed on the players' side : they only
ever talk to this server.

Packets (see net/protocol.h) start with :
    u16 magic 'PM', u8 version, u8 type, u8 player id, u32 sequence number.

Control packets :
    JOIN    (2) client -> server : u8 flags (1 : echo), u8 name length, name,
                                   u8 room length, room. Sequence : a nonce.
    WELCOME (3) server -> client : player id in the header, u8 max players, 'SKN1' if addressed transfers are supported.
                                   Sequence : the JOIN's nonce.
    REJECT  (4) server -> client : u8 reason (1 : room full, 2 : too many players
                                   from that IP address).
    LEAVE   (5) client -> server : leaving. Server -> client : that player left.
    PING    (6) client -> server : any payload, sent back as is in a PONG (7).
Addressed packets :
    SKIN   (12) first payload byte is the target id. Route only to that
                other player in the sender's room. No file storage.
Everything else (snapshots, game modes) is forwarded, with the sender's player id
written into the header. Players silent for TIMEOUT seconds are dropped.

Limits against abuse : a UDP sender's address can be faked, so someone could join
rooms under another computer's address and have the rooms' traffic sent there.
Each IP address may only hold a few players, which bounds how much that sends.
New players are also limited, per second and in all, so a flood of joins can't
use up the server : the players already in keep playing, and new ones get in
once it stops (their game keeps sending JOIN until it gets an answer).

TODO : a real fix for faked addresses is a handshake : WELCOME carries a random
token the client must send back before anything is forwarded to it. That needs a
client change and a new protocol version.

    python3 relay.py [--port 27777] [--host 0.0.0.0]
"""

import argparse
import asyncio
import ipaddress
import logging
import random
import struct
import sys
import time

MAGIC = 0x4D50
HEADER = struct.Struct('<HBBBI')   # magic, version, type, player, sequence.

JOIN, WELCOME, REJECT, LEAVE, PING, PONG = 2, 3, 4, 5, 6, 7
CONTROL = {JOIN, WELCOME, REJECT, LEAVE, PING, PONG}
REJECT_ROOM_FULL = 1
REJECT_TOO_MANY_FROM_IP = 2
FLAG_ECHO = 1

MAX_PLAYERS = 8
SKIN = 12  # Addressed to one room member, never echoed or broadcast.
MAX_PACKET = 1400
TIMEOUT = 10.0
MAX_PACKETS_PER_SECOND = 150   # Snapshots come at the game's tick rate (60).

# Limits against abuse (see the top of this file).
MAX_PLAYERS_PER_IP = 4             # A few friends behind one router.
MAX_PLAYERS_TOTAL = 512
MAX_NEW_PLAYERS_PER_SECOND = 20
DROP_WARNING_INTERVAL = 10.0       # Seconds between "too many joins" log lines.

log = logging.getLogger('relay')


def limited(ip):
    """Whether players from this IP address count toward MAX_PLAYERS_PER_IP.
    Note : loopback doesn't, for the local test runs (many games on one computer).
    It can't be faked from the internet anyway."""
    return not ipaddress.ip_address(ip).is_loopback


class Player:
    def __init__(self, addr, room, pid, name, echo):
        self.addr = addr
        self.room = room
        self.id = pid
        self.name = name
        self.echo = echo
        self.last_seen = time.monotonic()
        self.window_start = self.last_seen
        self.window_count = 0


class BadLine:
    """Tests only (--loss, --late) : what the relay sends is lost now and then, or late, and
    so out of order too, as over a poor connection."""
    def __init__(self, transport, loss, late):
        self.transport, self.loss, self.late = transport, loss, late

    def sendto(self, data, addr):
        if random.random() < self.loss:
            return
        asyncio.get_running_loop().call_later(random.uniform(self.late / 3, self.late), self.transport.sendto, bytes(data), addr)


class Relay(asyncio.DatagramProtocol):
    def __init__(self, loss=0.0, late=0.0):
        self.transport = None
        self.loss, self.late = loss, late   # A part of all packets, and seconds (0 : a line without faults).
        self.pong_delay = 0.0   # Seconds (--pong-delay, tests : a server far away). 0 : at once.
        self.players = {}   # addr -> Player.
        self.rooms = {}     # (version, room name) -> {player id: Player}.
        self.per_ip = {}    # IP address -> number of players from it.
        # New players this second, and joins ignored since the last warning.
        self.join_window_start = time.monotonic()
        self.join_window_count = 0
        self.dropped_joins = 0
        self.drop_warning_time = float('-inf')

    def connection_made(self, transport):
        self.transport = BadLine(transport, self.loss, self.late) if self.loss or self.late else transport

    def datagram_received(self, data, addr):
        if len(data) < HEADER.size or len(data) > MAX_PACKET:
            return
        magic, version, ptype, _, seq = HEADER.unpack_from(data)
        if magic != MAGIC:
            return
        player = self.players.get(addr)
        if player:
            now = time.monotonic()
            player.last_seen = now
            if now - player.window_start >= 1.0:
                player.window_start, player.window_count = now, 0
            player.window_count += 1
            if player.window_count > MAX_PACKETS_PER_SECOND:
                return

        if ptype == JOIN:
            self.on_join(data, addr, version, seq)
        elif ptype == PING:
            pong = (addr, version, PONG, player.id if player else 0, seq, data[HEADER.size:])
            if self.pong_delay > 0:
                asyncio.get_running_loop().call_later(self.pong_delay, self.send, *pong)
            else:
                self.send(*pong)
        elif ptype == LEAVE:
            if player:
                self.remove(player, 'left')
        elif ptype not in CONTROL and player and player.room[0] == version:
            # Forward, with the sender's id stamped in.
            out = bytearray(data)
            out[4] = player.id
            if ptype == SKIN:
                if len(data) > HEADER.size:
                    target = self.rooms[player.room].get(data[HEADER.size])
                    if target and target is not player:
                        self.transport.sendto(out, target.addr)
                return
            for other in self.rooms[player.room].values():
                if other is not player or player.echo:
                    self.transport.sendto(out, other.addr)

    def on_join(self, data, addr, version, nonce):
        try:
            p = HEADER.size
            flags = data[p]
            n = data[p + 1]
            name = data[p + 2:p + 2 + n].decode('utf-8', 'replace')
            p += 2 + n
            r = data[p]
            room_name = data[p + 1:p + 1 + r].decode('utf-8', 'replace') or 'default'
        except IndexError:
            return
        room_key = (version, room_name)

        player = self.players.get(addr)
        if player and player.room != room_key:
            self.remove(player, 'changed room')
            player = None
        if not player:
            if not self.may_add(addr, version, nonce):
                return
            room = self.rooms.setdefault(room_key, {})
            free = [i for i in range(MAX_PLAYERS) if i not in room]
            if not free:
                self.send(addr, version, REJECT, 0, nonce, bytes([REJECT_ROOM_FULL]))
                return
            player = Player(addr, room_key, free[0], name, bool(flags & FLAG_ECHO))
            room[player.id] = player
            self.players[addr] = player
            self.per_ip[addr[0]] = self.per_ip.get(addr[0], 0) + 1
            self.join_window_count += 1
            # (%r : names come from players, so control characters are escaped.)
            log.info('%s:%d %r joined room %r (v%d) as player %d%s (%d in room)',
                     addr[0], addr[1], name, room_name, version, player.id,
                     ', echo' if player.echo else '', len(room))
        # (Again if the WELCOME was lost : the client keeps sending JOIN until it gets one.)
        self.send(addr, version, WELCOME, player.id, nonce, bytes([MAX_PLAYERS]) + b'SKN1')

    def may_add(self, addr, version, nonce):
        """Whether a new player may join from addr. During a flood of joins there's
        no answer at all : the game keeps sending JOIN, so it gets in afterwards."""
        now = time.monotonic()
        if now - self.join_window_start >= 1.0:
            self.join_window_start, self.join_window_count = now, 0
        if self.join_window_count >= MAX_NEW_PLAYERS_PER_SECOND or len(self.players) >= MAX_PLAYERS_TOTAL:
            self.dropped_joins += 1
            if now - self.drop_warning_time >= DROP_WARNING_INTERVAL:
                log.warning('Too many joins : ignored %d since the last warning (%d players in).',
                            self.dropped_joins, len(self.players))
                self.dropped_joins, self.drop_warning_time = 0, now
            return False
        if limited(addr[0]) and self.per_ip.get(addr[0], 0) >= MAX_PLAYERS_PER_IP:
            self.send(addr, version, REJECT, 0, nonce, bytes([REJECT_TOO_MANY_FROM_IP]))
            return False
        return True

    def send(self, addr, version, ptype, pid, seq, payload=b''):
        self.transport.sendto(HEADER.pack(MAGIC, version, ptype, pid, seq) + payload, addr)

    def remove(self, player, why):
        room = self.rooms.get(player.room, {})
        room.pop(player.id, None)
        if self.players.pop(player.addr, None):
            ip = player.addr[0]
            self.per_ip[ip] -= 1
            if not self.per_ip[ip]:
                del self.per_ip[ip]
        log.info('%s:%d %r (player %d) %s, room %r has %d', player.addr[0], player.addr[1],
                 player.name, player.id, why, player.room[1], len(room))
        for other in room.values():
            self.send(other.addr, player.room[0], LEAVE, player.id, 0)
        if not room:
            self.rooms.pop(player.room, None)

    async def reap(self):
        while True:
            await asyncio.sleep(1.0)
            now = time.monotonic()
            for player in [p for p in self.players.values() if now - p.last_seen > TIMEOUT]:
                self.remove(player, 'timed out')


def run(coroutine):
    """asyncio.run, but for Windows' usual event loop : there, sending to a player whose game is
    gone (its port closed) makes the next read fail, and that loop never reads again."""
    loop = asyncio.SelectorEventLoop() if sys.platform == 'win32' else asyncio.new_event_loop()
    try:
        return loop.run_until_complete(coroutine)
    finally:
        loop.close()


async def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--host', default='0.0.0.0')
    parser.add_argument('--port', type=int, default=27777)
    parser.add_argument('--pong-delay', type=float, default=0.0, help='milliseconds before each PONG (tests)')
    parser.add_argument('--loss', type=float, default=0.0, help='percent of the packets sent that get lost (tests)')
    parser.add_argument('--late', type=float, default=0.0, help='milliseconds they take at the most, a third of it at the least (tests)')
    args = parser.parse_args()
    logging.basicConfig(level=logging.INFO, format='%(asctime)s %(message)s')

    loop = asyncio.get_running_loop()
    _, relay = await loop.create_datagram_endpoint(lambda: Relay(args.loss / 100.0, args.late / 1000.0), local_addr=(args.host, args.port))
    relay.pong_delay = args.pong_delay / 1000.0
    log.info('Relay listening on %s:%d (UDP).', args.host, args.port)
    await relay.reap()


if __name__ == '__main__':
    try:
        run(main())
    except KeyboardInterrupt:
        pass
