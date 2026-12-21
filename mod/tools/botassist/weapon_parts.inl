// ---------------------------------------------------------------- weapon parts by weapon quality
// The user's rule (2026-12-16): a weapon part is weaker on a better weapon, so weak guns get the most out of their
// parts and the "meta" weapons still get a bonus (no 10,000 HP back from one sniper shot). The part's numbers are
// multiplied by its weapon's own factor (botassist_weapon_quality.txt, gen_weapon_grades.py; user, 2026-12-16): 100%
// on the weapons that had part slots in the game, and on the ones this build gave parts to a cut by quality and damage
// (Normal 10% ... Epic 80%, plus up to 20% for the hardest hitters of their kind, 90% for the top ones), down to 10%.
// A weapon not in the list: its quality's factor (botassist.ini [BotAssist] PartScale = the % for ItemGrade 0..8).
// PartScaling=0 turns it off. Lifesteal does nothing on the added Unique weapons and on Epic and better.
// (The server also keeps parts above tier 2 off gold weapons and better: crafting.h PartFits.)
//
// mp.dll reads every part effect through two collectors (thiscall player, (vector<record>* out, int type,
// CBasePlayerWeapon* w), ret 0xc): 0x114b7990 the active parts, 0x114b86b0 the passive ones. Each appends copies of
// the weaponparts.csv records (0x40 bytes: +0 part id, +4 tier, +8 passive, +0x1c type, +0x20/+0x28/+0x30 arg1-3 as
// doubles) of the parts in the weapon's two slots (weapon +0x1f4, +0x1f8) that fit the type and the mode; w 0 = the
// active weapon (player +0x1018, an EHANDLE) or, passive, every carried weapon (slots player +0xfc8, stride 0x10, and
// the list from +0xffc through weapon +0xdc). The sums (0x114b95f0, 0x114b9700: damage, knockback, flinch, boss
// damage, evolution gauge, money, bloodsucking) and the direct readers (critical, max health, airbag) all use them, so
// scaling the appended copies changes every effect. The weapon of a copy: w, else the carried weapon with that part.
// Its quality: the weapon's item id (+0x1fc, checked against Item.csv ids and InGameIDs), else its class weapon_<res>.
static const DWORD MP_PART_ACTIVE = 0x114b7990, MP_PART_PASSIVE = 0x114b86b0;
static const int WPN_PART_SLOTS = 0x1f4, WPN_ITEM_ID = 0x1fc, PL_ACTIVE_HANDLE = 0x1018, PL_WEAPON_SLOTS = 0xfc8,
    PL_WEAPON_LIST_HANDLE = 0xff8, PL_WEAPON_LIST = 0xffc, WPN_NEXT_IN_LIST = 0xdc;
static const int PART_REC_SIZE = 0x40, PART_REC_TYPE = 0x1c, PART_REC_ARGS = 0x20;
enum { PART_DAMAGE = 1, PART_MAXHEALTH = 2, PART_KNOCKBACK = 6, PART_FLINCH = 7, PART_CRITICAL = 8, PART_BLOODSUCKING = 9,
    PART_SLOW = 11, PART_SELFDAMAGE = 17 };

typedef void(__fastcall* PartCollectFn)(void* player, void* edx, void* out, int type, void* weapon);
static PartCollectFn g_partActiveTramp, g_partPassiveTramp;
static int g_partOn = -1;
// PartStackKeep (the stacked parts rule, below): the % the strongest keeps, by the quality of its weapon (0..8)
static float g_partStackKeep[9] = { 0.75f, 0.75f, 0.55f, 0.4f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f };
static float g_partStackAddedKeep = 0.05f; // PartStackAddedKeep: an added weapon's part next to an original weapon's
static int g_partNoLifestealGrade = 6; // PartNoLifestealGrade: lifesteal does nothing on Epic weapons and better
static float g_partScale[9] = { 1.0f, 1.0f, 0.9f, 0.75f, 0.55f, 0.45f, 0.35f, 0.35f, 0.35f };
static std::map<int, int> g_partGradeById, g_partGradeByInGame;
static std::map<std::string, int> g_partGradeByRes;

static void PartLoad()
{
    if (g_partOn >= 0)
        return;
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    g_partOn = GetPrivateProfileIntA("BotAssist", "PartScaling", 1, ini) != 0;
    char list[256];
    GetPrivateProfileStringA("BotAssist", "PartScale", "", list, sizeof(list), ini);
    int k = 0;
    for (char* p = strtok(list, ", "); p && k < 9; p = strtok(nullptr, ", "), k++)
        g_partScale[k] = (std::max)(0.0f, (std::min)(2.0f, (float)atof(p) / 100.0f));
    g_partNoLifestealGrade = GetPrivateProfileIntA("BotAssist", "PartNoLifestealGrade", 6, ini);
    char keep[256];
    GetPrivateProfileStringA("BotAssist", "PartStackKeep", "", keep, sizeof(keep), ini);
    k = 0;
    for (char* p = strtok(keep, ", "); p && k < 9; p = strtok(nullptr, ", "), k++)
        g_partStackKeep[k] = (std::max)(0.0f, (std::min)(1.0f, (float)atof(p) / 100.0f));
    g_partStackAddedKeep = (std::max)(0, (std::min)(100, (int)GetPrivateProfileIntA("BotAssist", "PartStackAddedKeep", 5, ini))) / 100.0f;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%sbotassist_weapon_quality.txt", g_dir);
    if (FILE* f = fopen(path, "r"))
    {
        char line[256], res[128];
        int id, grade, keep, lifesteal;
        while (fgets(line, sizeof(line), f))
        {
            keep = -1, lifesteal = 1;
            if (line[0] != ';' && sscanf(line, "%d %d %127s %d %d", &id, &grade, res, &keep, &lifesteal) >= 3)
            {
                // packed: grade | (% its parts keep + 1) << 8 (0 = by grade, PartScale) | no lifesteal << 16
                int packed = (grade & 0xff) | ((keep >= 0 && keep <= 200 ? keep + 1 : 0) << 8) | (lifesteal ? 0 : 1 << 16);
                g_partGradeById[id] = packed;
                g_partGradeByRes.emplace(res, packed);
            }
        }
        fclose(f);
    }
    snprintf(path, sizeof(path), "%sbotassist_weapons.txt", g_dir);
    if (FILE* f = fopen(path, "r"))
    {
        char line[256];
        int id, cat, ingame;
        while (fgets(line, sizeof(line), f))
            if (line[0] != ';' && sscanf(line, "%d %d %d", &id, &cat, &ingame) == 3 && ingame > 0 && g_partGradeById.count(id))
                g_partGradeByInGame.emplace(ingame, g_partGradeById[id]);
        fclose(f);
    }
    Log("weapon parts: strength by weapon quality %s (%.0f/%.0f/%.0f/%.0f/%.0f/%.0f/%.0f%% for grades 1-6, 8), %d weapons",
        g_partOn ? "on" : "off", g_partScale[1] * 100, g_partScale[2] * 100, g_partScale[3] * 100, g_partScale[4] * 100,
        g_partScale[5] * 100, g_partScale[6] * 100, g_partScale[8] * 100, (int)g_partGradeById.size());
}

// the weapon's line of botassist_weapon_quality.txt, packed (PartLoad), -1 when unknown
static int PartWeaponPacked(unsigned char* w)
{
    int id = Readable(w + WPN_ITEM_ID, 4) ? *(int*)(w + WPN_ITEM_ID) : 0;
    auto a = g_partGradeById.find(id);
    if (a != g_partGradeById.end())
        return a->second;
    // Training-room weapons can have no inventory item ID. The native
    // CBaseEntity entvars pointer is at +8, including reconstructed guns.
    unsigned char* pev = Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    if (cls && !strncmp(cls, "weapon_", 7))
    {
        auto c = g_partGradeByRes.find(cls + 7);
        if (c != g_partGradeByRes.end())
            return c->second;
    }
    int ingame = Readable(w + 0xe4, 4) ? F<int>(w, 0xe4) : 0;
    auto b = g_partGradeByInGame.find(ingame ? ingame : id);
    if (b != g_partGradeByInGame.end())
        return b->second;
    return -1;
}

// the weapon's quality (ItemGrade), -1 when unknown
static int PartWeaponGrade(unsigned char* w)
{
    int packed = PartWeaponPacked(w);
    return packed < 0 ? -1 : packed & 0xff;
}

static bool PartHas(unsigned char* w, int part)
{
    return w && Readable(w + WPN_PART_SLOTS, 8) && part && (*(int*)(w + WPN_PART_SLOTS) == part || *(int*)(w + WPN_PART_SLOTS + 4) == part);
}

static unsigned char* PartEntityOfHandle(unsigned char* handle)
{
    return Readable(handle, 8) ? ItemHandle(handle) : nullptr;
}

// The native TakeDamage morale branch only accepts DMG_BULLET, and skips
// knife attacks. Apply the same native game-rules bonus to reconstructed
// damage that would otherwise bypass it; ordinary firearm damage stays native.
static float CombatMoraleDamage(unsigned char* attackerPev, float damage, int bits)
{
    if (!(bits & (2 | 4 | 64 | 0x1000000)) || damage <= 0 || !attackerPev || !Readable(attackerPev + EV_FLAGS, 4) ||
        !(F<int>(attackerPev, EV_FLAGS) & FL_CLIENT)) return damage;
    __try
    {
        void* edict = F<void*>(attackerPev, EV_CONTAINING_ENTITY);
        auto player = edict ? (unsigned char*)PrivateOf(edict) : nullptr;
        if (!player || !Readable(player + 0x2166, 1) || player[0x2166]) return damage;
        if (bits & 2)
        {
            auto weapon = PartEntityOfHandle(player + PL_ACTIVE_HANDLE);
            if (!weapon || !Readable(weapon + 0xe4, 4)) return damage;
            auto table = *(void***)weapon;
            using IsKnife = bool(__fastcall*)(void*, void*);
            bool knife = F<int>(weapon, 0xe4) == 29;
            if (!knife && Readable(table + 0x234/4, 4) && table[0x234/4])
                knife = ((IsKnife)table[0x234/4])(weapon, nullptr) != 0;
            if (!knife) return damage;
        }
        void* rules = *(void**)(0x121cac30 + g_mpDelta);
        auto table = rules && Readable(rules, 4) ? *(void***)rules : nullptr;
        if (!table || !Readable(table + 0x298/4, 8)) return damage;
        using Eligible = bool(__fastcall*)(void*, void*, void*);
        using Bonus = float(__fastcall*)(void*, void*, void*);
        if (!table[0x298/4] || !table[0x29c/4] ||
            !((Eligible)table[0x298/4])(rules, nullptr, player)) return damage;
        float bonus = ((Bonus)table[0x29c/4])(rules, nullptr, player);
        if (std::isfinite(bonus) && bonus > 0.f) return damage * (1.f + bonus);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return damage;
}

// A delayed reconstructed projectile can hit after its shooter switches
// weapons. The active parts still belong to the weapon that fired it.
struct PartDamageSource { void* player; void* weapon; };
static thread_local PartDamageSource g_partDamageSource = {};

// the carried weapon with this part (the active one first)
static unsigned char* PartFindWeapon(unsigned char* player, int part)
{
    unsigned char* w = PartEntityOfHandle(player + PL_ACTIVE_HANDLE);
    if (PartHas(w, part))
        return w;
    for (int s = 0; s < 3; s++)
    {
        w = PartEntityOfHandle(player + PL_WEAPON_SLOTS + s * 0x10);
        if (PartHas(w, part))
            return w;
    }
    if (PartEntityOfHandle(player + PL_WEAPON_LIST_HANDLE))
    {
        int guard = 0;
        for (w = Readable(player + PL_WEAPON_LIST, 4) ? *(unsigned char**)(player + PL_WEAPON_LIST) : nullptr;
             w && guard < 64 && Readable(w + WPN_NEXT_IN_LIST, 4); w = *(unsigned char**)(w + WPN_NEXT_IN_LIST), guard++)
            if (PartHas(w, part))
                return w;
    }
    return nullptr;
}

static void PartScaleRecord(unsigned char* rec, float f)
{
    int type = *(int*)(rec + PART_REC_TYPE);
    double* a = (double*)(rec + PART_REC_ARGS);
    switch (type)
    {
    case PART_SELFDAMAGE: // a threshold, not a strength
        return;
    case PART_MAXHEALTH: // a multiplier (1.04 = +4%): its bonus scales
        if (a[0] > 1.0)
            a[0] = 1.0 + (a[0] - 1.0) * f;
        return;
    case PART_CRITICAL: // arg1 the chance, arg2 the damage multiplier: the chance scales
        a[0] *= f;
        return;
    case PART_KNOCKBACK:
    case PART_FLINCH:
    case PART_BLOODSUCKING: // arg2 too: the knockback/flinch the damage code reads, the heal cap (% of max health)
        a[0] *= f;
        a[1] *= f;
        return;
    case PART_SLOW: // arg1 the chance, arg3 how much slower
        a[0] *= f;
        a[2] *= f;
        return;
    default: // damage, speed, evolution gauge, armor break, boss damage, money, airbag, knife reach, block heal...
        a[0] *= f;
        return;
    }
}

static void PartScaleNew(unsigned char* player, unsigned char* out, unsigned char* before, unsigned char* weapon, bool passive)
{
    unsigned char* end = *(unsigned char**)(out + 4);
    static int told = 0;
    for (unsigned char* rec = before; rec && rec + PART_REC_SIZE <= end; rec += PART_REC_SIZE)
    {
        if (!Readable(rec, PART_REC_SIZE))
            break;
        int part = *(int*)rec;
        unsigned char* w = weapon ? weapon : PartFindWeapon(player, part);
        int packed = w ? PartWeaponPacked(w) : -1;
        int grade = packed < 0 ? -1 : packed & 0xff;
        if (grade < 0 || grade > 8)
        {
            if (told < 12)
            {
                told++;
                Log("weapon parts: part %d (type %d) on weapon item %d: quality unknown, kept as it is", part,
                    *(int*)(rec + PART_REC_TYPE), w && Readable(w + WPN_ITEM_ID, 4) ? *(int*)(w + WPN_ITEM_ID) : -1);
            }
            continue;
        }
        // the weapon's own % (gen_weapon_grades.py: 100 for the weapons that had part slots in the game, down to 10 for
        // the ones this build gave parts to, by quality and damage), else the quality's (PartScale)
        int keep = (packed >> 8) & 0xff;
        float f = keep > 0 ? (keep - 1) / 100.0f : g_partScale[grade];
        // (user, 2026-12-16: weapons with damage over time kept lifesteal up and their carrier couldn't die; the
        // server keeps lifesteal parts off them too)
        if (*(int*)(rec + PART_REC_TYPE) == PART_BLOODSUCKING &&
            ((packed >> 16) & 1 || (g_partNoLifestealGrade > 0 && grade >= g_partNoLifestealGrade)))
            f = 0.0f;
        if (told < 12)
        {
            told++;
            Log("weapon parts: part %d (type %d, %s, arg1 %.3f) on weapon item %d (grade %d): x%.2f", part,
                *(int*)(rec + PART_REC_TYPE), passive ? "passive" : "active", *(double*)(rec + PART_REC_ARGS),
                *(int*)(w + WPN_ITEM_ID), grade, f);
        }
        if (f != 1.0f)
            PartScaleRecord(rec, f);
    }
}

// Stacked parts (user, 2026-12-16, changed 2026-12-18): the parts of one kind add up (both slots of a weapon, and a
// passive one on every carried weapon: two Health Up parts, two Power Up parts...). When a collection holds two or
// more of one kind:
//  - parts on weapons that had part slots in the game (100 in botassist_weapon_quality.txt) are never touched: the
//    first rule weakened them too, which a player pointed out wasn't what the notes promised;
//  - next to such a part, the parts on weapons this build gave slots to keep PartStackAddedKeep % of the part's full
//    strength (5: the user's "95% less"), so an added weapon can't be carried just to double an original one's part;
//  - when every one is on an added weapon, the old rule: the strongest keeps PartStackKeep % by its weapon's quality
//    (25% weaker on a Normal weapon, 45% Advanced, 60% Premium, 80% on gold weapons and better), the others stay.
// mp's sums collect the active parts and then the passive ones into the same vector, so the rule looks at the whole
// vector each time: the records it weakened the time before are put back first, then it decides again.
static struct { void* out; int type; int n; int idx[16]; double orig[16][3]; } g_partStack = { nullptr, 0, 0 };

static double PartStrength(unsigned char* rec)
{
    double a = *(double*)(rec + PART_REC_ARGS);
    return *(int*)(rec + PART_REC_TYPE) == PART_MAXHEALTH ? a - 1.0 : fabs(a);
}

static void PartStackWeaken(unsigned char* begin, int i, float f)
{
    if (g_partStack.n >= 16 || f >= 1.0f)
        return;
    unsigned char* rec = begin + i * PART_REC_SIZE;
    g_partStack.idx[g_partStack.n] = i;
    memcpy(g_partStack.orig[g_partStack.n], rec + PART_REC_ARGS, sizeof(g_partStack.orig[0]));
    g_partStack.n++;
    PartScaleRecord(rec, f);
}

static void PartStackRule(unsigned char* player, unsigned char* weapon, unsigned char* begin, int count, int countBefore, void* out, int type)
{
    if (countBefore != 0 && g_partStack.out == out && g_partStack.type == type)
        for (int k = 0; k < g_partStack.n; k++) // the same collection, longer now: as it was first
            if (g_partStack.idx[k] < count)
                memcpy(begin + g_partStack.idx[k] * PART_REC_SIZE + PART_REC_ARGS, g_partStack.orig[k], sizeof(g_partStack.orig[0]));
    g_partStack.out = out;
    g_partStack.type = type;
    g_partStack.n = 0;
    if (count < 2 || count > 64 || type == PART_SELFDAMAGE)
        return;
    // each part's weapon: its quality, and whether it had part slots in the game (its parts keep 100%)
    int packed[64], originals = 0;
    for (int i = 0; i < count; i++)
    {
        unsigned char* w = weapon ? weapon : PartFindWeapon(player, *(int*)(begin + i * PART_REC_SIZE));
        packed[i] = w ? PartWeaponPacked(w) : -1;
        if (packed[i] >= 0 && ((packed[i] >> 8) & 0xff) == 101)
            originals++;
    }
    static int told = 0;
    if (originals == count)
        return; // every one on a weapon that always had parts: as the game made them
    if (originals > 0)
    {
        int cut = 0;
        for (int i = 0; i < count; i++)
        {
            int keep = packed[i] < 0 ? 0 : (packed[i] >> 8) & 0xff;
            if (keep == 101)
                continue;
            // the part already holds its weapon's own % (PartScaleNew): down to PartStackAddedKeep of the whole part
            int grade = packed[i] < 0 ? 4 : packed[i] & 0xff;
            float own = keep > 0 ? (keep - 1) / 100.0f : g_partScale[grade >= 0 && grade <= 8 ? grade : 4];
            if (own > g_partStackAddedKeep)
                PartStackWeaken(begin, i, g_partStackAddedKeep / own), cut++;
        }
        if (told < 12 && cut)
        {
            told++;
            Log("weapon parts: %d parts of type %d stack, %d on weapons that always had parts (untouched): the %d on added weapons keep "
                "%.0f%% of the part", count, type, originals, cut, g_partStackAddedKeep * 100);
        }
        return;
    }
    int best = 0;
    for (int i = 1; i < count; i++)
        if (PartStrength(begin + i * PART_REC_SIZE) > PartStrength(begin + best * PART_REC_SIZE))
            best = i;
    unsigned char* rec = begin + best * PART_REC_SIZE;
    int grade = packed[best] < 0 ? -1 : packed[best] & 0xff;
    float keep = g_partStackKeep[grade >= 0 && grade <= 8 ? grade : 4]; // (unknown: as a gold one)
    if (keep >= 1.0f)
        return;
    double before = *(double*)(rec + PART_REC_ARGS);
    PartStackWeaken(begin, best, keep);
    if (told < 12)
    {
        told++;
        Log("weapon parts: %d parts of type %d stack, all on added weapons: the strongest (part %d, weapon grade %d, arg1 %.3f) keeps "
            "%.0f%%: %.3f", count, type, *(int*)rec, grade, before, keep * 100, *(double*)(rec + PART_REC_ARGS));
    }
}

static void PartCollect(PartCollectFn tramp, bool passive, void* player, void* out, int type, void* weapon)
{
    unsigned char* o = (unsigned char*)out;
    bool track = g_partOn > 0 && o && Readable(o, 12);
    int countBefore = track && *(unsigned char**)o ? (int)((*(unsigned char**)(o + 4) - *(unsigned char**)o) / PART_REC_SIZE) : 0;
    tramp(player, nullptr, out, type, weapon);
    if (!track)
        return;
    __try
    {
        unsigned char* begin = *(unsigned char**)o;
        unsigned char* end = *(unsigned char**)(o + 4);
        if (!begin || end < begin)
            return;
        int count = (int)((end - begin) / PART_REC_SIZE);
        if (countBefore > count)
            countBefore = 0;
        // (counted, not the old end pointer: a vector that grew moved into new storage)
        PartScaleNew((unsigned char*)player, o, begin + countBefore * PART_REC_SIZE, (unsigned char*)weapon, passive);
        PartStackRule((unsigned char*)player, (unsigned char*)weapon, begin, count, countBefore, out, type);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static bool said;
        if (!said)
        {
            said = true;
            Log("weapon parts: scaling failed (exception), parts work as the game makes them");
        }
    }
}

static void __fastcall PartActiveHook(void* player, void* edx, void* out, int type, void* weapon)
{
    if (g_partDamageSource.player == player && g_partDamageSource.weapon)
        weapon = g_partDamageSource.weapon;
    PartCollect(g_partActiveTramp, false, player, out, type, weapon);
}

static void __fastcall PartPassiveHook(void* player, void* edx, void* out, int type, void* weapon)
{
    if (weapon && g_partDamageSource.player == player && g_partDamageSource.weapon)
        weapon = g_partDamageSource.weapon;
    PartCollect(g_partPassiveTramp, true, player, out, type, weapon);
}

static void PartInstallHooks()
{
    if (g_partActiveTramp || !g_mpDelta)
        return;
    PartLoad();
    // both start: push ebp; mov ebp, esp; sub esp, imm8
    static const unsigned char active[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    static const unsigned char passive[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x10 };
    unsigned char* a = (unsigned char*)(MP_PART_ACTIVE + g_mpDelta);
    unsigned char* p = (unsigned char*)(MP_PART_PASSIVE + g_mpDelta);
    if (!Readable(a, 6) || memcmp(a, active, 6) || !Readable(p, 6) || memcmp(p, passive, 6))
    {
        Log("weapon parts: the part collectors aren't the expected code: strength by quality off");
        g_partActiveTramp = (PartCollectFn)1; // (don't try again)
        g_partOn = 0;
        return;
    }
    g_partActiveTramp = (PartCollectFn)DetourCdecl(a, 6, (void*)PartActiveHook);
    g_partPassiveTramp = (PartCollectFn)DetourCdecl(p, 6, (void*)PartPassiveHook);
    Log("weapon parts: collectors hooked (%s)", g_partActiveTramp && g_partPassiveTramp ? "ok" : "FAILED");
}
