package main

import (
	"bytes"
	"context"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"testing"
	"testing/iotest"
	"time"
)

// lus builds a .lus bundle (include/gdl_savebundle.h) with characters in
// the given slots, each body filled with fill+slot.
func lus(fill byte, slots ...int) []byte {
	b := make([]byte, LusFixed, LusFixed+len(slots)*CharRecord)
	copy(b, "LUSV")
	binary.LittleEndian.PutUint16(b[4:], 1)
	b[6] = byte(len(slots))
	for _, s := range slots {
		binary.LittleEndian.PutUint64(b[48+8*s:], 1797000000)
		body := bytes.Repeat([]byte{fill + byte(s)}, 0x2A74)
		rec := make([]byte, 16, CharRecord)
		copy(rec, "GDLC")
		binary.LittleEndian.PutUint16(rec[4:], 1)
		rec[7] = byte(s)
		binary.LittleEndian.PutUint32(rec[8:], 0x2A74)
		binary.LittleEndian.PutUint32(rec[12:], fnv1a(body))
		b = append(b, append(rec, body...)...)
	}
	binary.LittleEndian.PutUint32(b[8:], fnv1a(b[LusHead:]))
	return b
}

func newSyncRig(t *testing.T, sl SyncLimits) *rig {
	sl.CodeRounds = 1 // TestSlowHash has the real number
	r := newRig(t, testLimits(), 0)
	sy, err := OpenSync(filepath.Join(r.dir, "sync"), sl, r.s.Alert, r.clk.now)
	if err != nil {
		t.Fatal(err)
	}
	r.s.Sync = sy
	return r
}

// raw sends a request and gives back its status, headers' values asked
// for, and body.
func (r *rig) raw(method, path, from string, hdr map[string]string, body []byte) (int, map[string]string, []byte) {
	req := httptest.NewRequest(method, path, bytes.NewReader(body))
	req.RemoteAddr = from
	for k, v := range hdr {
		req.Header.Set(k, v)
	}
	w := httptest.NewRecorder()
	r.s.ServeHTTP(w, req)
	h := map[string]string{}
	for _, k := range []string{"X-LU-Revision", "X-LU-Downloads-Left", "X-LU-Expires", "Content-Type"} {
		h[k] = w.Header().Get(k)
	}
	return w.Code, h, w.Body.Bytes()
}

func (r *rig) proofHdr(from string) map[string]string {
	ch, bits := r.challenge(from)
	return map[string]string{"X-LU-Challenge": ch, "X-LU-Nonce": Solve(ch, bits)}
}

func (r *rig) upload(from string, body []byte) (int, map[string]any) {
	return r.do("POST", "/v1/sync", from, r.proofHdr(from), body)
}

func TestCheckLus(t *testing.T) {
	for _, slots := range [][]int{nil, {0}, {7, 2, 5}, {0, 1, 2, 3, 4, 5, 6, 7}} {
		if err := CheckLus(lus(1, slots...)); err != nil {
			t.Fatalf("%v refused", slots)
		}
	}
	good := lus(1, 2, 4)
	bad := map[string]func([]byte) []byte{
		"short":   func(b []byte) []byte { return b[:len(b)-1] },
		"long":    func(b []byte) []byte { return append(b, 0) },
		"magic":   func(b []byte) []byte { b[0] = 'X'; return b },
		"version": func(b []byte) []byte { b[4] = 2; return b },
		"count":   func(b []byte) []byte { b[6] = 3; return b },
		"flags":   func(b []byte) []byte { b[7] = 2; return b },
		"padding": func(b []byte) []byte { b[13] = 1; return b },
		"check":   func(b []byte) []byte { b[200] ^= 1; return b },
		"recheck": func(b []byte) []byte {
			b[LusFixed+100] ^= 1
			binary.LittleEndian.PutUint32(b[8:], fnv1a(b[16:]))
			return b
		},
		"seat": func(b []byte) []byte {
			b[LusFixed+6] = 1
			binary.LittleEndian.PutUint32(b[8:], fnv1a(b[16:]))
			return b
		},
		"slot twice": func(b []byte) []byte {
			b[LusFixed+CharRecord+7] = 2
			binary.LittleEndian.PutUint32(b[8:], fnv1a(b[16:]))
			return b
		},
		"slot 8": func(b []byte) []byte {
			b[LusFixed+7] = 8
			binary.LittleEndian.PutUint32(b[8:], fnv1a(b[16:]))
			return b
		},
	}
	for name, f := range bad {
		if CheckLus(f(append([]byte(nil), good...))) == nil {
			t.Errorf("%s accepted", name)
		}
	}
}

func FuzzCheckLus(f *testing.F) {
	f.Add(lus(1))
	f.Add(lus(3, 0))
	f.Add([]byte("LUSV\x01\x00\x00\x00"))
	f.Fuzz(func(t *testing.T, b []byte) {
		if CheckLus(b) != nil {
			return
		}
		n := int(b[6])
		if len(b) != LusFixed+n*CharRecord || n > 8 || string(b[:4]) != "LUSV" {
			t.Fatalf("accepted %d bytes, %d records", len(b), n)
		}
	})
}

func TestNormCode(t *testing.T) {
	cases := map[string]string{"k7qm-3xra": "K7QM3XRA", " K7QM 3XRA ": "K7QM3XRA", "k7qm-3xr0": "K7QM3XR0",
		"K7QM-3XRO": "K7QM3XR0", "LLII0000": "11110000", "K7QM3XR": "", "K7QM-3XRAA": "", "K7QM-3XRU": "",
		"K7QM-3XR!": "", "K7QM-3XRé": ""}
	for in, want := range cases {
		if got := NormCode(in, 8); got != want {
			t.Errorf("NormCode(%q) = %q, want %q", in, got, want)
		}
	}
}

func TestOneOff(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	b := lus(5, 0, 3)
	code, out := r.upload("192.0.2.1:5000", b)
	if code != 200 {
		t.Fatalf("%d %v", code, out)
	}
	c := out["code"].(string)
	if NormCode(c, 8) != c || out["shown"] != c[:4]+"-"+c[4:] ||
		int64(out["expires"].(float64)) != t0.Add(72*time.Hour).Unix() {
		t.Fatalf("reply %v", out)
	}
	// Nothing readable on disk: no bundle bytes, no code.
	files, _ := filepath.Glob(filepath.Join(r.dir, "sync", "once", "*"))
	if len(files) != 2 {
		t.Fatalf("files %v", files)
	}
	for _, f := range files {
		raw, _ := os.ReadFile(f)
		if bytes.Contains(raw, []byte("LUSV")) || bytes.Contains(raw, []byte("GDLC")) ||
			strings.Contains(f+string(raw), c) || strings.Contains(string(raw), "192.0.2") {
			t.Fatalf("%s holds something readable", f)
		}
	}
	// Typed any way, from another address: the same bytes.
	typed := strings.ToLower(c[:4]) + "-" + strings.ReplaceAll(c[4:], "0", "o")
	st, h, got := r.raw("GET", "/v1/sync/"+typed, "198.51.100.7:1", nil, nil)
	if st != 200 || !bytes.Equal(got, b) || h["X-LU-Downloads-Left"] != "9" ||
		h["Content-Type"] != "application/octet-stream" {
		t.Fatalf("download %d %v", st, h)
	}
	for i := 0; i < 9; i++ {
		if st, _, _ = r.raw("GET", "/v1/sync/"+c, "198.51.100.7:1", nil, nil); st != 200 {
			t.Fatalf("download %d: %d", i+2, st)
		}
	}
	if st, _, _ = r.raw("GET", "/v1/sync/"+c, "198.51.100.7:1", nil, nil); st != 404 {
		t.Fatalf("an 11th download: %d", st)
	}
	if files, _ = filepath.Glob(filepath.Join(r.dir, "sync", "once", "*")); len(files) != 0 {
		t.Fatalf("left %v", files)
	}

	// Delete from the server.
	_, out = r.upload("192.0.2.1:5000", b)
	c = out["code"].(string)
	if st, _, _ = r.raw("DELETE", "/v1/sync/"+c, "192.0.2.1:5000", nil, nil); st != 204 {
		t.Fatalf("delete %d", st)
	}
	if st, _, _ = r.raw("GET", "/v1/sync/"+c, "192.0.2.1:5000", nil, nil); st != 404 {
		t.Fatalf("after delete %d", st)
	}

	// 72 hours.
	_, out = r.upload("192.0.2.1:5000", b)
	c = out["code"].(string)
	r.clk.add(72*time.Hour - time.Second)
	if st, _, _ = r.raw("GET", "/v1/sync/"+c, "192.0.2.9:1", nil, nil); st != 200 {
		t.Fatalf("before expiry %d", st)
	}
	r.clk.add(time.Second)
	if st, _, _ = r.raw("GET", "/v1/sync/"+c, "192.0.2.9:1", nil, nil); st != 404 {
		t.Fatalf("after expiry %d", st)
	}
}

func TestOneOffRefused(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	b := lus(5, 1)
	// No proof, a bad bundle, too big.
	if st, _ := r.do("POST", "/v1/sync", "192.0.2.1:1", nil, b); st != 403 {
		t.Fatalf("no proof: %d", st)
	}
	if st, _ := r.upload("192.0.2.2:1", b[:len(b)-1]); st != 400 {
		t.Fatalf("bad bundle: %d", st)
	}
	if st, _ := r.upload("192.0.2.3:1", make([]byte, SyncBody+1)); st != 413 {
		t.Fatalf("too big: %d", st)
	}
	// Five uploads an hour from an address (refused ones counted too).
	for i := 0; i < 5; i++ {
		if st, out := r.upload("192.0.2.4:1", b); st != 200 {
			t.Fatalf("upload %d: %d %v", i, st, out)
		}
	}
	if st, _ := r.upload("192.0.2.4:1", b); st != 429 {
		t.Fatalf("a sixth: %d", st)
	}
	r.clk.add(time.Hour)
	if st, _ := r.upload("192.0.2.4:1", b); st != 200 {
		t.Fatalf("an hour on: %d", st)
	}
	// The kill switch.
	r.s.Sync.SetEnabled(false)
	if st, _, _ := r.raw("POST", "/v1/sync", "192.0.2.5:1", nil, b); st != 503 {
		t.Fatalf("off: %d", st)
	}
}

func TestOneOffCaps(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.OnceDay = 2
	r := newSyncRig(t, sl)
	b := lus(5, 1)
	for i := 0; i < 2; i++ {
		if st, _ := r.upload("192.0.2."+strconv.Itoa(i+1)+":1", b); st != 200 {
			t.Fatalf("upload %d: %d", i, st)
		}
	}
	if st, _ := r.upload("192.0.2.9:1", b); st != 429 {
		t.Fatalf("past the day's: %d", st)
	}
	if st, _ := r.upload("192.0.2.10:1", b); st != 429 {
		t.Fatalf("past the day's again: %d", st)
	}
	outbox, _ := filepath.Glob(filepath.Join(r.dir, "outbox", "*"))
	notices := 0
	for _, f := range outbox {
		raw, _ := os.ReadFile(f)
		if strings.Contains(string(raw), "cross-save") {
			notices++
		}
	}
	if notices != 1 {
		t.Fatalf("%d cap notices, want one a day", notices)
	}
	// The byte cap.
	sl = DefaultSyncLimits()
	sl.OnceCap = int64(len(b)) * 3 / 2
	r = newSyncRig(t, sl)
	if st, _ := r.upload("192.0.2.1:1", b); st != 200 {
		t.Fatalf("first: %d", st)
	}
	if st, _ := r.upload("192.0.2.2:1", b); st != 507 {
		t.Fatalf("past the cap: %d", st)
	}
}

func TestWrongCodes(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	_, out := r.upload("192.0.2.1:1", lus(5, 1))
	c := out["code"].(string)
	wrong := "22222222"
	if c == wrong {
		wrong = "33333333"
	}
	for i := 0; i < 10; i++ {
		if st, _, _ := r.raw("GET", "/v1/sync/"+wrong, "203.0.113.5:1", nil, nil); st != 404 {
			t.Fatalf("wrong %d: %d", i, st)
		}
	}
	// Shut out for an hour, the right code too; another address isn't.
	if st, _, _ := r.raw("GET", "/v1/sync/"+c, "203.0.113.5:1", nil, nil); st != 429 {
		t.Fatalf("locked out: %d", st)
	}
	if st, _, _ := r.raw("GET", "/v1/sync/"+c, "203.0.113.6:1", nil, nil); st != 200 {
		t.Fatalf("another address: %d", st)
	}
	r.clk.add(time.Hour)
	if st, _, _ := r.raw("GET", "/v1/sync/"+c, "203.0.113.5:1", nil, nil); st != 200 {
		t.Fatalf("an hour on: %d", st)
	}
}

const testKey = "K7QM3XRAK7QM3XRAK7QM"

func TestSyncKey(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	path := "/v1/key/" + testKey
	a, b2 := lus(1, 0), lus(2, 0, 1)
	put := func(rev string, b []byte) (int, map[string]string, []byte) {
		h := map[string]string{}
		if rev != "" {
			h["If-Match"] = rev
		}
		return r.raw("PUT", path, "192.0.2.1:1", h, b)
	}
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 404 {
		t.Fatalf("before the first push: %d", st)
	}
	if st, _, _ := put("", a); st != 428 {
		t.Fatalf("no If-Match: %d", st)
	}
	if st, _, _ := put("3", a); st != 404 {
		t.Fatalf("a revision of a key with none: %d", st)
	}
	if st, _, body := put("0", a); st != 200 || !strings.Contains(string(body), `"revision":1`) {
		t.Fatalf("first push: %d %s", st, body)
	}
	if st, h, body := r.raw("GET", strings.ToLower(path), "198.51.100.1:1", nil, nil); st != 200 ||
		h["X-LU-Revision"] != "1" || !bytes.Equal(body, a) {
		t.Fatalf("pull: %d %v", st, h)
	}
	// Another device pushes from the stale revision: the server's copy back.
	if st, h, body := put(`"0"`, b2); st != 409 || h["X-LU-Revision"] != "1" || !bytes.Equal(body, a) {
		t.Fatalf("stale push: %d %v", st, h)
	}
	if st, _, body := put("1", b2); st != 200 || !strings.Contains(string(body), `"revision":2`) {
		t.Fatalf("second push: %d %s", st, body)
	}
	if _, h, body := r.raw("GET", path, "198.51.100.1:1", nil, nil); h["X-LU-Revision"] != "2" || !bytes.Equal(body, b2) {
		t.Fatalf("second pull %v", h)
	}
	// Stored unreadable, under a hash.
	files, _ := filepath.Glob(filepath.Join(r.dir, "sync", "keys", "*"))
	for _, f := range files {
		raw, _ := os.ReadFile(f)
		if strings.Contains(f+string(raw), testKey) || bytes.Contains(raw, []byte("LUSV")) {
			t.Fatalf("%s holds something readable", f)
		}
	}
	// 30 pushes a day.
	rev := 2
	for i := 0; i < 28; i++ {
		st, _, _ := put(strconv.Itoa(rev), a)
		if st != 200 {
			t.Fatalf("push %d: %d", i+3, st)
		}
		rev++
	}
	if st, _, _ := put(strconv.Itoa(rev), a); st != 429 {
		t.Fatalf("a 31st push: %d", st)
	}
	r.clk.add(24 * time.Hour)
	r.s.Sync.Sweep()
	if st, _, _ := put(strconv.Itoa(rev), a); st != 200 {
		t.Fatalf("the next day: %d", st)
	}
	// Sync off.
	if st, _, _ := r.raw("DELETE", path, "192.0.2.1:1", nil, nil); st != 204 {
		t.Fatalf("delete: %d", st)
	}
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 404 {
		t.Fatalf("after delete: %d", st)
	}
}

func TestSyncKeyExpires(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	path := "/v1/key/" + testKey
	r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": "0"}, lus(1, 0))
	r.clk.add(89 * 24 * time.Hour)
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 200 {
		t.Fatalf("day 89: %d", st)
	}
	// A pull starts the 90 days again.
	r.clk.add(89 * 24 * time.Hour)
	if n, err := PruneSync(filepath.Join(r.dir, "sync"), r.s.Sync.Lim, r.clk.now()); n != 0 || err != nil {
		t.Fatalf("pruned %d %v", n, err)
	}
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 200 {
		t.Fatalf("89 days after a pull: %d", st)
	}
	r.clk.add(90 * 24 * time.Hour)
	if n, err := PruneSync(filepath.Join(r.dir, "sync"), r.s.Sync.Lim, r.clk.now()); n != 1 || err != nil {
		t.Fatalf("pruned %d %v", n, err)
	}
	if files, _ := filepath.Glob(filepath.Join(r.dir, "sync", "keys", "*")); len(files) != 0 {
		t.Fatalf("left %v", files)
	}
}

func TestPairing(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	pair := func(key string) (int, map[string]any) {
		js, _ := json.Marshal(map[string]string{"key": key})
		return r.do("POST", "/v1/pair", "192.0.2.1:1", r.proofHdr("192.0.2.1:1"), js)
	}
	if st, _ := pair(testKey); st != 404 {
		t.Fatalf("a key never pushed: %d", st)
	}
	r.raw("PUT", "/v1/key/"+testKey, "192.0.2.1:1", map[string]string{"If-Match": "0"}, lus(1, 0))
	if st, _ := r.do("POST", "/v1/pair", "192.0.2.1:1", nil, []byte(`{"key":"`+testKey+`"}`)); st != 403 {
		t.Fatalf("no proof: %d", st)
	}
	st, out := pair(strings.ToLower(testKey))
	if st != 200 {
		t.Fatalf("pair: %d %v", st, out)
	}
	c := out["shown"].(string)
	st, out = r.do("GET", "/v1/pair/"+c, "198.51.100.1:1", nil, nil)
	if st != 200 || out["key"] != testKey {
		t.Fatalf("paired: %d %v", st, out)
	}
	if st, _ = r.do("GET", "/v1/pair/"+c, "198.51.100.1:1", nil, nil); st != 404 {
		t.Fatalf("used twice: %d", st)
	}
	// Ten minutes.
	_, out = pair(testKey)
	c = out["code"].(string)
	r.clk.add(10 * time.Minute)
	if st, _ = r.do("GET", "/v1/pair/"+c, "198.51.100.1:1", nil, nil); st != 404 {
		t.Fatalf("after ten minutes: %d", st)
	}
}

func TestPruneSyncOnce(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	r.upload("192.0.2.1:1", lus(1, 0))
	_, out := r.upload("192.0.2.1:1", lus(1, 0))
	_ = out
	r.clk.add(71 * time.Hour)
	if n, _ := PruneSync(filepath.Join(r.dir, "sync"), r.s.Sync.Lim, r.clk.now()); n != 0 {
		t.Fatalf("pruned %d early", n)
	}
	r.clk.add(time.Hour)
	if n, _ := PruneSync(filepath.Join(r.dir, "sync"), r.s.Sync.Lim, r.clk.now()); n != 2 {
		t.Fatalf("pruned %d", n)
	}
}

// stuckWriter is a client that stops reading: its Write waits until freed.
type stuckWriter struct {
	*httptest.ResponseRecorder
	writing, free chan struct{}
}

func (w *stuckWriter) Write(p []byte) (int, error) {
	w.writing <- struct{}{}
	<-w.free
	return w.ResponseRecorder.Write(p)
}

// A client slow to read its answer holds up nobody else.
func TestSlowReader(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	path := "/v1/key/" + testKey
	r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": "0"}, lus(1, 0))
	_, out := r.upload("192.0.2.1:1", lus(1, 0))
	for _, q := range []struct{ method, path, rev string }{{"GET", path, ""}, {"PUT", path, "7"},
		{"GET", "/v1/sync/" + out["code"].(string), ""}} {
		req := httptest.NewRequest(q.method, q.path, bytes.NewReader(lus(2, 0)))
		req.RemoteAddr = "192.0.2.2:1"
		if q.rev != "" {
			req.Header.Set("If-Match", q.rev)
		}
		w := &stuckWriter{httptest.NewRecorder(), make(chan struct{}, 1), make(chan struct{})}
		done := make(chan struct{})
		go func() { r.s.ServeHTTP(w, req); close(done) }()
		<-w.writing
		other := make(chan int, 1)
		go func() {
			st, _, _ := r.raw("GET", path, "192.0.2.3:1", nil, nil)
			other <- st
		}()
		select {
		case st := <-other:
			if st != 200 {
				t.Errorf("%s %s: another pull got %d", q.method, q.path, st)
			}
		case <-time.After(5 * time.Second):
			t.Errorf("%s %s: another pull waited for the slow reader", q.method, q.path)
		}
		close(w.free)
		<-done
	}
}

// A stale push gets the stored saves back, so it is one of the day's pulls.
func TestStalePushCounts(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.PullsDay = 3
	r := newSyncRig(t, sl)
	path := "/v1/key/" + testKey
	put := func(rev string) (int, []byte) {
		st, _, body := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": rev}, lus(1, 0))
		return st, body
	}
	put("0")
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 200 {
		t.Fatalf("pull: %d", st)
	}
	for i := 0; i < 2; i++ {
		if st, _ := put("0"); st != 409 {
			t.Fatalf("stale push %d: %d", i, st)
		}
	}
	if st, body := put("0"); st != 429 || !strings.Contains(string(body), "pulled enough today") {
		t.Fatalf("a stale push past the day's pulls: %d %.80q", st, body)
	}
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 429 {
		t.Fatalf("a pull past the day's: %d", st)
	}
	// A push from the right revision still goes, and the next day all do.
	if st, _ := put("1"); st != 200 {
		t.Fatalf("a good push: %d", st)
	}
	r.clk.add(24 * time.Hour)
	if st, _ := put("0"); st != 409 {
		t.Fatalf("the next day: %d", st)
	}
}

// A push that stopped between the data and the meta: the next pull (0.9.8
// always pulls first) gives those saves at their own revision.
func TestBrokenOffPush(t *testing.T) {
	path := "/v1/key/" + testKey
	a, b, c := lus(1, 0), lus(2, 0, 1), lus(3, 0)
	name := itemName("keys", testKey)
	// broken: revision 1 stored whole, then only the data of revision 2.
	broken := func(t *testing.T) *rig {
		r := newSyncRig(t, DefaultSyncLimits())
		push := func(rev string, body []byte) {
			if st, _, _ := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": rev}, body); st != 200 {
				t.Fatalf("push over %s: %d", rev, st)
			}
		}
		push("0", a)
		_, mp := r.s.Sync.paths("keys", name)
		old, err := os.ReadFile(mp)
		if err != nil {
			t.Fatal(err)
		}
		push("1", b)
		if err := os.WriteFile(mp, old, 0o600); err != nil {
			t.Fatal(err)
		}
		return r
	}
	r := broken(t)
	for i := 0; i < 2; i++ {
		if st, h, body := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 200 || h["X-LU-Revision"] != "2" ||
			!bytes.Equal(body, b) {
			t.Fatalf("pull %d after a push broke off: %d %v", i, st, h)
		}
	}
	if m, ok := r.s.Sync.readMeta("keys", name); !ok || m.Revision != 2 || !m.Created.Equal(t0) {
		t.Fatalf("the meta after: %+v", m)
	}
	if st, _, body := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": "2"}, c); st != 200 ||
		!strings.Contains(string(body), `"revision":3`) {
		t.Fatalf("the push after: %d %s", st, body)
	}
	// Another device's stale push gets them too.
	r = broken(t)
	if st, h, body := r.raw("PUT", path, "192.0.2.2:1", map[string]string{"If-Match": "0"}, c); st != 409 ||
		h["X-LU-Revision"] != "2" || !bytes.Equal(body, b) {
		t.Fatalf("a stale push: %d %v", st, h)
	}
	// A device that did hear of revision 2 pushes over it.
	r = broken(t)
	if st, _, body := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": "2"}, c); st != 200 ||
		!strings.Contains(string(body), `"revision":3`) {
		t.Fatalf("a push over the broken off one: %d %s", st, body)
	}
	// The same push again goes over what it left.
	r = broken(t)
	if st, _, body := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": "1"}, b); st != 200 ||
		!strings.Contains(string(body), `"revision":2`) {
		t.Fatalf("the push again: %d %s", st, body)
	}
	if st, h, body := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 200 || h["X-LU-Revision"] != "2" ||
		!bytes.Equal(body, b) {
		t.Fatalf("the pull after it: %d %v", st, h)
	}
	// Data that is really damaged is still refused.
	dp, _ := r.s.Sync.paths("keys", name)
	if err := os.WriteFile(dp, bytes.Repeat([]byte{7}, 200), 0o600); err != nil {
		t.Fatal(err)
	}
	if st, _, _ := r.raw("GET", path, "192.0.2.1:1", nil, nil); st != 500 {
		t.Fatalf("damaged data: %d", st)
	}
}

// Lockouts that are over leave the table, so there is room for new ones.
func TestLockoutsSwept(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	w := r.s.Sync.wrong
	w.max = 2
	lockOut := func(from string) {
		for i := 0; i < 10; i++ {
			r.raw("GET", "/v1/sync/22222222", from, nil, nil)
		}
	}
	lockOut("203.0.113.1:1")
	lockOut("203.0.113.2:1")
	r.clk.add(time.Hour)
	r.s.Sync.Sweep()
	if n := len(w.until); n != 0 {
		t.Fatalf("%d lockouts left after an hour", n)
	}
	lockOut("203.0.113.3:1")
	if st, _, _ := r.raw("GET", "/v1/sync/22222222", "203.0.113.3:1", nil, nil); st != 429 {
		t.Fatalf("an eleventh wrong code: %d", st)
	}
	// One still running stays.
	r.clk.add(59 * time.Minute)
	r.s.Sync.Sweep()
	if st, _, _ := r.raw("GET", "/v1/sync/22222222", "203.0.113.3:1", nil, nil); st != 429 {
		t.Fatalf("59 minutes on: %d", st)
	}
}

// The prune runs beside the service: what an upload is writing now stays,
// what a crash left an hour ago goes.
func TestPruneSyncLeavesUploads(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	dir := filepath.Join(r.dir, "sync")
	now := time.Now()
	for _, kind := range []string{"once", "keys"} {
		for name, age := range map[string]time.Duration{"new.bin": 0, "new.bin.tmp": time.Minute, "newer.json.tmp": 59 * time.Minute,
			"old.bin": time.Hour, "old.bin.tmp": 2 * time.Hour, "older.json.tmp": 48 * time.Hour} {
			p := filepath.Join(dir, kind, name)
			if err := os.WriteFile(p, []byte("x"), 0o600); err != nil {
				t.Fatal(err)
			}
			if err := os.Chtimes(p, now.Add(-age), now.Add(-age)); err != nil {
				t.Fatal(err)
			}
		}
		if _, err := PruneSync(dir, r.s.Sync.Lim, now); err != nil {
			t.Fatal(err)
		}
		var left []string
		files, _ := filepath.Glob(filepath.Join(dir, kind, "*"))
		for _, f := range files {
			left = append(left, filepath.Base(f))
		}
		if got := strings.Join(left, " "); got != "new.bin new.bin.tmp newer.json.tmp" {
			t.Errorf("%s: left %q", kind, got)
		}
	}
}

// heldBody is an upload whose last bytes wait until free is closed.
type heldBody struct {
	r       *bytes.Reader
	reading chan struct{} // closed at the first read
	free    chan struct{}
	once    sync.Once
}

func newHeldBody(b []byte) *heldBody {
	return &heldBody{r: bytes.NewReader(b), reading: make(chan struct{}), free: make(chan struct{})}
}

func (h *heldBody) Read(p []byte) (int, error) {
	h.once.Do(func() { close(h.reading) })
	if h.r.Len() <= 100 {
		<-h.free
	} else if len(p) > h.r.Len()-100 {
		p = p[:h.r.Len()-100]
	}
	return h.r.Read(p)
}

// Pushes and uploads being read at once: a few an address, and a number in
// all. The ones past it are told to try again, and nothing is counted.
func TestBodiesAtOnce(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.Bodies = 6
	r := newSyncRig(t, sl)
	var bodies []*heldBody
	var done sync.WaitGroup
	hold := func(method, path, from string, hdr map[string]string) {
		t.Helper()
		b := newHeldBody(lus(1, 0))
		req := httptest.NewRequest(method, path, b)
		req.RemoteAddr = from
		for k, v := range hdr {
			req.Header.Set(k, v)
		}
		done.Add(1)
		go func() {
			defer done.Done()
			w := httptest.NewRecorder()
			r.s.ServeHTTP(w, req)
			if w.Code != 200 {
				t.Errorf("%s %s from %s: %d %s", method, path, from, w.Code, w.Body)
			}
		}()
		select {
		case <-b.reading:
		case <-time.After(5 * time.Second):
			t.Fatalf("%s %s from %s: its body isn't read", method, path, from)
		}
		bodies = append(bodies, b)
	}
	key := func(i int) string { return "/v1/key/" + fmt.Sprintf("%020d", i) }
	zero := map[string]string{"If-Match": "0"}
	busy := func(what, method, path, from string, hdr map[string]string) {
		t.Helper()
		st, _, body := r.raw(method, path, from, hdr, lus(1, 0))
		// 0.9.8 reads "off" in a 503 as cross-save turned off.
		if st != 503 || !strings.Contains(string(body), "busy, try again in a minute") || strings.Contains(string(body), "off") {
			t.Errorf("%s: %d %.80s", what, st, body)
		}
	}
	for i := 0; i < 3; i++ {
		hold("PUT", key(i), "192.0.2.1:1", zero)
	}
	proof := r.proofHdr("192.0.2.1:1")
	hold("POST", "/v1/sync", "192.0.2.1:1", r.proofHdr("192.0.2.1:1"))
	busy("a fifth from one address", "PUT", key(10), "192.0.2.1:9", zero)
	busy("an upload as the fifth", "POST", "/v1/sync", "192.0.2.1:9", proof)
	hold("PUT", key(4), "192.0.2.2:1", zero)
	hold("PUT", key(5), "192.0.2.3:1", zero)
	busy("a seventh in all", "PUT", key(10), "192.0.2.4:1", zero)
	// Pulls have places of their own.
	if st, _, _ := r.raw("GET", key(10), "192.0.2.4:1", nil, nil); st != 404 {
		t.Errorf("a pull meanwhile: %d", st)
	}
	for _, b := range bodies {
		close(b.free)
	}
	done.Wait()
	if st, _, _ := r.raw("PUT", key(10), "192.0.2.4:1", zero, lus(1, 0)); st != 200 {
		t.Errorf("a push after them: %d", st)
	}
	// The refused upload's challenge wasn't used.
	if st, _, body := r.raw("POST", "/v1/sync", "192.0.2.1:1", proof, lus(1, 0)); st != 200 {
		t.Errorf("the refused upload again: %d %s", st, body)
	}
	if n := r.s.Sync.reading.n + len(r.s.Sync.reading.from) + r.s.Sync.sending.n; n != 0 {
		t.Errorf("%d places still taken", n)
	}
}

// unread fails the test when a request's body is read.
type unread struct{ t *testing.T }

func (u unread) Read(p []byte) (int, error) {
	u.t.Error("the body was read")
	return 0, io.EOF
}

// What can be refused without the saves is, before they are read.
func TestRefusedUnread(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.PushesDay, sl.UploadsHour, sl.OnceDay = 2, 2, 1
	r := newSyncRig(t, sl)
	path := "/v1/key/" + testKey
	for rev := 0; rev < 2; rev++ {
		if st, _, _ := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": strconv.Itoa(rev)}, lus(1, 0)); st != 200 {
			t.Fatalf("push %d: %d", rev, st)
		}
	}
	if st, _ := r.upload("192.0.2.1:1", lus(1, 0)); st != 200 {
		t.Fatalf("upload: %d", st)
	}
	other := "/v1/key/" + strings.Repeat("7", 20)
	for _, c := range []struct {
		what, method, path, from, rev string
		want                          int
	}{
		{"a key that isn't one", "PUT", "/v1/key/x", "192.0.2.2:1", "0", 404},
		{"no If-Match", "PUT", path, "192.0.2.2:1", "", 428},
		{"a revision of a key with none", "PUT", other, "192.0.2.2:1", "3", 404},
		{"a stale push", "PUT", path, "192.0.2.2:1", "1", 409},
		{"a push past the key's day", "PUT", path, "192.0.2.2:1", "2", 429},
		{"a new key past the address's hour", "PUT", other, "192.0.2.1:1", "0", 429},
		{"an upload with no proof", "POST", "/v1/sync", "192.0.2.2:1", "", 403},
		{"an upload past the day's", "POST", "/v1/sync", "192.0.2.3:1", "", 429},
	} {
		req := httptest.NewRequest(c.method, c.path, unread{t})
		req.RemoteAddr = c.from
		if c.rev != "" {
			req.Header.Set("If-Match", c.rev)
		}
		if c.want == 429 && c.method == "POST" {
			for k, v := range r.proofHdr(c.from) {
				req.Header.Set(k, v)
			}
		}
		w := httptest.NewRecorder()
		r.s.ServeHTTP(w, req)
		if w.Code != c.want {
			t.Errorf("%s: %d %.80s, want %d", c.what, w.Code, w.Body, c.want)
		}
	}
}

// A body's length, said or not, gets the answers it always did, from one
// buffer of the biggest .lus.
func TestBodySizes(t *testing.T) {
	good := lus(1, 0)
	for _, c := range []struct {
		what string
		body []byte
		want int
	}{{"whole", good, 200}, {"all eight", lus(1, 0, 1, 2, 3, 4, 5, 6, 7), 200}, {"empty", nil, 400}, {"cut short", good[:len(good)-1], 400},
		{"past the biggest", make([]byte, LusMax+1), 400}, {"the most taken", make([]byte, SyncBody), 400},
		{"too big", make([]byte, SyncBody+1), 413}, {"far too big", make([]byte, 1<<20), 413}} {
		for _, said := range []bool{true, false} {
			r := newSyncRig(t, DefaultSyncLimits())
			var in io.Reader = bytes.NewReader(c.body)
			if !said {
				in = iotest.OneByteReader(io.MultiReader(in)) // chunked
			}
			req := httptest.NewRequest("PUT", "/v1/key/"+testKey, in)
			req.Header.Set("If-Match", "0")
			w := httptest.NewRecorder()
			r.s.ServeHTTP(w, req)
			if w.Code != c.want {
				t.Errorf("%s (length said: %v): %d %s, want %d", c.what, said, w.Code, w.Body, c.want)
			}
		}
	}
}

// The slow hash against RFC 7914's PBKDF2 vectors (their first 32 bytes).
func TestSlowHash(t *testing.T) {
	for _, c := range []struct {
		password, salt string
		rounds         int
		want           string
	}{
		{"passwd", "salt", 1, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"},
		{"Password", "NaCl", 80000, "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56"},
	} {
		if got := hex.EncodeToString(pbkdf2(c.password, c.salt, c.rounds)); got != c.want {
			t.Errorf("%s, %d rounds: %s, want %s", c.password, c.rounds, got, c.want)
		}
	}
	if n := DefaultSyncLimits().CodeRounds; n < 100000 {
		t.Errorf("%d rounds for a code", n)
	}
}

// What a one-off code's item is stored under and sealed with costs the
// rounds to find: neither comes from the code alone.
func TestOneOffSecret(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	_, out := r.upload("192.0.2.1:1", lus(1, 0))
	code := out["code"].(string)
	files, _ := filepath.Glob(filepath.Join(r.dir, "sync", "once", "*.bin"))
	if len(files) != 1 {
		t.Fatalf("files %v", files)
	}
	name := strings.TrimSuffix(filepath.Base(files[0]), ".bin")
	sealed, _ := os.ReadFile(files[0])
	if name == itemName("once", code) {
		t.Error("stored under a plain hash of the code")
	}
	if _, err := open("once", code, []byte(name), sealed); err == nil {
		t.Error("sealed with a key from the code alone")
	}
	secret := string(pbkdf2(code, slowSalt, r.s.Sync.Lim.CodeRounds))
	if _, err := open("once", secret, []byte(name), sealed); err != nil || name != itemName("once", secret) {
		t.Errorf("not under the slow hash: %v", err)
	}
	// A code someone has isn't given out again.
	s := r.s.Sync
	s.mu.Lock()
	defer s.mu.Unlock()
	if s.storeOnce(httptest.NewRecorder(), lus(2, 0), t0, code, secret) != nil {
		t.Error("a second upload stored under one code")
	}
}

// Codes given out before the slow hash work until they expire.
func TestOneOffFromBefore(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	s := r.s.Sync
	b := lus(4, 0, 2)
	stored := func(code string, m itemMeta) {
		t.Helper()
		name := itemName("once", code)
		dp, _ := s.paths("once", name)
		if err := writeAtomicFile(dp, seal("once", code, []byte(name), b)); err != nil {
			t.Fatal(err)
		}
		if err := s.writeMeta("once", name, m); err != nil {
			t.Fatal(err)
		}
	}
	stored("K7QM3XRA", itemMeta{Created: t0, Expires: t0.Add(72 * time.Hour), Downloads: 7})
	stored("22222222", itemMeta{Created: t0, Expires: t0.Add(72 * time.Hour)})
	if st, h, got := r.raw("GET", "/v1/sync/k7qm-3xra", "192.0.2.1:1", nil, nil); st != 200 || !bytes.Equal(got, b) ||
		h["X-LU-Downloads-Left"] != "2" {
		t.Fatalf("download: %d %v", st, h)
	}
	if st, _, _ := r.raw("DELETE", "/v1/sync/22222222", "192.0.2.1:1", nil, nil); st != 204 {
		t.Fatalf("delete: %d", st)
	}
	if st, _, _ := r.raw("GET", "/v1/sync/22222222", "192.0.2.1:1", nil, nil); st != 404 {
		t.Fatalf("after the delete: %d", st)
	}
	r.clk.add(72 * time.Hour)
	if st, _, _ := r.raw("GET", "/v1/sync/K7QM3XRA", "192.0.2.1:1", nil, nil); st != 404 {
		t.Fatalf("past its 72 hours: %d", st)
	}
	if files, _ := filepath.Glob(filepath.Join(r.dir, "sync", "once", "*")); len(files) != 0 {
		t.Fatalf("left %v", files)
	}
}

// The slow hash runs one at a time with a short line behind it; the codes
// past it are told to try again, and none of it holds up a sync key.
func TestSlowHashLine(t *testing.T) {
	r := newSyncRig(t, DefaultSyncLimits())
	r.raw("PUT", "/v1/key/"+testKey, "192.0.2.1:1", map[string]string{"If-Match": "0"}, lus(1, 0))
	s := r.s.Sync
	s.slow.turn <- struct{}{} // one is running
	got := make(chan int, 100)
	ask := func(i int) {
		st, _, body := r.raw("GET", "/v1/sync/22222222", fmt.Sprintf("198.51.100.%d:1", i), nil, nil)
		if st == 503 && !strings.Contains(string(body), "busy") {
			t.Errorf("the 503 says %s", body)
		}
		got <- st
	}
	for i := 0; i < lookupsWait; i++ {
		go ask(i / 2)
	}
	for s.slow.waiting.Load() < lookupsWait {
		time.Sleep(time.Millisecond)
	}
	ask(200)
	if st := <-got; st != 503 {
		t.Fatalf("past the line: %d", st)
	}
	// A code that isn't one costs no turn, nor does an address shut out.
	if st, _, _ := r.raw("GET", "/v1/sync/nope", "192.0.2.2:1", nil, nil); st != 404 {
		t.Fatalf("not a code: %d", st)
	}
	if st, _, _ := r.raw("GET", "/v1/key/"+testKey, "192.0.2.1:1", nil, nil); st != 200 {
		t.Fatalf("a pull meanwhile: %d", st)
	}
	<-s.slow.turn // done
	for i := 0; i < lookupsWait; i++ {
		if st := <-got; st != 404 {
			t.Fatalf("in the line: %d", st)
		}
	}
	if n := s.slow.waiting.Load(); n != 0 {
		t.Fatalf("%d still waiting", n)
	}
}

// Wrong codes sent together: the ones past the address's tries are refused
// even when they were in the line before it was shut out.
func TestWrongCodesTogether(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.WrongHour, sl.BodiesAddr = 3, 100
	r := newSyncRig(t, sl)
	s := r.s.Sync
	s.Lim.CodeRounds = 5000 // a turn long enough that the last one is counted
	s.slow.turn <- struct{}{}
	got := make(chan int, lookupsWait)
	for i := 0; i < lookupsWait; i++ {
		go func() {
			st, _, _ := r.raw("GET", "/v1/sync/22222222", "203.0.113.5:1", nil, nil)
			got <- st
		}()
	}
	for s.slow.waiting.Load() < lookupsWait {
		time.Sleep(time.Millisecond)
	}
	<-s.slow.turn
	tries := 0
	for i := 0; i < lookupsWait; i++ {
		if st := <-got; st == 404 {
			tries++
		} else if st != 429 {
			t.Errorf("%d", st)
		}
	}
	if tries < 3 || tries > 10 { // on a busy machine a few may be past the turn already
		t.Errorf("%d of %d codes tried, want about 3", tries, lookupsWait)
	}
}

// Going away while in the line doesn't save a wrong code from counting.
func TestWrongCodeGoneClient(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.WrongHour = 3
	r := newSyncRig(t, sl)
	s := r.s.Sync
	s.slow.turn <- struct{}{}
	ctx, leave := context.WithCancel(context.Background())
	var done sync.WaitGroup
	for i := 0; i < 3; i++ {
		req := httptest.NewRequest("GET", "/v1/sync/22222222", nil).WithContext(ctx)
		req.RemoteAddr = "203.0.113.5:1"
		done.Add(1)
		go func() { defer done.Done(); r.s.ServeHTTP(httptest.NewRecorder(), req) }()
	}
	for s.slow.waiting.Load() < 3 {
		time.Sleep(time.Millisecond)
	}
	leave()
	time.Sleep(20 * time.Millisecond)
	<-s.slow.turn
	done.Wait()
	if st, _, _ := r.raw("GET", "/v1/sync/22222222", "203.0.113.5:1", nil, nil); st != 429 {
		t.Fatalf("after three wrong codes: %d", st)
	}
}

// Codes one after another leave the slow hash resting most of the time.
func TestSlowHashRests(t *testing.T) {
	s := newSlowHash()
	const n, rounds = 6, 20000 // some milliseconds each
	began := time.Now()
	for i := 0; i < n; i++ {
		if _, ok := s.of("22222222", rounds, lookupsWait); !ok {
			t.Fatal("no turn")
		}
	}
	took := time.Since(began)
	work := time.Hour // of one, the least of a few: a busy machine only adds
	for i := 0; i < 5; i++ {
		one := time.Now()
		pbkdf2("22222222", slowSalt, rounds)
		work = min(work, time.Since(one))
	}
	if took < n*3*work { // 6 at work and 5 rests of 7 are 41, not 18
		t.Errorf("%d turns took %v, the work of one %v", n, took, work)
	}
}

func BenchmarkSlowHash(b *testing.B) {
	for i := 0; i < b.N; i++ {
		pbkdf2("K7QM3XRA", slowSalt, DefaultSyncLimits().CodeRounds)
	}
}

// Devices pushing one key at the same time: each push that is taken gets a
// revision of its own, and the last one's saves are the ones kept.
func TestPushesTogether(t *testing.T) {
	sl := DefaultSyncLimits()
	sl.PushesDay, sl.PullsDay, sl.BodiesAddr = 0x7fffffff, 0x7fffffff, 100
	r := newSyncRig(t, sl)
	path := "/v1/key/" + testKey
	if st, _, _ := r.raw("PUT", path, "192.0.2.1:1", map[string]string{"If-Match": "0"}, lus(0, 0)); st != 200 {
		t.Fatalf("first push: %d", st)
	}
	var mu sync.Mutex
	took := map[string][]byte{} // by the answer: {"revision":n}
	var wg sync.WaitGroup
	for d := 0; d < 5; d++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			for i := 0; i < 12; i++ {
				st, h, _ := r.raw("GET", path, fmt.Sprintf("192.0.2.%d:1", d), nil, nil)
				if st != 200 {
					t.Errorf("pull: %d", st)
					return
				}
				body := lus(byte(1+d*12+i), 0)
				st, _, out := r.raw("PUT", path, fmt.Sprintf("192.0.2.%d:1", d), map[string]string{"If-Match": h["X-LU-Revision"]}, body)
				if st == 409 {
					continue
				}
				mu.Lock()
				if _, twice := took[string(out)]; twice || st != 200 {
					t.Errorf("push: %d %s (that revision given out before: %v)", st, out, twice)
				}
				took[string(out)] = body
				mu.Unlock()
			}
		}()
	}
	wg.Wait()
	_, h, body := r.raw("GET", path, "192.0.2.1:1", nil, nil)
	if h["X-LU-Revision"] != strconv.Itoa(1+len(took)) || !bytes.Equal(body, took[`{"revision":`+h["X-LU-Revision"]+"}\n"]) {
		t.Errorf("%d pushes taken, revision %s kept, or another push's saves", len(took), h["X-LU-Revision"])
	}
}
