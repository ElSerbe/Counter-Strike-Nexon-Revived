// botassist: Gun Deathmatch's weapon sets (the room's option gdmWeapons, Extra Settings). Included by gun_deathmatch.inl.
//
// The original changed the mode's weapons over the years and for events: which level gives what, after how many kills, and
// what the last level gives. The game's own tables (resource/GDMWeaponList and ...Cash) are the last ones, "Revived": 23
// levels and the Glock 18 after 67 kills. The others are from the CSO wiki (Gun Deathmatch, "Weapons arrangement"): 17
// levels and the last one after about 60. They're all shorter than the game's, so they go into its rows in place (rules
// +0x2e0 and, for Lucky Gunman, +0x2ec: begin, end, capacity) with the end and the last level (rules +0x2dc) moved.
// "Random" keeps the game's levels and draws any primary or secondary weapon at each (botassist_gdm_weapons.txt).
// The host's own list (7) says each level's weapons and kills; the host's filter (8) is Random among the weapons of one of
// their weapon filters. Both are made in the room's Extra Settings and come with the match's options.
enum { GDM_SET_REVIVED = 1, GDM_SET_CLASSIC, GDM_SET_CASH, GDM_SET_CRAZY, GDM_SET_PREMIUM, GDM_SET_RANDOM, GDM_SET_OWN, GDM_SET_FILTER };
static const char* const GDM_SET_NAMES[] = { "?", "Revived", "Classic", "Classic (Cash)", "Crazy Event", "Premium Event", "Random", "of the host's own", "from the host's filter" };

struct GdmRow // the game's, 0x24 bytes
{
    int level, type, kills; // type: 0 gives all its weapons, 1 one of them; kills: in all, to reach it
    int weapon[3];          // Item.csv column 5
    float chance[3];        // %; the client is told when the third one is drawn
};
static_assert(sizeof(GdmRow) == 0x24, "the game's row");

struct GdmSetLevel
{
    int kills; // on this level, to leave it (0: the last one)
    int weapon[3];
};
static const GdmSetLevel GDM_CLASSIC[] = {
    { 4, { 22, 28 } },   // M4A1, AK-47
    { 4, { 13, 24 } },   // SG550, G3/SG-1
    { 4, { 102 } },      // TAR-21
    { 4, { 8, 27 } },    // AUG, SG552
    { 4, { 108, 107 } }, // M16A4, AN-94
    { 4, { 18, 35 } },   // AWP, SVD
    { 4, { 31, 33 } },   // SCAR, XM8
    { 4, { 15, 14 } },   // FAMAS, Galil
    { 4, { 38, 39 } },   // K1A, USAS-12
    { 4, { 19, 36 } },   // MP5, MP7A1
    { 3, { 21, 5 } },    // M3, XM1014
    { 3, { 20, 41 } },   // M249, QBB-95
    { 2, { 3 } },        // Scout
    { 3, { 30 } },       // P90
    { 3, { 26, 10 } },   // Desert Eagle, Dual Elites
    { 3, { 23, 7 } },    // TMP, MAC-10
    { 3, { 1, 11 } },    // P228, Five-SeveN
    { 0, { 17 } },       // Glock 18
};
static const GdmSetLevel GDM_CASH[] = {
    { 4, { 87 } },       // M14 EBR
    { 4, { 115 } },      // MG36
    { 4, { 102 } },      // TAR-21
    { 4, { 122 } },      // AS50
    { 4, { 128 } },      // StG 44
    { 4, { 119, 103 } }, // XM2010, Barrett M95
    { 4, { 66 } },       // M24
    { 4, { 95 } },       // Kriss Super V
    { 4, { 113 } },      // Thompson
    { 4, { 128 } },      // StG 44
    { 3, { 58, 121 } },  // M1887, KSG-12
    { 3, { 79, 115 } },  // HK23E, MG36
    { 2, { 3 } },        // Scout
    { 3, { 95 } },       // Kriss Super V
    { 3, { 46, 67 } },   // Anaconda, Dual Infinity
    { 3, { 84 } },       // Infinity Black
    { 3, { 86 } },       // Infinity Silver
    { 0, { 17 } },       // Glock 18
};
static const GdmSetLevel GDM_CRAZY[] = {
    { 4, { 267, 65 } },       // Brick Piece V2, Lightning AR-1
    { 4, { 181, 227 } },      // Thunderbolt, Savery
    { 4, { 169, 116 } },      // Ethereal, Blaster
    { 4, { 285, 200, 135 } }, // Newcomen, Needler, Tempest
    { 4, { 111 } },           // Volcano
    { 4, { 55, 54, 69 } },    // AK-47 Gold, M4A1 Scope, M4A1 Gold
    { 4, { 60, 139 } },       // F2000, M14 EBR Gold
    { 4, { 183, 168 } },      // OICW, Lightning AR-2
    { 4, { 68, 88 } },        // Lightning SMG-1, USAS-12 Camo
    { 4, { 82, 145 } },       // MP5 White Tiger, TMP Dragon
    { 3, { 149, 182, 63 } },  // KSG-12 Gold, Double Barrel Gold, M1887 Gold
    { 3, { 241, 198, 150 } }, // Aeolis, MG36 Gold, Avalanche
    { 3, { 53, 100, 64 } },   // M200, TRG-42 White Gold, SL8 Gold
    { 3, { 89, 110 } },       // Thompson Gold, P90 Lapin
    { 3, { 290, 235, 56 } },  // Dart Pistol, Cyclone, Desert Eagle Gold
    { 3, { 104, 61 } },       // MP5 Gold, K1ASE
    { 3, { 127, 97, 99 } },   // Divine Lock, Lightning BIG-EYE, Luger Gold
    { 0, { 136 } },           // Wild Wing
};
static const GdmSetLevel GDM_PREMIUM[] = {
    { 4, { 307, 306 } },      // AK-47 Paladin, M4A1 Dark Knight
    { 4, { 338, 378 } },      // SG552 Lycanthrope, AUG Guardian
    { 4, { 340, 295, 328 } }, // Tornado, Coil Machine Gun, Brick Piece T50
    { 4, { 303, 116, 135 } }, // Laser Minigun, Blaster, Tempest
    { 4, { 65, 168 } },       // Lightning AR-1, Lightning AR-2
    { 4, { 207, 385 } },      // Plasma Gun, Stun Rifle
    { 4, { 367, 144, 258 } }, // Red Dragon Cannon, Black Dragon Cannon, Eruptor
    { 4, { 193, 391 } },      // Ripper, Rock Breaker
    { 4, { 388, 227 } },      // Star Chaser SR, Savery
    { 4, { 311, 100, 336 } }, // AWP Elven Ranger, TRG-42 White Gold, Power Falcon
    { 3, { 362, 369 } },      // Sterling Bayonet, Brick Piece S1451
    { 3, { 111, 337, 297 } }, // Volcano, Flame Jackhammer, Brick Piece M777
    { 2, { 373, 235 } },      // Python Desperado, Cyclone
    { 3, { 379, 298 } },      // Pesticide Sprayer, Air Burster
    { 3, { 381, 327, 192 } }, // Bouncer, Batista, Triple Barrel
    { 3, { 78, 318, 283 } },  // Dual Infinity Final, M950 Attack, M950
    { 3, { 127, 136, 290 } }, // Divine Lock, Wild Wing, Dart Pistol
    { 0, { 220 } },           // Triple Tactical Knife
};

static std::set<int> g_gdmOnly; // what a random draw is limited to (GDM_SET_FILTER; empty: everything)

static std::vector<int> GdmNumbers(const std::string& s)
{
    std::vector<int> out;
    for (size_t i = 0; i < s.size();)
    {
        size_t end = s.find(',', i);
        if (end == std::string::npos)
            end = s.size();
        int n = atoi(s.substr(i, end - i).c_str());
        if (n > 0)
            out.push_back(n);
        i = end + 1;
    }
    return out;
}

// "<kills>:<weapon>,<weapon>;...": the levels that can be played. A weapon the mode can't give (botassist_gdm_weapons.txt
// doesn't have it: no model, no code, knives) is left out
static std::vector<GdmSetLevel> GdmOwnLevels(const std::string& s)
{
    std::vector<GdmSetLevel> out;
    int left = 0;
    for (size_t i = 0; i < s.size() && out.size() < 23;)
    {
        size_t end = s.find(';', i);
        if (end == std::string::npos)
            end = s.size();
        std::string level = s.substr(i, end - i);
        i = end + 1;
        size_t colon = level.find(':');
        if (colon == std::string::npos)
            continue;
        GdmSetLevel l = { (std::max)(1, (std::min)(20, atoi(level.c_str()))), {} };
        int n = 0;
        for (int id : GdmNumbers(level.substr(colon + 1)))
            if (n < 3 && g_gdmNames.count(id))
                l.weapon[n++] = id;
            else
                left++;
        if (n)
            out.push_back(l);
    }
    if (!out.empty())
        out.back().kills = 0;
    if (left)
        Log("GDM: %d weapons of the host's list left out: the mode can't give them", left);
    return out;
}

static const int GDM_RULES_LAST = 0x2dc, GDM_RULES_ROWS[2] = { 0x2e0, 0x2ec }; // the last level; the two vectors
static std::vector<GdmRow> g_gdmOwn[2];   // the game's rows as it read them
static std::vector<GdmRow> g_gdmTable[2]; // the match's: what a draw starts from (the game's copy names one weapon after it)
static int g_gdmSet = 0;                  // the set in the rules

static std::vector<GdmRow> GdmSetRows(int set, const std::vector<GdmRow>& own)
{
    const GdmSetLevel* from = nullptr;
    int count = 0;
    std::vector<GdmSetLevel> mine;
    switch (set)
    {
    case GDM_SET_CLASSIC: from = GDM_CLASSIC, count = sizeof(GDM_CLASSIC) / sizeof(*from); break;
    case GDM_SET_CASH: from = GDM_CASH, count = sizeof(GDM_CASH) / sizeof(*from); break;
    case GDM_SET_CRAZY: from = GDM_CRAZY, count = sizeof(GDM_CRAZY) / sizeof(*from); break;
    case GDM_SET_PREMIUM: from = GDM_PREMIUM, count = sizeof(GDM_PREMIUM) / sizeof(*from); break;
    case GDM_SET_OWN:
        mine = GdmOwnLevels(g_roomOpts.gdmLevels);
        if (mine.size() < 2)
        {
            Log("GDM: the host's own list has nothing to play: the game's own weapons");
            return own;
        }
        from = mine.data(), count = (int)mine.size();
        break;
    default: return own;
    }
    std::vector<GdmRow> rows;
    int kills = 0;
    for (int i = 0; i < count; i++)
    {
        const int* w = from[i].weapon;
        GdmRow r = { i + 1, from[i].kills ? 1 : 0, kills, { w[0], w[1], w[2] }, { 100, 0, 0 } };
        if (r.type && w[2])
            r.chance[0] = 35, r.chance[1] = 35, r.chance[2] = 30; // (the game's own for three of a kind)
        else if (r.type && w[1])
            r.chance[0] = 50, r.chance[1] = 50;
        rows.push_back(r);
        kills += from[i].kills;
    }
    return rows;
}

// the room's set into the rules: at the first frame of a map, before anybody is told what the last level is
static void GdmApplySet(unsigned char* rules)
{
    if (!rules || !Readable(rules, 0x300) || *(DWORD*)rules != MP_GDM_RULES_VT + g_mpDelta)
        return;
    int set = g_roomOpts.gdmWeapons;
    GdmRow** v = (GdmRow**)(rules + GDM_RULES_ROWS[0]);
    if (!v[0] || v[1] <= v[0] || !Readable(v[0], (v[1] - v[0]) * sizeof(GdmRow)))
        return;
    // our mark: the first row's chances add up to 101 (the game's to 100, whenever it reads its table again)
    bool ours = v[0]->chance[0] + v[0]->chance[1] + v[0]->chance[2] > 100.5f;
    if (ours && set == g_gdmSet)
        return;
    g_gdmOnly.clear();
    if (set == GDM_SET_FILTER)
    {
        for (int id : GdmNumbers(g_roomOpts.gdmPool))
            if (g_gdmNames.count(id))
                g_gdmOnly.insert(id);
        Log("GDM: the host's filter has %d weapons for the mode%s", (int)g_gdmOnly.size(), g_gdmOnly.empty() ? ": any weapon instead" : "");
    }
    for (int k = 0; k < 2; k++)
    {
        v = (GdmRow**)(rules + GDM_RULES_ROWS[k]);
        int had = v[0] && v[1] > v[0] ? (int)(v[1] - v[0]) : 0, room = v[0] && v[2] > v[0] ? (int)(v[2] - v[0]) : 0;
        if (!ours)
            g_gdmOwn[k] = had && Readable(v[0], had * sizeof(GdmRow)) ? std::vector<GdmRow>(v[0], v[0] + had) : std::vector<GdmRow>();
        std::vector<GdmRow> rows = GdmSetRows(set, g_gdmOwn[k]);
        if (rows.size() < 2 || (int)rows.size() > room || !Readable(v[0], room * sizeof(GdmRow)))
        {
            Log("GDM: no room for the weapon set %s (%d levels, %d fit): the game's own", GDM_SET_NAMES[set], (int)rows.size(), room);
            g_gdmTable[k] = g_gdmOwn[k];
            continue;
        }
        g_gdmTable[k] = rows;
        for (auto& r : rows)
            if (r.type)
                r.chance[r.weapon[2] ? 2 : r.weapon[1] ? 1 : 0] += 1.0f; // (the mark; and a draw of exactly 100 gave nothing)
        memcpy(v[0], rows.data(), rows.size() * sizeof(GdmRow));
        v[1] = v[0] + rows.size();
        if (k == 0)
            *(int*)(rules + GDM_RULES_LAST) = rows.back().level;
    }
    g_gdmSet = set;
    if (g_gdmTable[0].size())
        Log("GDM: weapon set %s, %d levels, the last one after %d kills", GDM_SET_NAMES[set], (int)g_gdmTable[0].size(),
            g_gdmTable[0].back().kills);
}
