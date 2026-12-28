// ---------------------------------------------------------------- the bots use what their gun does with the right button
// (room option weaponSkills, on unless the room turns it off). The game's AI only presses it for a scope, so THANATOS scythes,
// dragon cannons, JANUS changes, drills... were never seen from a bot. Here, over whatever drives the bot in any mode: while it is
// already shooting at somebody it has in front, the button is pressed now and then. Nothing else of the bot changes.
// What each gun does was read in mp.dll (bot_skills_table.inl, by the name of the weapon's class):
//   'S' a shot or a blow of its own: held a moment, only this near ("range", 0: any distance)
//   'R' another form that is ready after so many hits, or that ends by itself: pressing it before does nothing
//   'T' a form that stays until it's pressed again: left after a while, its ammunition may be over
//   'H' charged while it's held, and let go
// The mods' guns (custom_guns.inl) are asked: "altShot", and "special" when it has what it needs. Untested in game (2026-12-23).
#include "bot_skills_table.inl"

struct BkGun { char kind = 0; float range = 0; std::string name; };
struct BkBot
{
    void* weapon = nullptr;
    float firedAt = -100, nextAt = 0, lookAt = 0, holdUntil = 0, backAt = 0;
    int holdKeys = 0;
};
static BkBot g_bkBots[65];

// by the class of the weapon: what the compiler keeps next to its table of functions
static const BkGun& BkGunOf(unsigned char* w)
{
    static std::unordered_map<void*, BkGun> known;
    static const BkGun none;
    void** vt = *(void***)w;
    auto it = known.find(vt);
    if (it != known.end())
        return it->second;
    BkGun gun;
    if (Readable(vt - 1, 4) && Readable(vt[-1], 16))
    {
        const char* type = *(const char**)((char*)vt[-1] + 12);
        if (Readable(type, 100) && !strncmp(type + 8, ".?AV", 4) && memchr(type + 12, 0, 80))
        {
            std::string name = type + 12;
            if (name.size() > 2 && name.compare(name.size() - 2, 2, "@@") == 0)
                name.resize(name.size() - 2);
            for (auto& g : BK_GUNS)
                if ((" " + std::string(g.classes)).find(" " + name + " ") != std::string::npos)
                    gun = { g.kind, g.range, name };
        }
    }
    return known.emplace(vt, gun).first->second;
}

// somebody alive right in front, this near
static bool BkInFront(void* bot, const float* aim, float range)
{
    V3 eye = Eye(bot);
    TraceResult tr;
    Trace(eye, eye + Forward(aim[0], aim[1]) * (range > 0 ? range : 3000.0f), bot, 0, tr);
    void* hit = tr.pHit;
    return hit && !*(int*)hit && PrivateOf(hit) && (F<int>(Vars(hit), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)) && Alive(hit);
}

// the modes where the right button is something else, or botassist plays the whole fight with it
static bool BkMode()
{
    switch (GameMode())
    {
    case 15: case 16: case 27: case 37: case 40: case 49: // Studio, Soccer, Beast, Zombie Tag, All Star, Prop Hunt
        return false;
    }
    return g_roomOpts.weaponSkills;
}

static void BotSkills(void* bot, const float* aim, unsigned short& buttons)
{
    if (!BkMode() || !aim || !g_IndexOfEdict || !Alive(bot) || !AfThinks(bot))
        return;
    int i = g_IndexOfEdict(bot);
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (i < 1 || i > 64 || !p)
        return;
    BkBot& s = g_bkBots[i];
    float now = Now();
    if (now < s.firedAt - 1) // another map
        s = BkBot();
    unsigned char* w = CustomActiveItem(p);
    if (!w)
        return;
    if (w != s.weapon)
    {
        s = BkBot();
        s.weapon = w;
        s.nextAt = now + SgRand(1.5f, 4.0f);
    }
    if (buttons & CW_IN_ATTACK2) // a scope, or the mode's own code
        return;
    if (buttons & IN_ATTACK)
        s.firedAt = now;
    if (now < s.holdUntil)
    {
        buttons = (buttons & ~IN_ATTACK) | s.holdKeys;
        return;
    }
    const int mine = g_cgPlayers[i].def;
    const bool mod = mine >= 0 && mine < (int)g_cgDefs.size() && g_cgPlayers[i].weapon == w;
    static const BkGun none;
    const BkGun& gun = mod ? none : BkGunOf(w);
    if ((!mod && !gun.kind) || *(int*)(w + CG_WPN_IN_RELOAD))
        return;
    if (s.backAt > 0 && now >= s.backAt) // back to its usual form, also with nobody left
    {
        if (*(float*)(w + CW_WPN_NEXT_SECONDARY) > 0)
            return;
        s.backAt = 0;
        s.nextAt = now + SgRand(8, 16);
        buttons = (buttons & ~IN_ATTACK) | CW_IN_ATTACK2;
        return;
    }
    if (s.backAt > 0 || now < s.nextAt || now < s.lookAt || now - s.firedAt > 0.7f)
        return;
    s.lookAt = now + 0.15f;

    if (mod)
    {
        const CgDef& g = g_cgDefs[mine];
        CgTag* tag = CgPool(g) ? CgTagOf(CgEdict(w)) : nullptr;
        for (int k : { 2, 1 })
        {
            const CsShotPtr& shot = g.shot[k];
            if (!shot || now < g_cgPlayers[i].nextShot[k])
                continue;
            bool apart = tag && (k == 2 || shot->rounds);
            if (apart ? CgRounds(g, *tag, k) < shot->cost : g_cgCarriers[g.carrier].slot != 3 && *(int*)(w + WPN_CLIP) < shot->ammo)
                continue;
            if (!BkInFront(bot, aim, (std::min)(shot->range, 2000.0f)))
                return;
            s.holdKeys = k == 1 ? CW_IN_ATTACK2 : shot->both ? IN_ATTACK | CW_IN_ATTACK2 : CG_IN_RELOAD;
            s.holdUntil = shot->startAnim >= 0 ? now + SgRand(1.5f, 3.0f) : k == 1 ? now + (shot->automatic ? SgRand(0.4f, 1.2f) : 0.15f) : 0;
            s.nextAt = (std::max)(s.holdUntil, now) + SgRand(2, 5);
            buttons = (buttons & ~IN_ATTACK) | s.holdKeys;
            return;
        }
        return;
    }
    if (*(float*)(w + CW_WPN_NEXT_SECONDARY) > 0 || !BkInFront(bot, aim, gun.range))
        return;
    s.holdKeys = CW_IN_ATTACK2;
    switch (gun.kind)
    {
    case 'S':
        s.holdUntil = now + SgRand(0.1f, 0.4f);
        s.nextAt = s.holdUntil + (gun.range > 0 ? SgRand(1, 2.5f) : SgRand(2, 5));
        break;
    case 'H':
        s.holdUntil = now + SgRand(1.2f, 2.0f);
        s.nextAt = s.holdUntil + SgRand(3, 6);
        break;
    case 'T':
        s.backAt = now + SgRand(5, 9);
        break;
    default:
        s.nextAt = now + SgRand(2, 4);
    }
    buttons = (buttons & ~IN_ATTACK) | CW_IN_ATTACK2;
    static std::set<std::string> told;
    if (told.size() < 60 && told.insert(gun.name).second)
        Log("bot skills: a bot uses the right button of %s", gun.name.c_str());
}
