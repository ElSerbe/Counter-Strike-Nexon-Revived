// ---------------------------------------------------------------- charges about to go off, in the co-op modes (issue #355)
// Many scenario maps open a door with a charge somebody plants (Season 7, Episode 2, chapter 1: 15 seconds, magnitude 150:
// 122 health to everybody at the door) and count down on the screen so that people get away. The AI players follow the
// person, so they were standing on the charge when it went off: "if you clear the first door everyone dies".
// What the map has under way is read from its own entities: a multi_manager that's running (what's left of its list and
// when), and the "DelayedUse" the game makes for a target with a delay; from there on through the relays and managers they
// fire to what explodes: a breakable with a magnitude, or an env_explosion that does damage.
//   - The bots inside its reach leave some seconds before (BL_LEAD, more for the big ones), by a way that doesn't take
//     them past it, and one of them says so on the radio when a person is still there.
//   - Those outside don't go in until it's over.
static const float BL_LOOK = 0.25f;  // s between looks
static const float BL_LEAST = 40.0f; // magnitude: weaker ones are left alone (what's shot at close range)
static const float BL_LEAD = 4.0f, BL_LEAD_PER = 200.0f, BL_PAD = 60.0f;
static const int BL_EV_NEXTTHINK = 0x114, BL_EV_SOLID = 0x11c, BL_EV_IMPULSE = 0x1a8, BL_EV_TARGET = 0x1f8, BL_EV_NAME = 0x1fc, BL_EV_SPAWNFLAGS = 0x1c4;
static const int BL_THINK = 0x4c, BL_DELAY = 0xb0;                                                // CBaseEntity, CBaseDelay
static const int BL_MM_COUNT = 0x150, BL_MM_INDEX = 0x154, BL_MM_START = 0x158, BL_MM_NAMES = 0x15c, BL_MM_DELAYS = 0x19c; // CMultiManager
static const int BL_EXPL_MAGNITUDE = 0xc50;                                                       // CEnvExplosion
static const int BL_GV_MAXENTITIES = 0x94;

struct BlBlast
{
    V3 at;
    float radius, when;
    std::vector<V3> safe; // places out of its reach
    V3 safeFrom{};
    float safeAt = -100;
    bool said = false;
};
static struct
{
    int level = -1;
    float next = 0;
    std::vector<BlBlast> coming;
} g_bl;

struct BlNamed
{
    unsigned char *v, *p;
    int kind; // 1 explodes, 2 a multi_manager, 3 a trigger_relay
};

static float BlLead(const BlBlast& b) { return BL_LEAD + b.radius / BL_LEAD_PER; }
static bool BlSoon(const BlBlast& b, float now) { return b.when - now < BlLead(b); }

static void BlFollow(const std::multimap<std::string, BlNamed>& named, const char* name, float at, int depth, std::vector<BlBlast>& out)
{
    if (!name || !*name || depth > 6 || out.size() > 60)
        return;
    auto range = named.equal_range(name);
    for (auto it = range.first; it != range.second; ++it)
    {
        const BlNamed& n = it->second;
        if (n.kind == 1)
        {
            bool env = !strcmp(String(F<int>(n.v, EV_CLASSNAME)), "env_explosion");
            float magnitude = (float)(env ? *(int*)(n.p + BL_EXPL_MAGNITUDE) : F<int>(n.v, BL_EV_IMPULSE));
            V3 c = env ? Vec((float*)(n.v + EV_ORIGIN)) : (Vec((float*)(n.v + EV_ABSMIN)) + Vec((float*)(n.v + EV_ABSMAX))) * 0.5f;
            out.push_back({ c, magnitude * 2.5f, at });
        }
        else if (n.kind == 2)
        {
            int count = *(int*)(n.p + BL_MM_COUNT);
            for (int i = 0; i < count && i < 16; i++)
                BlFollow(named, String(((int*)(n.p + BL_MM_NAMES))[i]), at + ((float*)(n.p + BL_MM_DELAYS))[i], depth + 1, out);
        }
        else
            BlFollow(named, String(F<int>(n.v, BL_EV_TARGET)), at + *(float*)(n.p + BL_DELAY), depth + 1, out);
    }
}

static void BlLook(float now)
{
    if (g_bl.level != g_nav.level)
        g_bl.level = g_nav.level, g_bl.coming.clear(), g_bl.next = 0;
    if (now < g_bl.next && g_bl.next - now < 1.0f)
        return;
    g_bl.next = now + BL_LOOK;
    int most = (std::min)(4096, *(int*)((DWORD)*g_pGlobals + BL_GV_MAXENTITIES));
    struct Fired { std::string name; float at; };
    std::vector<Fired> fired; // what the map is going to fire, and when
    std::multimap<std::string, BlNamed> named;
    char* first = (char*)SfEdictOf(0);
    if (!first)
        return;
    for (int i = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS) + 1; i < most; i++)
    {
        void* e = first + i * 0x374;
        if (!Readable(e, 0x84))
            break;
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (*(int*)e || !p)
            continue;
        unsigned char* v = Vars(e);
        const char* c = ClassName(e);
        int kind = 0;
        if (!strcmp(c, "DelayedUse"))
        {
            float at = F<float>(v, BL_EV_NEXTTHINK);
            if (at > now && at - now < 120.0f)
                fired.push_back({ String(F<int>(v, BL_EV_TARGET)), at });
        }
        else if (!strcmp(c, "multi_manager"))
        {
            kind = 2;
            int index = *(int*)(p + BL_MM_INDEX), count = *(int*)(p + BL_MM_COUNT);
            float start = *(float*)(p + BL_MM_START);
            if (*(DWORD*)(p + BL_THINK) && start > 0 && start <= now + 0.1f && index >= 0)
                for (int k = index; k < count && k < 16; k++)
                {
                    float at = start + ((float*)(p + BL_MM_DELAYS))[k];
                    if (at > now && at - now < 120.0f)
                        fired.push_back({ String(((int*)(p + BL_MM_NAMES))[k]), at });
                }
        }
        else if (!strcmp(c, "trigger_relay"))
            kind = 3;
        else if (!strcmp(c, "env_explosion"))
            kind = !(F<int>(v, BL_EV_SPAWNFLAGS) & 1) && *(int*)(p + BL_EXPL_MAGNITUDE) >= BL_LEAST ? 1 : 0;
        else if (!strcmp(c, "func_breakable") || !strcmp(c, "zbsbreak") || !strcmp(c, "func_pushable"))
            kind = F<int>(v, BL_EV_SOLID) && F<int>(v, BL_EV_IMPULSE) >= BL_LEAST ? 1 : 0;
        const char* name = kind ? String(F<int>(v, BL_EV_NAME)) : nullptr;
        if (name && *name)
            named.insert({ name, { v, p, kind } });
    }
    std::vector<BlBlast> coming;
    for (auto& f : fired)
        BlFollow(named, f.name.c_str(), f.at, 0, coming);
    for (auto& b : coming) // (the ones it knew keep what was worked out for them)
    {
        bool known = false;
        for (auto& o : g_bl.coming)
            if (fabsf(o.when - b.when) < 0.5f && Len(o.at - b.at) < 8.0f)
            {
                known = true;
                b.safe = o.safe, b.safeFrom = o.safeFrom, b.safeAt = o.safeAt, b.said = o.said;
                break;
            }
        static int reports = 0;
        if (!known && reports++ < 60)
            Log("blast: a charge of %.0f at (%.0f %.0f %.0f) goes off in %.1f s: the AI players keep %.0f u away", b.radius / 2.5f, b.at.x, b.at.y, b.at.z,
                b.when - now, b.radius + BL_PAD);
    }
    g_bl.coming.swap(coming);
}

static bool BlInside(V3 p, float now, float pad)
{
    for (auto& b : g_bl.coming)
        if (BlSoon(b, now) && Len(p - b.at) < b.radius + pad)
            return true;
    return false;
}

// places out of its reach, the nearest first, each with a way there that doesn't pass by it
static void BlFindSafe(BlBlast& b, V3 from, float now)
{
    b.safeFrom = from;
    b.safeAt = now;
    b.safe.clear();
    std::vector<std::pair<float, V3>> around;
    for (auto& a : g_nav.areas)
    {
        float d = Len(a.center - from);
        if (d < b.radius * 2 + 900.0f && Len(a.center - b.at) > b.radius + BL_PAD && !InHazard(a.center) && !BlInside(a.center, now, BL_PAD))
            around.push_back({ d + 2.0f * fabsf(a.center.z - from.z), a.center }); // (not up on the roof next to it)
    }
    std::sort(around.begin(), around.end(), [](const std::pair<float, V3>& x, const std::pair<float, V3>& y) { return x.first < y.first; });
    float here = Len(from - b.at);
    std::vector<V3> tried;
    for (auto& c : around)
    {
        bool close = false;
        for (V3 t : tried)
            close |= Len(t - c.second) < 90.0f;
        if (close)
            continue;
        if (tried.size() >= 16 || b.safe.size() >= 5)
            break;
        tried.push_back(c.second);
        std::vector<V3> path;
        if (!FindPath(from, c.second, path))
            continue;
        // (a bot right at the door went through the door: once it has walked a little, it has to be farther away)
        bool past = false;
        float length = 0, least = (std::max)(110.0f, here * 0.7f);
        V3 last = from;
        for (V3 w : path)
        {
            float step = Len(w - last);
            for (float s = 0; s < step && !past; s += 32.0f)
                past = length + s > 110.0f && Len(last + (w - last) * (s / step) - b.at) < least;
            length += step;
            last = w;
        }
        if (!past && length < c.first * 2.5f + 300.0f)
            b.safe.push_back(c.second);
    }
}

// true: this bot is inside the reach of a charge about to go off, and `goal` is where it goes
static bool BlastAway(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove)
{
    float now = Now();
    BlLook(now);
    BlBlast* in = nullptr;
    for (auto& b : g_bl.coming)
        if (BlSoon(b, now) && Len(pos - b.at) < b.radius + BL_PAD * 0.5f && (!in || b.when < in->when))
            in = &b;
    if (!in)
        return false;
    if (now - in->safeAt > 1.0f && (in->safe.empty() || Len(pos - in->safeFrom) > 500.0f))
        BlFindSafe(*in, pos, now);
    if (in->safe.empty())
    {
        static int reports = 0;
        if (in->safeAt == now && reports++ < 20)
            Log("blast: bot %d at (%.0f %.0f %.0f) knows no way out of its reach", st.slot, pos.x, pos.y, pos.z);
        return false; // (on with what it was doing)
    }
    goal = in->safe[(unsigned)st.slot % in->safe.size()];
    arrive = 30.0f;
    wantMove = true;
    if (!in->said)
    {
        bool person = false;
        for (int i = 1; i <= *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS); i++)
        {
            void* e = SfPlayerAt(i);
            person |= e && !*(int*)e && PrivateOf(e) && IsHuman(e) && Alive(e) && Len(Origin(e) - in->at) < in->radius;
        }
        if (person && g_RadioTramp)
        {
            in->said = true;
            g_RadioTramp(PrivateOf(bot), nullptr, "%!MRAD_BLOW", "#Get_out_of_there", 100, 1);
        }
    }
    return true;
}

// a place no bot should set out for now
static bool BlastAt(V3 goal) { return !g_bl.coming.empty() && BlInside(goal, Now(), BL_PAD); }
