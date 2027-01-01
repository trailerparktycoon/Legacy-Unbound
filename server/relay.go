package main

// Rooms and the relay. Everything is in memory; a restart forgets every
// room. The state belongs to one goroutine (Serve's), so there are no
// locks: Handle and Sweep are called from it only.

import (
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/binary"
	"hash/maphash"
	"net/netip"
	"sort"
	"time"
)

const (
	KeepaliveEvery = 15 * time.Second // what consoles send; documented for them
	RoomIdle       = 2 * time.Minute  // a room nobody spoke in for this long closes
	MemberIdle     = 2 * time.Minute  // a member silent this long is dropped

	CreatesPerMin = 5
	JoinsPerMin   = 10
	ListsPerMin   = 30 // a list every two seconds: the game asks every five while its list shows
	RoomsPerIP    = 3
	IntroEvery    = time.Second // one TReintro per link and side answered this often
	// HostGrace: a version 2 room in a game whose host left or went quiet
	// stays open this long without one, for a member to take its place
	// (TPromote); then it closes as it always did.
	HostGrace = 30 * time.Second
	// PlayedAfter: a member that leaves a room in a game this long after it
	// came in had a place in the game; one the game turned away leaves at
	// once.
	PlayedAfter = 30 * time.Second
	// MoveQuiet: how long a place whose member is there is held for it
	// against the same key from another network (mayMove). Longer than
	// KeepaliveEvery, so a member that is there is never quiet for it.
	MoveQuiet = 20 * time.Second

	// MaxEcho: a KEEPALIVE, SETTINGS or PROMOTE comes back as it came, up
	// to this many bytes; the consoles' own are 32 at most.
	MaxEcho = 64
	// StrangerSlots: the packets of addresses that haven't shown a cookie
	// are counted in this many buckets (strangers).
	StrangerSlots = 1 << 14

	// UDPOverhead: an IPv4 and a UDP header, counted with every relayed
	// packet's bytes against Config.RelayBitsPerSec.
	UDPOverhead = 28
	// BusyFor: after the relay's bandwidth ran out, new rooms and joins are
	// refused (ErrBusy) for this long.
	BusyFor = 10 * time.Second
)

// Config: the limits a public server keeps. DefaultConfig's values unless
// the flags say otherwise (main.go); 0 turns a limit off.
type Config struct {
	MaxRooms        int     // rooms open at once, from everyone; past it CREATE gets ErrBusy
	MembersPerIP    int     // hosts and joiners at once from one address; past it ErrTooManyHere
	PacketsPerSec   float64 // every packet from one address; past it (and the burst) dropped unanswered
	PacketBurst     float64
	RelayBitsPerSec float64 // everything relayed, with its IP and UDP headers; past it dropped
	MaxIPs          int     // entries in the per-address table (addresses that showed a cookie); past it new ones share one
	// RejoinFor: how long a room keeps the place of a joiner its host dropped
	// for that joiner's address (TDrop), so it rejoins as the same player.
	RejoinFor time.Duration
	// MonthBytes: bytes sent (with their IP and UDP headers) in a calendar
	// month (UTC); past it everything relayed is dropped and new rooms and
	// joins are busy until the month ends, so a free VM's monthly traffic
	// allowance is never passed. Kept across restarts with -state-file.
	MonthBytes float64
}

func DefaultConfig() Config {
	return Config{
		MaxRooms:        500,
		MembersPerIP:    8,
		PacketsPerSec:   200,
		PacketBurst:     400,
		RelayBitsPerSec: 50e6,
		MaxIPs:          20000,
		RejoinFor:       5 * time.Minute,
		MonthBytes:      9e12, // Oracle's Always Free VMs have 10 TB out a month
	}
}

// LinkRelayedFor: a link (the host and one joiner) counts as relayed while
// a packet of it went through the server this lately; else direct.
const LinkRelayedFor = time.Minute

// MonthOf: the calendar month (UTC) MonthBytes counts in.
func MonthOf(t time.Time) string { return t.UTC().Format("2006-01") }

// bucket: a token bucket, full at the start.
type bucket struct {
	tokens float64
	last   time.Time
}

func (b *bucket) refill(now time.Time, rate, burst float64) {
	if b.last.IsZero() {
		b.tokens, b.last = burst, now
		return
	}
	if d := now.Sub(b.last); d > 0 {
		b.tokens = min(burst, b.tokens+d.Seconds()*rate)
		b.last = now
	}
}

// take: n tokens if there are that many.
func (b *bucket) take(now time.Time, rate, burst, n float64) bool {
	b.refill(now, rate, burst)
	if b.tokens < n {
		return false
	}
	b.tokens -= n
	return true
}

// full: it would be full by now (an entry that can be forgotten).
func (b *bucket) full(now time.Time, rate, burst float64) bool {
	return b.last.IsZero() || rate <= 0 || b.tokens+now.Sub(b.last).Seconds()*rate >= burst
}

type member struct {
	addr  netip.AddrPort // as the server sees it (public)
	home  netip.Addr     // where it showed its cookie, whatever addr became since
	held  bool           // it came home after a move: moves need MoveQuiet from then on
	local netip.AddrPort // as the console sees itself, on its own network
	heard time.Time
	since time.Time           // when it came in
	was   keptPlace           // whom its place was kept for as it came in
	ver   byte                // the control version it spoke last
	rtt   uint16              // its round trip to the server as it last said (ms; 0 unknown)
	intro [MaxPeers]time.Time // the last TReintro it sent, by the other side's place
	pkts  bucket              // its packets (Config.PacketsPerSec)
	// relayed: a packet from or to it last went through the server then
	// (a joiner's link to the host: relayed or direct, LinkRelayedFor).
	relayed time.Time
}

type room struct {
	code   string
	key    uint64
	handle uint16
	build  string
	host   netip.Addr // for the per-address room count
	peers  [MaxPeers]*member
	// hostAt: the host's place, 0 until a member takes it (TPromote).
	// hostless: when the host of a version 2 room in a game left or went
	// quiet; the room waits HostGrace for a TPromote. Zero while it has one.
	hostAt   int
	hostless time.Time
	heard    time.Time
	// Rejoining (TDrop): a dropped joiner's place, kept for that console
	// until then; and the addresses the host removed, for the room's life.
	kept    [MaxPeers]keptPlace
	removed map[netip.Addr]bool
	// lastAt: who went out of a free place last, until someone comes in or
	// the host has had its say. The place may be kept for another (keep).
	lastAt [MaxPeers]netip.Addr
	// played: the places a player has had in the game under way. A newcomer
	// gets one nobody has had while there is one: older versions of the game
	// take it at no other (docs/netplay.md, "Joining mid-game").
	played [MaxPeers]bool
	// moved: the game under way has gone to another host. takesNew: that
	// host lets newcomers in (FlagTakesNew). 0.9.8's doesn't, and a newcomer
	// there would wait for an answer that never comes, so it gets ErrLocked.
	moved, takesNew bool
	// The host's settings (TSettings). A room is private (code only), open
	// and takes MaxPeers until its host says otherwise.
	public, locked, inGame bool
	maxPlayers             int
	difficulty, mpMode     byte
	name                   [NameLen]byte
}

// hostM: the host's member; nil while the room waits for one (hostless).
func (rm *room) hostM() *member { return rm.peers[rm.hostAt] }

// isHost: from is the host's address.
func (rm *room) isHost(from netip.AddrPort) bool { m := rm.hostM(); return m != nil && m.addr == from }

func (rm *room) members() int {
	n := 0
	for _, m := range rm.peers {
		if m != nil {
			n++
		}
	}
	return n
}

// keptFor: a place is kept for ip (a joiner that left or was dropped lately).
func (rm *room) keptFor(ip netip.Addr, now time.Time) bool {
	for i := 0; i < MaxPeers; i++ {
		if i != rm.hostAt && rm.peers[i] == nil && rm.kept[i].ip == ip && now.Before(rm.kept[i].until) {
			return true
		}
	}
	return false
}

func (rm *room) full() bool { return rm.members() >= rm.maxPlayers }

type keptPlace struct {
	ip    netip.Addr
	local netip.Addr // its address on its own network, as it last said; not valid when it didn't
	until time.Time
}

// of: the place was kept for the console at ip that is at local on its own
// network. Behind one public address can be a house of consoles: two that
// give different addresses there are two consoles. One that gives none
// counts as any of them.
func (k keptPlace) of(ip, local netip.Addr) bool {
	return k.ip == ip && (!k.local.IsValid() || !local.IsValid() || k.local == local)
}

// Out: one datagram to send.
type Out struct {
	To   netip.AddrPort
	Data []byte
}

type limits struct {
	creates, joins []time.Time
	pkts           bucket // every packet from the address
}

// stranger: what addresses that haven't shown a cookie may send.
type stranger struct {
	pkts, lists bucket
}

// Counts for the log and TStatus; never addresses or codes.
type Counts struct {
	RoomsMade, RoomsClosed, Joins, Errors, Relayed, RelayDropped, Bytes, PunchFailed, Reintros, Cookies uint64

	RateDropped      uint64 // packets over an address's packet rate
	BandwidthDropped uint64 // relayed packets over the relay's bandwidth
	Busy             uint64 // CREATEs and JOINs refused with ErrBusy
	TableFull        uint64 // CREATEs and JOINs from a new address while the per-address table was full
	Removed          uint64 // joiners a host removed from its room (TDrop)
	Lists            uint64 // LISTs answered (the public rooms)
	Settings         uint64 // TSettings taken
	Promotes         uint64 // members that took a room's host place (TPromote)
	MonthDropped     uint64 // relayed packets past the month's MonthBytes
	// Refused: the ERRORs sent, by reason (ReasonNames); ErrVersion's are
	// the consoles of another control version.
	Refused [NumReasons]uint64
}

type Server struct {
	Cfg      Config
	rooms    map[uint16]*room
	byCode   map[string]*room
	byAddr   map[netip.AddrPort]*room // every member's address
	perIP    map[netip.Addr]*limits
	overflow limits // shared by new addresses while perIP is full
	// strangers: anyone can write any address on a packet, so one from an
	// address that hasn't shown a cookie makes no entry anywhere: it counts
	// in one of these, picked by a hash nobody else can work out.
	strangers *[StrangerSlots]stranger
	seed      maphash.Seed
	relayBW   bucket // bytes
	busyAt    time.Time
	next      uint16
	started   time.Time
	secret    [32]byte // for the cookies; made at the start, never sent
	Counts    Counts
	// This month's bytes sent, with their headers (Config.MonthBytes).
	Month      string
	MonthBytes uint64
	// The most rooms and players at once since ResetPeaks (the hourly counts).
	PeakRooms, PeakPlayers int
	// Rand fills b with random bytes (crypto/rand; tests may replace it).
	Rand func(b []byte)
	// ver: the control version of the packet being handled; every answer
	// to it is in that version.
	ver byte
}

func NewServer(now time.Time) *Server {
	s := &Server{
		Cfg:     DefaultConfig(),
		rooms:   map[uint16]*room{},
		byCode:  map[string]*room{},
		byAddr:  map[netip.AddrPort]*room{},
		perIP:   map[netip.Addr]*limits{},
		started: now,

		strangers: new([StrangerSlots]stranger),
		seed:      maphash.MakeSeed(),
		Rand:      func(b []byte) { _, _ = rand.Read(b) },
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
	return []Out{{from, controlIn(s.ver, TCookie, u64(s.cookie(from, now.Unix()/60)))}}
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

// Links: the host-joiner links in every room, by whether their packets
// went through the server in the last LinkRelayedFor.
func (s *Server) Links(now time.Time) (direct, relayed int) {
	for _, r := range s.rooms {
		for i, m := range r.peers {
			if m == nil || i == r.hostAt {
				continue
			}
			if !m.relayed.IsZero() && now.Sub(m.relayed) < LinkRelayedFor {
				relayed++
			} else {
				direct++
			}
		}
	}
	return
}

// ResetPeaks starts the peaks over from what is open now.
func (s *Server) ResetPeaks() { s.PeakRooms, s.PeakPlayers = s.Rooms(), s.Players() }

func (s *Server) notePeaks() {
	s.PeakRooms, s.PeakPlayers = max(s.PeakRooms, s.Rooms()), max(s.PeakPlayers, s.Players())
}

func (s *Server) errorTo(to netip.AddrPort, reason byte) []Out {
	s.Counts.Errors++
	if int(reason) < NumReasons {
		s.Counts.Refused[reason]++
	}
	return []Out{{to, controlIn(s.ver, TError, []byte{reason})}}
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

// strangerAt: where ip counts until it has an entry of its own.
func (s *Server) strangerAt(ip netip.Addr) *stranger {
	b := ip.As16()
	return &s.strangers[maphash.Bytes(s.seed, b[:])%StrangerSlots]
}

// limitsFor: the address's entry; only for one that has shown its cookie.
// While the table is full new addresses share one entry, so the table stays
// bounded and those already in it keep their own.
func (s *Server) limitsFor(ip netip.Addr) *limits {
	l := s.perIP[ip]
	if l == nil {
		if s.Cfg.MaxIPs > 0 && len(s.perIP) >= s.Cfg.MaxIPs {
			s.Counts.TableFull++
			return &s.overflow
		}
		l = &limits{pkts: s.strangerAt(ip).pkts}
		s.perIP[ip] = l
	}
	return l
}

// membersFrom: hosts and joiners at ip, or that showed their cookie there,
// in every room.
func (s *Server) membersFrom(ip netip.Addr) int {
	n := 0
	for _, rm := range s.rooms {
		for _, m := range rm.peers {
			if m != nil && (m.addr.Addr() == ip || m.home == ip) {
				n++
			}
		}
	}
	return n
}

// moreFrom: one more member at ip stays within Config.MembersPerIP.
func (s *Server) moreFrom(ip netip.Addr) bool {
	return s.Cfg.MembersPerIP <= 0 || s.membersFrom(ip) < s.Cfg.MembersPerIP
}

// busy: a global limit is reached (the rooms, or the relay's bandwidth
// lately), so no new room or member.
func (s *Server) busy(now time.Time, creating bool) bool {
	if creating && s.Cfg.MaxRooms > 0 && len(s.rooms) >= s.Cfg.MaxRooms {
		return true
	}
	return !s.busyAt.IsZero() && now.Sub(s.busyAt) < BusyFor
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

// removeMember takes the member at place i out of the room. The host is the
// room, so it closes with its host; except a version 2 room in a game,
// which waits HostGrace for a member to take the host's place (TPromote).
// True when the room closed.
func (s *Server) removeMember(r *room, i int, now time.Time) bool {
	m := r.peers[i]
	delete(s.byAddr, m.addr)
	r.peers[i] = nil
	if r.inGame && now.Sub(m.since) >= PlayedAfter {
		r.played[i] = true // not one the game turned away: it leaves at once
	}
	if i != r.hostAt {
		return false
	}
	if m.ver >= 2 && r.inGame && r.members() > 0 {
		r.hostless = now
		return false
	}
	s.close(r)
	return true
}

// keep: place i of the room, whose member m is out, stays kept for it, if
// Config.RejoinFor says so. One the game turned away leaves at once, and
// that says nothing of the player the place was kept for before it: another
// console's place goes back to that one.
func (s *Server) keep(r *room, i int, m *member, now time.Time) {
	if s.Cfg.RejoinFor <= 0 {
		return
	}
	ip, local := m.addr.Addr(), m.local.Addr()
	r.lastAt[i] = ip
	if r.inGame && now.Sub(m.since) < PlayedAfter && now.Before(m.was.until) && !m.was.of(ip, local) {
		r.kept[i] = m.was
		return
	}
	r.kept[i] = keptPlace{ip: ip, local: local, until: now.Add(s.Cfg.RejoinFor)}
}

// rateOK: a packet within Config.PacketsPerSec. A member (a host or
// joiner, by its address and port) has its own bucket; anything else from
// an address shares that address's (one of strangers until it has shown a
// cookie). So a sender forging a player's address slows only what isn't yet
// a member there, and one machine's members are at most MembersPerIP
// buckets.
func (s *Server) rateOK(from netip.AddrPort, now time.Time) bool {
	c := s.Cfg
	if c.PacketsPerSec <= 0 {
		return true
	}
	var b *bucket
	if l := s.perIP[from.Addr()]; l != nil {
		b = &l.pkts
	} else {
		b = &s.strangerAt(from.Addr()).pkts
	}
	if rm := s.byAddr[from]; rm != nil {
		if i := s.peerOf(rm, from); i >= 0 {
			b = &rm.peers[i].pkts
		}
	}
	return b.take(now, c.PacketsPerSec, max(c.PacketBurst, 1), 1)
}

// Handle: one datagram from `from` at `now`; what goes out because of it.
func (s *Server) Handle(pkt []byte, from netip.AddrPort, now time.Time) []Out {
	from = netip.AddrPortFrom(from.Addr().Unmap(), from.Port())
	if !s.rateOK(from, now) {
		s.Counts.RateDropped++
		return nil
	}
	if len(pkt) >= 4 && pkt[0] == RelayTag {
		return s.relay(pkt, from, now)
	}
	s.ver = Version
	if len(pkt) >= 5 {
		s.ver = pkt[4]
	}
	if otherVersion(pkt) {
		// A console older or newer than this server: say so, in its own
		// version, so it can tell its player which one needs updating. Only
		// to a request at least as large as the answer, and never to an
		// ERROR: two servers could go on answering each other.
		ans := versionError(pkt[4])
		if len(pkt) < len(ans) || pkt[5] == TError {
			return nil
		}
		s.Counts.Errors++
		s.Counts.Refused[ErrVersion]++
		return []Out{{from, ans}}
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
				host, m := i == rm.hostAt, rm.peers[i]
				if !s.removeMember(rm, i, now) && !host {
					// Back to its start screen: it may join again as the
					// same player. A LEAVE doesn't mean it chose to go: a
					// console says it too once its player has read
					// "Connection lost", and then the game holds that seat
					// for it, so it must get this place again.
					s.keep(rm, i, m, now)
				}
			}
		}
		return nil
	case TAddrs:
		// The host asks again for a joiner's addresses.
		h, peer := r.u16(), int(r.u8())
		rm := s.rooms[h]
		if len(pkt) < MinAddrs || r.bad || rm == nil || !rm.isHost(from) ||
			peer < 0 || peer >= MaxPeers || peer == rm.hostAt || rm.peers[peer] == nil {
			return nil
		}
		return []Out{{from, joinedPacket(rm, peer)}}
	case TReintro:
		return s.reintro(pkt, r, from, now)
	case TDrop:
		return s.drop(pkt, r, from, now)
	case TSettings:
		return s.settings(pkt, r, from, now)
	case TList:
		return s.list(pkt, r, from, now)
	case TPromote:
		return s.promote(pkt, r, from, now)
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
		p := make([]byte, 0, 24)
		p = binary.LittleEndian.AppendUint32(p, uint32(s.Rooms()))
		p = binary.LittleEndian.AppendUint32(p, uint32(s.Players()))
		p = binary.LittleEndian.AppendUint32(p, uint32(now.Sub(s.started)/time.Second))
		p = appendU64(p, s.Counts.Relayed)
		// The build (build.go), after the counts older readers take: the
		// 6-byte header (the same in every control version), 20 bytes of
		// counts and 4 of build id, 30 in all, still under MinStatus.
		p = binary.LittleEndian.AppendUint32(p, BuildID(BuildVersion))
		return []Out{{from, controlIn(s.ver, TStatus, p)}}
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
	if rm := s.byAddr[from]; rm != nil && rm.isHost(from) {
		rm.heard, rm.hostM().heard, rm.hostM().ver = now, now, s.ver
		return []Out{{from, roomPacket(rm, s.ver)}}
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
	if !s.moreFrom(from.Addr()) {
		return s.errorTo(from, ErrTooManyHere)
	}
	if s.busy(now, true) {
		s.Counts.Busy++
		return s.errorTo(from, ErrBusy)
	}
	if !allow(&l.creates, now, CreatesPerMin) {
		return s.errorTo(from, ErrSlowDown)
	}
	rm := &room{key: s.newKey(), build: build, host: from.Addr(), heard: now, maxPlayers: MaxPeers}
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
	rm.peers[0] = &member{addr: from, home: from.Addr(), local: local, heard: now, ver: s.ver}
	s.rooms[rm.handle] = rm
	s.byCode[rm.code] = rm
	s.byAddr[from] = rm
	s.Counts.RoomsMade++
	return []Out{{from, roomPacket(rm, s.ver)}}
}

func roomPacket(rm *room, v byte) []byte {
	p := append([]byte(rm.code), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
	binary.LittleEndian.PutUint64(p[CodeLen:], rm.key)
	binary.LittleEndian.PutUint16(p[CodeLen+8:], rm.handle)
	return controlIn(v, TRoom, p)
}

// peerPacket: to a joiner, its place and the host's addresses; in version 2
// also the host's place (a host that took over is at any place).
func peerPacket(rm *room, peer int) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, byte(peer))
	p = appendU64(p, rm.key)
	p = append(p, rm.code...)
	// The host's addresses, for the joiner to punch to.
	p = appendAddr(p, rm.hostM().addr)
	p = appendAddr(p, rm.hostM().local)
	v := rm.peers[peer].ver
	if v >= 2 {
		p = append(p, byte(rm.hostAt))
	}
	return controlIn(v, TPeer, p)
}

// joinedPacket: to the host, a joiner's place and addresses.
func joinedPacket(rm *room, peer int) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, byte(peer))
	p = appendAddr(p, rm.peers[peer].addr)
	p = appendAddr(p, rm.peers[peer].local)
	return controlIn(rm.hostM().ver, TJoined, p)
}

// welcome: the joiner's place, and the host told of it (again, when the
// joiner asked again: one of the two may have been lost).
func welcome(rm *room, i int) []Out {
	return []Out{{rm.peers[i].addr, peerPacket(rm, i)}, {rm.hostM().addr, joinedPacket(rm, i)}}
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
	if rm != nil && rm.hostM() != nil {
		if i := s.peerOf(rm, from); i >= 0 && i != rm.hostAt {
			rm.peers[i].heard, rm.peers[i].ver = now, s.ver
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
	if rm.removed[from.Addr()] {
		return s.errorTo(from, ErrKicked)
	}
	if build != rm.build {
		return s.errorTo(from, ErrBuild)
	}
	if s.byAddr[from] != nil {
		return s.errorTo(from, ErrBad) // in another room already
	}
	closed := rm.locked || rm.moved && !rm.takesNew
	if rm.hostM() == nil || closed && !rm.keptFor(from.Addr(), now) {
		return s.errorTo(from, ErrLocked) // waiting for a new host: nobody to welcome it
	}
	open := rm.placeFor(from.Addr(), local.Addr(), closed, now)
	if open < 0 || rm.full() {
		return s.errorTo(from, ErrFull)
	}
	if !s.moreFrom(from.Addr()) {
		return s.errorTo(from, ErrTooManyHere)
	}
	if s.busy(now, false) {
		s.Counts.Busy++
		return s.errorTo(from, ErrBusy)
	}
	rm.peers[open] = &member{addr: from, local: local, heard: now, since: now, was: rm.kept[open], ver: s.ver}
	rm.kept[open], rm.lastAt[open] = keptPlace{}, netip.Addr{}
	s.byAddr[from] = rm
	rm.heard = now
	rm.peers[open].home = from.Addr()
	s.Counts.Joins++
	return welcome(rm, open)
}

// placeFor: the free place a joiner gets, from ip and at local on its own
// network. The first of these there is:
//
//   - the one kept for it (it was dropped from there or left lately);
//   - in a room closed to newcomers (or one that moved to a host that takes
//     none), one kept for another console at its public address: itself,
//     perhaps, with a new address on its network. The game lets nobody but
//     that player in there;
//   - one nobody's kept for and, in a game, nobody has played at: every
//     version of the game gives a newcomer such a place;
//   - one nobody's kept for;
//   - one kept for another console at its public address, as above;
//   - the one whose keeping ends first. A kept place is a preference, so a
//     room never looks full while it has room.
//
// Of several that fit, the lowest, but in a game place 0 last: it is the
// first host's, and once that one is gone the game gives it to nobody.
//
// -1 when the room is full.
func (rm *room) placeFor(ip, local netip.Addr, closed bool, now time.Time) int {
	kept := func(i int) bool { return rm.kept[i].ip.IsValid() && now.Before(rm.kept[i].until) }
	free := func(i int) bool { return i != rm.hostAt && rm.peers[i] == nil }
	for _, fits := range []func(i int) bool{
		func(i int) bool { return kept(i) && rm.kept[i].of(ip, local) },
		func(i int) bool { return closed && kept(i) && rm.kept[i].ip == ip },
		func(i int) bool { return !kept(i) && !rm.played[i] },
		func(i int) bool { return !kept(i) },
		func(i int) bool { return rm.kept[i].ip == ip },
	} {
		for n := 0; n < MaxPeers; n++ {
			i := n
			if rm.inGame {
				i = (n + 1) % MaxPeers
			}
			if free(i) && fits(i) {
				return i
			}
		}
	}
	best := -1
	for i := 0; i < MaxPeers; i++ {
		if free(i) && (best < 0 || rm.kept[i].until.Before(rm.kept[best].until)) {
			best = i
		}
	}
	return best
}

// settings: handle, key, flags, max players, difficulty, multiplayer mode,
// name. Only from the host, with the room's key; echoed as it came (the
// request is padded to MinAddrs, so the answer is never larger than it).
// Lowering the most players never takes anyone out: only newcomers are
// refused.
func (s *Server) settings(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	h, key := r.u16(), r.u64()
	flags, maxp, diff, mp := r.u8(), int(r.u8()), r.u8(), r.u8()
	name := r.bytes(NameLen)
	rtt := r.u16() // in the padding of a console from before it: 0
	rm := s.rooms[h]
	if len(pkt) < MinAddrs || r.bad || rm == nil || key != rm.key || !rm.isHost(from) {
		return nil
	}
	if rtt != 0 {
		rm.hostM().rtt = min(rtt, MaxRTT)
	}
	if maxp < 2 || maxp > MaxPeers {
		maxp = MaxPeers
	}
	if in := flags&FlagInGame != 0; in != rm.inGame {
		// A game starts with the places taken now; the lobby after it
		// starts over.
		rm.moved = false
		for i, m := range rm.peers {
			rm.played[i] = in && m != nil
		}
	}
	rm.public, rm.locked, rm.inGame = flags&FlagPublic != 0, flags&FlagLocked != 0, flags&FlagInGame != 0
	rm.takesNew = flags&FlagTakesNew != 0
	rm.maxPlayers, rm.difficulty, rm.mpMode = maxp, diff, mp
	copy(rm.name[:], name)
	rm.heard, rm.hostM().heard = now, now
	s.Counts.Settings++
	return echo(from, pkt)
}

// list: build, the first entry wanted. The public rooms of that build, as
// many as fit in the request's own size: the open ones first (in their
// lobby, not closed, not full), the fullest of those first, then the rest.
// Never an address; the codes are what a public room is for.
func (s *Server) list(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	if len(pkt) < MinList {
		return nil
	}
	build := r.str(MaxBuild)
	first := int(r.u16())
	if r.bad {
		return s.errorTo(from, ErrBad)
	}
	var want byte // 0 in the padding of a console from before it
	if len(r.b) >= 1 {
		want = r.u8()
	}
	if !s.strangerAt(from.Addr()).lists.take(now, ListsPerMin/time.Minute.Seconds(), ListsPerMin, 1) {
		return s.errorTo(from, ErrSlowDown)
	}
	var rooms []*room
	for _, rm := range s.rooms {
		if rm.public && rm.build == build && rm.hostM() != nil {
			rooms = append(rooms, rm)
		}
	}
	open := func(rm *room) bool { return !rm.inGame && !rm.locked && !rm.full() }
	sort.Slice(rooms, func(i, j int) bool {
		a, b := rooms[i], rooms[j]
		if open(a) != open(b) {
			return open(a)
		}
		if a.members() != b.members() {
			return a.members() > b.members()
		}
		return a.handle < b.handle
	})
	entry, typ := RoomEntryLen, byte(TRooms)
	if want&WantPing != 0 {
		entry, typ = RoomPingLen, TRoomsPing
	}
	fit := (len(pkt) - 6 - ListHead) / entry
	if first > len(rooms) {
		first = len(rooms)
	}
	n := min(len(rooms)-first, fit, 255)
	p := appendU16(nil, uint16(min(len(rooms), 0xFFFF)))
	p = appendU16(p, uint16(first))
	p = append(p, byte(n))
	for _, rm := range rooms[first : first+n] {
		var f byte
		if rm.inGame {
			f |= FlagInGame
		}
		if rm.locked {
			f |= FlagLocked
		}
		p = append(p, rm.code...)
		p = append(p, byte(rm.members()), byte(rm.maxPlayers), f, rm.difficulty, rm.mpMode)
		p = append(p, rm.name[:]...)
		if typ == TRoomsPing {
			p = appendU16(p, rm.hostM().rtt)
		}
	}
	s.Counts.Lists++
	return []Out{{from, controlIn(s.ver, typ, p)}}
}

// PublicRooms: the rooms listed now (the hourly counts).
func (s *Server) PublicRooms() int {
	n := 0
	for _, rm := range s.rooms {
		if rm.public {
			n++
		}
	}
	return n
}

// drop: handle, place, key, removed, gone. The host took the joiner at that
// place out of its game (dropped at its timeout, or it left); its place is
// kept for it for Config.RejoinFor, so joining again by the code makes it
// the same player. Removed (kicked): its address may not join this room
// again. Gone: the game keeps the seat for nobody (its player left on
// purpose, or was its host and another took over), and nor is the place kept
// (a LEAVE doesn't say why; an older host says 0). Only from the host, with
// the room's key; answered with nothing.
func (s *Server) drop(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	h, place, key, removed := r.u16(), int(r.u8()), r.u64(), r.u8()
	gone := r.u8() // in the padding of a host from before it: 0
	rm := s.rooms[h]
	if len(pkt) < MinAddrs || r.bad || rm == nil || key != rm.key || !rm.isHost(from) ||
		place < 0 || place >= MaxPeers || place == rm.hostAt {
		return nil
	}
	rm.heard, rm.hostM().heard = now, now
	m := rm.peers[place]
	if m == nil {
		// Already gone (it left first). The one removed is who was there
		// last: the place may be kept for a player from before it (keep).
		if removed != 0 && rm.lastAt[place].IsValid() {
			s.remove(rm, rm.lastAt[place])
			rm.kept[place], rm.lastAt[place] = keptPlace{}, netip.Addr{}
		}
		if gone != 0 {
			rm.kept[place], rm.lastAt[place], rm.played[place] = keptPlace{}, netip.Addr{}, rm.inGame
		}
		return nil
	}
	ip := m.addr.Addr()
	s.removeMember(rm, place, now)
	if removed != 0 {
		s.remove(rm, ip)
		rm.kept[place] = keptPlace{}
	} else if gone != 0 {
		rm.kept[place], rm.played[place] = keptPlace{}, rm.inGame
	} else {
		s.keep(rm, place, m, now)
	}
	return nil
}

func (s *Server) remove(rm *room, ip netip.Addr) {
	if rm.removed == nil {
		rm.removed = map[netip.Addr]bool{}
	}
	if len(rm.removed) < 64 {
		rm.removed[ip] = true
	}
	s.Counts.Removed++
}

// keepalive: handle, peer, key, and the console's local address (optional:
// a host back in its lobby after a game says where it is now). From a new
// address with the right key it moves the member there (a router's NAT gave
// it a new port, or the host started its game again).
func (s *Server) keepalive(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	h, peer, key := r.u16(), int(r.u8()), r.u64()
	if r.bad {
		return nil // too short to answer: an error would be larger than it
	}
	local := netip.AddrPort{}
	if len(r.b) >= AddrLen {
		local = r.addr()
	}
	var rtt uint16
	if len(r.b) >= 2 {
		rtt = r.u16()
	}
	rm := s.rooms[h]
	if rm == nil || peer >= MaxPeers || rm.peers[peer] == nil || key != rm.key {
		return s.errorTo(from, ErrNotMember)
	}
	m := rm.peers[peer]
	if !s.moveMember(rm, m, from, now) {
		return s.errorTo(from, ErrBad)
	}
	if local.IsValid() {
		m.local = local
	}
	if rtt != 0 {
		m.rtt = min(rtt, MaxRTT)
	}
	m.heard, rm.heard, m.ver = now, now, s.ver
	return echo(from, pkt)
}

// echo: pkt back to its sender, so it knows it arrived.
func echo(from netip.AddrPort, pkt []byte) []Out {
	n := min(len(pkt), MaxEcho)
	return []Out{{from, pkt[:n:n]}}
}

// moveMember: a member with the room's key sent from a new address (a
// router's NAT gave it a new port, or it woke on another network). False
// when that address is a member already, or may not have this place.
func (s *Server) moveMember(rm *room, m *member, from netip.AddrPort, now time.Time) bool {
	if m.addr == from {
		return true
	}
	if s.byAddr[from] != nil {
		return false
	}
	if ip := from.Addr(); ip != m.addr.Addr() {
		if !s.mayMove(rm, m, ip, now) || ip != m.home && !s.moreFrom(ip) {
			return false
		}
		m.held = m.held || ip == m.home
	}
	delete(s.byAddr, m.addr)
	m.addr = from
	s.byAddr[from] = rm
	return true
}

// mayMove: member m may go on from ip, on another network than its own. The
// key is the same for the whole room, so a move says that somebody with the
// key is there, not that it is this member. An address the host removed gets
// no place. Otherwise the member may go at once, and back to where it showed
// its cookie always; but while it is heard from (MoveQuiet) its place stays
// where it is once it has come back like that (the move wasn't its own), and
// so does a host's in its lobby, where the room is the host's.
func (s *Server) mayMove(rm *room, m *member, ip netip.Addr, now time.Time) bool {
	switch {
	case rm.removed[ip]:
		return false
	case ip == m.home, now.Sub(m.heard) >= MoveQuiet:
		return true
	}
	return !m.held && (rm.inGame || m != rm.hostM())
}

// introPacket: to the member at place to, the addresses of the one at other.
func introPacket(rm *room, to, other int) []byte {
	p := appendU16(nil, rm.handle)
	p = append(p, byte(other))
	p = appendAddr(p, rm.peers[other].addr)
	p = appendAddr(p, rm.peers[other].local)
	return controlIn(rm.peers[to].ver, TIntro, p)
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
	// In version 1 only the host and a joiner have a link (two joiners talk
	// through it); in version 2 two joiners have their own too (the mesh),
	// when both speak it.
	mesh := s.ver >= 2 && rm.peers[other] != nil && rm.peers[other].ver >= 2
	if (me != rm.hostAt && other != rm.hostAt && !mesh) || rm.peers[other] == nil {
		return nil
	}
	m := rm.peers[me]
	if !s.moveMember(rm, m, from, now) {
		return s.errorTo(from, ErrBad)
	}
	m.heard, rm.heard, m.ver = now, now, s.ver
	if !m.intro[other].IsZero() && now.Sub(m.intro[other]) < IntroEvery {
		return nil
	}
	m.intro[other] = now
	s.Counts.Reintros++
	return []Out{{m.addr, introPacket(rm, me, other)}, {rm.peers[other].addr, introPacket(rm, other, me)}}
}

// promote: handle, its place, key (version 2). The member at that place
// takes the host's place: the host left or went quiet in a game, or handed
// over. The old host, if the server still has it, goes as a dropped joiner
// does, its place kept for it; from then on the room's host
// duties (DROP, SETTINGS, ADDRS, JOINED, PEER's host addresses) are the new
// host's. The game agrees who takes over (docs/netplay.md); the server
// takes the last claim it hears, from any member with the key, as the key
// already lets any member do everything else a member can. In its lobby a
// room is its host's, and closes with it: no claim is taken there. Echoed
// as it came, so the console knows it arrived; padded to MinAddrs.
func (s *Server) promote(pkt []byte, r *reader, from netip.AddrPort, now time.Time) []Out {
	h, me, key := r.u16(), int(r.u8()), r.u64()
	if len(pkt) < MinAddrs {
		return nil
	}
	rm := s.rooms[h]
	if s.ver < 2 || r.bad || rm == nil || me >= MaxPeers || rm.peers[me] == nil || key != rm.key {
		return s.errorTo(from, ErrNotMember)
	}
	m := rm.peers[me]
	if me != rm.hostAt && !rm.inGame || !s.moveMember(rm, m, from, now) {
		return s.errorTo(from, ErrBad)
	}
	m.heard, rm.heard, m.ver = now, now, s.ver
	if me != rm.hostAt {
		if old := rm.hostM(); old != nil {
			delete(s.byAddr, old.addr)
			rm.peers[rm.hostAt] = nil
			s.keep(rm, rm.hostAt, old, now)
		}
		rm.hostAt, rm.host, rm.hostless = me, m.home, time.Time{}
		rm.kept[me] = keptPlace{}
		rm.moved = rm.inGame
		s.Counts.Promotes++
	}
	return echo(from, pkt)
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
	size := uint64(len(pkt) + UDPOverhead)
	if m := MonthOf(now); m != s.Month {
		s.Month, s.MonthBytes = m, 0
	}
	if s.Cfg.MonthBytes > 0 && float64(s.MonthBytes+size) > s.Cfg.MonthBytes {
		s.Counts.MonthDropped++
		s.busyAt = now
		return nil
	}
	if bw := s.Cfg.RelayBitsPerSec / 8; bw > 0 && !s.relayBW.take(now, bw, max(bw, 2*(MaxGame+4+UDPOverhead)),
		float64(size)) {
		s.Counts.BandwidthDropped++
		s.busyAt = now
		return nil
	}
	s.MonthBytes += size
	if src > 0 {
		rm.peers[src].relayed = now
	}
	if to > 0 {
		dst.relayed = now
	}
	out := make([]byte, len(pkt))
	copy(out, pkt)
	out[3] = byte(src)
	s.Counts.Relayed++
	s.Counts.Bytes += uint64(len(pkt))
	return []Out{{dst.addr, out}}
}

// countSent: an answer sent goes into the month's bytes (relay has counted
// its own already).
func (s *Server) countSent(o Out) {
	if len(o.Data) > 0 && o.Data[0] != RelayTag {
		s.MonthBytes += uint64(len(o.Data) + UDPOverhead)
	}
}

// Sweep closes silent rooms and drops silent members.
func (s *Server) Sweep(now time.Time) {
	s.notePeaks()
	if m := MonthOf(now); m != s.Month {
		s.Month, s.MonthBytes = m, 0
	}
	for _, rm := range s.rooms {
		if now.Sub(rm.heard) >= RoomIdle || (!rm.hostless.IsZero() && now.Sub(rm.hostless) >= HostGrace) {
			s.close(rm)
			continue
		}
		for i := MaxPeers - 1; i >= 0; i-- {
			if m := rm.peers[i]; m != nil && now.Sub(m.heard) >= MemberIdle {
				host := i == rm.hostAt
				if s.removeMember(rm, i, now) {
					break
				}
				if !host {
					// Its host's DROP was lost (a host says it once): kept
					// as if it had come.
					s.keep(rm, i, m, m.heard)
				}
			}
		}
		if rm.members() == 0 && s.rooms[rm.handle] == rm {
			s.close(rm) // a hostless room whose last member went too
		}
	}
	c := s.Cfg
	for ip, l := range s.perIP {
		l.creates = prune(l.creates, now)
		l.joins = prune(l.joins, now)
		if len(l.creates) == 0 && len(l.joins) == 0 && l.pkts.full(now, c.PacketsPerSec, max(c.PacketBurst, 1)) {
			delete(s.perIP, ip)
		}
	}
	s.overflow.creates = prune(s.overflow.creates, now)
	s.overflow.joins = prune(s.overflow.joins, now)
}
