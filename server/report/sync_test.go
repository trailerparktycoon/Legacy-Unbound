package main

import (
	"bytes"
	"encoding/binary"
	"encoding/json"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"testing"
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
