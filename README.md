![SteadyRein](assets/banner.png)

# SteadyRein

**Hands-free riding and ride-along for *Red Dead Redemption* (PC).**

Walk to gallop without mashing the spur, keep the horse at a steady pace with one key, and hold station behind a companion instead of steering into them.

[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)
[![Version](https://img.shields.io/badge/version-1.1.0-brightgreen.svg)](CHANGELOG.md)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)]()
[![RDR1 PC](https://img.shields.io/badge/game-RDR1%20PC%20(2024)-a0522d.svg)]()

---

## Contents

- [Why this exists](#why-this-exists)
- [Features](#features)
- [Requirements](#requirements)
- [Installation](#installation)
- [Controls](#controls)
- [Configuration](#configuration)
- [How it works](#how-it-works)
- [Status and known limitations](#status-and-known-limitations)
- [Troubleshooting](#troubleshooting)
- [Building from source](#building-from-source)
- [Credits](#credits)
- [Licence](#licence)

---

## Why this exists

RDR1's manual lists **"(HOLD) Trot / (TAP) Gallop"**. That is literal. The engine counts discrete spur presses (`NumSpursToTransition`, `SpurInterval`, `DoubleSpurThresh` in `RDR.exe`) and advances the gait when the counter fills. *Holding* the sprint key maps to the maintain/follow path and can never climb a gait — which is why holding Shift on PC feels broken and why keyboards make long rides painful.

SteadyRein supplies the presses the engine is counting, and never writes speed directly. Gait animation, stamina cost, terrain response and mission caps all stay vanilla, because the game is doing the galloping — the mod is only tapping the spur.

## Features

### Ride hands-free
- **One key to cruise.** Press your cruise key (CapsLock by default) and the horse walks up through every gait and holds the top one.
- **Learns your horse.** Press rhythm is chosen by a UCB1 bandit over press intervals, scored on speed gained vs. stamina spent, and saved to `SteadyRein.learn`.
- **Not a metronome.** Effort drifts over tens of seconds, the horse is pressed when it fades and eased when it surges, corners are taken slower and driven out of, and occasionally it is simply let run.
- **Stamina is respected.** Pressing is eased below a freshness threshold and resumed once the horse has recovered.
- **Shift stays vanilla.** The mod never touches Shift; the original hold behaviour is untouched.

### Ride with a companion
- **Tap the follow key beside a mounted rider.** SteadyRein holds station behind them, matching their pace and staying on the ground they actually rode.
- **Route based, not "point at them".** The companion's track is recorded as a breadcrumb route; the follower rides that route to a slot a few metres behind them, so a bend does not become a shortcut through a fence.
- **Graceful with speed changes.** The gait plan is driven by distance-to-slot: gallop to catch up, settle to their pace at the slot, ease below them if you drift inside it.
- **Slows for what is ahead.** Curvature of the route, slope, obstacles in the path and remembered obstacles all reduce the plan.
- **Recovers rather than grinds.** If the horse jams, it reverses out, remembers the spot, and tries again.
- **Camera drive.** The game camera pans itself onto the route direction (closed-loop mouse motion), which is what steers the horse under RDR1's default camera-relative control.
- **Native presentation.** The status line and light are drawn with the game's own text and rect calls; the companion's name comes from the game.

## Requirements

| | |
|---|---|
| Game | *Red Dead Redemption* PC (2024), x64 |
| Loader | [ScriptHookRDR](https://www.nexusmods.com/reddeadredemption/mods/164) (`ScriptHookRDR.dll` + `dinput8.dll`) |
| OS | Windows 10/11 |
| Runtime | None beyond the game and ScriptHookRDR |

## Installation

1. Install **ScriptHookRDR** first: put `ScriptHookRDR.dll` and `dinput8.dll` in the folder containing `RDR.exe`.
2. Copy `RDR.SteadyRein.asi` and `SteadyRein.ini` into the same folder.
3. Launch the game and **load a save**. Script threads only run in-game; nothing happens at the main menu.
4. Mount your horse. The one-time hint appears once (configurable).

On first run the mod fills **Spur's empty secondary binding** in `gabindings.xml` so it has a real key to press, and writes a one-time backup next to it (`gabindings.xml.steadystein.bak`). If you would rather keep the bindings untouched, set `BindTapKey=0` and bind a spare key to Spur yourself.

Full step-by-step, including a clean uninstall: **[docs/INSTALL.md](docs/INSTALL.md)**.

## Controls

| Key | Action |
|---|---|
| **CapsLock** | Cruise on / off (configurable via `CruiseKey`) |
| **G** | Ride with the nearby companion on / off (configurable via `FollowKey`) |
| **F8** | Debug readout on / off |
| **F9** | Logging on / off |
| Shift | Unchanged from vanilla |

`H` is deliberately unused: RDR1 binds it to the horse whistle.

## Configuration

Every behaviour is an ini key, read once at launch. The common ones:

| Key | Default | What it does |
|---|---|---|
| `Mode` | `1` | `1` = dedicated cruise key, `0` = hold Shift (which cannot climb) |
| `CruiseKey` | `20` | Virtual-key code; `20` = CapsLock. Alternatives: `86` V, `66` B, `78` N |
| `FollowKey` | `71` | `71` = G |
| `FollowOffset` | `3.8` | Metres behind the companion to hold |
| `FollowLateral` | `0.9` | Metres off their shoulder |
| `FollowRange` | `15` | How close a rider must be to be offered |
| `SteerInvert` | `0` | Flip if the follower ever steers away from the target |
| `GateStamina` | `1` | Ease off pressing when the horse is tired |
| `Log` | `0` | Write `SteadyRein.log` (set to `1` when reporting a bug) |

Full reference with ranges and effects: **[docs/CONFIGURATION.md](docs/CONFIGURATION.md)**.

## How it works

Three parts, all vanilla-safe:

1. **Presses, not speed.** The mod injects real presses on the spur binding. The engine's own gait counter does the rest.
2. **A rider model.** Press timing is generated from a small model of an attentive rider: drifting effort, hesitations, breathers, stamina response, corner easing.
3. **A route follower.** The companion's track is the route. The follower tracks it with a speed-scaled lookahead, plans its gait from distance and speed, brakes on the real brake binding, and steers with lead compensation so it does not swing past the target.

Technical write-up, including the natives that lie and how each was identified: **[docs/HOW-IT-WORKS.md](docs/HOW-IT-WORKS.md)**.

## Status and known limitations

SteadyRein is published as an **active playtest**. Cruise is mature and has been used for long rides. Ride-along is newer and still being tuned; it is included because it is usable, not because it is finished.

- Follow positioning depends on the game's own path. If the companion crosses ground they never rode (you engaged late, or they cut a corner you did not see), the follower has no map for that leg and will walk it.
- RDR1 exposes no terrain query, so cliffs and water are inferred from the recorded route and from the follower's own vertical movement — the follower does not "see" a cliff that nobody has ridden near.
- If the game is set to **camera-relative horse control**, keyboard steering behaves relative to the camera. Horse-relative is recommended for scripted following.
- Other ASI mods that also inject input, or that replace the same natives, may conflict. Please report them with a log.

## Troubleshooting

| Symptom | Try |
|---|---|
| Nothing happens | ScriptHookRDR installed? A save loaded? Check `SteadyRein.log` with `Log=1` |
| Cruise does not press | `BindTapKey=1` and relaunch; the mod needs a spare key bound to Spur |
| Horse slows or backs up oddly | The brake binding changed; the mod reads `@GENERIC.BRAKE` from `gabindings.xml` |
| Keys fire in another window | Should not happen; the mod releases on focus loss and during Windows screenshots. Report with a log |
| Follow steers the wrong way | Set `SteerInvert=1` |

Full guide, including how to capture a useful log and what each probe field means: **[docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)**.

## Building from source

```bat
build-mod.cmd
```

Output: `out\RDR.SteadyRein.asi`. Requires Visual Studio 2022 Build Tools (MSVC x64); no third-party libraries, links only `user32.lib`. Details and the CI setup: **[docs/BUILDING.md](docs/BUILDING.md)**.

## Credits

- **ScriptHookRDR** by Alexander Blade — the script loader this mod targets.
- **TheRouletteBoi's RDR1 native database** — the community dump used to verify every native, hash and argument shape.
- **Rockstar San Diego / Double Eleven** — the game being modded.
- Everyone who rode with a debug build and sent a log.

## Licence

GPL-3.0. See [LICENSE](LICENSE). In short: use it, change it, ship it — keep it open and credit the source.


