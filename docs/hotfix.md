# Hotfix releases

A hotfix is a release made from a release branch (such as `release/beta-1`) with only the fixes it
needs. The fixes land on main first, and are then copied onto a `hotfix/<version>` branch.

`tools/hotfix.py` does the git side and prints the rest. It never pushes, tags or publishes.

## The version

No file holds the version. Each build takes it when configured (`-DGDL_VERSION=0.9.1`), so use fresh
build folders for the new version. `hotfix.py finish` prints the commands, and `release.py` refuses a
program from another version.

## Steps

### 1. Start

```powershell
python tools/hotfix.py start --from release/beta-1 --version 0.9.1 --worktree C:\repos\gdl-port-wt\hotfix-0.9.1
```

This makes `hotfix/0.9.1` from the release branch, in a new worktree. Without `--worktree` it switches
this checkout, which must be clean. It refuses a version that is already tagged or isn't newer.

### 2. Pick the fixes

From the hotfix worktree:

```powershell
python tools/hotfix.py pick 1a2b3c4 5d6e7f8
```

Each commit must be on `origin/main`. It is cherry-picked with `-x`, so its message says where it came
from.

- **On a conflict** it stops. Resolve it, run `git cherry-pick --continue`, and pick the next one.
- **If a pick moves the decomp pin,** it says so. Run `git submodule update` before building.

### 3. Finish

```powershell
python tools/hotfix.py finish
```

It checks that the tree is clean and that every commit is also on main. One made only on the hotfix
branch is refused: land it on main and pick it from there. Then it prints:

- the commits in the hotfix
- the configure and build commands for each platform
- the `release.py` dry run
- the push of the branch

Publishing the release and any tag stay the owner's steps.

A hotfix goes through the same checks as any release: [release.md](release.md), "6. The
release-candidate gate", and all of [release-checklist.md](release-checklist.md).

## Test

`hotfix_selftest` (ctest, `hotfix.py --self-test`) checks each step and each refusal on a throwaway
repository.
