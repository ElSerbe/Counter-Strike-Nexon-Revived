// ---------------------------------------------------------------- weapon balance (zombie modes, the room's option)
// Some weapons do many times the damage of others of their type. With the room's weapon balance on (the host: Extra
// Settings, AI Players page or /balance in the room's chat; on by default where people can be zombies; CSNZ_Server says it in /api/matchbots only for the
// modes it applies to), the damage a human's weapon does to a zombie is scaled so that what it does in a second of a fight comes near
// what its group should do ("@target" in botassist_balance.txt: its type, and fast or slow firing), between WeaponBalanceLeast (0.1) and
// WeaponBalanceMost (12; a melee weapon with its own measure WB_MELEE_PVE or WB_MELEE_PVP times that: a plain knife does 10 a second
// where a good one does 1400, but one stab at the head takes it all at once) times. WB_EVEN of the difference, not all of it: the better weapon stays the better one, two or three times and
// not a hundred. (Until 2027-01-01 the target was the top of each group, worked out from its own weapons, so the odd ones set it: pistols
// did more than rifles; and the special weapons, the knives, 60 variants and Nexon's last weapons weren't in the table at all: a Soul
// Reaper did 65 times an ordinary rifle's damage with the balance on.)
// Zombies with a lot of health (Zombie War: 22500-37500) take more besides: health / WB_HP_REF times, at most
// WB_HP_MAX; the players' zombies with little take less, down to WB_HP_MIN. Off, nothing changes. (Until 2026-11-20 the target was the group's median, x0.25-2 and no health factor:
// the user saw zombies nearly immortal, 200-400 damage a second against 30000 health.)
// The monsters of the scenarios (modes 15, 28 and 59): each map has up to seven grades of difficulty that only multiply their health (by 1, 4,
// 7, 10, 20 and 30; Rendezvous by 20 to 140 and more), and the newer maps have more of it to begin with. That was made for the last weapons:
// of all of them 27% could kill the last grade's ordinary zombie in 5 seconds, and ten people with ordinary guns needed hours for a boss.
// So there every weapon does more to what has more health (WbLift), less than it grows: one of 2000 falls in a second and a half, one of 20000
// in three; and to a boss, what lets those who are there kill it in some minutes. What's thrown and the mode weapons too.
// (2027-01-01; simulated for every weapon, map and grade.)
//
// Where: every player's TakeDamage (CBasePlayer 0x114d7030 and the bots' overrides, vtable slot 0x44, thiscall
// inflictor, attacker entvars, damage, bits, one more; ret 0x14) and in Zombie Scenario, Zombie Shelter and Zombie
// Disaster Zone the zombie monsters' (same slot): each class's vtable is hooked when one of its entities is seen
// (g_wbOrig keeps the game's function per vtable). Only hits from a human player on a zombie (player +0x2166) or such
// a monster; grenades and mode weapons (hero's, Shelter's...: not in the table) are left alone.
//
// What each weapon does in a second of a fight comes in the table, measured in the players' recordings (gen_weapon_measures.py) or, where
// nobody used it enough, from the shop's numbers (gen_weapon_balance.py). It goes on being measured the same way in every zombie match,
// balance on or off, from the damage before scaling: the WB_WINDOW second stretches in which somebody hits something with it, by what the
// same weapon does in that mode and in an AI player's hands ("@mode"). The totals are kept in botassist_weapon_damage.txt. Until a weapon
// has WB_SURE seconds measured, there or here, its scale stays between WB_SOFT_MIN and WB_SOFT_MAX (the guesses can be far off).
static const DWORD MP_PLAYER_TAKEDAMAGE = 0x114d7030;
static const int VT_TAKEDAMAGE = 0x44 / 4;
static const float WB_BOSS_HP = 100000.0f;
static const float WB_EVEN = 0.8f, WB_HP_REF = 10000.0f, WB_HP_MAX = 3.0f, WB_HP_MIN = 0.35f;
// against monsters: what an ordinary weapon does a second there once evened out; how much of the health past that is made up for; how long
// a boss of 3,000,000 lasts and how that grows with its health; and the part of the time people spend hitting it (the recordings': 20-90%)
static const float WB_MONSTER_BASE = 1224.0f, WB_LIFT = 0.65f, WB_BOSS_SECONDS = 100.0f, WB_BOSS_GROWS = 0.3f, WB_BOSS_BUSY = 0.4f;
static int g_wbPeople = 1; // people and AI players alive in a scenario
static std::vector<float> g_wbCommon; // healths past WB_BOSS_HP that ordinary zombies have in this map's grade: WB_CROWD alive at once with it
static const int WB_CROWD = 4;
static const int WB_EV_MAX_HEALTH = 0x1dc;
static const float WB_MELEE_PVE = 4.0f, WB_MELEE_PVP = 2.0f;
static const float WB_WINDOW = 5.0f, WB_PRIOR = 20.0f, WB_SURE = 30.0f, WB_SOFT_MIN = 0.5f, WB_SOFT_MAX = 2.5f,
                   WB_KEEP = 600.0f; // seconds of measures kept per weapon (older ones fade)
static const float WB_SHOT_NOMINAL = 0.4f; // what a mod's shot does in a fight, of what its numbers say
static const int MODE_ZOMBIE_SCENARIO_WB = 15, MODE_ZOMBIE_SHELTER_WB = 28, MODE_ZSRIFT_WB = 59;

struct WbWeapon
{
    int group = 0;
    float guess = 0, sure = 0; // damage a second of a fight, and the seconds it was measured for (0: a guess from the shop's numbers)
    double dmg = 0, secs = 0; // measured here
    float scale = 1;
    float least = 0; // a mod's gun: the least scale while it isn't measured (0: WB_SOFT_MIN)
    bool logged = false;
};
struct WbRun // what a player has hit with in this stretch of WB_WINDOW seconds
{
    int window = -1;
    std::vector<std::string> keys;
};
static std::unordered_map<std::string, WbWeapon> g_wb;
static std::unordered_map<int, std::string> g_wbMelee; // a melee weapon's item number -> its name in the table
static const int WB_MELEE_ITEM = 0x215e; // the player's (a short)
static std::unordered_map<void*, TakeDamageFn> g_wbOrig; // vtable -> its TakeDamage
static WbRun g_wbRun[65];
static std::unordered_map<int, float> g_wbTarget;                 // group -> the damage a second it's brought near to
static std::unordered_map<int, std::pair<float, float>> g_wbPlace; // mode -> what the same weapon does there, a person's and an AI player's
static volatile LONG g_wbOn = 0; // this match: the room's option (FetchMatchBots)
static bool g_wbDirty = false, g_wbLoaded = false, g_wbNeedCalc = true;
static float g_wbNextHook = 0, g_wbNextSave = 0, g_wbNextCalc = 0;
static DWORD g_wbMpLo = 0, g_wbMpHi = 0;

static volatile LONG g_wbTell = 0; // the mode is one it applies to: each person is told whether it's on

static void WbSetMatch(int on, int applies)
{
    InterlockedExchange(&g_wbOn, on ? 1 : 0);
    InterlockedExchange(&g_wbTell, on || applies ? 1 : 0);
    Log("weapon balance: %s for this match", on ? "ON (weapon damage against zombies evened out by type)" : "off");
}

static std::string WbFile(const char* name)
{
    return std::string(g_dir) + name;
}

static void WbLoad()
{
    g_wbLoaded = true;
    g_wb.clear();
    g_wbTarget.clear();
    g_wbPlace.clear();
    g_wbMelee.clear();
    if (FILE* f = fopen(WbFile("botassist_balance.txt").c_str(), "r"))
    {
        char line[256], key[128];
        int group;
        float guess, sure;
        while (fgets(line, sizeof(line), f))
        {
            sure = 0;
            if (sscanf(line, "@melee %d %127s", &group, key) == 2)
            {
                g_wbMelee[group] = key;
                continue;
            }
            if (line[0] == ';' || sscanf(line, "%127s %d %f %f", key, &group, &guess, &sure) < 3)
                continue;
            if (!strcmp(key, "@target"))
                g_wbTarget[group] = guess;
            else if (!strcmp(key, "@mode"))
                g_wbPlace[group] = { (std::max)(0.1f, guess), (std::max)(0.1f, sure) };
            else
            {
                WbWeapon& w = g_wb[key];
                w.group = group;
                w.guess = guess;
                w.sure = sure;
            }
        }
        fclose(f);
    }
    int measured = 0;
    if (FILE* f = fopen(WbFile("botassist_weapon_damage.txt").c_str(), "r"))
    {
        char line[256], key[128];
        double dmg, secs;
        while (fgets(line, sizeof(line), f))
            if (line[0] != ';' && sscanf(line, "%127s %lf %lf", key, &dmg, &secs) == 3 && secs > 0)
            {
                WbWeapon& w = g_wb[key];
                w.dmg = dmg;
                w.secs = secs;
                measured++;
            }
        fclose(f);
    }
    Log("weapon balance: %d weapons in botassist_balance.txt, %d measured before", (int)g_wb.size(), measured);
}

static void WbSave()
{
    g_wbDirty = false;
    std::vector<std::pair<std::string, const WbWeapon*>> list;
    for (auto& kv : g_wb)
        if (kv.second.secs > 0)
            list.push_back({ kv.first, &kv.second });
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first < b.first; });
    FILE* f = fopen(WbFile("botassist_weapon_damage.txt").c_str(), "w");
    if (!f)
        return;
    fprintf(f, "; weapon balance: damage to zombies measured per weapon (before scaling, as in Zombie Hero): <class> <damage> <seconds of fights>\n"
               "; written by botassist; delete it to measure again from scratch\n");
    for (auto& e : list)
        fprintf(f, "%s %.0f %.2f\n", e.first.c_str(), e.second->dmg, e.second->secs);
    fclose(f);
    // with the balance on: the scales now of the most used weapons (the first-use lines come before any measure)
    static int reports = 0;
    if (!g_wbOn || reports++ >= 30)
        return;
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.second->secs > b.second->secs; });
    std::string s;
    char b[96];
    for (size_t i = 0; i < list.size() && i < 12; i++)
    {
        const WbWeapon& w = *list[i].second;
        snprintf(b, sizeof(b), "%s%s x%.2f (%.0f/s, %.0f s)", i ? ", " : "", list[i].first.c_str() + 7, w.scale,
                 w.dmg / w.secs, w.secs);
        s += b;
    }
    Log("weapon balance now: %s", s.c_str());
}

// what brings a weapon that does `dps` near its group's target
static float WbEven(int group, float dps)
{
    auto it = g_wbTarget.find(group);
    return it == g_wbTarget.end() || it->second <= 0 || dps <= 0 ? 1.0f : powf(it->second / dps, WB_EVEN);
}

// a mod's gun with its own shots (custom_guns.inl), when the shot isn't of a gun it can be measured as: only what its author wrote is known
static float WbShotScale(int group, float dps)
{
    return (std::max)(WB_SOFT_MIN, (std::min)(WB_SOFT_MAX, WbEven(group, dps * WB_SHOT_NOMINAL)));
}
static int CsBalance(void* self, void* attacker, unsigned char* p, float* scale, std::string& key, float* times); // custom_guns.inl
static const struct CsShot* CsNow();
static float CsFactor(void* self);
static float CpShieldDamage(void* self, float damage); // custom_powers.inl

// every weapon's scale from what the table says and what was measured here
static bool WbZombieMonsterMode();
static void WbCalc()
{
    g_wbNeedCalc = false;
    const float melee = WbZombieMonsterMode() ? WB_MELEE_PVE : WB_MELEE_PVP;
    for (auto& kv : g_wb)
    {
        WbWeapon& w = kv.second;
        w.scale = 1;
        if (!w.group)
            continue;
        const float before = w.guess > 0 ? w.sure + WB_PRIOR : 0; // (seconds the table's number is worth)
        const double secs = before + w.secs;
        if (secs < WB_SURE / 3)
            continue;
        const float est = (float)((w.guess * before + w.dmg) / secs);
        const float sure = (float)(std::min)(1.0, (w.sure + w.secs) / WB_SURE);
        const float least = w.least > 0 ? (std::max)(cfg.wbMin, w.least) : WB_SOFT_MIN;
        const float lo = least + (cfg.wbMin - least) * sure, most = cfg.wbMax * (w.group / 10 == 11 && w.sure >= WB_SURE ? melee : 1.0f),
                    hi = WB_SOFT_MAX + (most - WB_SOFT_MAX) * sure;
        w.scale = (std::max)(lo, (std::min)(hi, WbEven(w.group, est)));
    }
}

static bool WbZombieMonsterMode()
{
    int m = GameMode();
    return m == MODE_ZOMBIE_SCENARIO_WB || m == MODE_ZOMBIE_SHELTER_WB || m == MODE_ZSRIFT_WB;
}

static float SafeBdLimit(void* self, void* attacker, float damage); // bot_damage.inl: what the AI players do to zombies

static bool WbInMp(const void* p)
{
    return (DWORD)p >= g_wbMpLo && (DWORD)p < g_wbMpHi;
}

// the class name of the weapon in a player's hand ("" when none)
static std::string WbHeld(unsigned char* player)
{
    unsigned char* it = ItemHandle(player + PLAYER_ACTIVE_ITEM);
    unsigned char* pev = it && Readable(it + 8, 4) ? *(unsigned char**)(it + 8) : nullptr;
    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    std::string s = cls ? cls : "";
    for (auto& ch : s)
        ch = (char)tolower(ch);
    return s;
}

// what the balance knows it by: the same, but for the melee weapons, which are all of the class weapon_knife: the name of the model the
// others see in the hand ("p_katana.mdl"; some have one for each of their shapes, "_a", "_b"...). When the model isn't called as the
// weapon (Crow-9's p_crow9a, the six Murasame's p_murasame, SfSword's p_sfsword_on) or is another one's too (Zombie Hero Classic's), the
// number of the melee weapon the player has says it.
static std::string WbKey(unsigned char* player)
{
    std::string s = WbHeld(player);
    if (s != "weapon_knife" || !Readable(player + 8, 4))
        return s;
    unsigned char* pev = *(unsigned char**)(player + 8);
    const char* model = pev && Readable(pev + EV_WEAPONMODEL, 4) ? String(*(int*)(pev + EV_WEAPONMODEL)) : nullptr;
    const char* name = model ? strstr(model, "p_") : nullptr;
    if (!name)
        return s;
    std::string own = "weapon_" + std::string(name + 2, strcspn(name + 2, "."));
    for (auto& ch : own)
        ch = (char)tolower(ch);
    auto item = g_wbMelee.end();
    if (Readable(player + WB_MELEE_ITEM, 2))
        item = g_wbMelee.find(*(unsigned short*)(player + WB_MELEE_ITEM));
    // (not when the model is another weapon's: that number may be of the one before)
    if (item != g_wbMelee.end() && g_wb.count(item->second) && (!g_wb.count(own) || !own.compare(0, 11, item->second, 0, 11)))
        return item->second;
    if (!g_wb.count(own) && own.size() > 9 && own[own.size() - 2] == '_' && g_wb.count(own.substr(0, own.size() - 2)))
        own.resize(own.size() - 2);
    for (size_t n = own.size(); !g_wb.count(own) && --n >= 11;)
        if (g_wb.count(own.substr(0, n)))
            own.resize(n);
    return own;
}

static bool WbBossHealth(float health)
{
    return health >= WB_BOSS_HP && std::find(g_wbCommon.begin(), g_wbCommon.end(), health) == g_wbCommon.end();
}

static float WbLift(float health)
{
    if (!WbBossHealth(health))
        return powf((std::max)(1.0f, health / WB_MONSTER_BASE), WB_LIFT);
    const float seconds = WB_BOSS_SECONDS * powf(health / 3000000.0f, WB_BOSS_GROWS);
    return (std::max)(1.0f, health / (g_wbPeople * seconds * WB_BOSS_BUSY) / WB_MONSTER_BASE);
}

// the damage of one hit, measured and (balance on) scaled
// zombie_economy.inl: the kind of what's in a player's hand
static int WbGroupHeld(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    if (!p || !Readable(p, 0x2170))
        return 0;
    auto it = g_wb.find(WbKey(p));
    return it != g_wb.end() ? it->second.group : 0;
}

static float WbDamage(void* self, void* inflictor, void* attacker, float damage)
{
    if (g_prismReferenceDamage)
        return damage;
    if (damage <= 0 || !attacker || !Readable(attacker, EV_CONTAINING_ENTITY + 4))
        return damage;
    unsigned char* victim = (unsigned char*)self;
    unsigned char* vpev = Readable(victim + 8, 4) ? *(unsigned char**)(victim + 8) : nullptr;
    if (!vpev || !Readable(vpev, EV_CONTAINING_ENTITY + 4))
        return damage;
    int vflags = *(int*)(vpev + EV_FLAGS);
    bool zombie = (vflags & FL_CLIENT) ? Readable(victim + 0x2166, 1) && victim[0x2166]
                                       : (vflags & FL_MONSTER) && WbZombieMonsterMode();
    if (!zombie)
        return damage;
    void* aed = *(void**)((unsigned char*)attacker + EV_CONTAINING_ENTITY);
    unsigned char* ap = aed ? (unsigned char*)PrivateOf(aed) : nullptr;
    if (!ap || !(F<int>(Vars(aed), EV_FLAGS) & FL_CLIENT) || !Readable(ap, 0x2170) || ap[0x2166])
        return damage; // not a human player's
    const float health = Readable(vpev + WB_EV_MAX_HEALTH, 4) ? *(float*)(vpev + WB_EV_MAX_HEALTH) : 0;
    const float rest = g_wbOn && !(vflags & FL_CLIENT) ? damage * WbLift(health) : damage; // what isn't evened out
    std::string key;
    if (inflictor && inflictor != attacker && Readable(inflictor, 4))
    {
        const char* icls = String(*(int*)inflictor);
        const char* end = icls ? strstr(icls, "grenade") : nullptr;
        if (end)
        {
            // what a weapon launches has its name (oicw_grenade): that weapon's. Any other is a grenade (the hand may hold anything by then)
            if (end > icls + 1 && end[-1] == '_')
                key = "weapon_" + std::string(icls, end - 1 - icls);
            if (key.empty() || !g_wb.count(key))
                return rest;
        }
    }
    float modScale = 1, times = 1;
    int mod = key.empty() ? CsBalance(self, aed, ap, &modScale, key, &times) : 3;
    if (mod == 2)
        return rest;
    if (mod == 3)
        mod = 0;
    else
        key = WbKey(ap);
    auto it = g_wb.find(key);
    if (mod)
        key = "a mod's gun";
    else if (key.empty() || it == g_wb.end() || !it->second.group)
        return rest; // a mode weapon: never balanced, not measured

    // the measure
    int idx = g_IndexOfEdict ? g_IndexOfEdict(aed) : 0;
    float now = Now();
    if (idx > 0 && idx < 65 && !mod)
    {
        WbRun& r = g_wbRun[idx];
        WbWeapon& w = it->second;
        const int window = (int)(now / WB_WINDOW);
        if (r.window != window)
        {
            r.window = window;
            r.keys.clear();
        }
        if (std::find(r.keys.begin(), r.keys.end(), key) == r.keys.end())
        {
            r.keys.push_back(key);
            w.secs += WB_WINDOW;
        }
        auto place = g_wbPlace.find(GameMode());
        const bool bot = (F<int>(Vars(aed), EV_FLAGS) & FL_FAKECLIENT) != 0;
        w.dmg += damage * times / (place == g_wbPlace.end() ? (bot ? 0.5f : 1.0f) : bot ? place->second.second : place->second.first);
        if (w.secs > WB_KEEP)
        {
            w.dmg *= WB_KEEP / w.secs;
            w.secs = WB_KEEP;
        }
        g_wbDirty = g_wbNeedCalc = true;
    }

    if (!g_wbOn)
        return damage;
    static WbWeapon ofMod;
    ofMod.scale = modScale;
    WbWeapon& w = mod ? ofMod : it->second;
    const float maxHp = health;
    // (a player zombie's health before the room's zombie health option: it would undo part of it)
    float classHp = vflags & FL_CLIENT ? maxHp / ZombieHealthScale() : maxHp;
    float hpScale = vflags & FL_CLIENT ? (std::max)(1.0f, (std::min)(WB_HP_MAX, classHp / WB_HP_REF)) : WbLift(maxHp);
    // Players' zombies with little health (Darkness: 3000) are killed in two seconds by any weapon that does as the strongest of its
    // type: less of it there, and never less than what the weapon does by itself unless it's one of the strong (2026-12-24)
    if ((vflags & FL_CLIENT) && classHp > 0 && classHp < WB_HP_REF)
    {
        hpScale = (std::max)(WB_HP_MIN, classHp / WB_HP_REF);
        if (w.scale >= 1)
            hpScale = (std::max)(hpScale, 1 / w.scale);
    }
    if (!(vflags & FL_CLIENT) && WbBossHealth(maxHp))
    {
        // a boss (Zombie Scenario's: 3,000,000 health): by what its health asks of those who are there, then cfg.wbBoss of that. With x3 for
        // its health and up to x4 for the weapon it went down in moments (user, 2026-11-28: "it should last easily 10 times longer"); with
        // x1.5 at most (until 2027-01-01) only the last weapons could kill it
        float k = w.scale * hpScale * cfg.wbBoss;
        static std::map<unsigned char*, float> reported; // (with two bosses at once, "not the last one" was every shot)
        auto told = reported.find(vpev);
        if (told == reported.end() || now - told->second > 60 || now < told->second)
        {
            reported[vpev] = now;
            Log("weapon balance: a boss (%.0f health): weapons do x%.2f of their normal damage to it (%s: x%.2f)", maxHp, k,
                key.c_str(), k);
        }
        return damage * k;
    }
    if (!w.logged)
    {
        w.logged = true;
        static int reports = 0;
        if (reports++ < 60)
            Log("weapon balance: %s does x%.2f to zombies (group %d, %.0f s measured), x%.2f more on this %.0f-health zombie",
                key.c_str(), w.scale, w.group, w.sure + w.secs, hpScale, maxHp);
    }
    return damage * w.scale * hpScale;
}

static float SafeWbDamage(void* self, void* inflictor, void* attacker, float damage)
{
    __try
    {
        return WbDamage(self, inflictor, attacker, damage);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("weapon balance: exception 0x%08lX (damage left as it was)", GetExceptionCode());
        return damage;
    }
}

static void SafeGdmOnDamage(void* victim, void* attacker, float damage); // modes/gun_deathmatch.inl: hits per weapon
static float SafeBpBeforeDamage(void* victim,void* attacker,float damage,int bits);
static float SafeAcBeforeDamage(void* victim,void* attacker,float damage,int bits);
static float SafeSboBeforeDamage(void* victim,float damage);
static float SafeMraBeforeDamage(void* victim,float damage);
static float SafeGnoBeforeDamage(void* victim,float damage);
static bool FlailBlocksDamage(void* victim);
static bool BlitzBlocksDamage(void* victim);
static bool SafeGbShieldBlocks(void* victim, void* attacker, float damage, bool infectionOnly);
static void SafeGbCreditHit(void* victim, void* attacker, float damage);
static float SafeSfOnDamage(void* victimPriv, void* attackerPev, float damage); // scifi_weapons.inl: shields, moves
static float SafeAotDamage(void* self, void* inflictor, void* attacker, float damage); // modes/attack_on_titan.inl: napes
static bool SafeAotNoFall(void* self, int bits); // modes/attack_on_titan.inl: no fall damage for the gear's users
static bool PwOn(); // play_weapons.inl: the play data is being recorded
static void SafePwOnDamage(void* victimPev, void* inflictor, void* attacker, float raw, float bal, float before);
static bool SafeStudioNoFall(void* self, int bits); // studio_player.inl: the Studio rooms without fall damage

static bool CpSafe(void* self); // custom_powers.inl: a mod's moment in which nothing hurts
static bool CgOn(); // custom_guns.inl: the guns of the mods
static float SafeCgOnDamage(void* self, void* inflictor, void* attacker, float damage);
static bool SafeDcBlocks(void* self, void* attacker, int bits); // dice.inl: the room's dice and events
static float SafeDcDamage(void* self, void* attacker, float damage);
static float SafeCgObjectDamage(void* inflictor, void* attacker, float damage);
static void* SafeCsInflictor(void* inflictor, void* attacker); // custom_guns.inl: who hits, for the game
static void SafeCgAfterDamage(void* self, void* inflictor, void* attacker, float before);

static float SafeNbBeforeDamage(void* victim,void* attacker,float damage);
static void SafeNbAfterDamage(void* victim,void* attacker,float before);
static void SafeHfAfterDamage(void* victim,void* attacker);
static bool SafeNbArmorBlocks(void* victim,void* attacker,float damage);

static float SafeUmBeforeDamage(void* victim,void* attacker,float damage);
static void SafeUmAfterDamage(void* victim,void* attacker,float before);

static float SafeGncBeforeDamage(void* victim,float damage);
static bool GibOn(); // gibs.inl: the bodies burst in this room
static void SafeGibOnDamage(void* self, void* inflictor, void* attacker, float damage, int bits, float before);

// Calculate the damage part bonus before entering the game's damage callback.
// The two native collectors skip only damage records during this one hit, so
// the same bonuses cannot be applied twice. Other part effects stay native.
static int PartRepairTakeDamage(TakeDamageFn fn, void* self, void* edx, void* inflictor,
                                void* attacker, float damage, int bits, int extra)
{
    void* applied = nullptr;
    damage = PartRepairDamage(attacker, inflictor, damage, bits, g_fvApplying, &applied);
    void* previous = g_partAppliedPlayer;
    void* previousBoss=g_partBossDamagePlayer;
    if (applied) g_partAppliedPlayer = applied;
    auto v=F<unsigned char*>((unsigned char*)self,8);
    void* victim=v?F<void*>(v,EV_CONTAINING_ENTITY):nullptr;
    if(victim&&SfBoss(victim)&&attacker&&Readable((unsigned char*)attacker+EV_FLAGS,4)&&(F<int>((unsigned char*)attacker,EV_FLAGS)&FL_CLIENT))
        g_partBossDamagePlayer=PrivateOf(F<void*>((unsigned char*)attacker,EV_CONTAINING_ENTITY));
    __try
    {
        return fn(self, edx, inflictor, attacker, damage, bits, extra);
    }
    __finally { g_partAppliedPlayer = previous;g_partBossDamagePlayer=previousBoss; }
}

// Scenario brush entities use their own TakeDamage methods. Observe the actual
// health change and use the same native damage-number channel as actor hits.
struct WbObstacleReport {
    void* shooter;
    void* target;
    bool reported;
    WbObstacleReport* parent;
};
static thread_local WbObstacleReport* g_wbObstacleReport = nullptr;
using WbDamageNumberFn = void(__fastcall*)(void*, void*, int, int, int, void*, void*, SfDmgInfo*);
static WbDamageNumberFn g_wbDamageNumber = nullptr;

static void __fastcall WbObserveDamageNumber(void* rules, void* edx, int type, int flags, int damage,
                                             void* shooter, void* target, SfDmgInfo* info)
{
    for (auto report = g_wbObstacleReport; report; report = report->parent)
        if (report->shooter == shooter && report->target == target && damage > 0)
            report->reported = true;
    g_wbDamageNumber(rules, edx, type, flags, damage, shooter, target, info);
}

static void WbInstallDamageNumberObserver()
{
    if (g_wbDamageNumber) return;
    const unsigned char prologue[] = {0x55, 0x8b, 0xec, 0x56, 0x8b, 0x75, 0x14};
    g_wbDamageNumber = reinterpret_cast<WbDamageNumberFn>(DetourChecked(
        0x1141be90, prologue, sizeof(prologue), (void*)WbObserveDamageNumber, "Scenario breakable damage numbers"));
}

static void WbSendObstacleDamage(const FvIdentity& shooter, const FvIdentity& target, float damage, int bits)
{
    if (damage < 1.f || !FvValid(shooter) || !FvValid(target)) return;
    void* rules = *(void**)(0x121cac30 + g_mpDelta);
    auto table = rules && Readable(rules, 4) ? *(void***)rules : nullptr;
    const int slot = 0x3f0 / 4;
    if (!table || !Readable(table + slot, 4) || !table[slot]) return;
    SfDmgInfo info;
    SfFillDmgInfo(info);
    using SendDamage = void(__fastcall*)(void*, void*, void*, void*, float, int*, SfDmgInfo*);
    __try {
        ((SendDamage)table[slot])(rules, nullptr, shooter.priv, target.priv, damage, &bits, &info);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static int WbObstacleDamage(TakeDamageFn original, void* self, void* edx, void* inflictor,
                             void* attacker, float damage, int bits, int extra, void* victim)
{
    auto av = (unsigned char*)attacker;
    void* shooterEdict = av && Readable(av + EV_FLAGS, 4) && (F<int>(av, EV_FLAGS) & FL_CLIENT)
        ? F<void*>(av, EV_CONTAINING_ENTITY) : nullptr;
    if (!shooterEdict || damage <= 0 || !SfObstacle(victim, shooterEdict))
        return original(self, edx, inflictor, attacker, damage, bits, extra);

    const FvIdentity shooter = FvId(shooterEdict), target = FvId(victim);
    const float before = F<float>(Vars(victim), EV_HEALTH);
    WbObstacleReport report = {shooter.priv, target.priv, false, g_wbObstacleReport};
    int result;
    g_wbObstacleReport = &report;
    __try {
        result = original(self, edx, inflictor, attacker, damage, bits, extra);
    } __finally {
        g_wbObstacleReport = report.parent;
    }
    if (!report.reported && FvValid(target)) {
        float dealt = before - (std::max)(0.f, F<float>(Vars(victim), EV_HEALTH));
        WbSendObstacleDamage(shooter, target, dealt, bits);
    }
    return result;
}

static bool DebugStableBulletHit(void* host, int damageBits);

static int __fastcall WbTakeDamage(void* self, void* edx, void* inflictor, void* attacker, float damage, int bits, int extra)
{
    auto it = g_wbOrig.find(*(void**)self);
    if (it == g_wbOrig.end())
        return 0; // can't happen: only hooked vtables get here
    auto entityVars = Readable((unsigned char*)self + 8, 4) ? F<unsigned char*>((unsigned char*)self, 8) : nullptr;
    void* entity = entityVars ? F<void*>(entityVars, EV_CONTAINING_ENTITY) : nullptr;
    if (entity && !SfActor(entity))
        return WbObstacleDamage(it->second, self, edx, inflictor, attacker, SafeCgObjectDamage(inflictor, attacker, damage), bits, extra, entity);
    if (SafeAotNoFall(self, bits) || SafeStudioNoFall(self, bits))
        return 0; // (not even the game's: no pain sound, no punch)
    if (SafeDcBlocks(self, attacker, bits))
        return 0;
    unsigned char* pev = (PwOn() || ZeOn() || CgOn() || GibOn()) && Readable((unsigned char*)self + 8, 4) ? *(unsigned char**)((unsigned char*)self + 8) : nullptr;
    float raw = damage, before = pev && Readable(pev + EV_HEALTH, 4) ? *(float*)(pev + EV_HEALTH) : 0;
    // Infection can happen before HP damage is considered. Check the raw hit.
    if (SafeGbShieldBlocks(self, attacker, damage, true)) return 0;
    if (SafeFvArmorEarlyBlocks(self, attacker, damage)) return 0;
    // Consume Soul Armor before native zombie damage can infect the player.
    if(SafeNbArmorBlocks(self,attacker,damage))return 0;
    // Arcana's temporary protection must stop zombie infection as well as HP
    // damage: return before entering the native TakeDamage callback.
    if(damage>0&&SafeAcBeforeDamage(self,attacker,damage,bits)<=0)return 0;
    // Stop the native callback too: zero HP damage alone can still infect
    // a human during Ascalon VI's protected Boomerang skill.
    if(damage>0&&SafeGnoBeforeDamage(self,damage)<=0)return 0;
    if(damage>0&&CpSafe(self))return 0;
    if(damage>0&&FlailBlocksDamage(self))return 0;
    if(damage>0&&BlitzBlocksDamage(self))return 0;
    if(damage>0&&SafeMraBeforeDamage(self,damage)<=0)return 0;
    if(damage>0&&SafeSboBeforeDamage(self,damage)<=0)return 0;
    if(damage>0&&SafeGncBeforeDamage(self,damage)<=0)return 0;
    SafeGdmOnDamage(self, attacker, damage);
    damage = SafeSfOnDamage(self, attacker, damage);
    damage = SafeBpBeforeDamage(self, attacker, damage, bits);
    float finalDamage = SafeAotDamage(self, inflictor, attacker, SafeWbDamage(self, inflictor, attacker, damage));
    if (CsNow())
        finalDamage *= CsFactor(self);
    if (CgOn())
        finalDamage = SafeCgOnDamage(self, inflictor, attacker, finalDamage);
    finalDamage = SafeDcDamage(self, attacker, finalDamage);
    finalDamage = SafeBdLimit(self, attacker, finalDamage);
    if (finalDamage > 0 && (finalDamage = CpShieldDamage(self, finalDamage)) <= 0)
        return 0;
    if (SafeGbShieldBlocks(self, attacker, finalDamage, false))
        return 0;
    SafeGbCreditHit(self, attacker, finalDamage);
    float umBefore = SafeUmBeforeDamage(self, attacker, finalDamage);
    float nbBefore = SafeNbBeforeDamage(self, attacker, finalDamage);
    // Native damage may apply an impulse directly. Preserve living boss motion
    // only for player attacks; do not interfere with boss AI or death physics.
    auto victimVars = Readable((unsigned char*)self + 8, 4) ? F<unsigned char*>((unsigned char*)self, 8) : nullptr;
    void* victim = victimVars ? F<void*>(victimVars, EV_CONTAINING_ENTITY) : nullptr;
    bool preserveMotion = victim && SfBoss(victim) && attacker &&
        Readable((unsigned char*)attacker + EV_FLAGS, 4) && (F<int>((unsigned char*)attacker, EV_FLAGS) & FL_CLIENT);
    bool stableHit = victim && DebugStableBulletHit(victim, bits) &&
        Readable(static_cast<unsigned char*>(self) + 0x2df8, 8);
    float slowUntil = stableHit ? F<float>(static_cast<unsigned char*>(self), 0x2df8) : 0.0f;
    short slowSpeed = stableHit ? F<short>(static_cast<unsigned char*>(self), 0x2dfc) : 0;
    FvIdentity boss = preserveMotion || stableHit ? FvId(victim) : FvIdentity{};
    V3 motion = preserveMotion || stableHit ? F<V3>(victimVars, EV_VELOCITY) : V3{};
    float bossSpeed = preserveMotion || stableHit ? F<float>(victimVars,EV_MAXSPEED) : 0.f;
    float bossGravity = preserveMotion ? F<float>(victimVars,SF_EV_GRAVITY) : 0.f;
    if (victimVars && !(F<int>(victimVars, EV_FLAGS) & FL_CLIENT))
        finalDamage = CombatMoraleDamage((unsigned char*)attacker, finalDamage, bits);
    void* hitter = SafeCsInflictor(inflictor, attacker);
    int result = victimVars && !(F<int>(victimVars, EV_FLAGS) & FL_CLIENT) ?
        PartRepairTakeDamage(it->second, self, edx, hitter, attacker, finalDamage, bits, extra) :
        it->second(self, edx, hitter, attacker, finalDamage, bits, extra);
    if (preserveMotion && FvValid(boss) && Alive(boss.edict))
    {
        auto v = Vars(boss.edict);
        F<V3>(v,EV_VELOCITY) = motion;
        F<float>(v,EV_MAXSPEED) = bossSpeed;
        F<float>(v,SF_EV_GRAVITY) = bossGravity;
    }
    SafeUmAfterDamage(self, attacker, umBefore);
    SafeNbAfterDamage(self, attacker, nbBefore);
    SafeHfAfterDamage(self, attacker);
    if (pev && PwOn())
        SafePwOnDamage(pev, inflictor, attacker, raw, finalDamage, before);
    if (pev && ZeOn())
        SafeZeOnDamage(pev, attacker, before);
    if (pev && CgOn())
        SafeCgAfterDamage(self, inflictor, attacker, before);
    if (pev && GibOn())
        SafeGibOnDamage(self, inflictor, attacker, finalDamage, bits, before);
    if (stableHit && FvValid(boss) && Alive(victim))
    {
        F<V3>(victimVars, EV_VELOCITY) = motion;
        F<float>(victimVars, EV_MAXSPEED) = bossSpeed;
        F<float>(static_cast<unsigned char*>(self), 0x2df8) = slowUntil;
        F<short>(static_cast<unsigned char*>(self), 0x2dfc) = slowSpeed;
    }
    return result;
}

// Some native attacks call CBasePlayer::TakeDamage directly instead of the
// virtual slot. Apply the same Giga shield check to those calls as well.
static TakeDamageFn g_gbNativePlayerDamage;
static float EnemyDamage(void* attacker, float damage);
static int __fastcall GbNativePlayerDamage(void* self, void* edx, void* inflictor, void* attacker,
                                           float damage, int bits, int extra)
{
    damage = EnemyDamage(attacker, CombatMoraleDamage((unsigned char*)attacker, damage, bits)); // (boss_health.inl)
    if (SafeFvArmorEarlyBlocks(self, attacker, damage)) return 0;
    if (SafeGbShieldBlocks(self, attacker, damage, false))
        return 0;
    return PartRepairTakeDamage(g_gbNativePlayerDamage, self, edx, inflictor, attacker, damage, bits, extra);
}

static void GbInstallNativeDamage()
{
    if (g_gbNativePlayerDamage)
        return;
    const unsigned char prologue[] = { 0x53, 0x8b, 0xdc, 0x83, 0xec, 0x08 };
    g_gbNativePlayerDamage = reinterpret_cast<TakeDamageFn>(
        DetourChecked(MP_PLAYER_TAKEDAMAGE, prologue, sizeof(prologue),
                      reinterpret_cast<void*>(GbNativePlayerDamage), "Giga Break direct player damage"));
    if (g_gbNativePlayerDamage)
        Log("Giga Break and LE revision 9: native shield damage and Training infection protection");
}

// Native bullets may apply the impulse during TraceAttack, before
// TakeDamage is invoked. Preserve boss and opted-in local debug motion
// around the native trace while retaining its queued damage and hit effects.
using WbTraceFn=void(__fastcall*)(void*,void*,void*,float,V3,TraceResult*,int,void*,int);
static std::map<void*,WbTraceFn> g_wbBossTrace;
static void __fastcall WbBossTrace(void* self,void* edx,void* attacker,float damage,V3 direction,
                                  TraceResult* tr,int bits,void* info,int extra)
{
    auto it=g_wbBossTrace.find(*(void**)self);if(it==g_wbBossTrace.end())return;
    auto v=F<unsigned char*>((unsigned char*)self,8);
    void* victim=v?F<void*>(v,EV_CONTAINING_ENTITY):nullptr;
    bool protect=victim&&SfBoss(victim)&&attacker&&Readable((unsigned char*)attacker+EV_FLAGS,4)&&
        (F<int>((unsigned char*)attacker,EV_FLAGS)&FL_CLIENT);
    const bool preserve = protect || (victim && DebugStableBulletHit(victim, bits));
    FvIdentity id = preserve ? FvId(victim) : FvIdentity{};
    V3 motion = preserve ? F<V3>(v, EV_VELOCITY) : V3{};
    float speed = preserve ? F<float>(v, EV_MAXSPEED) : 0.f;
    float gravity = preserve ? F<float>(v, SF_EV_GRAVITY) : 0.f;
    void* previous=g_partBossDamagePlayer;
    if(protect)g_partBossDamagePlayer=PrivateOf(F<void*>((unsigned char*)attacker,EV_CONTAINING_ENTITY));
    auto original=it->second;
    __try{original(self,edx,attacker,damage,direction,tr,bits,info,extra);}
    __finally{g_partBossDamagePlayer=previous;}
    if(preserve&&FvValid(id)&&Alive(victim)){
        F<V3>(v,EV_VELOCITY)=motion;F<float>(v,EV_MAXSPEED)=speed;F<float>(v,SF_EV_GRAVITY)=gravity;
    }
}
static void WbHookBossTrace(void* p)
{
    auto vt=*(void***)p;const int slot=0x3c/4;
    if(!WbInMp(vt)||!Readable(vt+slot,4)||!WbInMp(vt[slot])||g_wbBossTrace.count(vt))return;
    DWORD old;if(!VirtualProtect(vt+slot,4,PAGE_READWRITE,&old))return;
    g_wbBossTrace[vt]=(WbTraceFn)vt[slot];vt[slot]=(void*)WbBossTrace;
    VirtualProtect(vt+slot,4,old,&old);
}

static void WbHookDamageTable(void** vt)
{
    if (!WbInMp(vt) || g_wbOrig.count(vt) || !Readable(vt + VT_TAKEDAMAGE, 4))
        return;
    void* fn = vt[VT_TAKEDAMAGE];
    if (fn == (void*)WbTakeDamage || !WbInMp(fn))
        return;
    DWORD old;
    if (!VirtualProtect(vt + VT_TAKEDAMAGE, 4, PAGE_READWRITE, &old)) return;
    g_wbOrig[vt] = (TakeDamageFn)fn;
    vt[VT_TAKEDAMAGE] = (void*)WbTakeDamage;
    VirtualProtect(vt + VT_TAKEDAMAGE, 4, old, &old);
    Log("weapon balance: TakeDamage of vtable 0x%08lX hooked (%s)", (DWORD)vt - g_mpDelta,
        fn == (void*)(MP_PLAYER_TAKEDAMAGE + g_mpDelta) ? "players" : "its own");
}

static void WbHookVtable(void* entityPrivate)
{
    WbHookDamageTable(*(void***)entityPrivate);
}

static void WbHookScenarioBreakables()
{
    // These are the native brush/Scenario breakable vtables, including
    // obstacles that spawn and can be shot between the periodic entity scans.
    static const struct {DWORD table, damage;} types[] = {
        {0x11970450, 0x1147b850}, // CBreakable
        {0x117ae5f0, 0x11376f30}, // CZBSBreak
        {0x119465c4, 0x11377170}, // CZBSObjBreak
        {0x11944d60, 0x113e80a0}, // CZBSBreakDontUpgrade
        {0x11970948, 0x1147c2f0}, // CPushable
        {0x11964158, 0x1143b2e0}, // CZSHBreak
        {0x117bf75c, 0x10916780} // GiantBreakable
    };
    for (const auto& type : types) {
        auto vt = (void**)(type.table + g_mpDelta);
        if (Readable(vt + VT_TAKEDAMAGE, 4) && vt[VT_TAKEDAMAGE] == (void*)(type.damage + g_mpDelta))
            WbHookDamageTable(vt);
    }
}

// every frame (the frame hook): new classes hooked, the scales worked out again, the measures saved
// The common knife speed accessor can return a zero limit in Zombie Z
// and Scenario for reconstructed melee helpers. Recover only invalid
// movement during live rounds; native freeze and timed stun still win.
static void RepairMeleeMovement(void* player)
{
    if (!player || (GameMode()!=45 && !SfScenarioCombat())) return;
    auto p=(unsigned char*)PrivateOf(player), v=Vars(player);
    if (!p || !Readable(p+0x2e08,4) || !v || !Alive(player) ||
        p[0x2166] || p[0xe21] || (F<int>(v,EV_FLAGS)&FL_FROZEN) ||
        F<float>(v,EV_MAXSPEED)>1.f) return;
    auto w=CustomActiveItem(p);
    if (!PartRepairedKnife(w)) return;
    auto match=*(unsigned char**)(0x121d3ec4+g_mpDelta);
    if (!match || !Readable(match+4,4) || F<int>(match,4)) return;
    if (F<float>(p,0x2df8)>Now() && F<short>(p,0x2dfc)<=1) return;
    for (const FvSlow& slow:g_fvSlows)
        if (FvValid(slow.target) && slow.target.edict==player && Now()<slow.until && slow.speed<=1.f) return;
    using SpeedFn=float(__fastcall*)(void*,void*);
    auto vt=*(void***)w;
    float speed=vt&&Readable(vt+0x1dc/4,4)&&vt[0x1dc/4]?
        ((SpeedFn)vt[0x1dc/4])(w,nullptr):0.f;
    if(!std::isfinite(speed)||speed<=1.f){
        int tier=SboTier(w);
        if(tier>=0)speed=SboProp(w,56,tier<3?250.f:260.f);
    }
    if (!std::isfinite(speed)||speed<=1.f) speed=F<float>(p,0x2e08);
    if (!std::isfinite(speed)||speed<=1.f) speed=250.f;
    F<float>(p,0x2e08)=speed;
    F<float>(v,EV_MAXSPEED)=speed;
    static int told=0;
    if(told++<30)Log("repaired melee: recovered %s movement %.1f in mode %d",PartRepairedKnife(w),speed,GameMode());
}
static void SafeRepairMeleeMovement(void* player)
{
    __try { RepairMeleeMovement(player); }
    __except(EXCEPTION_EXECUTE_HANDLER) {}
}

static SfResetSpeedFn g_repairedMeleeResetSpeed;
static void __fastcall RepairedMeleeResetSpeed(void* player,void* edx)
{
    g_repairedMeleeResetSpeed(player,edx);
    auto v=F<unsigned char*>((unsigned char*)player,8);
    if(v)SafeRepairMeleeMovement(F<void*>(v,EV_CONTAINING_ENTITY));
}
static void FixRepairedMeleeResetSpeed()
{
    if(g_repairedMeleeResetSpeed)return;
    static const unsigned char prologue[]={0x55,0x8b,0xec,0x6a,0xff};
    g_repairedMeleeResetSpeed=(SfResetSpeedFn)DetourChecked(0x114c9960,prologue,sizeof(prologue),
        (void*)RepairedMeleeResetSpeed,"repaired melee native movement");
}

// Each person is told whether the match has it, a moment after they first come into play (the user, 2026-12-25: what the
// room says about it is easily missed, and a guest may not have seen the room at all)
static void WbTellPeople()
{
    static float next = 0, since[33];
    static void* told[33]; // who was told (their player), by index
    static int level = -1;
    float now = Now();
    if (level != g_nav.level || now < next - 5.0f)
    {
        level = g_nav.level, next = 0;
        memset(since, 0, sizeof(since));
        memset(told, 0, sizeof(told));
    }
    if (now < next || !g_wbTell || g_matchFetch != 2)
        return;
    next = now + 0.5f;
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        void* p = e ? PrivateOf(e) : nullptr;
        if (!p || !IsHuman(e) || !Alive(e))
        {
            since[i] = 0;
            continue;
        }
        if (told[i] == p)
            continue;
        if (!since[i])
            since[i] = now;
        if (now - since[i] < 4.0f)
            continue;
        told[i] = p;
        ChatTell(e, g_wbOn ? "Weapon balance is ON: strong weapons do less to zombies and weak ones more. The host can change it in the room's Extra Settings."
                           : "Weapon balance is OFF: every weapon does its normal damage. The host can change it in the room's Extra Settings.");
        Log("weapon balance: player %d told it's %s", i, g_wbOn ? "on" : "off");
    }
}

static void WbFrame()
{
    if (!g_FindEntityInSphere)
        return;
    WbTellPeople();
    if (!g_wbMpHi)
    {
        HMODULE mp = GetModuleHandleA("mp.dll");
        if (!mp)
            return;
        IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)((unsigned char*)mp + ((IMAGE_DOS_HEADER*)mp)->e_lfanew);
        g_wbMpLo = (DWORD)mp;
        g_wbMpHi = (DWORD)mp + nt->OptionalHeader.SizeOfImage;
        WbHookScenarioBreakables();
    }
    GbInstallNativeDamage();
    WbInstallDamageNumberObserver();
    FixRepairedMeleeResetSpeed();
    if (GameMode()==45 || SfScenarioCombat())
        for(int i=1;i<=32;++i) if(void* e=SfPlayerAt(i)) SafeRepairMeleeMovement(e);
    if (!g_wbLoaded)
        WbLoad();
    float now = Now();
    if (now < g_wbNextHook - 5.0f)
        g_wbNextHook = g_wbNextSave = g_wbNextCalc = 0, g_wbCommon.clear(); // a new map: the clock started again
    if (now >= g_wbNextHook)
    {
        g_wbNextHook = now + 2.0f;
        bool monsters = WbZombieMonsterMode();
        int people = 0;
        std::map<float, int> big;
        ForEntitiesNear(V3{ 0, 0, 0 }, 65536.0f, [&](void* e) {
            int flags = F<int>(Vars(e), EV_FLAGS);
            if (!((flags & FL_CLIENT) || (monsters && (flags & FL_MONSTER)) || SfBoss(e) || SfObstacle(e, nullptr)))
                return;
            void* p = PrivateOf(e);
            if (monsters && p && (flags & FL_CLIENT) && Alive(e))
                people++;
            else if (monsters && p && (flags & FL_MONSTER) && F<float>(Vars(e), WB_EV_MAX_HEALTH) >= WB_BOSS_HP && Alive(e))
                big[F<float>(Vars(e), WB_EV_MAX_HEALTH)]++;
            if (p && Readable(p, 4)){
                WbHookVtable(p);
                if(SfBoss(e))WbHookBossTrace(p);
            }
        });
        g_wbPeople = (std::max)(1, people);
        for (auto& b : big)
            if (b.second >= WB_CROWD && WbBossHealth(b.first))
            {
                g_wbCommon.push_back(b.first);
                Log("weapon balance: %d zombies of %.0f health at once: ordinary ones here, not bosses", b.second, b.first);
            }
    }
    static int calcLevel = -1;
    if (calcLevel != g_nav.level) // (the melee weapons' limit goes by the mode, and the clock begins again with each map)
        calcLevel = g_nav.level, g_wbNeedCalc = true, g_wbNextCalc = 0;
    if (g_wbNeedCalc && now >= g_wbNextCalc)
    {
        g_wbNextCalc = now + 10.0f;
        WbCalc();
    }
    if (g_wbDirty && now >= g_wbNextSave)
    {
        g_wbNextSave = now + 60.0f;
        WbSave();
    }
}
