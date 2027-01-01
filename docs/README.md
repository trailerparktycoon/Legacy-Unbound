# Documentation

To install and play, start with the [README](../README.md).

## Player guides

- [multiplayer.md](multiplayer.md): LAN and online games
- [saves.md](saves.md): moving saves between devices, backups, portable mode
- [troubleshooting.md](troubleshooting.md): common problems and questions
- [privacy.md](privacy.md): what is sent, when, and how long it's kept
- [hd-textures.md](hd-textures.md): HD texture packs, and how they work
- [pc-settings.md](pc-settings.md): every setting in `gdl.ini`

## Building

- [build.md](build.md): start here: Windows, the Switch, the tests, contributing
- [linux.md](linux.md): Linux and the Steam Deck
- [macos.md](macos.md): the Mac
- [android.md](android.md): Android phones and handhelds
- [switch.md](switch.md): the Switch in detail, and its hardware checks
- [pc64.md](pc64.md): the Switch's game build on 64-bit Windows

## How the port works

- [architecture.md](architecture.md): the layers, and what the port replaces
- [boot.md](boot.md): the boot path
- [platform-api.md](platform-api.md): the platform calls the game makes
- [xapi.md](xapi.md): files, saves, pads and timers
- [file-safety.md](file-safety.md): damaged files, full disks and closing half way, and
  the fuzzing
- [gfx.md](gfx.md): graphics
- [texture-formats.md](texture-formats.md): the game's texture formats
- [render-thread.md](render-thread.md): drawing on a thread of its own
- [widescreen.md](widescreen.md): the wide picture, and why it doesn't change the game
- [frame-pacing.md](frame-pacing.md): frame timing, vsync and 60 fps
- [audio.md](audio.md): sound
- [movies.md](movies.md): the movie player
- [load-speed.md](load-speed.md): boot and level-load times
- [data-at-runtime.md](data-at-runtime.md): reading the game's tables from the player's disc
- [functional-c-experiment.md](functional-c-experiment.md): functional C for the C runtime and x87 math

## Multiplayer internals

- [netplay.md](netplay.md): LAN play, lockstep and the lobby
- [netplay-joining.md](netplay-joining.md): joining a game under way, and coming back to it
- [online.md](online.md): rooms, the relay server, running your own
- [rollback.md](rollback.md): hiding input delay
- [netstate.md](netstate.md): whole-game snapshots
- [livecopy.md](livecopy.md): copying a running game to another device
- [determinism.md](determinism.md): the same results on every platform
- [statehash.md](statehash.md): checking that they are the same

## The launcher and services

- [launcher.md](launcher.md): the launcher
- [updater.md](updater.md): updates
- [cross-save.md](cross-save.md): the save file format, codes and sync
- [report.md](report.md): problem reports and their service

## Testing

- [autorun.md](autorun.md): reaching a level without a window
- [bot.md](bot.md): the player bot
- [capture.md](capture.md): recording the game
- [level-sweep.md](level-sweep.md): every level, run once
- [screen-tour.md](screen-tour.md): the game's screens, compared on every platform
- [old-saves.md](old-saves.md): every released version's saves and settings still load

## Releases and project notes

- [release.md](release.md): building, staging and testing a release
- [release-checklist.md](release-checklist.md): what no machine checks
- [hotfix.md](hotfix.md): a hotfix release
- [symbols.md](symbols.md): debug symbols and crash reports

## Writing docs

- Say what the reader can do first. Put reasons and history after, or leave
  them out.
- One idea to a paragraph, three or four lines at most. Use numbered steps for
  anything done in order, and a table for anything looked up.
- Explain a thing once, and link to it from everywhere else.
- Player guides say what to press. How it works inside goes in the technical
  notes.
- Code and tools refer to these files by name and heading, so search for both
  before renaming one.
