# tools/scripts/

Tracked build generators, such as the script that turns the decomp's
`config/` into the port's source and link lists.

- `switch_stubs.py`: the Switch worklist and stubs. `link` (run by the
  Switch build) writes stubs for what gdl_game calls and nothing defines;
  `report` (run by ci.py's switch step) writes switch_stubs.json, every
  function keyed by original address with its import name, cut flag,
  binding, owner and status, and switch_stubs.md.
