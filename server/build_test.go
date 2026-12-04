package main

import (
	"encoding/binary"
	"testing"
	"time"
)

// oldStatusReader is how every reader before build ids took a TStatus
// reply (main.go's ping, and so relay_health.py through it): at least 26
// bytes, the counts at fixed places in the first 20 after the 6-byte
// header, which is the same in control versions 1 and 2.
// The game (net.c) sends TStatus only to open its socket and reads nothing
// of the answer.
func oldStatusReader(b []byte) (rooms, players, up uint32, relayed uint64, ok bool) {
	if !isControl(b) || b[5] != TStatus || len(b) < 6+20 {
		return 0, 0, 0, 0, false
	}
	p := b[6:]
	return binary.LittleEndian.Uint32(p[0:]), binary.LittleEndian.Uint32(p[4:]), binary.LittleEndian.Uint32(p[8:]),
		binary.LittleEndian.Uint64(p[12:]), true
}

func TestStatusCarriesBuild(t *testing.T) {
	was := BuildVersion
	defer func() { BuildVersion = was }()
	BuildVersion = "srv-0123456789ab"
	t0 := time.Unix(1_800_000_000, 0)
	// A version 1 console or -status (the beta's) and a version 2 one: each
	// gets the reply in its own version, the counts where they always were.
	for _, ver := range []byte{1, Version} {
		s := NewServer(t0)
		s.Counts.Relayed = 77
		req := controlIn(ver, TStatus, make([]byte, MinStatus-6))
		out := s.Handle(req, ap("203.0.113.9:1"), t0.Add(90*time.Second))
		if len(out) != 1 {
			t.Fatalf("v%d: %d replies", ver, len(out))
		}
		b := out[0].Data
		if b[4] != ver {
			t.Fatalf("v%d request answered in v%d", ver, b[4])
		}
		if len(b) != 30 || len(b) > len(req) {
			t.Fatalf("v%d: reply %d bytes for a %d-byte request (wanted 30, never larger)", ver, len(b), len(req))
		}
		rooms, players, up, relayed, ok := oldStatusReader(b)
		if !ok || rooms != 0 || players != 0 || up != 90 || relayed != 77 {
			t.Fatalf("v%d: an old reader got ok=%v rooms=%d players=%d up=%d relayed=%d", ver, ok, rooms,
				players, up, relayed)
		}
		if got := binary.LittleEndian.Uint32(b[26:]); got != BuildID(BuildVersion) {
			t.Fatalf("v%d: build id %08x, want %08x", ver, got, BuildID(BuildVersion))
		}
	}
}

func TestBuildIDsDiffer(t *testing.T) {
	if BuildID("srv-aaaaaaaaaaaa") == BuildID("srv-aaaaaaaaaaab") || BuildID("dev") == BuildID("dev-dirty") {
		t.Fatal("build ids alike")
	}
}
