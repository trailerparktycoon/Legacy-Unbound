package main

// Invite links (docs/online.md, "Invite links"): GET /join/CODE is a small
// page for a room's code. Its button opens legacy-unbound://join/CODE,
// which the player's launcher is registered for, and it shows the code to
// type for anyone without the launcher (a Switch, a friend still to get the
// game). Nothing is stored or logged; the page works while reports are off.

import (
	"crypto/sha256"
	_ "embed"
	"encoding/base64"
	"html/template"
	"net/http"
	"strings"
)

// The room codes' letters (server/proto.go's CodeAlphabet).
const codeAlphabet = "ABCDEFGHJKMNPQRSTUVWXYZ23456789"

//go:embed join.html
var joinHTML string

var joinPage = template.Must(template.New("join").Parse(joinHTML))

// The page's one script, allowed by its hash and nothing else.
const joinScript = `document.getElementById("copy").addEventListener("click", function () {
  var b = this;
  navigator.clipboard.writeText(b.dataset.code).then(function () { b.textContent = "Copied"; });
});`

var joinCSP = func() string {
	h := sha256.Sum256([]byte(joinScript))
	return "default-src 'none'; style-src 'unsafe-inline'; script-src 'sha256-" +
		base64.StdEncoding.EncodeToString(h[:]) + "'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"
}()

// joinCode: the room code in a /join/ path ("/join/ABC234", one "/" after
// at most, either case), or "".
func joinCode(path string) string {
	c, ok := strings.CutPrefix(path, "/join/")
	if !ok {
		return ""
	}
	c = strings.TrimSuffix(c, "/")
	if len(c) != 6 {
		return ""
	}
	c = strings.ToUpper(c)
	for i := 0; i < len(c); i++ {
		if !strings.ContainsRune(codeAlphabet, rune(c[i])) {
			return ""
		}
	}
	return c
}

func (s *Server) join(w http.ResponseWriter, r *http.Request) {
	code := joinCode(r.URL.Path)
	h := w.Header()
	h.Set("X-Content-Type-Options", "nosniff")
	h.Set("Referrer-Policy", "no-referrer")
	if code == "" {
		h.Set("Content-Type", "text/plain; charset=utf-8")
		w.WriteHeader(http.StatusNotFound)
		_, _ = w.Write([]byte("That isn't an invite link. Ask for it again, or type the room's code under Join online.\n"))
		return
	}
	h.Set("Content-Type", "text/html; charset=utf-8")
	h.Set("Content-Security-Policy", joinCSP)
	h.Set("Cache-Control", "public, max-age=300")
	if r.Method == http.MethodHead {
		return
	}
	_ = joinPage.Execute(w, map[string]any{
		"Code":   code,
		"Link":   template.URL("legacy-unbound://join/" + code), // a checked code: safe in href
		"Script": template.JS(joinScript),
	})
}
