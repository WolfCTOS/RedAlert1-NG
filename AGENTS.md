# Agent instructions

These instructions apply to every AI agent working in this repository.

## Running the game

Start `vanillara` with `-MINIMIZED -NOAUDIO -NOINTRO` on every launch, so that it does not take the focus or make noise while the user is working, and reaches the main menu without waiting for a movie:

```sh
vanillara -MINIMIZED -NOAUDIO -NOINTRO
```

- `-MINIMIZED` starts the game in a minimized window without taking the focus. The game keeps running while minimized. It needs an SDL3 build, which is the default.
- `-NOAUDIO` runs the game without sound and without opening an audio device.
- `-NOINTRO` skips the startup movie, and the automatic start of the first mission on a first run. Mission movies still play; the Escape key skips them.

Leave out a switch only when the task needs what it turns off:

- Leave out `-MINIMIZED` to take screenshots, to test the mouse, fullscreen or focus handling, or when the user wants to watch or play. A minimized window shows no picture, and the game treats the mouse as being in the middle of the screen.
- Leave out `-NOAUDIO` to test sound, or when the user wants to hear the game.
- Leave out `-NOINTRO` to test the startup movie or the first run.

`vanillatd` does not have these switches.

## Red Alert co-op mode and CnCNet patches

[docs/coop-mode.md](docs/coop-mode.md) describes Red Alert's co-op mode. It maps every
hook of CnCNet's `coop.asm` patch from its `ra95.dat` address to the original function
and the matching source file. Read it before you change co-op code or port another
patch from CnCNet/ra-patches.
