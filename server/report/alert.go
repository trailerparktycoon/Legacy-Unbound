package main

// What to tell the maintainer, and when. The service writes each alert as
// a file in the outbox; report_notify.py (gdl-report-notify.timer) sends
// them to the relay's Notifications topic, gdl-relay-alerts, by email.
//
// The first new item after a quiet spell goes out at once. Items in the
// next digest window (digest_minutes) are held; at the window's end one
// digest goes out if any came, and a new window starts; a window with none
// sends nothing and the next item counts as after a quiet spell again. So
// at most one mail per window, about 720 a month at the default hour plus
// the daily abuse warning: inside the 1,000 free mails Notifications gives.
//
// Alerts carry issue titles, report codes, platforms, versions, counts and
// links. Never addresses, descriptions or file contents.

import (
	"encoding/json"
	"fmt"
	"log"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

// Item is one new thing: a GitHub issue or a private report.
type Item struct {
	Kind  string    `json:"kind"` // "issue" or "report"
	Text  string    `json:"text"` // the alert line
	Link  string    `json:"link,omitempty"`
	Order time.Time `json:"at"`
}

// AlertState is kept on disk so a restart neither alerts again nor drops
// what is held.
type AlertState struct {
	WindowStart    time.Time         `json:"window_start"` // zero: quiet
	PendingIssues  int               `json:"pending_issues"`
	PendingReports int               `json:"pending_reports"`
	Pending        []Item            `json:"pending"` // the newest few, oldest first
	LastIssue      int               `json:"last_issue"`
	IssuesSince    time.Time         `json:"issues_since"` // issues created before this are old
	Day            string            `json:"day"`          // UTC day of DayReports
	DayReports     int               `json:"day_reports"`
	AbuseDay       string            `json:"abuse_day"`         // the day the abuse warning went
	Notices        map[string]string `json:"notices,omitempty"` // a notice's key: the UTC day it last went
	Seq            int64             `json:"seq"`
}

// Message is an outbox file.
type Message struct {
	Title string `json:"title"`
	Body  string `json:"body"`
}

const (
	keepNewest  = 5
	maxOutbox   = 200 // past this the notifier is broken; stop adding
	titleLen    = 120
	alertPrefix = "Legacy Unbound: "
)

// Alerter holds the state and writes the outbox.
type Alerter struct {
	StateFile string
	Outbox    string
	Now       func() time.Time
	Window    func() time.Duration // the config's digest_minutes
	AbuseDay  func() int           // reports a day past which the abuse warning goes

	mu sync.Mutex
	st AlertState
}

// LoadAlerter reads the state file (a missing one starts empty: GitHub
// issues count from now).
func LoadAlerter(stateFile, outbox string, now func() time.Time) (*Alerter, error) {
	a := &Alerter{StateFile: stateFile, Outbox: outbox, Now: now,
		Window: func() time.Duration { return time.Hour }, AbuseDay: func() int { return 100 }}
	if err := os.MkdirAll(outbox, 0o700); err != nil {
		return nil, err
	}
	b, err := os.ReadFile(stateFile)
	switch {
	case err == nil:
		if err := json.Unmarshal(b, &a.st); err != nil {
			return nil, fmt.Errorf("the alert state: %v", err)
		}
	case os.IsNotExist(err):
		a.st.IssuesSince = now().UTC().Truncate(time.Second)
		if err := a.save(); err != nil {
			return nil, err
		}
	default:
		return nil, err
	}
	return a, nil
}

// State is a copy of the state (tests).
func (a *Alerter) State() AlertState {
	a.mu.Lock()
	defer a.mu.Unlock()
	st := a.st
	st.Pending = append([]Item(nil), a.st.Pending...)
	return st
}

func (a *Alerter) save() error {
	b, err := json.MarshalIndent(&a.st, "", " ")
	if err != nil {
		return err
	}
	return writeAtomic(a.StateFile, append(b, '\n'))
}

func writeAtomic(path string, b []byte) error {
	tmp := filepath.Join(filepath.Dir(path), "."+filepath.Base(path)+".tmp")
	f, err := os.OpenFile(tmp, os.O_WRONLY|os.O_CREATE|os.O_TRUNC, 0o600)
	if err != nil {
		return err
	}
	if _, err = f.Write(b); err == nil {
		err = f.Sync()
	}
	if cerr := f.Close(); err == nil {
		err = cerr
	}
	if err == nil {
		err = os.Rename(tmp, path)
	}
	if err != nil {
		_ = os.Remove(tmp)
	}
	return err
}

// send writes one message to the outbox. The outbox file goes first, then
// the state: a crash between them can send a mail twice, never lose one.
func (a *Alerter) send(m Message) {
	if ents, err := os.ReadDir(a.Outbox); err == nil && len(ents) >= maxOutbox {
		log.Printf("gdl-report: the outbox has %d messages unsent; not adding more", len(ents))
		return
	}
	a.st.Seq++
	b, _ := json.Marshal(m)
	name := fmt.Sprintf("%s-%06d.json", a.Now().UTC().Format("20060102T150405Z"), a.st.Seq)
	if err := writeAtomic(filepath.Join(a.Outbox, name), append(b, '\n')); err != nil {
		log.Printf("gdl-report: writing an alert: %v", err)
	}
}

func (a *Alerter) commit() {
	if err := a.save(); err != nil {
		log.Printf("gdl-report: saving the alert state: %v", err)
	}
}

// Report: a private report was stored.
func (a *Alerter) Report(code, platform, version string, size int64) {
	a.mu.Lock()
	defer a.mu.Unlock()
	now := a.Now()
	day := now.UTC().Format("2006-01-02")
	if a.st.Day != day {
		a.st.Day, a.st.DayReports = day, 0
	}
	a.st.DayReports++
	if a.st.DayReports > a.AbuseDay() && a.st.AbuseDay != day {
		a.st.AbuseDay = day
		a.send(Message{Title: alertPrefix + fmt.Sprintf("more than %d reports today", a.AbuseDay()),
			Body: fmt.Sprintf("The report service has accepted more than %d reports today (UTC). If it is "+
				"abuse, turn reports off: \"enabled\": false in /etc/gdl-report/config.json and "+
				"systemctl reload gdl-report, or systemctl stop gdl-report.", a.AbuseDay())})
	}
	a.add(Item{Kind: "report", Order: now,
		Text: fmt.Sprintf("private report %s: %s, version %s, %d KB", code, platform, version, (size+1023)/1024)})
	a.commit()
}

// Notice sends a warning at once, at most once a UTC day for its key (the
// cross-save caps, sync.go, and a full report store, server.go).
func (a *Alerter) Notice(key, title, body string) {
	a.mu.Lock()
	defer a.mu.Unlock()
	day := a.Now().UTC().Format("2006-01-02")
	if a.st.Notices == nil {
		a.st.Notices = map[string]string{}
	}
	if a.st.Notices[key] == day {
		return
	}
	a.st.Notices[key] = day
	a.send(Message{Title: title, Body: body})
	a.commit()
}

// Issues: new GitHub issues, oldest first. last is the highest issue
// number seen and since the newest creation time.
func (a *Alerter) Issues(items []Item, last int, since time.Time) {
	a.mu.Lock()
	defer a.mu.Unlock()
	for _, it := range items {
		a.add(it)
	}
	if last > a.st.LastIssue {
		a.st.LastIssue = last
	}
	if since.After(a.st.IssuesSince) {
		a.st.IssuesSince = since
	}
	a.commit()
}

// Seen: the GitHub poller's cursor.
func (a *Alerter) Seen() (last int, since time.Time) {
	a.mu.Lock()
	defer a.mu.Unlock()
	return a.st.LastIssue, a.st.IssuesSince
}

func (a *Alerter) add(it Item) {
	now := a.Now()
	a.flush(now)
	if a.st.WindowStart.IsZero() {
		a.st.WindowStart = now
		m := Message{Title: alertPrefix + it.Text, Body: it.Text}
		if it.Link != "" {
			m.Body += "\n" + it.Link
		}
		if it.Kind == "report" {
			m.Body += "\nFetch it with server/deploy/report_get.py and the code."
		}
		a.send(m)
		return
	}
	if it.Kind == "issue" {
		a.st.PendingIssues++
	} else {
		a.st.PendingReports++
	}
	a.st.Pending = append(a.st.Pending, it)
	if len(a.st.Pending) > keepNewest {
		a.st.Pending = a.st.Pending[len(a.st.Pending)-keepNewest:]
	}
}

// Tick ends the window when its time is up (main.go calls it every few
// seconds).
func (a *Alerter) Tick() {
	a.mu.Lock()
	defer a.mu.Unlock()
	if a.flush(a.Now()) {
		a.commit()
	}
}

// flush ends a window that is over: a digest if anything came, else quiet.
func (a *Alerter) flush(now time.Time) bool {
	if a.st.WindowStart.IsZero() || now.Sub(a.st.WindowStart) < a.Window() {
		return false
	}
	ni, nr := a.st.PendingIssues, a.st.PendingReports
	if ni+nr == 0 {
		a.st.WindowStart = time.Time{}
		return true
	}
	head := fmt.Sprintf("%s, %s", plural(ni, "new issue", "new issues"), plural(nr, "private report", "private reports"))
	var body strings.Builder
	fmt.Fprintf(&body, "In the last %d minutes: %s.\n\nThe newest:\n", int(now.Sub(a.st.WindowStart).Minutes()), head)
	for i := len(a.st.Pending) - 1; i >= 0; i-- {
		it := a.st.Pending[i]
		body.WriteString("- " + it.Text)
		if it.Link != "" {
			body.WriteString(" " + it.Link)
		}
		body.WriteString("\n")
	}
	a.send(Message{Title: alertPrefix + head, Body: body.String()})
	a.st.WindowStart = now
	a.st.PendingIssues, a.st.PendingReports, a.st.Pending = 0, 0, nil
	return true
}

func plural(n int, one, many string) string {
	if n == 1 {
		return "1 " + one
	}
	return fmt.Sprintf("%d %s", n, many)
}

// cleanTitle: an issue title as one plain line of at most titleLen
// characters.
func cleanTitle(s string) string {
	var b strings.Builder
	n := 0
	for _, r := range strings.ToValidUTF8(s, "?") {
		if r < 0x20 || r == 0x7f || (r >= 0x80 && r < 0xa0) {
			r = ' '
		}
		if n == titleLen {
			b.WriteString("...")
			break
		}
		b.WriteRune(r)
		n++
	}
	return strings.TrimSpace(b.String())
}
