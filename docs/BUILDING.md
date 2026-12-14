# Building

## Requirements

- **Visual Studio 2022 Build Tools** with the *Desktop development with C++* workload (MSVC x64), or a full Visual Studio 2022 install.
- Windows 10/11.
- No package manager, no third-party libraries. The plugin links only `user32.lib`.

## Build

From the repository root:

```bat
build-mod.cmd
```

The script calls `vcvars64.bat`, then compiles `src\steadyrein.cpp` directly:

```bat
cl /nologo /LD /O2 /EHsc /MT /std:c++17 /DNDEBUG /W3 "src\steadyrein.cpp" ^
   /Fe:"out\RDR.SteadyRein.asi" /link /SUBSYSTEM:WINDOWS user32.lib
```

| Flag | Why |
|---|---|
| `/LD` | Produce a DLL (`.asi` is a DLL with a different extension) |
| `/O2` | Optimise |
| `/MT` | Static CRT — no VC++ redistributable needed |
| `/std:c++17` | Language level used by the source |
| `/W3` | Standard warning level |

Output: `out\RDR.SteadyRein.asi`.

If `vcvars64.bat` is somewhere else on your machine, edit the path at the top of `build-mod.cmd`.

## Install a local build

Copy `out\RDR.SteadyRein.asi` into the game folder, replacing the previous one. Close the game first: the ASI is loaded at launch, so a rebuild only takes effect on the next start.

## Diagnostic build

`tools\probe\build-probe.cmd` builds `HorseProbe.asi`, a separate throwaway plugin used to identify undocumented natives (gait enum values, argument shapes, whether a prompt system latches). It is kept in the repository because the findings in [HOW-IT-WORKS.md](HOW-IT-WORKS.md) came from it.

## Continuous integration

`.github/workflows/build.yml` builds the plugin on `windows-latest` for every push and pull request, and uploads the `.asi` as a workflow artifact. A green build check means the source compiles cleanly with MSVC; it does not mean the behaviour was tested in-game.

## Code layout

SteadyRein is deliberately a single translation unit, `src/steadyrein.cpp`, in named sections:

| Section | Contents |
|---|---|
| config | ini parsing and defaults |
| logging | append-only file log, `PROBE` lines |
| input | focus guards, key injection, screenshot / menu mutes |
| spur binding | reads `gabindings.xml`, fills Spur's spare key, resolves brake and move-back |
| rhythm learner | UCB1 arms, window scoring, persistence |
| native sweep | developer F11/F12 experiments |
| world scan | actor list, candidate ranking, companion names |
| rider state | mount sampling, heading tracking, turn rate |
| navigation | breadcrumb route, cost-optimal entry, slot on route, pure pursuit |
| follow driver | steering, gait plan, brake, recovery, probe |
| HUD / UI | drawn status line and light |
| main loop | state machine, hotkeys, gates |

## Style

- C++17, no exceptions for control flow besides the SDK's `__try` guards around native calls.
- No new dependencies. If something can be done with `windows.h` and the C runtime, do that.
- Every block that encodes a discovered game behaviour gets a comment saying **what the game does**, not what the code does.
- Timing and tuning constants live at the point of use with a comment explaining the measurement they came from.

## Testing a change

1. Build, install, restart the game, **load a save** (script threads do not run at the menu).
2. Mount a horse.
3. For cruise: engage the cruise key and watch `state:` lines at 1 Hz; `gait` should climb and hold.
4. For follow: engage near a moving mounted NPC, then read the `PROBE` lines — `db` should fall, `err` should trend to zero, and `why` should show `gaitUp` during catch-up and `hold` at station.
5. Report both the intended change and any change in `why`/`err` behaviour in the PR.
