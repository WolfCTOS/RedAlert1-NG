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

#ifndef HOTKEYS_H
#define HOTKEYS_H

#include "wwkeyboard.h"

/*
** Runs the hotkey command of a key event, if there is one. key is the key event before the
** existing game commands handled it, because the repeat filter has to see all of them.
*/
void Hotkey_Process(KeyNumType& input, KeyNumType key);

/*
** Shows a message on the screen about a hotkey command, for a few seconds.
*/
void Hotkey_Message(char const* text);

#endif