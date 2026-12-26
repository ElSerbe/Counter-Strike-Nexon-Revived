// ---------------------------------------------------------------- custom guns in somebody else's match
// The guns are played by the PC that runs the match. A guest's got their models from it, and the rest was the carrier's: the Death Cue
// was an "M249" that sounded like one, the Cluster Bomb an "HE Grenade" (#331, 2026-12-25). This PC has the same definitions, and
// mod_pictures.inl knows what each one holds by the model in their hands: so here, each picture of the match, the names on the
// HUD, the shots' sounds and the carrier's shots that aren't shown (custom_guns_client.inl) are worked out from it.
// Melee weapons keep the carrier's name for now. The guns' own shots, marks and gauges come from the host as they did.
static int g_ggDef[65]; // by player: its place in g_cgDefs, -1 none
static DWORD g_ggAt[65];
static bool g_ggRead = false; // the definitions were read for a guest

static bool CgGuest()
{
    return g_mpClient && MiAny() && !MpHosted();
}

static int CgHeldBy(int ent)
{
    if (!CgGuest())
        return g_cgPlayers[ent].def;
    if (!g_ggRead)
        return -1;
    if (g_ggAt[ent] && (int)(GetTickCount() - g_ggAt[ent]) < 300)
        return g_ggDef[ent];
    g_ggAt[ent] = GetTickCount() | 1;
    const MiItem* m = MpInHands(ent);
    return g_ggDef[ent] = m && m->kind == "gun" ? CgFind(m->id) : -1;
}

// each picture (HookedVcCalcView: only in a match)
static void CgGuestFrame()
{
    if (!CgGuest())
    {
        g_ggRead = false; // (hosting reads them again by itself)
        return;
    }
    if (!g_ggRead)
    {
        g_ggRead = true;
        // Only when nothing has read them yet. A pause of more than two seconds (something loading) looks like this for one picture
        // in one's own match too, and between two matches; read again, no gun was ready for the map any more: the mods' guns and
        // Nexon's last ones were the ordinary weapons they're made on until the next map.
        if (g_cgDefs.empty())
            CgReadMods();
        for (auto& g : g_cgDefs)
            for (auto* list : CgSounds(g))
                list->erase(std::remove_if(list->begin(), list->end(), [](const std::string& s) { return !GameFileExists(("sound/" + s).c_str()); }), list->end());
        memset(g_ggAt, 0, sizeof(g_ggAt));
        CgHookSound();
        static int told = 0;
        if (told++ < 20)
            Log("custom guns: in somebody else's match: %d guns known here", (int)g_cgDefs.size());
    }
    g_cgHudNames.clear();
    for (auto& c : g_mpCarried)
    {
        const MiItem* m = MiFind(c.second);
        wchar_t name[64] = {};
        if (m && m->kind == "gun" && MultiByteToWideChar(CP_UTF8, 0, Utf8Cut(m->title, 60).c_str(), -1, name, 63))
            g_cgHudNames[c.first] = name;
    }
    g_cgHold = 0;
    unsigned char*(__cdecl * local)() = *(unsigned char*(__cdecl**)())(MP_LOCAL + g_mpClient);
    unsigned char* me = local ? local() : nullptr;
    int player = me && Readable(me, 4) ? *(int*)me : 0;
    int d = player > 0 && player < 65 ? CgHeldBy(player) : -1;
    if (d < 0 || d >= (int)g_cgDefs.size())
        return;
    const CgDef& g = g_cgDefs[d];
    unsigned char* held = *(unsigned char**)(MP_AMMO_HUD + g_mpClient + 0x1c); // the weapon the HUD shows
    int id = held && Readable(held + CL_WEAPON_ID, 4) ? *(int*)(held + CL_WEAPON_ID) : 0;
    if (CgIsThrown(g) || (!g.shot[0] && !g.shot[1]) || id <= 0 || !g_mpCarried.count(id) || !CgHookPrediction())
        return;
    g_cgHoldId = id;
    g_cgHoldAt = GetTickCount();
    g_cgHold = CgHoldOf(g);
}

static void SafeCgGuestFrame()
{
    static int faults = 0;
    if (faults > 3)
        return;
    __try
    {
        CgGuestFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_cgHold = 0;
        faults++;
        Log("custom guns: exception 0x%08lX in somebody else's match (ignored)", GetExceptionCode());
    }
}
