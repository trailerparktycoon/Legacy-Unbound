package main

import (
	"bytes"
	"compress/gzip"
	"encoding/binary"
	"encoding/json"
	"runtime"
	"strings"
	"testing"
)

type tfile struct {
	name string
	data []byte
}

func gz(b []byte) []byte {
	var out bytes.Buffer
	w := gzip.NewWriter(&out)
	_, _ = w.Write(b)
	_ = w.Close()
	return out.Bytes()
}

// build makes a bundle; edit may change the manifest before it's written.
func build(files []tfile, edit func(m map[string]any)) []byte {
	var list []any
	var body []byte
	for _, f := range files {
		z := gz(f.data)
		list = append(list, map[string]any{"name": f.name, "size": len(f.data), "gz": len(z)})
		body = append(body, z...)
	}
	m := map[string]any{"format": 1, "version": "1.2.3", "platform": "windows", "os": "Windows 11",
		"gpu": "Some GPU", "description": "It crashed\nin the second level.", "files": list}
	if edit != nil {
		edit(m)
	}
	js, _ := json.Marshal(m)
	return rawBundle(js, body)
}

func rawBundle(manifest, body []byte) []byte {
	b := []byte(Magic)
	b = binary.LittleEndian.AppendUint32(b, uint32(len(manifest)))
	b = append(b, manifest...)
	return append(b, body...)
}

func okFiles() []tfile {
	return []tfile{{"report.txt", []byte("Legacy Unbound 1.2.3\r\nall fine\t\n")}, {"gdl.log", []byte("line one\nline two é\n")}}
}

func wantBad(t *testing.T, b []byte, rule string) {
	t.Helper()
	_, err := ParseBundle(b)
	if err == nil {
		t.Fatalf("accepted; want %q", rule)
	}
	if _, ok := err.(*BadBundle); !ok || !strings.Contains(err.Error(), rule) {
		t.Fatalf("got %v; want %q", err, rule)
	}
}

func TestBundleGood(t *testing.T) {
	b := build(okFiles(), nil)
	m, err := ParseBundle(b)
	if err != nil {
		t.Fatal(err)
	}
	if m.Version != "1.2.3" || m.Platform != "windows" || len(m.Files) != 2 {
		t.Fatalf("manifest %+v", m)
	}
	// Every allowed name, an empty file and unknown keys pass.
	var fs []tfile
	for _, n := range []string{"report.txt", "gdl.log", "last-run.log", "previous-run.log", "gdl.ini",
		"netplay-stats.txt", "exit-state.txt", "missing.txt", "fatal.txt", "crash-20261128-123456.txt",
		"crash-tick12345.txt", "desync-42-host.txt", "desync-42-join.txt"} {
		fs = append(fs, tfile{n, []byte("x\n")})
	}
	fs = append(fs, tfile{"crash-tick1.txt", nil})
	if _, err := ParseBundle(build(fs, func(m map[string]any) { m["extra"] = "ok"; m["version"] = "10.0" })); err != nil {
		t.Fatal(err)
	}
	for _, p := range []string{"linux", "steamdeck", "mac", "switch"} {
		if _, err := ParseBundle(build(okFiles(), func(m map[string]any) { m["platform"] = p })); err != nil {
			t.Fatalf("%s: %v", p, err)
		}
	}
}

func TestBundleFraming(t *testing.T) {
	good := build(okFiles(), nil)
	wantBad(t, []byte("LUR"), "not a report file")
	wantBad(t, append([]byte("LUR2"), good[4:]...), "not a report file")
	b := append([]byte(nil), good...)
	binary.LittleEndian.PutUint32(b[4:], MaxManifest+1)
	wantBad(t, b, "bad length")
	binary.LittleEndian.PutUint32(b[4:], 0)
	wantBad(t, b, "bad length")
	binary.LittleEndian.PutUint32(b[4:], uint32(len(good)))
	wantBad(t, b, "cut short")
	wantBad(t, rawBundle([]byte("{not json"), nil), "not valid")
	wantBad(t, rawBundle([]byte(`{"format":1}{}`), nil), "more after it")
	wantBad(t, rawBundle([]byte(`[1,2]`), nil), "not valid")
	wantBad(t, rawBundle([]byte(`{"format":1,"format":1}`), nil), "twice")
	wantBad(t, rawBundle([]byte{'{', 0xff, '}'}, nil), "not UTF-8")
	wantBad(t, append(good, 0), "don't add up")
	wantBad(t, good[:len(good)-1], "don't add up")
	big := rawBundle(append([]byte(`{"x":"`), append(bytes.Repeat([]byte("a"), MaxManifest), '"', '}')...), nil)
	wantBad(t, big, "bad length")
}

func TestBundleManifestRules(t *testing.T) {
	cases := []struct {
		edit func(m map[string]any)
		rule string
	}{
		{func(m map[string]any) { m["format"] = 2 }, "format"},
		{func(m map[string]any) { delete(m, "format") }, "format"},
		{func(m map[string]any) { m["version"] = "dev" }, "released versions"},
		{func(m map[string]any) { m["version"] = "1.2-rc1" }, "released versions"},
		{func(m map[string]any) { m["version"] = "1" }, "released versions"},
		{func(m map[string]any) { m["version"] = "1.2.3.4.5" }, "released versions"},
		{func(m map[string]any) { m["version"] = "12345.1" }, "released versions"},
		{func(m map[string]any) { m["platform"] = "ps2" }, "platform"},
		{func(m map[string]any) { m["platform"] = "Windows" }, "platform"},
		{func(m map[string]any) { m["os"] = strings.Repeat("a", 201) }, "system name"},
		{func(m map[string]any) { m["os"] = "two\nlines" }, "system name"},
		{func(m map[string]any) { m["gpu"] = "bell\a" }, "graphics name"},
		{func(m map[string]any) { m["description"] = strings.Repeat("é", 2001) }, "description"},
		{func(m map[string]any) { m["description"] = "esc \x1b[31m" }, "description"},
		{func(m map[string]any) { m["description"] = "nul \x00" }, "description"},
		{func(m map[string]any) { m["files"] = []any{} }, "1 to 24"},
		{func(m map[string]any) { m["files"] = 3 }, "not valid"},
	}
	for i, c := range cases {
		wantBad(t, build(okFiles(), c.edit), c.rule)
		_ = i
	}
	// 2000 characters (more bytes than that) is fine.
	if _, err := ParseBundle(build(okFiles(), func(m map[string]any) {
		m["description"] = strings.Repeat("é", 2000)
	})); err != nil {
		t.Fatal(err)
	}
	var many []tfile
	for i := 0; i < 25; i++ {
		many = append(many, tfile{"crash-tick" + uitoa(uint64(i)) + ".txt", []byte("x")})
	}
	wantBad(t, build(many, nil), "1 to 24")
}

func TestBundleNames(t *testing.T) {
	for _, n := range []string{"../x", "../report.txt", "/etc/passwd", `C:\x.txt`, "gdl.sav", "report.txt/",
		"sub/report.txt", "crash-2026112-123456.txt", "crash-tick.txt", "desync-1-both.txt", "REPORT.TXT",
		"report.txt\x00", ""} {
		wantBad(t, build([]tfile{{n, []byte("x")}}, nil), "not allowed")
	}
	wantBad(t, build([]tfile{{"gdl.log", []byte("a")}, {"gdl.log", []byte("b")}}, nil), "twice")
}

func TestBundleMembers(t *testing.T) {
	// A member that unpacks to more than it says.
	b := build([]tfile{{"gdl.log", []byte("hello world")}}, func(m map[string]any) {
		m["files"].([]any)[0].(map[string]any)["size"] = 5
	})
	wantBad(t, b, "not the size")
	// And to less.
	b = build([]tfile{{"gdl.log", []byte("hello")}}, func(m map[string]any) {
		m["files"].([]any)[0].(map[string]any)["size"] = 50
	})
	wantBad(t, b, "not the size")
	// gz lengths that move bytes between two members.
	b = build(okFiles(), func(m map[string]any) {
		fs := m["files"].([]any)
		fs[0].(map[string]any)["gz"] = fs[0].(map[string]any)["gz"].(int) + 1
		fs[1].(map[string]any)["gz"] = fs[1].(map[string]any)["gz"].(int) - 1
	})
	if _, err := ParseBundle(b); err == nil {
		t.Fatal("shifted members accepted")
	}
	// Two gzip members in one file's bytes.
	z := append(gz([]byte("a")), gz([]byte("b"))...)
	js, _ := json.Marshal(map[string]any{"format": 1, "version": "1.0", "platform": "mac",
		"files": []any{map[string]any{"name": "gdl.log", "size": 1, "gz": len(z)}}})
	wantBad(t, rawBundle(js, z), "extra bytes")
	// Not gzip, and a damaged checksum.
	js, _ = json.Marshal(map[string]any{"format": 1, "version": "1.0", "platform": "mac",
		"files": []any{map[string]any{"name": "gdl.log", "size": 3, "gz": 20}}})
	wantBad(t, rawBundle(js, bytes.Repeat([]byte("z"), 20)), "not gzip")
	z = gz([]byte("abc"))
	z[len(z)-8] ^= 1
	js, _ = json.Marshal(map[string]any{"format": 1, "version": "1.0", "platform": "mac",
		"files": []any{map[string]any{"name": "gdl.log", "size": 3, "gz": len(z)}}})
	wantBad(t, rawBundle(js, z), "damaged")
	// Declared sizes past 8 MB.
	b = build(okFiles(), func(m map[string]any) {
		fs := m["files"].([]any)
		fs[0].(map[string]any)["size"] = MaxUnpacked
		fs[1].(map[string]any)["size"] = 1
	})
	wantBad(t, b, "too big unpacked")
}

func TestBundleText(t *testing.T) {
	wantBad(t, build([]tfile{{"gdl.log", []byte("a\x00b")}}, nil), "not plain text")
	wantBad(t, build([]tfile{{"gdl.log", []byte("a\x1bb")}}, nil), "not plain text")
	wantBad(t, build([]tfile{{"gdl.log", []byte("a\xffb")}}, nil), "not plain text")
	wantBad(t, build([]tfile{{"gdl.log", []byte("cut \xe2\x82")}}, nil), "not plain text")
	wantBad(t, build([]tfile{{"gdl.log", []byte("\xed\xa0\x80")}}, nil), "not plain text") // a surrogate
	// A long valid text with multi-byte characters across the copy's blocks.
	long := bytes.Repeat([]byte("ab€😀\r\n\t"), 40000)
	if _, err := ParseBundle(build([]tfile{{"gdl.log", long}}, nil)); err != nil {
		t.Fatal(err)
	}
}

func TestTextCheckSplits(t *testing.T) {
	s := []byte("x€😀é y")
	for cut := 0; cut <= len(s); cut++ {
		for cut2 := cut; cut2 <= len(s); cut2++ {
			c := &textCheck{}
			_, e1 := c.Write(s[:cut])
			_, e2 := c.Write(s[cut:cut2])
			_, e3 := c.Write(s[cut2:])
			if e1 != nil || e2 != nil || e3 != nil || c.Close() != nil {
				t.Fatalf("split %d %d refused", cut, cut2)
			}
		}
	}
	c := &textCheck{}
	_, _ = c.Write([]byte{0xe2})
	if _, err := c.Write([]byte{'a'}); err == nil {
		t.Fatal("broken character across writes accepted")
	}
}

// A zip bomb: a few KB of gzip that would unpack to 16 MB, said to be 100
// bytes. It is refused after unpacking about that much.
func TestBundleZipBomb(t *testing.T) {
	bomb := gz(make([]byte, 16<<20))
	if len(bomb) > 200<<10 {
		t.Fatalf("bomb is %d bytes", len(bomb))
	}
	js, _ := json.Marshal(map[string]any{"format": 1, "version": "1.0", "platform": "linux",
		"files": []any{map[string]any{"name": "gdl.log", "size": 100, "gz": len(bomb)}}})
	b := rawBundle(js, bomb)
	var before, after runtime.MemStats
	runtime.GC()
	runtime.ReadMemStats(&before)
	_, err := ParseBundle(b)
	runtime.ReadMemStats(&after)
	if err == nil {
		t.Fatal("bomb accepted")
	}
	if got := after.TotalAlloc - before.TotalAlloc; got > 4<<20 {
		t.Fatalf("checking the bomb allocated %d bytes", got)
	}
	// Said to be its real size, it is past 8 MB.
	js, _ = json.Marshal(map[string]any{"format": 1, "version": "1.0", "platform": "linux",
		"files": []any{map[string]any{"name": "gdl.log", "size": 16 << 20, "gz": len(bomb)}}})
	wantBad(t, rawBundle(js, bomb), "out of range")
	// 8 MB of text in all is the most.
	nine := gz(bytes.Repeat([]byte("a"), 9<<20))
	js, _ = json.Marshal(map[string]any{"format": 1, "version": "1.0", "platform": "linux",
		"files": []any{map[string]any{"name": "gdl.log", "size": 9 << 20, "gz": len(nine)}}})
	wantBad(t, rawBundle(js, nine), "out of range")
}

func FuzzParseBundle(f *testing.F) {
	f.Add(build(okFiles(), nil))
	f.Add(build([]tfile{{"crash-tick7.txt", nil}}, nil))
	f.Add(build([]tfile{{"gdl.log", []byte("a\x00")}}, nil))
	f.Add(rawBundle([]byte(`{"format":1,"version":"1.0","platform":"mac","files":[{"name":"gdl.log","size":1,"gz":1}]}`), []byte{0}))
	f.Add([]byte("LUR1\x00\x00\x00\x00"))
	f.Fuzz(func(t *testing.T, b []byte) {
		m, err := ParseBundle(b)
		if err != nil {
			if _, ok := err.(*BadBundle); !ok {
				t.Fatalf("an error that isn't a rule: %v", err)
			}
			return
		}
		var sum int64
		for _, f := range m.Files {
			if !AllowedName(f.Name) {
				t.Fatalf("accepted name %q", f.Name)
			}
			sum += f.Size
		}
		if sum > MaxUnpacked || !Platforms[m.Platform] || !versionRE.MatchString(m.Version) {
			t.Fatalf("accepted %+v", m)
		}
	})
}

// The manifest reads the same to every reader: no key twice, or in a case
// that only some of them take for the field.
func TestBundleKeysOneWay(t *testing.T) {
	z := gz([]byte("x"))
	n := uitoa(uint64(len(z)))
	file := `{"name":"gdl.log","size":1,"gz":` + n + `}`
	js := func(top, files string) []byte {
		return rawBundle([]byte(`{"format":1,"version":"1.0","platform":"mac",`+top+`"files":[`+files+`]}`), z)
	}
	if _, err := ParseBundle(js("", file)); err != nil {
		t.Fatal(err)
	}
	for _, c := range []struct{ top, files, rule string }{
		{`"PLATFORM":"linux",`, file, "wrong case"},
		{`"Version":"9.9",`, file, "wrong case"},
		{`"o\u017f":"x",`, file, "wrong case"}, // a long s folds to s
		{`"Files":[],`, file, "wrong case"},
		{"", `{"name":"gdl.log","size":1,"gz":` + n + `,"Name":"gdl.ini"}`, "wrong case"},
		{"", `{"NAME":"gdl.log","size":1,"gz":` + n + `}`, "wrong case"},
		{"", `{"name":"gdl.log","size":1,"SIZE":1,"gz":` + n + `}`, "wrong case"},
		{"", `{"name":"gdl.ini","name":"gdl.log","size":1,"gz":` + n + `}`, "twice"},
		{"", `{"name":"gdl.log","x":1,"x":2,"size":1,"gz":` + n + `}`, "twice"},
		{"", file + `,{"GZ":1}`, "wrong case"},
	} {
		wantBad(t, js(c.top, c.files), c.rule)
	}
	// Keys the service doesn't know pass in any case, once each.
	if _, err := ParseBundle(js(`"Extra":1,"extra":2,`, `{"name":"gdl.log","size":1,"gz":`+n+`,"Note":1,"note":2}`)); err != nil {
		t.Fatal(err)
	}
	for _, files := range []string{"null", "3", `"x"`, "[]", file + ",null"} {
		if _, err := ParseBundle(js("", files)); err == nil {
			t.Errorf("a file list of %s accepted", files)
		}
	}
}
