package main

// Cleaning a report before it is stored. A player's settings hold their
// cross-save sync key, and a log can hold a request's address with a key or
// a save code in it (sync.go). Whoever has one can open the saves behind
// it, so the store keeps none: their characters become *, one for one.
// Blanked are
//
//   - the value of key in gdl.ini's [sync] section, however it is written;
//   - that key everywhere else in the report, in any spelling NormCode
//     reads as the same key;
//   - what follows /v1/key/, /v1/sync/ and /v1/pair/.
//
// A value that isn't a whole key (20 symbols) opens nothing, and a short one
// could be a word of the log, so it is blanked on its own line only. A
// report with nothing to blank is stored byte for byte.
//
// Reports are cleaned one at a time, unpacked one file at a time, so uploads
// that arrive together don't each need memory for a whole report.

import (
	"bytes"
	"compress/gzip"
	"encoding/binary"
	"encoding/json"
	"errors"
	"io"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
	"unicode/utf8"
)

const (
	keyLen  = 20  // a sync key's symbols
	codeLen = 8   // a one-off or pairing code's
	maxKeys = 256 // different keys looked for in one report; the game writes one
)

// ErrClean: a report that couldn't be cleaned, so must not be stored. It
// says no more, as the reason could quote the report.
var ErrClean = errors.New("the report couldn't be cleaned")

// Cleaner cleans reports, one at a time.
type Cleaner struct{ mu sync.Mutex }

// Clean returns the bundle to store for b, which ParseBundle accepted as m,
// and whether anything was blanked; b itself when nothing was.
func (c *Cleaner) Clean(b []byte, m *Manifest) (out []byte, hit bool, err error) {
	c.mu.Lock()
	defer c.mu.Unlock()
	defer func() {
		if recover() != nil {
			out, hit, err = nil, false, ErrClean
		}
	}()
	if out, hit, err = clean(b, m, MaxBody); err != nil {
		return nil, false, ErrClean
	}
	return out, hit, nil
}

// clean is Clean for a bundle of at most limit bytes.
func clean(b []byte, m *Manifest, limit int) ([]byte, bool, error) {
	head := 8 + int(binary.LittleEndian.Uint32(b[4:8]))
	files := append([]File(nil), m.Files...)
	segs := make([][]byte, len(files))
	big, rest := int64(0), b[head:]
	for i, f := range files {
		segs[i], rest = rest[:f.GZ:f.GZ], rest[f.GZ:]
		big = max(big, f.Size)
	}
	buf := make([]byte, big)
	keys := &keySet{}
	for i, f := range files {
		if f.Name == "gdl.ini" {
			t, err := unpack(segs[i], buf[:f.Size])
			if err != nil {
				return nil, false, err
			}
			syncKeys(t, func(from, to int) { keys.find(t[from:to]) })
		}
	}
	hit := false
	largest := -1 // of the files packed again
	var zw packer
	for i, f := range files {
		t, err := unpack(segs[i], buf[:f.Size])
		if err != nil {
			return nil, false, err
		}
		t, found := blank(t, keys, f.Name == "gdl.ini")
		if !found {
			continue
		}
		hit = true
		if segs[i], err = zw.pack(t); err != nil {
			return nil, false, err
		}
		files[i].Size, files[i].GZ = int64(len(t)), int64(len(segs[i]))
		if largest < 0 || files[i].GZ > files[largest].GZ {
			largest = i
		}
	}
	strs, found := blankStrings(b[8:head], keys)
	if !hit && !found {
		return b, false, nil
	}
	var man []byte
	var n int
	for try := 0; ; try++ {
		var err error
		if man, err = setSizes(strs, files); err != nil {
			return nil, false, err
		}
		n = 8 + len(man)
		for _, s := range segs {
			n += len(s)
		}
		if n <= limit {
			break
		}
		// Go can pack a file larger than its sender did. Past the limit the
		// largest gives up its oldest lines, as the game's own reports do.
		if largest < 0 || try == 4 {
			return nil, false, ErrClean
		}
		f := &files[largest]
		t, err := unpack(segs[largest], buf[:f.Size])
		if err == nil {
			t = cutOldest(t, int(int64(n-limit)*f.Size/f.GZ*11/10)+4096)
			segs[largest], err = zw.pack(t)
		}
		if err != nil {
			return nil, false, err
		}
		f.Size, f.GZ = int64(len(t)), int64(len(segs[largest]))
	}
	out := append(make([]byte, 0, n), Magic...)
	out = binary.LittleEndian.AppendUint32(out, uint32(len(man)))
	out = append(out, man...)
	for _, s := range segs {
		out = append(out, s...)
	}
	// What is stored has to read back as a report.
	if _, err := ParseBundle(out); err != nil {
		return nil, false, err
	}
	return out, true, nil
}

// packer packs files, each into one gzip member.
type packer struct{ zw *gzip.Writer }

func (p *packer) pack(t []byte) ([]byte, error) {
	var z bytes.Buffer
	if p.zw == nil {
		p.zw = gzip.NewWriter(&z)
	} else {
		p.zw.Reset(&z)
	}
	_, err := p.zw.Write(t)
	if err == nil {
		err = p.zw.Close()
	}
	return z.Bytes(), err
}

// cutOldest drops at least n bytes from the start of t, up to a line's end,
// and says so there in the game's words (src/report/report.c).
func cutOldest(t []byte, n int) []byte {
	const mark = "[earlier lines cut]\n"
	n += len(mark)
	if n >= len(t) {
		return t[:0]
	}
	at := min(next(t, n, '\n')+1, len(t)) - len(mark)
	copy(t[at:], mark)
	return t[at:]
}

// unpack fills buf from one gzip member that ParseBundle has checked.
func unpack(seg, buf []byte) ([]byte, error) {
	zr, err := gzip.NewReader(bytes.NewReader(seg))
	if err == nil {
		_, err = io.ReadFull(zr, buf)
	}
	return buf, err
}

// ---- the manifest ----

// blankStrings blanks inside every string of a JSON text and leaves the rest
// of it as it was.
func blankStrings(raw []byte, keys *keySet) ([]byte, bool) {
	var out []byte
	from := 0
	for i := 0; i < len(raw); i++ {
		if raw[i] != '"' {
			continue
		}
		end := i + 1
		for raw[end] != '"' {
			if raw[end] == '\\' {
				end++
			}
			end++
		}
		end++
		var s string
		if json.Unmarshal(raw[i:end], &s) == nil {
			if t, hit := blank([]byte(s), keys, false); hit {
				out = appendJSON(append(out, raw[from:i]...), t)
				from = end
			}
		}
		i = end - 1
	}
	if from == 0 {
		return raw, false
	}
	return append(out, raw[from:]...), true
}

// appendJSON adds s as a JSON string, never longer than it was sent.
func appendJSON(out, s []byte) []byte {
	const hex = "0123456789abcdef"
	out = append(out, '"')
	for _, c := range s {
		switch {
		case c == '"' || c == '\\':
			out = append(out, '\\', c)
		case c >= 0x20:
			out = append(out, c)
		case strings.IndexByte("\b\t\n\f\r", c) >= 0:
			out = append(out, '\\', "btn?fr"[c-'\b'])
		default:
			out = append(out, '\\', 'u', '0', '0', hex[c>>4], hex[c&15])
		}
	}
	return append(out, '"')
}

// setSizes writes the files' sizes into the manifest. Every key it doesn't
// know stays, and so does the order.
func setSizes(raw []byte, files []File) ([]byte, error) {
	seen := map[string]bool{}
	return eachMember(raw, func(name string, v json.RawMessage) (json.RawMessage, error) {
		if seen[name] {
			return nil, nil // two names that differed only in what was blanked
		}
		seen[name] = true
		if !strings.EqualFold(name, "files") { // as encoding/json matches it
			return v, nil
		}
		var list []json.RawMessage
		if err := json.Unmarshal(v, &list); err != nil || len(list) != len(files) {
			return nil, ErrClean
		}
		for i := range list {
			var err error
			list[i], err = eachMember(list[i], func(name string, v json.RawMessage) (json.RawMessage, error) {
				switch {
				case strings.EqualFold(name, "size"):
					return json.Marshal(files[i].Size)
				case strings.EqualFold(name, "gz"):
					return json.Marshal(files[i].GZ)
				}
				return v, nil
			})
			if err != nil {
				return nil, err
			}
		}
		return append(append([]byte{'['}, bytes.Join(rawBytes(list), []byte{','})...), ']'), nil
	})
}

func rawBytes(list []json.RawMessage) [][]byte {
	out := make([][]byte, len(list))
	for i, v := range list {
		out[i] = v
	}
	return out
}

// eachMember puts a JSON object together again from what f makes of each
// member's value; nil leaves the member out.
func eachMember(raw []byte, f func(name string, v json.RawMessage) (json.RawMessage, error)) ([]byte, error) {
	d := json.NewDecoder(bytes.NewReader(raw))
	if t, err := d.Token(); err != nil || t != json.Delim('{') {
		return nil, ErrClean
	}
	out := []byte{'{'}
	for d.More() {
		t, err := d.Token()
		name, ok := t.(string)
		var v json.RawMessage
		if err != nil || !ok || d.Decode(&v) != nil {
			return nil, ErrClean
		}
		if v, err = f(name, v); err != nil {
			return nil, err
		}
		if v == nil {
			continue
		}
		if len(out) > 1 {
			out = append(out, ',')
		}
		out = append(append(appendJSON(out, []byte(name)), ':'), v...)
	}
	return append(out, '}'), nil
}

// ---- one text ----

// blank blanks the keys and codes in t, in place, and says whether there
// were any. Lines stay lines, and t never gets longer.
func blank(t []byte, keys *keySet, ini bool) ([]byte, bool) {
	m := &marks{n: len(t)}
	if ini {
		syncKeys(t, func(from, to int) { m.set(t, from, to) })
	}
	markKeys(t, keys, m)
	markCodes(t, m)
	if m.bits == nil {
		return t, false
	}
	k := 0
	for i, c := range t {
		if m.has(i) && c != '\n' && c != '\r' {
			if c&0xC0 == 0x80 {
				continue // the rest of a character already blanked
			}
			c = '*'
		}
		t[k] = c
		k++
	}
	return t[:k], true
}

// marks: the bytes of a text to blank, a bit each. All are found before any
// is blanked, so none hides another.
type marks struct {
	n    int
	bits []uint64 // nil while there are none
}

func (m *marks) has(i int) bool { return m.bits != nil && m.bits[i/64]>>(i%64)&1 != 0 }

func (m *marks) set(t []byte, from, to int) {
	if len(bytes.Trim(t[from:to], "*\r\n")) == 0 {
		return // blanked before
	}
	if m.bits == nil {
		m.bits = make([]uint64, (m.n+63)/64)
	}
	for i := from; i < to; i++ {
		m.bits[i/64] |= 1 << (i % 64)
	}
}

// syncKeys calls f with where each value of key in gdl.ini's [sync] section
// is. It reads the file as the game does (read_file in
// src/platform/sdl/config.c), and takes a little more for a key: one behind a
// comment mark, in quotes, after a lone CR, or under a section without its
// closing bracket.
func syncKeys(t []byte, f func(from, to int)) {
	in := false
	for at := 0; at < len(t); {
		end := next(t, at, '\n')
		for at < end {
			stop := next(t[:end], at, '\r')
			line := bytes.TrimLeft(t[at:stop], " \t\ufeff")
			text := bytes.TrimLeft(line, " \t\ufeff#;")
			at, stop = stop-len(text), stop+1
			if len(text) == 0 {
				at = stop
				continue
			}
			if text[0] == '[' {
				name, _, closed := bytes.Cut(text[1:], []byte("]"))
				is := bytes.EqualFold(bytes.TrimSpace(name), []byte("sync"))
				// A header the game would skip can start the section, not end it.
				if is || (closed && len(text) == len(line)) {
					in = is
				}
				at = stop
				continue
			}
			v := keyValue(t[at:end]) // to the line's end, as the game reads it
			if !in || v == 0 {
				at = stop
				continue
			}
			from, to := at+v, end
			for from < to && isSpace(t[from]) {
				from++
			}
			for from < to && isSpace(t[to-1]) {
				to--
			}
			if from < to {
				f(from, to)
			}
			break
		}
		at = end + 1
	}
}

// keyValue: where the value starts in a line that sets key, 0 in any other.
func keyValue(line []byte) int {
	const skip = " \t\r\"'"
	s := bytes.TrimLeft(line, skip)
	if !hasFold(s, "key") {
		return 0
	}
	if s = bytes.TrimLeft(s[len("key"):], skip); len(s) == 0 || s[0] != '=' {
		return 0
	}
	return len(line) - len(s) + 1
}

// next: where c is next in t from at on, or t's end.
func next(t []byte, at int, c byte) int {
	if i := bytes.IndexByte(t[at:], c); i >= 0 {
		return at + i
	}
	return len(t)
}

func isSpace(c byte) bool { return c == ' ' || (c >= '\t' && c <= '\r') }

// ---- keys ----

// symbol: what each byte is in a code, as NormCode reads it: 0 to 31, stop
// for the letter no code has (U), gap for anything but a letter or a digit.
const (
	stop = 0xFE
	gap  = 0xFF
)

var symbol = func() (t [256]byte) {
	for i := range t {
		c := byte(i)
		if c >= 'a' && c <= 'z' {
			c -= 'a' - 'A'
		}
		switch {
		case c == 'O':
			c = '0'
		case c == 'I' || c == 'L':
			c = '1'
		}
		if j := strings.IndexByte(CodeAlphabet, c); j >= 0 {
			t[i] = byte(j)
		} else if c == 'U' {
			t[i] = stop
		} else {
			t[i] = gap
		}
	}
	return t
}()

// syncKey is 20 symbols, 5 bits each.
type syncKey struct{ hi, lo uint64 }

func (k syncKey) push(c byte) syncKey {
	return syncKey{(k.hi<<5 | k.lo>>59) & (1<<36 - 1), k.lo<<5 | uint64(c)}
}

// keySet: the keys to look for.
type keySet struct {
	m    map[syncKey]bool
	hint [512]uint64 // a bit for each key's last 3 symbols: most places need no look in m
}

func (s *keySet) add(k syncKey) {
	if len(s.m) < maxKeys {
		if s.m == nil {
			s.m = map[syncKey]bool{}
		}
		s.m[k] = true
		s.hint[k.lo>>6&511] |= 1 << (k.lo & 63)
	}
}

func (s *keySet) has(k syncKey) bool {
	return s.hint[k.lo>>6&511]>>(k.lo&63)&1 != 0 && s.m[k]
}

// find adds the keys in a setting's value: every run of whole words that
// makes 20 symbols. That is the value itself when the game can use it, and
// also the key of one with quotes or a comment.
func (s *keySet) find(v []byte) {
	spell(v, func(k syncKey, from, to int) {
		if (from == 0 || symbol[v[from-1]] == gap) && (to == len(v) || symbol[v[to]] == gap) && plainKey(v[from:to]) {
			s.add(k)
		}
	})
}

// plainKey: nothing between the symbols but spaces and dashes of any kind.
func plainKey(v []byte) bool {
	for _, c := range v {
		if symbol[c] == gap && c != '-' && !isSpace(c) && c < utf8.RuneSelf {
			return false
		}
	}
	return true
}

// markKeys marks every place one of the keys is spelled.
func markKeys(t []byte, keys *keySet, m *marks) {
	if len(keys.m) == 0 {
		return
	}
	done := 0
	spell(t, func(k syncKey, from, to int) {
		if keys.has(k) {
			m.set(t, max(from, done), to)
			done = to
		}
	})
}

// spell calls f for every 20 symbols in a row in t, whatever is between them
// that isn't a letter or a digit.
func spell(t []byte, f func(k syncKey, from, to int)) {
	var k syncKey
	var at [32]int // where the last symbols are
	n := 0
	for i := 0; i < len(t); i++ {
		c, from := symbol[t[i]], i
		if c >= stop {
			if c == stop {
				n = 0
				continue
			}
			// The two letters outside ASCII whose capitals are in it: a
			// dotless i (I) and a long s (S). NormCode takes both.
			if i+1 == len(t) || (t[i] != 0xC4 && t[i] != 0xC5) {
				continue
			}
			if t[i] == 0xC4 && t[i+1] == 0xB1 {
				c = symbol['I']
			} else if t[i] == 0xC5 && t[i+1] == 0xBF {
				c = symbol['S']
			} else {
				continue
			}
			i++
		}
		k = k.push(c)
		at[n%32] = from
		n++
		if n >= keyLen {
			f(k, at[(n-keyLen)%32], i+1)
		}
	}
}

// ---- codes in addresses ----

// markCodes marks what follows /v1/key/, /v1/sync/ and /v1/pair/, with the
// slashes as they are, percent-encoded or JSON-escaped.
func markCodes(t []byte, m *marks) {
	for i := 0; i+1 < len(t); i++ {
		if t[i]|0x20 != 'v' || t[i+1] != '1' {
			continue
		}
		p := i + 2
		s := slash(t[p:])
		if p += s; s == 0 {
			continue
		}
		n := codeLen
		if hasFold(t[p:], "key") {
			p, n = p+3, keyLen
		} else if hasFold(t[p:], "sync") || hasFold(t[p:], "pair") {
			p += 4
		} else {
			continue
		}
		if s = slash(t[p:]); s == 0 {
			continue
		}
		p += s
		end := codeEnd(t, p, n, m)
		m.set(t, p, end)
		i = end - 1
	}
}

func hasFold(t []byte, s string) bool {
	return len(t) >= len(s) && bytes.EqualFold(t[:len(s)], []byte(s))
}

// slash: how long the slash (or slashes) at the start of t is, 0 for none.
func slash(t []byte) int {
	n := 0
	for {
		r := bytes.TrimLeft(t[n:min(len(t), n+8)], `\`)
		esc := min(len(t), n+8) - n - len(r)
		switch {
		case len(r) > 0 && r[0] == '/':
			n += esc + 1
		case esc > 0 && hasFold(r, "u002f"):
			n += esc + 5
		case hasFold(r, "%2f"):
			n += esc + 3
		case hasFold(r, "%252f"):
			n += esc + 5
		default:
			return n
		}
	}
}

// codeEnd: where the code that starts at p ends: at a space, a quote or a
// punctuation mark that ends an address, unless a key that is blanked goes
// through it. One of n symbols typed in groups goes on to its last group.
func codeEnd(t []byte, p, n int, m *marks) int {
	run := func(at int) int {
		for at < len(t) && t[at] != '\n' && t[at] != '\r' &&
			(m.has(at) || (t[at] > ' ' && strings.IndexByte("\"'`<>()[]{}|\\,;:", t[at]) < 0)) {
			at++
		}
		return at
	}
	end := run(p)
	have := symbols(t[p:end])
	for g := end; have > 0 && have < n && g < len(t) && t[g] == ' '; {
		from := g + 1
		for g = from; g < len(t) && (symbol[t[g]] < stop || t[g] == '-'); g++ {
		}
		if g == from || (g < len(t) && symbol[t[g]] == stop) {
			break
		}
		if have += symbols(t[from:g]); have == n {
			return run(g)
		}
	}
	return end
}

func symbols(t []byte) int {
	n := 0
	for _, c := range t {
		if symbol[c] < stop {
			n++
		}
	}
	return n
}

// ---- the reports already stored ----

// Cleaned is what CleanStored did, in reports.
type Cleaned struct{ Seen, Cleaned, Failed int }

// CleanStored cleans every report in the store's folder that needs it, or
// with dry only counts them. The service may be running: a file is written
// aside and renamed over the old one, and a report that Prune deletes
// meanwhile is let go. A report keeps the time it was received, so its life
// stays the same. A second run finds nothing to do, and finishes what a run
// that was stopped left undone.
func CleanStored(dir string, dry bool) (Cleaned, error) {
	var n Cleaned
	ents, err := os.ReadDir(dir)
	if err != nil {
		return n, err
	}
	var c Cleaner
	for _, e := range ents {
		if !e.IsDir() || !ValidCode(e.Name()) {
			continue
		}
		p := filepath.Join(dir, e.Name())
		hit, err := cleanFolder(&c, p, dry)
		if err != nil && goneSoon(p) {
			continue
		}
		if err != nil {
			n.Failed++
		}
		n.Seen++
		if hit {
			n.Cleaned++
		}
	}
	return n, nil
}

// goneSoon: whether Prune has deleted a report's folder, or is about to be
// done with it.
func goneSoon(p string) bool {
	for try := 0; try < 10; try++ {
		if _, err := os.Stat(p); os.IsNotExist(err) {
			return true
		}
		time.Sleep(10 * time.Millisecond)
	}
	return false
}

func cleanFolder(c *Cleaner, p string, dry bool) (bool, error) {
	b, err := os.ReadFile(filepath.Join(p, "report.lur"))
	if err != nil {
		return false, err
	}
	m, err := ParseBundle(b)
	if err != nil {
		return false, err
	}
	out, hit, err := c.Clean(b, m)
	if err != nil || dry {
		return hit, err
	}
	// Prune goes by the folder's own time when meta.json can't be read.
	fi, err := os.Stat(p)
	if err != nil {
		return false, err
	}
	defer func() { _ = os.Chtimes(p, time.Time{}, fi.ModTime()) }()
	if hit {
		if err := replaceFile(filepath.Join(p, "report.lur"), out); err != nil {
			return false, err
		}
	}
	var mt Meta
	mb, err := os.ReadFile(filepath.Join(p, "meta.json"))
	if err != nil || json.Unmarshal(mb, &mt) != nil || mt.Size == int64(len(out)) {
		return hit, nil
	}
	mt.Size = int64(len(out))
	mb, _ = json.Marshal(mt)
	return hit, replaceFile(filepath.Join(p, "meta.json"), append(mb, '\n'))
}

// replaceFile writes b beside path and renames it over path, so a reader
// gets the old file or the new one, whole.
func replaceFile(path string, b []byte) error {
	dir := filepath.Dir(path)
	f, err := os.CreateTemp(dir, ".clean-*") // only its owner can read it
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
		err = os.Rename(f.Name(), path)
	}
	if err != nil {
		_ = os.Remove(f.Name())
		return err
	}
	if d, err := os.Open(dir); err == nil {
		_ = d.Sync() // the rename itself; not every system can
		_ = d.Close()
	}
	return nil
}
