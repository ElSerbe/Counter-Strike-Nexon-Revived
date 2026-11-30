// Mixed control in bomb defusal and hostage rescue (game mode 0, the de_ and cs_ maps): the game's own AI keeps its
// strategy (where it goes, the bomb, the hostages, buying, its movement), botassist takes the aim and the trigger when an
// enemy is in view or just was, with each bot's personality-scaled aim (PsAim, as botassist's own bots) and perception:
// - spotting: an enemy in its line of sight is noticed after a while, longer far away (0.12 s close .. 1.3 s at 2500 u),
//   when the enemy stands still (x1.5), in the dark (a player's light level under 40: x1.8; bots' own light level isn't
//   known, so it doesn't count for them), shorter when the enemy fires (x0.5); its reaction trait scales it (x0.7..1.3).
//   Until then it looks where it was going (the game's AI would turn to it at once: that's what is held);
// - memory: an enemy it lost sight of is remembered where it was last seen for 2.5..6.5 s (its patience): it keeps its
//   aim there (no shots), then hands the view back;
// - the game's own firing is held all the while (and HoldFire's keeping it), botassist pressing the trigger itself only
//   with the crosshair on the enemy and the line clear of teammates.
// Not while the game's bot uses something (IN_USE: planting, defusing, a hostage) or holds a grenade, the C4 or the knife.
// Its spots are logged (botassist_ai.log with ai_debug; a summary in botassist.log every minute).

static const int PVP_IN_USE = 32;
struct PvpSeen
{
    float aware = 0;      // 0..1: 1 = spotted
    float lastSeen = -100;
    float since = -1;     // when it first came into view this time
    V3 lastPos{};
    bool spotted = false;
    float spotTime = 0;   // how long noticing it takes now (the last look)
};
// what each bot does now, for the console's ai_show / ai_look
struct PvpView
{
    int state = 0;        // 0 the game's AI, 1 an enemy in view not noticed yet, 2 aiming (reaction), 3 ready to fire, 4 remembering
    void* about = nullptr;
    float until = 0;      // remembering: till then
    float at = -100;      // when this was last set
};
static std::map<void*, PvpView> g_pvpView;
static int g_aiShow = 0, g_aiLook = 0;
static std::map<void*, std::map<void*, PvpSeen>> g_pvpSeen; // bot -> enemy -> what it knows
static int g_pvpLevel = -1;
// the minute's numbers (botassist.log)
static int g_pvpSpots = 0, g_pvpTakeovers = 0, g_pvpLightMin = 999, g_pvpLightMax = -1, g_pvpDark = 0;
static float g_pvpSpotSum = 0, g_pvpNextReport = 0;

static bool PvpMode()
{
    return GameMode() == 0 && !CoopMode();
}

// what it holds: a gun (aim and fire are ours), or something the game's AI must use itself
static bool PvpGunInHand(void* bot)
{
    const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    if (!m || !*m)
        return false;
    std::string s = m;
    for (auto& c : s)
        c = (char)tolower(c);
    for (const char* no : { "knife", "grenade", "flashbang", "smoke", "c4", "bomb", "hegren" })
        if (s.find(no) != std::string::npos)
            return false;
    return true;
}

// how long it takes to notice this enemy now (seconds)
static float PvpSpotTime(void* bot, void* enemy, float dist, const Personality& ps, bool& dark, int& light)
{
    float t = 0.12f + (dist > 2500.0f ? 1.0f : dist / 2500.0f) * 1.18f;
    V3 vel = Vec((float*)(Vars(enemy) + EV_VELOCITY));
    if (Len2D(vel) < 40.0f)
        t *= 1.5f; // standing still
    V3 punch = Vec((float*)(Vars(enemy) + EV_PUNCHANGLE));
    if (fabsf(punch.x) + fabsf(punch.y) > 0.3f)
        t *= 0.5f; // firing: the muzzle flash and the noise
    dark = false;
    light = -1;
    if (IsHuman(enemy))
    {
        light = F<int>(Vars(enemy), 0x134); // pev->light_level (the client's, sent each command)
        if (light >= 0 && light <= 255)
        {
            g_pvpLightMin = (std::min)(g_pvpLightMin, light);
            g_pvpLightMax = (std::max)(g_pvpLightMax, light);
            if (light < 40)
            {
                dark = true;
                t *= 1.8f;
            }
        }
    }
    return t * (1.3f - 0.6f * ps.reaction);
}

static void PvpReport(float now)
{
    if (now < g_pvpNextReport && now > g_pvpNextReport - 120.0f)
        return;
    if (g_pvpNextReport > 0 && (g_pvpSpots || g_pvpTakeovers))
        Log("pvp mixed control: %d enemies spotted (%.2f s on average, %d in the dark), %d takeovers of the aim; players' light "
            "levels %d..%d", g_pvpSpots, g_pvpSpots ? g_pvpSpotSum / g_pvpSpots : 0.0f, g_pvpDark, g_pvpTakeovers,
            g_pvpLightMax < 0 ? -1 : g_pvpLightMin, g_pvpLightMax);
    g_pvpSpots = g_pvpTakeovers = g_pvpDark = 0;
    g_pvpSpotSum = 0;
    g_pvpLightMin = 999;
    g_pvpLightMax = -1;
    g_pvpNextReport = now + 60.0f;
}

// each command of a bot in mode 0: true when botassist set the aim and the buttons
static bool PvpMixedCore(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                         unsigned char msec);
static void PvpDraw(void* bot, const PvpView& view, const std::map<void*, PvpSeen>& seen, void* you);
static void PvpLook(void* you);
static bool PvpMixed(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                     unsigned char msec)
{
    bool ours = PvpMixedCore(bot, st, v, aim, fwd, side, buttons, msec);
    if (g_aiShow || g_aiLook)
    {
        static std::map<void*, float> nextDraw;
        float now = Now();
        void* you = YourEdict();
        float& nd = nextDraw[bot];
        if (g_aiShow && (now >= nd || now < nd - 1.0f))
        {
            nd = now + 0.2f;
            PvpDraw(bot, g_pvpView[bot], g_pvpSeen[bot], you);
        }
        PvpLook(you);
    }
    return ours;
}

static bool PvpMixedCore(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side, unsigned short& buttons,
                         unsigned char msec)
{
    float now = Now();
    bool was = st.pvpControl; // (the last command's: st.driven is cleared before each one)
    st.pvpControl = false;
    if (g_pvpLevel != g_nav.level)
    {
        g_pvpLevel = g_nav.level;
        g_pvpSeen.clear();
    }
    PvpReport(now);
    if ((buttons & PVP_IN_USE) || !PvpGunInHand(bot))
        return false;
    float dt = msec ? msec / 1000.0f : 0.016f;
    const Personality& ps = PersonalityOf(bot);
    int team = TeamOf(bot);
    V3 eye = Eye(bot);
    auto& seen = g_pvpSeen[bot];

    // what it sees, and what it notices
    void* target = nullptr;
    float targetScore = 1e9f;
    bool unnoticed = false;
    void* noticing = nullptr; // (the one it's closest to noticing: ai_show, ai_record)
    float noticingAware = -1;
    ForEntitiesNear(eye, 4000.0f, [&](void* e) {
        if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        int t = TeamOf(e);
        if (t == team || t <= 0)
            return;
        PvpSeen& s = seen[e];
        TraceResult tr;
        V3 at = AimPoint(e);
        bool los = Trace(eye, at, bot, 0, tr) || tr.pHit == e;
        float dist = Len(at - eye);
        if (los)
        {
            if (s.since < 0 || now - s.lastSeen > 1.0f)
                s.since = now;
            bool dark;
            int light;
            float spot = PvpSpotTime(bot, e, dist, ps, dark, light);
            s.spotTime = spot;
            if (!s.spotted)
            {
                s.aware += dt / (spot > 0.05f ? spot : 0.05f);
                if (s.aware >= 1.0f)
                {
                    s.aware = 1.0f;
                    s.spotted = true;
                    g_pvpSpots++;
                    g_pvpSpotSum += now - s.since;
                    g_pvpDark += dark;
                    if (g_aiDebug)
                    {
                        char lt[32] = "";
                        if (light >= 0)
                            snprintf(lt, sizeof(lt), ", light %d", light);
                        AiLog("pvp: '%s' spots '%s' after %.2f s (%.0f u%s%s; reaction %.2f)", AiName(bot).c_str(), AiName(e).c_str(),
                              now - s.since, dist, dark ? ", in the dark" : "", lt, ps.reaction);
                    }
                }
            }
            s.lastSeen = now;
            s.lastPos = at;
            if (s.spotted)
            {
                if (dist < targetScore)
                {
                    targetScore = dist;
                    target = e;
                }
            }
            else
            {
                unnoticed = true;
                if (s.aware > noticingAware)
                {
                    noticingAware = s.aware;
                    noticing = e;
                }
            }
        }
        else
        {
            // out of sight: what it hadn't noticed fades, what it had is remembered a while (its patience)
            if (!s.spotted)
                s.aware = (std::max)(0.0f, s.aware - dt * 0.5f);
            else if (now - s.lastSeen > 2.5f + 4.0f * ps.patience)
            {
                s.spotted = false;
                s.aware = 0;
                if (g_aiDebug)
                    AiLog("pvp: '%s' forgets where '%s' was", AiName(bot).c_str(), AiName(e).c_str());
            }
        }
    });
    // remembered, out of sight: the latest one
    const PvpSeen* memory = nullptr;
    if (!target)
        for (auto& kv : seen)
            if (kv.second.spotted && now - kv.second.lastSeen > 0.05f && (!memory || kv.second.lastSeen > memory->lastSeen) &&
                Alive(kv.first))
                memory = &kv.second;
    PvpView& view = g_pvpView[bot];
    view.at = now;
    if (!target && !unnoticed && !memory)
    {
        if (was)
            st.aimInit = false; // (the game's view again; ours starts from it next time)
        view.state = 0;
        view.about = nullptr;
        return false;
    }

    // ours: the view (the game's AI keeps moving; its move is turned to our view below)
    if (!st.aimInit || !was)
    {
        st.yaw = F<float>(v, EV_VANGLE + 4);
        st.pitch = F<float>(v, EV_VANGLE);
        st.aimInit = true;
        g_pvpTakeovers++;
    }
    float stockYaw = aim[1];
    float speed = sqrtf(fwd * fwd + side * side);
    float moveYaw = speed > 1.0f ? stockYaw + atan2f(-side, fwd) * RAD : st.yaw;
    float lookYaw = st.yaw, lookPitch = 0;
    MatchBot* rb = RoomBotOf(bot, st);
    Skill skill = CurrentSkill(rb ? rb->skill : -1);
    PsAim(bot, skill);
    void* fireAt = nullptr;
    if (target)
    {
        V3 d = AimPoint(target) - eye;
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d);
        fireAt = target;
    }
    else if (memory)
    {
        V3 d = memory->lastPos - eye;
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d);
    }
    else
    {
        lookYaw = moveYaw; // (in view, not noticed yet: it looks where it's going)
        lookPitch = 0;
    }
    // the aim of botassist's own bots (Drive): an error that wanders, the snap's overshoot, the reaction time, the turn
    if (now >= st.nextErr)
    {
        st.errYaw = ((rand() % 2001) / 1000.0f - 1.0f) * skill.error;
        st.errPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.error * 0.6f;
        st.nextErr = now + 0.25f + (rand() % 30) / 100.0f;
    }
    if (fireAt != st.lastTarget)
    {
        st.lastTarget = fireAt;
        st.targetSince = now;
        float r = (rand() % 2001) / 1000.0f - 1.0f;
        st.flickYaw = (r >= 0 ? 0.5f + r * 0.5f : -0.5f + r * 0.5f) * skill.flick;
        st.flickPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.flick * 0.4f;
    }
    float fade = expf(-dt / (skill.settle > 0.05f ? skill.settle : 0.05f));
    st.flickYaw *= fade;
    st.flickPitch *= fade;
    if (fireAt)
    {
        lookYaw += st.errYaw + st.flickYaw;
        lookPitch += st.errPitch + st.flickPitch;
    }
    float step = skill.turn * dt * (fireAt ? 1.8f : 1.0f);
    st.yaw = Approach(st.yaw, lookYaw, step);
    st.pitch = Approach(st.pitch, lookPitch, step);
    V3 punch = Vec((float*)(v + EV_PUNCHANGLE));
    aim[0] = st.pitch - punch.x * skill.recoil + st.shotPitch;
    aim[1] = AngleDiff(st.yaw - punch.y * skill.recoil + st.shotYaw, 0.0f);
    aim[0] = aim[0] < -89.0f ? -89.0f : aim[0] > 89.0f ? 89.0f : aim[0];

    // the trigger: ours only (the game's AI's is held), on the enemy with the line clear
    bool reload = (buttons & IN_RELOAD) != 0;
    buttons &= ~(IN_ATTACK | IN_RELOAD);
    bool firing = false;
    if (fireAt && now - st.targetSince >= skill.reaction)
    {
        float dist = Len(AimPoint(fireAt) - eye);
        float cone = HitCone(fireAt, dist);
        if (fabsf(AngleDiff(lookYaw, st.yaw)) < cone * 2.0f && fabsf(AngleDiff(lookPitch, st.pitch)) < cone * 2.0f)
        {
            TraceResult tr;
            Trace(eye, eye + Forward(st.pitch, st.yaw) * (dist + 64.0f), bot, 0, tr);
            bool clear = tr.pHit == fireAt || (tr.flFraction >= 0.99f) ||
                         (tr.pHit && (F<int>(Vars(tr.pHit), EV_FLAGS) & FL_CLIENT) && TeamOf(tr.pHit) != team);
            if (clear)
            {
                bool hold = HoldsTrigger(bot, st, now);
                if (hold || ++st.fireTick % 3 != 0)
                {
                    buttons |= IN_ATTACK;
                    firing = true;
                }
                st.lastOnTarget = now;
            }
        }
    }
    if (firing && (!st.wasFiring || (st.fireTick % 4) == 0))
    {
        st.shotYaw = ((rand() % 2001) / 1000.0f - 1.0f) * skill.spread;
        st.shotPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.spread * 0.7f;
    }
    else if (!firing)
    {
        st.shotYaw *= 0.8f;
        st.shotPitch *= 0.8f;
    }
    st.wasFiring = firing;
    if (!firing && reload)
        buttons |= IN_RELOAD; // (the game's AI reloads when it wants, between our shots)

    // its move, the game's AI's, on the ground for our view
    if (speed > 1.0f)
    {
        float rel = (moveYaw - aim[1]) / RAD;
        fwd = cosf(rel) * speed;
        side = -sinf(rel) * speed;
    }
    // fixangle: the engine keeps pev->v_angle for bots, so ours goes there (as in Drive)
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);
    va[0] = aim[0];
    va[1] = aim[1];
    va[2] = 0;
    ang[0] = aim[0] / -3.0f;
    ang[1] = aim[1];
    ang[2] = 0;
    st.driven = true;
    st.pvpControl = true;
    if (target)
    {
        view.state = now - st.targetSince >= skill.reaction ? 3 : 2;
        view.about = target;
    }
    else if (memory)
    {
        view.state = 4;
        for (auto& kv : seen)
            if (&kv.second == memory)
                view.about = kv.first;
        view.until = memory->lastSeen + 2.5f + 4.0f * ps.patience;
    }
    else
    {
        view.state = 1;
        view.about = noticing;
    }
    return true;
}

// ---------------------------------------------------------------- the console's views of it
// ai_show 1: beams from each bot near you (5 a second): yellow toward an enemy it sees and hasn't noticed (as long as
// how far it got noticing it), orange aiming within its reaction time, red ready to fire, blue to where it remembers one
// (and a post there). ai_look 1: the bot nearest your crosshair, in the middle of your screen: who, what it does, how
// far it got noticing you, its spot and reaction times, the memory left.
static void BeamW(V3 a, V3 b, int r, int g, int bl, int life, int width)
{
    short sprite = *(short*)(MP_BEAM_SPRITE + g_mpDelta);
    if (sprite <= 0 || !g_MessageBegin)
        return;
    g_MessageBegin(0 /* MSG_BROADCAST */, 23 /* SVC_TEMPENTITY */, nullptr, nullptr);
    g_WriteByte(0); // TE_BEAMPOINTS
    g_WriteCoord(a.x);
    g_WriteCoord(a.y);
    g_WriteCoord(a.z);
    g_WriteCoord(b.x);
    g_WriteCoord(b.y);
    g_WriteCoord(b.z);
    g_WriteShort(sprite);
    g_WriteByte(0);
    g_WriteByte(10);
    g_WriteByte(life);
    g_WriteByte(width);
    g_WriteByte(0);
    g_WriteByte(r);
    g_WriteByte(g);
    g_WriteByte(bl);
    g_WriteByte(200);
    g_WriteByte(0);
    g_MessageEnd();
}

static void PvpDraw(void* bot, const PvpView& view, const std::map<void*, PvpSeen>& seen, void* you)
{
    if (!g_aiShow || !you || Len(Origin(bot) - Origin(you)) > 3000.0f)
        return;
    V3 eye = Eye(bot) + V3{ 0, 0, -4 };
    float now = Now();
    for (auto& kv : seen)
    {
        const PvpSeen& s = kv.second;
        if (!s.spotted && s.aware > 0.02f && now - s.lastSeen < 0.3f)
            BeamW(eye, eye + (s.lastPos - eye) * s.aware, 255, 220, 40, 2, 6); // noticing: yellow, growing
    }
    if ((view.state == 2 || view.state == 3) && view.about)
        BeamW(eye, AimPoint(view.about), 255, view.state == 3 ? 30 : 130, 30, 2, view.state == 3 ? 12 : 8);
    else if (view.state == 4 && view.about)
    {
        auto it = seen.find(view.about);
        if (it != seen.end())
        {
            V3 p = it->second.lastPos;
            BeamW(eye, p, 60, 120, 255, 2, 6);
            BeamW(p - V3{ 0, 0, 40 }, p + V3{ 0, 0, 40 }, 60, 120, 255, 2, 16);
        }
    }
}

static void PvpLook(void* you)
{
    static float next = 0;
    float now = Now();
    if (!g_aiLook || !you || (now < next && now > next - 2.0f))
        return;
    next = now + 0.25f;
    V3 eye = Eye(you);
    V3 fwd = Forward(F<float>(Vars(you), EV_VANGLE), F<float>(Vars(you), EV_VANGLE + 4));
    void* best = nullptr;
    float bestAng = 10.0f;
    for (auto& kv : g_pvpView)
    {
        void* b = kv.first;
        if (!Alive(b) || now - kv.second.at > 1.0f)
            continue;
        V3 d = Center(b) - eye;
        float len = Len(d);
        if (len < 1.0f)
            continue;
        float cosA = (d.x * fwd.x + d.y * fwd.y + d.z * fwd.z) / len;
        float ang = acosf(cosA > 1.0f ? 1.0f : cosA < -1.0f ? -1.0f : cosA) * RAD;
        if (ang < bestAng)
        {
            bestAng = ang;
            best = b;
        }
    }
    if (!best)
        return;
    const PvpView& v = g_pvpView[best];
    const Personality& ps = PersonalityOf(best);
    static const char* const states[] = { "moving (the game's AI)", "sees someone, hasn't noticed", "aiming (reaction)", "ready to fire",
                                          "remembering" };
    char what[96];
    if (v.state >= 1 && v.state <= 4 && v.about)
        snprintf(what, sizeof(what), "%s: %s", states[v.state], v.about == you ? "YOU" : AiName(v.about).c_str());
    else
        snprintf(what, sizeof(what), "%s", states[v.state < 0 || v.state > 4 ? 0 : v.state]);
    float aware = 0, spot = 0;
    auto sb = g_pvpSeen.find(best);
    if (sb != g_pvpSeen.end())
    {
        auto me = sb->second.find(you);
        if (me != sb->second.end())
        {
            aware = me->second.spotted ? 1.0f : me->second.aware;
            spot = me->second.spotTime;
        }
    }
    MatchBot* rb = nullptr;
    if (BotState* st = FindBotState(best))
        rb = RoomBotOf(best, *st);
    Skill sk = CurrentSkill(rb ? rb->skill : -1);
    PsAim(best, sk);
    char text[400];
    int n = snprintf(text, sizeof(text), "%s [%s]\n%s\nnoticed you: %.0f%% (needs %.2f s)  reaction %.2f s", AiName(best).c_str(),
                     PsKind(ps).c_str(), what, aware * 100.0f, spot, sk.reaction);
    if (v.state == 4 && n > 0 && n < (int)sizeof(text))
        snprintf(text + n, sizeof(text) - n, "\nmemory left %.1f s", v.until - now > 0 ? v.until - now : 0.0f);
    ShPrintAs(you, 4 /* HUD_PRINTCENTER */, text);
}

static void CmdAiShow()
{
    const char* a = g_CmdArgv(1);
    g_aiShow = a && *a ? atoi(a) : !g_aiShow;
    Con("ai_show %d: %s\n", g_aiShow, g_aiShow ? "bots' perception as beams (yellow noticing, orange aiming, red firing, blue memory)"
                                               : "off");
}

static void CmdAiLook()
{
    const char* a = g_CmdArgv(1);
    g_aiLook = a && *a ? atoi(a) : !g_aiLook;
    Con("ai_look %d: %s\n", g_aiLook, g_aiLook ? "the bot nearest your crosshair, in the middle of the screen" : "off");
}

