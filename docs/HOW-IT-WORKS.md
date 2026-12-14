# How SteadyRein works

This is the engineering write-up: what the game actually does, what it lies about, and why the mod is built the way it is.

## 1. The gait ladder is counter-driven

RDR1's manual lists `(HOLD) Trot / (TAP) Gallop` literally. Inside `RDR.exe` the horse gait is advanced by a spur counter (`NumSpursToTransition`, `SpurInterval`, `DoubleSpurThresh`). Pressing the spur increments the counter; when it fills, the gait advances one rung. Holding the sprint key takes the *maintain* path, which can never climb.

Measured gait bands on a standard horse:

| Gait | State | Typical speed |
|---|---|---|
| 1 | walk | 1â€“2 m/s |
| 2 | trot | 3â€“5.5 m/s |
| 3 | canter | 6â€“10 m/s |
| 4 | gallop | 11â€“18 m/s |

**Consequence:** speed is not a throttle. One press is one rung. Any controller that presses "because speed < target" will climb to a gallop and stay there. SteadyRein therefore controls *gait*, never speed.

## 2. Supplying the presses

Three approaches were tried:

| Approach | Result |
|---|---|
| `ACTOR_POP_NEXT_GAIT` | Advances the gait **downward** â€” it is a downshift |
| `SIMULATE_PLAYER_INPUT_GAIT` | Inert on the 2024 PC build |
| A real injected keypress on a genuine Spur binding | Works, and is vanilla-correct |

SteadyRein uses the third. On first run it fills Spur's **empty secondary** binding in `gabindings.xml` (after writing a one-time backup), then injects that key with `SendInput` using DIK scancodes. A press is held for ~50 ms: a zero-length down+up is invisible to a game polling the keyboard each frame.

Because the game receives an ordinary keypress, gait animation, stamina cost, terrain response and mission caps remain untouched.

## 3. Cruise: the rhythm learner

A press only pays if it lands before the counter decays, and pressing too fast gets merged by `DoubleSpurThresh`. The ideal cadence is horse-dependent, so the mod learns it.

- Arms: press intervals of 520 / 460 / 420 / 380 / 340 / 300 ms.
- After `EvalPresses` presses, a window is scored: `speed gained âˆ’ stamina spent Ã— 6`.
- Windows disturbed by terrain, a collision, a stop or a corner are **discarded** rather than taught.
- Selection is UCB1 (exploit the best arm, sometimes explore), persisted to `SteadyRein.learn`.

On top sits a rider model, so the output is not a metronome: slow drift in effort, pressure when the horse fades, easing when it surges, corner slow-in / exit boost, stamina-aware easing. Hesitations and breathers *borrow* time, and the borrowed time is repaid over the next presses, so the average cadence still matches the chosen arm.

## 4. Follow: route, slot, speed, steering

Following a rider across open country is a path problem. RDR1 exposes no navmesh query and no raycast, so the follower uses the only ground truth available: **the ground the leader actually rode**.

### Route

Every follow records the companion's position as a breadcrumb trail (one point per 0.8 m, ~200 m capacity, height included). A leader that jumps more than 8 m in one tick is treated as a teleport and the route restarts.

The route is a polyline with arc lengths. Entry onto it is chosen by cost, not proximity: `distance(us â†’ point) + route metres from that point to the leader`. That is the same "snap to road" a sat-nav performs, and it stops the follower joining the wrong end of a track the leader has doubled back along.

### Slot

The goal is not "where the leader is". It is a **slot behind them measured along their route**: the point exactly `FollowOffset` metres back along the path they rode, optionally shifted to a shoulder. A slot defined only by the leader's *heading* swings around them on every turn, which is what made early builds aim off the track.

### Speed plan

`pathDist` is the route distance still to ride to reach the slot. The speed plan is distance-based, not speed-matching:

```
catch.up   = min(pathDist Ã— 1.0, sqrt(2 Ã— 3.0 Ã— pathDist), 8.0)   // m/s
target     = leaderSpeed + catch.up
if inside slot:  target = leaderSpeed âˆ’ 2.0                        // let them pull ahead
```

then capped by route curvature (`v â‰¤ sqrt(3.6 / Îº)`), slope, and a turn cap. The arrival term is what stops the follower galloping through the slot and ending up in front.

Steering points at the route only as far as the slot (`look = min(lookahead, distBehind)`), so the follower never aims past the companion at their body.

### Gait controller

Target speed maps to a wanted gait, with 1 m/s hysteresis on the band edges so a target sitting on a boundary does not flicker. Then:

- `current < wanted` â†’ press spur (one rung per press; 240 ms spacing when two rungs are needed, 320 ms for one)
- `current > wanted` â†’ coast, let the gait decay
- same gait, too fast â†’ coast and, if meaningfully over plan, hold the **brake**

### Steering

Input is binary (A or D), and the horse turns fast and carries momentum. Steering is therefore lead-compensated: the turn rate is measured from the follower's own movement, and the controller steers on the error predicted ~0.35 s ahead, releasing the key before the heading arrives. Without this it swings past the target (observed: 3.1 rad of error in one second, then back again).

### Camera drive

RDR1's default horse control is **camera-relative**: W runs the horse where the camera looks, and A/D steer relative to the camera. The first follow builds only pressed W/A/D and never moved the camera, so the horse simply kept going in whatever direction the camera happened to face.

SteadyRein now reads the game camera (`GET_GAME_CAMERA` + `GET_CAMERA_DIRECTION`) and pans it with relative mouse motion (`SendInput` `MOUSEEVENTF_MOVE`) so its yaw tracks the aim direction. The loop is closed: the camera yaw is read back every tick and the mouse-to-radian gain is measured from how far the camera actually turned, so no mouse-sensitivity setting has to be guessed. With the camera on the route, W alone drives the horse there. In horse-relative control the camera drive stands down and A/D steering is used.

The probe reports `cam=` camera yaw, `cerr=` camera yaw error, `cg=` learned gain, `own=1` when the camera drive owns steering, `rel=` the game's horse-control mode.

### Terrain, obstacles, recovery

- **Slope** comes from the route's height profile; steep ground caps the plan.
- **Vertical speed** from the follower's own Z catches a fall (`vz < âˆ’5 m/s` reines in).
- **Obstacles**: live actors ahead push the aim sideways; a followed horse is excluded.
- **Remembered obstacles**: a jam writes a hazard point, and remembered points steer like live actors.
- **Recovery**: if forward is asked for but speed stays near zero, the horse reverses out for 700 ms, and after repeated failures the follow ends rather than grinding forever.

## 5. Things the game reports wrongly

Every one of these cost a debugging round; they are documented so nobody repeats them.

| Native | Claim | Reality on this build |
|---|---|---|
| `GET_ACTOR_VELOCITY` | Velocity vector | Magnitude is the speed; **direction is not usable** â€” a visibly circling horse reported a constant bearing. Speed comes from the magnitude, heading from position deltas |
| `GET_HEADING` | Heading | Returns **degrees**, not radians (`âˆ’19.59` for `âˆ’0.34 rad`) |
| `IS_ACTOR_DEAD` | Is dead | True for living NPCs |
| `IS_ACTOR_DRIVING_VEHICLE` | In a vehicle | True for mounted riders |
| `IS_GAME_PAUSED` | Paused | Reliable here, but the *player slot* was `âˆ’1`, making `IS_PLAYER_CONTROLLABLE` answer "yes" by default â€” clamping the slot to 0 made controllability honest |
| `ADD_SCRIPT_USE_CONTEXT` | Native prompt | Returns a non-zero handle that is not valid; RDR1 has no native hold prompt |
| `@GENERIC.BRAKE` binding | â€” | Not S. On a default install S is `@GENERIC.MOVE_BACK`; brake is `@GENERIC.BRAKE` (Left Ctrl). Pressing S to slow down walks the horse backwards |

Keys are read from the player's own `gabindings.xml` rather than hardcoded: `@GENERIC.BRAKE` for braking and `@GENERIC.MOVE_BACK` for reversing out of a jam.

## 6. Diagnostics

With `Log=1` the mod writes a structured trail: startup state, native probes, scan summaries, press and arm scores, follow lifecycle, stuck recovery, and â€” while following â€” a `PROBE` line about seven times a second:

```
PROBE me=x,y,z hdg=.. sp=.. gait=cur/want | lead=x,y,z lhdg=.. sp=.. gap=..
      | aim=x,y src=route|slot|join|close|fallback err=.. avoid=.. steerErr=.. yaw=.. dir=.. key=..
      | tgt=.. path=.. cap=.. k=.. sl=.. thr=.. why=hold|gaitUp|gaitDown|overSpd|tooClose|inStation|recover
      | trail=.. near=.. entry=.. off=.. db=.. slot=.. join=..
      | heldW=.. heldA=.. heldD=.. heldBrk=.. heldSpur=..
      | asW=.. asA=.. asS=.. asD=.. asCtrl=.. | stuckMs=.. rec=.. vz=..
```

That single line answers "why did it do that" for almost every bug: where both horses were, which aim branch was taken, what the steering decided, what gait was wanted, why the throttle did what it did, and which keys the mod versus the player had down.

## 7. Safety properties

- **No speed writes.** Only input injection; the game's own simulation produces the movement.
- **No archive edits.** The game's `.rpf` files and saves are never touched.
- **One binding edit, backed up.** Spur's empty secondary binding only, with `gabindings.xml.steadystein.bak`.
- **Focus discipline.** Every injected key is released when the game loses focus, when Escape opens a menu, and while a Windows screenshot overlay (Win+Shift+S) is up.
- **Bounded by design.** Paused game, cutscenes, and non-controllable states block injection entirely.


