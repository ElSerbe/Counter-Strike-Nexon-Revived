// ---------------------------------------------------------------- Zombie Shelter: the shelter's next step, and "Build next"
// (included by zombie_shelter.inl before ShPlanBuild)
// A player's report (2026-11-29): the builder built the Workroom and the shelter's level 2, then "forgot" the rest and only
// asked for storage. The next step (the Communication Tower, then level 3, the Concrete Refinery, level 4) could wait
// forever with no word: a skill the builder didn't have (only the builder could build it), power, storage room... And the
// blueprints menu only had turrets, walls, gates, traps, the medical facility, storage and the alarm, so a player couldn't
// make the bots build anything else.
//  - ShStepToward: the step that comes first toward a building: the shelter level it needs, then the building it needs.
//  - ShPlanRow plans one building (tier-up, fixed spot or anywhere) or says why it can't (ShWhy).
//  - The builder says in the team chat what the next step waits for. When the builder lacks its skill and another bot has
//    it, that bot builds it (g_shGoalHelper); the builder learns it with its next point (g_shWantSkill).
//  - Build next (orders 9, "/buildnext"): any building of the game; the builder goes for it first, through what it needs.
//    A building that goes anywhere goes where the player aimed when picking it.
static const char* const kBuildNames[34] = {
    "Observation Post", "Reconnaissance Post", "Battle Post", "Wall Lv1", "Wall Lv2", "Wall Lv3", "Gate Lv1", "Gate Lv3",
    "Alarm", "Thorn Trap", "Mine", "Claymore", "Gun Tower", "Flame Turret", "Gatling Tower", "Workroom",
    "Concrete Refinery", "Communication Tower", "Storage", "Generator Lv1", "Generator Lv2", "Generator Lv3",
    "Emergency Medical Facility", "Campfire", "Shelter Lv1", "Shelter Lv2", "Shelter Lv3", "Ice Bomb", "Mortar Turret",
    "Shelter Lv4", "Shop Post", "Laser Turret", "Electric Turret", "Generator Lv4",
};
static const char* ShRowName(int id)
{
    return id >= 0 && id < 34 ? kBuildNames[id] : "building";
}

enum ShWhy
{
    SHW_OK,
    SHW_TIER,     // the shelter's level first
    SHW_SKILL,    // the bot lacks the row's skill
    SHW_NEEDS,    // a building it needs isn't there
    SHW_ROOM,     // the storage can't hold its cost
    SHW_POWER,    // not enough free power
    SHW_COST,     // not enough wood or iron
    SHW_REFUSED,  // the game refused it a moment ago
    SHW_UNFINISHED, // tier-up: the shelter or the building it needs isn't finished
    SHW_PLACE,    // no place for it
    SHW_DONE,     // already there
};

// a player's pick (Build next), by team
struct ShPick
{
    int row = -1;
    V3 at{};
    float yaw = -1;
    bool aimed = false;
    int countBefore = 0; // anywhere-buildings: how many of its class the team had
    int tries = 0;       // refused where the player aimed: then near it
    bool built = false;  // the game took its build (one generator of several spots is enough)
};
static ShPick g_shPick[4];
static int g_shGoalLevel = -1;

static void ShGoalsNewMap()
{
    if (g_shGoalLevel == g_nav.level)
        return;
    g_shGoalLevel = g_nav.level;
    for (int t = 0; t < 4; t++)
    {
        g_shPick[t] = ShPick{};
        g_shGoalHelper[t] = nullptr;
        g_shWantSkill[t] = -1;
    }
}

// the step toward `row` that comes first: the shelter level it needs (one at a time), then the building it needs
static int ShStepToward(int row, int tier, std::map<int, int>& byRow)
{
    for (int guard = 0; guard < 8; guard++)
    {
        const ShBuildRow* r = ShRow(row);
        if (!r)
            return -1;
        bool tierUp = r->category == 11;
        if ((tierUp && r->tier > tier + 1) || (!tierUp && r->tier > tier))
        {
            if (tier < 1 || tier > 3)
                return -1;
            row = SH_UPGRADES[tier - 1];
            continue;
        }
        if (r->needs >= 0 && byRow[r->needs] == 0)
        {
            row = r->needs;
            continue;
        }
        return row;
    }
    return row;
}

// plans exactly this building for the bot, else why not (`why` gets the words for the chat)
static ShWhy ShPlanRow(unsigned char* rules, void* bot, V3 home, float now, int row, int tier, std::map<int, int>& byRow,
                       std::map<std::string, int>& byClass, ShPlan& plan, ShPick* pick, std::string& why)
{
    const ShBuildRow* r = ShRow(row);
    int team = TeamOf(bot);
    if (!r)
    {
        why = "unknown building";
        return SHW_PLACE;
    }
    bool tierUp = r->category == 11;
    if (tierUp && r->tier <= tier)
    {
        why = "already done";
        return SHW_DONE;
    }
    if ((tierUp && r->tier > tier + 1) || (!tierUp && r->tier > tier))
    {
        why = ShFmt("the shelter must be level %d first", tierUp ? r->tier - 1 : r->tier);
        return SHW_TIER;
    }
    if (r->skill >= 0 && ShSkillLevel(bot, r->skill) <= 0)
    {
        why = ShFmt("needs %s", kSkills[r->skill].name);
        return SHW_SKILL;
    }
    if (r->needs >= 0 && byRow[r->needs] == 0)
    {
        why = ShFmt("needs the %s first", ShRowName(r->needs));
        return SHW_NEEDS;
    }
    if (r->global && (ShStorageMax(rules, team, 0) < r->wood || ShStorageMax(rules, team, 1) < r->iron))
    {
        why = ShFmt("costs %d wood %d iron, the storage holds %d/%d: more storage", r->wood, r->iron, ShStorageMax(rules, team, 0),
                    ShStorageMax(rules, team, 1));
        return SHW_ROOM;
    }
    if (!ShCanAfford(rules, bot, team, *r))
    {
        int power = ShPowerFree(rules, team);
        if (power < r->power)
        {
            why = ShFmt("needs %d more power: generators", r->power - (power > 0 ? power : 0));
            return SHW_POWER;
        }
        int w = ShStorage(rules, team, 0) + (r->global ? 0 : ShCarried(rules, bot, 0));
        int i = ShStorage(rules, team, 1) + (r->global ? 0 : ShCarried(rules, bot, 1));
        why = ShFmt("costs %d wood %d iron, we have %d and %d", r->wood, r->iron, w, i);
        return SHW_COST;
    }
    if (tierUp)
    {
        if (ShBanned(r->id, 0, now))
        {
            why = "the game refused it a moment ago";
            return SHW_REFUSED;
        }
        int check = ShUpgradeCheck(rules, bot, r->id);
        if (check == SH_UPGRADE_UNFINISHED || check == SH_UPGRADE_NEEDS || check == SH_UPGRADE_SKILL)
        {
            why = check == SH_UPGRADE_UNFINISHED ? "the shelter isn't finished: hit it with the axe"
                  : check == SH_UPGRADE_NEEDS    ? ShFmt("the %s isn't finished yet", ShRowName(r->needs))
                                                 : "a skill is missing";
            return SHW_UNFINISHED;
        }
        plan = ShPlan{ 3, r->id, -1, home };
        return SHW_OK;
    }
    if (r->spot > 0)
    {
        ShLoadSpots();
        bool any = false, refused = false;
        for (auto& s : g_shSpots)
        {
            if (s.type != r->spot)
                continue;
            any = true;
            void* standing = nullptr;
            int cur = ShSpotBuilding(rules, s.id, &standing);
            if (cur == -2)
                continue;
            const ShBuildRow* have = cur >= 0 ? ShRow(cur) : nullptr;
            if (have && r->tier <= have->tier)
                continue;
            if (ShBanned(r->id, s.id, now))
            {
                refused = true;
                continue;
            }
            plan = ShPlan{ 1, r->id, s.id, V3{ s.at.x, s.at.y, home.z } };
            plan.before = standing;
            return SHW_OK;
        }
        why = !any ? "this map has no place for it" : refused ? "the game refused it a moment ago" : "already built";
        return !any ? SHW_PLACE : refused ? SHW_REFUSED : SHW_DONE;
    }
    if (ShBanned(r->id, 0, now))
    {
        why = "the game refused it a moment ago";
        return SHW_REFUSED;
    }
    V3 at;
    if (pick && pick->row == row && pick->aimed && pick->tries == 0)
        at = pick->at;
    else if (!(pick && pick->row == row && pick->aimed ? ShFreeSpot(home, at, &pick->at) : ShFreeSpot(home, at)))
    {
        why = "no free place for it";
        return SHW_PLACE;
    }
    plan = ShPlan{ 2, r->id, -1, at };
    if (pick && pick->row == row && pick->aimed)
        plan.yaw = pick->yaw;
    plan.countBefore = r->cls ? byClass[r->cls] : 0;
    return SHW_OK;
}

// the player's pick is there: done
static bool ShPickDone(unsigned char* rules, ShPick& pick, int tier, std::map<std::string, int>& byClass)
{
    const ShBuildRow* r = ShRow(pick.row);
    if (!r || pick.built)
        return true;
    if (r->category == 11)
        return tier >= r->tier;
    if (r->spot > 0)
    {
        ShLoadSpots();
        bool has = false, room = false;
        for (auto& s : g_shSpots)
            if (s.type == r->spot)
            {
                int cur = ShSpotBuilding(rules, s.id);
                const ShBuildRow* have = cur >= 0 ? ShRow(cur) : nullptr;
                if (have && have->tier >= r->tier)
                    has = true;
                else if (cur != -2)
                    room = true;
            }
        return has && !room;
    }
    return r->cls && byClass[r->cls] > pick.countBefore;
}

// what the builder goes for first: the player's pick (through what it needs), else the shelter's next level; -1 nothing
static int ShGoalRow(unsigned char* rules, void* bot, int team, int tier, std::map<int, int>& byRow, std::map<std::string, int>& byClass,
                     ShPick*& pick)
{
    ShGoalsNewMap();
    pick = nullptr;
    if (team >= 0 && team < 4 && g_shPick[team].row >= 0)
    {
        ShPick& p = g_shPick[team];
        if (ShPickDone(rules, p, tier, byClass))
        {
            auto it = g_shBots.find(bot);
            if (it != g_shBots.end())
                ShSay(bot, it->second, SAY_PICK, 0, "The %s you asked for is built.", ShRowName(p.row));
            Log("Shelter: the player's pick, row %d (%s), is there", p.row, ShRowName(p.row));
            p = ShPick{};
        }
        else
        {
            pick = &p;
            int step = ShStepToward(p.row, tier, byRow);
            if (step >= 0)
                return step;
        }
    }
    return tier >= 1 && tier < 4 ? ShStepToward(SH_UPGRADES[tier - 1], tier, byRow) : -1;
}

// the next step can't be built now: the log, the team chat, and who can help
static void ShGoalWaits(unsigned char* rules, void* bot, int team, int row, ShWhy code, const std::string& why, bool picked)
{
    if (team < 0 || team >= 4)
        return;
    const ShBuildRow* r = ShRow(row);
    g_shGoalHelper[team] = nullptr;
    g_shWantSkill[team] = -1;
    if (code == SHW_SKILL && r && r->skill >= 0)
    {
        g_shWantSkill[team] = r->skill;
        for (auto& s : g_bots)
            if (s.edict && s.edict != bot && (F<int>(Vars(s.edict), EV_FLAGS) & FL_FAKECLIENT) && TeamOf(s.edict) == team &&
                Alive(s.edict) && ShSkillLevel(s.edict, r->skill) > 0)
            {
                g_shGoalHelper[team] = s.edict;
                break;
            }
    }
    static float nextLog = 0;
    static int lastRow = -1, lastCode = -1;
    float now = Now();
    if (row != lastRow || code != lastCode || now >= nextLog || now < nextLog - 120.0f)
    {
        nextLog = now + 60.0f;
        lastRow = row;
        lastCode = code;
        Log("Shelter: the next step%s, row %d (%s), waits: %s%s; storage %d/%d wood %d/%d iron, free power %d", picked ? " (a player's pick)" : "",
            row, ShRowName(row), why.c_str(),
            g_shGoalHelper[team] ? ShFmt(" ('%s' has the skill and builds it)", ShBotName(g_shGoalHelper[team]).c_str()) : "",
            ShStorage(rules, team, 0), ShStorageMax(rules, team, 0), ShStorage(rules, team, 1), ShStorageMax(rules, team, 1),
            ShPowerFree(rules, team));
    }
    auto it = g_shBots.find(bot);
    if (it == g_shBots.end() || code == SHW_REFUSED || g_shGoalHelper[team])
        return;
    if (code == SHW_SKILL && ShPlanOf(bot).manual && ShPoints(bot) > 0)
        ShSay(bot, it->second, SAY_WAIT, 90.0f, "I need %s for the %s: pick it for me (C, 7).", kSkills[r->skill].name, ShRowName(row));
    else
        ShSay(bot, it->second, SAY_WAIT, 120.0f, "Next: %s - %s.", ShRowName(row), why.c_str());
}

// ---- the Build next menu (orders 9)
static const int kPickCats[8][6] = {
    { 25, 26, 29, -1 },          // the shelter's levels
    { 15, 17, 16, -1 },          // Workroom, Communication Tower, Concrete Refinery
    { 19, 20, 21, 33, -1 },      // generators
    { 0, 1, 2, 30, -1 },         // posts
    { 12, 13, 14, 28, 31, 32 },  // turrets
    { 3, 4, 5, 6, 7, -1 },       // walls and gates
    { 8, 9, 10, 11, 27, -1 },    // alarm and traps
    { 18, 22, 23, -1 },          // storage, medical facility, campfire
};
static const char* const kPickCatNames[8] = { "Shelter level",       "Workroom, Communication Tower, Refinery", "Generators", "Posts",
                                              "Turrets",             "Walls and gates",                         "Alarm and traps",
                                              "Storage, medical facility, campfire" };

static void ShPrint(void* player, const char* text);
static void ShAimPoint(void* player, V3& at, float& yaw);

// a row's state for the menu, as the team's builder sees it now
static std::string ShPickState(unsigned char* rules, void* builder, int row)
{
    if (!rules || !builder)
        return "no builder";
    int team = TeamOf(builder);
    int tier = ShShelterTier(rules, ShShelterOf(builder));
    std::map<int, int> byRow;
    std::map<std::string, int> byClass;
    ShTeamBuildings(team, byRow, byClass);
    ShPlan dummy;
    std::string why;
    ShWhy code = ShPlanRow(rules, builder, Origin(builder), Now(), row, tier, byRow, byClass, dummy, nullptr, why);
    if (code == SHW_OK)
        return "ready";
    if (code == SHW_PLACE && ShRow(row) && ShRow(row)->spot == 0)
        return "ready"; // (where the player aims)
    return why;
}

static std::string ShPickMenuText(void* player, int cat, int& keys)
{
    std::string text;
    int team = TeamOf(player);
    unsigned char* rules = ShRules();
    void* builder = team >= 0 && team < 4 ? ShTeamBuilder(team) : nullptr;
    ShGoalsNewMap();
    const ShPick* pick = team >= 0 && team < 4 && g_shPick[team].row >= 0 ? &g_shPick[team] : nullptr;
    if (cat < 0)
    {
        text = ShFmt("Build next: the builder (%s) builds it first, and what it needs\nNow: %s\n\n",
                     builder ? ShBotName(builder).c_str() : "none", pick ? ShRowName(pick->row) : "the shelter's next level");
        for (int c = 0; c < 8; c++)
            text += ShFmt("%d. %s\n", c + 1, kPickCatNames[c]);
        text += pick ? "9. Cancel the pick\n0. Back" : "\n0. Back";
        keys |= 0xff | (pick ? 1 << 8 : 0);
        return text;
    }
    text = ShFmt("Build next: %s\nAnything that goes anywhere goes where you aim now\n\n", kPickCatNames[cat]);
    for (int i = 0; i < 6; i++)
    {
        int row = kPickCats[cat][i];
        if (row < 0)
            break;
        const ShBuildRow* r = ShRow(row);
        text += ShFmt("%d. %s (%d/%d/%d) - %s\n", i + 1, ShRowName(row), r->wood, r->iron, r->power, ShPickState(rules, builder, row).c_str());
        keys |= 1 << i;
    }
    text += "\n0. Back";
    return text;
}

// a row picked in the menu
static void ShPickRow(void* player, int cat, int key)
{
    int team = TeamOf(player);
    if (cat < 0 || cat >= 8 || key < 1 || key > 6 || team < 0 || team >= 4)
        return;
    int row = -1;
    for (int i = 0; i < key && kPickCats[cat][i] >= 0; i++)
        row = i == key - 1 ? kPickCats[cat][i] : -1; // (the zeros after a list's -1 are padding, not row 0)
    const ShBuildRow* r = row >= 0 ? ShRow(row) : nullptr;
    if (!r)
        return;
    ShGoalsNewMap();
    ShPick p;
    p.row = row;
    if (r->spot == 0 && r->category != 11 && Alive(player))
    {
        ShAimPoint(player, p.at, p.yaw);
        p.aimed = true;
    }
    std::map<int, int> byRow;
    std::map<std::string, int> byClass;
    ShTeamBuildings(team, byRow, byClass);
    p.countBefore = r->cls ? byClass[r->cls] : 0;
    g_shPick[team] = p;
    // the builder decides now
    if (void* builder = ShTeamBuilder(team))
    {
        auto it = g_shBots.find(builder);
        if (it != g_shBots.end() && it->second.plan.kind == 0)
            it->second.nextPlan = 0;
    }
    ShPrint(player, ShFmt("Build next: %s%s", ShRowName(row), p.aimed ? " (where you aim)" : ""));
    Log("Shelter: a player picks row %d (%s) to build next%s", row, ShRowName(row),
        p.aimed ? ShFmt(" at %.0f %.0f %.0f", p.at.x, p.at.y, p.at.z) : "");
}

static void ShPickCancel(void* player)
{
    int team = TeamOf(player);
    if (team < 0 || team >= 4)
        return;
    g_shPick[team] = ShPick{};
    ShPrint(player, "Build next: cancelled, back to the shelter's next level");
}

// the game took a build: the player's pick is done when it was that one
static void ShPickBuilt(int team, int row)
{
    if (team >= 0 && team < 4 && g_shPick[team].row == row)
        g_shPick[team].built = true;
}

// a build refused where the player aimed: next time near it
static void ShPickRefused(int team, int row)
{
    if (team >= 0 && team < 4 && g_shPick[team].row == row)
        g_shPick[team].tries++;
}
