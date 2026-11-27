package main

// Rooms and the relay. Everything is in memory; a restart forgets every
// room. The state belongs to one goroutine (Serve's), so there are no
// locks: Handle and Sweep are called from it only.

import (
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/binary"
	"net/netip"
	"time"
)

const (
	KeepaliveEvery = 15 * time.Second // what consoles send; documented for them
	RoomIdle       = 2 * time.Minute  // a room nobody spoke in for this long closes
	MemberIdle     = 2 * time.Minute  // a member silent this long is dropped

	CreatesPerMin = 5
	JoinsPerMin   = 10
	RoomsPerIP    = 3
	IntroEvery    = time.Second // one TReintro per link and side answered this often
)

type member struct {
	addr  netip.AddrPort // as the server sees it (public)
	local netip.AddrPort // as the console sees itself, on its own network
	heard time.Time
	intro [MaxPeers]time.Time // the last TReintro it sent, by the other side's place
}

type room struct {
	code   string
	key    uint64
	handle uint16
	build  string
	host   netip.Addr // for the per-address room count
	peers  [MaxPeers]*member
	heard  time.Time
}

// Out: one datagram to send.
type Out struct {
	To   netip.AddrPort
	Data []byte
}

type limits struct {
	creates, joins []time.Time
}

// Counts for the log and TStatus; never addresses or codes.
type Counts struct {
	RoomsMade, RoomsClosed, Joins, Errors, Relayed, RelayDropped, Bytes, PunchFailed, Reintros, Cookies uint64
}

type Server struct {
	rooms   map[uint16]*room
	byCode  map[string]*room
	byAddr  map[netip.AddrPort]*room // every member's address
	perIP   map[netip.Addr]*limits
	next    uint16
	started time.Time
	secret  [32]byte // for the cookies; made at the start, never sent
	Counts  Counts
	// Rand fills b with random bytes (crypto/rand; tests may replace it).
	Rand func(b []byte)
}

func NewServer(now time.Time) *Server {
	s := &Server{
		rooms:   map[uint16]*room{},
		byCode:  map[string]*room{},
		byAddr:  map[netip.AddrPort]*room{},
		perIP:   map[netip.Addr]*limits{},
		started: now,
		Rand:    func(b []byte) { _, _ = rand.Read(b) },
	}
	s.Rand(s.secret[:])
	return s
}

// cookie: the first 8 bytes of HMAC-SHA256(secret, minute, address, port),
// never 0. A request may bring this minute's or the last one's.
func (s *Server) cookie(from netip.AddrPort, minute int64) uint64 {
	m := hmac.New(sha256.New, s.secret[:])
	var b [8 + 16 + 2]byte
	binary.LittleEndian.PutUint64(b[:8], uint64(minute))
	ip := from.Addr().As16()
	copy(b[8:24], ip[:])
	binary.LittleEndian.PutUint16(b[24:], from.Port())
	m.Write(b[:])
	c := binary.LittleEndian.Uint64(m.Sum(nil))
	if c == 0 {
		c = 1
	}
	return c
}

func (s *Server) cookieOK(from netip.AddrPort, c uint64, now time.Time) bool {
	minute := now.Unix() / 60
	return c != 0 && (hmac.Equal(u64(c), u64(s.cookie(from, minute))) ||
		hmac.Equal(u64(c), u64(s.cookie(from, minute-1))))
}

func u64(v uint64) []byte { return binary.LittleEndian.AppendUint64(nil, v) }

// cookieFor: the answer to a CREATE or JOIN without the right cookie.
func (s *Server) cookieFor(from netip.AddrPort, now time.Time) []Out {
	s.Counts.Cookies++
	return []Out{{from, control(TCookie, u64(s.cookie(from, now.Unix()/60)))}}
}

// NewCode: CodeLen letters from CodeAlphabet, each from a random byte
// below the largest multiple of the alphabet's size (no bias).
func (s *Server) NewCode() string {
	const n = len(CodeAlphabet)
	limit := byte(256 - 256%n)
	out := make([]byte, 0, CodeLen)
	var b [16]byte
	for len(out) < CodeLen {
		s.Rand(b[:])
		for _, c := range b {
			if c < limit && len(out) < CodeLen {
				out = append(out, CodeAlphabet[int(c)%n])
			}
		}
	}
	return string(out)
}

func (s *Server) newKey() uint64 {
	var b [8]byte
	for {
		s.Rand(b[:])
		if k := binary.LittleEndian.Uint64(b[:]); k != 0 {
			return k
		}
	}
}

func (s *Server) Rooms() int { return len(s.rooms) }

func (s *Server) Players() int {
	n := 0
	for _, r := range s.rooms {
		for _, m := range r.peers {
			if m != nil {
				n++
			}
		}
	}
	return n
}

func (s *Server) errorTo(to netip.AddrPort, reason byte) []Out {
	s.Counts.Errors++
	return []Out{{to, control(TError, []byte{reason})}}
}

// prune: the times within the last minute.
func prune(list []time.Time, now time.Time) []time.Time {
	kept := list[:0]
	for _, t := range list {
		if now.Sub(t) < time.Minute {
			kept = append(kept, t)
		}
	}
	return kept
}

// allow: under the per-minute limit for one address; records the event.
func allow(list *[]time.Time, now time.Time, max int) bool {
	*list = prune(*list, now)
	if len(*list) >= max {
		return false
	}
	*list = append(*list, now)
	return true
}

func (s *Server) limitsFor(ip netip.Addr) *limits {
	l := s.perIP[ip]
	if l == nil {
		l = &limits{}
		s.perIP[ip] = l
	}
	return l
}

func (s *Server) close(r *room) {
	for _, m := range r.peers {
		if m != nil {
			delete(s.byAddr, m.addr)
		}
	}
	delete(s.rooms, r.handle)
	delete(s.byCode, r.code)
	s.Counts.RoomsClosed++
}

func (s *Server) peerOf(r *room, a netip.AddrPort) int {
	for i, m := range r.peers {
		if m != nil && m.addr == a {
			return i
		}
	}
	return -1
}

func (s *Server) removeMember(r *room, i int) {
	delete(s.byAddr, r.peers[i].addr)
	r.peers[i] = nil
	if i == 0 {
		s.close(r) // the host is the room
	}
}

// Handle: one datagram from `from` at `now`; what goes out because of it.
func (s *Server) Handle(pkt []byte, from netip.AddrPort, now time.Time) []Out {
	from = netip.AddrPortFrom(from.Addr().Unmap(), from.Port())
	if len(pkt) >= 4 && pkt[0] == RelayTag {
		return s.relay(pkt, from, now)
	}
	if !isControl(pkt) {
		return nil
	}
	typ := pkt[5]
	r := &reader{b: pkt[6:]}
	switch typ {
	case TCreate:
		return s.create(pkt, r, from, now)
	case TJoin:
		return s.join(pkt, r, from, now)
	case TKeepalive:
		return s.keepalive(pkt, r, from, now)
	case TLeave:
		h := r.u16()
		if rm := s.rooms[h]; !r.bad && rm != nil {
			if i := s.peerOf(rm, from); i >= 0 {
				s.removeMember(rm, i)
			}
		}
		return nil
	case TAddrs:
		// The host asks again for a joiner's addresses.
		h, peer := r.u16(), int(r.u8())
		rm := s.rooms[h]
		if len(pkt) < MinAddrs || r.bad || rm == nil || rm.peers[0] == nil || rm.peers[0].addr != from ||
			peer < 1 || peer >= MaxPeers || rm.peers[peer] == nil {
			return nil
		}
		return []Out{{from, joinedPacket(rm, peer)}}
	case TReintro:
		return s.reintro(pkt, r, from, now)
	case TPunchFailed:
		h := r.u16()
		if rm := s.rooms[h]; !r.bad && rm != nil && s.peerOf(rm, from) >= 0 {
			s.Counts.PunchFailed++
		}
		return nil
	case TStatus:
		if len(pkt) < MinStatus {
			return nil
		}
		p := make([]byte, 0, 20)
		p = binary.LittleEndian.AppendUint32(p, uint32(s.Rooms()))
		p = binary.LittleEndian.AppendUint32(p, uint32(s.Players()))
		p = binary.LittleEndian.AppendUint32(p, uint32(now.Sub(s.started)/time.Second))
		p = appendU64(p, s.Counts.Relayed)
		return []Out{{from, control(TStatus, p)}}
	}
	return nil
}

func (s *Server) create(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	// No reply is larger than its request: a forged source gains nothing.
	if len(pkt) < MinCreate {
		return nil
	}
	build := r.str(MaxBuild)
	local := r.addr()
	c := r.u64()
	if r.bad {
		return s.errorTo(from, ErrBad)
	}
	if !s.cookieOK(from, c, now) {
		return s.cookieFor(from, now)
	}
	// Asked again (the ROOM was lost): the same room.
	if rm := s.byAddr[from]; rm != nil && rm.peers[0] != nil && rm.peers[0].addr == from {
		rm.heard, rm.peers[0].heard = now, now
		return []Out{{from, roomPacket(rm)}}
	}
	if rm := s.byAddr[from]; rm != nil {
		return s.errorTo(from, ErrBad) // a joiner elsewhere can't host too
	}
	l := s.limitsFor(from.Addr())
	open := 0
	for _, rm := range s.rooms {
		if rm.host == from.Addr() {
			open++
		}
	}
	if open >= RoomsPerIP {
		return s.errorTo(from, ErrTooMany)
	}
	if !allow(&l.creates, now, CreatesPerMin) {
		return s.errorTo(from, ErrSlowDown)
	}
	rm := &room{key: s.newKey(), build: build, host: from.Addr(), heard: now}
	for {
		rm.code = s.NewCode()
		if s.byCode[rm.code] == nil {
			break
		}
	}
	for {
		s.next++
		if s.next != 0 && s.rooms[s.next] == nil {
			break
		}
	}
	rm.handle = s.next
	rm.peers[0] = &member{addr: from, local: local, heard: now}
	s.rooms[rm.handle] = rm
	s.byCode[rm.code] = rm
	s.byAddr[from] = rm
	s.Counts.RoomsMade++
	return []Out{{from, roomPacket(rm)}}
}

func roomPacket(rm *room) []byte {
	p := append([]byte(rm.code), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
	binary.LittleEndian.PutUint64(p[CodeLen:], rm.key)
	binary.LittleEndian.PutUint16(p[CodeLen+8:], rm.handle)
	return control(TRoom, p)
}

func peerPacket(rm *room, peer int) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, byte(peer))
	p = appendU64(p, rm.key)
	p = append(p, rm.code...)
	// The host's addresses, for the joiner to punch to.
	p = appendAddr(p, rm.peers[0].addr)
	p = appendAddr(p, rm.peers[0].local)
	return control(TPeer, p)
}

// joinedPacket: to the host, a joiner's place and addresses.
func joinedPacket(rm *room, peer int) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, byte(peer))
	p = appendAddr(p, rm.peers[peer].addr)
	p = appendAddr(p, rm.peers[peer].local)
	return control(TJoined, p)
}

// welcome: the joiner's place, and the host told of it (again, when the
// joiner asked again: one of the two may have been lost).
func welcome(rm *room, i int) []Out {
	return []Out{{rm.peers[i].addr, peerPacket(rm, i)}, {rm.peers[0].addr, joinedPacket(rm, i)}}
}

func (s *Server) join(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	if len(pkt) < MinCreate {
		return nil
	}
	code := string(r.bytes(CodeLen))
	build := r.str(MaxBuild)
	local := r.addr()
	c := r.u64()
	if r.bad {
		return s.errorTo(from, ErrBad)
	}
	if !s.cookieOK(from, c, now) {
		return s.cookieFor(from, now)
	}
	rm := s.byCode[code]
	// Asked again (the PEER was lost): the same place.
	if rm != nil {
		if i := s.peerOf(rm, from); i > 0 {
			rm.peers[i].heard = now
			rm.peers[i].local = local
			return welcome(rm, i)
		}
	}
	if !allow(&s.limitsFor(from.Addr()).joins, now, JoinsPerMin) {
		return s.errorTo(from, ErrSlowDown)
	}
	if rm == nil {
		return s.errorTo(from, ErrUnknown)
	}
	if build != rm.build {
		return s.errorTo(from, ErrBuild)
	}
	if s.byAddr[from] != nil {
		return s.errorTo(from, ErrBad) // in another room already
	}
	for i := 1; i < MaxPeers; i++ {
		if rm.peers[i] == nil {
			rm.peers[i] = &member{addr: from, local: local, heard: now}
			s.byAddr[from] = rm
			rm.heard = now
			s.Counts.Joins++
			return welcome(rm, i)
		}
	}
	return s.errorTo(from, ErrFull)
}

// keepalive: handle, peer, key. From a new address with the right key it
// moves the member there (a router's NAT gave it a new port).
func (s *Server) keepalive(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	h, peer, key := r.u16(), int(r.u8()), r.u64()
	if r.bad {
		return nil // too short to answer: an error would be larger than it
	}
	rm := s.rooms[h]
	if rm == nil || peer >= MaxPeers || rm.peers[peer] == nil || key != rm.key {
		return s.errorTo(from, ErrNotMember)
	}
	m := rm.peers[peer]
	if !s.moveMember(rm, m, from) {
		return s.errorTo(from, ErrBad)
	}
	m.heard, rm.heard = now, now
	return []Out{{from, pkt[:len(pkt):len(pkt)]}}
}

// moveMember: a member with the room's key sent from a new address (a
// router's NAT gave it a new port, or it woke on another network). False
// when that address is another room's member.
func (s *Server) moveMember(rm *room, m *member, from netip.AddrPort) bool {
	if m.addr == from {
		return true
	}
	if s.byAddr[from] != nil {
		return false
	}
	delete(s.byAddr, m.addr)
	m.addr = from
	s.byAddr[from] = rm
	return true
}

func introPacket(rm *room, other int) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, byte(other))
	p = appendAddr(p, rm.peers[other].addr)
	p = appendAddr(p, rm.peers[other].local)
	return control(TIntro, p)
}

// reintro: handle, its place, the other's place, key. A link between two
// members went quiet; both are told the other's addresses again (TIntro)
// and punch afresh. With the right key from a new address it moves the
// member there first, as a keepalive does. The request is padded to
// MinAddrs and each answer is smaller; the second goes to a member's own
// address, never to the sender's.
func (s *Server) reintro(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	h, me, other, key := r.u16(), int(r.u8()), int(r.u8()), r.u64()
	if len(pkt) < MinAddrs {
		return nil
	}
	rm := s.rooms[h]
	if r.bad || rm == nil || me >= MaxPeers || other >= MaxPeers || me == other || rm.peers[me] == nil ||
		key != rm.key {
		return s.errorTo(from, ErrNotMember)
	}
	// Only the host and a joiner have a link; two joiners talk through it.
	if (me != 0 && other != 0) || rm.peers[other] == nil {
		return nil
	}
	m := rm.peers[me]
	if !s.moveMember(rm, m, from) {
		return s.errorTo(from, ErrBad)
	}
	m.heard, rm.heard = now, now
	if !m.intro[other].IsZero() && now.Sub(m.intro[other]) < IntroEvery {
		return nil
	}
	m.intro[other] = now
	s.Counts.Reintros++
	return []Out{{m.addr, introPacket(rm, other)}, {rm.peers[other].addr, introPacket(rm, me)}}
}

func (s *Server) relay(pkt []byte, from netip.AddrPort, now time.Time) []Out {
	h := binary.LittleEndian.Uint16(pkt[1:3])
	to := int(pkt[3])
	rm := s.rooms[h]
	if rm == nil || len(pkt)-4 > MaxGame || to >= MaxPeers || s.byAddr[from] != rm {
		s.Counts.RelayDropped++
		return nil
	}
	src := s.peerOf(rm, from)
	dst := rm.peers[to]
	if src < 0 || dst == nil || src == to {
		s.Counts.RelayDropped++
		return nil
	}
	rm.peers[src].heard, rm.heard = now, now
	out := make([]byte, len(pkt))
	copy(out, pkt)
	out[3] = byte(src)
	s.Counts.Relayed++
	s.Counts.Bytes += uint64(len(pkt))
	return []Out{{dst.addr, out}}
}

// Sweep closes silent rooms and drops silent members.
func (s *Server) Sweep(now time.Time) {
	for _, rm := range s.rooms {
		if now.Sub(rm.heard) >= RoomIdle {
			s.close(rm)
			continue
		}
		for i := MaxPeers - 1; i >= 0; i-- {
			if m := rm.peers[i]; m != nil && now.Sub(m.heard) >= MemberIdle {
				s.removeMember(rm, i)
				if i == 0 {
					break
				}
			}
		}
	}
	for ip, l := range s.perIP {
		l.creates = prune(l.creates, now)
		l.joins = prune(l.joins, now)
		if len(l.creates) == 0 && len(l.joins) == 0 {
			delete(s.perIP, ip)
		}
	}
}
