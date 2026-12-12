# tools/hooks/

Hooks that keep personal details and game files out of the repository.
Enable them once per clone:

```sh
sh tools/hooks/install.sh        # or: git config core.hooksPath tools/hooks
```

`guard.py` refuses a commit or a push when:

- a file is a game or binary file type, starts like an executable or symbol
  file, or is larger than 5 MB;
- content, a file name or a commit message has a home path
  (`/Users/<name>`, `C:\Users\<name>`), a private IP address, a MAC address,
  or an email address outside the allow list (a commit message's
  `Signed-off-by:` and `Co-authored-by:` trailers may hold any email);
- a file is a local environment file (`*.env`), or local tooling and notes
  that belong outside the repository.

The same checks run in CI on every push and pull request
(`.github/workflows/guard.yml`), so a push that skips the hooks is still
caught. Add your own name, emails and host names to the untracked
`.git/guard-patterns` (one regular expression per line) and the hooks check
those too. `python3 tools/hooks/guard.py tree` checks the whole tree.
