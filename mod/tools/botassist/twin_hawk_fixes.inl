// Twin Hawk (rocketpistol, CRocketPistol; #435): the shockwave as it reloads. mp.dll still holds its numbers in the weapon's properties
// (ReloadKnockback...: radius 7.1 m, 220 degrees in front, pushed 2000 away and 200 up, damage 0 / 940 in the zombie modes / 1200 in the
// co-op ones) and the client still draws it (message MPToCL2, type 65: place, angles, speed on the ground), but nothing used them: the
// part of the reload that did was taken out of mp.dll. An empty magazine reloads by itself, so the wave comes with the last shot too.
static const int TH_RADIUS = 0x8f8, TH_SIDE = 0x930, TH_UP = 0x968, TH_DAMAGE = 0x9a0, TH_DEGREE = 0xa48; // (one property each 56 bytes)
static const int TH_IN_RELOAD = 0x174, TH_WAVE = 65;
static const float TH_AFTER = 0.5f; // seconds from the reload's start: when the guns hit the ground in its animation
struct ThReload
{
    void* weapon = nullptr;
    float at = 0; // when the wave goes, 0: it has gone
};
static std::map<void*, ThReload> g_thReloading; // player -> its weapon while it reloads

static void ThWave(void* owner, void* w)
{
    const V3 eye = Eye(owner), at = Origin(owner);
    const float yaw = F<V3>(Vars(owner), EV_VANGLE).y, radius = AcProp(w, TH_RADIUS, 7.1f) * SF_METER;
    const float half = AcProp(w, TH_DEGREE, 220.0f) * 0.5f, damage = AcMode(w, TH_DAMAGE, 0, 940, 1200);
    const float side = AcProp(w, TH_SIDE, 2000), up = AcProp(w, TH_UP, 200);
    int hit = 0;
    std::vector<void*> who;
    ForEntitiesNear(at, radius + 64.0f, [&](void* e) {
        if (!SfDamageTarget(e, owner) || !RvInRadius(e, at, radius) || !FvSight(eye, e, owner))
            return;
        const V3 to = Center(e) - at;
        if (Len2D(to) < 24.0f || fabsf(AngleDiff(YawOf(to), yaw)) <= half)
            who.push_back(e);
    });
    for (void* e : who)
    {
        if (damage > 0)
        {
            DhBlood(e, owner, damage);
            FvDeal(e, owner, damage, false, w);
        }
        if (Alive(e) && SfEnemy(e, owner))
            SfKnock(e, at, side, up);
        hit++;
    }
    const int message = *(int*)(0x121d298c + g_mpDelta);
    if (message > 0 && message < 256 && g_MessageBegin && g_MessageEnd && g_WriteByte && g_WriteCoord)
    {
        g_MessageBegin(2, message, nullptr, nullptr);
        g_WriteByte(TH_WAVE);
        for (float x : { at.x, at.y, at.z, 0.0f, yaw, 0.0f, 0.0f, 0.0f })
            g_WriteCoord(x);
        g_MessageEnd();
    }
    static int reports = 0;
    if (reports++ < 6)
        Log("Twin Hawk: shockwave as it reloads, %.0f units, %d in it", radius, hit);
}

static void ThFrame()
{
    for (int i = 1; i <= 32; i++)
    {
        void* e = SfPlayerAt(i);
        void* w = nullptr;
        if (!e || !Alive(e) || strcmp(SfActiveClass(e, &w), "weapon_rocketpistol") || !w || !F<int>((unsigned char*)w, TH_IN_RELOAD))
        {
            if (e && !g_thReloading.empty())
                g_thReloading.erase(e);
            continue;
        }
        ThReload& r = g_thReloading[e];
        if (r.weapon != w)
            r.weapon = w, r.at = Now() + TH_AFTER;
        if (r.at <= 0 || Now() < r.at)
            continue;
        r.at = 0;
        ThWave(e, w);
    }
}
