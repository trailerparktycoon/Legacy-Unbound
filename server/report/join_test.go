package main

import (
	"crypto/sha256"
	"encoding/base64"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
)

func TestJoinCode(t *testing.T) {
	for path, want := range map[string]string{
		"/join/ABC234":    "ABC234",
		"/join/abc234/":   "ABC234",
		"/join/ABC234//":  "",
		"/join/ABC23":     "",
		"/join/ABC2345":   "",
		"/join/ABCDE1":    "", // 1 isn't a code letter
		"/join/ABCDEO":    "", // nor O
		"/join/AB<CD>":    "",
		"/join/":          "",
		"/join/ABC234?x":  "", // a query never reaches the path, but not as a code either
		"/joinABC234":     "",
		"/v1/join/ABC234": "",
	} {
		if got := joinCode(path); got != want {
			t.Errorf("joinCode(%q) = %q, want %q", path, got, want)
		}
	}
}

func TestJoinPage(t *testing.T) {
	r := newRig(t, testLimits(), 1<<20)
	r.s.SetEnabled(false) // invite links work while reports are off
	get := func(method, path string) *httptest.ResponseRecorder {
		w := httptest.NewRecorder()
		r.s.ServeHTTP(w, httptest.NewRequest(method, path, nil))
		return w
	}
	w := get(http.MethodGet, "/join/k7qx2m")
	body := w.Body.String()
	if w.Code != 200 || !strings.HasPrefix(w.Header().Get("Content-Type"), "text/html") {
		t.Fatalf("status %d, type %q", w.Code, w.Header().Get("Content-Type"))
	}
	for _, want := range []string{`href="legacy-unbound://join/K7QX2M"`, `<span>K7QX2M</span>`, `data-code="K7QX2M"`,
		"Join online", "<script>" + joinScript + "</script>"} {
		if !strings.Contains(body, want) {
			t.Errorf("the page has no %q", want)
		}
	}
	// The script runs by its hash: the page's script is exactly it.
	h := sha256.Sum256([]byte(joinScript))
	csp := w.Header().Get("Content-Security-Policy")
	if !strings.Contains(csp, "'sha256-"+base64.StdEncoding.EncodeToString(h[:])+"'") ||
		!strings.Contains(csp, "default-src 'none'") {
		t.Errorf("CSP %q", csp)
	}
	if w.Header().Get("X-Content-Type-Options") != "nosniff" || w.Header().Get("Referrer-Policy") != "no-referrer" {
		t.Error("missing nosniff or no-referrer")
	}
	if w = get(http.MethodHead, "/join/K7QX2M"); w.Code != 200 || w.Body.Len() != 0 {
		t.Errorf("HEAD: %d, %d bytes", w.Code, w.Body.Len())
	}
	for _, bad := range []string{"/join/K7QX2", "/join/%3Cscript%3E", "/join/K7QX2M/x"} {
		if w = get(http.MethodGet, bad); w.Code != 404 || strings.Contains(w.Body.String(), "<") {
			t.Errorf("%s: %d %q", bad, w.Code, w.Body.String())
		}
	}
	if w = get(http.MethodPost, "/join/K7QX2M"); w.Code != 404 {
		t.Errorf("POST: %d", w.Code)
	}
}
