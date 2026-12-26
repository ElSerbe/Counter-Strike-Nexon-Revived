// ---------------------------------------------------------------- bodies that burst (Extra Settings > Blood > Bodies burst)
// Asked for with a plugin for Counter-Strike 1.6, "Gore Explosion Only", made from JTP10181's Ultimate Gore (Jazz Ranka and Yuri,
// 2026-12-26). It can't go as it is (this game's messages have another shape), so this is written for it, with the game's own pieces:
// skull, lung, bones and flesh. The room's option: 1, whoever is killed by an explosion or by a very strong hit; 2, everybody. The body
// goes, the pieces fly away from where the hit came from, and the floor and the walls where they land are stained. The monsters of the
// scenarios burst too, with fewer pieces, but not the bosses. Whoever comes in to the room sees it without having anything.
// mp.dll: 0x114d5a60 tells everybody of a player's body left on the floor (ClCorpse): not for the ones that burst.
struct GibKind
{
    const char* model;
    int player, monster; // how many of each
    int index;
};
static GibKind g_gibKinds[] = {
    { "models/fleshgibs.mdl", 5, 3, 0 }, { "models/gib_b_gib.mdl", 3, 1, 0 }, { "models/gib_b_bone.mdl", 2, 1, 0 },
    { "models/gib_legbone.mdl", 2, 1, 0 }, { "models/gib_lung.mdl", 1, 0, 0 }, { "models/gib_skull.mdl", 1, 0, 0 },
};
// A scenario's monster: once dead its next think is CMonster::Free (0x1135ae10), which hides it and takes it off the count of living
// ones, but only if it isn't hidden yet. Hiding it ourselves left it counted for ever, and at the limit (39 with nine players) the waves
// stopped sending anybody (2.1.0; No Way Out, 2026-12-26). So the game does it: its Free, now instead of a few seconds later.
static const DWORD GIB_CORPSE = 0x114d5a60, GIB_FREE = 0x1135ae10;
static const int GIB_THINK = 0x4c, GIB_NEXTTHINK = 0x114, GIB_RENDERMODE = 0x160, GIB_RENDERAMT = 0x164;
static const int GIB_EFFECTS = 0x128, GIB_NODRAW = 0x80, GIB_BLAST = 0x40 | 0x1000000;

struct GibHit // the last ones of each
{
    void* victim = nullptr;
    DWORD at = 0;
    float sum = 0;
    bool blast = false;
    V3 dir = { 0, 0, 0 };
};
struct GibBody // the ones hidden
{
    void *edict = nullptr, *priv = nullptr;
    bool person = true;
    int mode = 0;
    float amount = 0;
};
struct GibStain
{
    void* edict = nullptr;
    V3 at = { 0, 0, 0 };
    DWORD next = 0;
    int left = 0;
};
struct GibDeath
{
    void* edict = nullptr;
    V3 dir = { 0, 0, 0 };
};
static GibHit g_gibHits[DC_PLAYERS];
static std::vector<GibBody> g_gibBodies;
static std::vector<GibStain> g_gibStains;
static std::vector<GibDeath> g_gibDeaths; // monsters, for the next frame
typedef void(__fastcall* GibCorpseFn)(void* player, void* edx);
static GibCorpseFn g_gibCorpse = nullptr;

static bool GibOn() { return g_roomOpts.gibs > 0; }

static void GibPrecache(PrecacheFn model)
{
    for (auto& k : g_gibKinds)
        k.index = model(k.model);
}

static bool GibBurst(void* priv)
{
    for (auto& b : g_gibBodies)
        if (b.priv == priv)
            return true;
    return false;
}

static void __fastcall HookedGibCorpse(void* player, void* edx)
{
    if (!g_gibBodies.empty() && GibBurst(player))
        return;
    g_gibCorpse(player, edx);
}

// enough to burst: an explosion, or much more than what kills
static bool GibStrong(void* e, float sum, bool blast)
{
    if (blast || g_roomOpts.gibs >= 2)
        return true;
    float most = F<float>(Vars(e), 0x1dc);
    return sum >= (most > 300 ? (std::max)(300.0f, most * 0.15f) : 130.0f);
}

// every hit, once it's done (weapon_balance.inl)
static void GibOnDamage(void* self, void* inflictor, void* attacker, float damage, int bits, float before)
{
    unsigned char* v = Readable((unsigned char*)self + 8, 4) ? *(unsigned char**)((unsigned char*)self + 8) : nullptr;
    void* e = v && Readable(v + EV_CONTAINING_ENTITY, 4) ? *(void**)(v + EV_CONTAINING_ENTITY) : nullptr;
    if (!e || before <= 0 || damage <= 0)
        return;
    int i = CwIndex(e), flags = F<int>(v, EV_FLAGS);
    bool person = i > 0 && i < DC_PLAYERS;
    if (!person && (!(flags & FL_MONSTER) || SfBoss(e)))
        return;
    void* by = inflictor ? inflictor : attacker;
    V3 dir = { 0, 0, 0 };
    if (by && Readable(by, 0x14))
    {
        dir = F<V3>(v, 0x8) - F<V3>((unsigned char*)by, 0x8);
        float n = sqrtf(dir.x * dir.x + dir.y * dir.y);
        dir = n > 1 ? V3{ dir.x / n, dir.y / n, 0 } : V3{ 0, 0, 0 };
    }
    static GibHit other; // (the monster's: the pellets of a shot come together)
    GibHit& h = person ? g_gibHits[i] : other;
    DWORD now = GetTickCount() | 1;
    if (h.victim != e || !h.at || (int)(now - h.at) > 60)
        h = GibHit();
    h.victim = e;
    h.at = now;
    h.sum += damage;
    h.blast = h.blast || (bits & GIB_BLAST) != 0;
    h.dir = dir;
    if (!person && F<float>(v, EV_HEALTH) <= 0 && GibStrong(e, h.sum, h.blast) && g_gibDeaths.size() < 40)
        g_gibDeaths.push_back({ e, dir });
}

static void SafeGibOnDamage(void* self, void* inflictor, void* attacker, float damage, int bits, float before)
{
    __try
    {
        GibOnDamage(self, inflictor, attacker, damage, bits, before);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static void GibThrow(V3 at, V3 dir, const GibKind& k, int count)
{
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, (float*)&at, nullptr);
    g_WriteByte(108); // TE_BREAKMODEL, as Half-Life's
    g_WriteCoord(at.x);
    g_WriteCoord(at.y);
    g_WriteCoord(at.z);
    g_WriteCoord(16);
    g_WriteCoord(16);
    g_WriteCoord(32);
    g_WriteCoord(dir.x * 170);
    g_WriteCoord(dir.y * 170);
    g_WriteCoord(150);
    g_WriteByte(16); // how much each differs, tens of units a second
    g_WriteShort(k.index);
    g_WriteByte(count);
    g_WriteByte(40 + (int)SgRand(0, 20)); // tenths of a second
    g_WriteByte(4); // of flesh: its own sounds
    g_MessageEnd();
}

static void GibHide(void* e, bool person)
{
    unsigned char *v = Vars(e), *p = (unsigned char*)PrivateOf(e);
    GibBody b;
    b.edict = e;
    b.priv = p;
    b.person = person;
    if (person)
        F<int>(v, GIB_EFFECTS) |= GIB_NODRAW;
    else if (p && *(DWORD*)(p + GIB_THINK) == GIB_FREE + g_mpDelta)
    {
        F<float>(v, GIB_NEXTTHINK) = Now();
        return;
    }
    else // another kind of monster: seen through, its own end left alone
    {
        b.mode = F<int>(v, GIB_RENDERMODE);
        b.amount = F<float>(v, GIB_RENDERAMT);
        F<int>(v, GIB_RENDERMODE) = 2; // kRenderTransTexture
        F<float>(v, GIB_RENDERAMT) = 0;
    }
    g_gibBodies.push_back(b);
}

// the most pieces at once: a grenade among thirty zombies would fill what the client can draw
static float g_gibRoom = 90;
static bool GibExplode(void* e, V3 dir, bool person)
{
    int count = 0;
    for (auto& k : g_gibKinds)
        count += person ? k.player : k.monster;
    if (g_gibRoom < count || !g_gibKinds[0].index)
        return false;
    g_gibRoom -= count;
    V3 at = Origin(e) + V3{ 0, 0, 8 };
    for (auto& k : g_gibKinds)
        if (int n = person ? k.player : k.monster)
            if (k.index > 0)
                GibThrow(at, dir, k, n);
    GrSplash(at, 16);
    GrSplash(at + V3{ SgRand(-10, 10), SgRand(-10, 10), 16 }, 12);
    GrStain(e, at, { 0, 0, -1 }, 120, true);
    g_gibStains.push_back({ e, at, GetTickCount() | 1, person ? 7 : 3 });
    GibHide(e, person);
    static int told = 0;
    if (told++ < 5)
        Log("gibs: %s bursts into %d pieces", person ? "a player" : ClassName(e), count);
    return true;
}

static void GibsFrame()
{
    static int level = -1;
    static bool was[DC_PLAYERS];
    if (g_gibBodies.empty() && !GibOn())
        return;
    if (level != g_nav.level)
    {
        level = g_nav.level;
        g_gibBodies.clear();
        g_gibStains.clear();
        g_gibDeaths.clear();
        g_gibRoom = 90;
        memset(was, 0, sizeof(was));
        for (auto& h : g_gibHits)
            h = GibHit();
    }
    // whoever lives again is seen again
    for (size_t k = 0; k < g_gibBodies.size();)
    {
        GibBody& b = g_gibBodies[k];
        bool same = !*(int*)b.edict && PrivateOf(b.edict) == b.priv, back = same && Alive(b.edict);
        if (back && b.person)
            F<int>(Vars(b.edict), GIB_EFFECTS) &= ~GIB_NODRAW;
        else if (back)
        {
            F<int>(Vars(b.edict), GIB_RENDERMODE) = b.mode;
            F<float>(Vars(b.edict), GIB_RENDERAMT) = b.amount;
        }
        if (same && !back)
        {
            k++;
            continue;
        }
        g_gibBodies[k] = g_gibBodies.back();
        g_gibBodies.pop_back();
    }
    if (!GibOn() || !GrReady())
        return;
    if (!g_gibCorpse)
    {
        static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0x57, 0x8b, 0xf9 };
        static bool tried = false;
        if (!tried)
        {
            tried = true;
            g_gibCorpse = (GibCorpseFn)DetourChecked(GIB_CORPSE, code, sizeof(code), (void*)HookedGibCorpse, "bodies that burst");
        }
    }
    static double last = 0;
    double seconds = PerfNow();
    g_gibRoom = (std::min)(90.0f, g_gibRoom + (float)(std::max)(0.0, (std::min)(1.0, seconds - last)) * 30);
    last = seconds;
    DWORD now = GetTickCount() | 1;
    for (int i = 1; i < DC_PLAYERS; i++)
    {
        void* e = DcEdict(i);
        bool alive = e && Alive(e);
        if (e && was[i] && !alive)
        {
            GibHit& h = g_gibHits[i];
            bool recent = h.victim == e && h.at && (int)(now - h.at) < 250;
            if (recent ? GibStrong(e, h.sum, h.blast) : g_roomOpts.gibs >= 2)
                GibExplode(e, recent ? h.dir : V3{ 0, 0, 0 }, true);
        }
        was[i] = alive;
    }
    for (auto& d : g_gibDeaths)
        if (!*(int*)d.edict && PrivateOf(d.edict) && !Alive(d.edict) && !GibBurst(PrivateOf(d.edict)))
            GibExplode(d.edict, d.dir, false);
    g_gibDeaths.clear();
    // where the pieces land
    for (size_t k = 0; k < g_gibStains.size();)
    {
        GibStain& s = g_gibStains[k];
        if ((int)(now - s.next) >= 0)
        {
            s.next = now + 90;
            s.left--;
            GrStain(*(int*)s.edict ? nullptr : s.edict, s.at, GrAround(SgRand(-1.4f, 0.1f)), 220, false);
        }
        if (s.left > 0)
        {
            k++;
            continue;
        }
        g_gibStains[k] = g_gibStains.back();
        g_gibStains.pop_back();
    }
}

static void SafeGibsFrame()
{
    static int reports = 0;
    if (reports > 5)
        return;
    __try
    {
        GibsFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        if (reports++ < 3)
            Log("gibs: an error in the frame");
    }
}
