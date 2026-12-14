# Contributing to SteadyRein

Thanks for wanting to help. This is a small single-file mod, so the process is lightweight — but **in-game evidence** matters more than opinion. Almost every rule in this codebase exists because a log line proved the game does something surprising.

## Ways to contribute

- **Playtest reports.** The most valuable thing right now. See *Reporting a bug* below.
- **Fixes and features.** Open an issue first for anything larger than a typo so we can agree on the approach.
- **Screenshots.** See [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md).
- **Documentation.** Corrections and clarifications are always welcome.

## Reporting a bug

Open an issue with the **Bug report** template and include:

1. `SteadyRein.log` captured with `Log=1` while the problem happened. If follow was involved, the `PROBE` lines are the key evidence.
2. Your `SteadyRein.ini`.
3. Game version / storefront, Windows version.
4. Horse control setting (camera-relative or horse-relative).
5. Every other ASI / ScriptHook plugin loaded.
6. What you did, what you expected, what happened.

If you can, reproduce it twice: once as-is and once with only SteadyRein loaded.

## Development setup

See [docs/BUILDING.md](docs/BUILDING.md).

- Visual Studio 2022 Build Tools (MSVC x64). No third-party dependencies.
- `build-mod.cmd` produces `out\RDR.SteadyRein.asi`.
- The mod loads only at game launch; a rebuild requires a full restart, then **load a save** (script threads do not run at the main menu).

## Code conventions

- Single translation unit: `src/steadyrein.cpp`, organised in the sections listed in `docs/BUILDING.md`. Keep it that way unless there is a strong reason to split.
- C++17. No new dependencies — `windows.h` and the C runtime are enough for everything the mod does.
- Comments explain **what the game does**, not what the code does. Anything discovered empirically (a native that lies, a binding that is not what it looks like) gets a comment with the observation that proved it.
- Wrap new native calls in `__try` / `__except` and log before calling. A wrong native signature can kill the process; the log should name the culprit.
- Do not write speed, teleport the player, or modify game archives. The mod is vanilla-safe by construction and should stay that way.

## Testing a change

Before opening a PR, ride with your build and check:

- **Cruise**: gait climbs and holds; `state:` lines show `gait` matching the plan; nothing presses while the game is paused or unfocused.
- **Follow**: `PROBE` lines show `db` falling while catching up, `err` trending to 0, `why` showing `gaitUp` then `hold`; `follow: stop (…)` fires cleanly when toggled off; no key stays held after stop.
- **Focus safety**: alt-tab mid-ride releases all keys; Win+Shift+S stops the horse and resumes afterwards.

Mention in the PR what you tested and paste the relevant `PROBE`/`state` lines.

## Commit style

History is kept incremental and readable:

```
area: short imperative summary
```

Areas: `cruise`, `follow`, `nav`, `input`, `hud`, `docs`, `build`, `chore`. Keep each commit to one concern; don't mix a behaviour change with a docs rewrite.

## Pull request checklist

- [ ] The build passes (`build-mod.cmd` exits 0; CI is green).
- [ ] The change was tested in-game, with log lines included.
- [ ] `docs/CONFIGURATION.md` is updated if an ini key was added or changed.
- [ ] `CHANGELOG.md` has a line under `[Unreleased]`.
- [ ] No dependency, no native call without `__try`, no speed writes.

## Licence

By contributing you agree your contribution is licensed under GPL-3.0, the same as the rest of the project.
