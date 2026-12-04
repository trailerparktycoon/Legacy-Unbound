package main

// The server's own records, all counts (never addresses or codes): an hourly
// line in a small rotating file (-stats-file), the month's relayed bytes
// across restarts (-state-file), and systemd's readiness and watchdog
// (sdnotify).

import (
	"encoding/json"
	"net"
	"os"
	"strconv"
	"time"
)

// Hourly: one line of -stats-file. The counts are since the last line;
// rooms, players and links are at the time of the line, the peaks the most
// at once since the last.
type Hourly struct {
	Time         string            `json:"t"`
	Rooms        int               `json:"rooms"`
	Players      int               `json:"players"`
	PeakRooms    int               `json:"peak_rooms"`
	PeakPlayers  int               `json:"peak_players"`
	LinksDirect  int               `json:"links_direct"`
	LinksRelayed int               `json:"links_relayed"`
	RoomsMade    uint64            `json:"rooms_made"`
	Joins        uint64            `json:"joins"`
	PunchFailed  uint64            `json:"punch_failed"`
	Reconnects   uint64            `json:"reconnects"`
	Removed      uint64            `json:"removed"`
	Promotes     uint64            `json:"promotes"` // hosts taken over (TPromote)
	Lists        uint64            `json:"lists"`
	PublicRooms  int               `json:"public_rooms"`
	RelayedMB    float64           `json:"relayed_mb"`
	MonthGB      float64           `json:"month_gb"`
	Dropped      map[string]uint64 `json:"dropped,omitempty"` // rate, bandwidth, month
	Refused      map[string]uint64 `json:"refused,omitempty"` // ERRORs by reason
	UptimeS      int64             `json:"uptime_s"`
}

// HourlyLine: the line for now, counting from last (the counts at the last
// line); then the peaks start over.
func (s *Server) HourlyLine(now time.Time, last Counts) Hourly {
	c := s.Counts
	d, r := s.Links(now)
	h := Hourly{
		Time: now.UTC().Format(time.RFC3339), Rooms: s.Rooms(), Players: s.Players(),
		PeakRooms: max(s.PeakRooms, s.Rooms()), PeakPlayers: max(s.PeakPlayers, s.Players()),
		LinksDirect: d, LinksRelayed: r,
		RoomsMade: c.RoomsMade - last.RoomsMade, Joins: c.Joins - last.Joins,
		PunchFailed: c.PunchFailed - last.PunchFailed, Reconnects: c.Reintros - last.Reintros,
		Removed: c.Removed - last.Removed, Promotes: c.Promotes - last.Promotes, Lists: c.Lists - last.Lists, PublicRooms: s.PublicRooms(),
		RelayedMB: float64(c.Bytes-last.Bytes) / 1e6, MonthGB: float64(s.MonthBytes) / 1e9,
		UptimeS: int64(now.Sub(s.started) / time.Second),
	}
	put := func(m *map[string]uint64, k string, v uint64) {
		if v > 0 {
			if *m == nil {
				*m = map[string]uint64{}
			}
			(*m)[k] = v
		}
	}
	put(&h.Dropped, "rate", c.RateDropped-last.RateDropped)
	put(&h.Dropped, "bandwidth", c.BandwidthDropped-last.BandwidthDropped)
	put(&h.Dropped, "month", c.MonthDropped-last.MonthDropped)
	for i := 1; i < NumReasons; i++ {
		put(&h.Refused, ReasonNames[i], c.Refused[i]-last.Refused[i])
	}
	s.ResetPeaks()
	return h
}

// AppendHourly adds h to the file at path; a file past maxBytes is moved to
// path.1 first (the one before that goes), so the two hold at most twice
// maxBytes.
func AppendHourly(path string, maxBytes int64, h Hourly) error {
	if fi, err := os.Stat(path); err == nil && maxBytes > 0 && fi.Size() >= maxBytes {
		if err := os.Rename(path, path+".1"); err != nil {
			return err
		}
	}
	b, err := json.Marshal(h)
	if err != nil {
		return err
	}
	f, err := os.OpenFile(path, os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0o644)
	if err != nil {
		return err
	}
	_, err = f.Write(append(b, '\n'))
	if err2 := f.Close(); err == nil {
		err = err2
	}
	return err
}

type monthState struct {
	Month string `json:"month"`
	Bytes uint64 `json:"bytes"`
}

// LoadState: the month's relayed bytes from a -state-file (none or another
// month: nothing).
func (s *Server) LoadState(path string, now time.Time) error {
	b, err := os.ReadFile(path)
	if os.IsNotExist(err) {
		return nil
	}
	if err != nil {
		return err
	}
	var st monthState
	if err := json.Unmarshal(b, &st); err != nil {
		return err
	}
	if st.Month == MonthOf(now) {
		s.Month, s.MonthBytes = st.Month, st.Bytes
	}
	return nil
}

// SaveState writes the month's relayed bytes, by a temporary file and a
// rename, so a crash leaves the old or the new.
func (s *Server) SaveState(path string) error {
	b, _ := json.Marshal(monthState{s.Month, s.MonthBytes})
	tmp := path + ".tmp"
	if err := os.WriteFile(tmp, b, 0o644); err != nil {
		return err
	}
	return os.Rename(tmp, path)
}

// sdnotify: systemd's notify socket (Type=notify, WatchdogSec), or nothing
// when not run by systemd.
type sdnotify struct {
	conn  *net.UnixConn
	every time.Duration // half the watchdog's timeout; 0 none
	last  time.Time
}

func newSdnotify() *sdnotify {
	n := &sdnotify{}
	name := os.Getenv("NOTIFY_SOCKET")
	if name == "" {
		return n
	}
	if name[0] == '@' {
		name = "\x00" + name[1:] // the abstract namespace
	}
	c, err := net.DialUnix("unixgram", nil, &net.UnixAddr{Name: name, Net: "unixgram"})
	if err != nil {
		return n
	}
	n.conn = c
	if us, err := strconv.ParseInt(os.Getenv("WATCHDOG_USEC"), 10, 64); err == nil && us > 0 {
		n.every = time.Duration(us) * time.Microsecond / 2
	}
	return n
}

func (n *sdnotify) send(state string) {
	if n.conn != nil {
		_, _ = n.conn.Write([]byte(state))
	}
}

// alive: the serve loop went round; WATCHDOG=1 every half the timeout.
func (n *sdnotify) alive(now time.Time) {
	if n.conn != nil && n.every > 0 && now.Sub(n.last) >= n.every {
		n.send("WATCHDOG=1")
		n.last = now
	}
}
