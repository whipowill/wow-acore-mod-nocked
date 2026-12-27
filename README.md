# Nocked

An AzerothCore module for 3.3.5a. Hunters keep their bow (or gun, or crossbow) in hand, and their quiver on their back, whenever they are out of combat. After talking to an NPC, looting, riding or a loading screen the bow comes back out by itself.

## How it works

**Bow.** The client tells the server whenever it puts a weapon away or draws one, so the server knows the client's state. When a hunter is out of combat and the bow is not out, the module sends one line of Lua to the client through Warden, `ToggleSheath()`, which is the same as pressing the sheath key. It repeats until the bow is out (at most 4 presses). The key cycles unarmed, melee, ranged, so from unarmed (after a dialog or loot) both presses go out in one script and the melee weapon is not drawn in between. No addon and no client patch.

Setting the state from the server instead, with no key press, was tried at length: the client takes it only some of the time, so this module always uses the key.

**Quiver.** The client draws the quiver where a sheathed two-handed weapon is also drawn, and the weapon wins. The module hides a two-hander whenever it is not in the hand. Only what is drawn changes; the item and its stats are untouched. It shows again when it is drawn in melee.

## Install

Put the folder in `modules/`, re-run CMake and rebuild. Copy `conf/Nocked.conf.dist` to `Nocked.conf` and edit it. There is no SQL to import.

Warden must be on in `worldserver.conf`:

| Setting | Value |
|---|---|
| `Warden.Enabled` | `1` |
| `Warden.NumLuaChecks` | `1` or more |
| `Warden.NumMemChecks`, `Warden.NumOtherChecks` | `0` (a Warden packet is capped at 500 bytes; leftover checks delay the script) |
| `Warden.ClientCheckFailAction` | `0` (log only) |

The stock database already has Lua rows in `warden_checks`. The client must answer Warden.

## Silence the sheath sounds (optional)

Every time the bow comes back out, the client plays its sheath sound. The server can't stop that, so this module comes with six blank sound files that replace the sounds of drawing and putting away weapons and shields. This is the best I could do.

Copy the `Data` folder from `client/` into your World of Warcraft folder, so the files end up here:

```
World of Warcraft/Data/Sound/interface/SheathMetal.wav
World of Warcraft/Data/Sound/interface/SheathShield.wav
World of Warcraft/Data/Sound/interface/SheathWood.wav
World of Warcraft/Data/Sound/interface/UnsheathMetal.wav
World of Warcraft/Data/Sound/interface/UnsheathShield.wav
World of Warcraft/Data/Sound/interface/UnSheathWood.wav
```

Then restart the game. No patch file (`.MPQ`) is needed.

- Each player has to do this on their own computer.
- It silences these sounds for every character you see, not only your own hunter. Other sounds stay.
- To get the sounds back, delete the six files and restart the game.

## Settings

| Setting | Default | |
|---|---|---|
| `Nocked.Enable` | `1` | Master switch. |
| `Nocked.BatchPresses` | `1` | From unarmed, send both presses in one script so the melee weapon is not drawn in between. |
| `Nocked.HideTwoHander` | `1` | Hide a two-handed weapon whenever it is not in the hand, so the quiver shows. |
| `Nocked.MaxPresses` | `4` | Most sheath presses per episode before it gives up. |
| `Nocked.SettleMs` | `1000` | Wait after the client's last report before the next press, so each draw animation finishes. |
| `Nocked.FishingMs` | `4000` | Leave the weapon alone while fishing and this long after, so you can cast again before the bow comes out. |
| `Nocked.Debug` | `0` | Print what the client reported and each press in the player's own chat. |

## Notes

- Only hunters with a ranged weapon equipped, and only out of combat. It leaves you alone while mounted, flying or dead.
- You see the bow come out through the sheath animation after a dialog, loot or login.
- Other players see the hunter without the two-hander on their back while it is not in the hand.
- If the bow is never reached, turn on `Nocked.Debug` to see the states the client reported.
- Other modules that use Warden payloads (for example AutoCast's retarget) can share it; this module uses payload ids 9201 and 9202.

## License

[GNU Affero General Public License v3.0](LICENSE)

## External Links

- [AzerothCore](https://github.com/azerothcore/azerothcore-wotlk)
- [AzerothCore module guide](https://www.azerothcore.org/wiki/create-a-module)
