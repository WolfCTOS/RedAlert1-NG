# Agent instructions

These instructions apply to every AI agent working in this repository.

## Running the game

Start `vanillara` with `-MINIMIZED -NOAUDIO` on every launch, so that it does not take the focus or make noise while the user is working:

```sh
vanillara -MINIMIZED -NOAUDIO
```

- `-MINIMIZED` starts the game in a minimized window without taking the focus. The game keeps running while minimized. It needs an SDL3 build, which is the default.
- `-NOAUDIO` runs the game without sound and without opening an audio device.

Leave out a switch only when the task needs what it turns off:

- Leave out `-MINIMIZED` to take screenshots, to test the mouse, fullscreen or focus handling, or when the user wants to watch or play. A minimized window shows no picture, and the game treats the mouse as being in the middle of the screen.
- Leave out `-NOAUDIO` to test sound, or when the user wants to hear the game.

`vanillatd` does not have these switches.
