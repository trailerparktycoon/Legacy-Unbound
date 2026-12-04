package main

import (
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"sort"
	"strings"
	"sync/atomic"
	"testing"
	"time"
)

func newAlerter(t *testing.T, dir string, clk *clock) *Alerter {
	t.Helper()
	a, err := LoadAlerter(filepath.Join(dir, "alerts.json"), filepath.Join(dir, "outbox"), clk.now)
	if err != nil {
		t.Fatal(err)
	}
	return a
}

// outbox reads the messages written, oldest first, and empties it (as
// report_notify.py does).
func outbox(t *testing.T, dir string) []Message {
	t.Helper()
	ents, _ := os.ReadDir(filepath.Join(dir, "outbox"))
	var names []string
	for _, e := range ents {
		names = append(names, e.Name())
	}
	sort.Strings(names)
	var out []Message
	for _, n := range names {
		if !strings.HasSuffix(n, ".json") || strings.HasPrefix(n, ".") {
			t.Fatalf("stray outbox file %s", n)
		}
		p := filepath.Join(dir, "outbox", n)
		b, _ := os.ReadFile(p)
		var m Message
		if err := json.Unmarshal(b, &m); err != nil {
			t.Fatal(err)
		}
		out = append(out, m)
		_ = os.Remove(p)
	}
	return out
}

func issue(n int, title string) Item {
	return Item{Kind: "issue", Text: fmt.Sprintf("issue #%d: %s", n, title),
		Link: fmt.Sprintf("https://github.com/trailerparktycoon/Legacy-Unbound/issues/%d", n)}
}

func TestAlertCooldown(t *testing.T) {
	dir := t.TempDir()
	clk := &clock{t: t0}
	a := newAlerter(t, dir, clk)
	// The first goes at once.
	a.Report("LU-AAAAA-AAAAA", "switch", "1.0.0", 3000)
	ms := outbox(t, dir)
	if len(ms) != 1 || !strings.Contains(ms[0].Title, "LU-AAAAA-AAAAA") || !strings.Contains(ms[0].Body, "switch") ||
		!strings.Contains(ms[0].Body, "1.0.0") {
		t.Fatalf("first alert %+v", ms)
	}
	// Within the hour: held.
	clk.add(10 * time.Minute)
	a.Issues([]Item{issue(7, "Crash on level 2")}, 7, t0)
	for i := 0; i < 6; i++ {
		clk.add(time.Minute)
		a.Report(fmt.Sprintf("LU-BBBBB-0000%d", i), "windows", "1.2.3", 100)
	}
	a.Tick()
	if ms := outbox(t, dir); len(ms) != 0 {
		t.Fatalf("sent inside the window: %+v", ms)
	}
	// At the window's end: one digest with the counts and the newest five.
	clk.add(45 * time.Minute)
	a.Tick()
	ms = outbox(t, dir)
	if len(ms) != 1 {
		t.Fatalf("digest: %+v", ms)
	}
	d := ms[0]
	if !strings.Contains(d.Title, "1 new issue, 6 private reports") {
		t.Fatalf("digest title %q", d.Title)
	}
	if !strings.Contains(d.Body, "LU-BBBBB-00005") || !strings.Contains(d.Body, "LU-BBBBB-00001") ||
		strings.Contains(d.Body, "LU-BBBBB-00000") || strings.Contains(d.Body, "issue #7") {
		t.Fatalf("digest body keeps the newest five: %s", d.Body)
	}
	if strings.Index(d.Body, "00005") > strings.Index(d.Body, "00001") {
		t.Fatalf("digest not newest first: %s", d.Body)
	}
	// A new window began at the digest; one more item is held, then sent.
	clk.add(30 * time.Minute)
	a.Issues([]Item{issue(8, "Sound stutters")}, 8, t0)
	if ms := outbox(t, dir); len(ms) != 0 {
		t.Fatalf("sent inside the second window: %+v", ms)
	}
	clk.add(30 * time.Minute)
	a.Tick()
	ms = outbox(t, dir)
	if len(ms) != 1 || !strings.Contains(ms[0].Title, "1 new issue, 0 private reports") ||
		!strings.Contains(ms[0].Body, "issues/8") {
		t.Fatalf("second digest %+v", ms)
	}
	// An empty window sends nothing, and after it the next item is at once.
	clk.add(61 * time.Minute)
	a.Tick()
	if ms := outbox(t, dir); len(ms) != 0 {
		t.Fatalf("empty window sent %+v", ms)
	}
	if !a.State().WindowStart.IsZero() {
		t.Fatal("still in a window after an empty one")
	}
	clk.add(5 * time.Hour)
	a.Issues([]Item{issue(9, "Hi")}, 9, t0)
	ms = outbox(t, dir)
	if len(ms) != 1 || !strings.Contains(ms[0].Title, "issue #9: Hi") || !strings.Contains(ms[0].Body, "issues/9") {
		t.Fatalf("after quiet %+v", ms)
	}
}

func TestAlertMissedTick(t *testing.T) {
	// No tick at the window's end (the service was busy or down): the next
	// item flushes the old window first.
	dir := t.TempDir()
	clk := &clock{t: t0}
	a := newAlerter(t, dir, clk)
	a.Report("LU-AAAAA-AAAAA", "mac", "1.0", 1)
	clk.add(time.Minute)
	a.Report("LU-AAAAA-AAAAB", "mac", "1.0", 1)
	clk.add(2 * time.Hour)
	a.Report("LU-AAAAA-AAAAC", "mac", "1.0", 1)
	ms := outbox(t, dir)
	if len(ms) != 2 || !strings.Contains(ms[1].Title, "1 private report") {
		t.Fatalf("%+v", ms)
	}
	if st := a.State(); st.PendingReports != 1 {
		t.Fatalf("pending %d", st.PendingReports)
	}
}

func TestAlertRestart(t *testing.T) {
	dir := t.TempDir()
	clk := &clock{t: t0}
	a := newAlerter(t, dir, clk)
	a.Report("LU-AAAAA-AAAAA", "linux", "1.0", 1)
	clk.add(time.Minute)
	a.Report("LU-AAAAA-AAAAB", "linux", "1.0", 1)
	a.Issues([]Item{issue(3, "x")}, 3, t0.Add(time.Minute))
	if ms := outbox(t, dir); len(ms) != 1 {
		t.Fatalf("%+v", ms)
	}
	// Restart: nothing is sent again, and what was held still is.
	clk.add(time.Minute)
	b := newAlerter(t, dir, clk)
	b.Tick()
	if ms := outbox(t, dir); len(ms) != 0 {
		t.Fatalf("restart alerted again: %+v", ms)
	}
	if last, since := b.Seen(); last != 3 || !since.Equal(t0.Add(time.Minute)) {
		t.Fatalf("cursor %d %v", last, since)
	}
	clk.add(time.Hour)
	b.Tick()
	ms := outbox(t, dir)
	if len(ms) != 1 || !strings.Contains(ms[0].Title, "1 new issue, 1 private report") ||
		!strings.Contains(ms[0].Body, "LU-AAAAA-AAAAB") {
		t.Fatalf("held items lost on restart: %+v", ms)
	}
	// The state file is whole JSON and holds no temp leftovers.
	ents, _ := os.ReadDir(dir)
	for _, e := range ents {
		if strings.HasSuffix(e.Name(), ".tmp") {
			t.Fatalf("leftover %s", e.Name())
		}
	}
}

func TestAbuseWarning(t *testing.T) {
	dir := t.TempDir()
	clk := &clock{t: t0}
	a := newAlerter(t, dir, clk)
	a.AbuseDay = func() int { return 5 }
	for i := 0; i < 8; i++ {
		a.Report(fmt.Sprintf("LU-AAAAA-0000%d", i), "windows", "1.0", 1)
	}
	ms := outbox(t, dir)
	// The first report, then the warning past 5, which ignores the window.
	if len(ms) != 2 || !strings.Contains(ms[1].Title, "more than 5 reports today") {
		t.Fatalf("%+v", ms)
	}
	for _, m := range ms {
		if strings.Contains(m.Body, "192.") {
			t.Fatal("an address in an alert")
		}
	}
	// Once a day: the rest of the day, and after a restart, no more.
	clk.add(time.Hour)
	b := newAlerter(t, dir, clk)
	b.AbuseDay = func() int { return 5 }
	b.Report("LU-AAAAA-AAAAX", "windows", "1.0", 1)
	if ms := outbox(t, dir); len(ms) != 1 || strings.Contains(ms[0].Title, "more than") {
		t.Fatalf("second warning the same day: %+v", ms)
	}
	// The next UTC day counts again.
	clk.add(12 * time.Hour)
	b.Tick()
	outbox(t, dir)
	for i := 0; i < 6; i++ {
		b.Report(fmt.Sprintf("LU-CCCCC-0000%d", i), "windows", "1.0", 1)
	}
	n := 0
	for _, m := range outbox(t, dir) {
		if strings.Contains(m.Title, "more than 5") {
			n++
		}
	}
	if n != 1 {
		t.Fatalf("%d warnings the next day", n)
	}
}

func TestCleanTitle(t *testing.T) {
	if got := cleanTitle("a\nb\x1b[1m\tc "); got != "a b [1m c" {
		t.Fatalf("%q", got)
	}
	long := cleanTitle(strings.Repeat("é", 300))
	if !strings.HasSuffix(long, "...") || len([]rune(long)) != titleLen+3 {
		t.Fatalf("%d runes", len([]rune(long)))
	}
}

type fakeGitHub struct {
	status  atomic.Int32
	headers map[string]string
	issues  []map[string]any
	calls   atomic.Int32
	lastQ   atomic.Value
}

func (f *fakeGitHub) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	f.calls.Add(1)
	f.lastQ.Store(r.URL.RawQuery)
	if r.URL.Path != "/repos/trailerparktycoon/Legacy-Unbound/issues" || r.Header.Get("User-Agent") == "" ||
		r.Header.Get("Accept") != "application/vnd.github+json" {
		w.WriteHeader(400)
		return
	}
	for k, v := range f.headers {
		w.Header().Set(k, v)
	}
	if s := f.status.Load(); s != 200 {
		w.WriteHeader(int(s))
		return
	}
	since, _ := time.Parse(time.RFC3339, r.URL.Query().Get("since"))
	var out []map[string]any
	for i := len(f.issues) - 1; i >= 0; i-- { // newest first, as asked
		is := f.issues[i]
		if !is["updated_at"].(time.Time).Before(since) {
			out = append(out, is)
		}
	}
	_ = json.NewEncoder(w).Encode(out)
}

func (f *fakeGitHub) add(n int, title string, created time.Time, pr bool) {
	is := map[string]any{"number": n, "title": title, "created_at": created, "updated_at": created}
	if pr {
		is["pull_request"] = map[string]any{"url": "x"}
	}
	f.issues = append(f.issues, is)
}

func TestGitHubPoller(t *testing.T) {
	dir := t.TempDir()
	clk := &clock{t: t0}
	a := newAlerter(t, dir, clk)
	gh := &fakeGitHub{}
	gh.status.Store(200)
	srv := httptest.NewServer(gh)
	defer srv.Close()
	p := &Poller{API: srv.URL, Repo: "trailerparktycoon/Legacy-Unbound", Client: srv.Client(), Alert: a, Now: clk.now}

	// Issues from before the service's first start don't count, even
	// when they change later.
	gh.add(1, "old one", t0.Add(-time.Hour), false)
	gh.issues[0]["updated_at"] = t0.Add(time.Minute)
	gh.add(2, "a PR", t0.Add(time.Minute), true)
	gh.add(3, "New crash", t0.Add(2*time.Minute), false)
	gh.add(4, "Second\nproblem", t0.Add(3*time.Minute), false)
	clk.add(10 * time.Minute)
	if n := p.Poll(); n != 2 {
		t.Fatalf("first poll: %d new", n)
	}
	q, _ := gh.lastQ.Load().(string)
	if !strings.Contains(q, "state=all") || !strings.Contains(q, "per_page=50") || !strings.Contains(q, "since=2026-11-28T12%3A00%3A00Z") {
		t.Fatalf("query %s", q)
	}
	ms := outbox(t, dir)
	if len(ms) != 1 || !strings.Contains(ms[0].Title, "issue #3: New crash") ||
		!strings.Contains(ms[0].Body, "https://github.com/trailerparktycoon/Legacy-Unbound/issues/3") {
		t.Fatalf("%+v", ms)
	}
	// Polling again finds nothing new: no double counting.
	clk.add(10 * time.Minute)
	if n := p.Poll(); n != 0 {
		t.Fatalf("second poll: %d", n)
	}
	gh.issues[2]["updated_at"] = clk.now() // a comment on #3
	gh.add(5, "Third", clk.now(), false)
	if n := p.Poll(); n != 1 {
		t.Fatalf("third poll: %d", n)
	}
	clk.add(time.Hour)
	a.Tick()
	ms = outbox(t, dir)
	if len(ms) != 1 || !strings.Contains(ms[0].Title, "2 new issues, 0 private reports") ||
		!strings.Contains(ms[0].Body, "issue #5: Third") || !strings.Contains(ms[0].Body, "issue #4: Second problem") {
		t.Fatalf("digest %+v", ms)
	}
	if last, _ := a.Seen(); last != 5 {
		t.Fatalf("last %d", last)
	}
	// The cursor survives a restart.
	b := newAlerter(t, dir, clk)
	p.Alert = b
	if n := p.Poll(); n != 0 {
		t.Fatalf("after a restart: %d", n)
	}
}

func TestGitHubTrouble(t *testing.T) {
	dir := t.TempDir()
	clk := &clock{t: t0}
	a := newAlerter(t, dir, clk)
	gh := &fakeGitHub{}
	srv := httptest.NewServer(gh)
	defer srv.Close()
	p := &Poller{API: srv.URL, Repo: "trailerparktycoon/Legacy-Unbound", Client: srv.Client(), Alert: a, Now: clk.now}
	for _, s := range []int32{404, 401, 403, 500} {
		gh.status.Store(s)
		if n := p.Poll(); n != 0 || p.problem == "" {
			t.Fatalf("%d: %d new, problem %q", s, n, p.problem)
		}
	}
	// Rate limited: no requests until the reset.
	gh.status.Store(403)
	gh.headers = map[string]string{"X-RateLimit-Remaining": "0",
		"X-RateLimit-Reset": fmt.Sprint(clk.now().Add(30 * time.Minute).Unix())}
	p.Poll()
	if p.problem != "rate limited" {
		t.Fatalf("problem %q", p.problem)
	}
	before := gh.calls.Load()
	clk.add(20 * time.Minute)
	p.Poll()
	if gh.calls.Load() != before {
		t.Fatal("asked again while rate limited")
	}
	gh.headers = map[string]string{"Retry-After": "120"}
	gh.status.Store(429)
	clk.add(11 * time.Minute)
	p.Poll()
	if gh.calls.Load() != before+1 || !p.notBefore.Equal(clk.now().Add(2*time.Minute)) {
		t.Fatalf("429: calls %d, wait until %v", gh.calls.Load()-before, p.notBefore)
	}
	// And then it answers again.
	gh.headers = nil
	gh.status.Store(200)
	gh.add(1, "first", clk.now(), false)
	clk.add(3 * time.Minute)
	if n := p.Poll(); n != 1 || p.problem != "" {
		t.Fatalf("recovered: %d, %q", n, p.problem)
	}
	if ms := outbox(t, dir); len(ms) != 1 {
		t.Fatalf("%+v", ms)
	}
}
