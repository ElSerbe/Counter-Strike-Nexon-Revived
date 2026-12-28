// ---------------------------------------------------------------- the voices, the ability and the scenario levels of a mod's character
// How it's written in mod.json is in mod_characters_data.inl; who wears which, in custom_looks.inl.
//   - Voices: the radio, the pain, the death, the round's start and end... all go through one message: the name of a sentence and
//     the number of a bank (mp.dll 0x114e50b0 to one, 0x114e5120 to all; the number comes from 0x114b9160), and each PC looks up
//     its sound (hw.dll LookupVoice 0x020c7c30). A character's own is a bank after the game's: whoever hasn't the mod hears an
//     ordinary man or woman. The hooks are new_characters.inl's, which ask here first. "kill", "multikill", "killzombie" and "spawn"
//     aren't in the game: said by the player, as any sound.
//   - Ability: mp.dll 0x109358a0 makes a player's (each has an object in the list at 0x11e65ed4, made for the modes with abilities)
//     when their class changes: 0x10938b50 asks hw.dll's ClassModManager which one the class has (0x01fd7a80: record of a type,
//     10 the ability), 0x107266e0 its two times (0x01fd7b50). While one of those two works for a player with an ability of
//     their own, the record is ours: +0xa the ability's number, +0xc and +0x10 the seconds to use it again and those it lasts.
//     When it starts (0x10727e90), the second it ends goes to +0x24 of the ability (+0xcc of the player's object): that's when an
//     "abilityShot" of its own goes, a mod gun's "shot" (custom_shots.inl) from whoever used it.
//   - Scenario: 0x10935a30 fills the five levels of a class (+0x64: start, most and gained of each) when somebody appears; ours
//     go over them, and 0x10937750 tells the player's screen.
// On the host: the bots with a mod's character too. Untested in game (2026-12-23).
static McCharacter* McDef(int def)
{
    return def >= 0 && def < (int)g_clDefs.size() && g_clDefs[def].kind == CL_CHARACTER ? &g_clDefs[def].own : nullptr;
}

// the mod's character a player is now; -1 for a zombie
static int McWorn(int i, unsigned char* pl)
{
    if (i < 1 || i > 64 || !pl || !Readable(pl, 0x2170) || pl[0x2166])
        return -1;
    return ClWorn(g_clPlayers[i], pl);
}

// ---- voices
static bool g_mcBanked = false;
static McCharacter* g_mcByBank[0x100];

static void McForget() // the mods are read again (ClClear)
{
    g_mcBanked = false;
    memset(g_mcByBank, 0, sizeof(g_mcByBank));
}

static bool McReady()
{
    if (g_mcBanked)
        return true;
    static bool read = false;
    if (g_clDefs.empty() && !read && g_customMounted) // a guest: nothing has read them here
    {
        read = true;
        McReadMods();
    }
    if (g_clDefs.empty())
        return false;
    g_mcBanked = true;
    std::vector<std::pair<std::string, McCharacter*>> all;
    for (auto& d : g_clDefs)
        if (d.kind == CL_CHARACTER && d.own.Speaks())
            all.push_back({ d.id, &d.own });
    McBanks(all);
    int missing = 0;
    for (auto& c : all)
    {
        if (c.second->bank)
            g_mcByBank[c.second->bank] = c.second;
        for (auto& v : c.second->voices)
        {
            auto gone = std::remove_if(v.second.begin(), v.second.end(), [&](const std::string& f) {
                bool here = GameFileExists(("sound/" + f).c_str());
                if (!here && missing++ < 10)
                    Log("mod characters: '%s': sound/%s isn't in the game's files", c.first.c_str(), f.c_str());
                return !here;
            });
            v.second.erase(gone, v.second.end());
        }
    }
    if (!all.empty())
        Log("mod characters: %d with voices of their own", (int)all.size());
    return true;
}

// the game's table of classes says who is a man
static int McGameBank(const std::string& res, bool woman)
{
    if (!_stricmp(res.c_str(), "man") || !_stricmp(res.c_str(), "woman"))
        return !_stricmp(res.c_str(), "woman");
    HMODULE hw = GetModuleHandleA("hw.dll");
    NchRow* rows = hw ? (NchRow*)(0x02bfd4a8 + NchDelta(hw)) : nullptr;
    if (res.empty() || !rows || !Readable(rows, sizeof(NchRow) * 166))
        return woman;
    for (int i = 0; i < 166; i++)
        if (rows[i].cls == i && rows[i].res && Readable(rows[i].res, 32) && !_stricmp(rows[i].res, res.c_str()))
            return McBankOf(i, !rows[i].male);
    return woman;
}

// one of the sounds of a moment: all of them, in any order, before one is heard again, and never the same twice in a row
static const char* McPick(const std::vector<std::string>& list)
{
    struct Bag { std::vector<std::string> left; std::string last; };
    static std::map<std::string, Bag> bags; // by what's in the list: it may be read again, or be another mod's
    if (list.size() < 2)
        return list.empty() ? nullptr : CwIntern(list[0]);
    std::string key;
    for (auto& f : list)
        key += f + '|';
    Bag& bag = bags[key];
    if (bag.left.empty())
        bag.left = list;
    size_t at = rand() % bag.left.size();
    if (bag.left[at] == bag.last)
        at = (at + 1) % bag.left.size();
    bag.last = bag.left[at];
    bag.left.erase(bag.left.begin() + at);
    return CwIntern(bag.last);
}

static const char* McVoice(const char* sentence, int bank)
{
    if (bank < MC_BANKS || bank >= MC_BANKS_END || !sentence)
        return nullptr;
    McCharacter* c = McReady() ? g_mcByBank[bank] : nullptr;
    if (!c)
        return g_nchLookup(sentence, 0);
    const char* name = !strncmp(sentence, "%!", 2) ? sentence + 2 : sentence;
    auto v = c->voices.find(name);
    if (v != c->voices.end() && !v->second.empty())
        return McPick(v->second);
    int game = McGameBank(c->voicesOf.empty() ? c->cls : c->voicesOf, c->woman);
    const char* sound = HookedNchLookup(sentence, game);
    return sound || game <= 1 ? sound : g_nchLookup(sentence, c->woman);
}

// the bank of whoever speaks, in the server; 0: the game's
static int McServerBank(unsigned char* pl)
{
    void* pev = Readable(pl + 8, 4) ? *(void**)(pl + 8) : nullptr;
    void* e = pev && Readable((unsigned char*)pev + EV_CONTAINING_ENTITY, 4) ? *(void**)((unsigned char*)pev + EV_CONTAINING_ENTITY) : nullptr;
    int def = e ? McWorn(CwIndex(e), pl) : -1;
    McCharacter* c = def >= 0 && McReady() ? McDef(def) : nullptr;
    return c ? c->bank : 0;
}

// and of this PC's player, by the model they're drawn with
static int McClientBank()
{
    int who = g_mhHw ? MhHw<int>(MH_LOCAL) : -1;
    if (who < 0 || who >= 64 || !McReady())
        return 0;
    const char* model = &MhHw<char>(MH_MODEL) + who * MH_PLAYER_SIZE;
    if (!memchr(model, 0, 64))
        return 0;
    for (auto& d : g_clDefs)
        if (d.kind == CL_CHARACTER && d.own.bank && !_stricmp(d.key.c_str(), model))
            return d.own.bank;
    return 0;
}

static void McSay(void* e, const std::vector<std::string>& list) // out loud
{
    if (!list.empty())
        ((EmitSoundFn)(MP_EMIT_SOUND + g_mpDelta))(e, 2 /* CHAN_VOICE */, McPick(list), 1.0f, 0.8f, 0, 100);
}

static void McPrecache(McCharacter& c, const std::string& id, PrecacheFn model, PrecacheFn sound, bool check)
{
    if (c.shot && !CsPrecache(c.shot.get(), id, model, sound, check) && check)
        c.shot = nullptr;
    for (auto* list : { &c.kill, &c.spawn, &c.multikill, &c.killzombie })
    {
        if (check)
            list->erase(std::remove_if(list->begin(), list->end(), [](const std::string& f) { return !GameFileExists(("sound/" + f).c_str()); }), list->end());
        for (auto& f : *list)
            sound(CwIntern(f));
    }
}

// ---- ability
typedef void*(__fastcall* McRecordFn)(void* self, void* edx, int user, int type);
typedef void*(__fastcall* McRecordOfFn)(void* self, void* edx, int user, int type, int number);
typedef void*(__fastcall* McMakeFn)(int* holder, void* edx, int cls);
typedef void(__fastcall* McTellFn)(void* ability, void* edx, unsigned char* player);
typedef void(__fastcall* McHolderFn)(int* holder, void* edx);
static McRecordFn g_mcRecord;
static McRecordOfFn g_mcRecordOf;
static McMakeFn g_mcMake;
static McTellFn g_mcTell;
static McHolderFn g_mcLevels;
static const int* g_mcAsked; // the record for the player being seen to; null: the game's
static int g_mcClassSkill;   // and the ability of the game's character they play as
static int g_mcPicked;       // the one its player chose, when the last question was answered with it
static bool g_mcOther[65];   // each one's ability is the one picked in Class Awakening, not their character's
static int g_mcMade[65];     // the character each one's ability was made for, + 1

// the ability its player chose for the character in Class Awakening goes over the one of its mod.json (#349)
static void* McChosen(void* self, int user)
{
    void* r = g_mcRecord(self, nullptr, user, 10);
    int n = r ? ((const short*)r)[5] : 0;
    if (n <= 0 || n == ((const short*)g_mcAsked)[5] || n == g_mcClassSkill)
        return nullptr;
    g_mcPicked = n;
    return r;
}

static void* __fastcall HookedMcRecord(void* self, void* edx, int user, int type)
{
    if (g_mcAsked && type == 10)
        if (void* chosen = McChosen(self, user))
            return chosen;
    if (g_mcAsked && type == 10)
        return *(const short*)((const char*)g_mcAsked + 0xa) ? (void*)g_mcAsked : nullptr;
    return g_mcRecord(self, edx, user, type);
}
static void* __fastcall HookedMcRecordOf(void* self, void* edx, int user, int type, int number)
{
    if (g_mcAsked && (type & 0xffff) == 10 && !McChosen(self, user))
        return (void*)g_mcAsked;
    return g_mcRecordOf(self, edx, user, type, number);
}

// ---- the traits of Class Awakening (#349)
// hw.dll keeps each user's classes with their traits by the class's item, and at 0x01fd7fe0 (user, item) puts together the ones in
// use. mp.dll says which class at each spawn (0x107bbc00, the player's +0x2156) and client.dll for its own player (the scoreboard's).
// For a mod's character both say the game's soldier under it, so what its player gave the character in the window did nothing: here
// it's the character's own item. The levels of the scenario are read by the same number (0x01fd7c40).
typedef void(__fastcall* McClassFn)(void* self, void* edx, int user, int item);
typedef int*(__fastcall* McEntryFn)(void* self, void* edx, int user, int item);
typedef void(__fastcall* McSpawnFn)(unsigned char* self, void* edx);
static McClassFn g_mcClass;
static McSpawnFn g_mcSpawn;
static DWORD g_mcHw;
static void* g_mcTraits;          // hw.dll's keeper of all that
static bool g_mcServer;           // it's the server who asks
static int g_mcMine, g_mcMineOf;  // this PC's player's character: its item, and the game's one under it
static int g_mcMyClass;           // what the client said last

static int McItemOf(int def, int* base = nullptr)
{
    if (def >= 0 && def < (int)g_clDefs.size() && MiAny())
        for (auto& m : g_miItems)
            if (m.second.kind == "character" && !_stricmp(m.second.id.c_str(), g_clDefs[def].id.c_str()))
            {
                if (base)
                    *base = m.second.base;
                return m.first;
            }
    return 0;
}

static void __fastcall HookedMcClass(void* self, void* edx, int user, int item)
{
    g_mcTraits = self;
    if (!g_mcServer && user && user == ((int (*)())(0x026840b0 + g_mcHw))())
    {
        g_mcMyClass = item;
        if (g_mcMine && item == g_mcMineOf)
            item = g_mcMine;
    }
    g_mcClass(self, edx, user, item);
}

// the player's class is the character's own item while the game looks at it
struct McAsItself
{
    unsigned short* at = nullptr;
    unsigned short was = 0;
    McAsItself(unsigned char* pl, int def)
    {
        int item = McItemOf(def);
        if (!item || !Readable(pl + 0x2156, 2))
            return;
        at = (unsigned short*)(pl + 0x2156);
        was = *at;
        *at = (unsigned short)item;
    }
    ~McAsItself()
    {
        if (at)
            *at = was;
    }
};

static int McUserOf(unsigned char* pl) // its account's number, as the traits go by
{
    return ((int(__fastcall*)(void*, void*))(0x114b7f00 + g_mpDelta))(pl, nullptr);
}

static void __fastcall HookedMcSpawn(unsigned char* self, void* edx)
{
    unsigned char* pl = Readable(self, 12) ? *(unsigned char**)(self + 8) : nullptr;
    void* pev = pl && Readable(pl, 0x2170) ? *(void**)(pl + 8) : nullptr;
    void* e = pev && Readable((unsigned char*)pev + EV_CONTAINING_ENTITY, 4) ? *(void**)((unsigned char*)pev + EV_CONTAINING_ENTITY) : nullptr;
    McAsItself as(pl, e ? McWorn(CwIndex(e), pl) : -1);
    g_mcServer = true;
    g_mcSpawn(self, edx);
    g_mcServer = false;
}

// each frame of the client: is its player another character now?
static void McMineFrame()
{
    static DWORD next = 0;
    DWORD now = GetTickCount();
    if ((int)(now - next) < 0 || !g_mcClass || !g_mhHw || !g_mcTraits)
        return;
    next = now + 500;
    int who = MhHw<int>(MH_LOCAL), mine = 0, of = 0;
    const char* model = who >= 0 && who < 64 && McReady() ? &MhHw<char>(MH_MODEL) + who * MH_PLAYER_SIZE : nullptr;
    if (model && memchr(model, 0, 64))
        for (int k = 0; k < (int)g_clDefs.size() && !mine; k++)
            if (g_clDefs[k].kind == CL_CHARACTER && !_stricmp(g_clDefs[k].key.c_str(), model))
                mine = McItemOf(k, &of);
    if (mine == g_mcMine)
        return;
    g_mcMine = mine;
    g_mcMineOf = of;
    int user = ((int (*)())(0x026840b0 + g_mcHw))();
    if (user && g_mcMyClass)
        g_mcClass(g_mcTraits, nullptr, user, mine && g_mcMyClass == of ? mine : g_mcMyClass);
}

static void SafeMcMineFrame()
{
    __try
    {
        McMineFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_mcTraits = nullptr;
    }
}

// which ability a player's character has: -1 the game's own for their class
static int McSkillOf(const McCharacter& c, unsigned char* pl)
{
    if (c.skill >= 0)
        return c.skill;
    const McClass* k = McClassOf(c.cls); // ("class" of the other team: it's on an ordinary soldier of theirs, with its ability)
    return k && *(int*)(pl + 0xcd4) != k->cls ? k->skill : -1;
}

static bool McRecordFor(int i, unsigned char* pl, int (&record)[16])
{
    McCharacter* c = McDef(McWorn(i, pl));
    if (!c)
        return false;
    int skill = McSkillOf(*c, pl);
    if (skill < 0 && (c->cooldown > 0 || c->seconds >= 0))
        if (const McClass* k = McClassOf(c->cls))
            skill = k->skill;
    if (skill < 0)
        return false;
    memset(record, 0, sizeof(record));
    ((short*)record)[4] = 10;
    ((short*)record)[5] = (short)skill;
    ((float*)record)[3] = c->cooldown > 0 ? c->cooldown : g_mcTimes[skill][0];
    ((float*)record)[4] = c->seconds >= 0 ? c->seconds : g_mcTimes[skill][1];
    return true;
}

static int McClassSkill(int i, unsigned char* pl)
{
    McCharacter* c = McDef(McWorn(i, pl));
    const McClass* k = c ? McClassOf(c->cls) : nullptr;
    return k ? k->skill : 0;
}

static unsigned char* McPlayer(int i) // a person or a bot
{
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    void* e = entOf && g_pGlobals && *g_pGlobals && i <= *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS) ? entOf(i) : nullptr;
    return e && *(int*)e == 0 && PrivateOf(e) && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) ? (unsigned char*)PrivateOf(e) : nullptr;
}

static void* __fastcall HookedMcMake(int* holder, void* edx, int cls)
{
    int i = holder ? *holder : 0, record[16];
    unsigned char* pl = i > 0 && i < 65 ? McPlayer(i) : nullptr;
    if (pl)
        g_mcMade[i] = McWorn(i, pl) + 1;
    bool ours = pl && McRecordFor(i, pl, record);
    g_mcAsked = ours ? record : nullptr;
    g_mcClassSkill = ours ? McClassSkill(i, pl) : 0;
    g_mcPicked = 0;
    void* made = g_mcMake(holder, edx, cls);
    g_mcAsked = nullptr;
    if (pl)
        g_mcOther[i] = ours && g_mcPicked;
    static int reports = 0;
    if (ours && g_mcPicked && reports++ < 20)
        Log("mod characters: '%s' has the ability %d, the one picked in Class Awakening", g_clPlayers[i].name.c_str(), g_mcPicked);
    else if (ours && reports++ < 20)
        Log("mod characters: '%s' has the ability %d (%.0f s, again after %.0f s)", g_clPlayers[i].name.c_str(), ((short*)record)[5],
            ((float*)record)[4], ((float*)record)[3]);
    return made;
}

static void __fastcall HookedMcTell(void* ability, void* edx, unsigned char* player)
{
    int record[16];
    void* pev = player ? *(void**)(player + 8) : nullptr;
    void* e = pev ? *(void**)((unsigned char*)pev + EV_CONTAINING_ENTITY) : nullptr;
    bool ours = e && McRecordFor(CwIndex(e), player, record);
    g_mcAsked = ours ? record : nullptr;
    g_mcClassSkill = ours ? McClassSkill(CwIndex(e), player) : 0;
    g_mcTell(ability, edx, player);
    g_mcAsked = nullptr;
}

// ---- the scenario's levels
static const int MC_LEVELS = 0x19;
static void McPutLevels(int* holder, const McCharacter& c, const int* window) // window: what its player's Class Awakening says of it
{
    int first = 1, last = 1;
    for (int k = 0; k < MC_STATS; k++)
    {
        int* s = holder + MC_LEVELS + 3 * k;
        if (c.Stats())
            McStats(c, k, s[0], s[1]);
        if (window && window[1 + k] > 0 && window[1 + k] <= 60)
            s[1] = window[1 + k];
        s[0] = (std::min)(s[0], s[1]);
        first += s[0] - 1;
        last += s[1] - 1;
    }
    holder[0x14] = first;
    holder[0x16] = last;
}

static void __fastcall HookedMcLevels(int* holder, void* edx)
{
    int i = holder ? *holder : 0;
    unsigned char* pl = i > 0 && i < 65 ? McPlayer(i) : nullptr;
    int def = pl ? McWorn(i, pl) : -1;
    // (as the game's soldier under it: the game's table of classes has no row for the mods', and without one it leaves the
    // player half made: the first level gained closed the game)
    g_mcLevels(holder, edx);
    McCharacter* c = pl ? McDef(def) : nullptr;
    if (!c)
        return;
    int item = McItemOf(def);
    const int* window = item && g_mcTraits && g_mcHw ? ((McEntryFn)(0x01fd7c40 + g_mcHw))(g_mcTraits, nullptr, McUserOf(pl), item) : nullptr;
    if (window && !Readable(window, 24))
        window = nullptr;
    if (!c->Stats() && !window)
        return;
    McPutLevels(holder, *c, window);
    ((McHolderFn)(0x10937750 + g_mpDelta))(holder, nullptr);
    static int reports = 0;
    if (reports++ < 20)
    {
        const int* s = holder + MC_LEVELS;
        Log("mod characters: '%s' starts with health %d/%d, damage %d/%d, speed %d/%d, armor %d/%d, ammo %d/%d", g_clPlayers[i].name.c_str(), s[0], s[1],
            s[3], s[4], s[6], s[7], s[9], s[10], s[12], s[13]);
    }
}

// ---- what a character's ability does of its own
static int* McHolder(int i)
{
    if (!Readable((void*)(0x11e65ed4 + g_mpDelta), 8))
        return nullptr;
    int** list = *(int***)(0x11e65ed4 + g_mpDelta);
    int** end = *(int***)(0x11e65ed8 + g_mpDelta);
    if (!list || end - list < i || !Readable(list + i - 1, 4))
        return nullptr;
    int* holder = list[i - 1];
    return holder && Readable(holder, 0xd0) && *holder == i ? holder : nullptr;
}

static void McAbilityFrame(void* e, int i, const McCharacter* c)
{
    static float ends[65]; // when the one that's on ends; 0: none is
    unsigned char* a = nullptr;
    if (c && c->shot && !g_mcOther[i])
        if (int* holder = McHolder(i))
            a = holder[0x32] ? *(unsigned char**)(holder + 0x33) : nullptr;
    float end = a && Readable(a, 0x28) ? *(float*)(a + 0x24) : 0;
    if (end <= Now())
        end = 0;
    if (end > 0 && ends[i] == 0)
    {
        CwSound(e, c->shot->sounds);
        CpSelf(e, *c->shot);
        if (c->shot->damage > 0 || c->shot->allies > 0 || c->shot->push != 0 || c->shot->slowSeconds > 0)
            CfFire(e, c->shot);
        static int reports = 0;
        if (reports++ < 30)
            Log("mod characters: '%s' uses the ability of '%s'", g_clPlayers[i].name.c_str(), c->shot->of.c_str());
    }
    ends[i] = end;
}

// ---- each frame, from custom_looks.inl
struct McSeen { bool alive = false; float frags = 0, killedAt = 0, saidAt = 0; };
static const float MC_MULTIKILL = 6; // seconds from one to the next
static McSeen g_mcSeen[65];
static void McFrame(void* e, int i, unsigned char* pl)
{
    McSeen& s = g_mcSeen[i];
    bool alive = Alive(e);
    float frags = F<float>(Vars(e), ME_EV_FRAGS);
    int def = alive ? McWorn(i, pl) : -1;
    if (McCharacter* c = McDef(def))
    {
        if (!s.alive)
            McSay(e, c->spawn);
        else if (frags > s.frags && frags < s.frags + 20)
        {
            float now = Now(), since = now - s.killedAt;
            bool several = frags > s.frags + 1 || (since >= 0 && since < MC_MULTIKILL);
            s.killedAt = now;
            // (not over what it's still saying: a horde would be one line cut by the next)
            if (rand() % 100 < c->killChance && (now < s.saidAt || now > s.saidAt + 2.5f))
            {
                s.saidAt = now;
                bool zombies = !c->killzombie.empty() && ZombieMode(GameMode());
                if (several && !c->multikill.empty() && !(zombies && rand() % 2))
                    McSay(e, c->multikill);
                else
                    McSay(e, zombies && (c->kill.empty() || rand() % 2) ? c->killzombie : c->kill);
            }
        }
    }
    s.alive = alive;
    s.frags = frags;
    McAbilityFrame(e, i, McDef(def));
    // the character changed after the ability was made (or the server only told who wears which now): made again
    if (!alive || pl[0x2166] || !g_mcMake || g_mcMade[i] == def + 1)
        return;
    int* holder = McHolder(i);
    if (!holder || !holder[0x32]) // (not made yet: this one will be)
        return;
    g_mcMade[i] = def + 1;
    holder[0x32] = 0;
    if (g_mcClass && g_mcTraits && !(F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT))
    {
        int item = McItemOf(def);
        g_mcServer = true;
        g_mcClass(g_mcTraits, nullptr, McUserOf(pl), item ? item : *(unsigned short*)(pl + 0x2156));
        g_mcServer = false;
    }
    ((McHolderFn)(0x109358a0 + g_mpDelta))(holder, nullptr);
}

static void InstallModCharacters(HMODULE client) // once the game's three libraries are there
{
    static const unsigned char record[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c, 0x83, 0x7d, 0x0c, 0x00 }, of[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08, 0x53, 0x56, 0x57 };
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || !client || g_mcRecord)
        return;
    DWORD delta = VcDelta(hw);
    bool ok = VcHook(0x01fd7a80 + delta, record, sizeof(record), 6, (void*)HookedMcRecord, (void**)&g_mcRecord) &&
              VcHook(0x01fd7b50 + delta, of, sizeof(of), 6, (void*)HookedMcRecordOf, (void**)&g_mcRecordOf);
    static const unsigned char cls[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x38, 0x83, 0x7d, 0x08, 0x00 };
    g_mcHw = delta;
    bool traits = ok && VcHook(0x01fd7fe0 + delta, cls, sizeof(cls), 6, (void*)HookedMcClass, (void**)&g_mcClass);
    Log("mod characters: hw.dll %s%s", ok ? "ok" : "isn't the expected one: no abilities of their own", traits ? "" : "; no traits of their own");
}

static void InstallModCharactersServer()
{
    static const unsigned char seh[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff }, tell[] = { 0x55, 0x8b, 0xec, 0x51, 0x53 }, spawn[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x56, 0x8b, 0xf1, 0x57 };
    if (g_mcMake)
        return;
    g_mcMake = (McMakeFn)DetourChecked(0x10938b50, seh, sizeof(seh), (void*)HookedMcMake, "mod characters' ability");
    g_mcTell = (McTellFn)DetourChecked(0x107266e0, tell, sizeof(tell), (void*)HookedMcTell, "mod characters' ability");
    g_mcLevels = (McHolderFn)DetourChecked(0x10935a30, seh, sizeof(seh), (void*)HookedMcLevels, "mod characters' levels");
    if (g_mcClass)
        g_mcSpawn = (McSpawnFn)DetourChecked(0x107bbc00, spawn, sizeof(spawn), (void*)HookedMcSpawn, "mod characters' traits");
    Log("mod characters: abilities %s, scenario levels %s, traits %s", g_mcMake && g_mcTell ? "ok" : "NOT set", g_mcLevels ? "ok" : "NOT set", g_mcSpawn ? "ok" : "NOT set");
}
