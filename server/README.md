# gdl-relay: the online server

Rooms with six-letter codes and a relay for the game's packets between the
consoles in a room. Go, standard library only; one UDP port (47475).
Everything about it (running it, the packets, the limits, the tests) is in
[docs/online.md](../docs/online.md).

```sh
go test ./...
go build -o gdl-relay .
./gdl-relay -listen :47475
./gdl-relay -status host:47475
```
