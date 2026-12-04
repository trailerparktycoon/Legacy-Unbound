package main

// Another version's consoles, the month's relay allowance, the links' paths
// and the hourly records (stats.go).

import (
	"bufio"
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestOtherVersion(t *testing.T) {
	s := NewServer(t0)
	from := ap("203.0.113.9:5000")
	for _, v := range []byte{0, Version + 1, 200} {
		pkt := createPkt("b")
		pkt[4] = v
		out := s.Handle(pkt, from, t0)
		if len(out) != 1 || out[0].To != from {
			t.Fatalf("version %d: %v", v, out)
		}
		a := out[0].Data
		// In the console's own version, so it reads it.
		if string(a[:4]) != Magic || a[4] != v || a[5] != TError || a[6] != ErrVersion || a[7] != MinVersion ||
			a[8] != Version || len(a) > len(pkt) {
			t.Fatalf("version %d: answer % x", v, a)
		}
	}
	// Too short to answer without amplifying: nothing.
	if out := s.Handle([]byte{'G', 'D', 'L', 'S', Version + 1, TStatus}, from, t0); len(out) != 0 {
		t.Fatalf("a short packet of another version got %v", out)
	}
	if s.Rooms() != 0 || s.Counts.Refused[ErrVersion] != 3 {
		t.Fatalf("%d rooms, %d version errors", s.Rooms(), s.Counts.Refused[ErrVersion])
	}
	// This version still works.
	mustRoom(t, hs(s, createPkt("b"), from, t0))
}

// A console from before the rejoin changes (no DROP, an 11-byte keepalive,
// LEAVE as it was) still makes rooms, joins, relays and leaves.
func TestOlderConsole(t *testing.T) {
	s := NewServer(t0)
	host, j := ap("203.0.113.1:5000"), ap("203.0.113.2:5000")
	r := mustRoom(t, hs(s, v1(createPkt("b")), host, t0))
	p, _ := peerOfOut(t, hs(s, v1(joinPkt(r.code, "b")), j, t0))
	if out := s.Handle(v1(keepalivePkt(r.handle, byte(p), r.key)), j, t0.Add(10*time.Second)); len(out) != 1 {
		t.Fatalf("keepalive: %v", out)
	}
	if out := s.Handle(relayPkt(r.handle, 0, "game"), j, t0); len(out) != 1 || out[0].To != host {
		t.Fatalf("relay: %v", out)
	}
	s.Handle(v1(leavePkt(r.handle)), j, t0)
	if s.Players() != 1 {
		t.Fatalf("%d players after the joiner left", s.Players())
	}
	if p2, _ := peerOfOut(t, hs(s, v1(joinPkt(r.code, "b")), j, t0)); p2 != p {
		t.Fatalf("back as %d, was %d", p2, p)
	}
}

func TestMonthAllowance(t *testing.T) {
	s := NewServer(t0)
	s.Cfg.RelayBitsPerSec = 0
	host, j := ap("203.0.113.1:5000"), ap("203.0.113.2:5000")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j, t0))
	pkt := relayPkt(r.handle, 0, "0123456789")
	size := uint64(len(pkt) + UDPOverhead)
	s.Cfg.MonthBytes = float64(3 * size)
	for i := 0; i < 5; i++ {
		s.Handle(pkt, j, t0)
	}
	if s.Counts.Relayed != 3 || s.Counts.MonthDropped != 2 || s.MonthBytes != 3*size {
		t.Fatalf("relayed %d, month-dropped %d, %d bytes", s.Counts.Relayed, s.Counts.MonthDropped, s.MonthBytes)
	}
	// New rooms wait meanwhile.
	if e := errOf(hs(s, createPkt("b"), ap("203.0.113.3:5000"), t0)); e != ErrBusy {
		t.Fatalf("a room past the month's allowance: error %d", e)
	}
	// The next month starts from nothing.
	next := time.Date(2026, 12, 1, 0, 0, 1, 0, time.UTC)
	s.Handle(keepalivePkt(r.handle, 0, r.key), host, next)
	s.Handle(keepalivePkt(r.handle, 1, r.key), j, next)
	if out := s.Handle(pkt, j, next); len(out) != 1 || s.Month != "2026-12" || s.MonthBytes != size {
		t.Fatalf("next month: %v, %s %d", out, s.Month, s.MonthBytes)
	}

	// Kept across a restart, within the month.
	path := filepath.Join(t.TempDir(), "state.json")
	if err := s.SaveState(path); err != nil {
		t.Fatal(err)
	}
	s2 := NewServer(next)
	if err := s2.LoadState(path, next.Add(time.Hour)); err != nil || s2.MonthBytes != size {
		t.Fatalf("loaded %d (%v)", s2.MonthBytes, err)
	}
	s3 := NewServer(next)
	if err := s3.LoadState(path, time.Date(2027, 1, 2, 0, 0, 0, 0, time.UTC)); err != nil || s3.MonthBytes != 0 {
		t.Fatalf("another month's state loaded %d (%v)", s3.MonthBytes, err)
	}
}

func TestHourly(t *testing.T) {
	s := NewServer(t0)
	host, j1, j2 := ap("203.0.113.1:5000"), ap("203.0.113.2:5000"), ap("203.0.113.3:5000")
	r := mustRoom(t, hs(s, createPkt("b"), host, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j1, t0))
	peerOfOut(t, hs(s, joinPkt(r.code, "b"), j2, t0))
	errOf(hs(s, joinPkt("ZZZZZZ", "b"), ap("203.0.113.4:5000"), t0))
	errOf(hs(s, joinPkt(r.code, "other"), ap("203.0.113.5:5000"), t0))
	// Joiner 1's link relayed, joiner 2's direct (nothing through here).
	s.Handle(relayPkt(r.handle, 0, "game"), j1, t0)
	s.Handle(relayPkt(r.handle, 1, "game"), host, t0)
	h := s.HourlyLine(t0.Add(30*time.Second), Counts{})
	if h.Rooms != 1 || h.Players != 3 || h.PeakPlayers != 3 || h.LinksDirect != 1 || h.LinksRelayed != 1 ||
		h.RoomsMade != 1 || h.Joins != 2 || h.Refused["unknown_code"] != 1 || h.Refused["build"] != 1 {
		t.Fatalf("hourly %+v", h)
	}
	// A minute later nothing went through: both direct.
	if d, rl := s.Links(t0.Add(2 * time.Minute)); d != 2 || rl != 0 {
		t.Fatalf("links later: %d direct, %d relayed", d, rl)
	}
	// Counted from the last line.
	h2 := s.HourlyLine(t0.Add(time.Hour), s.Counts)
	if h2.Joins != 0 || h2.Refused != nil || h2.RelayedMB != 0 {
		t.Fatalf("second line %+v", h2)
	}
	b, _ := json.Marshal(h)
	if strings.Contains(string(b), r.code) || strings.Contains(string(b), "203.0.113") {
		t.Fatalf("a line has a code or an address: %s", b)
	}

	// The file rotates past its size.
	path := filepath.Join(t.TempDir(), "hourly.log")
	for i := 0; i < 30; i++ {
		if err := AppendHourly(path, 2000, h); err != nil {
			t.Fatal(err)
		}
	}
	fi, err := os.Stat(path)
	if err != nil || fi.Size() >= 2000+int64(len(b))+1 {
		t.Fatalf("the file is %d bytes (%v)", fi.Size(), err)
	}
	if _, err := os.Stat(path + ".1"); err != nil {
		t.Fatalf("no .1: %v", err)
	}
	f, _ := os.Open(path)
	defer f.Close()
	sc := bufio.NewScanner(f)
	for sc.Scan() {
		var back Hourly
		if err := json.Unmarshal(sc.Bytes(), &back); err != nil || back.Players != 3 {
			t.Fatalf("line %q: %v", sc.Text(), err)
		}
	}
}
