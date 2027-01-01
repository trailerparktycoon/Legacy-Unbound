package main

// What keeps the service small: proof-of-work challenges, per-address and
// daily limits, and a cap on uploads at once. Addresses live in memory
// only, in these tables; nothing here logs or writes them.

import (
	"crypto/rand"
	"crypto/sha256"
	"encoding/hex"
	"math/bits"
	"net"
	"net/http"
	"net/netip"
	"strings"
	"sync"
	"time"
)

// Limits are the service's numbers (flags in main.go).
type Limits struct {
	Bits           int           // proof-of-work leading zero bits
	ChallengeTTL   time.Duration // how long a challenge stays good
	MaxChallenges  int           // outstanding at once; the oldest go first
	ChallengesHour int           // challenges an address may ask for an hour
	ReportsHour    int           // reports an address may send an hour
	ReportsDay     int           // and a day (the last 24 hours)
	GlobalDay      int           // reports accepted from everyone a UTC day
	Uploads        int           // uploads at once
	MaxAddrs       int           // addresses the tables hold
}

// DefaultLimits are the service's defaults.
func DefaultLimits() Limits {
	return Limits{Bits: 19, ChallengeTTL: 120 * time.Second, MaxChallenges: 10000, ChallengesHour: 30,
		ReportsHour: 3, ReportsDay: 10, GlobalDay: 200, Uploads: 8, MaxAddrs: 100000}
}

type challenge struct {
	bits    int
	expires time.Time
}

// Challenges are the proof-of-work challenges given out and not yet used.
type Challenges struct {
	mu    sync.Mutex
	m     map[string]challenge
	order []string // in the order given out
	max   int
}

func NewChallenges(max int) *Challenges {
	return &Challenges{m: map[string]challenge{}, max: max}
}

// Issue gives out a new random challenge.
func (c *Challenges) Issue(bits int, ttl time.Duration, now time.Time) string {
	var b [16]byte
	if _, err := rand.Read(b[:]); err != nil {
		panic(err)
	}
	s := hex.EncodeToString(b[:])
	c.mu.Lock()
	defer c.mu.Unlock()
	c.trim(now)
	for len(c.m) >= c.max && len(c.order) > 0 {
		delete(c.m, c.order[0])
		c.order = c.order[1:]
	}
	c.m[s] = challenge{bits: bits, expires: now.Add(ttl)}
	c.order = append(c.order, s)
	return s
}

// trim drops the expired and used ones at the front of the queue. All have
// the same lifetime, so the queue is in expiry order too.
func (c *Challenges) trim(now time.Time) {
	i := 0
	for ; i < len(c.order); i++ {
		ch, ok := c.m[c.order[i]]
		if ok && now.Before(ch.expires) {
			break
		}
		if ok {
			delete(c.m, c.order[i])
		}
	}
	if i > 0 {
		c.order = append(c.order[:0:0], c.order[i:]...)
	}
}

// Use takes the challenge out (good or not) and says whether the nonce
// solves it in time.
func (c *Challenges) Use(s, nonce string, now time.Time) bool {
	c.mu.Lock()
	ch, ok := c.m[s]
	delete(c.m, s)
	c.trim(now)
	c.mu.Unlock()
	if !ok || !now.Before(ch.expires) || !validNonce(nonce) {
		return false
	}
	return LeadingZeros(sha256.Sum256([]byte(s+":"+nonce))) >= ch.bits
}

// Outstanding: challenges given out and not used or expired.
func (c *Challenges) Outstanding() int {
	c.mu.Lock()
	defer c.mu.Unlock()
	return len(c.m)
}

func validNonce(s string) bool {
	if len(s) == 0 || len(s) > 20 {
		return false
	}
	var v uint64
	for _, r := range s {
		if r < '0' || r > '9' {
			return false
		}
		d := uint64(r - '0')
		if v > (^uint64(0)-d)/10 {
			return false
		}
		v = v*10 + d
	}
	return true
}

// LeadingZeros counts the zero bits at the front of a hash.
func LeadingZeros(h [32]byte) int {
	n := 0
	for _, b := range h {
		if b != 0 {
			return n + bits.LeadingZeros8(b)
		}
		n += 8
	}
	return n
}

// Solve finds a nonce for a challenge (the client's side; tests use it).
func Solve(ch string, bits int) string {
	for n := uint64(0); ; n++ {
		s := uitoa(n)
		if LeadingZeros(sha256.Sum256([]byte(ch+":"+s))) >= bits {
			return s
		}
	}
}

func uitoa(n uint64) string {
	var b [20]byte
	i := len(b)
	for {
		i--
		b[i] = byte('0' + n%10)
		n /= 10
		if n == 0 {
			return string(b[i:])
		}
	}
}

// Rates counts what each address did in the last day, by time.
type Rates struct {
	mu  sync.Mutex
	m   map[netip.Addr][]time.Time
	max int
}

func NewRates(max int) *Rates { return &Rates{m: map[netip.Addr][]time.Time{}, max: max} }

// Allow says whether a has done fewer than perHour in the last hour and
// fewer than perDay in the last 24 hours (0: no limit). It records nothing,
// so it is only for refusing early: Take decides.
// full is true when the table has no room for a new address.
func (r *Rates) Allow(a netip.Addr, perHour, perDay int, now time.Time) (ok, full bool) {
	r.mu.Lock()
	defer r.mu.Unlock()
	return r.allow(a, perHour, perDay, now)
}

func (r *Rates) allow(a netip.Addr, perHour, perDay int, now time.Time) (ok, full bool) {
	ts, have := r.m[a]
	if !have && r.max > 0 && len(r.m) >= r.max {
		return false, true
	}
	h, d := 0, 0
	for _, t := range ts {
		if now.Sub(t) < 24*time.Hour {
			d++
			if now.Sub(t) < time.Hour {
				h++
			}
		}
	}
	return (perHour == 0 || h < perHour) && (perDay == 0 || d < perDay), false
}

// Take records one event for a if Allow would allow it, in one step: of
// requests at the same time, no more get through than the limits say.
func (r *Rates) Take(a netip.Addr, perHour, perDay int, now time.Time) (ok, full bool) {
	r.mu.Lock()
	defer r.mu.Unlock()
	if ok, full = r.allow(a, perHour, perDay, now); ok {
		r.m[a] = append(r.m[a], now)
	}
	return ok, full
}

// Note records one event for a, past any limit.
func (r *Rates) Note(a netip.Addr, now time.Time) {
	r.mu.Lock()
	defer r.mu.Unlock()
	ts := r.m[a]
	if r.max > 0 && ts == nil && len(r.m) >= r.max {
		return
	}
	r.m[a] = append(ts, now)
}

// Prune forgets what is past keep, and addresses with nothing left.
func (r *Rates) Prune(now time.Time, keep time.Duration) {
	r.mu.Lock()
	defer r.mu.Unlock()
	for a, ts := range r.m {
		i := 0
		for i < len(ts) && now.Sub(ts[i]) >= keep {
			i++
		}
		if i == len(ts) {
			delete(r.m, a)
		} else if i > 0 {
			r.m[a] = append(ts[:0:0], ts[i:]...)
		}
	}
}

// Len: addresses in the table.
func (r *Rates) Len() int {
	r.mu.Lock()
	defer r.mu.Unlock()
	return len(r.m)
}

// Daily counts reports accepted from everyone in a UTC day.
type Daily struct {
	mu  sync.Mutex
	day string
	n   int
}

// Take counts one if the day has had fewer than max (0: no limit).
func (d *Daily) Take(max int, now time.Time) bool {
	d.mu.Lock()
	defer d.mu.Unlock()
	if day := now.UTC().Format("2006-01-02"); day != d.day {
		d.day, d.n = day, 0
	}
	if max > 0 && d.n >= max {
		return false
	}
	d.n++
	return true
}

// Full: whether Take would refuse now.
func (d *Daily) Full(max int, now time.Time) bool {
	d.mu.Lock()
	defer d.mu.Unlock()
	return max > 0 && d.n >= max && d.day == now.UTC().Format("2006-01-02")
}

// Give back one taken by Take (the report wasn't stored after all).
func (d *Daily) Give(now time.Time) {
	d.mu.Lock()
	defer d.mu.Unlock()
	if d.day == now.UTC().Format("2006-01-02") && d.n > 0 {
		d.n--
	}
}

// MaxConns: connections open at once, about 15 KB each while a request is
// read. All come from the proxy on this machine.
const MaxConns = 1000

// capListener takes at most max connections from l at once; the next waits,
// not yet accepted, until one closes.
func capListener(l net.Listener, max int) net.Listener {
	return &cappedListener{Listener: l, open: make(chan struct{}, max)}
}

type cappedListener struct {
	net.Listener
	open chan struct{}
}

func (l *cappedListener) Accept() (net.Conn, error) {
	l.open <- struct{}{}
	c, err := l.Listener.Accept()
	if err != nil {
		<-l.open
		return nil, err
	}
	return &cappedConn{Conn: c, closed: sync.OnceFunc(func() { <-l.open })}, nil
}

type cappedConn struct {
	net.Conn
	closed func()
}

func (c *cappedConn) Close() error {
	err := c.Conn.Close()
	c.closed()
	return err
}

// CloseWrite lets net/http end a connection gently, as on a plain one.
func (c *cappedConn) CloseWrite() error {
	if w, ok := c.Conn.(interface{ CloseWrite() error }); ok {
		return w.CloseWrite()
	}
	return nil
}

// ClientAddr is the address a request came from: the last X-Forwarded-For
// entry when it came through the proxy on this machine (Caddy appends the
// client's), else the connection's. IPv6 addresses count by their /64.
func ClientAddr(r *http.Request) netip.Addr {
	ap, err := netip.ParseAddrPort(r.RemoteAddr)
	var a netip.Addr
	if err == nil {
		a = ap.Addr().Unmap()
	}
	if a.IsLoopback() {
		if xs := r.Header.Values("X-Forwarded-For"); len(xs) > 0 {
			parts := strings.Split(xs[len(xs)-1], ",")
			if f, err := netip.ParseAddr(strings.TrimSpace(parts[len(parts)-1])); err == nil {
				a = f.Unmap()
			}
		}
	}
	if a.Is6() {
		if p, err := a.Prefix(64); err == nil {
			a = p.Addr()
		}
	}
	return a
}
