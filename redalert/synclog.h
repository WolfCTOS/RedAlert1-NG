#ifndef SYNCLOG_H
#define SYNCLOG_H

class EventClass;
class FileClass;

/*
** Remembers what happened recently in the game, for the log that is written when a network game goes out of sync. The
** logs of the players can be compared to find the first difference.
*/
void Reset_Sync_Log(void);
void Log_Sync_Event(EventClass const& event);
void Log_Sync_Random(void const* caller, unsigned int seed);
void Log_Sync_Departure(HousesType house, bool is_connection_lost);
void Write_Sync_Log(FileClass& file);

/*
** Writes all events that wait to be executed to DOLIST.TXT.
*/
void Write_Event_Queue(void);

#endif
