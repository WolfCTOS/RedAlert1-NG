#ifndef CFECONFIG_H
#define CFECONFIG_H

/*
** Settings for the features ported from CFE Patch Redux.
**
** The values are read from the [CFE] section of REDALERT.INI. The names and
** defaults match DEFAULT.CFEPATCHREDUX_RA.INI, so a CFE configuration can be
** copied into the [CFE] section as is.
*/
struct CFEPatchConfig
{
    bool EnableVersionAnnounce;
    bool EnableOOMRepair;
    bool EnableInstantCapture;
    bool EnableInaccuracyBugfix;
    bool OreIndexBugfix;
    bool GemOverloadFix;
    bool EnableLongGapFix;
    bool EnableMIGAmmoFudge;
    bool EnableBuildingCaptureAnnouncements;
    bool EnableSmarterSonar;
    bool EnableBurningTreeFix;
    bool EnableDeathsDoorFix;

    int EnableTanyaGuard; // 0 = off, 1 = multiplayer only, 2 = single player and multiplayer
    int SafeSabotage;     // 0 = off, 1 = single player only, 2 = single player and multiplayer
    int OreGrowthScale;
    int OreCapacityOffset;
    int TurkeyFixMode; // 0 = off, 1 = 10% faster, 2 = 110% of extra factories

    CFEPatchConfig();
};

extern CFEPatchConfig ActiveCFEPatchConfig;

void Initialise_CFE_Patch_Config(void);

#endif
