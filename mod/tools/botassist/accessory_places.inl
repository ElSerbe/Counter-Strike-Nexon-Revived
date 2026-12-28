// ---------------------------------------------------------------- where a mod's character wears the game's accessories ("places", mods)
// The game has a table with a row for each of its characters (models/costume/costume_class.csv): for each of 25 places, a bone, how far
// from it, a tilt and a size. A mod's character is worn over one of the game's, so its hats and bags go where that one has them, and on
// a taller head or a wider back they float or sink. In mod.json, "places" of a character moves them:
//     "places": { "head": { "bone": "Bip01 Head", "move": [1, 0, 2.5], "turn": [5, 0, 0], "scale": 1.15 }, "back": { ... } }
//   head, face, back, hips, arm, or the number of one of the 25 (the column of costume.csv). "face" without its own follows "head".
//   move: forward, right and up from where it would be; turn: leaning back, leaning to the right, turned to the left, in degrees.
//   bone: another of the model's bones for the head, the back, the hips or the arm (the game knows four, by their names in the biped).
// client.dll 0x02ace8b0 (StudioModelRenderer's StudioSetUpTransform, only called through its vtables) places each model before it's
// drawn. For an accessory (entity +0xd84 == 1; +0xe54: whoever wears it, +0xe58: how it's fixed, +0xe5c: the place) it makes the matrix
// at renderer +0x40a0 from one of the four bones the wearer's model left in its entity (+0xd90) when it was drawn: which bones those
// are is in the model (model_t +0x1d0, by their names, when it's loaded). So the matrix is changed after it, and the four numbers of
// a mod's model when a player with it is about to be drawn. On each PC, for everybody seen: by the name of their model, from
// csnzmods/items.json ("places", ModItems.cs). Seen in the game, 2026-12-23.
// In the menus nobody wears it: one entity draws the body (models/shop/s_player/<the item>-shop.mdl) and then each accessory, with the
// number of the class at +0xe50. The game looks for it by the item's name, and a mod's character ("csnzmod7605") isn't in its table: -1,
// and it took the place of a player who isn't there (#325: the hat out of its place in the loadout's window, or not seen). It gets the
// class of the game's character it's over, as in the match, and the mod's "places". Seen in the game, 2026-12-24.
static const DWORD AP_SETUP = 0x02ace8b0, AP_SLOTS[2] = { 0x03162460, 0x0316ba54 } /* the game's renderer and the one it's made from */;
static const int AP_COUNT = 25, AP_HEAD = 100, AP_FACE = 101, AP_BACK = 102, AP_HIPS = 103, AP_ARM = 104;
struct ApPlace
{
    int place = 0; // 0-24, or one of the groups
    std::string bone;
    float m[3][4]; // in the accessory's own axes: forward, left, up
    float move[3] = { 0, 0, 0 };
};
static std::map<std::string, std::vector<ApPlace>> g_apOf; // by the character's model, in lower case; filled once, with the items
typedef void(__fastcall* ApSetupFn)(unsigned char* self, void* edx, int player);
static ApSetupFn g_apSetup = nullptr;
static const std::vector<ApPlace>* g_apMenu = nullptr; // the places of the last body drawn in a menu, and its class if it's a mod's
static int g_apMenuClass = 0;
static DWORD g_apClient = 0, g_apHw = 0;

static int ApGroup(int place)
{
    static const unsigned char groups[AP_COUNT] = { 0, 2, 3, 1, 0, 0, 0, 4, 1, 3, 1, 1, 0, 1, 1, 1, 3, 0, 1, 1, 0, 0, 2, 0, 1 };
    return place >= 0 && place < AP_COUNT ? AP_HEAD + groups[place] : -1;
}

// turned: about what's up, then leaning back, then to the right; and its size
static void ApMatrix(ApPlace& p, const float* turn, float scale)
{
    float a = turn[2] / RAD, b = turn[0] / RAD, c = turn[1] / RAD;
    float z[3][3] = { { cosf(a), -sinf(a), 0 }, { sinf(a), cosf(a), 0 }, { 0, 0, 1 } }, y[3][3] = { { cosf(b), 0, -sinf(b) }, { 0, 1, 0 }, { sinf(b), 0, cosf(b) } },
          x[3][3] = { { 1, 0, 0 }, { 0, cosf(c), -sinf(c) }, { 0, sinf(c), cosf(c) } }, zy[3][3];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++)
            zy[i][k] = z[i][0] * y[0][k] + z[i][1] * y[1][k] + z[i][2] * y[2][k];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 3; k++)
            p.m[i][k] = (zy[i][0] * x[0][k] + zy[i][1] * x[1][k] + zy[i][2] * x[2][k]) * scale;
    p.m[0][3] = p.move[0];
    p.m[1][3] = -p.move[1];
    p.m[2][3] = p.move[2];
}

static void ApRead(const Jv* all)
{
    if (!all || all->t != Jv::OBJ)
        return;
    int places = 0;
    for (auto& c : all->o)
    {
        std::string model = c.first;
        for (auto& ch : model)
            ch = (char)tolower((unsigned char)ch);
        if (c.second.t != Jv::OBJ || model.empty())
            continue;
        std::vector<ApPlace> list;
        for (auto& k : c.second.o)
        {
            static const struct { const char* name; int place; } names[] = { { "head", AP_HEAD }, { "face", AP_FACE }, { "back", AP_BACK }, { "hips", AP_HIPS }, { "arm", AP_ARM } };
            ApPlace p;
            p.place = isdigit((unsigned char)k.first[0]) ? atoi(k.first.c_str()) : -1;
            for (auto& n : names)
                if (!_stricmp(n.name, k.first.c_str()))
                    p.place = n.place;
            if (k.second.t != Jv::OBJ || p.place < 0 || (p.place >= AP_COUNT && p.place < AP_HEAD))
            {
                Log("accessory places: '%s': there's no place \"%s\"", model.c_str(), k.first.c_str());
                continue;
            }
            auto three = [&](const char* key, float* out, float most) {
                if (const Jv* v = k.second.get(key))
                    for (size_t i = 0; v->t == Jv::ARR && i < 3 && i < v->a.size(); i++)
                        out[i] = (std::max)(-most, (std::min)(most, (float)v->a[i].n));
            };
            float turn[3] = { 0, 0, 0 };
            three("move", p.move, 100);
            three("turn", turn, 360);
            p.bone = k.second.str("bone");
            ApMatrix(p, turn, CsNum(k.second, "scale", 1, 0.05f, 10));
            list.push_back(p);
            places++;
        }
        g_apOf[model] = list; // (without any too: ApDraw's sizes)
    }
    if (places)
        Log("accessory places: %d places of %d characters", places, (int)g_apOf.size());
}

static const ApPlace* ApFind(const std::vector<ApPlace>& list, int place)
{
    for (auto& p : list)
        if (p.place == place)
            return &p;
    return nullptr;
}

// the places of a character by its model, as the engine has it loaded: the name is what it starts with
static const std::vector<ApPlace>* ApPlacesOfModel(const char* loaded)
{
    char key[65] = {};
    if (!loaded || _strnicmp(loaded, "models/player/", 14)) // "models/player/<name>/<name>.mdl"
        return nullptr;
    strncpy_s(key, loaded, 64);
    if (char* dot = strrchr(key, '.'))
        *dot = 0;
    _strlwr_s(key);
    auto it = g_apOf.find(strrchr(key, '/') + 1);
    return it == g_apOf.end() ? nullptr : &it->second;
}

// of a player (or of the body they left) the places of their character
static const std::vector<ApPlace>* ApPlacesOf(unsigned char* e)
{
    int who = *(int*)e;
    const char* model = nullptr;
    if (who >= 1 && who <= *(int*)(MH_MAX + g_apHw) && who <= 64)
        model = (const char*)(MH_MODEL + g_apHw + (who - 1) * MH_PLAYER_SIZE);
    if (!model || !*model)
        return ApPlacesOfModel(*(const char**)(e + 0xf9c));
    char key[65] = {};
    strncpy_s(key, model, 63);
    _strlwr_s(key);
    auto it = g_apOf.find(key);
    return it == g_apOf.end() ? nullptr : &it->second;
}

// the four bones of a player's model that are kept for what's worn
static void ApBones(unsigned char* self, const std::vector<ApPlace>& list)
{
    static const int groups[4] = { AP_HEAD, AP_BACK, AP_HIPS, AP_ARM };
    unsigned char* model = *(unsigned char**)(self + 0x34);
    const char* header = *(const char**)(self + 0x44);
    if (!model || !header)
        return;
    int count = *(const int*)(header + 0x8c);
    const char* bones = header + *(const int*)(header + 0x90);
    for (int k = 0; k < 4; k++)
    {
        const ApPlace* p = ApFind(list, groups[k]);
        if (!p || p->bone.empty())
            continue;
        int* kept = (int*)(model + 0x1d0) + k;
        if (*kept >= 0 && *kept < count && !_strnicmp(bones + *kept * 0x70, p->bone.c_str(), 32))
            continue;
        for (int i = 0; i < count && i < 128; i++)
            if (!_strnicmp(bones + i * 0x70, p->bone.c_str(), 32))
                *kept = i;
    }
}

static void ApDraw(unsigned char* self, bool before)
{
    unsigned char* e = *(unsigned char**)(self + 0x30);
    if (!e)
        return;
    int& menu = *(int*)(e + 0xe50);
    if (*(int*)(e + 0xd84) != 1)
    {
        const char* model = before ? *(const char**)(self + 0x34) : nullptr;
        if (!model)
            return;
        const std::vector<ApPlace>* list = nullptr;
        if (!_strnicmp(model, "models/shop/s_player/", 21))
        {
            const MiItem* m = !_strnicmp(model + 21, "csnzmod", 7) ? MiFind(atoi(model + 28)) : nullptr;
            g_apMenuClass = m && m->kind == "character" ? m->cls : 0;
            g_apMenu = list = g_apMenuClass ? ApPlacesOfModel(m->player.c_str()) : nullptr;
        }
        else if (!g_apOf.empty())
            list = ApPlacesOfModel(model);
        if (list)
            ApBones(self, *list);
        return;
    }
    if (before && menu < 0 && g_apMenuClass > 0)
        menu = g_apMenuClass;
    int how = *(int*)(e + 0xe58), who = *(int*)(e + 0xe54), place = *(int*)(e + 0xe5c);
    if (before || (who < 1 && !menu) || how == 5 || how == 6 || how >= 8 || place < 0 || place >= AP_COUNT)
        return;
    unsigned char* (__cdecl * get)(int) = *(unsigned char*(__cdecl**)(int))(0x3a83a70 + g_apClient);
    unsigned char* owner = get && !menu && !g_apOf.empty() ? get(who) : nullptr;
    const std::vector<ApPlace>* list = menu ? g_apMenu : owner ? ApPlacesOf(owner) : nullptr;
    if (!list)
        return;
    int group = ApGroup(place);
    const ApPlace* p = ApFind(*list, place);
    if (!p)
        p = ApFind(*list, group);
    if (!p && group == AP_FACE)
        p = ApFind(*list, AP_HEAD);
    float (*m)[4] = *(float(**)[4])(self + 0x40a0); // its axes: forward, left, up; where it is
    if (!m)
        return;
    // Six of the game's characters (the mercenaries, dominique, leet, sas) wear four of the places five times as big, a pumpkin of
    // three metres: a joke of the game's that a mod's character over one of them doesn't want
    float size = sqrtf(m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0]);
    if (size > 2)
        for (int i = 0; i < 3; i++)
            for (int k = 0; k < 3; k++)
                m[i][k] /= size;
    if (!p)
        return;
    for (int i = 0; i < 3; i++)
    {
        float r[4] = { m[i][0], m[i][1], m[i][2], m[i][3] };
        for (int k = 0; k < 4; k++)
            m[i][k] = r[0] * p->m[0][k] + r[1] * p->m[1][k] + r[2] * p->m[2][k] + (k == 3 ? r[3] : 0);
    }
}

static void SafeApDraw(unsigned char* self, bool before)
{
    __try
    {
        ApDraw(self, before);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int faults = 0;
        if (faults++ < 3)
            Log("accessory places: exception 0x%08lX", GetExceptionCode());
    }
}

static void __fastcall HookedApSetup(unsigned char* self, void* edx, int player)
{
    bool ours = g_miState == 2;
    if (ours)
        SafeApDraw(self, true);
    g_apSetup(self, edx, player);
    SafeVw(self, false); // view_weapon.inl: the size of the weapon in hand
    if (ours)
        SafeApDraw(self, false);
}

static void InstallAccessoryPlaces(HMODULE client)
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || g_apSetup)
        return;
    g_apClient = VcDelta(client);
    g_apHw = VcDelta(hw);
    DWORD setup = AP_SETUP + g_apClient, old;
    bool ok = true;
    for (DWORD slot : AP_SLOTS)
        ok = ok && Readable((void*)(slot + g_apClient), 4) && *(DWORD*)(slot + g_apClient) == setup;
    for (int k = 0; ok && k < 2; k++)
    {
        DWORD* slot = (DWORD*)(AP_SLOTS[k] + g_apClient);
        g_apSetup = (ApSetupFn)setup;
        if (VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        {
            *slot = (DWORD)(void*)HookedApSetup;
            VirtualProtect(slot, 4, old, &old);
        }
    }
    Log("accessory places: %s", ok ? "ok" : "client.dll isn't the expected one: the mods' characters wear them where the game's do");
}

// a mod's accessory that isn't on the bones (custom_looks.inl): moved as much
static V3 ApMoved(const std::string& model, bool back)
{
    std::string key = model;
    for (auto& ch : key)
        ch = (char)tolower((unsigned char)ch);
    auto it = g_miState == 2 ? g_apOf.find(key) : g_apOf.end();
    const ApPlace* p = it == g_apOf.end() ? nullptr : ApFind(it->second, back ? AP_BACK : AP_HEAD);
    return p ? V3{ p->move[0], p->move[1], p->move[2] } : V3{ 0, 0, 0 };
}
