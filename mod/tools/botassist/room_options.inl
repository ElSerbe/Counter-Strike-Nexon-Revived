// ---------------------------------------------------------------- the room's options (the Extra Settings page)
// The room's Extra Settings button opens CSNZ_Server's room options page (web/room); the host sets these per room
// (and saves them as the defaults of the rooms they create). /api/matchbots hands them to botassist with the room's
// AI players ("options"):
//  - orderCount: how many bots take an order (radio, chat, the scenario menu): 0 every bot of the team, else the N
//    alive ones nearest to the player giving it (the others keep what they were doing)
//  - obey: % chance that each of those bots does what it's told (100: always)
//  - farChance: % chance that each of the other bots (beyond the N nearest) does it anyway (0: never)
//  - groups: zombie modes, human bots hold several spots in groups (zombie_holdout.inl); off, they all hold one
//  - walkers: zombie modes, a few humans walk the map alone
//  - watchBack: human bots turn to the nearest zombie in sight (zombie_humans.inl ZombieAwareAim)
//  - voices: radio | normal | off; empty: botassist.ini Voices
//  - advancedPvp: the advanced AI of pull request #106, every mode: the bots' personalities (personality.inl; off, every
//    trait is in the middle and bends nothing), Zombie Shelter's raid groups and help for teammates, and in Original,
//    Deathmatch, Team Deathmatch and their bot versions (modes 0-7) botassist's mixed control (pvp_mixed.inl: hearing,
//    cover, grenades, corners, death spots, eco rounds). Much heavier on the CPU than the game's own AI, so it's off
//    unless the room turns it on
//  - noTopWeapons: the weapons people and bots can't buy: 1 Unique, Transcendence and Epic, 2 Transcendence and Epic, 3 Epic (weapon_grades.inl)
//  - playerHealth, playerArmor: Studio maps only (studio_player.inl)
//  - botChat: the AI players write in the chat, 1 now and then, 2 often (bot_chat.inl)
//  - botHops: the AI players jump as they run, 1 some, 2 many (bunny_hop.inl)
//  - parachute, autoJump, noFallDamage: how people move, in every mode (movement.inl, studio_player.inl)
//  - passMates: one's own side is walked through, in every mode with sides (pass_mates.inl)
//  - moreBlood: wounds and deaths leave more blood, in every mode (gore.inl)
//  - gibs: bodies burst into pieces: 1 by explosions and very strong hits, 2 always (gibs.inl)
//  - zombieHealth: zombie modes, the zombies' health in percent of their class's (zombie_health.inl); 0: the mode's own
//  - recoil: how much every weapon kicks, for people and bots (recoil.inl)
//  - botZombieDamage, zombieLast: zombie modes, limits to what the AI players do to zombies (bot_damage.inl)
//  - buyZones: Fight Yard, weapons can be bought at the sides' buy zones (modes/fight_yard.inl); off unless the room turns it on
//  - weaponTactics: the bots fight by the weapon they carry (weapon_tactics.inl); on unless the room turns it off
//  - teamPlay: bomb, hostage and VIP rounds, each side's bots play them together (team_play.inl); on unless the room turns it off
//  - weaponSkills: the bots use what their gun does with the right button (bot_skills.inl); on unless the room turns it off
//  - endless: the match never ends by itself, round after round until the players leave (endless_rounds.inl); off
//  - zombieWeapons: the zombie modes' Nata Knife, Hammer, Flame and Holy Water Grenades can be bought in every mode
//    (zombie_weapons.inl); on unless the room turns it off
//  - economy, economyLimit, economyRewards, economyBuys: zombie modes, weapons cost money (zombie_economy.inl); economy is the starting
//    money, 0 (off) unless the room turns it on
//  - dice, diceEvery, diceLasts, diceLuck, diceBots, diceBan, events, eventLasts, eventBan: the dice and the events of the room
//    (dice.inl says what each one is); off unless the room turns them on
//  - flashlights: Hidden, the human bots' flashlights (modes/hidden.inl): 0 off, 1 when alert (the default), 2 always on
// Without them (an older server, no room) every option keeps its old behaviour.
struct RoomOptions
{
    int orderCount = 0;
    int obey = 100, farChance = 0;
    bool groups = true;
    bool walkers = true;
    bool watchBack = true;
    std::string voices;
    bool advancedPvp = false;
    int noTopWeapons = 0;
    int zombieHealth = 0;
    int recoil = 100;          // how much the weapons kick, in percent (recoil.inl)
    int botZombieDamage = 100; // what the AI players do to zombies, in percent (bot_damage.inl)
    int zombieLast = 0;      // seconds a person who is a zombie lasts at least against them (0: no limit)
    int enemyHealth = 0, enemyDamage = 0; // and the ordinary enemies', and what all of them do to people, in percent (the same)
    int bossHealth = 0;      // the bosses' health in percent (0: their own; boss_health.inl)
    bool botCostumes = true; // the bots wear accessories (bot_costumes.inl)
    int playerHealth = 0, playerArmor = 0; // Studio maps: a human's health and armor at the spawn (0: the mode's own)
    bool noFallDamage = false;             // nobody is hurt by a fall (studio_player.inl)
    int markerSize = 0;                    // Studio editor: the Build Marker's area, 10-40 blocks a side (0: the game's own)
    int economyBuys = 0; // zombie_economy.inl: the weapons one can buy each round (0: no limit)
    int economy = 0, economyLimit = 16000, economyRewards = 100; // zombie modes: the starting money (0: buying is free), the limit, the rewards (%)
    bool buyZones = false;
    bool weaponTactics = true;
    bool teamPlay = true; // team_play.inl
    bool weaponSkills = true;
    bool endless = false;
    bool zombieWeapons = true;
    int flashlights = 1;
    int darkness = 0; // the zombie modes: 0 the map's light, 1 dusk, 2 night, 3 pitch dark (darkness.inl)
    int gdmWeapons = 1;   // Gun Deathmatch's weapon set: 1 Revived (the game's tables), 2 Classic, 3 Classic (Cash), 4 Crazy Event, 5 Premium Event, 6 Random, 7 the host's own list (gdmLevels), 8 random from one of the host's weapon filters (gdmPool)
    std::string gdmLevels, gdmPool; // "<kills>:<weapon>,<weapon>;..." and "<weapon>,<weapon>..." by the game's numbers
    int dice = 0, diceEvery = 60, diceLasts = 20, diceLuck = 0, diceBan = 0; // dice.inl
    bool diceBots = true;
    int events = 0, eventLasts = 30, eventBan = 0;
    bool parachute = false, autoJump = false; // movement.inl
    int botHops = 0; // bunny_hop.inl
    int botChat = 0; // bot_chat.inl
    bool passMates = false; // pass_mates.inl
    bool moreBlood = false; // gore.inl
    int gibs = 0; // gibs.inl
    int shelterCraft = 1; // Zombie Shelter, what the bots craft at the Worktable: 0 nothing, 1 their job's tool and one pistol, 2 everything
};
static RoomOptions g_roomOpts;

// what the zombies' health is multiplied by in this room (1: the mode's own)
static float ZombieHealthScale()
{
    return g_roomOpts.zombieHealth ? g_roomOpts.zombieHealth / 100.0f : 1.0f;
}

static int ZtdZombieHealth(int mode); // modes/zombie_touchdown.inl: that mode's own zombie health (%), 0 elsewhere

static void SetRoomOptions(const std::string& json)
{
    RoomOptions o;
    size_t at = json.find("\"options\":{");
    if (at != std::string::npos)
    {
        size_t end = json.find('}', at);
        std::string obj = json.substr(at + 10, end == std::string::npos ? std::string::npos : end - at - 9);
        o.orderCount = (std::max)(0, (std::min)(31, JsonInt(obj, "orderCount", 0)));
        o.obey = (std::max)(0, (std::min)(100, JsonInt(obj, "obey", 100)));
        o.farChance = (std::max)(0, (std::min)(100, JsonInt(obj, "farChance", 0)));
        o.groups = JsonInt(obj, "groups", 1) != 0;
        o.walkers = JsonInt(obj, "walkers", 1) != 0;
        o.watchBack = JsonInt(obj, "watchBack", 1) != 0;
        o.voices = JsonStr(obj, "voices");
        o.advancedPvp = JsonInt(obj, "advancedPvp", 0) != 0;
        o.noTopWeapons = JsonInt(obj, "noTopWeapons", 0);
        o.buyZones = JsonInt(obj, "buyZones", 0) != 0;
        o.weaponTactics = JsonInt(obj, "weaponTactics", 1) != 0;
        o.teamPlay = JsonInt(obj, "teamPlay", 1) != 0;
        o.weaponSkills = JsonInt(obj, "weaponSkills", 1) != 0;
        o.endless = JsonInt(obj, "endless", 0) != 0;
        o.zombieWeapons = JsonInt(obj, "zombieWeapons", 1) != 0;
        o.flashlights = (std::max)(0, (std::min)(2, JsonInt(obj, "flashlights", 1)));
        o.darkness = (std::max)(0, (std::min)(3, JsonInt(obj, "darkness", 0)));
        o.gdmWeapons = (std::max)(1, (std::min)(8, JsonInt(obj, "gdmWeapons", 1)));
        o.gdmLevels = JsonStr(json, "gdmLevels");
        o.gdmPool = JsonStr(json, "gdmPool");
        o.shelterCraft = (std::max)(0, (std::min)(2, JsonInt(obj, "shelterCraft", 1)));
        o.zombieHealth = JsonInt(obj, "zombieHealth", 0);
        if (o.zombieHealth)
            o.zombieHealth = (std::max)(25, (std::min)(500, o.zombieHealth));
        else
            o.zombieHealth = ZtdZombieHealth(JsonInt(json, "mode", -1));
        o.recoil = (std::max)(0, (std::min)(300, JsonInt(obj, "recoil", 100)));
        o.botZombieDamage = (std::max)(5, (std::min)(200, JsonInt(obj, "botZombieDamage", 100)));
        o.zombieLast = (std::max)(0, (std::min)(30, JsonInt(obj, "zombieLast", 0)));
        o.bossHealth = JsonInt(obj, "bossHealth", 0);
        if (o.bossHealth)
            o.bossHealth = (std::max)(10, (std::min)(300, o.bossHealth));
        o.enemyHealth = JsonInt(obj, "enemyHealth", 0);
        if (o.enemyHealth)
            o.enemyHealth = (std::max)(10, (std::min)(300, o.enemyHealth));
        o.enemyDamage = JsonInt(obj, "enemyDamage", 0);
        if (o.enemyDamage)
            o.enemyDamage = (std::max)(10, (std::min)(300, o.enemyDamage));
        o.botCostumes = JsonInt(obj, "botCostumes", 1) != 0;
        o.economy = (std::max)(0, (std::min)(16000, JsonInt(obj, "economy", 0)));
        o.economyLimit = (std::max)(4000, (std::min)(32000, JsonInt(obj, "economyLimit", 16000)));
        o.economyRewards = (std::max)(0, (std::min)(400, JsonInt(obj, "economyRewards", 100)));
        o.economyBuys = (std::max)(0, (std::min)(10, JsonInt(obj, "economyBuys", 0)));
        o.playerHealth = JsonInt(obj, "playerHealth", 0);
        if (o.playerHealth)
            o.playerHealth = (std::max)(100, (std::min)(1000, o.playerHealth));
        o.playerArmor = (std::max)(0, (std::min)(1000, JsonInt(obj, "playerArmor", 0)));
        o.noFallDamage = JsonInt(obj, "noFallDamage", 0) != 0;
        o.botChat = (std::max)(0, (std::min)(2, JsonInt(obj, "botChat", 0)));
        o.botHops = (std::max)(0, (std::min)(2, JsonInt(obj, "botHops", 0)));
        o.markerSize = JsonInt(obj, "markerSize", 0);
        if (o.markerSize)
            o.markerSize = (std::max)(10, (std::min)(40, o.markerSize));
        o.dice = (std::max)(0, (std::min)(2, JsonInt(obj, "dice", 0)));
        o.diceEvery = (std::max)(10, (std::min)(600, JsonInt(obj, "diceEvery", 60)));
        o.diceLasts = (std::max)(5, (std::min)(120, JsonInt(obj, "diceLasts", 20)));
        o.diceLuck = (std::max)(0, (std::min)(2, JsonInt(obj, "diceLuck", 0)));
        o.diceBan = (std::max)(0, JsonInt(obj, "diceBan", 0));
        o.diceBots = JsonInt(obj, "diceBots", 1) != 0;
        o.events = JsonInt(obj, "events", 0);
        o.events = o.events < 0 ? -1 : o.events ? (std::max)(20, (std::min)(1800, o.events)) : 0;
        o.eventLasts = (std::max)(0, (std::min)(300, JsonInt(obj, "eventLasts", 30)));
        o.eventBan = (std::max)(0, JsonInt(obj, "eventBan", 0));
        o.parachute = JsonInt(obj, "parachute", 0) != 0;
        o.autoJump = JsonInt(obj, "autoJump", 0) != 0;
        o.passMates = JsonInt(obj, "passMates", 0) != 0;
        o.moreBlood = JsonInt(obj, "moreBlood", 0) != 0;
        o.gibs = (std::max)(0, (std::min)(2, JsonInt(obj, "gibs", 0)));
        if (o.voices != "radio" && o.voices != "normal" && o.voices != "off")
            o.voices.clear();
    }
    g_roomOpts = o;
    char orders[32];
    snprintf(orders, sizeof(orders), o.orderCount ? "the %d nearest bots" : "every bot", o.orderCount);
    Log("room options: orders reach %s (they obey %d%%, the others %d%%), holdout groups %s, walkers %s, watch their back %s, "
        "voices %s, advanced AI %s, high-grade weapons %s, zombie health %d%% (0: the mode's own), "
        "fight by weapon %s, weapon skills %s, endless rounds %s, zombie weapons %s, Hidden flashlights %s", orders, o.obey, o.orderCount ? o.farChance : 0,
        o.groups ? "on" : "off (one spot)", o.walkers ? "on" : "off", o.watchBack ? "on" : "off",
        o.voices.empty() ? (cfg.voices + " (botassist.ini)").c_str() : o.voices.c_str(), o.advancedPvp ? "on" : "off",
        TopWeaponsText(o.noTopWeapons), o.zombieHealth, o.weaponTactics ? "on" : "off", o.weaponSkills ? "on" : "off", o.endless ? "on" : "off",
        o.zombieWeapons ? "in every mode" : "zombie modes only",
        o.flashlights == 0 ? "off" : o.flashlights == 2 ? "always on" : "when alert");
    if (o.darkness)
        Log("room options: darkness %d of 3", o.darkness);
    if (o.recoil != 100)
        Log("room options: the weapons kick %d%% of their own", o.recoil);
    if (o.botZombieDamage != 100 || o.zombieLast)
        Log("room options: the AI players do %d%% of their damage to zombies, a person who is one lasts at least %d s (0: no limit)", o.botZombieDamage, o.zombieLast);
    if (o.enemyHealth || o.enemyDamage)
        Log("room options: the enemies' health %d%%, their damage %d%% (0: their own)", o.enemyHealth, o.enemyDamage);
    if (o.bossHealth || !o.botCostumes)
        Log("room options: boss health %d%% (0: their own), bots' accessories %s", o.bossHealth, o.botCostumes ? "on" : "off");
    if (o.economy)
        Log("room options: zombie modes' economy, $%d at the start, $%d at most, rewards %d%%", o.economy, o.economyLimit, o.economyRewards);
    if (o.playerHealth || o.playerArmor)
        Log("room options, Studio maps only: players' health %d, armor %d (0: the mode's own)", o.playerHealth, o.playerArmor);
    if (o.noFallDamage)
        Log("room options: falls hurt nobody");
    if (!o.teamPlay)
        Log("room options: the AI players don't play the rounds as a team");
    if (o.botChat)
        Log("room options: the AI players write in the chat (%s)", o.botChat >= 2 ? "often" : "now and then");
    if (o.botHops)
        Log("room options: the AI players jump as they run (%s)", o.botHops >= 2 ? "many" : "some");
}

// the bots' voices for this match: the room's, else botassist.ini's
static const std::string& Voices()
{
    return g_roomOpts.voices.empty() ? cfg.voices : g_roomOpts.voices;
}

// the bots an order of `by` reaches (orderCount): its team's alive bots nearest to it; every bot when it's 0
static std::vector<void*> OrderReach(void* by, int team, const std::vector<void*>& bots)
{
    if (!g_roomOpts.orderCount || (int)bots.size() <= g_roomOpts.orderCount)
        return bots;
    V3 me = Origin(by);
    std::vector<std::pair<float, void*>> byDist;
    for (void* e : bots)
        if (Alive(e))
            byDist.push_back({ Len(Origin(e) - me), e });
    std::sort(byDist.begin(), byDist.end(), [](const std::pair<float, void*>& a, const std::pair<float, void*>& b) { return a.first < b.first; });
    std::vector<void*> out;
    for (size_t i = 0; i < byDist.size() && (int)i < g_roomOpts.orderCount; i++)
        out.push_back(byDist[i].second);
    return out;
}

// whether one bot does what it's told: the room's chances (obey for the bots the order reaches, farChance for the others)
// hears: 0..1, the communication of one of the host's own (ai_friends.inl): it misses fewer
static bool OrderObeyed(bool reached, float hears = 0)
{
    int chance = reached ? g_roomOpts.obey : (g_roomOpts.orderCount ? g_roomOpts.farChance : 0);
    chance += (int)((100 - chance) * hears * 0.6f);
    return chance >= 100 || (chance > 0 && rand() % 100 < chance);
}
