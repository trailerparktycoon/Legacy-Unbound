package main

// The server's packets (docs/online.md). Two kinds share the one UDP port:
//
// Control, from the game or to it:
//
//	"GDLS" | version (1) | type | payload
//
// Relayed, a game packet (net_wire.h's protocol 2) behind a 4-byte prefix:
//
//	'R' | room handle (16 bits) | peer | the game's datagram, forwarded unread
//
// From a console the peer byte is where it goes (0 the host, 1-3 a joiner);
// from the server it is where it came from. Numbers are little end first.

import (
	"encoding/binary"
	"errors"
	"net/netip"
)

const (
	Version  = 1
	Magic    = "GDLS"
	RelayTag = 'R'

	// Control types.
	TCreate    = 1 // build -> TRoom or TError
	TRoom      = 2 // code, key, handle: the host's room
	TJoin      = 3 // code, build -> TPeer or TError
	TPeer      = 4 // handle, peer, key, code: a joiner's place
	TError     = 5 // reason
	TKeepalive = 6 // handle, peer, key -> TKeepalive back
	TLeave     = 7 // handle
	TStatus    = 8 // -> TStatus with counts
	// Punch-through (docs/online.md): the server tells each side of a
	// link the other's addresses, as the server sees it (public) and as
	// it sees itself (local, on its own network).
	TJoined      = 9  // to the host: handle, peer, public, local (a joiner came in)
	TAddrs       = 10 // from the host: handle, peer -> TJoined again
	TPunchFailed = 11 // from a console: handle, peer: no direct path, that link stays relayed
	// Reconnect: a console whose link went quiet asks for both sides to
	// be told each other's addresses again, for a fresh punch.
	TReintro = 12 // from a console: handle, its place, the other's place, key; padded to MinAddrs
	TIntro   = 13 // to both sides: handle, the other's place, its public and local addresses
	// A CREATE or JOIN without the right cookie (8 bytes after the local
	// address) gets only this: the cookie for its address. Asked again with
	// it, the request proves it can receive at its source address, so a
	// forged one can make no room and use up nobody's limits.
	TCookie = 14 // cookie (8)

	// TError reasons.
	ErrFull      = 1
	ErrUnknown   = 2
	ErrBuild     = 3
	ErrSlowDown  = 4
	ErrBad       = 5
	ErrTooMany   = 6 // this address has its rooms open already
	ErrNotMember = 7

	CodeLen   = 6
	MaxPeers  = 4
	MaxGame   = 1200 // a game datagram (net_wire.h's NETW_MAX)
	MaxBuild  = 127
	MinCreate = 64 // a CREATE or JOIN is padded to this: no reply is larger than its request
	MinStatus = 32
	MinAddrs  = 32 // a TAddrs or TReintro is padded to this, larger than each answer
	AddrLen   = 6  // an IPv4 address and port: 4 bytes, then the port
)

// The codes' letters: no I, L, O, 0 or 1, which read like each other.
const CodeAlphabet = "ABCDEFGHJKMNPQRSTUVWXYZ23456789"

var errShort = errors.New("short packet")

func control(typ byte, payload []byte) []byte {
	b := make([]byte, 0, 6+len(payload))
	b = append(b, Magic...)
	b = append(b, Version, typ)
	return append(b, payload...)
}

// isControl: the packet starts with the magic and this version.
func isControl(b []byte) bool {
	return len(b) >= 6 && string(b[:4]) == Magic && b[4] == Version
}

func relayPrefix(handle uint16, peer byte) [4]byte {
	var p [4]byte
	p[0] = RelayTag
	binary.LittleEndian.PutUint16(p[1:3], handle)
	p[3] = peer
	return p
}

// A reader over a packet's payload.
type reader struct {
	b   []byte
	bad bool
}

func (r *reader) u8() byte {
	if len(r.b) < 1 {
		r.bad = true
		return 0
	}
	v := r.b[0]
	r.b = r.b[1:]
	return v
}

func (r *reader) u16() uint16 {
	if len(r.b) < 2 {
		r.bad = true
		return 0
	}
	v := binary.LittleEndian.Uint16(r.b)
	r.b = r.b[2:]
	return v
}

func (r *reader) u64() uint64 {
	if len(r.b) < 8 {
		r.bad = true
		return 0
	}
	v := binary.LittleEndian.Uint64(r.b)
	r.b = r.b[8:]
	return v
}

func (r *reader) bytes(n int) []byte {
	if len(r.b) < n {
		r.bad = true
		return nil
	}
	v := r.b[:n]
	r.b = r.b[n:]
	return v
}

// str: a length byte and that many bytes.
func (r *reader) str(max int) string {
	n := int(r.u8())
	if n > max {
		r.bad = true
		return ""
	}
	return string(r.bytes(n))
}

func appendU16(b []byte, v uint16) []byte { return binary.LittleEndian.AppendUint16(b, v) }

// appendAddr: an IPv4 address's 4 bytes and its port; zeros for none (or
// an IPv6 one, which consoles don't use yet).
func appendAddr(b []byte, a netip.AddrPort) []byte {
	if !a.IsValid() || !a.Addr().Unmap().Is4() {
		return append(b, 0, 0, 0, 0, 0, 0)
	}
	ip := a.Addr().Unmap().As4()
	b = append(b, ip[:]...)
	return appendU16(b, a.Port())
}

func (r *reader) addr() netip.AddrPort {
	b := r.bytes(AddrLen)
	if b == nil {
		return netip.AddrPort{}
	}
	port := binary.LittleEndian.Uint16(b[4:])
	ip := netip.AddrFrom4([4]byte{b[0], b[1], b[2], b[3]})
	if ip.IsUnspecified() || port == 0 {
		return netip.AddrPort{}
	}
	return netip.AddrPortFrom(ip, port)
}
func appendU64(b []byte, v uint64) []byte { return binary.LittleEndian.AppendUint64(b, v) }
