// other_aim: how the AI players fire in the modes made with plugins ("csnz_aim", see other_goals.inl). The game's AI aims at the
// body with a bullet that arrives at once; a mode where only the head counts, or whose gun throws something slow, needs more than
// that. The game's AI (or botassist's own) goes on deciding who to fight and when to fire: only for the moment of the shot the view
// is put where the shot has to go, and it goes back right after, so that the game's AI doesn't lose where it was looking.
//   head 0.6        part of the times (each time it finds an enemy, and again every few seconds) it goes for the head
//   lead 2200 0.35  speed of what it fires, and which part of the gravity it has
//   sure 900        no farther than that, and only when the shot is on the target: for few rounds
//   hunt            out of rounds it goes at the nearest one with the knife (knife_fight.inl)
struct OmAim
{
    float head = 0, speed = 0, fall = 0, sure = 0;
    bool hunt = false, any = false;
};
struct OmBotAimState
{
    void* enemy = nullptr;
    float chooseAt = 0, errAt = 0, yaw = 0, pitch = 0, since = 0;
    bool head = false;
};
struct OmHead
{
    int bone = -1;
    float up = 0;
};
static std::map<unsigned char*, OmHead> g_omHeads; // by model
static OmAim g_omAim;
static std::string g_omAimText;
static std::map<void*, OmBotAimState> g_omBotAimStates;

static void OmForgetAim()
{
    g_omAim = OmAim();
    g_omAimText.clear();
    g_omBotAimStates.clear();
    g_omHeads.clear(); // (the models are read again with each map)
}

static void OmReadAim(const char* text)
{
    std::string t = text ? text : "";
    if (t == g_omAimText)
        return;
    OmForgetAim();
    g_omAimText = t;
    char what[16] = "";
    int used = 0;
    for (const char* p = t.c_str(); sscanf_s(p, "%15s%n", what, (unsigned)sizeof(what), &used) == 1; p += used)
    {
        std::string word = what;
        const char* rest = p + used;
        if (word == "head")
            sscanf_s(rest, "%f", &g_omAim.head);
        else if (word == "lead")
            sscanf_s(rest, "%f %f", &g_omAim.speed, &g_omAim.fall);
        else if (word == "sure")
            sscanf_s(rest, "%f", &g_omAim.sure);
        else if (word == "hunt")
            g_omAim.hunt = true;
    }
    g_omAim.any = g_omAim.head > 0 || g_omAim.speed > 0 || g_omAim.sure > 0;
    if (!t.empty())
        Log("Other modes: the AI players fire this way: \"%s\"", t.c_str());
}

static bool OmHunts() { return g_omPlaying && g_omAim.hunt; }

// who it is fighting: the game's AI's enemy, or the one botassist's own AI fires at
static void* OmFoe(void* bot, const BotState& st)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x5aa0))
        return nullptr;
    if (st.pvpControl && st.lastTarget && Alive(st.lastTarget))
        return st.lastTarget;
    if (!p[WT_ENEMY_SEEN])
        return nullptr;
    unsigned char* foe = ItemHandle(p + WT_ENEMY);
    unsigned char* v = foe ? *(unsigned char**)(foe + 8) : nullptr;
    void* e = v && Readable(v, 0x23c) ? *(void**)(v + 0x238) : nullptr;
    return e && Alive(e) ? e : nullptr;
}

// Where the server has somebody's head now: the middle of its hitbox. The eyes aren't it: a model leans its head forward and to a
// side, and a shot at the eyes of somebody who runs goes past it. The box hangs from a bone whose own X goes up along the head
static bool OmHeadOf(void* foe, V3& out)
{
    typedef unsigned char*(__cdecl * ModelPtrFn)(void* edict);
    typedef void(__cdecl * BoneFn)(void* edict, int bone, float* origin, float* angles);
    ModelPtrFn modelPtr = *(ModelPtrFn*)(MP_ENG_GET_MODEL_PTR + g_mpDelta);
    BoneFn bone = (BoneFn)((void**)(MP_ENGFUNCS + g_mpDelta))[AOT_ENG_GETBONEPOSITION];
    unsigned char* model = modelPtr && bone ? modelPtr(foe) : nullptr;
    if (!model || !Readable(model, 164) || memcmp(model, "IDST", 4))
        return false;
    auto known = g_omHeads.find(model);
    if (known == g_omHeads.end())
    {
        OmHead h;
        int count = *(int*)(model + 156), at = *(int*)(model + 160);
        if (count > 0 && count < 128 && at > 0 && Readable(model + at, count * 32))
            for (int i = 0; i < count && h.bone < 0; i++)
            {
                unsigned char* box = model + at + i * 32; // bone, group (1 is the head), least and most
                if (*(int*)(box + 4) == 1)
                    h.bone = *(int*)box, h.up = (*(float*)(box + 8) + *(float*)(box + 20)) * 0.5f;
            }
        if (h.bone >= *(int*)(model + 140))
            h.bone = -1;
        known = g_omHeads.emplace(model, h).first;
    }
    if (known->second.bone < 0)
        return false;
    float o[3] = { 0, 0, 0 };
    bone(foe, known->second.bone, o, nullptr);
    V3 origin = Origin(foe);
    out = { o[0], o[1], o[2] + known->second.up };
    return fabsf(out.x - origin.x) < 40 && fabsf(out.y - origin.y) < 40 && out.z > origin.z - 20 && out.z < origin.z + 60;
}

static struct
{
    float at = 0;
    int fired = 0, nobody = 0, away = 0, body = 0, head = 0, boned = 0;
} g_omAimSeen;

static void OmAimSay(float now)
{
    auto& s = g_omAimSeen;
    if (now < s.at)
        s = {};
    if (s.at && now - s.at < 20)
        return;
    if (s.fired && g_aiDebug)
        Log("Other modes: aiming: %d frames of fire: %d at the body, %d at the head (%d by its bone), %d without an enemy, %d looking elsewhere", s.fired, s.body, s.head, s.boned, s.nobody, s.away);
    s = {};
    s.at = now;
}

// the last thing before the command goes: true, `was` has the view to put back after it
static bool OmAimShot(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons, float* was)
{
    if (!g_omPlaying || !g_omAim.any || !Alive(bot))
        return false;
    const char* held = MaHeldClass(bot);
    std::string hand = held ? held : "";
    if (hand.empty() || (hand != SlotClass(bot, 1) && hand != SlotClass(bot, 2)))
        return false; // (a knife, a grenade)
    void* foe = OmFoe(bot, st);
    OmBotAimState& b = g_omBotAimStates[bot];
    float now = Now();
    OmAimSay(now);
    bool fired = (buttons & IN_ATTACK) != 0;
    g_omAimSeen.fired += fired;
    if (!foe)
    {
        g_omAimSeen.nobody += fired;
        if (g_omAim.sure > 0)
            buttons &= ~IN_ATTACK; // (no round is for a noise)
        b.enemy = nullptr;
        return false;
    }
    MatchBot* rb = RoomBotOf(bot, st);
    Skill skill = CurrentSkill(rb ? rb->skill : -1);
    if (b.enemy != foe || now >= b.chooseAt || now < b.since)
    {
        if (b.enemy != foe || now < b.since)
            b.since = now;
        b.enemy = foe;
        b.chooseAt = now + 1.5f + Rnd() * 2.0f;
        b.head = Rnd() < g_omAim.head;
    }
    if (now >= b.errAt || b.errAt > now + 2.0f)
    {
        b.errAt = now + 0.2f + Rnd() * 0.25f;
        float part = max(0.35f, 1.0f - (now - b.since) * 0.25f); // (it settles on who it has had in sight for a while)
        b.yaw = (Rnd() * 2.0f - 1.0f) * skill.error * part;
        b.pitch = (Rnd() * 2.0f - 1.0f) * skill.error * 0.7f * part;
    }
    V3 eye = Eye(bot), at = Origin(foe), speed = Vec((float*)(Vars(foe) + EV_VELOCITY));
    TraceResult tr;
    if (b.head)
    {
        V3 head;
        bool boned = OmHeadOf(foe, head);
        if (!boned)
            head = Eye(foe);
        if (Trace(eye, head, bot, 1, tr) || tr.flFraction > 0.97f)
            at = head, g_omAimSeen.boned += fired && boned;
        else
            b.head = false;
    }
    if (g_omAim.speed > 0)
    {
        V3 aimed = at;
        float t = 0, gravity = g_CVarGetFloat("sv_gravity") * g_omAim.fall;
        for (int i = 0; i < 3; i++)
        {
            t = Len(aimed - eye) / g_omAim.speed;
            aimed = at + V3{ speed.x * t, speed.y * t, speed.z * t * 0.5f };
        }
        aimed.z += 0.5f * gravity * t * t;
        at = aimed;
    }
    V3 to = at - eye;
    float far_ = Len(Origin(foe) - eye), yaw = YawOf(to), pitch = PitchOf(to);
    // its own view has to be about there: it isn't seen turning at once
    if (fabsf(AngleDiff(yaw, aim[1])) > 14.0f || fabsf(AngleDiff(pitch, aim[0])) > 16.0f)
    {
        g_omAimSeen.away += fired;
        if (g_omAim.sure > 0)
            buttons &= ~IN_ATTACK;
        return false;
    }
    if (g_omAim.sure > 0)
    {
        // the round goes when it would hit, and after the time it takes to be sure
        float most = HitCone(foe, far_);
        bool good = far_ < g_omAim.sure && now - b.since > skill.reaction + 0.25f && fabsf(b.yaw) < most;
        if (!good)
            buttons &= ~IN_ATTACK;
        else if (st.fireTick++ % 4 == 0)
            buttons |= IN_ATTACK;
    }
    if (!(buttons & IN_ATTACK))
        return false;
    (b.head ? g_omAimSeen.head : g_omAimSeen.body)++;
    float careful = b.head ? 0.5f : 1.0f; // (who goes for the head takes more care)
    V3 punch = Vec((float*)(Vars(bot) + EV_PUNCHANGLE));
    was[0] = aim[0], was[1] = aim[1];
    GgTurnMoves(aim[1], yaw, fwd, side);
    aim[1] = AngleDiff(yaw + b.yaw * careful - punch.y * skill.recoil, 0.0f);
    aim[0] = max(-89.0f, min(pitch + b.pitch * careful - punch.x * skill.recoil, 89.0f));
    PvpApplyView(Vars(bot), aim);
    return true;
}
