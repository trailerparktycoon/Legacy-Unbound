// gdl-report: the problem report service for Legacy Unbound. The game and
// the launcher send a report bundle (bundle.go) here over HTTPS (Caddy in
// front, server/deploy/Caddyfile); it is checked, stored privately for 9
// days (store.go; with the VM's 3 weeks of backups, 30 days in all) and
// the maintainer gets a mail (alert.go). Separate from the relay. Logs
// carry report codes and counts, never addresses.
//
//	gdl-report                          serve on 127.0.0.1:8475
//	gdl-report -prune                   delete reports older than -keep-days, then exit
//
// The config file (-config) is re-read on SIGHUP and every minute:
//
//	{"enabled": true, "digest_minutes": 60, "abuse_per_day": 100, "github": true}
//
// enabled false turns both endpoints off (503); so does stopping the unit.
package main

import (
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"os/signal"
	"path/filepath"
	"sync"
	"syscall"
	"time"
)

// Config is the config file. Keys left out keep their defaults.
type Config struct {
	Enabled       bool `json:"enabled"`
	DigestMinutes int  `json:"digest_minutes"`
	AbusePerDay   int  `json:"abuse_per_day"`
	GitHub        bool `json:"github"`
}

// DefaultConfig: on, hourly digests, warn past 100 a day, poll GitHub.
func DefaultConfig() Config {
	return Config{Enabled: true, DigestMinutes: 60, AbusePerDay: 100, GitHub: true}
}

// LoadConfig reads path; a missing file is the defaults.
func LoadConfig(path string) (Config, error) {
	c := DefaultConfig()
	if path == "" {
		return c, nil
	}
	b, err := os.ReadFile(path)
	if os.IsNotExist(err) {
		return c, nil
	}
	if err != nil {
		return c, err
	}
	if err := json.Unmarshal(b, &c); err != nil {
		return DefaultConfig(), err
	}
	if c.DigestMinutes < 1 {
		c.DigestMinutes = 1
	}
	if c.AbusePerDay < 1 {
		c.AbusePerDay = 1
	}
	return c, nil
}

func main() {
	listen := flag.String("listen", "127.0.0.1:8475", "TCP address to serve HTTP on (Caddy in front)")
	state := flag.String("state", "/var/lib/gdl-report", "folder for the reports, the outbox and the alert state")
	dir := flag.String("dir", "", "folder for the reports (empty: <-state>/reports)")
	cfgPath := flag.String("config", "/etc/gdl-report/config.json", "the config file (missing: the defaults)")
	capGB := flag.Float64("cap-gb", 2, "GB of reports stored at most; past it new ones are refused (0: no cap)")
	prune := flag.Bool("prune", false, "delete reports older than -keep-days, then exit")
	keepDays := flag.Int("keep-days", 9, "days a report is kept (plus 21 in the VM's backups: 30 in all)")
	ghAPI := flag.String("github-api", "https://api.github.com", "GitHub's API")
	ghRepo := flag.String("github-repo", "trailerparktycoon/Legacy-Unbound", "the repo whose new issues alert")
	ghEvery := flag.Duration("github-every", 10*time.Minute, "how often to ask GitHub for new issues")
	lim := DefaultLimits()
	flag.IntVar(&lim.Bits, "bits", lim.Bits, "proof-of-work leading zero bits")
	flag.DurationVar(&lim.ChallengeTTL, "challenge-ttl", lim.ChallengeTTL, "how long a challenge stays good")
	flag.IntVar(&lim.MaxChallenges, "max-challenges", lim.MaxChallenges, "challenges outstanding at once")
	flag.IntVar(&lim.ChallengesHour, "challenges-per-hour", lim.ChallengesHour, "challenges an address may ask for an hour")
	flag.IntVar(&lim.ReportsHour, "reports-per-hour", lim.ReportsHour, "reports an address may send an hour")
	flag.IntVar(&lim.ReportsDay, "reports-per-day", lim.ReportsDay, "reports an address may send a day")
	flag.IntVar(&lim.GlobalDay, "global-per-day", lim.GlobalDay, "reports accepted from everyone a UTC day")
	flag.IntVar(&lim.Uploads, "uploads", lim.Uploads, "uploads at once")
	flag.Parse()
	if *dir == "" {
		*dir = filepath.Join(*state, "reports")
	}
	keep := time.Duration(*keepDays) * 24 * time.Hour

	if *prune {
		n, err := Prune(*dir, keep, time.Now())
		if err != nil {
			log.Fatalf("gdl-report: prune: %v", err)
		}
		fmt.Printf("gdl-report: deleted %d reports older than %d days\n", n, *keepDays)
		return
	}

	cfg, err := LoadConfig(*cfgPath)
	if err != nil {
		log.Printf("gdl-report: the config file: %v (using the defaults)", err)
	}
	st, err := OpenStore(*dir, int64(*capGB*1e9))
	if err != nil {
		log.Fatalf("gdl-report: the report folder: %v", err)
	}
	al, err := LoadAlerter(filepath.Join(*state, "alerts.json"), filepath.Join(*state, "outbox"), time.Now)
	if err != nil {
		log.Fatalf("gdl-report: %v", err)
	}
	var cmu sync.Mutex
	current := func() Config { cmu.Lock(); defer cmu.Unlock(); return cfg }
	al.Window = func() time.Duration { return time.Duration(current().DigestMinutes) * time.Minute }
	al.AbuseDay = func() int { return current().AbusePerDay }
	s := NewServer(lim, st, al, time.Now)
	s.SetEnabled(cfg.Enabled)
	poll := &Poller{API: *ghAPI, Repo: *ghRepo, Client: &http.Client{Timeout: 20 * time.Second}, Alert: al, Now: time.Now}

	reload := func() {
		c, err := LoadConfig(*cfgPath)
		if err != nil {
			log.Printf("gdl-report: the config file: %v (keeping the last one)", err)
			return
		}
		cmu.Lock()
		changed := c != cfg
		cfg = c
		cmu.Unlock()
		s.SetEnabled(c.Enabled)
		if changed {
			log.Printf("gdl-report: config: enabled %v, digest every %d minutes, abuse warning past %d a day, "+
				"GitHub %v", c.Enabled, c.DigestMinutes, c.AbusePerDay, c.GitHub)
		}
	}
	hup := make(chan os.Signal, 1)
	signal.Notify(hup, syscall.SIGHUP)
	go func() {
		tick := time.NewTicker(5 * time.Second)
		lastMinute, lastPoll := time.Now(), time.Time{}
		for {
			select {
			case <-hup:
				reload()
			case now := <-tick.C:
				al.Tick()
				if now.Sub(lastMinute) >= time.Minute {
					reload()
					s.Sweep()
					if err := st.Recount(); err != nil {
						log.Printf("gdl-report: counting the store: %v", err)
					}
					lastMinute = now
				}
				if current().GitHub && *ghEvery > 0 && now.Sub(lastPoll) >= *ghEvery {
					if n := poll.Poll(); n > 0 {
						log.Printf("gdl-report: %d new GitHub issues", n)
					}
					lastPoll = now
				}
			}
		}
	}()

	hs := &http.Server{Addr: *listen, Handler: s, ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 20 * time.Second,
		WriteTimeout: 20 * time.Second, IdleTimeout: 30 * time.Second, MaxHeaderBytes: 8 << 10,
		ErrorLog: log.New(io.Discard, "", 0)} // net/http's own lines can name addresses
	log.Printf("gdl-report: serving on %s; enabled %v; %.1f MB of %.1f GB stored; limits: %d bits, %d reports an hour "+
		"and %d a day an address, %d a day in all, %d uploads at once", *listen, cfg.Enabled, float64(st.Used())/1e6, *capGB,
		lim.Bits, lim.ReportsHour, lim.ReportsDay, lim.GlobalDay, lim.Uploads)
	log.Fatal(hs.ListenAndServe())
}
