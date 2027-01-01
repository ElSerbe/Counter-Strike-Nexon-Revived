// Zombie Shelter: "break this", an order for the barricade or the wall a player aims at (the orders' key, C, or "/c4"). To a barricade go
// the two nearest bots, with what they have; to a wall that only a C4 breaks, the nearest one with Wrecking Team and its C4 ready
// (zombie_shelter_combat.inl). When it's down, or two minutes later, each goes on with its job.
static const float SH_SENT_SECONDS = 120.0f, SH_SENT_REACH = 1500.0f;

static void* ShAimedBarricade(void* player)
{
    if (!player || !Alive(player))
        return nullptr;
    unsigned char* v = Vars(player);
    float pitch = F<float>(v, EV_VANGLE) / RAD, yaw = F<float>(v, EV_VANGLE + 4) / RAD;
    V3 eye = Eye(player);
    TraceResult tr;
    Trace(eye, eye + V3{ cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), -sinf(pitch) } * SH_SENT_REACH, player, 1, tr);
    return tr.flFraction < 1.0f && tr.pHit && (ShBreakable(tr.pHit) || ShC4Wall(tr.pHit)) ? tr.pHit : nullptr;
}

// who would go: to a wall, the nearest with a C4 (nobody without one); to a barricade, the two nearest
static std::vector<void*> ShWhoBreaks(void* player, void* barricade, bool& c4)
{
    std::vector<std::pair<float, void*>> with, others;
    for (void* bot : ShTeamBots(player))
        if (Alive(bot))
            (ShC4Wall(barricade) && ShC4Ready(bot) ? with : others).push_back({ Len(Center(barricade) - Origin(bot)), bot });
    c4 = !with.empty();
    if (!c4 && ShC4Wall(barricade))
        return {};
    auto& from = c4 ? with : others;
    std::sort(from.begin(), from.end());
    std::vector<void*> who;
    for (size_t i = 0; i < from.size() && i < (c4 ? 1u : 2u); i++)
        who.push_back(from[i].second);
    return who;
}

static void ShSendToBreak(void* player, void* barricade)
{
    bool c4 = false;
    std::vector<void*> who = barricade && (ShBreakable(barricade) || ShC4Wall(barricade)) ? ShWhoBreaks(player, barricade, c4) : std::vector<void*>();
    if (who.empty())
    {
        ShPrint(player, !barricade            ? "Aim at a barricade or a wall first"
                        : ShC4Wall(barricade) ? "Only a C4 breaks it, and no bot has one ready (Wrecking Team)"
                                              : "There's no bot of yours alive to break it");
        return;
    }
    std::string names;
    for (void* bot : who)
    {
        ShBot& b = g_shBots[bot];
        b.sentBreak = barricade;
        b.sentUntil = Now() + SH_SENT_SECONDS;
        b.useless.erase(barricade);
        b.next = 0; // decide now
        b.task = SH_NONE;
        if (BotState* st = ShStateOf(bot))
            st->holdKept = st->ordered = false, st->path.clear();
        names += (names.empty() ? "" : " and ") + ShBotName(bot);
    }
    char msg[160];
    snprintf(msg, sizeof(msg), c4 ? "%s goes to plant a C4 there" : "%s: going to break it", names.c_str());
    ShPrint(player, msg);
    Log("Shelter: a player sends %s to break a %s%s", names.c_str(), ClassName(barricade), c4 ? " with a C4" : "");
    if (Voices() != "off")
        FakeCommand(who[0], "roger");
}

// the order in ShDecide's turn: what it was sent to break, until it's down
static bool ShSentToBreak(void* bot, ShBot& b, float now, void*& object)
{
    if (!b.sentBreak)
        return false;
    if (now > b.sentUntil || (!ShBreakable(b.sentBreak) && !(ShC4Wall(b.sentBreak) && ShC4Ready(bot))))
    {
        b.sentBreak = nullptr;
        return false;
    }
    auto u = b.useless.find(b.sentBreak);
    if (u != b.useless.end() && now < u->second)
        return false; // (a C4 of its own is about to go off there)
    object = b.sentBreak;
    return true;
}
