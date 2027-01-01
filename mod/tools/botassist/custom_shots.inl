// ---------------------------------------------------------------- custom shots (mods)
// What a mod's weapon fires instead of the game's bullets: the "shot" (left button, or a thrown grenade) and "altShot"
// (right button) of a gun in mod.json, and a pet's "shot". Three kinds, all played by botassist on the server:
//   - "projectile": something that flies (rocket, launched or thrown grenade, plasma ball, knife...): a model or a sprite
//     with speed, gravity, bounces, fuse, homing, and what happens where it ends: blast, fire, slow, push, and a "split"
//     into more projectiles with their own settings (cluster grenade, the banana bomb). "stick" + "proximity": a mine.
//   - "beam": a straight line at once, seen as a coloured beam (laser) or not seen (plain pellets: "count" + "spread").
//   - "flame": a short cone in front of the player, with puffs of fire.
//   - "burst": a blast around whoever fires.
// What else a shot can do ("self", guardians, bombardments that go on) is in custom_powers.inl.
// The projectiles are moved the proven way of studio_guns.inl: info_target, not solid, MOVETYPE_NOCLIP, each frame's step
// traced here. The format is in mods/README.md. custom_guns.inl decides when one is fired.
// Untested in game (2026-12-19).
static void CgHookFlame(); // custom_guns_client.inl
enum { CS_NONE, CS_PROJECTILE, CS_BEAM, CS_FLAME, CS_PULSE, CS_SLASH };
static const int CS_OBJECTS_MAX = 96, CS_COUNT_MAX = 16, CS_SPLIT_MAX = 12;
static bool g_cgOwnDamage = false; // a script's or a pet's own damage: it doesn't set a gun's rules off

struct CsShot
{
    int type = CS_NONE;
    std::string of; // the weapon it's of (its "id")
    float damage = 0, radius = 0, rate = 0.5f, spread = 0, kick = 0, range = 8192; // (as far as the game's own bullets)
    int ammo = 1, count = 1, pierce = 0;
    bool automatic = true;
    std::string model;
    float speed = 1000, lift = 0, gravity = 0, bounce = 0, fuse = 5, homing = 0, scale = 1, spin = 0, proximity = 0;
    bool stick = false;
    std::string blast;      // "explosionSprite": seen where it goes off, "explosionSize" tenths of its size (0: by the radius)
    int blastSprite = 0, blastFrames = 0, blastWide = 256; // (pixels)
    float blastSize = 0, rain = 0; // rain: they fall around whoever fires, this far at most, instead of leaving the gun
    float explosion = -1, push = 0, up = 0, burnDamage = 0, burnSeconds = 0, slowSpeed = 0, slowSeconds = 0;
    int color[3] = { 255, 60, 40 };
    bool visible = true, trail = false;
    std::vector<std::string> sounds, explodeSounds, bounceSounds, animations, hitSounds, wallSounds; // (the last two: a slash's)
    int splitCount = 0;
    std::shared_ptr<CsShot> split;
    std::vector<int> anims; // the view model's, for this map
    int frames = 0;         // a sprite's
    bool sprite = false;
    // the damage to zombies, when it isn't the same: "zombieDamage", and "balancedDamage" with the room's weapon balance on
    float zombieDamage = -1, balancedDamage = -1, scenarioDamage = -1; // (the last one in the scenarios, instead of the first)
    bool exact = false;  // its damage isn't multiplied by the weapon's own "damage" and "zombieDamage"
    bool around = false; // a script's "burst": not to the one the shot itself hit
    int modes = 0;       // only in these: CgModes
    bool noAttack = false; // "slow"
    float noSkills = 0;    // seconds
    int rounds = 0;         // "altShot": how many are carried, apart from the magazine (0: it takes "ammo" of it)
    int maxRounds = 0;      // the most of them ("roundEvery" and the script's "rounds" can add some)
    float roundEvery = 0;   // seconds until there's one more (0: never)
    bool away = false;      // "chargesAway": with another weapon in hand too
    int cost = 1;           // and how many of them each shot takes
    bool counter = true;    // "counter": they are on the HUD as the second ammunition (false: a gauge says it)
    std::vector<std::string> fullSounds; // when there are as many as there can be
    int width = 0;          // a beam's, in tenths ("width"), and how long it's seen ("lineSeconds"); 0: the ordinary one
    float lineSeconds = 0.2f;
    float burnPercent = 0;  // "burn": to people, this much of all their health each second instead of its damage
    bool bleed = false;     // seen as blood
    float rageKeep = -1;    // "self": the rage ends when the weapon is put away, and this part of what was left of it goes back to the rounds
    float rageZoomRate = 0; // and the pace through the scope (0: the same)
    std::string ammoName;   // what they are called
    // custom_powers.inl
    float safe = 0, hide = 0, dash = 0, selfSpeed = 0, selfSeconds = 0, rage = 0, rageRate = 1, rageRecoil = 1; // "self"
    int selfAmmo = 0;
    bool freed = false;     // "self": what slowed them down is over
    float alliesSafe = 0;   // seconds in which nothing hurts who's healed
    float allies = 0;       // health given to the shooter's side in the blast
    float guard = 0;        // a guardian: seconds between its attacks
    bool stay = false, through = false, both = false; // both: the "special" with the two buttons, not with the reload key
    int sequence = 0;       // the model's animation
    float rainSeconds = 0, rainEvery = 1, rainGrow = 0;
    std::vector<std::string> endSounds; // a flame's, when it stops
    int endAnim = -1;
    unsigned short flame = 0; // the game's own flamethrower event (0: puffs of "model")
    int muzzle = 0;           // which of the points of the model in your hands the flame comes from (CgFlame, custom_guns_client.inl)
    // for the weapon balance (CsBalance): the kind of gun it's fired by (weapon_balance.inl's group, 0: never scaled), its
    // damage a second to zombies, and whether the author gave the damage with the balance on
    int group = 0;
    float dps = 0;
    bool fixed = false;
    // custom_effects.inl
    float wait = 0, delay = 0;                 // it leaves (it goes off) this long after the button (after it's there)
    bool ground = false, low = false; // it lies on the ground; it goes along it
    std::string startName, endName, slowIcon, rainModel, hitSprite;
    std::string boom; // "explosionModel": what is seen where it goes off, for boomSeconds
    float boomSeconds = 1, boomScale = 1;
    bool marks = false; // bullet holes on the walls
    int startAnim = -1, hitIndex = 0, hitFrames = 0;
    float startTime = 0, hitSize = 0, againSeconds = 0, rainWait = 0, rainScale = 1;
    int againCost = 0;
    std::vector<std::string> startSounds;
    struct After { std::string name; float at; int anim; };
    std::vector<After> after;
};
typedef std::shared_ptr<CsShot> CsShotPtr;

struct CsObject
{
    void* edict;
    void* priv;
    void* owner;
    void* ownerPriv;
    CsShotPtr shot;
    V3 pos;
    float born, fuse, trailAt;
    bool resting, own, puff; // puff: a flame's, only to be seen
    int level;
    void* target;
    int slot = 0; // custom_powers.inl: which of the guardians, when it attacks again, who was hit already
    float nextHit = 0;
    std::vector<void*> cut;
    bool went = false; // it went off already ("delay")
};
static std::vector<CsObject> g_csObjects;

// the shot whose damage is being dealt now
static const CsShot* g_csNow = nullptr;
static const CsShot* CsNow()
{
    return g_csNow;
}
struct CsDealing
{
    const CsShot* was;
    CsDealing(const CsShot* s) : was(g_csNow) { g_csNow = s; }
    ~CsDealing() { g_csNow = was; }
};

static void CgBurnFor(void* owner, void* victim, float damage, float every, float seconds, bool bleed = false); // custom_guns.inl
static void CgLine(V3 a, V3 b, const int* color, int width, float seconds);
static void WtOwn(void* owner, void* victim, float lost); // weapon_test.inl
static void CeBurnFor(void* owner, void* victim, float damage, float every, float seconds); // custom_enemies.inl, by a monster

static bool CpGuardFrame(CsObject& o, float now); // custom_powers.inl
static void CpGuardAgain(void* owner, const CsShot* s);
static void CpThrough(CsObject& o, V3 cur, V3 dir);
static void CpRainCall(void* owner, const CsShotPtr& s, bool own);
static void CpHealAllies(void* owner, V3 at, float radius, float amount, float percent, float safe = 0);
static void CpFrame();

static float CsNum(const Jv& j, const char* key, float def, float lo, float hi)
{
    return (std::max)(lo, (std::min)(hi, (float)j.num(key, def)));
}

static bool CsFlag(const Jv& j, const char* key, bool def)
{
    const Jv* v = j.get(key);
    return v && v->t == Jv::BOOL ? v->b : v && v->t == Jv::NUM ? v->n != 0 : def;
}

// "mode": "normal", "zombie", "scenario", or a list of them: a sum of 1, 2 and 4 (0: all)
static int CgModes(const Jv* j)
{
    int m = 0;
    for (auto& s : CwStrings(j))
        m |= !_stricmp(s.c_str(), "normal") ? 1 : !_stricmp(s.c_str(), "zombie") ? 2 : !_stricmp(s.c_str(), "scenario") ? 4 : 0;
    return m;
}
static int CgModeNow()
{
    int mode = GameMode(); // (the Hide-Out's shooting ranges are for trying the weapons, on zombies)
    return SfScenarioCombat() ? 4 : ZombieMode(mode) || mode == 41 || mode == 55 ? 2 : 1;
}

// Which of its three damages a gun of the game's has in this mode (mp.dll 0x10b0c350): 1 the ordinary one, 2 the one to zombies, 4
// the scenarios'. It's the mode's, not the target's: a crate or a barricade takes it too. The mods' and Nexon's last weapons did
// theirs only to zombies, so a barricade took 27 where a gun of the game's did thousands (#318)
static int CgModeDamage()
{
    static const int zombie[] = { 8, 9, 11, 13, 14, 20, 24, 29, 30, 32, 35, 36, 41, 43, 44, 45, 46, 47, 51, 54, 55, 56, 57, 58, 60 }, scenario[] = { 15, 17, 48, 59 };
    int mode = GameMode();
    for (int m : scenario)
        if (m == mode)
            return 4;
    for (int m : zombie)
        if (m == mode)
            return 2;
    return 1;
}

static CsShotPtr CsRead(const Jv* j, const std::string& id, int depth)
{
    if (!j || j->t != Jv::OBJ)
        return nullptr;
    auto s = std::make_shared<CsShot>();
    s->of = id;
    std::string type = j->str("type", "projectile");
    s->type = !_stricmp(type.c_str(), "projectile") ? CS_PROJECTILE : !_stricmp(type.c_str(), "beam") ? CS_BEAM
              : !_stricmp(type.c_str(), "flame") ? CS_FLAME : !_stricmp(type.c_str(), "burst") ? CS_PULSE : !_stricmp(type.c_str(), "slash") ? CS_SLASH : CS_NONE;
    if (s->type == CS_NONE)
    {
        Log("custom shots: '%s': type \"%s\" (projectile, beam, flame, burst or slash): left out", id.c_str(), type.c_str());
        return nullptr;
    }
    const bool slash = s->type == CS_SLASH; // a knife's blow (Discord, 2026-12-31: a pistol with a bayonet)
    bool flame = s->type == CS_FLAME, beam = s->type == CS_BEAM;
    s->damage = CsNum(*j, "damage", flame ? 8.0f : beam ? 30.0f : slash ? 65.0f : 80.0f, 0, 20000);
    s->zombieDamage = CsNum(*j, "zombieDamage", -1, -1, 20000);
    s->balancedDamage = CsNum(*j, "balancedDamage", -1, -1, 20000);
    s->scenarioDamage = CsNum(*j, "scenarioDamage", -1, -1, 20000);
    s->exact = CsFlag(*j, "exact", false);
    s->around = CsFlag(*j, "around", false);
    s->modes = CgModes(j->get("mode"));
    s->fixed = s->balancedDamage >= 0;
    if (s->damage <= 0 && (s->zombieDamage > 0 || s->balancedDamage > 0))
        s->damage = 0.01f; // (nothing to people, something to zombies: what CsFactor multiplies)
    s->rounds = (int)CsNum(*j, "rounds", 0, 0, 100);
    s->maxRounds = (std::max)(s->rounds, (int)CsNum(*j, "maxRounds", 0, 0, 100));
    s->roundEvery = CsNum(*j, "roundEvery", 0, 0, 600);
    s->away = CsFlag(*j, "chargesAway", false);
    s->cost = (int)CsNum(*j, "cost", 1, 1, 100);
    s->ammoName = Utf8Cut(j->str("ammoName"), 40);
    s->counter = CsFlag(*j, "counter", true);
    s->fullSounds = CwStrings(j->get("fullSounds"));
    s->width = (int)CsNum(*j, "width", 0, 0, 100);
    s->lineSeconds = CsNum(*j, "lineSeconds", 0.2f, 0.1f, 5);
    if (const Jv* b = j->get("self"))
        if (b->t == Jv::OBJ)
        {
            s->safe = CsNum(*b, "invincible", 0, 0, 10);
            s->hide = CsNum(*b, "hide", 0, 0, 30);
            s->freed = CsFlag(*b, "free", false);
            s->dash = CsNum(*b, "dash", 0, 0, 1500);
            s->selfSpeed = CsNum(*b, "speed", 0, 0, 800);
            s->selfSeconds = CsNum(*b, "seconds", 3, 0, 30);
            s->selfAmmo = (int)CsNum(*b, "ammo", 0, 0, 250);
            s->rage = CsNum(*b, "rage", 0, 0, 60);
            s->rageRate = CsNum(*b, "rate", 1, 0.2f, 5);
            s->rageRecoil = CsNum(*b, "recoil", 1, 0, 3);
            s->rageZoomRate = CsNum(*b, "zoomRate", 0, 0, 5);
            s->rageKeep = CsNum(*b, "keepWhenAway", -1, -1, 1);
        }
    s->alliesSafe = CsNum(*j, "safeAllies", 0, 0, 10);
    s->allies = CsNum(*j, "healAllies", 0, 0, 1000);
    s->guard = CsNum(*j, "guard", 0, 0, 30);
    if (s->guard > 0)
        s->guard = (std::max)(0.1f, s->guard);
    s->sequence = (int)CsNum(*j, "sequence", 0, 0, 200);
    s->stay = CsFlag(*j, "stay", false);
    s->through = CsFlag(*j, "through", false);
    s->both = !_stricmp(j->str("button").c_str(), "both");
    s->rainSeconds = CsNum(*j, "rainSeconds", 0, 0, 60);
    s->rainEvery = CsNum(*j, "rainEvery", 1, 0.1f, 30);
    s->rainGrow = CsNum(*j, "rainGrow", 0, 0, 2);
    s->radius = CsNum(*j, "radius", beam || flame || slash ? 0.0f : 150.0f, 0, 800);
    s->rate = CsNum(*j, "rate", flame ? 0.1f : 0.5f, 0.05f, 30);
    s->spread = CsNum(*j, "spread", flame ? 15.0f : slash ? 30.0f : 0.0f, 0, slash ? 90.0f : 60.0f);
    s->kick = CsNum(*j, "kick", flame || slash ? 0.0f : 1.5f, 0, 30);
    s->range = CsNum(*j, "range", flame ? 350.0f : slash ? 70.0f : 8192.0f, 16, slash ? 300.0f : 8192.0f);
    s->ammo = (int)CsNum(*j, "ammo", slash ? 0.0f : 1.0f, 0, 250);
    s->muzzle = flame ? (int)CsNum(*j, "muzzle", 1, 1, 4) - 1 : 0;
    if (s->muzzle)
        CgHookFlame();
    s->count = (int)CsNum(*j, "count", 1, 1, (float)CS_COUNT_MAX);
    s->pierce = (int)CsNum(*j, "pierce", 0, 0, 10);
    s->automatic = CsFlag(*j, "automatic", true);
    s->model = j->str("model", flame ? "sprites/flame_puff01.spr" : beam || slash || s->type == CS_PULSE ? "" : "models/w_hegrenade.mdl");
    s->speed = CsNum(*j, "speed", 1000, 0, 4000);
    s->lift = CsNum(*j, "lift", 0, -1000, 1000);
    s->gravity = CsNum(*j, "gravity", 0, -2, 4);
    s->bounce = CsNum(*j, "bounce", 0, 0, 0.95f);
    s->fuse = CsNum(*j, "fuse", 5, 0.05f, 60);
    s->homing = CsNum(*j, "homing", CsFlag(*j, "homing", false) ? 7.0f : 0.0f, 0, 30);
    s->scale = CsNum(*j, "scale", 1, 0.05f, 10);
    s->spin = CsNum(*j, "spin", 0, 0, 2000);
    s->stick = CsFlag(*j, "stick", false);
    s->proximity = CsNum(*j, "proximity", 0, 0, 400);
    s->explosion = CsNum(*j, "explosion", s->type == CS_PULSE ? 0.0f : -1.0f, -1, 100);
    s->blast = j->str("explosionSprite");
    s->blastSize = CsNum(*j, "explosionSize", 0, 0, 60);
    s->rain = CsNum(*j, "rain", 0, 0, 1000);
    s->push = CsNum(*j, "push", 0, -2000, 2000);
    s->up = CsNum(*j, "up", 0, 0, 1000);
    if (const Jv* b = j->get("burn"))
        if (b->t == Jv::OBJ)
        {
            s->burnDamage = CsNum(*b, "damage", b->get("percent") ? 0.0f : 5.0f, 0, 20000);
            s->burnSeconds = CsNum(*b, "seconds", 3, 0, 30);
            s->burnPercent = CsNum(*b, "percent", 0, 0, 100);
            s->bleed = CsFlag(*b, "blood", false);
        }
    if (const Jv* b = j->get("slow"))
        if (b->t == Jv::OBJ)
        {
            s->slowSpeed = CsNum(*b, "speed", 120, 20, 800);
            s->slowSeconds = CsNum(*b, "seconds", 2, 0, 30);
            s->slowIcon = b->str("icon");
            s->noAttack = CsFlag(*b, "noAttack", false);
            const Jv* ban = b->get("noSkills"); // true: as long as the slowing
            s->noSkills = ban && ban->t == Jv::NUM ? CsNum(*b, "noSkills", 0, 0, 30) : CsFlag(*b, "noSkills", false) ? s->slowSeconds : 0;
        }
    if (const Jv* c = j->get("color"))
        for (size_t k = 0; c->t == Jv::ARR && k < 3 && k < c->a.size(); k++)
            s->color[k] = (std::max)(0, (std::min)(255, (int)c->a[k].n));
    s->wait = CsNum(*j, "wait", 0, 0, 5);
    s->delay = CsNum(*j, "delay", 0, 0, 30);
    s->ground = CsFlag(*j, "ground", false);
    s->low = CsFlag(*j, "low", false);
    if (const Jv* b = j->get("start"))
        if (b->t == Jv::OBJ)
        {
            s->startName = b->str("animation");
            s->startTime = CsNum(*b, "seconds", 0, 0, 5);
            s->startSounds = CwStrings(b->get("sounds"));
        }
    s->endName = j->str("endAnimation");
    if (const Jv* list = j->get("after"))
        for (size_t k = 0; list->t == Jv::ARR && k < 4 && k < list->a.size(); k++)
            s->after.push_back({ list->a[k].str("animation"), CsNum(list->a[k], "at", 0.5f, 0.05f, 10), -1 });
    if (const Jv* b = j->get("again"))
        if (b->t == Jv::OBJ)
        {
            s->againSeconds = CsNum(*b, "seconds", 3, 0, 30);
            s->againCost = (int)CsNum(*b, "cost", 1, 0, 100);
        }
    s->rainWait = CsNum(*j, "rainWait", 0, 0, 10);
    s->rainModel = j->str("rainModel");
    s->rainScale = CsNum(*j, "rainModelScale", 1, 0.05f, 10);
    s->hitSprite = j->str("hitSprite");
    s->hitSize = CsNum(*j, "hitSize", 4, 1, 60);
    s->boom = j->str("explosionModel");
    s->boomSeconds = CsNum(*j, "explosionModelSeconds", 1, 0.1f, 30);
    s->boomScale = CsNum(*j, "explosionModelScale", 1, 0.05f, 20);
    s->visible = CsFlag(*j, "visible", true);
    s->marks = CsFlag(*j, "marks", beam && !s->visible && s->radius <= 0);
    s->trail = CsFlag(*j, "trail", false);
    s->sounds = CwStrings(j->get("sounds"));
    s->endSounds = CwStrings(j->get("endSounds"));
    s->explodeSounds = CwStrings(j->get("explodeSounds"));
    s->bounceSounds = CwStrings(j->get("bounceSounds"));
    if (slash)
    {
        s->hitSounds = CwStrings(j->get("hitSounds"));
        s->wallSounds = CwStrings(j->get("wallSounds"));
        if (s->hitSounds.empty())
            s->hitSounds = { "weapons/knife_hit1.wav", "weapons/knife_hit2.wav", "weapons/knife_hit3.wav" };
        if (s->wallSounds.empty())
            s->wallSounds = { "weapons/knife_hitwall1.wav" };
        if (s->sounds.empty())
            s->sounds = { "weapons/knife_slash1.wav", "weapons/knife_slash2.wav" };
    }
    s->animations = CwStrings(j->get("animations"));
    if (const Jv* c = j->get("split"))
        if (c->t == Jv::OBJ && depth < 2)
        {
            s->split = CsRead(c, id, depth + 1);
            s->splitCount = (int)CsNum(*c, "count", 5, 1, (float)CS_SPLIT_MAX);
            if (s->split && s->split->type != CS_PROJECTILE)
                s->split = nullptr;
            if (s->split)
                s->split->count = 1;
        }
    return s;
}

// The fire of the game's own flamethrower: client.dll's event "flamethrower" (0x0258ba50: a puff from the muzzle and its light),
// which its weapon registers at each map (mp.dll 0x110359d0). Asked for again it gives the same number
static unsigned short CsFlameEvent()
{
    static const DWORD MP_PRECACHE_EVENT = 0x121d3c58;
    typedef unsigned short (*PrecacheEventFn)(int type, const char* name);
    __try
    {
        PrecacheEventFn fn = *(PrecacheEventFn*)(MP_PRECACHE_EVENT + g_mpDelta);
        return fn ? fn(1, "flamethrower") : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

// check: what the game's files don't have is taken off (the map's first precache); false: nothing left to fire
static bool CsPrecache(CsShot* s, const std::string& id, PrecacheFn model, PrecacheFn sound, bool check)
{
    if (!s)
        return false;
    if (check)
    {
        s->sprite = s->model.size() > 4 && !_stricmp(s->model.c_str() + s->model.size() - 4, ".spr");
        s->frames = 0;
        std::string head;
        if (!s->model.empty() && !GameFileExists(s->model.c_str()))
        {
            const char* def = s->type == CS_FLAME ? "sprites/flame_puff01.spr" : "models/w_hegrenade.mdl";
            Log("custom shots: '%s': %s isn't in the game's files (%s instead)", id.c_str(), s->model.c_str(), def);
            s->model = def;
            s->sprite = s->type == CS_FLAME;
            if (!GameFileExists(def))
                return false;
        }
        if (s->sprite && GameFileRead(s->model.c_str(), head) && head.size() > 32 && !memcmp(head.data(), "IDSP", 4))
            s->frames = (std::max)(1, *(const int*)(head.data() + 28));
        for (auto* name : { &s->slowIcon, &s->rainModel, &s->hitSprite, &s->boom })
            if (!name->empty() && !GameFileExists(name->c_str()))
            {
                Log("custom shots: '%s': %s isn't in the game's files", id.c_str(), name->c_str());
                name->clear();
            }
        s->hitFrames = !s->hitSprite.empty() && GameFileRead(s->hitSprite.c_str(), head) && head.size() > 32 ? (std::max)(1, *(const int*)(head.data() + 28)) : 1;
        for (auto* list : { &s->sounds, &s->endSounds, &s->explodeSounds, &s->bounceSounds, &s->startSounds, &s->fullSounds, &s->hitSounds, &s->wallSounds })
            for (size_t k = 0; k < list->size();)
                if (GameFileExists(("sound/" + (*list)[k]).c_str()))
                    k++;
                else
                {
                    Log("custom shots: '%s': sound/%s isn't in the game's files", id.c_str(), (*list)[k].c_str());
                    list->erase(list->begin() + k);
                }
        s->flame = s->type == CS_FLAME && s->model == "sprites/flame_puff01.spr" ? CsFlameEvent() : 0;
    }
    if (check && !s->blast.empty())
    {
        std::string head;
        bool there = GameFileRead(s->blast.c_str(), head) && head.size() > 32 && !memcmp(head.data(), "IDSP", 4);
        s->blastFrames = there ? (std::max)(1, *(const int*)(head.data() + 28)) : 0;
        s->blastWide = there ? (std::max)(16, (std::min)(1024, *(const int*)(head.data() + 20))) : 256;
        if (!there)
        {
            Log("custom shots: '%s': %s isn't in the game's files, or isn't a sprite", id.c_str(), s->blast.c_str());
            s->blast.clear();
        }
    }
    if (!s->blast.empty())
        s->blastSprite = model(CwIntern(s->blast));
    for (auto* name : { &s->model, &s->slowIcon, &s->rainModel, &s->boom })
        if (!name->empty())
            model(CwIntern(*name));
    if (!s->hitSprite.empty())
        s->hitIndex = model(CwIntern(s->hitSprite));
    for (auto* list : { &s->sounds, &s->endSounds, &s->explodeSounds, &s->bounceSounds, &s->startSounds, &s->fullSounds, &s->hitSounds, &s->wallSounds })
        for (auto& x : *list)
            sound(CwIntern(x));
    if (s->split && !CsPrecache(s->split.get(), id, model, sound, check))
        s->split = nullptr;
    return true;
}

static bool CsThere(const CsObject& o)
{
    return o.level == g_nav.level && *(int*)o.edict == 0 && PrivateOf(o.edict) == o.priv;
}

static V3 CsSpread(V3 dir, float degrees)
{
    if (degrees <= 0)
        return dir;
    float k = tanf(degrees / RAD);
    V3 d = dir + V3{ SgRand(-k, k), SgRand(-k, k), SgRand(-k, k) };
    return d * (1.0f / (std::max)(0.01f, Len(d)));
}

static void CsFace(unsigned char* v, V3 vel)
{
    float* ang = (float*)(v + EV_ANGLES);
    ang[0] = atan2f(vel.z, sqrtf(vel.x * vel.x + vel.y * vel.y)) * RAD;
    ang[1] = atan2f(vel.y, vel.x) * RAD;
    ang[2] = 0;
}

// a sprite's entity, by the factory whose sprites are seen for sure (scifi_weapons.inl, SfFxSpawn)
static void* CsSpriteTarget(V3 at, const char* model)
{
    float o[3] = { at.x, at.y, at.z }, zero[3] = { 0, 0, 0 };
    unsigned char* obj = (unsigned char*)((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("info_target", o, zero, nullptr, 0);
    unsigned char* pev = obj && Readable(obj, 12) ? *(unsigned char**)(obj + 8) : nullptr;
    void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
    if (!edict || !PrivateOf(edict))
        return nullptr;
    (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(edict, model);
    ((SgSetOriginFn)(SG_UTIL_SETORIGIN + g_mpDelta))(pev, o);
    return edict;
}

static V3 CfGround(V3 at, void* skip); // custom_effects.inl
static void CfPlaceAt(V3 at, const std::string& model, float seconds, float scale, float yaw);
static void CfIcon(void* e, const CsShot& s);
static void CfFrame(float now);

static bool CsSpawn(void* owner, const CsShotPtr& s, V3 at, V3 vel, bool own, bool puff)
{
    if (s->model.empty())
        return false;
    bool lies = s->ground && !puff;
    if (lies)
        at = CfGround(at, owner), vel = V3{ 0, 0, 0 };
    if ((int)g_csObjects.size() >= CS_OBJECTS_MAX) // the oldest goes, quietly
    {
        if (CsThere(g_csObjects[0]))
            SgKill(g_csObjects[0].edict);
        g_csObjects.erase(g_csObjects.begin());
    }
    void* e = s->sprite ? CsSpriteTarget(at, CwIntern(s->model)) : SgSpawnTarget(at, CwIntern(s->model));
    if (!e)
        return false;
    unsigned char* v = Vars(e);
    F<int>(v, EV_SOLID_OFS) = SG_SOLID_NOT;
    F<int>(v, SG_EV_MOVETYPE) = SG_MOVETYPE_NOCLIP;
    F<int>(v, SF_EV_SEQUENCE) = s->sprite ? 0 : s->sequence;
    F<float>(v, SF_EV_FRAME) = 0;
    F<float>(v, SF_EV_ANIMTIME) = Now();
    F<float>(v, SF_EV_FRAMERATE) = s->sprite ? 0.0f : 1.0f;
    F<float>(v, SF_EV_SCALE) = puff ? 0.25f * s->scale : s->scale;
    if (s->sprite)
    {
        F<int>(v, SF_EV_RENDERMODE) = 5; // additive
        F<float>(v, SF_EV_RENDERAMT) = puff ? 180.0f : 255.0f;
    }
    F<void*>(v, EV_OWNER) = owner; // for the mods' plugins (#453): pev->owner and pev->team, as the game's own grenades have them
    F<int>(v, EV_TEAM) = F<int>(Vars(owner), EV_FLAGS) & FL_CLIENT && PrivateOf(owner) ? F<int>((unsigned char*)PrivateOf(owner), PLAYER_TEAM) : F<int>(Vars(owner), EV_TEAM);
    float* fv = (float*)(v + EV_VELOCITY);
    fv[0] = vel.x, fv[1] = vel.y, fv[2] = vel.z;
    CsFace(v, vel);
    if (lies)
        ((float*)(v + EV_ANGLES))[1] = ((float*)(Vars(owner) + EV_VANGLE))[1];
    if (s->spin > 0)
    {
        float* av = (float*)(v + SG_EV_AVELOCITY);
        av[0] = SgRand(0.5f, 1) * s->spin;
        av[1] = SgRand(-1, 1) * s->spin;
    }
    float now = Now();
    CsObject o = { e,    PrivateOf(e), owner, PrivateOf(owner), s,   at,          now, now + (puff ? 0.45f : s->fuse),
                   now,  false,        own,   puff,             g_nav.level, nullptr };
    g_csObjects.push_back(o);
    return true;
}

// the burn, slow and push of a shot on one it reached
static const int CG_PL_NEXT_ATTACK = 0x174;
static bool CsMonster(void* e) // an enemy of a mod can fire too
{
    int flags = F<int>(Vars(e), EV_FLAGS);
    return (flags & FL_MONSTER) && !(flags & FL_CLIENT);
}

static void* g_csSkip = nullptr; // whom a burst leaves alone ("around")

static void CsTouch(void* owner, void* e, const CsShot& s, V3 from)
{
    if (!SfEnemy(e, owner) || e == g_csSkip)
        return;
    if ((s.burnDamage > 0 || s.burnPercent > 0) && s.burnSeconds > 0)
    {
        float most = F<float>(Vars(e), WB_EV_MAX_HEALTH), each = s.burnDamage;
        if (s.burnPercent > 0 && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
            each = (most < 1 ? 100 : most) * s.burnPercent / 200; // (twice a second)
        if (CsMonster(owner))
            CeBurnFor(owner, e, each, 0.5f, s.burnSeconds);
        else
            CgBurnFor(owner, e, each, 0.5f, s.burnSeconds, s.bleed);
    }
    if (s.slowSeconds > 0 && (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT))
    {
        SfSlowPlayer(e, s.slowSeconds, s.slowSpeed);
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (s.noAttack && p && Readable(p + CG_PL_NEXT_ATTACK, 4))
            F<float>(p, CG_PL_NEXT_ATTACK) = (std::max)(F<float>(p, CG_PL_NEXT_ATTACK), s.slowSeconds);
        if (s.noSkills > 0)
            GnoBanSkills(e, s.noSkills); // (with the icon)
        else
            CfIcon(e, s);
    }
    else if (s.slowSeconds > 0 && CsMonster(e) && !SfBoss(e))
    {
        FvSlowEnemy(e, s.slowSeconds, s.slowSpeed);
        CfIcon(e, s);
    }
    if (s.push != 0 || s.up > 0)
        SfKnock(e, from, s.push, s.up);
}

// a sprite seen once: the message of the game's explosions, without their sound, light and sparks
static void CsSpriteAt(int sprite, float size, int frames, const float* at)
{
    if (sprite <= 0 || !g_MessageBegin || !g_WriteByte || !g_WriteShort || !g_WriteCoord || !g_MessageEnd)
        return;
    g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, at, nullptr);
    g_WriteByte(3); // TE_EXPLOSION
    for (int k = 0; k < 3; k++)
        g_WriteCoord(at[k]);
    g_WriteShort(sprite);
    g_WriteByte((int)size);
    g_WriteByte((std::max)(15, (std::min)(60, frames * 5 / 3))); // seen for 0.6 s
    g_WriteByte(2 | 4 | 8);
    g_WriteByte(0); // (GunExplosion: one more than Half-Life's)
    g_MessageEnd();
}

// a point with `room` to each side when there is that much, or in the middle of what there is
static V3 CsClear(V3 at, float room)
{
    static const V3 axes[3] = { { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } };
    for (const V3& d : axes)
    {
        TraceResult up, down;
        Trace(at, at + d * room, nullptr, 1, up);
        Trace(at, at - d * room, nullptr, 1, down);
        if (!up.fStartSolid && !down.fStartSolid)
            at = at + d * ((up.flFraction >= 1 && down.flFraction >= 1) ? 0 : up.flFraction >= 1 ? room * (1 - down.flFraction) :
                           down.flFraction >= 1 ? -room * (1 - up.flFraction) : room * (up.flFraction - down.flFraction) / 2);
    }
    return at;
}

// Its own sprite where it goes off, out of the floor and the walls: it's drawn around the point, and with that on the floor the
// half with the picture was under it (the Viper Fang's R, aimed at somebody's feet, showed nothing: the user, 2026-12-24)
static void CsBlastSprite(const CsShot& s, const float* at)
{
    float size = s.blastSize > 0 ? s.blastSize : (std::max)(3.0f, s.radius / 13); // (a sprite of 256 pixels at 10 is 256 units wide)
    if (s.blastSprite <= 0)
        return;
    V3 clear = CsClear({ at[0], at[1], at[2] }, (std::min)(120.0f, s.blastWide * size / 10 * 0.28f));
    CsSpriteAt(s.blastSprite, size, s.blastFrames, (const float*)&clear);
}

// a shot without a line of its own is a bullet: its hole and dust on what isn't alive, and its "hitSprite" there too
static void CsWallMark(const CsShot& s, V3 at, V3 dir, void* hit)
{
    if (!hit || *(int*)hit || (F<int>(Vars(hit), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)))
        return;
    static int holes[5] = { -1 };
    if (holes[0] < 0)
        for (int i = 0; i < 5; i++)
            holes[i] = g_DecalIndex ? (std::max)(0, g_DecalIndex(("{shot" + std::to_string(i + 1)).c_str())) : 0;
    int which = holes[(int)SgRand(0, 4.99f)];
    if (s.marks && which > 0 && g_IndexOfEdict)
    {
        g_MessageBegin(4 /* MSG_PVS */, 23 /* SVC_TEMPENTITY */, (float*)&at, nullptr);
        g_WriteByte(109 /* TE_GUNSHOTDECAL */);
        g_WriteCoord(at.x);
        g_WriteCoord(at.y);
        g_WriteCoord(at.z);
        g_WriteShort(g_IndexOfEdict(hit));
        g_WriteShort(which); // (two bytes in this engine, and one more: whether it can ricochet)
        g_WriteByte(1);
        g_MessageEnd();
    }
    if (s.hitIndex > 0)
    {
        V3 out = at - dir * 6.0f;
        CsSpriteAt(s.hitIndex, s.hitSize, s.hitFrames, (float*)&out);
    }
}

static void CsHurt(void* owner, void* e, const CsShot& s)
{
    if (s.hitIndex > 0 && e && *(int*)e == 0 && (F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)))
    {
        V3 c = Center(e);
        float at[3] = { c.x, c.y, c.z };
        CsSpriteAt(s.hitIndex, s.hitSize, s.hitFrames, at);
    }
    if (s.damage > 0 && e && *(int*)e == 0 && PrivateOf(e) && F<float>(Vars(e), EV_TAKEDAMAGE) != 0.0f)
    {
        float before = F<float>(Vars(e), EV_HEALTH);
        CwTakeDamage(PrivateOf(e), Vars(owner), s.damage);
        if (!CsMonster(owner))
            WtOwn(owner, e, before - F<float>(Vars(e), EV_HEALTH));
    }
}


// An explosion is heard where it is, on no entity's channel: on its shooter's it came at the same moment as the shot, and one of
// the two was lost (the M95 High Elf's never had its own); a beam's had no entity to come from and was silent.
static void CsBoomSound(V3 at, const std::vector<std::string>& list)
{
    void* world = ((EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX])(0);
    if (list.empty() || !g_AmbientSound || !world)
        return;
    float p[3] = { at.x, at.y, at.z };
    g_AmbientSound(world, p, CwIntern(list[rand() % list.size()]), 1.0f, 0.8f, 0, 100);
}

// where a projectile (or a beam with a radius) ends
static void CsBurst(void* owner, const CsShotPtr& s, V3 at, V3 dir, void* hit, bool own)
{
    bool was = g_cgOwnDamage;
    g_cgOwnDamage = own || was;
    CsDealing dealing(s.get());
    float scale = s->explosion >= 0 ? s->explosion : s->radius > 0 ? (std::max)(5.0f, (std::min)(40.0f, s->radius / 8)) : 0.0f;
    float p[3] = { at.x, at.y, at.z };
    if (scale >= 1)
        GunExplosion(p, (int)scale);
    CsBlastSprite(*s, p);
    if (!s->boom.empty())
        CfPlaceAt(at, s->boom, s->boomSeconds, s->boomScale, atan2f(dir.y, dir.x) * RAD);
    CsBoomSound(at, s->explodeSounds);
    if (s->radius > 0)
    {
        // those around first: the dead of the blast aren't pushed any more
        ForEntitiesNear(at, s->radius, [&](void* e) { CsTouch(owner, e, *s, at); });
        g_blastThrough = true;
        SfBlast(at, owner, s->damage, s->radius, 2);
        g_blastThrough = false;
        SfDamageObjectAt(at, dir, owner, s->damage);
    }
    else if (hit)
    {
        CsTouch(owner, hit, *s, at - dir * 40.0f);
        CsHurt(owner, hit, *s);
    }
    g_cgOwnDamage = was;
    if (s->allies > 0)
        CpHealAllies(owner, at, (std::max)(60.0f, s->radius), s->allies, 0, s->alliesSafe);
    if (s->split && (!s->split->modes || (s->split->modes & CgModeNow())))
        for (int k = 0; k < s->splitCount; k++)
        {
            float a = 6.2832f * (k + SgRand(0, 0.6f)) / s->splitCount, speed = s->split->speed * SgRand(0.7f, 1.0f);
            CsSpawn(owner, s->split, at + V3{ 0, 0, 10 },
                    V3{ cosf(a) * speed * 0.55f, sinf(a) * speed * 0.55f, speed * 0.8f + s->split->lift }, own, false);
        }
}

// a knife's blow: everyone within `range` and `spread` degrees of the view, in sight; else what's in front, a crate or a wall
static void CsSlash(void* owner, const CsShot& s, V3 from, V3 dir)
{
    const float cone = cosf((std::max)(5.0f, s.spread) / RAD);
    std::vector<void*> cut;
    ForEntitiesNear(from, s.range + 40, [&](void* e) { // (measured to the nearest of them, not to their middle)
        if (e == owner || !PrivateOf(e) || !SfEnemy(e, owner))
            return;
        V3 to = Center(e) - from;
        float d = Len(to), half = (std::max)(16.0f, (F<V3>(Vars(e), EV_ABSMAX).x - F<V3>(Vars(e), EV_ABSMIN).x) * 0.5f);
        if (d - half > s.range || (d > half + 8 && (to.x * dir.x + to.y * dir.y + to.z * dir.z) / d < cone))
            return;
        TraceResult t;
        Trace(from, Center(e), owner, 1, t); // (only the walls)
        if (t.flFraction >= 1 || t.pHit == e)
            cut.push_back(e);
    });
    TraceResult tr;
    Trace(from, from + dir * s.range, owner, 0, tr);
    void* hit = tr.flFraction < 1 ? tr.pHit : nullptr;
    if (hit && std::find(cut.begin(), cut.end(), hit) == cut.end() && PrivateOf(hit) && F<float>(Vars(hit), EV_TAKEDAMAGE) != 0)
        cut.push_back(hit);
    for (void* e : cut)
        if (*(int*)e == 0 && PrivateOf(e)) // (the one before may have taken it away)
        {
            CsTouch(owner, e, s, from);
            CsHurt(owner, e, s);
        }
    if (!cut.empty())
        CsBoomSound(from + dir * 20.0f, s.hitSounds);
    else if (hit)
    {
        CsBoomSound(Vec(tr.vecEndPos), s.wallSounds);
        CsWallMark(s, Vec(tr.vecEndPos), dir, hit);
    }
}

static void VsOwnShot(void* owner, float degrees); // crosshair_spread.inl: the crosshair of whoever plays on this PC

// one shot of `owner` from `from` towards `dir`. speed: what a thrown grenade brings instead of the shot's own
static void CsFire(void* owner, const CsShotPtr& s, V3 from, V3 dir, bool own, const V3* thrown = nullptr)
{
    V3 right = { dir.y, -dir.x, 0 };
    float l = Len(right);
    right = l > 0.01f ? right * (1.0f / l) : V3{ 0, 0, 0 };
    V3 muzzle = own || thrown ? from : from + dir * 20.0f + right * 5.0f - V3{ 0, 0, 5 };
    int n = s->type == CS_FLAME ? 1 : s->count;
    if (s->type == CS_PROJECTILE && s->rain > 0 && s->rainSeconds > 0 && !thrown)
    {
        CpRainCall(owner, s, own);
        return;
    }
    CsDealing dealing(s.get());
    if (s->type == CS_PULSE)
    {
        CsBurst(owner, s, Center(owner), dir, nullptr, own);
        return;
    }
    if (s->type == CS_SLASH)
    {
        bool was = g_cgOwnDamage;
        g_cgOwnDamage = own || was;
        CsSlash(owner, *s, from, dir);
        g_cgOwnDamage = was;
        return;
    }
    if (s->type == CS_PROJECTILE && s->guard > 0)
    {
        CpGuardAgain(owner, s.get());
        for (int k = 0; k < n; k++)
            if (CsSpawn(owner, s, s->stay ? Origin(owner) - V3{ 0, 0, 30 } : from, V3{ 0, 0, 0 }, true, false))
                g_csObjects.back().slot = k;
        return;
    }
    for (int k = 0; k < n; k++)
    {
        TraceResult tr;
        if (s->type == CS_PROJECTILE && s->rain > 0 && !thrown)
        {
            // from the sky over a point around the shooter, or from the ceiling; not all at the same time
            float a = 6.2832f * SgRand(0, 1), far_ = s->rain * sqrtf(SgRand(0.02f, 1));
            V3 out = from + V3{ cosf(a) * far_, sinf(a) * far_, 0 };
            Trace(from, out, owner, 1, tr);
            V3 over = tr.flFraction < 1.0f ? from + (out - from) * (tr.flFraction * 0.9f) : out;
            Trace(over, over + V3{ 0, 0, 600 }, owner, 1, tr);
            if (s->ground) // (its model is what falls)
            {
                CsSpawn(owner, s, over, V3{ 0, 0, 0 }, own, false);
                continue;
            }
            V3 top = Vec(tr.vecEndPos) - V3{ 0, 0, 12 };
            CsSpawn(owner, s, top.z > over.z ? top : over, V3{ 0, 0, -s->speed * SgRand(0.35f, 1) }, own, false);
            continue;
        }
        if (!own && !thrown && !k)
            VsOwnShot(owner, s->spread); // crosshair_spread.inl
        if (s->type == CS_PROJECTILE && s->low && !thrown)
        {
            float len = sqrtf(dir.x * dir.x + dir.y * dir.y);
            V3 d = len > 0.01f ? V3{ dir.x / len, dir.y / len, 0 } : V3{ 1, 0, 0 };
            CsSpawn(owner, s, Origin(owner) - V3{ 0, 0, 12 }, d * s->speed, own, false);
            continue;
        }
        if (s->type == CS_PROJECTILE)
        {
            V3 d = CsSpread(dir, s->spread);
            V3 vel = thrown ? *thrown : d * s->speed + V3{ 0, 0, s->lift };
            if (!thrown && !Trace(from, muzzle, owner, 0, tr)) // a wall in the gun's face
                CsSpawn(owner, s, from, vel, own, false);
            else
                CsSpawn(owner, s, muzzle, vel, own, false);
            continue;
        }
        if (s->type == CS_BEAM)
        {
            V3 d = CsSpread(dir, s->spread), at = from, end = from + d * s->range;
            void* skip = owner;
            bool was = g_cgOwnDamage;
            for (int left = s->pierce; left >= 0; left--)
            {
                Trace(at, from + d * s->range, skip, 0, tr);
                end = Vec(tr.vecEndPos);
                void* hit = tr.flFraction < 1.0f ? tr.pHit : nullptr;
                if (s->radius > 0 && g_TraceHull && (!hit || !(F<int>(Vars(hit), EV_FLAGS) & (FL_CLIENT | FL_MONSTER))))
                { // a line that just misses somebody went off far behind them, and they took nothing (#392): a thick one stops at them
                    float a[3] = { from.x, from.y, from.z }, b[3] = { end.x, end.y, end.z };
                    TraceResult wide;
                    memset(&wide, 0, sizeof(wide));
                    g_TraceHull(a, b, 0, 3 /* head_hull */, owner, &wide);
                    void* o = wide.pHit;
                    if (wide.flFraction < 1 && o && *(int*)o == 0 && PrivateOf(o) && (F<int>(Vars(o), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)) && Alive(o) && SfEnemy(o, owner))
                        end = Vec(wide.vecEndPos);
                }
                if (s->radius > 0 || !hit)
                    break;
                g_cgOwnDamage = own || was;
                CsTouch(owner, hit, *s, from);
                CsHurt(owner, hit, *s);
                g_cgOwnDamage = was;
                if (!(F<int>(Vars(hit), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)))
                {
                    CsWallMark(*s, end, d, hit);
                    break;
                }
                at = end + d * 2.0f;
                skip = hit;
            }
            if (s->radius > 0)
                CsBurst(owner, s, end - d * 8.0f, d, nullptr, own);
            if (s->visible && s->width > 0) // (a brighter one inside)
            {
                int core[3];
                for (int c = 0; c < 3; c++)
                    core[c] = s->color[c] + (255 - s->color[c]) * 6 / 10;
                CgLine(muzzle, end, s->color, s->width, s->lineSeconds);
                CgLine(muzzle, end, core, (std::max)(1, s->width / 3), s->lineSeconds);
            }
            else if (s->visible)
                Beam(muzzle, end, s->color[0], s->color[1], s->color[2], 2);
            continue;
        }
        // the flame: whoever is in the cone, and in sight
        bool was = g_cgOwnDamage;
        g_cgOwnDamage = own || was;
        float cone = cosf((std::max)(4.0f, s->spread) / RAD);
        std::vector<void*> burnt;
        ForEntitiesNear(from, s->range, [&](void* e) {
            if (!SfEnemy(e, owner))
                return;
            V3 to = Center(e) - from;
            float d = Len(to);
            if (d > s->range || (d > 40 && (to.x * dir.x + to.y * dir.y + to.z * dir.z) / d < cone))
                return;
            TraceResult t;
            if (Trace(from, Center(e), owner, 0, t) || t.pHit == e)
                burnt.push_back(e);
        });
        for (void* e : burnt)
        {
            CsTouch(owner, e, *s, from);
            CsHurt(owner, e, *s);
        }
        if (!Trace(from, from + dir * s->range, owner, 0, tr) && tr.pHit &&
            !(F<int>(Vars(tr.pHit), EV_FLAGS) & (FL_CLIENT | FL_MONSTER)))
            CsHurt(owner, tr.pHit, *s); // a crate, a door...
        g_cgOwnDamage = was;
        if (s->flame && !own)
        {
            PlaybackEventFn play = *(PlaybackEventFn*)(MP_PLAYBACK_EVENT + g_mpDelta);
            const float* zero = (const float*)(MP_VEC3_ORIGIN + g_mpDelta);
            if (play) // (flags 0: to its owner too, whose client plays nothing by itself)
                play(0, owner, s->flame, 0.0f, zero, zero, 0, 0, 0, 0, 0, 0);
            continue;
        }
        float reach = (std::max)(30.0f, s->range * tr.flFraction);
        CsSpawn(owner, s, muzzle, CsSpread(dir, s->spread * 0.4f) * (reach / 0.45f), own, true);
    }
}

// one projectile, one frame; false when it's gone
static bool CsObjectFrame(CsObject& o, float now, float dt)
{
    if (!CsThere(o))
        return false;
    unsigned char* v = Vars(o.edict);
    const CsShot& s = *o.shot;
    if ((!SgOwnerOk(o.owner) && !(o.owner && *(int*)o.owner == 0 && CsMonster(o.owner))) || PrivateOf(o.owner) != o.ownerPriv || now < o.born - 1.0f) // whoever fired it left
    {
        SgKill(o.edict);
        return false;
    }
    float age = now - o.born;
    if (s.sprite && s.frames > 1)
        F<float>(v, SF_EV_FRAME) = o.puff ? (std::min)(s.frames - 1.0f, age / 0.45f * s.frames) : fmodf(age * 15.0f, (float)s.frames);
    if (o.puff)
    {
        F<float>(v, SF_EV_SCALE) = (0.25f + age * 2.2f) * s.scale;
        if (now >= o.fuse)
            SgKill(o.edict);
        return now < o.fuse;
    }
    if (s.guard > 0)
        return CpGuardFrame(o, now);
    V3 cur = Origin(o.edict);
    float* fv = (float*)(v + EV_VELOCITY);
    V3 vel = Vec(fv), dir = vel * (1.0f / (std::max)(1.0f, Len(vel)));
    auto end = [&](V3 at, void* hit) {
        CsShotPtr shot = o.shot; // (the split adds to the list this one is in)
        void *owner = o.owner, *edict = o.edict;
        bool own = o.own;
        if (shot->through) // (everyone in its way was hit already)
        {
            float p[3] = { at.x, at.y, at.z };
            CsBlastSprite(*shot, p);
            CsBoomSound(at, shot->explodeSounds);
            SgKill(edict);
            return false;
        }
        SgKill(edict);
        CsBurst(owner, shot, at, dir, hit, own);
        return false;
    };
    if (!o.resting && Len(cur - o.pos) > 0.1f)
    {
        TraceResult tr;
        if (s.through)
            CpThrough(o, cur, dir);
        Trace(o.pos, cur, o.owner, s.through ? 1 : 0, tr);
        if (tr.flFraction < 1.0f || tr.fStartSolid)
        {
            V3 hit = Vec(tr.vecEndPos), n = Vec(tr.vecPlaneNormal);
            bool enemy = SgEnemyHit(tr.pHit, o.owner);
            bool wall = !tr.fStartSolid && Len(n) > 0.5f;
            if (enemy || !wall || (s.bounce <= 0 && !s.stick))
                return end(hit - dir * 8.0f, tr.pHit);
            float d = vel.x * n.x + vel.y * n.y + vel.z * n.z;
            vel = (vel - n * (2.0f * d)) * s.bounce;
            cur = hit + n * 2.0f;
            float at[3] = { cur.x, cur.y, cur.z };
            ((SgSetOriginFn)(SG_UTIL_SETORIGIN + g_mpDelta))(v, at);
            if (s.stick || (n.z > 0.7f && Len(vel) < 60.0f))
            {
                o.resting = true;
                vel = { 0, 0, 0 };
                float* av = (float*)(v + SG_EV_AVELOCITY);
                av[0] = av[1] = av[2] = 0;
                ((float*)(v + EV_ANGLES))[0] = 0;
            }
            else if (Len(vel) > 80.0f)
                CwSound(o.edict, s.bounceSounds);
        }
    }
    if (s.delay > 0 && age >= s.delay && !o.went)
    {
        o.went = true;
        CsShotPtr shot = o.shot;
        CsBurst(o.owner, shot, cur + V3{ 0, 0, 4 }, V3{ 0, 0, -1 }, nullptr, o.own);
    }
    if (now >= o.fuse && o.went)
    {
        SgKill(o.edict);
        return false;
    }
    if (now >= o.fuse)
        return end(cur + V3{ 0, 0, 4 }, nullptr);
    if (s.proximity > 0 && age > 0.6f && (o.resting || !s.stick))
    {
        bool near_ = false;
        ForEntitiesNear(cur, s.proximity, [&](void* e) { near_ |= SfEnemy(e, o.owner); });
        if (near_)
            return end(cur + V3{ 0, 0, 4 }, nullptr);
    }
    if (s.homing > 0 && !o.resting && Len(vel) > 1.0f)
    {
        if (!o.target || !SfEnemy(o.target, o.owner))
            o.target = SgHomingTarget(cur, dir, o.owner);
        V3 to = o.target ? Center(o.target) - cur : V3{ 0, 0, 0 };
        if (Len(to) > 1.0f)
        {
            float k = (std::min)(1.0f, s.homing * dt), speed = Len(vel);
            V3 d = dir * (1.0f - k) + to * (k / Len(to));
            vel = d * (speed / (std::max)(0.01f, Len(d)));
        }
    }
    if (!o.resting)
        vel.z -= SG_GRAVITY * s.gravity * dt;
    fv[0] = vel.x, fv[1] = vel.y, fv[2] = vel.z;
    if (s.spin <= 0 && !o.resting && Len(vel) > 1.0f)
        CsFace(v, vel);
    if (s.trail && !o.resting && now >= o.trailAt + 0.06f)
    {
        Beam(cur - vel * (std::min)(0.08f, age), cur, s.color[0], s.color[1], s.color[2], 4);
        o.trailAt = now;
    }
    o.pos = cur;
    return true;
}

static void CsFrame()
{
    static float last = 0;
    float now = Now(), dt = (std::max)(0.0f, (std::min)(0.1f, now - last));
    last = now;
    std::vector<CsObject> all;
    all.swap(g_csObjects); // (what a split adds goes into the empty list)
    std::vector<CsObject> still;
    for (auto& o : all)
        if (CsObjectFrame(o, now, dt))
            still.push_back(o);
    still.insert(still.end(), g_csObjects.begin(), g_csObjects.end());
    g_csObjects.swap(still);
    CpFrame();
    CfFrame(now);
}

static void SafeCsFrame()
{
    __try
    {
        CsFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_cgOwnDamage = false;
        g_csNow = nullptr;
        static int faults = 0;
        if (faults++ < 5)
            Log("custom shots: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}
