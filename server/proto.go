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
	// The control versions this server speaks: a console sends its own in
	// every control packet. One outside them gets ErrVersion (versionError).
	// Version 2 adds host migration (TPromote, a room's host at any place,
	// TReintro between joiners); a console of version 1 gets exactly what it
	// got before, every answer in its own version.
	Version    = 2 // the newest
	MinVersion = 1 // the oldest
	Magic      = "GDLS"
	RelayTag   = 'R'

	// Control types.
	TCreate    = 1 // build -> TRoom or TError
	TRoom      = 2 // code, key, handle: the host's room
	TJoin      = 3 // code, build -> TPeer or TError
	TPeer      = 4 // handle, peer, key, code: a joiner's place
	TError     = 5 // reason
	TKeepalive = 6 // handle, peer, key[, local address] -> TKeepalive back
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
	// The host took a joiner out of the room (docs/online.md, "Rejoining"):
	// dropped at the timeout, left, or removed. A dropped or departed
	// joiner's place is kept for its address for Config.RejoinFor; a
	// removed one's address may not join the room again.
	TDrop = 15 // from the host: handle, place, key, removed (0 or 1); padded to MinAddrs
	// The room's settings (docs/online.md, "Room settings"): the host says
	// whether the room is listed, closed to newcomers or in a game, how many
	// players it takes, the difficulty and multiplayer mode it plays (shown
	// in the list only: the game agrees them itself), and its name (three
	// numbers the game turns into words). Echoed back as it came, so the host
	// knows it arrived. Padded to MinAddrs.
	TSettings = 16 // from the host: handle, key, flags, max players, difficulty, multiplayer, name (5)
	// The public rooms of one build (docs/online.md, "Finding a game"): the
	// answer, TRooms, is no larger than the request, so a console pads its
	// LIST to the size it wants back (at least MinList).
	TList  = 17 // from anyone: build, the first entry wanted (16 bits), want (WantPing; optional); padded to MinList or more
	TRooms = 18 // total, first, count, then count entries of RoomEntryLen
	// Host migration (version 2, docs/online.md, "Host migration"): a member
	// with the room's key takes the host's place, because the host went
	// quiet or handed over. Echoed as it came; padded to MinAddrs.
	TPromote = 19 // from a member: handle, its place, key
	// The public rooms with each host's round trip to the server (docs/
	// online.md, "Finding a game"): the answer to a TList whose want byte
	// has WantPing, entries of RoomPingLen. A server from before it ignores
	// the byte and answers TRooms, so a console knows which it got.
	TRoomsPing = 20 // as TRooms, each entry then the host's round trip to the server (16 bits, ms; 0 unknown)

	// TError reasons.
	ErrFull      = 1
	ErrUnknown   = 2
	ErrBuild     = 3
	ErrSlowDown  = 4
	ErrBad       = 5
	ErrTooMany   = 6 // this address has its rooms open already
	ErrNotMember = 7
	// The server is at a global limit (every room it allows is open, or the
	// relay is using all its bandwidth): try later, nothing wrong here.
	ErrBusy = 8
	// This address has as many hosts and joiners on the server as it allows.
	ErrTooManyHere = 9
	// The host removed this address from the room: it can't join again.
	ErrKicked = 10
	// The console speaks a control version this server doesn't. The ERROR
	// is in the console's own version (type 5 and its reason byte mean the
	// same in every version, past and future), then the oldest and newest
	// versions the server speaks: above the console's, the game is out of
	// date; below it, the server is.
	ErrVersion = 11
	// The host closed its room to new players (TSettings); a joiner whose
	// place is kept (it left or was dropped lately) may still come back.
	ErrLocked  = 12
	NumReasons = 13

	// TSettings' flags; FlagInGame and FlagLocked are also TRooms' entry flags.
	FlagPublic = 1
	FlagLocked = 2
	FlagInGame = 4
	// The host's game takes newcomers also once it has moved to another host
	// (after 0.9.8). Set in every SETTINGS of a build that does.
	FlagTakesNew = 8
	NameLen      = 5 // a room's name: two words' numbers (16 bits each) and a number

	MinList      = 64
	RoomEntryLen = CodeLen + 1 + 1 + 1 + 1 + 1 + NameLen // code, players, max, flags, difficulty, multiplayer, name
	RoomPingLen  = RoomEntryLen + 2                      // then the host's round trip to the server
	WantPing     = 1                                     // a TList's want byte: answer TRoomsPing
	// A console's round trip to the server, as it says in a TKeepalive
	// (after the local address) or a TSettings (after the name): 16 bits,
	// milliseconds, 0 not known yet. Above MaxRTT it is taken as MaxRTT.
	MaxRTT   = 5000
	ListHead = 2 + 2 + 1 // total, first, count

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

// control: a control packet in the newest version.
func control(typ byte, payload []byte) []byte { return controlIn(Version, typ, payload) }

// controlIn: a control packet in version v (the one its console speaks).
func controlIn(v, typ byte, payload []byte) []byte {
	b := make([]byte, 0, 6+len(payload))
	b = append(b, Magic...)
	b = append(b, v, typ)
	return append(b, payload...)
}

// isControl: the packet starts with the magic and a version this server
// speaks.
func isControl(b []byte) bool {
	return len(b) >= 6 && string(b[:4]) == Magic && b[4] >= MinVersion && b[4] <= Version
}

// otherVersion: a control packet in a version this server doesn't speak.
func otherVersion(b []byte) bool {
	return len(b) >= 6 && string(b[:4]) == Magic && (b[4] < MinVersion || b[4] > Version)
}

// versionError: the answer to otherVersion's packet, in the sender's own
// version: ERROR, ErrVersion, the oldest and newest versions spoken here.
func versionError(theirs byte) []byte {
	return append([]byte(Magic), theirs, TError, ErrVersion, MinVersion, Version)
}

// ReasonNames: the ERROR reasons by number, for the hourly counts.
var ReasonNames = [NumReasons]string{"", "full", "unknown_code", "build", "slow_down", "bad", "too_many_rooms",
	"not_member", "busy", "too_many_here", "removed", "version", "locked"}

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
