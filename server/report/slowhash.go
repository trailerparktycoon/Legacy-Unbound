package main

// The slow hash of a one-off code (sync.go): PBKDF2 with HMAC-SHA-256, so
// that each code tried against the stored files costs its rounds. 100,000
// take about 20 ms of a server core.
//
// It is most of what a download costs the service, so it runs one at a time
// and then rests, for slowRest times as long as it ran. However many codes
// are asked for, it takes an eighth of a core, which is half of the unit's
// CPUQuota (25%, server/deploy/gdl-report.service). Past a few waiting, the
// next is told to try again.

import (
	"crypto/hmac"
	"crypto/sha256"
	"sync/atomic"
	"time"
)

// How many may be waiting for a turn, whoever they are, for one more to
// wait. An upload has solved a challenge and sent its saves, so it may join
// a longer line.
const (
	lookupsWait = 16
	uploadsWait = 32
)

const slowRest = 7

const slowSalt = "legacy-unbound one-off code 2"

// pbkdf2 is RFC 8018's PBKDF2 with HMAC-SHA-256, for one 32-byte key.
func pbkdf2(password, salt string, rounds int) []byte {
	h := hmac.New(sha256.New, []byte(password))
	h.Write([]byte(salt))
	h.Write([]byte{0, 0, 0, 1})
	u := h.Sum(nil)
	key := append([]byte(nil), u...)
	for i := 1; i < rounds; i++ {
		h.Reset()
		h.Write(u)
		u = h.Sum(u[:0])
		for j := range key {
			key[j] ^= u[j]
		}
	}
	return key
}

// slowHash gives out the turns.
type slowHash struct {
	turn    chan struct{} // full while one runs, or rests
	waiting *atomic.Int32
}

func newSlowHash() slowHash {
	return slowHash{turn: make(chan struct{}, 1), waiting: new(atomic.Int32)}
}

// of is the slow hash of code: what its item is stored under and sealed
// with. ok is false when more than line are waiting already. A place in the
// line is kept to its turn even when the client goes away meanwhile, so
// each one taken is a code tried, and counted when it is wrong.
func (s slowHash) of(code string, rounds, line int) (secret string, ok bool) {
	defer s.waiting.Add(-1)
	if int(s.waiting.Add(1)) > line {
		return "", false
	}
	s.turn <- struct{}{}
	t := time.Now()
	secret = string(pbkdf2(code, slowSalt, rounds))
	time.AfterFunc(slowRest*time.Since(t), func() { <-s.turn })
	return secret, true
}
