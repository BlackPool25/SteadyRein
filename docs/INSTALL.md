# Installation

SteadyRein is a single `.asi` plugin plus an ini file. It needs ScriptHookRDR, and it does not modify any game archive.

## 1. Install ScriptHookRDR

SteadyRein talks to the game through [ScriptHookRDR](https://www.nexusmods.com/reddeadredemption/mods/164).

1. Download ScriptHookRDR.
2. Copy **both** `ScriptHookRDR.dll` and `dinput8.dll` into the folder that contains `RDR.exe`.

`dinput8.dll` is the ASI loader: without it the game never loads any `.asi`, including this one.

## 2. Install SteadyRein

Copy these two files into the same folder as `RDR.exe`:

```
RDR.SteadyRein.asi
SteadyRein.ini
```

Typical locations:

- Steam: `...\steamapps\common\Red Dead Redemption\`
- Rockstar Launcher: `...\Red Dead Redemption\`
- Epic: `...\Red Dead Redemption\`

## 3. First launch

1. Start the game and **load a save**. Script threads only exist in-game; at the main menu the mod is loaded but idle.
2. Mount your horse.
3. A one-time hint tells you the cruise key and the follow key.

### What the mod writes on first run

- `SteadyRein.log` — only when `Log=1`. It is appended to, never overwritten.
- `SteadyRein.learn` — the learned press rhythm for the horse you ride. Delete it to relearn.
- `SteadyRein.seen` — marks that the one-time hint has been shown. Delete it to see the hint again.
- `gabindings.xml.steadystein.bak` — a one-time backup made before the mod fills Spur's **empty secondary** binding.

Nothing else is touched. No archive, no save, no setting is rewritten.

### The spur binding

The mod presses a real key to spur. RDR1 leaves Spur's secondary binding empty, so SteadyRein fills it with a spare key and writes a backup first.

- To choose the key yourself: bind any spare key to **Spur** in the game's controls, then set `BindTapKey=0`. The mod will use whatever you bound.
- To undo everything: restore `gabindings.xml.steadystein.bak` over `gabindings.xml` (game closed), or clear the secondary Spur binding in-game.

## 4. Recommended game settings

| Setting | Recommended | Why |
|---|---|---|
| Horse control (third person) | **Horse relative** | Camera-relative steering is interpreted against the camera, which fights any scripted steering |
| Hold to sprint (vehicle) | Off | Unrelated to horses; leave as you like |
| Subtitles / HUD | Your choice | The mod draws its own status line |

## Uninstall

1. Close the game.
2. Delete `RDR.SteadyRein.asi` and `SteadyRein.ini`.
3. Optionally delete `SteadyRein.log`, `SteadyRein.learn`, `SteadyRein.seen`.
4. Restore the binding backup if you want the original `gabindings.xml` back.

## Updating

Replace `RDR.SteadyRein.asi`. Keep your `SteadyRein.ini` — new keys fall back to their defaults when absent — or replace it to pick up new defaults deliberately.

## Verifying it loaded

Set `Log=1`, launch, load a save, and check `SteadyRein.log` next to the exe:

```
SteadyRein 1.1.0 starting (pid …)
script registered
SteadyRein 1.1.0 loop started (thread …)
```

If the file is missing entirely, ScriptHookRDR is not loading ASI plugins.
