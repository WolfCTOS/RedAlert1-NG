// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

#include "function.h"
#include "hotkeylookup.h"
#include "hotkeys.h"
#include "options.h"
#include "spawner.h"
#include <chrono>

#ifndef REMASTER_BUILD

static unsigned Milliseconds()
{
    static std::chrono::steady_clock::time_point const start = std::chrono::steady_clock::now();
    std::chrono::steady_clock::duration const elapsed = std::chrono::steady_clock::now() - start;
    return (unsigned)std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
}

/*
** Spectators and replay viewers may only use the hotkeys that are allowed for them.
*/
static bool Is_Viewer()
{
    return Session.Play || Spawner.Is_Spectator(PlayerPtr->Class->House);
}

void Hotkey_Message(char const* text)
{
    Session.Messages.Add_Message(NULL,
                                 0,
                                 text,
                                 PlayerPtr->RemapColor,
                                 TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW,
                                 3 * TICKS_PER_SECOND);
    Map.Flag_To_Redraw(false);
}

static void Hotkey_Cursor_Position()
{
    int const x = Get_Mouse_X();
    int const y = Get_Mouse_Y();
    if (!Map.Is_Over_Tactical(x, y)) {
        return;
    }
    CELL const cell = Map.Click_Cell_Calc(x, y);
    char text[64];
    snprintf(text, sizeof(text), "Cell %d, %d (%d)", Cell_X(cell), Cell_Y(cell), (int)cell);
    Hotkey_Message(text);
}

void Hotkey_Process(KeyNumType& input, KeyNumType key)
{
    static HotkeyRepeatClass repeat;

    /*
    ** The filter sees every key event, also the ones that an existing command already handled.
    */
    bool const is_repeat = repeat.Is_Repeat(key, Milliseconds());
    if (input == KN_NONE) {
        return;
    }

    bool is_shift = false;
    HotkeyType const hotkey = Find_Hotkey(input, OptionsClass::HotkeyKeys, is_shift);
    if (hotkey == HOTKEY_NONE) {
        return;
    }
    if (is_repeat) {
        input = KN_NONE;
        return;
    }
    if (Is_Viewer() && !HotkeyTable[hotkey].IsViewerAllowed) {
        input = KN_NONE;
        return;
    }

    switch (hotkey) {
    case HOTKEY_CURSOR_POSITION:
        Hotkey_Cursor_Position();
        break;

    default:
        break;
    }
    input = KN_NONE;
}

#endif