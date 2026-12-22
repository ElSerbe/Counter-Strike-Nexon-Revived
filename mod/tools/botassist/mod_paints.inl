// ---------------------------------------------------------------- the mods' weapon paints
// The game has its own paints: items of the inventory put on a weapon in the crafting window's Weapon Paint tab. The weapon keeps
// the item's number (server: UserInventory paintID), the match gives it to the weapon's entity (mp.dll 0x113f8460, pev
// weaponpainttype +0x1d0; the box of a dropped one gets it too) and hw.dll draws the textures its table has for that number
// (resource/WeaponPaint/WeaponPaint_Texture.csv: model, texture, paint, picture). The launcher (ModPaints.cs) gives each "paints"
// of a mod.json an item of its own:
//   - with pictures: more rows for that table. HookedFsOpen (model_aliases.inl) opens csnzmods/paint_textures.csv, the game's own
//     table with them after it. The game does the rest.
//   - with models: here. A weapon with that paint shows the mod's models in its owner's hands, in others' and on the ground.
//     Only the models: the weapon is the game's own, with its damage, speed, recoil and magazine.
// The model a weapon has when it's drawn is the one changed; the others of the same weapon (a second form) stay the game's.
// Untested in game (2026-12-22).
static const int MP_EV_PAINT = 0x1d0, MP_MAX_READY = 100; // (each is up to three models more for the engine's list)
struct MpHand
{
    unsigned char* w = nullptr;
    int paint = 0;
    float at = 0;
    std::string view, player; // the game's own, while ours are shown
};
struct MpLoose { int serial = 0, paint = 0; void* box = nullptr; };
static std::set<int> g_mpReady; // the paints whose models this map has
static MpHand g_mpHands[65];
static std::map<void*, MpLoose> g_mpLoose; // the painted weapons somebody has had in hand

static void MpPrecache(PrecacheFn model, bool again)
{
    if (!again)
    {
        g_mpReady.clear();
        g_mpLoose.clear();
        for (auto& h : g_mpHands)
            h = MpHand();
    }
    if (!MiAny())
        return;
    int left = 0;
    for (auto& it : g_miItems)
    {
        MiItem& m = it.second;
        if (m.kind != "paint" || (m.view.empty() && m.player.empty() && m.world.empty()))
            continue;
        if (!again)
        {
            if ((int)g_mpReady.size() >= MP_MAX_READY)
            {
                left++;
                continue;
            }
            for (std::string* f : { &m.view, &m.player, &m.world })
                if (!f->empty() && !GameFileExists(f->c_str()))
                {
                    Log("mod paints: '%s': %s isn't in the game's files", m.id.c_str(), f->c_str());
                    f->clear();
                }
            g_mpReady.insert(m.item);
        }
        if (g_mpReady.count(m.item))
            for (const std::string* f : { &m.view, &m.player, &m.world })
                if (!f->empty())
                    model(CwIntern(*f));
    }
    if (!again && !g_mpReady.empty())
        Log("mod paints: %d with models of their own ready%s", (int)g_mpReady.size(), left ? (" (" + std::to_string(left) + " more left out: too many)").c_str() : "");
}

// one of a player's two models: "own" keeps the game's
static void MpShow(unsigned char* v, int ofs, const std::string& mine, std::string& own, bool fresh)
{
    const char* now = mine.empty() ? nullptr : String(F<int>(v, ofs));
    if (!now || !*now || !_stricmp(now, mine.c_str())) // (none: the game hides it)
        return;
    if (own.empty() || fresh)
        own = now;
    if (!_stricmp(now, own.c_str()))
        CgSetModel(v, ofs, mine);
}

static void MpGroundFrame()
{
    for (auto it = g_mpLoose.begin(); it != g_mpLoose.end();)
    {
        void* e = it->first;
        MpLoose& t = it->second;
        if (CgSerial(e) != t.serial || !PrivateOf(e))
        {
            it = g_mpLoose.erase(it);
            continue;
        }
        ++it;
        void* owner = F<void*>(Vars(e), 0x1bc);
        const char* cls = owner && Readable(owner, 4) && PrivateOf(owner) ? ClassName(owner) : nullptr;
        if (!cls || strcmp(cls, "weaponbox"))
            t.box = nullptr;
        else if (t.box != owner)
        {
            t.box = owner;
            const MiItem* m = MiFind(t.paint);
            if (m && !m->world.empty())
                (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(owner, CwIntern(m->world));
        }
    }
}

// A mod's weapon has one of the game's underneath, and the paint put on that one in the crafting window drew its textures over
// the mod's model and hands (#298: an AK-47 with a paint, and every mod's gun made from the AK-47). The number is only on the
// weapon's entity, both for its owner's view and for the others: none while the mod's weapon is in hand. Kept and given back,
// as a mod's blade is the player's own knife.
struct MpBare { int serial = 0, paint = 0; };
static std::map<void*, MpBare> g_mpBare;
static void MpBareFrame()
{
    if (!g_pGlobals || !*g_pGlobals || !CwMapIsCurrent())
    {
        g_mpBare.clear();
        return;
    }
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; entOf && i < 65 && i <= maxClients; i++)
    {
        void* e = entOf(i);
        unsigned char* p = e && *(int*)e == 0 ? (unsigned char*)PrivateOf(e) : nullptr;
        if (!p || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e) || (g_cw[i].def < 0 && CgDefOf(i, ItemHandle(p + PLAYER_ACTIVE_ITEM)) < 0 && g_mpBare.empty()))
            continue;
        unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
        void* we = w && Readable(w, 0x180) ? CgEdict(w) : nullptr;
        if (!we)
            continue;
        int& paint = F<int>(Vars(we), MP_EV_PAINT);
        bool mods = CgDefOf(i, w) >= 0 || (g_cw[i].def >= 0 && g_cw[i].weapon == w);
        auto it = g_mpBare.find(we);
        if (it != g_mpBare.end() && it->second.serial != CgSerial(we))
        {
            g_mpBare.erase(it);
            it = g_mpBare.end();
        }
        if (mods && paint)
        {
            static int told = 0;
            if (told++ < 20)
                Log("mod paints: paint %d of the game's weapon under a mod's one of '%s' not shown", paint, String(F<int>(Vars(e), EV_NETNAME)));
            g_mpBare[we] = { CgSerial(we), paint };
            paint = 0;
        }
        else if (!mods && it != g_mpBare.end())
        {
            if (!paint)
                paint = it->second.paint;
            g_mpBare.erase(it);
        }
    }
}

static void MpFrame()
{
    MpBareFrame();
    if (g_mpReady.empty() || !g_pGlobals || !*g_pGlobals || !CwMapIsCurrent())
        return;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; entOf && i < 65 && i <= maxClients; i++)
    {
        MpHand& h = g_mpHands[i];
        void* e = entOf(i);
        unsigned char* p = e && *(int*)e == 0 ? (unsigned char*)PrivateOf(e) : nullptr;
        unsigned char* w = p && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) && Alive(e) && Readable(p, 0x2170) && !p[0x2166] ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
        void* we = w && Readable(w, 0x180) ? CgEdict(w) : nullptr;
        int paint = we ? F<int>(Vars(we), MP_EV_PAINT) : 0;
        // (a mod's gun is one of the game's underneath, with whatever paint that one has: it looks as its mod says)
        if (!paint || !g_mpReady.count(paint) || g_cw[i].def >= 0 || CgDefOf(i, w) >= 0)
        {
            h.w = nullptr;
            continue;
        }
        const MiItem* m = MiFind(paint);
        if (h.w != w || h.paint != paint)
        {
            h = MpHand();
            h.w = w;
            h.paint = paint;
            h.at = Now();
            MpLoose& t = g_mpLoose[we];
            t.serial = CgSerial(we);
            t.paint = paint;
            t.box = nullptr;
            static int told = 0;
            if (told++ < 40)
                Log("mod paints: '%s' holds a weapon with %s (%s)", String(F<int>(Vars(e), EV_NETNAME)), m->id.c_str(), String(F<int>(Vars(e), CW_EV_VIEWMODEL)));
        }
        unsigned char* v = Vars(e);
        bool fresh = Now() - h.at < 0.3f; // (the last weapon's may still be there in the first moments)
        MpShow(v, CW_EV_VIEWMODEL, m->view, h.view, fresh);
        MpShow(v, EV_WEAPONMODEL, m->player, h.player, fresh);
    }
    MpGroundFrame();
}

static void SafeMpFrame()
{
    __try
    {
        MpFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("mod paints: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}
