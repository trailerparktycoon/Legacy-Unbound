package main

// Fuzz tests for what the server reads besides whole packets: the
// -state-file (LoadState) and the reader over a packet's payload.
//
//	go test -run '^$' -fuzz FuzzLoadState -fuzztime 1m .
//	go test -run '^$' -fuzz FuzzReader -fuzztime 1m .

import (
	"bytes"
	"encoding/binary"
	"math"
	"net/netip"
	"os"
	"path/filepath"
	"testing"
)

// FuzzLoadState: a -state-file of any bytes. One that can't be read as the
// month's count, or is another month's, leaves the server's count alone;
// one that can is saved and loaded again the same, and relaying after it
// only ever counts up, to no more than the month's allowance.
func FuzzLoadState(f *testing.F) {
	for _, s := range []string{"", "{}", `{"month":"2026-11","bytes":123456}`, `{"month":"2026-10","bytes":99}`,
		`{"month":"2026-11","bytes":-1}`, `{"month":"2026-11","bytes":1e3}`, `{"month":"2026-11","bytes":9000000000000}`,
		`{"month":2026,"bytes":"x"}`, `[{"month":"2026-11"}]`, `{"month":"2026-11","bytes":1}{"bytes":2}`,
		`{"MONTH":"2026-11","Bytes":7}`, "\x00\xff", `{"month":"2026-11","bytes":8999999999960}`} {
		f.Add([]byte(s))
	}
	path := filepath.Join(f.TempDir(), "state")
	f.Fuzz(func(t *testing.T, data []byte) {
		if err := os.WriteFile(path, data, 0o600); err != nil {
			t.Skip(err)
		}
		s, r := fuzzServer()
		s.Month, s.MonthBytes = "2026-09", 5
		err := s.LoadState(path, t0)
		if err != nil || s.Month != MonthOf(t0) {
			if s.Month != "2026-09" || s.MonthBytes != 5 {
				t.Fatalf("error %v, and the count is now %s %d", err, s.Month, s.MonthBytes)
			}
			return
		}
		if err := s.SaveState(path); err != nil {
			t.Skip(err)
		}
		again, _ := fuzzServer()
		if err := again.LoadState(path, t0); err != nil || again.Month != s.Month || again.MonthBytes != s.MonthBytes {
			t.Fatalf("saved %s %d, loaded %s %d (%v)", s.Month, s.MonthBytes, again.Month, again.MonthBytes, err)
		}
		had := s.MonthBytes
		if had > math.MaxInt64 {
			return // no server gets there: 9 million TB
		}
		out := s.Handle(relayPkt(r.handle, 0, "hello"), fuzzAddrs[1], t0)
		if n := uint64(4 + 5 + UDPOverhead); len(out) == 1 && (s.MonthBytes != had+n || float64(had+n) > s.Cfg.MonthBytes) ||
			len(out) == 0 && (s.MonthBytes != had || float64(had+n) <= s.Cfg.MonthBytes) {
			t.Fatalf("%d bytes this month, then %d packets relayed and %d bytes", had, len(out), s.MonthBytes)
		}
	})
}

// FuzzReader: any reads of any bytes, against the same bytes read by hand:
// a read past the end says so (bad), takes nothing and gives nothing.
func FuzzReader(f *testing.F) {
	f.Add([]byte{0, 1, 2, 3, 4, 5}, []byte("\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0bGDLSab\x02hi\xcb\x00\x71\x07\x88\x13"))
	f.Add([]byte{4, 4, 4}, []byte("\x00\x01a\xffb"))
	f.Add([]byte{5, 5}, []byte("\x00\x00\x00\x00\x01\x00\x7f\x00\x00\x01\x00\x00"))
	f.Fuzz(func(t *testing.T, ops, data []byte) {
		r := &reader{b: append([]byte(nil), data...)}
		left, bad := data, false
		take := func(n int) []byte {
			if len(left) < n {
				bad = true
				return nil
			}
			b := left[:n]
			left = left[n:]
			return b
		}
		num := func(b []byte) (v uint64) {
			for i := len(b) - 1; i >= 0; i-- {
				v = v<<8 | uint64(b[i])
			}
			return
		}
		for _, op := range ops {
			var got, want uint64
			switch op % 6 {
			case 0:
				got, want = uint64(r.u8()), num(take(1))
			case 1:
				got, want = uint64(r.u16()), num(take(2))
			case 2:
				got, want = r.u64(), num(take(8))
			case 3:
				if g, w := r.bytes(int(op)), take(int(op)); !bytes.Equal(g, w) {
					t.Fatalf("bytes(%d): %x, want %x", op, g, w)
				}
			case 4:
				most, n := int(op)/2, int(num(take(1)))
				w := ""
				if n > most {
					bad = true
				} else {
					w = string(take(n))
				}
				if g := r.str(most); g != w {
					t.Fatalf("str(%d): %q, want %q", most, g, w)
				}
			case 5:
				g, b := r.addr(), take(AddrLen)
				if b == nil || num(b[:4]) == 0 || num(b[4:]) == 0 {
					if g != (netip.AddrPort{}) {
						t.Fatalf("addr of %x: %s", b, g)
					}
				} else if !bytes.Equal(appendAddr(nil, g), b) || g.Port() != binary.LittleEndian.Uint16(b[4:]) {
					t.Fatalf("addr of %x: %s", b, g)
				}
			}
			if got != want {
				t.Fatalf("read %d: %d, want %d", op%6, got, want)
			}
			if r.bad != bad || !bytes.Equal(r.b, left) {
				t.Fatalf("after read %d: bad %v and %d bytes left, want %v and %d", op%6, r.bad, len(r.b), bad, len(left))
			}
		}
	})
}
