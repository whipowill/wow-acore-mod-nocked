# Nocked for AzerothCore

An Azerothcore module for Hunters to always have their bow and quiver displayed.

## How it works

- **Bow:** when the bow is put away out of combat (after a dialog, loot, a ride or a loading screen), the server presses the sheath key for you through Warden until it is back out. No addon needed.
- **Quiver:** a two-handed weapon on the back hides the quiver, so the module hides the weapon whenever it is not in the hand. Only the look changes.
- **No quiver, no shooting (optional):** a hunter without a quiver or ammo pouch in a bag slot can't use a ranged weapon. Traps, aspects, melee and the pet still work.

## Install

Put the folder in `modules/`, re-run CMake and rebuild. Copy `conf/Nocked.conf.dist` to `Nocked.conf` and edit it. There is no SQL to import.

Set this in `worldserver.conf`:

| Setting | Value |
|---|---|
| `Warden.Enabled` | `1` |
| `Warden.NumLuaChecks` | `1` or more |
| `Warden.NumMemChecks`, `Warden.NumOtherChecks` | `0` (other checks delay the key press) |
| `Warden.ClientCheckFailAction` | `0` (log only) |

## Settings

| Setting | Default | |
|---|---|---|
| `Nocked.Enable` | `1` | Master switch. |
| `Nocked.RequireQuiver` | `0` | `1`: no shooting without a quiver or ammo pouch in a bag slot. |
| `Nocked.HideTwoHander` | `1` | Hide a two-handed weapon that is not in the hand, so the quiver shows. |
| `Nocked.BatchPresses` | `1` | Skip drawing the melee weapon on the way to the bow. |
| `Nocked.MaxPresses` | `4` | Key presses before it gives up. |
| `Nocked.SettleMs` | `1000` | Wait between presses, in ms. |
| `Nocked.FishingMs` | `4000` | Wait after fishing, in ms, so you can cast again. |
| `Nocked.Debug` | `0` | Show each step in the player's chat. |

## Silence the sheath sounds (optional)

The client plays a sound each time the bow comes out. To silence it, copy the `Data` folder from `client/` into your World of Warcraft folder and restart the game. Each player does this on their own computer, and it silences these sounds for every character. Delete the six files in `Data/Sound/interface` to undo it.

## Notes

- Other modules can use Warden payloads too. This one uses ids 9201 and 9202.

## License

[GNU Affero General Public License v3.0](LICENSE)

## External Links

- [AzerothCore](https://github.com/azerothcore/azerothcore-wotlk)
- [AzerothCore module guide](https://www.azerothcore.org/wiki/create-a-module)
