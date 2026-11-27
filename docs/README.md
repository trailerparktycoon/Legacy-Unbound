# docs/

- [build.md](build.md): building every version, the layout and contributing
- [architecture.md](architecture.md): the layers, what the port replaces and why, the build skeleton
- [platform-api.md](platform-api.md): the platform calls the game makes, with counts
- [pc-settings.md](pc-settings.md): window, fullscreen and the other player settings on the PC
- [autorun.md](autorun.md): reaching a level headless: warp, teleport, player watch, pad recording
- [level-sweep.md](level-sweep.md): every level code run headless; findings and triage
- [movies.md](movies.md): the game's movies in the 64-bit builds: the port's player, the GL overlay, the LGPL FFmpeg build, tests and results
- [switch.md](switch.md): the Nintendo Switch build: packages, building, SD card layout, the smoke NRO, hardware checks
- [updater.md](updater.md): versions, release feed and self-updates of the launcher and gdl.nro; tools/release.py
- [pc64.md](pc64.md): the Switch's game build (gdl.nro's C) on 64-bit Windows, to reproduce Switch runs headless on the PC
- [data-at-runtime.md](data-at-runtime.md): building without the decomp's data units, and GDL_DATA_AT_RUNTIME: release builds with no game values, filled from default.xbe at start-up
- [functional-c-experiment.md](functional-c-experiment.md): functional C for 19 C runtime routines and the x87 math (sin, cos, acos, fmod) on the boot path, checked against the originals; rate and pitfalls
- [recomp.md](recomp.md): static recompilation of the game's x86 to C, checked against the original; Switch plan and estimate
