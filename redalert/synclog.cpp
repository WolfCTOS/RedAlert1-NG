#include "function.h"
#include "spawner.h"
#include "synclog.h"
#ifndef REMASTER_BUILD
#include "planning.h"
#endif
#include <stdarg.h>
#ifdef _MSC_VER
#include <intrin.h>
#define CALLER_ADDRESS() _ReturnAddress()
#else
#define CALLER_ADDRESS() __builtin_return_address(0)
#endif

#ifdef _WIN32
extern "C" char __ImageBase;
#endif

struct SyncEventType
{
    int Frame; // When the event was executed.
    EventClass Event;
};

struct SyncRandomType
{
    int Frame;
    unsigned int Caller; // Offset of the code that asked for the number.
    unsigned int Seed;   // The seed after it.
};

static SyncEventType SyncEvents[256];
static unsigned int SyncEventCount;
static SyncRandomType SyncRandoms[1024];
static unsigned int SyncRandomCount;
static int DisconnectFrames[HOUSE_COUNT];
static int AbortFrames[HOUSE_COUNT];

/*
** The game is loaded at another address each time, so only the offset can be compared.
*/
static unsigned int Code_Offset(void const* address)
{
#ifdef _WIN32
    return (unsigned int)((char const*)address - &__ImageBase);
#else
    return (unsigned int)((intptr_t)address - (intptr_t)&Reset_Sync_Log);
#endif
}

void Reset_Sync_Log(void)
{
    SyncEventCount = 0;
    SyncRandomCount = 0;
    memset(DisconnectFrames, 0, sizeof(DisconnectFrames));
    memset(AbortFrames, 0, sizeof(AbortFrames));
}

void Log_Sync_Event(EventClass const& event)
{
    /*
    ** These come all the time and don't change the game itself.
    */
    if (event.Type == EventClass::FRAMEINFO || event.Type == EventClass::TIMING
        || event.Type == EventClass::PROCESS_TIME) {
        return;
    }

    SyncEventType& entry = SyncEvents[SyncEventCount++ % ARRAY_SIZE(SyncEvents)];
    entry.Frame = Frame;
    entry.Event = event;
}

void Log_Sync_Random(void const* caller, unsigned int seed)
{
    SyncRandomType& entry = SyncRandoms[SyncRandomCount++ % ARRAY_SIZE(SyncRandoms)];
    entry.Frame = Frame;
    entry.Caller = Code_Offset(caller);
    entry.Seed = seed;
}

void Log_Sync_Departure(HousesType house, bool is_connection_lost)
{
    (is_connection_lost ? DisconnectFrames : AbortFrames)[house] = Frame;
}

static void Print(FileClass& file, char const* format, ...)
{
    char buffer[512];
    va_list args;

    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    file.Write(buffer, (int)strlen(buffer));
}

static void Print_Option(FileClass& file, char const* name, bool value)
{
    Print(file, "%s=%s\n", name, value ? "Yes" : "No");
}

static void Print_Event(FileClass& file, EventClass const& event)
{
    char const* name = event.Type < EventClass::LAST_EVENT ? EventClass::EventNames[event.Type] : "UNKNOWN";
    int length = event.Type < EventClass::LAST_EVENT ? EventClass::EventLength[event.Type] : 0;
    unsigned char const* data = (unsigned char const*)&event + offsetof(EventClass, Data);

    Print(file, "ID:%d EvFrame:%d (%s) ", (int)event.ID, (int)event.Frame, name);
    for (int i = 0; i < length; i++) {
        Print(file, "%02X", data[i]);
    }
    Print(file, "\n");
}

void Write_Sync_Log(FileClass& file)
{
    Print(file, "\n>>>> GAME <<<<\n");
    Print(file, "MapName=%s\n", Scen.Description);
    Print(file, "MapFile=%s\n", Scen.ScenarioName);
    Print(file, "MapHash=%s\n", Spawner.Map_Hash());
    Print(file, "UnitCount=%d\n", Session.Options.UnitCount);
    Print(file, "AIPlayers=%d\n", Session.Options.AIPlayers);
    Print(file, "Credits=%d\n", Session.Options.Credits);
    Print(file, "TechLevel=%d\n", (int)BuildLevel);
    Print_Option(file, "Bases", Session.Options.Bases != 0);
    Print_Option(file, "OreRegenerates", Session.Options.Tiberium != 0);
    Print_Option(file, "Crates", Session.Options.Goodies != 0);
    Print_Option(file, "CaptureTheFlag", Special.IsCaptureTheFlag);
    Print_Option(file, "ShroudRegrows", Special.IsShadowGrow);
    Print_Option(file, "ShortGame", Special.IsEarlyWin);
    Print_Option(file, "MCVUndeploy", Special.IsMCVDeploy);
    Print_Option(file, "Aftermath", NewUnitsEnabled);
    Print_Option(file, "AftermathFastBuildSpeed", Spawner.IsAftermathFastBuild);
    Print_Option(file, "AllyReveal", Spawner.IsAllyReveal);
    Print_Option(file, "BuildOffAlly", Spawner.IsBuildOffAlly);
    Print_Option(file, "FixAIAlly", Spawner.IsFixAIAlly);
    Print_Option(file, "FixRangeExploit", Spawner.IsFixRangeExploit);
    Print_Option(file, "ForcedAlliances", Spawner.IsForcedAlliances);
    Print_Option(file, "ParabombsInMultiplayer", Spawner.IsParabombsInMultiplayer);
    Print_Option(file, "QuickMatch", Spawner.IsQuickMatch);
    Print_Option(file, "SuperTeslaFix", Spawner.IsSuperTeslaFix);

    Print(file, "\n>>>> PLAYERS THAT LEFT <<<<\n");
    for (int i = 0; i < HOUSE_COUNT; i++) {
        if (DisconnectFrames[i] != 0) {
            Print(file, "ID:%d DisconnectFrame:%d\n", i, DisconnectFrames[i]);
        }
        if (AbortFrames[i] != 0) {
            Print(file, "ID:%d AbortFrame:%d\n", i, AbortFrames[i]);
        }
    }

    /*
    ** The oldest entries come first.
    */
    Print(file, "\n>>>> EVENTS <<<<\n");
    unsigned int const event_size = ARRAY_SIZE(SyncEvents);
    for (unsigned int i = SyncEventCount > event_size ? SyncEventCount - event_size : 0; i < SyncEventCount; i++) {
        Print(file, "Frame:%d ", SyncEvents[i % event_size].Frame);
        Print_Event(file, SyncEvents[i % event_size].Event);
    }

#ifndef REMASTER_BUILD
    Print(file, "\n>>>> PLAN ROUTES <<<<\n");
    std::vector<PlanRoute> const& planRoutes = Plan_Routes();
    for (size_t index = 0; index < planRoutes.size(); index++) {
        PlanRoute const& route = planRoutes[index];
        Print(file,
              "Unit:%08X House:%d Orders:%d Committed:%d LoopStart:%d Running:%d\n",
              (unsigned int)route.Unit,
              route.House,
              route.OrderCount,
              route.Committed,
              route.LoopStart,
              route.IsRunning ? 1 : 0);
        for (int order = 0; order < route.OrderCount; order++) {
            Print(file,
                  "  Mission:%d Target:%08X Destination:%08X\n",
                  route.Orders[order].Mission,
                  (unsigned int)route.Orders[order].Target,
                  (unsigned int)route.Orders[order].Destination);
        }
    }
#endif

    Print(file, "\n>>>> RANDOM NUMBERS <<<<\n");
    unsigned int const random_size = ARRAY_SIZE(SyncRandoms);
    for (unsigned int i = SyncRandomCount > random_size ? SyncRandomCount - random_size : 0; i < SyncRandomCount; i++) {
        SyncRandomType const& entry = SyncRandoms[i % random_size];
        Print(file, "Frame:%d Caller:%x Seed:%08x\n", entry.Frame, entry.Caller, entry.Seed);
    }
}

void Write_Event_Queue(void)
{
    CDFileClass file;
    file.Open("DOLIST.TXT", WRITE);
    if (!file.Is_Available()) {
        return;
    }

    Print(file, "Frame:%d Events:%d\n", Frame, DoList.Count);
    for (HousesType house = HOUSE_MULTI1; house < HOUSE_COUNT; house++) {
        HouseClass const* hptr = HouseClass::As_Pointer(house);
        if (hptr != NULL) {
            Print(file, "ID:%d %s\n", hptr->ID, hptr->IniName);
        }
    }
    for (int i = 0; i < DoList.Count; i++) {
        Print(file, "%s ", DoList[i].IsExecuted ? "Done" : "Waiting");
        Print_Event(file, DoList[i]);
    }
}

int ScenarioRandomClass::operator()(void)
{
    int value = RandomClass::operator()();
    Log_Sync_Random(CALLER_ADDRESS(), Seed);
    return value;
}

int ScenarioRandomClass::operator()(int minval, int maxval)
{
    int value = RandomClass::operator()(minval, maxval);
    Log_Sync_Random(CALLER_ADDRESS(), Seed);
    return value;
}
