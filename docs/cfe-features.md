# CFE Patch Redux features

RedAlert1-NG includes ports of features from
[CFE Patch Redux](https://github.com/ChthonVII/CnC_Remastered_Collection) for Red Alert.
The settings are read once at startup from the `[CFE]` section of `REDALERT.INI`
(the same file that stores the game options and hotkeys).

The names and default values match `DEFAULT.CFEPATCHREDUX_RA.INI` from CFE Patch Redux.
An entry that is missing, or a missing `[CFE]` section, keeps the default value.
The code that reads them is in `redalert/cfeconfig.cpp`.

```ini
[CFE]
VERSION_ANNOUNCE=1
OOM_REPAIR=1
INSTANT_CAPTURE=1
INACCURACY_BUGFIX=1
ORE_INDEX_BUGFIX=1
GEM_OVERLOAD_FIX=1
LONG_BGAP_BUGFIX=1
MIG_AMMO_FUDGE=1
BUILDING_CAPTURE_ANNOUNCE=1
SMARTER_SONAR=1
BURNING_TREE_FIX=1
DEATHS_DOOR_FIX=1
TANYA_GUARD=1
SAFE_SABOTAGE=1
ORE_GROWTH_SCALE=1
ORE_CAPACITY_OFFSET=0
TURKEY_FIX_MODE=2
```

## Features and settings

| Setting | Default | Meaning |
| --- | --- | --- |
| `INACCURACY_BUGFIX` | `1` | Reads the correctly spelled `Inaccurate` bullet key (instead of `Inaccuate`) and lets homing projectiles use the circular error of probability scatter. |
| `OOM_REPAIR` | `1` | A building repair that runs out of money is paused until there is money again, instead of being cancelled. |
| `INSTANT_CAPTURE` | `1` | Engineers capture buildings regardless of how damaged they are. |
| `TANYA_GUARD` | `1` | Tanya attacks infantry in guard mode. `0` = off, `1` = multiplayer (including skirmish) only, `2` = single player and multiplayer. |
| `SAFE_SABOTAGE` | `1` | Buildings destroyed with C4 never spawn surviving infantry. `0` = off, `1` = single player only, `2` = single player and multiplayer. |
| `SMARTER_SONAR` | `1` | The sonar pulse only reveals submarines that are hostile to the house that fired it. |
| `MIG_AMMO_FUDGE` | `1` | Gives two-shooter fixed-wing aircraft (MIG and Yak) one extra ammo when their maximum ammo is odd, keeping their original number of shots now that the odd-ammo extra-shot bug is fixed. |
| `BUILDING_CAPTURE_ANNOUNCE` | `1` | Plays the unfinished "building captured" voice (`STRUCAP1`) to the local player, once, when they are the old or the new owner of a captured building. |
| `BURNING_TREE_FIX` | `1` | Burning trees stay at 1 HP until the fire goes out, can be damaged while burning and crumble at rate 3, so they burn down and clear their cell properly. |
| `DEATHS_DOOR_FIX` | `1` | When a hit would destroy a techno object but survival is plausible and does not break the balance, the object is left at 1 HP instead. |
| `ORE_INDEX_BUGFIX` | `1` | Makes ore harvesting, ore value and the spread threshold consistently use zero-indexed ore levels. |
| `GEM_OVERLOAD_FIX` | `1` | When a harvester has no room for all gem bails, it converts ore to gems and dumps the ore back into the cell instead of losing the gems. |
| `ORE_CAPACITY_OFFSET` | `0` | Added to the `Storage` value of every building that has one (refineries, silos). Negative values reduce capacity; the result is never below 0. |
| `ORE_GROWTH_SCALE` | `1` | Number of times the map growth logic runs per game tick (`1` is the original speed, `2` is twice as fast, `0` turns growth off). Ore mine heads use this only together with the not-yet-ported Better Ore Growth feature. |
| `LONG_BGAP_BUGFIX` | `1` | Uses the same square proximity check for every building gap size and fixes the old long-gap placement bugs. Keeps RedAlert1-NG's allied build-off support. |
| `VERSION_ANNOUNCE` | `1` | Shows `RedAlert1-NG with CFE Patch Redux features` for 20 seconds at the start of a game. |
| `TURKEY_FIX_MODE` | `2` | Country Turkey build speed bonus. `0` = no bonus, `1` = 10% faster build time (`0.9x`), `2` = bonus as if it had 1.1 times as many factories beyond the first. Works together with the `FastAMBuildSpeed` option. |

## Multiplayer

These settings are per-computer and are not sent between players.
For a multiplayer game, every player should use the same values for settings that change
the game logic (`INACCURACY_BUGFIX`, `OOM_REPAIR`, `INSTANT_CAPTURE`, `TANYA_GUARD`,
`SAFE_SABOTAGE`, `SMARTER_SONAR`, `MIG_AMMO_FUDGE`, `BURNING_TREE_FIX`, `DEATHS_DOOR_FIX`,
`ORE_INDEX_BUGFIX`, `GEM_OVERLOAD_FIX`, `ORE_GROWTH_SCALE`, `ORE_CAPACITY_OFFSET`,
`LONG_BGAP_BUGFIX`, `TURKEY_FIX_MODE`),
or the game can go out of sync.
`VERSION_ANNOUNCE` and `BUILDING_CAPTURE_ANNOUNCE` only affect what the local player sees
or hears.

## Not ported yet

Other CFE Patch Redux features (A* pathing, attack-move, rally points, harvester optimizations,
smarter aircraft and repair bays, better ore growth, wall building, veterancy, Q-move,
chronosphere changes and the remaining settings) are not included in this port.
