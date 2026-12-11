// botassist: zombie bots use their class's skills in the PvP zombie modes (issue #175: they never did). Included by
// botassist.cpp at this point (one translation unit: it uses the shared helpers defined before it). Shared by every
// PvP zombie mode with class skills; not Zombie Darkness (its own skill: modes/zombie4_darkness.inl), nor the modes
// whose bots are driven by their own file (Zombie Giant, Manhunt, Hide and Seek, the co-op and shelter modes).
//
// A person presses G (first skill) or the second skill's key: the client sends "useitem zb_skill0" / "zb_skill1", which
// the rules' command handler (0x1145b360 -> 0x11456a80) turns into the class's skill, with its cooldown, if the player
// is a zombie (+0x2166). The class is player +0x218e; which skill each class has (mp 0x1093da60, see
// gen_zombie_skills.py): 0 Regular: Crazy - 1 Light: Cloaking [JumpBuff] - 2 Heavy: Trap [ArmorUp] - 3 Psycho: Smoke
// [Heal] - 4 Voodoo: Heal [Heal] - 5 Deimos: Shock [Heal] - 6 Ganymede: Rush [ArmorUp] - 7 Undertaker: Pile [ArmorUp] -
// 8 Banshee: Bat [JumpBuff] - 9 Jiangshi: Stiffen [Heal] - 10 Boomer: SelfDestruct [ArmorUp] - 11 Sting Finger:
// Penetration [JumpBuff] - 12 Revival [ShieldBuf] - 13 Teleport [ShieldBuf] - 14 Booster: Boost [JumpBuff] - 15 Bomb
// carrier: BombCreate [Crazy] - 16 Flying [Crazy] - 17 Aksha: Fireball [Heal] - 21 Shield [Crazy].
// Each skill is used when it helps: a speed or rage skill chasing a human in sight, a thrown one aimed at a human
// (the view turned to it for the command and given back), a close one with humans at hand, a heal / armor / shield
// one when hurt, a jump one with the human up high. The game says nothing back when a skill is still cooling down,
// so after a try the bot waits before trying that skill again.
enum ZsUse
{
    ZS_NONE,
    ZS_CHASE,   // run at a human in sight
    ZS_AIMED,   // thrown / shot at a human in sight
    ZS_CLOSE,   // humans at hand
    ZS_HURT,    // its own health low
    ZS_UP,      // the human is up high
};
struct ZsSkill
{
    ZsUse use;
    float nearD, farD;
    const char* name;
};
static const ZsSkill ZS_JUMP = { ZS_UP, 0, 700, "JumpBuff" }, ZS_ARMOR = { ZS_HURT, 0, 1200, "ArmorUp" },
                     ZS_HEAL = { ZS_HURT, 0, 1200, "Heal" }, ZS_SHIELDBUF = { ZS_HURT, 0, 1200, "ShieldBuf" },
                     ZS_CRAZY = { ZS_CHASE, 150, 700, "Crazy" }, ZS_NOSKILL = { ZS_NONE, 0, 0, "" };
// [class][0 = first skill, 1 = second]
static ZsSkill ZsSkillOf(int cls, int slot)
{
    switch (cls)
    {
    case 0: return slot ? ZS_NOSKILL : ZS_CRAZY;
    case 1: return slot ? ZS_JUMP : ZsSkill{ ZS_CHASE, 400, 1500, "Cloaking" };
    case 2: return slot ? ZS_ARMOR : ZsSkill{ ZS_CLOSE, 0, 450, "Trap" };
    case 3: return slot ? ZS_HEAL : ZsSkill{ ZS_CLOSE, 0, 600, "Smoke" };
    case 4: return slot ? ZS_HEAL : ZsSkill{ ZS_HURT, 0, 1200, "Voodoo heal" };
    case 5: return slot ? ZS_HEAL : ZsSkill{ ZS_AIMED, 200, 1100, "Shock" };
    case 6: return slot ? ZS_ARMOR : ZsSkill{ ZS_CHASE, 250, 900, "Rush" };
    case 7: return slot ? ZS_ARMOR : ZsSkill{ ZS_CLOSE, 0, 400, "Pile" };
    case 8: return slot ? ZS_JUMP : ZsSkill{ ZS_AIMED, 200, 1000, "Bat" };
    case 9: return slot ? ZS_HEAL : ZsSkill{ ZS_CHASE, 150, 600, "Stiffen" };
    case 10: return slot ? ZS_ARMOR : ZsSkill{ ZS_CLOSE, 0, 180, "Self-destruct" };
    case 11: return slot ? ZS_JUMP : ZsSkill{ ZS_AIMED, 80, 450, "Penetration" };
    case 12: return slot ? ZS_SHIELDBUF : ZsSkill{ ZS_HURT, 0, 1200, "Revival" };
    case 13: return slot ? ZS_SHIELDBUF : ZS_NOSKILL; // Teleport: where it takes the bot isn't known
    case 14: return slot ? ZS_JUMP : ZsSkill{ ZS_CHASE, 300, 1200, "Boost" };
    case 15: return slot ? ZS_CRAZY : ZsSkill{ ZS_AIMED, 150, 700, "Bomb" };
    case 16: return slot ? ZS_CRAZY : ZsSkill{ ZS_UP, 0, 800, "Flying" };
    case 17: return slot ? ZS_HEAL : ZsSkill{ ZS_AIMED, 200, 1100, "Fireball" };
    case 21: return slot ? ZS_CRAZY : ZsSkill{ ZS_HURT, 0, 1000, "Shield" };
    }
    return ZS_NOSKILL;
}

static const int ZS_ZOMBIE = 0x2166, ZS_CLASS = 0x218e;
struct ZsBot
{
    float next[2] = { 0, 0 };
    float nextCheck = 0;
    int lastClass = -1;
    bool wasZombie = false;
};
static std::map<void*, ZsBot> g_zs;

// whom a zombie bot goes for: the humans; in Zombie Union (11/13) the other team, humans and zombies alike (both
// teams have zombies there: test 2026-12-11, zombies went for their own team's humans)
static int TeamOf(void* e);
static bool ZsEnemy(void* bot, void* e, unsigned char* q)
{
    int m = GameMode();
    if (m == 11 || m == 13)
        return TeamOf(e) != TeamOf(bot);
    return q[ZS_ZOMBIE] == 0;
}

static bool ZombieSkillsMode(int mode)
{
    // their own skills or their own bot code
    // (Zombie Union, 11 and 13, is in again: its skill checks get a blank skill object, see modes/zombie_union.inl)
    static const int not_[] = { 29, 15, 17, 28, 30, 37, 51, 52, 59 };
    for (int m : not_)
        if (mode == m)
            return false;
    return ZombieMode(mode);
}

// zombie bombs: the same modes
static bool ZombieBombMode(int mode) { return ZombieSkillsMode(mode); }

static void ZombieBotSkills(void* bot)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2200))
        return;
    ZsBot& z = g_zs[bot];
    unsigned char* v = Vars(bot);
    if (!p[ZS_ZOMBIE] || F<int>(v, EV_DEADFLAG) != 0)
    {
        z.wasZombie = false;
        return;
    }
    int cls = p[ZS_CLASS];
    if (!z.wasZombie || cls != z.lastClass)
    {
        // what the game gives the bots (it picks their class): the log tells which classes come up in each mode
        static int reports = 0;
        if (reports++ < 60)
            Log("zombie skills: bot '%s' is a zombie of class %d (mode %d): first skill %s, second %s",
                String(F<int>(v, EV_NETNAME)), cls, GameMode(), *ZsSkillOf(cls, 0).name ? ZsSkillOf(cls, 0).name : "none",
                *ZsSkillOf(cls, 1).name ? ZsSkillOf(cls, 1).name : "none");
        z.wasZombie = true;
        z.lastClass = cls;
        float now = Now();
        z.next[0] = now + 2.0f + Rnd() * 3.0f; // not in the first moments
        z.next[1] = now + 2.0f + Rnd() * 3.0f;
    }
    float now = Now();
    if (now < z.nextCheck && now > z.nextCheck - 10.0f)
        return;
    z.nextCheck = now + 0.3f;

    V3 me = Origin(bot), eye = Eye(bot);
    float hp = F<float>(v, EV_HEALTH), maxHp = F<float>(v, 0x1dc);
    bool hurt = maxHp > 0 && hp < maxHp * 0.55f;
    void* best = nullptr;  // nearest human in sight
    float bestD = 1e9f;
    int close = 0;         // humans within 250
    ForEntitiesNear(me, 1500.0f, [&](void* e) {
        unsigned char* ev = Vars(e);
        if (e == bot || !(F<int>(ev, EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        unsigned char* q = (unsigned char*)PrivateOf(e);
        if (!q || !Readable(q, 0x2200) || !ZsEnemy(bot, e, q))
            return;
        float d = Len(Origin(e) - me);
        if (d < 250.0f)
            close++;
        if (d < bestD && CanSee(bot, eye, e))
        {
            best = e;
            bestD = d;
        }
    });
    if (!best)
        return;
    V3 to = Center(best) - eye;
    float* va = (float*)(v + EV_VANGLE);
    bool facing = fabsf(AngleDiff(YawOf(to), va[1])) < 40.0f;
    float up = Origin(best).z - me.z;

    for (int slot = 0; slot < 2; slot++)
    {
        if (now < z.next[slot] && now > z.next[slot] - 60.0f)
            continue;
        ZsSkill s = ZsSkillOf(cls, slot);
        bool inRange = bestD >= s.nearD && bestD <= s.farD;
        bool use = false, aim = false;
        switch (s.use)
        {
        case ZS_CHASE: use = inRange && facing; break;
        case ZS_AIMED: use = inRange; aim = true; break;
        case ZS_CLOSE: use = inRange && (s.farD > 250.0f || close > 0); break;
        case ZS_HURT: use = hurt && inRange; break;
        case ZS_UP: use = inRange && up > 120.0f; aim = true; break;
        default: continue;
        }
        if (!use)
            continue;
        if (Rnd() > 0.6f) // not at the very first chance every time
        {
            z.next[slot] = now + 1.0f;
            continue;
        }
        float keep[3] = { va[0], va[1], va[2] };
        if (aim)
        {
            va[0] = PitchOf(to);
            va[1] = YawOf(to);
        }
        FakeCommand(bot, "useitem", slot ? "zb_skill1" : "zb_skill0");
        va[0] = keep[0];
        va[1] = keep[1];
        va[2] = keep[2];
        z.next[slot] = now + 8.0f + Rnd() * 4.0f; // its cooldown isn't known here: try again a while later
        static int uses = 0;
        if (uses++ < 80)
            Log("zombie skills: bot '%s' (class %d) uses %s (%s skill) - human '%s' %.0f u away, health %.0f/%.0f",
                String(F<int>(v, EV_NETNAME)), cls, s.name, slot ? "second" : "first",
                String(F<int>(Vars(best), EV_NETNAME)), bestD, hp, maxHp);
        break; // one skill at a time
    }
}

// ---------------------------------------------------------------- zombie bombs
// Zombies that carry a zombie bomb (weapon_zombibomb: given by the mode, or made by the Bomb carrier's skill,
// mp 0x1093ac50) never threw it: the game's zombie AI only claws (issue #175). A zombie bot with a human in sight
// 300 to 850 u away takes the bomb out ("weapon_zombibomb"; nothing happens when it has none: then it doesn't try
// for a while), aims a little above the human, holds the trigger, lets go (the throw) and takes its claws again.
struct ZbBomb
{
    int stage = 0;          // 0 none, 1 taking it out, 2 trigger held, 3 thrown
    float stageAt = 0, next = 0, yaw = 0, pitch = 0;
    int throws = 0;
};
static std::map<void*, ZbBomb> g_zbBombs;

static bool ZombieBombStep(void* bot, BotState& st, unsigned char* v, float* aim, float& fwd, float& side,
                           unsigned short& buttons)
{
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2200))
        return false;
    ZbBomb& b = g_zbBombs[bot];
    float now = Now();
    if (!p[ZS_ZOMBIE] || F<int>(v, EV_DEADFLAG) != 0)
    {
        b.stage = 0;
        return false;
    }
    const char* m = String(F<int>(v, EV_WEAPONMODEL));
    bool holding = m && strstr(m, "zombibomb");
    if (!b.stage)
    {
        if (now < b.next && now > b.next - 120.0f)
            return false;
        b.next = now + 0.5f;
        V3 me = Origin(bot), eye = Eye(bot);
        void* best = nullptr;
        float bestD = 1e9f;
        ForEntitiesNear(me, 850.0f, [&](void* e) {
            unsigned char* ev = Vars(e);
            if (e == bot || !(F<int>(ev, EV_FLAGS) & FL_CLIENT) || !Alive(e))
                return;
            unsigned char* q = (unsigned char*)PrivateOf(e);
            if (!q || !Readable(q, 0x2200) || !ZsEnemy(bot, e, q))
                return;
            float d = Len(Origin(e) - me);
            if (d < 300.0f || d >= bestD || !CanSee(bot, eye, e))
                return;
            best = e;
            bestD = d;
        });
        if (!best || Rnd() > 0.35f)
            return false;
        V3 to = Center(best) - eye;
        b.yaw = YawOf(to);
        b.pitch = PitchOf(to) - (6.0f + bestD / 60.0f); // a lob: up a little more the farther it is
        if (b.pitch < -45.0f)
            b.pitch = -45.0f;
        b.stage = 1;
        b.stageAt = now;
        FakeCommand(bot, "weapon_zombibomb");
    }
    float in = now - b.stageAt;
    if (b.stage == 1)
    {
        if (holding && in > 0.35f)
            b.stage = 2, b.stageAt = now, in = 0;
        else if (in > 1.2f) // no bomb
        {
            b.stage = 0;
            b.next = now + 15.0f;
            return false;
        }
    }
    else if (b.stage == 2 && in > 0.45f)
        b.stage = 3, b.stageAt = now, in = 0;
    else if (b.stage == 3 && in > 0.6f)
    {
        b.stage = 0;
        b.next = now + 10.0f + Rnd() * 6.0f;
        FakeCommand(bot, "weapon_knife");
        static int reports = 0;
        if (reports++ < 40)
            Log("zombie bombs: bot '%s' threw a zombie bomb (%d)", String(F<int>(v, EV_NETNAME)), ++b.throws);
        return false;
    }
    buttons &= ~(IN_ATTACK | IN_JUMP);
    if (b.stage == 2)
        buttons |= IN_ATTACK;
    if (b.stage >= 2)
        fwd = side = 0;
    aim[0] = b.pitch;
    aim[1] = AngleDiff(b.yaw, 0.0f);
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);
    va[0] = aim[0];
    va[1] = aim[1];
    va[2] = 0;
    ang[0] = aim[0] / -3.0f;
    ang[1] = aim[1];
    ang[2] = 0;
    st.driven = true;
    st.pvpControl = true; // (HoldFire keeps off the trigger)
    return true;
}
