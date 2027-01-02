#include "function.h"
#include "cfeconfig.h"

CFEPatchConfig::CFEPatchConfig()
    : EnableVersionAnnounce(true)
    , EnableOOMRepair(true)
    , EnableInstantCapture(true)
    , EnableInaccuracyBugfix(true)
    , OreIndexBugfix(true)
    , GemOverloadFix(true)
    , EnableLongGapFix(true)
    , EnableMIGAmmoFudge(true)
    , EnableBuildingCaptureAnnouncements(true)
    , EnableSmarterSonar(true)
    , EnableBurningTreeFix(true)
    , EnableDeathsDoorFix(true)
    , EnableTanyaGuard(1)
    , SafeSabotage(1)
    , OreGrowthScale(1)
    , OreCapacityOffset(0)
    , TurkeyFixMode(2)
{
}

CFEPatchConfig ActiveCFEPatchConfig;

/***********************************************************************************************
 * Populate_CFE_Patch_Config -- Reads the [CFE] settings from an INI database.                 *
 *                                                                                             *
 *    Entries that are not present keep their current value (the default), just like in CFE   *
 *    Patch Redux.                                                                             *
 *=============================================================================================*/
static void Populate_CFE_Patch_Config(INIClass const& ini)
{
    static char const* const SECTION = "CFE";

    CFEPatchConfig& cfg = ActiveCFEPatchConfig;

    cfg.EnableVersionAnnounce = ini.Get_Int(SECTION, "VERSION_ANNOUNCE", cfg.EnableVersionAnnounce) != 0;
    cfg.EnableOOMRepair = ini.Get_Int(SECTION, "OOM_REPAIR", cfg.EnableOOMRepair) != 0;
    cfg.EnableInstantCapture = ini.Get_Int(SECTION, "INSTANT_CAPTURE", cfg.EnableInstantCapture) != 0;
    cfg.EnableInaccuracyBugfix = ini.Get_Int(SECTION, "INACCURACY_BUGFIX", cfg.EnableInaccuracyBugfix) != 0;
    cfg.OreIndexBugfix = ini.Get_Int(SECTION, "ORE_INDEX_BUGFIX", cfg.OreIndexBugfix) != 0;
    cfg.GemOverloadFix = ini.Get_Int(SECTION, "GEM_OVERLOAD_FIX", cfg.GemOverloadFix) != 0;
    cfg.EnableLongGapFix = ini.Get_Int(SECTION, "LONG_BGAP_BUGFIX", cfg.EnableLongGapFix) != 0;
    cfg.EnableMIGAmmoFudge = ini.Get_Int(SECTION, "MIG_AMMO_FUDGE", cfg.EnableMIGAmmoFudge) != 0;
    cfg.EnableBuildingCaptureAnnouncements =
        ini.Get_Int(SECTION, "BUILDING_CAPTURE_ANNOUNCE", cfg.EnableBuildingCaptureAnnouncements) != 0;
    cfg.EnableSmarterSonar = ini.Get_Int(SECTION, "SMARTER_SONAR", cfg.EnableSmarterSonar) != 0;
    cfg.EnableBurningTreeFix = ini.Get_Int(SECTION, "BURNING_TREE_FIX", cfg.EnableBurningTreeFix) != 0;
    cfg.EnableDeathsDoorFix = ini.Get_Int(SECTION, "DEATHS_DOOR_FIX", cfg.EnableDeathsDoorFix) != 0;

    cfg.EnableTanyaGuard = ini.Get_Int(SECTION, "TANYA_GUARD", cfg.EnableTanyaGuard);
    cfg.SafeSabotage = ini.Get_Int(SECTION, "SAFE_SABOTAGE", cfg.SafeSabotage);
    cfg.OreGrowthScale = ini.Get_Int(SECTION, "ORE_GROWTH_SCALE", cfg.OreGrowthScale);
    cfg.OreCapacityOffset = ini.Get_Int(SECTION, "ORE_CAPACITY_OFFSET", cfg.OreCapacityOffset);
    cfg.TurkeyFixMode = ini.Get_Int(SECTION, "TURKEY_FIX_MODE", cfg.TurkeyFixMode);

    /*
    ** Clamp like CFE Patch Redux does.
    */
    if (cfg.SafeSabotage < 0)
        cfg.SafeSabotage = 0;
    if (cfg.SafeSabotage > 2)
        cfg.SafeSabotage = 2;

    /*
    ** Growth can't be negative.
    */
    if (cfg.OreGrowthScale < 0)
        cfg.OreGrowthScale = 0;
}

/***********************************************************************************************
 * Initialise_CFE_Patch_Config -- Loads the CFE settings from REDALERT.INI.                    *
 *                                                                                             *
 *    Called before the rules are read, because some settings (for example the silo        *
 *    capacity offset) are applied while the rules are parsed.                                 *
 *=============================================================================================*/
void Initialise_CFE_Patch_Config(void)
{
    CCFileClass file(CONFIG_FILE_NAME);
    if (!file.Is_Available()) {
        return;
    }

    INIClass ini;
    ini.Load(file);
    Populate_CFE_Patch_Config(ini);
}
