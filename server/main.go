// gdl-relay: the online server for Gauntlet Dark Legacy's port
// (docs/online.md). Hosts make rooms with a six-letter code, joiners join
// them by code, and every game packet goes through here between the
// consoles in a room (relay only for now). One UDP port; rooms live in
// memory only. Logs carry counts, never addresses or codes.
//
//	gdl-relay                     serve on UDP 47475
//	gdl-relay -listen :47475
//	gdl-relay -status host:47475  ask a running server for its counts
package main

import (
	"encoding/binary"
	"flag"
	"fmt"
	"log"
	"net"
	"net/netip"
	"os"
	"time"
)

func main() {
	listen := flag.String("listen", ":47475", "UDP address to serve on")
	status := flag.String("status", "", "ask the server at host:port for its counts, then exit")
	every := flag.Duration("log-every", 10*time.Minute, "how often to log the counts")
	flag.Parse()
	if *status != "" {
		os.Exit(ping(*status))
	}
	pc, err := net.ListenPacket("udp", *listen)
	if err != nil {
		log.Fatalf("gdl-relay: %v", err)
	}
	log.Printf("gdl-relay: serving on UDP port %d", pc.LocalAddr().(*net.UDPAddr).Port)
	Serve(pc.(*net.UDPConn), *every, nil)
}

// Serve runs the server on conn until stop is closed (or forever).
func Serve(conn *net.UDPConn, logEvery time.Duration, stop <-chan struct{}) {
	s := NewServer(time.Now())
	buf := make([]byte, 2048)
	lastSweep, lastLog := time.Now(), time.Now()
	for {
		select {
		case <-stop:
			return
		default:
		}
		_ = conn.SetReadDeadline(time.Now().Add(time.Second))
		n, from, err := conn.ReadFromUDPAddrPort(buf)
		now := time.Now()
		if err == nil {
			for _, o := range s.Handle(buf[:n], from, now) {
				_, _ = conn.WriteToUDPAddrPort(o.Data, o.To)
			}
		}
		if now.Sub(lastSweep) >= 5*time.Second {
			s.Sweep(now)
			lastSweep = now
		}
		if logEvery > 0 && now.Sub(lastLog) >= logEvery {
			c := s.Counts
			log.Printf("gdl-relay: %d rooms, %d players; since start %d rooms made, %d closed, %d joins, "+
				"%d errors, %d packets relayed (%d bytes), %d dropped, %d links without a direct path, "+
				"%d reconnects", s.Rooms(), s.Players(), c.RoomsMade, c.RoomsClosed, c.Joins, c.Errors, c.Relayed,
				c.Bytes, c.RelayDropped, c.PunchFailed, c.Reintros)
			lastLog = now
		}
	}
}

// ping: -status mode.
func ping(addr string) int {
	ap, err := netip.ParseAddrPort(addr)
	if err != nil {
		ua, err2 := net.ResolveUDPAddr("udp", addr)
		if err2 != nil {
			fmt.Fprintln(os.Stderr, "gdl-relay: -status wants host:port")
			return 2
		}
		ap = ua.AddrPort()
	}
	conn, err := net.ListenUDP("udp", nil)
	if err != nil {
		fmt.Fprintln(os.Stderr, "gdl-relay:", err)
		return 2
	}
	defer conn.Close()
	req := control(TStatus, make([]byte, MinStatus-6))
	buf := make([]byte, 256)
	for try := 0; try < 3; try++ {
		start := time.Now()
		_, _ = conn.WriteToUDPAddrPort(req, ap)
		_ = conn.SetReadDeadline(time.Now().Add(2 * time.Second))
		n, _, err := conn.ReadFromUDPAddrPort(buf)
		if err != nil {
			continue
		}
		b := buf[:n]
		if !isControl(b) || b[5] != TStatus || len(b) < 6+20 {
			continue
		}
		p := b[6:]
		fmt.Printf("gdl-relay: up %d s, %d rooms, %d players, %d packets relayed; answered in %d ms\n",
			binary.LittleEndian.Uint32(p[8:]), binary.LittleEndian.Uint32(p[0:]), binary.LittleEndian.Uint32(p[4:]),
			binary.LittleEndian.Uint64(p[12:]), time.Since(start).Milliseconds())
		return 0
	}
	fmt.Fprintln(os.Stderr, "gdl-relay: no answer")
	return 1
}
