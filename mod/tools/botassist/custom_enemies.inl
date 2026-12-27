// ---------------------------------------------------------------- the enemies of the mods (mod.json, "enemies")
// Zombie Scenario, Human Scenario and the modes that play like them take their monsters from a table of each map
// (maps/zbs_zt_<map>), and a monster's look from a table inside mp.dll: 139 zombies and bosses (0x3c bytes each) and 10 soldiers
// and machines (0x58), found by their name ("appearance" in the map's table). Both are copied here with room for the mods', which
// are found by their id, and the game's instructions that read them are pointed at the copies. So a map's own table can name an
// enemy of a mod like any of the game's, and the game loads its model and sound by itself.
// "appears" puts it in the game's maps too: where a monster is born (0x11362310) some of them take its look and numbers.
// What fires, explodes, glows or has another size is done here; how it walks and fights is the monster's it's made from ("base").
static const DWORD MP_SOLDIER_LOOKS = 0x11d0a058, MP_ZOMBIE_LOOK_BY_NAME = 0x113cc2d0, MP_SOLDIER_LOOK_BY_NAME = 0x11350510;
static const DWORD MP_MONSTER_BORN = 0x11362310, MP_MONSTER_MANAGER = 0x121842b0, MP_ZOMBIE_MAKER_VT = 0x117e4668, MP_SOLDIER_MAKER_VT = 0x11944738;
static const int CE_MAX = 96, CE_ROW = 0xf4;
static const int CE_EV_RENDERCOLOR = 0x168, CE_EV_RENDERFX = 0x174;
static const DWORD MP_MONSTER_PLAY = 0x11360920;                  // plays a sequence: (monster, sequence, from its start)
static const int SF_EV_SKIN = 0x120, SF_EV_BODY = 0x124; // (between solid, 0x11c, and sequence, 0x138)
static const int CE_PRIV_MIND = 0x1294, CE_MIND_ACTING = 0x1dc4; // until then it does nothing else with its body
struct CeUse { DWORD at; int off; }; // where an instruction has the table's address, and what it reads of a row
static const CeUse g_ceZombieUses[] = { { 0x113cc2e3, 0 }, { 0x113ce247, 0 }, { 0x113cc27f, 4 }, { 0x113cc2bf, 8 }, { 0x113cc29f, 0x14 }, { 0x113cc06f, 0x20 },
    { 0x113cbf5f, 0x24 }, { 0x113cc04f, 0x28 }, { 0x113cc02f, 0x2c }, { 0x113cc00f, 0x30 }, { 0x113cc0df, 0x34 }, { 0x113cc51f, 0x38 } };
static const CeUse g_ceSoldierUses[] = { { 0x11350523, 0 }, { 0x11350840, 0 }, { 0x113504d9, 4 }, { 0x11350508, 8 }, { 0x113504f8, 0x14 }, { 0x113503b9, 0x24 },
    { 0x11350189, 0x28 }, { 0x11350399, 0x2c }, { 0x11350379, 0x30 }, { 0x11350489, 0x34 } };
struct CeTable
{
    DWORD at;
    int count, size;
    const CeUse* uses;
    int nUses;
    DWORD byName, maker;
    unsigned char* copy;
};
static CeTable g_ceTables[2] = {
    { MP_ZOMBIE_LOOKS, 139, 0x3c, g_ceZombieUses, 12, MP_ZOMBIE_LOOK_BY_NAME, MP_ZOMBIE_MAKER_VT, nullptr },
    { MP_SOLDIER_LOOKS, 10, 0x58, g_ceSoldierUses, 10, MP_SOLDIER_LOOK_BY_NAME, MP_SOLDIER_MAKER_VT, nullptr },
};

enum CeMove { CE_IDLE, CE_WALK, CE_RUN, CE_ATTACK, CE_DIE, CE_FLINCH, CE_MOVES };
static const char* const g_ceMoveNames[CE_MOVES] = { "idle", "walk", "run", "attack", "die", "flinch" };

struct CeDef
{
    std::string id, name, mod, model, dieSound;
    std::string base = "zombi_origin";
    int soldier = 0, baseLook = 0; // the table its base is in, and where
    // what one that comes into the game's maps has (0: as the monster it comes instead of)
    float health = 0, healthTimes = 1, damage = 0, damageTimes = 1, speed = 0, speedTimes = 1, range = 0, interval = 0, armor = -1, money = -1;
    float scale = 1, wide = 0, tall = 0;
    bool glows = false;
    int glow[3] = { 255, 255, 255 };
    std::vector<std::string> moves[CE_MOVES]; // "animations"
    std::vector<int> skins;                   // "skin": one of them each time
    int body = 0;
    CsShotPtr shot, explode;
    float shotEvery = 3, shotRange = 900, shotDelay = 0;
    // "appears"
    float chance = 0;
    int most = 0;
    std::vector<std::string> maps, replaces;
    std::vector<int> modes;
    // of the map being played
    std::string map;                  // the one it was made ready for ("": none yet)
    std::string asked;                // the one whose own table named it
    bool ours = false;                // no_way_out.inl's, with a fight of its own
    bool gone = false, ready = false; // gone: no longer in any mod
    std::string head;                 // the model's own name and size, to know it by
    int seq[CE_MOVES] = {};
    std::vector<int> seqs[CE_MOVES];  // all those of "animations"
    float attackTime = 0;             // how long its attack's lasts
    std::map<std::string, int> labels;
};
static std::vector<CeDef> g_ceDefs; // (never reordered: a look's number is its place here)

struct CeLive { void* edict; void* priv; int def; float shotAt; void* aimed; float throwAt; }; // aimed: whom the shot on its way out ("shotDelay") is for
static std::vector<CeLive> g_ceLive;
struct CeLooked { float scale; int fx, mode; float amount; V3 color; int skin, body; };
static std::map<void*, CeLooked> g_ceTouched; // monsters are used again by the game: how each one was
static int g_ceForced = -1, g_ceForcedLeft = 0; // cw_give

static bool g_ceReadingOurs = false;
static void NwDefine(); // no_way_out.inl
static void NwPrecache(const CeDef& d, PrecacheFn model, PrecacheFn sound);
static void NwBorn(void* edict, void* priv, int def);

static const char* CeMapName()
{
    const char* map = g_pGlobals && *g_pGlobals ? String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)) : nullptr;
    return map ? map : "";
}

static int CeFind(const std::string& id)
{
    for (size_t i = 0; i < g_ceDefs.size(); i++)
        if (!g_ceDefs[i].gone && !_stricmp(g_ceDefs[i].id.c_str(), id.c_str()))
            return (int)i;
    return -1;
}

// ---- definitions
static bool CeBase(CeDef& d)
{
    for (int t = 0; t < 2; t++)
        for (int i = 0; g_ceTables[t].copy && i < g_ceTables[t].count; i++)
        {
            const char* n = *(const char**)(g_ceTables[t].copy + i * g_ceTables[t].size);
            if (n && !_stricmp(n, d.base.c_str()))
            {
                d.soldier = t;
                d.baseLook = i;
                return true;
            }
        }
    return false;
}

static void CeRead(const Jv& root, const std::string& mod)
{
    const Jv* list = root.get("enemies");
    if (!list || list->t != Jv::ARR)
        return;
    for (auto& j : list->a)
    {
        if (j.t != Jv::OBJ)
            continue;
        CeDef d;
        d.mod = mod;
        d.ours = g_ceReadingOurs;
        d.id = d.ours ? j.str("id") : ModId(j.str("id"));
        d.name = d.ours ? j.str("name") : ModName(j.str("name", j.str("id").c_str()));
        d.base = j.str("base", "zombi_origin");
        d.model = j.str("model");
        for (auto& c : d.model)
            if (c == '\\')
                c = '/';
        if (d.id.empty())
        {
            Log("custom enemies: one of %s has no id: left out", mod.c_str());
            continue;
        }
        if (!CeBase(d))
        {
            Log("custom enemies: '%s' of %s: the game has no monster '%s' to make it from: zombi_origin instead", d.id.c_str(), mod.c_str(), d.base.c_str());
            d.base = "zombi_origin";
            CeBase(d);
        }
        d.health = CsNum(j, "health", 0, 0, 100000000);
        d.healthTimes = CsNum(j, "healthTimes", 1, 0.01f, 1000);
        d.damage = CsNum(j, "damage", 0, 0, 30000);
        d.damageTimes = CsNum(j, "damageTimes", 1, 0, 100);
        d.speed = CsNum(j, "speed", 0, 0, 1000);
        d.speedTimes = CsNum(j, "speedTimes", 1, 0.1f, 5);
        d.range = CsNum(j, "range", 0, 0, 2000);
        d.interval = CsNum(j, "interval", 0, 0, 30);
        d.armor = CsNum(j, "armor", -1, -1, 1000000);
        d.money = CsNum(j, "money", -1, -1, 16000);
        d.scale = CsNum(j, "scale", 1, 0.2f, 5);
        if (const Jv* h = j.get("hull"))
            if (h->t == Jv::ARR && h->a.size() >= 2)
            {
                d.wide = (std::max)(0.0f, (std::min)(400.0f, (float)h->a[0].n));
                d.tall = (std::max)(0.0f, (std::min)(600.0f, (float)h->a[1].n));
            }
        if (const Jv* c = j.get("glow"))
            if (c->t == Jv::ARR && c->a.size() >= 3)
            {
                d.glows = true;
                for (int k = 0; k < 3; k++)
                    d.glow[k] = (std::max)(0, (std::min)(255, (int)c->a[k].n));
            }
        if (const Jv* a = j.get("animations"))
            for (int k = 0; k < CE_MOVES; k++)
                d.moves[k] = CwStrings(a->get(g_ceMoveNames[k]));
        d.dieSound = j.str("dieSound");
        d.shot = CsRead(j.get("shot"), d.id, 0);
        d.shotEvery = CsNum(j, "shotEvery", 3, 0.1f, 600);
        d.shotRange = CsNum(j, "shotRange", 900, 50, 8192);
        d.shotDelay = CsNum(j, "shotDelay", 0, 0, 5);
        if (const Jv* s = j.get("skin"))
        {
            if (s->t == Jv::ARR)
                for (auto& n : s->a)
                    d.skins.push_back((std::max)(0, (std::min)(255, (int)n.n)));
            else
                d.skins.push_back((int)CsNum(j, "skin", 0, 0, 255));
        }
        d.body = (int)CsNum(j, "body", 0, 0, 100000);
        d.explode = CsRead(j.get("explode"), d.id, 0);
        if (d.explode && d.explode->type != CS_PROJECTILE)
            d.explode = nullptr;
        if (const Jv* a = j.get("appears"))
            if (a->t == Jv::OBJ)
            {
                d.chance = CsNum(*a, "chance", 10, 0, 100);
                d.most = (int)CsNum(*a, "most", 0, 0, 200);
                d.maps = CwStrings(a->get("maps"));
                d.replaces = CwStrings(a->get("replaces"));
                for (auto& m : CwStrings(a->get("modes")))
                    d.modes.push_back(atoi(m.c_str()));
            }
        int old = CeFind(d.id);
        for (size_t i = 0; old < 0 && i < g_ceDefs.size(); i++) // its place from before: monsters may still have its number
            if (!_stricmp(g_ceDefs[i].id.c_str(), d.id.c_str()))
                old = (int)i;
        if (old >= 0)
        {
            if (!g_ceDefs[old].gone && g_ceDefs[old].mod != d.mod)
                Log("custom enemies: '%s' of %s replaces the one of %s", d.id.c_str(), mod.c_str(), g_ceDefs[old].mod.c_str());
            d.asked = g_ceDefs[old].asked;
            g_ceDefs[old] = d;
        }
        else if ((int)g_ceDefs.size() >= CE_MAX)
            Log("custom enemies: '%s' of %s left out, there are %d already", d.id.c_str(), mod.c_str(), CE_MAX);
        else
            g_ceDefs.push_back(d);
    }
}

static void CeClear()
{
    for (auto& d : g_ceDefs)
        d.gone = true;
}

// ---- the model: its animations and where its feet are
static bool CeReadModel(CeDef& d, float& feet, float& top)
{
    std::string m;
    if (!GameFileRead(d.model.c_str(), m) || m.size() < 244 || memcmp(m.data(), "IDST", 4))
        return false;
    int count = *(const int*)(m.data() + 164), at = *(const int*)(m.data() + 168);
    if (count < 1 || at <= 0)
        return false;
    d.head.assign(m.data() + 8, 68); // its name inside and its length
    d.labels.clear();
    std::vector<std::string> names;
    std::vector<int> boxes;
    std::vector<float> lasts;
    for (int i = 0; i < count && i < 1024 && (size_t)at + (i + 1) * 176 <= m.size(); i++)
    {
        char label[33] = {};
        memcpy(label, m.data() + at + i * 176, 32);
        _strlwr_s(label);
        names.push_back(label);
        boxes.push_back(at + i * 176 + 96);
        lasts.push_back(*(const int*)(m.data() + at + i * 176 + 56) / (std::max)(1.0f, *(const float*)(m.data() + at + i * 176 + 32)));
        d.labels.emplace(label, i);
    }
    if (names.empty())
        return false;
    auto named = [&](const std::vector<std::string>& want) {
        std::vector<int> found;
        for (auto n : want)
        {
            for (auto& c : n)
                c = (char)tolower((unsigned char)c);
            auto it = d.labels.find(n);
            if (it != d.labels.end())
                found.push_back(it->second);
            else
                Log("custom enemies: '%s': %s has no animation '%s'", d.id.c_str(), d.model.c_str(), n.c_str());
        }
        return found;
    };
    // what each move is called in most models: the game's, Half-Life's, the players'
    static const std::vector<const char*> like[CE_MOVES] = { { "zbs_idle", "idle", "stand" }, { "zbs_walk", "walk", "move", "run" }, { "zbs_run", "run", "walk", "move" },
        { "zbs_attack", "ref_shoot_knife", "attack", "shoot", "melee", "bite", "slash", "claw", "skill" }, { "death", "die", "dead", "gutshot" }, { "flinch", "pain" } };
    for (int k = 0; k < CE_MOVES; k++)
    {
        d.seqs[k] = named(d.moves[k]);
        d.seq[k] = d.seqs[k].empty() ? -1 : d.seqs[k][0];
        for (size_t w = 0; d.seq[k] < 0 && w < like[k].size(); w++)
            for (size_t i = 0; d.seq[k] < 0 && i < names.size(); i++)
                if (names[i].find(like[k][w]) != std::string::npos && names[i].find("crouch") == std::string::npos)
                    d.seq[k] = (int)i;
    }
    int still = (std::max)(0, d.seq[CE_IDLE]);
    d.attackTime = d.seq[CE_ATTACK] >= 0 ? (std::min)(2.0f, lasts[d.seq[CE_ATTACK]]) : 0;
    for (int& s : d.seq)
        if (s < 0)
            s = still;
    const float* box = (const float*)(m.data() + boxes[still]);
    feet = box[2];
    top = box[5];
    return true;
}

// its rows in both tables (in the other one it's like a common monster of that table, with its model)
static void CeFill(int i, float feet)
{
    CeDef& d = g_ceDefs[i];
    for (int t = 0; t < 2; t++)
    {
        CeTable& T = g_ceTables[t];
        if (!T.copy)
            continue;
        unsigned char* row = T.copy + (T.count + i) * T.size;
        memcpy(row, T.copy + (d.soldier == t ? d.baseLook : 1) * T.size, T.size);
        ((const char**)row)[0] = CwIntern(d.id);
        ((const char**)row)[1] = CwIntern(d.model);
        float* box = (float*)(row + 8);
        // a model whose feet are at its origin (Half-Life's) would float with a box that goes 36 units under it, and the other
        // way round it would be buried
        float tall = d.tall > 0 ? d.tall : (box[5] - box[2]) * d.scale, wide = d.wide > 0 ? d.wide : (box[3] - box[0]) * d.scale;
        if (tall <= 0)
            tall = 72 * d.scale;
        if (wide <= 0)
            wide = 32 * d.scale;
        if (fabsf(feet - box[2]) > 6) // (a few units: the pose, or a foot in the floor)
            box[2] = (std::max)(-80.0f, (std::min)(0.0f, floorf(feet + 0.5f)));
        box[2] *= d.scale;
        box[5] = box[2] + tall;
        box[0] = box[1] = -wide / 2;
        box[3] = box[4] = wide / 2;
        if (t == 0 && !d.dieSound.empty())
            ((const char**)row)[12] = CwIntern(d.dieSound);
    }
}

// for the map being played: its files looked at once, false when it can't be on it
static bool CeReady(int i)
{
    CeDef& d = g_ceDefs[i];
    const char* map = CeMapName();
    if (d.gone)
        return false;
    if (d.map == map)
        return d.ready;
    d.map = map;
    d.ready = false;
    if (d.model.empty()) // (only other numbers, a glow, a shot: the look of its base)
        d.model = *(const char**)(g_ceTables[d.soldier].copy + d.baseLook * g_ceTables[d.soldier].size + 4);
    float feet = -36, top = 36;
    if (!GameFileExists(d.model.c_str()) || !CeReadModel(d, feet, top))
    {
        Log("custom enemies: '%s' (%s): %s isn't in the game's files or isn't a model: not on this map", d.id.c_str(), d.mod.c_str(), d.model.c_str());
        return false;
    }
    if (!d.dieSound.empty() && !GameFileExists(("sound/" + d.dieSound).c_str()))
    {
        Log("custom enemies: '%s': sound/%s isn't in the game's files", d.id.c_str(), d.dieSound.c_str());
        d.dieSound.clear();
    }
    CeFill(i, d.ours ? 0 : feet);
    d.ready = true;
    Log("custom enemies: '%s' (%s, %s) ready: made from %s, animations idle %d walk %d run %d attack %d die %d, feet at %.0f", d.id.c_str(), d.name.c_str(),
        d.mod.c_str(), d.base.c_str(), d.seq[CE_IDLE], d.seq[CE_WALK], d.seq[CE_RUN], d.seq[CE_ATTACK], d.seq[CE_DIE], feet);
    return true;
}

static void CeLoadFiles(CeDef& d, PrecacheFn model, PrecacheFn sound, bool check)
{
    model(CwIntern(d.model));
    if (d.ours)
        NwPrecache(d, model, sound);
    if (!d.dieSound.empty())
        sound(CwIntern(d.dieSound));
    if (d.shot && !CsPrecache(d.shot.get(), d.id, model, sound, check))
        d.shot = nullptr;
    if (d.explode && !CsPrecache(d.explode.get(), d.id, model, sound, check))
        d.explode = nullptr;
}

// from the map's precache: those that come into the game's maps (a map's own table asks for its own by name)
static bool CeOnMap(const CeDef& d, const char* map)
{
    if (d.chance <= 0 || d.gone)
        return false;
    CwDef maps;
    maps.maps = d.maps;
    return CwMapMatches(maps, map);
}

static void CePrecache(PrecacheFn model, PrecacheFn sound, const char* map, bool again)
{
    if (g_ceDefs.empty() || !map || !g_ceTables[0].copy)
        return;
    if (!again)
    {
        g_ceLive.clear();
        g_ceTouched.clear();
        g_ceForcedLeft = 0;
    }
    std::string table = std::string("maps/zbs_zt_") + map + ".cso";
    for (auto& c : table)
        c = (char)tolower((unsigned char)c);
    bool monsters = GameFileExists(table.c_str());
    int n = 0;
    for (size_t i = 0; i < g_ceDefs.size(); i++)
    {
        CeDef& d = g_ceDefs[i];
        // (named by the map's own table, which may be read before the mods are read again)
        if (again ? d.map != map || !d.ready : d.gone || (d.asked != map && !(monsters && CeOnMap(d, map))) || !CeReady((int)i))
            continue;
        CeLoadFiles(d, model, sound, !again);
        n++;
    }
    if (!again)
        Log("custom enemies: %d on %s%s", n, map, monsters ? "" : " (it has no table of monsters)");
}

// ---- a look by its name
static void CeReadMods(); // custom_weapons.inl's folders, only their enemies
static int CeLook(const char* name)
{
    if (!name || !*name || !Readable(name, 1) || strlen(name) > 60)
        return -1;
    std::string id = ModId(name);
    int d = CeFind(name); // (no_way_out.inl's have the game's names)
    if (d < 0)
        d = CeFind(id);
    static std::string readFor;
    if (d < 0 && readFor != CeMapName()) // the map's table is read before the mods are
    {
        readFor = CeMapName();
        CeReadMods();
        d = CeFind(name);
        if (d < 0)
            d = CeFind(id);
    }
    if (d < 0)
        return -1;
    bool first = g_ceDefs[d].map != CeMapName();
    g_ceDefs[d].asked = CeMapName();
    if (!CeReady(d))
        return -2 - d;
    if (first) // (the game asks for them while it loads the map's models)
    {
        void** eng = (void**)(MP_ENGFUNCS + g_mpDelta);
        CeLoadFiles(g_ceDefs[d], (PrecacheFn)eng[1], (PrecacheFn)eng[2], true);
    }
    return d;
}

typedef int(__fastcall* CeByNameFn)(void* self, void* edx, const char* name);
static CeByNameFn g_ceByName[2] = {};
static int CeByName(int t, void* self, const char* name)
{
    int look = g_ceByName[t](self, nullptr, name);
    if ((short)look >= 0)
        return look;
    int d = -1;
    __try
    {
        d = CeLook(name);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("custom enemies: exception 0x%08lX looking for '%s'", GetExceptionCode(), name ? name : "");
    }
    if (d >= 0)
        return g_ceTables[t].count + d;
    if (d < -1) // its model is missing: the monster it's made from
        return g_ceDefs[-2 - d].soldier == t ? g_ceDefs[-2 - d].baseLook : 1;
    static int told = 0;
    if (told++ < 20)
        Log("custom enemies: neither the game nor the mods have a monster '%s' (the map's table, \"appearance\")", name ? name : "");
    return look;
}
static int __fastcall CeZombieByName(void* self, void*, const char* name) { return CeByName(0, self, name); }
static int __fastcall CeSoldierByName(void* self, void*, const char* name) { return CeByName(1, self, name); }

// ---- its animations: the game asks for them by the names its own zombies have (HookedLookupSequence, attack_on_titan.inl)
static int CeSequence(void* studio, const char* label, int seq)
{
    if (g_ceDefs.empty() || !studio || !label || !Readable((char*)studio + 8, 72))
        return seq;
    for (auto& d : g_ceDefs)
    {
        if (!d.ready || d.head.size() != 68 || memcmp(d.head.data(), (char*)studio + 8, 68))
            continue;
        std::string s = label;
        for (auto& c : s)
            c = (char)tolower((unsigned char)c);
        auto has = [&](const char* w) { return s.find(w) != std::string::npos; };
        CeMove k = has("death") || has("die") || has("gutshot") ? CE_DIE : has("flinch") ? CE_FLINCH
                   : has("attack") || has("shoot") || has("skill") || has("reload") || has("throw") ? CE_ATTACK
                   : has("run") || has("jump") ? CE_RUN : has("walk") || has("climb") || has("forward") || has("right") || has("left") ? CE_WALK : CE_IDLE;
        if (d.seqs[k].size() > 1) // (each monster asks when it's born: they don't all move alike)
            return d.seqs[k][rand() % d.seqs[k].size()];
        return seq < 0 || !d.moves[k].empty() ? d.seq[k] : seq;
    }
    return seq;
}

// ---- where a monster is born
typedef int(__fastcall* CeBornFn)(void* mgr, void* edx, int side, int id, unsigned char* row, int spawn, float* origin, float* angles, int c, int more);
static CeBornFn g_ceBorn = nullptr;

static int CeAlive(int def)
{
    int n = 0;
    for (auto& l : g_ceLive)
        n += l.def == def;
    return n;
}

// the one that comes instead of this monster of the game's (-1: none)
static int CeChosen(const unsigned char* row, int t)
{
    CeTable& T = g_ceTables[t];
    int look = *(const short*)(row + 4), kind = *(const char*)(row + 0x1c), skill = *(const short*)(row + 0x1e);
    if (look < 0 || look >= T.count || skill >= 1000)
        return -1; // a mod's already, or a boss with a fight of its own
    const char* name = *(const char**)(T.copy + look * T.size);
    if (g_ceForcedLeft > 0 && g_ceForced >= 0 && g_ceForced < (int)g_ceDefs.size() && g_ceDefs[g_ceForced].ready)
    {
        g_ceForcedLeft--;
        return g_ceForced;
    }
    bool common = kind == 0 && (t ? !_strnicmp(name, "bot_", 4) : strstr(name, "_host") || strstr(name, "_origin"));
    const char* map = CeMapName();
    int mode = GameMode(), n = (int)g_ceDefs.size(), from = n ? rand() % n : 0;
    for (int k = 0; k < n; k++)
    {
        int i = (from + k) % n;
        CeDef& d = g_ceDefs[i];
        if (!d.ready || d.map != map || !CeOnMap(d, map) || (d.modes.empty() ? d.soldier != t : std::find(d.modes.begin(), d.modes.end(), mode) == d.modes.end()))
            continue;
        if (d.replaces.empty() ? !common : std::none_of(d.replaces.begin(), d.replaces.end(), [&](const std::string& r) { return !_stricmp(r.c_str(), name); }))
            continue;
        if (rand() % 10000 < (int)(d.chance * 100) && (!d.most || CeAlive(i) < d.most))
            return i;
    }
    return -1;
}

// the monster's line of the table with the enemy's look and numbers. The monster keeps it while it lives: the copies stay
static unsigned char* CeRowOf(unsigned char* row, int def, int t)
{
    static std::map<std::pair<void*, int>, unsigned char*> rows;
    unsigned char*& own = rows[{ row, def }];
    if (!own)
        own = (unsigned char*)calloc(1, CE_ROW + 16);
    memcpy(own, row, CE_ROW);
    const CeDef& d = g_ceDefs[def];
    auto put16 = [&](int at, float v) { *(short*)(own + at) = (short)(std::max)(0.0f, (std::min)(32000.0f, v)); };
    *(short*)(own + 4) = (short)(g_ceTables[t].count + def);
    put16(6, d.damage > 0 ? d.damage : *(short*)(row + 6) * d.damageTimes);
    if (d.range > 0)
        put16(8, d.range);
    if (d.interval > 0)
        *(float*)(own + 0xc) = d.interval;
    *(int*)(own + 0x10) = (int)(std::max)(1.0f, (std::min)(1e9f, d.health > 0 ? d.health : *(int*)(row + 0x10) * d.healthTimes));
    if (d.armor >= 0)
        *(int*)(own + 0x14) = (int)d.armor;
    put16(0x18, d.speed > 0 ? d.speed : *(short*)(row + 0x18) * d.speedTimes);
    if (d.money >= 0)
        put16(0x1a, d.money);
    return own;
}

static int CeBefore(void* mgr, unsigned char*& row)
{
    if (g_ceDefs.empty() || !Readable(row, CE_ROW) || !Readable((char*)mgr + 0x136c, 4))
        return -1;
    void** maker = *(void***)((char*)mgr + 0x136c);
    DWORD vt = Readable(maker, 4) ? (DWORD)*maker - g_mpDelta : 0;
    int t = vt == g_ceTables[0].maker ? 0 : vt == g_ceTables[1].maker ? 1 : -1;
    if (t < 0 || !g_ceTables[t].copy)
        return -1;
    int look = *(short*)(row + 4) - g_ceTables[t].count;
    if (look >= 0)
        return look < (int)g_ceDefs.size() ? look : -1; // named by the map's table: its numbers are the table's
    int def = CeChosen(row, t);
    if (def >= 0)
        row = CeRowOf(row, def, t);
    return def;
}

static void CeAfter(void* monster, int def)
{
    unsigned char* v = Readable(monster, 12) ? *(unsigned char**)((char*)monster + 8) : nullptr;
    void* e = v && Readable(v, EV_CONTAINING_ENTITY + 4) ? *(void**)(v + EV_CONTAINING_ENTITY) : nullptr;
    if (!e)
        return;
    g_ceLive.erase(std::remove_if(g_ceLive.begin(), g_ceLive.end(), [&](const CeLive& l) { return l.edict == e; }), g_ceLive.end());
    auto was = g_ceTouched.find(monster);
    if (was != g_ceTouched.end()) // as it was before it was a mod's
    {
        const CeLooked& o = was->second;
        F<float>(v, SF_EV_SCALE) = o.scale;
        F<int>(v, CE_EV_RENDERFX) = o.fx;
        F<int>(v, SF_EV_RENDERMODE) = o.mode;
        F<float>(v, SF_EV_RENDERAMT) = o.amount;
        F<V3>(v, CE_EV_RENDERCOLOR) = o.color;
        F<int>(v, SF_EV_SKIN) = o.skin;
        F<int>(v, SF_EV_BODY) = o.body;
        g_ceTouched.erase(was);
    }
    if (def < 0)
        return;
    const CeDef& d = g_ceDefs[def];
    if (d.ours)
        NwBorn(e, monster, def);
    if (d.scale != 1 || d.glows || !d.skins.empty() || d.body)
    {
        g_ceTouched[monster] = { F<float>(v, SF_EV_SCALE), F<int>(v, CE_EV_RENDERFX), F<int>(v, SF_EV_RENDERMODE), F<float>(v, SF_EV_RENDERAMT), F<V3>(v, CE_EV_RENDERCOLOR),
            F<int>(v, SF_EV_SKIN), F<int>(v, SF_EV_BODY) };
        if (!d.skins.empty())
            F<int>(v, SF_EV_SKIN) = d.skins[rand() % d.skins.size()];
        if (d.body)
            F<int>(v, SF_EV_BODY) = d.body;
        if (d.scale != 1)
            F<float>(v, SF_EV_SCALE) = d.scale;
        if (d.glows)
        {
            F<int>(v, CE_EV_RENDERFX) = 19; // kRenderFxGlowShell
            F<int>(v, SF_EV_RENDERMODE) = 0;
            F<float>(v, SF_EV_RENDERAMT) = 12;
            F<V3>(v, CE_EV_RENDERCOLOR) = { (float)d.glow[0], (float)d.glow[1], (float)d.glow[2] };
        }
    }
    g_ceLive.push_back({ e, monster, def, Now() + 1 + SgRand(0, d.shotEvery), nullptr, 0 });
    static int told = 0;
    if (told++ < 20)
        Log("custom enemies: a '%s' is born, health %.0f", d.id.c_str(), F<float>(v, EV_HEALTH));
}

static void BbBorn(unsigned char* row); // modes/big_battle.inl
static void BbCameOut(int monster);
static int __fastcall HookedMonsterBorn(void* mgr, void*, int side, int id, unsigned char* row, int spawn, float* origin, float* angles, int c, int more)
{
    int def = -1;
    unsigned char* used = row;
    __try
    {
        def = CeBefore(mgr, used);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        def = -1;
        used = row;
    }
    BbBorn(used);
    int monster = g_ceBorn(mgr, nullptr, side, id, used, spawn, origin, angles, c, more);
    BbCameOut(monster);
    __try
    {
        if (monster && (def >= 0 || !g_ceTouched.empty() || !g_ceLive.empty()))
            CeAfter((void*)monster, def);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("custom enemies: exception 0x%08lX with a monster just born (ignored)", GetExceptionCode());
    }
    return monster;
}

// ---- what they do
struct CeFire { void* victim; void* priv; void* owner; void* ownerPriv; float damage, every, next, until; };
static std::vector<CeFire> g_ceFires;
static void CeBurnFor(void* owner, void* victim, float damage, float every, float seconds) // custom_shots.inl: a monster's shot burns
{
    for (auto& f : g_ceFires)
        if (f.victim == victim)
        {
            f.until = Now() + seconds;
            f.damage = (std::max)(f.damage, damage);
            return;
        }
    g_ceFires.push_back({ victim, PrivateOf(victim), owner, PrivateOf(owner), damage, every, Now() + every, Now() + seconds });
}

// the movement of its attack, while it throws something
static void CeGesture(const CeLive& l, const CeDef& d, float now)
{
    typedef void(__fastcall* PlayFn)(void* monster, void* edx, int seq, char fromStart);
    static const unsigned char head[] = { 0x55, 0x8b, 0xec, 0x8b, 0x45, 0x08, 0x56, 0x8b, 0xf1, 0x83, 0xf8, 0xfd };
    void* play = (void*)(MP_MONSTER_PLAY + g_mpDelta);
    if (d.seq[CE_ATTACK] < 0 || d.attackTime <= 0 || d.shotEvery < d.attackTime || d.ours || !Readable(play, sizeof(head)) || memcmp(play, head, sizeof(head)))
        return;
    char* mind = Readable((char*)l.priv + CE_PRIV_MIND, 4) ? *(char**)((char*)l.priv + CE_PRIV_MIND) : nullptr;
    if (!mind || !Readable(mind + CE_MIND_ACTING, 4) || *(float*)(mind + CE_MIND_ACTING) > now) // (it's hitting somebody)
        return;
    const std::vector<int>& all = d.seqs[CE_ATTACK];
    ((PlayFn)play)(l.priv, nullptr, all.empty() ? d.seq[CE_ATTACK] : all[rand() % all.size()], 1);
    *(float*)(mind + CE_MIND_ACTING) = now + d.attackTime;
}

static void CeFrame()
{
    static int level = -1;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        g_ceFires.clear();
    }
    if ((g_ceLive.empty() && g_ceFires.empty()) || !g_pGlobals || !*g_pGlobals)
        return;
    float now = Now();
    for (size_t i = 0; i < g_ceFires.size();)
    {
        CeFire& f = g_ceFires[i];
        bool there = now < f.until && now > f.next - 60 && SfLive(f.victim) && PrivateOf(f.victim) == f.priv && *(int*)f.owner == 0 && PrivateOf(f.owner) == f.ownerPriv;
        if (there && now >= f.next)
        {
            f.next = now + f.every;
            CwTakeDamage(f.priv, Vars(f.owner), f.damage);
        }
        if (there)
            i++;
        else
            g_ceFires.erase(g_ceFires.begin() + i);
    }
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = (std::min)(64, *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS));
    std::vector<CeLive> all;
    all.swap(g_ceLive);
    for (auto& l : all)
    {
        if (l.def >= (int)g_ceDefs.size() || *(int*)l.edict || PrivateOf(l.edict) != l.priv)
            continue;
        const CeDef& d = g_ceDefs[l.def];
        if (!Alive(l.edict))
        {
            if (d.explode)
            {
                CsShotPtr s = d.explode;
                CsBurst(l.edict, s, Center(l.edict), V3{ 0, 0, 1 }, nullptr, true);
            }
            continue;
        }
        V3 eye = Center(l.edict);
        eye.z += (F<float>(Vars(l.edict), EV_ABSMAX + 8) - eye.z) * 0.6f;
        auto fire = [&](void* at) {
            V3 to = Center(at) - eye;
            CsFire(l.edict, d.shot, eye, to * (1.0f / (std::max)(1.0f, Len(to))), true);
            CwSound(l.edict, d.shot->sounds);
        };
        if (l.aimed && (now >= l.throwAt || now < l.throwAt - 10))
        {
            if (d.shot && !*(int*)l.aimed && PrivateOf(l.aimed) && SfLive(l.aimed))
                fire(l.aimed);
            l.aimed = nullptr;
        }
        if (d.shot && !l.aimed && (now >= l.shotAt || now < l.shotAt - 700))
        {
            l.shotAt = now + 0.35f; // nobody in sight: again soon
            void* best = nullptr;
            float near_ = d.shotRange;
            for (int i = 1; entOf && i <= maxClients; i++)
            {
                void* e = entOf(i);
                if (!e || *(int*)e || !PrivateOf(e) || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || (F<int>(Vars(e), EV_FLAGS) & FL_NOTARGET) || !SfLive(e))
                    continue;
                float far_ = Len(Center(e) - eye);
                TraceResult tr;
                if (far_ < near_ && (Trace(eye, Center(e), l.edict, 0, tr) || tr.pHit == e))
                {
                    best = e;
                    near_ = far_;
                }
            }
            if (best)
            {
                CeGesture(l, d, now);
                if (d.shotDelay > 0)
                {
                    l.aimed = best;
                    l.throwAt = now + d.shotDelay;
                }
                else
                    fire(best);
                l.shotAt = now + d.shotEvery * SgRand(0.85f, 1.15f);
            }
        }
        g_ceLive.push_back(l);
    }
}

static void SafeCeFrame()
{
    __try
    {
        CeFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_cgOwnDamage = false;
        g_csNow = nullptr;
        static int faults = 0;
        if (faults++ < 5)
            Log("custom enemies: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}

// ---- console
static bool CeConsoleList()
{
    bool any = false;
    for (auto& d : g_ceDefs)
        if (!d.gone)
        {
            any = true;
            Con("  %-16s %-24s %-20s enemy, %s\n", d.id.c_str(), d.name.c_str(), d.mod.c_str(), d.ready && d.map == CeMapName() ? "on this map" : "not on this map");
        }
    return any;
}
static bool CeConsoleGive(const char* id) // to try one: the next monsters are it
{
    int d = CeFind(ModId(id));
    if (d < 0)
        return false;
    if (!g_ceDefs[d].ready || g_ceDefs[d].map != CeMapName())
        Con("cw_give: '%s' isn't on this map (\"appears\", or its model is missing)\n", id);
    else
    {
        g_ceForced = d;
        g_ceForcedLeft = 5;
        Con("cw_give: the next 5 monsters will be '%s'\n", g_ceDefs[d].name.c_str());
    }
    return true;
}

// ---- mp.dll loaded
static void InstallCustomEnemies(DWORD delta) // (after AotPatchAppearances, which writes in the game's own table)
{
    for (int t = 0; t < 2; t++)
    {
        CeTable& T = g_ceTables[t];
        unsigned char* own = (unsigned char*)(T.at + delta);
        int fine = Readable(own, T.count * T.size) ? 0 : 1;
        bool done = true;
        for (int k = 0; k < T.nUses; k++)
        {
            DWORD at = *(DWORD*)(T.uses[k].at + delta);
            fine += at != T.at + delta + T.uses[k].off && !(T.copy && at == (DWORD)T.copy + T.uses[k].off);
            done &= T.copy && at == (DWORD)T.copy + T.uses[k].off;
        }
        if (fine)
        {
            Log("custom enemies: mp.dll isn't the expected one (table %d): mods' enemies left out", t);
            continue;
        }
        if (!T.copy) // (the game's search by name keeps its own size: a mod's is found by CeByName)
            T.copy = (unsigned char*)calloc(T.count + CE_MAX, T.size);
        if (!T.copy)
            continue;
        memcpy(T.copy, own, T.count * T.size);
        for (int i = 0; i < CE_MAX; i++) // (none has garbage, whatever number is asked for)
            memcpy(T.copy + (T.count + i) * T.size, own + T.size, T.size);
        for (auto& d : g_ceDefs)
            d.map.clear();
        for (int k = 0; !done && k < T.nUses; k++)
        {
            DWORD* at = (DWORD*)(T.uses[k].at + delta), old;
            if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old))
                continue;
            *at = (DWORD)T.copy + T.uses[k].off;
            VirtualProtect(at, 4, old, &old);
        }
        FlushInstructionCache(GetCurrentProcess(), own, 4);
        const unsigned char byName[] = { 0x55, 0x8b, 0xec, 0x53, 0x8b, 0x5d, 0x08 };
        if (void* was = DetourChecked(T.byName, byName, sizeof(byName), t ? (void*)CeSoldierByName : (void*)CeZombieByName, "custom enemies, looks"))
            g_ceByName[t] = (CeByNameFn)was;
    }
    const unsigned char born[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    if (void* was = DetourChecked(MP_MONSTER_BORN, born, sizeof(born), (void*)HookedMonsterBorn, "custom enemies, births"))
        g_ceBorn = (CeBornFn)was;
    Log("custom enemies: looks %s/%s, births %s", g_ceByName[0] ? "zombies" : "-", g_ceByName[1] ? "soldiers" : "-", g_ceBorn ? "hooked" : "left as they are");
}
