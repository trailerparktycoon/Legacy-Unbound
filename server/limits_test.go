package main

// The limits for a public server (Config): the rooms open at once, the
// members from one address, an address's packet rate, the relay's
// bandwidth and the per-address table's size.

import (
	"fmt"
	"net/netip"
	"strings"
	"testing"
	"time"
)

func leavePkt(handle uint16) []byte { return control(TLeave, appendU16(nil, handle)) }

func TestDefaultConfig(t *testing.T) {
	c := DefaultConfig()
	if c.MaxRooms != 500 || c.MembersPerIP != 8 || c.PacketsPerSec != 200 || c.PacketBurst != 400 ||
		c.RelayBitsPerSec != 50e6 || c.MaxIPs != 20000 || c.MonthBytes != 9e12 {
		t.Fatalf("defaults %+v", c)
	}
}

func TestMaxRooms(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.MaxRooms = 3
	var rs []roomInfo
	for i := 0; i < 3; i++ {
		rs = append(rs, mustRoom(t, hs(s, createPkt("b"), ap(fmt.Sprintf("203.0.113.%d:5000", i+1)), t0)))
	}
	if e := errOf(hs(s, createPkt("b"), ap("203.0.113.9:5000"), t0)); e != ErrBusy {
		t.Fatalf("a room past the cap: error %d", e)
	}
	if s.Counts.Busy != 1 {
		t.Fatalf("busy counted %d", s.Counts.Busy)
	}
	// Joining an open room is still fine; so is a host asking again.
	peerOfOut(t, hs(s, joinPkt(rs[0].code, "b"), ap("198.51.100.1:5000"), t0))
	if r := mustRoom(t, hs(s, createPkt("b"), ap("203.0.113.1:5000"), t0)); r != rs[0] {
		t.Fatal("a repeated CREATE at the cap")
	}
	// One closes: a room again.
	s.Handle(leavePkt(rs[1].handle), ap("203.0.113.2:5000"), t0)
	mustRoom(t, hs(s, createPkt("b"), ap("203.0.113.9:5000"), t0))
}

func TestMembersPerIP(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.MembersPerIP = 4
	a := func(port int) netip.AddrPort { return ap(fmt.Sprintf("198.51.100.7:%d", port)) }
	// A household: a room of its own and joiners in two others.
	mine := mustRoom(t, hs(s, createPkt("b"), a(1), t0))
	r1 := mustRoom(t, hs(s, createPkt("b"), ap("203.0.113.1:5000"), t0))
	r2 := mustRoom(t, hs(s, createPkt("b"), ap("203.0.113.2:5000"), t0))
	peerOfOut(t, hs(s, joinPkt(mine.code, "b"), a(2), t0))
	peerOfOut(t, hs(s, joinPkt(r1.code, "b"), a(3), t0))
	peerOfOut(t, hs(s, joinPkt(r2.code, "b"), a(4), t0))
	if e := errOf(hs(s, joinPkt(r2.code, "b"), a(5), t0)); e != ErrTooManyHere {
		t.Fatalf("a fifth member: error %d", e)
	}
	if e := errOf(hs(s, createPkt("b"), a(6), t0)); e != ErrTooManyHere {
		t.Fatalf("a fifth member as a host: error %d", e)
	}
	// Asking again for a place it has is no new member.
	if p, _ := peerOfOut(t, hs(s, joinPkt(r1.code, "b"), a(3), t0)); p != 1 {
		t.Fatalf("asked again: place %d", p)
	}
	// A member from elsewhere can't move onto that address either.
	j := ap("192.0.2.1:5000")
	peerOfOut(t, hs(s, joinPkt(r1.code, "b"), j, t0))
	if e := errOf(s.Handle(keepalivePkt(r1.handle, 2, r1.key), a(7), t0)); e != ErrBad {
		t.Fatalf("moving onto a full address: error %d", e)
	}
	// Moving within the address is fine (a new port from the same router).
	if out := s.Handle(keepalivePkt(r1.handle, 1, r1.key), a(8), t0); len(out) != 1 || out[0].Data[5] != TKeepalive {
		t.Fatalf("a new port: %v", out)
	}
	// One leaves: room for another.
	s.Handle(leavePkt(r2.handle), a(4), t0)
	peerOfOut(t, hs(s, joinPkt(r2.code, "b"), a(5), t0))
}

func TestPacketRate(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.PacketsPerSec, s.Cfg.PacketBurst = 10, 20
	host, j := ap("203.0.113.1:5000"), ap("203.0.113.2:5000")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j, t0))
	// A member has its own 20 from its join on.
	relayed := 0
	for i := 0; i < 30; i++ {
		relayed += len(s.Handle(relayPkt(r.handle, 0, "x"), j, t0))
	}
	if relayed != 20 || s.Counts.RateDropped != 10 {
		t.Fatalf("at once: %d relayed, %d dropped", relayed, s.Counts.RateDropped)
	}
	// Over the rate nothing answers, not even a keepalive or a STATUS.
	if out := s.Handle(keepalivePkt(r.handle, 1, r.key), j, t0); len(out) != 0 {
		t.Fatal("answered past the rate")
	}
	// Half a second later, five more.
	relayed = 0
	for i := 0; i < 10; i++ {
		relayed += len(s.Handle(relayPkt(r.handle, 0, "x"), j, t0.Add(500*time.Millisecond)))
	}
	if relayed != 5 {
		t.Fatalf("half a second on: %d relayed", relayed)
	}
	// Another member has its own.
	if out := s.Handle(relayPkt(r.handle, 1, "x"), host, t0.Add(500*time.Millisecond)); len(out) != 1 {
		t.Fatal("the host was limited by the joiner")
	}
	// Anything else from an address shares one bucket (its handshake used 2):
	// a flood forging the joiner's address, from another port, leaves the
	// joiner's own packets alone.
	status := append(control(TStatus, nil), make([]byte, MinStatus)...)
	forged, answered := ap("203.0.113.2:6000"), 0
	for i := 0; i < 30; i++ {
		answered += len(s.Handle(status, forged, t0))
	}
	if answered != 18 {
		t.Fatalf("%d of 30 answered for the address", answered)
	}
	if out := s.Handle(relayPkt(r.handle, 0, "x"), j, t0.Add(time.Second)); len(out) != 1 {
		t.Fatal("the joiner was limited by its address's other packets")
	}
	// The default lets a four-player host (three joiners, a packet each
	// every 34 ms, and their pads back) through with room to spare.
	if per := 3.0 / 0.034; DefaultConfig().PacketsPerSec < 2*per {
		t.Fatalf("the default rate %g is under twice a host's %g", DefaultConfig().PacketsPerSec, per)
	}
}

func TestRelayBandwidth(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.RelayBitsPerSec = 8 * 10000 // 10,000 bytes a second, a second's burst
	host, j := ap("203.0.113.1:5000"), ap("203.0.113.2:5000")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j, t0))
	game := strings.Repeat("x", 1000) // 1,032 bytes with the prefix and headers
	relayed := 0
	for i := 0; i < 12; i++ {
		relayed += len(s.Handle(relayPkt(r.handle, 0, game), j, t0))
	}
	if relayed != 9 || s.Counts.BandwidthDropped != 3 {
		t.Fatalf("%d relayed, %d dropped", relayed, s.Counts.BandwidthDropped)
	}
	// While it's full no new room or member: the server is busy.
	if e := errOf(hs(s, createPkt("b"), ap("203.0.113.3:5000"), t0)); e != ErrBusy {
		t.Fatalf("a room while the relay is full: error %d", e)
	}
	if e := errOf(hs(s, joinPkt(r.code, "b"), ap("203.0.113.4:5000"), t0)); e != ErrBusy {
		t.Fatalf("a join while the relay is full: error %d", e)
	}
	// A second on, it flows again; once BusyFor passes, rooms too.
	t1 := t0.Add(time.Second)
	if out := s.Handle(relayPkt(r.handle, 0, game), j, t1); len(out) != 1 {
		t.Fatal("still dropped a second later")
	}
	mustRoom(t, hs(s, createPkt("b"), ap("203.0.113.3:5000"), t0.Add(BusyFor)))
	// The default is a 200-room load's (two players each, 140-byte packets
	// every 34 ms) and more.
	if load := 200 * 2 * (144 + UDPOverhead) * 8 / 0.034; DefaultConfig().RelayBitsPerSec < load {
		t.Fatalf("the default %g bit/s is under the load test's %g", DefaultConfig().RelayBitsPerSec, load)
	}
}

func TestAddressTableBounded(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.MaxIPs = 100
	host, j := ap("203.0.113.1:5000"), ap("203.0.113.2:5000")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j, t0))
	status := append(control(TStatus, nil), make([]byte, MinStatus)...)
	// A flood from 5,000 addresses (forged, most likely).
	for i := 0; i < 5000; i++ {
		from := netip.AddrPortFrom(netip.AddrFrom4([4]byte{10, byte(i >> 16), byte(i >> 8), byte(i)}), 9)
		s.Handle(status, from, t0)
		s.Handle(createPkt("b"), from, t0)
	}
	if len(s.perIP) > 100 || s.Counts.TableFull == 0 {
		t.Fatalf("%d addresses tracked, %d past the table", len(s.perIP), s.Counts.TableFull)
	}
	// The players already in it keep their own limits.
	if out := s.Handle(relayPkt(r.handle, 0, "x"), j, t0); len(out) != 1 {
		t.Fatal("a member dropped during the flood")
	}
	// Quiet addresses are forgotten; the host's and the joiner's stay while
	// their create and join count (a minute).
	s.Sweep(t0.Add(5 * time.Second))
	if len(s.perIP) != 2 {
		t.Fatalf("%d addresses left after the sweep", len(s.perIP))
	}
	mustRoom(t, hs(s, createPkt("b"), ap("203.0.113.5:5000"), t0.Add(6*time.Second)))
	s.Sweep(t0.Add(30 * time.Second))
	if len(s.perIP) != 3 {
		t.Fatalf("%d addresses after a create", len(s.perIP))
	}
	s.Sweep(t0.Add(67 * time.Second))
	if len(s.perIP) != 0 {
		t.Fatalf("%d addresses a minute after it", len(s.perIP))
	}
}

func TestBucket(t *testing.T) {
	var b bucket
	if !b.take(t0, 1, 2, 2) || b.take(t0, 1, 2, 1) {
		t.Fatal("a full bucket of 2")
	}
	// A clock going back neither refills nor breaks it.
	if b.take(t0.Add(-time.Hour), 1, 2, 1) {
		t.Fatal("refilled backwards")
	}
	if !b.take(t0.Add(time.Second), 1, 2, 1) || b.full(t0.Add(time.Second), 1, 2) || !b.full(t0.Add(3*time.Second), 1, 2) {
		t.Fatal("refill")
	}
}
