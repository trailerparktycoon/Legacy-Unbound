package main

import (
	"encoding/binary"
	"net"
	"net/netip"
	"strings"
	"testing"
	"time"
)

var t0 = time.Date(2026, 11, 26, 12, 0, 0, 0, time.UTC)

func ap(s string) netip.AddrPort { return netip.MustParseAddrPort(s) }

func createPkt(build string) []byte {
	p := []byte{byte(len(build))}
	p = append(p, build...)
	b := control(TCreate, p)
	for len(b) < MinCreate {
		b = append(b, 0)
	}
	return b
}

func joinPkt(code, build string) []byte {
	p := append([]byte(code), byte(len(build)))
	p = append(p, build...)
	b := control(TJoin, p)
	for len(b) < MinCreate {
		b = append(b, 0)
	}
	return b
}

// cookieAt: where a CREATE's or JOIN's cookie goes (after the local address).
func cookieAt(pkt []byte) int {
	if pkt[5] == TJoin {
		return 6 + CodeLen + 1 + int(pkt[6+CodeLen]) + AddrLen
	}
	return 6 + 1 + int(pkt[6]) + AddrLen
}

func withCookie(pkt, cookie []byte) []byte {
	b := append([]byte(nil), pkt...)
	copy(b[cookieAt(b):], cookie)
	return b
}

// hs: a CREATE or JOIN as a console sends it: the server's COOKIE first,
// then the request again with it.
func hs(s *Server, pkt []byte, from netip.AddrPort, now time.Time) []Out {
	out := s.Handle(pkt, from, now)
	if len(out) == 1 && isControl(out[0].Data) && out[0].Data[5] == TCookie {
		return s.Handle(withCookie(pkt, out[0].Data[6:14]), from, now)
	}
	return out
}

type roomInfo struct {
	code   string
	key    uint64
	handle uint16
}

func mustRoom(t *testing.T, out []Out) roomInfo {
	t.Helper()
	if len(out) != 1 || !isControl(out[0].Data) || out[0].Data[5] != TRoom {
		t.Fatalf("want a ROOM, got %v", out)
	}
	p := out[0].Data[6:]
	return roomInfo{string(p[:CodeLen]), binary.LittleEndian.Uint64(p[CodeLen:]),
		binary.LittleEndian.Uint16(p[CodeLen+8:])}
}

func errOf(out []Out) int {
	if len(out) != 1 || !isControl(out[0].Data) || out[0].Data[5] != TError {
		return -1
	}
	return int(out[0].Data[6])
}

func peerOfOut(t *testing.T, out []Out) (int, uint64) {
	t.Helper()
	if len(out) < 1 || !isControl(out[0].Data) || out[0].Data[5] != TPeer {
		t.Fatalf("want a PEER, got %v (error %d)", out, errOf(out))
	}
	p := out[0].Data[6:]
	return int(p[2]), binary.LittleEndian.Uint64(p[3:])
}

func relayPkt(handle uint16, to byte, game string) []byte {
	pre := relayPrefix(handle, to)
	return append(pre[:], game...)
}

func TestCodes(t *testing.T) {
	s := NewServer(t0)
	seen := map[string]bool{}
	for i := 0; i < 2000; i++ {
		c := s.NewCode()
		if len(c) != CodeLen {
			t.Fatalf("code %q", c)
		}
		for _, ch := range c {
			if !strings.ContainsRune(CodeAlphabet, ch) {
				t.Fatalf("code %q has %q", c, ch)
			}
		}
		seen[c] = true
	}
	if len(seen) < 1990 {
		t.Fatalf("only %d different codes in 2000", len(seen))
	}
	if len(CodeAlphabet) != 31 || strings.ContainsAny(CodeAlphabet, "ILO01") {
		t.Fatalf("alphabet %q", CodeAlphabet)
	}
}

func TestRoomLifecycleAndRelay(t *testing.T) {
	s := NewServer(t0)
	host, j1, j2, j3, j4 := ap("203.0.113.1:5000"), ap("203.0.113.2:5000"), ap("203.0.113.3:5000"), ap("203.0.113.4:5000"),
		ap("203.0.113.5:5000")
	r := mustRoom(t, hs(s, createPkt("b1"), host, t0))
	if r.key == 0 || r.handle == 0 {
		t.Fatal("no key or handle")
	}
	// The ROOM lost and CREATE sent again: the same room.
	if r2 := mustRoom(t, hs(s, createPkt("b1"), host, t0)); r2 != r {
		t.Fatal("a repeated CREATE made another room")
	}
	if e := errOf(hs(s, joinPkt("ZZZZZZ", "b1"), j1, t0)); e != ErrUnknown {
		t.Fatalf("unknown code: error %d", e)
	}
	if e := errOf(hs(s, joinPkt(r.code, "b2"), j1, t0)); e != ErrBuild {
		t.Fatalf("wrong build: error %d", e)
	}
	p, key := peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j1, t0))
	if p != 1 || key != r.key {
		t.Fatalf("joiner 1: peer %d", p)
	}
	if p2, _ := peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j1, t0)); p2 != 1 {
		t.Fatal("a repeated JOIN moved the joiner")
	}
	peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j2, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j3, t0))
	if e := errOf(hs(s, joinPkt(r.code, "b1"), j4, t0)); e != ErrFull {
		t.Fatalf("full room: error %d", e)
	}
	if s.Players() != 4 {
		t.Fatalf("%d players", s.Players())
	}

	// Relay: joiner 1 to the host arrives marked as from peer 1, unread.
	out := s.Handle(relayPkt(r.handle, 0, "GDLN-game-bytes"), j1, t0)
	if len(out) != 1 || out[0].To != host || out[0].Data[3] != 1 || string(out[0].Data[4:]) != "GDLN-game-bytes" {
		t.Fatalf("relay to host: %v", out)
	}
	// The host to joiner 2.
	out = s.Handle(relayPkt(r.handle, 2, "x"), host, t0)
	if len(out) != 1 || out[0].To != j2 || out[0].Data[3] != 0 {
		t.Fatalf("relay to joiner: %v", out)
	}
	// Not a member, a wrong handle, oneself, an empty place, too big: dropped.
	for _, c := range []struct {
		pkt  []byte
		from netip.AddrPort
	}{
		{relayPkt(r.handle, 0, "x"), j4},
		{relayPkt(r.handle+1, 0, "x"), j1},
		{relayPkt(r.handle, 1, "x"), j1},
		{relayPkt(r.handle, 9, "x"), j1},
		{relayPkt(r.handle, 0, strings.Repeat("x", MaxGame+1)), j1},
	} {
		if out := s.Handle(c.pkt, c.from, t0); len(out) != 0 {
			t.Fatalf("relay should drop: %v", out)
		}
	}
	if s.Counts.Relayed != 2 || s.Counts.RelayDropped != 5 {
		t.Fatalf("counts %+v", s.Counts)
	}

	// A joiner leaves; its place opens for another.
	lv := control(TLeave, appendU16(nil, r.handle))
	s.Handle(lv, j3, t0)
	if p4, _ := peerOfOut(t, hs(s, joinPkt(r.code, "b1"), j4, t0)); p4 != 3 {
		t.Fatalf("the open place: %d", p4)
	}
	// The host leaves: the room closes.
	s.Handle(lv, host, t0)
	if s.Rooms() != 0 || s.Players() != 0 {
		t.Fatalf("after the host left: %d rooms, %d players", s.Rooms(), s.Players())
	}
	if out := s.Handle(relayPkt(r.handle, 0, "x"), j1, t0); len(out) != 0 {
		t.Fatal("relay into a closed room")
	}
}

func keepalivePkt(handle uint16, peer byte, key uint64) []byte {
	p := appendU16(nil, handle)
	p = append(p, peer)
	return control(TKeepalive, appendU64(p, key))
}

func TestExpiryAndKeepalive(t *testing.T) {
	s := NewServer(t0)
	host, j1 := ap("203.0.113.1:5000"), ap("203.0.113.2:5000")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j1, t0))
	// The host keeps the room alive; the joiner goes quiet and is dropped.
	for m := 1; m <= 3; m++ {
		now := t0.Add(time.Duration(m) * 50 * time.Second)
		out := s.Handle(keepalivePkt(r.handle, 0, r.key), host, now)
		if len(out) != 1 || out[0].Data[5] != TKeepalive {
			t.Fatalf("keepalive answer: %v", out)
		}
		s.Sweep(now)
	}
	if s.Rooms() != 1 || s.Players() != 1 {
		t.Fatalf("after 150 s: %d rooms, %d players", s.Rooms(), s.Players())
	}
	// A wrong key is not a member.
	if e := errOf(s.Handle(keepalivePkt(r.handle, 0, r.key+1), host, t0)); e != ErrNotMember {
		t.Fatalf("wrong key: %d", e)
	}
	// Two minutes of silence close the room.
	s.Sweep(t0.Add(150*time.Second + RoomIdle))
	if s.Rooms() != 0 {
		t.Fatal("a silent room stayed open")
	}
}

func TestRebind(t *testing.T) {
	s := NewServer(t0)
	host, j1, j1b := ap("203.0.113.1:5000"), ap("203.0.113.2:5000"), ap("203.0.113.2:6001")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j1, t0))
	// The joiner's NAT moved it: its keepalive (with the key) moves it too.
	if out := s.Handle(keepalivePkt(r.handle, 1, r.key), j1b, t0); len(out) != 1 || out[0].Data[5] != TKeepalive {
		t.Fatalf("rebind: %v", out)
	}
	out := s.Handle(relayPkt(r.handle, 1, "x"), host, t0)
	if len(out) != 1 || out[0].To != j1b {
		t.Fatalf("relay after rebind went to %v", out)
	}
	if out := s.Handle(relayPkt(r.handle, 0, "x"), j1, t0); len(out) != 0 {
		t.Fatal("the old address still relays")
	}
}

func TestLimitsAndAmplification(t *testing.T) {
	s := NewServer(t0)
	// Short requests get nothing: no reply is larger than its request.
	if out := s.Handle(control(TCreate, []byte{1, 'b'}), ap("203.0.113.9:1"), t0); len(out) != 0 {
		t.Fatal("answered a short CREATE")
	}
	if out := s.Handle(control(TStatus, nil), ap("203.0.113.9:1"), t0); len(out) != 0 {
		t.Fatal("answered a short STATUS")
	}
	for _, typ := range []byte{TCreate, TJoin} {
		var req []byte
		if typ == TCreate {
			req = createPkt("b")
		} else {
			req = joinPkt("AAAAAA", "b")
		}
		for _, o := range s.Handle(req, ap("203.0.113.8:1"), t0) {
			if len(o.Data) > len(req) {
				t.Fatalf("type %d: a %d-byte answer to %d bytes", typ, len(o.Data), len(req))
			}
		}
	}
	// Three open rooms from one address, then no more.
	ip := "198.51.100.1:"
	for i := 0; i < RoomsPerIP; i++ {
		mustRoom(t, hs(s, createPkt("b"), ap(ip+string(rune('1'+i))), t0))
	}
	if e := errOf(hs(s, createPkt("b"), ap(ip+"9"), t0)); e != ErrTooMany {
		t.Fatalf("fourth room: error %d", e)
	}
	// Five creates a minute.
	s2 := NewServer(t0)
	for i := 0; i < CreatesPerMin; i++ {
		a := ap("198.51.100.2:" + string(rune('1'+i)))
		mustRoom(t, hs(s2, createPkt("b"), a, t0))
		s2.Handle(control(TLeave, appendU16(nil, uint16(i+1))), a, t0)
	}
	if e := errOf(hs(s2, createPkt("b"), ap("198.51.100.2:9"), t0)); e != ErrSlowDown {
		t.Fatalf("sixth create in a minute: error %d", e)
	}
	mustRoom(t, hs(s2, createPkt("b"), ap("198.51.100.2:9"), t0.Add(61*time.Second)))
	// Ten joins a minute.
	s3 := NewServer(t0)
	for i := 0; i < JoinsPerMin; i++ {
		if e := errOf(hs(s3, joinPkt("AAAAAA", "b"), ap("198.51.100.3:1"), t0)); e != ErrUnknown {
			t.Fatalf("join %d: %d", i, e)
		}
	}
	if e := errOf(hs(s3, joinPkt("AAAAAA", "b"), ap("198.51.100.3:1"), t0)); e != ErrSlowDown {
		t.Fatalf("eleventh join: %d", e)
	}
}

// Over real sockets: Serve, a host and a joiner on loopback, a relayed
// packet each way, and -status.
func TestServeUDP(t *testing.T) {
	conn, err := net.ListenUDP("udp", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
	if err != nil {
		t.Skip("no UDP on loopback:", err)
	}
	stop := make(chan struct{})
	done := make(chan struct{})
	go func() { Serve(conn, DefaultConfig(), 0, stop); close(done) }()
	defer func() { close(stop); <-done; conn.Close() }()
	srv := conn.LocalAddr().(*net.UDPAddr).AddrPort()
	dial := func() *net.UDPConn {
		c, err := net.ListenUDP("udp", &net.UDPAddr{IP: net.IPv4(127, 0, 0, 1)})
		if err != nil {
			t.Fatal(err)
		}
		_ = c.SetReadDeadline(time.Now().Add(3 * time.Second))
		return c
	}
	ask := func(c *net.UDPConn, b []byte) []byte {
		if _, err := c.WriteToUDPAddrPort(b, srv); err != nil {
			t.Fatal(err)
		}
		buf := make([]byte, 2048)
		n, _, err := c.ReadFromUDPAddrPort(buf)
		if err != nil {
			t.Fatal(err)
		}
		return buf[:n]
	}
	askHS := func(c *net.UDPConn, b []byte) []byte {
		out := ask(c, b)
		if isControl(out) && out[5] == TCookie {
			out = ask(c, withCookie(b, out[6:14]))
		}
		return out
	}
	h, j := dial(), dial()
	defer h.Close()
	defer j.Close()
	r := mustRoom(t, []Out{{Data: askHS(h, createPkt("b"))}})
	peerOfOut(t, []Out{{Data: askHS(j, joinPkt(r.code, "b"))}})
	_, _ = j.WriteToUDPAddrPort(relayPkt(r.handle, 0, "hello"), srv)
	_ = got(t, h, "hello", 1)
	_, _ = h.WriteToUDPAddrPort(relayPkt(r.handle, 1, "back"), srv)
	_ = got(t, j, "back", 0)
}

func got(t *testing.T, c *net.UDPConn, want string, from byte) []byte {
	t.Helper()
	buf := make([]byte, 2048)
	n, _, err := c.ReadFromUDPAddrPort(buf)
	for err == nil && isControl(buf[:n]) { // a JOINED for the host
		n, _, err = c.ReadFromUDPAddrPort(buf)
	}
	if err != nil {
		t.Fatal(err)
	}
	if n < 4 || buf[0] != RelayTag || buf[3] != from || string(buf[4:n]) != want {
		t.Fatalf("relayed %q", buf[:n])
	}
	return buf[:n]
}

func withLocal(pkt []byte, local netip.AddrPort) []byte {
	// The local address goes right after the build; the rest is padding.
	b := append([]byte(nil), pkt...)
	at := 6 + 1 + int(b[6])
	if b[5] == TJoin {
		at = 6 + CodeLen + 1 + int(b[6+CodeLen])
	}
	copy(b[at:], appendAddr(nil, local))
	return b
}

func TestPunchAddresses(t *testing.T) {
	s := NewServer(t0)
	host, hostLocal := ap("203.0.113.1:5000"), ap("192.0.2.10:47475")
	j1, j1Local := ap("203.0.113.2:6000"), ap("192.0.2.20:51000")
	r := mustRoom(t, hs(s, withLocal(createPkt("b"), hostLocal), host, t0))
	out := hs(s, withLocal(joinPkt(r.code, "b"), j1Local), j1, t0)
	if len(out) != 2 || out[0].To != j1 || out[1].To != host || out[1].Data[5] != TJoined {
		t.Fatalf("join: %v", out)
	}
	// PEER: handle, peer, key, code, then the host's public and local.
	pr := &reader{b: out[0].Data[6+2+1+8+CodeLen:]}
	if pub, loc := pr.addr(), pr.addr(); pub != host || loc != hostLocal {
		t.Fatalf("PEER has the host at %v and %v", pub, loc)
	}
	// JOINED: handle, peer, then the joiner's public and local.
	jr := &reader{b: out[1].Data[6:]}
	if h, p := jr.u16(), jr.u8(); h != r.handle || p != 1 {
		t.Fatalf("JOINED for %d/%d", h, p)
	}
	if pub, loc := jr.addr(), jr.addr(); pub != j1 || loc != j1Local {
		t.Fatalf("JOINED has the joiner at %v and %v", pub, loc)
	}
	for _, o := range out {
		if o.To == j1 && len(o.Data) > MinCreate {
			t.Fatal("PEER larger than the JOIN")
		}
	}
	// The host asks again; only the host may, padded.
	ask := control(TAddrs, append(appendU16(nil, r.handle), 1))
	if got := s.Handle(ask, host, t0); len(got) != 0 {
		t.Fatal("answered a short ADDRS")
	}
	for len(ask) < MinAddrs {
		ask = append(ask, 0)
	}
	got := s.Handle(ask, host, t0)
	if len(got) != 1 || got[0].To != host || got[0].Data[5] != TJoined || len(got[0].Data) > len(ask) {
		t.Fatalf("ADDRS: %v", got)
	}
	if got := s.Handle(ask, j1, t0); len(got) != 0 {
		t.Fatal("a joiner got another's addresses")
	}
	// A console that couldn't punch through says so; only members count.
	pf := control(TPunchFailed, append(appendU16(nil, r.handle), 0))
	s.Handle(pf, j1, t0)
	s.Handle(pf, ap("203.0.113.99:1"), t0)
	if s.Counts.PunchFailed != 1 {
		t.Fatalf("punch failures %d", s.Counts.PunchFailed)
	}
	// Without a local address (none sent): zeros, read back as none.
	s2 := NewServer(t0)
	r2 := mustRoom(t, hs(s2, createPkt("b"), host, t0))
	out = hs(s2, joinPkt(r2.code, "b"), j1, t0)
	pr = &reader{b: out[0].Data[6+2+1+8+CodeLen:]}
	if pub, loc := pr.addr(), pr.addr(); pub != host || loc.IsValid() {
		t.Fatalf("no local: %v %v", pub, loc)
	}
}

func reintroPkt(handle uint16, me, other byte, key uint64, pad bool) []byte {
	p := appendU16(nil, handle)
	p = append(p, me, other)
	b := control(TReintro, appendU64(p, key))
	for pad && len(b) < MinAddrs {
		b = append(b, 0)
	}
	return b
}

func TestReintro(t *testing.T) {
	s := NewServer(t0)
	host, hostLocal := ap("203.0.113.1:5000"), ap("192.0.2.10:47475")
	j1, j1Local := ap("203.0.113.2:6000"), ap("192.0.2.20:51000")
	j2 := ap("203.0.113.3:7000")
	r := mustRoom(t, hs(s, withLocal(createPkt("b"), hostLocal), host, t0))
	hs(s, withLocal(joinPkt(r.code, "b"), j1Local), j1, t0)
	hs(s, joinPkt(r.code, "b"), j2, t0)

	// Short, wrong key, not a member's place, two joiners: nothing useful.
	if got := s.Handle(reintroPkt(r.handle, 1, 0, r.key, false), j1, t0); len(got) != 0 {
		t.Fatal("answered a short REINTRO")
	}
	if got := s.Handle(reintroPkt(r.handle, 1, 0, r.key+1, true), j1, t0); errOf(got) != ErrNotMember {
		t.Fatalf("wrong key: %v", got)
	}
	if got := s.Handle(v1(reintroPkt(r.handle, 1, 2, r.key, true)), j1, t0); len(got) != 0 {
		t.Fatalf("two joiners in version 1: %v", got)
	}

	// A joiner whose link to the host went quiet, from a new port (its
	// router moved it): moved, and both sides told the other's addresses.
	moved := ap("203.0.113.2:6001")
	t1 := t0.Add(5 * time.Second)
	ask := reintroPkt(r.handle, 1, 0, r.key, true)
	got := s.Handle(ask, moved, t1)
	if len(got) != 2 || got[0].To != moved || got[1].To != host {
		t.Fatalf("REINTRO: %v", got)
	}
	for _, o := range got {
		if o.Data[5] != TIntro || len(o.Data) > len(ask) {
			t.Fatalf("an answer %v", o)
		}
	}
	rd := &reader{b: got[0].Data[6:]}
	if h, p := rd.u16(), rd.u8(); h != r.handle || p != 0 {
		t.Fatalf("to the joiner: %d/%d", h, p)
	}
	if pub, loc := rd.addr(), rd.addr(); pub != host || loc != hostLocal {
		t.Fatalf("to the joiner: the host at %v, %v", pub, loc)
	}
	rd = &reader{b: got[1].Data[6:]}
	if h, p := rd.u16(), rd.u8(); h != r.handle || p != 1 {
		t.Fatalf("to the host: %d/%d", h, p)
	}
	if pub, loc := rd.addr(), rd.addr(); pub != moved || loc != j1Local {
		t.Fatalf("to the host: the joiner at %v, %v", pub, loc)
	}
	// Relayed packets now go to the new port.
	if out := s.Handle(relayPkt(r.handle, 1, "x"), host, t1); len(out) != 1 || out[0].To != moved {
		t.Fatalf("relay after the move: %v", out)
	}
	// Once a second per side and link; the host may ask too.
	if got := s.Handle(ask, moved, t1.Add(500*time.Millisecond)); len(got) != 0 {
		t.Fatal("answered twice within a second")
	}
	if got := s.Handle(reintroPkt(r.handle, 0, 1, r.key, true), host, t1); len(got) != 2 || got[0].To != host ||
		got[1].To != moved {
		t.Fatalf("the host asking: %v", got)
	}
	if got := s.Handle(ask, moved, t1.Add(time.Second)); len(got) != 2 {
		t.Fatal("not answered after a second")
	}
	// Moving onto another member's address is refused.
	if got := s.Handle(reintroPkt(r.handle, 1, 0, r.key, true), j2, t1.Add(3*time.Second)); errOf(got) != ErrBad {
		t.Fatalf("onto another member: %v", got)
	}
	if s.Counts.Reintros != 3 {
		t.Fatalf("reintros %d", s.Counts.Reintros)
	}
}

func TestCookie(t *testing.T) {
	s := NewServer(t0)
	victim, other := ap("203.0.113.50:4000"), ap("203.0.113.51:4000")
	req := createPkt("b")
	// Without a cookie: only the cookie, no larger than the request, and
	// nothing made or counted, however often (a forged source).
	for i := 0; i < 3*CreatesPerMin; i++ {
		out := s.Handle(req, victim, t0)
		if len(out) != 1 || out[0].To != victim || out[0].Data[5] != TCookie || len(out[0].Data) > len(req) {
			t.Fatalf("no cookie: %v", out)
		}
	}
	// (The address's packet rate counts them; a player's own place has its
	// own, TestPacketRate.)
	if l := s.perIP[victim.Addr()]; s.Rooms() != 0 || l != nil && (len(l.creates) != 0 || len(l.joins) != 0) {
		t.Fatalf("state made without a cookie: %d rooms, %+v", s.Rooms(), l)
	}
	c := s.Handle(req, victim, t0)[0].Data[6:14]
	// Another address's cookie, or a changed one, gets a cookie again.
	if out := s.Handle(withCookie(req, c), other, t0); out[0].Data[5] != TCookie {
		t.Fatalf("another address's cookie accepted: %v", out)
	}
	bad := append([]byte(nil), c...)
	bad[0] ^= 1
	if out := s.Handle(withCookie(req, bad), victim, t0); out[0].Data[5] != TCookie {
		t.Fatal("a changed cookie accepted")
	}
	// The right one, this minute or the next, makes the room; two minutes
	// on it is stale.
	if out := s.Handle(withCookie(req, c), victim, t0.Add(2*time.Minute)); out[0].Data[5] != TCookie {
		t.Fatal("a stale cookie accepted")
	}
	mustRoom(t, s.Handle(withCookie(req, c), victim, t0.Add(time.Minute)))
	// A JOIN needs one too.
	jreq := joinPkt("AAAAAA", "b")
	if out := s.Handle(jreq, other, t0); out[0].Data[5] != TCookie {
		t.Fatalf("a JOIN without a cookie: %v", out)
	}
	if e := errOf(hs(s, jreq, other, t0)); e != ErrUnknown {
		t.Fatalf("a JOIN with its cookie: error %d", e)
	}
	// Another server (another secret) doesn't take this one's cookies.
	s2 := NewServer(t0)
	if out := s2.Handle(withCookie(req, c), victim, t0); out[0].Data[5] != TCookie {
		t.Fatal("a cookie from another server accepted")
	}
}
