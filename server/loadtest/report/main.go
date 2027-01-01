// gdl-report-loadtest: many slow cross-save pushes at once against a
// gdl-report on this machine (server/report, docs/cross-save.md, "Tests").
// Each connection sends a push's headers and all but the last byte of the
// biggest body the service takes, then waits. Meanwhile, once a second, a
// pull of a real key is timed. The report is the answers by status and, with
// -pid on Linux, the most memory the service had resident.
//
//	gdl-report -listen 127.0.0.1:8475 -state /tmp/gdl-report-load -config "" &
//	go run ./loadtest/report -server 127.0.0.1:8475 -pid $! -conns 2000
//
// With -codes it sends that many wrong one-off codes a second instead, each
// from an address of its own, and says what the service's CPU spent on them:
//
//	go run ./loadtest/report -server 127.0.0.1:8475 -pid $! -codes 50
//
// Only for a server on this machine: it never sends anywhere else.
package main

import (
	"bufio"
	"bytes"
	"crypto/rand"
	"encoding/binary"
	"flag"
	"fmt"
	"hash/fnv"
	"io"
	"net"
	"net/http"
	"net/netip"
	"os"
	"sort"
	"strconv"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

const alphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"

func newKey() string {
	b := make([]byte, 20)
	if _, err := rand.Read(b); err != nil {
		panic(err)
	}
	for i := range b {
		b[i] = alphabet[b[i]&31]
	}
	return string(b)
}

// from: a client address of its own (in the documentation's range), as the
// proxy in front would name it.
func from(i int) string {
	return fmt.Sprintf("2001:db8:%x:%x::1", i>>16, i&0xffff)
}

// emptyLus is the smallest .lus: no characters.
func emptyLus() []byte {
	b := make([]byte, 112)
	copy(b, "LUSV")
	binary.LittleEndian.PutUint16(b[4:], 1)
	h := fnv.New32a()
	h.Write(b[16:])
	binary.LittleEndian.PutUint32(b[8:], h.Sum32())
	return b
}

// resident: a process's resident memory in KB, or 0.
func resident(pid int) int {
	f, err := os.ReadFile(fmt.Sprintf("/proc/%d/status", pid))
	if err != nil {
		return 0
	}
	for _, l := range strings.Split(string(f), "\n") {
		if v, ok := strings.CutPrefix(l, "VmRSS:"); ok {
			n, _ := strconv.Atoi(strings.Fields(v)[0])
			return n
		}
	}
	return 0
}

// cpu: the processor time a process has used, or 0 (Linux counts it in
// hundredths of a second).
func cpu(pid int) time.Duration {
	b, err := os.ReadFile(fmt.Sprintf("/proc/%d/stat", pid))
	if err != nil {
		return 0
	}
	f := strings.Fields(string(b[bytes.LastIndexByte(b, ')')+1:]))
	user, _ := strconv.Atoi(f[11])
	system, _ := strconv.Atoi(f[12])
	return time.Duration(user+system) * 10 * time.Millisecond
}

// wrongCodes sends a wrong code perSec times a second, each from its own
// address, and counts the answers.
func wrongCodes(server string, perSec int, d time.Duration, got func(string)) {
	client := &http.Client{Timeout: 25 * time.Second, Transport: &http.Transport{MaxIdleConnsPerHost: 100}}
	tick := time.NewTicker(time.Second / time.Duration(perSec))
	defer tick.Stop()
	var wg sync.WaitGroup
	for i, end := 0, time.Now().Add(d); time.Now().Before(end); i++ {
		<-tick.C
		wg.Add(1)
		go func() {
			defer wg.Done()
			req, _ := http.NewRequest("GET", "http://"+server+"/v1/sync/"+newKey()[:8], nil)
			req.Header.Set("X-Forwarded-For", from(i))
			resp, err := client.Do(req)
			if err != nil {
				got("none")
				return
			}
			_, _ = io.Copy(io.Discard, resp.Body)
			resp.Body.Close()
			got(strconv.Itoa(resp.StatusCode))
		}()
	}
	wg.Wait()
}

func main() {
	server := flag.String("server", "127.0.0.1:8475", "the gdl-report to test (this machine only)")
	conns := flag.Int("conns", 2000, "slow pushes at once")
	each := flag.Int("each", 4, "of them from each address")
	size := flag.Int("size", 128<<10, "bytes each says it will send; all but one are sent")
	hold := flag.Duration("for", 15*time.Second, "how long each waits for its answer, or how long -codes sends")
	codes := flag.Int("codes", 0, "send this many wrong one-off codes a second, not slow pushes")
	pid := flag.Int("pid", 0, "the service's process, for its memory (Linux)")
	flag.Parse()
	ap, err := netip.ParseAddrPort(*server)
	if err != nil || !ap.Addr().IsLoopback() {
		fmt.Fprintln(os.Stderr, "loadtest: -server is an address on this machine, such as 127.0.0.1:8475")
		os.Exit(2)
	}

	// The key whose pulls are timed.
	client := &http.Client{Timeout: 10 * time.Second}
	key := newKey()
	ask := func(method string, body []byte) (int, time.Duration) {
		req, _ := http.NewRequest(method, "http://"+*server+"/v1/key/"+key, bytes.NewReader(body))
		req.Header.Set("If-Match", "0")
		req.Header.Set("X-Forwarded-For", from(1<<20))
		t := time.Now()
		resp, err := client.Do(req)
		if err != nil {
			return 0, time.Since(t)
		}
		_, _ = io.Copy(io.Discard, resp.Body)
		resp.Body.Close()
		return resp.StatusCode, time.Since(t)
	}
	if st, _ := ask("PUT", emptyLus()); st != 200 {
		fmt.Fprintf(os.Stderr, "loadtest: the first push got %d\n", st)
		os.Exit(1)
	}

	base := resident(*pid)
	var peak atomic.Int64
	stop := make(chan struct{})
	var watch sync.WaitGroup
	watch.Add(1)
	go func() {
		defer watch.Done()
		for {
			if n := int64(resident(*pid)); n > peak.Load() {
				peak.Store(n)
			}
			select {
			case <-stop:
				return
			case <-time.After(20 * time.Millisecond):
			}
		}
	}()

	var mu sync.Mutex
	got := map[string]int{}
	count := func(what string) { mu.Lock(); got[what]++; mu.Unlock() }
	began, used := time.Now(), cpu(*pid)
	chunk := bytes.Repeat([]byte{0xA5}, *size-1)
	var wg sync.WaitGroup
	if *codes > 0 {
		*conns = 0
		wg.Add(1)
		go func() { defer wg.Done(); wrongCodes(*server, *codes, *hold, count) }()
	}
	for i := 0; i < *conns; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			what := "no connection"
			defer func() { count(what) }()
			c, err := net.DialTimeout("tcp", *server, *hold)
			if err != nil {
				return
			}
			defer c.Close()
			_ = c.SetDeadline(time.Now().Add(*hold))
			fmt.Fprintf(c, "PUT /v1/key/%s HTTP/1.1\r\nHost: loadtest\r\nX-Forwarded-For: %s\r\nIf-Match: 0\r\n"+
				"Content-Length: %d\r\n\r\n", newKey(), from(i / *each), *size)
			go func() { _, _ = c.Write(chunk) }()
			what = "none"
			if resp, err := http.ReadResponse(bufio.NewReader(c), nil); err == nil {
				what = strconv.Itoa(resp.StatusCode)
			}
		}()
	}
	done := make(chan struct{})
	go func() { wg.Wait(); close(done) }()
	pulls, slowest, failed := 0, time.Duration(0), 0
	for run := true; run; {
		select {
		case <-done:
			run = false
		case <-time.After(time.Second):
			st, d := ask("GET", nil)
			pulls++
			if st != 200 {
				failed++
			}
			slowest = max(slowest, d)
		}
	}
	close(stop)
	watch.Wait()

	var names []string
	for k := range got {
		names = append(names, k)
	}
	sort.Strings(names)
	took := time.Since(began)
	if *codes > 0 {
		fmt.Printf("loadtest: %d wrong codes a second for %v\n", *codes, took.Round(time.Second))
	} else {
		fmt.Printf("loadtest: %d slow pushes of %d KB, %d from each address\n", *conns, *size>>10, *each)
	}
	for _, k := range names {
		fmt.Printf("  answered %-13s %d\n", k, got[k])
	}
	fmt.Printf("  a real key's pulls meanwhile: %d, %d failed, the slowest %v\n", pulls, failed, slowest.Round(time.Millisecond))
	if *pid != 0 {
		fmt.Printf("  the service's CPU: %.0f%% of a core\n", 100*(cpu(*pid)-used).Seconds()/took.Seconds())
		fmt.Printf("  the service's memory: %.1f MB before, %.1f MB at most\n", float64(base)/1024, float64(peak.Load())/1024)
	}
}
