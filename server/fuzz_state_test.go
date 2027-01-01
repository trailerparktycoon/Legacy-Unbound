package main

// FuzzRelayState reads its input as a run of steps from a few addresses over
// a moving clock: every control message, relayed packets, raw bytes, Sweep
// and time passing, in both control versions. The steps use what the server
// has told anyone so far (cookies, codes, handles, keys, places), so most
// packets are right or nearly so and the run gets to full rooms, rejoins,
// removals, host migrations and hostless rooms. A model beside the server
// keeps what each packet may change; after every step the server's tables,
// its answers and its limits are checked against it (send, sweep, diff), and
// that it did what a member or a host may count on (must).
//
//	go test -run '^$' -fuzz FuzzRelayState -fuzztime 10m -fuzzminimizetime 100x -parallel 2 .
//
// (Without the short -fuzzminimizetime most of the time goes to making new
// inputs smaller.) A failure prints the run as readable steps.
// TestRelayStateRandom does the same checks over random runs from a fixed
// seed, for CI.

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"math/rand"
	"net/netip"
	"runtime/debug"
	"strings"
	"testing"
	"time"
)

const fsMaxSteps = 600 // the most steps of one input

// The addresses: fsPorts ports at each. One is IPv6 (the packets carry
// zeros for it), and any IPv4 one may come as its IPv6-mapped form, as a
// dual-stack socket gives it.
var fsIPs = [...]netip.Addr{
	netip.MustParseAddr("203.0.113.1"), netip.MustParseAddr("203.0.113.2"), netip.MustParseAddr("203.0.113.3"),
	netip.MustParseAddr("198.51.100.4"), netip.MustParseAddr("198.51.100.5"), netip.MustParseAddr("192.0.2.6"),
	netip.MustParseAddr("2001:db8::7"),
}

const (
	fsPorts = 4
	fsAddrs = len(fsIPs) * fsPorts
)

func fsAddr(i int) netip.AddrPort {
	i %= fsAddrs
	return netip.AddrPortFrom(fsIPs[i/fsPorts], uint16(5000+i%fsPorts))
}

// fsStart is just before a month's end, so runs cross it (the month's bytes)
// and a minute's (the cookies).
var fsStart = time.Date(2026, 11, 30, 23, 58, 30, 0, time.UTC)

// fsRoom: a room as the model has it after the last step.
type fsRoom struct {
	handle uint16
	key    uint64
	owner  netip.Addr // the home of who made it, or last took it over
	peers  [MaxPeers]netip.AddrPort
	home   [MaxPeers]netip.Addr // where that member showed its cookie
	held   [MaxPeers]bool       // it came back there from another address
	last   [MaxPeers]time.Time  // the last packet of any kind from that address
	alive  [MaxPeers]time.Time  // the last one that must have kept it in (an echoed KEEPALIVE, a relayed packet)
	hostAt int
	heard  time.Time    // the last packet from any member
	noHost time.Time    // since when it has no host
	been   []netip.Addr // whoever was in it
	out    []netip.Addr // whoever its host removed
	inGame bool
	moved  bool // the game under way has gone to another host
}

// fsKnown: a room as someone was told of it; it may be closed by now.
type fsKnown struct {
	code, build string
	key         uint64
	handle      uint16
}

type fsCookie struct {
	c      uint64
	minute int64
}

type fsim struct {
	s     *Server
	now   time.Time
	start time.Time
	in    []byte
	rooms []*fsRoom
	known []fsKnown // the newest last
	// What each address was sent: its last cookies, and when it made a room
	// or came into one.
	cookies [fsAddrs][3]fsCookie
	proven  [len(fsIPs)]bool // it asked with a cookie it was given
	creates [len(fsIPs)][]time.Time
	joins   [len(fsIPs)][]time.Time
	asked   [len(fsIPs)][2][]time.Time // its CREATEs and JOINs of any kind, in the last minute
	shared  [len(fsIPs)]time.Time      // its last packet counted while the per-address table was full
	busy    time.Time                  // the last packet dropped for the relay's bandwidth or month
	relayed float64                    // bytes relayed, with their headers
	trace   *[]string
}

// fsFailure: what a check found; fsRun turns it into its result.
type fsFailure string

func (f *fsim) fail(format string, a ...any) { panic(fsFailure(fmt.Sprintf(format, a...))) }

func (f *fsim) say(format string, a ...any) {
	if f.trace != nil {
		*f.trace = append(*f.trace, fmt.Sprintf("%8.3fs  ", f.now.Sub(f.start).Seconds())+fmt.Sprintf(format, a...))
	}
}

func (f *fsim) byte() byte {
	if len(f.in) == 0 {
		return 0
	}
	b := f.in[0]
	f.in = f.in[1:]
	return b
}

// fsRun runs one input; what it found, or "". With trace it lists the steps.
func fsRun(data []byte, trace *[]string) (failure string) {
	f := &fsim{s: NewServer(fsStart), now: fsStart, start: fsStart, in: data, trace: trace}
	defer func() {
		if r := recover(); r != nil {
			if e, ok := r.(fsFailure); ok {
				failure = string(e)
			} else {
				failure = fmt.Sprintf("panic: %v\n%s", r, debug.Stack())
			}
		}
	}()
	n := uint64(1)
	f.s.Rand = func(b []byte) {
		for i := range b {
			n = n*6364136223846793005 + 1442695040888963407
			b[i] = byte(n >> 56)
		}
	}
	f.s.Rand(f.s.secret[:])
	f.config(f.byte())
	for i := 0; i < fsMaxSteps && len(f.in) >= 4; i++ {
		f.step()
	}
	f.sweep()
	return
}

// config: the first byte picks the limits: a public server's, or small ones
// a short run can reach.
func (f *fsim) config(b byte) {
	c := &f.s.Cfg
	if b&1 != 0 {
		c.MaxRooms, c.MembersPerIP, c.MaxIPs = 3, 2, 4
		f.say("limits: 3 rooms, 2 members an address, 4 addresses")
	}
	if b&2 != 0 {
		c.PacketsPerSec, c.PacketBurst, c.RelayBitsPerSec, c.MonthBytes = 10, 20, 8*4000, 10000
		f.say("limits: 10 packets a second (burst 20), 4,000 bytes a second relayed, 10,000 a month")
	}
	if b&4 != 0 {
		c.RejoinFor = 0
		f.say("limits: no places kept")
	}
}

// A step is four bytes: the kind (low 4 bits), control version 1 (0x10) and
// time passing first (the top 3 bits); the sender; the room, its places and
// the key; what the kind makes of the last. A changed packet and raw bytes
// take more from the input after them.
const (
	fsCreate = iota
	fsJoin
	fsKeepalive
	fsLeave
	fsAddrsAgain
	fsReintro
	fsDrop
	fsSettings
	fsList
	fsPromote
	fsPunchOrStatus
	fsRelay
	fsRaw
	fsWait
	fsRepeat
	fsSweep

	fsV1     = 0x10
	fsMember = 0x80 // the sender is the member at place sender&3 of the step's room
	fsOther  = 0x40 // with fsMember: the packet names the step's place, not the sender's own; without: the mapped form of its address
)

var (
	fsSoon  = [8]time.Duration{0, 0, 0, time.Millisecond, 34 * time.Millisecond, 500 * time.Millisecond, 2 * time.Second, 6 * time.Second}
	fsWaits = [16]time.Duration{100 * time.Millisecond, time.Second, 5 * time.Second, 10 * time.Second, 15 * time.Second,
		HostGrace - time.Second, HostGrace, PlayedAfter + time.Second, time.Minute - time.Second, time.Minute,
		time.Minute + time.Second, MemberIdle - time.Second, MemberIdle, RoomIdle + time.Second, 5 * time.Minute, 11 * time.Minute}
	fsSizes  = [8]int{0, 1, 40, 140, 1000, MaxGame - 4, MaxGame, MaxGame + 1}
	fsBuilds = [2]string{"b1", "another-build"}
)

func (f *fsim) step() {
	op, who, a, b := f.byte(), f.byte(), f.byte(), f.byte()
	kind := op & 15
	if d := fsSoon[op>>5]; d > 0 {
		f.pass(d)
	}
	v := byte(2)
	if op&fsV1 != 0 {
		v = 1
	}
	k := f.pick(int(a & 3))
	place, other := (a>>2)&3, (a>>4)&3
	key := k.key
	if a>>6 == 3 {
		key ^= 1 << (b & 63) // a wrong one
	}
	// The sender.
	from, me := fsAddr(int(who&0x3f)), place
	if mr := f.open(k.handle); who&fsMember != 0 && mr != nil && mr.key == k.key && mr.peers[who&3].IsValid() {
		from = mr.peers[who&3]
		if who&fsOther == 0 {
			me = who & 3
		}
	} else if who&fsOther != 0 && who&fsMember == 0 && from.Addr().Is4() {
		from = netip.AddrPortFrom(netip.AddrFrom16(from.Addr().As16()), from.Port())
	}
	local := []byte{192, 0, 2, byte(from.Port()), byte(from.Port()), byte(from.Port() >> 8)}
	head := func(typ byte) []byte { return append([]byte(Magic), v, typ) }
	room := func(typ byte) []byte { return binary.LittleEndian.AppendUint16(head(typ), k.handle) }
	key64 := func(p []byte) []byte { return binary.LittleEndian.AppendUint64(p, key) }
	pad := func(p []byte, n int) []byte {
		for len(p) < n {
			p = append(p, 0)
		}
		return p
	}
	var pkt []byte
	switch kind {
	case fsCreate, fsJoin:
		build, typ := fsBuilds[b>>2&1], byte(TCreate)
		if kind == fsJoin {
			typ = TJoin
			if build = k.build; b&4 != 0 {
				build = "not-its-build"
			}
		}
		pkt = head(typ)
		if kind == fsJoin {
			code := []byte(k.code)
			if b&8 != 0 {
				code[0] = CodeAlphabet[(strings.IndexByte(CodeAlphabet, code[0])+1)%len(CodeAlphabet)]
			}
			pkt = append(pkt, code...)
		}
		pkt = append(pkt, byte(len(build)))
		pkt = append(pkt, build...)
		if b&16 != 0 {
			local = make([]byte, AddrLen)
		}
		pkt = append(pkt, local...)
		at := len(pkt)
		pkt = pad(binary.LittleEndian.AppendUint64(pkt, 0), MinCreate)
		mine := f.cookies[f.index(from)]
		switch b & 3 {
		case 0, 1: // as a console does it: the cookie first when it has none that holds
			if mine[0].c == 0 || mine[0].minute < f.now.Unix()/60-1 {
				f.send(append([]byte(nil), pkt...), from)
				mine = f.cookies[f.index(from)]
			}
			binary.LittleEndian.PutUint64(pkt[at:], mine[0].c)
		case 2: // another address's
			binary.LittleEndian.PutUint64(pkt[at:], f.cookies[(f.index(from)+1+int(a>>2))%fsAddrs][0].c)
		case 3: // the oldest it has, or none
			old := mine[0].c
			for _, c := range mine {
				if c.c != 0 {
					old = c.c
				}
			}
			binary.LittleEndian.PutUint64(pkt[at:], old)
		}
	case fsKeepalive:
		pkt = key64(append(room(TKeepalive), me))
		if b&1 != 0 {
			pkt = append(pkt, local...)
			if b&2 != 0 {
				pkt = append(pkt, b, a)
			}
		}
		if b&4 != 0 {
			pkt = pad(pkt, 1000)
		}
	case fsLeave:
		pkt = room(TLeave)
	case fsAddrsAgain:
		pkt = pad(append(room(TAddrs), other), MinAddrs)
	case fsReintro:
		pkt = pad(key64(append(room(TReintro), me, other)), MinAddrs)
	case fsDrop:
		pkt = pad(append(key64(append(room(TDrop), other)), b&1), MinAddrs)
	case fsSettings:
		pkt = pad(append(key64(room(TSettings)), b&7|b>>2&FlagTakesNew, 2+(b>>3&3), b>>2, b>>3, 1, 0, 2, 0, b, b, 0), MinAddrs)
	case fsList:
		build := fsBuilds[b>>4&1]
		pkt = append(head(TList), byte(len(build)))
		pkt = append(append(pkt, build...), b>>3&1, 0, b>>2&1)
		pkt = pad(pkt, [4]int{MinList, 100, 731, 2048}[b&3])
	case fsPromote:
		pkt = pad(key64(append(room(TPromote), me)), MinAddrs)
	case fsPunchOrStatus:
		if b&1 != 0 {
			pkt = append(room(TPunchFailed), other)
		} else {
			pkt = pad(head(TStatus), MinStatus)
		}
	case fsRelay, fsRepeat:
		pkt = append([]byte{RelayTag, byte(k.handle), byte(k.handle >> 8), other}, make([]byte, fsSizes[b&7])...)
		for i := range pkt[4:] {
			pkt[4+i] = byte(i) ^ b
		}
	case fsRaw:
		n := min(int(a), len(f.in))
		if b&1 != 0 {
			pkt = head(b >> 1)
		}
		pkt = append(pkt, f.in[:n]...)
		f.in = f.in[n:]
	case fsWait:
		f.pass(fsWaits[a&15])
		if b&1 != 0 {
			f.sweep()
		}
		return
	case fsSweep:
		f.sweep()
		return
	}
	// Slightly wrong: cut short, one byte changed, or longer.
	if kind != fsRaw && kind != fsRepeat {
		switch b >> 5 {
		case 5:
			pkt = pkt[:int(f.byte())%(len(pkt)+1)]
		case 6:
			i := int(f.byte()) % len(pkt)
			pkt[i] ^= f.byte() | 1
		case 7:
			pkt = pad(pkt, len(pkt)+int(f.byte()))
		}
	}
	if kind == fsRepeat {
		for i := 0; i < 1+int(a>>4)*4; i++ {
			f.send(append([]byte(nil), pkt...), from)
		}
		return
	}
	f.send(pkt, from)
}

func (f *fsim) pass(d time.Duration) { f.now = f.now.Add(d) }

// pick: the i-th newest room anyone was told of.
func (f *fsim) pick(i int) fsKnown {
	if len(f.known) == 0 {
		return fsKnown{code: "AAAAAA", build: fsBuilds[0], key: 1, handle: 1}
	}
	return f.known[len(f.known)-1-i%len(f.known)]
}

func (f *fsim) open(h uint16) *fsRoom {
	for _, mr := range f.rooms {
		if mr.handle == h {
			return mr
		}
	}
	return nil
}

func fsIP(ip netip.Addr) int {
	for i, a := range fsIPs {
		if a == ip {
			return i
		}
	}
	return -1
}

func (f *fsim) index(a netip.AddrPort) int {
	return fsIP(a.Addr().Unmap())*fsPorts + int(a.Port()-5000)
}

// send: one packet, then every check.
func (f *fsim) send(pkt []byte, from netip.AddrPort) {
	src := netip.AddrPortFrom(from.Addr().Unmap(), from.Port())
	var was *fsRoom
	at := -1
	for _, mr := range f.rooms {
		for i, p := range mr.peers {
			if p == src {
				was, at = mr, i
				mr.heard, mr.last[i] = f.now, f.now
			}
		}
	}
	// A DROP may name a place whose member has gone: whose it was.
	var left netip.Addr
	d := fsDecode(pkt)
	if d.typ == TCreate || d.typ == TJoin {
		l := &f.asked[fsIP(src.Addr())][0]
		if d.typ == TJoin {
			l = &f.asked[fsIP(src.Addr())][1]
		}
		*l = append(prune(*l, f.now), f.now)
		f.proven[fsIP(src.Addr())] = f.proven[fsIP(src.Addr())] || f.gave(src, d.cookie)
	}
	if d.typ == TDrop && int(d.place) < MaxPeers {
		if rm := f.s.rooms[d.handle]; rm != nil && rm.peers[d.place] == nil {
			left = rm.kept[d.place].ip
		}
	}
	host, noHost := was != nil && at == was.hostAt, was != nil && !was.noHost.IsZero()
	before := f.s.Counts
	outs := f.s.Handle(pkt, from, f.now)
	if f.trace != nil {
		text := "nothing"
		for i, o := range outs {
			if i == 0 {
				text = ""
			} else {
				text += ", "
			}
			text += fmt.Sprintf("%s to %s", f.text(o.Data), o.To)
		}
		f.say("%s sends %s: %s", from, f.text(pkt), text)
	}
	if f.s.Counts.TableFull != before.TableFull {
		f.shared[fsIP(src.Addr())] = f.now
	}
	f.answers(pkt, src, was, at, outs)
	f.learn(src, outs)
	f.diff(pkt, false, src, left, f.s.Counts.Removed != before.Removed)
	f.must(pkt, src, was, at, host, noHost, outs, before)
}

// must: what a console may count on, unless it is over its packet rate: a
// member's own KEEPALIVE and the host's SETTINGS come back as they were, a
// relayed packet goes out (within the relay's limits), LEAVE and DROP take
// their member out, a member of a room without a host can take its place,
// and an ERROR says something true.
func (f *fsim) must(pkt []byte, src netip.AddrPort, was *fsRoom, at int, host, noHost bool, outs []Out, before Counts) {
	s, c := f.s, f.s.Counts
	if c.BandwidthDropped != before.BandwidthDropped || c.MonthDropped != before.MonthDropped {
		f.busy = f.now
		return
	}
	if c.RateDropped != before.RateDropped {
		return
	}
	if len(pkt) >= 4 && pkt[0] == RelayTag {
		to := int(pkt[3])
		if was != nil && was.handle == binary.LittleEndian.Uint16(pkt[1:]) && to < MaxPeers && to != at && was.peers[to].IsValid() &&
			len(pkt)-4 <= MaxGame && len(outs) == 0 {
			f.fail("a packet from %s to place %d wasn't relayed", src, to)
		}
		return
	}
	d := fsDecode(pkt)
	if d.typ == 0 {
		return
	}
	if was != nil && was.handle == d.handle {
		key, own := d.key == was.key, int(d.place) == at
		echoed := len(outs) == 1 && outs[0].To == src && bytes.Equal(outs[0].Data, pkt[:min(len(pkt), MaxEcho)])
		rm := s.rooms[d.handle]
		switch {
		case d.typ == TKeepalive && key && own && len(pkt) >= 6+2+1+8 && !echoed:
			f.fail("room %d: the KEEPALIVE of its member %s didn't come back", d.handle, src)
		case d.typ == TSettings && key && host && len(pkt) >= MinAddrs && !echoed:
			f.fail("room %d: its host's SETTINGS didn't come back", d.handle)
		case d.typ == TLeave && len(pkt) >= 8 && s.byAddr[src] != nil:
			f.fail("room %d: %s left and is still a member", d.handle, src)
		case d.typ == TDrop && key && host && len(pkt) >= MinAddrs && int(d.place) < MaxPeers && !own && rm.peers[d.place] != nil:
			f.fail("room %d: its host's DROP left place %d in", d.handle, d.place)
		case d.typ == TPromote && pkt[4] >= 2 && key && own && (noHost || rm.inGame) && len(pkt) >= MinAddrs && (!echoed || rm.hostAt != at):
			f.fail("room %d: %s can't take the host's place in a game", d.handle, src)
		}
	}
	// A console on a new address or port keeps its place by its key.
	if mr := f.open(d.handle); d.typ == TKeepalive && was == nil && mr != nil && len(pkt) >= 6+2+1+8 && d.key == mr.key &&
		int(d.place) < MaxPeers && mr.peers[d.place].IsValid() && mr.peers[d.place] != src {
		if _, must := f.moves(mr, int(d.place), src.Addr()); must {
			f.fail("room %d: %s can't come back to place %d from %s", d.handle, mr.peers[d.place], d.place, src)
		}
	}
	if len(outs) == 1 && len(outs[0].Data) == 7 && outs[0].Data[5] == TError && !f.holds(outs[0].Data[6], d, pkt, src) {
		f.fail("%s was told \"%s\", and it isn't so", src, ReasonNames[outs[0].Data[6]])
	}
}

// moves: whether the key takes place i's member to ip: it may, and it must.
// Between the two is a member whose last packet the server needn't count.
func (f *fsim) moves(mr *fsRoom, i int, ip netip.Addr) (may, must bool) {
	switch {
	case ip == mr.peers[i].Addr():
		return true, true
	case has(mr.out, ip):
		return false, false
	case ip == mr.home[i]:
		return true, true
	case f.crowded(ip):
		return false, false
	}
	free := !mr.held[i] && (f.s.rooms[mr.handle].inGame || i != mr.hostAt)
	return free || f.now.Sub(mr.alive[i]) >= MoveQuiet, free || f.now.Sub(mr.last[i]) >= MoveQuiet
}

// at: the members that are at ip, or showed their cookie there.
func (f *fsim) at(ip netip.Addr) int {
	n := 0
	for _, mr := range f.rooms {
		for i, a := range mr.peers {
			if a.IsValid() && (a.Addr() == ip || mr.home[i] == ip) {
				n++
			}
		}
	}
	return n
}

// crowded: ip has as many members as it may.
func (f *fsim) crowded(ip netip.Addr) bool {
	return f.s.Cfg.MembersPerIP > 0 && f.at(ip) >= f.s.Cfg.MembersPerIP
}

// holds: what an ERROR says to d's sender is so. A refused packet changes
// nothing, so the server's state is still what it was.
func (f *fsim) holds(reason byte, d fsFields, pkt []byte, src netip.AddrPort) bool {
	s, c := f.s, f.s.Cfg
	join, create := d.typ == TJoin, d.typ == TCreate
	moves := d.typ == TKeepalive || d.typ == TReintro || d.typ == TPromote
	to, rm := s.byCode[d.code], s.rooms[d.handle]
	crowded := f.crowded(src.Addr())
	if mr := f.open(d.handle); moves && mr != nil && d.key == mr.key && int(d.place) < MaxPeers && mr.peers[d.place].IsValid() {
		_, must := f.moves(mr, int(d.place), src.Addr())
		if reason == ErrBad && (!must || d.typ == TPromote && int(d.place) != mr.hostAt && !rm.inGame) {
			return true
		}
	}
	switch reason {
	case ErrFull:
		return join && to != nil && to.members() >= to.maxPlayers
	case ErrUnknown:
		return join && to == nil
	case ErrBuild:
		return join && to != nil && to.build != d.build
	case ErrSlowDown:
		i := fsIP(src.Addr())
		shared := !f.shared[i].IsZero() && f.now.Sub(f.shared[i]) < time.Minute
		return d.typ == TList || shared || create && len(f.asked[i][0]) > CreatesPerMin || join && len(f.asked[i][1]) > JoinsPerMin
	case ErrBad:
		return d.bad || (join || create) && s.byAddr[src] != nil || moves && (s.byAddr[src] != nil || crowded)
	case ErrTooMany:
		n := 0
		for _, mr := range f.rooms {
			if mr.owner == src.Addr() {
				n++
			}
		}
		return create && n >= RoomsPerIP
	case ErrNotMember:
		if !moves || rm == nil || d.key != rm.key || int(d.place) >= MaxPeers || rm.peers[d.place] == nil ||
			d.typ == TPromote && pkt[4] < 2 || d.typ == TReintro && (pkt[9] >= MaxPeers || pkt[9] == d.place) {
			return moves
		}
	case ErrBusy:
		return create && c.MaxRooms > 0 && len(s.rooms) >= c.MaxRooms ||
			(join || create) && !f.busy.IsZero() && f.now.Sub(f.busy) < BusyFor
	case ErrTooManyHere:
		return (join || create) && crowded
	case ErrKicked:
		if join {
			rm = to
		}
		return rm != nil && has(f.open(rm.handle).out, src.Addr())
	case ErrLocked:
		return join && to != nil && (to.locked || to.hostM() == nil || f.open(to.handle).moved && !to.takesNew)
	}
	return false
}

// answers: what went out because of pkt.
func (f *fsim) answers(pkt []byte, src netip.AddrPort, was *fsRoom, at int, outs []Out) {
	if len(outs) > 2 {
		f.fail("%d answers to one packet", len(outs))
	}
	relayed := len(pkt) >= 4 && pkt[0] == RelayTag
	for _, o := range outs {
		if len(o.Data) > len(pkt) {
			f.fail("a %d-byte answer to a %d-byte packet", len(o.Data), len(pkt))
		}
		if relayed {
			if was == nil || was.handle != binary.LittleEndian.Uint16(pkt[1:]) {
				f.fail("relayed for an address that isn't in that room")
			}
			to := int(pkt[3])
			if len(outs) != 1 || to >= MaxPeers || o.To != was.peers[to] || o.To == src {
				f.fail("relayed to %s: not the member at place %d", o.To, to)
			}
			if len(o.Data) != len(pkt) || int(o.Data[3]) != at || !bytes.Equal(o.Data[:3], pkt[:3]) ||
				!bytes.Equal(o.Data[4:], pkt[4:]) {
				f.fail("a relayed packet changed on its way")
			}
			f.relayed += float64(len(pkt) + UDPOverhead)
			was.alive[at] = f.now
			bw := f.s.Cfg.RelayBitsPerSec / 8
			if most := bw*f.now.Sub(f.start).Seconds() + max(bw, 2*(MaxGame+4+UDPOverhead)); bw > 0 && f.relayed > most+1 {
				f.fail("%.0f bytes relayed, at most %.0f by now", f.relayed, most)
			}
			continue
		}
		if len(o.Data) < 6 || string(o.Data[:4]) != Magic {
			f.fail("an answer that isn't a control packet: %x", o.Data)
		}
		theirs := f.s.byAddr[o.To]
		if o.To != src && theirs == nil {
			f.fail("an answer to %s, which didn't ask and isn't a member", o.To)
		}
		typ := o.Data[5]
		if (typ == TPeer || typ == TJoined || typ == TIntro) && (theirs == nil || theirs.handle != binary.LittleEndian.Uint16(o.Data[6:])) {
			f.fail("a room's addresses to %s, which isn't in it", o.To)
		}
		// A room's key only to its members, its code too unless it's listed.
		for _, rm := range f.s.rooms {
			if theirs == rm {
				continue
			}
			var key [8]byte
			binary.LittleEndian.PutUint64(key[:], rm.key)
			if bytes.Contains(o.Data, key[:]) && !bytes.Contains(pkt, key[:]) {
				f.fail("room %d's key to %s, which isn't in it", rm.handle, o.To)
			}
			if !rm.public && bytes.Contains(o.Data, []byte(rm.code)) && !bytes.Contains(pkt, []byte(rm.code)) {
				f.fail("room %d's code to %s, and it isn't listed", rm.handle, o.To)
			}
		}
	}
	if !relayed && was != nil && len(outs) == 1 && len(pkt) >= 6 && pkt[5] == TKeepalive && outs[0].Data[5] == TKeepalive {
		was.alive[at] = f.now
	}
}

// learn: what the answers told their addresses.
func (f *fsim) learn(src netip.AddrPort, outs []Out) {
	for _, o := range outs {
		if len(o.Data) < 6 || o.Data[0] == RelayTag {
			continue
		}
		p := o.Data[6:]
		var k fsKnown
		switch o.Data[5] {
		case TCookie:
			c := &f.cookies[f.index(o.To)]
			if v := binary.LittleEndian.Uint64(p); c[0].c != v {
				c[2], c[1], c[0] = c[1], c[0], fsCookie{v, f.now.Unix() / 60}
			}
			continue
		case TRoom:
			k = fsKnown{code: string(p[:CodeLen]), key: binary.LittleEndian.Uint64(p[CodeLen:]),
				handle: binary.LittleEndian.Uint16(p[CodeLen+8:])}
		default:
			continue
		}
		if rm := f.s.rooms[k.handle]; rm != nil {
			k.build = rm.build
		}
		if n := len(f.known); n == 0 || f.known[n-1] != k {
			f.known = append(f.known, k)
		}
	}
}

// fsFields: a control packet's fields as docs/online.md lays them out.
type fsFields struct {
	typ, place  byte
	handle      uint16
	key, cookie uint64
	code, build string
	removed     bool
	bad         bool // a CREATE, JOIN or LIST whose fields run past its end or its limits
}

func fsDecode(pkt []byte) (d fsFields) {
	if len(pkt) < 6 || string(pkt[:4]) != Magic || pkt[4] < 1 || pkt[4] > 2 {
		return
	}
	at := func(i, n int) []byte {
		var z [8]byte
		if i+n <= len(pkt) {
			copy(z[:], pkt[i:i+n])
		}
		return z[:]
	}
	d.typ = pkt[5]
	i := 6
	switch d.typ {
	case TJoin, TCreate:
		if d.typ == TJoin {
			d.code = string(at(i, CodeLen)[:CodeLen])
			i += CodeLen
		}
		n := int(at(i, 1)[0])
		if i+1+n <= len(pkt) {
			d.build = string(pkt[i+1 : i+1+n])
		}
		d.bad = n > MaxBuild || i+1+n+AddrLen+8 > len(pkt)
		d.cookie = binary.LittleEndian.Uint64(at(i+1+n+AddrLen, 8))
		return
	case TSettings:
		d.handle, d.key = binary.LittleEndian.Uint16(at(6, 2)), binary.LittleEndian.Uint64(at(8, 8))
		return
	case TList:
		n := int(at(i, 1)[0])
		d.bad = n > MaxBuild || i+1+n+2 > len(pkt)
		return
	}
	d.handle, d.place = binary.LittleEndian.Uint16(at(6, 2)), at(8, 1)[0]
	i = 9
	if d.typ == TReintro {
		i = 10
	}
	d.key = binary.LittleEndian.Uint64(at(i, 8))
	d.removed = at(17, 1)[0] != 0
	return
}

// gave: the server sent c to that address this minute or the last.
func (f *fsim) gave(a netip.AddrPort, c uint64) bool {
	for _, g := range f.cookies[f.index(a)] {
		if c != 0 && g.c == c && g.minute >= f.now.Unix()/60-1 {
			return true
		}
	}
	return false
}

// diff: the server's rooms against the model's: every change must be one
// that pkt from src, or a Sweep, may make. Then the tables and the limits.
func (f *fsim) diff(pkt []byte, sweep bool, src netip.AddrPort, left netip.Addr, removal bool) {
	s := f.s
	d := fsDecode(pkt)
	// Rooms that closed: their host left, or by a Sweep.
	n := 0
	for _, mr := range f.rooms {
		if rm := s.rooms[mr.handle]; rm != nil && rm.key == mr.key {
			f.rooms[n] = mr
			n++
			continue
		}
		if sweep {
			f.sweptRoom(mr)
		} else if d.typ != TLeave || d.handle != mr.handle || src != mr.peers[mr.hostAt] {
			f.fail("room %d closed", mr.handle)
		}
	}
	f.rooms = f.rooms[:n]
	members := 0
	for h, rm := range s.rooms {
		if rm.handle != h || h == 0 || rm.key == 0 || s.byCode[rm.code] != rm {
			f.fail("room %d: its handle, key or code is wrong", h)
		}
		if rm.hostAt < 0 || rm.hostAt >= MaxPeers || (rm.hostM() == nil) == rm.hostless.IsZero() {
			f.fail("room %d: host at %d, hostless %v", h, rm.hostAt, rm.hostless)
		}
		mr := f.open(h)
		if mr == nil {
			mr = f.made(rm, d, src)
		}
		for i, m := range rm.peers {
			var a netip.AddrPort
			if m != nil {
				members++
				if a = m.addr; s.byAddr[a] != rm {
					f.fail("room %d: its member at place %d isn't in the address table", h, i)
				}
			}
			if a != mr.peers[i] {
				f.changed(mr, rm, i, mr.peers[i], a, d, sweep, src)
			}
		}
		if rm.hostAt != mr.hostAt {
			if d.typ != TPromote || d.key != mr.key || d.handle != h || int(d.place) != rm.hostAt || rm.peers[rm.hostAt].addr != src {
				f.fail("room %d: its host moved from place %d to %d", h, mr.hostAt, rm.hostAt)
			}
			mr.hostAt, mr.owner, mr.moved = rm.hostAt, mr.home[rm.hostAt], true
		}
		if rm.inGame != mr.inGame {
			mr.inGame, mr.moved = rm.inGame, false
		}
		if rm.hostM() != nil {
			mr.noHost = time.Time{}
		} else if mr.noHost.IsZero() {
			mr.noHost = f.now
		}
		if rm.members() == 0 && (sweep || rm.hostM() != nil) {
			f.fail("room %d is empty", h)
		}
		if rm.maxPlayers < 2 || rm.maxPlayers > MaxPeers {
			f.fail("room %d takes %d players", h, rm.maxPlayers)
		}
		if sweep {
			f.stillOpen(mr)
		}
	}
	if members != len(s.byAddr) || len(s.byCode) != len(s.rooms) {
		f.fail("%d members and %d in the address table; %d rooms and %d codes", members, len(s.byAddr), len(s.rooms), len(s.byCode))
	}
	// Removed: whoever was at that place, or had been.
	if removal {
		mr := f.open(d.handle)
		if d.typ != TDrop || !d.removed || mr == nil || src != mr.peers[mr.hostAt] || d.key != mr.key {
			f.fail("someone was removed, and not by the host")
		}
		if left.IsValid() {
			mr.out = append(mr.out, left)
		}
	}
	f.limits()
}

// made: a room the model doesn't have: a CREATE from src with a cookie the
// server gave it, within the limits.
func (f *fsim) made(rm *room, d fsFields, src netip.AddrPort) *fsRoom {
	if d.typ != TCreate || !f.gave(src, d.cookie) || rm.peers[0] == nil || rm.peers[0].addr != src || rm.members() != 1 ||
		rm.build != d.build {
		f.fail("room %d was made without its host's CREATE and cookie", rm.handle)
	}
	mr := &fsRoom{handle: rm.handle, key: rm.key, owner: src.Addr(), heard: f.now, been: []netip.Addr{src.Addr()}}
	mr.peers[0], mr.home[0], mr.last[0], mr.alive[0] = src, src.Addr(), f.now, f.now
	f.rooms = append(f.rooms, mr)
	f.often(&f.creates, src.Addr(), CreatesPerMin, "rooms made")
	n := 0
	for _, o := range f.rooms {
		if o.owner == src.Addr() {
			n++
		}
	}
	if n > RoomsPerIP {
		f.fail("%d rooms made at %s are open", n, src.Addr())
	}
	return mr
}

// often: one more at ip now, and no more than most in the last minute (two
// entries' worth for an address that was in the shared one within it).
func (f *fsim) often(list *[len(fsIPs)][]time.Time, ip netip.Addr, most int, what string) {
	i := fsIP(ip)
	l := append(list[i], f.now)
	for len(l) > 0 && f.now.Sub(l[0]) >= time.Minute {
		l = l[1:]
	}
	list[i] = l
	if t := f.shared[i]; !t.IsZero() && f.now.Sub(t) < time.Minute {
		most *= 2
	}
	if len(l) > most {
		f.fail("%d %s from %s in a minute", len(l), what, ip)
	}
}

// changed: place i of a room went from one address to another (either may
// be nobody), because of the packet d from src, or a Sweep.
func (f *fsim) changed(mr *fsRoom, rm *room, i int, was, is netip.AddrPort, d fsFields, sweep bool, src netip.AddrPort) {
	h := mr.handle
	key := d.handle == h && d.key == mr.key
	switch {
	case !was.IsValid(): // someone came in
		if d.typ != TJoin || is != src || !f.gave(src, d.cookie) || d.code != rm.code || d.build != rm.build {
			f.fail("room %d: %s came in at place %d without a JOIN and its cookie", h, is, i)
		}
		if rm.members() > rm.maxPlayers || rm.hostM() == nil {
			f.fail("room %d: %s came in, %d of %d, host %v", h, is, rm.members(), rm.maxPlayers, rm.hostM() != nil)
		}
		if has(mr.out, is.Addr()) {
			f.fail("room %d: %s joined after its host removed it", h, is)
		}
		if rm.locked && !has(mr.been, is.Addr()) {
			f.fail("room %d: %s came in, new to a closed room", h, is)
		}
		if mr.moved && !rm.takesNew && !has(mr.been, is.Addr()) {
			f.fail("room %d: %s came in, new to a game that takes nobody since its host changed", h, is)
		}
		f.often(&f.joins, is.Addr(), JoinsPerMin, "joins")
		mr.home[i], mr.held[i] = is.Addr(), false
		mr.last[i], mr.alive[i], mr.heard = f.now, f.now, f.now
	case !is.IsValid(): // someone went
		switch {
		case sweep:
			if q := f.now.Sub(mr.alive[i]); q < MemberIdle {
				f.fail("room %d: %s dropped as silent after %v", h, was, q)
			}
		case d.typ == TLeave && d.handle == h && src == was:
		case d.typ == TDrop && key && src == mr.peers[mr.hostAt] && int(d.place) == i && i != mr.hostAt:
			if d.removed {
				mr.out = append(mr.out, was.Addr())
			}
		case d.typ == TPromote && key && i == mr.hostAt && int(d.place) != i:
			if !rm.inGame {
				f.fail("room %d: its host %s was replaced in its lobby", h, was)
			}
		default:
			f.fail("room %d: %s went from place %d", h, was, i)
		}
	default: // the member moved to another address
		if (d.typ != TKeepalive && d.typ != TReintro && d.typ != TPromote) || !key || int(d.place) != i || is != src {
			f.fail("room %d: place %d went from %s to %s", h, i, was, is)
		}
		if may, _ := f.moves(mr, i, is.Addr()); !may {
			f.fail("room %d: place %d went to %s (removed %v), its member %s heard from %v ago", h, i, is,
				has(mr.out, is.Addr()), was, f.now.Sub(mr.alive[i]))
		}
		mr.held[i] = mr.held[i] || was.Addr() != is.Addr() && is.Addr() == mr.home[i]
		mr.last[i], mr.alive[i], mr.heard = f.now, f.now, f.now
	}
	mr.peers[i] = is
	if is.IsValid() && !has(mr.been, is.Addr()) {
		mr.been = append(mr.been, is.Addr())
	}
}

func has(list []netip.Addr, ip netip.Addr) bool {
	for _, a := range list {
		if a == ip {
			return true
		}
	}
	return false
}

// limits: the ones that hold at any time.
func (f *fsim) limits() {
	s, c := f.s, f.s.Cfg
	if c.MaxRooms > 0 && len(s.rooms) > c.MaxRooms {
		f.fail("%d rooms, at most %d", len(s.rooms), c.MaxRooms)
	}
	if c.MaxIPs > 0 && len(s.perIP) > c.MaxIPs {
		f.fail("%d addresses tracked, at most %d", len(s.perIP), c.MaxIPs)
	}
	for _, ip := range fsIPs {
		if n := f.at(ip); c.MembersPerIP > 0 && n > c.MembersPerIP {
			f.fail("%d members at %s, at most %d", n, ip, c.MembersPerIP)
		}
		if s.perIP[ip] != nil && !f.proven[fsIP(ip)] {
			f.fail("an entry for %s, which has shown no cookie", ip)
		}
	}
	if bw := c.MonthBytes; bw > 0 && float64(s.MonthBytes) > bw {
		f.fail("%d bytes relayed this month, at most %.0f", s.MonthBytes, bw)
	}
}

func (f *fsim) sweep() {
	f.say("Sweep")
	f.s.Sweep(f.now)
	f.diff(nil, true, netip.AddrPort{}, netip.Addr{}, false)
}

// stillOpen: after a Sweep, a room someone was heard from in time, with a
// host or not yet without one for long, and no member silent for long.
func (f *fsim) stillOpen(mr *fsRoom) {
	if q := f.now.Sub(mr.heard); q >= RoomIdle {
		f.fail("room %d is open, silent for %v", mr.handle, q)
	}
	if !mr.noHost.IsZero() && f.now.Sub(mr.noHost) >= HostGrace {
		f.fail("room %d is open, without a host for %v", mr.handle, f.now.Sub(mr.noHost))
	}
	for i, a := range mr.peers {
		if q := f.now.Sub(mr.last[i]); a.IsValid() && q >= MemberIdle {
			f.fail("room %d: %s is a member, silent for %v", mr.handle, a, q)
		}
	}
}

// sweptRoom: a Sweep closed the room: it was silent, or its host was, or
// nobody took the host's place in time, or everyone has gone.
func (f *fsim) sweptRoom(mr *fsRoom) {
	anyone, quiet := false, true
	for i, a := range mr.peers {
		if a.IsValid() {
			anyone = true
			quiet = quiet && f.now.Sub(mr.alive[i]) >= RoomIdle
		}
	}
	host := mr.peers[mr.hostAt].IsValid() && f.now.Sub(mr.alive[mr.hostAt]) >= MemberIdle
	if anyone && !quiet && !host && (mr.noHost.IsZero() || f.now.Sub(mr.noHost) < HostGrace) {
		f.fail("a Sweep closed room %d with its host and members heard from", mr.handle)
	}
}

var fsTypes = [...]string{0: "nothing", TCreate: "CREATE", TRoom: "ROOM", TJoin: "JOIN", TPeer: "PEER", TError: "ERROR",
	TKeepalive: "KEEPALIVE", TLeave: "LEAVE", TStatus: "STATUS", TJoined: "JOINED", TAddrs: "ADDRS",
	TPunchFailed: "PUNCH_FAILED", TReintro: "REINTRO", TIntro: "INTRO", TCookie: "COOKIE", TDrop: "DROP",
	TSettings: "SETTINGS", TList: "LIST", TRooms: "ROOMS", TPromote: "PROMOTE", TRoomsPing: "ROOMS_PING"}

// text: a packet, for a failure's steps.
func (f *fsim) text(b []byte) string {
	if len(b) >= 4 && b[0] == RelayTag {
		return fmt.Sprintf("relayed (room %d, place %d, %d bytes)", binary.LittleEndian.Uint16(b[1:]), b[3], len(b))
	}
	if len(b) < 6 || string(b[:4]) != Magic || int(b[5]) >= len(fsTypes) {
		return fmt.Sprintf("%d bytes %x", len(b), b[:min(len(b), 16)])
	}
	d := fsDecode(b)
	key := ", a wrong key"
	if mr := f.open(d.handle); mr != nil && mr.key == d.key {
		key = ""
	}
	t := fmt.Sprintf("%s v%d", fsTypes[b[5]], b[4])
	switch b[5] {
	case TCreate:
		t += fmt.Sprintf(" (build %s, cookie %x)", d.build, d.cookie)
	case TJoin:
		t += fmt.Sprintf(" (code %s, build %s, cookie %x)", d.code, d.build, d.cookie)
	case TError:
		if len(b) > 6 && int(b[6]) < NumReasons {
			t += " " + ReasonNames[b[6]]
		}
	case TKeepalive, TPromote:
		t += fmt.Sprintf(" (room %d, place %d%s)", d.handle, d.place, key)
	case TReintro:
		t += fmt.Sprintf(" (room %d, place %d to %d%s)", d.handle, d.place, b[min(9, len(b)-1)], key)
	case TDrop:
		t += fmt.Sprintf(" (room %d, place %d, removed %v%s)", d.handle, d.place, d.removed, key)
	case TSettings:
		if len(b) >= 18 {
			t += fmt.Sprintf(" (room %d, public %v, locked %v, in game %v, takes new %v, for %d%s)", d.handle, b[16]&FlagPublic != 0,
				b[16]&FlagLocked != 0, b[16]&FlagInGame != 0, b[16]&FlagTakesNew != 0, b[17], key)
		}
	case TLeave, TAddrs, TPunchFailed:
		t += fmt.Sprintf(" (room %d, place %d)", d.handle, d.place)
	}
	return fmt.Sprintf("%s, %d bytes", t, len(b))
}

// fsCheck runs one input and fails t with its steps, made as few as still
// fail the same way.
func fsCheck(t testing.TB, data []byte) {
	failure := fsRun(data, nil)
	if failure == "" {
		return
	}
	short := append([]byte(nil), data...)
	like := strings.SplitN(failure, "\n", 2)[0]
	same := func(b []byte) bool {
		g := fsRun(b, nil)
		return g != "" && fsShape(strings.SplitN(g, "\n", 2)[0]) == fsShape(like)
	}
	for again := true; again; {
		again = false
		for n := 64; n > 0; n /= 2 {
			for i := 1; i+n <= len(short); {
				if b := append(append([]byte(nil), short[:i]...), short[i+n:]...); same(b) {
					short, again = b, true
				} else {
					i++
				}
			}
		}
	}
	var trace []string
	failure = fsRun(short, &trace)
	t.Fatalf("%s\ninput %q\nsteps:\n%s", failure, short, strings.Join(trace, "\n"))
}

// fsShape: a failure without its numbers, so a shorter run may fail alike.
func fsShape(s string) string {
	return strings.Map(func(r rune) rune {
		if r >= '0' && r <= '9' || r == '.' || r == ':' {
			return -1
		}
		return r
	}, s)
}

func FuzzRelayState(f *testing.F) {
	for _, s := range fsSeeds() {
		f.Add(s)
	}
	f.Fuzz(func(t *testing.T, data []byte) { fsCheck(t, data) })
}

// fsStep: a step for the seeds, for the newest room.
func fsStep(kind int, who, places, b byte) []byte { return []byte{byte(kind), who, places, b} }

// fsSeeds: runs that each get somewhere deep.
func fsSeeds() [][]byte {
	const host, j1, j2, j3 = fsMember | 0, fsMember | 1, fsMember | 2, fsMember | 3
	const at0, at1, at2, at3 = 0 << 4, 1 << 4, 2 << 4, 3 << 4 // the other place
	const me1, me2 = 1 << 2, 2 << 2                           // the place it says is its own
	at := func(ip, port byte) byte { return ip*fsPorts + port }
	inGame, public := byte(FlagInGame|2<<3), byte(FlagPublic|2<<3)
	wait := func(i byte) []byte { return fsStep(fsWait, 0, i, 1) }
	run := func(config byte, steps ...[]byte) []byte { return append([]byte{config}, bytes.Join(steps, nil)...) }
	full := func(v byte) []byte {
		return bytes.Join([][]byte{fsStep(fsCreate|int(v), at(0, 0), 0, 0), fsStep(fsJoin|int(v), at(1, 0), 0, 0),
			fsStep(fsJoin|int(v), at(2, 0), 0, 0), fsStep(fsJoin|int(v), at(3, 0), 0, 0)}, nil)
	}
	return [][]byte{
		// A full room: a fifth, relayed packets each way, the list, STATUS.
		run(0, full(0), fsStep(fsJoin, at(4, 0), 0, 0), fsStep(fsRelay, host, at1, 3), fsStep(fsRelay, j3, at0, 5),
			fsStep(fsRelay, j1, at2, 3), fsStep(fsSettings, host, 0, public), fsStep(fsList, at(5, 0), 0, 2),
			fsStep(fsList, at(5, 1), 0, 6), fsStep(fsPunchOrStatus, at(5, 0), 0, 0), fsStep(fsPunchOrStatus, j1, 0, 1)),
		// A drop, then the same player from another port; a LEAVE and back.
		run(0, full(0), fsStep(fsDrop, host, at1, 0), fsStep(fsJoin, at(1, 1), 0, 0), fsStep(fsLeave, j2, 0, 0),
			fsStep(fsJoin, at(2, 0), 0, 0), fsStep(fsAddrsAgain, host, at2, 0), wait(4), fsStep(fsRelay, host, at2, 3)),
		// A removal, and the removed address asking again each way it can.
		run(0, full(0), fsStep(fsDrop, host, at1, 1), fsStep(fsJoin, at(1, 0), 0, 0), fsStep(fsJoin, at(1, 1), 0, 0),
			fsStep(fsKeepalive, at(1, 0), 0, 1), fsStep(fsLeave, j2, 0, 0), fsStep(fsDrop, host, at2, 1),
			fsStep(fsReintro, at(2, 0), 0, 0), fsStep(fsRelay, host, at3, 3)),
		// A host migration: place 1 takes over, its duties, the old host back.
		run(0, full(0), fsStep(fsSettings, host, 0, inGame), wait(7), fsStep(fsPromote, j1, 0, 0),
			fsStep(fsKeepalive, at(0, 0), 0, 1), fsStep(fsSettings, j1, 0, inGame), fsStep(fsDrop, j1, at2, 0),
			fsStep(fsJoin, at(0, 1), 0, 0), fsStep(fsJoin, at(2, 0), 0, 0), fsStep(fsPromote, j3, 0, 0),
			fsStep(fsLeave, j3, 0, 0), wait(5), fsStep(fsPromote, j1, 0, 0), wait(6)),
		// A hostless room: nobody in, then it closes; and one everyone leaves.
		run(0, full(0), fsStep(fsSettings, host, 0, inGame), fsStep(fsLeave, host, 0, 0), fsStep(fsJoin, at(4, 0), 0, 0),
			fsStep(fsKeepalive, j1, 0, 3), wait(5), fsStep(fsKeepalive, j2, 0, 3), wait(1), fsStep(fsRelay, j1, at2, 3)),
		run(0, full(0), fsStep(fsSettings, host, 0, inGame), fsStep(fsLeave, host, 0, 0), fsStep(fsLeave, j1, 0, 0),
			fsStep(fsLeave, j2, 0, 0), fsStep(fsLeave, j3, 0, 0), fsStep(fsSweep, 0, 0, 0)),
		// In and out of a game, players leaving it and coming back.
		run(0, full(0), fsStep(fsSettings, host, 0, inGame), wait(7), fsStep(fsLeave, j1, 0, 0),
			fsStep(fsJoin, at(1, 1), 0, 0), fsStep(fsDrop, host, at2, 0), fsStep(fsLeave, at(2, 0), 0, 0),
			fsStep(fsSettings, host, 0, 2<<3), fsStep(fsJoin, at(2, 1), 0, 0), fsStep(fsSettings, host, 0, inGame|FlagLocked),
			fsStep(fsJoin, at(4, 0), 0, 0), fsStep(fsJoin, at(1, 2), 0, 0)),
		// Version 1: a room that closes with its host; a mixed one.
		run(0, full(fsV1), fsStep(fsSettings|fsV1, host, 0, inGame), fsStep(fsReintro|fsV1, j1, at0, 0),
			fsStep(fsPromote|fsV1, j1, 0, 0), fsStep(fsLeave|fsV1, host, 0, 0)),
		run(0, full(0), fsStep(fsKeepalive|fsV1, j2, 0, 1), fsStep(fsReintro, j1, at2, 0), fsStep(fsReintro, j1, at3, 0),
			fsStep(fsJoin|fsV1, at(1, 0), 0, 0)),
		// Members on new ports and addresses, and going quiet in turn.
		run(0, full(0), fsStep(fsKeepalive, at(1, 1), me1, 3), fsStep(fsReintro, at(4, 0), me2|at0, 0),
			fsStep(fsPromote, at(5, 0), me1, 0), wait(11), fsStep(fsKeepalive, j1, 0, 1), wait(1), wait(1), wait(12)),
		// The small limits: rooms, members and addresses.
		run(1, fsStep(fsCreate, at(0, 0), 0, 0), fsStep(fsCreate, at(0, 1), 0, 0), fsStep(fsCreate, at(1, 0), 0, 0),
			fsStep(fsCreate, at(2, 0), 0, 0), fsStep(fsJoin, at(0, 2), 0, 0), fsStep(fsJoin, at(0, 3), 1, 0),
			fsStep(fsList, at(4, 0), 0, 0), fsStep(fsList, at(5, 0), 0, 0), fsStep(fsList, at(6, 0), 0, 0), wait(10)),
		// Past the packet rate, the relay's bandwidth and the month's bytes.
		run(2, full(0), fsStep(fsRepeat, j1, 1<<4, 4), fsStep(fsRepeat, host, 9<<4|1<<4, 3), fsStep(fsJoin, at(5, 0), 0, 0),
			fsStep(fsKeepalive, j1, 0, 1), wait(3), fsStep(fsRepeat, j2, 15<<4, 5), wait(4), fsStep(fsRepeat, j2, 15<<4, 5)),
		// More listed rooms than the smallest LIST has space for.
		run(0, append(many(at, 6), bytes.Join([][]byte{fsStep(fsList, at(6, 0), 0, 0), fsStep(fsList, at(6, 1), 0, 4),
			fsStep(fsList, at(6, 0), 0, 1), fsStep(fsList, at(6, 1), 0, 12), fsStep(fsList, at(6, 2), 0, 2)}, nil)...)),
		// Members of a room all moving to one address, up to its most.
		run(1, full(0), fsStep(fsKeepalive, at(0, 1), me1, 0), fsStep(fsReintro, at(0, 2), me2, 0),
			fsStep(fsPromote, at(0, 3), me2, 0), fsStep(fsKeepalive, at(0, 2), 3<<2, 0)),
		// Rooms made and left until the address must slow down.
		run(0, bytes.Repeat(append(fsStep(fsCreate, at(0, 0), 0, 0), fsStep(fsLeave, host, 0, 0)...), 7)),
		// The same joining: one address in and out of a room.
		run(0, fsStep(fsCreate, at(0, 0), 0, 0), bytes.Repeat(append(fsStep(fsJoin, at(1, 0), 0, 0), fsStep(fsLeave, j1, 0, 0)...), 12)),
		// Cookies: none, another address's, a stale one; and changed packets.
		run(0, fsStep(fsCreate, at(0, 0), 0, 3), fsStep(fsCreate, at(1, 0), 0, 2), wait(13), fsStep(fsCreate, at(0, 0), 0, 3),
			fsStep(fsCreate, at(0, 0), 0, 0), append(fsStep(fsJoin, at(1, 0), 0, 5<<5), 20),
			append(fsStep(fsJoin, at(1, 0), 0, 6<<5), 13, 3), append(fsStep(fsKeepalive, host, 0, 7<<5), 200),
			append(fsStep(fsRaw, at(2, 0), 6, 1|TJoin<<1), 1, 2, 3, 4, 5, 6)),
	}
}

// many: rooms from as many addresses, all listed.
func many(at func(ip, port byte) byte, n byte) (steps []byte) {
	for i := byte(0); i < n; i++ {
		steps = append(steps, fsStep(fsCreate, at(i, 0), 0, 0)...)
		steps = append(steps, fsStep(fsSettings, fsMember, 0, FlagPublic|2<<3)...)
	}
	return
}

// fsRandom: a random run: a room and up to three joiners, then n steps of
// which most are from a member with the right key.
func fsRandom(r *rand.Rand, n int) []byte {
	in := []byte{0}
	if r.Intn(3) == 0 {
		in[0] = byte(r.Intn(8))
	}
	v := byte(0)
	if r.Intn(5) == 0 {
		v = fsV1
	}
	if r.Intn(10) == 0 {
		in = append(in, many(func(ip, _ byte) byte { return ip * fsPorts }, byte(2+r.Intn(5)))...)
	}
	// Whoever isn't a member: anyone, or a few consoles behind two addresses.
	few, first := r.Intn(3) == 0, r.Intn(len(fsIPs)-1)*fsPorts
	anyone := func() byte {
		if few {
			return byte(first + r.Intn(2*fsPorts))
		}
		return byte(r.Intn(fsAddrs))
	}
	in = append(in, fsStep(int(fsCreate|v), anyone(), 0, 0)...)
	for i := r.Intn(4); i > 0; i-- {
		in = append(in, fsStep(int(fsJoin|v), anyone(), 0, 0)...)
	}
	// How often each kind comes, in the kinds' order.
	weight := [16]int{4, 14, 12, 8, 2, 8, 10, 8, 3, 9, 2, 8, 2, 6, 1, 4}
	total := 0
	for _, w := range weight {
		total += w
	}
	for ; n > 0; n-- {
		k, kind := r.Intn(total), 0
		for ; k >= weight[kind]; kind++ {
			k -= weight[kind]
		}
		op := byte(kind) | byte(r.Intn(8))<<5
		if r.Intn(8) == 0 {
			op |= fsV1
		} else {
			op |= v
		}
		who := anyone()
		if r.Intn(3) > 0 {
			who = fsMember | byte(r.Intn(4))
		}
		if r.Intn(6) == 0 {
			who |= fsOther
		}
		room := byte(0)
		if r.Intn(4) == 0 {
			room = byte(r.Intn(4))
		}
		a, b := room|byte(r.Intn(16))<<2, byte(r.Intn(160))
		if r.Intn(12) == 0 {
			a |= 3 << 6
		}
		switch {
		case (kind == fsCreate || kind == fsJoin) && r.Intn(4) > 0:
			b = 0
		case (kind == fsCreate || kind == fsJoin) && r.Intn(2) > 0:
			b = 3
		case kind == fsWait && r.Intn(3) > 0:
			a = byte(r.Intn(8))
		}
		if r.Intn(20) == 0 {
			b = byte(r.Intn(256))
		}
		in = append(in, op, who, a, b)
		if kind == fsRaw {
			for i := byte(0); i < a; i++ {
				in = append(in, byte(r.Intn(256)))
			}
		} else if b>>5 >= 5 {
			in = append(in, byte(r.Intn(256)), byte(r.Intn(256)))
		}
	}
	return in
}

func TestRelayStateRandom(t *testing.T) {
	r := rand.New(rand.NewSource(1))
	runs := 2000
	if testing.Short() {
		runs = 300
	}
	for i := 0; i < runs; i++ {
		fsCheck(t, fsRandom(r, 20+r.Intn(80)))
	}
}
