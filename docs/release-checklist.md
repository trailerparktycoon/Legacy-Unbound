# Release checklist

What no machine checks for a release (docs/release.md has the rest:
building, staging, then `tools/rc_check.py` on the PC and the Mac). Every
release goes through all of it, hotfixes included.

Some checks run lighter on every PR and in full only in the gate: CI on a
PR starts the Android app cold 5 times; `rc_check.py` on the Mac starts the
staged release APK 25 times (step h), for the rare start-up crash. Run the
gate on the Mac with `--disc` so that part runs.

## Before the export: the docs

Every release reviews and updates the docs for everything it changes,
before the public export, so the public tree carries them. Go through
`git log --oneline v<previous>..HEAD` and for each change:

- [ ] **README.md**: the version in the beta note, the feature and platform
  sections, Known issues (limits this release removed go out) and
  Troubleshooting.
- [ ] **The platform pages**: docs/android.md, docs/switch.md,
  docs/linux.md, docs/macos.md.
- [ ] **The feature pages**: docs/pc-settings.md, docs/netplay.md,
  docs/cross-save.md, docs/hd-textures.md, docs/report.md,
  docs/updater.md, docs/launcher.md.
- [ ] **CHANGELOG.md**: an entry for the version, New features and Bug
  fixes, and whether it plays online and on LAN with the previous one.
- [ ] **The internal docs** the changes touch: docs/handoff.md,
  docs/release.md, tools/publish/README.md, docs/lessons/.
- [ ] **First person singular** in everything public: "I", never "we" or
  "us".

## Before the export: the builds

- [ ] **No stale generated code.** The Mac and Linux release builds (Ninja)
  use a clean build folder, or run `cmake --build <dir> --target gdl_gen`
  first (docs/release.md, "1. Build").

## The release notes

Written for the GitHub release (the updaters show them too,
docs/updater.md, "Release notes"), in this format:

```markdown
<A short intro: the headline feature, and whether this version plays
online and on LAN with the previous one.>

## New features
- **<Feature>.** <What the player can do now.> Contributed by @name.

## Bug fixes
- <What was wrong, and that it's fixed.> Thanks @name for reporting.

## Coming next
- **<What's next.>** <What I'm working on that isn't in this release.>
```

- [ ] **Credit beside the item**: "Thanks @name for reporting" for whoever
  reported it in a public GitHub issue, "Contributed by @name" for an
  outside contributor's pull request.
- [ ] **Explain the choices**: when a fix picks one way of solving a
  problem over another (for example how a desync recovers), say what it
  does, why, and what was left for later.
- [ ] **Coming next**: what I'm working on next that isn't in this
  release: problems still open and features under way. Leave out anything
  not started or not decided.
- [ ] **Never credit a private report**: nobody who used Report a problem is
  named or hinted at.
- [ ] **First person singular**: "I", never "we" or "us".

## The device checks

Tick each one on the staged release before publishing the draft. One
device each is enough.

- [ ] **Android handheld (the RG552):** install over the last release
  through the in-app updater, not adb; Home and back, and the power button
  off and on: the picture comes back; a level plays with enemies attacking
  and hurting the player; Report a problem sends and shows its code;
  Android's Back goes back a page on the start screen's pages.
- [ ] **Switch:** update through the start screen's updater; it starts as
  the new version; a level plays; save, quit, start again: the save loads.
- [ ] **Steam Deck, Game Mode:** the game starts from Steam; the
  controller works in the menus and in a level.
- [ ] **Online:** one real game across two platforms through the live
  relay, both on the new version. When the release keeps the last one's
  build id (docs/release.md, "Playing with the last release"), one more
  with a console on each version.
- [ ] **A lid or cover sleep (an Ayn-style handheld or a laptop), if one is
  at hand:** close it while playing, open it: the picture and sound come
  back.
- [ ] **Optional, a glance at the contact sheet:** `rc_check.py --disc`
  writes `build/rc-check/sheet-<version>-<machine>/index.html` on each
  machine, with every screen of the short and long screen tours side by
  side per platform (this machine, the Android APK on the Mac, and each
  `--device`). Under each picture are the cells that differ from the first
  column, in red. Look for a screen that is blank, black or missing its
  words. It holds the game's pictures, so it stays on the machine: never
  commit it, attach it or upload it.

## After publishing

Every public Legacy-Unbound issue this release fixes and every outside pull
request it brought in gets a reply, and is then closed. release.py's
staging lists them, from the commit messages since the previous release
(docs/release.md, "Issues and pull requests"), and drafts each reply in
`build/release-replies/<version>/` (`issue-N.md`, `pr-N.md`;
`tools/release_issues.py`, read-only: it never posts or closes anything).

- [ ] **Every point answered.** The draft starts with one line for each
  point of the issue's body and of every comment (for a pull request, its
  description, review comments and reviews too), each ending "TODO what I
  did / why not". Replace each TODO with what was done to fix it, or why
  not: explained, deferred with the reason, or moved to its own issue
  (link it). The maintainer's own earlier comments aren't points; the
  full thread is in the draft's collapsed reference section, which isn't
  posted. release.py flags every draft that still has a TODO.
- [ ] **First person, the maintainer's voice:** "I", never "we" or "us".
- [ ] **Links:** the release page (in the draft already) and the fixing
  commit on the public repository (the export commit that carries it).
- [ ] **Post, then close:** post the part above the reference section on
  the issue or pull request, then close it.
