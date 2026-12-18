// ---------------------------------------------------------------- FUN modes back in the create-room window
// Hidden (mode 10, CSOGameRulesHidden), Fight Yard (31, CSOGameRulesIceWorld) and Sudden Death (34,
// CSOGameRulesSuddenDeath) still have their rules in mp.dll (rules factory 0x11412000) and their maps in the game
// (hd_harlem, fy_iceworld, fun_suddendeath), but had no row in GameModeList.csv: CSNZ_Server's has one now, in the FUN
// list. GameUI's mode -> MapList column table (0x109753c8, see modes/bazooka.inl) gives these modes column 62,
// map_FunMode, which every fun map has, so each mode would list every fun map (the server refuses the wrong ones:
// CRoomSettings::IsMapValid wants Fun_Subtype == the mode). Each gets a column of its own that nothing else reads, set
// only on its map in MapList.csv: 95 (map_zombietouchdown) and 96 (season touchdown), Touchdown's (modes 46/47, no row,
// no maps left), and 53 (ExtraInfo, empty everywhere). Zombie Touchdown (46, back 2026-12-18 on ordinary maps: see
// modes/zombie_touchdown.inl) lists column 70 (map_ZombieShelter, which no mode uses; the game gave it 95).
static void FunModeMapColumns(HMODULE ui)
{
    static const struct
    {
        int mode, column;
        const char* name;
    } modes[] = { { 10, 95, "Hidden (hd_harlem)" },
                  { 31, 96, "Fight Yard" },
                  { 34, 53, "Sudden Death (fun_suddendeath)" },
                  { 46, 70, "Zombie Touchdown" } };
    for (auto& m : modes)
    {
        int* entry = (int*)(GAMEUI_MODE_MAP_COLUMNS - 0x10000000 + (DWORD)ui) + m.mode;
        if (!Readable(entry, 4) || (*entry != 62 && *entry != m.column && !(m.mode == 46 && *entry == 95)))
        {
            Log("FUN modes: GameUI's map column table isn't the expected one: mode %d's map list left as it is", m.mode);
            continue;
        }
        DWORD old;
        if (*entry != m.column && VirtualProtect(entry, 4, PAGE_READWRITE, &old))
        {
            *entry = m.column;
            VirtualProtect(entry, 4, old, &old);
        }
        Log("FUN modes: the create-room map list of mode %d reads MapList column %d: %s", m.mode, m.column, m.name);
    }
}
