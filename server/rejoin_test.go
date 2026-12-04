package main

import (
	"encoding/binary"
	"net/netip"
	"testing"
	"time"
)

// dropPkt: the host's TDrop for place, padded to MinAddrs.
func dropPkt(rm roomInfo, place byte, removed bool) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, place)
	p = appendU64(p, rm.key)
	r := byte(0)
	if removed {
		r = 1
	}
	b := control(TDrop, append(p, r))
	for len(b) < MinAddrs {
		b = append(b, 0)
	}
	return b
}

// keepaliveLocal: a keepalive with the console's local address after the key.
func keepaliveLocal(rm roomInfo, place byte, local netip.AddrPort) []byte {
	return append(keepalivePkt(rm.handle, place, rm.key), appendAddr(nil, local)...)
}

// A host drops a joiner (its timeout, or it went back to its start
// screen); joining again by the code from the same address, even from a
// new port, makes it the same player, while another joiner takes another
// place. After -rejoin-for the place is anyone's.
func TestRejoinKeepsThePlace(t *testing.T) {
	s := NewServer(t0)
	host, j1, j2 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000"), ap("192.0.2.9:7000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0)); p != 1 {
		t.Fatalf("first joiner at %d", p)
	}
	if out := s.Handle(dropPkt(rm, 1, false), host, t0); len(out) != 0 {
		t.Fatalf("a drop has no answer, got %v", out)
	}
	if s.Players() != 1 {
		t.Fatalf("%d players after the drop", s.Players())
	}
	// Someone else joins meanwhile: not the kept place.
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j2, t0.Add(time.Second))); p != 2 {
		t.Fatalf("another joiner took place %d, want 2", p)
	}
	// The dropped one again, its game started again on a new port.
	again := netip.AddrPortFrom(j1.Addr(), 6001)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), again, t0.Add(2*time.Second))); p != 1 {
		t.Fatalf("the rejoin took place %d, want 1", p)
	}
	// A place kept past -rejoin-for is anyone's.
	s.Handle(dropPkt(rm, 1, false), host, t0.Add(3*time.Second))
	late := t0.Add(3*time.Second + s.Cfg.RejoinFor + time.Second)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.50:1"), late)); p != 1 {
		t.Fatalf("after the keeping, place %d, want 1", p)
	}
}

// A kept place is a preference: a room with only kept places free still
// lets others in.
func TestKeptPlacesNeverFillTheRoom(t *testing.T) {
	s := NewServer(t0)
	host := ap("198.51.100.1:5000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	for i := 1; i <= 3; i++ {
		peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), netip.AddrPortFrom(netip.AddrFrom4([4]byte{203, 0, 113, byte(i)}),
			6000), t0))
		s.Handle(dropPkt(rm, byte(i), false), host, t0)
	}
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.80:1"), t0.Add(time.Second))); p < 1 {
		t.Fatalf("place %d", p)
	}
}

// A joiner that went back to its start screen (LEAVE) keeps its place too.
func TestLeaveKeepsThePlace(t *testing.T) {
	s := NewServer(t0)
	host, j1, j2 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000"), ap("192.0.2.9:7000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	s.Handle(leavePkt(rm.handle), j1, t0)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j2, t0)); p != 2 {
		t.Fatalf("another joiner at %d, want 2", p)
	}
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), netip.AddrPortFrom(j1.Addr(), 6002), t0)); p != 1 {
		t.Fatalf("the rejoin at %d, want 1", p)
	}
}

// The host removes a joiner: it is out at once and its address can't join
// that room again (from any port), for the room's life; other rooms take it.
// It works too when the joiner left first. Only the host, with the key, may
// remove anyone.
func TestRemoved(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	// Not from the joiner itself, nor with a wrong key.
	s.Handle(dropPkt(rm, 1, true), j1, t0)
	bad := rm
	bad.key++
	s.Handle(dropPkt(bad, 1, true), host, t0)
	if s.Players() != 2 {
		t.Fatalf("a drop not from the host took effect: %d players", s.Players())
	}
	short := dropPkt(rm, 1, true)[:20]
	s.Handle(short, host, t0)
	if s.Players() != 2 {
		t.Fatal("a short drop took effect")
	}
	s.Handle(dropPkt(rm, 1, true), host, t0)
	if s.Players() != 1 {
		t.Fatalf("%d players after the removal", s.Players())
	}
	for _, port := range []uint16{6000, 6001, 40000} {
		if e := errOf(hs(s, joinPkt(rm.code, "b1"), netip.AddrPortFrom(j1.Addr(), port), t0.Add(time.Second))); e !=
			ErrKicked {
			t.Fatalf("port %d: error %d, want ErrKicked", port, e)
		}
	}
	if s.Counts.Removed != 1 {
		t.Fatalf("removed count %d", s.Counts.Removed)
	}
	// Another room is fine.
	other := mustRoom(t, hs(s, createPkt("b1"), ap("198.51.100.2:5000"), t0))
	peerOfOut(t, hs(s, joinPkt(other.code, "b1"), netip.AddrPortFrom(j1.Addr(), 6005), t0.Add(time.Minute)))

	// Removed after it left (it had gone back to its start screen).
	j2 := ap("192.0.2.9:7000")
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j2, t0))
	s.Handle(leavePkt(rm.handle), j2, t0)
	s.Handle(dropPkt(rm, 1, true), host, t0)
	if e := errOf(hs(s, joinPkt(rm.code, "b1"), j2, t0.Add(time.Second))); e != ErrKicked {
		t.Fatalf("removed after leaving: error %d", e)
	}
}

// A host whose game started again (back to its lobby with the room kept)
// says so with a keepalive from its new address: the room moves with it,
// with its new local address for the joiners' punches.
func TestHostKeepsItsRoom(t *testing.T) {
	s := NewServer(t0)
	host := ap("198.51.100.1:5000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	moved, local := ap("198.51.100.1:5050"), ap("192.0.2.55:5050")
	out := s.Handle(keepaliveLocal(rm, 0, local), moved, t0.Add(10*time.Second))
	if len(out) != 1 || out[0].To != moved || len(out[0].Data) != len(keepaliveLocal(rm, 0, local)) {
		t.Fatalf("keepalive answer %v", out)
	}
	out = hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6000"), t0.Add(11*time.Second))
	peerOfOut(t, out)
	p := out[0].Data[6:]
	// handle, place, key, code, then the host's public and local addresses.
	at := 2 + 1 + 8 + CodeLen
	pub := netip.AddrPortFrom(netip.AddrFrom4([4]byte(p[at:at+4])), binary.LittleEndian.Uint16(p[at+4:]))
	loc := netip.AddrPortFrom(netip.AddrFrom4([4]byte(p[at+6:at+10])), binary.LittleEndian.Uint16(p[at+10:]))
	if pub != moved || loc != local {
		t.Fatalf("the joiner was told %v and %v, want %v and %v", pub, loc, moved, local)
	}
}
