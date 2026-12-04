package main

import (
	"encoding/binary"
	"net/netip"
	"testing"
	"time"
)

// FuzzHandle feeds the server a run of datagrams from a few addresses, to
// a server that already has a room with a host and a joiner, so the fuzzer
// starts past the cookie and the room lookups. Each datagram is a length
// byte, an address byte and that many bytes. After every one: no panic, no
// answer larger than the datagram that caused it, and the tables agree.
//
//	go test -run '^$' -fuzz FuzzHandle -fuzztime 5m ./...
func FuzzHandle(f *testing.F) {
	s, r := fuzzServer()
	seed := func(from byte, pkts ...[]byte) []byte {
		var b []byte
		for _, p := range pkts {
			if len(p) > 255 {
				p = p[:255]
			}
			b = append(b, byte(len(p)), from)
			b = append(b, p...)
		}
		return b
	}
	host, j1 := fuzzAddrs[0], fuzzAddrs[1]
	f.Add(seed(0, createPkt("b")))
	f.Add(seed(2, withCookie(joinPkt(r.code, "b"), u64(s.cookie(fuzzAddrs[2], t0.Unix()/60)))))
	f.Add(seed(1, relayPkt(r.handle, 0, "hello"), relayPkt(r.handle, 1, "x")))
	f.Add(seed(1, keepalivePkt(r.handle, 1, r.key)))
	f.Add(seed(1, reintroPkt(r.handle, 1, 0, r.key, true)))
	f.Add(seed(0, append(control(TAddrs, append(appendU16(nil, r.handle), 1)), make([]byte, 32)...)))
	f.Add(seed(0, control(TLeave, appendU16(nil, r.handle))))
	f.Add(seed(3, append(control(TStatus, nil), make([]byte, 32)...)))
	f.Add(seed(1, control(TPunchFailed, append(appendU16(nil, r.handle), 1))))
	f.Add(seed(0, settingsPkt(r.handle, r.key, FlagPublic|FlagLocked, 2, 1, 2, [NameLen]byte{1, 2, 3, 4, 5})))
	f.Add(seed(3, listPkt("b", 0, MinList), listPkt("b", 1, 200)))
	f.Add(seed(0, settingsPkt(r.handle, r.key, FlagInGame, 4, 0, 0, [NameLen]byte{}), control(TLeave, appendU16(nil, r.handle))))
	f.Add(seed(1, promotePkt(r.handle, 1, r.key), reintroPkt(r.handle, 1, 2, r.key, true), dropPkt(r, 0, false)))
	_ = host
	_ = j1
	f.Fuzz(func(t *testing.T, data []byte) {
		s, _ := fuzzServer()
		now := t0
		for len(data) >= 2 {
			n, who := int(data[0]), int(data[1])%len(fuzzAddrs)
			data = data[2:]
			if n > len(data) {
				n = len(data)
			}
			pkt := append([]byte(nil), data[:n]...)
			data = data[n:]
			now = now.Add(time.Duration(who) * 700 * time.Millisecond)
			for _, o := range s.Handle(pkt, fuzzAddrs[who], now) {
				if len(o.Data) > len(pkt) {
					t.Fatalf("a %d-byte answer to a %d-byte datagram (type %v)", len(o.Data), len(pkt), pkt[:min(6, len(pkt))])
				}
			}
			s.Sweep(now)
			fuzzCheck(t, s)
		}
	})
}

var fuzzAddrs = []netip.AddrPort{
	netip.MustParseAddrPort("203.0.113.1:5000"),
	netip.MustParseAddrPort("203.0.113.2:6000"),
	netip.MustParseAddrPort("203.0.113.3:7000"),
	netip.MustParseAddrPort("198.51.100.4:8000"),
}

// fuzzServer: deterministic randomness, a room with a host and one joiner.
func fuzzServer() (*Server, roomInfo) {
	s := NewServer(t0)
	var n uint64
	s.Rand = func(b []byte) {
		for i := range b {
			n = n*6364136223846793005 + 1442695040888963407
			b[i] = byte(n >> 56)
		}
	}
	s.Rand(s.secret[:])
	r := roomOf(hs(s, createPkt("b"), fuzzAddrs[0], t0))
	hs(s, joinPkt(r.code, "b"), fuzzAddrs[1], t0)
	return s, r
}

func roomOf(out []Out) roomInfo {
	p := out[0].Data[6:]
	return roomInfo{string(p[:CodeLen]), binary.LittleEndian.Uint64(p[CodeLen:]),
		binary.LittleEndian.Uint16(p[CodeLen+8:])}
}

// fuzzCheck: every room is under its handle and code, has a host or waits
// for one (and then has members), and
// every member is in byAddr at its address; byAddr has nothing else.
func fuzzCheck(t *testing.T, s *Server) {
	members := 0
	for h, rm := range s.rooms {
		if rm.handle != h || s.byCode[rm.code] != rm || (rm.hostM() == nil) == rm.hostless.IsZero() ||
			rm.members() == 0 {
			t.Fatalf("room %d: handle, code or host wrong", h)
		}
		for _, m := range rm.peers {
			if m != nil {
				members++
				if s.byAddr[m.addr] != rm {
					t.Fatalf("room %d: a member not in byAddr", h)
				}
			}
		}
	}
	if members != len(s.byAddr) || len(s.byCode) != len(s.rooms) {
		t.Fatalf("tables disagree: %d members, %d addresses, %d codes, %d rooms", members, len(s.byAddr),
			len(s.byCode), len(s.rooms))
	}
}
