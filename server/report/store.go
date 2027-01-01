package main

// Where accepted reports go. Each is a folder named by its code:
//
//	<dir>/LU-XXXXX-XXXXX/report.lur   the bundle, as Cleaner left it (clean.go)
//	<dir>/LU-XXXXX-XXXXX/meta.json    {"code","received","version","platform","size"}
//
// A report is written into <dir>/.incoming-<code> and renamed into place,
// so a folder with a code's name is always whole. The store refuses new
// reports past its byte cap and never deletes old ones to make room; -prune
// deletes those older than the keep time.

import (
	"crypto/rand"
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"sync"
	"time"
)

// CodeAlphabet: 32 symbols, no I, L, O or U.
const CodeAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"

// KeepDays: how long a report is kept, as gdl-report-prune.service says too.
// Players are promised 30 days in all. The prune runs daily, so a report can
// be some hours past this, or a day when a run is missed, when the weekly
// backup takes it; the backup is kept 21 days (server/deploy/
// setup_backups.py). 8 + 1 + 21 = 30.
const KeepDays = 8

var codeRE = regexp.MustCompile(`^LU-[0-9A-HJKMNP-TV-Z]{5}-[0-9A-HJKMNP-TV-Z]{5}$`)

// NewCode makes a random LU-XXXXX-XXXXX code.
func NewCode() string {
	var b [10]byte
	if _, err := rand.Read(b[:]); err != nil {
		panic(err)
	}
	out := []byte("LU-00000-00000")
	j := 3
	for _, c := range b {
		if j == 8 {
			j++
		}
		out[j] = CodeAlphabet[c&31]
		j++
	}
	return string(out)
}

// ValidCode: whether s looks like a code NewCode makes.
func ValidCode(s string) bool { return codeRE.MatchString(s) }

// Meta is what meta.json holds.
type Meta struct {
	Code     string    `json:"code"`
	Received time.Time `json:"received"`
	Version  string    `json:"version"`
	Platform string    `json:"platform"`
	Size     int64     `json:"size"`
}

// ErrFull: the store is at its cap.
var ErrFull = errors.New("the report store is full")

// Store is the report folder.
type Store struct {
	Dir string
	Cap int64 // bytes in all (0: no cap)

	mu   sync.Mutex
	used int64
}

// OpenStore makes the folder if needed, clears half-written reports and
// counts what is there.
func OpenStore(dir string, cap int64) (*Store, error) {
	if err := os.MkdirAll(dir, 0o700); err != nil {
		return nil, err
	}
	s := &Store{Dir: dir, Cap: cap}
	ents, err := os.ReadDir(dir)
	if err != nil {
		return nil, err
	}
	for _, e := range ents {
		if strings.HasPrefix(e.Name(), ".incoming-") {
			_ = os.RemoveAll(filepath.Join(dir, e.Name()))
		}
	}
	return s, s.Recount()
}

// Recount counts the bytes stored again (another process may have pruned).
func (s *Store) Recount() error {
	n, err := dirBytes(s.Dir)
	s.mu.Lock()
	s.used = n
	s.mu.Unlock()
	return err
}

// Used: bytes stored.
func (s *Store) Used() int64 {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.used
}

func dirBytes(dir string) (int64, error) {
	var n int64
	err := filepath.WalkDir(dir, func(p string, d os.DirEntry, err error) error {
		if err != nil {
			return nil
		}
		if !d.IsDir() {
			if fi, err := d.Info(); err == nil {
				n += fi.Size()
			}
		}
		return nil
	})
	return n, err
}

// Save stores a checked bundle under a new code and returns it.
func (s *Store) Save(bundle []byte, m *Manifest, now time.Time) (string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	var code string
	for i := 0; ; i++ {
		code = NewCode()
		if _, err := os.Lstat(filepath.Join(s.Dir, code)); errors.Is(err, os.ErrNotExist) {
			break
		}
		if i > 10 {
			return "", errors.New("no free code")
		}
	}
	meta, _ := json.Marshal(Meta{Code: code, Received: now.UTC().Truncate(time.Second), Version: m.Version,
		Platform: m.Platform, Size: int64(len(bundle))})
	meta = append(meta, '\n')
	size := int64(len(bundle) + len(meta))
	if s.Cap > 0 && s.used+size > s.Cap {
		return "", ErrFull
	}
	tmp := filepath.Join(s.Dir, ".incoming-"+code)
	if err := os.Mkdir(tmp, 0o700); err != nil {
		return "", err
	}
	err := writeSync(filepath.Join(tmp, "report.lur"), bundle)
	if err == nil {
		err = writeSync(filepath.Join(tmp, "meta.json"), meta)
	}
	if err == nil {
		err = os.Rename(tmp, filepath.Join(s.Dir, code))
	}
	if err != nil {
		_ = os.RemoveAll(tmp)
		return "", err
	}
	s.used += size
	return code, nil
}

func writeSync(path string, b []byte) error {
	f, err := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0o600)
	if err != nil {
		return err
	}
	if _, err = f.Write(b); err == nil {
		err = f.Sync()
	}
	if cerr := f.Close(); err == nil {
		err = cerr
	}
	return err
}

// Prune deletes the reports received more than keep ago (by meta.json, or
// the folder's time when that can't be read) and returns how many.
func Prune(dir string, keep time.Duration, now time.Time) (int, error) {
	ents, err := os.ReadDir(dir)
	if err != nil {
		return 0, err
	}
	n := 0
	for _, e := range ents {
		if !e.IsDir() || !ValidCode(e.Name()) {
			continue
		}
		p := filepath.Join(dir, e.Name())
		when := time.Time{}
		if b, err := os.ReadFile(filepath.Join(p, "meta.json")); err == nil {
			var m Meta
			if json.Unmarshal(b, &m) == nil {
				when = m.Received
			}
		}
		if when.IsZero() {
			if fi, err := e.Info(); err == nil {
				when = fi.ModTime()
			}
		}
		if now.Sub(when) > keep {
			err := os.RemoveAll(p)
			for try := 0; err != nil && try < 10; try++ {
				time.Sleep(10 * time.Millisecond) // CleanStored may be writing in it
				err = os.RemoveAll(p)
			}
			if err != nil {
				return n, err
			}
			n++
		}
	}
	return n, nil
}
