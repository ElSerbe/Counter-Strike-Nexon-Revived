// play_weapons: the weapons part of the play data (play_record.inl's file, only while it records: the player agreed)
// The user, 2026-12-18: "save the weapon they have, the damage it does per shot and to the enemies, and the enemies' too, to
// balance the weapons of the zombie modes and the rest well". The player on this PC, the bots and the modes' monsters; the
// other people in an online room never agreed: neither what they do nor what is done to them is written.
// Rows, in the same .jsonl (file version 3):
//   {"k":"l",...}  who carries what, on every change: slots, each [slot, class, item id] (1 primary, 2 pistol, 3 melee, 4 grenade)
//   {"k":"w",...}  a weapon's use in the last PW_FLUSH seconds: held and fire (seconds in hand, seconds with the trigger held),
//                  shots (rounds gone from the clip; 0 for the weapons without one)
//   {"k":"d",...}  the damage somebody did with a weapon in that time: inf (what hit, when it wasn't the weapon itself: a
//                  grenade, a rocket), vs (who took it: human, zombie, monster), vhp (its full health), hits, raw (as the
//                  game worked it out), bal (after the room's weapon balance), lost (the health it took), most (the hardest
//                  hit's raw), dist (the average distance), kills
//   {"k":"e","ev":"rules",...}  the room's weapon balance and zombie health, at the start and when they change
// raw / hits is a hit's damage, raw / shots a shot's, raw / fire the damage per second. weapon_report.py makes the table.
static const float PW_FLUSH = 5.0f, PW_TICK = 0.05f;
static const int PW_ZOMBIE = 0x2166, PW_ITEM_ID = 0xe4;

struct PwDmg
{
    std::string who, wpn, inf, vs;
    int team = 0, zombie = 0, hits = 0, kills = 0;
    float vhp = 0, most = 0;
    double raw = 0, bal = 0, lost = 0, dist = 0;
};
struct PwUse
{
    std::string who, wpn;
    int id = 0, team = 0, zombie = 0, shots = 0;
    float held = 0, fire = 0;
};
struct PwHand // what a player has in hand now
{
    void* item = nullptr;
    int clip = -1, id = 0;
    std::string wpn, carried;
};
static std::map<std::string, PwDmg> g_pwDmg;
static std::map<std::string, PwUse> g_pwUse;
static PwHand g_pwHand[65];
static float g_pwTick = 0, g_pwFlushAt = 0, g_pwSlotsAt = 0;
static int g_pwBalance = -1, g_pwHealth = -1;

static std::string PwName(const char* s)
{
    std::string out;
    for (; s && *s && out.size() < 40; s++)
        if (isalnum((unsigned char)*s) || *s == '_' || *s == '-')
            out += (char)tolower((unsigned char)*s);
    return out;
}

static bool PwIsZombie(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    return p && Readable(p + PW_ZOMBIE, 1) && p[PW_ZOMBIE];
}

static void PwReset()
{
    g_pwDmg.clear();
    g_pwUse.clear();
    for (auto& h : g_pwHand)
        h = PwHand();
    g_pwTick = g_pwFlushAt = g_pwSlotsAt = 0;
    g_pwBalance = g_pwHealth = -1;
}

static void PwFlush()
{
    float now = Now();
    for (auto& kv : g_pwUse)
    {
        const PwUse& u = kv.second;
        PrWrite("{\"k\":\"w\",\"t\":%.2f,\"who\":\"%s\",\"team\":%d,\"z\":%d,\"wpn\":\"%s\",\"id\":%d,\"held\":%.1f,\"fire\":%.2f,\"shots\":%d}\n",
                now, u.who.c_str(), u.team, u.zombie, u.wpn.c_str(), u.id, u.held, u.fire, u.shots);
    }
    for (auto& kv : g_pwDmg)
    {
        const PwDmg& d = kv.second;
        PrWrite("{\"k\":\"d\",\"t\":%.2f,\"who\":\"%s\",\"team\":%d,\"z\":%d,\"wpn\":\"%s\",\"inf\":\"%s\",\"vs\":\"%s\",\"vhp\":%.0f,\"hits\":%d,"
                "\"raw\":%.1f,\"bal\":%.1f,\"lost\":%.1f,\"most\":%.1f,\"dist\":%.0f,\"kills\":%d}\n",
                now, d.who.c_str(), d.team, d.zombie, d.wpn.c_str(), d.inf.c_str(), d.vs.c_str(), d.vhp, d.hits, d.raw, d.bal, d.lost,
                d.most, d.dist / d.hits, d.kills);
    }
    g_pwUse.clear();
    g_pwDmg.clear();
}

// a hit (weapon_balance.inl's TakeDamage hook, after the game took the health): raw and bal before and after the balance
static void PwOnDamage(void* victimPev, void* inflictor, void* attacker, float raw, float bal, float before)
{
    if (!victimPev || !attacker || raw <= 0 || !Readable(victimPev, EV_CONTAINING_ENTITY + 4) ||
        !Readable(attacker, EV_CONTAINING_ENTITY + 4))
        return;
    void* ved = *(void**)((unsigned char*)victimPev + EV_CONTAINING_ENTITY);
    void* aed = *(void**)((unsigned char*)attacker + EV_CONTAINING_ENTITY);
    if (!ved || !aed || ved == aed)
        return;
    int vf = F<int>(Vars(ved), EV_FLAGS), af = F<int>(Vars(aed), EV_FLAGS);
    if (!(vf & (FL_CLIENT | FL_MONSTER)) || !(af & (FL_CLIENT | FL_MONSTER)))
        return;
    if ((PrPerson(ved) && !PrIsMe(ved)) || (PrPerson(aed) && !PrIsMe(aed)))
        return; // (another person: never recorded)
    float after = (std::max)(0.0f, F<float>(Vars(ved), EV_HEALTH)), lost = (std::max)(0.0f, before - after);
    bool vclient = (vf & FL_CLIENT) != 0, aclient = (af & FL_CLIENT) != 0;
    if (lost <= 0 && vclient && aclient && TeamOf(ved) == TeamOf(aed))
        return; // a team mate, no friendly fire
    std::string wpn, inf;
    if (aclient)
        wpn = PwName(WbHeld((unsigned char*)PrivateOf(aed)).c_str());
    if (inflictor && inflictor != attacker && Readable(inflictor, 4))
        inf = PwName(String(*(int*)inflictor));
    std::string who = PrWho(aed), vs = !vclient ? "monster" : PwIsZombie(ved) ? "zombie" : "human";
    float vhp = F<float>(Vars(ved), WB_EV_MAX_HEALTH);
    char tail[64];
    snprintf(tail, sizeof(tail), "|%d|%.0f", g_IndexOfEdict ? g_IndexOfEdict(aed) * (aclient ? 1 : 0) : 0, vhp);
    std::string key = who + "|" + wpn + "|" + inf + "|" + vs + tail;
    if (g_pwDmg.size() > 400 && !g_pwDmg.count(key))
        PwFlush();
    PwDmg& d = g_pwDmg[key];
    if (!d.hits)
    {
        d.who = who, d.wpn = wpn, d.inf = inf, d.vs = vs, d.vhp = vhp;
        d.team = aclient ? TeamOf(aed) : 0;
        d.zombie = aclient && PwIsZombie(aed) ? 1 : 0;
    }
    d.hits++;
    d.raw += raw, d.bal += bal, d.lost += lost;
    d.most = (std::max)(d.most, raw);
    d.dist += Len(Origin(ved) - Origin(aed));
    if (before > 0 && after <= 0)
        d.kills++;
}

static bool PwOn() { return g_prFile != nullptr; }
static void SafePwOnDamage(void* victimPev, void* inflictor, void* attacker, float raw, float bal, float before)
{
    __try
    {
        PwOnDamage(victimPev, inflictor, attacker, raw, bal, before);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("play record: exception 0x%08lX noting a hit", GetExceptionCode());
    }
}

// from PlayRecFrame, while the file is open
static void PwFrame(float now, const std::vector<void*>& players)
{
    if (now >= g_pwTick || now < g_pwTick - 1.0f)
    {
        float dt = (std::max)(0.0f, (std::min)(0.25f, now - (g_pwTick - PW_TICK)));
        g_pwTick = now + PW_TICK;
        bool slots = now >= g_pwSlotsAt || now < g_pwSlotsAt - 5.0f;
        if (slots)
        {
            g_pwSlotsAt = now + 2.0f;
            if (g_pwBalance != (int)g_wbOn || g_pwHealth != g_roomOpts.zombieHealth)
            {
                g_pwBalance = (int)g_wbOn, g_pwHealth = g_roomOpts.zombieHealth;
                PrWrite("{\"k\":\"e\",\"t\":%.2f,\"ev\":\"rules\",\"balance\":%d,\"zhealth\":%d}\n", now, g_pwBalance, g_pwHealth);
            }
        }
        for (void* e : players)
        {
            int idx = g_IndexOfEdict ? g_IndexOfEdict(e) : 0;
            if (idx < 1 || idx > 64 || !Alive(e) || (PrPerson(e) && !PrIsMe(e)))
                continue;
            unsigned char* p = (unsigned char*)PrivateOf(e);
            if (!p || !Readable(p + PLAYER_ITEMS, PLAYER_ACTIVE_ITEM + 16 - PLAYER_ITEMS))
                continue;
            PwHand& h = g_pwHand[idx];
            unsigned char* it = ItemHandle(p + PLAYER_ACTIVE_ITEM);
            int clip = it && Readable(it + PR_WEAPON_CLIP, 4) ? *(int*)(it + PR_WEAPON_CLIP) : -1;
            if (it != h.item)
            {
                h.item = it;
                h.wpn = it ? PwName(WbHeld(p).c_str()) : "";
                h.id = it ? *(int*)(it + PW_ITEM_ID) : 0;
                h.clip = clip;
            }
            if (it && !h.wpn.empty())
            {
                bool z = PwIsZombie(e);
                PwUse& u = g_pwUse[std::to_string(idx) + (z ? "z" : "h") + h.wpn];
                if (u.wpn.empty())
                    u.who = PrWho(e), u.wpn = h.wpn, u.id = h.id, u.team = TeamOf(e), u.zombie = z;
                u.held += dt;
                if (F<int>(Vars(e), PR_EV_BUTTON) & (IN_ATTACK | IN_ATTACK2))
                    u.fire += dt;
                if (clip >= 0 && h.clip > clip && h.clip - clip <= 8)
                    u.shots += h.clip - clip;
                h.clip = clip;
            }
            if (!slots)
                continue;
            std::string have;
            for (int s = 1; s <= 4; s++)
            {
                unsigned char* w = ItemHandle(p + PLAYER_ITEMS + 16 * s);
                unsigned char* pev = w && Readable(w + 8, 4) ? *(unsigned char**)(w + 8) : nullptr;
                if (!pev || !Readable(pev, 4))
                    continue;
                have += (have.empty() ? "[" : ",[") + std::to_string(s) + ",\"" + PwName(String(*(int*)pev)) + "\"," +
                        std::to_string(*(int*)(w + PW_ITEM_ID)) + "]";
            }
            if (have != h.carried)
            {
                h.carried = have;
                PrWrite("{\"k\":\"l\",\"t\":%.2f,\"who\":\"%s\",\"team\":%d,\"z\":%d,\"slots\":[%s]}\n", now, PrWho(e).c_str(), TeamOf(e),
                        PwIsZombie(e) ? 1 : 0, have.c_str());
            }
        }
    }
    if (now >= g_pwFlushAt || now < g_pwFlushAt - 2 * PW_FLUSH)
    {
        g_pwFlushAt = now + PW_FLUSH;
        PwFlush();
    }
}
