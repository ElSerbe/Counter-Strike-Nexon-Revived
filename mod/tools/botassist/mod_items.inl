// ---------------------------------------------------------------- the mods' weapons and looks as items of the game
// The launcher (launcher/ModItems.cs) gives everything in the mods' mod.json a row of Item.csv of its own and a number; the
// server gives them to the account (manager/customitems.cpp). So the game itself shows them in the inventory, the weapon sets
// and the buy menu (hw.dll 0x025454a0 lists every item the player owns, each with its name and picture). Here, what they do:
//   - a purchase (mp.dll 0x113f21a0, "item_<number>"; weapon_grades.inl has the hook, the saved sets come through it too): a gun is
//     its carrier's in-game weapon, so the game makes one of those, and that one is marked as the mod's (custom_guns.inl,
//     g_cgTags). The carrier itself is another weapon: buying one with the other in hand drops it, as with any two. A knife goes
//     over the default one; a pet of the Equipment comes to its owner, for free.
//   - what's on in the inventory (GET /api/moditems: character, accessories, pets, the weapon set's knife), by name.
//   - the pictures and models the game looks for by the item's name ("csnzmod<number>"): HookedFsOpen (model_aliases.inl) asks
//     MiFile for the ones that aren't there.
// The list: csnzmods/items.json in Data\custommods.nar. Untested in game (2026-12-20).
struct MiItem
{
    int item = 0, base = 0, cls = 0, team = 0, price = 0;
    int weapon = 0, likeWeapon = 0; // the InGameID of its carrier, and of the game's weapon it looks like when that's another
    bool native = false, nexon = false;
    bool ownModel = false; // the model in others' hands is nobody else's
    std::string kind, id, title, about, like, res, view, player, world;
    std::string folder;                   // a music kit's songs, from the Mods folder
    std::map<std::string, float> seconds; // and how long each moment's last
};
static std::map<int, MiItem> g_miItems; // filled once, before g_miState is 2
static volatile LONG g_miState = 0;     // 0 not read, 1 reading, 2 read

// Nexon's last weapons (mods/nexon_weapons/mod.json, "item" and "base"): items of the shop with Nexon's own numbers, whose rows
// the server adds (NewItems.json). Only with their files here (Data/newcso.nar)
static void MiReadNew()
{
    FILE* f = g_ncTables ? fopen((std::string(g_dir) + "botassist_mods\\nexon_weapons\\mod.json").c_str(), "rb") : nullptr;
    if (!f)
        return;
    std::string text;
    char buf[4096];
    for (size_t got; (got = fread(buf, 1, sizeof(buf), f)) > 0;)
        text.append(buf, got);
    fclose(f);
    Jv root;
    const char* p = text.c_str();
    const Jv* list = JvParse(p, text.c_str() + text.size(), root, 0) ? root.get("weapons") : nullptr;
    int n = 0;
    for (size_t k = 0; list && k < list->a.size(); k++)
    {
        const Jv& j = list->a[k];
        MiItem m;
        m.item = (int)j.num("item", 0);
        m.base = (int)j.num("base", 0);
        if (const Jv* gun = j.get("gun"))
            m.price = (int)gun->num("price", 0);
        m.kind = j.str("carrier") == "knife" ? "knife" : "gun";
        m.id = j.str("id");
        m.title = j.str("name");
        m.view = j.str("viewModel");
        m.player = j.str("playerModel");
        m.world = j.str("worldModel");
        m.nexon = m.ownModel = true;
        m.weapon = (int)j.num("weapon", 0);
        if (m.item > 0 && m.base > 0 && !m.id.empty())
            g_miItems[m.item] = m, n++;
    }
    Log("mod items: %d of Nexon's last weapons", n);
}

static void ApRead(const Jv* all); // accessory_places.inl

static bool MiAny()
{
    if (g_miState == 2)
        return !g_miItems.empty();
    if (!g_fsSelf || !g_customMounted || InterlockedCompareExchange(&g_miState, 1, 0) != 0)
        return false;
    std::string text;
    Jv root;
    if (GameFileRead("csnzmods/items.json", text))
    {
        const char* p = text.c_str();
        bool good = JvParse(p, text.c_str() + text.size(), root, 0);
        if (good)
            ApRead(root.get("places")); // accessory_places.inl
        if (good)
            if (const Jv* list = root.get("items"))
                for (auto& j : list->a)
                {
                    MiItem m;
                    m.item = (int)j.num("item", 0);
                    m.base = (int)j.num("base", 0);
                    m.cls = (int)j.num("class", 0);
                    m.team = (int)j.num("team", 0);
                    const Jv* native = j.get("native");
                    m.native = native && native->b;
                    m.kind = j.str("kind");
                    m.folder = j.str("folder");
                    if (const Jv* most = j.get("seconds"))
                        for (auto& s : most->o)
                            m.seconds[s.first] = (float)s.second.n;
                    const Jv* ours = j.get("ours"); // (the project's own, botassist_mods: no mark on its id)
                    m.id = ours && ours->b ? j.str("id") : ModId(j.str("id"));
                    m.title = j.str("title");
                    m.like = j.str("like");
                    m.res = j.str("res");
                    m.view = j.str("view");
                    m.player = j.str("player");
                    m.world = j.str("world");
                    m.about = j.str("about");
                    m.weapon = (int)j.num("weapon", 0);
                    m.likeWeapon = (int)j.num("likeWeapon", 0);
                    const Jv* own = j.get("ownModel");
                    m.ownModel = own && own->b;
                    if (m.item > 0 && !m.id.empty())
                        g_miItems[m.item] = m;
                }
        Log("mod items: %d of the mods' weapons and looks are items of the game", (int)g_miItems.size());
    }
    MiReadNew();
    InterlockedExchange(&g_miState, 2);
    return !g_miItems.empty();
}

static const MiItem* MiFind(int item)
{
    if (!MiAny())
        return nullptr;
    auto it = g_miItems.find(item);
    return it == g_miItems.end() ? nullptr : &it->second;
}

// the gun an item is ("": none), and the other way round
static std::string MiGunOf(int item)
{
    const MiItem* m = item > 0 ? MiFind(item) : nullptr;
    return m && m->kind == "gun" ? m->id : "";
}

// the game's item a gun is a copy of
static int MiBaseOf(const std::string& id)
{
    const MiItem* m = MiFind(MiNumberOf(id));
    return m ? m->base : 0;
}

static int MiNumberOf(const std::string& id)
{
    if (MiAny())
        for (auto& m : g_miItems)
            if (m.second.kind == "gun" && !_stricmp(m.second.id.c_str(), id.c_str()))
                return m.first;
    return 0;
}

// the files to open in place of one named after an item, best first
static std::vector<std::string> MiFile(const char* name)
{
    std::vector<std::string> out;
    const char* at = name;
    for (; *at; at++)
        if (!_strnicmp(at, "csnzmod", 7) && isdigit((unsigned char)at[7]))
            break;
    if (!*at)
        return out;
    const MiItem* m = MiFind(atoi(at + 7));
    if (!m)
        return out;
    std::string n = name;
    for (auto& c : n)
        c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
    std::string own = "csnzmod" + std::to_string(m->item);
    size_t dir = n.find("player/" + own + "/" + own);
    if (dir != std::string::npos && m->kind == "character" && m->player.size() > 4) // and its "...T.mdl" of textures
        out.push_back(m->player.substr(0, m->player.size() - 4) + n.substr(dir + 8 + own.size() * 2));
    if (n.find("/v_" + own + ".mdl") != std::string::npos && !m->view.empty())
        out.push_back(m->view);
    if (n.find("/p_" + own + ".mdl") != std::string::npos && !m->player.empty())
        out.push_back(m->player);
    for (const std::string* other : { &m->like, &m->res })
    {
        std::string o = n;
        for (size_t k = 0; !other->empty() && (k = o.find(own, k)) != std::string::npos; k += other->size())
            o.replace(k, own.size(), *other);
        if (o != n && (out.empty() || out.back() != o))
            out.push_back(o);
    }
    return out;
}

// what it costs in a match, 0: as the weapon it's on (a guest's PC has no guns read: only the list's own price)
static int MiPriceOf(int item)
{
    const MiItem* m = item > 0 ? MiFind(item) : nullptr;
    if (!m || m->kind != "gun")
        return 0;
    int d = m->price > 0 ? -1 : CgFind(m->id);
    return m->price > 0 ? m->price : d >= 0 ? g_cgDefs[d].price : 0;
}

// ---- purchases
struct MiDeal
{
    bool done = false;  // nothing left for the game
    int result = 0;
    char cmd[32] = {};  // what the game sells instead ("": what was asked)
    void* edict = nullptr;
    int player = 0, def = -1, item = 0;
    unsigned char* before = nullptr; // what was in the slot
    unsigned char* plain = nullptr;  // a mod's grenade that is one of the game's if it's sold
};

// A grenade that is never thrown (CgIsThrown) would be in the way of any other for good. Without its ammunition the game sells
// another one, in the same entity. Returns it, or null when it isn't one of those
static unsigned char* MiEmptyHeld(void* e, int i, int carrier)
{
    unsigned char* had = CgHeld(e, carrier);
    int d = had ? CgDefOf(i, had) : -1, type = d >= 0 && g_cgCarriers[carrier].slot == 4 && !CgIsThrown(g_cgDefs[d]) ? *(int*)(had + WPN_AMMO_TYPE) : 0;
    if (type <= 0 || type >= 0x100)
        return nullptr;
    *(int*)((unsigned char*)PrivateOf(e) + PL_AMMO + type * 4) = 0;
    return had;
}

static void MiHeldBack(void* e, unsigned char* w) // not sold: it stays
{
    int& n = *(int*)((unsigned char*)PrivateOf(e) + PL_AMMO + *(int*)(w + WPN_AMMO_TYPE) * 4);
    n = (std::max)(n, 1);
}

// ---- after a death in the co-op modes
// Those modes hand a dead player's weapons back when they're up again, by their in-game number: a mod's gun came back as the weapon
// it rides on, a plain K1A for a K1A Deimos (#353). So what each person carries of the mods' is remembered, a slot at a time, and what
// comes back in the first moments of a life is that again (the primary weapon: CgLookAt, custom_guns.inl, which looks first).
// The zombie modes do it too, when a round begins, with who was a zombie or a hero in the last one: an Eclipse Shifter came back as the
// Desert Eagle it rides on, now and then (#449).
struct MiKept
{
    std::string name, gun[5]; // the player's, and the mods' guns in slots 1 to 4
    std::string knife;        // and the melee weapon, which goes another way (g_cw)
    int level = -1;
    float until = 0;          // carried from another map: how long what the game hands out is still that
};
static MiKept g_miKept[65];

// ---- and in the next map of a scenario
// A few scenarios go on in another map (zs_nextmap 0x1086a900, the Disaster Zone's zsrift_nextmap 0x10769080): the game loads it with
// "map <name> 1" through the engine's server command (its table's 0x121d3b00) and hands everybody's weapons out again by their in-game
// number, so the mods' became the ones they ride on, a Frost Viper for a Demonic Viper (#381). What each person carried goes with them
// then, by their name; a new match, which doesn't come that way, starts with nothing. The scenario hands them out twice: as each one
// comes in and some seconds later, to people who are alive already.
static const float MI_ARRIVES = 45.0f;
static std::unordered_map<std::string, MiKept> g_miCarried;
static bool g_miGoesOn = false;
typedef void(__cdecl* MiServerCommandFn)(char*);
static MiServerCommandFn g_miServerCommand;
static void __cdecl HookedMiServerCommand(char* s)
{
    size_t n = s ? strlen(s) : 0;
    if (n > 7 && !strncmp(s, "map ", 4) && !strcmp(s + n - 3, " 1\n"))
    {
        g_miGoesOn = true;
        Log("mod items: the match goes on in another map (%.*s)", (int)n - 1, s);
    }
    g_miServerCommand(s);
}
static void MiHookNextMap()
{
    void** at = (void**)(0x121d3b00 + g_mpDelta);
    if (g_miServerCommand || !Readable(at, 4) || !*at)
        return;
    g_miServerCommand = (MiServerCommandFn)*at;
    *at = (void*)HookedMiServerCommand;
}

static void MiForget(int i, int carrier) // the game's own was bought instead
{
    if (i > 0 && i < 65 && g_cgCarriers[carrier].slot > 0 && g_cgCarriers[carrier].slot < 5)
        g_miKept[i].gun[g_cgCarriers[carrier].slot].clear();
}

// the mods' gun they had in that slot before they died; "": none
static std::string MiKeptGun(int i, int slot)
{
    if (i < 1 || i > 64 || !(CoopMode() || ZombieMode(GameMode())))
        return "";
    if (g_miKept[i].level != g_nav.level || g_miKept[i].name != g_cgPlayers[i].name)
    {
        auto it = g_miCarried.find(g_cgPlayers[i].name);
        return it == g_miCarried.end() ? "" : it->second.gun[slot];
    }
    return g_miKept[i].gun[slot];
}

static bool MiArriving(int i) // just come from the scenario's last map
{
    return i > 0 && i < 65 && CoopMode() && g_miKept[i].level == g_nav.level && g_miKept[i].name == g_cgPlayers[i].name && Now() < g_miKept[i].until;
}

// what somebody has now may be what the game handed out, not a choice of theirs
static bool MiFresh(int i)
{
    float now = Now();
    auto lately = [&](float at) { return now >= at && now < at + 2.0f; };
    return lately(g_cgPlayers[i].aliveAt) || MiArriving(i) || (ZombieMode(GameMode()) && (lately(g_cgHumanAt[i]) || CgFreezeTime()));
}

static void MiKeepGrenade(int i, unsigned char* pl, MiKept& k, const char* name)
{
    unsigned char* w = ItemHandle(pl + PLAYER_ITEMS + 16 * 4);
    for (int n = 0; w && n < 16; n++, w = ItemHandle(w + ITEM_NEXT))
    {
        int d = CgDefOf(i, w);
        if (d >= 0)
        {
            k.gun[4] = g_cgDefs[d].base.id;
            continue;
        }
        int was = k.gun[4].empty() || CgTagOf(CgEdict(w)) ? -1 : CgFind(k.gun[4]);
        if (was < 0 || !g_cgDefs[was].base.ready || !CgIsCarrier(w, g_cgDefs[was].carrier))
            continue;
        CgMark(w, g_cgDefs[was].base.id);
        static int logs = 0;
        if (logs++ < 40)
            Log("mod items: '%s' has another %s (the game gave a %s)", name, g_cgDefs[was].base.id.c_str(), g_cgCarriers[g_cgDefs[was].carrier].cls);
    }
}

static void MiKeepFrame()
{
    static float next = 0;
    static int level = -1;
    if (!g_pGlobals || !*g_pGlobals || !CgOn() || !CwMapIsCurrent())
        return;
    float now = Now();
    if (level == g_nav.level && now < next)
        return;
    MiHookNextMap();
    if (level != g_nav.level)
    {
        g_miCarried.clear();
        for (auto& k : g_miKept)
            if (g_miGoesOn && k.level == level && !k.name.empty())
                g_miCarried[k.name] = k;
        g_miGoesOn = false;
    }
    level = g_nav.level;
    next = now + 0.1f;
    bool coop = CoopMode(), zombies = ZombieMode(GameMode());
    for (int i = 1; i < 65; i++)
    {
        void* e = CgPerson(i);
        const char* name = e ? String(F<int>(Vars(e), EV_NETNAME)) : nullptr;
        unsigned char* pl = name && *name ? (unsigned char*)PrivateOf(e) : nullptr;
        const CgPlayer& s = g_cgPlayers[i];
        if (!pl || !Readable(pl, 0x2170) || !s.alive || !Alive(e))
            continue;
        MiKept& k = g_miKept[i];
        if (k.level != level || k.name != name)
        {
            auto it = g_miCarried.find(name);
            k = it == g_miCarried.end() ? MiKept() : it->second;
            k.level = level, k.name = name;
            k.until = it == g_miCarried.end() ? 0 : now + MI_ARRIVES;
            ClPlayer& p = g_clPlayers[i];
            if (it != g_miCarried.end() && !k.knife.empty() && p.name == k.name && p.knife.empty())
            {
                p.knife = k.knife; // (custom_looks.inl puts it in their hand)
                p.knifeItem = true;
                Log("mod items: '%s' has their %s back in the next map", name, k.knife.c_str());
            }
        }
        // Everywhere: the grenade somebody chose. The zombie modes hand out others when the infection starts and in their supply boxes, by
        // the class of the game's: a mod's was the plain HE from then on (#411). Until they buy another one of the game's (MiForget)
        MiKeepGrenade(i, pl, k, name);
        if (!coop && (!zombies || pl[0x2166]))
            continue;
        k.knife = g_cw[i].def >= 0 && g_cw[i].def < (int)g_cwDefs.size() ? g_cwDefs[g_cw[i].def].id : now < k.until ? k.knife : "";
        bool fresh = coop ? now < s.aliveAt + 2.0f || now < k.until : MiFresh(i);
        for (int slot = 1; slot < 4; slot++)
        {
            std::string has;
            unsigned char* w = ItemHandle(pl + PLAYER_ITEMS + 16 * slot);
            for (int n = 0; w && n < 16 && has.empty(); n++, w = ItemHandle(w + ITEM_NEXT))
            {
                int d = CgDefOf(i, w), was = d < 0 && fresh && !k.gun[slot].empty() && !CgTagOf(CgEdict(w)) ? CgFind(k.gun[slot]) : -1;
                if (was >= 0 && g_cgDefs[was].base.ready && CgIsCarrier(w, g_cgDefs[was].carrier))
                {
                    CgMark(w, g_cgDefs[was].base.id);
                    d = was;
                    static int logs = 0;
                    if (logs++ < 40)
                        Log("mod items: '%s' has their %s back (the game gave a %s)", name, g_cgDefs[was].base.id.c_str(), g_cgCarriers[g_cgDefs[was].carrier].cls);
                }
                if (d >= 0)
                    has = g_cgDefs[d].base.id;
            }
            if ((coop && !fresh) || !has.empty()) // (a hero has none of theirs, and gets them back in the next round)
                k.gun[slot] = has;
        }
    }
}

static void MiBefore(void* player, const char* cmd, MiDeal& t)
{
    if (!MiAny() && !CgOn())
        return;
    int item = GradeItemOf(cmd);
    unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
    void* e = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    int i = e ? CwIndex(e) : 0;
    const MiItem* m = item > 0 ? MiFind(item) : nullptr;
    if (!e || i < 1 || i > 64 || !IsHuman(e))
    {
        if (m)
            snprintf(t.cmd, sizeof(t.cmd), "item_%d", m->base);
        return;
    }
    const char* name = String(F<int>(Vars(e), EV_NETNAME));
    ClPlayer& p = g_clPlayers[i];
    ClSeat(p, name, false);
    t.edict = e;
    t.player = i;
    t.item = item;
    int d = g_cgWant;
    if (!m && d < 0) // one of the game's
    {
        int weapon = 0, category = 0, w = 0, c = 0;
        if (item <= 0 || !MiGameItem(item, weapon, category))
            return;
        if (category == 11 && p.knifeItem && !g_cwCarrierBuy)
        {
            p.knife.clear();
            p.knifeItem = false;
            g_cw[i] = CwPlayer();
        }
        if (category == 11) // (the same weapon stays in hand when it's bought again: the game's from now on)
            CgMark(ItemHandle((unsigned char*)player + PLAYER_ITEMS + 16 * 3), "");
        for (int k = 0; k < (int)g_cgCarriers.size(); k++)
        {
            unsigned char* had = g_cgCarriers[k].slot < 3 ? CgHeld(e, k) : nullptr;
            if (had && CgDefOf(i, had) >= 0 && MiGameItem(g_cgCarriers[k].item, w, c) && w == weapon && !CgSwap(e, k, weapon))
                t.done = true; // (the mod's gun stays)
            else if (g_cgCarriers[k].slot < 5 && !g_miKept[i].gun[g_cgCarriers[k].slot].empty() && MiGameItem(g_cgCarriers[k].item, w, c) && w == weapon &&
                     !(g_cgCarriers[k].slot == 4 && ((unsigned char*)player)[0x18b4])) // (a grenade the mode hands out, a supply box's: MiKeepGrenade)
                MiForget(i, k);
        }
        if (category == 6 && weapon == 2003)
            t.plain = MiEmptyHeld(e, i, CgCarrierOf("hegrenade"));
        return;
    }
    if (m)
        snprintf(t.cmd, sizeof(t.cmd), "item_%d", m->base);
    auto missing = [&] { ShPrintAs(e, 3, "That mod's weapon isn't on this map: you get the game's.\n"); };
    if (m && m->kind == "pet")
    {
        int pet = ClFind(m->id);
        if (pet < 0 || !g_clDefs[pet].ready)
            return missing();
        bool had = p.choice[CL_PET] == m->id;
        p.choice[CL_PET] = m->id;
        ClTakeOff(p.things[CL_PET]); // (there already: next to its owner again)
        if (!had)
            ShPrintAs(e, 3, (g_clDefs[pet].name + " follows you now. /looks in the chat to send it away.\n").c_str());
        t.done = true;
        t.result = 1;
        return;
    }
    if (m && m->kind == "knife")
    {
        if (!CwGive(e, m->id.c_str(), true))
            return missing();
        p.knife = m->id;
        p.knifeItem = true;
        t.done = SlotClass(e, 3) == "weapon_knife"; // (else the default one too: it goes over it)
        t.result = 1;
        return;
    }
    if (m && m->kind != "gun")
        return;
    if (d < 0)
        d = CgFind(m->id);
    if (d < 0 || !g_cgDefs[d].base.ready)
        return missing();
    int k = g_cgDefs[d].carrier, weapon = 0, category = 0;
    t.cmd[0] = 0; // (sold under its own number, so "buy again" has it)
    unsigned char* had = CgHeld(e, k);
    // The last one thrown is still in the list for a moment when the next is bought: the new one came as the game's (a Cluster Bomb, #381)
    bool another = had && CgDefOf(i, had) == d && g_cgCarriers[k].slot == 4 && CgIsThrown(g_cgDefs[d]);
    if (had && CgDefOf(i, had) == d && !another)
        return; // the same again: the game says so
    if (g_cgCarriers[k].weapon && g_cgCarriers[k].slot >= 3) // a melee weapon or a grenade of the game's, sold as the game's own
        snprintf(t.cmd, sizeof(t.cmd), "item_%d", g_cgCarriers[k].item);
    if (g_cgCarriers[k].weapon && g_cgCarriers[k].slot == 3)
    {
        if (p.knifeItem)
        {
            p.knife.clear();
            p.knifeItem = false;
            g_cw[i] = CwPlayer();
        }
        t.def = d;
        if (had) // the game's own is in hand: it's this one from now on
        {
            CgMark(had, g_cgDefs[d].base.id);
            t.done = true;
            t.result = 1;
        }
        return;
    }
    if (another)
        ;
    else if (unsigned char* held = MiEmptyHeld(e, i, k))
        t.plain = held;
    else if (had && (g_cgCarriers[k].slot == 4 || !MiGameItem(g_cgCarriers[k].item, weapon, category) || !CgSwap(e, k, weapon)))
    {
        if (g_cgCarriers[k].slot == 4)
            ShPrintAs(e, 3, "Throw the grenade you carry first.\n");
        t.done = true;
        return;
    }
    t.def = d;
    t.before = ItemHandle((unsigned char*)player + PLAYER_ITEMS + 16 * g_cgCarriers[k].slot);
}

static void MiAfter(MiDeal& t)
{
    if (t.plain && !t.done)
    {
        int type = *(int*)(t.plain + WPN_AMMO_TYPE);
        if (*(int*)((unsigned char*)PrivateOf(t.edict) + PL_AMMO + type * 4) <= 0)
        {
            MiHeldBack(t.edict, t.plain);
            return;
        }
        CgMark(t.plain, "");
    }
    if (t.def < 0 || t.done)
        return;
    const CgDef& g = g_cgDefs[t.def];
    CgGameBought(t.edict, g.carrier, t.before);
    unsigned char* w = CgHeld(t.edict, g.carrier);
    int buyer = CwIndex(t.edict);
    if (w && CgDefOf(buyer, w) != t.def)
        CgMark(w, g.base.id);
    for (int n = 0; w && g_cgCarriers[g.carrier].slot == 4 && n < 16; n++) // (the new one behind the one just thrown)
        if ((w = ItemHandle(w + ITEM_NEXT)) != nullptr && CgIsCarrier(w, g.carrier) && !CgTagOf(CgEdict(w)))
            CgMark(w, g.base.id);
    w = CgHeld(t.edict, g.carrier);
    static int reports = 0;
    if (reports++ < 60)
        Log("mod items: '%s' buys item %d, %s (on %s): %s, money left %d", String(F<int>(Vars(t.edict), EV_NETNAME)), t.item, g.base.id.c_str(), g_cgCarriers[g.carrier].cls,
            w ? "carried" : "not sold", *(int*)((unsigned char*)PrivateOf(t.edict) + 0xca8));
}

static bool MiGuard(void (*fn)(void*, const char*, MiDeal&), void (*after)(MiDeal&), void* player, const char* cmd, MiDeal& t)
{
    __try
    {
        if (fn)
            fn(player, cmd, t);
        else
            after(t);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("mod items: exception 0x%08lX in a purchase (ignored)", GetExceptionCode());
        return false;
    }
}

// a person's purchases in the log: what was asked, whether it was sold, what they carry after it
static void MiTell(void* player, const char* cmd, int r)
{
    __try
    {
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        void* e = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        static int reports = 0;
        if (!e || !IsHuman(e) || strncmp(cmd, "item_", 5) || reports++ >= 200)
            return;
        Log("purchase: '%s' asks for %s (mode %d): answer %d, now primary %d, pistol %d, melee %d, money %d%s", String(F<int>(Vars(e), EV_NETNAME)), cmd,
            GameMode(), r, FilterSlotItem(player, 1), FilterSlotItem(player, 2), FilterSlotItem(player, 3), *(int*)((unsigned char*)player + 0xca8), Alive(e) ? "" : " (dead)");
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// every purchase the room allows
static int MiBuyIt(void* player, const char* cmd);
static int MiBuy(void* player, const char* cmd)
{
    int item = cmd ? GradeItemOf(cmd) : 0, category = 0, was[3] = { g_dealWeapon, g_dealPrice, g_dealItem };
    g_dealPrice = g_cgWant >= 0 && g_cgWant < (int)g_cgDefs.size() ? g_cgDefs[g_cgWant].price : MiPriceOf(item);
    g_dealItem = item > 0 && MiFind(item) ? item : 0;
    if ((g_dealPrice > 0 || g_dealItem) && !MiGameItem(item, g_dealWeapon, category))
        g_dealPrice = g_dealItem = 0;
    int r = MiBuyIt(player, cmd);
    g_dealWeapon = was[0], g_dealPrice = was[1], g_dealItem = was[2];
    return r;
}

static int MiBuyIt(void* player, const char* cmd)
{
    MiDeal t;
    if (!player || !cmd || !MiGuard(MiBefore, nullptr, player, cmd, t))
        return g_buyItem(player, cmd);
    if (t.done)
        return t.result;
    int r = g_buyItem(player, t.cmd[0] ? t.cmd : cmd);
    MiGuard(nullptr, MiAfter, player, cmd, t);
    MiTell(player, cmd, r);
    return r;
}

// the mod's item somebody carries on the game's weapon `weapon` (item `item`), else `item` (weapon_grades.inl)
static int MiCarried(void* e, int slot, int weapon, int item)
{
    int i = e && MiAny() && IsHuman(e) ? CwIndex(e) : 0;
    if (i < 1 || i > 64)
        return item;
    if (slot != 3)
    {
        unsigned char* p = (unsigned char*)PrivateOf(e);
        int d = p ? CgDefOf(i, ItemHandle(p + PLAYER_ITEMS + 16 * slot)) : -1, its = d >= 0 ? MiNumberOf(g_cgDefs[d].base.id) : 0;
        return its ? its : item;
    }
    unsigned char* own = (unsigned char*)PrivateOf(e);
    int melee = own ? CgDefOf(i, ItemHandle(own + PLAYER_ITEMS + 16 * 3)) : -1;
    if (int its = melee >= 0 ? MiNumberOf(g_cgDefs[melee].base.id) : 0)
        return its;
    if (item == 161 && g_clPlayers[i].knifeItem)
        for (auto& m : g_miItems)
            if (m.second.kind == "knife" && !_stricmp(m.second.id.c_str(), g_clPlayers[i].knife.c_str()))
                return m.first;
    return item;
}

// the buy menu's entry of a pet: never greyed for the grenade it's a copy of (hw.dll 0x025426e0, by item)
typedef int(__fastcall* MiStateFn)(void* mgr, void* edx, int item, int team);
static MiStateFn g_miItemState = nullptr;
static int __fastcall HookedMiState(void* mgr, void* edx, int item, int team)
{
    const MiItem* m = MiFind(item);
    return m && m->kind == "pet" ? 0 : g_miItemState(mgr, edx, item, team);
}

// The menu's melee weapons (its page, "all" and the search) are the ones of a table of the game's, item -> the weapon it is in a
// match (0x02bf5ab8; 0x025419b0 gives the weapon, 0x02541af0 the row's number): the mods' and Nexon's last ones weren't in it, so they
// were in no list (#312). They're the knife they're made from there, as the guns are the gun
typedef int(__fastcall* MiMeleeFn)(void* mgr, void* edx, int item);
static MiMeleeFn g_miMeleeWeapon = nullptr, g_miMeleeRow = nullptr;
static int MiMeleeBase(int item)
{
    const MiItem* m = MiFind(item);
    return m && m->kind == "knife" && m->base > 0 ? m->base : item;
}
static int __fastcall HookedMiMeleeWeapon(void* mgr, void* edx, int item)
{
    return g_miMeleeWeapon(mgr, edx, MiMeleeBase(item));
}
static int __fastcall HookedMiMeleeRow(void* mgr, void* edx, int item)
{
    return g_miMeleeRow(mgr, edx, MiMeleeBase(item));
}

// The grenades are another table (0x02bf5698, item -> weapon and row). And whether an item is one is a list of numbers written into
// the code in seven places (hw.dll 0x025f6140, GameUI.dll 0x104645e0, inside its "Equip" 0x104e6fa0...), so the Blackwater, the
// Cluster Bomb and the mods' grenades had no "Equip" and a set changed them for the HE (#312). What isn't in the list is asked
// for by its weapon (0x025e8ec0: is it a grenade, of which kind), in all of them: there they are the one they're made from
static int MiGrenadeBase(int item)
{
    const MiItem* m = MiFind(item);
    return m && m->kind == "gun" && m->base > 0 ? m->base : item;
}
typedef bool(__fastcall* MiIsGrenadeFn)(void* weapons, void* edx, int weapon, int kind); // kind: 0 any, 1 as the HE, 2 flash, 3 smoke
static MiIsGrenadeFn g_miIsGrenade = nullptr;
static bool __fastcall HookedMiIsGrenade(void* weapons, void* edx, int weapon, int kind)
{
    return g_miIsGrenade(weapons, edx, weapon, kind) || ((kind == 0 || kind == 1) && (weapon == 2003 || (weapon >= 2007 && weapon < 2500)));
}
// The other question, for what is of the Equipment and no grenade (0x025e8e90): is this weapon a main one of the Equipment? The
// Freezeburn Twin Arms is, and the M249 it's made from isn't: its "Equip" did nothing (#318). Nobody asks it for an item of the
// pistols', rifles' or machine guns' pages, so the M249 itself never gets here
typedef bool(__fastcall* MiIsMainFn)(void* weapons, void* edx, int weapon);
typedef unsigned char*(__fastcall* MiWeaponRowFn)(void* weapons, void* edx, int weapon);
static MiIsMainFn g_miIsMain = nullptr;
static bool __fastcall HookedMiIsMain(void* weapons, void* edx, int weapon)
{
    if (g_miIsMain(weapons, edx, weapon) || !MiAny())
        return g_miIsMain(weapons, edx, weapon);
    for (auto& m : g_miItems)
        if (m.second.kind == "gun" && m.second.weapon == weapon && weapon > 0)
        {
            unsigned char* row = ((MiWeaponRowFn)(*(void***)weapons)[1])(weapons, nullptr, weapon);
            return row && *(int*)(row + 0x2c) == 1; // (its slot)
        }
    return false;
}

// "Which item of mine is this weapon in a match" (the inventory's 0x02556ba0) only knows one item for each weapon, the game's first:
// with a Demonic Viper and no Frost Viper the answer was "none", and the buy menu showed it as expired (#318). Then it's the one
// of ours the player has
typedef void*(__fastcall* MiOwnedFn)(void* inventory, void* edx, int weapon);
typedef void*(__fastcall* MiOwnedItemFn)(void* inventory, void* edx, int item, int lasting);
static MiOwnedFn g_miOwned = nullptr;
static void* __fastcall HookedMiOwned(void* inventory, void* edx, int weapon)
{
    void* its = g_miOwned(inventory, edx, weapon);
    if (its || weapon <= 0 || !MiAny())
        return its;
    for (auto& m : g_miItems)
        if (m.second.kind == "gun" && m.second.weapon == weapon)
            if (void* ours = ((MiOwnedItemFn)(*(void***)inventory)[0x30 / 4])(inventory, nullptr, m.first, 0))
                return ours;
    return nullptr;
}

// Whether a weapon can be bought (0x02542fd0): 0 yes, 2 it isn't owned... For the Equipment page it asks for the base item again by its
// number (0x0254a2a0), after the level, the mode and the team: then "not owned" is answered by the item of ours too
typedef int(__fastcall* MiWeaponStateFn)(void* mgr, void* edx, int weapon, int team);
static MiWeaponStateFn g_miWeaponState = nullptr;
static int __fastcall HookedMiWeaponState(void* mgr, void* edx, int weapon, int team)
{
    int state = g_miWeaponState(mgr, edx, weapon, team);
    if (state != 2 || !g_miOwned || !MiAny())
        return state;
    void* inventory = ((void*(__cdecl*)())(0x02559cd0 + ((DWORD)GetModuleHandleA("hw.dll") - HW_BASE)))();
    return inventory && HookedMiOwned(inventory, nullptr, weapon) ? 0 : state;
}
static MiMeleeFn g_miGrenadeWeapon = nullptr, g_miGrenadeRow = nullptr, g_miGrenadeOf = nullptr;
static int __fastcall HookedMiGrenadeWeapon(void* mgr, void* edx, int item)
{
    return g_miGrenadeWeapon(mgr, edx, MiGrenadeBase(item));
}
static int __fastcall HookedMiGrenadeRow(void* mgr, void* edx, int item)
{
    return g_miGrenadeRow(mgr, edx, MiGrenadeBase(item));
}
static int __fastcall HookedMiGrenadeOf(void* mgr, void* edx, int item)
{
    return g_miGrenadeOf(mgr, edx, MiGrenadeBase(item));
}
typedef int(__fastcall* MiGrenadeForFn)(void* mgr, void* edx, int item, int what);
static MiGrenadeForFn g_miGrenadeFor = nullptr;
static int __fastcall HookedMiGrenadeFor(void* mgr, void* edx, int item, int what)
{
    return g_miGrenadeFor(mgr, edx, MiGrenadeBase(item), what);
}

// A click on an entry of the buy menu is a name, "item_31042", and the game's table of names has one item for each weapon: of all
// those that are the same weapon in a match, one ("item_161" for the knife). For any other the menu found nothing and the click
// did nothing, or it bought the plain knife: the Viper Fang couldn't be bought, nor put in a set (the user, 2026-12-24)
typedef bool(__fastcall* MiNamedFn)(void* mgr, void* edx, const char* name, int* category, int* weapon, const char** icon, int* price, int* item);
static MiNamedFn g_miNamed = nullptr;
static bool __fastcall HookedMiNamed(void* mgr, void* edx, const char* name, int* category, int* weapon, const char** icon, int* price, int* item)
{
    bool there = g_miNamed(mgr, edx, name, category, weapon, icon, price, item);
    int asked = name && !strncmp(name, "item_", 5) ? atoi(name + 5) : 0;
    const MiItem* m = asked > 0 ? MiFind(asked) : nullptr;
    if (!m || (m->kind != "knife" && m->kind != "gun"))
        return there;
    if (!there && m->base > 0)
    {
        char base[24];
        snprintf(base, sizeof(base), "item_%d", m->base);
        there = g_miNamed(mgr, edx, base, category, weapon, icon, price, item);
    }
    static int told = 0;
    if (told++ < 20)
        Log("mod items: the buy menu's '%s' is the %s: %s (weapon %d, the game's own answer: item %d)", name, m->title.c_str(), there ? "found" : "not found",
            there && weapon ? *weapon : 0, there && item ? *item : 0);
    if (there && item)
        *item = asked;
    if (there && price && MiPriceOf(asked) > 0)
        *price = MiPriceOf(asked);
    return there;
}

static bool MiSlot(int at, DWORD was, void* now, void** old, DWORD delta, DWORD table = 0x02bfc9f8) // one of the buy menu's functions
{
    void** slot = (void**)(table + at + delta);
    if (!Readable(slot, 4) || *slot != (void*)(was + delta))
        return false;
    *old = *slot;
    DWORD before;
    VirtualProtect(slot, 4, PAGE_READWRITE, &before);
    *slot = now;
    VirtualProtect(slot, 4, before, &before);
    return true;
}

// The Decoder window takes its prizes' names and pictures from a table of the shop's products (relation_product_ver2.csv, hw.dll's
// 0x0268a650), which has a row for every item number of the game but 1057-2000: a mod's item with one of those was "(1529) is not
// found" in the list (the Vanguard Titan, 2027-01-01). Without a row the game makes one that is the same as any other's but for the
// item, its row and the class: for a mod's item it becomes a proper one
typedef DWORD*(__fastcall* MiProductFn)(void* table, void* edx, int product);
static MiProductFn g_miProduct = nullptr;
static DWORD g_miProductDelta = 0;
static DWORD* __fastcall HookedMiProduct(void* table, void* edx, int product)
{
    static std::map<int, DWORD*> made; // (the game's is a new one each time)
    auto it = made.find(product);
    if (it != made.end())
        return it->second;
    DWORD* row = g_miProduct(table, edx, product);
    if (!row || row[0] != 0x02c20bf4 + g_miProductDelta || !MiFind(product))
        return row;
    void** items = ((void**(__cdecl*)())(0x02565900 + g_miProductDelta))(); // (Item.csv's rows)
    DWORD item = (DWORD)((void*(__fastcall*)(void*, void*, int))(*(void***)items)[0xc / 4])(items, nullptr, product);
    if (!item)
        return row;
    row[0] = 0x02c20d38 + g_miProductDelta;
    row[2] = product;
    ((void(__fastcall*)(void*, void*, DWORD))(0x0255c400 + g_miProductDelta))(row + 3, nullptr, item); // (kept in four pieces)
    made[product] = row;
    return row;
}

static void MiHookMenu() // Watcher thread, before the login: the sets come with it
{
    static bool done = false;
    if (done)
        return;
    done = true;
    HMODULE hw = GetModuleHandleA("hw.dll");
    DWORD delta = (DWORD)hw - HW_BASE;
    if (!hw || !MiSlot(0xd4, 0x025426e0, (void*)HookedMiState, (void**)&g_miItemState, delta))
        Log("mod items: hw.dll's buy menu isn't the expected one: pets may be greyed there");
    if (!hw || !MiSlot(0xc0, 0x02541c80, (void*)HookedMiNamed, (void**)&g_miNamed, delta))
        Log("mod items: hw.dll's buy menu isn't the expected one: the mods' knives and grenades can't be bought there");
    if (!hw || !MiSlot(0x110, 0x025419b0, (void*)HookedMiMeleeWeapon, (void**)&g_miMeleeWeapon, delta) ||
        !MiSlot(0x118, 0x02541af0, (void*)HookedMiMeleeRow, (void**)&g_miMeleeRow, delta))
        Log("mod items: hw.dll's buy menu isn't the expected one: the mods' knives aren't in its lists");
    if (!hw || !MiSlot(0x18, 0x025e8ec0, (void*)HookedMiIsGrenade, (void**)&g_miIsGrenade, delta, 0x02c0b8e0) || !MiSlot(0x148, 0x02541770, (void*)HookedMiGrenadeWeapon, (void**)&g_miGrenadeWeapon, delta) ||
        !MiSlot(0x13c, 0x02541910, (void*)HookedMiGrenadeRow, (void**)&g_miGrenadeRow, delta) ||
        !MiSlot(0x154, 0x025423e0, (void*)HookedMiGrenadeOf, (void**)&g_miGrenadeOf, delta) ||
        !MiSlot(0x18c, 0x025450c0, (void*)HookedMiGrenadeFor, (void**)&g_miGrenadeFor, delta))
        Log("mod items: hw.dll isn't the expected one: the mods' grenades can't be put in a set");
    if (!hw || !MiSlot(0x14, 0x025e8e90, (void*)HookedMiIsMain, (void**)&g_miIsMain, delta, 0x02c0b8e0))
        Log("mod items: hw.dll isn't the expected one: the Freezeburn can't be equipped from the inventory");
    if (!hw || !MiSlot(0x34, 0x02556ba0, (void*)HookedMiOwned, (void**)&g_miOwned, delta, 0x02c01fe0) ||
        !MiSlot(0x50, 0x02542fd0, (void*)HookedMiWeaponState, (void**)&g_miWeaponState, delta))
        Log("mod items: hw.dll isn't the expected one: a weapon whose base isn't owned shows as expired");
    g_miProductDelta = delta;
    if (!hw || !MiSlot(4, 0x0268a650, (void*)HookedMiProduct, (void**)&g_miProduct, delta, 0x02c20cb8))
        Log("mod items: hw.dll isn't the expected one: some of the mods' items have no name in the Decoder window");
}

// Putting a weapon in a set from inside a match (the buy menu with the set's button): client.dll 0x02939140 says which item goes
// in. A gun is the item clicked; for a melee weapon and a grenade it asks which item is the weapon it is in a match, and for the
// mods' and Nexon's last ones that's the knife or the HE they're made from: the set kept that and the Viper Fang never went in
// (the user, 2026-12-24). They are the item clicked too
typedef int(__cdecl* MiSetItemFn)(int category, int weapon, int item);
static MiSetItemFn g_miSetItem = nullptr;
static int __cdecl HookedMiSetItem(int category, int weapon, int item)
{
    bool ours = item > 0 && (category == 11 || (category >= 4 && category <= 7)) && MiFind(item);
    return ours ? item : g_miSetItem(category, weapon, item);
}

static void MiHookSets(HMODULE client) // Watcher thread, as the crosshair's
{
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x56, 0x8b, 0x75, 0x08, 0x56, 0xe8 };
    unsigned char* fn = (unsigned char*)((DWORD)client - 0x01900000 + 0x02939140);
    if (Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)))
        g_miSetItem = (MiSetItemFn)DetourCdecl(fn, 7, (void*)HookedMiSetItem);
    Log(g_miSetItem ? "mod items: the mods' knives and grenades can be put in a set during a match"
                    : "mod items: client.dll isn't the expected one: the mods' knives and grenades can't be put in a set during a match");
}

// ---- what the players have on in their inventory
static std::map<std::string, std::vector<int>> g_miWorn, g_miOrder, g_miHave; // by name (the last: the mods' characters they own)
static std::map<std::string, std::vector<int>> g_miToBuy; // and what the mods sell, or keep in their decoder, that they don't have
static const int MI_JOIN = 100000; // "joinclass <this + item>": a mod's character chosen in the match's list (mod_class_names.inl)
static std::string g_miReply;
static volatile LONG g_miAsk = 0; // 0 idle, 1 asking, 2 answered

static DWORD WINAPI MiAskThread(LPVOID)
{
    g_miReply = HttpGet(L"/api/moditems");
    InterlockedExchange(&g_miAsk, 2);
    return 0;
}

// whether a look is one the mod sells and the player hasn't got: /looks doesn't give it for free
static bool MiForSale(const std::string& player, const std::string& id)
{
    auto it = g_miToBuy.find(player);
    if (it == g_miToBuy.end())
        return false;
    for (int n : it->second)
        if (const MiItem* m = MiFind(n))
            if (!_stricmp(m->id.c_str(), id.c_str()))
                return true;
    return false;
}

static int MiKindOf(const MiItem& m)
{
    int d = m.kind == "character" || m.kind == "accessory" || m.kind == "petcostume" || m.kind == "pet" ? ClFind(m.id) : -1;
    return d >= 0 ? g_clDefs[d].kind : -1;
}

// whether a choice is the inventory's (not one of /looks: those are kept in the file)
static bool MiFromItem(const ClPlayer& p, int kind)
{
    const MiItem* m = p.worn[kind] ? MiFind(p.worn[kind]) : nullptr;
    return m && p.choice[kind] == m->id;
}

// The character of the inventory is one of the class menu: whoever picks another there, of either team, is that one. (It was left on
// the other team's, with its voice, hands and portrait: the Postal Dude on a counter-terrorist, 2026-12-23.) Without a choice, on
// the ordinary soldier the game gives
static bool MiCharacterWaits(const ClPlayer& p, unsigned char* pl)
{
    if (!MiFromItem(p, CL_CHARACTER))
        return false;
    const MiItem* m = MiFind(p.worn[CL_CHARACTER]);
    int cls = *(int*)(pl + 0xcd4);
    return cls != (m->cls > 0 ? m->cls : m->base) && (p.picked || cls > 2);
}

// `order`: the mods' characters in the player's class order. The game knows a class only by its number, a mod's character has
// the one of the class it's on: picking that class in the match is picking the character (#272)
static void MiDress(ClPlayer& p, int i, const std::vector<int>& items, const std::vector<int>& order, unsigned char* pl)
{
    int on[CL_KINDS] = {};
    const MiItem* knife = nullptr;
    int melee = 0;
    for (int n : items)
        if (const MiItem* m = MiFind(n))
        {
            int k = MiKindOf(*m);
            if (m->kind == "knife")
                knife = m;
            else if (m->kind == "gun")
                melee = n; // (a melee weapon of the game's in the set: MiMelee)
            else if (k >= 0)
                on[k] = n;
        }
    if (p.pick >= 0) // (chosen in this match's list, which has each of them on its own)
    {
        const std::vector<int>& have = g_miHave[p.name];
        on[CL_CHARACTER] = p.pick > 0 && std::find(have.begin(), have.end(), p.pick) != have.end() ? p.pick : 0;
    }
    const MiItem* main = on[CL_CHARACTER] ? MiFind(on[CL_CHARACTER]) : nullptr;
    int cls = pl ? *(int*)(pl + 0xcd4) : 0; // (a class is of one team; the zombie modes put everybody on the same)
    if (pl && p.pick < 0 && !(main && main->cls == cls))
        for (int n : order)
            if (const MiItem* m = MiFind(n))
                if (m->kind == "character" && m->cls == cls)
                {
                    on[CL_CHARACTER] = n;
                    break;
                }
    for (int k = 0; k < CL_KINDS; k++)
    {
        if (on[k] == p.worn[k])
            continue;
        if (MiFromItem(p, k))
            p.choice[k].clear();
        p.worn[k] = on[k];
        const MiItem* m = on[k] ? MiFind(on[k]) : nullptr;
        if (m)
            p.choice[k] = m->native ? "" : m->id; // (a native one is drawn by the game itself)
        p.checkAt = 0;
    }
    p.wornMelee = melee;
    int had = p.wornKnife;
    p.wornKnife = knife ? knife->item : 0;
    if (p.wornKnife == had)
        return;
    if (knife && CwFind(knife->id.c_str()) >= 0)
    {
        p.knife = knife->id;
        p.knifeItem = true;
        p.knifeAt = 0;
    }
    else if (!knife && p.knifeItem)
    {
        p.knife.clear();
        p.knifeItem = false;
        g_cw[i] = CwPlayer();
    }
}

// The melee weapon of the set, when it's a mod's on one of the game's: the game hands over the plain knife, as it doesn't know the
// item. It's bought in its place, once in each life
static int __cdecl HookedBuyItem(void* player, const char* cmd); // weapon_grades.inl: the room's filter counts too
static void MiMelee(ClPlayer& p, int i, unsigned char* pl)
{
    const CgPlayer& s = g_cgPlayers[i];
    if (!g_buyItem || !p.wornMelee || !s.alive || p.meleeLife == s.aliveAt || Now() < s.aliveAt + 0.4f || pl[0x2166])
        return;
    p.meleeLife = s.aliveAt;
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "item_%d", p.wornMelee);
    if (Now() < s.aliveAt + 15 && FilterSlotItem(pl, 3) != p.wornMelee)
        HookedBuyItem(pl, cmd);
}

// "joinclass" of a person. A mod's character is an item over one of the game's classes: the game is told the class, and who it is stays here.
// true: done here
static bool MiJoin(void* player, int i, const char* number)
{
    int n = number ? atoi(number) : 0;
    ClPlayer& p = g_clPlayers[i];
    p.picked = true;
    if (n < MI_JOIN)
    {
        p.pick = 0;
        return false;
    }
    const MiItem* m = MiFind(n - MI_JOIN);
    if (!m || m->kind != "character" || m->cls <= 0)
    {
        Log("player joinclass %d: no character of a mod here has that number", n);
        return true;
    }
    p.pick = m->item;
    char cls[16];
    snprintf(cls, sizeof(cls), "%d", m->cls);
    Log("player joinclass: '%s', of a mod, on class %s", m->id.c_str(), cls);
    FakeCommand(player, "joinclass", cls);
    return true;
}

static void MiFrame()
{
    if (!g_pGlobals || !*g_pGlobals || !MiAny() || !CwMapIsCurrent())
        return;
    static float next = 0, askAt = 0;
    static int level = -1;
    float now = Now();
    if (g_miAsk == 2)
    {
        Jv root;
        const char* t = g_miReply.c_str();
        if (JvParse(t, t + g_miReply.size(), root, 0))
            if (const Jv* list = root.get("players"))
            {
                g_miWorn.clear();
                g_miOrder.clear();
                g_miHave.clear();
                g_miToBuy.clear();
                for (auto& j : list->a)
                {
                    std::vector<int>& items = g_miWorn[j.str("name")];
                    if (const Jv* a = j.get("items"))
                        for (auto& n : a->a)
                            items.push_back((int)n.n);
                    if (const Jv* a = j.get("classes"))
                        for (auto& n : a->a)
                            g_miOrder[j.str("name")].push_back((int)n.n);
                    if (const Jv* a = j.get("characters"))
                        for (auto& n : a->a)
                            g_miHave[j.str("name")].push_back((int)n.n);
                    if (const Jv* a = j.get("toBuy"))
                        for (auto& n : a->a)
                            g_miToBuy[j.str("name")].push_back((int)n.n);
                }
            }
        InterlockedExchange(&g_miAsk, 0);
    }
    if (level != g_nav.level)
        level = g_nav.level, next = askAt = 0;
    if (now < next)
        return;
    next = now + 0.5f;
    bool unknown = false;
    for (int i = 1; i < 65; i++)
    {
        void* e = CgPerson(i);
        const char* name = e ? String(F<int>(Vars(e), EV_NETNAME)) : nullptr;
        if (!name || !*name)
            continue;
        ClSeat(g_clPlayers[i], name, false);
        auto worn = g_miWorn.find(name);
        if (worn == g_miWorn.end())
            unknown = true;
        else
        {
            unsigned char* pl = (unsigned char*)PrivateOf(e);
            pl = pl && Readable(pl, 0x2170) ? pl : nullptr;
            MiDress(g_clPlayers[i], i, worn->second, g_miOrder[name], pl);
            if (pl)
                MiMelee(g_clPlayers[i], i, pl);
        }
    }
    if (g_miAsk == 0 && now >= askAt)
    {
        askAt = now + (unknown ? 5.0f : 30.0f);
        InterlockedExchange(&g_miAsk, 1);
        HANDLE h = CreateThread(nullptr, 0, MiAskThread, nullptr, 0, nullptr);
        if (h)
            CloseHandle(h);
        else
            InterlockedExchange(&g_miAsk, 0);
    }
}

static void SafeMiFrame()
{
    __try
    {
        MiKeepFrame();
        MiFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("mod items: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}
