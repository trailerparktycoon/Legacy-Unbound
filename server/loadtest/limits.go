package main

// -limits: the limits a public server keeps (docs/online.md, "Limits"),
// checked over real sockets against a fresh gdl-relay on this machine
// started with the values given here. Each check uses addresses of its own.

import (
	"encoding/binary"
	"errors"
	"fmt"
	"net"
	"net/netip"
	"sync"
	"sync/atomic"
	"time"
)

const (
	errBusy     = 8
	errTooMany  = 9
	udpOverhead = 28
	busyFor     = 10 * time.Second
)

var want struct {
	maxRooms, perIP   int
	rate, burst, mbit float64
}

func reason(err error) int {
	var e serverError
	if errors.As(err, &e) {
		return int(e)
	}
	return -1
}

// counter: what reaches a member, until the deadline.
type counter struct{ pkts, bytes atomic.Int64 }

func (c *counter) listen(m *member, until time.Time, wg *sync.WaitGroup) {
	defer wg.Done()
	buf := make([]byte, 2048)
	_ = m.conn.SetReadDeadline(until)
	for {
		n, _, err := m.conn.ReadFromUDPAddrPort(buf)
		if err != nil {
			return
		}
		if n >= 4 && buf[0] == 'R' {
			c.pkts.Add(1)
			c.bytes.Add(int64(n + udpOverhead))
		}
	}
}

func relayed(m *member, to byte, size int) []byte {
	pkt := make([]byte, 4+size)
	pkt[0] = 'R'
	binary.LittleEndian.PutUint16(pkt[1:], m.handle)
	pkt[3] = to
	return pkt
}

func checkLimits(srv netip.AddrPort) int {
	fails := 0
	check := func(ok bool, format string, a ...any) {
		mark := "ok  "
		if !ok {
			mark = "FAIL"
			fails++
		}
		fmt.Printf("gdl-loadtest: %s %s\n", mark, fmt.Sprintf(format, a...))
	}
	next := 0
	conn := func() *net.UDPConn {
		c, err := open(next)
		next++
		if err != nil {
			panic(err)
		}
		return c
	}
	rooms := 0

	// Members from one address: three rooms, then joiners from one address
	// (each from its own port) until the server says no.
	var codes [][]byte
	for i := 0; i < 3; i++ {
		code, _, err := create(conn(), srv)
		if err != nil {
			fmt.Println("gdl-loadtest: create:", err)
			return 1
		}
		codes = append(codes, code)
		rooms++
	}
	shared := next
	next++
	joined, last := 0, error(nil)
	for i := 0; i < 3*3 && last == nil; i++ {
		c, err := open(shared)
		if err != nil {
			panic(err)
		}
		if _, last = join(c, srv, codes[i/3]); last == nil {
			joined++
		}
	}
	check(joined == want.perIP && reason(last) == errTooMany,
		"members from one address: %d joined, then %v (want %d, then error %d)", joined, last, want.perIP, errTooMany)

	// An address's packet rate: a joiner sends as fast as it can for a
	// second; the host gets the burst and the rate's worth, no more.
	h, j, err := room(next, srv)
	next += 2
	if err != nil {
		fmt.Println("gdl-loadtest:", err)
		return 1
	}
	rooms++
	var got counter
	var wg sync.WaitGroup
	until := time.Now().Add(1500 * time.Millisecond)
	wg.Add(1)
	go got.listen(h, until, &wg)
	pkt := relayed(j, 0, 32)
	start, sent := time.Now(), 0
	for time.Since(start) < time.Second {
		if _, err := j.conn.WriteToUDPAddrPort(pkt, srv); err == nil {
			sent++
		}
		if sent%50 == 0 {
			time.Sleep(time.Millisecond) // the loopback's buffers, not the server, would drop the rest
		}
	}
	took := time.Since(start).Seconds()
	wg.Wait()
	most := want.burst + want.rate*took
	check(float64(got.pkts.Load()) <= most*1.05+10 && float64(got.pkts.Load()) >= want.burst*0.9,
		"packet rate: %d sent in %.2f s, %d relayed (at most %.0f: a burst of %.0f and %.0f a second)", sent, took,
		got.pkts.Load(), most, want.burst, want.rate)

	// The relay's bandwidth: rooms with both sides sending 1,200-byte game
	// packets every 6 ms (under the packet rate), about 3.3 Mbit/s a room:
	// ten, or enough to offer twice -relay-mbit (so -max-rooms must leave
	// room for them: 31 rooms for 50 Mbit/s).
	type pair struct{ h, j *member }
	var pairs []pair
	nbw := max(10, int(want.mbit*2/3.3)+1)
	for i := 0; i < nbw; i++ {
		h, j, err := room(next, srv)
		next += 2
		if err != nil {
			fmt.Println("gdl-loadtest:", err)
			return 1
		}
		pairs = append(pairs, pair{h, j})
		rooms++
	}
	var bw counter
	const blast = 3 * time.Second
	until = time.Now().Add(blast + 500*time.Millisecond)
	stop := time.Now().Add(blast)
	var sends atomic.Int64
	send := func(m *member, to byte) {
		defer wg.Done()
		p := relayed(m, to, 1200)
		t := time.NewTicker(6 * time.Millisecond)
		defer t.Stop()
		for now := range t.C {
			if now.After(stop) {
				return
			}
			if _, err := m.conn.WriteToUDPAddrPort(p, srv); err == nil {
				sends.Add(1)
			}
		}
	}
	t1 := time.Now()
	for _, p := range pairs {
		wg.Add(4)
		go bw.listen(p.h, until, &wg)
		go bw.listen(p.j, until, &wg)
		go send(p.h, p.j.place)
		go send(p.j, 0)
	}
	// Meanwhile a new room: the server is busy.
	time.Sleep(blast / 2)
	_, _, busyErr := create(conn(), srv)
	wg.Wait()
	secs := blast.Seconds()
	mbit := float64(bw.bytes.Load()) * 8 / secs / 1e6
	offered := float64(sends.Load()) * (4 + 1200 + udpOverhead) * 8 / time.Since(t1).Seconds() / 1e6
	// The server's bucket holds a second's worth: at most the cap for the
	// run and one second more.
	top := want.mbit * (secs + 1) / secs
	check(mbit <= top*1.05 && mbit >= want.mbit*0.8,
		"relay bandwidth: %.1f Mbit/s offered, %.2f relayed (cap %.1f, a second's burst: at most %.2f)", offered,
		mbit, want.mbit, top)
	check(reason(busyErr) == errBusy, "a room while the relay is full: %v (want error %d)", busyErr, errBusy)

	// Rooms at once: once the relay has been quiet for BusyFor, rooms from
	// new addresses until the server is busy.
	time.Sleep(busyFor + time.Second)
	var capErr error
	for rooms < want.maxRooms+5 {
		if _, _, capErr = create(conn(), srv); capErr != nil {
			break
		}
		rooms++
	}
	check(rooms == want.maxRooms && reason(capErr) == errBusy,
		"rooms at once: %d open, then %v (want %d, then error %d)", rooms, capErr, want.maxRooms, errBusy)
	if fails > 0 {
		return 1
	}
	return 0
}
