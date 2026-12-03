// botassist: Attack on Titan's titans (included at the end of modes/attack_on_titan.inl; on at_attack only).
//
// Today's scenario monsters (CMonster, monster_entity: MOVETYPE_STEP, SOLID_SLIDEBOX) think through
// CMonster::IdleThink (0x1135c940, thiscall, every 1/30 s), which runs a "brain" chosen by the monster's class
// (CMonster +0x1294; the zt table's EventClass: the titans are 101, a plain zombie's, and the Armored Titan 172, a
// boss with the skill table maps/zbs_sk_at_attack). With a zombie's brain the titans turned at once to face whoever
// they chased (nobody could get behind them), played their walk at full speed while moving at 205 units/s (their
// walk covers about 480 units/s: they ran on the spot), and looked up zombie animations they don't have
// (zbs_attack1_run...), so no attack was seen. The client and server code of 2014 isn't in today's files, so the titans
// are played again here from what is: the tables (maps/zbs_zt_at_attack: damage, speed, health; zbs_sk_at_attack:
// the Armored Titan's skills, with their delays, damage, angles, reach and pushes) and the models (the frame where each
// attack's sound plays is where it lands; walk speeds measured from the feet: littlegiant ~480 u/s, giant ~275).
// botassist detours CMonster::IdleThink: a living titan on at_attack thinks here instead (the game keeps its health,
// damage, death and the round's clear points); anything else goes to the game's.
//   - Normal titans: chase the nearest living human at 205 u/s, turning TT_LITTLE_TURN degrees a second (in place
//     when the target is off to the side), the walk played at the speed it really goes (its feet: ~480 u/s at 1). Within reach and in front: one of
//     attack1-3 (3.3/3.1/2.4 s; the hit at frames 18/25/29), the zt table's damage (90, 120, 150 by titan: 8500,
//     12000, 16000 health) to every human in the arc, pushed away.
//   - The Armored Titan: 10 s standing on arrival (the skill table's "appearance"), then its skills: attack1/attack2/
//     attack_combo in reach (10 m) and in front, the ground smash (all around, 13 m, the target at least 5 m away),
//     the jump attack to reach a target far away (it leaps at it), the roar (14 m all around, every 100 s, which also
//     hurts the other titans, as the wiki says). Meters are 39.37 units. Turning TT_ARMOR_TURN degrees a second.
// Moving: the way the game moves its own monsters (CZombiImprov's position update, 0x113cf800, called from the brain's
// upkeep every think): pev velocity x/y set each think towards the goal (the zt table's speed, pev maxspeed), the engine's
// MOVETYPE_STEP physics does the rest (steps, slopes, walls, gravity, its friction). The engine's WalkMove (enginefuncs
// slot 29) refused every step (fourth test: "WalkMove 0, moved 0.0": it wants FL_ONGROUND, which a MOVETYPE_STEP monster
// with velocity loses); the titans barely moved.
// Animations and sounds: the titans' sounds are events of their models (5005: the client plays them at a frame, e.g. the
// walk's footstep at frame 3). Switching between walking and standing every think restarted the walk at frame 0 again and
// again: the footstep sounded over and over (fourth test). A walk or a stand now lasts at least TT_DWELL, and the walk's
// speed changes only by steps, from the frame it is at.
// The frame: the game advances a monster's pev frame and animtime every think (StudioFrameAdvance). botassist only set
// them when a sequence started (fifth test), and that broke two things:
//   - hw.dll's client events (0x02456f60) fire every event from the sequence's start on each drawn frame while the
//     entity's animtime is still the one its sequence started with (latched sequencetime) and the sequence doesn't
//     loop: an attack's sound started over and over, "a fraction of it constantly";
//   - the server places a monster's hitboxes and bones from pev frame (GetBonePosition 0x0245b780 and the traces' studio
//     hulls): the titans' hitboxes stayed in their first pose while the client showed them walking and striking.
// TitanAdvance does what StudioFrameAdvance does, every think: frame += elapsed * fps * framerate * 256 / (frames - 1),
// looped (idle, walk) or held at 255; animtime = now.
// Untested in game: the turning speeds and the pushes are guesses; the rest is from the tables and the models.
static const DWORD MP_MONSTER_IDLETHINK = 0x1135c940;
static const int TT_EV_SEQUENCE = 0x138, TT_EV_FRAME = 0x140, TT_EV_ANIMTIME = 0x144, TT_EV_FRAMERATE = 0x148,
                 TT_EV_NEXTTHINK = 0x114, TT_EV_MAXHEALTH = 0x1dc, TT_MONSTER_SEQ = 0x1324;
static const float TT_DWELL = 0.6f, TT_FRICTION_MAKEUP = 1.07f; // (the engine's friction between thinks takes ~6%)
static const float TT_METER = 39.37f, TT_SPEED = 205.0f, TT_LITTLE_TURN = 75.0f, TT_ARMOR_TURN = 50.0f;
static const float TT_LITTLE_WALK = 480.0f, TT_ARMOR_WALK = 275.0f; // the walks' own speeds at framerate 1
static const float TT_LITTLE_REACH = 210.0f, TT_LITTLE_ARC = 60.0f;  // centre to victim; half angle
// sequence numbers of models/monster/littlegiant.mdl and models/monster/giant.mdl
enum { TL_IDLE = 1, TL_ATTACK1 = 2, TL_ATTACK2 = 3, TL_ATTACK3 = 4, TL_WALK = 6 };
enum { TA_IDLE = 1, TA_ATTACK1 = 2, TA_ATTACK2 = 3, TA_COMBO = 4, TA_JUMP = 5, TA_GROUND = 6, TA_ROAR = 7, TA_WALK = 9 };
// their frames (30 fps); dummy, idle and walk loop
static const int kLittleFrames[7] = { 101, 101, 101, 93, 72, 89, 29 };
static const int kArmorFrames[10] = { 2, 256, 148, 126, 174, 139, 144, 203, 106, 59 };

static void TitanAdvance(unsigned char* pev, bool little, float now)
{
    int seq = F<int>(pev, TT_EV_SEQUENCE);
    int frames = little ? (seq >= 0 && seq < 7 ? kLittleFrames[seq] : 0) : (seq >= 0 && seq < 10 ? kArmorFrames[seq] : 0);
    bool loops = seq <= TL_IDLE || seq == (little ? TL_WALK : TA_WALK);
    float at = F<float>(pev, TT_EV_ANIMTIME);
    if (at > 0 && now > at && frames > 1)
    {
        float f = F<float>(pev, TT_EV_FRAME) + (now - at) * 30.0f * F<float>(pev, TT_EV_FRAMERATE) * 256.0f / (frames - 1);
        if (f < 0.0f || f >= 256.0f)
        {
            if (loops)
                f -= floorf(f / 256.0f) * 256.0f;
            else
                f = f < 0.0f ? 0.0f : 255.0f;
        }
        F<float>(pev, TT_EV_FRAME) = f;
    }
    F<float>(pev, TT_EV_ANIMTIME) = now;
}

struct TitanMove
{
    int seq;
    float duration;
    float hits[2];
    int hitCount;
};
// the normal titans' attacks: frames 18, 25, 29 of 30 fps (the sound events of the model)
static const TitanMove kLittleAttacks[3] = { { TL_ATTACK1, 3.33f, { 0.6f }, 1 },
                                             { TL_ATTACK2, 3.07f, { 0.83f }, 1 },
                                             { TL_ATTACK3, 2.37f, { 0.97f }, 1 } };

// maps/zbs_sk_at_attack (skill set 1000): the Armored Titan's skills. Delays of 0 in the table are the model's sound
// frames here (the combo's 34 and 65, the smash's 23, the roar's 29).
struct TitanSkill
{
    const char* name;
    int seq, ratio;
    float cooltime, aniTime, hits[2];
    int hitCount;
    float damage, degree, heightM, distM, startMinM, kickSide, kickUp;
    bool hitsTitans;
};
enum { TS_ATTACK1, TS_ATTACK2, TS_COMBO, TS_JUMP, TS_GROUND, TS_ROAR, TS_COUNT };
static const TitanSkill kArmorSkills[TS_COUNT] = {
    { "attack1", TA_ATTACK1, 10, 5, 4.933f, { 1.6f }, 1, 260, 90, 16, 10, 0, 500, 10, false },
    { "attack2", TA_ATTACK2, 10, 5, 4.2f, { 0.8f }, 1, 240, 80, 17, 10, 0, 500, 700, false },
    { "attack3", TA_COMBO, 20, 10, 5.8f, { 1.13f, 2.17f }, 2, 300, 100, 18, 10, 0, 700, 100, false },
    { "jumpattack", TA_JUMP, 255, 50, 4.633f, { 1.6f }, 1, 320, 180, 40, 11, 0, 500, 500, false },
    { "groundattack", TA_GROUND, 50, 50, 4.8f, { 0.77f }, 1, 380, 0, 25, 13, 5, 600, 150, false },
    { "roar", TA_ROAR, 255, 100, 6.767f, { 0.97f }, 1, 500, 0, 50, 14, 0, 1000, 300, true },
};
static const float TT_ARMOR_INTRO = 10.0f;

struct TitanState
{
    float last = 0, nextTarget = 0, nextAttack = 0, busyUntil = 0, introUntil = -1;
    void* target = nullptr;
    int seq = -1, skill = -1, little = -1;
    float hits[2] = {};
    int hitCount = 0;
    float hitDamage = 0, hitReach = 0, hitArc = 0, hitHeight = 0, kickSide = 0, kickUp = 0;
    bool hitTitans = false;
    float cool[TS_COUNT] = {};
    float leapAt = 0, leapSpeed = 0; // the jump attack's take-off
    int loco = 0;                    // 0 standing, 1 walking (turning on the spot is walking too)
    float locoSince = 0;
    V3 lastPos = { 0, 0, 0 };
    float speed = 0; // measured on the ground, smoothed
    float walkSince = 0, walkFrom = 0; // walking straight on: since when, how far it went (for the log)
    V3 walkStart = { 0, 0, 0 };
};
static std::unordered_map<void*, TitanState> g_titans;
static std::string g_titansMap;

typedef void(__fastcall* MonsterThinkFn)(void* self, void* edx);
static MonsterThinkFn g_monsterIdleThink;

// The client draws a monster's frame from pev frame (0-256 over the sequence's frames), animtime and framerate:
// a new speed of the same looping sequence goes on from the frame it's at.
static void TitanSequence(unsigned char* monster, unsigned char* pev, TitanState& t, int seq, float rate, float now,
                          bool restart = false, int frames = 0)
{
    if (t.seq == seq && !restart)
    {
        // (frame and animtime are this think's already: TitanAdvance)
        if (fabsf(F<float>(pev, TT_EV_FRAMERATE) - rate) > 0.08f)
            F<float>(pev, TT_EV_FRAMERATE) = rate;
        return;
    }
    t.seq = seq;
    F<int>(pev, TT_EV_SEQUENCE) = seq;
    F<float>(pev, TT_EV_FRAME) = 0;
    F<float>(pev, TT_EV_ANIMTIME) = now;
    F<float>(pev, TT_EV_FRAMERATE) = rate;
    *(short*)(monster + TT_MONSTER_SEQ) = (short)seq; // (the game's own idea of the sequence, for after)
}

static bool TitanHuman(void* e)
{
    if (!e || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
        return false;
    unsigned char* p = (unsigned char*)PrivateOf(e);
    return p && Readable(p, 0x2170) && !p[0x2166];
}

// the titan's hit: everyone in reach, height and arc gets the damage the game's way and is pushed away
static int TitanStrike(void* titanEdict, TitanState& t)
{
    unsigned char* tv = Vars(titanEdict);
    V3 at = Origin(titanEdict);
    float yaw = ((float*)(tv + EV_ANGLES))[1];
    float feet = ((float*)(tv + EV_ABSMIN))[2], top = ((float*)(tv + EV_ABSMAX))[2];
    int struck = 0;
    std::vector<void*> victims;
    ForEntitiesNear(at, t.hitReach + 100.0f, [&](void* e) {
        if (e == titanEdict || !Alive(e))
            return;
        bool human = TitanHuman(e);
        if (!human && !(t.hitTitans && AotTitanKind(Vars(e))))
            return;
        V3 to = Origin(e) - at;
        if (Len2D(to) > t.hitReach)
            return;
        float z = Origin(e).z;
        if (z < feet - 60.0f || z > (std::max)(top, feet + t.hitHeight) + 60.0f)
            return;
        if (t.hitArc > 0 && fabsf(AngleDiff(YawOf(to), yaw)) > t.hitArc)
            return;
        victims.push_back(e);
    });
    for (void* e : victims)
    {
        DWORD code = CwTakeDamage(PrivateOf(e), tv, t.hitDamage);
        if (code)
            continue;
        struck++;
        if (TitanHuman(e))
        {
            V3 away = Origin(e) - at;
            float d = Len2D(away);
            V3 dir = d > 1 ? V3{ away.x / d, away.y / d, 0 } : V3{ cosf(yaw / RAD), sinf(yaw / RAD), 0 };
            float* vel = (float*)(Vars(e) + EV_VELOCITY);
            vel[0] = dir.x * t.kickSide;
            vel[1] = dir.y * t.kickSide;
            vel[2] = (std::max)(vel[2], t.kickUp);
        }
    }
    return struck;
}

static void* TitanPickTarget(V3 at)
{
    void* best = nullptr;
    float bestD = 1e9f;
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i <= maxClients && i < 65; i++)
    {
        void* e = entOf ? entOf(i) : nullptr;
        if (!TitanHuman(e))
            continue;
        float d = Len(Origin(e) - at);
        if (d < bestD)
        {
            bestD = d;
            best = e;
        }
    }
    return best;
}

static void TitanStartMove(unsigned char* monster, unsigned char* pev, TitanState& t, float now, int seq, float duration,
                           const float* hits, int hitCount)
{
    TitanSequence(monster, pev, t, seq, 1.0f, now, true); // (from its start even when the same attack comes twice)
    t.busyUntil = now + duration;
    t.hitCount = 0;
    for (int k = 0; k < hitCount && k < 2; k++)
        t.hits[t.hitCount++] = now + hits[k];
}

// one think of a living titan; false: leave it to the game
static bool TitanThink(void* self)
{
    unsigned char* monster = (unsigned char*)self;
    unsigned char* pev = Readable(monster + 8, 4) ? *(unsigned char**)(monster + 8) : nullptr;
    int kind = AotTitanKind(pev);
    if (!kind || !AotActive() || F<float>(pev, EV_HEALTH) <= 0 || F<float>(pev, EV_DEADFLAG) != 0)
        return false;
    void* edict = *(void**)(pev + EV_CONTAINING_ENTITY);
    if (!edict)
        return false;
    const char* map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (g_titansMap != (map ? map : ""))
    {
        g_titansMap = map ? map : "";
        g_titans.clear();
    }
    float now = Now();
    F<float>(pev, TT_EV_NEXTTHINK) = now + 1.0f / 30.0f;
    TitanState& t = g_titans[self];
    bool little = kind == 1;
    TitanAdvance(pev, little, now);
    float dt = t.last > 0 && now > t.last ? (std::min)(now - t.last, 0.1f) : 0.0f;
    t.last = now;
    if (t.little < 0)
    {
        t.little = little;
        if (!little)
            t.introUntil = now + TT_ARMOR_INTRO;
        Log("Attack on Titan: %s takes the field (health %.0f): botassist plays it", little ? "a titan" : "the Armored Titan",
            F<float>(pev, EV_HEALTH));
    }
    float* angles = (float*)(pev + EV_ANGLES);
    V3 at = Origin(edict);
    // cuts that land now
    while (t.hitCount > 0 && now >= t.hits[0])
    {
        t.hits[0] = t.hits[1];
        t.hitCount--;
        int struck = TitanStrike(edict, t);
        static int reports = 0;
        if (reports++ < 40)
            Log("Attack on Titan: %s's %s lands: %d struck (%.0f damage)", little ? "a titan" : "the Armored Titan",
                little ? "attack" : (t.skill >= 0 ? kArmorSkills[t.skill].name : "?"), struck, t.hitDamage);
    }
    float* vel = (float*)(pev + EV_VELOCITY);
    bool ground = (F<int>(pev, EV_FLAGS) & 0x200 /* FL_ONGROUND */) != 0;
    if (dt > 0 && ground)
    {
        float moved = Len2D(at - t.lastPos) / dt;
        t.speed += (moved - t.speed) * (std::min)(1.0f, dt * 4.0f);
    }
    t.lastPos = at;
    if (now < t.busyUntil)
    {
        if (t.leapAt > 0 && now >= t.leapAt)
        {
            // the jump attack's take-off: a leap at its target, landing on the hit (1.2 s later; the engine's gravity)
            t.leapAt = 0;
            if (t.target)
            {
                float yaw = YawOf(Origin(t.target) - at);
                angles[1] = yaw;
                vel[0] = cosf(yaw / RAD) * t.leapSpeed;
                vel[1] = sinf(yaw / RAD) * t.leapSpeed;
                vel[2] = 0.5f * 800.0f * 1.2f;
                F<int>(pev, EV_FLAGS) &= ~0x200;
            }
        }
        else if (ground && t.leapAt <= 0)
            vel[0] = vel[1] = 0; // standing while it strikes
        return true;
    }
    t.skill = -1;
    if (now < t.introUntil)
    {
        if (ground)
            vel[0] = vel[1] = 0;
        TitanSequence(monster, pev, t, little ? TL_IDLE : TA_IDLE, 1.0f, now);
        return true;
    }
    if (now >= t.nextTarget || (t.target && !TitanHuman(t.target)))
    {
        t.nextTarget = now + 0.5f;
        t.target = TitanPickTarget(at);
    }
    if (!t.target)
    {
        if (ground)
            vel[0] = vel[1] = 0;
        TitanSequence(monster, pev, t, little ? TL_IDLE : TA_IDLE, 1.0f, now);
        return true;
    }
    V3 to = Origin(t.target) - at;
    float dist = Len2D(to);
    float want = YawOf(to), diff = AngleDiff(want, angles[1]);
    float turn = (little ? TT_LITTLE_TURN : TT_ARMOR_TURN) * dt;
    if (now >= t.nextAttack)
    {
        if (little)
        {
            if (dist <= TT_LITTLE_REACH && fabsf(diff) <= TT_LITTLE_ARC)
            {
                const TitanMove& m = kLittleAttacks[rand() % 3];
                float maxHp = F<float>(pev, TT_EV_MAXHEALTH);
                t.hitDamage = maxHp >= 15000 ? 150.0f : maxHp >= 11000 ? 120.0f : 90.0f; // zt rows 502, 501, 500
                t.hitReach = TT_LITTLE_REACH + 20.0f;
                t.hitArc = TT_LITTLE_ARC + 15.0f;
                t.hitHeight = 300.0f;
                t.kickSide = 450.0f;
                t.kickUp = 250.0f;
                t.hitTitans = false;
                TitanStartMove(monster, pev, t, now, m.seq, m.duration, m.hits, m.hitCount);
                t.nextAttack = t.busyUntil + 1.0f;
                return true;
            }
        }
        else
        {
            // the Armored Titan's skills: the ready ones whose conditions hold, the table's ratio 255 first, else by weight
            int pick = -1, total = 0;
            int ready[TS_COUNT], n = 0;
            bool anyNear = false;
            ForEntitiesNear(at, kArmorSkills[TS_ROAR].distM * TT_METER, [&](void* e) {
                if (TitanHuman(e))
                    anyNear = true;
            });
            for (int s = 0; s < TS_COUNT; s++)
            {
                const TitanSkill& k = kArmorSkills[s];
                if (now < t.cool[s])
                    continue;
                float reach = k.distM * TT_METER;
                bool ok;
                if (s == TS_JUMP)
                    ok = dist > 15.0f * TT_METER;
                else if (s == TS_ROAR)
                    ok = anyNear;
                else if (k.degree <= 0)
                    ok = dist <= reach && dist >= k.startMinM * TT_METER;
                else
                    ok = dist <= reach && fabsf(diff) <= k.degree * 0.5f;
                if (!ok)
                    continue;
                if (k.ratio >= 255 && pick < 0)
                    pick = s;
                ready[n++] = s;
                total += k.ratio;
            }
            if (pick < 0 && n > 0)
            {
                int r = rand() % (std::max)(1, total);
                for (int i = 0; i < n; i++)
                {
                    r -= kArmorSkills[ready[i]].ratio;
                    if (r < 0)
                    {
                        pick = ready[i];
                        break;
                    }
                }
            }
            if (pick >= 0)
            {
                const TitanSkill& k = kArmorSkills[pick];
                t.skill = pick;
                t.cool[pick] = now + k.cooltime;
                t.hitDamage = k.damage;
                t.hitReach = k.distM * TT_METER;
                t.hitArc = k.degree > 0 && k.degree < 180 ? k.degree * 0.5f : 0.0f; // (the landing: all around it)
                t.hitHeight = k.heightM * TT_METER;
                t.kickSide = k.kickSide;
                t.kickUp = k.kickUp;
                t.hitTitans = k.hitsTitans;
                if (k.degree > 0)
                    angles[1] = want; // (it squares up to its target as it starts)
                TitanStartMove(monster, pev, t, now, k.seq, k.aniTime, k.hits, k.hitCount);
                t.nextAttack = t.busyUntil + 0.5f;
                if (pick == TS_JUMP)
                {
                    // airborne from 0.4 s to the landing (1.6 s): it covers the distance to its target, short of it
                    t.leapAt = now + 0.4f;
                    t.leapSpeed = (std::min)(1600.0f, (std::max)(0.0f, dist - 4.0f * TT_METER) / 1.2f);
                }
                static int reports = 0;
                if (reports++ < 40)
                    Log("Attack on Titan: the Armored Titan uses %s (target %.0f units away)", k.name, dist);
                return true;
            }
        }
    }
    // turn towards the target, walk when facing it. Walking or standing lasts at least TT_DWELL (see above).
    if (fabsf(diff) <= turn)
        angles[1] = want;
    else
        angles[1] = AngleDiff(angles[1] + (diff > 0 ? turn : -turn), 0.0f);
    float reach = little ? TT_LITTLE_REACH * 0.8f : kArmorSkills[TS_ATTACK1].distM * TT_METER * 0.7f;
    float natural = little ? TT_LITTLE_WALK : TT_ARMOR_WALK;
    bool distant = dist > reach, facing = fabsf(diff) < 35.0f, turning = fabsf(diff) >= 2.0f;
    int wantLoco = distant || turning ? 1 : 0;
    if (wantLoco != t.loco && now - t.locoSince >= TT_DWELL)
    {
        t.loco = wantLoco;
        t.locoSince = now;
    }
    if (t.loco && distant && facing)
    {
        // on: the velocity the engine moves it with until the next think
        float yaw = angles[1] / RAD;
        vel[0] = cosf(yaw) * TT_SPEED * TT_FRICTION_MAKEUP;
        vel[1] = sinf(yaw) * TT_SPEED * TT_FRICTION_MAKEUP;
    }
    else if (ground)
        vel[0] = vel[1] = 0;
    if (t.loco)
    {
        // the walk at the speed it really goes (a wall slows it), by steps; slowly when it only turns
        float rate = distant && facing ? t.speed / natural : 0.0f;
        rate = (std::max)(0.3f, (std::min)(1.2f, rate));
        rate = floorf(rate * 10.0f + 0.5f) / 10.0f;
        TitanSequence(monster, pev, t, little ? TL_WALK : TA_WALK, rate, now, false, little ? 29 : 59);
        if (!(distant && facing))
            t.walkSince = 0;
        else if (t.walkSince <= 0)
        {
            t.walkSince = now;
            t.walkStart = at;
        }
        else if (now - t.walkSince >= 3.0f)
        {
            static int reports = 0;
            if (reports++ < 6)
                Log("Attack on Titan: %s walked %.0f units in %.1f s (%.0f units/s; the walk played at %.1f)",
                    little ? "a titan" : "the Armored Titan", Len2D(at - t.walkStart), now - t.walkSince,
                    Len2D(at - t.walkStart) / (now - t.walkSince), rate);
            t.walkSince = 0;
        }
    }
    else
        TitanSequence(monster, pev, t, little ? TL_IDLE : TA_IDLE, 1.0f, now);
    return true;
}

static bool SafeTitanThink(void* self)
{
    __try
    {
        return TitanThink(self);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("Attack on Titan: exception 0x%08lX in a titan's think (the game's think instead)", GetExceptionCode());
        return false;
    }
}

static void SafeMonsterIdleThink(void* self, void* edx)
{
    __try
    {
        g_monsterIdleThink(self, edx);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        DWORD code = GetExceptionCode();
        __try
        {
            unsigned char* m = (unsigned char*)self;
            if (m && Readable(m + 0x1294, 4))
            {
                unsigned char* imp = *(unsigned char**)(m + 0x1294);
                if (imp && Readable(imp + 0x1d2c, 4))
                    *(void**)(imp + 0x1d2c) = nullptr;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
        static int faults = 0;
        if (faults++ < 10)
            Log("monster IdleThink: exception 0x%08lX (cleared target)", code);
    }
}

static void __fastcall HookedMonsterIdleThink(void* self, void* edx)
{
    if (SafeTitanThink(self))
        return;
    GuardMonsterTarget(self);
    SafeMonsterIdleThink(self, edx);
}

static void AotHookTitans()
{
    if (g_monsterIdleThink)
        return;
    const unsigned char pre[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x40 }; // push ebp; mov ebp, esp; sub esp, 0x40
    g_monsterIdleThink = (MonsterThinkFn)DetourChecked(MP_MONSTER_IDLETHINK, pre, sizeof(pre), (void*)HookedMonsterIdleThink,
                                                       "Attack on Titan titans");
    Log("Attack on Titan: the titans %s", g_monsterIdleThink ? "are played by botassist on at_attack" : "keep the game's brain");
}
