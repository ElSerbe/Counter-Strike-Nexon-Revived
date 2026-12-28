// ---------------------------------------------------------------- what a mod's character has of its own: how it's written in mod.json
// "voices", "voicesOf", "ability", "abilityShot", "abilityCooldown", "abilitySeconds", "scenario" of a character (custom_looks.inl reads the rest,
// mod_characters.inl does it in the match).
struct McClass { const char* res; int cls, skill; }; // the game's characters with an ability: their class number and which one
static const McClass g_mcClasses[] = {
    { "buffclass19s1tr", 100, 2 }, { "buffclass19s1ct", 101, 1 }, { "buffclass19s2tr", 104, 4 }, { "buffclass19s2ct", 105, 3 },
    { "buffclass19s3tr", 108, 5 }, { "buffclass19s3ct", 109, 5 }, { "buffclass19s4tr", 112, 7 }, { "buffclass19s4ct", 113, 6 },
    { "buffclass20s2tr", 116, 8 }, { "buffclass20s2ct", 117, 8 }, { "buffclass20s3tr", 118, 9 }, { "buffclass20s3ct", 119, 9 },
    { "buffclass20s4tr", 120, 10 }, { "buffclass20s4ct", 121, 11 }, { "buffclass21s1tr", 122, 12 }, { "buffclass21s1ct", 123, 13 },
    { "buffclass21s2tr", 124, 14 }, { "buffclass21s2ct", 125, 15 }, { "buffclass21s3tr", 126, 16 }, { "buffclass21s3ct", 127, 17 },
    { "buffclass21s4tr", 128, 18 }, { "buffclass21s4ct", 129, 19 }, { "buffclass22s1tr", 130, 20 }, { "buffclass22s1ct", 131, 21 },
    { "buffclass22s2tr", 132, 22 }, { "buffclass22s2ct", 133, 23 }, { "buffclass22s3tr", 134, 24 }, { "buffclass22s3ct", 135, 25 },
    { "buffclass22s4tr", 136, 26 }, { "buffclass22s4ct", 137, 27 }, { "buffclass23s1tr", 138, 28 }, { "buffclass23s1ct", 139, 29 },
    { "buffclass23s2tr", 140, 30 }, { "buffclass23s2ct", 141, 31 }, { "buffclass23s3tr", 142, 32 }, { "buffclass23s3ct", 143, 33 },
    { "buffclass23s4tr", 144, 34 }, { "buffclass23s4ct", 145, 34 }, { "buffclass23s5tr", 146, 36 }, { "buffclass24s1tr", 147, 37 },
    { "buffclass24s1ct", 148, 38 }, { "buffclass24s2tr", 149, 39 }, { "buffclass24s2ct", 150, 40 }, { "buffclass24s3tr", 151, 41 },
    { "buffclass24s3ct", 152, 42 }, { "buffclass24s4tr", 153, 43 }, { "buffclass24s4ct", 154, 44 }, { "buffclass25s1tr", 155, 45 },
    { "buffclass25s1ct", 156, 46 }, { "buffclass25s2tr", 157, 47 }, { "buffclass25s2ct", 158, 48 }, { "buffclass25s3tr", 159, 49 },
    { "buffclass25s3ct", 160, 50 }, { "buffclass25s4tr", 161, 51 }, { "buffclass25s4ct", 162, 52 }, { "buffclass25s5ct", 163, 53 },
    { "buffclass26s1tr", 164, 30 }, { "buffclass26s2ct", 165, 54 },
};
static const char* const g_mcSkillNames[] = { "none", "heal", "damage", "armor", "speed", "ammo", "shield", "explosion", "anthem", "invincible" };
static const int MC_SKILLS = 55;
// seconds until it can be used again and seconds it lasts, by ability (the game's resource/buff/ClassMod.csv)
static const short g_mcTimes[MC_SKILLS][2] = {
    { 0, 0 }, { 50, 12 }, { 50, 10 }, { 50, 1000 }, { 50, 11 }, { 50, 15 }, { 50, 15 }, { 40, 15 }, { 50, 10 }, { 80, 7 }, { 40, 8 },
    { 45, 10 }, { 50, 10 }, { 50, 8 }, { 50, 12 }, { 50, 7 }, { 50, 10 }, { 50, 10 }, { 80, 6 }, { 80, 6 }, { 50, 5 }, { 50, 12 },
    { 40, 0 }, { 40, 0 }, { 60, 15 }, { 60, 15 }, { 50, 12 }, { 50, 12 }, { 50, 10 }, { 50, 10 }, { 50, 12 }, { 50, 5 }, { 50, 12 },
    { 50, 12 }, { 50, 15 }, { 50, 15 }, { 50, 10 }, { 50, 10 }, { 50, 10 }, { 50, 10 }, { 50, 10 }, { 50, 8 }, { 50, 8 }, { 50, 8 },
    { 50, 8 }, { 50, 8 }, { 50, 8 }, { 50, 8 }, { 50, 8 }, { 50, 8 }, { 50, 8 }, { 40, 6 }, { 40, 6 }, { 40, 6 }, { 40, 5 } };

struct McPhrase { const char* name; const char* sentences; }; // the names of mod.json, and the game's sentences each one is
static const McPhrase g_mcPhrases[] = {
    { "go", "MRAD_GO MRAD_GOGOGO MRAD_MOVEOUT" }, { "followme", "MRAD_FOLLOWME MRAD_FOLLOWCOM" }, { "coverme", "MRAD_COVERME" },
    { "backup", "MRAD_BACKUP" }, { "takepoint", "MRAD_TAKEPOINT MRAD_POINT" }, { "holdposition", "MRAD_POSITION" }, { "regroup", "MRAD_REGROUP" },
    { "sticktogether", "MRAD_STICKTOG" }, { "getinposition", "MRAD_GETINPOS" }, { "stormthefront", "MRAD_STORMFRONT" },
    { "fallback", "MRAD_FALLBACK MRAD_CIRCLEBACK" }, { "reportin", "MRAD_REPORTIN" }, { "takingfire", "MRAD_HITASSIST MRAD_IMHIT" },
    { "affirmative", "MRAD_AFFIRM MRAD_ROGER" }, { "negative", "MRAD_NEGATIVE" }, { "enemyspotted", "MRAD_ENEMYSPOT" },
    { "enemydown", "MRAD_ENEMYDOWN" }, { "sectorclear", "MRAD_CLEAR" }, { "inposition", "MRAD_INPOS" }, { "reportingin", "MRAD_REPRTINGIN" },
    { "getout", "MRAD_BLOW" }, { "grenade", "MRAD_FIREINHOLE" }, { "niceshot", "MRAD_NICESHOT" }, { "thanks", "MRAD_THANK" },
    { "help", "MRAD_WANTHELP" }, { "asite", "MRAD_ASITE" }, { "bsite", "MRAD_BSITE" },
    { "roundstart", "MRAD_LETSGO MRAD_LOCKNLOAD MRAD_ELIM MRAD_GETOUT" }, { "win", "MRAD_WIN" }, { "lose", "MRAD_LOSE" },
    { "hurt", "VOICE_HURT_FLESH" }, { "hurthead", "VOICE_HURT_HEAD" }, { "death", "VOICE_DEATH" }, { "ability", "MRAD_BUFFCLASS_SKILL" },
    { "headshot", "MRAD_HEADSHOT" }, { "knifekill", "MRAD_KNIFEKILL" }, { "revenge", "MRAD_REVENGE" }, { "sprint", "MRAD_SPRINT_START" },
    { "sprintend", "MRAD_SPRINT_END" }, { "deadlyshot", "MRAD_DEADLYSHOT" }, { "infected", "MRAD_INFECTION" },
};

static const char* const g_mcStatNames[] = { "health", "damage", "speed", "armor", "ammo" }; // in the game's order
static const int MC_STATS = 5, MC_MOST = 30;

struct McCharacter
{
    std::map<std::string, std::vector<std::string>> voices; // the game's sentence -> sounds, without "sound/"
    // these four the game doesn't say: said out loud, for everyone near. multikill: another one within seconds of the last; killzombie:
    // in the modes with zombies (each of the two, with "kill" when it's empty)
    std::vector<std::string> kill, spawn, multikill, killzombie;
    float killChance = 40;
    std::string voicesOf, cls;
    bool woman = false;
    int skill = -1;                  // -1: the one of its class, 0: none
    float cooldown = -1, seconds = -1;
    CsShotPtr shot;                  // what the ability does besides (custom_shots.inl), when it starts
    int start[MC_STATS] = {}, most[MC_STATS] = {}; // 0: the class's
    int bank = 0;                    // mod_characters.inl

    bool Speaks() const { return !voices.empty() || !voicesOf.empty(); }
    bool Stats() const { return std::any_of(start, start + MC_STATS, [](int n) { return n > 0; }) || std::any_of(most, most + MC_STATS, [](int n) { return n > 0; }); }
};

static const McClass* McClassOf(const std::string& res)
{
    for (auto& c : g_mcClasses)
        if (!_stricmp(c.res, res.c_str()))
            return &c;
    return nullptr;
}

// "heal", a character of the game's or a number; -1: none of them
static int McSkill(const std::string& s)
{
    for (int i = 0; i < 10; i++)
        if (!_stricmp(g_mcSkillNames[i], s.c_str()))
            return i;
    if (const McClass* c = McClassOf(s))
        return c->skill;
    int n = atoi(s.c_str());
    return n > 0 && n < MC_SKILLS && n != 35 ? n : -1;
}

static void McRead(const Jv& j, McCharacter& c, const std::string& id)
{
    auto number = [](const Jv& v, float lo, float hi) { return (std::max)(lo, (std::min)(hi, (float)v.n)); };
    c.cls = j.str("class");
    c.voicesOf = j.str("voicesOf");
    c.woman = !_stricmp(j.str("hands").c_str(), "female");
    if (const Jv* a = j.get("ability"))
    {
        std::string s = a->t == Jv::NUM ? std::to_string((int)a->n) : j.str("ability");
        c.skill = s.empty() ? -1 : McSkill(s);
        if (c.skill < 0 && !s.empty())
            Log("mod characters: '%s': there's no ability \"%s\"", id.c_str(), s.c_str());
    }
    if (const Jv* t = j.get("abilityCooldown"))
        if (t->t == Jv::NUM)
            c.cooldown = number(*t, 1, 600);
    if (const Jv* t = j.get("abilitySeconds"))
        if (t->t == Jv::NUM)
            c.seconds = number(*t, 0, 1000);
    c.shot = CsRead(j.get("abilityShot"), id, 0);
    if (c.shot && c.skill <= 0) // (it starts with one of the game's: there has to be one)
        c.skill = 2;
    if (c.shot && c.seconds >= 0)
        c.seconds = (std::max)(1.0f, c.seconds);
    const Jv* v = j.get("voices");
    if (v && v->t == Jv::OBJ)
        for (auto& k : v->o)
        {
            if (k.first == "killChance")
            {
                c.killChance = number(k.second, 0, 100);
                continue;
            }
            std::vector<std::string> files = CwStrings(&k.second);
            for (auto& f : files)
            {
                std::replace(f.begin(), f.end(), '\\', '/');
                if (!_strnicmp(f.c_str(), "sound/", 6))
                    f.erase(0, 6);
            }
            files.erase(std::remove_if(files.begin(), files.end(), [](const std::string& f) { return f.empty() || f.size() > 90; }), files.end());
            if (files.empty())
                continue;
            std::string name = k.first, names;
            if (!_stricmp(name.c_str(), "kill"))
                c.kill = files;
            else if (!_stricmp(name.c_str(), "spawn"))
                c.spawn = files;
            else if (!_stricmp(name.c_str(), "multikill"))
                c.multikill = files;
            else if (!_stricmp(name.c_str(), "killzombie"))
                c.killzombie = files;
            else
            {
                for (auto& p : g_mcPhrases)
                    if (!_stricmp(p.name, name.c_str()))
                        names = p.sentences;
                for (auto& ch : name)
                    ch = (char)toupper((unsigned char)ch);
                if (names.empty() && (!name.compare(0, 5, "MRAD_") || !name.compare(0, 6, "VOICE_")))
                    names = name; // (one of the game's sentences by its own name)
                if (names.empty())
                    Log("mod characters: '%s': there's no phrase \"%s\"", id.c_str(), k.first.c_str());
                for (size_t at = 0; at < names.size();)
                {
                    size_t end = names.find(' ', at);
                    end = end == std::string::npos ? names.size() : end;
                    c.voices[names.substr(at, end - at)] = files;
                    at = end + 1;
                }
            }
        }
    if (!c.voices.empty() && c.voices.count("VOICE_HURT_FLESH") && !c.voices.count("VOICE_HURT_HEAD"))
        c.voices["VOICE_HURT_HEAD"] = c.voices["VOICE_HURT_FLESH"];
    const Jv* s = j.get("scenario");
    if (s && s->t == Jv::OBJ)
        for (int i = 0; i < MC_STATS; i++)
            if (const Jv* n = s->get(g_mcStatNames[i])) // 25: up to there; [5, 25]: from the start and up to there
            {
                if (n->t == Jv::NUM)
                    c.most[i] = (int)number(*n, 1, MC_MOST);
                else if (n->t == Jv::ARR && n->a.size() >= 2)
                {
                    c.most[i] = (int)number(n->a[1], 1, MC_MOST);
                    c.start[i] = (int)number(n->a[0], 1, (float)c.most[i]);
                }
            }
}

// the level each one starts with and the most it gets to, over the game's
static void McStats(const McCharacter& c, int i, int& start, int& most)
{
    if (c.most[i] > 0)
        most = c.most[i];
    if (c.start[i] > 0)
        start = c.start[i];
    start = (std::min)(start, most);
}

// the game's bank of voices of one of its characters (mp.dll 0x114b9160 and client.dll 0x02a35060 have it written one by one)
static int McBankOf(int cls, bool woman)
{
    if (cls >= 112 && cls <= 165)
        return cls - 112 + 0xd;
    if (cls >= 35 && cls <= 38) // (new_characters.inl)
        return cls - 35 + 0x43;
    return cls == 76 || cls == 77 ? 5 : cls == 100 ? 7 : cls == 101 ? 8 : cls == 104 ? 10 : cls == 105 ? 9 : cls == 108 ? 11 : cls == 109 ? 12 : woman ? 1 : 0;
}

// The number of a character's voices goes in the message to everybody, one byte. The same in every PC with the same mods: from the
// id, and the next free one when two of them fall on the same
static const int MC_BANKS = 0x50, MC_BANKS_END = 0xfe; // (0xfe is "whoever hears it", for the client)
static void McBanks(std::vector<std::pair<std::string, McCharacter*>>& all)
{
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.first < b.first; });
    bool used[0x100] = {};
    for (auto& c : all)
    {
        unsigned h = 2166136261u;
        for (char ch : c.first)
            h = (h ^ (unsigned char)ch) * 16777619u;
        int room = MC_BANKS_END - MC_BANKS, at = (int)(h % (unsigned)room), tries = 0;
        while (used[MC_BANKS + at] && ++tries < room)
            at = (at + 1) % room;
        c.second->bank = tries < room ? MC_BANKS + at : 0;
        used[MC_BANKS + at] = true;
    }
}
