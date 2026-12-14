## What changed

<!-- One paragraph. If this fixes an issue, link it: Fixes #123 -->

## Why

<!-- The game behaviour that motivated it, if relevant. -->

## Evidence

<!-- In-game log lines. `state:` for cruise, `PROBE`/`follow:` for follow. -->

```
paste log lines here
```

## Tested

- [ ] `build-mod.cmd` exits 0
- [ ] Cruise: gait climbs and holds, nothing presses while paused or unfocused
- [ ] Follow: `db` falls on catch-up, `err` trends to 0, clean `follow: stop` with no key left held
- [ ] Focus safety: alt-tab releases keys; Win+Shift+S stops the horse

## Checklist

- [ ] No new dependency
- [ ] New native calls wrapped in `__try` and logged
- [ ] No speed writes, no archive edits
- [ ] `docs/CONFIGURATION.md` updated for any new or changed ini key
- [ ] `CHANGELOG.md` updated under `[Unreleased]`
