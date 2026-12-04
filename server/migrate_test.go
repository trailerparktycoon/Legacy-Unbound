package main

import (
	"net/netip"
	"testing"
	"time"
)

// v1: a copy of a control packet in control version 1, as a console from
// before host migration sends it.
func v1(pkt []byte) []byte {
	b := append([]byte(nil), pkt...)
	b[4] = 1
	return b
}

// promotePkt: a member's TPromote for its place, padded to MinAddrs.
func promotePkt(handle uint16, place byte, key uint64) []byte {
	p := appendU16(nil, handle)
	p = append(p, place)
	b := control(TPromote, appendU64(p, key))
	for len(b) < MinAddrs {
		b = append(b, 0)
	}
	return b
}

var noName [NameLen]byte

// migRoom: a version v room with a host and two joiners (places 1 and 2),
// in a game when inGame.
func migRoom(t *testing.T, v byte, inGame bool) (*Server, roomInfo, [3]netip.AddrPort) {
	t.Helper()
	s := NewServer(t0)
	who := [3]netip.AddrPort{ap("203.0.113.1:5000"), ap("203.0.113.2:6000"), ap("203.0.113.3:7000")}
	in := func(b []byte) []byte {
		if v == 1 {
			return v1(b)
		}
		return b
	}
	out := hs(s, in(createPkt("b")), who[0], t0)
	if out[0].Data[4] != v {
		t.Fatalf("ROOM in version %d, asked in %d", out[0].Data[4], v)
	}
	r := mustRoom(t, out)
	for i := 1; i <= 2; i++ {
		out := hs(s, in(joinPkt(r.code, "b")), who[i], t0)
		if p, _ := peerOfOut(t, out); p != i {
			t.Fatalf("joiner %d at %d", i, p)
		}
		for _, o := range out {
			if o.Data[4] != v {
				t.Fatalf("%v in version %d, the room's %d", o, o.Data[4], v)
			}
		}
	}
	if inGame {
		s.Handle(in(settingsPkt(r.handle, r.key, FlagInGame, 4, 0, 0, noName)), who[0], t0)
	}
	return s, r, who
}

// A version 1 room behaves as before: the host leaving closes it at once,
// in a game too, and nobody can take the host's place.
func TestVersion1HostLeaving(t *testing.T) {
	s, r, who := migRoom(t, 1, true)
	// PEER in version 1 is as it was: no host place after the addresses.
	out := hs(s, v1(joinPkt(r.code, "b")), who[1], t0)
	if len(out[0].Data) != 6+2+1+8+CodeLen+2*AddrLen {
		t.Fatalf("a version 1 PEER of %d bytes", len(out[0].Data))
	}
	if got := s.Handle(v1(promotePkt(r.handle, 1, r.key)), who[1], t0); errOf(got) != ErrNotMember ||
		got[0].Data[4] != 1 {
		t.Fatalf("a version 1 PROMOTE: %v", got)
	}
	s.Handle(v1(leavePkt(r.handle)), who[0], t0)
	if s.Rooms() != 0 {
		t.Fatal("a version 1 room outlived its host")
	}
}

// In its lobby a version 2 room still closes with its host: only a game
// goes on without it.
func TestHostLeavingTheLobby(t *testing.T) {
	s, r, who := migRoom(t, 2, false)
	s.Handle(leavePkt(r.handle), who[0], t0)
	if s.Rooms() != 0 {
		t.Fatal("a lobby outlived its host")
	}
}

// The host of a version 2 game leaves (or hands over): the room waits for a
// new one, takes the claim, and the new host's place does the host's duties.
func TestHostMigration(t *testing.T) {
	s, r, who := migRoom(t, 2, true)
	host, j1, j2 := who[0], who[1], who[2]
	s.Handle(leavePkt(r.handle), host, t0)
	if s.Rooms() != 1 || s.Players() != 2 {
		t.Fatalf("%d rooms, %d players after the host left a game", s.Rooms(), s.Players())
	}
	// Waiting: nothing to the host's place, no newcomers, not listed.
	if out := s.Handle(relayPkt(r.handle, 0, "pad"), j1, t0); len(out) != 0 {
		t.Fatalf("relayed to a host that left: %v", out)
	}
	newcomer := ap("198.51.100.7:9000")
	if got := hs(s, joinPkt(r.code, "b"), newcomer, t0); errOf(got) != ErrLocked {
		t.Fatalf("a join while hostless: %v", got)
	}
	// Short, wrong key, not a member: nothing.
	if got := s.Handle(promotePkt(r.handle, 1, r.key)[:20], j1, t0); len(got) != 0 {
		t.Fatalf("a short PROMOTE: %v", got)
	}
	if got := s.Handle(promotePkt(r.handle, 1, r.key+1), j1, t0); errOf(got) != ErrNotMember {
		t.Fatalf("a PROMOTE with the wrong key: %v", got)
	}
	if got := s.Handle(promotePkt(r.handle, 3, r.key), j1, t0); errOf(got) != ErrNotMember {
		t.Fatalf("a PROMOTE for an empty place: %v", got)
	}
	// Place 1 takes over: echoed as it came.
	t1 := t0.Add(3 * time.Second)
	ask := promotePkt(r.handle, 1, r.key)
	if got := s.Handle(ask, j1, t1); len(got) != 1 || got[0].To != j1 || string(got[0].Data) != string(ask) {
		t.Fatalf("PROMOTE: %v", got)
	}
	if s.Counts.Promotes != 1 {
		t.Fatalf("promotes %d", s.Counts.Promotes)
	}
	// Again (the echo was lost): the same answer, nothing changes.
	if got := s.Handle(ask, j1, t1); len(got) != 1 || s.Counts.Promotes != 1 {
		t.Fatalf("PROMOTE again: %v, %d", got, s.Counts.Promotes)
	}
	// Relayed packets to place 1 reach the new host; place 0 has nobody.
	if out := s.Handle(relayPkt(r.handle, 1, "pad"), j2, t1); len(out) != 1 || out[0].To != j1 {
		t.Fatalf("relay to the new host: %v", out)
	}
	// SETTINGS from the new host only; the old address isn't a member.
	set := settingsPkt(r.handle, r.key, FlagInGame|FlagPublic, 4, 0, 0, noName)
	if got := s.Handle(set, host, t1); len(got) != 0 {
		t.Fatalf("SETTINGS from the old host: %v", got)
	}
	if got := s.Handle(set, j2, t1); len(got) != 0 {
		t.Fatalf("SETTINGS from a joiner: %v", got)
	}
	if got := s.Handle(set, j1, t1); len(got) != 1 {
		t.Fatalf("SETTINGS from the new host: %v", got)
	}
	if got := s.Handle(keepalivePkt(r.handle, 0, r.key), host, t1); errOf(got) != ErrNotMember {
		t.Fatalf("the old host's keepalive: %v", got)
	}
	// After the game the room takes players again: a newcomer gets the
	// free place 0, and its PEER names the new host's place and addresses.
	s.Handle(settingsPkt(r.handle, r.key, 0, 4, 0, 0, noName), j1, t1)
	out := hs(s, joinPkt(r.code, "b"), newcomer, t1)
	if p, _ := peerOfOut(t, out); p != 0 {
		t.Fatalf("the newcomer at %d", p)
	}
	rd := &reader{b: out[0].Data[6+2+1+8+CodeLen:]}
	if pub, _, at := rd.addr(), rd.addr(), rd.u8(); pub != j1 || at != 1 || rd.bad {
		t.Fatalf("PEER: the host at %v, place %d", pub, at)
	}
	if len(out) != 2 || out[1].To != j1 || out[1].Data[5] != TJoined {
		t.Fatalf("JOINED to the new host: %v", out)
	}
	// ADDRS and DROP from the new host, for any other place (0 too).
	addrs := append(control(TAddrs, append(appendU16(nil, r.handle), 0)), make([]byte, MinAddrs)...)
	if got := s.Handle(addrs, j1, t1); len(got) != 1 || got[0].Data[5] != TJoined {
		t.Fatalf("ADDRS: %v", got)
	}
	if got := s.Handle(addrs, j2, t1); len(got) != 0 {
		t.Fatalf("ADDRS from a joiner: %v", got)
	}
	s.Handle(dropPkt(r, 1, false), j1, t1) // its own place: nothing
	s.Handle(dropPkt(r, 0, false), j2, t1) // not the host: nothing
	if s.Players() != 3 {
		t.Fatalf("%d players", s.Players())
	}
	s.Handle(dropPkt(r, 0, true), j1, t1)
	if s.Players() != 2 || errOf(hs(s, joinPkt(r.code, "b"), newcomer, t1)) != ErrKicked {
		t.Fatalf("the new host's DROP: %d players", s.Players())
	}
	// The new host leaving its lobby closes the room, as a host does.
	s.Handle(leavePkt(r.handle), j1, t1)
	if s.Rooms() != 0 || len(s.byAddr) != 0 {
		t.Fatalf("%d rooms, %d addresses after the new host left", s.Rooms(), len(s.byAddr))
	}
}

// A host that went quiet: the others claim its place while the server still
// has it, so it goes like a dropped joiner, its place kept for its address.
// A second migration moves the host again.
func TestPromoteOverASilentHost(t *testing.T) {
	s, r, who := migRoom(t, 2, true)
	host, j1, j2 := who[0], who[1], who[2]
	t1 := t0.Add(4 * time.Second)
	if got := s.Handle(promotePkt(r.handle, 1, r.key), j1, t1); len(got) != 1 {
		t.Fatalf("PROMOTE: %v", got)
	}
	if s.Players() != 2 || s.byAddr[host] != nil {
		t.Fatalf("the old host still in: %d players", s.Players())
	}
	if !s.rooms[r.handle].keptFor(host.Addr(), t1) {
		t.Fatal("the old host's place isn't kept")
	}
	// The old host's own create again isn't the room's any more.
	if got := hs(s, createPkt("b"), host, t1); mustRoom(t, got).handle == r.handle {
		t.Fatal("the old host got its room back")
	}
	// The new host goes quiet too: place 2 takes over from it.
	t2 := t1.Add(10 * time.Second)
	if got := s.Handle(promotePkt(r.handle, 2, r.key), j2, t2); len(got) != 1 {
		t.Fatalf("the second PROMOTE: %v", got)
	}
	if s.rooms[r.handle].hostAt != 2 || s.byAddr[j1] != nil || s.Counts.Promotes != 2 {
		t.Fatalf("host at %d after the second", s.rooms[r.handle].hostAt)
	}
	// Alone, it plays on; the room keeps going while it keeps sending.
	if got := s.Handle(keepalivePkt(r.handle, 2, r.key), j2, t2.Add(time.Minute)); len(got) != 1 {
		t.Fatalf("keepalive: %v", got)
	}
	s.Sweep(t2.Add(time.Minute + time.Second))
	if s.Rooms() != 2 { // and the old host's new room
		t.Fatalf("%d rooms", s.Rooms())
	}
}

// Nobody claims the host's place: the room closes HostGrace after the host
// went, and the members' addresses are free again.
func TestHostlessRoomCloses(t *testing.T) {
	s, r, who := migRoom(t, 2, true)
	// The host goes quiet; the joiners keep sending.
	for d := time.Duration(0); d <= MemberIdle; d += 10 * time.Second {
		s.Handle(keepalivePkt(r.handle, 1, r.key), who[1], t0.Add(d))
		s.Handle(keepalivePkt(r.handle, 2, r.key), who[2], t0.Add(d))
	}
	gone := t0.Add(MemberIdle)
	s.Sweep(gone)
	if s.Rooms() != 1 || s.Players() != 2 || s.rooms[r.handle].hostless != gone {
		t.Fatalf("%d rooms, %d players when the host went quiet", s.Rooms(), s.Players())
	}
	s.Sweep(gone.Add(HostGrace - time.Second))
	if s.Rooms() != 1 {
		t.Fatal("closed before HostGrace")
	}
	s.Sweep(gone.Add(HostGrace))
	if s.Rooms() != 0 || len(s.byAddr) != 0 {
		t.Fatalf("%d rooms, %d addresses after HostGrace", s.Rooms(), len(s.byAddr))
	}

	// The last members leaving a hostless room close it at the next sweep.
	s, r, who = migRoom(t, 2, true)
	s.Handle(leavePkt(r.handle), who[0], t0)
	s.Handle(leavePkt(r.handle), who[1], t0)
	s.Handle(leavePkt(r.handle), who[2], t0)
	s.Sweep(t0)
	if s.Rooms() != 0 {
		t.Fatal("an empty hostless room stayed")
	}
}

// Two joiners of version 2 have their own link (the mesh): REINTRO between
// them introduces both. A version 1 one between joiners gets nothing, and
// neither does one to a joiner of version 1.
func TestReintroBetweenJoiners(t *testing.T) {
	s, r, who := migRoom(t, 2, true)
	ask := reintroPkt(r.handle, 1, 2, r.key, true)
	got := s.Handle(ask, who[1], t0)
	if len(got) != 2 || got[0].To != who[1] || got[1].To != who[2] {
		t.Fatalf("REINTRO between joiners: %v", got)
	}
	for i, o := range got {
		rd := &reader{b: o.Data[6:]}
		if o.Data[5] != TIntro || len(o.Data) > len(ask) {
			t.Fatalf("answer %v", o)
		}
		if _, p, pub := rd.u16(), rd.u8(), rd.addr(); int(p) != 2-i || pub != who[2-i] {
			t.Fatalf("answer %d: place %d at %v", i, p, pub)
		}
	}
	if got := s.Handle(v1(reintroPkt(r.handle, 2, 1, r.key, true)), who[2], t0); len(got) != 0 {
		t.Fatalf("a version 1 REINTRO between joiners: %v", got)
	}
	// Joiner 2 speaks version 1 now (its keepalive): joiner 1 can't reach
	// it through a mesh it doesn't have.
	s.Handle(v1(keepalivePkt(r.handle, 2, r.key)), who[2], t0)
	if got := s.Handle(ask, who[1], t0.Add(2*time.Second)); len(got) != 0 {
		t.Fatalf("REINTRO to a version 1 joiner: %v", got)
	}
	// With the host moved, the link to the new host is the host link, in
	// version 1 too.
	s.Handle(promotePkt(r.handle, 1, r.key), who[1], t0)
	got = s.Handle(v1(reintroPkt(r.handle, 2, 1, r.key, true)), who[2], t0.Add(3*time.Second))
	if len(got) != 2 || got[0].Data[4] != 1 || got[1].Data[4] != 2 {
		t.Fatalf("REINTRO to the new host: %v", got)
	}
}
