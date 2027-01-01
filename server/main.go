// gdl-relay: the online server for Gauntlet Dark Legacy's port
// (docs/online.md). Hosts make rooms with a six-letter code, joiners join
// them by code, and every game packet goes through here between the
// consoles in a room (relay only for now). One UDP port; rooms live in
// memory only. Logs carry counts, never addresses or codes.
//
//	gdl-relay                     serve on UDP 47475
//	gdl-relay -listen :47475
//	gdl-relay -status host:47475  ask a running server for its counts and build
//	gdl-relay -version            print this build's version and build id
package main

import (
	"encoding/binary"
	"flag"
	"fmt"
	"log"
	"net"
	"net/netip"
	"os"
	"os/signal"
	"syscall"
	"time"
)

// Records: what the server writes besides its log (stats.go); empty paths
// write nothing.
type Records struct {
	LogEvery   time.Duration
	StatsFile  string
	StatsEvery time.Duration
	StatsMax   int64
	StateFile  string
}

func main() {
	listen := flag.String("listen", ":47475", "UDP address to serve on")
	status := flag.String("status", "", "ask the server at host:port for its counts, then exit")
	version := flag.Bool("version", false, "print the build's version and build id, then exit")
	var rec Records
	flag.DurationVar(&rec.LogEvery, "log-every", 10*time.Minute, "how often to log the counts")
	flag.StringVar(&rec.StatsFile, "stats-file", "", "append the counts here every -stats-every, one JSON line each (empty: none)")
	flag.DurationVar(&rec.StatsEvery, "stats-every", time.Hour, "how often -stats-file gets a line")
	flag.Int64Var(&rec.StatsMax, "stats-max", 1<<20, "bytes of -stats-file before it moves to .1 (the one before goes)")
	flag.StringVar(&rec.StateFile, "state-file", "", "keep this month's relayed bytes here across restarts (empty: in memory)")
	cfg := DefaultConfig()
	flag.IntVar(&cfg.MaxRooms, "max-rooms", cfg.MaxRooms, "rooms open at once, from everyone (0: no limit)")
	flag.IntVar(&cfg.MembersPerIP, "members-per-ip", cfg.MembersPerIP,
		"hosts and joiners at once from one address (0: no limit)")
	flag.Float64Var(&cfg.PacketsPerSec, "packets-per-ip", cfg.PacketsPerSec,
		"packets a second from one address; more are dropped (0: no limit)")
	flag.Float64Var(&cfg.PacketBurst, "packet-burst", cfg.PacketBurst, "packets from one address past that rate at once")
	mbit := flag.Float64("relay-mbit", cfg.RelayBitsPerSec/1e6,
		"Mbit/s of relayed traffic (headers too); more is dropped and new rooms wait (0: no limit)")
	monthGB := flag.Float64("month-gb", cfg.MonthBytes/1e9,
		"GB relayed (headers too) in a calendar month (UTC); past it nothing is relayed until the next (0: no limit)")
	flag.IntVar(&cfg.MaxIPs, "max-ips", cfg.MaxIPs, "addresses the per-address table holds (0: no limit)")
	flag.DurationVar(&cfg.RejoinFor, "rejoin-for", cfg.RejoinFor,
		"how long a room keeps a dropped joiner's place for its address, to rejoin as the same player (0: not kept)")
	flag.Parse()
	cfg.RelayBitsPerSec = *mbit * 1e6
	cfg.MonthBytes = *monthGB * 1e9
	if *version {
		fmt.Printf("gdl-relay %s build %08x\n", BuildVersion, BuildID(BuildVersion))
		return
	}
	if *status != "" {
		os.Exit(ping(*status))
	}
	pc, err := net.ListenPacket("udp", *listen)
	if err != nil {
		log.Fatalf("gdl-relay: %v", err)
	}
	log.Printf("gdl-relay: serving on UDP port %d, control versions %d-%d; limits: %d rooms, %d members an "+
		"address, %g packets/s an address (burst %g), %g Mbit/s and %g GB a month relayed, %d addresses tracked; "+
		"dropped joiners' places kept %v", pc.LocalAddr().(*net.UDPAddr).Port, MinVersion, Version, cfg.MaxRooms,
		cfg.MembersPerIP, cfg.PacketsPerSec, cfg.PacketBurst, cfg.RelayBitsPerSec/1e6, cfg.MonthBytes/1e9,
		cfg.MaxIPs, cfg.RejoinFor)
	stop := make(chan struct{})
	sig := make(chan os.Signal, 1)
	signal.Notify(sig, syscall.SIGTERM, os.Interrupt)
	go func() { <-sig; close(stop) }()
	ServeWith(pc.(*net.UDPConn), cfg, rec, stop)
}

// Serve runs the server on conn with cfg's limits until stop is closed (or
// forever), logging every logEvery and writing nothing.
func Serve(conn *net.UDPConn, cfg Config, logEvery time.Duration, stop <-chan struct{}) {
	ServeWith(conn, cfg, Records{LogEvery: logEvery}, stop)
}

// ServeWith: Serve, with rec's records.
func ServeWith(conn *net.UDPConn, cfg Config, rec Records, stop <-chan struct{}) {
	s := NewServer(time.Now())
	s.Cfg = cfg
	if rec.StateFile != "" {
		if err := s.LoadState(rec.StateFile, time.Now()); err != nil {
			log.Printf("gdl-relay: the state file: %v (counting the month from 0)", err)
		} else if s.MonthBytes > 0 {
			log.Printf("gdl-relay: %.1f GB relayed this month before this start", float64(s.MonthBytes)/1e9)
		}
	}
	// Room for the packets of a few busy moments: the system's default holds
	// a few hundred, and what comes past them is lost.
	_ = conn.SetReadBuffer(1 << 20)
	notify := newSdnotify()
	notify.send("READY=1")
	buf := make([]byte, 2048)
	start := time.Now()
	lastSweep, lastLog, lastStats, lastSave := start, start, start, start
	var statsFrom Counts
	saveState := func() {
		if rec.StateFile != "" {
			if err := s.SaveState(rec.StateFile); err != nil {
				log.Printf("gdl-relay: saving the state file: %v", err)
			}
		}
	}
	for {
		select {
		case <-stop:
			saveState()
			notify.send("STOPPING=1")
			return
		default:
		}
		_ = conn.SetReadDeadline(time.Now().Add(time.Second))
		n, from, err := conn.ReadFromUDPAddrPort(buf)
		now := time.Now()
		if err == nil {
			for _, o := range s.Handle(buf[:n], from, now) {
				_, _ = conn.WriteToUDPAddrPort(o.Data, o.To)
				s.countSent(o)
			}
		}
		notify.alive(now)
		if now.Sub(lastSweep) >= 5*time.Second {
			s.Sweep(now)
			lastSweep = now
		}
		if now.Sub(lastSave) >= 5*time.Minute {
			saveState()
			lastSave = now
		}
		if rec.StatsFile != "" && rec.StatsEvery > 0 && now.Sub(lastStats) >= rec.StatsEvery {
			if err := AppendHourly(rec.StatsFile, rec.StatsMax, s.HourlyLine(now, statsFrom)); err != nil {
				log.Printf("gdl-relay: the stats file: %v", err)
			}
			statsFrom, lastStats = s.Counts, now
		}
		if rec.LogEvery > 0 && now.Sub(lastLog) >= rec.LogEvery {
			c := s.Counts
			d, r := s.Links(now)
			log.Printf("gdl-relay: %d rooms, %d players, %d links direct and %d relayed; since start %d rooms "+
				"made, %d closed, %d joins, %d errors (%d of another version), %d packets relayed (%d bytes), "+
				"%d dropped, %d links without a direct path, %d reconnects; %d over an address's packet rate, "+
				"%d over the relay's bandwidth, %d over the month's, %d refused as busy, %d while the address "+
				"table was full, %d removed by their host; %.1f GB relayed this month",
				s.Rooms(), s.Players(), d, r, c.RoomsMade, c.RoomsClosed, c.Joins, c.Errors,
				c.Refused[ErrVersion], c.Relayed, c.Bytes, c.RelayDropped, c.PunchFailed, c.Reintros,
				c.RateDropped, c.BandwidthDropped, c.MonthDropped, c.Busy, c.TableFull, c.Removed,
				float64(s.MonthBytes)/1e9)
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
	req := controlIn(MinVersion, TStatus, make([]byte, MinStatus-6)) // STATUS is the same in every version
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
		build := "unknown" // a server from before build ids
		if len(p) >= 24 {
			build = fmt.Sprintf("%08x", binary.LittleEndian.Uint32(p[20:]))
		}
		fmt.Printf("gdl-relay: up %d s, %d rooms, %d players, %d packets relayed; build %s; answered in %d ms\n",
			binary.LittleEndian.Uint32(p[8:]), binary.LittleEndian.Uint32(p[0:]), binary.LittleEndian.Uint32(p[4:]),
			binary.LittleEndian.Uint64(p[12:]), build, time.Since(start).Milliseconds())
		return 0
	}
	fmt.Fprintln(os.Stderr, "gdl-relay: no answer")
	return 1
}
