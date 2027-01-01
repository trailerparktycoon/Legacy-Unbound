package main

// The room's key is the same for all its members, and anyone can write any
// address on a packet. These tests hold what neither may do.

import (
	"encoding/binary"
	"fmt"
	"net/netip"
	"testing"
	"time"
)

// at: where place i's member is now.
func at(s *Server, r roomInfo, i int) netip.AddrPort {
	if m := s.rooms[r.handle].peers[i]; m != nil {
		return m.addr
	}
	return netip.AddrPort{}
}

// Whoever the host removed knows the key, and gets no place with it: not its
// own, not another member's, not the host's, by any packet that moves one.
func TestRemovedStaysOut(t *testing.T) {
	for _, inGame := range []bool{false, true} {
		s, r, who := migRoom(t, Version, inGame)
		s.Handle(dropPkt(r, 1, true), who[0], t0)
		later := t0.Add(MoveQuiet + time.Second) // nobody was heard from since: any other address may move a place
		for _, port := range []uint16{who[1].Port(), 6001} {
			from := netip.AddrPortFrom(who[1].Addr(), port)
			for _, pkt := range [][]byte{
				keepalivePkt(r.handle, 0, r.key), keepalivePkt(r.handle, 2, r.key),
				reintroPkt(r.handle, 0, 2, r.key, true), reintroPkt(r.handle, 2, 0, r.key, true),
				promotePkt(r.handle, 0, r.key), promotePkt(r.handle, 2, r.key),
			} {
				if out := s.Handle(pkt, from, later); errOf(out) != ErrBad {
					t.Fatalf("in game %v: type %d from %v: %v", inGame, pkt[5], from, out)
				}
			}
		}
		if at(s, r, 0) != who[0] || at(s, r, 2) != who[2] || s.rooms[r.handle].hostAt != 0 {
			t.Fatalf("in game %v: a member moved", inGame)
		}
		if e := errOf(hs(s, joinPkt(r.code, "b"), who[1], later)); e != ErrKicked {
			t.Fatalf("a removed address joined: error %d", e)
		}
	}
	// Another console behind the removed address is in still, and its router
	// may give it a new port.
	s, r, who := migRoom(t, Version, false)
	house := netip.AddrPortFrom(who[1].Addr(), 6100)
	if p, _ := peerOfOut(t, hs(s, joinPkt(r.code, "b"), house, t0)); p != 3 {
		t.Fatalf("the second console at %d", p)
	}
	s.Handle(dropPkt(r, 1, true), who[0], t0)
	if out := s.Handle(keepalivePkt(r.handle, 3, r.key), netip.AddrPortFrom(house.Addr(), 6200), t0); errOf(out) >= 0 || len(out) != 1 {
		t.Fatalf("a new port behind a removed address: %v", out)
	}
}

// A room in its lobby is its host's: no member takes its place, by a PROMOTE
// or from another network, while the host is there. The host itself may come
// back from anywhere once it has been quiet, and on a new port at once.
func TestLobbyKeepsItsHost(t *testing.T) {
	s, r, who := migRoom(t, Version, false)
	elsewhere := ap("192.0.2.50:5000")
	for now := t0; now.Before(t0.Add(2 * time.Minute)); now = now.Add(KeepaliveEvery) {
		s.Handle(keepalivePkt(r.handle, 0, r.key), who[0], now)
		s.Handle(keepalivePkt(r.handle, 1, r.key), who[1], now)
		just := now.Add(KeepaliveEvery - time.Second)
		if out := s.Handle(promotePkt(r.handle, 1, r.key), who[1], just); errOf(out) != ErrBad {
			t.Fatalf("a joiner took the lobby's host place: %v", out)
		}
		for _, pkt := range [][]byte{keepalivePkt(r.handle, 0, r.key), promotePkt(r.handle, 0, r.key), reintroPkt(r.handle, 0, 1, r.key, true)} {
			if out := s.Handle(pkt, elsewhere, just); errOf(out) != ErrBad {
				t.Fatalf("type %d from another network took the lobby's host place: %v", pkt[5], out)
			}
		}
	}
	if at(s, r, 0) != who[0] || s.Counts.Promotes != 0 {
		t.Fatal("the lobby has another host")
	}
	now := t0.Add(2 * time.Minute)
	s.Handle(keepalivePkt(r.handle, 0, r.key), who[0], now)
	port := netip.AddrPortFrom(who[0].Addr(), 5999)
	if out := s.Handle(keepalivePkt(r.handle, 0, r.key), port, now); errOf(out) >= 0 || at(s, r, 0) != port {
		t.Fatalf("the host on a new port: %v", out)
	}
	if out := s.Handle(keepalivePkt(r.handle, 0, r.key), elsewhere, now.Add(MoveQuiet)); errOf(out) >= 0 || at(s, r, 0) != elsewhere {
		t.Fatalf("the host on another network, quiet for %v: %v", MoveQuiet, out)
	}
	// In a game the players agree who takes over, and any of them may.
	s, r, who = migRoom(t, Version, true)
	if out := s.Handle(promotePkt(r.handle, 1, r.key), who[1], t0); errOf(out) >= 0 || s.rooms[r.handle].hostAt != 1 {
		t.Fatalf("a takeover in a game: %v", out)
	}
}

// A player that changes networks goes on at once. If the player was where it
// was all along, it gets its place back with its next packet, and from then
// on nobody else's address does while it is heard from.
func TestPlaceComesBack(t *testing.T) {
	for _, inGame := range []bool{false, true} {
		s, r, who := migRoom(t, Version, inGame)
		phone := ap("192.0.2.60:4000")
		ka := keepalivePkt(r.handle, 1, r.key)
		if out := s.Handle(ka, phone, t0.Add(time.Second)); errOf(out) >= 0 || at(s, r, 1) != phone {
			t.Fatalf("on another network: %v", out)
		}
		if out := s.Handle(ka, who[1], t0.Add(2*time.Second)); errOf(out) >= 0 || at(s, r, 1) != who[1] {
			t.Fatalf("back: %v", out)
		}
		for i := 3; i < 200; i += 5 {
			now := t0.Add(time.Duration(i) * time.Second)
			s.Handle(ka, who[1], now)
			for _, pkt := range [][]byte{ka, reintroPkt(r.handle, 1, 0, r.key, true)} {
				if out := s.Handle(pkt, phone, now); errOf(out) != ErrBad || at(s, r, 1) != who[1] {
					t.Fatalf("taken again after %d s: %v", i, out)
				}
			}
		}
		// Gone quiet there, it may still go on from elsewhere.
		if out := s.Handle(ka, phone, t0.Add(198*time.Second+MoveQuiet)); errOf(out) >= 0 || at(s, r, 1) != phone {
			t.Fatalf("on another network again: %v", out)
		}
	}
}

// Packets with made-up addresses leave nothing behind: a new player gets in
// during any number of them, and lists, statuses and requests without a
// cookie count against no table.
func TestForgedAddressesLockNobodyOut(t *testing.T) {
	s := NewServer(t0)
	status := append(control(TStatus, nil), make([]byte, MinStatus)...)
	list := listPkt("b", 0, MinList)
	for i := 0; i < 3*s.Cfg.MaxIPs; i++ {
		from := netip.AddrPortFrom(netip.AddrFrom4([4]byte{10, byte(i >> 16), byte(i >> 8), byte(i)}), 9)
		s.Handle(list, from, t0)
		s.Handle(status, from, t0)
		s.Handle(createPkt("b"), from, t0)
		s.Handle([]byte{0}, from, t0)
	}
	if len(s.perIP) != 0 || s.Counts.TableFull != 0 {
		t.Fatalf("%d addresses tracked, %d past the table", len(s.perIP), s.Counts.TableFull)
	}
	for i := 0; i < 50; i++ {
		host := netip.AddrPortFrom(netip.AddrFrom4([4]byte{203, 0, 113, byte(i)}), 5000)
		r := mustRoom(t, hs(s, createPkt("b"), host, t0))
		peerOfOut(t, hs(s, joinPkt(r.code, "b"), netip.AddrPortFrom(netip.AddrFrom4([4]byte{198, 51, 100, byte(i)}), 5000), t0))
	}
	if len(s.perIP) != 100 {
		t.Fatalf("%d addresses tracked, 100 play", len(s.perIP))
	}
}

// What an address may have counts where it showed its cookie: moving its
// members to other addresses, or handing its rooms over, makes room for no
// more of them.
func TestMovedMembersStillCount(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.MembersPerIP = 4
	mine := func(port int) netip.AddrPort { return ap(fmt.Sprintf("203.0.113.7:%d", port)) }
	r := mustRoom(t, hs(s, createPkt("b"), ap("198.51.100.1:5000"), t0))
	r2 := mustRoom(t, hs(s, createPkt("b"), ap("198.51.100.2:5000"), t0))
	n := 0
	for i := 0; i < 8; i++ {
		to := r
		if i >= 3 {
			to = r2
		}
		out := hs(s, joinPkt(to.code, "b"), mine(5000+i), t0)
		if errOf(out) >= 0 {
			break
		}
		p, _ := peerOfOut(t, out)
		n++
		s.Handle(keepalivePkt(to.handle, byte(p), to.key), ap(fmt.Sprintf("192.0.2.%d:9", i+1)), t0)
	}
	if n != 4 {
		t.Fatalf("%d members in from one address, at most 4", n)
	}
	// One that moved away may always come back.
	if out := s.Handle(keepalivePkt(r.handle, 1, r.key), mine(5000), t0); errOf(out) >= 0 {
		t.Fatalf("back where it joined: %v", out)
	}

	s = NewServer(t0)
	rooms := 0
	for i := 0; i < 2*RoomsPerIP; i++ {
		now := t0.Add(time.Duration(i) * 13 * time.Second)
		out := hs(s, createPkt("b"), mine(6000+i), now)
		if errOf(out) >= 0 {
			break
		}
		rooms++
		r := mustRoom(t, out)
		s.Handle(settingsPkt(r.handle, r.key, FlagInGame, 4, 0, 0, noName), mine(6000+i), now)
		peerOfOut(t, hs(s, joinPkt(r.code, "b"), mine(6100+i), now))
		s.Handle(promotePkt(r.handle, 1, r.key), ap(fmt.Sprintf("192.0.2.%d:9", i+1)), now)
	}
	if rooms != RoomsPerIP {
		t.Fatalf("%d rooms open from one address, at most %d", rooms, RoomsPerIP)
	}
}

// An ERROR in another control version gets no ERROR back, or two servers
// (or one, told its own address) would answer each other without end.
func TestNoAnswerToAnError(t *testing.T) {
	s := NewServer(t0)
	other := ap("198.51.100.9:47475")
	pkt := createPkt("b")
	pkt[4] = Version + 1
	out := s.Handle(pkt, other, t0)
	if len(out) != 1 || out[0].Data[5] != TError {
		t.Fatalf("another version's CREATE: %v", out)
	}
	if again := s.Handle(out[0].Data, other, t0); len(again) != 0 {
		t.Fatalf("an ERROR was answered: %v", again)
	}
}

// What comes back from the server without counting as relayed stays small,
// and counts in the month's bytes.
func TestAnswersAreSmallAndCounted(t *testing.T) {
	s, r, who := migRoom(t, Version, true)
	big := func(pkt []byte) []byte { return append(pkt, make([]byte, 2048-len(pkt))...) }
	for _, pkt := range [][]byte{
		keepalivePkt(r.handle, 0, r.key), promotePkt(r.handle, 0, r.key),
		settingsPkt(r.handle, r.key, FlagInGame, 4, 0, 0, noName),
	} {
		for _, p := range [][]byte{pkt, big(pkt)} {
			out := s.Handle(p, who[0], t0)
			if len(out) != 1 || string(out[0].Data) != string(p[:min(len(p), MaxEcho)]) {
				t.Fatalf("type %d, %d bytes: %v", p[5], len(p), out)
			}
		}
	}
	// The longest any console sends: a KEEPALIVE with its local address and
	// round trip, SETTINGS and PROMOTE padded to MinAddrs.
	if longest := max(6+2+1+8+AddrLen+2, MinAddrs); longest > MaxEcho {
		t.Fatalf("a console's own %d bytes don't come back whole", longest)
	}
	s.Month, s.MonthBytes = MonthOf(t0), 0
	ka := s.Handle(keepalivePkt(r.handle, 0, r.key), who[0], t0)
	s.countSent(ka[0])
	if want := uint64(len(ka[0].Data) + UDPOverhead); s.MonthBytes != want {
		t.Fatalf("%d bytes counted for an answer, want %d", s.MonthBytes, want)
	}
	// A relayed packet is counted once.
	before := s.MonthBytes
	out := s.Handle(relayPkt(r.handle, 1, "abcd"), who[0], t0)
	if len(out) != 1 || binary.LittleEndian.Uint16(out[0].Data[1:]) != r.handle {
		t.Fatalf("not relayed: %v", out)
	}
	s.countSent(out[0])
	if want := before + 4 + 4 + UDPOverhead; s.MonthBytes != want {
		t.Fatalf("%d bytes counted with a relayed packet, want %d", s.MonthBytes, want)
	}
}
