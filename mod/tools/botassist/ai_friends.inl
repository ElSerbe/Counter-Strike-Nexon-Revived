// ---------------------------------------------------------------- the host's own AI players ("My AI players") in a match
// Kept for good by the server (savedbots.cpp: name, looks, weapons for each side, way of playing, abilities 0..99 that grow with
// what they do), asked for on Discord by Kannibal after Loner-Strike's bot friends (ideas only, written from scratch). Here, what
// the abilities and the wishes do:
//  - reflexes, aim, recoil: the time to the first shot, the aim's error and how much of the kick it holds. How good it is overall
//    picks one of the eight levels of the difficulty (the server); these bend it to what this one is better or worse at;
//  - thinking: whether, in this life, it plays by its gun (weapon_tactics.inl) and uses the right button (bot_skills.inl), and how
//    far its way of playing goes: a reckless one that thinks isn't so reckless;
//  - communication: works with the others, and hears an order from further away or in a room where they don't always obey;
//  - toughness: comes in with some armour, and up to 20 more health, where everybody starts with 100;
//  - the way of playing (style): the personality's archetype, instead of the one its name draws (personality.inl);
//  - changes: another gun of its own list (or, with none, of the same kind) now and then, when it goes badly, or in every life.
// In any room, with the advanced AI or not. What they did (kills, deaths) goes to the server, POST /api/matchstats.
enum { AF_REFLEXES, AF_AIM, AF_RECOIL, AF_THINKING, AF_COMMUNICATION, AF_TOUGHNESS, AF_STATS };
enum { AF_SAME = 0, AF_NOW_AND_THEN = 1, AF_WHEN_BAD = 2, AF_EVERY_LIFE = 3 };
static const char* const AF_NAMES[AF_STATS] = { "reflexes", "aim", "recoil", "thinking", "communication", "toughness" };
static const int AF_EV_FRAGS = 0x17c;
static const float AF_REPORT = 10.0f; // seconds
static void MePostAsync(const wchar_t* path, const std::string& body); // match_events.inl
static std::string MeJsonString(const char* s);
static void FakeCommand(void* bot, const char* cmd, const char* a1);

// from the server's list (FetchMatchBots)
static void AfRead(MatchBot& m, const std::string& obj)
{
    static const char* const names[] = { "T", "CT" };
    m.loadedSide = m.team;
    m.sides = obj.find("\"primaryT\":") != std::string::npos;
    for (int s = 0; s < 2; s++)
    {
        std::string n = names[s];
        m.side[s] = { JsonInt(obj, ("primary" + n).c_str(), 0), JsonInt(obj, ("secondary" + n).c_str(), 0),
                      JsonInt(obj, ("melee" + n).c_str(), 0), JsonInt(obj, ("character" + n).c_str(), 0),
                      JsonInt(obj, ("equipment" + n).c_str(), 0) };
        m.more[s] = JsonInts(obj, ("more" + n).c_str());
    }
    m.own = JsonInt(obj, "own", 0) != 0;
    if (!m.own)
        return;
    m.style = JsonInt(obj, "style", 0);
    m.changes = JsonInt(obj, "changes", 0);
    m.zombie = JsonInt(obj, "zombie", 0);
    m.overall = JsonInt(obj, "overall", 50);
    for (int i = 0; i < AF_STATS; i++)
        m.stat[i] = JsonInt(obj, AF_NAMES[i], 50);
    Log("  '%s' is one of the host's own: overall %d (reflexes %d, aim %d, recoil %d, thinking %d, communication %d, toughness %d), way %d, "
        "changes its gun %d; as a T %d, as a CT %d", m.name.c_str(), m.overall, m.stat[0], m.stat[1], m.stat[2], m.stat[3], m.stat[4],
        m.stat[5], m.style, m.changes, m.side[0].primary, m.side[1].primary);
}

// the host's own one this bot plays, or nothing
static MatchBot* AfOf(void* bot)
{
    if (!bot)
        return nullptr;
    for (MatchBot& m : g_matchBots)
        if (m.own && m.edict == bot)
            return &m;
    return nullptr;
}

// One with a favourite zombie (Discord, 2026-12-31) asks for it by name when it turns, as people do in the class menu. false: it has none, or
// the game didn't take it here (a class this base or mode doesn't allow): a random one then. p: its player, with the pick not made yet
static bool AfPickZombie(void* bot, unsigned char* p)
{
    static const char* const CLASSES[] = { "defaultzb", "lightzb", "heavyzb", "pczb", "doctorzb", "deimoszb", "deimos2zb", "undertakerzb",
                                           "witchzb", "chinazb", "boomerzb", "residentzb", "revivalzb", "teleportzb" }; // (by class number)
    MatchBot* m = AfOf(bot);
    const int cls = m ? m->zombie - 1 : -1;
    if (cls < 0 || cls >= (int)(sizeof(CLASSES) / sizeof(CLASSES[0])))
        return false;
    FakeCommand(bot, "selzmb", CLASSES[cls]);
    const bool taken = (signed char)p[0x218e] == cls;
    if (!taken)
        p[0x2e39] = 0;
    static int reports = 0;
    if (reports++ < 40)
        Log("'%s' wants to be a %s: %s", m->name.c_str(), CLASSES[cls], taken ? "it is" : "not here");
    return taken;
}

// the bot is on the other side now (the teams swapped, or the game put it there): what it carries and wears on that one
static void AfTakeSide(MatchBot& m, int team)
{
    if (!m.sides || (team != 1 && team != 2) || team == m.loadedSide)
        return;
    m.loadedSide = team;
    const MatchBot::Side& s = m.side[team - 1];
    // ("None" for a filter with nothing else stays: the server sends 0 for it)
    m.primary = s.primary || m.primary >= 0 ? s.primary : m.primary;
    m.secondary = s.secondary || m.secondary >= 0 ? s.secondary : m.secondary;
    m.melee = s.melee || m.melee >= 0 ? s.melee : m.melee;
    m.character = s.character;
    m.equipment = s.equipment;
    static int reports = 0;
    if (reports++ < 60)
        Log("'%s' is a %s now: its things of that side (%d, %d, %d, character %d)", m.name.c_str(), team == 1 ? "T" : "CT", m.primary,
            m.secondary, m.melee, m.character);
}

// whether it plays by its gun and its right button in this life
static bool AfThinks(void* bot)
{
    MatchBot* m = AfOf(bot);
    return !m || m->thinks;
}

// how much more it obeys: 0..1 (nothing for the others)
static float AfHears(void* bot)
{
    MatchBot* m = AfOf(bot);
    return m ? m->stat[AF_COMMUNICATION] / 99.0f : 0.0f;
}

static int AfOtherGun(const MatchBot& m, int now)
{
    std::vector<int> list;
    int s = m.loadedSide == 1 ? 0 : 1, first = m.side[s].primary;
    auto ok = [&](int id) { return id > 0 && id != now && cfg.weaponModel.count(id) && RoomAllowsWeapon(id); };
    if (!m.more[s].empty())
    {
        for (int id : m.more[s])
            if (ok(id))
                list.push_back(id);
        if (ok(first))
            list.push_back(first);
        return list.empty() ? 0 : list[rand() % list.size()]; // (its own: also those that weren't loaded yet)
    }
    auto kind = [](int id) {
        auto w = cfg.weaponModel.find(id);
        auto c = w == cfg.weaponModel.end() ? cfg.weaponCategory.end() : cfg.weaponCategory.find(w->second);
        return c == cfg.weaponCategory.end() ? 0 : c->second;
    };
    int like = kind(first > 0 ? first : now);
    for (int id : AnyPrimary())
        if (ok(id) && kind(id) == like)
            list.push_back(id);
    return list.empty() ? 0 : SeenPick(list);
}

// a new life of a bot (UpdateBuying), before its guns are drawn
static void AfNewLife(void* bot, MatchBot* m)
{
    if (!m || !m->own)
        return;
    float frags = F<float>(Vars(bot), AF_EV_FRAGS);
    bool bad = m->lives > 0 && frags <= m->fragsAtSpawn;
    m->badLives = bad ? m->badLives + 1 : 0;
    m->fragsAtSpawn = frags;
    m->lives++;
    m->thinks = rand() % 100 < 30 + m->stat[AF_THINKING] * 4 / 5;
    // (a random gun is another one in each life already)
    bool change = m->lives > 1 && m->primary > 0 && (m->changes == AF_EVERY_LIFE || (m->changes == AF_NOW_AND_THEN && rand() % 5 == 0) ||
                                                     (m->changes == AF_WHEN_BAD && m->badLives >= 2));
    if (change)
        if (int id = AfOtherGun(*m, m->primary))
        {
            static int reports = 0;
            if (reports++ < 60)
                Log("'%s' changes its gun: %d instead of %d%s", m->name.c_str(), id, m->primary, m->badLives >= 2 ? " (it was going badly)" : "");
            m->primary = id;
            m->badLives = 0;
        }
    m->toughAt = Now() + 0.3f; // (after what the mode gives at the spawn)
}

// the abilities as traits, on top of what its way of playing draws
static void AfTraits(const MatchBot& m, Personality& p)
{
    // the eight levels are 12.5 apart: the rest of the way to the next one, and how this ability is next to its others
    float rest = m.overall / 12.5f - (int)(m.overall / 12.5f) - 0.5f;
    auto next = [&](int stat) { return PsClamp(0.5f + rest * 0.25f + (m.stat[stat] - m.overall) / 60.0f); };
    p.aim = next(AF_AIM);
    p.reaction = next(AF_REFLEXES);
    p.recoil = next(AF_RECOIL);
    p.teamwork = PsClamp(p.teamwork * 0.5f + m.stat[AF_COMMUNICATION] / 99.0f * 0.5f);
    float wits = m.stat[AF_THINKING] / 99.0f * 0.4f; // (towards the middle, never all the way)
    p.aggression += (0.5f - p.aggression) * wits;
    p.caution += (0.5f - p.caution) * wits;
    p.patience += (0.6f - p.patience) * wits;
}

static void AfTough(void* bot, MatchBot& m)
{
    unsigned char* v = Vars(bot);
    float hp = F<float>(v, EV_HEALTH);
    // only where everybody starts with 100: in a mode with its own health the abilities stay out of it
    if (g_omPlaying || HoZombie(bot) || hp < 99.5f || hp > 100.5f)
        return;
    int tough = m.stat[AF_TOUGHNESS];
    *(float*)(v + EV_HEALTH) = 100.0f + (float)(std::max)(0, (tough - 50) * 20 / 49);
    if (F<float>(v, EV_ARMORVALUE) < tough)
        *(float*)(v + EV_ARMORVALUE) = (float)tough;
}

// each frame of the match
static void AfFrame()
{
    static DWORD asked;
    static int level = -1;
    static float played, seen, sent;
    if (GetTickCount() - asked < 250)
        return;
    asked = GetTickCount();
    if (level != g_matchLevel)
        level = g_matchLevel, played = sent = 0, seen = Now();
    float now = Now();
    played += now > seen && now - seen < 5.0f ? now - seen : 0;
    seen = now;
    std::string list;
    for (MatchBot& m : g_matchBots)
    {
        if (!m.own || !m.edict || !Vars(m.edict) || !(F<int>(Vars(m.edict), EV_FLAGS) & 0x2000)) // FL_FAKECLIENT
            continue;
        bool alive = Alive(m.edict);
        if (m.wasAlive && !alive)
            m.deaths++;
        m.wasAlive = alive;
        float frags = F<float>(Vars(m.edict), AF_EV_FRAGS);
        if (frags > m.lastFrags && frags - m.lastFrags < 50)
            m.kills += (int)(frags - m.lastFrags + 0.5f);
        m.lastFrags = frags;
        if (alive && m.toughAt > 0 && now >= m.toughAt)
        {
            m.toughAt = 0;
            AfTough(m.edict, m);
        }
        list += (list.empty() ? "" : ",") + std::string("{\"name\":") + MeJsonString(m.name.c_str()) + ",\"kills\":" + std::to_string(m.kills) +
                ",\"deaths\":" + std::to_string(m.deaths) + "}";
    }
    if (list.empty() || played - sent < AF_REPORT)
        return;
    sent = played;
    MePostAsync(L"/api/matchstats", "{\"seconds\":" + std::to_string((int)played) + ",\"bots\":[" + list + "]}");
}
