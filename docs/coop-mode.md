# Red Alert co-op mode

Co-op mode lets two or more players play a map that behaves like a single player
mission: triggers decide the outcome, and the computer houses use the bases, teams
and production set up in the map. It is a port of `src/coop.asm` from
[CnCNet/ra-patches](https://github.com/CnCNet/ra-patches), which patches the
Windows 95 v3.03 executable (`ra95.dat`).

## Using it in a map

Add this to a multiplayer map:

```ini
[Basic]
IsCoopMode=yes
```

It has no effect in a single player game or in the Remastered DLL. In a co-op map:

- Give each player (`Multi1`, `Multi2`, ...) and each computer house a section with
  its `Credits` and `TechLevel`. The game does not apply the lobby settings for these.
- Alliances may name the player houses, for example `Allies=Multi1,Multi2`.
- Place the starting forces in the map. No MCV or starting units are created.
- End the mission with win or lose triggers. All players win or lose together, and a
  house is not defeated by losing all of its objects.
- Reinforcements for players who are not in the game are skipped.

## Allying players by start waypoint

`[AutoAllyWaypoints]` is for normal multiplayer maps. It has no effect in co-op, where
players do not start on waypoints, or in the Remastered DLL. Give each start waypoint, 0
to 15, a team letter:

```ini
[AutoAllyWaypoints]
0=A
1=B
2=A
3=B
```

Players that start on waypoints with the same letter begin the game allied. Only the first
character counts, and case matters. A waypoint without an entry has no team.
`Ally_Start_Waypoints` in `redalert/scenario.cpp` does this. It is a port of
`src/auto_ally.c`, which the patch calls from the `0053DDEB` hook.

In a skirmish all alliances go both ways. In a network game a computer player allies the
human players on its team, but they do not ally it, and computer players do not ally each
other. This matches the patch. The `FixAIAlly` setting below makes them go both ways there
too.

Players start on random positions only if the map has fewer start waypoints than there
are players. The original game also added random positions on any map with fewer than
eight waypoints that is not marked `Official=yes`. A player on a random position has no
team.

With `Paranoid=yes` in the `[AI]` section of the rules, which is the default, computer
players drop their alliances with human players when a computer player is defeated or a
human player forms a new alliance.

## Alliances with computer players

In a skirmish, players can always ally computer players. To allow it in network games too,
add this to the map, or to `rules.ini` for all maps:

```ini
[AI]
FixAIAlly=yes
```

- Start alliances from `[AutoAllyWaypoints]` go both ways in network games.
- Players can ally a computer player during the game with the alliance key. The computer
  player always accepts, and breaking the alliance ends it for both.

The default is `no`. The setting is `Rule.IsFixAIAlly`, and `Can_Ally_Computer()` in
`redalert/scenario.cpp` is the test for both cases. A map's value ends with that game.
Neither case applies in co-op, where the map sets the alliances.
In a network game, all players need the same value, so set it in the map. Add `Paranoid=no`
to keep these alliances when a computer player is defeated or two human players ally.

The patch does this in `src/ai_fixes.asm`:

| Address | Function | File here | Effect |
| --- | --- | --- | --- |
| `004DE5D2` | `HouseClass::Is_Allowed_To_Ally` | `house.cpp` | Allows a computer player as an ally |
| `004BD1DD` | `EventClass::Execute` | `event.cpp` | The computer player allies the player in return |

## How it works

`In_Coop_Mode()` and `Uses_Solo_Logic()` in `redalert/scenario.cpp` are the only
tests for the mode. `Uses_Solo_Logic()` is true for single player games and for co-op,
so use it in place of `Session.Type == GAME_NORMAL` where co-op should follow the
single player rules. The setting is stored in `Scen.IsCoopMode`, so it is saved with
the game.

## Hook mapping

The addresses are those of the unpatched `ra95.dat`. The function names come from an
IDA database of that executable. Each address was disassembled and matched to a line of
the source that EA released, using the `restored-win95-3.03` branch of
[CnCNet/CnCNet_RedAlert](https://github.com/CnCNet/CnCNet_RedAlert). The "Source" column
is the file under `redalert/` in this repository; find the line by the function name.

| Hook | Original function | EA source | Source | Effect in co-op |
| --- | --- | --- | --- | --- |
| `004AB659` | `Owner_From_Name(char const*)` +5D | [`CONQUER.CPP:5325`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/CONQUER.CPP#L5325) | `conquer.cpp` | Accepts `Multi1` to `Multi8` in owner lists |
| `004D406A` | `HouseClass::Can_Build` +56 | [`HOUSE.CPP:824`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L824) | `house.cpp` | The computer can build everything |
| `004D415D` | `HouseClass::AI` +29 | [`HOUSE.CPP:941`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L941) | `house.cpp` | Checks `IsToWin` |
| `004D41CA` | `HouseClass::AI` +96 | [`HOUSE.CPP:946`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L946) | `house.cpp` | Another house's win does not set `PlayerLoses` |
| `004D41D4` | `HouseClass::AI` +A0 | [`HOUSE.CPP:953`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L953) | `house.cpp` | Checks `IsToLose` |
| `004D4CAF` | `HouseClass::AI` +B7B | [`HOUSE.CPP:1236`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L1236) | `house.cpp` | Does not call `MPlayer_Defeated` |
| `004D4F2E` | `HouseClass::AI` +DFA | [`HOUSE.CPP:1313`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L1313) | `house.cpp` | Does not call `Expert_AI` |
| `004D85A9` | `HouseClass::MPlayer_Defeated` +339 | [`HOUSE.CPP:3697`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L3697) | not ported | Does not set `PlayerWins`. Never reached, see below |
| `004D8CAE` | `HouseClass::Init_Data` +6 | [`HOUSE.CPP:4127`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L4127) | `house.cpp` | Keeps the credits from the map |
| `004DA2A5` | `HouseClass::AI_Building` +1D | [`HOUSE.CPP:5428`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L5428) | `house.cpp` | Builds the map's base nodes |
| `004DB873` | `HouseClass::AI_Unit` +87 | [`HOUSE.CPP:5796`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L5796) | `house.cpp` | Builds units for teams |
| `004DBD35` | `HouseClass::AI_Vessel` +2D | [`HOUSE.CPP:5918`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L5918) | `house.cpp` | Builds vessels for teams |
| `004DC188` | `HouseClass::AI_Infantry` +30 | [`HOUSE.CPP:6038`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/HOUSE.CPP#L6038) | `house.cpp` | Builds infantry for teams |
| `004FE1C1` | `LogicClass::AI` | [`LOGIC.CPP:343`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/LOGIC.CPP#L343) | `logic.cpp` | Runs `HouseClass::AI` for all houses, not only `Multi1` and up |
| `00533180` | `Do_Reinforcements(TeamTypeClass const*)` +8 | [`REINF.CPP:372`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/REINF.CPP#L372) | `reinf.cpp` | Skips houses that are missing or defeated |
| `0053DDEB` | `Read_Scenario_INI` +D7F | [`SCENARIO.CPP:2394`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/SCENARIO.CPP#L2394) | `scenario.cpp` | Does not call `Create_Units` |
| `0053DFDD` | `Assign_Houses` +109 | [`SCENARIO.CPP:2616`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/SCENARIO.CPP#L2616) | `scenario.cpp` | Keeps a player's tech level from the map |
| `0053E085` | `Assign_Houses` +1B1 | [`SCENARIO.CPP:2659`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/SCENARIO.CPP#L2659) | `scenario.cpp` | Leaves `IsStarted` off for computer players |
| `0053E0CB` | `Assign_Houses` +1F7 | [`SCENARIO.CPP:2664`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/SCENARIO.CPP#L2664) | `scenario.cpp` | Keeps a computer player's IQ from the map |
| `0053E0EC` | `Assign_Houses` +218 | [`SCENARIO.CPP:2668`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/SCENARIO.CPP#L2668) | `scenario.cpp` | Keeps a computer player's tech level from the map |
| `0045FF34` | `BuildingClass::Repair_AI` +108 | [`BUILDING.CPP:5442`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/BUILDING.CPP#L5442) | `building.cpp` | Repairs only when `IsToRepair` or captured |
| `00460073` | `BuildingClass::Repair_AI` +247 | [`BUILDING.CPP:5452`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/BUILDING.CPP#L5452) | `building.cpp` | Sells only when `IsAllowedToSell` |
| `00554926` | `TActionClass::operator()`, `TACTION_WIN` | [`TACTION.CPP:602`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TACTION.CPP#L602) | `taction.cpp` | Every player wins |
| `00554980` | `TActionClass::operator()`, `TACTION_LOSE` | [`TACTION.CPP:614`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TACTION.CPP#L614) | `taction.cpp` | Every player loses |
| `0055C41E` | `TeamClass::AI` +242 | [`TEAM.CPP:544`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TEAM.CPP#L544) | `team.cpp` | Keeps a new team that has no members yet |
| `0055C7AF` | `TeamClass::AI` +5D3 | [`TEAM.CPP:666`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TEAM.CPP#L666) | `team.cpp` | Teams recruit members |
| `0056787B` | `TechnoClass::Base_Is_Attacked` +10B | [`TECHNO.CPP:4652`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TECHNO.CPP#L4652) | `techno.cpp` | An armed building does not call for help |
| `00567BC6` | `TechnoClass::Base_Is_Attacked` +456 | [`TECHNO.CPP:4696`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TECHNO.CPP#L4696) | `techno.cpp` | Recruits only infantry on a recruitable mission |
| `00567E58` | `TechnoClass::Base_Is_Attacked` +6E8 | [`TECHNO.CPP:4781`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TECHNO.CPP#L4781) | `techno.cpp` | Recruits only units on a recruitable mission |
| `00568267` | `TechnoClass::Is_Allowed_To_Retaliate` +19F | [`TECHNO.CPP:4968`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/TECHNO.CPP#L4968) | `techno.cpp` | Treats `IsPlayerControl` houses as human |
| `0058109D` | `UnitClass::Read_INI` +C1 | [`UNIT.CPP:4707`](https://github.com/CnCNet/CnCNet_RedAlert/blob/247dc94c2832626d8d5662fdeb11f6b6fcfaa099/CODE/UNIT.CPP#L4707) | `unit.cpp` | Units start on the mission set in the map |

The hook that reads `IsCoopMode` is in `read_scenario_ini.asm`, at `0053D7BE`. That is
the read of `ToCarryOver` in `Read_Scenario_INI`, before `HouseClass::Read_INI`.

The label of the hook at `004D85A9` places it in `HouseClass::AI`, but the address is in
`MPlayer_Defeated`. That function is not called in co-op, so there is nothing to port.

Globals used by the hooks:

| Address | Name |
| --- | --- |
| `0067F2B4` | `Session` (`Session.Type` is the first member) |
| `006680C8` | `PlayerWins` |
| `006680CC` | `PlayerLoses` |
| `00669958` | `PlayerPtr` |

## Differences from the patch

- The patch checks `IsToWin` and `IsToLose` in every multiplayer game. Here that is
  limited to co-op.
- When a co-op game ends, the scores are tallied and the network connections are closed,
  as in other multiplayer games. The patch does neither.
- `Computer_Paranoid` does nothing in co-op, so a player who disconnects is taken over
  by the computer without turning on the others. `ai_fixes.asm` disables it by default
  for all games.
- Infantry and vessels of computer houses start on the mission set in the map, as units
  do. The patch only changes `UnitClass::Read_INI`, so there they start in their idle
  mode. The changes are in `InfantryClass::Read_INI` and `VesselClass::Read_INI`.
- The patch adds a message for each `[AutoAllyWaypoints]` alliance, but the game clears
  the message list after loading, so they are never seen. Here `Announce_Start_Allies`
  shows them afterwards, and only for the local player's own alliances.
- `[AutoAllyWaypoints]` alliances do not make computer players paranoid. In the patch
  they can, in network games.
- The patch reads `FixAIAlly` from `rules.ini`, then from the launcher's `spawn.ini`,
  which wins. Here the map can set it too, and it is on if either the rules, the map or
  `spawn.ini` turns it on.
- The patch also lets players ally computer players in co-op, including the enemy of the
  mission. Here co-op does not allow it.
- The patch turns `Computer_Paranoid` off in every skirmish. Here a skirmish still follows
  the `Paranoid` rule when a computer player is defeated.
- A human player who allies a computer player does not make computer players paranoid. In
  the patch that depends on `FixAIParanoid`, and without it the alliance breaks at once.
- If `[AutoAllyWaypoints]` puts every player on the same team, no alliances are made.
