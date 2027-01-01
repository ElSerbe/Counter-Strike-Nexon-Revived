// ---------------------------------------------------------------- the scenario and zombie modes: not one inside the other
// There teammates walk through each other, so nothing kept the AI players from ending in the very same spot, nine of them inside the
// person who played (zs_crack1, 2027-01-01). One that stands inside somebody else for SO_WAIT seconds takes a step to its own side, over
// floor; of two AI players the one with the higher number, and always when the other is a person.
// In the zombie modes the human ones, standing still (up to six in one point of their spot in the recordings of zm_dust_world, #200): the
// place they hold is 48 units wide, a step stays in it.
static const float SO_NEAR = 30.0f, SO_WAIT = 0.5f, SO_STEP = 46.0f;

struct SoBot
{
    float since = 0, until = 0, yaw = 0;
};
static std::map<void*, SoBot> g_soBots;

static bool SoFloor(void* bot, V3 from, float yaw)
{
    TraceResult tr;
    const V3 to = from + YawDir(yaw) * SO_STEP;
    float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    g_TraceHull(a, b, 1, (F<int>(Vars(bot), EV_FLAGS) & 0x4000) ? 3 : 1, bot, &tr);
    if (tr.flFraction < 0.9f || tr.fStartSolid)
        return false;
    return !Trace(to, V3{ to.x, to.y, to.z - 72.0f }, bot, 1, tr) && !InHazard(to);
}

static void SoStep(void* bot, float* aim, float& fwd, float& side, unsigned short& buttons, float now)
{
    const bool scenario = SsmActive();
    if ((!scenario && !ZombieMode(GameMode())) || !Alive(bot) || (!scenario && !IsHuman(bot)))
        return;
    unsigned char* v = Vars(bot);
    if (!scenario && Len2D(Vec((float*)(v + EV_VELOCITY))) > 60.0f && !g_soBots[bot].until)
    {
        g_soBots[bot].since = 0;
        return;
    }
    SoBot& b = g_soBots[bot];
    if (F<int>(v, 0x118) == 5 /* on a ladder */ || !(F<int>(v, EV_FLAGS) & 0x200) || (buttons & ER_USE))
    {
        b.since = b.until = 0;
        return;
    }
    const V3 pos = Origin(bot);
    if (now >= b.until || b.until > now + 2.0f)
    {
        b.until = 0;
        const int self = g_IndexOfEdict(bot), most = 32;
        void* in = nullptr;
        for (int i = 1; i <= most && !in; i++)
        {
            void* e = i == self ? nullptr : SfPlayerAt(i);
            if (!e || !Alive(e) || (!scenario && !IsHuman(e)) || (i > self && (F<int>(Vars(e), EV_FLAGS) & 0x2000 /* FL_FAKECLIENT */)))
                continue;
            const V3 at = Origin(e);
            if (fabsf(at.x - pos.x) < SO_NEAR && fabsf(at.y - pos.y) < SO_NEAR && fabsf(at.z - pos.z) < 60.0f)
                in = e;
        }
        if (!in)
        {
            b.since = 0;
            return;
        }
        if (!b.since || b.since > now)
            b.since = now;
        if (now < b.since + SO_WAIT)
            return;
        b.since = 0;
        const V3 away = pos - Origin(in);
        float yaw = Len2D(away) > 8.0f ? YawOf(away) : 0.0f;
        if (Len2D(away) <= 8.0f)
            yaw = fmodf(self * 137.5f, 360.0f);
        for (int k = 0; k < 8; k++)
        {
            const float w = yaw + (k & 1 ? 1 : -1) * ((k + 1) / 2) * 45.0f;
            if (SoFloor(bot, pos, w))
            {
                b.yaw = w;
                b.until = now + 0.35f;
                break;
            }
        }
        if (!b.until)
            return;
    }
    const float turn = AngleDiff(b.yaw, aim[1]) * 3.14159265f / 180.0f;
    fwd = cosf(turn) * 250.0f;
    side = -sinf(turn) * 250.0f;
    buttons &= ~IN_JUMP;
}
