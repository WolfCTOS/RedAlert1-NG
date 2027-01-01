# Rollback netcode in VanillaRA

VanillaRA's network games normally use lockstep. Every machine waits until it has every player's
commands for a frame and for enough following frames to cover the network delay, so the slowest
link sets the input delay for everybody and a late packet stops the whole game.

Rollback netcode replaces that wait with prediction. Each frame is simulated immediately with an
empty turn for every remote player whose commands have not arrived yet. When the real turn arrives
and contains commands, the game restores a snapshot from before that frame and simulates forward
again with the correct commands. The model follows the rollback engine of ShieldBattery
(`docs/rollback.md` and `game/src/rollback/` in that project, which brought rollback to StarCraft:
Brood War) and the reimplementation notes in `icedstew/starcraft-broodwar`.

## Enabling it

A network game uses rollback when all players have this build and their `SPAWN.INI` contains:

```ini
[Settings]
Rollback=Yes
```

The setting belongs to the `[Settings]` section, beside `Host`, `Seed` and `GameSpeed`. Every player
must use the same value: a rollback client cannot talk to a lockstep client. Games started from
the old LAN menu, skirmishes and replays keep working exactly as before. The setting is stored in
replays, so a replay of a rollback match records the real commands at the frames they actually
ran on.

## How a live session works

- **Turns.** One frame is one turn per human player. The commands a player queues during a frame
  are that player's turn. Commands are no longer sent `MaxAhead` frames into the future: the turn
  for frame `f` carries the commands that execute on frame `f`.
- **Input delay.** Each player's own commands take effect `InputDelay` frames later (2 by default),
  while its turns are sent ahead by that many frames. This absorbs steady one-way latency without
  rollback. The delay is part of the latency budget: with a 2-frame input delay, a link up to about
  2 frames each way plays with little or no visible correction; anything later than that is rolled
  back up to the prediction limit.
- **Prediction limit.** A client may run at most 8 frames past the newest frame for which it has
  all players' turns. Past that it stalls in the network wait, still servicing the connection and
  sending its turns, until the missing turn arrives. It gives up after the same 17-second timeout
  the spawner uses for a missing player.
- **Snapshots.** At the start of every frame, after `Logic.AI()` and before the frame's events are
  executed, the engine takes a snapshot with the existing in-memory `Save_Snapshot` serialization
  and the same extra globals the replay bar saves (`Special`, game speed, timing, time quake and
  sonar state). A snapshot is dropped once every player's turns up to that frame are known, so a
  rollback always has a snapshot at or before the first mispredicted frame.
- **Rollback.** When a turn for a frame that has already run differs from the empty prediction, the
  engine restores the newest snapshot at or before that frame, executes the known turns, runs
  `Logic.AI()` for the intermediate frames, and updates the snapshots and frame CRCs it passes on
  the way. The corrected frame is drawn on the next map render.
- **One frame per player.** Events run in the existing `Execute_DoList` order: houses from
  `HOUSE_MULTI1` upward, each house's events in order. The serialization and CRC code are the same
  code the lockstep and replay paths use.
- **Viewer-local state.** The camera, sidebar state and local selection are kept around a restore,
  like the replay bar does; units that no longer exist in the corrected state are dropped from the
  restored selection.
- **Replays and game end.** Only confirmed frames are written to the replay and checked against the
  recorded CRC. Victory, defeat and restart are held until the frame that produced them is
  confirmed, so a predicted win that a rollback removes can never end the match. Score tallying and
  closing the connections happen at that point, not inside the predicted simulation.
- **Desync detection.** Every confirmed frame numbered as a multiple of 8 has its CRC sent with the
  next turn. A disagreement is logged, calls `Spawner.On_Out_Of_Sync()` once, and is otherwise
  left to the ordinary game outcome (the old lockstep sync check is not used in rollback games).

## Transport

The live path reuses the existing `Ipx` connection manager and its private, reliable, ordered
packets, so it works with direct connections and with CnCNet tunnels without changing the spawner
connection code.

Each rollback packet has a 32-byte header (magic `RBL1`, frame, chunk number, latest confirmed hash
frame and CRC, sender house slot, event count, last-chunk flag) followed by whole `EventClass`
records. A turn with more events than fit in one packet is split into ordered chunks that the
receiver joins before completing the turn. The handshake on frame 0 is still the normal lockstep
`FRAMESYNC` exchange; rollback packets that arrive before the other side leaves that wait are
deferred, and a reliable `FRAMESYNC` is queued before the first rollback turn so both sides always
see the handshake before any turn.

## Testing

Two tools are built into the Debug executable.

### Replay-driven oracle

This is the equivalent of StarCraft's rollback harness. It loads every recorded frame, plays the
local player's turns immediately, and delivers the other players' turns with a fixed delay plus
optional ordered jitter. Every confirmed frame's CRC is compared with the CRC recorded in the
replay; a nonzero mismatch is a failure.

```powershell
$env:REDALERT_ROLLBACK_TEST_REPLAY = 'E:\path\to\game.replay'
$env:REDALERT_ROLLBACK_TEST_DELAY = '4'   # frames, 0..8 (default 3)
$env:REDALERT_ROLLBACK_TEST_JITTER = '2'  # extra ordered frames, default 0
$env:REDALERT_ROLLBACK_TEST_LOG = 'E:\path\to\rollback-test.txt'
vanillara -MINIMIZED -NOAUDIO -NOINTRO -LOCALHOST
```

The process exits with code 0 on a pass and 1 on a failure, writes `ROLLBACK TEST PASS/FAIL` with
rollbacks, maximum depth, predicted steps and snapshot/restore timings to the log, and keeps a
`<log>.progress` file with the current frame. `REDALERT_ROLLBACK_TEST_FRAMES=<n>` stops after frame
`n`. Only replays from this replay format (version 5) can be loaded. Frames whose recorded events
only come from the local player may not exercise a rollback; a two-player replay does.

### Unattended two-client network test

`REDALERT_ROLLBACK_TEST_LIVE_FRAMES` ends the match after the given number of frames, and
`REDALERT_ROLLBACK_TEST_ANIM=<n>` makes each client queue a harmless `ANIM_MOVE_FLASH` event every
`n` frames so the turns are not empty. `REDALERT_ROLLBACK_TEST_LATENCY_MS` holds received rollback
packets back by that many milliseconds, to test real live rollbacks without a slow network.
`REDALERT_ROLLBACK_LIVE_PROGRESS=<file>` writes a per-tick progress line. These variables are test
tools only and have no effect on normal games. Start two copies with `-SPAWN` on one computer with
`Ip=127.0.0.1` and different `Port` values, wait for both to start, then load the resulting
`game-*.replay` file in the replay-driven test above.

### Environment knobs

- `REDALERT_ROLLBACK_INPUT_DELAY=<frames>`: override the live input delay (default 2, 0..8).
- `REDALERT_ROLLBACK_TEST_LATENCY_MS=<ms>`: simulated one-way receive latency for live tests.

## Known limits

- **Sides must agree.** All players must use the same build and set `Rollback=Yes`. A lockstep
  client in a rollback game is not detected gracefully.
- **Leaving players.** A player leaving during a rollback game is not supported. The lockstep
  `EXIT`/`REMOVE_PLAYER` handling drops connections inside the simulation, which cannot be undone
  by a rollback. The match times out if a player disappears without finishing the match normally.
- **Pausing and dialogs.** The engine steps one turn per simulated frame. Menus and dialogs that
  call `Main_Loop()` still keep turns flowing, but a long modal pause can exceed the prediction
  limit and stall the other players just like a hitch in a lockstep game.
- **Effects while re-simulating.** Sound effects and EVA speech are suppressed while a frame is
  re-simulated, so a correction cannot play a sound twice. A genuinely new sound from the corrected
  turn is not recovered. UI messages are reset on a restore and rebuilt by the re-simulation.
- **Snapshot cost.** `Save_Snapshot` serializes the whole map and object pools. In the unoptimized
  Debug build it costs roughly 15-20 ms per snapshot and 30-45 ms per restore on a full map. That
  fits inside a 30 FPS frame on the test maps but is the first place to optimize (for example a
  sparse snapshot ring like ShieldBattery's, at the cost of running a few more logic-only steps
  per rollback).
- **Other builds.** Only the x64 Debug `vanillara` target is built and tested here. The Tiberian
  Dawn executable and Remastered DLLs were not built. `redalert/rollback.cpp` is in the shared Red
  Alert source list and its live path is behind `NETWORKING`; the replay test entry points are
  compiled out of the Remastered build where the replay bar does not exist.