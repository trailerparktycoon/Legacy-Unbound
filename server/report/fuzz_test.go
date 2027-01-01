package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
	"time"
	"unicode/utf8"
)

func FuzzNormCode(f *testing.F) {
	for _, s := range []string{"k7qm-3xra", " K7QM 3XRO ", "LLII0000", "K7QM-3XRé", "", "--", "ſſſſſſſſ", "K7QM3XRA\x00"} {
		f.Add(s, uint8(8))
		f.Add(s, uint8(20))
	}
	f.Fuzz(func(t *testing.T, s string, k uint8) {
		n := int(k)
		got := NormCode(s, n)
		if got == "" {
			return
		}
		if len(got) != n || strings.Trim(got, CodeAlphabet) != "" {
			t.Fatalf("NormCode(%q, %d) = %q", s, n, got)
		}
		// Typed as it is shown, or in small letters, it reads the same.
		for _, again := range []string{got, strings.ToLower(got), got[:n/2] + "-" + got[n/2:] + " "} {
			if NormCode(again, n) != got {
				t.Fatalf("%q reads as %q, not %q", again, NormCode(again, n), got)
			}
		}
	})
}

func FuzzJoinCode(f *testing.F) {
	for _, s := range []string{"/join/ABC234", "/join/abc234/", "/join/ABC234//", "/join/AB<CD>", "/join/", "/join/ﬀAB", "/join/ıABCD"} {
		f.Add(s)
	}
	f.Fuzz(func(t *testing.T, path string) {
		code := joinCode(path)
		if code != "" && (len(code) != 6 || strings.Trim(code, codeAlphabet) != "" || joinCode("/join/"+code) != code) {
			t.Fatalf("joinCode(%q) = %q", path, code)
		}
		// The page shows the code or none of the path.
		w := httptest.NewRecorder()
		req := httptest.NewRequest("GET", "/", nil)
		req.URL.Path = path
		(&Server{}).join(w, req)
		if (w.Code == 200) != (code != "") || code == "" && strings.Contains(w.Body.String(), "<") {
			t.Fatalf("%q: %d %q", path, w.Code, w.Body)
		}
	})
}

func FuzzValidNonce(f *testing.F) {
	for _, s := range []string{"0", "18446744073709551615", "18446744073709551616", "00000000000000000001", "-1", "+5", "1e3", "", " 1", "٣"} {
		f.Add(s)
	}
	f.Fuzz(func(t *testing.T, s string) {
		_, err := strconv.ParseUint(s, 10, 64)
		if want := err == nil && len(s) <= 20; validNonce(s) != want {
			t.Fatalf("validNonce(%q) = %v", s, !want)
		}
	})
}

func FuzzClientAddr(f *testing.F) {
	for _, r := range []string{"192.0.2.1:5", "127.0.0.1:5", "[2001:db8::1]:5", "[::1]:5", "[::ffff:127.0.0.1]:5", "[fe80::1%lo]:5", "junk", ""} {
		for _, x := range []string{"", "198.51.100.7", "203.0.113.1, 198.51.100.7", "2001:db8:1:2:3:4:5:6", "::ffff:198.51.100.7", "fe80::1%eth0", "junk,"} {
			f.Add(r, x)
		}
	}
	f.Fuzz(func(t *testing.T, remote, xff string) {
		ask := func(xff string) netip.Addr {
			req := httptest.NewRequest("GET", "/", nil)
			req.RemoteAddr = remote
			if xff != "" {
				req.Header["X-Forwarded-For"] = []string{xff}
			}
			return ClientAddr(req)
		}
		a := ask(xff)
		if a.Is4In6() || a.Zone() != "" {
			t.Fatalf("%q %q: %v", remote, xff, a)
		}
		if a.Is6() && a != netip.PrefixFrom(a, 64).Masked().Addr() {
			t.Fatalf("%q %q: %v isn't a /64", remote, xff, a)
		}
		// The header counts only from the proxy on this machine.
		ap, err := netip.ParseAddrPort(remote)
		if (err != nil || !ap.Addr().Unmap().IsLoopback()) && a != ask("") {
			t.Fatalf("%q took its address from %q: %v", remote, xff, a)
		}
	})
}

func FuzzTextCheck(f *testing.F) {
	for _, s := range []string{"x€😀é y\r\n\t", "a\x00b", "a\x1bb", "cut \xe2\x82", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xc0\x80", "é\x85"} {
		f.Add([]byte(s), []byte{1, 2, 1})
		f.Add([]byte(s), []byte{0, 3})
	}
	f.Fuzz(func(t *testing.T, b, cuts []byte) {
		check := func(cuts []byte) bool {
			c := &textCheck{}
			rest := b
			for _, n := range append(cuts[:len(cuts):len(cuts)], 255) {
				k := min(int(n), len(rest))
				if n == 255 {
					k = len(rest)
				}
				if m, err := c.Write(rest[:k]); err != nil {
					return false
				} else if m != k {
					t.Fatalf("wrote %d of %d", m, k)
				}
				rest = rest[k:]
			}
			return c.Close() == nil
		}
		want := utf8.Valid(b) && !bytes.ContainsFunc(b, func(r rune) bool {
			return r < 0x20 && r != '\n' && r != '\r' && r != '\t'
		})
		if whole, split := check(nil), check(cuts); whole != want || split != want {
			t.Fatalf("%q: %v whole, %v cut at %v, want %v", b, whole, split, cuts, want)
		}
	})
}

// FuzzManifest: a manifest that passes says the same to a reader that takes
// the keys only as they are spelled.
func FuzzManifest(f *testing.F) {
	for _, s := range []string{`"os":"x","gpu":"y","description":"a\nb",`, `"PLATFORM":"linux",`, `"platform":"linux",`, `"x":{"a":1,"a":2},`, ""} {
		for _, file := range []string{`{"name":"gdl.log","size":1,"gz":2}`, `{"name":"gdl.log","Name":"gdl.ini","size":1,"gz":2}`,
			`{"name":"gdl.log","size":1,"gz":2,"g\u007a":3}`} {
			f.Add([]byte(`{"format":1,"version":"1.0","platform":"mac",` + s + `"files":[` + file + `]}`))
		}
	}
	f.Fuzz(func(t *testing.T, js []byte) {
		m, err := parseManifest(js)
		if err != nil {
			return
		}
		var top map[string]any
		if err := json.Unmarshal(js, &top); err != nil {
			t.Fatal(err)
		}
		files, _ := top["files"].([]any)
		if len(files) != len(m.Files) || top["format"] != 1.0 {
			t.Fatalf("%s: %d files, want %d", js, len(files), len(m.Files))
		}
		same := func(k string, got any, want string) {
			if s, _ := got.(string); s != want {
				t.Fatalf("%s: %s is %q to one reader, %q to another", js, k, want, s)
			}
		}
		same("version", top["version"], m.Version)
		same("platform", top["platform"], m.Platform)
		same("os", top["os"], m.OS)
		same("gpu", top["gpu"], m.GPU)
		same("description", top["description"], m.Description)
		for i, e := range files {
			e, _ := e.(map[string]any)
			same("name", e["name"], m.Files[i].Name)
			size, _ := e["size"].(float64)
			gz, _ := e["gz"].(float64)
			if int64(size) != m.Files[i].Size || int64(gz) != m.Files[i].GZ {
				t.Fatalf("%s: file %d is %+v", js, i, m.Files[i])
			}
		}
	})
}

// ---- runs of cross-save requests ----

// What the service should hold, kept beside it.
type (
	mKey struct {
		have    bool
		rev     int64
		body    []byte
		touched time.Time
		old     *mKey // set after a push that broke off: the revision its meta still has
	}
	mOnce struct {
		code    string
		body    []byte
		left    int
		expires time.Time
	}
	mPair struct {
		code, key string
		expires   time.Time
		used      bool
	}
)

type syncModel struct {
	*rig
	t     *testing.T
	tight bool // small limits: any request may be refused for them
	keys  [3]mKey
	once  []*mOnce
	pairs []*mPair
	n     int // steps so far
}

func modelKey(i int) string { return fmt.Sprintf("%019d%c", i, CodeAlphabet[10+i]) }

// is checks a status; with small limits a refusal for one is fine too, and
// the request then changed nothing.
func (m *syncModel) is(what string, st, want int) bool {
	m.t.Helper()
	if st == want {
		return true
	}
	if m.tight && (st == 429 || st == 503 || st == 507) {
		return false
	}
	m.t.Fatalf("step %d, %s: %d, want %d", m.n, what, st, want)
	return false
}

func (m *syncModel) from(b byte) string { return fmt.Sprintf("192.0.2.%d:1", b%8) }

// fresh: headers with a solved challenge, from an address of its own.
func (m *syncModel) fresh() map[string]string {
	return m.proofHdr(fmt.Sprintf("198.51.100.%d:1", m.n%250))
}

func (m *syncModel) key(i int) *mKey {
	k := &m.keys[i]
	at := k.touched
	if k.old != nil {
		at = k.old.touched
	}
	if k.have && m.clk.now().Sub(at) >= m.s.Sync.Lim.KeyTTL {
		*k = mKey{}
	}
	return k
}

func (m *syncModel) push(i int, from, how byte) {
	k := m.key(i)
	stored, metaRev := k.rev, k.rev // what a pull would give, and what the meta says
	if k.old != nil {
		metaRev = k.old.rev
	}
	want := []int64{stored, stored, stored, 0, stored - 1, stored + 1, metaRev}[how%7]
	if want < 0 {
		want = 0
	}
	body := lus(byte(m.n), int(how/7)%8)
	st, h, out := m.raw("PUT", "/v1/key/"+modelKey(i), m.from(from), map[string]string{"If-Match": strconv.FormatInt(want, 10)}, body)
	now := m.clk.now().UTC()
	switch {
	case !k.have && want != 0:
		m.is("a push over a revision of no key", st, 404)
	case want != stored && want != metaRev:
		if m.is("a stale push", st, 409) {
			if h["X-LU-Revision"] != strconv.FormatInt(stored, 10) || !bytes.Equal(out, k.body) {
				m.t.Fatalf("step %d: a stale push got revision %s, want %d", m.n, h["X-LU-Revision"], stored)
			}
			if k.old != nil {
				k.touched, k.old = k.old.touched, nil
			}
		}
	default:
		if m.is("a push", st, 200) {
			var ans struct{ Revision int64 }
			if json.Unmarshal(out, &ans) != nil || ans.Revision != want+1 || ans.Revision < stored {
				m.t.Fatalf("step %d: a push over %d (%d stored) got %s", m.n, want, stored, out)
			}
			*k = mKey{have: true, rev: ans.Revision, body: body, touched: now}
		} else if k.old != nil && want == stored && st == 429 {
			// It may have put the revision right before it was refused.
			if meta, ok := m.s.Sync.readMeta("keys", itemName("keys", modelKey(i))); ok && meta.Revision == stored {
				k.touched, k.old = k.old.touched, nil
			}
		}
	}
}

// breakOff makes a push whose data is written and whose meta is not.
func (m *syncModel) breakOff(i int, from byte) {
	k := *m.key(i)
	if !k.have || k.old != nil {
		return
	}
	_, mp := m.s.Sync.paths("keys", itemName("keys", modelKey(i)))
	meta, err := os.ReadFile(mp)
	if err != nil {
		m.t.Fatal(err)
	}
	m.push(i, from, 0)
	if now := m.key(i); now.rev == k.rev+1 {
		if err := os.WriteFile(mp, meta, 0o600); err != nil {
			m.t.Fatal(err)
		}
		now.old = &k
	}
}

func (m *syncModel) pull(i int, from byte) {
	k := m.key(i)
	st, h, out := m.raw("GET", "/v1/key/"+modelKey(i), m.from(from), nil, nil)
	if !k.have {
		m.is("a pull of no key", st, 404)
	} else if m.is("a pull", st, 200) {
		if h["X-LU-Revision"] != strconv.FormatInt(k.rev, 10) || !bytes.Equal(out, k.body) {
			m.t.Fatalf("step %d: a pull got revision %s, want %d, or other bytes", m.n, h["X-LU-Revision"], k.rev)
		}
		k.touched, k.old = m.clk.now(), nil
	}
}

func (m *syncModel) forget(i int, from byte) {
	k := m.key(i)
	st, _, _ := m.raw("DELETE", "/v1/key/"+modelKey(i), m.from(from), nil, nil)
	if !k.have {
		m.is("turning off no key", st, 404)
	} else if m.is("turning a key off", st, 204) {
		*k = mKey{}
	}
}

func (m *syncModel) upload(from byte) {
	body := lus(byte(m.n), int(from/8)%8)
	st, out := m.do("POST", "/v1/sync", m.from(from), m.fresh(), body)
	if m.is("an upload", st, 200) {
		m.once = append(m.once, &mOnce{out["code"].(string), body, m.s.Sync.Lim.OnceGets,
			m.clk.now().Add(m.s.Sync.Lim.OnceTTL)})
	}
}

func (m *syncModel) oneOff(method string, which, from byte) {
	o := &mOnce{code: "22222222"}
	if len(m.once) > 0 {
		o = m.once[int(which)%len(m.once)]
	}
	st, h, out := m.raw(method, "/v1/sync/"+strings.ToLower(o.code), m.from(from), nil, nil)
	switch {
	case o.left == 0 || !m.clk.now().Before(o.expires):
		m.is("a code that is gone", st, 404)
	case method == "DELETE":
		if m.is("deleting a code's saves", st, 204) {
			o.left = 0
		}
	case m.is("a download", st, 200):
		if o.left--; h["X-LU-Downloads-Left"] != strconv.Itoa(o.left) || !bytes.Equal(out, o.body) {
			m.t.Fatalf("step %d: a download with %s left, want %d, or other bytes", m.n, h["X-LU-Downloads-Left"], o.left)
		}
	}
}

func (m *syncModel) pair(i int, from byte) {
	k := m.key(i)
	js, _ := json.Marshal(map[string]string{"key": modelKey(i)})
	st, out := m.do("POST", "/v1/pair", m.from(from), m.fresh(), js)
	if !k.have {
		m.is("pairing no key", st, 404)
	} else if m.is("pairing", st, 200) {
		m.pairs = append(m.pairs, &mPair{out["code"].(string), modelKey(i), m.clk.now().Add(m.s.Sync.Lim.PairTTL), false})
	}
}

func (m *syncModel) paired(which, from byte) {
	p := &mPair{code: "22222222", used: true}
	if len(m.pairs) > 0 {
		p = m.pairs[int(which)%len(m.pairs)]
	}
	st, out := m.do("GET", "/v1/pair/"+Shown(p.code), m.from(from), nil, nil)
	if p.used || !m.clk.now().Before(p.expires) {
		m.is("a pairing code that is gone", st, 404)
	} else if m.is("a pairing code", st, 200) {
		if p.used = true; out["key"] != p.key {
			m.t.Fatalf("step %d: a pairing code gave %v, want %s", m.n, out["key"], p.key)
		}
	}
}

// junk: any method on any short path; it never works and never breaks.
func (m *syncModel) junk(from, a, b byte, rest []byte) {
	req := httptest.NewRequest([]string{"GET", "PUT", "POST", "DELETE", "HEAD", "PATCH"}[a%6], "/", bytes.NewReader(rest))
	req.URL.Path = []string{"/v1/sync/", "/v1/key/", "/v1/pair/", "/v1/sync", "/v1/key", "/v1/pair", "/v1/syncs"}[b%7] +
		string(rest[:min(len(rest), 7)])
	req.RemoteAddr = m.from(from)
	w := httptest.NewRecorder()
	m.s.ServeHTTP(w, req)
	if w.Code < 400 || w.Code == 500 {
		m.t.Fatalf("step %d: %s %q got %d", m.n, req.Method, req.URL.Path, w.Code)
	}
}

// counted checks the bytes counted against the files there.
func (m *syncModel) counted() {
	s := m.s.Sync
	if err := s.Recount(); err != nil {
		m.t.Fatal(err)
	}
	for i, kind := range []string{"once", "keys"} {
		var n int64
		files, _ := filepath.Glob(filepath.Join(s.Dir, kind, "*"))
		for _, f := range files {
			if strings.HasSuffix(f, ".tmp") {
				m.t.Fatalf("step %d: %s left behind", m.n, f)
			}
			fi, err := os.Stat(f)
			if err != nil {
				m.t.Fatal(err)
			}
			n += fi.Size()
		}
		if s.used[i] != n {
			m.t.Fatalf("step %d: %s: %d bytes counted, %d there", m.n, kind, s.used[i], n)
		}
	}
	if s.reading.n != 0 || s.sending.n != 0 || s.slow.waiting.Load() != 0 {
		m.t.Fatalf("step %d: places still taken", m.n)
	}
}

// FuzzSync runs cross-save requests in the order the input gives, against a
// clock it moves, and checks each answer against the model: a key or a code
// gives its own last bytes or nothing, a revision only goes up while its
// key lives, and the bytes counted are the ones on disk.
func FuzzSync(f *testing.F) {
	f.Add([]byte{0, 3, 0, 0, 0, 4, 0, 0, 0, 3, 0, 1, 3, 12, 0, 1, 0, 4, 0, 0, 0, 5, 0, 0, 0})
	f.Add([]byte{0, 0, 0, 0, 0, 1, 0, 1, 0, 2, 0, 1, 0, 1, 0, 1, 0, 9, 0, 0, 0})
	f.Add([]byte{0, 3, 1, 0, 0, 6, 1, 0, 0, 7, 0, 1, 0, 7, 0, 1, 0, 8, 0, 3, 200, 10, 0, 0, 0})
	f.Add([]byte{1, 3, 1, 0, 0, 3, 1, 0, 0, 3, 1, 0, 0, 3, 1, 0, 0, 4, 1, 0, 0, 4, 1, 0, 0, 4, 1, 0, 0})
	f.Add([]byte{0, 3, 2, 0, 0, 12, 2, 0, 0, 3, 2, 0, 6, 12, 2, 0, 0, 3, 2, 0, 0, 12, 2, 0, 0, 3, 2, 0, 3, 11, 1, 2, 3})
	f.Fuzz(func(t *testing.T, in []byte) {
		if len(in) < 5 || len(in) > 1+4*80 {
			return
		}
		sl := DefaultSyncLimits()
		m := &syncModel{t: t, tight: in[0]&1 == 1}
		if m.tight {
			sl.UploadsHour, sl.UploadsDay, sl.OnceDay, sl.PushesDay, sl.PullsDay, sl.WrongHour = 3, 6, 8, 4, 4, 3
			sl.OnceCap, sl.KeysCap, sl.MaxPairs, sl.OnceGets = 60000, 30000, 2, 3
		} else {
			sl.UploadsHour, sl.UploadsDay, sl.OnceDay, sl.PushesDay, sl.PullsDay, sl.WrongHour = 0, 0, 0, 1000, 1000, 1000
		}
		m.rig = newSyncRig(t, sl)
		m.s.Lim.ChallengesHour = 0
		for in = in[1:]; len(in) >= 4; in = in[4:] {
			op, i, from, x := in[0]%13, int(in[1])%len(m.keys), in[2], in[3]
			m.n++
			switch op {
			case 0:
				m.upload(from)
			case 1:
				m.oneOff(http.MethodGet, in[1], from)
			case 2:
				m.oneOff(http.MethodDelete, in[1], from)
			case 3:
				m.push(i, from, x)
			case 4:
				m.pull(i, from)
			case 5:
				m.forget(i, from)
			case 6:
				m.pair(i, from)
			case 7:
				m.paired(in[1], from)
			case 8:
				m.clk.add(time.Duration(x) * []time.Duration{time.Second, time.Minute, time.Hour, 12 * time.Hour}[in[1]%4])
			case 9:
				m.s.Sync.Sweep()
			case 10:
				if _, err := PruneSync(m.s.Sync.Dir, m.s.Sync.Lim, m.clk.now()); err != nil {
					t.Fatal(err)
				}
			case 11:
				m.junk(from, in[1], x, in[4:])
			case 12:
				m.breakOff(i, from)
			}
			m.counted()
		}
	})
}
