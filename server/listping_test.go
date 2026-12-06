package main

import (
	"encoding/binary"
	"testing"
)

// The hosts' round trips in Find a game (docs/online.md, "Finding a game"):
// a host says its round trip to the server in a TSettings or a TKeepalive,
// and a LIST with WantPing gets TRoomsPing, each entry with it.
func TestListPing(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.MembersPerIP = 0
	hA, hB, hC := ap("203.0.113.1:5000"), ap("203.0.113.2:5000"), ap("203.0.113.3:5000")
	name := [NameLen]byte{1, 0, 2, 0, 3}
	a := mustRoom(t, hs(s, createPkt("b1"), hA, t0))
	b := mustRoom(t, hs(s, createPkt("b1"), hB, t0))
	c := mustRoom(t, hs(s, createPkt("b1"), hC, t0))

	// A: the round trip after the name in its TSettings, echoed as it came.
	pa := settingsPkt(a.handle, a.key, FlagPublic, 4, 1, 0, name)
	binary.LittleEndian.PutUint16(pa[6+19:], 40)
	if out := s.Handle(pa, hA, t0); len(out) != 1 || string(out[0].Data) != string(pa) {
		t.Fatalf("the echo: %v", out)
	}
	// B: settings without one (a console from before it), then a keepalive
	// with its local address and 9000 ms, taken as MaxRTT.
	s.Handle(settingsPkt(b.handle, b.key, FlagPublic, 4, 1, 0, name), hB, t0)
	kb := keepaliveLocal(b, 0, ap("198.51.100.5:5000"))
	kb = binary.LittleEndian.AppendUint16(kb, 9000)
	if out := s.Handle(kb, hB, t0); len(out) != 1 || string(out[0].Data) != string(kb) {
		t.Fatalf("the keepalive's echo: %v", out)
	}
	if s.rooms[b.handle].peers[0].local != ap("198.51.100.5:5000") {
		t.Fatal("the keepalive's local address was lost")
	}
	// C: never says, and a later keepalive of 0 leaves A's 40 alone.
	s.Handle(settingsPkt(c.handle, c.key, FlagPublic, 4, 1, 0, name), hC, t0)
	ka := binary.LittleEndian.AppendUint16(keepaliveLocal(a, 0, ap("198.51.100.4:5000")), 0)
	s.Handle(ka, hA, t0)

	req := listPkt("b1", 0, 6+ListHead+3*RoomPingLen)
	req[6+1+2+2] = WantPing // after the build's length, "b1" and first
	out := s.Handle(req, ap("192.0.2.50:4000"), t0)
	if len(out) != 1 || out[0].Data[5] != TRoomsPing {
		t.Fatalf("want ROOMS with pings, got %v", out)
	}
	if len(out[0].Data) > len(req) {
		t.Fatal("an answer larger than its LIST")
	}
	p := out[0].Data[6:]
	n := int(p[4])
	p = p[ListHead:]
	if n != 3 || len(p) != n*RoomPingLen {
		t.Fatalf("%d entries in %d bytes", n, len(p))
	}
	rtt := map[string]uint16{}
	for i := 0; i < n; i++ {
		e := p[i*RoomPingLen:]
		rtt[string(e[:CodeLen])] = binary.LittleEndian.Uint16(e[RoomEntryLen:])
	}
	if rtt[a.code] != 40 || rtt[b.code] != MaxRTT || rtt[c.code] != 0 {
		t.Fatalf("round trips %v", rtt)
	}
	// One that fits only two entries of the longer kind gets two.
	req = listPkt("b1", 0, 6+ListHead+2*RoomPingLen+RoomPingLen-1)
	req[6+1+2+2] = WantPing
	if out = s.Handle(req, ap("192.0.2.51:4000"), t0); out[0].Data[6+4] != 2 {
		t.Fatalf("%d entries", out[0].Data[6+4])
	}
	// Without the want byte: TRooms as before.
	mustRooms(t, s.Handle(listPkt("b1", 0, 1200), ap("192.0.2.52:4000"), t0))
}
