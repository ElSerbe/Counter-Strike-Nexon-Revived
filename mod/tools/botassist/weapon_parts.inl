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
// scaling the appended copies changes every effect. The weapon of a copy: w, else the carried weapon it came from, by the
// collectors' own order (PartSources: several weapons can carry the same part). Its quality: its class weapon_<res>, and
// for melees and grenades (one class for all, numbers 29 and 4) the item the game says it is (0x114b8a10). +0x1fc isn't
// the item: it's 0 or -1 in matches, and until 2026-12-23 an original melee counted as unknown and lost its parts' stack.
static const DWORD MP_PART_ACTIVE = 0x114b7990, MP_PART_PASSIVE = 0x114b86b0;
static const int WPN_PART_SLOTS = 0x1f4, WPN_ITEM_ID = 0x1fc, PL_ACTIVE_HANDLE = 0x1018, PL_WEAPON_SLOTS = 0xfc8,
    PL_WEAPON_LIST_HANDLE = 0xff8, PL_WEAPON_LIST = 0xffc, WPN_NEXT_IN_LIST = 0xdc, WPN_NUMBER = 0xe4;
static const DWORD MP_PART_ITEM_OF = 0x114b8a10; // thiscall (player, weapon number) -> item id (weapon_grades.inl uses it too)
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
static std::map<int, std::string> g_partResourceById;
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
                g_partResourceById[id] = res;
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

// Most melee variants use the generic weapon_knife class and weapon ID 29.
// Decode their real resource from the same native knife selector used by
// the repaired helpers, including training-room weapons without item IDs.
static const char* PartRepairedKnife(unsigned char* w)
{
    if (!w || !Readable(w + 0xe4,4) || F<int>(w,0xe4) != 29) return nullptr;
    int index = ((int(__cdecl*)(void*))(0x110974b0+g_mpDelta))(w);
    static const struct { int index; const char* resource; } knives[] = {
        {15,"katanad"}, {70,"magicknife"}, {81,"tyrantmace"}, {83,"dvhammer"}, {84,"hammerdesert"},
        {86,"y23s3katanad"},
        {88,"hdaggerb"}, {90,"divinespear"}, {92,"forgesword"}, {93,"y25s1runeblade"},
        {94,"anniv24dualsword"}, {97,"sfboomerang"}, {105,"y25s3ironfan"},
        {106,"murasame1"}, {107,"murasame2"}, {108,"murasame3"},
        {109,"murasame4"}, {110,"murasame5"}, {111,"murasame6"},
        {121,"dvhammer17th"}, {122,"sfboomerang1"}, {123,"sfboomerang2"},
        {124,"sfboomerang3"}, {125,"sfboomerang4"}, {126,"sfboomerang6"},
        {127,"magicknifezf"}, {129,"whipflail"}, {132,"divinespearex"}, {133,"divinespearexle"}
    };
    for (const auto& knife : knives)
        if (knife.index == index) return knife.resource;
    return nullptr;
}

// the item of a weapon somebody carries, 0 when the game doesn't know
static int PartItemOf(unsigned char* player, unsigned char* w)
{
    typedef int(__fastcall * ItemOfFn)(void* player, void* edx, int weapon);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    unsigned char* fn = (unsigned char*)(MP_PART_ITEM_OF + g_mpDelta);
    int number = w && Readable(w + WPN_NUMBER, 4) ? *(int*)(w + WPN_NUMBER) : 0;
    if (!player || number <= 0 || !Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
        return 0;
    return ((ItemOfFn)fn)(player, nullptr, number) & 0xffff;
}

// the weapon's line of botassist_weapon_quality.txt, packed (PartLoad), -1 when unknown
static int PartWeaponPacked(unsigned char* player, unsigned char* w)
{
    int number = Readable(w + WPN_NUMBER, 4) ? *(int*)(w + WPN_NUMBER) : 0;
    if (number == 29 || number == 4)
    {
        auto a = g_partGradeById.find(PartItemOf(player, w));
        if (a != g_partGradeById.end())
            return a->second;
    }
    // Training-room weapons can have no inventory item ID. The native
    // CBaseEntity entvars pointer is at +8, including reconstructed guns.
    unsigned char* pev = Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    if (const char* knife = PartRepairedKnife(w))
    {
        auto k = g_partGradeByRes.find(knife);
        if (k != g_partGradeByRes.end()) return k->second;
    }
    if (cls && !strncmp(cls, "weapon_", 7))
    {
        auto c = g_partGradeByRes.find(cls + 7);
        if (c != g_partGradeByRes.end())
            return c->second;
    }
    // (a few classes aren't called like their item: weapon_buffm4a1 is buffm4)
    auto a = g_partGradeById.find(PartItemOf(player, w));
    if (a != g_partGradeById.end())
        return a->second;
    auto b = g_partGradeByInGame.find(number);
    if (b != g_partGradeByInGame.end())
        return b->second;
    return -1;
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
static thread_local void* g_partAppliedPlayer = nullptr;
static thread_local void* g_partBossDamagePlayer = nullptr;
static thread_local bool g_partRepairCollecting = false;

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

// The weapon each record of the vector came from. The passive collector without a weapon goes through the three slots and
// then the grenades' list, the two parts of each: the records of one part are given to the weapons that carry it in that order.
static struct { void* out; int type; int n; unsigned char* w[64]; } g_partSrc = { nullptr, 0, 0 };

static void PartSources(unsigned char* player, unsigned char* weapon, bool passive, unsigned char* begin, int from, int count,
                        void* out, int type)
{
    if (from == 0 || g_partSrc.out != out || g_partSrc.type != type || g_partSrc.n != from)
        for (int i = 0; i < from && i < 64; i++) // (not ours: the best guess)
            g_partSrc.w[i] = PartFindWeapon(player, *(int*)(begin + i * PART_REC_SIZE));
    g_partSrc.out = out, g_partSrc.type = type, g_partSrc.n = count;
    if (!weapon && !passive)
        weapon = PartEntityOfHandle(player + PL_ACTIVE_HANDLE);
    unsigned char* carried[32];
    int n = 0;
    if (!weapon)
    {
        for (int s = 0; s < 3; s++)
            if (unsigned char* w = PartEntityOfHandle(player + PL_WEAPON_SLOTS + s * 0x10))
                carried[n++] = w;
        if (PartEntityOfHandle(player + PL_WEAPON_LIST_HANDLE))
            for (unsigned char* w = *(unsigned char**)(player + PL_WEAPON_LIST); w && n < 32 && Readable(w + WPN_NEXT_IN_LIST, 4);
                 w = PartEntityOfHandle(w + WPN_NEXT_IN_LIST - 4))
                carried[n++] = w;
    }
    for (int i = from; i < count && i < 64; i++)
    {
        g_partSrc.w[i] = weapon;
        if (weapon)
            continue;
        int part = *(int*)(begin + i * PART_REC_SIZE), records = 0, before = 0, holders = 0;
        for (int k = from; k < count; k++)
            if (*(int*)(begin + k * PART_REC_SIZE) == part)
                records++, before += k < i;
        unsigned char* holder[64];
        for (int c = 0; c < n; c++)
            for (int slot = 0; slot < 8; slot += 4)
                if (Readable(carried[c] + WPN_PART_SLOTS, 8) && *(int*)(carried[c] + WPN_PART_SLOTS + slot) == part)
                    holder[holders++] = carried[c];
        if (holders) // (a part can have more than one record in a mode: the same number for each weapon)
            g_partSrc.w[i] = holder[(std::min)(before / (std::max)(1, records / holders), holders - 1)];
    }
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

// each different case is written once: the first dozen used to be the same part over and over
static bool PartTellOnce(int a, int b, int c, int d)
{
    static std::set<std::array<int, 4>> told;
    std::array<int, 4> key = { { a, b, c, d } };
    return told.size() < 80 && told.insert(key).second;
}

static void PartScaleNew(unsigned char* player, unsigned char* begin, int from, int count, bool passive)
{
    for (int i = from; i < count && i < 64; i++)
    {
        unsigned char* rec = begin + i * PART_REC_SIZE;
        if (!Readable(rec, PART_REC_SIZE))
            break;
        int part = *(int*)rec;
        unsigned char* w = g_partSrc.w[i];
        int packed = w ? PartWeaponPacked(player, w) : -1;
        int grade = packed < 0 ? -1 : packed & 0xff;
        if (grade < 0 || grade > 8)
        {
            int item = w ? PartItemOf(player, w) : -1;
            if (PartTellOnce(part, *(int*)(rec + PART_REC_TYPE), item, -1))
                Log("weapon parts: part %d (type %d) on weapon item %d: quality unknown, kept as it is", part,
                    *(int*)(rec + PART_REC_TYPE), item);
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
        int item = PartItemOf(player, w);
        if (PartTellOnce(part, *(int*)(rec + PART_REC_TYPE), item, (int)(f * 100)))
            Log("weapon parts: part %d (type %d, %s, arg1 %.3f) on weapon item %d (grade %d): x%.2f", part,
                *(int*)(rec + PART_REC_TYPE), passive ? "passive" : "active", *(double*)(rec + PART_REC_ARGS), item, grade, f);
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
//  - a weapon whose quality isn't known counts as one of the game's: its parts are never touched either;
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

// Gun Boost and Power Up have the same native damage effect type, but are
// distinct parts. Only copies of the same part kind should share a stacking
// penalty when summing repaired-weapon damage.
static int PartDamageKind(int id)
{
    if ((id >= 4001 && id <= 4005) || id == 4601) return 0;
    if ((id >= 4006 && id <= 4010) || id == 4602) return 1;
    return 2;
}

static void PartStackGroup(unsigned char* player, unsigned char* begin, const int* indices, int count, int type)
{
    if (count < 2) return;
    int packed[64], originals = 0;
    for (int n = 0; n < count; ++n)
    {
        unsigned char* w = g_partSrc.w[indices[n]];
        packed[n] = w ? PartWeaponPacked(player, w) : -1;
        if (packed[n] < 0 || ((packed[n] >> 8) & 0xff) == 101) ++originals;
    }
    if (originals == count)
    {
        if (PartTellOnce(type, count, -2, 0))
            Log("weapon parts: %d parts of type %d stack, every one on the game's own weapons: all their strength", count, type);
        return;
    }
    if (originals > 0)
    {
        int cut = 0;
        for (int n = 0; n < count; ++n)
        {
            if (packed[n] < 0) continue;
            int keep = (packed[n] >> 8) & 0xff;
            if (keep == 101) continue;
            int grade = packed[n] & 0xff;
            float own = keep > 0 ? (keep - 1) / 100.0f : g_partScale[grade >= 0 && grade <= 8 ? grade : 4];
            if (own > g_partStackAddedKeep)
            {
                PartStackWeaken(begin, indices[n], g_partStackAddedKeep / own);
                ++cut;
            }
        }
        if (cut && PartTellOnce(type, count, originals, -3))
            Log("weapon parts: %d parts of type %d stack, %d original, %d added keep %.0f%%",
                count, type, originals, cut, g_partStackAddedKeep * 100);
        return;
    }
    int best = 0;
    for (int n = 1; n < count; ++n)
        if (PartStrength(begin + indices[n] * PART_REC_SIZE) > PartStrength(begin + indices[best] * PART_REC_SIZE))
            best = n;
    unsigned char* rec = begin + indices[best] * PART_REC_SIZE;
    int grade = packed[best] & 0xff;
    float keep = g_partStackKeep[grade >= 0 && grade <= 8 ? grade : 4];
    if (keep >= 1.0f) return;
    double before = *(double*)(rec + PART_REC_ARGS);
    PartStackWeaken(begin, indices[best], keep);
    if (PartTellOnce(type, count, *(int*)rec, -4 - grade))
        Log("weapon parts: %d parts of type %d stack, strongest part %d (grade %d, arg1 %.3f) keeps %.0f%%: %.3f",
            count, type, *(int*)rec, grade, before, keep*100, *(double*)(rec + PART_REC_ARGS));
}

static void PartStackRule(unsigned char* player, unsigned char* begin, int count, int countBefore, void* out, int type)
{
    if (countBefore != 0 && g_partStack.out == out && g_partStack.type == type)
        for (int k = 0; k < g_partStack.n; k++)
            if (g_partStack.idx[k] < count)
                memcpy(begin + g_partStack.idx[k] * PART_REC_SIZE + PART_REC_ARGS, g_partStack.orig[k], sizeof(g_partStack.orig[0]));
    g_partStack.out = out;
    g_partStack.type = type;
    g_partStack.n = 0;
    if (count < 2 || count > 64 || type == PART_SELFDAMAGE) return;

    int indices[64];
    if (type == PART_DAMAGE && g_partRepairCollecting)
    {
        for (int kind = 0; kind < 3; ++kind)
        {
            int n = 0;
            for (int i = 0; i < count; ++i)
                if (PartDamageKind(*(int*)(begin + i * PART_REC_SIZE)) == kind)
                    indices[n++] = i;
            PartStackGroup(player, begin, indices, n, type);
        }
    }
    else
    {
        for (int i = 0; i < count; ++i) indices[i] = i;
        PartStackGroup(player, begin, indices, count, type);
    }
}

static void PartCollect(PartCollectFn tramp, bool passive, void* player, void* out, int type, void* weapon)
{
    unsigned char* o = (unsigned char*)out;
    bool bossControl=player==g_partBossDamagePlayer&&player&&(type==PART_KNOCKBACK||type==PART_FLINCH||type==PART_SLOW);
    bool track = (g_partOn > 0||bossControl) && o && Readable(o, 12);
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
        if(g_partOn>0){
            PartSources((unsigned char*)player,(unsigned char*)weapon,passive,begin,countBefore,count,out,type);
            PartScaleNew((unsigned char*)player,begin,countBefore,count,passive);
            PartStackRule((unsigned char*)player,begin,count,countBefore,out,type);
        }
        // The second argument of knockback/flinch parts is a damage bonus.
        // Preserve it while removing the control effect on bosses.
        if(bossControl)for(int i=0;i<count;++i){
            auto rec=begin+i*PART_REC_SIZE;auto args=(double*)(rec+PART_REC_ARGS);args[0]=0;
            if(type==PART_SLOW)args[2]=0;
        }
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
    if (type == PART_DAMAGE && player == g_partAppliedPlayer) return;
    if (g_partDamageSource.player == player && g_partDamageSource.weapon)
        weapon = g_partDamageSource.weapon;
    PartCollect(g_partActiveTramp, false, player, out, type, weapon);
}

static void __fastcall PartPassiveHook(void* player, void* edx, void* out, int type, void* weapon)
{
    if (type == PART_DAMAGE && player == g_partAppliedPlayer) return;
    if (weapon && g_partDamageSource.player == player && g_partDamageSource.weapon)
        weapon = g_partDamageSource.weapon;
    PartCollect(g_partPassiveTramp, true, player, out, type, weapon);
}

// Reconstructed skills and native attacks of repaired families share the
// normal damage-part sum. Use the game's own collector: Gun Boost is active,
// Power Up is passive, and the existing grade/stack rules still apply.
static bool PartRepairedWeapon(unsigned char* weapon)
{
    if (!weapon || !Readable(weapon + WPN_ITEM_ID, 4)) return false;
    auto pev = F<unsigned char*>(weapon, 8);
    const char* cls = pev && Readable(pev, 4) ? String(F<int>(pev,0)) : nullptr;
    if (PartRepairedKnife(weapon)) return true;
    // Exact native weapon vtables used by the repair predicates.
    static const DWORD tables[] = {
        0x11932190, 0x11931d6c, 0x1190ac3c, 0x11909a78, 0x1190a8ec,
        0x11909dc8, 0x1190a59c, 0x1190a118, 0x11875a6c, 0x11875390,
        0x1187677c, 0x118763e4, 0x1181ee30, 0x1181f178, 0x118a28ac,
        0x118a2564, 0x118a5ec8, 0x118a5b58, 0x118a69a4, 0x118a665c,
        0x1192dcec, 0x1192e034, 0x1187f470, 0x1187f004, 0x11834aa4,
        0x11834738, 0x118a3e3c, 0x118a3a30, 0x118a4a08, 0x118a4674,
        0x118770e0, 0x11876d6c, 0x11934de4, 0x11935208, 0x11816848,
        0x11816414, 0x119306e0, 0x119302ac, 0x11933a24, 0x119336dc,
        0x11813358, 0x11813010
    };
    for (DWORD table : tables)
        if (*(DWORD*)weapon == table + g_mpDelta) return true;
    auto res = g_partResourceById.find(F<int>(weapon,WPN_ITEM_ID));
    const char* family = res != g_partResourceById.end() ? res->second.c_str() :
        cls && !strncmp(cls,"weapon_",7) ? cls+7 : nullptr;
    if (!family) return false;
    static const char* names[] = {
        "accelerator", "anniv24dualsword", "asusas12", "backfliphg", "beamgun",
        "bisonfox", "burstdischarge", "chainmg", "coindart", "destroyer",
        "dgaxe", "divinespear", "divinetitanex", "dvhammer", "forgesword",
        "frostbite", "gnomepistol", "halogunex", "hammerdesert", "hdaggerb",
        "huntgrenade", "ignitemg", "ignitebomb", "janus1", "jumpspirit",
        "katanad", "lightningmg36", "lightningsg", "lightningsmg", "linkattacksg",
        "leapstrikegun", "m3dragonex", "magicknife", "murasame", "satellitemg",
        "sfboomerang", "sgdrillvortex", "shiftexpar", "soulreaper", "speargun",
        "transformgun", "tyrantmace", "whipflail", "wolfpack", "y23s2buffaug",
        "y23s3buffm249", "y23s3katanad", "y24s1laserminigun", "y24s2usas12",
        "y24s3p90", "y25s1runeblade", "y25s2hk121", "y25s3ironfan", "y25s3sflaser",
        "y25s4uts15", "y26s1m32"
    };
    for (const char* name : names)
        if (!strncmp(family, name, strlen(name))) return true;
    return false;
}

static float PartRepairDamage(void* attacker, void* inflictor, float damage, int bits,
                              bool reconstructed, void** appliedPlayer)
{
    *appliedPlayer = nullptr;
    if (!g_partActiveTramp || g_partActiveTramp == (PartCollectFn)1 || !g_partPassiveTramp ||
        damage <= 0 || !(bits & (2 | 4 | 64 | 0x1000000)) || !attacker) return damage;
    __try
    {
        auto av = (unsigned char*)attacker;
        if (!Readable(av + EV_FLAGS, 4) || !(F<int>(av, EV_FLAGS) & FL_CLIENT)) return damage;
        auto player = (unsigned char*)PrivateOf(F<void*>(av,EV_CONTAINING_ENTITY));
        if (!player || !Readable(player + 0x3460, 1) || player[0x2166] || player[0x3460] ||
            player == g_partAppliedPlayer) return damage;
        auto weapon = g_partDamageSource.player == player && g_partDamageSource.weapon ?
            (unsigned char*)g_partDamageSource.weapon : PartEntityOfHandle(player + PL_ACTIVE_HANDLE);
        if (!reconstructed && g_partDamageSource.player != player && !PartRepairedWeapon(weapon)) return damage;

        // For reconstructed hits the inflictor is the player, and the active
        // collector receives the firing weapon from PartDamageSource.
        // Native projectiles retain the engine's own inflictor-based lookup.
        typedef double(__fastcall* PartSum)(void*, void*, int, int, void*);
        double bonus = 0;
        bool previousCollecting = g_partRepairCollecting;
        g_partRepairCollecting = true;
        __try {
            bonus = ((PartSum)(0x114b95f0 + g_mpDelta))(player, nullptr, PART_DAMAGE, 0,
                reconstructed || g_partDamageSource.player == player ? attacker : inflictor);
        } __finally { g_partRepairCollecting = previousCollecting; }
        if (!std::isfinite(bonus) || bonus <= 0) return damage;
        *appliedPlayer = player;
        float applied = damage * (1.f + (float)bonus);
        static int reports = 0;
        if (reports++ < 120)
        {
            auto pev = weapon && Readable(weapon + 8, 4) ? F<unsigned char*>(weapon,8) : nullptr;
            const char* cls = pev && Readable(pev,4) ? String(F<int>(pev,0)) : nullptr;
            Log("weapon parts: repaired %s damage %.2f -> %.2f (Gun Boost + Power Up %.3f%%)",
                cls ? cls : "skill", damage, applied, bonus * 100.0);
        }
        return applied;
    }
    __except(EXCEPTION_EXECUTE_HANDLER) { return damage; }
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
