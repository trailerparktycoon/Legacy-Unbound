// gdl-loadtest: many rooms at once against a gdl-relay on this machine
// (docs/online.md, "Load"). Each room is a host and a joiner, each from its
// own loopback address (127.0.x.y), so the server's per-address limits hold
// as they would for real players. Once every room is up, both sides send
// each other a game-sized relayed packet every frame (34 ms) for the
// duration, each stamped with its send time; the report is how many came
// through and how long the relay took.
//
//	gdl-relay -listen 127.0.0.1:47475 &
//	go run ./loadtest -server 127.0.0.1:47475 -rooms 200 -for 60s
//
// With -limits it checks a server's limits for a public server instead
// (limits.go), against a fresh server started with small ones:
//
//	gdl-relay -listen 127.0.0.1:47475 -max-rooms 20 -relay-mbit 4 &
//	go run ./loadtest -server 127.0.0.1:47475 -limits -max-rooms 20 -relay-mbit 4
//
// Only for a server on this machine: it never sends anywhere else.
package main

import (
	"encoding/binary"
	"flag"
	"fmt"
	"net"
	"net/netip"
	"os"
	"sort"
	"sync"
	"sync/atomic"
	"time"
)

const (
	magic    = "GDLS"
	tCreate  = 1
	tRoom    = 2
	tJoin    = 3
	tPeer    = 4
	tError   = 5
	tCookie  = 14
	frame    = 34 * time.Millisecond
	gameSize = 140 // a T_MERGED with two players' pads
	build    = "loadtest"
)

type member struct {
	conn   *net.UDPConn
	handle uint16
	place  byte
}

var (
	sent, got, late atomic.Int64
	latMu           sync.Mutex
	lat             []time.Duration
)

func control(typ byte, payload []byte, pad int) []byte {
	b := append([]byte(magic), 1, typ)
	b = append(b, payload...)
	for len(b) < pad {
		b = append(b, 0)
	}
	return b
}

// ask: the request, with the server's cookie when it wants one; the
// answer of the wanted type.
func ask(c *net.UDPConn, srv netip.AddrPort, req []byte, cookieAt int, want byte) ([]byte, error) {
	buf := make([]byte, 2048)
	for try := 0; try < 10; try++ {
		if _, err := c.WriteToUDPAddrPort(req, srv); err != nil {
			return nil, err
		}
		_ = c.SetReadDeadline(time.Now().Add(500 * time.Millisecond))
		for {
			n, _, err := c.ReadFromUDPAddrPort(buf)
			if err != nil {
				break
			}
			p := buf[:n]
			if n < 6 || string(p[:4]) != magic {
				continue
			}
			switch p[5] {
			case tCookie:
				copy(req[cookieAt:], p[6:14])
			case tError:
				return nil, serverError(p[6])
			case want:
				return append([]byte(nil), p...), nil
			default:
				continue
			}
			break
		}
	}
	return nil, fmt.Errorf("no answer")
}

// serverError: an ERROR's reason.
type serverError byte

func (e serverError) Error() string { return fmt.Sprintf("server error %d", byte(e)) }

func open(i int) (*net.UDPConn, error) {
	ip := netip.AddrFrom4([4]byte{127, 0, byte(1 + i/250), byte(1 + i%250)})
	return net.ListenUDP("udp", net.UDPAddrFromAddrPort(netip.AddrPortFrom(ip, 0)))
}

// create: a room hosted from c; its code and the host.
func create(c *net.UDPConn, srv netip.AddrPort) ([]byte, *member, error) {
	// CREATE: build, local address (none), cookie.
	req := control(tCreate, append([]byte{byte(len(build))}, build...), 64)
	r, err := ask(c, srv, req, 6+1+len(build)+6, tRoom)
	if err != nil {
		return nil, nil, err
	}
	return append([]byte(nil), r[6:12]...), &member{c, binary.LittleEndian.Uint16(r[6+6+8:]), 0}, nil
}

// join: c joins the room with that code.
func join(c *net.UDPConn, srv netip.AddrPort, code []byte) (*member, error) {
	jreq := control(tJoin, append(append(append([]byte(nil), code...), byte(len(build))), build...), 64)
	p, err := ask(c, srv, jreq, 6+6+1+len(build)+6, tPeer)
	if err != nil {
		return nil, err
	}
	return &member{c, binary.LittleEndian.Uint16(p[6:]), p[8]}, nil
}

func room(i int, srv netip.AddrPort) (h, j *member, err error) {
	hc, err := open(2 * i)
	if err != nil {
		return nil, nil, err
	}
	jc, err := open(2*i + 1)
	if err != nil {
		return nil, nil, err
	}
	code, h, err := create(hc, srv)
	if err != nil {
		return nil, nil, fmt.Errorf("room %d: create: %w", i, err)
	}
	j, err = join(jc, srv, code)
	if err != nil {
		return nil, nil, fmt.Errorf("room %d: join: %w", i, err)
	}
	return h, j, nil
}

// play: every frame a relayed packet to the other side, stamped.
func play(m, other *member, srv netip.AddrPort, until time.Time, wg *sync.WaitGroup) {
	defer wg.Done()
	go func() {
		buf := make([]byte, 2048)
		for {
			_ = m.conn.SetReadDeadline(until.Add(2 * time.Second))
			n, _, err := m.conn.ReadFromUDPAddrPort(buf)
			if err != nil {
				return
			}
			if n < 4+8 || buf[0] != 'R' {
				continue
			}
			d := time.Since(time.Unix(0, int64(binary.LittleEndian.Uint64(buf[4:]))))
			got.Add(1)
			if d > 3*frame {
				late.Add(1)
			}
			latMu.Lock()
			lat = append(lat, d)
			latMu.Unlock()
		}
	}()
	pkt := make([]byte, 4+gameSize)
	pkt[0] = 'R'
	binary.LittleEndian.PutUint16(pkt[1:], m.handle)
	pkt[3] = other.place
	t := time.NewTicker(frame)
	defer t.Stop()
	for now := range t.C {
		if now.After(until) {
			return
		}
		binary.LittleEndian.PutUint64(pkt[4:], uint64(now.UnixNano()))
		if _, err := m.conn.WriteToUDPAddrPort(pkt, srv); err == nil {
			sent.Add(1)
		}
	}
}

func main() {
	server := flag.String("server", "127.0.0.1:47475", "the gdl-relay on this machine")
	rooms := flag.Int("rooms", 200, "rooms at once")
	dur := flag.Duration("for", 60*time.Second, "how long they play")
	lim := flag.Bool("limits", false, "check the server's limits instead (limits.go); give its values")
	flag.IntVar(&want.maxRooms, "max-rooms", 20, "with -limits: the server's -max-rooms")
	flag.IntVar(&want.perIP, "members-per-ip", 8, "with -limits: the server's -members-per-ip")
	flag.Float64Var(&want.rate, "packets-per-ip", 200, "with -limits: the server's -packets-per-ip")
	flag.Float64Var(&want.burst, "packet-burst", 400, "with -limits: the server's -packet-burst")
	flag.Float64Var(&want.mbit, "relay-mbit", 4, "with -limits: the server's -relay-mbit")
	flag.Parse()
	srv, err := netip.ParseAddrPort(*server)
	if err != nil || !srv.Addr().IsLoopback() {
		fmt.Fprintln(os.Stderr, "gdl-loadtest: -server must be a loopback address and port")
		os.Exit(2)
	}
	if *lim {
		os.Exit(checkLimits(srv))
	}
	t0 := time.Now()
	var hosts, joins []*member
	for i := 0; i < *rooms; i++ {
		h, j, err := room(i, srv)
		if err != nil {
			fmt.Fprintln(os.Stderr, "gdl-loadtest:", err)
			os.Exit(1)
		}
		hosts, joins = append(hosts, h), append(joins, j)
	}
	fmt.Printf("gdl-loadtest: %d rooms up in %.1f s; playing for %s\n", *rooms, time.Since(t0).Seconds(), *dur)
	until := time.Now().Add(*dur)
	var wg sync.WaitGroup
	for i := range hosts {
		wg.Add(2)
		go play(hosts[i], joins[i], srv, until, &wg)
		go play(joins[i], hosts[i], srv, until, &wg)
	}
	wg.Wait()
	time.Sleep(time.Second)
	latMu.Lock()
	sort.Slice(lat, func(a, b int) bool { return lat[a] < lat[b] })
	q := func(f float64) time.Duration {
		if len(lat) == 0 {
			return 0
		}
		return lat[int(f*float64(len(lat)-1))]
	}
	s, g := sent.Load(), got.Load()
	fmt.Printf("gdl-loadtest: %d packets sent, %d relayed back (%.3f%% lost), %.0f a second through the server\n",
		s, g, 100*float64(s-g)/float64(max(s, 1)), float64(g)/dur.Seconds())
	fmt.Printf("gdl-loadtest: relay time p50 %s, p99 %s, max %s; %d later than 3 frames\n",
		q(0.5).Round(time.Microsecond), q(0.99).Round(time.Microsecond), q(1).Round(time.Microsecond), late.Load())
	latMu.Unlock()
	if s == 0 || float64(s-g)/float64(s) > 0.01 {
		os.Exit(1)
	}
}
