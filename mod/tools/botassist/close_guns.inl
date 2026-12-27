// ---------------------------------------------------------------- the main weapons that only hit close by (#373)
// Ripper, Salamander, Leviathan... (Item.csv's Equipment: equipment_guns.inl). A bot with one goes for its target (in the co-op modes,
// as far as its order lets it), doesn't back off from it, and doesn't fire at what it can't reach. The reaches: measured in the
// game, how far each one still hurt a zombie (from the shooter's eyes to the zombie's middle).
static const struct { const char* name; float reach; } EQ_REACH[] = {
    { "chainsaw", 72 },          // Ripper, Laser Ripper: hurt at 60, not at 80
    { "rockbreaker", 130 },
    { "pesticidesprayer", 165 }, // Venom Sprayer
    { "gungnir", 310 },          // (its rays; the throw, with the right button, goes as far as one likes)
    { "flamethrower", 350 },     // Salamander
    { "watercannon", 350 },      // Leviathan
    { "airburster", 350 },
    { "poisongun", 350 },        // Poison Launcher
    { "cannon", 300 },           // the dragon cannons: at 240 half of what they do at 60, almost nothing past 350
    { "y21s3cannonexm", 300 },   // (their four mechanical versions, the same)
};

// 0: it reaches as far as any gun. The model: models/p_<res>.mdl
static float EqReachOf(const char* m)
{
    if (!m || strlen(m) < 14)
        return 0;
    for (auto& r : EQ_REACH)
        if (!_strnicmp(m + 9, r.name, strlen(r.name)))
            return r.reach;
    return 0;
}
static float EqReach(void* bot) { return EqReachOf(String(F<int>(Vars(bot), EV_WEAPONMODEL))); }

// from its eyes to the near side of something
static float EqDistance(void* bot, void* target)
{
    V3 lo = Vec((float*)(Vars(target) + 0xec)), hi = Vec((float*)(Vars(target) + 0xf8));
    float half = ((hi.x - lo.x) + (hi.y - lo.y)) * 0.25f;
    return Len(AimPoint(target) - Eye(bot)) - (std::max)(0.0f, half - 16.0f); // (a man's half width: the measured zombies')
}

// Going for the target. False: it's in reach already, or the bot has to stay where it is
static bool EqCharge(void* bot, BotState& st, void* leader, float reach, V3& goal, float& arrive)
{
    if (reach <= 0 || !st.target || !IsLivingMonster(st.target) || HsFlying(st.target) || st.order == ORDER_HOLD ||
        EqDistance(bot, st.target) < reach * 0.8f)
        return false;
    V3 at = Origin(st.target);
    if ((st.order == ORDER_FOLLOW || st.order == ORDER_ESCORT) && leader && Len2D(at - Origin(leader)) > cfg.leash + reach)
        return false; // (too far from who it follows: that one comes first)
    goal = at;
    arrive = reach * 0.6f;
    return true;
}
