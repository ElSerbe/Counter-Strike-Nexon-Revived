// ---------------------------------------------------------------- looks for the zombies people play ("zombies" of a mod.json, #396)
// As a mod's character is for the humans: another model on the player while they're a zombie, of the class it's for ("class", one or
// several; none: any), and its own claws in first person ("hands"). Only the looks: health, speed and skills stay the class's.
// Chosen with /looks (one for each class), or drawn for an AI player ("bots", a percentage). The model goes on the same way as a
// character's (ClCharacterFrame, mod_model_names.inl). The launcher makes the models, with the poses in the order of each class's own
// (launcher/ModZombies.cs), and says in csnzmods/zombies.json which goes in the place of which. Included by custom_looks.inl.
static const int MZ_CLASS = 0x218e; // the class number of a zombie (ai_friends.inl)
static const char* const MZ_NAMES[] = { "normal", "light", "heavy", "psycho", "voodoo", "deimos", "ganymede", "stamper", "banshee", "jiangshi", "venomguard", "venomsting", "metatron", "lilith" };
static const int MZ_COUNT = sizeof(MZ_NAMES) / sizeof(*MZ_NAMES);

// csnzmods/zombies.json, by the look's id
struct MzFiles
{
    std::map<std::string, std::string> bodies, claws; // the game's ("zombi_origin", "models/v_knife_zombi.mdl") -> the mod's
};
static std::map<std::string, MzFiles> g_mzFiles;

static void MzReadFiles()
{
    g_mzFiles.clear();
    std::string text;
    Jv root;
    if (!GameFileRead("csnzmods/zombies.json", text))
        return;
    const char* p = text.c_str();
    if (!JvParse(p, text.c_str() + text.size(), root, 0))
        return;
    for (auto& look : root.o)
    {
        MzFiles& f = g_mzFiles[look.first];
        if (const Jv* all = look.second.get("bodies"))
            for (auto& kv : all->o)
                f.bodies[kv.first] = kv.second.s;
        if (const Jv* all = look.second.get("claws"))
            for (auto& kv : all->o)
                f.claws[kv.first] = kv.second.s;
    }
}

static std::string MzLower(const char* s)
{
    std::string t = s ? s : "";
    for (auto& c : t)
        c = (char)tolower((unsigned char)c);
    return t;
}

// the look's model in the place of one of the game's, "" when it has none for it
static std::string MzBody(const ClDef& d, const std::string& games)
{
    auto f = g_mzFiles.find(d.id);
    if (f == g_mzFiles.end())
        return "";
    auto b = f->second.bodies.find(MzLower(games.c_str()));
    return b == f->second.bodies.end() ? "" : b->second;
}

// the one of the game's in whose place this one is, nullptr when it isn't a look's
static const char* MzGames(const char* ours)
{
    if (ours && ours[0] == 'z' && ours[1] == '_')
        for (auto& look : g_mzFiles)
            for (auto& kv : look.second.bodies)
                if (!_stricmp(kv.second.c_str(), ours))
                    return kv.first.c_str();
    return nullptr;
}

// the classes a look is for, a bit each (0: all)
static int MzClasses(const Jv& j, const std::string& id)
{
    int bits = 0;
    for (auto& name : CwStrings(j.get("class")))
    {
        int c = CgWord(name.c_str(), MZ_NAMES, MZ_COUNT);
        if (c >= 0)
            bits |= 1 << c;
        else
            Log("custom looks: the zombie '%s': there's no class called '%s' (normal, light, heavy, psycho, voodoo, deimos, ganymede, stamper, banshee, jiangshi, venomguard, venomsting, metatron, lilith)",
                id.c_str(), name.c_str());
    }
    return bits;
}

// what somebody chose: one id for each class, with spaces between
static std::vector<std::string> MzWords(const std::string& choice)
{
    std::vector<std::string> out;
    for (size_t at = 0; at < choice.size();)
    {
        size_t end = choice.find(' ', at);
        if (end == std::string::npos)
            end = choice.size();
        if (end > at)
            out.push_back(choice.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

static bool MzHas(const ClPlayer& p, const ClDef& d)
{
    for (auto& w : MzWords(p.choice[CL_ZOMBIE]))
        if (w == d.id)
            return true;
    return false;
}

// on, in the place of whichever was for one of its classes; or off. Returns whether it was on
static bool MzToggle(ClPlayer& p, const ClDef& d)
{
    bool had = MzHas(p, d);
    std::string now = had ? "" : d.id;
    for (auto& w : MzWords(p.choice[CL_ZOMBIE]))
    {
        int k = ClFind(w);
        bool same = k >= 0 && (!g_clDefs[k].classes || !d.classes ? g_clDefs[k].classes == d.classes : (g_clDefs[k].classes & d.classes) != 0);
        if (w != d.id && (had || !same)) // (one for any class stays under the ones for a class of their own)
            now += (now.empty() ? "" : " ") + w;
    }
    p.choice[CL_ZOMBIE] = now;
    return had;
}

// the look a zombie has now, -1: the game's. One made for its class goes before one for any
static int MzWorn(const ClPlayer& p, unsigned char* pl)
{
    if (!pl || !pl[0x2166] || p.choice[CL_ZOMBIE].empty())
        return -1;
    int cls = (signed char)pl[MZ_CLASS], any = -1;
    for (auto& w : MzWords(p.choice[CL_ZOMBIE]))
    {
        int k = ClFind(w);
        if (k < 0 || !g_clDefs[k].ready || g_clDefs[k].kind != CL_ZOMBIE)
            continue;
        if (!g_clDefs[k].classes)
            any = k;
        else if (cls >= 0 && cls < MZ_COUNT && (g_clDefs[k].classes & (1 << cls)))
            return k;
    }
    return any;
}

// its claws: in place of the class's while they're in hand (the game puts its own each time they're drawn)
static void MzHands(void* e, const ClPlayer& p, unsigned char* pl)
{
    if (g_mzFiles.empty())
        return;
    int def = MzWorn(p, pl);
    auto f = def < 0 ? g_mzFiles.end() : g_mzFiles.find(g_clDefs[def].id);
    unsigned char* w = ItemHandle(pl + PLAYER_ACTIVE_ITEM);
    unsigned char* pev = w && Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    const char* now = String(F<int>(Vars(e), CW_EV_VIEWMODEL));
    if (!cls || strcmp(cls, "weapon_knife") || !now || !*now)
        return;
    std::string own = MzLower(now), base = own; // (base: the class's, also when the ones in hand are another look's: changed with /looks)
    if (own.find("csnzmods/") != std::string::npos)
        for (auto& look : g_mzFiles)
            for (auto& kv : look.second.claws)
                if (!_stricmp(kv.second.c_str(), now))
                    base = kv.first;
    if (f != g_mzFiles.end())
    {
        auto c = f->second.claws.find(base);
        if (c != f->second.claws.end())
            base = c->second;
    }
    if (_stricmp(base.c_str(), now))
        CgSetModel(Vars(e), CW_EV_VIEWMODEL, base);
}
