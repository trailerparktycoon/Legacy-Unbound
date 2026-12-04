package main

import "hash/crc32"

// BuildVersion names the build: deploy_relay.py sets it with
// -ldflags "-X main.BuildVersion=..." to server/'s git tree hash (and
// -dirty for uncommitted changes), so a deploy can tell the new binary from
// the old one through -status. A plain `go build` is "dev".
var BuildVersion = "dev"

// BuildID: the 4 bytes TStatus carries for BuildVersion (the status reply
// may be no larger than its request, so not the string itself).
func BuildID(v string) uint32 {
	return crc32.ChecksumIEEE([]byte(v))
}
