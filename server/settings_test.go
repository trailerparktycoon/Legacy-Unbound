package main

import (
	"encoding/binary"
	"net/netip"
	"testing"
	"time"
)

// settingsPkt: a host's TSettings, padded to MinAddrs.
func settingsPkt(handle uint16, key uint64, flags, maxp, diff, mp byte, name [NameLen]byte) []byte {
	p := appendU16(nil, handle)
	p = appendU64(p, key)
	p = append(p, flags, maxp, diff, mp)
	p = append(p, name[:]...)
	b := control(TSettings, p)
	for len(b) < MinAddrs {
		b = append(b, 0)
	}
	return b
}

// listPkt: a LIST for build from entry first, padded to size.
func listPkt(build string, first uint16, size int) []byte {
	p := append([]byte{byte(len(build))}, build...)
	p = appendU16(p, first)
	b := control(TList, p)
	for len(b) < size {
		b = append(b, 0)
	}
	return b
}

type listed struct {
	code                          string
	players, max, flags, diff, mp int
	name                          [NameLen]byte
}

func mustRooms(t *testing.T, out []Out) (total, first int, rooms []listed) {
	t.Helper()
	if len(out) != 1 || !isControl(out[0].Data) || out[0].Data[5] != TRooms {
		t.Fatalf("want ROOMS, got %v (error %d)", out, errOf(out))
	}
	p := out[0].Data[6:]
	total, first = int(binary.LittleEndian.Uint16(p)), int(binary.LittleEndian.Uint16(p[2:]))
	n := int(p[4])
	p = p[ListHead:]
	if len(p) != n*RoomEntryLen {
		t.Fatalf("%d entries in %d bytes", n, len(p))
	}
	for i := 0; i < n; i++ {
		e := p[i*RoomEntryLen:]
		l := listed{code: string(e[:CodeLen]), players: int(e[6]), max: int(e[7]), flags: int(e[8]), diff: int(e[9]),
			mp: int(e[10])}
		copy(l.name[:], e[11:11+NameLen])
		rooms = append(rooms, l)
	}
	return
}

func TestSettingsAndLock(t *testing.T) {
	s := NewServer(t0)
	host, j1, j2, other := ap("203.0.113.1:5000"), ap("203.0.113.2:5000"), ap("203.0.113.3:5000"), ap("198.51.100.9:7")
	r := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	name := [NameLen]byte{3, 0, 7, 0, 42}
	pkt := settingsPkt(r.handle, r.key, FlagPublic, 2, 2, 1, name)
	// Only the host, with the key: anyone else gets nothing and changes nothing.
	if out := s.Handle(settingsPkt(r.handle, r.key+1, FlagLocked, 2, 0, 0, name), host, t0); len(out) != 0 {
		t.Fatalf("a wrong key: %v", out)
	}
	if out := s.Handle(pkt, other, t0); len(out) != 0 {
		t.Fatalf("not the host: %v", out)
	}
	if out := s.Handle(pkt[:MinAddrs-1], host, t0); len(out) != 0 {
		t.Fatal("a short TSettings was answered")
	}
	out := s.Handle(pkt, host, t0)
	if len(out) != 1 || out[0].To != host || string(out[0].Data) != string(pkt) {
		t.Fatalf("the echo: %v", out)
	}
	// Two players at most: the host and one joiner.
	peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j1, t0))
	if e := errOf(hs(s, joinPkt(r.code, "b1"), j2, t0)); e != ErrFull {
		t.Fatalf("two at most: error %d", e)
	}
	// Up to four again; then closed: a newcomer is refused, but the joiner
	// that left comes back to its kept place.
	s.Handle(settingsPkt(r.handle, r.key, FlagPublic|FlagLocked, 4, 2, 1, name), host, t0)
	if e := errOf(hs(s, joinPkt(r.code, "b1"), j2, t0)); e != ErrLocked {
		t.Fatalf("closed: error %d", e)
	}
	s.Handle(control(TLeave, appendU16(nil, r.handle)), j1, t0)
	if p, _ := peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j1, t0)); p != 1 {
		t.Fatalf("back in a closed room at place %d", p)
	}
	// A most of 0 or 9 reads as four.
	s.Handle(settingsPkt(r.handle, r.key, 0, 9, 0, 0, name), host, t0)
	if s.rooms[r.handle].maxPlayers != MaxPeers {
		t.Fatalf("max %d", s.rooms[r.handle].maxPlayers)
	}
	if s.Counts.Refused[ErrLocked] != 1 || ReasonNames[ErrLocked] != "locked" {
		t.Fatalf("refused %v", s.Counts.Refused)
	}
}

func TestList(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.MembersPerIP = 0
	host := func(i int) netip.AddrPort {
		return netip.AddrPortFrom(netip.AddrFrom4([4]byte{10, 0, byte(i), 1}), 5000)
	}
	joiner := func(i, k int) netip.AddrPort {
		return netip.AddrPortFrom(netip.AddrFrom4([4]byte{10, 1, byte(i), byte(k)}), 5000)
	}
	type mk struct {
		build          string
		flags, maxp    byte
		joiners        int
		public, settle bool
	}
	rooms := []mk{
		{"b1", FlagPublic, 4, 0, true, true},              // 0: open, alone
		{"b1", FlagPublic, 4, 2, true, true},              // 1: open, three in
		{"b1", 0, 4, 1, false, true},                      // 2: private
		{"b2", FlagPublic, 4, 1, true, true},              // 3: another build
		{"b1", FlagPublic | FlagInGame, 4, 1, true, true}, // 4: in a game
		{"b1", FlagPublic, 2, 1, true, true},              // 5: full (two of two)
		{"b1", FlagPublic | FlagLocked, 4, 0, true, true}, // 6: closed
		{"b1", FlagPublic, 3, 1, true, true},              // 7: open, two in
	}
	codes := make([]string, len(rooms))
	for i, m := range rooms {
		r := mustRoom(t, hs(s, createPkt(m.build), host(i), t0))
		codes[i] = r.code
		for k := 0; k < m.joiners; k++ {
			peerOfOut(t, hs(s, joinPkt(r.code, m.build), joiner(i, k), t0))
		}
		s.Handle(settingsPkt(r.handle, r.key, m.flags, m.maxp, 1, 2, [NameLen]byte{byte(i), 0, 0, 0, 9}), host(i), t0)
	}
	asker := ap("192.0.2.50:4000")
	if out := s.Handle(listPkt("b1", 0, MinList-1), asker, t0); len(out) != 0 {
		t.Fatal("a short LIST was answered")
	}
	req := listPkt("b1", 0, 1200)
	out := s.Handle(req, asker, t0)
	if len(out[0].Data) > len(req) {
		t.Fatal("an answer larger than its LIST")
	}
	total, first, got := mustRooms(t, out)
	// Open first, fullest first (1: three, 7: two, 0: one), then the rest by
	// players (4 and 5: two each, by handle; 6: one).
	want := []int{1, 7, 0, 4, 5, 6}
	if total != len(want) || first != 0 || len(got) != len(want) {
		t.Fatalf("total %d, first %d, %d entries", total, first, len(got))
	}
	for k, i := range want {
		if got[k].code != codes[i] || got[k].name[0] != byte(i) || got[k].diff != 1 || got[k].mp != 2 {
			t.Fatalf("entry %d: %+v, want room %d", k, got[k], i)
		}
	}
	if got[0].players != 3 || got[0].max != 4 || got[3].flags != FlagInGame || got[4].players != 2 ||
		got[4].max != 2 || got[5].flags != FlagLocked {
		t.Fatalf("entries %+v", got)
	}
	// As many as fit: a 64-byte LIST holds three, from the second on.
	total, first, got = mustRooms(t, s.Handle(listPkt("b1", 1, MinList), asker, t0))
	if total != 6 || first != 1 || len(got) != 3 || got[0].code != codes[7] {
		t.Fatalf("paged: total %d first %d %+v", total, first, got)
	}
	// Past the end: none.
	if _, _, got = mustRooms(t, s.Handle(listPkt("b1", 40, MinList), asker, t0)); len(got) != 0 {
		t.Fatal("entries past the end")
	}
	// The other build sees only its own.
	if total, _, got = mustRooms(t, s.Handle(listPkt("b2", 0, MinList), asker, t0)); total != 1 ||
		got[0].code != codes[3] {
		t.Fatalf("b2: %d", total)
	}
	// ListsPerMin a minute from one address, then "slow down".
	for i := 4; i < ListsPerMin; i++ {
		mustRooms(t, s.Handle(listPkt("b1", 0, MinList), asker, t0))
	}
	if e := errOf(s.Handle(listPkt("b1", 0, MinList), asker, t0)); e != ErrSlowDown {
		t.Fatalf("too many lists: error %d", e)
	}
	mustRooms(t, s.Handle(listPkt("b1", 0, MinList), asker, t0.Add(61*time.Second)))
	if s.PublicRooms() != 7 {
		t.Fatalf("%d public rooms", s.PublicRooms())
	}
}
