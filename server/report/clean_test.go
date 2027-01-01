package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"math/rand"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"strings"
	"sync"
	"testing"
	"time"
	"unicode/utf8"
)

// A key and a code made up for these tests; the key has a 0 and a 1.
const (
	tKey   = "8D2KXQ7MNP4RT0VW3Y1Z"
	tShown = "8D2KX-Q7MNP-4RT0V-W3Y1Z"
	tCode  = "7K3MQ9XA"
)

// The [sync] section as the game writes it (src/platform/sdl/config.c).
func gameIni(key string) string {
	return "# Legacy Unbound settings. Environment variables\n[net]\nmode = off\n\n[report]\nurl = \n\n[sync]\n" +
		"# your sync key, made by Saves > Sync > Turn on sync; empty = sync off. Anyone with\n" +
		"# it can read and replace your saves: never share it\nkey = " + key + "\n" +
		"# where Upload, Download and Sync go: empty = the project's service (or the report\n" +
		"# service's url above); off = never\nurl = \n"
}

// folded: a text as a reader of codes sees it, by NormCode's rules and the
// game's (gdl_sync_norm): no spaces, dashes or line ends, one case, O as 0,
// I and L as 1.
func folded(s string) string {
	return strings.Map(func(r rune) rune {
		switch r {
		case ' ', '-', '\t', '\r', '\n':
			return -1
		case 'O':
			return '0'
		case 'I', 'L':
			return '1'
		}
		return r
	}, strings.ToUpper(s))
}

type opened struct {
	m     *Manifest
	raw   string // the manifest
	files map[string]string
}

func openBundle(t testing.TB, b []byte) opened {
	t.Helper()
	m, err := ParseBundle(b)
	if err != nil {
		t.Fatalf("the bundle doesn't parse: %v", err)
	}
	l := int(b[4]) | int(b[5])<<8 | int(b[6])<<16
	o := opened{m: m, raw: string(b[8 : 8+l]), files: map[string]string{}}
	rest := b[8+l:]
	for _, f := range m.Files {
		d, err := unpack(rest[:f.GZ], make([]byte, f.Size))
		if err != nil {
			t.Fatal(err)
		}
		o.files[f.Name] = string(d)
		rest = rest[f.GZ:]
	}
	return o
}

// everything: all the text of a bundle, the manifest's strings unescaped.
func (o opened) everything() []string {
	var v any
	_ = json.Unmarshal([]byte(o.raw), &v)
	var all []string
	var walk func(v any)
	walk = func(v any) {
		switch v := v.(type) {
		case string:
			all = append(all, v)
		case []any:
			for _, e := range v {
				walk(e)
			}
		case map[string]any:
			for k, e := range v {
				all = append(all, k)
				walk(e)
			}
		}
	}
	walk(v)
	for _, d := range o.files {
		all = append(all, d)
	}
	return all
}

// cleanOK cleans a good bundle and checks what always holds: it still
// parses, a second cleaning changes nothing, and no key in want is left.
func cleanOK(t testing.TB, b []byte, want ...string) (opened, bool) {
	t.Helper()
	in := append([]byte(nil), b...)
	m, err := ParseBundle(b)
	if err != nil {
		t.Fatalf("a bad test bundle: %v", err)
	}
	var c Cleaner
	out, hit, err := c.Clean(b, m)
	if err != nil {
		t.Fatalf("clean: %v", err)
	}
	if !bytes.Equal(b, in) {
		t.Fatal("cleaning changed the bundle it was given")
	}
	if hit == bytes.Equal(out, in) {
		t.Fatalf("hit %v, but the bundle is the same: %v", hit, bytes.Equal(out, in))
	}
	o := openBundle(t, out)
	again, hit2, err := c.Clean(out, o.m)
	if err != nil || hit2 || !bytes.Equal(again, out) {
		t.Fatalf("a second cleaning: hit %v, %v", hit2, err)
	}
	for _, s := range o.everything() {
		for _, k := range want {
			if strings.Contains(folded(s), k) {
				t.Fatalf("%s is still in %.300q", k, s)
			}
		}
	}
	return o, hit
}

func withDescription(d string) func(map[string]any) {
	return func(m map[string]any) { m["description"] = d }
}

// Every way gdl.ini can hold the key, and the key in a log and in the
// description besides.
func TestCleanIni(t *testing.T) {
	lower := strings.ToLower(tShown)
	for name, ini := range map[string]string{
		"as the game writes it": gameIni(tKey),
		"as the game shows it":  gameIni(tShown),
		"windows line ends":     strings.ReplaceAll(gameIni(tKey), "\n", "\r\n"),
		"old mac line ends":     strings.ReplaceAll(gameIni(tKey), "\n", "\r"),
		"no spaces":             "[sync]\nkey=" + tKey,
		"many spaces":           "  [ sync ]  \n\t key \t =   " + tShown + "  \t\n",
		"any case":              "[SYNC]\nKey = " + lower + "\n",
		"spaces in groups":      "[sync]\nkey = " + strings.ReplaceAll(tShown, "-", " ") + "\n",
		"letters for digits":    "[sync]\nkey = 8d2kx-q7mnp-4rtov-w3ylz\n",
		"byte-order mark":       "\ufeff[sync]\nkey = " + tKey + "\n",
		"mark on the key":       "[sync]\n\ufeffkey = " + tKey + "\n",
		"double quotes":         "[sync]\nkey = \"" + tShown + "\"\n",
		"single quotes":         "[sync]\nkey = '" + tShown + "'\n",
		"a quoted name":         "[sync]\n\"key\" = \"" + tKey + "\"\n",
		"a comment after":       "[sync]\nkey = " + tShown + " ; my phone\n",
		"a hash after":          "[sync]\nkey = " + tKey + "# my phone\n",
		"words after":           "[sync]\nkey = " + tShown + " from my phone\n",
		"words before":          "[sync]\nkey = phone " + tShown + "\n",
		"commented out":         "[sync]\n# key = " + tShown + "\n;key=" + tShown + "\n",
		"value commented out":   "[sync]\nkey = ; " + tShown + "\n",
		"section commented out": "[net]\nmode = off\n#[sync]\n#key = " + tShown + "\n",
		"no closing bracket":    "[sync\nkey = " + tKey + "\n",
		"a skipped header":      "[sync]\n#[net]\n[net\nkey = " + tKey + "\n",
		"twice in a section":    "[sync]\nkey = \nkey = " + tKey + "\nkey = " + tShown + "\n",
		"two sections":          "[sync]\nurl = \n[net]\nmode = off\n[Sync]\nkey = " + tKey + "\n",
		"stray returns":         "[sync\r]\r\r\n\rkey\r\r=\r" + tShown + "\r\r\n",
		"far to the right":      "[sync]\n" + strings.Repeat(" ", 3000) + "key" + strings.Repeat(" ", 1000) + "=" + strings.Repeat(" ", 3000) + tKey + "\n",
		"long dashes":           "[sync]\nkey = " + strings.ReplaceAll(tShown, "-", "\u2013") + "\n",
		"nothing else":          "[sync]\nkey=" + tKey,
	} {
		t.Run(name, func(t *testing.T) {
			log := "gdl: start\nthe key " + tKey + " and " + tShown + ", " + lower + ".\n8D2KX Q7MNP 4RTOV W3YLZ\nend\n"
			b := build([]tfile{{"gdl.log", []byte(log)}, {"gdl.ini", []byte(ini)}},
				withDescription("My key is "+tShown+"\nor\n8d2kx-q7mnp-\n4rtov-w3yiz!"))
			o, hit := cleanOK(t, b, tKey)
			if !hit {
				t.Fatal("nothing was blanked")
			}
			if g := o.files["gdl.log"]; !strings.HasPrefix(g, "gdl: start\nthe key *") || !strings.HasSuffix(g, "*\nend\n") {
				t.Fatalf("the log around the key: %q", g)
			}
			if d := o.m.Description; !strings.HasPrefix(d, "My key is *") || !strings.HasSuffix(d, "*!") {
				t.Fatalf("the description around the key: %q", d)
			}
			if g := o.files["gdl.ini"]; utf8.RuneCountInString(g) != utf8.RuneCountInString(ini) {
				t.Fatalf("gdl.ini was %q, is %q", ini, g)
			}
		})
	}
}

// The rest of gdl.ini stays, and one with sync off is left alone.
func TestCleanIniKeepsTheRest(t *testing.T) {
	o, _ := cleanOK(t, build([]tfile{{"gdl.ini", []byte(gameIni(tKey))}}, nil), tKey)
	if o.files["gdl.ini"] != gameIni(strings.Repeat("*", 20)) {
		t.Fatalf("gdl.ini: %q", o.files["gdl.ini"])
	}
	for _, ini := range []string{gameIni(""), "", "[sync]\nkey =\n", "[sync]\nkey\n", "[keyboard]\nkey = Return\n",
		"key = value\n", "[syncs]\nkey = abc\n", "[sync]\nkeys = abc\nmy key = abc\n", "[sync]\n[net]\nkey = abc\n"} {
		b := build([]tfile{{"gdl.ini", []byte(ini)}, {"gdl.log", []byte("sync key = abc\n")}}, nil)
		if _, hit := cleanOK(t, b); hit {
			t.Fatalf("%q was changed", ini)
		}
	}
}

// A value that isn't a whole key is blanked on its own line only.
func TestCleanShortValue(t *testing.T) {
	log := "gdl: on\nthe game is on: 0 1 a none\n0000000000000000 0000000000000000\nABCDE-FGHJK-MNPQR-STVW\n"
	for _, v := range []string{"a", "0", "on", "none", "ABCDE", "the game", "*a", "ABCDE-FGHJK-MNPQR-STVW", "00000000000000000",
		"ABCDE-FGHJK-MNPQR-STVWXYZ", "the game is on: 0 1 a none and more", "ÄÖÜ"} {
		b := build([]tfile{{"gdl.log", []byte(log)}, {"gdl.ini", []byte("[sync]\nkey = " + v + "\nurl = off\n")}},
			withDescription(log))
		o, hit := cleanOK(t, b)
		stars := "[sync]\nkey = " + strings.Repeat("*", utf8.RuneCountInString(v)) + "\nurl = off\n"
		if !hit || o.files["gdl.ini"] != stars {
			t.Fatalf("%q: gdl.ini %q", v, o.files["gdl.ini"])
		}
		if o.files["gdl.log"] != log || o.m.Description != log {
			t.Fatalf("%q: the log %q", v, o.files["gdl.log"])
		}
	}
}

// What follows the three addresses goes, with no key in gdl.ini.
func TestCleanAddresses(t *testing.T) {
	for in, want := range map[string]string{
		"gdl: sync: at start: https://x.example/v1/key/" + tKey + ": Couldn't connect to server\n": "gdl: sync: at start: https://x.example/v1/key/********************: Couldn't connect to server\n",
		"https://x.example/v1/key/" + tKey + " answered with too much":                             "https://x.example/v1/key/******************** answered with too much",
		"/v1/sync/" + tCode + "\r\n/v1/pair/" + tCode + "\r\n":                                     "/v1/sync/********\r\n/v1/pair/********\r\n",
		"/v1/sync/7K3M-Q9XA, /v1/pair/7k3m q9xa.":                                                  "/v1/sync/*********, /v1/pair/**********",
		"/v1/key/8D2KX Q7MNP 4RT0V W3Y1Z is mine":                                                  "/v1/key/*********************** is mine",
		"/v1/key/8D2KX said the log":                                                               "/v1/key/***** said the log",
		"/V1/KEY/" + tKey + "?a=b&c":                                                               "/V1/KEY/" + strings.Repeat("*", 26),
		"url=https%3A%2F%2Fx.example%2Fv1%2fkey%2F" + tKey + " x":                                  "url=https%3A%2F%2Fx.example%2Fv1%2fkey%2F******************** x",
		"%252Fv1%252Fsync%252F" + tCode + "\n":                                                     "%252Fv1%252Fsync%252F********\n",
		`{"url":"https:\/\/x.example\/v1\/key\/` + tKey + `","n":1}`:                               `{"url":"https:\/\/x.example\/v1\/key\/********************","n":1}`,
		`\u002fv1\u002Fpair\u002f` + tCode + `\n`:                                                  `\u002fv1\u002Fpair\u002f********\n`,
		`\\\/v1\\\/pair\\\/` + tCode + `\\n`:                                                       `\\\/v1\\\/pair\\\/********\\n`,
		"//v1//key//" + tKey + "/v1/sync/" + tCode + "\n":                                          "//v1//key//*************************************\n",
		"v1/key/" + tKey:                        "v1/key/********************",
		"/v1/key/a /v1/key/é /v1/key/ /v1/key/": "/v1/key/* /v1/key/* /v1/key/ /v1/key/",
		"/v1/challenge /v1/key /v1/sync\n/v1/keys/x /v1/syncing/x /v2/key/x /v1/key/<key> /v1/pair": "/v1/challenge /v1/key /v1/sync\n/v1/keys/x /v1/syncing/x /v2/key/x /v1/key/<key> /v1/pair",
	} {
		b := build([]tfile{{"last-run.log", []byte(in)}, {"crash-tick1.txt", []byte("x" + in)}}, withDescription(strings.ReplaceAll(in, "\r", "")))
		o, hit := cleanOK(t, b)
		if o.files["last-run.log"] != want || o.files["crash-tick1.txt"] != "x"+want ||
			o.m.Description != strings.ReplaceAll(want, "\r", "") || hit != (in != want) {
			t.Errorf("%q\n got %q\nwant %q\n and %q", in, o.files["last-run.log"], want, o.m.Description)
		}
	}
}

// A key that runs through the end of an address, or through the address.
func TestCleanKeyOverAddress(t *testing.T) {
	const log = "/v1/sync/8D2K:XQ7MNP4RT0VW3Y1Z.x y\n(/v1/pair/7K3M) 8D2KX/Q7MNP/4RT0V/W3Y1Z/v1/key/z\n"
	want := "/v1/sync/" + strings.Repeat("*", 23) + " y\n(/v1/pair/****) " + strings.Repeat("*", 23) + "/v1/key/*\n"
	o, _ := cleanOK(t, build([]tfile{{"gdl.log", []byte(log)}, {"gdl.ini", []byte(gameIni(tKey))}}, nil), tKey)
	if o.files["gdl.log"] != want {
		t.Fatalf("got %q\nwant %q", o.files["gdl.log"], want)
	}
}

// The key at every place around the sizes a file is read in, and split over
// lines there.
func TestCleanBlockEdges(t *testing.T) {
	for _, edge := range []int{4096, 32768} {
		for d := -len(tShown) - 1; d <= 1; d++ {
			pad := strings.Repeat("log line\n", edge/9+1)[:edge+d]
			for _, k := range []string{tShown, strings.ToLower(tKey), "8D2KX\nQ7MNP\r\n4RT0V\tW3Y1Z"} {
				b := build([]tfile{{"gdl.log", []byte(pad + k + "\ntail\n")}, {"gdl.ini", []byte(gameIni(tKey))}}, nil)
				o, _ := cleanOK(t, b, tKey)
				if g := o.files["gdl.log"]; len(g) != len(pad+k)+6 || !strings.HasPrefix(g, pad) || !strings.HasSuffix(g, "*\ntail\n") {
					t.Fatalf("edge %d%+d: %q", edge, d, g[max(0, len(g)-60):])
				}
			}
		}
	}
}

func allNames() []string {
	names := []string{"report.txt", "gdl.log", "last-run.log", "previous-run.log", "netplay-stats.txt", "exit-state.txt",
		"missing.txt", "fatal.txt", "desync-42-host.txt", "desync-42-join.txt"}
	for i := 0; len(names) < MaxFiles-1; i++ {
		names = append(names, fmt.Sprintf("crash-tick%d.txt", i))
	}
	return append(names, "gdl.ini") // last: the key is known before the files ahead of it are read
}

// 24 files, some empty, some only the key; files without it keep their bytes.
func TestCleanManyFiles(t *testing.T) {
	var fs []tfile
	for i, n := range allNames() {
		fs = append(fs, tfile{n, []byte([]string{"", tKey, tShown + "\n", "no key here\n"}[i%4])})
	}
	fs[len(fs)-1].data = []byte(gameIni(tKey))
	b := build(fs, nil)
	o, hit := cleanOK(t, b, tKey)
	if !hit || len(o.m.Files) != MaxFiles {
		t.Fatalf("hit %v, %d files", hit, len(o.m.Files))
	}
	was, _ := ParseBundle(b)
	for i, f := range fs[:len(fs)-1] {
		want := []string{"", strings.Repeat("*", 20), strings.Repeat("*", 23) + "\n", "no key here\n"}[i%4]
		if o.files[f.name] != want || o.m.Files[i].Name != f.name {
			t.Fatalf("%s: %q", f.name, o.files[f.name])
		}
		if (i%4 == 0 || i%4 == 3) && o.m.Files[i] != was.Files[i] {
			t.Fatalf("%s was packed again", f.name)
		}
	}
	// One empty file, one file that is only the key, one key line and no more.
	cleanOK(t, build([]tfile{{"gdl.ini", nil}}, nil))
	cleanOK(t, build([]tfile{{"gdl.log", nil}, {"gdl.ini", []byte("[sync]\nkey=" + tKey)}}, nil), tKey)
}

// A report with nothing to blank is stored as it came.
func TestCleanNothing(t *testing.T) {
	for _, b := range [][]byte{build(okFiles(), nil), build([]tfile{{"gdl.ini", []byte(gameIni(""))}, {"gdl.log", nil}}, nil),
		build([]tfile{{"gdl.log", []byte("sync 8D2KX-Q7MNP v1 key\n")}}, func(m map[string]any) { m["extra"] = "/v1/key" })} {
		m, _ := ParseBundle(b)
		out, hit, err := new(Cleaner).Clean(b, m)
		if err != nil || hit || !bytes.Equal(out, b) {
			t.Fatalf("hit %v, %v, same %v", hit, err, bytes.Equal(out, b))
		}
	}
}

// Keys of the manifest the service doesn't know survive, and so do odd but
// allowed ways to write it.
func TestCleanManifest(t *testing.T) {
	ini, log := gz([]byte(gameIni(tKey))), gz([]byte("fine\n"))
	js := fmt.Sprintf(`{ "future" : {"a":[1, 2.50, null, true, "say \"%s\" \u002fv1\/key\/%s"], "n": 1e3},
 "format":1,"version":"1.2.3","platform":"linux","os":"Li\u006eux \\ \u00e9 é","gpu":"%s","description":"tab\there\n\u0022%s\u0022 \u2028",
 "files":[{"name":"gdl.ini","mtime":123,"size":%d,"gz":%d,"tag":"x"},{"gz":%d,"size":5,"name":"gdl.log"}],"%s":1,"%s":2, "zz":"é"}`,
		tShown, tKey, strings.ToLower(tShown), tShown, len(gameIni(tKey)), len(ini), len(log), tKey, strings.ToLower(tKey))
	o, _ := cleanOK(t, rawBundle([]byte(js), append(append([]byte(nil), ini...), log...)), tKey)
	var v map[string]any
	if err := json.Unmarshal([]byte(o.raw), &v); err != nil {
		t.Fatal(err)
	}
	s23, s20 := strings.Repeat("*", 23), strings.Repeat("*", 20)
	if got := fmt.Sprint(v["future"]); got != `map[a:[1 2.5 <nil> true say "`+s23+`" /v1/key/`+s20+`] n:1000]` {
		t.Fatalf("future: %s", got)
	}
	if !strings.Contains(o.raw, `[1, 2.50, null, true, `) || v["zz"] != "é" || v[s20] != 1.0 {
		t.Fatalf("the manifest: %s", o.raw)
	}
	if v["os"] != `Linux \ é é` || v["gpu"] != s23 || v["description"] != "tab\there\n\""+s23+"\" \u2028" {
		t.Fatalf("the manifest: %s", o.raw)
	}
	f := v["files"].([]any)[0].(map[string]any)
	if f["mtime"] != 123.0 || f["tag"] != "x" || int(f["size"].(float64)) != len(o.files["gdl.ini"]) {
		t.Fatalf("a file's entry: %v", f)
	}
}

// The limits hold after cleaning too: the longest description, and files as
// big as they may be, none of it growing.
func TestCleanStaysInLimits(t *testing.T) {
	d := strings.Repeat("/v1/key/a ", 200)
	big := bytes.Repeat([]byte("/v1/key/b\n"), MaxUnpacked/10)
	o, _ := cleanOK(t, build([]tfile{{"gdl.log", big}}, withDescription(d)))
	if o.m.Description != strings.Repeat("/v1/key/* ", 200) || len(o.files["gdl.log"]) != len(big) {
		t.Fatal("a description or a log changed its length")
	}
}

// noise: text that hardly packs, n bytes in lines.
func noise(r *rand.Rand, n int) []byte {
	const hex = "0123456789abcdef"
	b := make([]byte, n)
	for i := range b {
		b[i] = hex[r.Intn(16)]
		if i%80 == 79 {
			b[i] = '\n'
		}
	}
	return b
}

// A report that packs larger here than its sender packed it, past the limit:
// its largest log loses its oldest lines, not the report.
func TestCleanOverTheLimit(t *testing.T) {
	log := append(append([]byte("first line\n"+tShown+"\n"), noise(rand.New(rand.NewSource(1)), 400_000)...), "\nthe end\n"...)
	b := build([]tfile{{"report.txt", []byte("fine\n")}, {"gdl.log", log}, {"gdl.ini", []byte(gameIni(tKey))}}, nil)
	m, err := ParseBundle(b)
	if err != nil {
		t.Fatal(err)
	}
	for _, limit := range []int{len(b), len(b) - 1000, len(b) * 9 / 10, len(b) / 3} {
		out, hit, err := clean(b, m, limit)
		if err != nil || !hit || len(out) > limit || len(out) < limit*3/4-2048 {
			t.Fatalf("limit %d: %d bytes, hit %v, %v", limit, len(out), hit, err)
		}
		g := openBundle(t, out).files["gdl.log"]
		if whole := limit == len(b); strings.HasPrefix(g, "first line\n") != whole ||
			strings.HasPrefix(g, "[earlier lines cut]\n") == whole || !strings.HasSuffix(g, "\nthe end\n") {
			t.Fatalf("limit %d: %.60q", limit, g)
		}
	}
	if out, _, err := clean(b, m, 100); out != nil || err == nil {
		t.Fatal("a report in 100 bytes")
	}
	if got := cutOldest([]byte("short\n"), 10); len(got) != 0 {
		t.Fatalf("a short file: %q", got)
	}
}

// report_get.py, which the maintainer reads reports with, takes what is stored.
func TestCleanReportGet(t *testing.T) {
	py := ""
	for _, p := range []string{"python3", "python"} { // one that starts: Windows has a stub
		if exec.Command(p, "-c", "").Run() == nil {
			py = p
			break
		}
	}
	if py == "" {
		t.Skip("no Python")
	}
	dir := t.TempDir()
	args := []string{"-c", `import json,sys
sys.path.insert(0, sys.argv[1])
import report_get
for p in sys.argv[2:]:
    man, files = report_get.unpack(open(p, "rb").read())
    print(json.dumps([man["description"], [[n, d.decode()] for n, d in files]]))`, filepath.Join("..", "deploy")}
	var want []opened
	var fs []tfile
	for i, n := range allNames() {
		fs = append(fs, tfile{n, []byte(strings.Repeat("é "+tShown+"\r\n", i))})
	}
	fs[len(fs)-1].data = []byte(gameIni(tKey))
	for i, b := range [][]byte{build(fs, withDescription("my key: "+tShown+" \"é\"\n")),
		build([]tfile{{"gdl.ini", []byte("[sync]\nkey=" + tKey)}, {"gdl.log", nil}}, nil),
		build([]tfile{{"gdl.log", []byte("https://x.example/v1/key/" + tKey)}}, nil)} {
		m, _ := ParseBundle(b)
		out, hit, err := new(Cleaner).Clean(b, m)
		if err != nil || !hit {
			t.Fatalf("bundle %d: hit %v, %v", i, hit, err)
		}
		p := filepath.Join(dir, fmt.Sprint(i))
		if err := os.WriteFile(p, out, 0o600); err != nil {
			t.Fatal(err)
		}
		args = append(args, p)
		want = append(want, openBundle(t, out))
	}
	cmd := exec.Command(py, args...)
	cmd.Env = append(os.Environ(), "PYTHONDONTWRITEBYTECODE=1", "PYTHONIOENCODING=utf-8")
	text, err := cmd.CombinedOutput()
	if err != nil {
		t.Fatalf("report_get.py: %v\n%s", err, text)
	}
	lines := strings.Split(strings.TrimSpace(string(text)), "\n")
	if len(lines) != len(want) {
		t.Fatalf("%d answers for %d bundles", len(lines), len(want))
	}
	for i, l := range lines {
		var got struct {
			desc  string
			files [][2]string
		}
		if err := json.Unmarshal([]byte(l), &[]any{&got.desc, &got.files}); err != nil {
			t.Fatal(err)
		}
		if got.desc != want[i].m.Description || len(got.files) != len(want[i].files) {
			t.Fatalf("bundle %d: %+v", i, got)
		}
		for _, f := range got.files {
			if want[i].files[f[0]] != f[1] {
				t.Fatalf("bundle %d: %s differs", i, f[0])
			}
		}
	}
}

// ---- through the service ----

// What an uploaded report leaves on disk has no key or code in it, and the
// player's answer is the same as for any other report.
func TestReportStoredWithoutKey(t *testing.T) {
	r := newRig(t, testLimits(), 0)
	b := build([]tfile{{"gdl.log", []byte("gdl: sync: at start: https://x.example/v1/key/" + tKey + ": Couldn't connect\n" +
		"/v1/sync/" + tCode + "\n")}, {"gdl.ini", []byte(gameIni(tKey))}}, withDescription("key "+tShown))
	code, out := r.send("192.0.2.1:5000", b)
	c, _ := out["code"].(string)
	if code != 200 || len(out) != 1 || !ValidCode(c) {
		t.Fatalf("%d %v", code, out)
	}
	if code, out := r.send("192.0.2.1:5000", build(okFiles(), nil)); code != 200 || len(out) != 1 {
		t.Fatalf("a report without a key: %d %v", code, out)
	}
	got, err := os.ReadFile(filepath.Join(r.dir, "reports", c, "report.lur"))
	if err != nil {
		t.Fatal(err)
	}
	for _, s := range openBundle(t, got).everything() {
		if strings.Contains(folded(s), tKey) || strings.Contains(s, tCode) {
			t.Fatalf("stored: %q", s)
		}
	}
	var m Meta
	mb, _ := os.ReadFile(filepath.Join(r.dir, "reports", c, "meta.json"))
	if json.Unmarshal(mb, &m) != nil || m.Size != int64(len(got)) {
		t.Fatalf("meta %s for %d bytes", mb, len(got))
	}
	if n := r.s.cleaned.Load(); n != 1 {
		t.Fatalf("%d counted as cleaned", n)
	}
}

// A report that can't be cleaned isn't stored, and the answer is the one for
// a report that couldn't be.
func TestReportNotCleaned(t *testing.T) {
	r := newRig(t, testLimits(), 0)
	r.s.clean = func([]byte, *Manifest) ([]byte, bool, error) { return nil, false, ErrClean }
	code, out := r.send("192.0.2.1:5000", build([]tfile{{"gdl.ini", []byte(gameIni(tKey))}}, nil))
	if code != 500 || errMsg(out) != "the report couldn't be stored, try again later" {
		t.Fatalf("%d %v", code, out)
	}
	if ents, _ := os.ReadDir(filepath.Join(r.dir, "reports")); len(ents) != 0 || r.s.Store.Used() != 0 || r.s.Global.n != 0 {
		t.Fatalf("%d entries, %d bytes, %d of the day's", len(ents), r.s.Store.Used(), r.s.Global.n)
	}
	// Bytes ParseBundle never saw don't get through, nor bring it down.
	for _, b := range [][]byte{nil, []byte("LUR1\xff\xff\xff\xff"), rawBundle([]byte(`{"a`), []byte("x"))} {
		out, hit, err := new(Cleaner).Clean(b, &Manifest{Files: []File{{Name: "gdl.ini", Size: 9, GZ: 9}}})
		if out != nil || hit || !errors.Is(err, ErrClean) {
			t.Fatalf("%q: %q %v %v", b, out, hit, err)
		}
	}
}

// ---- the reports already stored ----

func TestCleanStored(t *testing.T) {
	dir := t.TempDir()
	st, err := OpenStore(dir, 0)
	if err != nil {
		t.Fatal(err)
	}
	put := func(b []byte, at time.Time) string {
		m, err := ParseBundle(b)
		if err != nil {
			t.Fatal(err)
		}
		c, err := st.Save(b, m, at)
		if err != nil {
			t.Fatal(err)
		}
		return c
	}
	bad := build([]tfile{{"gdl.ini", []byte(gameIni(tKey))}, {"gdl.log", []byte(strings.Repeat(tShown+"\n", 50))}}, nil)
	good := build(okFiles(), nil)
	dirty, half, plain, noMeta := put(bad, t0), put(bad, t0.Add(time.Hour)), put(good, t0), put(bad, t0)
	broken := put(good, t0)
	file := func(c, name string) string { return filepath.Join(dir, c, name) }
	// A folder whose meta.json is gone lives by its own time.
	_ = os.Remove(file(noMeta, "meta.json"))
	old := time.Now().Add(-5 * 24 * time.Hour).Truncate(time.Second)
	if err := os.Chtimes(filepath.Join(dir, noMeta), old, old); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(file(broken, "report.lur"), bad[:len(bad)-1], 0o600); err != nil {
		t.Fatal(err)
	}
	// Not reports: left alone and not counted.
	_ = os.MkdirAll(filepath.Join(dir, ".incoming-LU-00000-00000"), 0o700)
	_ = os.WriteFile(filepath.Join(dir, ".incoming-LU-00000-00000", "report.lur"), bad, 0o600)
	_ = os.Mkdir(filepath.Join(dir, "other"), 0o700)

	snap := func() string {
		var s strings.Builder
		_ = filepath.WalkDir(dir, func(p string, d os.DirEntry, err error) error {
			// Its own time: Windows' folder listing, d.Info's, can be a little behind.
			fi, err := os.Stat(p)
			if err != nil {
				t.Fatal(err)
			}
			var b []byte
			if !d.IsDir() {
				b, _ = os.ReadFile(p)
			}
			fmt.Fprintf(&s, "%s %v %v %q\n", p, fi.Mode(), fi.ModTime(), b)
			return nil
		})
		return s.String()
	}
	before := snap()
	if n, err := CleanStored(dir, true); err != nil || n != (Cleaned{5, 3, 1}) {
		t.Fatalf("dry run: %+v %v", n, err)
	}
	if snap() != before {
		t.Fatal("the dry run changed something")
	}
	// A run that was stopped between a report's two files.
	m, _ := ParseBundle(bad)
	out, _, _ := new(Cleaner).Clean(bad, m)
	if err := os.WriteFile(file(half, "report.lur"), out, 0o600); err != nil {
		t.Fatal(err)
	}
	if n, err := CleanStored(dir, false); err != nil || n != (Cleaned{5, 2, 1}) {
		t.Fatalf("%+v %v", n, err)
	}
	for c, at := range map[string]time.Time{dirty: t0, half: t0.Add(time.Hour), plain: t0} {
		b, _ := os.ReadFile(file(c, "report.lur"))
		for _, s := range openBundle(t, b).everything() {
			if strings.Contains(folded(s), tKey) {
				t.Fatalf("the key is still in %q", s)
			}
		}
		var mt Meta
		mb, _ := os.ReadFile(file(c, "meta.json"))
		if json.Unmarshal(mb, &mt) != nil || mt != (Meta{c, at, "1.2.3", "windows", int64(len(b))}) {
			t.Fatalf("meta %s for %d bytes", mb, len(b))
		}
		if ents, _ := os.ReadDir(filepath.Join(dir, c)); len(ents) != 2 {
			t.Fatalf("files left behind: %v", ents)
		}
		if fi, _ := os.Stat(file(c, "report.lur")); runtime.GOOS != "windows" && fi.Mode().Perm() != 0o600 {
			t.Fatalf("mode %v", fi.Mode())
		}
	}
	if b, _ := os.ReadFile(file(plain, "report.lur")); !bytes.Equal(b, good) {
		t.Fatal("a report with nothing to blank changed")
	}
	if b, _ := os.ReadFile(file(broken, "report.lur")); !bytes.Equal(b, bad[:len(bad)-1]) {
		t.Fatal("a report that can't be read changed")
	}
	if fi, _ := os.Stat(filepath.Join(dir, noMeta)); !fi.ModTime().Equal(old) {
		t.Fatalf("the folder's time went from %v to %v", old, fi.ModTime())
	}
	after := snap()
	if n, err := CleanStored(dir, false); err != nil || n != (Cleaned{5, 0, 1}) || snap() != after {
		t.Fatalf("second run: %+v %v", n, err)
	}
	if _, err := CleanStored(filepath.Join(dir, "none"), false); err == nil {
		t.Fatal("no error for a folder that isn't there")
	}
}

// Cleaning the store while the service stores, prunes and reads reports.
func TestCleanStoredWhileRunning(t *testing.T) {
	if runtime.GOOS == "windows" {
		t.Skip("no renaming over a file that is being read; the service runs on Linux")
	}
	dir := t.TempDir()
	st, _ := OpenStore(dir, 0)
	bad := build([]tfile{{"gdl.ini", []byte(gameIni(tKey))}}, nil)
	m, _ := ParseBundle(bad)
	for i := 0; i < 40; i++ {
		if _, err := st.Save(bad, m, t0.Add(time.Duration(i)*time.Hour)); err != nil {
			t.Fatal(err)
		}
	}
	var wg sync.WaitGroup
	run := func(f func()) { wg.Add(1); go func() { defer wg.Done(); f() }() }
	for i := 0; i < 2; i++ { // two at once, too
		run(func() {
			if n, err := CleanStored(dir, false); err != nil || n.Failed != 0 {
				t.Errorf("%+v %v", n, err)
			}
		})
	}
	run(func() {
		for i := 0; i < 20; i++ {
			if _, err := Prune(dir, 0, t0.Add(time.Duration(i)*time.Hour)); err != nil {
				t.Errorf("prune: %v", err)
			}
		}
	})
	run(func() {
		ps, _ := filepath.Glob(filepath.Join(dir, "LU-*", "report.lur"))
		for _, p := range ps {
			if b, err := os.ReadFile(p); err == nil {
				if _, err := ParseBundle(b); err != nil {
					t.Errorf("a reader got half a report: %v", err)
				}
			}
		}
	})
	wg.Wait()
	if n, err := CleanStored(dir, true); err != nil || n.Cleaned != 0 || n.Failed != 0 {
		t.Fatalf("after: %+v %v", n, err)
	}
}

// ---- memory and time ----

// worst is a report as big as one may be, 8 MB unpacked and about 2 MB
// packed, with a key in every line.
func worst(seed int64) []byte {
	r := rand.New(rand.NewSource(seed))
	const line = "gdl: sync: https://x.example/v1/key/" + tKey + ": no " + tShown + "\n"
	for width := 66; ; width-- {
		var log bytes.Buffer
		ini := gameIni(tKey)
		for log.Len() < MaxUnpacked-len(ini)-len(line)-width-1 {
			log.Write(bytes.ReplaceAll(noise(r, width), []byte("\n"), []byte("0")))
			log.WriteString(line)
		}
		if b := build([]tfile{{"gdl.log", log.Bytes()}, {"gdl.ini", []byte(ini)}}, nil); len(b) <= MaxBody {
			return b
		}
	}
}

// Eight worst reports at once: the most memory in use, and the time each
// takes. The unit gives the service 128 MB and a quarter of a core.
func TestCleanEightAtOnce(t *testing.T) {
	if testing.Short() {
		t.Skip("short")
	}
	lim := testLimits()
	lim.ReportsHour, lim.ReportsDay = 0, 0
	r := newRig(t, lim, 0)
	b := worst(1)
	bodies := make([][]byte, lim.Uploads)
	for i := range bodies {
		bodies[i] = append([]byte(nil), b...)
	}
	runtime.GC()
	var ms runtime.MemStats
	runtime.ReadMemStats(&ms)
	base, peak := ms.HeapAlloc, uint64(0)
	stopped, done := make(chan struct{}), make(chan struct{})
	go func() {
		defer close(done)
		for {
			runtime.ReadMemStats(&ms)
			peak = max(peak, ms.HeapAlloc)
			select {
			case <-stopped:
				return
			case <-time.After(500 * time.Microsecond):
			}
		}
	}()
	start := time.Now()
	var wg sync.WaitGroup
	for i := range bodies {
		wg.Add(1)
		go func() {
			defer wg.Done()
			if code, out := r.send(fmt.Sprintf("192.0.2.%d:1", i+1), bodies[i]); code != 200 {
				t.Errorf("report %d: %d %v", i, code, out)
			}
		}()
	}
	wg.Wait()
	took := time.Since(start)
	close(stopped)
	<-done
	t.Logf("8 reports of %.2f MB: peak heap %.1f MB over %.1f MB before, %v in all", float64(len(b))/1e6,
		float64(peak-base)/1e6, float64(base)/1e6, took)
	if peak-base > 90e6 && !raceEnabled {
		t.Errorf("peak heap %.1f MB", float64(peak-base)/1e6)
	}
}

func BenchmarkCleanWorst(b *testing.B) {
	in := worst(1)
	m, err := ParseBundle(in)
	if err != nil {
		b.Fatal(err)
	}
	b.SetBytes(MaxUnpacked)
	b.ReportAllocs()
	for i := 0; i < b.N; i++ {
		if _, hit, err := new(Cleaner).Clean(in, m); err != nil || !hit {
			b.Fatal(hit, err)
		}
	}
}

// ---- fuzz ----

// gameKey reads gdl.ini as the game does (read_file in
// src/platform/sdl/config.c) and returns every value it gives [sync] key.
func gameKeys(ini string) (vals []string) {
	section := ""
	for _, l := range strings.Split(ini, "\n") {
		l = strings.Trim(l, " \t\r\n\v\f")
		if l == "" || l[0] == '#' || l[0] == ';' {
			continue
		}
		if l[0] == '[' {
			if s, _, ok := strings.Cut(l[1:], "]"); ok {
				section = strings.Trim(s, " \t\r\n\v\f")
			}
			continue
		}
		if name, v, ok := strings.Cut(l, "="); ok && strings.EqualFold(section, "sync") &&
			strings.EqualFold(strings.Trim(name, " \t\r\n\v\f"), "key") {
			vals = append(vals, strings.Trim(v, " \t\r\n\v\f"))
		}
	}
	return vals
}

// respell writes a key in one of the ways the game or the service reads.
func respell(r *rand.Rand, k string) string {
	var b strings.Builder
	for i, c := range k {
		if i > 0 && r.Intn(3) == 0 {
			b.WriteString([]string{"-", " ", "--", " - ", "\t", "\n", "\r\n"}[r.Intn(7)])
		}
		s := string(c)
		switch c {
		case '0':
			s = []string{"0", "O", "o"}[r.Intn(3)]
		case '1':
			s = []string{"1", "I", "i", "L", "l", "ı"}[r.Intn(6)]
		case 'S':
			s = []string{"S", "s", "ſ"}[r.Intn(3)]
		default:
			if r.Intn(2) == 0 {
				s = strings.ToLower(s)
			}
		}
		b.WriteString(s)
	}
	return b.String()
}

var codeRest = regexp.MustCompile("(?i)v1(?:/|%2f|\\\\/)(?:key|sync|pair)(?:/|%2f|\\\\/)+([^\\s\"'`<>()\\[\\]{}|\\\\,;:]*)")

func FuzzCleanBundle(f *testing.F) {
	f.Add(gameIni(tKey), "gdl: sync: https://x.example/v1/key/"+tKey+": no\n", "my key "+tShown, int64(1))
	f.Add("\ufeff[ SYNC ]\r\n KEY=\""+strings.ToLower(tShown)+"\" ; x\r\n", "/v1/sync/"+tCode+"\r\n", "", int64(2))
	f.Add("[sync]\nkey = "+tKey+"\nkey = 00000000000000000000\n#[net]\n[net\nkey=ABCDE\n", "0000000000 0000000000", "%2Fv1%2Fpair%2F7K3M Q9XA", int64(3))
	f.Add("[sync]\nkey = a\rb\n", `\/v1\/key\/x\u002fv1\u002fkey\u002fé`, "/v1/key/", int64(4))
	f.Add("[sync]\nkey = V1KEYV1SYNCV1PA1RKEY\n", "v1/key/v1/sync/v1/pair/key", "[sync]key=", int64(5))
	f.Add("", "", "é", int64(6))
	f.Add("0", "v1/key///", "[sync]key=", int64(23))
	f.Fuzz(func(t *testing.T, ini, log, desc string, seed int64) {
		r := rand.New(rand.NewSource(seed))
		var keys []string
		for _, v := range gameKeys(ini) {
			if k := NormCode(v, keyLen); k != "" {
				keys = append(keys, k)
				// The key in the log and the description, somewhere, somehow.
				at := r.Intn(len(log) + 1)
				log = log[:at] + respell(r, k) + log[at:]
				at = r.Intn(len(desc) + 1)
				desc = desc[:at] + strings.ReplaceAll(respell(r, k), "\r", "") + desc[at:]
			}
		}
		b := build([]tfile{{"gdl.log", []byte(log)}, {"gdl.ini", []byte(ini)}, {"fatal.txt", nil}}, func(m map[string]any) {
			m["description"] = desc
			m["extra"] = []any{desc, map[string]any{"log": log}}
		})
		if !utf8.ValidString(desc) {
			return // json.Marshal would have changed it
		}
		if _, err := ParseBundle(b); err != nil {
			return
		}
		o, hit := cleanOK(t, b, keys...)
		if len(o.m.Files) != 3 || o.m.Version != "1.2.3" || o.m.GPU != "Some GPU" {
			t.Fatalf("the manifest: %s", o.raw)
		}
		// Only stars differ, and lines stay lines.
		for _, p := range [][2]string{{log, o.files["gdl.log"]}, {ini, o.files["gdl.ini"]}, {desc, o.m.Description}} {
			was, is := []rune(p[0]), []rune(p[1])
			if len(was) != len(is) {
				t.Fatalf("%q became %q", p[0], p[1])
			}
			for i := range is {
				if is[i] != was[i] && (is[i] != '*' || was[i] == '\n' || was[i] == '\r') {
					t.Fatalf("%q became %q", p[0], p[1])
				}
			}
		}
		for _, v := range gameKeys(o.files["gdl.ini"]) {
			if strings.Trim(v, "*\r") != "" {
				t.Fatalf("gdl.ini still gives the key %q", v)
			}
		}
		for _, s := range o.everything() {
			for _, m := range codeRest.FindAllStringSubmatch(s, -1) {
				if strings.Trim(m[1], "*") != "" {
					t.Fatalf("%q is still in %q", m[1], s)
				}
			}
		}
		low := strings.ToLower(ini + "\n" + log + "\n" + desc)
		if hit && !strings.Contains(low, "v1") && !strings.Contains(strings.ToLower(ini), "sync") {
			t.Fatalf("something was blanked in %q", low)
		}
	})
}
