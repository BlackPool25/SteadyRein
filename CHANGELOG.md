# Changelog

All notable changes to SteadyRein are recorded here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- Follow: camera drive. The game camera is read and panned with closed-loop mouse motion so its yaw tracks the route direction, which is what actually steers the horse under RDR1's default camera-relative horse control.

### Changed
- Follow: speed plan is now distance-to-slot based (catch up at up to 8 m/s, settle to the companion's pace at the slot, ease below it if inside).
- Follow: slot is measured along the companion's recorded route instead of their instantaneous heading.
- Follow: gait changes carry Â±1 m/s hysteresis; gait steps are quicker; braking starts earlier.

### Fixed
- Position reading: horizontal plane is (f0, f2) of `GET_POSITION`, not (f0, f1) — f(1) read 0.00 in all 910 probe lines, so every heading, bearing and distance ran on a 1-D line and the follower could not steer at all.
- Native heading seed converted with the +90° offset (native heading is CCW from the +f2 axis).- Brake no longer presses `S` (which is `@GENERIC.MOVE_BACK`). The brake binding is read from `@GENERIC.BRAKE` in `gabindings.xml`.
- Steering sign no longer flips mid-ride; runtime calibration removed.
- Follow no longer leaves the steering key down when it has nothing to steer at.
- Windows screenshot overlay (Win+Shift+S) now mutes injected input.

## [1.1.0] - 2026-12-14

First public playtest build.

### Added
- **Cruise**: dedicated cruise key (CapsLock) that climbs gaits by injecting real spur presses on a genuine Spur binding.
- **Rhythm learner**: UCB1 bandit over press intervals scored on speed gained vs stamina spent, persisted to `SteadyRein.learn`.
- **Rider model**: drifting effort, hesitations and breathers with timing debt repayment, stamina-aware easing, corner slow-in / exit boost.
- **Follow**: tap the follow key near a mounted companion to hold station behind them. Breadcrumb route with cost-optimal entry, slot on the route, pure-pursuit steering with lead compensation, gait-based speed plan, real brake, obstacle avoidance, remembered obstacles, jam recovery.
- **HUD**: status line and light drawn with the game's own text and rect calls; companion's name resolved from the game.
- **Diagnostics**: append-only `SteadyRein.log`, `PROBE` flight-recorder lines while following, F8 debug readout, F9 log toggle.
- **Safety**: input released on focus loss, Escape/menu and Windows screenshot overlay; paused game and cutscenes block injection.
- **Docs**: install, configuration, how-it-works, troubleshooting, building, screenshots, contributing.

### Known limitations
- Ride-along is in active playtest and still being tuned.
- No terrain query is exposed by the game; cliffs and water are inferred from the recorded route and own vertical movement.
- Game setting *Horse control* should be **Horse relative** for scripted steering.

[Unreleased]: https://github.com/BlackPool25/SteadyRein/compare/v1.1.0...HEAD
[1.1.0]: https://github.com/BlackPool25/SteadyRein/releases/tag/v1.1.0


