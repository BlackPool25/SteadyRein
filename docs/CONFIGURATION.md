# Configuration

`SteadyRein.ini` sits next to `RDR.SteadyRein.asi` and is read **once at launch**. Delete it to run on defaults. Missing keys use their defaults.

Booleans are `0` / `1`. Percentages are `0`â€“`100`.

## [General]

| Key | Default | Effect |
|---|---|---|
| `Enabled` | `1` | Master switch. `0` disables everything, follow included. |
| `SpawnHelp` | `1` | One-time hint. `0` never, `1` once ever, `2` every launch. |

## [Controls]

| Key | Default | Effect |
|---|---|---|
| `Mode` | `1` | `1` = dedicated cruise key. `0` = hold Shift. **Shift can never climb a gait** â€” RDR1's hold path is the maintain state â€” so `0` only produces the vanilla behaviour. |
| `CruiseKey` | `20` | Virtual-key code for cruise. `20` CapsLock, `86` V, `66` B, `78` N, `77` M. |
| `FollowKey` | `71` | Virtual-key code for follow. `71` = G. Values F8â€“F12 are remapped to G to avoid the debug hotkeys. `H` is not offered: RDR1 binds it to the whistle. |

## [Rhythm]

| Key | Default | Effect |
|---|---|---|
| `CadenceMs` | `420` | Starting press interval before the learner takes over. |
| `EvalPresses` | `6` | Presses per evaluation window. A window is scored and may be discarded if terrain, a collision or a corner disturbed it. |
| `StopAfterIdle` | `0` | `0` presses indefinitely while engaged. `2`â€“`3` stops once the horse is exhausted. |
| `FloorMs` | `300` | Fastest allowed interval. Below roughly 300 ms the engine merges presses and speed stops improving. |
| `CeilMs` | `650` | Laziest allowed interval. |

The learner runs a UCB1 bandit over `520/460/420/380/340/300 ms`, scoring each window as `speed gained âˆ’ stamina spent Ã— 6`, and persists the result to `SteadyRein.learn`.

## [Realism]

| Key | Default | Effect |
|---|---|---|
| `Realism` | `1` | `0` produces a fixed metronome rhythm. `1` enables everything below. |
| `JitterMs` | `30` | Slow random walk applied to press timing. |
| `HesitationPct` | `2` | Chance of a brief let-up per press. Borrowed time is repaid later, so the average cadence stays on plan. |
| `RestPct` | `4` | Chance of a short breather. Repaid the same way. |
| `WorkRatePct` | `10` | How much rider effort wanders over time (Â±%). |
| `CoastPct` | `5` | Chance to simply let the horse run for a moment. Disabled while following. |
| `TurnAssist` | `1` | Ease into corners, drive out of them. |
| `TurnYawRate` | `40` | Degrees per second that counts as "cornering". |
| `TurnEasePct` | `80` | How much to ease while cornering. |
| `TurnBoostPct` | `12` | How much to push coming out of a corner. |
| `TurnBoostMs` | `1400` | How long the corner exit boost lasts. |

## [Stamina]

| Key | Default | Effect |
|---|---|---|
| `GateStamina` | `1` | Respect the horse's freshness. |
| `LowStamina` | `0.30` | Below this freshness, pressing is eased. |
| `ResumeStamina` | `0.65` | Above this, pressing resumes. |

## [Gates]

| Key | Default | Effect |
|---|---|---|
| `GateWater` | `0` | Do not press while in water. |
| `GateCombat` | `0` | Do not press in combat. |
| `GateCrowd` | `0` | Do not press in crowds. |
| `CrowdRadius` | `12` | Crowd radius in metres. |
| `CrowdLimit` | `7` | Actors within the radius that count as a crowd. |

## [Follow]

| Key | Default | Effect |
|---|---|---|
| `FollowRange` | `15` | Metres within which a mounted rider can be followed. |
| `FollowOffset` | `3.8` | Metres behind the companion to hold station, measured along their route. |
| `FollowLateral` | `0.9` | Metres off their shoulder. |
| `FollowSteer` | `1` | Let the mod steer. `0` = speed only, you steer. |
| `SteerInvert` | `0` | Flip the steering direction if the follower ever turns away. The default is verified from playtest logs; only change it if a different build disagrees. |
| `FollowAvoid` | `1` | Bend around horses, wagons and people ahead. |
| `CameraDrive` | `0` | Pan the camera with relative mouse motion so the route direction is where the camera looks. Needed for the game's default camera-relative horse control; `0` = A/D steering only. |
| `FollowOnlyCompanions` | `1` | Only offer the prompt to a rider who is actually moving (and not hostile). `0` offers it to any mounted rider in range. |
| `FollowLabel` | `Ride with` | Prompt text before the name. Edit to localise. |
| `StopLabel` | `Stop following` | Prompt text while following. |

## [Display]

| Key | Default | Effect |
|---|---|---|
| `NativePrompt` | `0` | Try the game's own `ADD_SCRIPT_USE_CONTEXT` prompt instead of the drawn status line. Experimental; the drawn widget takes over if the label does not resolve. |
| `StatusDot` | `1` | Small light beside the status text. It glows only while the follower is actually driving. `0` = text only. |
| `PromptMarginX` | `48` | Pixels from the right edge. |
| `PromptMarginY` | `44` | Pixels from the bottom edge. |
| `DebugHud` | `0` | Live readout. **F8** toggles it at runtime. |

## [Log]

| Key | Default | Effect |
|---|---|---|
| `Log` | `0` | Append to `SteadyRein.log` next to the .asi. **Set to `1` when reporting a bug.** **F9** toggles it at runtime. |

With `Log=1`, while following, the mod also writes a `PROBE` line about seven times a second containing positions, headings, the aim point and its source, the steering decision, the gait plan, the throttle reason and the keys actually held. It is the single most useful artefact in a bug report.

## [Advanced]

| Key | Default | Effect |
|---|---|---|
| `BindTapKey` | `1` | Fill Spur's empty secondary binding so the mod has a real key to press. A one-time `gabindings.xml.steadystein.bak` is written first. `0` = you bind a spare key to Spur yourself. |

## Runtime hotkeys

| Key | Effect |
|---|---|
| F8 | Debug readout on / off |
| F9 | Logging on / off |
| F10 | Draw test overlay (developer) |
| F11 | Native argument sweep (developer) |
| F12 | Use-context probe (developer) |

The developer hotkeys exist to identify native signatures from inside the game. They are safe but noisy; leave them alone unless asked for a diagnostic.


