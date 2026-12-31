# RedAlert1-NG LAN lobby design

December 31, 2026

The new lobby gives each of the 16 players a row with country, color, start position and team, and adds 12 game options to the 5 there are now. Most of the game rules exist already, because the spawner uses them for CnCNet games. The work is the screen, the network messages and passing the settings to the spawner code.

## What players can do

The host decides everything about the match, and each guest controls only their own row. The new screen replaces the host’s setup dialog, and guests see the same screen after they join. The list of games before that stays as it is.

- **Host:** sets every slot to Open, Closed, Easy AI, Normal AI or Hard AI. The host also picks the map and options, and sets country, color, start and team for the AI rows.
- **Guest:** picks their own country, color, start and team, and ticks Ready. Everything else is visible but can’t be clicked.
- **Kicking:** setting a player’s slot to Open or Closed removes that player. This replaces the Reject button.
- **Colors:** each color can be used once. Picking a color that an AI has swaps the two. A color that another player has is refused.
- **Start positions:** `?` means random. A position can be used once, and only if the map has it.
- **Teams:** `-` means no team. Players and AIs with the same letter A to D are allied from the start.
- **Ready:** any change to the map or options clears everybody’s Ready tick. Start Game works when at least two players are in the game and every guest is ready.

## Options

Five options are on the LAN screen today, ten more have a spawner setting that does the same, and two need a decision. No option needs new game rules.

| Option | On the LAN screen today | Setting in the code |
| --- | --- | --- |
| Bases | Yes | `Bases` |
| Ore Regenerates | Yes | `OreRegenerates` |
| Crates | Yes | `Crates` |
| Capture The Flag | Yes | `CaptureTheFlag` |
| Shroud Regrows | Yes | `ShroudRegrows` |
| Slow Unit Build | No | `SlowUnitBuild` |
| Aftermath Game | Automatic: on if everybody has Aftermath | `Aftermath` |
| Aftermath Fast Build | No | `AftermathFastBuildSpeed` |
| MCV Undeploy | No | `MCVUndeploy` |
| Allow AI Alliances | No | `FixAIAlly` |
| Ally Shroud Reveal | No | `AllyReveal` |
| Build Off Ally | No | `BuildOffAlly` |
| Enable Parabombs | No | `ParabombsInMultiplayer` |
| Short Game | No | `ShortGame` |
| Forced Alliances | No | `ForcedAlliances` |
| Fix Known Bugs | No | None with this name, see Decisions |
| Random Starting Loc. | No | None, see Decisions |

Unit count, tech level and credits exist today and become dropdowns. Three things in the rows are also supported by the spawner: a start position, a difficulty and allies per house.

Aftermath Game can only be ticked when everybody in the lobby has Aftermath. If somebody without it joins, it turns off.

## Starting the match

Every computer turns the final lobby into the same kind of settings text that CnCNet puts in `SPAWN.INI`, and gives it to the spawner code. Nothing is written to disk. Replays already store that text, so the new options are recorded without changing the replay format.

1. The host sends the start message, which names the exact version of the lobby everybody has to use.
2. Each computer builds the settings text from its copy of that lobby.
3. The spawner reads the options and the settings per house. The players and their network addresses stay the ones from the lobby.
4. The game starts through the normal LAN code, including the map download for players who don’t have the map.

**House order.** Players get their houses in order of color, as now. AIs follow in row order. Settings per house, such as `SpawnLocations` and the alliances, have to follow that order and not the order of the rows.

**The spawner needs a split.** `Spawner.IsActive` now means two things: “use these settings” and “CnCNet started this game”. A LAN game needs only the first, so the second is its own flag, `IsClientGame`. The settings text of a lobby has the line `Lobby=Yes`, so that a replay knows the difference too. These stay on for CnCNet games only:

- Shorter connection timeouts and the CnCNet connection error text (`queue.cpp`)
- `SPAWN.XDP` and `SPAWNAM.XDP` in place of the normal rules files (`spawner.cpp`)
- Skipping the LAN changes to the Aftermath rules and the map check (`scenario.cpp`)
- Blowing up the base of a player who leaves; in LAN games the computer takes over (`house.cpp`, `netdlg.cpp`)
- The speed setting that only the host can change, and `STATS.DMP`

Returning to the menu after a match already works: the game switches the spawner off there when no client started it. Saved skirmish games use this today.

**Shared check.** `Read_Players` empties the player list and changes the game type to an internet game, so the lobby can’t call it. The part that checks the settings is its own function, `Check_Players`, and `Start_Lobby` uses it too.

**Differences from the old LAN start.** A map’s own `CompEasyBonus` no longer changes the difficulty of the AIs, because the lobby sets it. The spawner’s fix for units placed in the top left corner now also works in LAN games.

## Network messages

The host keeps the only real copy of the lobby and sends the whole of it after every change. Guests never change their own copy; they ask the host. A lost or late message therefore can’t leave two players with different settings.

| Message | From | Contents | Size |
| --- | --- | --- | --- |
| `NET_LOBBY_STATE` (new) | Host to each guest | Version number, map, options and all 16 rows | About 410 bytes |
| `NET_LOBBY_REQUEST` (new) | Guest to host | Wanted country, color, start, team and Ready | 13 bytes |
| `NET_GO` (changed) | Host to each guest | Also the lobby version number to play with | As now |

- **Size:** 410 bytes fits in one packet, under the game’s 546-byte limit. The buffers for these messages have to grow, because they are sized for the largest message there is now.
- **How often:** the host sends at most 5 updates per second, with the newest state. It repeats the state twice per second to a guest who hasn’t confirmed it yet. Dragging a scroll bar or clicking quickly doesn’t flood 15 guests.
- **Checking:** the host checks every value in a request before using it. Guests check every value in the state too, so a damaged packet can’t crash the game.
- **Starting:** the host starts only after every guest has confirmed the latest version number. Otherwise it waits, and after 10 seconds it names the player it is waiting for.
- **Old versions:** `GAME_VERSION` goes up by one, to `0x30004`. The existing join check then refuses older versions with a clear message, instead of letting them join and go out of sync.
- **CnCNet:** games started by the CnCNet client don’t use these messages, so they aren’t affected.

## Screen

The layout follows the approved 640×400 render and uses only graphics that are in the game. The new code goes in its own files instead of making `netdlg.cpp` longer. `lobby.cpp` has the rules of the lobby and `netlobby.cpp` its network messages; both exist already.

- **Player list:** one new control draws the 10 visible rows, 16 pixels each, and handles the clicks. It replaces about 50 separate dropdown controls. The scroll bar and mouse wheel move it.
- **Dropdowns:** one shared popup list opens over the screen for whichever field was clicked. It opens upward when there is no room below, and scrolls for long lists such as the start positions.
- **Options:** three columns of check boxes and one of dropdowns, with 8 free lines for later options. Check boxes use the LAN screen’s own check mark.
- **Chat:** 5 lines with the message bar under it at the same width, using the existing message code.
- **Choose Map:** opens a window with the list of maps, and a preview of the selected one.
- **Keyboard:** Tab isn’t used today for moving between controls, so the first version is for the mouse, plus Enter to send and Escape to cancel.

**Map preview.** The game reads the map file and draws each preview pixel from the average color of the terrain under it, with ore and start positions on top. It is made once when a map is selected. The menu has only 256 colors, and a test with that palette still looked good, only slightly greyer.

A guest who doesn’t have the map sees “No preview”. They get the map when the match starts, as now.

## Build order and tests

The work goes in the branch `lan-lobby`, in five steps. Steps 1 to 3 are done, and the old LAN screen uses them. Each step is tested before the next one starts, and the current LAN screen keeps working until step 4.

1. **Split the spawner flag.** CnCNet games must behave exactly as before. Test: spawned games of 4 players with 4 AIs, a spectator game, a replay and a saved skirmish.
2. **Settings from the lobby.** Build the settings text from a lobby in memory and start a game with it. Test: all options on and all off, teams, start positions, and the house order with mixed colors.
3. **Network messages.** Test: 16 copies on one computer joining, leaving and changing rows quickly, with lost and damaged packets, and an older version trying to join.
4. **The screen,** for host and guest. Test: screenshots with 2, 10, 11 and 16 rows compared with the render, and every control clicked.
5. **Map preview** and the map window. Test: every map that comes with the game, plus a damaged map file.

At the end, 16 copies start a match from the lobby and play at least 5,000 frames in sync, and the replay of that match plays to its end. A test with several computers on a real LAN needs you.

Only the x64 Debug version is built, as `AGENTS.md` asks. The Remastered DLL doesn’t use the LAN screens.

## Decisions

Each has a proposal that will be used unless you choose otherwise.

- [ ] **What does Fix Known Bugs turn on?** Proposal: `FixRangeExploit` and `SuperTeslaFix`, the two bug fixes that the spawner can switch.
- [ ] **What does Random Starting Loc. do?** Proposal: when ticked, everybody starts at a random position and the start column is locked. If it only affected players on `?`, it would do nothing, because `?` is already random.
- [ ] **What happens when a player leaves during a match?** Proposal: the computer takes over, as in LAN games now. CnCNet games blow up the base.
- [ ] **Does skirmish get this screen too?** Proposal: yes, but as a separate branch afterwards. The same screen and settings would work without the network part.
