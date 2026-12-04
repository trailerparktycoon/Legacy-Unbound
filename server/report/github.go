package main

// New issues on the public repo, by polling GitHub's API without a token
// (60 requests an hour allowed; every 10 minutes is 6). Issues created
// before the service first started, pull requests, and numbers at or below
// the last one seen don't count. Trouble (no repo yet, private, rate
// limited) is logged once and tried again next time.

import (
	"encoding/json"
	"fmt"
	"io"
	"log"
	"net/http"
	"net/url"
	"strconv"
	"time"
)

// Poller asks GitHub for new issues.
type Poller struct {
	API    string // https://api.github.com
	Repo   string // owner/name
	Client *http.Client
	Alert  *Alerter
	Now    func() time.Time

	notBefore time.Time // rate limited until
	problem   string    // the last trouble logged
}

type ghIssue struct {
	Number      int             `json:"number"`
	Title       string          `json:"title"`
	CreatedAt   time.Time       `json:"created_at"`
	PullRequest json.RawMessage `json:"pull_request"`
}

// IssueLink is an issue's page on GitHub.
func (p *Poller) IssueLink(n int) string {
	return fmt.Sprintf("https://github.com/%s/issues/%d", p.Repo, n)
}

func (p *Poller) trouble(s string) {
	if s != p.problem {
		if s == "" {
			log.Printf("gdl-report: GitHub answers again")
		} else {
			log.Printf("gdl-report: GitHub: %s (trying again later)", s)
		}
		p.problem = s
	}
}

// Poll asks once and hands new issues to the alerter. It returns how many.
func (p *Poller) Poll() int {
	now := p.Now()
	if now.Before(p.notBefore) {
		return 0
	}
	last, since := p.Alert.Seen()
	q := url.Values{"state": {"all"}, "since": {since.UTC().Format(time.RFC3339)}, "per_page": {"50"},
		"sort": {"created"}, "direction": {"desc"}}
	req, err := http.NewRequest("GET", p.API+"/repos/"+p.Repo+"/issues?"+q.Encode(), nil)
	if err != nil {
		p.trouble(err.Error())
		return 0
	}
	req.Header.Set("User-Agent", "legacy-unbound-report-service")
	req.Header.Set("Accept", "application/vnd.github+json")
	req.Header.Set("X-GitHub-Api-Version", "2022-11-28")
	resp, err := p.Client.Do(req)
	if err != nil {
		p.trouble("no answer")
		return 0
	}
	defer resp.Body.Close()
	limited := resp.StatusCode == 429 || (resp.StatusCode == 403 && resp.Header.Get("X-RateLimit-Remaining") == "0")
	switch {
	case limited:
		p.notBefore = now.Add(retryAfter(resp, now))
		p.trouble("rate limited")
		return 0
	case resp.StatusCode == 404:
		p.trouble("the repo isn't there (yet)")
		return 0
	case resp.StatusCode == 401 || resp.StatusCode == 403:
		p.trouble("the repo is private or the API refused")
		return 0
	case resp.StatusCode != 200:
		p.trouble(fmt.Sprintf("HTTP %d", resp.StatusCode))
		return 0
	}
	var list []ghIssue
	if err := json.NewDecoder(io.LimitReader(resp.Body, 4<<20)).Decode(&list); err != nil {
		p.trouble("an answer that isn't an issue list")
		return 0
	}
	p.trouble("")
	var items []Item
	newLast, newSince := last, since
	// Oldest first, so the digest's newest are the newest.
	for i := len(list) - 1; i >= 0; i-- {
		is := list[i]
		if len(is.PullRequest) > 0 && string(is.PullRequest) != "null" {
			continue
		}
		if is.Number <= last || is.CreatedAt.Before(since) {
			continue
		}
		items = append(items, Item{Kind: "issue", Order: is.CreatedAt, Link: p.IssueLink(is.Number),
			Text: fmt.Sprintf("issue #%d: %s", is.Number, cleanTitle(is.Title))})
		if is.Number > newLast {
			newLast = is.Number
		}
		if is.CreatedAt.After(newSince) {
			newSince = is.CreatedAt
		}
	}
	if len(items) > 0 {
		p.Alert.Issues(items, newLast, newSince)
	}
	return len(items)
}

// retryAfter: how long GitHub asks to wait, loosely: between a minute and an hour.
func retryAfter(resp *http.Response, now time.Time) time.Duration {
	d := 10 * time.Minute
	if s, err := strconv.Atoi(resp.Header.Get("Retry-After")); err == nil && s > 0 {
		d = time.Duration(s) * time.Second
	} else if r, err := strconv.ParseInt(resp.Header.Get("X-RateLimit-Reset"), 10, 64); err == nil {
		d = time.Unix(r, 0).Sub(now)
	}
	if d < time.Minute {
		d = time.Minute
	}
	if d > time.Hour {
		d = time.Hour
	}
	return d
}
