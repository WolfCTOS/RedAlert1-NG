# Cursor and input in Red Alert

How `vanillara` reads the mouse and the keyboard, how to change that code, and how to control a running game from a test script. All of it is about the default SDL3 build on Windows.

## The short version

- **Do not control the game with `SetCursorPos`, `SendInput` or `mouse_event`.** They move the real mouse of the user, who is working on the same computer.
- **Do not post `WM_MOUSEMOVE` or `WM_LBUTTONDOWN` to the window.** SDL mixes them with the real mouse, so the click lands where the real cursor is, for example on the Options button, or is lost.
- **Posted `WM_KEYDOWN` and `WM_KEYUP` do work**, also when the window is minimized and has no focus.
- **For the mouse, add the [temporary test hook](#temporary-test-hook-for-the-mouse)** to your build. It works in a minimized game too. Never commit it.
- **Mouse positions are in game pixels, not window pixels.** A 640x400 game in a 1280x800 window has 2 window pixels for every game pixel, so halve what you measure in a screenshot.
- **Send one event at a time and wait about 0.15 seconds.** The game handles one input event each time it runs its input code, which is once or a few times per game frame.

## How input reaches the game

1. `WWKeyboardClassSDL3::Fill_Buffer_From_System` (`common/wwkeyboard_sdl3.cpp`) reads the SDL events. Keys and mouse buttons go into the buffer of `WWKeyboardClass`. A mouse button takes three places: the key, x and y. Mouse movement is not put in the buffer.
2. `Main_Loop` (`redalert/conquer.cpp`) calls `Map.Input`, which is `GScreenClass::Input`.
3. `GadgetClass::Input` (`common/gadget.cpp`) takes **one** event out of the buffer and offers it to the buttons on the screen, in order, until one accepts it. The battlefield is such a button: `DisplayClass::TacButton`.
4. `DisplayClass::TacticalClass::Action` (`redalert/display.cpp`) handles the battlefield. The radar has `RadarClass::RTacticalClass::Action`, and the sidebar has its own buttons.
5. `GScreenClass::Input` then calls `AI(key, x, y)`, which goes from `MouseClass` to `ScrollClass`, `HelpClass`, `TabClass`, `SidebarClass` and so on. `ScrollClass::AI` scrolls the map at the screen edge. Clicks on the battlefield are not handled here but in step 4.
6. A key that nothing used goes to `Keyboard_Process` (`redalert/conquer.cpp`), which handles the hotkeys.

Menus and dialogs have their own loop that calls `Input()` on their own list of buttons. `Keyboard_Process` does not run there, so hotkeys do nothing while a dialog is open.

### The two mouse positions

| Position | Read it with | Use it for |
| --- | --- | --- |
| Where the button was pressed or released | `Keyboard->MouseQX`, `Keyboard->MouseQY` | A press or release event |
| Where the mouse is now | `Get_Mouse_X()`, `Get_Mouse_Y()` | Hovering, dragging, scrolling |

Mixing them up gives clicks that land in the wrong place when the mouse moves fast. `Get_Mouse_X` and `Get_Mouse_Y` end up in `Get_Video_Mouse` (`common/video_sdl3.cpp`), the only place that knows about window scaling, raw input and minimized windows. Do not call SDL or Windows for the mouse position anywhere else.

`Get_Video_Mouse` does not always return the real position:

- Minimized window: always the middle of the screen.
- No focus: at least 1 pixel away from the edge, so that the map does not scroll.
- Raw input (on by default) with the mouse locked in the window or in fullscreen: a position the game keeps itself by adding up movement. Setting the Windows cursor does not change it.

### Coordinates

| Kind | Example | Convert |
| --- | --- | --- |
| Window pixel | A position in a screenshot | Divide by `Get_Video_Scale` to get a screen pixel |
| Screen pixel (game pixel) | `Get_Mouse_X()`, `MouseQX`, positions of buttons | `Map.Pixel_To_Coord(x, y)` gives a `COORDINATE`, or 0 outside the battlefield |
| View pixel | Inside the battlefield when it is zoomed | `Map.Screen_To_View`, `Map.View_To_Screen`, for a distance or after subtracting `Map.TacPixelX` and `TacPixelY` |
| `COORDINATE` | Position in the world, in leptons | `Coord_Cell(coord)` gives the `CELL`, `Map.Coord_To_Pixel` goes back |

### What a click does on the battlefield

- **Press** (`LEFTPRESS`) only remembers the position, in `Mouse_Left_Press`.
- **Held** (`LEFTHELD`) starts the selection box when the mouse is more than 4 screen pixels away from the press, in `Mouse_Left_Held`.
- **Release** (`LEFTRELEASE`) does the work: select, give an order, place a building or finish the box, in `Mouse_Left_Release`. A press without a release does nothing.
- **Right press** (`RIGHTPRESS`) cancels building placement, repair, sell or targeting mode. If none of them is on, it clears the selection.
- **No button** (`LEFTUP`) updates the cursor shape every frame, in `Mouse_Left_Up`.

`LEFTHELD` and `LEFTUP` are only set in a frame without another event. They come from `Keyboard->Down`, which changes when an event enters the buffer, not when the game handles it.

## Changing the code

### The cursor shape

The game draws its own cursor from `MOUSE.SHP`. `SDL_SetCursor` or `SetCursor` is never the way to change it.

- `Map.Set_Default_Mouse(MOUSE_..., wsmall)` sets the shape that stays.
- `Map.Override_Mouse_Shape(MOUSE_..., false)` changes it for the moment, and `Map.Revert_Mouse_Shape()` goes back to the default.
- Over the battlefield `Mouse_Left_Up` sets the shape again **every frame**, based on the `ActionType`. A shape set somewhere else is gone one frame later. To show another cursor, return another `ActionType` from `What_Action` or `TacticalClass::Action`, and choose its shape in `Mouse_Left_Up`. That function has one `switch` for cells under the shroud and one for visible cells.
- A new shape needs a `MouseType` in `redalert/defines.h` and a row at the same place in `MouseClass::MouseControl` (`redalert/mouse.cpp`): first frame, number of frames, speed, first small frame or -1, and the hotspot.
- `Hide_Mouse()` and `Show_Mouse()` count. Every hide needs exactly one show, on every path out of the function.

### Hotkeys

- Compare with the setting, as in `if (key != 0 && key == Options.KeyStop)`, and set `input = KN_NONE` when the key is used. Without `key != 0` a hotkey that is turned off (`KN_NONE`) would match.
- In an SDL3 build the `KN_` and `VK_` values of keys are SDL scan codes, not Windows virtual keys. `KN_A` is 4, not 0x41. Always use the names. The hotkeys in `redalert.ini` (`[SDLHotkeys]`) use the same numbers.
- The value also holds `WWKEY_SHIFT_BIT`, `WWKEY_CTRL_BIT` and `WWKEY_ALT_BIT`, and `WWKEY_RLS_BIT` when the key is released. `KN_A` is therefore not equal to Shift+A.
- Use `Keyboard->Down(KN_...)` to ask whether a key is held. `GetAsyncKeyState` also sees keys meant for other programs.
- `Keyboard->Check()` only looks at the next event, and `Keyboard->Get()` removes it and waits if there is none. After `Check` returns a mouse button, always use `Get`, because it also removes x and y.

### Multiplayer

Input happens on one computer only. Code that handles it may change the selection, the view, the cursor and the sidebar of this player. It must not change anything else in the game directly, or the computers go out of sync. Send an event, which every computer executes at the same time: `OutList.Add(EventClass(...))`. For the same reason, never use `Random_Pick` or `Percent_Chance` in input or drawing code. Use `Sim_Random_Pick` and `Sim_Percent_Chance`, which do not affect the game.

## Controlling a running game

Start the game with the switches from `AGENTS.md`, including `-MINIMIZED`, in a copy of the game folder and not in a folder that someone else is using. Add `-SPAWN` with a `spawn.ini` to go straight into a skirmish game. Use a small map with units at known places.

### Temporary test hook for the mouse

Add this to the build that you test, and remove it before you commit (`git diff common` must not show it). Nothing else in the game has to change, because all code gets the mouse from these two functions.

In `common/video_sdl3.cpp`, replace the start of `Get_Video_Mouse`:

```cpp
int TestMouseX = -1; // TEST
int TestMouseY = -1; // TEST
void Get_Video_Mouse(int& x, int& y)
{
    if (TestMouseX >= 0) { // TEST
        x = TestMouseX;
        y = TestMouseY;
        return;
    }
```

In `common/wwkeyboard_sdl3.cpp`, add `#include <windows.h>` after the SDL include, and replace the start of `Fill_Buffer_From_System`:

```cpp
// TEST: WM_APP + 1 from a test script. wParam: 0 move, 1/2 left down/up, 3/4 right down/up. lParam: game x, y.
extern int TestMouseX;
extern int TestMouseY;
static int TestQueue[256][3];
static unsigned TestHead = 0;
static unsigned TestTail = 0;
static bool SDLCALL Test_Mouse_Hook(void*, MSG* msg)
{
    if (msg->message == WM_APP + 1) {
        int* event = TestQueue[TestHead++ % 256];
        event[0] = (int)msg->wParam;
        event[1] = LOWORD(msg->lParam);
        event[2] = HIWORD(msg->lParam);
    }
    return true;
}

void WWKeyboardClassSDL3::Fill_Buffer_From_System(void)
{
    SDL_SetWindowsMessageHook(Test_Mouse_Hook, nullptr); // TEST
```

In the same function, add this after the `while` loop with `SDL_PollEvent`, before `if (Is_Gamepad_Active())`:

```cpp
    while (TestTail != TestHead && !Is_Buffer_Full()) { // TEST
        int* event = TestQueue[TestTail++ % 256];
        TestMouseX = event[1];
        TestMouseY = event[2];
        if (event[0] != 0) {
            Put_Mouse_Message(event[0] <= 2 ? VK_LBUTTON : VK_RBUTTON, event[1], event[2], event[0] % 2 == 0);
        }
    }
```

From the first test message on, the game ignores the position of the real mouse.

### Test script

Save this as `gamedrive.py` outside the repository. It needs only Python.

```python
import ctypes, subprocess, time
from ctypes import wintypes

user32 = ctypes.WinDLL("user32")
user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
EXTENDED = {0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2D, 0x2E}  # Page keys, End, Home, arrows, Insert, Delete


class Game:
    def __init__(self, exe, folder, *args):
        switches = ["-MINIMIZED", "-NOAUDIO", "-NOINTRO", "-LOCALHOST"]
        self.process = subprocess.Popen([exe, *switches, *args], cwd=folder)
        self.window = None
        for _ in range(100):
            time.sleep(0.3)
            self.window = self.find_window()
            if self.window:
                break

    def find_window(self):
        found = []

        @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
        def check(window, _):
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(window, ctypes.byref(pid))
            if pid.value == self.process.pid and user32.GetWindowTextLengthW(window):
                found.append(window)
            return True

        user32.EnumWindows(check, 0)
        return found[0] if found else None

    def key_event(self, vk, up=False):
        lparam = 1 | user32.MapVirtualKeyW(vk, 0) << 16 | (vk in EXTENDED) << 24 | (0xC0000000 if up else 0)
        user32.PostMessageW(self.window, 0x101 if up else 0x100, vk, lparam)
        time.sleep(0.1)

    def key(self, *vks):  # key(0x11, 0x31) is Ctrl+1
        for vk in vks:
            self.key_event(vk)
        for vk in reversed(vks):
            self.key_event(vk, up=True)

    def mouse(self, event, x, y):  # 0 move, 1/2 left down/up, 3/4 right down/up, in game pixels
        user32.PostMessageW(self.window, 0x8001, event, y << 16 | x)
        time.sleep(0.15)

    def click(self, x, y, right=False):
        self.mouse(0, x, y)
        self.mouse(3 if right else 1, x, y)
        self.mouse(4 if right else 2, x, y)

    def drag(self, x1, y1, x2, y2):
        self.mouse(0, x1, y1)
        self.mouse(1, x1, y1)
        self.mouse(0, (x1 + x2) // 2, (y1 + y2) // 2)
        self.mouse(0, x2, y2)
        self.mouse(2, x2, y2)

    def show(self):  # Without taking the focus. Needed for a picture, not for input.
        user32.ShowWindow(self.window, 4)
        time.sleep(1)

    def close(self):
        self.process.terminate()
```

An example, with positions in game pixels:

```python
from gamedrive import Game
import time

game = Game(r"E:\my-test\vanillara.exe", r"E:\my-test", "-SPAWN")
time.sleep(3)
game.mouse(0, 240, 200)            # first put the mouse in the middle, away from the edges
game.click(320, 183)               # select the unit there
game.click(260, 230)               # order it to move
game.key(0x11, 0x31)               # Ctrl+1: make it team 1
game.click(260, 120, right=True)   # clear the selection
game.key(0x31)                     # 1: select team 1
game.drag(20, 40, 440, 380)        # select everything in a box
game.close()
```

- `game.key` takes **Windows** virtual keys (A is 0x41), because it sends Windows messages. SDL turns them into the scan codes that the game uses.
- The arrows, Home, End, Insert, Delete and the Page keys need the extended key flag, as in the script. Without it they arrive as keys of the numeric keypad.
- A move to x = 0, y = 0, or the last column or row makes the map scroll, also without a button. After that the units are at other places.
- The view moves, units move, and the sidebar opens with the first building. Take a new screenshot before you click on a position from an old one.

### Checking the result

A minimized window has no picture. Call `game.show()`, which does not take the focus, and capture the window with `PrintWindow` and flag 3 (`PW_CLIENTONLY | PW_RENDERFULLCONTENT`). Call `SetProcessDPIAware` first, or the picture can have the wrong size. Minimize it again with `ShowWindow(window, 7)`. If you can't view pictures, write the state to stderr with a temporary `fprintf`, such as `CurrentObject.Count()` after a click.

### When nothing happens

| What you see | Likely cause |
| --- | --- |
| The click lands on something else, or Options opens | Normal mouse messages without the test hook, or window pixels instead of game pixels |
| The map scrolls away | The position is on or past the edge, usually because it is in window pixels |
| A click does nothing | No release, no wait between the events, or a dialog is open |
| No selection box | No move between press and release, or no more than 4 pixels |
| The cursor shape goes back at once | `Mouse_Left_Up` sets it every frame |
| A hotkey does nothing | A dialog is open, a modifier is held, another `if` used the key first, or the extended key flag is missing |
| Nothing works at all | The game stopped: check `ASSERT.TXT` and the exit code |
