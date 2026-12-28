// ---------------------------------------------------------------- custom weapons (mods)
// Weapons of our own, defined by data (a mod's mod.json), played entirely by botassist on the server. The game can only
// hold weapons of the classes it has, so each custom weapon rides on one of them, its "carrier" (phase 1: the knife,
// weapon_knife in the melee slot). Nothing of the game is taken over: no item number, no knife row, no class changes
// for anyone else; the carrier is the plain standard knife, bought for that player (item 161), and botassist knows
// which players' knives are custom ones. While the carrier is in hand:
//   - its own attacks and idle are held back (next primary +0x134, next secondary +0x13c, weapon idle +0x144, all
//     relative to WeaponTimeBase 0x10657cf0 = 0: the knife helper's PrimaryAttack 0x110af2c0 and WeaponIdle 0x110af1e0
//     set them, and the client's prediction of the knife gets the same numbers), so neither the server nor the client
//     plays the knife's moves;
//   - it wears the custom weapon's models (pev viewmodel 0xcc, weaponmodel 0xd0);
//   - botassist reads the player's buttons (pev +0x1a4) and plays the weapon: the animations by their names in the
//     view model (read from the .mdl through the game's file system; numbers work too), sent with the game's
//     SendWeaponAnim (0x1152d030, skiplocal 0: knife_fixes.inl), the player's attack animation (vfunc 0x22c, 5), the
//     sounds (EmitSound 0x114fe930), the hit (lines from the eye; CBaseEntity::TakeDamage, vtable +0x44, so the game's
//     rules, weapon_balance.inl and the modes' damage rules all see it), blood or sparks.
// Mods: <game>\Bin\botassist_mods\<mod>\mod.json (the ones shipped with the mod) and <game>\Mods\<mod>\mod.json (the
// player's own), read again at each map (a later mod's weapon with the same id replaces an earlier one). The format is
// in mods/README.md. A weapon is only used on a map its files were precached for (an unprecached model stops the
// server): its "maps" list, or every map; a weapon whose files the game doesn't have is left out.
// The guns are in custom_guns.inl, what they can fire in custom_shots.inl, characters, accessories and pets in custom_looks.inl.
// Phase 1 (2026-11-29): melee weapons on the knife; the Snap Blade (mods/attack_on_titan) is the first, every human's
// weapon in Attack on Titan (modes/attack_on_titan.inl). Console: cw_list, cw_give <id> (for testing in any mode).
// Untested in game.
static const int CW_WPN_NEXT_PRIMARY = 0x134, CW_WPN_NEXT_SECONDARY = 0x13c, CW_WPN_IDLE = 0x144;
static const int CW_EV_VIEWMODEL = 0xcc, CW_EV_BUTTON = 0x1a4, CW_IN_ATTACK2 = 0x800, CW_KNIFE_SLOT = 0xfb8 + 16 * 3;
static const int CW_DMG_SLASH = 4, CW_BUYS = 3, CW_DRAW_TRIES = 4;

// ---- a small JSON reader (objects, arrays, strings, numbers, true/false/null)
struct Jv
{
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } t = NUL;
    double n = 0;
    bool b = false;
    std::string s;
    std::vector<Jv> a;
    std::vector<std::pair<std::string, Jv>> o;
    const Jv* get(const char* k) const
    {
        if (t != OBJ)
            return nullptr;
        for (auto& kv : o)
            if (kv.first == k)
                return &kv.second;
        return nullptr;
    }
    double num(const char* k, double def) const
    {
        const Jv* v = get(k);
        return v && v->t == NUM ? v->n : def;
    }
    std::string str(const char* k, const char* def = "") const
    {
        const Jv* v = get(k);
        return v && v->t == STR ? v->s : def;
    }
};

static void JvSpace(const char*& p, const char* e)
{
    while (p < e)
    {
        if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
            p++;
        else if (p + 1 < e && p[0] == '/' && p[1] == '/') // comments, for people writing mods by hand
            while (p < e && *p != '\n')
                p++;
        else
            break;
    }
}

static bool JvString(const char*& p, const char* e, std::string& out)
{
    if (p >= e || *p != '"')
        return false;
    p++;
    while (p < e && *p != '"')
    {
        char c = *p++;
        if (c != '\\')
        {
            out += c;
            continue;
        }
        if (p >= e)
            return false;
        c = *p++;
        switch (c)
        {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u':
        {
            if (e - p < 4)
                return false;
            unsigned cp = (unsigned)strtoul(std::string(p, 4).c_str(), nullptr, 16);
            p += 4;
            if (cp < 0x80)
                out += (char)cp;
            else if (cp < 0x800)
                out += (char)(0xc0 | (cp >> 6)), out += (char)(0x80 | (cp & 0x3f));
            else
                out += (char)(0xe0 | (cp >> 12)), out += (char)(0x80 | ((cp >> 6) & 0x3f)), out += (char)(0x80 | (cp & 0x3f));
            break;
        }
        default: out += c; break; // \" \\ \/
        }
    }
    if (p >= e)
        return false;
    p++;
    return true;
}

static bool JvParse(const char*& p, const char* e, Jv& v, int depth)
{
    JvSpace(p, e);
    if (p >= e || depth > 32)
        return false;
    if (*p == '{')
    {
        v.t = Jv::OBJ;
        p++;
        JvSpace(p, e);
        if (p < e && *p == '}')
            return ++p, true;
        for (;;)
        {
            std::string k;
            JvSpace(p, e);
            if (!JvString(p, e, k))
                return false;
            JvSpace(p, e);
            if (p >= e || *p++ != ':')
                return false;
            v.o.emplace_back(k, Jv());
            if (!JvParse(p, e, v.o.back().second, depth + 1))
                return false;
            JvSpace(p, e);
            if (p < e && *p == ',')
            {
                p++;
                JvSpace(p, e);
                if (p < e && *p == '}') // a trailing comma
                    return ++p, true;
                continue;
            }
            return p < e && *p++ == '}';
        }
    }
    if (*p == '[')
    {
        v.t = Jv::ARR;
        p++;
        JvSpace(p, e);
        if (p < e && *p == ']')
            return ++p, true;
        for (;;)
        {
            v.a.emplace_back();
            if (!JvParse(p, e, v.a.back(), depth + 1))
                return false;
            JvSpace(p, e);
            if (p < e && *p == ',')
            {
                p++;
                JvSpace(p, e);
                if (p < e && *p == ']')
                    return ++p, true;
                continue;
            }
            return p < e && *p++ == ']';
        }
    }
    if (*p == '"')
    {
        v.t = Jv::STR;
        return JvString(p, e, v.s);
    }
    if (e - p >= 4 && !strncmp(p, "true", 4))
        return v.t = Jv::BOOL, v.b = true, p += 4, true;
    if (e - p >= 5 && !strncmp(p, "false", 5))
        return v.t = Jv::BOOL, v.b = false, p += 5, true;
    if (e - p >= 4 && !strncmp(p, "null", 4))
        return v.t = Jv::NUL, p += 4, true;
    char* end = nullptr;
    std::string num(p, (std::min)((size_t)(e - p), (size_t)64));
    v.n = strtod(num.c_str(), &end);
    if (end == num.c_str())
        return false;
    v.t = Jv::NUM;
    p += end - num.c_str();
    return true;
}

// ---- definitions
// One move of an attack: an animation, how long it lasts before the next attack can start, the moments its blade
// cuts (each one a hit), and its damage (the attack's when not given).
struct CwMove
{
    std::string animName; // a name or a number, as written
    int anim = -1;        // resolved for this map
    float duration = 0.5f, damage = -1;
    std::vector<float> hits;
    std::vector<std::string> sound; // played as the move starts (its whoosh peaks at the cut), when given
    std::string endName;  // back to the pose it stands in, when no other move comes after
    int end = -1;
};

// An attack: its moves taken in turns ("moves"; or "animations" with one "rate" and "hitDelay" for all), and other
// moves while the player goes at least "fast.speed" units/s (the Snap Blade's spinning cut when flying on the gear).
struct CwAttack
{
    bool on = false;
    float damage = 0, range = 0, spread = 0, fastSpeed = 0;
    float scenarioDamage = -1; // instead of zombieDamage in the scenarios
    float zombieDamage = -1, area = 0, push = 0; // -1: the same; area: everyone this near is cut too
    float angle = 360; // of "area": only in front, this wide
    float anglePower = 0, effectSeconds = 0.7f; // custom_powers.inl: wider with each stage of its "power"; how long its light is seen
    std::vector<std::string> effects;           // the models of its light, one for each stage
    std::vector<CwMove> moves, fastMoves;
    std::vector<std::string> swing, miss, hit, hitWall;
};

struct CsShot; // custom_shots.inl
struct CfGauge // by the crosshair (custom_effects.inl)
{
    // of: the rounds, the special's, the time a shot's "again" lasts, the left and the right button's shots until a script's extra one,
    // the magazine, a knife's power, the next grenade
    int of = 0, style = 0;
    int color[3] = { 255, 214, 60 };
    std::string lights; // from `from` (0 to 1) on, the second shape of this part of the model in hand: how Nexon's look when they're charged
    float from = 1;
};
// The soldiers' poses are named after the way of holding a weapon ("ref_aim_mp5"). Each of the game's weapons writes its own
// here when it's drawn (0x11524130): one that only looks like another gun keeps the carrier's
static const int CW_PL_HOLD = 0x1cc5; // m_szAnimExtention, 32 characters

static std::string CwHoldName(std::string s)
{
    for (auto& c : s)
        c = (char)tolower((unsigned char)c);
    return s.size() < 24 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos ? s : "";
}

static void CwHold(unsigned char* player, const std::string& hold)
{
    char* now = (char*)player + CW_PL_HOLD;
    if (!hold.empty() && strncmp(now, hold.c_str(), 32))
        strcpy_s(now, 32, hold.c_str());
}

struct CwDef
{
    std::string id, name, mod, carrier = "knife";
    int carrierItem = 0;
    int item = 0; // Nexon's last weapons (mods/nexon_weapons): a weapon of the shop, not one for the taking (/guns, /mods)
    std::vector<std::string> carrierViews; // the carrier's own view models ("models/v_knife.mdl"); empty: any
    std::vector<std::string> maps;         // empty: every map
    std::string help; // what its buttons do, told the first time it's drawn
    std::string viewModel, playerModel;
    std::string hold; // how a soldier holds it ("mp5"); empty: like the carrier
    std::string idleName, drawName;
    int idle = -1, draw = -1;
    float drawTime = 0.75f;
    std::vector<std::string> drawSounds;
    std::vector<std::string> extraSounds; // precached for the mode's own use ("sounds": the gear's in Attack on Titan)
    std::string hudFile;   // a HUD sprite list (sprites/knife_<name>.txt: "sprite x y w h"), for the weapon's icon
    std::string hudSprite; // read from it at precache: the sprite's name, its rectangle
    int hudRect[4] = { 0, 0, 0, 0 }; // left, right, top, bottom (the client's wrect_t)
    CwAttack primary, secondary;
    std::shared_ptr<CsShot> special; // the reload key's (custom_powers.inl), and the power its hits give
    std::vector<std::string> extraModels; // "models": what the code asks for by name (pulse_looks.inl)
    float barrier = 0, barrierBelow = 50, barrierEvery = 0; // custom_powers.inl
    int powerHits = 0, powerStages = 1;
    float powerSeconds = 4, powerDamage = 1, powerAir = 0;
    std::vector<CfGauge> gauges;
    std::vector<float> seqTime; // seconds of each view model sequence
    std::vector<bool> seqLoop;
    std::vector<std::string> seqName;
    bool ready = false; // precached for this map
};
static std::vector<CwDef> g_cwDefs;
static std::string g_cwMap; // the map the weapons were made ready for

// The engine keeps the pointers it's given (precached names, pev viewmodel/weaponmodel as offsets from the string
// base): every file name handed to it comes from here, never freed nor moved.
static const char* CwIntern(const std::string& name)
{
    static std::set<std::string> pool;
    return pool.insert(name).first->c_str();
}

static std::vector<std::string> CwStrings(const Jv* v)
{
    std::vector<std::string> out;
    if (!v)
        return out;
    if (v->t == Jv::STR)
        out.push_back(v->s);
    else if (v->t == Jv::NUM)
        out.push_back(std::to_string((int)v->n));
    else if (v->t == Jv::ARR)
        for (auto& x : v->a)
            if (x.t == Jv::STR)
                out.push_back(x.s);
            else if (x.t == Jv::NUM)
                out.push_back(std::to_string((int)x.n));
    return out;
}

static void CwReadMoves(const Jv* list, std::vector<CwMove>& out)
{
    if (!list || list->t != Jv::ARR)
        return;
    for (auto& j : list->a)
    {
        if (j.t != Jv::OBJ)
            continue;
        CwMove m;
        std::vector<std::string> anim = CwStrings(j.get("animation"));
        m.animName = anim.empty() ? "" : anim[0];
        m.duration = (std::max)(0.05f, (float)j.num("duration", 0.5));
        m.damage = (float)j.num("damage", -1);
        m.sound = CwStrings(j.get("sound"));
        m.endName = j.str("endAnimation");
        const Jv* hits = j.get("hits");
        if (hits && hits->t == Jv::ARR)
            for (auto& h : hits->a)
                if (h.t == Jv::NUM)
                    m.hits.push_back((std::max)(0.0f, (std::min)((float)h.n, m.duration)));
        out.push_back(m);
    }
}

static void CwReadAttack(const Jv* j, CwAttack& a)
{
    if (!j || j->t != Jv::OBJ)
        return;
    std::string type = j->str("type", "melee");
    if (_stricmp(type.c_str(), "melee"))
    {
        Log("custom weapons: attack type '%s' isn't supported yet (melee only): that attack is off", type.c_str());
        return;
    }
    a.on = true;
    a.damage = (float)j->num("damage", 50);
    a.range = (float)j->num("range", 80);
    a.zombieDamage = (float)j->num("zombieDamage", -1);
    a.scenarioDamage = (float)j->num("scenarioDamage", -1);
    a.area = (std::max)(0.0f, (std::min)(400.0f, (float)j->num("area", 0)));
    a.angle = (std::max)(10.0f, (std::min)(360.0f, (float)j->num("angle", 360)));
    a.anglePower = (std::max)(0.0f, (std::min)(180.0f, (float)j->num("anglePower", 0)));
    a.effects = CwStrings(j->get("effects"));
    a.effectSeconds = (std::max)(0.05f, (std::min)(5.0f, (float)j->num("effectSeconds", 0.7)));
    a.push = (std::max)(-2000.0f, (std::min)(2000.0f, (float)j->num("push", 0)));
    a.spread = (std::max)(0.0f, (std::min)(45.0f, (float)j->num("spread", 0)));
    CwReadMoves(j->get("moves"), a.moves);
    if (a.moves.empty())
    {
        float rate = (std::max)(0.05f, (float)j->num("rate", 0.5)), delay = (std::max)(0.0f, (float)j->num("hitDelay", 0));
        std::vector<std::string> names = CwStrings(j->get("animations"));
        if (names.empty())
            names.push_back("");
        for (auto& n : names)
        {
            CwMove m;
            m.animName = n;
            m.duration = rate;
            m.hits.push_back((std::min)(delay, rate));
            a.moves.push_back(m);
        }
    }
    if (const Jv* fast = j->get("fast"))
    {
        a.fastSpeed = (float)fast->num("speed", 0);
        CwReadMoves(fast->get("moves"), a.fastMoves);
    }
    if (const Jv* s = j->get("sounds"))
    {
        a.swing = CwStrings(s->get("swing"));
        a.miss = CwStrings(s->get("miss"));
        a.hit = CwStrings(s->get("hit"));
        a.hitWall = CwStrings(s->get("hitWall"));
    }
}

// custom_powers.inl
struct CwPlayer;
static void CfReadGauges(const Jv* list, std::vector<CfGauge>& out); // custom_effects.inl
static void CpKnifeRead(const Jv& w, CwDef& d);
static void CpKnifePrecache(CwDef& d, PrecacheFn model, PrecacheFn sound, bool check);
static float CpKnifePower(void* e, const CwDef& d);
static void CpKnifeHit(void* e, const CwDef& d, const CwAttack& a, float counts = 1);
static void CpKnifeSpent(void* e, const CwDef& d, const CwAttack& a);
static void CpKnifeEffect(void* e, const CwDef& d, const CwAttack& a);
static float CpKnifeAngle(void* e, const CwDef& d, const CwAttack& a);
static bool CpKnifeSpecial(void* e, CwPlayer& s, CwDef& d, unsigned char* w, unsigned char* p, float now);
// custom_guns.inl: the weapons carried by a gun
static bool CgRead(const Jv& w, const CwDef& d);
static void CgClear();
static bool CgOn();
static bool CgIsZombie(void* e);
static void CgPrecache(PrecacheFn model, PrecacheFn sound, const char* map, bool again);
static void CgConsoleList();
static bool CgConsoleGive(void* you, const char* id);
// custom_looks.inl: the characters, accessories and pets
static void ClRead(const Jv& root, const std::string& mod);
static void ClClear();
static void ClPrecache(PrecacheFn model, PrecacheFn sound, const char* map, bool again);
static void MpPrecache(PrecacheFn model, bool again); // mod_paints.inl
// custom_enemies.inl: the monsters
static void SbAddAlpha(const std::string& name); // sprite_blend.inl
static void CeRead(const Jv& root, const std::string& mod);
static void CeClear();
static void NwDefine(); // no_way_out.inl: Adamant
static void CePrecache(PrecacheFn model, PrecacheFn sound, const char* map, bool again);
static void LzPrecache(PrecacheFn sound, bool again); // female_zombie.inl
static bool CeConsoleList();
static bool CeConsoleGive(const char* id);
static bool g_ceOnly = false; // only the enemies are being read
static bool g_clOnly = false; // only the characters, accessories and pets
static bool g_cgOnly = false; // only the guns
static bool ClConsoleList();
static bool ClConsoleGive(void* you, const char* id);
extern std::unordered_map<int, std::wstring> g_cgHudNames;

// What the player's mods add is told apart from the game's own: its id ends in _m and its name in (Mod), whatever its mod.json says
// (the launcher does the same, ModItems.cs). Not the weapons of the modes, Bin\botassist_mods.
static bool g_cwMarks = false; // reading the player's mods
static std::string ModId(std::string id)
{
    for (auto& c : id)
        c = (char)tolower((unsigned char)c);
    size_t n = id.size();
    return !n || (n > 2 && !id.compare(n - 2, 2, "_m")) ? id : id + "_m";
}

static std::string ModName(const std::string& name)
{
    size_t n = name.size();
    return n >= 5 && !_stricmp(name.c_str() + n - 5, "(mod)") ? name : name + " (Mod)";
}

// a model the launcher made for a weapon whose mod has only the first person's (launcher/ModModels.cs): 'p' in somebody's hands,
// 'w' on the ground. "": none
static std::string CwMade(char kind, const std::string& id)
{
    std::string name = std::string("models/csnzmods/") + kind + "_" + id + ".mdl";
    return GameFileExists(name.c_str()) ? name : "";
}

static void CwLoadFile(const std::string& path, const std::string& modName)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f)
        return;
    std::string text;
    char buf[4096];
    size_t got;
    while ((got = fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < (1u << 20))
        text.append(buf, got);
    fclose(f);
    if (text.size() >= 3 && (unsigned char)text[0] == 0xef && (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
        text.erase(0, 3);
    Jv root;
    const char* p = text.c_str();
    if (!JvParse(p, text.c_str() + text.size(), root, 0) || root.t != Jv::OBJ)
    {
        Log("custom weapons: %s isn't valid JSON (near byte %d): left out", path.c_str(), (int)(p - text.c_str()));
        return;
    }
    std::string mod = root.str("name", modName.c_str());
    if (!g_clOnly && !g_cgOnly)
        CeRead(root, mod);
    for (auto& s : CwStrings(root.get("alphaSprites")))
        SbAddAlpha(s);
    if (g_ceOnly)
        return;
    if (!g_cgOnly)
        ClRead(root, mod);
    if (g_clOnly)
        return;
    const Jv* weapons = root.get("weapons");
    if (!weapons || weapons->t != Jv::ARR)
        return;
    for (auto& w : weapons->a)
    {
        if (w.t != Jv::OBJ)
            continue;
        CwDef d;
        d.id = w.str("id");
        for (auto& ch : d.id)
            ch = (char)tolower((unsigned char)ch);
        d.name = w.str("name", d.id.c_str());
        if (g_cwMarks)
        {
            d.id = ModId(d.id);
            d.name = ModName(d.name);
        }
        d.item = (int)w.num("item", 0); // (one of the game's own: the shipped mods', mod_items.inl)
        if (g_cwMarks)
            d.item = 0;
        d.mod = mod;
        d.carrier = w.str("carrier", "knife");
        d.carrierItem = (int)w.num("carrierItem", 0);
        d.carrierViews = CwStrings(w.get("carrierView"));
        d.maps = CwStrings(w.get("maps"));
        d.viewModel = w.str("viewModel");
        d.playerModel = w.str("playerModel");
        d.hold = CwHoldName(w.str("hold"));
        std::vector<std::string> idle = CwStrings(w.get("idle")), draw = CwStrings(w.get("draw"));
        d.help = w.str("help");
        d.idleName = idle.empty() ? "" : idle[0];
        d.drawName = draw.empty() ? "" : draw[0];
        d.drawTime = (float)w.num("drawTime", 0.75);
        d.drawSounds = CwStrings(w.get("drawSounds"));
        d.extraSounds = CwStrings(w.get("sounds"));
        d.extraModels = CwStrings(w.get("models"));
        if (const Jv* b = w.get("barrier"))
        {
            d.barrier = (float)b->num("percent", 50);
            d.barrierBelow = (float)b->num("below", 50);
            d.barrierEvery = (std::max)(5.0f, (float)b->num("every", 90));
        }
        d.hudFile = w.str("hud");
        CwReadAttack(w.get("primary"), d.primary);
        CwReadAttack(w.get("secondary"), d.secondary);
        if (d.id.empty() || d.viewModel.empty())
        {
            Log("custom weapons: a weapon of %s has no id or viewModel: left out", path.c_str());
            continue;
        }
        if (CgRead(w, d) || g_cgOnly)
            continue;
        if (_stricmp(d.carrier.c_str(), "knife"))
        {
            Log("custom weapons: '%s' (%s): carrier '%s' isn't a weapon it can be on: left out", d.id.c_str(),
                mod.c_str(), d.carrier.c_str());
            continue;
        }
        CpKnifeRead(w, d);
        bool replaced = false;
        for (auto& old : g_cwDefs)
            if (old.id == d.id)
            {
                Log("custom weapons: '%s' of %s replaces the one of %s", d.id.c_str(), mod.c_str(), old.mod.c_str());
                old = d;
                replaced = true;
            }
        if (!replaced)
            g_cwDefs.push_back(d);
    }
}

// a mod that breaks something here is left out by itself: without this, nobody's weapons were there (2026-12-23, a grenade without "gun")
static void CwLoadGuarded(const std::string& file, const std::string& mod)
{
    __try
    {
        CwLoadFile(file, mod);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("mods: '%s' couldn't be read whole (exception 0x%08lX in its mod.json): what comes after isn't there. Please report it", mod.c_str(), GetExceptionCode());
    }
}

static void CwLoadFolder(const std::string& dir)
{
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;
    std::vector<std::string> names;
    do
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && ModFolderOn(fd.cFileName)) // (_: a mod turned off)
            names.push_back(fd.cFileName);
    while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(names.begin(), names.end());
    for (auto& n : names)
    {
        const std::string file = dir + "\\" + n + "\\mod.json";
        CwLoadGuarded(file, n);
    }
}

static void CwLoadAll()
{
    g_cwDefs.clear();
    CgClear();
    ClClear();
    CeClear();
    std::string bin = g_dir; // ...\Bin\ (with the slash)
    while (!bin.empty() && (bin.back() == '\\' || bin.back() == '/'))
        bin.pop_back();
    CwLoadFolder(bin + "\\botassist_mods");
    g_cwMarks = true;
    CwLoadFolder(ModsRootDir()); // custom_files.inl
    g_cwMarks = false;
    NwDefine(); // no_way_out.inl
}

static void McReadMods() // in somebody else's room: whose voice is which (mod_characters.inl)
{
    std::string bin = g_dir;
    while (!bin.empty() && (bin.back() == '\\' || bin.back() == '/'))
        bin.pop_back();
    g_clOnly = true;
    CwLoadFolder(bin + "\\botassist_mods");
    g_cwMarks = true;
    CwLoadFolder(ModsRootDir());
    g_cwMarks = g_clOnly = false;
}

static void CgReadMods() // in somebody else's match: what the guns in the hands sound like (custom_guns_guest.inl)
{
    std::string bin = g_dir;
    while (!bin.empty() && (bin.back() == '\\' || bin.back() == '/'))
        bin.pop_back();
    CgClear();
    g_cgOnly = true;
    CwLoadFolder(bin + "\\botassist_mods");
    g_cwMarks = true;
    CwLoadFolder(ModsRootDir());
    g_cwMarks = g_cgOnly = false;
}

static void CeReadMods() // the map's table asks for an enemy before the mods are read (custom_enemies.inl)
{
    std::string bin = g_dir;
    while (!bin.empty() && (bin.back() == '\\' || bin.back() == '/'))
        bin.pop_back();
    g_ceOnly = true;
    CwLoadFolder(bin + "\\botassist_mods");
    CwLoadFolder(ModsRootDir());
    g_ceOnly = false;
    NwDefine();
}

// ---- the view model's sequences, through the game's file system (the files are in .nar archives)
static int CwReadInto(void* fs, void* h, char* buf, int size)
{
    __try
    {
        void** vt = *(void***)fs;
        int got = size > 0 ? ((FsReadFn)vt[0x5c / 4])(fs, nullptr, buf, size, h) : 0;
        ((FsCloseFn)vt[0x34 / 4])(fs, nullptr, h);
        return got;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static unsigned CwFileSize(void* fs, void* h)
{
    __try
    {
        return ((FsSizeFn)(*(void***)fs)[0x44 / 4])(fs, nullptr, h);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static bool GameFileRead(const char* name, std::string& out)
{
    out.clear();
    if (!g_fsSelf || !g_fsOpen)
        return false;
    void* h = HookedFsOpenForward(g_fsSelf, name);
    if (!h)
        return false;
    unsigned size = CwFileSize(g_fsSelf, h);
    if (!size || size > (64u << 20))
    {
        CwReadInto(g_fsSelf, h, nullptr, 0);
        return false;
    }
    out.resize(size);
    int got = CwReadInto(g_fsSelf, h, &out[0], (int)size);
    if (got != (int)size)
    {
        out.clear();
        return false;
    }
    return true;
}

// what the mods show in place of the game's files (custom_files.inl)
static void ReadFileSwaps()
{
    std::string text;
    Jv root;
    if (!GameFileRead("csnzmods/replace.json", text))
        return;
    const char* p = text.c_str();
    if (JvParse(p, text.c_str() + text.size(), root, 0))
        if (const Jv* list = root.get("files"))
            for (auto& j : list->a)
                if (!j.str("file").empty() && !j.str("with").empty())
                    g_fileSwaps[j.str("file")] = j.str("with");
    Log("mods: %d of the game's files are shown as the mods'", (int)g_fileSwaps.size());
    InterlockedExchange(&g_fileSwapsRead, 1);
}

static void CwReadSequences(CwDef& d)
{
    d.seqTime.clear();
    d.seqLoop.clear();
    d.seqName.clear();
    std::string m;
    if (!GameFileRead(d.viewModel.c_str(), m) || m.size() < 180 || memcmp(m.data(), "IDST", 4))
    {
        Log("custom weapons: '%s': %s couldn't be read (animations only by number)", d.id.c_str(), d.viewModel.c_str());
        return;
    }
    int count = *(const int*)(m.data() + 164), index = *(const int*)(m.data() + 168);
    if (count <= 0 || count > 512 || index < 0 || (size_t)index + (size_t)count * 176 > m.size())
        return;
    for (int i = 0; i < count; i++)
    {
        const char* s = m.data() + index + i * 176;
        char label[33] = {};
        memcpy(label, s, 32);
        float fps = *(const float*)(s + 32);
        int flags = *(const int*)(s + 36), frames = *(const int*)(s + 56);
        d.seqName.push_back(label);
        d.seqTime.push_back(fps > 0 && frames > 1 ? (frames - 1) / fps : 0.1f);
        d.seqLoop.push_back((flags & 1) != 0); // STUDIO_LOOPING
    }
}

static int CwSequence(const CwDef& d, const std::string& name)
{
    if (name.empty())
        return -1;
    bool digits = true;
    for (char c : name)
        digits &= c >= '0' && c <= '9';
    if (digits)
        return atoi(name.c_str());
    for (size_t i = 0; i < d.seqName.size(); i++)
        if (!_stricmp(d.seqName[i].c_str(), name.c_str()))
            return (int)i;
    Log("custom weapons: '%s': %s has no animation '%s'", d.id.c_str(), d.viewModel.c_str(), name.c_str());
    return -1;
}

static float CwSeqTime(const CwDef& d, int seq, float def)
{
    return seq >= 0 && seq < (int)d.seqTime.size() ? d.seqTime[seq] : def;
}

static bool CwMapMatches(const CwDef& d, const char* map)
{
    if (d.maps.empty())
        return true;
    for (auto& m : d.maps)
    {
        size_t n = m.size();
        if (n && m[n - 1] == '*' ? !_strnicmp(map, m.c_str(), n - 1) : !_stricmp(map, m.c_str()))
            return true;
    }
    return false;
}

static bool CwSoundsThere(const std::vector<std::string>& list, std::vector<std::string>& missing)
{
    for (auto& s : list)
        if (!GameFileExists(("sound/" + s).c_str()))
            missing.push_back(s);
    return missing.empty();
}

static std::vector<std::string> CwDefSounds(const CwDef& d)
{
    std::vector<std::string> sounds = d.drawSounds;
    sounds.insert(sounds.end(), d.extraSounds.begin(), d.extraSounds.end());
    for (const CwAttack* a : { &d.primary, &d.secondary })
    {
        for (auto* l : { &a->swing, &a->miss, &a->hit, &a->hitWall })
            sounds.insert(sounds.end(), l->begin(), l->end());
        for (auto* moves : { &a->moves, &a->fastMoves })
            for (auto& m : *moves)
                sounds.insert(sounds.end(), m.sound.begin(), m.sound.end());
    }
    std::sort(sounds.begin(), sounds.end());
    sounds.erase(std::unique(sounds.begin(), sounds.end()), sounds.end());
    return sounds;
}

// the icon: the first line of the HUD sprite list ("giantknife_hud 0 0 170 45"), when its sprite is in the files
static void CwReadHud(CwDef& d)
{
    d.hudSprite.clear();
    std::string text;
    if (d.hudFile.empty() || !GameFileRead(d.hudFile.c_str(), text))
    {
        if (!d.hudFile.empty())
            Log("custom weapons: '%s': %s isn't in the game's files (the knife's icon stays)", d.id.c_str(), d.hudFile.c_str());
        return;
    }
    char name[64] = {};
    int x = 0, y = 0, w = 0, h = 0;
    if (sscanf(text.c_str(), "%63s %d %d %d %d", name, &x, &y, &w, &h) != 5 || w <= 0 || h <= 0 ||
        !GameFileExists(("sprites/" + std::string(name) + ".spr").c_str()))
    {
        Log("custom weapons: '%s': %s doesn't name a sprite the game has (the knife's icon stays)", d.id.c_str(),
            d.hudFile.c_str());
        return;
    }
    d.hudSprite = name;
    d.hudRect[0] = x;
    d.hudRect[1] = x + w;
    d.hudRect[2] = y;
    d.hudRect[3] = y + h;
}

// from the map precache hook (grenade_fixes.inl), every map: the mods read again, the weapons of this map precached
static void CwPrecache(PrecacheFn model, PrecacheFn sound)
{
    const char* map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (map && !g_cwMap.empty() && !_stricmp(map, g_cwMap.c_str()))
    {
        // the precache again on the same map (a grenade spawned later): the same names, nothing new (a new name after
        // the map's start stops the server)
        for (auto& d : g_cwDefs)
            if (d.ready)
            {
                model(CwIntern(d.viewModel));
                if (!d.playerModel.empty())
                    model(CwIntern(d.playerModel));
                for (auto& snd : CwDefSounds(d))
                    sound(CwIntern(snd));
                CpKnifePrecache(d, model, sound, false);
            }
        CgPrecache(model, sound, map, true);
        ClPrecache(model, sound, map, true);
        MpPrecache(model, true);
        CePrecache(model, sound, map, true);
        LzPrecache(sound, true);
        return;
    }
    g_cwMap = map ? map : "";
    CwLoadAll();
    int ready = 0;
    for (auto& d : g_cwDefs)
    {
        d.ready = false;
        if (!map || !CwMapMatches(d, map))
            continue;
        if (d.playerModel.empty())
            d.playerModel = CwMade('p', d.id);
        if (!GameFileExists(d.viewModel.c_str()) || (!d.playerModel.empty() && !GameFileExists(d.playerModel.c_str())))
        {
            Log("custom weapons: '%s' (%s): its models aren't in the game's files: not on this map", d.id.c_str(), d.mod.c_str());
            continue;
        }
        std::vector<std::string> sounds = CwDefSounds(d);
        std::vector<std::string> missing;
        CwSoundsThere(sounds, missing);
        for (auto& s : missing)
        {
            Log("custom weapons: '%s': sound/%s isn't in the game's files (left silent)", d.id.c_str(), s.c_str());
            for (CwAttack* a : { &d.primary, &d.secondary })
            {
                for (auto* l : { &a->swing, &a->miss, &a->hit, &a->hitWall })
                    l->erase(std::remove(l->begin(), l->end(), s), l->end());
                for (auto* moves : { &a->moves, &a->fastMoves })
                    for (auto& m : *moves)
                        m.sound.erase(std::remove(m.sound.begin(), m.sound.end(), s), m.sound.end());
            }
            d.drawSounds.erase(std::remove(d.drawSounds.begin(), d.drawSounds.end(), s), d.drawSounds.end());
            d.extraSounds.erase(std::remove(d.extraSounds.begin(), d.extraSounds.end(), s), d.extraSounds.end());
        }
        model(CwIntern(d.viewModel));
        if (!d.playerModel.empty())
            model(CwIntern(d.playerModel));
        for (auto& s : sounds)
            if (std::find(missing.begin(), missing.end(), s) == missing.end())
                sound(CwIntern(s));
        CwReadSequences(d);
        CwReadHud(d);
        d.idle = CwSequence(d, d.idleName);
        d.draw = CwSequence(d, d.drawName);
        for (CwAttack* a : { &d.primary, &d.secondary })
            for (auto* list : { &a->moves, &a->fastMoves })
                for (auto& m : *list)
                {
                    m.anim = CwSequence(d, m.animName);
                    m.end = m.endName.empty() ? -1 : CwSequence(d, m.endName);
                }
        CpKnifePrecache(d, model, sound, true);
        d.ready = true;
        ready++;
        Log("custom weapons: '%s' (%s, %s) ready: %d animations in %s (idle %d, draw %d, attacks %d/%d)", d.id.c_str(),
            d.name.c_str(), d.mod.c_str(), (int)d.seqName.size(), d.viewModel.c_str(), d.idle, d.draw,
            (int)(d.primary.moves.size() + d.primary.fastMoves.size()),
            (int)(d.secondary.moves.size() + d.secondary.fastMoves.size()));
    }
    CgPrecache(model, sound, map, false);
    ClPrecache(model, sound, map, false);
    MpPrecache(model, false);
    CePrecache(model, sound, map, false);
    LzPrecache(sound, false);
    if (!g_cwDefs.empty())
        Log("custom weapons: %d defined, %d on %s", (int)g_cwDefs.size(), ready, g_cwMap.c_str());
}

static int CwFind(const char* id)
{
    for (size_t i = 0; i < g_cwDefs.size(); i++)
        if (!_stricmp(g_cwDefs[i].id.c_str(), id))
            return (int)i;
    return -1;
}

// ---- players
struct CwPlayer
{
    int def = -1;
    int buys = 0, drawTries = 0;
    float buyAt = 0, drawAt = 0;
    bool drawWanted = false;
    void* weapon = nullptr; // the carrier in hand, dressed
    std::string ownView;    // the carrier's own view model, as the game last set it
    float nextAttack = 0, idleAt = 0;
    int end = -1; // the last move's way back
    int combo = 0, fastCombo = 0;
    CwAttack* pending = nullptr; // the attack whose cuts are still to come
    float hitAt[4] = {};         // when they come
    int hits = 0;
    float hitDamage = 0;
    int buttons = -1, rounds = -1; // custom_powers.inl
    float power = 0;
    float roundAt = 0, nextSpecial = 0, powerAt = 0;
};
static CwPlayer g_cw[65];

// An emote is playing (bot_emotes.inl): the hands on the screen are the emote's, and it's drawn again when it ends. Ours was put there at once,
// moved as the emote's hands should have, and nobody could make one with an Eclipse Shifter, a Death Cue or a Viper Fang in hand (#364)
static const int CW_PL_EMOTING = 0x2f74;
static bool CwEmoting(unsigned char* p)
{
    return Readable(p + CW_PL_EMOTING, 1) && p[CW_PL_EMOTING];
}

static int CwIndex(void* e)
{
    int i = g_IndexOfEdict ? g_IndexOfEdict(e) : 0;
    return i >= 1 && i <= 64 ? i : 0;
}

static bool CwMapIsCurrent()
{
    const char* map = g_pGlobals && *g_pGlobals ? String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME)) : nullptr;
    return map && !_stricmp(map, g_cwMap.c_str());
}

// the custom weapon <id> for that player, carried by its knife; draw: put it in hand. False when it isn't on this map.
static bool CwGive(void* e, const char* id, bool draw)
{
    int i = CwIndex(e), d = CwFind(id);
    if (!i || d < 0 || !g_cwDefs[d].ready || !CwMapIsCurrent())
        return false;
    CwPlayer& s = g_cw[i];
    s = CwPlayer();
    s.def = d;
    s.buyAt = Now();
    s.drawWanted = draw;
    static int reports = 0;
    if (reports++ < 60)
        Log("custom weapons: '%s' gets the %s (%s)", String(F<int>(Vars(e), EV_NETNAME)), g_cwDefs[d].name.c_str(), id);
    return true;
}

static bool CwHas(void* e, const char* id)
{
    int i = CwIndex(e);
    return i && g_cw[i].def >= 0 && !_stricmp(g_cwDefs[g_cw[i].def].id.c_str(), id);
}

// a sound a mode plays itself, from a weapon's "sounds": its name when that weapon is ready on this map and the sound is
// in the game's files (precached with the weapon), else null
static const char* CwModeSound(const char* weaponId, const char* sample)
{
    for (auto& d : g_cwDefs)
        if (d.ready && d.id == weaponId)
            for (auto& snd : d.extraSounds)
                if (!_stricmp(snd.c_str(), sample))
                    return CwIntern(snd);
    return nullptr;
}

static void ChatTell(void* player, const std::string& line); // chat_commands.inl

// how it works, in the chat: once for each weapon and person while the game is open (#389: nobody knew what the reload key did)
static void CwHelp(void* e, const CwDef& d)
{
    if (d.help.empty() || !IsHuman(e))
        return;
    static std::set<std::string> told;
    if (told.insert(d.id + "|" + String(F<int>(Vars(e), EV_NETNAME))).second)
        ChatTell(e, d.name + ": " + d.help);
}

static void CwSound(void* e, const std::vector<std::string>& list)
{
    if (list.empty())
        return;
    SfSound(e, CwIntern(list[rand() % list.size()]));
}

static void CwSendAnim(void* weapon, int anim)
{
    if (anim < 0)
        return;
    __try
    {
        if (g_sendWeaponAnim)
            g_sendWeaponAnim(weapon, nullptr, anim, 0);
        else
            ((SendWeaponAnimFn)(MP_SEND_WEAPON_ANIM + g_mpDelta))(weapon, nullptr, anim, 0);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void CwPlayerAnim(unsigned char* p)
{
    __try
    {
        ((SgSetAnimFn)(*(void***)p)[PL_VT_SETANIMATION])(p, nullptr, 5); // PLAYER_ATTACK1
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// (No temporary effects of our own: a TE_BLOODSTREAM (101) after a hit is the likely cause of the first test's
// "CL_ParseServerMessage: Illegible server message - svc_bad" (2026-11-30): this client's temporary entities aren't
// all CS 1.6's. Only TE_BEAMPOINTS is known to work (the gear's rope).)

// The game's own way a hit is dealt (what ApplyMultiDamage 0x11522ae0 does after ClearMultiDamage 0x11523bc0):
// 0x1151aa50 (cdecl victim, inflictor pev, attacker pev, damage, &damage bits, &hit info) checks the victim and calls
// its TakeDamage (vtable +0x44) with the hit info that the multi-damage record carries (0x11d463ec, freshly cleared),
// then credits the attacker. TakeDamage reads that hit info (a monster's, 0x107ed3f0, reads its byte +2): called
// straight with none, it faulted in the middle of a message and the client dropped with "svc_bad" (2026-11-30).
static const DWORD MP_CLEAR_MULTI_DAMAGE = 0x11523bc0, MP_DEAL_DAMAGE = 0x1151aa50, MP_MULTI_DAMAGE_INFO = 0x11d463ec;
typedef void (*CwClearFn)();
typedef int (*CwDealFn)(void* victim, void* inflictor, void* attacker, float damage, int* bits, void* info);
static DWORD CwTakeDamage(void* victim, void* attackerPev, float damage)
{
    __try
    {
        ((CwClearFn)(MP_CLEAR_MULTI_DAMAGE + g_mpDelta))();
        int bits = CW_DMG_SLASH;
        ((CwDealFn)(MP_DEAL_DAMAGE + g_mpDelta))(victim, attackerPev, attackerPev, damage, &bits,
                                                 (void*)(MP_MULTI_DAMAGE_INFO + g_mpDelta));
        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GetExceptionCode();
    }
}

// the swing's hit: lines from the eye along the view (and around it, within the spread), the first thing that can take
// damage gets it; else the wall
// the hit group and point of the blade's trace while its damage is dealt (-1: not a custom weapon's hit), for a mode's
// damage hook (Attack on Titan: the titans' nape is hit group 9 of their models)
static int g_cwHitgroup = -1;
static V3 g_cwHitPos = { 0, 0, 0 };

static int CgModeDamage(); // custom_shots.inl: what isn't alive takes the mode's damage, as from the game's own weapons
static float CwDamageTo(void* hit, const CwAttack& a, float damage)
{
    float zombie = a.scenarioDamage >= 0 && SfScenarioCombat() ? a.scenarioDamage : a.zombieDamage;
    return zombie >= 0 && a.damage > 0 && (SfActor(hit) ? CgIsZombie(hit) : CgModeDamage() != 1) ? damage * zombie / a.damage : damage;
}

// everyone within "area", in sight. True: somebody was
static bool CwHitArea(void* e, const CwDef& d, const CwAttack& a, float damage)
{
    V3 eye = Eye(e), aim = SfAim(e);
    float angle = CpKnifeAngle(e, d, a), cone = cosf(angle * 0.5f / RAD);
    std::vector<void*> near_;
    ForEntitiesNear(eye, a.area, [&](void* o) {
        V3 to = Center(o) - eye;
        if (o != e && PrivateOf(o) && SfEnemy(o, e) && (angle >= 360 || (to.x * aim.x + to.y * aim.y + to.z * aim.z) >= cone * Len(to)))
            near_.push_back(o);
    });
    bool any = false;
    for (void* o : near_)
    {
        TraceResult tr;
        V3 to = Eye(o);
        Trace(eye, to, e, 1, tr); // (only the walls)
        if (tr.flFraction < 1.0f || *(int*)o != 0 || !PrivateOf(o))
            continue;
        any = true;
        if (a.push != 0)
            SfKnock(o, eye, a.push, 60);
        DWORD code = CwTakeDamage(PrivateOf(o), Vars(e), CwDamageTo(o, a, damage));
        if (code)
            Log("custom weapons: the %s's area: TakeDamage faulted", d.name.c_str());
    }
    return any;
}

static void CwCut(void* e, const CwDef& d, const CwAttack& a, float damage)
{
    damage *= CpKnifePower(e, d);
    CpKnifeEffect(e, d, a);
    if (a.area > 0 && CwHitArea(e, d, a, damage))
    {
        CpKnifeHit(e, d, a);
        CwSound(e, a.hit);
        return;
    }
    unsigned char* v = Vars(e);
    float* va = (float*)(v + EV_VANGLE);
    V3 eye = Eye(e);
    float offs[5][2] = { { 0, 0 }, { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
    bool hitWall = false;
    for (auto& o : offs)
    {
        if ((o[0] || o[1]) && a.spread <= 0)
            break;
        float pitch = va[0] + o[0] * a.spread * 0.5f, yaw = va[1] + o[1] * a.spread;
        V3 dir = { cosf(yaw / RAD) * cosf(pitch / RAD), sinf(yaw / RAD) * cosf(pitch / RAD), -sinf(pitch / RAD) };
        TraceResult tr;
        Trace(eye, eye + dir * a.range, e, 0, tr);
        if (tr.flFraction >= 1.0f && !tr.fStartSolid)
            continue;
        void* hit = tr.pHit;
        if (hit && hit != e && F<float>(Vars(hit), EV_TAKEDAMAGE) != 0.0f && PrivateOf(hit))
        {
            g_cwHitgroup = tr.iHitgroup;
            g_cwHitPos = Vec(tr.vecEndPos);
            damage = CwDamageTo(hit, a, damage);
            if (a.push != 0 && SfEnemy(hit, e))
                SfKnock(hit, eye, a.push, 0);
            DWORD code = CwTakeDamage(PrivateOf(hit), v, damage);
            g_cwHitgroup = -1;
            CpKnifeHit(e, d, a, SfActor(hit) && SfEnemy(hit, e) ? 1 : d.powerAir); // (a cut at a friend counted as a hit)
            CwSound(e, a.hit);
            static int reports = 0;
            if (reports++ < 40 || code)
                Log("custom weapons: '%s' hits %s with the %s (%.0f damage, hit group %d)%s", String(F<int>(v, EV_NETNAME)),
                    String(F<int>(Vars(hit), EV_CLASSNAME)), d.name.c_str(), damage, tr.iHitgroup,
                    code ? " - TakeDamage faulted" : "");
            return;
        }
        if (!hit || F<float>(Vars(hit), EV_TAKEDAMAGE) == 0.0f)
            hitWall = true;
    }
    CpKnifeHit(e, d, a, d.powerAir);
    CwSound(e, hitWall && !a.hitWall.empty() ? a.hitWall : a.miss);
}

static void CwHit(void* e, const CwDef& d, const CwAttack& a, float damage)
{
    CwCut(e, d, a, damage);
    CpKnifeSpent(e, d, a);
}

// (a plain knife somebody buys takes the mod's off, mod_items.inl; not this one, which is bought for it. It did: a mod's knife
// chosen in the inventory was the game's in every match, #312)
static bool g_cwCarrierBuy = false;

static bool CwHoldsKnife(unsigned char* p)
{
    if (!p || !Readable(p + CW_KNIFE_SLOT + 8, 4))
        return false;
    unsigned char* held = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    return held && held == ItemHandle(p + CW_KNIFE_SLOT);
}

// For the plugins of AMX Mod X (csnz_weapons.inc): the id of the mod's weapon, in its pev->noise3, and in fuser4 until when a plugin
// plays an animation of its own on it: no idle meanwhile
static const int CW_EV_NOISE3 = 0x224, CW_EV_FUSER4 = 0x290;
static void CwTellPlugins(unsigned char* w, const std::string& id)
{
    unsigned char* v = Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
    if (v && Readable(v + CW_EV_FUSER4, 4))
        F<int>(v, CW_EV_NOISE3) = id.empty() ? 0 : (int)(CwIntern(id) - *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE));
}
static bool CwPluginPlays(unsigned char* w, float now, float& idleAt)
{
    unsigned char* v = Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
    if (!v || !Readable(v + CW_EV_FUSER4, 4) || F<float>(v, CW_EV_FUSER4) <= 0)
        return false;
    if (now < F<float>(v, CW_EV_FUSER4) && F<float>(v, CW_EV_FUSER4) < now + 60)
        return true;
    F<float>(v, CW_EV_FUSER4) = 0;
    idleAt = now;
    return false;
}

static void CwPlayerFrame(void* e, CwPlayer& s, float now)
{
    unsigned char* v = Vars(e);
    unsigned char* p = (unsigned char*)PrivateOf(e);
    if (!Alive(e) || !p || !Readable(p, 0x2170) || p[0x2166] || s.def < 0 || s.def >= (int)g_cwDefs.size() ||
        !g_cwDefs[s.def].ready)
    {
        s = CwPlayer(); // dead, a zombie, or the weapon is gone: the mode gives it again
        return;
    }
    if (CwEmoting(p))
    {
        s.weapon = nullptr, s.pending = nullptr, s.hits = 0;
        return;
    }
    CwDef& d = g_cwDefs[s.def];
    const char* name = String(F<int>(v, EV_NETNAME));
    bool knife = CwHoldsKnife(p);
    const char* view = String(F<int>(v, CW_EV_VIEWMODEL));
    bool dressed = view && !_stricmp(view, d.viewModel.c_str());
    if (knife && view && *view && !dressed)
        s.ownView = view;
    bool foreign = false;
    if (knife && !s.ownView.empty() && !d.carrierViews.empty())
    {
        foreign = true;
        for (auto& cv : d.carrierViews)
            foreign &= _stricmp(cv.c_str(), s.ownView.c_str()) != 0;
    }
    // the carrier: the standard knife, bought once, and again while the knife turns out to be another one (a special
    // knife plays its own moves on the client)
    if (d.carrierItem > 0 && (s.buys == 0 || foreign) && s.buys < CW_BUYS && now >= s.buyAt)
    {
        s.buys++;
        s.buyAt = now + 1.5f;
        s.drawAt = now + 0.2f;
        s.weapon = nullptr;
        static int reports = 0;
        if (reports++ < 60)
            Log("custom weapons: '%s': item %d bought to carry the %s (try %d, knife in hand: %s)", name, d.carrierItem,
                d.name.c_str(), s.buys, s.ownView.empty() ? "not seen yet" : s.ownView.c_str());
        g_cwCarrierBuy = true;
        BuyAs(e, d.carrierItem);
        g_cwCarrierBuy = false;
        s.ownView.clear(); // what the new knife shows is seen when it's in hand
        return;            // the new knife's deploy sets its own models: seen next frame
    }
    if (!knife)
    {
        s.weapon = nullptr;
        s.pending = nullptr;
        s.hits = 0;
        if (s.drawWanted && now >= s.drawAt && s.drawTries < CW_DRAW_TRIES)
        {
            s.drawTries++;
            s.drawAt = now + 0.6f;
            FakeCommand(e, "weapon_knife");
        }
        return;
    }
    s.drawWanted = false;
    unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    if (!w)
        return;
    // the carrier's own moves held back (server and client prediction alike)
    for (int ofs : { CW_WPN_NEXT_PRIMARY, CW_WPN_NEXT_SECONDARY, CW_WPN_IDLE })
        if (Readable(w + ofs, 4) && *(float*)(w + ofs) < 1.0f)
            *(float*)(w + ofs) = 1.0f;
    if (!dressed || s.weapon != w)
    {
        // drawn (or the game put the knife's own models back): our models, our draw
        const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
        F<int>(v, CW_EV_VIEWMODEL) = (int)(CwIntern(d.viewModel) - base);
        if (!d.playerModel.empty())
            F<int>(v, EV_WEAPONMODEL) = (int)(CwIntern(d.playerModel) - base);
        CwHold(p, d.hold);
        CwTellPlugins(w, d.id);
        s.weapon = w;
        s.pending = nullptr;
        s.hits = 0;
        s.combo = 0;
        s.end = -1;
        CwHelp(e, d);
        CwSendAnim(w, d.draw);
        CwSound(e, d.drawSounds);
        s.nextAttack = now + d.drawTime;
        s.idleAt = now + (std::max)(d.drawTime, CwSeqTime(d, d.draw, d.drawTime));
        static int reports = 0;
        if (reports++ < 40)
            Log("custom weapons: '%s' draws the %s (the knife's own: %s)", name, d.name.c_str(), view ? view : "-");
        return;
    }
    while (s.pending && s.hits > 0 && now >= s.hitAt[0])
    {
        CwAttack* cut = s.pending;
        for (int k = 1; k < s.hits; k++)
            s.hitAt[k - 1] = s.hitAt[k];
        if (--s.hits == 0)
            s.pending = nullptr;
        CwHit(e, d, *cut, s.hitDamage);
    }
    if (CpKnifeSpecial(e, s, d, w, p, now))
        return;
    int buttons = F<int>(v, CW_EV_BUTTON);
    CwAttack* a = nullptr;
    if (now >= s.nextAttack)
    {
        if ((buttons & IN_ATTACK) && d.primary.on)
            a = &d.primary;
        else if ((buttons & CW_IN_ATTACK2) && d.secondary.on)
            a = &d.secondary;
    }
    if (a && !a->moves.empty())
    {
        float* vel = (float*)(v + EV_VELOCITY);
        float speed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
        bool fast = a->fastSpeed > 0 && speed >= a->fastSpeed && !a->fastMoves.empty();
        const CwMove& m = fast ? a->fastMoves[s.fastCombo++ % a->fastMoves.size()] : a->moves[s.combo++ % a->moves.size()];
        while (s.pending && s.hits > 0) // a cut of the last move still to come lands now
        {
            CwAttack* cut = s.pending;
            for (int k = 1; k < s.hits; k++)
                s.hitAt[k - 1] = s.hitAt[k];
            if (--s.hits == 0)
                s.pending = nullptr;
            CwHit(e, d, *cut, s.hitDamage);
        }
        CwSendAnim(w, m.anim);
        CwPlayerAnim(p);
        CwSound(e, m.sound.empty() ? a->swing : m.sound);
        s.nextAttack = now + m.duration;
        s.idleAt = now + (std::max)(m.duration, CwSeqTime(d, m.anim, m.duration));
        s.end = m.end;
        s.hitDamage = m.damage >= 0 ? m.damage : a->damage;
        s.pending = nullptr;
        s.hits = 0;
        for (float t : m.hits)
            if (s.hits < 4)
                s.hitAt[s.hits++] = now + t;
        if (s.hits)
            s.pending = a;
        if (s.hits && m.hits[0] <= 0) // a cut at once
        {
            for (int k = 1; k < s.hits; k++)
                s.hitAt[k - 1] = s.hitAt[k];
            if (--s.hits == 0)
                s.pending = nullptr;
            CwHit(e, d, *a, s.hitDamage);
        }
        return;
    }
    if (d.idle >= 0 && !s.pending && !CwPluginPlays(w, now, s.idleAt) && now >= s.idleAt)
    {
        if (s.end >= 0) // (and the next one starts by the first)
        {
            CwSendAnim(w, s.end);
            s.idleAt = now + CwSeqTime(d, s.end, 0.5f);
            s.end = -1;
            s.combo = 0;
            return;
        }
        CwSendAnim(w, d.idle);
        bool loop = d.idle < (int)d.seqLoop.size() && d.seqLoop[d.idle];
        s.idleAt = now + (loop ? 1e5f : (std::max)(2.0f, CwSeqTime(d, d.idle, 5.0f)));
    }
}

static void CwFrame()
{
    if (!g_pGlobals || !*g_pGlobals)
        return;
    static std::string lastMap;
    static float last = 0;
    bool current = CwMapIsCurrent(), again = Now() < last; // again: another match on the same map (CgNewMatch, custom_guns.inl)
    last = Now();
    if (!current || lastMap != g_cwMap || again)
    {
        lastMap = current ? g_cwMap : "";
        for (auto& s : g_cw)
            s = CwPlayer();
        if (!current)
            return;
    }
    float now = Now();
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= maxClients && i < 65; i++)
    {
        if (g_cw[i].def < 0)
            continue;
        void* e = entOf ? entOf(i) : nullptr;
        if (!e || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
        {
            g_cw[i] = CwPlayer();
            continue;
        }
        CwPlayerFrame(e, g_cw[i], now);
    }
}

static void SafeCwHudFrame();
static void SafeCwFrame()
{
    SafeCwHudFrame(); // (custom_weapons.inl, below: the name and icon on this client's HUD)
    __try
    {
        CwFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("custom weapons: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}

// ---- the weapon's name and icon on this client's HUD
// client.dll keeps the melee weapon's HUD data per knife index (the knife row this client was told: 0x03b60df8):
// its icon's sprite (0x03b60dfc + index*4) and rectangle (0x03b61014 + index*16: left, right, top, bottom), loaded
// at each map from sprites/<name>.txt or sprites/weapon_<name>.txt (0x02a233d0 -> 0x02a20320 / 0x02a20550; 134 slots),
// and copied into the HUD's current icon by 0x02a590f0 (stdcall index). The weapon's name in the weapon selection
// comes from 0x02a1f7d0 (stdcall client weapon, SimpleUString out: for the knife, weapon +0x9c == 29, the item of
// that knife index, "<slot> <name>"; SimpleUString: +0 text or its pointer when +0x14 capacity > 7, +0x10 length,
// UTF-16). While this player's knife carries a custom weapon, botassist puts the weapon's icon in that knife index's
// slot (the game's own values are put back after) and its name in the selection. Done from the server frame: on this
// PC's own match that's the game's thread (a sprite is loaded through the engine's SPR_Load, 0x03a83998). On a match
// hosted by someone else nothing changes yet.
static const DWORD CL_KNIFE_INDEX = 0x03b60df8, CL_HUD_SPRITE = 0x03b60dfc, CL_HUD_RECT = 0x03b61014,
                   CL_SPR_LOAD = 0x03a83998, CL_HUD_REFRESH = 0x02a590f0, CL_WEAPON_NAME = 0x02a1f7d0;
static const int CL_HUD_SLOTS = 134, CL_WEAPON_ID = 0x9c, CL_ID_KNIFE = 29;
typedef int (*ClSprLoadFn)(const char* name);
typedef void(__stdcall* ClHudRefreshFn)(int index);
typedef void(__stdcall* ClWeaponNameFn)(void* weapon, void* out);
static ClWeaponNameFn g_clWeaponName;
static wchar_t g_cwHudName[64]; // the custom weapon's name while this player's knife carries one ("": the game's)

struct CwHud
{
    DWORD delta = 0;
    bool checked = false, ok = false;
    int applied = -1; // the knife index whose slot holds our icon
    int origSprite = 0, origRect[4] = {}, ourSprite = 0, ourRect[4] = {};
    std::string loadedFor; // "<map>|<sprite>" the sprite handle was loaded for
};
static CwHud g_cwHud;

static DWORD CwClientDelta()
{
    HMODULE cl = GetModuleHandleA("client.dll");
    return cl ? (DWORD)cl - ((IMAGE_NT_HEADERS*)((char*)cl + ((IMAGE_DOS_HEADER*)cl)->e_lfanew))->OptionalHeader.ImageBase : 0;
}

static void CwSetUString(unsigned char* str, const wchar_t* name)
{
    if (!Readable(str, 0x18))
        return;
    unsigned size = *(unsigned*)(str + 0x10), cap = *(unsigned*)(str + 0x14);
    if (cap < 1 || cap > 0x10000 || size > cap)
        return;
    unsigned short* buf = cap > 7 ? *(unsigned short**)str : (unsigned short*)str;
    if (!Readable(buf, (cap + 1) * 2))
        return;
    unsigned pre = 0; // the slot number and its space are kept
    while (pre < size && buf[pre] >= '0' && buf[pre] <= '9')
        pre++;
    if (pre && pre < size && buf[pre] == ' ')
        pre++;
    else
        pre = 0;
    unsigned n = (unsigned)wcslen(name);
    if (pre + n > cap)
    {
        // longer than its buffer ("1 M249" has room for 7 letters): client.dll makes the room itself (std::wstring::assign)
        static const DWORD CL_ASSIGN = 0x01e38580;
        static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0x8b, 0x45, 0x0c, 0x53, 0x56, 0x57, 0x8b, 0xf9 };
        unsigned char* assign = (unsigned char*)(CL_ASSIGN + (CwClientDelta()));
        wchar_t whole[80];
        if (pre + n < 80 && Readable(assign, sizeof(code)) && !memcmp(assign, code, sizeof(code)))
        {
            memcpy(whole, buf, pre * 2);
            memcpy(whole + pre, name, n * 2);
            ((void*(__fastcall*)(void*, void*, const wchar_t*, unsigned))assign)(str, nullptr, whole, pre + n);
            return;
        }
        n = cap - pre; // (it can't grow: cut)
    }
    memcpy(buf + pre, name, n * 2);
    buf[pre + n] = 0;
    *(unsigned*)(str + 0x10) = pre + n;
}

static void __stdcall HookedClWeaponName(void* weapon, void* out)
{
    g_clWeaponName(weapon, out);
    __try
    {
        int id = weapon && Readable((unsigned char*)weapon + CL_WEAPON_ID, 4) ? *(int*)((unsigned char*)weapon + CL_WEAPON_ID) : 0;
        auto gun = id > 0 ? g_cgHudNames.find(id) : g_cgHudNames.end();
        const wchar_t* name = id == CL_ID_KNIFE && gun == g_cgHudNames.end() ? g_cwHudName : gun != g_cgHudNames.end() ? gun->second.c_str() : L"";
        if (name[0])
            CwSetUString((unsigned char*)out, name);
        static bool told[64];
        if (name[0] && id < 64 && !told[id])
        {
            told[id] = true;
            Log("custom weapons: the HUD's weapon %d is named '%ls'", id, name);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

// client.dll as expected: the HUD refresh reads the icon table, the name function starts as it did
static bool CwHudCheck(DWORD delta)
{
    unsigned char* refresh = (unsigned char*)(CL_HUD_REFRESH + delta);
    unsigned char* name = (unsigned char*)(CL_WEAPON_NAME + delta);
    const unsigned char r[] = { 0x55, 0x8b, 0xec, 0x8b, 0x4d, 0x08, 0x8b, 0x04, 0x8d };
    const unsigned char n[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 };
    if (!Readable(refresh, 13) || memcmp(refresh, r, sizeof(r)) || *(DWORD*)(refresh + 9) != CL_HUD_SPRITE + delta)
        return false;
    if (!Readable(name, 10) || (memcmp(name, n, sizeof(n)) && name[0] != 0xe9))
        return false;
    return true;
}

static void CwHudRestore()
{
    CwHud& h = g_cwHud;
    if (h.applied < 0)
        return;
    int* sprite = (int*)(CL_HUD_SPRITE + h.delta) + h.applied;
    int* rect = (int*)(CL_HUD_RECT + h.delta) + h.applied * 4;
    if (*sprite == h.ourSprite) // (a new map's HUD reload already put the game's own back)
    {
        *sprite = h.origSprite;
        memcpy(rect, h.origRect, sizeof(h.origRect));
        ((ClHudRefreshFn)(CL_HUD_REFRESH + h.delta))(h.applied);
    }
    h.applied = -1;
}

static void CwHudFrame()
{
    CwHud& h = g_cwHud;
    HMODULE cl = GetModuleHandleA("client.dll");
    if (!cl)
        return;
    if (!h.checked)
    {
        h.checked = true;
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)cl + ((IMAGE_DOS_HEADER*)cl)->e_lfanew);
        h.delta = (DWORD)cl - nt->OptionalHeader.ImageBase;
        h.ok = CwHudCheck(h.delta);
        if (h.ok && *(unsigned char*)(CL_WEAPON_NAME + h.delta) == 0x55)
            g_clWeaponName =
                (ClWeaponNameFn)DetourCdecl((unsigned char*)(CL_WEAPON_NAME + h.delta), 10, (void*)HookedClWeaponName);
        Log("custom weapons: %s", h.ok ? "their names and icons go on this client's HUD"
                                        : "client.dll isn't the expected one: the HUD keeps the knife's name and icon");
    }
    if (!h.ok)
        return;
    // this player's custom weapon (a match on this PC)
    const CwDef* d = nullptr;
    void* you = YourEdict();
    int i = you ? CwIndex(you) : 0;
    if (i && g_cw[i].def >= 0 && g_cw[i].def < (int)g_cwDefs.size() && g_cwDefs[g_cw[i].def].ready && CwMapIsCurrent())
        d = &g_cwDefs[g_cw[i].def];
    if (!d)
    {
        g_cwHudName[0] = 0;
        CwHudRestore();
        return;
    }
    if (!MultiByteToWideChar(CP_UTF8, 0, d->name.c_str(), -1, g_cwHudName, 63))
        g_cwHudName[0] = 0;
    int index = *(int*)(CL_KNIFE_INDEX + h.delta);
    if (d->hudSprite.empty() || index < 0 || index >= CL_HUD_SLOTS)
    {
        CwHudRestore();
        return;
    }
    std::string want = g_cwMap + "|" + d->hudSprite;
    if (h.loadedFor != want)
    {
        CwHudRestore();
        std::string file = "sprites/" + d->hudSprite + ".spr";
        h.ourSprite = ((ClSprLoadFn) * (void**)(CL_SPR_LOAD + h.delta))(file.c_str());
        memcpy(h.ourRect, d->hudRect, sizeof(h.ourRect));
        h.loadedFor = want;
        Log("custom weapons: HUD icon %s loaded for the %s (sprite %d, knife index %d)", d->hudSprite.c_str(),
            d->name.c_str(), h.ourSprite, index);
    }
    if (h.ourSprite <= 0)
        return;
    if (h.applied >= 0 && h.applied != index)
        CwHudRestore();
    int* sprite = (int*)(CL_HUD_SPRITE + h.delta) + index;
    int* rect = (int*)(CL_HUD_RECT + h.delta) + index * 4;
    if (h.applied == index && *sprite == h.ourSprite && !memcmp(rect, h.ourRect, sizeof(h.ourRect)))
        return;
    // ours put in (again, if the game reloaded its HUD meanwhile): the game's own values kept for later
    h.origSprite = *sprite;
    memcpy(h.origRect, rect, sizeof(h.origRect));
    *sprite = h.ourSprite;
    memcpy(rect, h.ourRect, sizeof(h.ourRect));
    ((ClHudRefreshFn)(CL_HUD_REFRESH + h.delta))(index);
    h.applied = index;
}

static void SafeCwHudFrame()
{
    __try
    {
        CwHudFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("custom weapons: exception 0x%08lX on the HUD (ignored)", GetExceptionCode());
    }
}

// ---- console
static void CmdCwList()
{
    bool looks = ClConsoleList();
    looks |= CeConsoleList();
    if (g_cwDefs.empty() && !CgOn())
    {
        if (looks)
            return;
        Con("custom weapons: none (Bin\\botassist_mods\\<mod>\\mod.json, Mods\\<mod>\\mod.json; read at each map)\n");
        return;
    }
    for (auto& d : g_cwDefs)
        Con("  %-16s %-24s %-20s %s\n", d.id.c_str(), d.name.c_str(), d.mod.c_str(),
            d.ready ? "on this map" : "not on this map (its maps list, or files missing)");
    CgConsoleList();
}

static void CmdCwGive()
{
    const char* id = g_CmdArgv(1);
    if (!id || !*id)
    {
        Con("cw_give <id>: a custom weapon in place of your knife or gun (cw_list shows them)\n");
        return;
    }
    void* you = YourEdict();
    if (!you)
    {
        Con("cw_give: you aren't in a match\n");
        return;
    }
    if (CgConsoleGive(you, id) || ClConsoleGive(you, id) || CeConsoleGive(id))
        return;
    int d = CwFind(id);
    if (d < 0)
        d = CwFind(ModId(id).c_str());
    if (d < 0)
        Con("cw_give: no custom weapon '%s' (cw_list)\n", id);
    else if (!g_cwDefs[d].ready)
        Con("cw_give: '%s' isn't on this map (its maps list, or its files are missing)\n", id);
    else if (CwGive(you, g_cwDefs[d].id.c_str(), true))
        Con("cw_give: the %s is yours until you die\n", g_cwDefs[d].name.c_str());
}
