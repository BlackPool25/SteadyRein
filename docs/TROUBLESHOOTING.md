# Troubleshooting

Start here: set `Log=1` in `SteadyRein.ini`, launch, load a save, reproduce the problem, then look at `SteadyRein.log` next to `RDR.exe`.

## The mod does not load

`SteadyRein.log` is never created, or there is no `script registered` line.

- `ScriptHookRDR.dll` **and** `dinput8.dll` must both be in the game folder. `dinput8.dll` is the ASI loader.
- Another `dinput8.dll` (ReShade, Special K, a different ASI loader) may be overriding ScriptHookRDR's. Use one loader.
- Script threads only exist after a save is loaded. The main menu does nothing.

## Cruise does nothing

- **Check `Mode`.** `Mode=0` means "hold Shift", which cannot climb a gait by design. Use `Mode=1`.
- **Check the spur binding.** The mod needs a real key to press. If `BindTapKey=0`, bind a spare key to Spur yourself. With `BindTapKey=1` the log should say `tap: HORSE.SPUR already has secondary DIK …` or `tap: bound HORSE.SPUR secondary to DIK …`.
- **Check the cruise key.** `CruiseKey=20` is CapsLock. Some keyboard software remaps CapsLock at the driver level.
- **Paused, cutscene, water, combat, crowd**: with gates enabled the mod deliberately does nothing. Check the `state:` line in the log: `act=0` means injections were blocked.

## The horse slows or backs up when it should brake

The brake binding changed. SteadyRein reads `@GENERIC.BRAKE` from your `gabindings.xml`; the log prints:

```
keys: brake=DIK 29, move-back=DIK 31 (from gabindings.xml)
```

On a default install, `29` is Left Ctrl (brake) and `31` is S (move back). If those numbers look wrong, rebind brake and move-back in the game's controls and relaunch.

## Keys fire in another window

This should not happen. Three guards exist: focus loss releases every key, Escape mutes input for the menu, and a Windows screenshot overlay (Win+Shift+S) mutes input until it is gone. If you can still reproduce it, capture a log with `Log=1` and report it — it is a priority bug.

## Follow does not engage

- The prompt only appears when a mounted rider is within `FollowRange` (default 15 m) and, with `FollowOnlyCompanions=1`, actually moving.
- `IS_PLAYER_CONTROLLABLE` must be true — not paused, not in a cutscene.
- If the prompt shows but the key does nothing, check the log for `follow: engaged …` or `follow: no valid rider in range`.

## Follow engages but behaves badly

The `PROBE` lines are the tool. Read them in this order:

| Field | Meaning | What to look for |
|---|---|---|
| `gap` | Straight-line distance to the companion | Growing steadily means the follower is falling behind |
| `db` | Route metres left to the slot | Should shrink when catching up; near 0 at station |
| `src` | Which branch chose the aim | `close` when inside the slot, `route` normally, `join` when returning to the track |
| `err` | Steering error in radians | Should trend to 0; stuck near ±3.14 means the aim is behind |
| `steerErr` / `yaw` | Lead-compensated error and measured turn rate | Large `yaw` with `steerErr` near 0 is a horse finishing a turn |
| `thr` / `why` | Throttle and its reason | `gaitUp` while far; `overSpd`/`gaitDown` while catching an overshoot |
| `heldW`, `heldA` | Keys the mod is holding | `heldW=0` while following means the mod is not asking for forward |
| `asW … asCtrl` | OS key state | Differences show the player's own keys |
| `stuckMs`, `rec` | Jam timer / recovery attempts | Non-zero repeatedly means terrain is blocking the route |

Common fixes:

- **Turns the wrong way** → `SteerInvert=1`.
- **Rides through/frames the companion** → reduce `FollowOffset` or increase it; check `db` and `gap`.
- **Too timid on catch-up** → the plan is intentionally speed-limited by braking distance; check `why` to see if it is holding for another reason first.
- **Camera-relative horse controls** fight scripted steering. Set horse control to **Horse relative** in the game settings.

## Windows screenshot steals the ride

Win+Shift+S opens a non-activating overlay; the game stays foreground, so the mod mutes on the Windows key chord and on the snipping overlay window. If the horse still moves during a capture, report it with the Windows build and how you took the screenshot.

## Crashes

ScriptHookRDR native calls can terminate the process if a signature is wrong. SteadyRein wraps risky calls in `__try` and logs before each experiment, so the last line of the log usually names the culprit. Include the log, the crash address if you have one, and the full mod list.

## Reporting a bug

Please include:

1. `SteadyRein.log` (with `Log=1`) covering the problem.
2. `SteadyRein.ini`.
3. Game version and storefront.
4. Your horse control setting (camera-relative or horse-relative).
5. Every other ASI / mod loaded.
6. What you did, what you expected, what happened.

Use the bug report template on GitHub.
