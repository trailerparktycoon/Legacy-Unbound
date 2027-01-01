package main

import (
	"bytes"
	"encoding/binary"
	"encoding/hex"
	"fmt"
	"net/netip"
	"os"
	"strings"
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

// joinLocal: a JOIN with the console's address on its own network.
func joinLocal(code, build, local string) []byte {
	b := joinPkt(code, build)
	copy(b[6+CodeLen+1+len(build):], appendAddr(nil, ap(local)))
	return b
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

// In a game a newcomer gets a place nobody has played at in it, however long
// ago that player left: the game turns it away from any other
// (docs/netplay.md, "Joining mid-game"). A newcomer the game turned away
// spends no place. Back in the lobby every place is anyone's again.
func TestNewcomerInAGameGetsAnUnplayedPlace(t *testing.T) {
	s := NewServer(t0)
	host, j1, j2 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000"), ap("192.0.2.9:7000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j2, t0))
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, t0)
	s.Handle(leavePkt(rm.handle), j1, t0.Add(time.Second))
	at := t0.Add(s.Cfg.RejoinFor + time.Minute) // past the keeping
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, at)
	n1, n2 := ap("192.0.2.50:1"), ap("192.0.2.51:1")
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), n1, at)); p != 3 {
		t.Fatalf("a newcomer to the game at %d, want 3", p)
	}
	s.Handle(leavePkt(rm.handle), n1, at.Add(time.Second))
	at = at.Add(s.Cfg.RejoinFor + time.Minute)
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, at)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), n2, at)); p != 3 {
		t.Fatalf("after one turned away, a newcomer at %d, want 3", p)
	}
	s.Handle(leavePkt(rm.handle), n2, at.Add(time.Second))
	at = at.Add(s.Cfg.RejoinFor + time.Minute)
	s.Handle(settingsPkt(rm.handle, rm.key, 0, 4, 0, 0, noName), host, at)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), n1, at)); p != 1 {
		t.Fatalf("in the lobby again, a newcomer at %d, want 1", p)
	}
}

// leaveTwice: what a console sends as it goes back to its start screen (net.c,
// online_leave). It says so however the game ended: its player chose to leave,
// or read "Connection lost" and pressed a button. The server can't tell which.
func leaveTwice(s *Server, rm roomInfo, from netip.AddrPort, at time.Time) {
	s.Handle(leavePkt(rm.handle), from, at)
	s.Handle(leavePkt(rm.handle), from, at)
}

// A player that lost its connection in a game gets its own place again, in an
// open room and in a closed one: the game holds that seat and its characters
// for it (docs/netplay.md, "Rejoining"), and lets it in nowhere else. Every
// way there, as 0.9.8's net.c does it:
//   - the player's network fails: the host drops it at its timeout (20 s), and
//     its own LEAVE comes once the network is back and it has read "Connection
//     lost", or never;
//   - the host's network fails: the player is still a member as it says LEAVE.
func TestLostConnectionKeepsThePlace(t *testing.T) {
	for _, locked := range []bool{false, true} {
		for _, c := range []struct {
			name        string
			drop, leave time.Duration // after the cut; 0 it never comes
		}{
			{"its network, LEAVE long after the DROP", 20 * time.Second, 70 * time.Second},
			{"its network, LEAVE right after the DROP", 20 * time.Second, 20*time.Second + 300*time.Millisecond},
			{"its network, no LEAVE", 20 * time.Second, 0},
			{"the host's network", 0, 25 * time.Second},
		} {
			s := NewServer(t0)
			host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
			rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
			peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
			flags := byte(FlagInGame)
			if locked {
				flags |= FlagLocked
			}
			s.Handle(settingsPkt(rm.handle, rm.key, flags, 4, 0, 0, noName), host, t0)
			cut := t0.Add(5 * time.Minute)
			s.Handle(settingsPkt(rm.handle, rm.key, flags, 4, 0, 0, noName), host, cut)
			if c.drop > 0 {
				s.Handle(dropPkt(rm, 1, false), host, cut.Add(c.drop))
			}
			if c.leave > 0 {
				leaveTwice(s, rm, j1, cut.Add(c.leave))
			}
			at := cut.Add(90 * time.Second)
			if locked {
				if e := errOf(hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.9:7000"), at)); e != ErrLocked {
					t.Fatalf("%s: a stranger in a closed room: error %d, want ErrLocked", c.name, e)
				}
			}
			// Its game started again: a new port.
			if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6001"), at)); p != 1 {
				t.Fatalf("closed %v, %s: back at %d, want 1", locked, c.name, p)
			}
		}
	}
}

// The same as 0.9.8 does it: what its own net.c sent the server, recorded on
// loopback in a game of two (testdata/lost-connection-0.9.8.txt: a line a
// datagram, with its ms, who sent it and its bytes). One console's network is
// cut for 9 s with a timeout of 6, "Connection lost" is dismissed once it is
// back, and the player joins again with the same code.
func TestLostConnectionAs098SendsIt(t *testing.T) {
	data, err := os.ReadFile("testdata/lost-connection-0.9.8.txt")
	if err != nil {
		t.Fatal(err)
	}
	runs := strings.Split(string(data), "# ")[1:]
	if len(runs) != 4 {
		t.Fatalf("%d recordings, want 4", len(runs))
	}
	for _, run := range runs {
		lines := strings.Split(strings.TrimSpace(run), "\n")
		name := lines[0]
		s := NewServer(t0)
		from := map[string]netip.AddrPort{"host": ap("198.51.100.1:5000"), "player": ap("203.0.113.7:6000"),
			"again": ap("203.0.113.7:6001")}
		place := map[string]int{}
		var rm roomInfo
		var key []byte // the recorded room's
		var at time.Time
		left := 0
		for _, l := range lines[1:] {
			var ms int
			var who, hexed string
			if _, err := fmt.Sscan(l, &ms, &who, &hexed); err != nil {
				t.Fatalf("%s: %q: %v", name, l, err)
			}
			pkt, err := hex.DecodeString(hexed)
			if err != nil {
				t.Fatalf("%s: %q: %v", name, l, err)
			}
			at = t0.Add(time.Duration(ms) * time.Millisecond)
			switch pkt[5] {
			case TCreate:
				if rm = mustRoom(t, hs(s, pkt, from[who], at)); rm.handle != 1 {
					t.Fatalf("%s: handle %d, the recorded one is 1", name, rm.handle)
				}
				continue
			case TJoin: // with this room's code
				copy(pkt[6:], rm.code)
				place[who], _ = peerOfOut(t, hs(s, pkt, from[who], at))
				continue
			case TSettings:
				key = append([]byte(nil), pkt[8:16]...)
			case TLeave:
				left++
			}
			s.Handle(bytes.Replace(pkt, key, appendU64(nil, rm.key), 1), from[who], at)
		}
		if left != 2 || place["player"] != 1 || place["again"] != 1 {
			t.Errorf("%s: %d LEAVEs, places %v, want 2 and place 1 both times", name, left, place)
		}
		// Someone who wasn't in the game: a closed room still says no, and an
		// open one gives a place nobody has played at.
		out := hs(s, joinPkt(rm.code, "0.9.8"), ap("192.0.2.9:7000"), at)
		if strings.Contains(name, "closed") {
			if e := errOf(out); e != ErrLocked {
				t.Errorf("%s: a stranger gets error %d, want ErrLocked", name, e)
			}
		} else if p, _ := peerOfOut(t, out); p != 2 {
			t.Errorf("%s: a stranger at %d, want 2", name, p)
		}
	}
}

// The same in the room's next game: how a player left the one before it says
// nothing of its place in this one.
func TestLeavingOneGameKeepsThePlaceInTheNext(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	set := func(flags byte, at time.Time) {
		s.Handle(settingsPkt(rm.handle, rm.key, flags, 4, 0, 0, noName), host, at)
	}
	set(FlagInGame, t0)
	at := t0.Add(time.Minute)
	leaveTwice(s, rm, j1, at) // the first game, on purpose
	set(0, at)
	again := ap("203.0.113.7:6001")
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), again, at)); p != 1 {
		t.Fatalf("in the lobby at %d, want 1", p)
	}
	set(FlagInGame, at)
	at = at.Add(time.Minute)
	s.Handle(dropPkt(rm, 1, false), host, at) // the second, its game crashed
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6002"), at)); p != 1 {
		t.Fatalf("back in the second game at %d, want 1", p)
	}
}

// Who left a game on purpose and joins again while it goes on is offered its
// old place while that is kept, as the server can't tell it from a player that
// lost its connection. Once it isn't, it is a newcomer to that game: a place
// nobody has played at.
func TestLeaverIsANewcomerOnceThePlaceIsNotKept(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, t0)
	at := t0.Add(time.Minute)
	leaveTwice(s, rm, j1, at)
	again := ap("203.0.113.7:6001")
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), again, at)); p != 1 {
		t.Fatalf("while its place is kept at %d, want 1", p)
	}
	s.Handle(leavePkt(rm.handle), again, at.Add(time.Second)) // the game turned it away
	at = at.Add(s.Cfg.RejoinFor + time.Minute)
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, at)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6002"), at)); p != 2 {
		t.Fatalf("after the keeping at %d, want 2", p)
	}
}

// A game that has moved to another host. 0.9.8's takes no newcomer then, and
// one at a place nobody has played at would wait for an answer that never
// comes, so the server says no at once. A later build says that its game does
// (FlagTakesNew), at a place nobody has played at. Either way a player it lost
// gets its own place back, and the next game takes newcomers as ever.
func TestNewcomerAfterTheHostMoved(t *testing.T) {
	for _, flag := range []byte{0, FlagTakesNew} {
		for _, kept := range []time.Duration{time.Minute, 7 * time.Minute} { // the old host's place is, or no longer
			s := NewServer(t0)
			host, j1, j2 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000"), ap("203.0.113.8:6000")
			rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
			peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
			peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j2, t0))
			set := func(from netip.AddrPort, flags byte, at time.Time) {
				s.Handle(settingsPkt(rm.handle, rm.key, flags|flag, 4, 0, 0, noName), from, at)
			}
			set(host, FlagInGame, t0)
			at := t0.Add(time.Minute)
			if out := s.Handle(promotePkt(rm.handle, 1, rm.key), j1, at); len(out) != 1 || out[0].Data[5] != TPromote {
				t.Fatalf("the promotion: %v", out)
			}
			set(j1, FlagInGame, at)
			at = at.Add(kept)
			set(j1, FlagInGame, at)
			s.Handle(dropPkt(rm, 2, false), j1, at) // player 3 lost its connection
			new1 := ap("192.0.2.9:7000")
			out := hs(s, joinPkt(rm.code, "b1"), new1, at)
			if flag == 0 {
				if e := errOf(out); e != ErrLocked {
					t.Fatalf("a newcomer to 0.9.8's game: error %d, want ErrLocked", e)
				}
			} else if p, _ := peerOfOut(t, out); p != 3 {
				t.Fatalf("a newcomer at %d, want 3", p)
			}
			if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.8:6001"), at)); p != 2 {
				t.Fatalf("flags %d: player 3 back at %d, want 2", flag, p)
			}
			// Back in the lobby, and the next game.
			s.Handle(leavePkt(rm.handle), new1, at)
			set(j1, 0, at)
			if out := hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.10:7000"), at); errOf(out) != -1 {
				t.Fatalf("flags %d: in the lobby: error %d", flag, errOf(out))
			}
			s.Handle(leavePkt(rm.handle), ap("192.0.2.10:7000"), at)
			set(j1, FlagInGame, at)
			if out := hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.11:7000"), at); errOf(out) != -1 {
				t.Fatalf("flags %d: in the next game: error %d", flag, errOf(out))
			}
		}
	}
}

// The host says DROP once, and it can be lost on the way. The player's place
// is still kept when the server itself gives up on the silent console, so it
// gets its seat back, in a closed room too.
func TestLostDropKeepsThePlace(t *testing.T) {
	for _, flags := range []byte{FlagInGame, FlagInGame | FlagLocked} {
		s := NewServer(t0)
		host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
		rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
		peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
		at := t0
		for ; at.Sub(t0) <= MemberIdle+10*time.Second; at = at.Add(10 * time.Second) {
			s.Handle(settingsPkt(rm.handle, rm.key, flags, 4, 0, 0, noName), host, at)
			s.Sweep(at)
		}
		if n := s.Players(); n != 1 {
			t.Fatalf("%d players after the silence", n)
		}
		if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6001"), at)); p != 1 {
			t.Fatalf("flags %d: back at %d, want 1", flags, p)
		}
	}
}

// A player whose game crashed is dropped; another console behind the same
// address (its house) asks first, gets the place and is turned away by the
// game, leaving at once. The player still gets its place back after that.
func TestTurnedAwayLeavesThePlaceKept(t *testing.T) {
	for _, dropFirst := range []bool{false, true} {
		s := NewServer(t0)
		host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
		rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
		peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
		s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, t0)
		at := t0.Add(time.Minute)
		s.Handle(dropPkt(rm, 1, false), host, at)
		other := ap("203.0.113.7:6001")
		if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), other, at)); p != 1 {
			t.Fatalf("drop first %v: the other console at %d, want 1", dropFirst, p)
		}
		at = at.Add(2 * time.Second)
		if dropFirst {
			s.Handle(dropPkt(rm, 1, false), host, at)
		}
		s.Handle(leavePkt(rm.handle), other, at)
		if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6002"), at)); p != 1 {
			t.Fatalf("drop first %v: the player is back at %d, want 1", dropFirst, p)
		}
	}
}

// A player's game crashes and its host drops it; a second console in the same
// house joins. Its address on that network says it is another console, so it
// gets a place of its own and the player's waits for the player, in a game
// and in the lobby. A console that doesn't give that address could be either.
func TestSecondConsoleInTheHouse(t *testing.T) {
	const player, second = "192.0.2.10:6000", "192.0.2.11:6000"
	for _, flags := range []byte{0, FlagInGame} {
		s := NewServer(t0)
		host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
		rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
		peerOfOut(t, hs(s, joinLocal(rm.code, "b1", player), j1, t0))
		s.Handle(settingsPkt(rm.handle, rm.key, flags, 4, 0, 0, noName), host, t0)
		at := t0.Add(time.Minute)
		s.Handle(dropPkt(rm, 1, false), host, at)
		if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", second), ap("203.0.113.7:6001"), at)); p != 2 {
			t.Fatalf("flags %d: the second console at %d, want 2", flags, p)
		}
		if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", player), ap("203.0.113.7:6002"), at)); p != 1 {
			t.Fatalf("flags %d: the player is back at %d, want 1", flags, p)
		}
		s.Handle(dropPkt(rm, 1, false), host, at.Add(time.Second))
		if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("203.0.113.7:6003"), at.Add(time.Second))); p != 1 {
			t.Fatalf("flags %d: a console with no local address at %d, want 1", flags, p)
		}
	}
}

// playedRoom: a room in a game with players at every place, places 1 to 3
// from houses 1 to 3 (203.0.113.<place>), each at 192.0.2.10 in its house.
func playedRoom(t *testing.T, s *Server, host netip.AddrPort) (roomInfo, [MaxPeers]netip.AddrPort) {
	t.Helper()
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	at := [MaxPeers]netip.AddrPort{host}
	for i := 1; i < MaxPeers; i++ {
		at[i] = netip.AddrPortFrom(netip.AddrFrom4([4]byte{203, 0, 113, byte(i)}), 6000)
		if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), at[i], t0)); p != i {
			t.Fatalf("joiner %d at %d", i, p)
		}
	}
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, t0)
	return rm, at
}

// The same with every place played at: the second console can only be
// offered the player's own. The game turns it away, and the place is the
// player's as before, for as long as before.
func TestSecondConsoleTurnedAway(t *testing.T) {
	s := NewServer(t0)
	host := ap("198.51.100.1:5000")
	rm, _ := playedRoom(t, s, host)
	at := t0.Add(time.Minute)
	s.Handle(dropPkt(rm, 1, false), host, at)
	until := s.rooms[rm.handle].kept[1].until
	second := ap("203.0.113.1:6001")
	if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.11:6000"), second, at)); p != 1 {
		t.Fatalf("the second console at %d, want 1", p)
	}
	s.Handle(leavePkt(rm.handle), second, at.Add(2*time.Second))
	k := s.rooms[rm.handle].kept[1]
	if k.local != ap("192.0.2.10:1").Addr() || k.until != until {
		t.Fatalf("the place is kept for %v until %v, want the player until %v", k.local, k.until, until)
	}
	if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), ap("203.0.113.1:6002"), at.Add(3*time.Second))); p != 1 {
		t.Fatalf("the player is back at %d, want 1", p)
	}
}

// With every place played at, a console that comes back with another address
// on its network (its lease ran out, say) still gets its own place, not the
// one of another player that was dropped before it.
func TestConsoleWithANewLocalAddress(t *testing.T) {
	s := NewServer(t0)
	host := ap("198.51.100.1:5000")
	rm, _ := playedRoom(t, s, host)
	at := t0.Add(time.Minute)
	s.Handle(dropPkt(rm, 1, false), host, at)
	s.Handle(dropPkt(rm, 3, false), host, at.Add(time.Second))
	if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.77:6000"), ap("203.0.113.3:6001"), at.Add(2*time.Second))); p != 3 {
		t.Fatalf("back at %d, want 3", p)
	}
}

// gonePkt: a DROP that says its player left the game on purpose.
func gonePkt(rm roomInfo, place byte) []byte {
	b := dropPkt(rm, place, false)
	b[6+2+1+8+1] = 1
	return b
}

// Every place has been played at, one player was dropped and another left on
// purpose, which its host says. Whoever left and comes back gets its old
// place, and a newcomer gets that one too: the dropped player may still come
// back to its own, though its keeping ends first. Whichever of the leaver's
// LEAVE and its host's DROP comes first.
func TestLeaverComesBackToAGameWithNoUnplayedPlace(t *testing.T) {
	for _, who := range []string{"203.0.113.2:6001", "192.0.2.200:6000"} {
		for _, dropFirst := range []bool{false, true} {
			s := NewServer(t0)
			host := ap("198.51.100.1:5000")
			rm, j := playedRoom(t, s, host)
			at := t0.Add(time.Minute)
			s.Handle(dropPkt(rm, 1, false), host, at)
			at = at.Add(time.Minute)
			if dropFirst {
				s.Handle(gonePkt(rm, 2), host, at)
			}
			leaveTwice(s, rm, j[2], at)
			if !dropFirst {
				s.Handle(gonePkt(rm, 2), host, at)
			}
			if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), ap(who), at.Add(time.Second))); p != 2 {
				t.Fatalf("%s, drop first %v: at %d, want 2", who, dropFirst, p)
			}
			if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), ap("203.0.113.1:6001"), at.Add(2*time.Second))); p != 1 {
				t.Fatalf("%s, drop first %v: the dropped player at %d, want 1", who, dropFirst, p)
			}
		}
	}
}

// A host's game crashes and another player takes over: the server keeps the
// old host's place for it, but the game can't give that one again. The new
// host says so, and the old one is offered a place nobody has played at.
func TestOldHostComesBackToAnotherPlace(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, t0)
	at := t0.Add(time.Minute)
	s.Handle(promotePkt(rm.handle, 1, rm.key), j1, at)
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame|FlagTakesNew, 4, 0, 0, noName), j1, at)
	s.Handle(gonePkt(rm, 0), j1, at)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("198.51.100.1:5001"), at.Add(time.Second))); p != 2 {
		t.Fatalf("the old host is back at %d, want 2", p)
	}
}

// The same with a version of the game that takes nobody new once its host
// has changed: another console of the old host's house, at another address
// on its own network, is offered the kept place too, never one where it
// would wait for an answer. Nobody's place is kept for a stranger.
func TestMovedGameThatTakesNobodyNew(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), j1, t0))
	j2 := ap("203.0.113.8:6000")
	peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), j2, t0))
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), host, t0)
	at := t0.Add(time.Minute)
	s.Handle(promotePkt(rm.handle, 1, rm.key), j1, at)
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame, 4, 0, 0, noName), j1, at)
	s.Handle(dropPkt(rm, 2, false), j1, at)
	if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.77:6000"), ap("203.0.113.8:6001"), at)); p != 2 {
		t.Fatalf("back at %d, want 2", p)
	}
	if e := errOf(hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.200:7000"), at)); e != ErrLocked {
		t.Fatalf("a stranger gets error %d, want ErrLocked", e)
	}
}

// In a closed room only a player who was in the game gets in: one that comes
// back with another address on its network is offered its own place, not an
// unplayed one, where the game would take it for a newcomer and refuse it.
func TestClosedRoomWithANewLocalAddress(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("198.51.100.1:5000"), ap("203.0.113.7:6000")
	rm := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), j1, t0))
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame|FlagLocked, 4, 0, 0, noName), host, t0)
	at := t0.Add(time.Minute)
	s.Handle(dropPkt(rm, 1, false), host, at)
	if p, _ := peerOfOut(t, hs(s, joinLocal(rm.code, "b1", "192.0.2.77:6000"), ap("203.0.113.7:6001"), at)); p != 1 {
		t.Fatalf("back at %d, want 1", p)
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

// Everyone has played, and the first joiner loses its connection: its place is
// the only free one, so a newcomer gets it. The host removes the newcomer. It
// is the newcomer that may not come back, in whatever order the server hears
// of it, and never the player the place was kept for.
func TestRemovedNewcomerAtAKeptPlace(t *testing.T) {
	newcomer, at := ap("192.0.2.9:7000"), t0.Add(time.Minute)
	for _, c := range []struct {
		name string
		want int // the first player's answer: -1 is a place; 0.9.8's game takes nobody once it has moved
		out  func(s *Server, rm roomInfo, host netip.AddrPort, joiner [MaxPeers]netip.AddrPort) netip.AddrPort
	}{
		{"the host's word first", -1, func(s *Server, rm roomInfo, host netip.AddrPort, _ [MaxPeers]netip.AddrPort) netip.AddrPort {
			return host
		}},
		{"its LEAVE first", -1, func(s *Server, rm roomInfo, host netip.AddrPort, _ [MaxPeers]netip.AddrPort) netip.AddrPort {
			s.Handle(leavePkt(rm.handle), newcomer, at)
			return host
		}},
		{"dropped first", -1, func(s *Server, rm roomInfo, host netip.AddrPort, _ [MaxPeers]netip.AddrPort) netip.AddrPort {
			s.Handle(dropPkt(rm, 1, false), host, at)
			return host
		}},
		{"it was the host for a moment", ErrLocked, func(s *Server, rm roomInfo, _ netip.AddrPort, j [MaxPeers]netip.AddrPort) netip.AddrPort {
			s.Handle(promotePkt(rm.handle, 1, rm.key), newcomer, at)
			s.Handle(promotePkt(rm.handle, 2, rm.key), j[2], at)
			return j[2]
		}},
	} {
		s := NewServer(t0)
		host := ap("198.51.100.1:5000")
		rm, j := playedRoom(t, s, host)
		s.Handle(dropPkt(rm, 1, false), host, at)
		if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), newcomer, at)); p != 1 {
			t.Fatalf("%s: the newcomer at %d, want 1", c.name, p)
		}
		s.Handle(dropPkt(rm, 1, true), c.out(s, rm, host, j), at)
		if e := errOf(hs(s, joinPkt(rm.code, "b1"), newcomer, at.Add(time.Second))); e != ErrKicked {
			t.Errorf("%s: the newcomer: error %d, want ErrKicked", c.name, e)
		}
		if e := errOf(hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), j[1], at.Add(2*time.Second))); e != c.want {
			t.Errorf("%s: the player who lost the connection: error %d, want %d", c.name, e, c.want)
		}
		if s.Counts.Removed != 1 {
			t.Errorf("%s: removed count %d", c.name, s.Counts.Removed)
		}
	}
}

// The host hands over, or leaves: the new host's word about the old one's
// place is about the old host, never a player the place was kept for before.
func TestRemovedOldHostAtAKeptPlace(t *testing.T) {
	newcomer, at := ap("192.0.2.9:7000"), t0.Add(time.Minute)
	for _, leaves := range []bool{false, true} {
		s := NewServer(t0)
		host := ap("198.51.100.1:5000")
		rm, j := playedRoom(t, s, host)
		s.Handle(dropPkt(rm, 1, false), host, at)
		peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), newcomer, at))
		s.Handle(promotePkt(rm.handle, 1, rm.key), newcomer, at)
		// The first host's place, kept for it as it handed over.
		s.Handle(dropPkt(rm, 0, true), newcomer, at)
		if e := errOf(hs(s, joinPkt(rm.code, "b1"), host, at.Add(time.Second))); e != ErrKicked {
			t.Errorf("leaves %v: the first host: error %d, want ErrKicked", leaves, e)
		}
		if leaves {
			s.Handle(leavePkt(rm.handle), newcomer, at)
		}
		s.Handle(promotePkt(rm.handle, 2, rm.key), j[2], at)
		s.Handle(dropPkt(rm, 1, true), j[2], at)
		if e := errOf(hs(s, joinLocal(rm.code, "b1", "192.0.2.10:6000"), j[1], at.Add(time.Second))); e == ErrKicked {
			t.Errorf("leaves %v: the player who lost the connection is taken for the one removed", leaves)
		}
	}
}

// Once two hosts have left a game under way, a newcomer gets the second one's
// place: the game gives the first host's, player 1's, to nobody again, and
// one sent there would be told that the game is full.
func TestNewcomerAfterTwoHostsLeft(t *testing.T) {
	s := NewServer(t0)
	host := ap("198.51.100.1:5000")
	rm, j := playedRoom(t, s, host)
	at := t0.Add(time.Minute)
	s.Handle(leavePkt(rm.handle), host, at)
	s.Handle(promotePkt(rm.handle, 1, rm.key), j[1], at)
	s.Handle(gonePkt(rm, 0), j[1], at)
	s.Handle(leavePkt(rm.handle), j[1], at)
	s.Handle(promotePkt(rm.handle, 2, rm.key), j[2], at)
	s.Handle(settingsPkt(rm.handle, rm.key, FlagInGame|FlagTakesNew, 4, 0, 0, noName), j[2], at)
	s.Handle(gonePkt(rm, 1), j[2], at)
	if p, _ := peerOfOut(t, hs(s, joinPkt(rm.code, "b1"), ap("192.0.2.9:7000"), at.Add(time.Second))); p != 1 {
		t.Fatalf("the newcomer is at %d, want 1", p)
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
