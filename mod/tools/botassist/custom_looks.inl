// ---------------------------------------------------------------- custom characters, accessories and pets (mods)
// From a mod's mod.json, next to its weapons: "characters", "accessories" and "pets". Each player chooses theirs in the chat:
// /looks (the menu), /look <id>, and /mods (one menu to the guns, the knives and these). Kept for the next matches in
// Bin\botassist_looks.txt, by the player's name. "bots": the part of the bots (%) that wear it; a character is one more of
// those the bots draw theirs from, and false keeps them off it.
//   - A character is a player model, models/player/<name>/<name>.mdl. The client draws each player with the model named by
//     the "model" key of their info (hw.dll 0x2456270, 0x245a0a0: it loads the file by that name), the same key the game
//     sets when someone picks a character (0x114d01d0), so only that key is set: health, team, class and hit boxes stay the
//     game's. The player models have Counter-Strike 1.6's 111 animations in the same order, so its skins do. A zombie keeps
//     the zombie's.
//   - An accessory is an entity on the player. Rigged to the player's bones ("Bip01 Head", like the hats made for
//     Counter-Strike 1.6's servers): MOVETYPE_FOLLOW, which makes the client put it on those bones. Any other model:
//     moved here each frame to its place ("offset": forward, right, up from the player's middle). Not sent to whoever wears
//     it (it would be in front of their eyes), unless they ask to see their own.
//   - A pet is an entity that walks (or flies) behind its owner, and may have a "shot" of its own (custom_shots.inl).
// Characters seen in the game on 2026-12-23 (body, hands, body on the ground); the mods' own accessories and pets not yet.
enum { CL_CHARACTER, CL_HEAD, CL_BACK, CL_BODY, CL_PET, CL_ZOMBIE, CL_KINDS };
static const char* const g_clKindNames[] = { "character", "head", "back", "body", "pet", "zombie" };
static const int CL_EV_OWNER = 0x1bc;

#include "mod_characters_data.inl" // what a character has of its own: voices, ability, scenario levels
static void McForget(); // mod_characters.inl
static void McPrecache(McCharacter& c, const std::string& id, PrecacheFn model, PrecacheFn sound, bool check);
static void McFrame(void* e, int i, unsigned char* pl);
static bool ZombieMode(int mode); // botassist.cpp

struct ClDef
{
    int kind = CL_HEAD, bots = 0, team = 0; // team: a character's (1 terrorists, 2 counter-terrorists, 0 not said)
    std::string id, name, mod, model, key; // key: a character's name in models/player
    std::vector<std::string> maps;
    float scale = 1, yaw = 0;
    V3 offset = { 0, 0, 0 };
    int classes = 0;    // a zombie's (mod_zombies.inl)
    bool placed = false, loose = false, ready = false; // placed: it has its own "offset"; loose: not on the bones
    // a pet's
    float speed = 320, distance = 70, range = 600;
    bool fly = false;
    std::string idleName, walkName;
    int idle = 0, walk = 0;
    CsShotPtr shot;
    McCharacter own; // a character's
};
static std::vector<ClDef> g_clDefs;

struct ClThing // an accessory or a pet in the match
{
    int def = -1, level = 0;
    void* edict = nullptr;
    void* priv = nullptr;
    V3 pos = { 0, 0, 0 };
    float yaw = 0, shotAt = 0, stuckAt = 0;
    bool walking = false;
};
struct ClPlayer
{
    std::string name;
    std::string choice[CL_KINDS], knife;
    int worn[CL_KINDS] = {}, wornKnife = 0; // mod_items.inl: the items on in the inventory
    int wornMelee = 0;                      // the set's melee weapon, a mod's on one of the game's (MiMelee), and the life it was bought in
    float meleeLife = -1;
    bool knifeItem = false;                 // the knife is an item's, not one of /mods
    int botLevel = -1;                  // a bot's, drawn once a map
    std::string ownKey, shownKey;       // the character the game gave them; ours on them now ("": none)
    bool picked = false;                // they've chosen a character in this match (the class menu, "joinclass")
    int pick = -1;                      // which: a mod's (its item), 0 one of the game's, -1 not chosen (the one of the inventory)
    float checkAt = 0, knifeAt = 0;
    bool seeOwn = false;
    ClThing things[CL_KINDS];
    int menu = 0, page = 0; // 1 /mods, 2 /looks, 3 the knives
};
static ClPlayer g_clPlayers[65];
static void ClNewMatch() // (CgNewMatch, custom_guns.inl): only the times
{
    for (auto& p : g_clPlayers)
    {
        p.checkAt = p.knifeAt = 0;
        for (auto& t : p.things)
            t.shotAt = t.stuckAt = 0;
    }
}
static std::map<std::string, ClPlayer> g_clSaved; // by name: choices of other sessions
static bool g_clSavedRead = false;
static std::vector<std::pair<void*, void*>> g_clHidden; // accessory, whoever wears it and doesn't see it

// whether it's the player's own model
static bool ClOnPlayer(const ClDef& d) { return d.kind == CL_CHARACTER || d.kind == CL_ZOMBIE; }
static int ClFind(const std::string& id);
#include "mod_zombies.inl" // the ones for zombies

// ---- definitions
static void ClReadList(const Jv* list, int kind, const std::string& mod)
{
    if (!list || list->t != Jv::ARR)
        return;
    for (auto& j : list->a)
    {
        if (j.t != Jv::OBJ)
            continue;
        ClDef d;
        d.kind = kind;
        d.mod = mod;
        d.id = j.str("id");
        for (auto& c : d.id)
            c = (char)tolower((unsigned char)c);
        d.name = j.str("name", d.id.c_str());
        if (g_cwMarks)
        {
            d.id = ModId(d.id);
            d.name = ModName(d.name);
        }
        d.model = j.str("model");
        for (auto& c : d.model)
            if (c == '\\')
                c = '/';
        d.maps = CwStrings(j.get("maps"));
        d.scale = CsNum(j, "scale", 1, 0.05f, 10);
        d.yaw = CsNum(j, "yaw", 0, -360, 360);
        d.bots = kind == CL_CHARACTER ? (CsFlag(j, "bots", true) ? 1 : 0) : (int)CsNum(j, "bots", 0, 0, 100);
        if (!ClOnPlayer(d) && kind != CL_PET)
        {
            std::string at = j.str("place", "head");
            d.kind = !_stricmp(at.c_str(), "back") ? CL_BACK : !_stricmp(at.c_str(), "body") ? CL_BODY : CL_HEAD;
            d.offset = d.kind == CL_HEAD ? V3{ 0, 0, 26 } : d.kind == CL_BACK ? V3{ -8, 0, 10 } : V3{ 0, 0, 0 };
        }
        if (const Jv* o = j.get("offset"))
            if (o->t == Jv::ARR && o->a.size() >= 3)
            {
                d.offset = { (float)o->a[0].n, (float)o->a[1].n, (float)o->a[2].n };
                d.placed = true;
            }
        d.speed = CsNum(j, "speed", 320, 50, 1000);
        d.distance = CsNum(j, "distance", 70, 30, 400);
        d.range = CsNum(j, "range", 600, 50, 3000);
        d.fly = CsFlag(j, "fly", false);
        d.idleName = j.str("idle");
        d.walkName = j.str("walk");
        d.shot = kind == CL_PET ? CsRead(j.get("shot"), d.id, 0) : nullptr;
        if (kind == CL_ZOMBIE)
        {
            d.classes = MzClasses(j, d.id);
            d.model = "csnzmods/zombies.json"; // (made by the launcher, one for each class)
        }
        if (kind == CL_CHARACTER)
        {
            // models/player/<name>/<name>.mdl, the only place the game looks in
            size_t cut = d.model.rfind('/'), n = d.model.size();
            d.key = cut != std::string::npos && n > cut + 5 ? d.model.substr(cut + 1, n - cut - 5) : "";
            if (d.key.empty() || d.key.size() > 60 || _stricmp(d.model.c_str(), ("models/player/" + d.key + "/" + d.key + ".mdl").c_str()))
            {
                Log("custom looks: the character '%s' of %s: its model has to be models/player/<name>/<name>.mdl (it's %s): left out",
                    d.id.c_str(), mod.c_str(), d.model.c_str());
                continue;
            }
            McRead(j, d.own, d.id);
            std::string team = j.str("team"); // (none and no "class": a counter-terrorist, as in launcher/ModItems.cs)
            d.team = !_strnicmp(team.c_str(), "t", 1) ? 1 : !team.empty() || d.own.cls.empty() ? 2 : 0;
        }
        if (d.id.empty() || d.model.empty())
        {
            Log("custom looks: a %s of %s has no id or model: left out", g_clKindNames[d.kind], mod.c_str());
            continue;
        }
        auto old = std::find_if(g_clDefs.begin(), g_clDefs.end(), [&](const ClDef& x) { return x.id == d.id; });
        if (old != g_clDefs.end())
        {
            Log("custom looks: '%s' of %s replaces the one of %s", d.id.c_str(), mod.c_str(), old->mod.c_str());
            *old = d;
        }
        else
            g_clDefs.push_back(d);
    }
}

static void ClRead(const Jv& root, const std::string& mod)
{
    ClReadList(root.get("characters"), CL_CHARACTER, mod);
    ClReadList(root.get("accessories"), CL_HEAD, mod);
    ClReadList(root.get("pets"), CL_PET, mod);
    ClReadList(root.get("zombies"), CL_ZOMBIE, mod);
}

// the mods are read again (a new map: the entities of the last one are gone with it)
static void ClClear()
{
    g_clDefs.clear();
    McForget();
    g_clHidden.clear();
    for (auto& p : g_clPlayers)
    {
        p.picked = false;
        p.pick = -1;
        for (auto& t : p.things)
            t = ClThing();
    }
}

static int ClFind(const std::string& id)
{
    for (size_t i = 0; i < g_clDefs.size(); i++)
        if (!_stricmp(g_clDefs[i].id.c_str(), id.c_str()))
            return (int)i;
    return -1;
}

// an id as somebody types it: the project's own (mods/revived_characters) don't end in _m
static int ClFindTyped(const std::string& id)
{
    int d = ClFind(id);
    return d >= 0 ? d : ClFind(ModId(id));
}

// the sequences of a model and whether it's on the player's bones
static bool ClReadModel(ClDef& d)
{
    std::string m;
    if (!GameFileRead(d.model.c_str(), m) || m.size() < 180 || memcmp(m.data(), "IDST", 4))
        return false;
    int bones = *(const int*)(m.data() + 140), at = *(const int*)(m.data() + 144);
    bool rigged = false;
    for (int i = 0; i < bones && i < 256 && at > 0 && (size_t)at + (i + 1) * 112 <= m.size(); i++)
        rigged |= !_strnicmp(m.data() + at + i * 112, "Bip01", 5);
    d.loose = d.placed || !rigged;
    int count = *(const int*)(m.data() + 164);
    if (d.kind == CL_CHARACTER && count < 100) // (Half-Life's have 77: the player would stand there in the wrong poses)
    {
        Log("custom looks: '%s': %s has %d animations, not Counter-Strike 1.6's 111: it isn't one of its player models", d.id.c_str(),
            d.model.c_str(), count);
        return false;
    }
    at = *(const int*)(m.data() + 168);
    d.idle = d.walk = -1;
    int run = -1;
    for (int i = 0; i < count && i < 512 && at > 0 && (size_t)at + (i + 1) * 176 <= m.size(); i++)
    {
        char label[33] = {};
        memcpy(label, m.data() + at + i * 176, 32);
        _strlwr_s(label);
        auto is = [&](const std::string& want, const char* like) {
            return want.empty() ? strstr(label, like) != nullptr && !strstr(label, "crouch") : !_stricmp(want.c_str(), label);
        };
        if (d.idle < 0 && is(d.idleName, "idle"))
            d.idle = i;
        if (d.walk < 0 && is(d.walkName, "walk"))
            d.walk = i;
        if (run < 0 && d.walkName.empty() && is("", "run"))
            run = i;
    }
    d.idle = (std::max)(0, d.idle);
    d.walk = run >= 0 ? run : d.walk >= 0 ? d.walk : d.idle;
    return true;
}

static void ClPrecache(PrecacheFn model, PrecacheFn sound, const char* map, bool again)
{
    int ready = 0;
    if (!again)
        MzReadFiles();
    for (auto& d : g_clDefs)
    {
        if (!again)
        {
            CwDef maps;
            maps.maps = d.maps;
            d.ready = false;
            if (!map || !CwMapMatches(maps, map))
                continue;
            if (d.kind == CL_ZOMBIE)
            {
                d.ready = g_mzFiles.count(d.id) != 0;
                ready += d.ready;
                if (!d.ready)
                    Log("custom looks: the zombie '%s' (%s): its models weren't made: launcher.log says why", d.id.c_str(), d.mod.c_str());
            }
            else if (!GameFileExists(d.model.c_str()) || !ClReadModel(d))
            {
                Log("custom looks: '%s' (%s): %s isn't in the game's files: not on this map", d.id.c_str(), d.mod.c_str(), d.model.c_str());
                continue;
            }
            else
            {
                if (d.shot && !CsPrecache(d.shot.get(), d.id, model, sound, true))
                    d.shot = nullptr;
                if (d.kind == CL_CHARACTER)
                    McPrecache(d.own, d.id, model, sound, true);
                d.ready = true;
                ready++;
            }
        }
        else if (d.ready && d.shot)
            CsPrecache(d.shot.get(), d.id, model, sound, false);
        else if (d.ready && d.kind == CL_CHARACTER)
            McPrecache(d.own, d.id, model, sound, false);
        if (d.ready && !ClOnPlayer(d)) // (a character's is loaded by the client by its name)
            model(CwIntern(d.model));
        if (d.ready && d.kind == CL_ZOMBIE)
        {
            std::vector<std::string> claws; // (several classes may have the same. Not loaded with the map, putting them on closes the match)
            auto& all = g_mzFiles[d.id].claws;
            for (auto kv = all.begin(); kv != all.end();)
            {
                if (std::find(claws.begin(), claws.end(), kv->second) == claws.end())
                {
                    if (!GameFileExists(kv->second.c_str())) // (the class's own stay)
                    {
                        kv = all.erase(kv);
                        continue;
                    }
                    claws.push_back(kv->second);
                    model(CwIntern(kv->second));
                }
                ++kv;
            }
        }
    }
    if (!again && !g_clDefs.empty())
        Log("custom looks: %d characters, accessories, pets and zombies defined, %d on %s", (int)g_clDefs.size(), ready, map ? map : "?");
}

// ---- the choices, kept by the player's name
static std::string ClFile()
{
    std::string dir = g_dir;
    if (!dir.empty() && dir.back() != '\\' && dir.back() != '/')
        dir += "\\";
    return dir + "botassist_looks.txt";
}

static void ClLoadChoices()
{
    g_clSavedRead = true;
    FILE* f = fopen(ClFile().c_str(), "rb");
    if (!f)
        return;
    char line[512];
    while (fgets(line, sizeof(line), f) && g_clSaved.size() < 200)
    {
        // name <tab> kind <tab> id
        char *a = strchr(line, '\t'), *b = a ? strchr(a + 1, '\t') : nullptr;
        if (!b)
            continue;
        *a = *b = 0;
        std::string id = b + 1;
        while (!id.empty() && (unsigned char)id.back() <= ' ')
            id.pop_back();
        ClPlayer& p = g_clSaved[line];
        int kind = CgWord(a + 1, g_clKindNames, CL_KINDS);
        if (kind >= 0)
            p.choice[kind] = id;
        else if (!strcmp(a + 1, "knife"))
            p.knife = id;
    }
    fclose(f);
}

static bool MiFromItem(const ClPlayer& p, int kind); // mod_items.inl
static bool MiCharacterWaits(const ClPlayer& p, unsigned char* pl);

// a bot wears the characters of its own team (the zombie modes make everybody a counter-terrorist)
static bool ClBotFits(const ClDef& d, int team)
{
    return d.kind != CL_CHARACTER || !d.team || d.team == team || ZombieMode(GameMode());
}

// the mod's character a player is while they're human, -1 for the game's: its model, voices, ability, levels and the places of the
// accessories all ask here
static int ClWorn(const ClPlayer& p, unsigned char* pl)
{
    int def = p.choice[CL_CHARACTER].empty() ? -1 : ClFind(p.choice[CL_CHARACTER]);
    if (def < 0 || !pl || !g_clDefs[def].ready || g_clDefs[def].kind != CL_CHARACTER)
        return -1;
    if (p.botLevel >= 0 ? !ClBotFits(g_clDefs[def], *(int*)(pl + 0x6c)) : MiCharacterWaits(p, pl))
        return -1;
    return def;
}
static void ClSaveChoices(const ClPlayer& p)
{
    if (p.name.empty() || p.name.find_first_of("\t\r\n") != std::string::npos)
        return;
    ClPlayer& s = g_clSaved[p.name];
    for (int k = 0; k < CL_KINDS; k++)
        s.choice[k] = MiFromItem(p, k) ? "" : p.choice[k];
    s.knife = p.knifeItem ? "" : p.knife;
    FILE* f = fopen(ClFile().c_str(), "wb");
    if (!f)
        return;
    for (auto& kv : g_clSaved)
    {
        for (int k = 0; k < CL_KINDS; k++)
            if (!kv.second.choice[k].empty())
                fprintf(f, "%s\t%s\t%s\n", kv.first.c_str(), g_clKindNames[k], kv.second.choice[k].c_str());
        if (!kv.second.knife.empty())
            fprintf(f, "%s\tknife\t%s\n", kv.first.c_str(), kv.second.knife.c_str());
    }
    fclose(f);
}

// ---- on the players
static bool ClHides(void* ent, void* host)
{
    for (auto& h : g_clHidden)
        if (h.first == ent)
            return h.second == host;
    return false;
}

static void ClHookPack()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x10 };
    if (!g_ztAddToFullPack && !ZhDetour(MP_ZT_ADDTOFULLPACK, code, sizeof(code), (void*)ZtHookedAddToFullPack, (void**)&g_ztAddToFullPack))
        Log("custom looks: AddToFullPack isn't the expected one: players see their own accessories");
}

static bool ClThere(const ClThing& t)
{
    return t.edict && t.level == g_nav.level && *(int*)t.edict == 0 && PrivateOf(t.edict) == t.priv &&
           !(F<int>(Vars(t.edict), EV_FLAGS) & SG_FL_KILLME);
}

static void ClTakeOff(ClThing& t)
{
    if (ClThere(t))
        SgKill(t.edict);
    void* e = t.edict;
    g_clHidden.erase(std::remove_if(g_clHidden.begin(), g_clHidden.end(), [&](const std::pair<void*, void*>& h) { return h.first == e; }),
                     g_clHidden.end());
    t = ClThing();
}

static void ClAnim(unsigned char* v, int sequence)
{
    F<int>(v, SF_EV_SEQUENCE) = sequence;
    F<float>(v, SF_EV_FRAME) = 0;
    F<float>(v, SF_EV_ANIMTIME) = Now();
    F<float>(v, SF_EV_FRAMERATE) = 1.0f;
}

static bool ClPutOn(void* e, ClThing& t, int def, V3 at)
{
    const ClDef& d = g_clDefs[def];
    ClTakeOff(t);
    void* x = SgSpawnTarget(at, CwIntern(d.model));
    if (!x)
        return false;
    unsigned char* v = Vars(x);
    F<int>(v, EV_SOLID_OFS) = SG_SOLID_NOT;
    F<float>(v, SF_EV_SCALE) = d.scale;
    ClAnim(v, d.idle);
    if (d.kind != CL_PET && !d.loose)
    {
        F<int>(v, SG_EV_MOVETYPE) = SF_MOVETYPE_FOLLOW;
        F<void*>(v, SF_EV_AIMENT) = *(void**)(Vars(e) + EV_CONTAINING_ENTITY);
    }
    else
        F<int>(v, SG_EV_MOVETYPE) = SG_MOVETYPE_NOCLIP;
    t.def = def;
    t.level = g_nav.level;
    t.edict = x;
    t.priv = PrivateOf(x);
    t.pos = at;
    t.yaw = ((float*)(Vars(e) + EV_ANGLES))[1];
    t.shotAt = Now() + 1;
    return true;
}

static void ClMove(void* e, V3 at, float yaw)
{
    unsigned char* v = Vars(e);
    float o[3] = { at.x, at.y, at.z };
    ((SgSetOriginFn)(SG_UTIL_SETORIGIN + g_mpDelta))(v, o);
    float* ang = (float*)(v + EV_ANGLES);
    ang[0] = ang[2] = 0;
    ang[1] = yaw;
}

// the floor under (or a step above) a point
static bool ClFloor(V3 at, void* skip, float up, float down, float& z)
{
    TraceResult tr;
    Trace(at + V3{ 0, 0, up }, at - V3{ 0, 0, down }, skip, 1, tr);
    z = tr.vecEndPos[2];
    return tr.flFraction < 1.0f && !tr.fStartSolid;
}

static void ClPetFrame(void* e, ClThing& t, float dt)
{
    const ClDef& d = g_clDefs[t.def];
    unsigned char* v = Vars(t.edict);
    V3 me = Origin(e), feet = me - V3{ 0, 0, 36 };
    float now = Now(), ownerYaw = ((float*)(Vars(e) + EV_VANGLE))[1] / RAD;
    V3 goal = feet;
    if (d.fly)
        goal = me + V3{ -cosf(ownerYaw) * 30 + sinf(ownerYaw) * d.distance * 0.7f, -sinf(ownerYaw) * 30 - cosf(ownerYaw) * d.distance * 0.7f,
                        24 + 5 * sinf(now * 2.5f) };
    V3 to = goal - t.pos;
    float flat = sqrtf(to.x * to.x + to.y * to.y), whole = Len(to), z;
    bool walking = d.fly ? whole > 12 : flat > d.distance * (t.walking ? 1.0f : 1.4f);
    if (whole > 900 || (walking && t.stuckAt > 0 && now > t.stuckAt + 2.0f)) // left behind: next to its owner again
    {
        t.pos = d.fly ? goal : feet - V3{ cosf(ownerYaw) * 30, sinf(ownerYaw) * 30, 0 };
        TraceResult tr;
        if (!d.fly && (!Trace(me, t.pos + V3{ 0, 0, 20 }, e, 1, tr) || !ClFloor(t.pos, e, 30, 120, z)))
            t.pos = feet;
        else if (!d.fly)
            t.pos.z = z;
        t.stuckAt = 0;
        walking = false;
    }
    else if (walking && d.fly)
    {
        t.pos = t.pos + to * (std::min)(1.0f, dt * 5.0f);
        t.yaw = flat > 20 ? atan2f(to.y, to.x) * RAD : ownerYaw * RAD;
    }
    else if (walking)
    {
        float step = (std::min)(flat, d.speed * (flat > 250 ? 1.6f : 1.0f) * dt);
        V3 dir = { to.x / flat, to.y / flat, 0 }, next = t.pos + dir * step;
        TraceResult tr;
        bool clear = Trace(t.pos + V3{ 0, 0, 20 }, next + V3{ 0, 0, 20 } + dir * 8.0f, e, 1, tr);
        if (clear && ClFloor(next, e, 20, 300, z))
        {
            next.z = z;
            t.pos = next;
            t.stuckAt = 0;
        }
        else if (t.stuckAt == 0)
            t.stuckAt = now;
        t.yaw = atan2f(to.y, to.x) * RAD;
    }
    else
    {
        t.stuckAt = 0;
        if (!d.fly && ClFloor(t.pos, e, 20, 300, z)) // (a lift, a floor that goes)
            t.pos.z = z;
    }
    if (walking != t.walking)
    {
        t.walking = walking;
        ClAnim(v, walking ? d.walk : d.idle);
    }
    if (d.shot && now >= t.shotAt && (F<float>(Vars(e), EV_MAXSPEED) > 1.0f || !CgRoundWaits()))
    {
        t.shotAt = now + (std::max)(0.2f, d.shot->rate);
        V3 from = t.pos + V3{ 0, 0, d.fly ? 0.0f : 18.0f };
        void* best = nullptr;
        float near_ = d.range;
        ForEntitiesNear(from, d.range, [&](void* x) {
            float l = Len(Center(x) - from);
            TraceResult tr;
            if (l < near_ && SfEnemy(x, e) && (Trace(from, Center(x), e, 0, tr) || tr.pHit == x))
                best = x, near_ = l;
        });
        if (best && near_ > 1)
        {
            V3 dir = (Center(best) - from) * (1.0f / near_);
            t.yaw = atan2f(dir.y, dir.x) * RAD;
            CwSound(t.edict, d.shot->sounds);
            CsFire(e, d.shot, from, dir, true);
        }
    }
    ClMove(t.edict, t.pos + V3{ 0, 0, d.offset.z }, t.yaw + d.yaw); // (a model whose feet aren't at its origin)
}

static void ClThingFrame(void* e, int i, int kind, float dt)
{
    ClPlayer& p = g_clPlayers[i];
    ClThing& t = p.things[kind];
    int def = p.choice[kind].empty() ? -1 : ClFind(p.choice[kind]);
    if (def >= 0 && (!g_clDefs[def].ready || g_clDefs[def].kind != kind))
        def = -1;
    if (def < 0 || (t.def >= 0 && t.def != def) || (t.def >= 0 && !ClThere(t)))
        ClTakeOff(t);
    if (def < 0)
        return;
    const ClDef& d = g_clDefs[def];
    V3 me = Origin(e);
    if (t.def < 0 && !ClPutOn(e, t, def, kind == CL_PET ? me - V3{ 0, 0, 36 } : me))
        return;
    if (kind == CL_PET)
    {
        ClPetFrame(e, t, dt);
        return;
    }
    if (d.loose)
    {
        unsigned char* v = Vars(e);
        float yaw = ((float*)(v + EV_VANGLE))[1], a = yaw / RAD;
        bool ducking = (F<int>(v, EV_FLAGS) & 0x4000) != 0; // FL_DUCKING
        V3 off = d.offset;
        int own = ClWorn(p, (unsigned char*)PrivateOf(e));
        if (own >= 0 && kind != CL_BODY) // (their character wears them somewhere else)
            off = off + ApMoved(g_clDefs[own].key, kind == CL_BACK);
        V3 at = me + V3{ cosf(a) * off.x + sinf(a) * off.y, sinf(a) * off.x - cosf(a) * off.y, off.z - (ducking && off.z > 15 ? 10.0f : 0.0f) };
        ClMove(t.edict, at, yaw + d.yaw);
        memcpy(Vars(t.edict) + EV_VELOCITY, v + EV_VELOCITY, sizeof(float) * 3);
    }
    bool hidden = ClHides(t.edict, e);
    if (hidden == p.seeOwn)
    {
        void* x = t.edict;
        if (hidden)
            g_clHidden.erase(std::remove_if(g_clHidden.begin(), g_clHidden.end(), [&](const std::pair<void*, void*>& h) { return h.first == x; }),
                             g_clHidden.end());
        else
            g_clHidden.push_back({ x, e });
    }
}

typedef char* (*ClInfoValueFn)(char* info, const char* key);
static const DWORD CL_INFO_VALUE = 0x121d3c1c; // mp.dll's engine function pointer, pfnInfoKeyValue

// the model of a player's class: mp.dll's table, 166 rows of 12 bytes
static const char* ClClassModel(unsigned char* pl)
{
    int cls = pl ? *(int*)(pl + 0xcd4) : 0;
    if (cls < 1 || cls >= 0xa6)
        return nullptr;
    const char* name = *(const char**)(0x11d3d058 + g_mpDelta + cls * 12);
    return name && Readable((void*)name, 1) && *name ? name : nullptr;
}

static bool OmIsZombie(int i); // other_goals.inl
// human: as one; else a zombie, or nobody of the two (a giant)
static void ClCharacterFrame(void* e, int i, bool human)
{
    ClPlayer& p = g_clPlayers[i];
    if (Now() < p.checkAt && Now() > p.checkAt - 1)
        return;
    p.checkAt = Now() + 0.25f;
    unsigned char* pl = (unsigned char*)PrivateOf(e);
    int def = human ? ClWorn(p, pl) : MzWorn(p, pl);
    ClInfoValueFn value = *(ClInfoValueFn*)(CL_INFO_VALUE + g_mpDelta);
    char* info = g_GetInfoKeyBuffer ? g_GetInfoKeyBuffer(e) : nullptr;
    const char* now = value && info ? value(info, "model") : nullptr;
    if (!now || !g_SetClientKeyValue)
        return;
    if (p.shownKey.empty())
        if (const char* own = MzGames(now))
            p.shownKey = now, p.ownKey = own;
    if (p.shownKey.empty()) // one of ours put on before they were somebody else to us (a new name): the game's is their class's
        for (auto& d : g_clDefs)
            if (d.kind == CL_CHARACTER && !_stricmp(d.key.c_str(), now))
            {
                const char* own = ClClassModel(pl);
                if (own && _stricmp(own, now))
                    p.shownKey = now, p.ownKey = own;
                break;
            }
    if (def < 0 && p.shownKey.empty())
        return;
    std::string shown = now, want;
    if (def >= 0)
        want = human ? g_clDefs[def].key : MzBody(g_clDefs[def], !p.shownKey.empty() && shown == p.shownKey ? p.ownKey : shown);
    if (want.empty())
        def = -1;
    if (!p.shownKey.empty() && shown == p.shownKey)
    {
        if (def >= 0 && want == shown)
            return;
        bool zombies = MzGames(now) != nullptr;
        p.shownKey.clear(); // (before: while it's there the game can't put its own back, mod_model_names.inl)
        if (human && zombies) // (a human again, and the game didn't say so yet)
        {
            if (const char* own = ClClassModel(pl))
                g_SetClientKeyValue(i, info, "model", own);
            return;
        }
        if (!p.ownKey.empty() && human != zombies) // another one, or none: the game's first (a zombie's is set by the game)
            g_SetClientKeyValue(i, info, "model", p.ownKey.c_str());
        if (!human)
        {
            const char* own = GameMode() == 30 && IsZgPlayerClass(pl) ? ClClassModel(pl) : nullptr;
            if (own && _stricmp(own, now)) // (a giant's: the game asked for it once, while the character was still on)
                g_SetClientKeyValue(i, info, "model", own);
            return;
        }
    }
    else
        p.ownKey = shown;
    if (def < 0)
        return;
    g_SetClientKeyValue(i, info, "model", want.c_str());
    p.shownKey = want;
    static int reports = 0;
    if (reports++ < 40)
        Log("custom looks: '%s' is the %s %s (the game's: %s)", p.name.c_str(), human ? "character" : "zombie", p.shownKey.c_str(), p.ownKey.c_str());
}

// a bot's character is drawn among all there are for its side, the game's and the mods' ones, each with the same chance (the user, 2026-12-28:
// it was a percentage of the bots for each of the mods', and nine characters with 3 % took a quarter of them)
static void ClBotCharacter(ClPlayer& p, void* bot, int team)
{
    MatchBot* rb = RoomBotOf(bot, StateFor(bot));
    if (rb && (rb->character > 0 || !rb->allowCharacter.empty()))
        return; // (chosen for it in the AI settings)
    std::vector<const ClDef*> ours;
    for (auto& d : g_clDefs)
        if (d.kind == CL_CHARACTER && d.ready && d.bots && ClBotFits(d, team))
            ours.push_back(&d);
    size_t all = ours.size() + cfg.characters[team].size(), which = all ? (size_t)rand() % all : 0;
    if (which < ours.size())
        p.choice[CL_CHARACTER] = ours[which]->id;
}

static void ClBotChoices(ClPlayer& p, void* bot, int team)
{
    p.botLevel = g_nav.level;
    for (auto& c : p.choice)
        c.clear();
    ClBotCharacter(p, bot, team);
    if (!g_roomOpts.botCostumes)
        return;
    for (size_t k = 0, first = g_clDefs.empty() ? 0 : rand() % g_clDefs.size(); k < g_clDefs.size(); k++)
    {
        const ClDef& d = g_clDefs[(first + k) % g_clDefs.size()];
        if (d.kind == CL_ZOMBIE)
        {
            if (d.ready && !MzHas(p, d) && rand() % 100 < d.bots)
                MzToggle(p, d); // (one for each class)
        }
        else if (d.kind != CL_CHARACTER && d.ready && p.choice[d.kind].empty() && rand() % 100 < d.bots)
            p.choice[d.kind] = d.id;
    }
}

// someone else in that place: their own choices
static void ClSeat(ClPlayer& p, const char* name, bool bot)
{
    if (!name || !*name || p.name == name)
        return;
    if (bot && p.botLevel >= 0 && p.botLevel == g_nav.level)
    {
        p.name = name; // (a bot gets its name after it has come in: drawn once, or each name was another chance of a character)
        return;
    }
    if (!g_clSavedRead)
        ClLoadChoices();
    for (auto& t : p.things)
        ClTakeOff(t);
    p = ClPlayer();
    p.name = name;
    auto saved = g_clSaved.find(p.name);
    if (bot || saved == g_clSaved.end())
        return;
    for (int k = 0; k < CL_KINDS; k++)
        p.choice[k] = saved->second.choice[k];
    p.knife = saved->second.knife;
}

static void ClFrame()
{
    static float last = 0;
    if (!g_pGlobals || !*g_pGlobals || (g_clDefs.empty() && g_cwDefs.empty()) || !CwMapIsCurrent())
        return;
    float now = Now(), dt = (std::max)(0.0f, (std::min)(0.1f, now - last));
    last = now;
    if (!g_clSavedRead)
        ClLoadChoices();
    if (!g_clDefs.empty())
        ClHookPack();
    auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
    int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
    for (int i = 1; i < 65; i++)
    {
        ClPlayer& p = g_clPlayers[i];
        void* e = entOf && i <= maxClients ? entOf(i) : nullptr;
        unsigned char* pl = e && *(int*)e == 0 ? (unsigned char*)PrivateOf(e) : nullptr;
        if (!pl || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Readable(pl, 0x2170))
        {
            for (auto& t : p.things)
                ClTakeOff(t);
            p.shownKey.clear();
            continue;
        }
        bool bot = (F<int>(Vars(e), EV_FLAGS) & FL_FAKECLIENT) != 0;
        const char* name = String(F<int>(Vars(e), EV_NETNAME));
        ClSeat(p, name, bot);
        int team = *(int*)(pl + 0x6c);
        if (bot && p.botLevel != g_nav.level && (team == 1 || team == 2))
            ClBotChoices(p, e, team);
        // (Zombie Giant's bosses, of either side, are nobody's soldier and no zombie to the game: they stayed the mod's character, #402)
        bool boss = GameMode() == 30 && IsZgPlayerClass(pl) && *(int*)(pl + ZG_GIANT_TYPE) != 0;
        bool human = Alive(e) && !pl[0x2166] && !OmIsZombie(i) && !boss;
        if (Alive(e)) // (the dead keep theirs: the body is drawn with it)
            ClCharacterFrame(e, i, human);
        if (!g_clDefs.empty())
            McFrame(e, i, pl);
        if (Alive(e) && !human)
            MzHands(e, p, pl);
        for (int k = CL_HEAD; k <= CL_PET; k++)
            if (human)
                ClThingFrame(e, i, k, dt);
            else if (p.things[k].def >= 0)
                ClTakeOff(p.things[k]);
        if (!bot && human && !p.knife.empty() && g_cw[i].def < 0 && (now >= p.knifeAt || now < p.knifeAt - 5))
        {
            p.knifeAt = now + 2;
            CwGive(e, p.knife.c_str(), false);
        }
    }
}

static void SafeClFrame()
{
    __try
    {
        ClFrame();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 5)
            Log("custom looks: exception 0x%08lX in the frame (ignored)", GetExceptionCode());
    }
}

// ---- choosing
static bool MiForSale(const std::string& player, const std::string& id); // mod_items.inl

static void ClChoose(void* e, int i, int def, bool any = false) // the same one again takes it off. any: to try it (cw_give)
{
    ClPlayer& p = g_clPlayers[i];
    const ClDef& d = g_clDefs[def];
    if (!any && d.kind != CL_ZOMBIE && p.choice[d.kind] != d.id && MiForSale(p.name, d.id))
    {
        ShPrintAs(e, 3, (d.name + ": you don't have it yet. Mods sell their things in the Shop: the Mod Shop, or their decoders.\n").c_str());
        return;
    }
    bool off = d.kind == CL_ZOMBIE ? MzToggle(p, d) : p.choice[d.kind] == d.id;
    if (d.kind != CL_ZOMBIE)
        p.choice[d.kind] = off ? "" : d.id;
    p.checkAt = 0;
    ClSaveChoices(p);
    ShPrintAs(e, 3, (d.name + (off ? " taken off.\n" : d.kind == CL_PET ? " follows you now.\n" : d.kind == CL_CHARACTER ? ": that's you now, while you aren't a zombie.\n" : d.kind == CL_ZOMBIE ? ": that's you when you're a zombie of its class.\n" : " put on.\n")).c_str());
}

static std::vector<int> ClReady(int menu)
{
    std::vector<int> out;
    if (menu == 3)
    {
        for (size_t k = 0; k < g_cwDefs.size(); k++)
            if (g_cwDefs[k].ready && !g_cwDefs[k].item)
                out.push_back((int)k);
    }
    else
        for (size_t k = 0; k < g_clDefs.size(); k++)
            if (g_clDefs[k].ready)
                out.push_back((int)k);
    return out;
}

static void ClMenu(void* e, int i)
{
    ClPlayer& p = g_clPlayers[i];
    g_cgPlayers[i].menu = false; // custom_guns.inl's: this one opens over it
    std::string t;
    int keys = 1 << 9;
    if (p.menu == 1)
    {
        t = "Your mods\n\n";
        size_t n[4] = { 0, CgList(-1).size(), ClReady(3).size(), ClReady(2).size() };
        const char* names[4] = { "", "Guns and grenades", "Knives", "Characters, accessories, pets and zombies" };
        for (int k = 1; k <= 3; k++)
            if (n[k])
            {
                t += std::to_string(k) + ". " + names[k] + " (" + std::to_string(n[k]) + ")\n";
                keys |= 1 << (k - 1);
            }
        if (keys == 1 << 9)
            t += "None of them has anything for this map.\n";
    }
    else
    {
        std::vector<int> list = ClReady(p.menu);
        int pages = ((int)list.size() + 5) / 6;
        if (p.page >= pages)
            p.page = 0;
        t = p.menu == 3 ? "Knives of your mods\n\n" : "Looks of your mods\n\n";
        for (int k = 0; k < 6 && p.page * 6 + k < (int)list.size(); k++)
        {
            int at = list[p.page * 6 + k];
            bool on = p.menu == 3 ? p.knife == g_cwDefs[at].id : g_clDefs[at].kind == CL_ZOMBIE ? MzHas(p, g_clDefs[at]) : p.choice[g_clDefs[at].kind] == g_clDefs[at].id;
            t += std::to_string(k + 1) + ". " + (on ? "[x] " : "") + Utf8Cut(p.menu == 3 ? g_cwDefs[at].name : g_clDefs[at].name, 40) +
                 (p.menu == 3 ? "" : std::string(" (") + g_clKindNames[g_clDefs[at].kind] + ")") + "\n";
            keys |= 1 << k;
        }
        t += "\n";
        if (p.menu == 2)
        {
            t += p.seeOwn ? "7. Don't show me my own accessories\n" : "7. Show me my own accessories\n";
            keys |= 1 << 6;
        }
        if (pages > 1)
        {
            t += "8. More\n";
            keys |= 1 << 7;
        }
        t += p.menu == 3 ? "9. The game's own knife\n" : "9. Take everything off\n";
        keys |= 1 << 8;
    }
    t += "0. Close";
    ShMenuText(e, keys, t.c_str());
}

static void ClMenuKey(void* e, int i, int menu, int key)
{
    ClPlayer& p = g_clPlayers[i];
    if (key < 1 || key > 9)
        return;
    if (menu == 1)
    {
        if (key == 1)
        {
            g_cgPlayers[i].group = -1;
            g_cgPlayers[i].page = 0;
            CgMenu(e, g_cgPlayers[i]);
        }
        else if (key <= 3)
        {
            p.menu = key == 2 ? 3 : 2;
            p.page = 0;
            ClMenu(e, i);
        }
        return;
    }
    if (key == 9)
    {
        if (menu == 3)
        {
            p.knife.clear();
            p.knifeItem = false;
            g_cw[i] = CwPlayer();
            ShPrintAs(e, 3, "Your knife is the game's own again, from the next time you draw it.\n");
        }
        else
            for (auto& c : p.choice)
                c.clear();
        p.checkAt = 0;
        ClSaveChoices(p);
        return;
    }
    p.menu = menu;
    if (key == 7 && menu == 2)
        p.seeOwn = !p.seeOwn;
    else if (key == 8)
        p.page++;
    else
    {
        std::vector<int> list = ClReady(menu);
        size_t at = (size_t)(p.page * 6 + key - 1);
        if (key > 6 || at >= list.size())
            return;
        if (menu == 2)
            ClChoose(e, i, list[at]);
        else
        {
            p.knife = g_cwDefs[list[at]].id;
            p.knifeItem = false;
            ClSaveChoices(p);
            CwGive(e, p.knife.c_str(), true);
            p.menu = 0;
            return;
        }
    }
    ClMenu(e, i);
}

// true: the command stops here
static bool ClPlayerCommand(void* player, const std::string& c)
{
    int i = CwIndex(player);
    if (!i || !CwMapIsCurrent() || (g_clDefs.empty() && g_cwDefs.empty() && !CgOn()))
        return false;
    ClPlayer& p = g_clPlayers[i];
    if (c.compare(0, 5, "radio") == 0)
        p.menu = 0;
    if (c == "menuselect" && p.menu)
    {
        int menu = p.menu;
        p.menu = 0;
        const char* a = g_CmdArgv(1);
        ClMenuKey(player, i, menu, a ? atoi(a) : 0);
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
        p.menu = 0; // custom_guns.inl's opens over ours
    if (t == "/mods" || t == "/looks" || t == "/look")
    {
        p.menu = t == "/mods" ? 1 : 2;
        p.page = 0;
        ClMenu(player, i);
        return true;
    }
    if (t.compare(0, 6, "/look "))
        return false;
    int d = ClFindTyped(t.substr(6));
    if (d >= 0 && g_clDefs[d].ready)
        ClChoose(player, i, d);
    else
        ShPrintAs(player, 3, "There's nothing with that id on this map. /looks shows them all.\n");
    return true;
}

// ---- console (cw_list and cw_give, custom_weapons.inl)
static bool ClConsoleList()
{
    for (auto& d : g_clDefs)
        Con("  %-16s %-24s %-20s %s, %s\n", d.id.c_str(), d.name.c_str(), d.mod.c_str(), g_clKindNames[d.kind],
            d.ready ? "on this map" : "not on this map (its maps list, or its model is missing)");
    return !g_clDefs.empty();
}

static bool ClConsoleGive(void* you, const char* id)
{
    int d = ClFindTyped(id), i = CwIndex(you);
    if (d < 0 || !i)
        return false;
    if (!g_clDefs[d].ready)
        Con("cw_give: '%s' isn't on this map (its maps list, or its model is missing)\n", id);
    else
        ClChoose(you, i, d, true);
    return true;
}
