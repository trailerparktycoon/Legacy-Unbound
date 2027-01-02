# Release checklist

What no machine checks for a release. Every release goes through all of it, hotfixes included.
[release.md](release.md) has the rest: building, staging and `tools/rc_check.py`.

## Before the export: the docs

Every release reviews and updates the docs for everything it changes,
before the public export, so the public tree carries them. Go through
`git log --oneline v<previous>..HEAD` and for each change:

- [ ] **README.md**: the version in the beta note and Known issues, the
  feature and platform sections, and Known issues (limits this release
  removed go out).
- [ ] **The player guides**: docs/multiplayer.md, docs/saves.md,
  docs/troubleshooting.md (it names the version too), docs/privacy.md.
- [ ] **The platform pages**: docs/android.md, docs/switch.md,
  docs/linux.md, docs/macos.md.
- [ ] **The feature pages**: docs/pc-settings.md, docs/netplay.md,
  docs/cross-save.md, docs/hd-textures.md, docs/report.md,
  docs/updater.md, docs/launcher.md.
- [ ] **CHANGELOG.md**: an entry for the version, New features and Bug
  fixes, and whether it plays online and on LAN with the previous one. It's
  public: every fix in the GitHub release notes is here too, and the two
  agree.
- [ ] **The internal docs** the changes touch: docs/handoff.md,
  docs/release.md, tools/publish/README.md, docs/lessons/.
- [ ] **First person singular** in everything public: "I", never "we" or
  "us".

## Before the export: the builds

- [ ] **No stale generated code.** The Mac and Linux release builds (Ninja)
  use a clean build folder, or run `cmake --build <dir> --target gdl_gen`
  first (docs/release.md, "1. Build").

## Before the export: the public build

- [ ] **The newest compilers, when the release's work starts.**
  `python3 tools/publish/public_check.py --newest` builds and tests the public
  tree on the newest Ubuntu. What it finds breaks nothing yet; fix it, or note
  it for the next release.
- [ ] **The public tree has passed on GitHub's system.** ci.py's `public` step
  does this on every change, and `export.py commit` refuses a tree that hasn't
  passed on that machine. If it refuses, run
  `python3 tools/publish/public_check.py` on the release commit.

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
device each is enough, except on Android, where the AYN Odin 2 is always one
of them.

- [ ] **AYN Odin 2 (`odin2`), required:** `rc_check.py --device odin2`, then every
  Android line below. Also Home, then reopen from the icon: the picture, sound
  and disc are still there; an invite link opens the room; a level at 60 fps
  runs steadily with no flicker or black gaps.
- [ ] **Android (the Odin 2, and the RG552 when it's awake):** install over the
  last release through the in-app updater, not adb; Home and back, and the power button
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
- [ ] **Optional, a glance at the contact sheet:**
  `build/rc-check/sheet-<version>-<machine>/index.html` on each machine shows every screen on every
  platform. Look for one that is blank, black or missing its words. It holds the game's pictures, so
  never commit, attach or upload it.

## After publishing

Every public issue this release fixes, and every outside pull request it brought in, gets a reply and is
then closed. Staging drafts the replies in `build/release-replies/<version>/`
([release.md](release.md), "Issues and pull requests"). It never posts or closes anything.

- [ ] **Every point answered.** The draft has a line for each point of the issue and its comments, ending
  "TODO what I did / why not". Replace each with what was done, or why not. release.py flags a draft that
  still has a TODO.
- [ ] **First person, the maintainer's voice:** "I", never "we" or "us".
- [ ] **Links:** the release page (in the draft already) and the fixing
  commit on the public repository (the export commit that carries it).
- [ ] **Post, then close:** post the part above the reference section on
  the issue or pull request, then close it.

Every later version must load this one's saves and settings:

- [ ] **Its saves for the check:** `python3 tools/scripts/old_saves.py make v<version>` on the Mac, and
  land the file it writes ([old-saves.md](old-saves.md)).
