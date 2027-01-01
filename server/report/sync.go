package main

// Cross-save (docs/cross-save.md): a player's saves between their devices,
// as the game's .lus bundle, through this service. Two ways:
//
//	GET    /v1/challenge        the reports' proof of work, reused
//	POST   /v1/sync             X-LU-Challenge, X-LU-Nonce; body: a .lus -> {"code","shown","expires"}
//	GET    /v1/sync/<code>      the .lus (X-LU-Downloads-Left)
//	DELETE /v1/sync/<code>      gone now
//
//	PUT    /v1/key/<key>        If-Match: <revision> (0: a new key); body: a .lus -> {"revision"};
//	                            409 with the server's .lus and X-LU-Revision when the revision is stale
//	GET    /v1/key/<key>        the .lus, X-LU-Revision
//	DELETE /v1/key/<key>        sync off: gone now
//	POST   /v1/pair             X-LU-Challenge, X-LU-Nonce; {"key"} -> {"code","shown","expires"}
//	GET    /v1/pair/<code>      {"key"}, once
//
// A one-off code is 8 symbols of the report alphabet (40 bits) the server
// makes; it lasts 72 hours or 10 downloads. A sync key is 20 symbols (100
// bits) the game makes; it lasts 90 days from its last push or pull. A
// pairing code lasts 10 minutes, once, in memory only.
//
// Nothing is stored readable. Each bundle is AES-256-GCM-encrypted under a
// key derived from its sync key, or from the slow hash of its one-off code
// (slowhash.go), with HKDF-SHA256, and stored under the SHA-256 of the same;
// the code and the sync key themselves are never stored or logged. Addresses
// are counted in memory only, for the limits.

import (
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"hash/fnv"
	"io"
	"log"
	"net/http"
	"net/netip"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

// The .lus bundle (include/gdl_savebundle.h).
const (
	LusHead    = 16
	LusFixed   = 16 + 32 + 8*8
	CharRecord = 16 + 0x2A74
	LusMax     = LusFixed + 8*CharRecord
	SyncBody   = 128 << 10 // Caddy's limit for /v1/sync and /v1/key too
)

// ErrLus: a body that isn't a whole .lus bundle.
var ErrLus = errors.New("not a saves file")

func fnv1a(b []byte) uint32 {
	h := fnv.New32a()
	h.Write(b)
	return h.Sum32()
}

// CheckLus checks a bundle's frame: its header, its length, its check and
// each record's own header and check. The records' fields are the game's
// to clamp; the server never reads them.
func CheckLus(b []byte) error {
	if len(b) < LusFixed || len(b) > LusMax || string(b[:4]) != "LUSV" ||
		binary.LittleEndian.Uint16(b[4:]) != 1 {
		return ErrLus
	}
	n := int(b[6])
	if n > 8 || len(b) != LusFixed+n*CharRecord || b[7]&^1 != 0 || binary.LittleEndian.Uint32(b[12:]) != 0 {
		return ErrLus
	}
	if fnv1a(b[LusHead:]) != binary.LittleEndian.Uint32(b[8:]) {
		return ErrLus
	}
	var slots [8]bool
	for i := 0; i < n; i++ {
		r := b[LusFixed+i*CharRecord : LusFixed+(i+1)*CharRecord]
		if string(r[:4]) != "GDLC" || binary.LittleEndian.Uint16(r[4:]) != 1 || r[6] != 0 || r[7] >= 8 ||
			slots[r[7]] || binary.LittleEndian.Uint32(r[8:]) != 0x2A74 ||
			fnv1a(r[16:]) != binary.LittleEndian.Uint32(r[12:]) {
			return ErrLus
		}
		slots[r[7]] = true
	}
	return nil
}

// ---- codes and keys ----

// NormCode reads a typed code or key: case, spaces and dashes don't
// matter, and the letters the alphabet leaves out read as the ones they
// look like (O as 0, I and L as 1). "" when it isn't n symbols.
func NormCode(s string, n int) string {
	var b strings.Builder
	for _, r := range strings.ToUpper(s) {
		switch r {
		case ' ', '-':
			continue
		case 'O':
			r = '0'
		case 'I', 'L':
			r = '1'
		}
		if r > 127 || !strings.ContainsRune(CodeAlphabet, r) {
			return ""
		}
		b.WriteRune(r)
	}
	if b.Len() != n {
		return ""
	}
	return b.String()
}

// Shown: a code as the game shows it, XXXX-XXXX.
func Shown(code string) string {
	if len(code) != 8 {
		return code
	}
	return code[:4] + "-" + code[4:]
}

func randomCode(n int) string {
	b := make([]byte, n)
	if _, err := rand.Read(b); err != nil {
		panic(err)
	}
	for i := range b {
		b[i] = CodeAlphabet[b[i]&31]
	}
	return string(b)
}

// hkdf is RFC 5869 with SHA-256, for one 32-byte key.
func hkdf(secret, salt, info string) []byte {
	ext := hmac.New(sha256.New, []byte(salt))
	ext.Write([]byte(secret))
	prk := ext.Sum(nil)
	exp := hmac.New(sha256.New, prk)
	exp.Write([]byte(info))
	exp.Write([]byte{1})
	return exp.Sum(nil)
}

const syncSalt = "legacy-unbound sync 1"

// itemName: the file name a secret's item is stored under.
func itemName(kind, secret string) string {
	h := sha256.Sum256([]byte(syncSalt + "\x00" + kind + "\x00" + secret))
	return hex.EncodeToString(h[:])
}

func seal(kind, secret string, ad, plain []byte) []byte {
	blk, _ := aes.NewCipher(hkdf(secret, syncSalt, kind))
	g, _ := cipher.NewGCM(blk)
	nonce := make([]byte, g.NonceSize())
	if _, err := rand.Read(nonce); err != nil {
		panic(err)
	}
	return g.Seal(nonce, nonce, plain, ad)
}

func open(kind, secret string, ad, sealed []byte) ([]byte, error) {
	blk, _ := aes.NewCipher(hkdf(secret, syncSalt, kind))
	g, _ := cipher.NewGCM(blk)
	if len(sealed) < g.NonceSize() {
		return nil, errors.New("short")
	}
	return g.Open(nil, sealed[:g.NonceSize()], sealed[g.NonceSize():], ad)
}

// ---- limits ----

// SyncLimits are the numbers (flags in main.go).
type SyncLimits struct {
	UploadsHour int           // one-off uploads and new keys an address may make an hour
	UploadsDay  int           // and a day
	OnceDay     int           // one-off uploads from everyone a UTC day
	PushesDay   int           // pushes to one key a UTC day
	PullsDay    int           // pulls of one key a UTC day, stale pushes counted
	WrongHour   int           // wrong codes or keys an address may try an hour
	Lockout     time.Duration // then it is shut out this long
	OnceTTL     time.Duration // a one-off code's life
	OnceGets    int           // and its downloads
	CodeRounds  int           // of the slow hash of a one-off code; with another number the codes given out are lost
	KeyTTL      time.Duration // a key's life since its last push or pull
	PairTTL     time.Duration // a pairing code's life
	Bodies      int           // saves files being read at once, and as many being sent
	BodiesAddr  int           // of them for one address
	OnceCap     int64         // bytes of one-off saves stored at most
	KeysCap     int64         // bytes of keys' saves stored at most
	MaxPairs    int           // pairing codes outstanding at once
}

func DefaultSyncLimits() SyncLimits {
	return SyncLimits{UploadsHour: 5, UploadsDay: 20, OnceDay: 2000, PushesDay: 30, PullsDay: 60, WrongHour: 10,
		Lockout: time.Hour, OnceTTL: 72 * time.Hour, OnceGets: 10, CodeRounds: 100000, KeyTTL: 90 * 24 * time.Hour,
		PairTTL: 10 * time.Minute, Bodies: 200, BodiesAddr: 4, OnceCap: 500 << 20, KeysCap: 1 << 30, MaxPairs: 10000}
}

// wrongs counts an address's wrong codes and shuts it out past the limit.
type wrongs struct {
	mu    sync.Mutex
	r     *Rates
	until map[netip.Addr]time.Time
	max   int // lockouts held at once
}

func (w *wrongs) locked(a netip.Addr, now time.Time) bool {
	w.mu.Lock()
	defer w.mu.Unlock()
	u, ok := w.until[a]
	if ok && now.Before(u) {
		return true
	}
	if ok {
		delete(w.until, a)
	}
	return false
}

func (w *wrongs) note(a netip.Addr, perHour int, lockout time.Duration, now time.Time) {
	w.r.Note(a, now)
	if ok, _ := w.r.Allow(a, perHour, 0, now); !ok {
		w.mu.Lock()
		if len(w.until) < w.max {
			w.until[a] = now.Add(lockout)
		}
		w.mu.Unlock()
	}
}

// sweep forgets the lockouts that are over.
func (w *wrongs) sweep(now time.Time) {
	w.mu.Lock()
	defer w.mu.Unlock()
	for a, u := range w.until {
		if !now.Before(u) {
			delete(w.until, a)
		}
	}
}

// bodies counts the saves files in memory now, in all and by address. Each
// is a buffer of LusMax (85 KB), so Bodies of them, 200, are 17 MB of the
// 128 MB the unit has (server/deploy/gdl-report.service).
type bodies struct {
	mu   sync.Mutex
	n    int
	from map[netip.Addr]int
}

func (b *bodies) take(a netip.Addr, max, each int) bool {
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.n >= max || b.from[a] >= each {
		return false
	}
	if b.from == nil {
		b.from = map[netip.Addr]int{}
	}
	b.n++
	b.from[a]++
	return true
}

func (b *bodies) give(a netip.Addr) {
	b.mu.Lock()
	defer b.mu.Unlock()
	b.n--
	if b.from[a]--; b.from[a] <= 0 {
		delete(b.from, a)
	}
}

type keyCount struct {
	day           string
	pushes, pulls int
}

type pairing struct {
	sealed  []byte // the sync key, sealed under the pairing code
	expires time.Time
}

// Sync is the cross-save side of the service.
type Sync struct {
	Lim   SyncLimits
	Dir   string // <state>/sync: once/ and keys/
	Alert *Alerter
	Now   func() time.Time

	enabled atomic.Bool
	ups     *Rates
	reading bodies // uploads and pushes
	sending bodies // downloads and pulls
	slow    slowHash
	wrong   *wrongs
	onceDay Daily
	mu      sync.Mutex // the files, the counts and the pairings; never held while an answer goes out
	used    [2]int64   // bytes in once/ and keys/
	perKey  map[string]*keyCount
	pairs   map[string]pairing
	stats   [6]int64 // uploads, downloads, pushes, pulls, pairs, wrong
}

// OpenSync makes the folders and counts what is there.
func OpenSync(dir string, lim SyncLimits, al *Alerter, now func() time.Time) (*Sync, error) {
	s := &Sync{Lim: lim, Dir: dir, Alert: al, Now: now, ups: NewRates(100000),
		wrong:  &wrongs{r: NewRates(100000), until: map[netip.Addr]time.Time{}, max: 100000},
		perKey: map[string]*keyCount{}, pairs: map[string]pairing{}, slow: newSlowHash()}
	s.enabled.Store(true)
	for _, sub := range []string{"once", "keys"} {
		if err := os.MkdirAll(filepath.Join(dir, sub), 0o700); err != nil {
			return nil, err
		}
	}
	return s, s.Recount()
}

func (s *Sync) SetEnabled(on bool) { s.enabled.Store(on) }
func (s *Sync) Enabled() bool      { return s.enabled.Load() }

// Recount counts the bytes stored again (the prune timer removes files).
func (s *Sync) Recount() error {
	a, err := dirBytes(filepath.Join(s.Dir, "once"))
	b, err2 := dirBytes(filepath.Join(s.Dir, "keys"))
	s.mu.Lock()
	s.used = [2]int64{a, b}
	s.mu.Unlock()
	if err == nil {
		err = err2
	}
	return err
}

// Sweep forgets old counts, lockouts and pairings (main.go, every minute).
func (s *Sync) Sweep() {
	now := s.Now()
	s.ups.Prune(now, 24*time.Hour)
	s.wrong.r.Prune(now, time.Hour)
	s.wrong.sweep(now)
	day := now.UTC().Format("2006-01-02")
	s.mu.Lock()
	for k, c := range s.perKey {
		if c.day != day {
			delete(s.perKey, k)
		}
	}
	for k, p := range s.pairs {
		if !now.Before(p.expires) {
			delete(s.pairs, k)
		}
	}
	s.mu.Unlock()
}

// Stats: uploads, downloads, pushes, pulls, pairings, wrong codes since start.
func (s *Sync) Stats() [6]int64 {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.stats
}

// capHit tells the maintainer, at most once a UTC day each.
func (s *Sync) capHit(what string) {
	log.Printf("gdl-report: sync: %s", what)
	if s.Alert != nil {
		s.Alert.Notice("sync:"+what, alertPrefix+"cross-save "+what,
			"Cross-save refused uploads today: "+what+". If it is abuse, turn sync off: \"sync_enabled\": false "+
				"in /etc/gdl-report/config.json and systemctl reload gdl-report.")
	}
}

// ---- items on disk ----

type itemMeta struct {
	Created   time.Time `json:"created"`
	Expires   time.Time `json:"expires,omitempty"`   // one-off
	Downloads int       `json:"downloads,omitempty"` // one-off
	Revision  int64     `json:"revision,omitempty"`  // key
	Touched   time.Time `json:"touched,omitempty"`   // key: last push or pull
}

func (s *Sync) paths(kind, name string) (data, meta string) {
	d := filepath.Join(s.Dir, kind)
	return filepath.Join(d, name+".bin"), filepath.Join(d, name+".json")
}

func writeAtomicFile(path string, b []byte) error {
	tmp := path + ".tmp"
	_ = os.Remove(tmp)
	if err := writeSync(tmp, b); err != nil {
		_ = os.Remove(tmp)
		return err
	}
	return os.Rename(tmp, path)
}

func (s *Sync) readMeta(kind, name string) (itemMeta, bool) {
	var m itemMeta
	_, mp := s.paths(kind, name)
	b, err := os.ReadFile(mp)
	if err != nil || json.Unmarshal(b, &m) != nil {
		return m, false
	}
	return m, true
}

func (s *Sync) writeMeta(kind, name string, m itemMeta) error {
	_, mp := s.paths(kind, name)
	b, _ := json.Marshal(m)
	return writeAtomicFile(mp, append(b, '\n'))
}

func (s *Sync) remove(kind, name string) {
	dp, mp := s.paths(kind, name)
	var n int64
	for _, p := range []string{dp, mp} {
		if fi, err := os.Stat(p); err == nil {
			n += fi.Size()
		}
		_ = os.Remove(p)
	}
	i := 0
	if kind == "keys" {
		i = 1
	}
	s.used[i] -= n
	if s.used[i] < 0 {
		s.used[i] = 0
	}
}

// expired: whether an item is past its life now.
func (s *Sync) expired(kind string, m itemMeta, now time.Time) bool {
	if kind == "once" {
		return !now.Before(m.Expires) || m.Downloads >= s.Lim.OnceGets
	}
	return now.Sub(m.Touched) >= s.Lim.KeyTTL
}

// pruneAfter: how old a half-written file is before PruneSync takes it for
// a leftover; a younger one may be an upload the service is writing now.
const pruneAfter = time.Hour

// PruneSync deletes what is past its life (the hourly timer, in a process
// of its own beside the service) and returns how many items went.
func PruneSync(dir string, lim SyncLimits, now time.Time) (int, error) {
	s := &Sync{Lim: lim, Dir: dir}
	n := 0
	for _, kind := range []string{"once", "keys"} {
		ents, err := os.ReadDir(filepath.Join(dir, kind))
		if err != nil {
			if os.IsNotExist(err) {
				continue
			}
			return n, err
		}
		for _, e := range ents {
			name := e.Name()
			p := filepath.Join(dir, kind, name)
			switch {
			case strings.HasSuffix(name, ".json"):
				base := strings.TrimSuffix(name, ".json")
				m, ok := s.readMeta(kind, base)
				if !ok || s.expired(kind, m, now) {
					s.remove(kind, base)
					n++
				}
			case strings.HasSuffix(name, ".bin"):
				// Data with no meta: half written.
				if _, err := os.Stat(strings.TrimSuffix(p, ".bin") + ".json"); os.IsNotExist(err) {
					removeOld(p, now)
				}
			case strings.HasSuffix(name, ".tmp"):
				removeOld(p, now)
			}
		}
	}
	return n, nil
}

// removeOld deletes a half-written file once it is pruneAfter old.
func removeOld(p string, now time.Time) {
	if fi, err := os.Stat(p); err == nil && now.Sub(fi.ModTime()) >= pruneAfter {
		_ = os.Remove(p)
	}
}

// ---- HTTP ----

const lockedOut = "too many wrong codes from here, try again in an hour"

// syncBody reads a saves file, into one buffer of the biggest size: a body
// past that isn't one, and the rest of it is only counted.
func syncBody(w http.ResponseWriter, r *http.Request) ([]byte, bool) {
	if r.ContentLength > SyncBody {
		fail(w, 413, "too big for a saves file")
		return nil, false
	}
	in := http.MaxBytesReader(w, r.Body, SyncBody)
	body := make([]byte, LusMax+1)
	n := 0
	var err error
	for n < len(body) && err == nil {
		var k int
		k, err = in.Read(body[n:])
		n += k
	}
	if err == nil {
		if _, err = io.Copy(io.Discard, in); err == nil {
			err = io.EOF
		}
	}
	if err != io.EOF {
		fail(w, 413, "too big for a saves file")
		return nil, false
	}
	if CheckLus(body[:n]) != nil {
		fail(w, 400, "not a saves file")
		return nil, false
	}
	return body[:n], true
}

// inRoom answers a request that holds a saves file, if there is room in b
// for one more. If not, the connection closes with the answer, so that the
// server doesn't wait for the rest of the body first.
func (s *Sync) inRoom(w http.ResponseWriter, b *bodies, a netip.Addr, answer func()) {
	if !b.take(a, s.Lim.Bodies, s.Lim.BodiesAddr) {
		w.Header().Set("Connection", "close")
		fail(w, 503, "busy, try again in a minute")
		return
	}
	defer b.give(a)
	answer()
}

func sendLus(w http.ResponseWriter, status int, b []byte, hdr map[string]string) {
	w.Header().Set("Content-Type", "application/octet-stream")
	w.Header().Set("Cache-Control", "no-store")
	for k, v := range hdr {
		w.Header().Set(k, v)
	}
	w.WriteHeader(status)
	_, _ = w.Write(b)
}

// Serve handles /v1/sync, /v1/key and /v1/pair; false for other paths.
func (s *Sync) Serve(w http.ResponseWriter, r *http.Request, srv *Server) bool {
	p := r.URL.Path
	var kind, rest string
	switch {
	case p == "/v1/sync" || strings.HasPrefix(p, "/v1/sync/"):
		kind, rest = "once", strings.TrimPrefix(strings.TrimPrefix(p, "/v1/sync"), "/")
	case strings.HasPrefix(p, "/v1/key/"):
		kind, rest = "keys", strings.TrimPrefix(p, "/v1/key/")
	case p == "/v1/pair" || strings.HasPrefix(p, "/v1/pair/"):
		kind, rest = "pair", strings.TrimPrefix(strings.TrimPrefix(p, "/v1/pair"), "/")
	default:
		return false
	}
	if !s.Enabled() {
		fail(w, 503, "cross-save is off")
		return true
	}
	now := s.Now()
	a := ClientAddr(r)
	if s.wrong.locked(a, now) {
		fail(w, 429, lockedOut)
		return true
	}
	switch {
	case kind == "once" && rest == "" && r.Method == http.MethodPost:
		s.inRoom(w, &s.reading, a, func() { s.upload(w, r, srv, a, now) })
	case kind == "once" && rest != "" && (r.Method == http.MethodGet || r.Method == http.MethodDelete):
		s.inRoom(w, &s.sending, a, func() { s.oneOff(w, r, a, now, rest) })
	case kind == "keys" && r.Method == http.MethodPut:
		s.inRoom(w, &s.reading, a, func() { s.key(w, r, a, now, rest) })
	case kind == "keys" && (r.Method == http.MethodGet || r.Method == http.MethodDelete):
		s.inRoom(w, &s.sending, a, func() { s.key(w, r, a, now, rest) })
	case kind == "pair" && rest == "" && r.Method == http.MethodPost:
		s.pair(w, r, srv, a, now)
	case kind == "pair" && rest != "" && r.Method == http.MethodGet:
		s.paired(w, a, now, rest)
	default:
		fail(w, 404, "not found")
	}
	return true
}

func (s *Sync) wrongCode(w http.ResponseWriter, a netip.Addr, now time.Time, what string) {
	s.wrong.note(a, s.Lim.WrongHour, s.Lim.Lockout, now)
	s.mu.Lock()
	s.stats[5]++
	s.mu.Unlock()
	fail(w, 404, what)
}

// proof checks the challenge headers, as a report's.
func proof(w http.ResponseWriter, r *http.Request, srv *Server, now time.Time) bool {
	if !srv.Challenges.Use(r.Header.Get("X-LU-Challenge"), r.Header.Get("X-LU-Nonce"), now) {
		fail(w, 403, "the upload check failed, try again")
		return false
	}
	return true
}

// upRefused: the refusal to send when the address is past its upload
// limits, or nil. take counts the upload when it is not.
func (s *Sync) upRefused(w http.ResponseWriter, a netip.Addr, now time.Time, take bool) func() {
	check := s.ups.Allow
	if take {
		check = s.ups.Take
	}
	ok, full := check(a, s.Lim.UploadsHour, s.Lim.UploadsDay, now)
	if full {
		return func() { fail(w, 429, "busy, try again in a minute") }
	}
	if !ok {
		return func() { fail(w, 429, "too many uploads from here, try again later") }
	}
	return nil
}

func (s *Sync) upload(w http.ResponseWriter, r *http.Request, srv *Server, a netip.Addr, now time.Time) {
	if no := s.upRefused(w, a, now, false); no != nil {
		no()
		return
	}
	if !proof(w, r, srv, now) {
		return
	}
	if no := s.upRefused(w, a, now, true); no != nil {
		no()
		return
	}
	// Refused before its body is read, if it can be.
	full := s.onceDay.Full(s.Lim.OnceDay, now)
	var body []byte
	if !full {
		var ok bool
		if body, ok = syncBody(w, r); !ok {
			return
		}
	}
	if full || !s.onceDay.Take(s.Lim.OnceDay, now) {
		s.capHit(fmt.Sprintf("the %d one-off uploads a day are used up", s.Lim.OnceDay))
		fail(w, 429, "the service has had all the uploads it takes today, try again tomorrow")
		return
	}
	for i := 0; i < 3; i++ {
		code := randomCode(8)
		secret, ok := s.slow.of(code, s.Lim.CodeRounds, uploadsWait)
		if !ok {
			s.onceDay.Give(now)
			fail(w, 503, "busy, try again in a minute")
			return
		}
		s.mu.Lock()
		send := s.storeOnce(w, body, now, code, secret)
		s.mu.Unlock()
		if send != nil {
			send()
			return
		}
	}
	s.onceDay.Give(now)
	fail(w, 500, "no free code, try again")
}

// storeOnce stores a checked upload under a new code (s.mu held) and gives
// back what sends the answer once the lock is let go; nil when the code is
// already someone's.
func (s *Sync) storeOnce(w http.ResponseWriter, body []byte, now time.Time, code, secret string) func() {
	name := itemName("once", secret)
	for _, n := range []string{name, itemName("once", code)} { // takeOnce's two
		if _, err := os.Lstat(filepath.Join(s.Dir, "once", n+".json")); !errors.Is(err, os.ErrNotExist) {
			return nil
		}
	}
	sealed := seal("once", secret, []byte(name), body)
	m := itemMeta{Created: now.UTC().Truncate(time.Second), Expires: now.UTC().Add(s.Lim.OnceTTL).Truncate(time.Second)}
	if s.Lim.OnceCap > 0 && s.used[0]+int64(len(sealed))+256 > s.Lim.OnceCap {
		s.onceDay.Give(now)
		return func() {
			s.capHit("the one-off store is full")
			fail(w, 507, "the service is full, try again later")
		}
	}
	dp, _ := s.paths("once", name)
	if err := writeAtomicFile(dp, sealed); err != nil || s.writeMeta("once", name, m) != nil {
		s.remove("once", name)
		s.onceDay.Give(now)
		return func() { fail(w, 500, "the saves couldn't be stored, try again later") }
	}
	s.used[0] += int64(len(sealed)) + 200
	s.stats[0]++
	n := s.stats[0]
	return func() {
		log.Printf("gdl-report: sync: a one-off upload (%d bytes); %d since start", len(body), n)
		reply(w, 200, map[string]any{"code": code, "shown": Shown(code), "expires": m.Expires.Unix(),
			"downloads": s.Lim.OnceGets})
	}
}

func (s *Sync) oneOff(w http.ResponseWriter, r *http.Request, a netip.Addr, now time.Time, typed string) {
	code := NormCode(typed, 8)
	if code == "" {
		s.wrongCode(w, a, now, "no saves for that code")
		return
	}
	secret, ok := s.slow.of(code, s.Lim.CodeRounds, lookupsWait)
	if !ok {
		fail(w, 503, "busy, try again in a minute")
		return
	}
	// Other codes from here may have been wrong while this one waited.
	if s.wrong.locked(a, now) {
		fail(w, 429, lockedOut)
		return
	}
	s.mu.Lock()
	send := s.takeOnce(w, r.Method, a, now, code, secret)
	s.mu.Unlock()
	send()
}

// takeOnce downloads or deletes a one-off code's saves (s.mu held) and
// gives back what sends the answer once the lock is let go.
func (s *Sync) takeOnce(w http.ResponseWriter, method string, a netip.Addr, now time.Time, code, secret string) func() {
	name := itemName("once", secret)
	m, ok := s.readMeta("once", name)
	if !ok {
		// A code from before the slow hash is its own secret.
		secret = code
		name = itemName("once", secret)
		m, ok = s.readMeta("once", name)
	}
	if ok && s.expired("once", m, now) {
		s.remove("once", name)
		ok = false
	}
	if !ok {
		return func() { s.wrongCode(w, a, now, "no saves for that code: it may have expired") }
	}
	if method == http.MethodDelete {
		s.remove("once", name)
		return func() { w.WriteHeader(204) }
	}
	dp, _ := s.paths("once", name)
	sealed, err := os.ReadFile(dp)
	var body []byte
	if err == nil {
		body, err = open("once", secret, []byte(name), sealed)
	}
	if err != nil || CheckLus(body) != nil {
		s.remove("once", name)
		return func() { fail(w, 500, "the saves for that code are damaged") }
	}
	m.Downloads++
	if m.Downloads >= s.Lim.OnceGets {
		s.remove("once", name)
	} else if s.writeMeta("once", name, m) != nil {
		return func() { fail(w, 500, "try again later") }
	}
	s.stats[1]++
	return func() {
		sendLus(w, 200, body, map[string]string{"X-LU-Downloads-Left": strconv.Itoa(s.Lim.OnceGets - m.Downloads),
			"X-LU-Expires": strconv.FormatInt(m.Expires.Unix(), 10)})
	}
}

// count takes one push or pull of a key for today; false past the limit.
func (s *Sync) count(name string, push bool, now time.Time) bool {
	day := now.UTC().Format("2006-01-02")
	c := s.perKey[name]
	if c == nil || c.day != day {
		c = &keyCount{day: day}
		s.perKey[name] = c
	}
	if push {
		if c.pushes >= s.Lim.PushesDay {
			return false
		}
		c.pushes++
	} else {
		if c.pulls >= s.Lim.PullsDay {
			return false
		}
		c.pulls++
	}
	return true
}

func revAD(name string, rev int64) []byte {
	return []byte(name + ":" + strconv.FormatInt(rev, 10))
}

// readKey opens a key's saves at its meta's revision. A push that broke off
// between the data and the meta left the data one revision on: then that
// one is read, and m and the stored meta put right.
func (s *Sync) readKey(key, name string, m *itemMeta) ([]byte, error) {
	dp, _ := s.paths("keys", name)
	sealed, err := os.ReadFile(dp)
	if err != nil {
		return nil, err
	}
	body, err := open("keys", key, revAD(name, m.Revision), sealed)
	if err != nil {
		if body, err = open("keys", key, revAD(name, m.Revision+1), sealed); err == nil {
			m.Revision++
			log.Printf("gdl-report: sync: finished a push that broke off")
			_ = s.writeMeta("keys", name, *m)
		}
	}
	if err == nil && CheckLus(body) != nil {
		err = ErrLus
	}
	return body, err
}

func (s *Sync) key(w http.ResponseWriter, r *http.Request, a netip.Addr, now time.Time, typed string) {
	key := NormCode(typed, 20)
	if key == "" {
		s.wrongCode(w, a, now, "no saves for that sync key")
		return
	}
	name := itemName("keys", key)
	if r.Method != http.MethodPut {
		s.mu.Lock()
		send := s.pull(w, r.Method, a, now, key, name)
		s.mu.Unlock()
		send()
		return
	}
	want, err := strconv.ParseInt(strings.Trim(strings.TrimSpace(r.Header.Get("If-Match")), `"`), 10, 64)
	if err != nil || want < 0 {
		fail(w, 428, "If-Match: the revision this push replaces (0 for a new sync key)")
		return
	}
	// Refused, or counted, before its body is read. The checks come again
	// after it: another device may have pushed meanwhile.
	s.mu.Lock()
	m, have, no := s.pushable(w, a, now, key, name, want)
	if no == nil {
		no = s.countPush(w, a, now, name, have)
	}
	s.mu.Unlock()
	if no != nil {
		no()
		return
	}
	body, ok := syncBody(w, r)
	if !ok {
		return
	}
	s.mu.Lock()
	m, have, send := s.pushable(w, a, now, key, name, want)
	if send == nil {
		send = s.push(w, now, key, name, m, have, body)
	}
	s.mu.Unlock()
	send()
}

// live reads a key's meta (s.mu held); have is false for a key with
// nothing here, or past its life.
func (s *Sync) live(name string, now time.Time) (m itemMeta, have bool) {
	m, have = s.readMeta("keys", name)
	if have && s.expired("keys", m, now) {
		s.remove("keys", name)
		have = false
	}
	return m, have
}

// pull downloads or deletes a sync key's saves (s.mu held) and gives back
// what sends the answer once the lock is let go.
func (s *Sync) pull(w http.ResponseWriter, method string, a netip.Addr, now time.Time, key, name string) func() {
	m, have := s.live(name, now)
	if !have {
		return func() { s.wrongCode(w, a, now, "no saves for that sync key") }
	}
	if method == http.MethodDelete {
		s.remove("keys", name)
		return func() { w.WriteHeader(204) }
	}
	if !s.count(name, false, now) {
		return func() { fail(w, 429, "this sync key has pulled enough today, try again tomorrow") }
	}
	got, err := s.readKey(key, name, &m)
	if err != nil {
		return func() { fail(w, 500, "the saves for that sync key couldn't be read") }
	}
	m.Touched = now.UTC()
	_ = s.writeMeta("keys", name, m)
	s.stats[3]++
	return func() {
		sendLus(w, 200, got, map[string]string{"X-LU-Revision": strconv.FormatInt(m.Revision, 10)})
	}
}

// pushable: the key's meta when want is the revision stored (0 for a new
// key), else what sends the refusal (s.mu held).
func (s *Sync) pushable(w http.ResponseWriter, a netip.Addr, now time.Time, key, name string, want int64) (m itemMeta, have bool, no func()) {
	if m, have = s.live(name, now); !have {
		if want != 0 {
			no = func() { s.wrongCode(w, a, now, "no saves for that sync key: sync may have been turned off") }
		}
		return itemMeta{}, false, no
	}
	if want == m.Revision {
		return m, true, nil
	}
	// The stored saves go back, so it counts as a pull.
	if !s.count(name, false, now) {
		return m, true, func() { fail(w, 429, "this sync key has pulled enough today, try again tomorrow") }
	}
	got, err := s.readKey(key, name, &m)
	if err != nil {
		return m, true, func() { fail(w, 500, "the saves for that sync key couldn't be read") }
	}
	if want == m.Revision {
		return m, true, nil // readKey put the revision right, and it is this push's
	}
	return m, true, func() {
		sendLus(w, 409, got, map[string]string{"X-LU-Revision": strconv.FormatInt(m.Revision, 10)})
	}
}

// countPush counts a push for the key and, when the key is new, for the
// address's uploads; what sends the refusal when it is past them (s.mu held).
func (s *Sync) countPush(w http.ResponseWriter, a netip.Addr, now time.Time, name string, have bool) func() {
	if !have {
		if no := s.upRefused(w, a, now, true); no != nil {
			return no
		}
	}
	if !s.count(name, true, now) {
		return func() { fail(w, 429, "this sync key has pushed enough today, try again tomorrow") }
	}
	return nil
}

// push stores body as the next revision of a key that pushable passed (s.mu
// held), and gives back what sends the answer once the lock is let go.
func (s *Sync) push(w http.ResponseWriter, now time.Time, key, name string, m itemMeta, have bool, body []byte) func() {
	next := m.Revision + 1
	sealed := seal("keys", key, revAD(name, next), body)
	if s.Lim.KeysCap > 0 && !have && s.used[1]+int64(len(sealed))+256 > s.Lim.KeysCap {
		return func() {
			s.capHit("the sync key store is full")
			fail(w, 507, "the service is full, try again later")
		}
	}
	dp, _ := s.paths("keys", name)
	// The data first: after a crash between the two the old meta stays,
	// and readKey finds the data one revision on. The same push sent
	// again names the old revision and goes over it.
	if err := writeAtomicFile(dp, sealed); err != nil {
		return func() { fail(w, 500, "the saves couldn't be stored, try again later") }
	}
	nm := itemMeta{Created: m.Created, Revision: next, Touched: now.UTC()}
	if !have {
		nm.Created = now.UTC().Truncate(time.Second)
		s.used[1] += int64(len(sealed)) + 200
	}
	if err := s.writeMeta("keys", name, nm); err != nil {
		return func() { fail(w, 500, "the saves couldn't be stored, try again later") }
	}
	s.stats[2]++
	return func() { reply(w, 200, map[string]any{"revision": next}) }
}

func (s *Sync) pair(w http.ResponseWriter, r *http.Request, srv *Server, a netip.Addr, now time.Time) {
	var in struct {
		Key string `json:"key"`
	}
	if !proof(w, r, srv, now) {
		return
	}
	b, err := io.ReadAll(http.MaxBytesReader(w, r.Body, 1024))
	if err != nil || json.Unmarshal(b, &in) != nil {
		fail(w, 400, `send {"key": "..."}`)
		return
	}
	key := NormCode(in.Key, 20)
	s.mu.Lock()
	send := s.addPair(w, a, now, key)
	s.mu.Unlock()
	send()
}

// addPair makes a pairing code for a key that has saves here (s.mu held)
// and gives back what sends the answer once the lock is let go.
func (s *Sync) addPair(w http.ResponseWriter, a netip.Addr, now time.Time, key string) func() {
	m, have := s.readMeta("keys", itemName("keys", key))
	if key == "" || !have || s.expired("keys", m, now) {
		return func() { s.wrongCode(w, a, now, "no saves for that sync key: push once first") }
	}
	for k, p := range s.pairs {
		if !now.Before(p.expires) {
			delete(s.pairs, k)
		}
	}
	if len(s.pairs) >= s.Lim.MaxPairs {
		return func() { fail(w, 503, "busy, try again in a minute") }
	}
	var code, name string
	for {
		code = randomCode(8)
		name = itemName("pair", code)
		if _, taken := s.pairs[name]; !taken {
			break
		}
	}
	exp := now.Add(s.Lim.PairTTL)
	s.pairs[name] = pairing{sealed: seal("pair", code, []byte(name), []byte(key)), expires: exp}
	s.stats[4]++
	return func() { reply(w, 200, map[string]any{"code": code, "shown": Shown(code), "expires": exp.Unix()}) }
}

func (s *Sync) paired(w http.ResponseWriter, a netip.Addr, now time.Time, typed string) {
	code := NormCode(typed, 8)
	name := itemName("pair", code)
	s.mu.Lock()
	p, ok := s.pairs[name]
	delete(s.pairs, name)
	s.mu.Unlock()
	var key []byte
	var err error
	if ok && now.Before(p.expires) && code != "" {
		key, err = open("pair", code, []byte(name), p.sealed)
	}
	if !ok || code == "" || !now.Before(p.expires) || err != nil {
		s.wrongCode(w, a, now, "no pairing for that code: it lasts 10 minutes and works once")
		return
	}
	reply(w, 200, map[string]string{"key": string(key)})
}
