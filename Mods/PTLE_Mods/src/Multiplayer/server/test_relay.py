#!/usr/bin/env python3
"""Tests for relay.py : runs the relay in-process and talks to it over UDP.

    python test_relay.py
"""

import asyncio
import logging
import socket
import struct
import sys

import relay

HEADER = relay.HEADER
VERSION = 3
SNAPSHOT = 1


def join_packet(name, room, echo=False, nonce=1234):
    n, r = name.encode(), room.encode()
    return (HEADER.pack(relay.MAGIC, VERSION, relay.JOIN, 0, nonce)
            + bytes([relay.FLAG_ECHO if echo else 0, len(n)]) + n + bytes([len(r)]) + r)


def snapshot_packet(seq, payload=b'hello', spoofed_id=99):
    return HEADER.pack(relay.MAGIC, VERSION, SNAPSHOT, spoofed_id, seq) + payload


class Client:
    def __init__(self, port):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(('127.0.0.1', 0))
        self.sock.setblocking(False)
        self.server = ('127.0.0.1', port)

    def send(self, data):
        self.sock.sendto(data, self.server)

    async def recv(self, timeout=1.0):
        loop = asyncio.get_running_loop()
        end = loop.time() + timeout
        while loop.time() < end:
            try:
                data, _ = self.sock.recvfrom(2048)
                return data
            except BlockingIOError:
                await asyncio.sleep(0.005)
        return None

    async def recv_all(self, timeout=0.3):
        out = []
        while True:
            d = await self.recv(timeout)
            if d is None:
                return out
            out.append(d)


class LogLines(logging.Handler):
    """Keeps the relay's log lines, to check what gets written."""
    def __init__(self):
        super().__init__()
        self.lines = []

    def emit(self, record):
        self.lines.append(record.getMessage())


log_lines = LogLines()
relay.log.addHandler(log_lines)
relay.log.setLevel(logging.INFO)

failures = 0


def check(cond, what):
    global failures
    print(('PASS ' if cond else 'FAIL ') + what)
    if not cond:
        failures += 1


async def run():
    loop = asyncio.get_running_loop()
    transport, server = await loop.create_datagram_endpoint(relay.Relay, local_addr=('127.0.0.1', 0))
    port = transport.get_extra_info('sockname')[1]
    relay.TIMEOUT = 1.5
    reaper = asyncio.ensure_future(server.reap())

    a, b, c = Client(port), Client(port), Client(port)
    a.send(join_packet('alice', 'room1', nonce=111))
    w = await a.recv()
    check(w is not None and HEADER.unpack_from(w)[2] == relay.WELCOME, 'alice gets WELCOME')
    check(w is not None and HEADER.unpack_from(w)[4] == 111, 'WELCOME echoes the nonce')
    a_id = HEADER.unpack_from(w)[3]

    b.send(join_packet('bob', 'room1'))
    w = await b.recv()
    b_id = HEADER.unpack_from(w)[3]
    check(a_id != b_id, 'players get different ids (%d, %d)' % (a_id, b_id))

    c.send(join_packet('carol', 'room2'))
    await c.recv()

    a.send(snapshot_packet(5))
    got = await b.recv()
    check(got is not None and got[HEADER.size:] == b'hello', 'bob receives alice\'s snapshot')
    check(got is not None and got[4] == a_id, 'sender id stamped (not the spoofed 99)')
    check(await a.recv(0.2) is None, 'alice doesn\'t get her own snapshot back (no echo)')
    check(await c.recv(0.2) is None, 'carol (other room) gets nothing')

    # Joining again (lost WELCOME) keeps the same id.
    a.send(join_packet('alice', 'room1', nonce=222))
    w = await a.recv()
    check(HEADER.unpack_from(w)[3] == a_id and HEADER.unpack_from(w)[4] == 222, 'rejoin keeps the id')

    # Only the addressed client receives a skin request. A room peer cannot spoof its source.
    observer = Client(port)
    observer.send(join_packet('observer', 'room1'))
    greeting = await observer.recv()
    check(greeting.endswith(b'SKN1'), 'relay advertises addressed skins')
    request = HEADER.pack(relay.MAGIC, VERSION, relay.SKIN, 99, 1) + bytes([b_id])
    a.send(request)
    got = await b.recv()
    check(got and got[4] == a_id and got[HEADER.size:] == bytes([b_id]), 'request routed to bob')
    a.send(request[:-1])
    a.send(request[:-1] + bytes([255]))
    check(await observer.recv(0.1) is None, 'no broadcast to a third client')
    observer.send(HEADER.pack(relay.MAGIC, VERSION, relay.LEAVE, 0, 0))
    await a.recv()
    await b.recv()
    observer.sock.close()

    # Echo mode.
    e = Client(port)
    e.send(join_packet('echo', 'solo', echo=True))
    await e.recv()
    e.send(snapshot_packet(1))
    got = await e.recv()
    check(got is not None and got[HEADER.size:] == b'hello', 'echo player gets its own snapshot back')

    # Ping.
    a.send(HEADER.pack(relay.MAGIC, VERSION, relay.PING, 0, 77) + b'\x01\x02\x03\x04')
    got = await a.recv()
    check(got is not None and HEADER.unpack_from(got)[2] == relay.PONG and got[HEADER.size:] == b'\x01\x02\x03\x04', 'PING -> PONG')

    # Room full.
    fillers = []
    for i in range(relay.MAX_PLAYERS - 2):
        f = Client(port)
        f.send(join_packet('f%d' % i, 'room1'))
        await f.recv()
        fillers.append(f)
    x = Client(port)
    x.send(join_packet('extra', 'room1'))
    got = await x.recv()
    check(got is not None and HEADER.unpack_from(got)[2] == relay.REJECT, 'ninth player is rejected')

    # Other versions don't share the room.
    v = Client(port)
    v.send(HEADER.pack(relay.MAGIC, VERSION + 1, relay.JOIN, 0, 1) + b'\x00\x01v\x05room1')
    got = await v.recv()
    check(got is not None and HEADER.unpack_from(got)[2] == relay.WELCOME, 'another version gets its own room1')

    # Leave : the others hear about it.
    await b.recv_all(0.1)
    a.send(HEADER.pack(relay.MAGIC, VERSION, relay.LEAVE, 0, 0))
    got = await b.recv()
    check(got is not None and HEADER.unpack_from(got)[2] == relay.LEAVE and got[4] == a_id, 'bob is told alice left')

    # Timeout : everyone goes quiet but bob.
    for _ in range(5):
        b.send(snapshot_packet(9))
        await asyncio.sleep(0.5)
    in_room = {p.name for p in server.rooms.get((VERSION, 'room1'), {}).values()}
    check(in_room == {'bob'}, 'silent players time out (left : %s)' % sorted(in_room))

    # Names can't write fake lines into the log.
    n = Client(port)
    n.send(join_packet('evil\nFAKE LINE', 'logs'))
    await n.recv()
    joined = [line for line in log_lines.lines if 'FAKE LINE' in line]
    check(len(joined) == 1 and '\n' not in joined[0], 'line breaks in names are escaped in the log')

    reaper.cancel()
    transport.close()


async def run_limits():
    loop = asyncio.get_running_loop()
    transport, server = await loop.create_datagram_endpoint(relay.Relay, local_addr=('127.0.0.1', 0))
    port = transport.get_extra_info('sockname')[1]
    welcome = lambda p: p is not None and HEADER.unpack_from(p)[2] == relay.WELCOME

    # Players per IP address (all test clients are 127.0.0.1, so it counts here).
    relay.limited = lambda ip: True
    relay.MAX_PLAYERS_PER_IP = 2
    a, b, c = Client(port), Client(port), Client(port)
    a.send(join_packet('a', 'ip1'))
    b.send(join_packet('b', 'ip2'))
    check(welcome(await a.recv()) and welcome(await b.recv()), 'two players from one IP get in')
    c.send(join_packet('c', 'ip1'))
    got = await c.recv()
    check(got is not None and HEADER.unpack_from(got)[2] == relay.REJECT
          and got[HEADER.size] == relay.REJECT_TOO_MANY_FROM_IP, 'a third from that IP is rejected')
    a.send(join_packet('a', 'ip1', nonce=5))
    check(welcome(await a.recv()), 'players already in can still rejoin')
    b.send(HEADER.pack(relay.MAGIC, VERSION, relay.LEAVE, 0, 0))
    await asyncio.sleep(0.1)
    c.send(join_packet('c', 'ip1'))
    check(welcome(await c.recv()), 'once one leaves, another gets in')
    relay.limited = lambda ip: False

    # A player whose game is gone without a word : the others still hear each other.
    gone, still, other = Client(port), Client(port), Client(port)
    for c in (gone, still, other):
        c.send(join_packet('p', 'crash'))
        await c.recv()
    gone.sock.close()
    for i in range(5):
        still.send(snapshot_packet(i))
        await asyncio.sleep(0.02)
    await other.recv_all(0.1)
    still.send(snapshot_packet(9))
    check(await other.recv(0.5) is not None, 'a closed game does not deafen the relay')

    # New players per second : the extra ones get no answer, then get in a second later.
    relay.MAX_NEW_PLAYERS_PER_SECOND = 3
    await asyncio.sleep(1.1)
    flood = [Client(port) for _ in range(4)]
    for i, f in enumerate(flood):
        f.send(join_packet('f%d' % i, 'flood'))
    answers = [await f.recv(0.3) for f in flood]
    check([welcome(p) for p in answers] == [True, True, True, False], 'only 3 new players a second')
    check(any('Too many joins' in line for line in log_lines.lines), 'ignored joins are logged')
    a.send(join_packet('a', 'ip1', nonce=6))
    check(welcome(await a.recv()), 'players already in can rejoin during a flood')
    await asyncio.sleep(1.1)
    flood[3].send(join_packet('f3', 'flood'))
    check(welcome(await flood[3].recv()), 'the ignored player gets in once it calms down')

    # Players in all.
    relay.MAX_PLAYERS_TOTAL = len(server.players)
    await asyncio.sleep(1.1)
    x = Client(port)
    x.send(join_packet('x', 'full'))
    check(await x.recv(0.3) is None, 'no new players past MAX_PLAYERS_TOTAL')

    transport.close()


relay.run(run())
relay.run(run_limits())
print('%d failure(s)' % failures)
sys.exit(1 if failures else 0)
