// ---------------------------------------------------------------- custom guns (mods)
// Guns of a mod's mod.json (custom_weapons.inl reads it), each riding on one of the classic guns, its "carrier". Unlike
// the knives, the game keeps firing, reloading and drawing: the view models made for Counter-Strike 1.6 have their
// animations in the same order as the game's own, so server and client play them by number as they are. What changes
// while a player holds the gun:
//   - the models (pev viewmodel and weaponmodel), put back when the choice is undone;
//   - the sound of the shots: client.dll plays the carrier's by name through the engine's event API (hw.dll's table,
//     its PlaySound at +4: entity, origin, channel, sample, volume, attenuation, flags, pitch), replaced by ours. On the
//     PC hosting the match only. The other sounds (magazine, bolt...) are events inside the view model;
//   - the damage (weapon_balance.inl calls CgOnDamage for each hit), the magazine (the weapon's vfunc 0x2e4, what the
//     reload fills up to), the time between shots (next primary +0x134, and its copy +0x138) and the recoil (punchangle);
//   - with a "shot" or an "altShot" (custom_shots.inl), what it fires: rockets, lasers, flames... Then botassist plays the
//     shots, the reload and the idle itself, by the animations' names, so any view model does. The carrier "hegrenade" keeps
//     the game's throw and only changes what flies;
//   - its "script": rules in mod.json (an event, conditions, actions), see mods/README.md. Data, not code: a mod can't run
//     anything of its own.
// A gun is an addition, never a change of the game's: what makes one is a mark on that weapon alone (g_cgTags, by its entity),
// put when it's bought (the buy menu, a weapon set, /guns) or given (cw_give). So an AK-105 and an AK-47 are two weapons: buying one
// with the other in hand drops it (the game sells no second weapon of the same in-game number, CgSwap), and a mod's gun stays what it
// is when it's dropped and somebody else picks it up. A weapon nobody bought as a mod's is the game's own.
// Untested in game (2026-12-20).
struct CgCarrier
{
    const char* name; // in mod.json
    const char* cls;  // the weapon's class
    int item, slot, group;
    const char* shots; // the client's sounds of a shot, between spaces
    const char* quiet; // and with the silencer on
    int weapon = 0;       // not a classic: its number in the match (custom_guns_game.inl), -1 until it's known
};
static const char* const g_cgGroups[] = { "Pistols", "Shotguns", "Submachine guns", "Rifles", "Sniper rifles", "Machine guns", "Grenades", "Special weapons" }; // (melee weapons and grenades of the game are in the last one)
static std::vector<CgCarrier> g_cgCarriers = {
    { "glock18", "weapon_glock18", 3, 2, 0, " glock18-1 glock18-2 ", "" },
    { "usp", "weapon_usp", 6, 2, 0, " usp_unsil-1 ", " usp1 usp2 " },
    { "p228", "weapon_p228", 2, 2, 0, " p228-1 ", "" },
    { "deagle", "weapon_deagle", 4, 2, 0, " deagle-1 deagle-2 ", "" },
    { "fiveseven", "weapon_fiveseven", 5, 2, 0, " fiveseven-1 ", "" },
    { "elite", "weapon_elite", 1, 2, 0, " elite_fire ", "" },
    { "m3", "weapon_m3", 7, 1, 1, " m3-1 ", "" },
    { "xm1014", "weapon_xm1014", 8, 1, 1, " xm1014-1 ", "" },
    { "tmp", "weapon_tmp", 9, 1, 2, " tmp-1 tmp-2 ", "" },
    { "mac10", "weapon_mac10", 10, 1, 2, " mac10-1 ", "" },
    { "p90", "weapon_p90", 11, 1, 2, " p90-1 ", "" },
    { "mp5", "weapon_mp5navy", 12, 1, 2, " mp5-1 mp5-2 ", "" },
    { "ump45", "weapon_ump45", 13, 1, 2, " ump45-1 ", "" },
    { "famas", "weapon_famas", 20, 1, 3, " famas-1 famas-2 ", "" },
    { "galil", "weapon_galil", 23, 1, 3, " galil-1 galil-2 ", "" },
    { "ak47", "weapon_ak47", 21, 1, 3, " ak47-1 ak47-2 ", "" },
    { "m4a1", "weapon_m4a1", 15, 1, 3, " m4a1_unsil-1 m4a1_unsil-2 ", " m4a1-1 " },
    { "aug", "weapon_aug", 16, 1, 3, " aug-1 ", "" },
    { "sg552", "weapon_sg552", 19, 1, 3, " sg552-1 sg552-2 ", "" },
    { "scout", "weapon_scout", 17, 1, 4, " scout_fire-1 ", "" },
    { "awp", "weapon_awp", 14, 1, 4, " awp1 ", "" },
    { "sg550", "weapon_sg550", 18, 1, 4, " sg550-1 ", "" },
    { "g3sg1", "weapon_g3sg1", 22, 1, 4, " g3sg1-1 ", "" },
    { "m249", "weapon_m249", 24, 1, 5, " m249-1 m249-2 ", "" },
    { "hegrenade", "weapon_hegrenade", 31, 4, 6, "", "" },
};
static int CgGameCarrier(const std::string& name); // custom_guns_game.inl: any other weapon of the game, after the classics
static const int CG_WPN_IN_RELOAD = 0x174, CG_WPN_ID = 0xe4, CG_VT_MAXCLIP = 0x2e4 / 4, CG_VT_MAXSPEED = 119, CG_IN_RELOAD = 0x2000;

// ---- definitions
enum CgEvent { CG_SHOOT, CG_HIT, CG_KILL, CG_RELOAD, CG_DRAW, CG_EVENTS };
static const char* const g_cgEventNames[] = { "shoot", "hit", "kill", "reload", "draw" };
enum CgDo { CGD_DAMAGE, CGD_EXPLODE, CGD_BURN, CGD_SLOW, CGD_PUSH, CGD_HEAL, CGD_ARMOR, CGD_AMMO, CGD_SPEED, CGD_SOUND, CGD_MESSAGE, CGD_ROUNDS, CGD_FIRE, CGD_HURT, CGD_BURST, CGD_KICK, CGD_LINE, CGD_COUNT };
static const char* const g_cgDoNames[] = { "damage", "explode", "burn", "slow", "push", "heal", "armor", "ammo", "speed", "sound", "message", "rounds", "fire", "hurt", "burst", "kick", "line" };

struct CgAction
{
    int what = 0;
    float amount = 0, radius = 0, seconds = 0, every = 0, max = 0, percent = 0, allies = 0;
    bool noAttack = false; // "slow"
    bool bleed = false;    // "burn": seen as blood ("blood")
    float up = 0, kick[4] = {}; // "push": and up; "kick": the camera's least and most, up and to the side
    int color[3] = { 255, 255, 255 }, width = 8; // "line"
    float to = -1, head = 1; // "damage": this much instead of a part more, and times that in the head
    CsShotPtr shot; // "fire", "burst"
    std::vector<std::string> sounds;
    std::string text;
};
struct CgRule
{
    int on = 0, every = 1, clipBelow = -1;
    float chance = 100, cooldown = 0;
    int target = 0; // 1 zombies, 2 humans
    int rage = -1;  // 1: only while a special's "rage" lasts, 0: only without it
    int stage = -1; // only with the scope this charged: 0-3, on the AWP Elven Ranger (buffawp)
    int modes = 0;  // only in these (CgModes)
    int aimed = -1; // 1: only whoever is in the middle of the screen, 0: only the others
    int zoom = -1;  // 1 only looking through the scope, 0 only without it
    int head = -1;  // 1: only in the head, 0: only elsewhere
    float healthAbove = 0; // only with more than this part of the health, %
    int button = -1; // only this one's shots: 0 left, 1 right, 2 the special
    std::vector<CgAction> actions;
};
struct CgDef
{
    CwDef base; // id, name, mod, maps, models (custom_weapons.inl)
    int carrier = 0, magazine = 0;
    bool held = false; // a grenade that isn't thrown: CgIsThrown
    float balancedDamage = -1; // instead of zombieDamage with the room's weapon balance on (-1: the balance decides)
    float damage = 1, zombieDamage = 1, rate = 1, recoil = 1;
    float scenarioDamage = -1; // instead of zombieDamage in the scenarios
    std::vector<std::string> fire, quiet;
    std::vector<CgRule> rules;
    CsShotPtr shot[3]; // custom_shots.inl: what the left and the right button fire, instead of the game's bullets, and the "special": the reload key, or both buttons
    float reloadTime = 0, refill = 0, recharge = 0; // refill: seconds for each bullet that comes back by itself; recharge: for each grenade
    int price = 0;                   // in a match (0: its carrier's): item_prices.inl
    bool endless = false;            // "endlessInScenario": the ammunition carried doesn't run out there
    int carry = 1, reserve = 0; // reserve: the most ammunition it takes apart from its magazine (guns on the M249, which has 200)
    int grenadesAtStart = 1;
    std::vector<std::pair<int, float>> settings; // numbers of the carrier's own table (custom_guns_game.inl), by their offset
    bool crosshair = false; // a sniper rifle with one, without its scope (unscoped_crosshair.inl)
    float killRecharge = 0, speed = 0, drawTime = 0; // speed: the player's with it in hand; drawTime: until its first shot
    CsShotPtr aura;                // custom_effects.inl
    CsShotPtr scope;               // custom_guns_scope.inl: instead of what its carrier fires through the scope, with more than this part of the health
    float scopeAbove = 0;
    int magazines = 0;             // ...or as many of these, on a special weapon whose magazine isn't known until it's in hand
    int reserveOwn = 0;            // the most its carrier takes (0: the M249, counted in CgShotFrame)
    std::vector<CfGauge> gauges;
    std::string reloadName, world; // world: its model on the ground
    std::string icons[2];          // of its bullets and of its second ammunition (custom_guns_ammo.inl)
    int reloadAnim = -1;
};
static std::vector<CgDef> g_cgDefs;
static int g_cgWant = -1; // the gun a purchase of ours is for (mod_items.inl): one that isn't an item

// the weapons that are a mod's, by their entity. "": one of the game's, looked at already
struct CgTag
{
    int serial = 0;
    std::string id;
    bool filled = false;  // its first magazine was made ours
    bool stocked = false; // and what it takes besides (custom_guns_scope.inl)
    int reserve = 0;      // how much that is, when it goes by the magazine of one of the game's special weapons
    int rounds = -1;      // what's left of its altShot's "rounds" (-1: none counted yet)
    float roundAt = 0;    // when there's one more
    int second = -1;      // the special's own (CgTwoPools)
    float secondAt = 0;
    int owner = 0;        // who those were filled for, and in which life
    float life = 0;
    void* box = nullptr;  // the box on the ground whose model was set
    std::string view, third; // on a weapon of the game's that isn't a classic: the models ours take the place of
};
static std::unordered_map<void*, CgTag> g_cgTags;

struct CgPlayer
{
    std::string name;                // who this is
    int def = -1;                    // the custom gun in hand now
    bool alive = false;
    float aliveAt = -100;
    void* weapon = nullptr;
    int clip = -1, reload = 0;
    int stage = 0; // how charged the scope was, the last frame
    float punch[3] = {};
    std::string ownView, ownPlayer, ownHold; // the carrier's models and pose, as the game set them
    std::map<const CgRule*, int> count;
    std::map<const CgRule*, float> last;
    float nextShot[3] = {}, reloadEnd = 0, idleAt = 0, refillAt = 0; // a gun with its own shots
    int shots = 0, buttons = 0;
    int rageDef = -1;                // whose "rage" is on, and the weapon (custom_guns_scope.inl)
    void* rageWeapon = nullptr;
    int raw = 0;                     // the buttons as they were pressed (custom_guns_game.inl, CgTakeButton), and when
    float rawAt = -100;
    int reserve = -1;                // the ammunition carried, the last frame
    int flaming = -1;                // the button whose flame is burning, and when its sound starts again
    float flameSound = 0;
    int looped = -1;                 // the button whose flame's animation was started
    float again = 0, againFor = 1, rightAt = 0, auraAt = 0; // custom_effects.inl: until when the next special costs less, of how long...
    std::vector<std::pair<float, int>> after; // animations still to come
    const char *holdWant = nullptr, *holdLoop = nullptr; // its sound meanwhile: the one it should have, the one that plays
    float holdSeconds = 0, holdLoopAt = 0;
    bool holding = false;            // the "hold" has begun
    float holdAt = 0;                // a grenade with its pin out: when its "hold" is played (again)
    int grenade = -1;                // the one that comes back (custom_powers.inl), and when
    float grenadeAt = 0;
    bool menu = false;
    int group = -1, page = 0;
};
static CgPlayer g_cgPlayers[65];
struct CgLater // an action waiting for the frame: none runs inside the game's own damage code
{
    CgAction a;
    int by = 0, serial = 0;
    void* victim = nullptr;
    V3 at = { 0, 0, 0 };
};
static std::vector<CgLater> g_cgLater;
struct CgFire
{
    int by = 0, serial = 0;
    void* victim = nullptr;
    float damage = 0, every = 1, next = 0, end = 0;
    bool bleed = false;
};
static std::vector<CgFire> g_cgFires;
std::unordered_map<int, std::wstring> g_cgHudNames; // by the client's weapon id: this PC's player's guns

static int CgCarrierOf(const std::string& name)
{
    std::string n = name;
    for (auto& c : n)
        c = (char)tolower((unsigned char)c);
    if (!n.compare(0, 7, "weapon_"))
        n.erase(0, 7);
    if (n == "mp5navy")
        n = "mp5";
    if (n == "grenade")
        n = "hegrenade";
    for (size_t i = 0; i < g_cgCarriers.size(); i++)
        if (n == g_cgCarriers[i].name)
            return (int)i;
    return n == "knife" ? -1 : CgGameCarrier(n);
}

static float CgNum(const Jv* j, const char* key, float def, float lo, float hi)
{
    return j ? (std::max)(lo, (std::min)(hi, (float)j->num(key, def))) : def;
}

static int CgWord(const std::string& s, const char* const* names, int n)
{
    for (int i = 0; i < n; i++)
        if (!_stricmp(s.c_str(), names[i]))
            return i;
    return -1;
}

static void CgReadScript(const Jv* list, CgDef& g)
{
    if (!list || list->t != Jv::ARR)
        return;
    for (auto& j : list->a)
    {
        if (g.rules.size() >= 32 || j.t != Jv::OBJ)
            continue;
        CgRule r;
        r.on = CgWord(j.str("on"), g_cgEventNames, CG_EVENTS);
        if (r.on < 0)
        {
            Log("custom guns: '%s': a script rule has on: \"%s\" (shoot, hit, kill, reload or draw): left out", g.base.id.c_str(),
                j.str("on").c_str());
            continue;
        }
        r.chance = CgNum(&j, "chance", 100, 0, 100);
        r.every = (int)CgNum(&j, "every", 1, 1, 1000);
        r.cooldown = CgNum(&j, "cooldown", 0, 0, 600);
        if (const Jv* z = j.get("zoom"))
            r.zoom = z->t == Jv::BOOL ? CsFlag(j, "zoom", false) : -1;
        r.healthAbove = CgNum(&j, "healthAbove", 0, 0, 100);
        r.stage = (int)CgNum(&j, "stage", -1, -1, 3);
        r.modes = CgModes(j.get("mode"));
        if (const Jv* z = j.get("rage"))
            r.rage = z->t == Jv::BOOL ? CsFlag(j, "rage", false) : -1;
        if (const Jv* z = j.get("head"))
            r.head = z->t == Jv::BOOL ? CsFlag(j, "head", false) : -1;
        if (const Jv* z = j.get("aimed"))
            r.aimed = z->t == Jv::BOOL ? CsFlag(j, "aimed", false) : -1;
        r.clipBelow = (int)CgNum(&j, "clipBelow", -1, -1, 1000);
        std::string target = j.str("target"), button = j.str("button");
        r.button = !_stricmp(button.c_str(), "left") ? 0 : !_stricmp(button.c_str(), "right") ? 1 : !_stricmp(button.c_str(), "special") ? 2 : -1;
        r.target = !_stricmp(target.c_str(), "zombie") ? 1 : !_stricmp(target.c_str(), "human") ? 2 : 0;
        const Jv* acts = j.get("do");
        if (acts && acts->t == Jv::ARR)
            for (auto& x : acts->a)
            {
                CgAction a;
                a.what = CgWord(x.str("action"), g_cgDoNames, CGD_COUNT);
                if (a.what < 0 || r.actions.size() >= 8)
                {
                    Log("custom guns: '%s': action \"%s\" of its script left out (unknown, or more than 8)", g.base.id.c_str(),
                        x.str("action").c_str());
                    continue;
                }
                a.amount = CgNum(&x, "amount", a.what == CGD_DAMAGE ? 1.0f : 0.0f, -5000, a.what == CGD_BURN ? 30000.0f : 5000.0f);
                a.radius = CgNum(&x, "radius", 120, 0, 600);
                a.seconds = CgNum(&x, "seconds", 1, 0, 30);
                a.every = CgNum(&x, "every", 0.5f, 0.1f, 10);
                a.max = CgNum(&x, "max", 100, 1, 100000);
                a.sounds = CwStrings(x.get("file"));
                a.text = Utf8Cut(x.str("text"), 120);
                a.percent = CgNum(&x, "percent", 0, 0, 100);
                a.allies = CgNum(&x, "allies", 0, 0, 1000);
                a.to = CgNum(&x, "to", -1, -1, 100000);
                a.noAttack = CsFlag(x, "noAttack", false);
                a.bleed = CsFlag(x, "blood", false);
                a.width = (int)CgNum(&x, "width", 8, 1, 100);
                if (a.what == CGD_PUSH)
                    a.up = CgNum(&x, "up", 0, 0, 2000);
                for (int k = 0; k < 4; k++)
                {
                    const Jv* l = x.get(k < 2 ? "up" : "side");
                    if (a.what == CGD_KICK && l && l->t == Jv::ARR && l->a.size() == 2)
                        a.kick[k] = (float)(std::max)(-30.0, (std::min)(30.0, l->a[k & 1].n));
                }
                if (const Jv* c = x.get("color"))
                    for (int k = 0; k < 3 && c->t == Jv::ARR && c->a.size() == 3; k++)
                        a.color[k] = (std::max)(0, (std::min)(255, (int)c->a[k].n));
                a.head = CgNum(&x, "head", 1, 0, 20);
                if ((a.what == CGD_FIRE || a.what == CGD_BURST) && !(a.shot = CsRead(x.get("shot"), g.base.id, 0)))
                    continue;
                r.actions.push_back(a);
            }
        if (!r.actions.empty())
            g.rules.push_back(r);
    }
}

// a weapon of mod.json (custom_weapons.inl, CwLoadFile). False: its carrier isn't a gun
static bool CgRead(const Jv& w, const CwDef& d)
{
    int carrier = CgCarrierOf(d.carrier);
    if (carrier < 0)
        return false;
    CgDef g;
    g.base = d;
    g.carrier = carrier;
    g.fire = CwStrings(w.get("fireSounds"));
    g.quiet = CwStrings(w.get(w.get("scopeSounds") ? "scopeSounds" : "silencedSounds"));
    const Jv* s = w.get("gun");
    if (s && s->t != Jv::OBJ)
        s = nullptr;
    g.damage = CgNum(s, "damage", 1, 0, 20);
    g.zombieDamage = CgNum(s, "zombieDamage", 1, 0, 20);
    g.scenarioDamage = CgNum(s, "scenarioDamage", -1, -1, 100);
    g.balancedDamage = CgNum(s, "balancedDamage", -1, -1, 20);
    g.rate = CgNum(s, "rate", 1, 0.2f, 5);
    g.recoil = CgNum(s, "recoil", 1, 0, 3);
    g.magazine = (int)CgNum(s, "magazine", 0, 0, 250); // (a melee weapon or a grenade that's thrown has none: CgDrawn)
    CgReadScript(w.get("script"), g);
    g.shot[0] = CsRead(w.get("shot"), d.id, 0);
    g.shot[1] = CsRead(w.get("altShot"), d.id, 0);
    g.shot[2] = CsRead(w.get("special"), d.id, 0);
    g.refill = CgNum(s, "refill", 0, 0, 60);
    g.recharge = CgNum(s, "recharge", 0, 0, 600);
    g.price = (int)CgNum(s, "price", 0, 0, 16000);
    g.endless = s && CsFlag(*s, "endlessInScenario", false); // (a grenade may have no "gun")
    // the ammunition it takes besides its magazine: "reserve", or "magazines" for as many magazines of it (Discord, 2026-12-31). On the
    // game's special weapons, what theirs take is asked with the weapon in hand (CgReserveOf)
    static const struct { const char* name; int most, clip; } TAKES[] = {
        { "glock18", 120, 20 }, { "usp", 100, 12 }, { "p228", 52, 13 }, { "deagle", 35, 7 }, { "fiveseven", 100, 20 }, { "elite", 120, 30 },
        { "m3", 32, 8 }, { "xm1014", 32, 7 }, { "tmp", 120, 30 }, { "mac10", 100, 30 }, { "p90", 100, 50 }, { "mp5", 120, 30 }, { "ump45", 100, 25 },
        { "famas", 90, 25 }, { "galil", 90, 35 }, { "ak47", 90, 30 }, { "m4a1", 90, 30 }, { "aug", 90, 30 }, { "sg552", 90, 30 },
        { "scout", 90, 10 }, { "awp", 30, 10 }, { "sg550", 90, 30 }, { "g3sg1", 90, 20 }, { "buffak", 270, 50 }, { "m249", 0, 100 } };
    for (auto& t : TAKES)
        if (!strcmp(g_cgCarriers[carrier].name, t.name))
        {
            g.reserveOwn = t.most;
            g.reserve = (int)CgNum(s, "reserve", 0, 0, 999);
            if (int n = (int)CgNum(s, "magazines", 0, 0, 99))
                g.reserve = (std::min)(999, n * (g.magazine > 0 ? g.magazine : t.clip));
        }
    if (g_cgCarriers[carrier].weapon && g_cgCarriers[carrier].slot <= 2 && !g.reserveOwn)
    {
        g.reserve = (int)CgNum(s, "reserve", 0, 0, 999);
        g.magazines = (int)CgNum(s, "magazines", 0, 0, 99);
        if (g.magazines > 0 && g.magazine > 0)
            g.reserve = (std::min)(999, g.magazines * g.magazine);
    }
    if (const Jv* scope = w.get("scopeShot"))
    {
        g.scope = CsRead(scope, d.id, 0);
        g.scopeAbove = CgNum(scope, "healthAbove", 0, 0, 100);
        if (g.scope && (strcmp(g_cgCarriers[carrier].name, "buffak") || (g.scope->type != CS_BEAM && g.scope->type != CS_PULSE)))
        {
            Log("custom guns: '%s': a \"scopeShot\" is a beam or a burst of a gun on the AK-47 Paladin (buffak): left out", d.id.c_str());
            g.scope = nullptr;
        }
    }
    g.carry = (int)CgNum(s, "carry", 1, 1, 10);
    g.grenadesAtStart = (int)CgNum(s, "start", 1, 1, 10);
    if (const Jv* own = s ? s->get("settings") : nullptr)
        for (auto& kv : own->o)
        {
            char* end = nullptr;
            long at = strtol(kv.first.c_str(), &end, 16);
            if (kv.second.t != Jv::NUM || !end || *end || at < 0x38 || at > 0x4000 || at % 56)
                Log("custom guns: '%s': \"settings\": '%s' isn't the place of a number: left out", d.id.c_str(), kv.first.c_str());
            else
                g.settings.push_back({ (int)at, (float)kv.second.n });
        }
    g.killRecharge = CgNum(s, "killRecharge", 0, 0, 600);
    g.speed = CgNum(s, "speed", 0, 0, 500);
    g.drawTime = CgNum(s, "drawTime", 0, 0, 5);
    g.crosshair = s && CsFlag(*s, "crosshair", false);
    g.aura = CsRead(w.get("aura"), d.id, 0);
    CfReadGauges(w.get("gauges"), g.gauges);
    if (g_cgCarriers[carrier].weapon && g.shot[0])
    {
        Log("custom guns: '%s': \"shot\" is for the classic carriers only (\"altShot\" isn't): its left button does what the %s's does", d.id.c_str(), g_cgCarriers[carrier].name);
        g.shot[0] = nullptr;
    }
    if (g_cgCarriers[carrier].slot == 4)
    {
        g.held = s && CsFlag(*s, "held", false) && !g_cgCarriers[carrier].weapon && (g.shot[0] || g.shot[1] || g.shot[2]);
        g.magazine = g.held ? (std::max)(1, g.magazine) : 0;
    }
    g.reloadTime = CgNum(s, "reloadTime", 0, 0, 20);
    for (int k = 0; k < 3; k++)
        if (CsShot* shot = g.shot[k].get())
        {
            static const int kinds[] = { 1, 2, 3, 4, 4, 5, 0, 0, 0, 0 };
            const CgCarrier& c = g_cgCarriers[carrier];
            float hit = (shot->zombieDamage >= 0 ? shot->zombieDamage : shot->damage) * (shot->exact ? 1.0f : g.damage * g.zombieDamage) * shot->count;
            int left = k && shot->rounds ? shot->rounds / shot->cost : g.magazine ? g.magazine / (std::max)(1, shot->ammo) : 30;
            shot->group = kinds[c.group] ? kinds[c.group] * 10 + (shot->rate >= 0.35f ? 1 : 0) : 0;
            shot->dps = hit / (shot->rate + (left > 1 ? 0 : g.reloadTime > 0 ? g.reloadTime : 2.5f));
            shot->fixed |= g.balancedDamage >= 0;
            if (!k)
                shot->rounds = 0; // (the left button's are its magazine)
        }
    g.world = w.str("worldModel");
    for (auto& ch : g.world)
        ch = ch == '\\' ? '/' : ch;
    std::vector<std::string> reload = CwStrings(w.get("reload"));
    g.reloadName = reload.empty() ? "" : reload[0];
    for (auto& old : g_cgDefs)
        if (old.base.id == g.base.id)
        {
            Log("custom guns: '%s' of %s replaces the one of %s", g.base.id.c_str(), g.base.mod.c_str(), old.base.mod.c_str());
            old = g;
            return true;
        }
    g_cgDefs.push_back(g);
    return true;
}

// the shot whose "rounds" are the gun's second ammunition: the right button's, or the special's
static const CsShot* CgPool(const CgDef& g)
{
    return g.shot[1] && g.shot[1]->rounds ? g.shot[1].get() : g.shot[2] && g.shot[2]->rounds ? g.shot[2].get() : nullptr;
}

// the special carries its own when both have "rounds"
static bool CgTwoPools(const CgDef& g)
{
    return g.shot[1] && g.shot[1]->rounds && g.shot[2] && g.shot[2]->rounds;
}

static int& CgRounds(const CgDef& g, CgTag& t, int k)
{
    return k == 2 && CgTwoPools(g) ? t.second : t.rounds;
}

static std::vector<CsShotPtr*> CgShots(CgDef& g) // and its script's
{
    std::vector<CsShotPtr*> out = { &g.shot[0], &g.shot[1], &g.shot[2], &g.aura, &g.scope };
    for (auto& r : g.rules)
        for (auto& a : r.actions)
            if (a.shot)
                out.push_back(&a.shot);
    return out;
}

static int CgFind(const std::string& id)
{
    for (size_t i = 0; i < g_cgDefs.size(); i++)
        if (!_stricmp(g_cgDefs[i].base.id.c_str(), id.c_str()))
            return (int)i;
    return -1;
}

static bool CgOn()
{
    return !g_cgDefs.empty();
}

// the mods are read again: nothing may keep pointing into the old list
static void CgClear()
{
    g_cgDefs.clear();
    g_cgLater.clear();
    g_cgFires.clear();
    for (auto& p : g_cgPlayers)
        p = CgPlayer();
}

static std::vector<std::vector<std::string>*> CgSounds(CgDef& g)
{
    std::vector<std::vector<std::string>*> out = { &g.fire, &g.quiet };
    for (auto& r : g.rules)
        for (auto& a : r.actions)
            out.push_back(&a.sounds);
    return out;
}

// the animations of a gun that fires its own shots, by their names in the view model
static int CgAnimLike(const CwDef& d, const char* a, const char* b)
{
    int found = -1;
    for (size_t k = 0; k < d.seqName.size(); k++)
    {
        std::string n = d.seqName[k];
        for (auto& c : n)
            c = (char)tolower((unsigned char)c);
        if ((n.find(a) == std::string::npos && (!b || n.find(b) == std::string::npos)) || n.find("empty") != std::string::npos)
            continue;
        if (n.find("unsil") != std::string::npos) // (the M4A1's and the USP's: the ones without silencer)
            return (int)k;
        if (found < 0)
            found = (int)k;
    }
    return found;
}

static void CgReadAnims(CgDef& g)
{
    CwDef& d = g.base;
    CwReadSequences(d);
    d.idle = d.idleName.empty() ? CgAnimLike(d, "idle", nullptr) : CwSequence(d, d.idleName);
    d.draw = d.drawName.empty() ? CgAnimLike(d, "draw", "deploy") : CwSequence(d, d.drawName);
    g.reloadAnim = g.reloadName.empty() ? CgAnimLike(d, "reload", nullptr) : CwSequence(d, g.reloadName);
    for (CsShotPtr* at : CgShots(g))
    {
        CsShot* shot = at->get();
        if (!shot)
            continue;
        bool button = at >= g.shot && at < g.shot + 3; // (the script's and the aura's have an animation only if they say so)
        shot->anims.clear();
        for (auto& n : shot->animations)
            shot->anims.push_back(CwSequence(d, n));
        if (shot->anims.empty() && button)
            shot->anims.push_back(CgAnimLike(d, "shoot", "fire"));
        shot->startAnim = shot->startName.empty() ? -1 : CwSequence(d, shot->startName);
        shot->endAnim = !shot->endName.empty() ? CwSequence(d, shot->endName) : shot->type == CS_FLAME ? CgAnimLike(d, "shoot_end", "end_shoot") : -1;
        for (auto& x : shot->after)
            x.anim = CwSequence(d, x.name);
    }
    Log("custom guns: '%s': its own shots (animations: idle %d, draw %d, reload %d, shoot %d)", d.id.c_str(), d.idle, d.draw,
        g.reloadAnim, g.shot[0] || g.shot[1] || g.shot[2] ? (g.shot[0] ? g.shot[0] : g.shot[1] ? g.shot[1] : g.shot[2])->anims[0] : -1);
}

static bool CgGameReady(const CgDef& g); // custom_guns_game.inl
// again: the same map's precache once more (custom_weapons.inl, CwPrecache): the same names only
static void CgPrecache(PrecacheFn model, PrecacheFn sound, const char* map, bool again)
{
    int ready = 0;
    if (!again)
        g_cgTags.clear(); // (a new map: no weapon of the last one is left)
    for (auto& g : g_cgDefs)
    {
        CwDef& d = g.base;
        if (!again)
        {
            d.ready = false;
            if (!map || !CwMapMatches(d, map))
                continue;
            if (!CgGameReady(g))
                continue;
            if (!GameFileExists(d.viewModel.c_str()))
            {
                Log("custom guns: '%s' (%s): %s isn't in the game's files: not on this map", d.id.c_str(), d.mod.c_str(),
                    d.viewModel.c_str());
                continue;
            }
            if (!d.playerModel.empty() && !GameFileExists(d.playerModel.c_str()))
            {
                Log("custom guns: '%s': %s isn't in the game's files (others see the %s)", d.id.c_str(), d.playerModel.c_str(),
                    d.carrier.c_str());
                d.playerModel.clear();
            }
            if (!g.world.empty() && !GameFileExists(g.world.c_str()))
            {
                Log("custom guns: '%s': %s isn't in the game's files (on the ground it looks like the %s)", d.id.c_str(), g.world.c_str(),
                    d.carrier.c_str());
                g.world.clear();
            }
            for (int k = 0; k < 2; k++)
            {
                g.icons[k] = std::string("sprites/csnzmods/a") + (k ? "2_" : "1_") + d.id + ".spr";
                if (!GameFileExists(g.icons[k].c_str()))
                    g.icons[k].clear();
            }
            if (d.playerModel.empty())
                d.playerModel = CwMade('p', d.id);
            if (g.world.empty())
                g.world = CwMade('w', d.id);
            if (g_cgCarriers[g.carrier].slot == 4 && g.shot[0] && !g.world.empty() && g.shot[0]->model == "models/w_hegrenade.mdl")
                g.shot[0]->model = g.world; // (what's thrown looks like what was in the hand)
            for (auto* list : CgSounds(g))
                for (size_t k = 0; k < list->size();)
                    if (GameFileExists(("sound/" + (*list)[k]).c_str()))
                        k++;
                    else
                    {
                        Log("custom guns: '%s': sound/%s isn't in the game's files", d.id.c_str(), (*list)[k].c_str());
                        list->erase(list->begin() + k);
                    }
            for (CsShotPtr* shot : CgShots(g))
                if (*shot && !CsPrecache(shot->get(), d.id, model, sound, true))
                    *shot = nullptr;
            if (g.shot[0] || g.shot[1] || g.shot[2])
                CgReadAnims(g);
            d.ready = true;
            ready++;
        }
        if (!d.ready)
            continue;
        model(CwIntern(d.viewModel));
        if (!d.playerModel.empty())
            model(CwIntern(d.playerModel));
        if (!g.world.empty())
            model(CwIntern(g.world));
        for (auto& m : d.extraModels)
            if (GameFileExists(m.c_str()))
                model(CwIntern(m));
        for (auto* list : CgSounds(g))
            for (auto& s : *list)
                sound(CwIntern(s));
        if (again)
            for (CsShotPtr* shot : CgShots(g))
                CsPrecache(shot->get(), d.id, model, sound, false);
    }
    if (!again && CgOn())
        Log("custom guns: %d defined, %d on %s", (int)g_cgDefs.size(), ready, map ? map : "?");
}

// ---- who holds what
static int CgSerial(void* edict)
{
    return edict && Readable((unsigned char*)edict + 4, 4) ? *(int*)((unsigned char*)edict + 4) : 0;
}

static void* CgEdict(unsigned char* weapon)
{
    unsigned char* pev = weapon && Readable(weapon + 8, 4) ? *(unsigned char**)(weapon + 8) : nullptr;
    return pev && Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
}

static CgTag* CgTagOf(void* edict)
{
    auto it = edict ? g_cgTags.find(edict) : g_cgTags.end();
    return it != g_cgTags.end() && it->second.serial == CgSerial(edict) ? &it->second : nullptr;
}

static void CgMark(unsigned char* weapon, const std::string& id)
{
    if (void* e = CgEdict(weapon))
    {
        CgTag t;
        t.serial = CgSerial(e);
        t.id = id;
        g_cgTags[e] = t;
    }
}

static int CgGameItemOf(unsigned char* weapon); // custom_guns_game.inl
// A grenade with "held" is never thrown (the Blackwater, a ship's anchor and its cannons, which Nexon's game carries with the
// grenades): it fires its "shot", its "altShot" and its "special" from the hand like a gun, and its "magazine" is its own
static bool CgIsThrown(const CgDef& g)
{
    return g_cgCarriers[g.carrier].slot == 4 && !g.held;
}

// whether a weapon is of a carrier's class (all the game's grenades are of one: the HE only)
static bool CgIsCarrier(unsigned char* weapon, int carrier)
{
    int number = g_cgCarriers[carrier].weapon; // (not a classic: by its number, or by its class as the rest)
    if (number && g_cgCarriers[carrier].slot >= 3)
        return CgGameItemOf(weapon) == g_cgCarriers[carrier].item; // (all the melee weapons have one number, and all the grenades)
    if (number > 0 && weapon && Readable(weapon + CG_WPN_ID, 4) && *(int*)(weapon + CG_WPN_ID) == number)
        return true;
    unsigned char* pev = weapon && Readable(weapon + 8, 4) ? *(unsigned char**)(weapon + 8) : nullptr;
    const char* cls = pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    return cls && !strcmp(cls, g_cgCarriers[carrier].cls) &&
        (g_cgCarriers[carrier].slot != 4 || (Readable(weapon + WPN_GREN_TYPE, 4) && *(int*)(weapon + WPN_GREN_TYPE) == GREN_HE));
}

// the custom gun that `weapon` is (-1: none)
static int CgDefOf(int i, unsigned char* weapon)
{
    if (i < 1 || i > 64 || !weapon || !CgOn())
        return -1;
    CgTag* t = CgTagOf(CgEdict(weapon));
    int d = t && !t->id.empty() ? CgFind(t->id) : -1;
    return d >= 0 && g_cgDefs[d].base.ready && CgIsCarrier(weapon, g_cgDefs[d].carrier) ? d : -1;
}

// what somebody carries of a carrier's class
static unsigned char* CgHeld(void* e, int carrier)
{
    unsigned char* p = e ? (unsigned char*)PrivateOf(e) : nullptr;
    unsigned char* w = p && Readable(p, 0x2170) ? ItemHandle(p + PLAYER_ITEMS + 16 * g_cgCarriers[carrier].slot) : nullptr;
    for (int n = 0; w && n < 16; n++, w = ItemHandle(w + ITEM_NEXT))
        if (CgIsCarrier(w, carrier))
            return w;
    return nullptr;
}

// Would the game sell that in-game weapon to this player now? What its own purchase asks (mp.dll 0x113eb3a0), before anything is
// dropped for it: the buy zone and time (0x114b2c10, which tells the player why not), the weapon, the money.
static const DWORD MP_CAN_BUY = 0x114b2c10, MP_CAN_HAVE = 0x114b2670, MP_MONEY_OF = 0x114b76d0;
static bool CgWouldSell(void* player, int weapon, bool* poor)
{
    typedef int(__fastcall * AskFn)(void* player, void* edx, int);
    typedef int(__fastcall * MoneyFn)(void* player, void* edx);
    typedef int(__fastcall * PriceFn)(void* rules, void* edx, void* player, int weapon);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec };
    *poor = false;
    __try
    {
        for (DWORD fn : { MP_CAN_BUY, MP_CAN_HAVE })
            if (!Readable((void*)(fn + g_mpDelta), 3) || memcmp((void*)(fn + g_mpDelta), code, 3))
                return false;
        void* rules = *(void**)(MP_GAMERULES + g_mpDelta);
        if (!rules || !(((AskFn)(MP_CAN_BUY + g_mpDelta))(player, nullptr, 1) & 0xff) ||
            !(((AskFn)(MP_CAN_HAVE + g_mpDelta))(player, nullptr, weapon) & 0xff))
            return false;
        if (((unsigned char*)player)[0x18b4]) // (a weapon set, or the mode gives it: free)
            return true;
        int price = (*(PriceFn*)(*(char**)rules + 0x400))(rules, nullptr, player, weapon);
        *poor = ((MoneyFn)(MP_MONEY_OF + g_mpDelta))(player, nullptr) < price;
        return !*poor;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// The game refuses a second weapon of the same in-game number ("you already own that weapon"), and a mod's gun has its carrier's. So
// the one carried is dropped first, as the game does with any other. False: it stays, and nothing is sold
static bool CgSwap(void* e, int carrier, int weapon)
{
    void* p = PrivateOf(e);
    bool poor = false;
    if (!p || g_dropFailLevel == g_nav.level)
        return false;
    if (!CgWouldSell(p, weapon, &poor))
    {
        if (poor)
            ShPrintAs(e, 3, "You don't have enough money.\n");
        return false;
    }
    if (!CallDropSlot(p, g_cgCarriers[carrier].slot))
        g_dropFailLevel = g_nav.level;
    return !CgHeld(e, carrier);
}

// what a reload fills up to: ours for a custom gun's holder
typedef int(__fastcall* CgMaxClipFn)(void* weapon, void* edx);
static std::unordered_map<void**, CgMaxClipFn> g_cgMaxClip; // by the class's vtable

static int CgMagazineOf(void* weapon)
{
    __try
    {
        unsigned char* p = *(unsigned char**)((unsigned char*)weapon + WPN_PLAYER);
        unsigned char* pev = p && Readable(p + 8, 4) ? *(unsigned char**)(p + 8) : nullptr;
        void* e = pev && Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        int d = e && !(F<int>(pev, EV_FLAGS) & FL_FAKECLIENT) ? CgDefOf(CwIndex(e), (unsigned char*)weapon) : -1;
        return d >= 0 ? g_cgDefs[d].magazine : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
}

static int __fastcall CgMaxClip(void* weapon, void* edx)
{
    int ours = CgMagazineOf(weapon);
    return ours > 0 ? ours : g_cgMaxClip[*(void***)weapon](weapon, edx);
}

// the class's own magazine; from here on its vfunc is ours
static int CgOwnMaxClip(unsigned char* weapon)
{
    void** vt = *(void***)weapon;
    auto it = g_cgMaxClip.find(vt);
    if (it == g_cgMaxClip.end())
    {
        if (!WbInMp(vt) || !Readable(vt + CG_VT_MAXCLIP, 4) || !WbInMp(vt[CG_VT_MAXCLIP]))
            return 0;
        it = g_cgMaxClip.emplace(vt, (CgMaxClipFn)vt[CG_VT_MAXCLIP]).first;
        DWORD old;
        VirtualProtect(vt + CG_VT_MAXCLIP, 4, PAGE_READWRITE, &old);
        vt[CG_VT_MAXCLIP] = (void*)CgMaxClip;
        VirtualProtect(vt + CG_VT_MAXCLIP, 4, old, &old);
    }
    return it->second(weapon, nullptr);
}

// ---- the script
static bool CgIsZombie(void* e)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    if (F<int>(Vars(e), EV_FLAGS) & FL_CLIENT)
        return p && Readable(p + 0x2166, 1) && p[0x2166];
    return (F<int>(Vars(e), EV_FLAGS) & FL_MONSTER) != 0;
}

// an event of player i's gun: the damage factor its rules give now, the rest kept for the frame
static const int CG_EV_FOV = 0x244;
static void* CgPerson(int i);
static bool CpRaging(int i); // custom_powers.inl
static const int CG_ELF_STAGE = 0x220; // int in weapon_buffawp: +1 each 0.8 s of scope, 0 again after a shot
static int CgStageOf(const CgDef& g, unsigned char* w)
{
    return !strcmp(g_cgCarriers[g.carrier].name, "buffawp") && w ? (std::max)(0, (std::min)(3, *(int*)(w + CG_ELF_STAGE))) : 0;
}

static void* CgAimed(void* e, int* group)
{
    TraceResult tr;
    Trace(Eye(e), Eye(e) + SfAim(e) * 8192.0f, e, 0, tr);
    if (group)
        *group = tr.iHitgroup;
    return tr.pHit;
}

static bool CgState(int i, const CgRule& r, const CgDef& g, void* victim) // of whoever holds it
{
    if ((r.modes && !(r.modes & CgModeNow())) || (r.rage >= 0 && CpRaging(i) != (r.rage == 1)))
        return false;
    void* e = CgPerson(i);
    if (!e)
        return false;
    // (a hit is told while it is fired, the shot when the charge is gone already)
    if (r.stage >= 0 && r.stage != (r.on == CG_SHOOT ? g_cgPlayers[i].stage : CgStageOf(g, ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ACTIVE_ITEM))))
        return false;
    if (r.head >= 0)
    {
        int group = 0;
        if ((victim && CgAimed(e, &group) == victim && group == 1) != (r.head == 1))
            return false;
    }
    if (r.aimed >= 0 && (victim && CgAimed(e, nullptr) == victim) != (r.aimed == 1))
        return false;
    float fov = F<float>(Vars(e), CG_EV_FOV), most = F<float>(Vars(e), WB_EV_MAX_HEALTH);
    if (r.zoom >= 0 && (fov > 0 && fov < 89) != (r.zoom == 1))
        return false;
    return r.healthAbove <= 0 || F<float>(Vars(e), EV_HEALTH) > (most < 1 ? 100 : most) * r.healthAbove / 100;
}

static bool CgScoped(void* e)
{
    float fov = F<float>(Vars(e), CG_EV_FOV);
    return fov > 0 && fov < 89;
}

#include "weapon_test.inl" // what the mods' weapons really do, in the log

static float g_cgHitDamage = 0; // of the hit whose rules run
static float CgHeadTimes(int i, void* victim, float head)
{
    void* e = CgPerson(i);
    if (head == 1 || !e || !victim)
        return 1;
    int group = 0;
    return CgAimed(e, &group) == victim && group == 1 ? head : 1;
}

// away: the gun isn't in their hands any more (what it fired before is still hitting): nothing happens to the one that is
static float CgRun(int i, int d, int event, void* victim, int clip, int button = -1, bool away = false)
{
    float factor = 1, now = Now();
    if (event == CG_HIT)
        for (int k = 0; k < 3; k++)
            if (g_csNow && g_cgDefs[d].shot[k] && (g_csNow == g_cgDefs[d].shot[k].get() || g_csNow == g_cgDefs[d].shot[k]->split.get()))
                button = k;
    CgPlayer& s = g_cgPlayers[i];
    if (event == CG_SHOOT)
        WtShot(i, d, button, CgPerson(i) && CgScoped(CgPerson(i)));
    for (auto& r : g_cgDefs[d].rules)
    {
        if (r.on != event)
            continue;
        if ((r.zoom >= 0 || r.healthAbove > 0 || r.stage >= 0 || r.modes || r.aimed >= 0 || r.rage >= 0 || r.head >= 0) && !CgState(i, r, g_cgDefs[d], victim))
            continue;
        if ( (r.button >= 0 && r.button != (std::max)(0, button)) || (r.target && (!victim || CgIsZombie(victim) != (r.target == 1))) || (r.clipBelow >= 0 && clip >= r.clipBelow))
            continue;
        auto last = s.last.find(&r);
        if (last != s.last.end() && now >= last->second && now < last->second + r.cooldown)
            continue;
        if (++s.count[&r] % r.every || (r.chance < 100 && rand() % 10000 >= r.chance * 100))
            continue;
        s.last[&r] = now;
        for (auto& a : r.actions)
        {
            if (a.what == CGD_DAMAGE)
            {
                factor = a.to >= 0 && g_cgHitDamage > 0 ? a.to * CgHeadTimes(i, victim, a.head) / g_cgHitDamage : factor * (std::max)(0.0f, a.amount);
                continue;
            }
            if (away && (a.what == CGD_AMMO || a.what == CGD_ROUNDS || a.what == CGD_KICK || a.what == CGD_LINE || a.what == CGD_FIRE))
                continue;
            if (g_cgLater.size() >= 256)
                break;
            CgLater l;
            l.a = a;
            l.by = i;
            l.victim = victim;
            l.serial = CgSerial(victim);
            if (victim)
                l.at = Origin(victim);
            g_cgLater.push_back(l);
        }
    }
    return factor;
}

static bool CgStill(void* e, int serial)
{
    return e && CgSerial(e) == serial && PrivateOf(e) && F<float>(Vars(e), EV_HEALTH) > 0;
}

// the point a player aims at
static V3 CgAim(void* e)
{
    float* va = (float*)(Vars(e) + EV_VANGLE);
    V3 dir = { cosf(va[1] / RAD) * cosf(va[0] / RAD), sinf(va[1] / RAD) * cosf(va[0] / RAD), -sinf(va[0] / RAD) };
    TraceResult tr;
    Trace(Eye(e), Eye(e) + dir * 8192.0f, e, 0, tr);
    return Vec(tr.vecEndPos) - dir * 12.0f;
}

static int CgMagazineSize(const CgDef& g, unsigned char* w);
static void CgBurn(const CgLater& l);
static void CgBurnFor(void* owner, void* victim, float damage, float every, float seconds, bool bleed) // custom_shots.inl
{
    CgLater l;
    l.by = CwIndex(owner);
    l.victim = victim;
    l.serial = CgSerial(victim);
    l.a.amount = damage;
    l.a.every = every;
    l.a.seconds = seconds;
    l.a.bleed = bleed;
    if (l.by)
        CgBurn(l);
}

static void CgBurn(const CgLater& l)
{
    CgFire* f = nullptr;
    for (auto& x : g_cgFires)
        if (x.victim == l.victim && x.serial == l.serial && x.by == l.by)
            f = &x; // (burning already: it goes on for longer, not stronger)
    if (!f)
    {
        if (g_cgFires.size() >= 64)
            return;
        g_cgFires.emplace_back();
        f = &g_cgFires.back();
        f->next = Now() + l.a.every;
    }
    f->by = l.by;
    f->victim = l.victim;
    f->serial = l.serial;
    f->damage = l.a.amount;
    f->every = l.a.every;
    f->bleed = l.a.bleed;
    f->end = Now() + l.a.seconds + 0.01f;
}

static void CpHeal(void* e, float amount, float percent, float most); // custom_powers.inl
static void CpSelf(void* e, const CsShot& s);
static float CpRageRate(int i);
static void CpGrenadeKill(int i, int d);
static void CpHoldFrame(CgPlayer& s, const CgDef& g, unsigned char* w);
static void CfFire(void* e, const CsShotPtr& s); // custom_effects.inl
static void CfAura(void* e, const CsShotPtr& s, float& next);
static float CpRageRecoil(int i);
static void CpBarrier(void* e, const CwDef& d, float now);
static void CpGrenadeFrame(void* e, int i, unsigned char* p);

// Beam() of botassist.cpp with its width
static void CgLine(V3 a, V3 b, const int* color, int width, float seconds)
{
    short sprite = *(short*)(MP_BEAM_SPRITE + g_mpDelta);
    if (sprite <= 0 || !g_MessageBegin)
        return;
    g_MessageBegin(0, 23, nullptr, nullptr);
    g_WriteByte(0); // TE_BEAMPOINTS
    for (float c : { a.x, a.y, a.z, b.x, b.y, b.z })
        g_WriteCoord(c);
    g_WriteShort(sprite);
    for (int c : { 0, 10, (std::max)(1, (std::min)(255, (int)(seconds * 10))), width, 0, color[0], color[1], color[2], 220, 0 })
        g_WriteByte(c);
    g_MessageEnd();
}

static void CgAct(void* e, const CgLater& l)
{
    unsigned char* v = Vars(e);
    const CgAction& a = l.a;
    bool there = CgStill(l.victim, l.serial);
    switch (a.what)
    {
    case CGD_EXPLODE:
    {
        V3 at = l.victim ? l.at : CgAim(e);
        float p[3] = { at.x, at.y, at.z };
        GunExplosion(p, (int)(std::max)(5.0f, (std::min)(40.0f, a.radius / 8)));
        if (a.amount > 0)
            SfBlast(at, e, a.amount, a.radius, 2);
        break;
    }
    case CGD_BURN:
        if (there && a.percent > 0) // (of all their health)
        {
            CgLater own = l;
            float most = F<float>(Vars(l.victim), WB_EV_MAX_HEALTH);
            own.a.amount += (most < 1 ? 100 : most) * a.percent / 100;
            CgBurn(own);
        }
        else if (there && a.amount > 0)
            CgBurn(l);
        break;
    case CGD_SLOW:
        if (there)
        {
            SfSlowPlayer(l.victim, a.seconds, (std::max)(12.0f, a.amount));
            unsigned char* p = (unsigned char*)PrivateOf(l.victim);
            if (a.noAttack && (F<int>(Vars(l.victim), EV_FLAGS) & FL_CLIENT) && Readable(p + CG_PL_NEXT_ATTACK, 4))
                F<float>(p, CG_PL_NEXT_ATTACK) = (std::max)(F<float>(p, CG_PL_NEXT_ATTACK), a.seconds);
        }
        break;
    case CGD_PUSH:
        if (there && !SfBoss(l.victim))
        {
            V3 dir = Origin(l.victim) - Origin(e);
            float len = sqrtf(dir.x * dir.x + dir.y * dir.y);
            float* vel = (float*)(Vars(l.victim) + EV_VELOCITY);
            float push = (std::max)(-1500.0f, (std::min)(1500.0f, a.amount));
            if (a.up > 0) // (thrown: the slowness a bullet leaves would stop it on the ground at once)
            {
                unsigned char* p = (unsigned char*)PrivateOf(l.victim);
                if ((F<int>(Vars(l.victim), EV_FLAGS) & FL_CLIENT) && p && Readable(p + 0xc8c, 4))
                    F<float>(p, 0xc8c) = 1;
                SfKnock(l.victim, Origin(e), (std::min)(5000.0f, a.amount), a.up);
                break;
            }
            if (len > 1)
            {
                vel[0] += dir.x / len * push;
                vel[1] += dir.y / len * push;
            }
        }
        break;
    case CGD_FIRE:
        if (a.shot)
        {
            CwSound(e, a.shot->sounds);
            CpSelf(e, *a.shot);
            unsigned char* w = a.shot->anims.empty() ? nullptr : ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ACTIVE_ITEM);
            if (w && CgDefOf(l.by, w) >= 0)
            {
                CgPlayer& s = g_cgPlayers[l.by];
                const CgDef& g = g_cgDefs[CgDefOf(l.by, w)];
                CwSendAnim(w, a.shot->anims[0]);
                if (s.flaming >= 0 && s.looped == s.flaming) // (the flame's goes on after it)
                    s.after.push_back({ Now() + CwSeqTime(g.base, a.shot->anims[0], 0.5f), g.shot[s.flaming]->anims[0] });
            }
            CsFire(e, a.shot, Eye(e), SfAim(e), true);
        }
        break;
    case CGD_BURST: // around whoever was hit
        if (a.shot)
        {
            CsDealing dealing(a.shot.get());
            g_csSkip = !a.shot->around ? nullptr : l.victim ? l.victim : CgAimed(e, nullptr);
            V3 at = l.victim ? l.at : CgAim(e); // (of a shot, where it ended)
            CsBurst(e, a.shot, at, V3{ 0, 0, -1 }, nullptr, true);
            g_csSkip = nullptr;
        }
        break;
    case CGD_KICK:
    {
        float* punch = (float*)(v + EV_PUNCHANGLE);
        punch[0] -= SgRand(a.kick[0], a.kick[1]);
        punch[1] += SgRand(a.kick[2], a.kick[3]);
        break;
    }
    case CGD_LINE: // from the gun, through everything in the way
    {
        V3 dir = SfAim(e), right = { dir.y, -dir.x, 0 }, from = Eye(e) + dir * 40.0f + right * 5.0f - V3{ 0, 0, 6 };
        TraceResult tr;
        Trace(Eye(e), Eye(e) + dir * 8192.0f, e, 1, tr);
        CgLine(from, Vec(tr.vecEndPos), a.color, a.width, a.seconds);
        break;
    }
    case CGD_HURT: // its owner, who never dies of it
    {
        float &hp = F<float>(v, EV_HEALTH), most = F<float>(v, WB_EV_MAX_HEALTH);
        if (hp > 1)
            hp = (std::max)(1.0f, hp - a.amount - (most < 1 ? 100 : most) * a.percent / 100);
        break;
    }
    case CGD_HEAL:
    case CGD_ARMOR:
    {
        if (a.what == CGD_HEAL && a.allies > 0)
        {
            CpHealAllies(e, Origin(e), a.allies, a.amount, a.percent);
            break;
        }
        if (a.what == CGD_HEAL && a.percent > 0)
        {
            CpHeal(e, a.amount, a.percent, a.max);
            break;
        }
        float& value = *(float*)(v + (a.what == CGD_HEAL ? EV_HEALTH : EV_ARMORVALUE));
        if (a.amount > 0 && value < a.max)
            value = (std::min)(a.max, value + a.amount);
        break;
    }
    case CGD_AMMO:
    {
        unsigned char* w = ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ACTIVE_ITEM);
        if (w && CgDefOf(l.by, w) >= 0)
        {
            int& clip = *(int*)(w + WPN_CLIP);
            // (never past a full magazine: the K1A Deimos went over its 45, #364)
            clip = (std::max)(0, (std::min)((std::max)(clip, CgMagazineSize(g_cgDefs[CgDefOf(l.by, w)], w)), clip + (int)a.amount));
            g_cgPlayers[l.by].clip = clip; // (not a shot)
        }
        break;
    }
    case CGD_ROUNDS:
    {
        unsigned char* w = ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ACTIVE_ITEM);
        int d = w ? CgDefOf(l.by, w) : -1;
        const CsShot* s = d >= 0 ? CgPool(g_cgDefs[d]) : nullptr;
        CgTag* tag = s ? CgTagOf(CgEdict(w)) : nullptr;
        if (tag && tag->rounds >= 0)
        {
            int was = tag->rounds;
            tag->rounds = (std::max)(0, (std::min)(s->maxRounds, tag->rounds + (int)a.amount));
            if (was < s->maxRounds && tag->rounds == s->maxRounds)
                CwSound(e, s->fullSounds);
        }
        break;
    }
    case CGD_SPEED:
        SfSlowPlayer(e, a.seconds, (std::max)(50.0f, (std::min)(800.0f, a.amount)));
        break;
    case CGD_SOUND:
        CwSound(e, a.sounds);
        break;
    case CGD_MESSAGE:
        ShPrint(e, a.text.c_str());
        break;
    }
}

// each hit on a player or monster (weapon_balance.inl): whose custom gun fired it (its player's index, 0: nobody's)
static int CgShooter(void* inflictor, void* attacker, void** edict, int* def, bool* away = nullptr)
{
    if (!CgOn() || g_cgOwnDamage || g_sfSkillDamage || !attacker || (inflictor && inflictor != attacker) ||
        !Readable((unsigned char*)attacker + EV_CONTAINING_ENTITY, 4))
        return 0;
    void* e = *(void**)((unsigned char*)attacker + EV_CONTAINING_ENTITY);
    if (!e || (F<int>((unsigned char*)attacker, EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) != FL_CLIENT)
        return 0;
    unsigned char* p = (unsigned char*)PrivateOf(e);
    if (!p || !Readable(p, 0x2170) || p[0x2166])
        return 0;
    int i = CwIndex(e);
    *def = CgDefOf(i, ItemHandle(p + PLAYER_ACTIVE_ITEM));
    if (away)
        *away = false;
    // What a gun has fired is that gun's until it's gone, whatever its owner takes meanwhile: the ship of a Blackwater did 11 times its damage
    // with a Barrett M95 High Elf in hand, and 8 with a K1A Deimos (#364)
    if (g_csNow && !g_csNow->of.empty() && (*def < 0 || g_csNow->of != g_cgDefs[*def].base.id))
    {
        *def = -1; // (a melee weapon's, a pet's: as its shot says)
        for (size_t k = 0; k < g_cgDefs.size(); k++)
            if (g_cgDefs[k].base.id == g_csNow->of)
                *def = (int)k;
        if (away)
            *away = true;
    }
    *edict = e;
    return *def >= 0 ? i : 0;
}

// Who hits, for the game (#454). What a gun of a mod has fired, or a grenade once thrown, hit in the name of whoever fired it, and the game takes
// a player's own hit for the weapon they have in the hands by then: a Cluster Bomb's missiles had the power that a Random Rules round gives to
// snipers, none of the one it gives to what's thrown, and the kill was the rifle's. The game's own grenades hit by themselves: it asks the entity
// that hits which weapon it is (vtable +0x138; 0x10798030 and 0x107b58f0, the rounds' rules; 0x11418a00, the death's notice). So there's an
// entity of ours for it, where its owner is, that says the number of the weapon it comes from. Only for the game's own function: all of ours
// before and after it still see the shooter.
static const DWORD CS_VT_WEAPON = 0x138, CS_VT_SIZE = 0x180;
static DWORD g_csHitterTable[1 + 0x200 / 4]; // the class's own before the functions
static FvIdentity g_csHitter;
static int g_csHitterWeapon = 0;

static int __fastcall CsHitterWeapon(void*, void*)
{
    return g_csHitterWeapon;
}

static int CsNumberOf(const char* cls)
{
    static std::map<std::string, int> known;
    auto it = known.find(cls);
    if (it != known.end())
        return it->second;
    int found = 0;
    for (int n = 1; n < 1200 && !found; n++)
    {
        const DWORD* record = ((const DWORD*(__cdecl*)(int))(0x10ab96d0 + g_mpDelta))(n);
        const char* name = record && Readable(record, 0x1c) && Readable((void*)record[6], 8) ? (const char*)record[6] : nullptr;
        if (name && !strcmp(name, cls))
            found = n;
    }
    return known[cls] = found;
}

static void* CsHitter(void* attacker, int weapon)
{
    if (!FvValid(g_csHitter))
    {
        float o[3] = { 0, 0, 0 }, zero[3] = { 0, 0, 0 };
        unsigned char* obj = (unsigned char*)((SfCreate5Fn)(MP_ENTITY_CREATE5 + g_mpDelta))("info_target", o, zero, nullptr, 0);
        unsigned char* pev = obj && Readable(obj, 12) ? *(unsigned char**)(obj + 8) : nullptr;
        void* edict = pev ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        DWORD* table = edict && PrivateOf(edict) == obj ? *(DWORD**)obj : nullptr;
        if (!table || !Readable(table - 1, CS_VT_SIZE + 4))
            return nullptr;
        memcpy(g_csHitterTable, table - 1, CS_VT_SIZE + 4);
        g_csHitterTable[1 + CS_VT_WEAPON / 4] = (DWORD)(void*)CsHitterWeapon;
        *(DWORD**)obj = g_csHitterTable + 1;
        F<int>(pev, EV_SOLID_OFS) = SG_SOLID_NOT;
        g_csHitter = FvId(edict);
    }
    unsigned char* v = Vars(g_csHitter.edict);
    F<V3>(v, EV_ORIGIN) = F<V3>((unsigned char*)attacker, EV_ORIGIN); // (what's pushed is pushed away from who fired, as until now)
    F<int>(v, EV_TEAM) = F<int>((unsigned char*)attacker, EV_TEAM);
    g_csHitterWeapon = weapon;
    return v;
}

static void* CsInflictor(void* inflictor, void* attacker)
{
    if (!g_csNow || g_csNow->of.empty() || !attacker || inflictor != attacker || !CgOn() || !Readable((unsigned char*)attacker + EV_CONTAINING_ENTITY, 4))
        return inflictor;
    void* e = *(void**)((unsigned char*)attacker + EV_CONTAINING_ENTITY);
    unsigned char* p = e && (F<int>((unsigned char*)attacker, EV_FLAGS) & FL_CLIENT) ? (unsigned char*)PrivateOf(e) : nullptr;
    int d = p && Readable(p, 0x2170) && !p[0x2166] ? CgFind(g_csNow->of) : -1;
    if (d < 0)
        return inflictor; // (a melee weapon's, a pet's)
    const CgCarrier& c = g_cgCarriers[g_cgDefs[d].carrier];
    if (c.slot != 4 && CgDefOf(CwIndex(e), ItemHandle(p + PLAYER_ACTIVE_ITEM)) == d)
        return inflictor; // the gun in the hands: as the game has it
    int weapon = CsNumberOf(c.cls);
    void* hitter = weapon > 0 ? CsHitter(attacker, weapon) : nullptr;
    static int told = 0;
    if (hitter && told < 8)
        told++, Log("custom guns: a hit of %s counts as weapon %d, not as what's in the hands", g_csNow->of.c_str(), weapon);
    return hitter ? hitter : inflictor;
}

static void* SafeCsInflictor(void* inflictor, void* attacker)
{
    __try
    {
        return CsInflictor(inflictor, attacker);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return inflictor;
    }
}

static void* CgVictim(void* self)
{
    unsigned char* pev = Readable((unsigned char*)self + 8, 4) ? *(unsigned char**)((unsigned char*)self + 8) : nullptr;
    return pev && Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
}

static float CgOnDamage(void* self, void* inflictor, void* attacker, float damage)
{
    void* e = nullptr;
    bool away = false;
    int d = -1, i = CgShooter(inflictor, attacker, &e, &d, &away);
    void* victim = i ? CgVictim(self) : nullptr;
    if (!victim || victim == e || damage <= 0)
        return damage;
    const CgDef& g = g_cgDefs[d];
    unsigned char* w = ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ACTIVE_ITEM);
    float zombie = !CgIsZombie(victim) ? 1.0f : g_wbOn && g.balancedDamage >= 0 ? g.balancedDamage :
                   g.scenarioDamage >= 0 && SfScenarioCombat() ? g.scenarioDamage : g.zombieDamage;
    float own = g.damage;
    if (g_csNow && g_csNow->exact)
        own = zombie = 1;
    g_cgHitDamage = damage * own * zombie;
    float times = CgRun(i, d, CG_HIT, victim, w && !away ? *(int*)(w + WPN_CLIP) : 0, -1, away);
    g_cgHitDamage = 0;
    WtHit(i, d, victim, damage * own * zombie * times);
    return damage * own * zombie * times;
}

// a shot's own damage to zombies (weapon_balance.inl, for each hit): what its damage is multiplied by
static float CsFactor(void* self)
{
    const CsShot* s = g_csNow;
    void* victim = s ? CgVictim(self) : nullptr;
    if (victim && victim == g_csSkip)
        return 0;
    if (!s || s->damage <= 0 || (s->zombieDamage < 0 && s->balancedDamage < 0 && s->scenarioDamage < 0))
        return 1;
    if (!victim || !PrivateOf(victim) || !CgIsZombie(victim))
        return 1;
    float d = g_wbOn && s->balancedDamage >= 0 ? s->balancedDamage : s->scenarioDamage >= 0 && SfScenarioCombat() ? s->scenarioDamage : s->zombieDamage;
    return d >= 0 ? d / s->damage : 1;
}

// The same two for what isn't alive: a crate, a barricade of a scenario (weapon_balance.inl, their own TakeDamage)
static float CgObjectDamage(void* inflictor, void* attacker, float damage)
{
    int kind = CgModeDamage(), d = -1;
    const CsShot* s = g_csNow;
    void* e = nullptr;
    if (s && s->damage > 0 && kind != 1)
    {
        float its = kind == 4 && s->scenarioDamage >= 0 ? s->scenarioDamage : s->zombieDamage;
        damage *= its >= 0 ? its / s->damage : 1;
    }
    if (!CgShooter(inflictor, attacker, &e, &d) || (s && s->exact))
        return damage;
    const CgDef& g = g_cgDefs[d];
    return damage * g.damage * (kind == 1 ? 1 : kind == 4 && g.scenarioDamage >= 0 ? g.scenarioDamage : g.zombieDamage);
}

static float SafeCgObjectDamage(void* inflictor, void* attacker, float damage)
{
    __try
    {
        return CgOn() ? CgObjectDamage(inflictor, attacker, damage) : damage;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return damage;
    }
}

// A bullet of a mod's gun, for the weapon balance: evened out as a weapon of its own. By what its carrier needs (until 2026-12-26) the
// K1A Deimos did 8.3 times a K1A's damage to zombies and, on top of it, the times a K1A was raised (#347). What it does is guessed
// from its carrier's and what its author multiplies it by, and then measured as the rest are. *times: what CgOnDamage will
// multiply the hit by, after the balance
// Its own shots (left and right button, the special one, an aura's, a script's) are part of the weapon and measured with it (until
// 2027-01-01 each was left as its author wrote it or down to x0.75: a Robo Arm did ten times a machine gun's damage with the balance on).
// What's only thrown isn't evened out, as the game's grenades aren't.
static bool CgBalanced(const CgDef& g, void* self, std::string& key, float* times)
{
    if (g_cgCarriers[g.carrier].slot == 4 && !g.held)
        return false;
    const bool scenario = SfScenarioCombat();
    const float mine = g.damage * (g.scenarioDamage >= 0 && scenario ? g.scenarioDamage : g.zombieDamage);
    *times = g_csNow ? CsFactor(self) * (g_csNow->exact || g_cgOwnDamage ? 1.0f : mine) : mine;
    key = "weapon_mod:" + g.base.id;
    for (auto& ch : key)
        ch = ch == ' ' ? '_' : ch; // (botassist_weapon_damage.txt's columns)
    int group = 0;
    float guess = 0, more = g.scenarioDamage >= 0 && g.zombieDamage > 0 ? g.scenarioDamage / g.zombieDamage : 1;
    auto known = g_wb.find(key), carrier = g_wb.find(g_cgCarriers[g.carrier].cls);
    if (known != g_wb.end() && known->second.sure > 0)
    {
        group = known->second.group; // (in the table: measured)
        guess = known->second.guess;
    }
    else if (!g.shot[0] && carrier != g_wb.end() && carrier->second.group)
    {
        group = carrier->second.group;
        guess = carrier->second.guess * g.damage * g.zombieDamage * g.rate;
    }
    for (int k = 0; k < 3; k++)
        if (const CsShot* s = g.shot[k].get())
        {
            if (!group)
                group = s->group ? s->group : g.held ? 60 : 0;
            if (known == g_wb.end() || known->second.sure <= 0)
                guess = (std::max)(guess, s->dps * WB_SHOT_NOMINAL);
            if (s->zombieDamage > 0 && s->scenarioDamage > 0)
                more = (std::max)(more, s->scenarioDamage / s->zombieDamage);
        }
    if (!group)
        return false;
    if (scenario && more != 1) // (its numbers there are others: another weapon)
    {
        key += "/scenario";
        guess *= more;
    }
    else if (known != g_wb.end() && known->second.sure > 0)
        return true;
    WbWeapon& w = g_wb[key]; // (the iterators aren't valid any more)
    if (!w.group || w.guess != guess)
    {
        w.group = group;
        w.guess = guess;
        w.least = WB_SOFT_MIN / (std::max)(1.0f, guess / (std::max)(1.0f, g_wbTarget[group]));
        w.logged = false;
        WbCalc();
    }
    return true;
}

// How the room's weapon balance treats a hit of a player's (weapon_balance.inl): 0: as a weapon of the game's; 1: by *scale;
// 2: left as it is (what's thrown, a pet's, a script's); 3: as the weapon called *key, that will do *times this damage
static int CsBalance(void* self, void* attacker, unsigned char* p, float* scale, std::string& key, float* times)
{
    *scale = 1;
    // a mod's melee weapon: its cuts and its special attack, together
    const int who = CwIndex(attacker), knife = who > 0 && who < 65 && g_cw[who].weapon && g_cw[who].weapon == ItemHandle(p + PLAYER_ACTIVE_ITEM) ? g_cw[who].def : -1;
    if (knife >= 0 && (g_csNow ? CwFind(g_csNow->of.c_str()) == knife && !g_csNow->fixed : !g_cgOwnDamage))
    {
        const std::string& id = g_cwDefs[knife].id;
        const int g = CgOn() ? CgFind(id) : -1;
        if (g < 0 || g_cgDefs[g].balancedDamage < 0)
        {
            *times = g_csNow ? CsFactor(self) : g >= 0 ? g_cgDefs[g].damage * g_cgDefs[g].zombieDamage : 1;
            key = "weapon_mod:" + id;
            for (auto& ch : key)
                ch = ch == ' ' ? '_' : ch;
            const CwAttack& cut = g_cwDefs[knife].primary;
            if (SfScenarioCombat() && cut.scenarioDamage >= 0) // (its numbers there are others)
            {
                auto known = g_wb.find(key);
                const float guess = known != g_wb.end() && cut.zombieDamage > 0 ? known->second.guess * cut.scenarioDamage / cut.zombieDamage : 0;
                key += "/scenario";
                g_wb[key].guess = guess;
            }
            g_wb[key].group = 110;
            return 3;
        }
    }
    const int of = g_csNow && CgOn() ? CgFind(g_csNow->of) : -1;
    if (of >= 0 && !g_csNow->fixed && g_cgDefs[of].balancedDamage < 0)
        return CgBalanced(g_cgDefs[of], self, key, times) ? 3 : 2;
    if (g_cgOwnDamage || (g_csNow && !g_csNow->group))
        return 2;
    if (g_csNow)
    {
        if (!g_csNow->fixed)
            *scale = WbShotScale(g_csNow->group, g_csNow->dps);
        return 1;
    }
    int d = CgOn() ? CgDefOf(CwIndex(attacker), ItemHandle(p + PLAYER_ACTIVE_ITEM)) : -1;
    if (d < 0)
        return 0;
    if (g_sfSkillDamage) // (another weapon's skill, not the gun in hand)
        return 2;
    if (g_cgDefs[d].balancedDamage >= 0)
        return 1;
    return CgBalanced(g_cgDefs[d], self, key, times) ? 3 : 2;
}

static float SafeCgOnDamage(void* self, void* inflictor, void* attacker, float damage)
{
    __try
    {
        return CgOnDamage(self, inflictor, attacker, damage);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return damage;
    }
}

// after the hit: `before` was the victim's health
static void CgAfterDamage(void* self, void* inflictor, void* attacker, float before)
{
    void* e = nullptr;
    bool away = false;
    int d = -1, i = before > 0 ? CgShooter(inflictor, attacker, &e, &d, &away) : 0;
    void* victim = i ? CgVictim(self) : nullptr;
    if (victim && victim != e && F<float>(Vars(victim), EV_HEALTH) <= 0)
    {
        CgRun(i, d, CG_KILL, victim, 0, -1, away);
        if (!away)
            CpGrenadeKill(i, d); // (until 2026-12-23 with every hit: the braces were missing)
        g_wt[i].kills++;
    }
}

static void SafeCgAfterDamage(void* self, void* inflictor, void* attacker, float before)
{
    __try
    {
        CgAfterDamage(self, inflictor, attacker, before);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

static float CpRageEnd(int i);
#include "custom_guns_scope.inl" // what a weapon on the AK-47 Paladin fires through its scope

// ---- the shots' sound, on this PC
static const DWORD CG_HW_EVENT_API = 0x2e10698 - HW_BASE, CG_HW_PLAYSOUND = 0x23ecf00 - HW_BASE;
typedef void (*CgPlayFn)(int ent, float* origin, int channel, const char* sample, float volume, float attn, int flags, int pitch);
static CgPlayFn g_cgPlay;

static int CgHeldBy(int ent); // custom_guns_guest.inl: the gun somebody has in hand, hosting or not (-1: none of these)
static const char* CgShotSound(int ent, const char* sample)
{
    if (ent < 1 || ent > 64 || !sample || strncmp(sample, "weapons/", 8))
        return sample;
    int d = CgHeldBy(ent);
    size_t n = strlen(sample);
    if (d < 0 || d >= (int)g_cgDefs.size() || n < 13 || n > 60)
        return sample;
    const CgDef& g = g_cgDefs[d];
    std::string name = " " + std::string(sample + 8, n - 12) + " "; // without ".wav"
    const CgCarrier& c = g_cgCarriers[g.carrier];
    if (c.weapon) // ("janus7-1"; what its other modes play stays, but the Paladin's scope)
    {
        std::string voice = std::string(" ") + CgVoiceOf(c.name);
        const std::vector<std::string>* own = !_stricmp(name.c_str(), (voice + "-1 ").c_str()) ? &g.fire : g.scope && !_stricmp(name.c_str(), (voice + "-2 ").c_str()) ? &g.quiet : nullptr;
        return own && !own->empty() ? CwIntern((*own)[rand() % own->size()]) : sample;
    }
    const std::vector<std::string>* list = strstr(c.shots, name.c_str()) ? &g.fire : strstr(c.quiet, name.c_str()) ? &g.quiet : nullptr;
    return list && !list->empty() ? CwIntern((*list)[rand() % list->size()]) : sample;
}

static void CgPlaySound(int ent, float* origin, int channel, const char* sample, float volume, float attn, int flags, int pitch)
{
    g_cgPlay(ent, origin, channel, CgShotSound(ent, sample), volume, attn, flags, pitch);
}

static void CgHookSound()
{
    static bool done = false;
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (done || !hw)
        return;
    done = true;
    DWORD* table = (DWORD*)((unsigned char*)hw + CG_HW_EVENT_API);
    if (!Readable(table, 8) || table[0] != 1 || table[1] != (DWORD)hw + CG_HW_PLAYSOUND)
    {
        Log("custom guns: hw.dll isn't the expected one: they keep their carrier's shot sound");
        return;
    }
    g_cgPlay = (CgPlayFn)table[1];
    DWORD old;
    VirtualProtect(table + 1, 4, PAGE_READWRITE, &old);
    table[1] = (DWORD)CgPlaySound;
    VirtualProtect(table + 1, 4, old, &old);
    Log("custom guns: their shots' sounds play in place of their carrier's");
}

// ---- the guns that fire their own shots ("shot", "altShot")
static int CgMagazineSize(const CgDef& g, unsigned char* w)
{
    return g.magazine > 0 ? g.magazine : CgOwnMaxClip(w);
}

#include "custom_guns_ammo.inl" // the second ammunition on the HUD


// Whether everybody still stands where they came in, the round not begun (the rules' +0x27c). A speed of 1 alone isn't it: a Heavy
// Zombie's trap holds people like that too, and an Eclipse Shifter didn't fire in one, while the game's own guns do (#407)
static bool CgFreezeTime()
{
    unsigned char* rules = *(unsigned char**)(0x121d3ec4 + g_mpDelta);
    return !rules || !Readable(rules, 0x280) || rules[0x27c] != 0;
}
// and nobody else moves either. Zombie Scenario has that mark on all the time: somebody caught by a zombie there lost what their gun does (#449)
static bool CgRoundWaits()
{
    if (CoopMode() || !CgFreezeTime())
        return false;
    for (int i = 1; i <= 64; i++)
    {
        void* e = SfPlayerAt(i);
        if (e && Alive(e) && F<float>(Vars(e), EV_MAXSPEED) > 1.0f)
            return false;
    }
    return true;
}
// The carrier's attacks are held back the way the knives' are (custom_weapons.inl: the timers kept at a second, which the
// client's own prediction needs apart: custom_guns_client.inl), and the buttons are read here. With only an "altShot", the gun keeps the game's
// shots, reload and idle, and loses its own right button.
// ammunition bought for a gun that takes more than its carrier: each box of the game's brings as many more
static void CgReserveMore(const CgDef& g, unsigned char* w, CgPlayer& s, int* reserve)
{
    int own = 0;
    const int most = CgReserveOf(g, w, own);
    if (most > own && own > 0 && reserve && s.reserve >= 0 && *reserve > s.reserve)
        *reserve = (std::min)(most, s.reserve + (*reserve - s.reserve) * most / own);
}

static void CgShotFrame(void* e, int i, int d, unsigned char* w)
{
    CgPlayer& s = g_cgPlayers[i];
    const CgDef& g = g_cgDefs[d];
    unsigned char *v = Vars(e), *p = (unsigned char*)PrivateOf(e);
    float now = Now();
    auto hold = [&](int ofs) {
        if (*(float*)(w + ofs) < 1.0f)
            *(float*)(w + ofs) = 1.0f;
    };
    if (g.shot[0])
    {
        hold(CW_WPN_NEXT_PRIMARY);
        hold(CW_WPN_IDLE);
    }
    bool special = g_cgCarriers[g.carrier].weapon != 0, melee = g_cgCarriers[g.carrier].slot == 3;
    if (!special && (g.shot[0] || g.shot[1]) && (g.shot[1] || g_cgCarriers[g.carrier].group != 4)) // (a sniper rifle keeps its scope)
        hold(CW_WPN_NEXT_SECONDARY);
    // (one of the game's special weapons never sees the right button: CgTakeButton)
    // (written with the time of the player's own command, which can be a little ahead of the server's: asked for in the past only,
    // the button was lost and the K1A Deimos never used its claw)
    int buttons = special && fabsf(now - s.rawAt) < 0.5f ? s.raw : F<int>(v, CW_EV_BUTTON), pressed = buttons & ~s.buttons;
    s.buttons = buttons;
    int& clip = *(int*)(w + WPN_CLIP);
    int type = *(int*)(w + WPN_AMMO_TYPE), size = CgMagazineSize(g, w);
    int* reserve = type > 0 && type < 0x100 && g_cgCarriers[g.carrier].slot != 4 ? (int*)(p + PL_AMMO + type * 4) : nullptr; // (a grenade's is itself)
    bool frozen = F<float>(v, EV_MAXSPEED) <= 1.0f && CgRoundWaits(); // the round hasn't started
    // what the right button carries apart: full in a new weapon, a new life and a new round, and when ammunition is bought
    CgTag* tag = CgPool(g) ? CgTagOf(CgEdict(w)) : nullptr;
    if (tag)
    {
        bool bought = reserve && s.reserve >= 0 && *reserve > s.reserve;
        bool full = frozen || bought || (tag->owner == i && tag->life != s.aliveAt);
        auto count = [&](const CsShot& pool, int& rounds, float& at) {
            if (rounds < 0 || full)
                rounds = (std::max)(rounds, pool.rounds), at = 0;
            if (pool.roundEvery <= 0 || rounds >= pool.maxRounds)
                return;
            if (at <= 0 || at > now + pool.roundEvery)
                at = now + pool.roundEvery;
            else if (now >= at)
            {
                rounds = (std::min)(pool.maxRounds, rounds + 1 + (pool.away ? (int)((now - at) / pool.roundEvery) : 0));
                at = 0;
            }
        };
        count(*CgPool(g), tag->rounds, tag->roundAt);
        if (CgTwoPools(g))
            count(*g.shot[2], tag->second, tag->secondAt);
        tag->owner = i;
        tag->life = s.aliveAt;
    }
    CgReserveMore(g, w, s, reserve);
    if (g.endless && reserve && *reserve < size && (CgModeNow() & 4))
        *reserve = size;
    s.reserve = reserve ? *reserve : -1;
    if (g.aura && !frozen)
        CfAura(e, g.aura, s.auraAt);
    while (!s.after.empty() && now >= s.after[0].first)
    {
        CwSendAnim(w, s.after[0].second);
        s.after.erase(s.after.begin());
    }
    if (s.reloadEnd > 0)
    {
        if (now < s.reloadEnd)
            return;
        s.reloadEnd = 0;
        int n = reserve ? (std::min)(size - clip, *reserve) : 0;
        if (n > 0)
        {
            clip += n;
            *reserve -= n;
            s.reserve = *reserve;
            CgRun(i, d, CG_RELOAD, nullptr, clip);
        }
    }
    if (g.refill > 0 && clip < size && now > s.nextShot[0] + 0.3f && (now >= s.refillAt || s.refillAt > now + g.refill + 1))
    {
        clip++;
        s.clip = clip;
        s.refillAt = now + g.refill;
    }
    const int two = IN_ATTACK | CW_IN_ATTACK2;
    bool pair = g.shot[2] && g.shot[2]->both; // both buttons are another attack: the right one waits a moment for the left
    if (pressed & CW_IN_ATTACK2)
        s.rightAt = now;
    // what a shot needs: one that is brought out first, enough for a few of them
    auto needs = [&](int k, int cost) {
        const CsShot& shot = *g.shot[k];
        return shot.startAnim >= 0 && s.flaming != k && shot.rounds ? (std::min)(cost * 5, shot.maxRounds) : cost;
    };
    bool busy = frozen || (!g.shot[0] && *(int*)(w + CG_WPN_IN_RELOAD));
    if (g.shot[1] && (pressed & CW_IN_ATTACK2) && e == YourEdict()) // why nothing comes out, for who makes the mod
    {
        const CsShot& shot = *g.shot[1];
        bool mode = !shot.modes || (shot.modes & CgModeNow());
        static float told = 0;
        if ((busy || !mode || now < s.nextShot[1]) && (now > told + 5 || now < told))
        {
            told = now;
            Log("custom guns: the right button of '%s' does nothing now: %s (next shot in %.1f s, mode %d)", g.base.id.c_str(),
                frozen ? "the round hasn't started" : busy ? "it's reloading" : !mode ? "not in this mode (\"mode\")" : "too soon after the last (\"rate\")",
                s.nextShot[1] - now, GameMode());
        }
    }
    for (int k : { 2, 0, 1 }) // (the special first: with both buttons it isn't one of theirs)
    {
        const CsShotPtr& shot = g.shot[k];
        if (busy)
            break;
        if (!shot || now < s.nextShot[k] || (shot->modes && !(shot->modes & CgModeNow())))
            continue;
        int down = k < 2 && shot->automatic ? buttons : pressed;
        if (pair && k == 1)
        {
            if (s.rightAt <= 0 || now < s.rightAt + 0.08f || s.rightAt > now || (!shot->automatic && now > s.rightAt + 0.4f))
                continue; // (a press isn't kept for later)
            down = shot->automatic ? buttons : CW_IN_ATTACK2;
        }
        if (k == 2 && shot->both ? (buttons & two) != two : !(down & (k == 2 ? CG_IN_RELOAD : k ? CW_IN_ATTACK2 : IN_ATTACK)))
            continue;
        if (pair && k < 2 && (buttons & two) == two && (s.flaming == 2 || !tag || !g.shot[2]->rounds || CgRounds(g, *tag, 2) >= needs(2, g.shot[2]->cost)))
            continue; // (its own turn comes)
        int cost = k && now < s.again && s.again < now + 60 ? shot->againCost : shot->cost;
        int key = k == 2 ? (shot->both ? two : CG_IN_RELOAD) : CW_IN_ATTACK2;
        bool apart = tag && (k == 2 || (k == 1 && shot->rounds)); // (its own ammunition)
        if (apart ? CgRounds(g, *tag, k) < needs(k, cost) : !melee && clip < shot->ammo) // (a melee weapon's has no end without "rounds")
        {
            if (apart && ((pressed & key) || (pair && k == 1 && !shot->automatic)) && (k != 2 || shot->cost < 2)) // (a gauge that isn't full: the key only reloads)
                CgTellRounds(e, k == 2 && shot->ammoName.empty() && !CgTwoPools(g) ? *CgPool(g) : *shot, 0); // (what both live on has the name)
            if (k == 1 && !shot->automatic)
                s.rightAt = 0;
            continue;
        }
        if (!shot->automatic)
            s.rightAt = 0;
        if (shot->type != CS_FLAME || s.looped != k)
            s.after.clear();
        if (shot->startAnim >= 0 && s.flaming != k) // held: first what brings it out
        {
            CwSendAnim(w, shot->startAnim);
            CwSound(e, shot->startSounds);
            s.nextShot[k] = now + (shot->startTime > 0 ? shot->startTime : CwSeqTime(g.base, shot->startAnim, 0.3f));
            for (float& next : s.nextShot)
                next = (std::max)(next, s.nextShot[k]);
            s.flaming = k;
            s.looped = -1;
            s.flameSound = 0;
            s.idleAt = now + 1e5f;
            busy = true;
            continue;
        }
        if (apart)
        {
            int& rounds = CgRounds(g, *tag, k);
            rounds -= cost;
            if (k != 2 || !CgTwoPools(g) || g.gauges.empty() || e != YourEdict())
                CgTellRounds(e, *shot, rounds);
        }
        else if (!melee)
        {
            if (clip >= size) // (what comes back by itself takes its time from here)
                s.refillAt = now + g.refill;
            clip -= shot->ammo;
        }
        s.nextShot[k] = now + shot->rate;
        int anim = shot->anims[s.shots++ % shot->anims.size()];
        if (shot->type == CS_FLAME)
        {
            // a flame goes on: its animation and its sound aren't started again with each shot
            if (s.flaming != k)
                s.looped = -1;
            if (s.looped != k)
                CwSendAnim(w, anim);
            s.looped = k;
            if (s.flaming != k || now >= s.flameSound)
            {
                CwSound(e, shot->sounds);
                s.flameSound = now + 0.9f;
            }
            s.flaming = k;
            s.idleAt = now + 1e5f;
        }
        else
        {
            if (s.flaming >= 0 && s.flaming != k) // (this one cuts it)
            {
                if (g.shot[s.flaming])
                    CwSound(e, g.shot[s.flaming]->endSounds);
                s.flaming = s.looped = -1;
            }
            CwSendAnim(w, anim);
            CwSound(e, shot->sounds);
            s.idleAt = s.flaming == k ? now + 1e5f : now + (std::max)(shot->rate, CwSeqTime(g.base, anim, shot->rate));
            for (auto& x : shot->after)
            {
                s.after.push_back({ now + x.at, x.anim });
                s.idleAt = now + x.at + CwSeqTime(g.base, x.anim, 0.5f);
            }
        }
        if (shot->againSeconds > 0)
        {
            s.again = now + shot->againSeconds;
            s.againFor = shot->againSeconds;
        }
        CwPlayerAnim(p);
        CpSelf(e, *shot);
        if (shot->selfAmmo > 0 && clip < size)
            clip = (std::min)(size, clip + shot->selfAmmo);
        if (k == 2)
            for (int other : { 0, 1 }) // (its animation isn't cut by the next shot)
                s.nextShot[other] = (std::max)(s.nextShot[other], now + (std::min)(shot->rate, CwSeqTime(g.base, anim, 0.5f)));
        CfFire(e, shot);
        if (shot->kick > 0)
            ((float*)(v + EV_PUNCHANGLE))[0] -= shot->kick;
        s.clip = clip; // (not a shot of the carrier's)
        CgRun(i, d, CG_SHOOT, nullptr, clip, k);
        busy = true;
    }
    if (s.flaming >= 0 && now > s.nextShot[s.flaming] + 0.05f) // it went out
    {
        const CsShotPtr& shot = g.shot[s.flaming];
        s.flaming = s.looped = -1;
        s.idleAt = now;
        if (shot)
        {
            CwSound(e, shot->endSounds);
            if (shot->endAnim >= 0)
            {
                CwSendAnim(w, shot->endAnim);
                s.idleAt = now + CwSeqTime(g.base, shot->endAnim, 1.0f);
                if (shot->startAnim >= 0)
                    for (float& next : s.nextShot)
                        next = (std::max)(next, now + 0.6f * (s.idleAt - now));
            }
        }
    }
    if (!g.shot[0] || busy)
        return;
    bool want = clip < size && g.refill <= 0 && ((pressed & CG_IN_RELOAD) || clip < g.shot[0]->ammo);
    if (want && reserve && *reserve > 0 && now >= s.nextShot[0])
    {
        float time = g.reloadTime > 0 ? g.reloadTime : (std::max)(0.5f, CwSeqTime(g.base, g.reloadAnim, 2.0f));
        CwSendAnim(w, g.reloadAnim);
        s.after.clear();
        s.reloadEnd = now + time;
        s.nextShot[0] = (std::max)(s.nextShot[0], s.reloadEnd);
        s.nextShot[1] = (std::max)(s.nextShot[1], s.reloadEnd);
        s.nextShot[2] = (std::max)(s.nextShot[2], s.reloadEnd);
        s.idleAt = s.reloadEnd;
        return;
    }
    if (g.base.idle >= 0 && !CwPluginPlays(w, now, s.idleAt) && now >= s.idleAt)
    {
        CwSendAnim(w, g.base.idle);
        bool loop = g.base.idle < (int)g.base.seqLoop.size() && g.base.seqLoop[g.base.idle];
        s.idleAt = now + (loop ? 1e5f : (std::max)(2.0f, CwSeqTime(g.base, g.base.idle, 5.0f)));
    }
}

static void CgThrow(void* e, int i, int d, V3 start, V3 vel)
{
    CsShotPtr shot = g_cgDefs[d].shot[0];
    CwSound(e, shot->sounds);
    CsFire(e, shot, start, SfAim(e), false, &vel);
    CgRun(i, d, CG_SHOOT, nullptr, 0);
}

// grenade_fixes.inl: a player throws an HE grenade: true when a custom one's shot flies in its place
static bool CgThrown(unsigned char* pev, V3 start, V3 vel)
{
    __try
    {
        void* e = CgOn() && CwMapIsCurrent() && Readable(pev + EV_CONTAINING_ENTITY, 4) ? *(void**)(pev + EV_CONTAINING_ENTITY) : nullptr;
        if (!e || !PrivateOf(e) || (F<int>(pev, EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) != FL_CLIENT)
            return false;
        int i = CwIndex(e), d = CgDefOf(i, ItemHandle((unsigned char*)PrivateOf(e) + PLAYER_ACTIVE_ITEM));
        if (d < 0 || !CgIsThrown(g_cgDefs[d]) || !g_cgDefs[d].shot[0] || g_cgDefs[d].shot[0]->type != CS_PROJECTILE)
            return false;
        CgThrow(e, i, d, start, vel);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("custom guns: exception 0x%08lX throwing a grenade", GetExceptionCode());
        return false;
    }
}

// ---- every frame
static void CgSetModel(unsigned char* v, int ofs, const std::string& name)
{
    F<int>(v, ofs) = (int)(CwIntern(name) - *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE));
}

#include "custom_guns_game.inl" // the ones on any other weapon of the game

static void CgDrawn(void* e, int i, int d, unsigned char* w)
{
    CgPlayer& s = g_cgPlayers[i];
    const CgDef& g = g_cgDefs[d];
    int& clip = *(int*)(w + WPN_CLIP);
    s.weapon = w;
    s.def = d;
    CwTellPlugins(w, g.base.id); // csnz_weapons.inc
    s.ownView.clear();
    s.ownPlayer.clear();
    s.reload = *(int*)(w + CG_WPN_IN_RELOAD);
    CgTag* tag = CgTagOf(CgEdict(w));
    if (g.magazine > 0 && g_cgCarriers[g.carrier].slot != 3 && tag && !tag->filled)
    {
        if (clip == CgOwnMaxClip(w) || g_cgCarriers[g.carrier].slot == 4) // a new one: its first magazine is ours too
            clip = g.magazine;
        tag->filled = true;
    }
    if (g_cgCarriers[g.carrier].weapon)
        CgGameDrawn(e, g.carrier);
    s.clip = clip;
    s.reloadEnd = 0;
    s.buttons = -1;
    s.reserve = -1;
    s.flaming = s.looped = -1;
    s.after.clear();
    s.rightAt = 0;
    if (g.shot[0] && !CgIsThrown(g))
    {
        float time = (std::max)(0.4f, (std::min)(1.5f, CwSeqTime(g.base, g.base.draw, 0.75f)));
        CwSendAnim(w, g.base.draw);
        s.idleAt = Now() + time;
        for (float& next : s.nextShot)
            next = (std::max)(next, Now() + (g.drawTime > 0 ? g.drawTime : time));
    }
    else if (!g.shot[0] && g.drawTime > 0 && g_cgCarriers[g.carrier].slot < 3)
    {
        unsigned char* p = (unsigned char*)PrivateOf(e);
        float* next = (float*)(w + WPN_NEXT_PRIMARY);
        F<float>(p, CG_PL_NEXT_ATTACK) = g.drawTime;
        if (next[0] > g.drawTime && next[0] < 5)
            next[1] += g.drawTime - next[0], next[0] = g.drawTime;
    }
    CwHelp(e, g.base);
    CgRun(i, d, CG_DRAW, nullptr, clip);
    static int reports = 0;
    if (reports++ < 40)
        Log("custom guns: '%s' holds the %s (on %s, clip %d)", String(F<int>(Vars(e), EV_NETNAME)), g.base.name.c_str(),
            g_cgCarriers[g.carrier].cls, clip);
}

// A weapon nobody marked is the game's own. But for a primary weapon that comes with the spawn when the last one bought was a mod's
// (player +0x1c1c): a mode that gives it back by its class.
static std::string MiGunOf(int item);
static std::string MiKeptGun(int i, int slot);
static bool MiFresh(int i);
static float g_cgHumanAt[65]; // when somebody stopped being a zombie
static void CgLookAt(void* e, int i, unsigned char* p)
{
    CgPlayer& s = g_cgPlayers[i];
    bool alive = Alive(e);
    if (alive && !s.alive)
        s.aliveAt = Now();
    s.alive = alive;
    static bool zombie[65];
    if (zombie[i] && !p[0x2166])
        g_cgHumanAt[i] = Now();
    zombie[i] = p[0x2166] != 0;
    unsigned char* w = alive ? ItemHandle(p + PLAYER_ITEMS + 16) : nullptr;
    void* it = CgEdict(w);
    if (!it || CgTagOf(it))
        return;
    std::string id;
    if (MiFresh(i))
    {
        id = MiGunOf(*(int*)(p + 0x1c1c));
        if (id.empty())
            id = MiKeptGun(i, 1); // (the co-op and the zombie modes: that isn't theirs, #353)
    }
    int d = id.empty() ? -1 : CgFind(id);
    bool back = d >= 0 && g_cgDefs[d].base.ready && CgIsCarrier(w, g_cgDefs[d].carrier);
    CgMark(w, back ? id : "");
    if (back)
        Log("custom guns: '%s' has the %s back", s.name.c_str(), g_cgDefs[d].base.name.c_str());
}

// the mods' guns on the ground: their own model, on the box that holds them
static void CgGroundFrame()
{
    for (auto it = g_cgTags.begin(); it != g_cgTags.end();)
    {
        void* e = it->first;
        CgTag& t = it->second;
        if (CgSerial(e) != t.serial || !PrivateOf(e))
        {
            it = g_cgTags.erase(it);
            continue;
        }
        ++it;
        int d = t.id.empty() ? -1 : CgFind(t.id);
        if (d < 0 || g_cgDefs[d].world.empty())
            continue;
        void* owner = F<void*>(Vars(e), 0x1bc);
        const char* cls = owner && Readable(owner, 4) && PrivateOf(owner) ? ClassName(owner) : nullptr;
        if (!cls || strcmp(cls, "weaponbox"))
            t.box = nullptr;
        else if (t.box != owner)
        {
            t.box = owner;
            (*(SfSetModelFn*)(MP_SET_MODEL + g_mpDelta))(owner, CwIntern(g_cgDefs[d].world));
        }
    }
}

static void CgPlayerFrame(void* e, int i)
{
    CgPlayer& s = g_cgPlayers[i];
    unsigned char* v = Vars(e);
    unsigned char* p = (unsigned char*)PrivateOf(e);
    unsigned char* w = Alive(e) && p && Readable(p, 0x2170) && !p[0x2166] ? ItemHandle(p + PLAYER_ACTIVE_ITEM) : nullptr;
    if (w && CwEmoting(p))
    {
        s.def = -1, s.weapon = nullptr, s.flaming = -1;
        return;
    }
    int d = w && Readable(w, 0x180) ? CgDefOf(i, w) : -1;
    if (s.def >= 0 && s.def != d && w && w == s.weapon) // the choice changed with the gun in hand: the game's models back
    {
        if (!s.ownView.empty())
            CgSetModel(v, CW_EV_VIEWMODEL, s.ownView);
        if (!s.ownPlayer.empty())
            CgSetModel(v, EV_WEAPONMODEL, s.ownPlayer);
        if (!g_cgDefs[s.def].base.hold.empty())
            CwHold(p, s.ownHold);
        CwTellPlugins(w, "");
    }
    if (d < 0)
    {
        s.def = -1;
        s.weapon = nullptr;
        return;
    }
    const CgDef& g = g_cgDefs[d];
    int clip = *(int*)(w + WPN_CLIP), reload = *(int*)(w + CG_WPN_IN_RELOAD);
    float* punch = (float*)(v + EV_PUNCHANGLE);
    if (s.weapon != w || s.def != d)
    {
        CgDrawn(e, i, d, w);
        clip = s.clip;
    }
    const char* view = String(F<int>(v, CW_EV_VIEWMODEL));
    if (view && *view && _stricmp(view, g.base.viewModel.c_str()) && CgGameModel(w, g, view, 'v')) // (none: the game hides it)
    {
        s.ownView = view;
        CgSetModel(v, CW_EV_VIEWMODEL, g.base.viewModel);
    }
    const char* third = String(F<int>(v, EV_WEAPONMODEL));
    if (third && *third && !g.base.playerModel.empty() && _stricmp(third, g.base.playerModel.c_str()) && CgGameModel(w, g, third, 'p'))
    {
        s.ownPlayer = third;
        CgSetModel(v, EV_WEAPONMODEL, g.base.playerModel);
    }
    if (!g.base.hold.empty() && strncmp((char*)p + CW_PL_HOLD, g.base.hold.c_str(), 32))
    {
        s.ownHold = CwHoldName(std::string((char*)p + CW_PL_HOLD, strnlen((char*)p + CW_PL_HOLD, 31)));
        CwHold(p, g.base.hold);
    }
    if (g.speed > 0)
    {
        // the carrier's own speed is the class's: only that one is changed (nobody slowed, sped up or held at the round's start)
        float &most = F<float>(v, EV_MAXSPEED), own = !strcmp(g_cgCarriers[g.carrier].cls, "weapon_m249") ? 220.0f : 250.0f;
        if (g_cgCarriers[g.carrier].weapon) // (one of the game's special weapons says its own; slower with some scopes, which stays)
            own = F<float>(v, CG_EV_FOV) > 0 && F<float>(v, CG_EV_FOV) < 89 ? -1.0f : ((float(__fastcall*)(void*, void*))(*(void***)w)[CG_VT_MAXSPEED])(w, nullptr);
        if (most > 1 && fabsf(most - own) < 0.5f)
            most = g.speed;
    }
    if (g.base.barrier > 0)
        CpBarrier(e, g.base, Now());
    if (reload && !s.reload && !g.shot[0] && g.reloadTime > 0) // (the magazine is full when this gets to 0)
        F<float>(p, CG_PL_NEXT_ATTACK) = g.reloadTime;
    if (CgIsThrown(g))
        CpHoldFrame(s, g, w);
    if ((g.shot[0] || g.shot[1] || g.shot[2]) && !CgIsThrown(g))
    {
        CgShotFrame(e, i, d, w);
        clip = *(int*)(w + WPN_CLIP);
    }
    else if (g.reserve > 0 || g.magazines > 0) // (the others count it there)
    {
        int type = *(int*)(w + WPN_AMMO_TYPE);
        int* reserve = type > 0 && type < 0x100 ? (int*)((unsigned char*)PrivateOf(e) + PL_AMMO + type * 4) : nullptr;
        CgReserveMore(g, w, s, reserve);
        s.reserve = reserve ? *reserve : -1;
    }
    if (g.shot[0])
        ; // (its shots and reloads are told there)
    else if (clip < s.clip && !reload)
    {
        // a shot (or a few, in a burst)
        float* next = (float*)(w + WPN_NEXT_PRIMARY);
        float rate = g.rate * CpRageRate(i), recoil = g.recoil * CpRageRecoil(i);
        if (rate != 1 && next[0] > 0 && next[0] < 5)
        {
            float less = next[0] - next[0] / rate;
            next[0] -= less;
            next[1] -= less; // (its copy)
        }
        if (recoil != 1)
            for (int k = 0; k < 3; k++)
                punch[k] = s.punch[k] + (punch[k] - s.punch[k]) * recoil;
        for (int n = (std::min)(s.clip - clip, 5); n > 0; n--)
            CgRun(i, d, CG_SHOOT, nullptr, clip);
    }
    else if (s.reload && !reload && clip > s.clip)
        CgRun(i, d, CG_RELOAD, nullptr, clip);
    CgScopeFrame(e, g, w);
    memcpy(s.punch, punch, sizeof(s.punch));
    s.clip = clip;
    s.reload = reload;
    s.stage = CgStageOf(g, w);
}

static void* CgPerson(int i)
{
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    void* e = entOf && i >= 1 && i <= maxClients && i < 65 ? entOf(i) : nullptr;
    return e && PrivateOf(e) && (F<int>(Vars(e), EV_FLAGS) & (FL_CLIENT | FL_FAKECLIENT)) == FL_CLIENT ? e : nullptr;
}

static void CgScriptsFrame()
{
    std::vector<CgLater> later;
    later.swap(g_cgLater);
    g_cgOwnDamage = true;
    for (auto& l : later)
    {
        void* e = CgPerson(l.by);
        if (e && Alive(e))
            CgAct(e, l);
    }
    float now = Now();
    for (size_t k = 0; k < g_cgFires.size();)
    {
        CgFire f = g_cgFires[k];
        void* e = CgPerson(f.by);
        if (!e || !CgStill(f.victim, f.serial) || now > f.end)
        {
            g_cgFires.erase(g_cgFires.begin() + k);
            continue;
        }
        if (now >= f.next)
        {
            g_cgFires[k].next = now + f.every;
            CwTakeDamage(PrivateOf(f.victim), Vars(e), f.damage);
            if (f.bleed)
                DhBlood(f.victim, e, 40);
        }
        k++;
    }
    g_cgOwnDamage = false;
}

#include "custom_guns_client.inl" // what this PC's client shows of them by itself

static void CpNewMatch(); // custom_powers.inl
static void ClNewMatch(); // custom_looks.inl
// Another match: the clock is at 0 again. On the same map nothing else says so (the mods aren't read again), and what waited for a time of the
// last match, "its next shot at 640 s", went on waiting: the weapons used in it didn't fire in the next one, or only their left button (#364)
static void CgNewMatch()
{
    g_cgTags.clear();
    g_cgLater.clear();
    g_cgFires.clear();
    for (auto& p : g_cgPlayers)
        p = CgPlayer();
    CpNewMatch();
    ClNewMatch();
}

static void CgFrame()
{
    g_cgHold = 0;
    if (!g_pGlobals || !*g_pGlobals || !CgOn())
        return;
    g_cgHudNames.clear();
    if (!CwMapIsCurrent())
        return;
    static float last = 0;
    if (Now() < last)
        CgNewMatch();
    last = Now();
    CgHookSound();
    CgHookButtons();
    CgHookScope();
    void* you = YourEdict();
    for (int i = 1; i < 65; i++)
    {
        void* e = CgPerson(i);
        CgPlayer& s = g_cgPlayers[i];
        if (!e)
        {
            s.def = -1;
            s.weapon = nullptr;
            s.alive = false;
            continue;
        }
        const char* name = String(F<int>(Vars(e), EV_NETNAME));
        if (name && *name && s.name != name) // someone else in that place
        {
            s = CgPlayer();
            s.name = name;
        }
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (!Readable(p, 0x2170))
            continue;
        CgLookAt(e, i, p);
        CgPlayerFrame(e, i);
        CgRageFrame(e, i, (unsigned char*)s.weapon);
        WtFrame(e, i, (unsigned char*)s.weapon);
        CpGrenadeFrame(e, i, p);
        if (e != you)
            continue;
        for (int slot : { 1, 2, 3, 4 })
        {
            // every one of the slot: some modes let you carry several pistols or rifles, and the HUD lists them all
            unsigned char* w = ItemHandle(p + PLAYER_ITEMS + 16 * slot);
            for (int n = 0; w && n < 16; n++, w = ItemHandle(w + ITEM_NEXT))
            {
                int d = CgDefOf(i, w), id = d >= 0 ? *(int*)(w + CG_WPN_ID) : 0;
                wchar_t name[64] = {};
                if (id > 0 && MultiByteToWideChar(CP_UTF8, 0, Utf8Cut(g_cgDefs[d].base.name, 60).c_str(), -1, name, 63))
                    g_cgHudNames[id] = name;
            }
        }
    }
    CgHudFrame(you);
    CgClientFrame(you);
    CgScriptsFrame();
    CgGroundFrame();
}

static void SafeCgFrame()
{
    __try
    {
        CgFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_cgOwnDamage = false;
        g_csNow = nullptr;
        static int faults = 0;
        if (faults++ < 5)
            Log("custom guns: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}

// ---- choosing one
// buy: as bought in the game (its buy zone, time and money); else given at once (cw_give, to try it)
static int MiNumberOf(const std::string& id); // mod_items.inl: the gun's item, 0 when it isn't one
static void CgChoose(void* e, int d, bool buy)
{
    int i = CwIndex(e);
    if (!i || !Alive(e))
        return;
    std::string id = g_cgDefs[d].base.id, title = g_cgDefs[d].base.name;
    int k = g_cgDefs[d].carrier;
    const CgCarrier& c = g_cgCarriers[k];
    unsigned char* had = CgHeld(e, k);
    if (had && CgDefOf(i, had) == d)
    {
        FakeCommand(e, c.cls); // in hand
        return;
    }
    auto bought = [&]() {
        int item = MiNumberOf(id);
        g_cgWant = d;
        BuyAs(e, item ? item : c.item);
        g_cgWant = -1;
    };
    if (buy || (c.weapon && c.slot >= 3)) // (a melee weapon or a grenade of the game can't be made by its class alone)
    // (mod_items.inl, MiBefore: the one carried is dropped when it has to, and the new one marked)
        bought();
    else if (c.slot == 4 ? !had : FreeSlot(e, c.slot))
    {
        GiveItem(PrivateOf(e), c.cls);
        if (c.weapon && !CgHeld(e, k)) // (a class the game calls something else altogether)
            bought();
    }
    unsigned char* w = CgHeld(e, k);
    if (w && w != had && CgDefOf(i, w) != d) // (given, or the purchase's hook isn't in)
        CgMark(w, id);
    bool has = w && CgDefOf(i, w) == d;
    if (has && !buy && c.slot <= 2) // (cw_give, to try it: a gun made by its class comes with its magazine only)
    {
        int type = *(int*)(w + WPN_AMMO_TYPE);
        int* have = type > 0 && type < 0x100 ? (int*)((unsigned char*)PrivateOf(e) + PL_AMMO + type * 4) : nullptr;
        if (have && *have <= 0)
            *have = g_cgDefs[d].reserve > 0 ? g_cgDefs[d].reserve : 4 * (std::max)(1, CgMagazineSize(g_cgDefs[d], w));
    }
    if (has)
        FakeCommand(e, c.cls);
    else if (!buy && c.slot == 4 && had)
        ShPrintAs(e, 3, "Throw the grenade you carry first.\n");
    Log("custom guns: '%s' chooses %s (%s)", String(F<int>(Vars(e), EV_NETNAME)), id.c_str(), has ? "carries it" : "not bought");
}

static std::vector<int> CgList(int group)
{
    std::vector<int> out;
    for (size_t d = 0; d < g_cgDefs.size(); d++)
        if (g_cgDefs[d].base.ready && !g_cgDefs[d].base.item && (group < 0 || g_cgCarriers[g_cgDefs[d].carrier].group == group))
            out.push_back((int)d);
    return out;
}

// more than a page of guns: the kinds first
static void CgMenu(void* e, CgPlayer& s)
{
    std::string t;
    int keys = 1 << 9;
    s.menu = true;
    if (CgList(-1).size() > 7 && s.group < 0)
    {
        t = "Guns of your mods\n\n";
        for (int k = 0; k < 8; k++)
            if (size_t n = CgList(k).size())
            {
                t += std::to_string(k + 1) + ". " + g_cgGroups[k] + " (" + std::to_string(n) + ")\n";
                keys |= 1 << k;
            }
    }
    else
    {
        std::vector<int> list = CgList(s.group);
        int pages = ((int)list.size() + 6) / 7;
        if (s.page >= pages)
            s.page = 0;
        t = s.group < 0 ? "Guns of your mods\n\n" : std::string(g_cgGroups[s.group]) + " of your mods\n\n";
        for (int k = 0; k < 7 && s.page * 7 + k < (int)list.size(); k++)
        {
            const CgDef& g = g_cgDefs[list[s.page * 7 + k]];
            t += std::to_string(k + 1) + ". " + Utf8Cut(g.base.name, 40) + " (" + g_cgCarriers[g.carrier].name + ")\n";
            keys |= 1 << k;
        }
        if (pages > 1)
        {
            t += "\n8. More";
            keys |= 1 << 7;
        }
    }
    t += "\n0. Close";
    ShMenuText(e, keys, t.c_str());
}

static void CgMenuKey(void* player, CgPlayer& s, int key)
{
    if (CgList(-1).size() > 7 && s.group < 0)
    {
        if (key >= 1 && key <= 8)
        {
            s.group = key - 1;
            s.page = 0;
            CgMenu(player, s);
        }
    }
    else if (key == 8)
    {
        s.page++;
        CgMenu(player, s);
    }
    else if (key >= 1 && key <= 7)
    {
        std::vector<int> list = CgList(s.group);
        size_t at = (size_t)(s.page * 7 + key - 1);
        if (at < list.size())
            CgChoose(player, list[at], true);
    }
}

// true: the command stops here
static bool CgPlayerCommand(void* player, const std::string& c)
{
    int i = CwIndex(player);
    if (!i || !CgOn() || !CwMapIsCurrent())
        return false;
    CgPlayer& s = g_cgPlayers[i];
    if (c.compare(0, 5, "radio") == 0) // another menu opens over ours
        s.menu = false;
    if (c == "menuselect" && s.menu)
    {
        s.menu = false;
        const char* a = g_CmdArgv(1);
        CgMenuKey(player, s, a ? atoi(a) : 0);
        return true;
    }
    if (c != "say" && c != "say_team")
        return false;
    const char *a = g_CmdArgv(1), *more = g_CmdArgv(2);
    std::string t = a ? a : "";
    if (more && *more)
        t += std::string(" ") + more;
    for (auto& ch : t)
        ch = (char)tolower((unsigned char)ch);
    if (t == "/guns" || t == "/gun")
    {
        s.group = -1;
        s.page = 0;
        CgMenu(player, s);
        return true;
    }
    if (t.compare(0, 5, "/gun "))
        return false;
    int d = CgFind(ModId(t.substr(5)));
    if (d >= 0 && g_cgDefs[d].base.ready)
        CgChoose(player, d, true);
    else
        ShPrintAs(player, 3, "There's no gun with that id on this map. /guns shows them all.\n");
    return true;
}

// ---- console (cw_list and cw_give, custom_weapons.inl)
static void CgConsoleList()
{
    for (auto& g : g_cgDefs)
        Con("  %-16s %-24s %-20s %s, %s\n", g.base.id.c_str(), g.base.name.c_str(), g.base.mod.c_str(), g_cgCarriers[g.carrier].name,
            g.base.ready ? "on this map" : "not on this map (its maps list, or its model is missing)");
}

static bool CgConsoleGive(void* you, const char* id)
{
    int d = CgFind(ModId(id));
    if (d < 0)
        d = CgFind(id);
    if (d < 0)
        return false;
    if (!g_cgDefs[d].base.ready)
        Con("cw_give: '%s' isn't on this map (its maps list, or its model is missing)\n", id);
    else
        CgChoose(you, d, false);
    return true;
}
