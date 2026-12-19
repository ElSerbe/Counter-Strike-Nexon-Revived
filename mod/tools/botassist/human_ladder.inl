// botassist: the zombies' human ladder, the decisions on their own (no game calls, so a test builds this file alone).
// modes/zombie_pile.inl is the game side: who takes part, where, and the moves.
//
// User, 2026-12-19: zombies piled up under humans they couldn't reach; they could climb on each other as people do in
// Counter-Strike (one crouches, another jumps on him, jumps again and the one below stands up), "like in World War Z".
//
// The moves are the game's own. A crouched body is 36 high, a standing one 72, and a jump with the legs tucked lifts the
// feet about 60, so nobody jumps onto a standing one: the CARRIER crouches, the rider jumps on (36) and up again, and while
// he's in the air the carrier stands up under him (the engine refuses to stand up into a body), so he lands at 72.
// Two columns side by side, c0 against the wall and c1 next to it:
//   ledges up to HL_ONE:  a BASE in c0; the CLIMBERS go up on it one by one
//   ledges up to HL_TWO:  a BASE in c0 and an UPPER standing on it (72), a carrier himself; a LIFT in c1 takes the climbers
//                         from the floor to 72, from there they jump onto the crouched UPPER (108), he stands up (144)
// Only one climbs at a time. After a jump the next one is much lower for 1.3 s (the game's jump fatigue): they wait.
enum HlRole { HL_BASE, HL_UPPER, HL_LIFT, HL_CLIMB, HL_WAIT };
static const float HL_CROUCHED = 36.0f, HL_STANDING = 72.0f, HL_REACH = 56.0f, HL_REST = 1.4f;
static const float HL_ONE = HL_STANDING + HL_REACH, HL_TWO = 2 * HL_STANDING + HL_REACH, HL_BESIDE = 34.0f;

struct HlBody
{
    V3 feet;
    bool ducked, grounded;
    float sinceJump;
};
struct HlSite
{
    V3 c0, c1;    // the two columns, on the floor
    V3 ledge;     // where the human stands (feet)
    bool two;     // UPPER and LIFT needed
};
struct HlMove
{
    V3 to;
    float speed;
    bool jump, duck;
};
struct HlClimb    // what a climber keeps between moves
{
    bool runUp = false;
    float runSince = 0;
    V3 aim{};     // where it jumped to
    bool aimed = false;
};

static float HlFlat(V3 a, V3 b) { return Len2D(a - b); }
static V3 HlDir(V3 from, V3 to)
{
    V3 d{ to.x - from.x, to.y - from.y, 0 };
    float l = Len2D(d);
    return l > 0.1f ? d * (1.0f / l) : V3{ 1, 0, 0 };
}
static bool HlInPlace(const HlBody& b, V3 at, float z) { return b.grounded && HlFlat(b.feet, at) < 10.0f && fabsf(b.feet.z - z) < 14.0f; }

// how high above its feet the lowest body over the carrier is (1e9: nobody)
static float HlLoad(const HlBody& me, const std::vector<HlBody>& others)
{
    float low = 1e9f;
    for (const HlBody& o : others)
        if (fabsf(o.feet.x - me.feet.x) < 32.0f && fabsf(o.feet.y - me.feet.y) < 32.0f && o.feet.z - me.feet.z > 30.0f)
            low = (std::min)(low, o.feet.z - me.feet.z);
    return low;
}

// a carrier (BASE, UPPER once up, LIFT): stays in its place; crouched for the next one to jump on and while somebody is on it
// crouched, up as soon as the rider is high enough over it
static HlMove HlCarry(const HlBody& me, V3 at, const std::vector<HlBody>& others)
{
    HlMove m{ at, 250.0f, false, false };
    if (!me.grounded || HlFlat(me.feet, at) > 14.0f)
        return m; // on its way
    float load = HlLoad(me, others);
    m.duck = load > 1e8f || load < HL_STANDING - 0.1f;
    return m;
}

// the body under me, -1 none (others[i] with its top at my feet)
static int HlUnder(const HlBody& me, const std::vector<HlBody>& others)
{
    for (int i = 0; i < (int)others.size(); i++)
    {
        const HlBody& o = others[i];
        float top = o.feet.z + (o.ducked ? HL_CROUCHED : HL_STANDING);
        if (fabsf(o.feet.x - me.feet.x) < 32.5f && fabsf(o.feet.y - me.feet.y) < 32.5f && fabsf(top - me.feet.z) < 4.0f)
            return i;
    }
    return -1;
}

// a climber, or the UPPER on his way to his place. first: the body it starts on (the LIFT, or the BASE), second: the UPPER
// to change to (null: none). settle: it stays at 72 on the first one (the UPPER himself).
static HlMove HlGoUp(const HlBody& me, HlClimb& c, const HlSite& s, const std::vector<HlBody>& others, const HlBody* first,
                     const HlBody* second, bool settle, float now)
{
    HlMove m{ me.feet, 0.0f, false, false };
    V3 col = first ? first->feet : s.c0;
    if (!me.grounded)
    {
        // in the air: towards what it jumped for, legs tucked
        m.to = c.aimed ? c.aim : col;
        m.speed = 250.0f;
        m.duck = true;
        return m;
    }
    bool rested = me.sinceJump > HL_REST;
    int under = HlUnder(me, others);
    V3 out = HlDir(s.c0, s.c1);
    auto jumpAt = [&](V3 aim) {
        m.jump = true;
        m.to = aim;
        m.speed = 250.0f;
        c.aim = aim;
        c.aimed = true;
        c.runUp = false;
    };
    if (under < 0)
    {
        c.runUp = false;
        // on the floor: next to the first carrier, on the side away from the wall, till it is free and crouched
        V3 wait = col + out * (HL_BESIDE + 2.0f);
        m.to = wait;
        m.speed = 250.0f;
        bool near_ = HlFlat(me.feet, col) < HL_BESIDE + 12.0f;
        if (first && near_ && rested && first->grounded && first->ducked && HlLoad(*first, others) > 1e8f &&
            first->feet.z - me.feet.z < 16.0f)
            jumpAt(col);
        return m;
    }
    const HlBody& u = others[under];
    if (!settle && me.feet.z + HL_REACH >= s.ledge.z)
    {
        // the ledge is within a jump: a short run over the carrier's head first, there may be a gap to it
        V3 dir = HlDir(s.c0, s.ledge);
        float along = (me.feet.x - u.feet.x) * dir.x + (me.feet.y - u.feet.y) * dir.y;
        if (!c.runUp)
        {
            m.to = u.feet - dir * 14.0f;
            m.speed = 120.0f;
            if (rested && HlFlat(me.feet, m.to) < 5.0f)
            {
                c.runUp = true;
                c.runSince = now;
            }
            return m;
        }
        m.to = s.ledge;
        m.speed = 250.0f;
        if (along > 2.0f || now - c.runSince > 0.3f)
            jumpAt(s.ledge);
        return m;
    }
    c.runUp = false;
    m.to = u.feet; // over the middle of the one below
    m.speed = 120.0f;
    bool centred = HlFlat(me.feet, u.feet) < 8.0f;
    if (u.ducked)
    {
        if (centred && rested)
            jumpAt(u.feet); // up, and it stands up below
        return m;
    }
    if (settle || !second)
        return m;
    // on the LIFT, standing: over to the crouched UPPER
    if (rested && second->grounded && second->ducked && second->feet.z + HL_CROUCHED - me.feet.z < HL_REACH &&
        second->feet.z + 20.0f > me.feet.z - 8.0f && HlLoad(*second, others) > 1e8f)
    {
        m.to = second->feet;
        m.speed = 250.0f;
        if (HlFlat(me.feet, second->feet) < HL_BESIDE + 12.0f)
            jumpAt(second->feet);
    }
    return m;
}
