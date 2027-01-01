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

#ifndef PLANVIEW_H
#define PLANVIEW_H

#ifndef REMASTER_BUILD

#include "defines.h"

class ObjectClass;

/*
** The waypoint routes as this player sees them: flags, lines and the selected node. Nothing in
** here changes a route, except by sending events.
*/
void Plan_View_Clear(void);
void Plan_View_Draw(void);
void Plan_View_Flag_AI(void);
void Plan_View_Deselect(void);
bool Plan_View_Handle_Click(CELL cell, ObjectClass* object);
bool Plan_View_Delete_Key(void);

#endif

#endif
