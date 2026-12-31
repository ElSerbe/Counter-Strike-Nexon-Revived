// ---------------------------------------------------------------- a HUD of the player's own
// Bin\botassist_hud.json, written by the launcher's HUD window (launcher/HudEditor.cs) from one of its own, the player's or a
// mod's: which of the game's parts aren't drawn, and what is instead. Read again when it changes, also in the middle of a match.
//     { "on": true, "name": "...", "hide": [ "health", "armor", "ammo", "money", "clock", "kills", "plates", "score", "flashlight", "icons", "radar", "speed" ],
//       "elements": [
//         { "type": "text", "text": "{health}", "at": "bottom left", "x": 40, "y": 30, "size": 48, "color": "#ffffff" },
//         { "type": "bar", "value": "health", "most": "maxhealth", "at": "bottom left", "x": 40, "y": 20, "w": 240, "h": 8 },
//         { "type": "box", "rainbow": true, "turn": 6, "spread": 430, ... }, { "type": "picture", "file": "resource/hud/mine", ... } ] }
// Measures: on a screen 1080 high, scaled with the player's. "at" is the corner, the edge or the middle they are counted from.
// Everything comes from what the client knows (the HUD's own messages), so it's right for the guests of a room as well.
//
// The game's parts keep running (the clock counts, the messages arrive) but with the colours' writing turned off while they draw:
// each part is an object in client.dll's gHUD whose fourth virtual function draws it. The crosshair is drawn by the ammunition's,
// and is let through (HookedVcDraw, view_options.inl); so is the radar, which is drawn by the health's. "plates": what is under the
// numbers, with the character's face. "speed" is a panel of its own, painted apart from all of them, and isn't painted. The night
// vision's goggles go with the flashlight, but not what's seen through them: it's asked to draw as with the HUD hidden.
typedef int(__fastcall* HcDrawFn)(void* self, void* edx, float time);
struct HcPart
{
    const char* name;
    DWORD object, table, draw;
    HcDrawFn original;
    bool hidden;
};
static HcPart g_hcParts[] = {
    { "health", 0x03b46634, 0x031633cc, 0x02a41bf0 }, { "armor", 0x03b48468, 0x031632b0, 0x02a25960 },
    { "ammo", 0x03b46588, 0x031630d0, 0x02a1bb00 },   { "money", 0x03b48c30, 0x03163100, 0x02a1b3b0 },
    { "clock", 0x03b48c6c, 0x030f7a38, 0x028205a0 },  { "kills", 0x03b48838, 0x03161af8, 0x02a2dcd0 },
    { "plates", 0x03b49294, 0x031631c0, 0x02a9fb40 }, { "score", 0x03b49c60, 0x031658a0, 0x02a75770 },
    { "flashlight", 0x03b484b8, 0x031632e0, 0x02a3ae60 }, { "icons", 0x03b489b0, 0x03163250, 0x02ac6fd0 },
    { "flashlight", 0x03b48d1c, 0x03163280, 0x02aa7000 }, // HC_NIGHT
};
static const int HC_PARTS = sizeof(g_hcParts) / sizeof(g_hcParts[0]), HC_NIGHT = HC_PARTS - 1;
static const DWORD HC_HEALTH = 0x03b46648, HC_ARMOR = 0x03b4848c, HC_MONEY = 0x03b48c44, HC_WEAPON = 0x03b465a4, HC_AMMO = 0x03a7eb94, HC_CLOCK = 0x03b48c88,
                   HC_HIDE = 0x03a83dec, HC_SCORES = 0x03de9230, HC_TEAMS = 0x03e42954, HC_LOCAL = 0x03b45a88, HC_TIME = 0x03a83dbc;

struct HcRule // "armor > 0"
{
    std::string value;
    int op = 0; // 0 none, 1 <, 2 >, 3 =, 4 !=
    float than = 0;
};
struct HcElement
{
    int type = 0; // 0 text, 1 bar, 2 box, 3 picture
    int ax = 0, ay = 0; // 0 left/top, 1 the middle, 2 right/bottom
    float x = 0, y = 0, w = 0, h = 0, size = 24, slant = 0;
    int align = -1, parts = 0, fill = 0; // fill: 0 to the right, 1 to the left, 2 up, 3 down
    bool bold = false, shadow = true, blink = false;
    bool rainbow = false; // every color of it, along the element: "turn" seconds to go round (0: still), "spread" how wide a whole one is
    float turn = 6, spread = 430;
    unsigned char color[4] = { 255, 255, 255, 255 }, back[4] = { 0, 0, 0, 0 }, low[4] = { 255, 60, 50, 255 };
    std::string text, font, value, most, file;
    HcRule when, warn;
    int texture = -1; // -2: the file isn't there
};
struct HcHud
{
    bool on = false;
    std::string name;
    std::vector<HcElement> elements;
};
static HcHud g_hcHud;
static bool g_hcReady = false, g_hcTried = false;
static int g_hcMuted = 0; // inside a hidden part's drawing
typedef void(APIENTRY* HcMaskFn)(unsigned char, unsigned char, unsigned char, unsigned char);
static HcMaskFn g_hcMask;
typedef int(__fastcall* HcRadarFn)(void* self, void* edx, float time);
typedef int(__fastcall* HcRadarTooFn)(void* self, void* edx);
static HcRadarFn g_hcRadar;
static HcRadarTooFn g_hcRadarToo; // the other radar
static bool g_hcNoRadar = false, g_hcNoSpeed = false;
typedef void(__fastcall* HcPaintFn)(void* self, void* edx, int repaint, int allow);
static HcPaintFn g_hcSpeed; // PlayerNumberInfoPanel's PaintTraverse

// what the crosshair draws in the middle of the ammunition's part is seen
static void HcLetThrough(bool on)
{
    if (g_hcMuted && g_hcMask)
        g_hcMask(on, on, on, on);
}

// the surface keeps the last text until something else is drawn, by then maybe with other measures: "$16000" came out 14 lines higher
static void HcFlush()
{
    void* surf = ((ClGetSurfaceFn)(CL_SURFACE + g_aotHud.delta))();
    if (surf)
        Vcall(surf, 0x118);
}

static void __fastcall HookedHcSpeed(void* self, void* edx, int repaint, int allow)
{
    if (!(g_hcNoSpeed && g_hcHud.on))
        g_hcSpeed(self, edx, repaint, allow);
}

template <int I> static int __fastcall HookedHcPart(void* self, void* edx, float time)
{
    HcPart& p = g_hcParts[I];
    if (!p.hidden || !g_hcMask || !g_hcHud.on)
        return p.original(self, edx, time);
    int r = 0;
    if (I == HC_NIGHT)
    {
        DWORD& hide = VcC<DWORD>(HC_HIDE);
        DWORD was = hide;
        hide |= 4;
        __try { r = p.original(self, edx, time); }
        __finally { hide = was; }
        return r;
    }
    HcFlush(); // (what was written before is seen, and what this one writes isn't)
    g_hcMuted++;
    g_hcMask(0, 0, 0, 0);
    __try { r = p.original(self, edx, time); }
    __finally
    {
        HcFlush();
        g_hcMuted--;
        g_hcMask(1, 1, 1, 1);
    }
    return r;
}

static void HcRadarSeen(bool on)
{
    bool seen = !(g_hcNoRadar && g_hcHud.on);
    if (g_hcMask && (g_hcMuted ? seen : !seen))
        g_hcMask(on == seen, on == seen, on == seen, on == seen);
}
static int __fastcall HookedHcRadar(void* self, void* edx, float time)
{
    HcRadarSeen(true);
    int r = g_hcRadar(self, edx, time);
    HcRadarSeen(false);
    return r;
}
static int __fastcall HookedHcRadarToo(void* self, void* edx)
{
    HcRadarSeen(true);
    int r = g_hcRadarToo(self, edx);
    HcRadarSeen(false);
    return r;
}

static void HcInstall()
{
    if (g_hcTried)
        return;
    g_hcTried = true;
    HMODULE gl = GetModuleHandleA("opengl32.dll");
    g_hcMask = gl ? (HcMaskFn)GetProcAddress(gl, "glColorMask") : nullptr;
    void* hooks[HC_PARTS] = { (void*)HookedHcPart<0>, (void*)HookedHcPart<1>, (void*)HookedHcPart<2>, (void*)HookedHcPart<3>, (void*)HookedHcPart<4>, (void*)HookedHcPart<5>,
                              (void*)HookedHcPart<6>, (void*)HookedHcPart<7>, (void*)HookedHcPart<8>, (void*)HookedHcPart<9>, (void*)HookedHcPart<10> };
    int found = 0;
    for (int i = 0; i < HC_PARTS; i++)
    {
        HcPart& p = g_hcParts[i];
        void** object = (void**)(p.object + g_vcClient);
        void** slot = (void**)(p.table + g_vcClient + 12);
        DWORD was;
        if (!Readable(object, 4) || *object != (void*)(p.table + g_vcClient) || !Readable(slot, 4) || *slot != (void*)(p.draw + g_vcClient) ||
            !VirtualProtect(slot, 4, PAGE_READWRITE, &was))
            continue;
        p.original = (HcDrawFn)*slot;
        *slot = hooks[i];
        VirtualProtect(slot, 4, was, &was);
        found++;
    }
    DWORD* paint = (DWORD*)(0x0316c814 + g_vcClient); // slot 3 of its table
    DWORD was;
    if (Readable(paint, 4) && *paint == 0x02c82f00 + g_vcClient && VirtualProtect(paint, 4, PAGE_READWRITE, &was))
    {
        g_hcSpeed = (HcPaintFn)*paint;
        *paint = (DWORD)HookedHcSpeed;
        VirtualProtect(paint, 4, was, &was);
    }
    static const unsigned char radar[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }, other[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x18 };
    bool seen = VcHook(0x02a443b0 + g_vcClient, radar, 6, 10, (void*)HookedHcRadar, (void**)&g_hcRadar) &&
                VcHook(0x02a441d0 + g_vcClient, other, 6, 6, (void*)HookedHcRadarToo, (void**)&g_hcRadarToo);
    g_hcReady = found == HC_PARTS && seen;
    Log(g_hcReady && g_hcMask ? "HUD: the game's parts can be hidden, for a HUD of the player's own"
                              : "HUD: client.dll isn't the expected one (%d of %d parts): a HUD of the player's own goes over the game's", found, HC_PARTS);
}

// ---- the file
static void HcColor(const Jv* v, unsigned char* c)
{
    if (v && v->t == Jv::STR && v->s.size() >= 7 && v->s[0] == '#')
    {
        unsigned n = strtoul(v->s.c_str() + 1, nullptr, 16);
        bool alpha = v->s.size() >= 9; // #rrggbbaa
        if (!alpha)
            n = n << 8 | c[3];
        for (int i = 0; i < 4; i++)
            c[i] = (unsigned char)(n >> (24 - 8 * i));
        if (!alpha && !c[3])
            c[3] = 255;
    }
}

static HcRule HcReadRule(const std::string& s)
{
    HcRule r;
    size_t at = s.find_first_of("<>=!");
    if (at == std::string::npos)
        return r;
    r.op = s[at] == '<' ? 1 : s[at] == '>' ? 2 : s[at] == '=' ? 3 : 4;
    for (char c : s.substr(0, at))
        if (c != ' ')
            r.value += (char)tolower((unsigned char)c);
    size_t n = s.find_first_of("-0123456789", at);
    r.than = n == std::string::npos ? 0 : (float)atof(s.c_str() + n);
    return r;
}

static bool HcRead(const std::string& json, HcHud& hud)
{
    Jv root;
    const char *p = json.c_str(), *e = p + json.size();
    if (json.size() >= 3 && !memcmp(p, "\xef\xbb\xbf", 3))
        p += 3;
    if (!JvParse(p, e, root, 0) || root.t != Jv::OBJ)
        return false;
    hud.on = CsFlag(root, "on", true);
    hud.name = root.str("name");
    g_hcNoRadar = g_hcNoSpeed = false;
    if (const Jv* h = root.get("hide"))
        for (auto& s : CwStrings(h))
            g_hcNoRadar |= !_stricmp(s.c_str(), "radar"), g_hcNoSpeed |= !_stricmp(s.c_str(), "speed");
    for (auto& part : g_hcParts)
    {
        part.hidden = false;
        if (const Jv* h = root.get("hide"))
            for (auto& s : CwStrings(h))
                part.hidden |= !_stricmp(s.c_str(), part.name);
    }
    const Jv* list = root.get("elements");
    if (list && list->t == Jv::ARR)
        for (auto& j : list->a)
        {
            if (j.t != Jv::OBJ || hud.elements.size() >= 200)
                continue;
            HcElement q;
            std::string type = j.str("type", "text"), at = j.str("at", "bottom left"), align = j.str("align"), fill = j.str("fill", "right");
            q.type = type == "bar" ? 1 : type == "box" ? 2 : type == "picture" ? 3 : 0;
            q.ax = at.find("left") != std::string::npos ? 0 : at.find("right") != std::string::npos ? 2 : 1;
            q.ay = at.find("top") != std::string::npos ? 0 : at.find("bottom") != std::string::npos ? 2 : 1;
            q.align = align == "left" ? 0 : align == "center" ? 1 : align == "right" ? 2 : -1;
            q.fill = fill == "left" ? 1 : fill == "up" ? 2 : fill == "down" ? 3 : 0;
            q.x = CsNum(j, "x", 0, -4000, 4000), q.y = CsNum(j, "y", 0, -4000, 4000);
            q.w = CsNum(j, "w", 0, 0, 4000), q.h = CsNum(j, "h", 0, 0, 4000);
            q.size = CsNum(j, "size", 24, 6, 300);
            q.slant = CsNum(j, "slant", 0, -400, 400);
            q.parts = (int)CsNum(j, "parts", 0, 0, 100);
            q.bold = CsFlag(j, "bold", false), q.shadow = CsFlag(j, "shadow", true), q.blink = CsFlag(j, "blink", false);
            q.rainbow = CsFlag(j, "rainbow", false), q.turn = CsNum(j, "turn", 6, 0, 600), q.spread = CsNum(j, "spread", 430, 20, 8000);
            HcColor(j.get("color"), q.color), HcColor(j.get("back"), q.back), HcColor(j.get("lowColor"), q.low);
            q.text = j.str("text"), q.font = j.str("font", "Tahoma"), q.value = j.str("value", "health"), q.most = j.str("most"), q.file = j.str("file");
            q.when = HcReadRule(j.str("when")), q.warn = HcReadRule(j.str("low"));
            hud.elements.push_back(q);
        }
    return true;
}

static std::string HcPath() { return std::string(g_dir) + "botassist_hud.json"; }

static void HcWatch()
{
    static DWORD looked = 0;
    static FILETIME last = {};
    DWORD now = GetTickCount();
    if (looked && now - looked < 1000)
        return;
    looked = now | 1;
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (!GetFileAttributesExA(HcPath().c_str(), GetFileExInfoStandard, &a))
        a.ftLastWriteTime = {};
    if (!CompareFileTime(&a.ftLastWriteTime, &last))
        return;
    last = a.ftLastWriteTime;
    HcHud hud;
    std::string json;
    FILE* f = nullptr;
    if ((a.ftLastWriteTime.dwLowDateTime || a.ftLastWriteTime.dwHighDateTime) && !fopen_s(&f, HcPath().c_str(), "rb") && f)
    {
        char part[4096];
        for (size_t n; json.size() < 1 << 20 && (n = fread(part, 1, sizeof(part), f)) > 0;)
            json.append(part, n);
        fclose(f);
        if (!HcRead(json, hud))
        {
            Log("HUD: botassist_hud.json can't be read, the game's HUD stays");
            hud = HcHud();
        }
        else
            Log("HUD: \"%s\", %d elements%s", hud.name.c_str(), (int)hud.elements.size(), hud.on ? "" : " (off)");
    }
    g_hcHud = std::move(hud);
    if (g_hcHud.on)
        HcInstall();
}

// cl_hud_custom 0 or 1: without it or with it, kept in the file
static void HcCommand()
{
    auto argv = (const char* (*)(int))VcC<void*>(VW_ARGV);
    auto print = (void (*)(const char*, ...))VcC<void*>(VW_PRINT);
    int count = ((int (*)())VcC<void*>(VW_ARGC))();
    if (g_hcHud.name.empty() && g_hcHud.elements.empty())
        return print("No HUD of your own is chosen: the launcher's HUD window has some, and makes them.\n");
    if (count < 2)
        return print("\"cl_hud_custom\" is \"%d\" (%s)\n", g_hcHud.on ? 1 : 0, g_hcHud.name.c_str());
    bool on = !_stricmp(argv(1), "toggle") ? !g_hcHud.on : atoi(argv(1)) != 0;
    std::string json;
    FILE* f = nullptr;
    if (fopen_s(&f, HcPath().c_str(), "rb") || !f)
        return;
    char part[4096];
    for (size_t n; (n = fread(part, 1, sizeof(part), f)) > 0;)
        json.append(part, n);
    fclose(f);
    size_t at = json.find("\"on\""), brace = json.find('{');
    size_t from = at == std::string::npos ? at : json.find_first_of("tf", at + 4);
    if (from != std::string::npos)
        json.replace(from, json[from] == 't' ? 4 : 5, on ? "true" : "false");
    else if (brace != std::string::npos)
        json.insert(brace + 1, on ? "\n  \"on\": true," : "\n  \"on\": false,");
    if (!fopen_s(&f, HcPath().c_str(), "wb") && f)
        fwrite(json.data(), 1, json.size(), f), fclose(f);
}

// ---- what is shown
static bool HcValue(const std::string& name, float& v)
{
    static float mostHealth = 100;
    static int mostClip = 0, clipOf = 0;
    int health = VcC<int>(HC_HEALTH);
    if (health <= 0)
        mostHealth = 100;
    mostHealth = (std::max)(mostHealth, (float)health);
    unsigned char* weapon = VcC<unsigned char*>(HC_WEAPON);
    if (weapon && !Readable(weapon, 0xa8))
        weapon = nullptr;
    int id = weapon ? *(int*)(weapon + 0x9c) : 0, clip = weapon ? *(int*)(weapon + 0xa0) : -1, kind = weapon ? *(int*)(weapon + 0x80) : -1;
    if (id != clipOf)
        clipOf = id, mostClip = 0;
    mostClip = (std::max)(mostClip, clip);
    int me = VcC<int>(HC_LOCAL);
    const unsigned char* score = me > 0 && me < 65 ? (const unsigned char*)(HC_SCORES + g_vcClient + me * 0x298) : nullptr;
    if (name == "health") v = (float)(std::max)(0, health);
    else if (name == "maxhealth") v = mostHealth;
    else if (name == "armor") v = (float)VcC<int>(HC_ARMOR);
    else if (name == "maxarmor") v = (std::max)(100.0f, (float)VcC<int>(HC_ARMOR));
    else if (name == "money") v = (float)VcC<int>(HC_MONEY);
    else if (name == "time") v = (std::max)(0.0f, VcC<float>(HC_CLOCK) - VcC<float>(HC_TIME));
    else if (name == "clip" || name == "maxclip") { v = (float)(name == "clip" ? clip : mostClip); return clip >= 0; }
    else if (name == "ammo") { v = kind >= 0 && kind < 0x102 ? (float)VcC<int>(HC_AMMO + 4 * kind) : -1; return v > 0 || (v == 0 && clip >= 0); } // (a knife's kind counts nothing)
    else if (name == "kills" && score) v = (float)*(const int*)score;
    else if (name == "deaths" && score) v = (float)*(const short*)(score + 4);
    else if (name == "score_t" || name == "score_ct")
    {
        unsigned char* teams = VcC<unsigned char*>(HC_TEAMS);
        unsigned char* panel = teams && Readable(teams + 0x20, 4) ? *(unsigned char**)(teams + 0x20) : nullptr;
        if (!panel || !Readable(panel, 0xa0))
            return false;
        v = (float)*(int*)(panel + 0x38 + (name == "score_t" ? 1 : 2) * 0x2c);
    }
    else if (name == "speed") v = g_vcSpeed;
    else if (name == "fps")
    {
        static double at = 0;
        static int n = 0;
        static float shown = 0, last = 0;
        if (VcC<float>(HC_TIME) != last) // (once a picture, however many ask)
        {
            double now = PerfNow();
            last = VcC<float>(HC_TIME);
            n++;
            if (now - at > 0.5)
                shown = (float)(n / (now - at)), n = 0, at = now;
        }
        v = shown;
    }
    else
        return false;
    return true;
}

static bool HcTrue(const HcRule& r, bool without)
{
    float v = 0;
    if (!r.op)
        return without;
    if (!HcValue(r.value, v))
        return false;
    return r.op == 1 ? v < r.than : r.op == 2 ? v > r.than : r.op == 3 ? v == r.than : v != r.than;
}

static std::wstring HcWeaponName()
{
    unsigned char* weapon = VcC<unsigned char*>(HC_WEAPON);
    if (!weapon || !Readable(weapon, 0xa8))
        return L"";
    int id = *(int*)(weapon + 0x9c);
    if (const wchar_t* mine = KpMineName(id)) // kill_panel.inl: a mod's
        return mine;
    void* names = ((void* (*)())VcC<void*>(KP_NAMES))(); // (as the kill's panel asks for it)
    const wchar_t* name = names ? Vcall<const wchar_t*>(names, 0x90, id) : nullptr;
    if (name && Readable(name, 4) && name[0])
        return std::wstring(name).substr(0, 60);
    std::string plain((const char*)weapon, strnlen((const char*)weapon, 40));
    if (!plain.compare(0, 7, "weapon_"))
        plain.erase(0, 7);
    return std::wstring(plain.begin(), plain.end());
}

// false: something in it can't be known now (a knife has no ammunition), and it isn't drawn
static bool HcTextOf(const std::string& text, std::wstring& out)
{
    std::string plain;
    auto flush = [&] {
        wchar_t wide[256];
        int n = plain.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, plain.c_str(), (int)(std::min)(plain.size(), (size_t)255), wide, 256);
        out.append(wide, n);
        plain.clear();
    };
    for (size_t i = 0; i < text.size(); i++)
    {
        size_t end = text[i] == '{' ? text.find('}', i) : std::string::npos;
        if (end == std::string::npos)
        {
            plain += text[i];
            continue;
        }
        std::string name = text.substr(i + 1, end - i - 1);
        i = end;
        float v = 0;
        if (name == "weapon")
        {
            flush();
            out += HcWeaponName();
        }
        else if (!HcValue(name, v))
            return false;
        else
        {
            char number[32];
            int n = (int)(v + (name == "time" ? 0.99f : 0.5f));
            if (name == "time")
                n >= 3600 ? sprintf_s(number, "%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60) : sprintf_s(number, "%d:%02d", n / 60, n % 60);
            else
                sprintf_s(number, "%d", n);
            plain += number;
        }
    }
    flush();
    return true;
}

// ---- drawing
static unsigned HcFont(void* surf, const std::string& name, int tall, bool bold)
{
    static std::map<std::string, unsigned> made;
    std::string key = name + '|' + std::to_string(tall) + (bold ? "b" : "");
    auto it = made.find(key);
    if (it != made.end())
        return it->second;
    if (made.size() >= 60) // (each keeps pictures of its letters)
        return made.begin()->second;
    unsigned font = Vcall<unsigned>(surf, 0x200); // CreateFont; then name, height, weight, blur, scanlines, smooth and two for which letters (ret 0x24)
    if (font && !Vcall<bool>(surf, 0x208, font, name.c_str(), tall, bold ? 700 : 400, 0, 0, 0x010, 0, 0) && name != "Tahoma")
        font = HcFont(surf, "Tahoma", tall, bold);
    return made[key] = font;
}

static void HcFill(int x, int y, int w, int h, float slant, const unsigned char* c, float alpha)
{
    auto fill = (void (*)(int, int, int, int, int, int, int, int))VcC<void*>(VC_FILL_BLEND);
    int a = (int)(c[3] * alpha);
    if (w <= 0 || h <= 0 || a <= 0)
        return;
    int by = (int)slant;
    if (!by)
        return fill(x, y, w, h, c[0], c[1], c[2], a);
    for (int k = 0, step = (std::max)(1, h / 120); k < h; k += step) // leaning: its top moved by that much
        fill(x + by * (h - k) / h, y + k, w, (std::min)(step, h - k), c[0], c[1], c[2], a);
}

// the rainbow's color at a place of the screen: neighbours go on where the other ends
static void HcRainbow(const HcElement& q, float at, float s, unsigned char alpha, unsigned char* c)
{
    float hue = at / (q.spread * s);
    if (q.turn >= 0.1f)
    {
        DWORD turn = (DWORD)(q.turn * 1000);
        hue -= (float)(GetTickCount() % turn) / turn;
    }
    hue = (hue - floorf(hue)) * 6;
    for (int k = 0; k < 3; k++)
    {
        float d = fabsf(fmodf(hue + (k == 0 ? 0 : k == 1 ? 4 : 2), 6) - 3) - 1;
        c[k] = (unsigned char)(255 * (0.2f + 0.8f * (std::max)(0.0f, (std::min)(1.0f, d))));
    }
    c[3] = alpha;
}

static void HcPaint(const HcElement& q, bool rainbow, bool rows, int x, int y, int w, int h, float slant, const unsigned char* c, float alpha, float s)
{
    if (!rainbow || w <= 0 || h <= 0)
        return HcFill(x, y, w, h, slant, c, alpha);
    int all = rows ? h : w, n = (std::max)(1, (std::min)(all / 3, (int)slant && !rows ? 32 : 64));
    unsigned char mine[4];
    for (int k = 0; k < n; k++)
    {
        int from = all * k / n, to = all * (k + 1) / n;
        HcRainbow(q, (rows ? y : x) + (from + to) * 0.5f, s, c[3], mine);
        if (rows)
            HcFill(x + (int)(slant * (h - from) / h), y + from, w, to - from, 0, mine, alpha);
        else
            HcFill(x + from, y, to - from, h, slant, mine, alpha);
    }
}

static void HcElementDraw(void* surf, HcElement& q, float s, int W, int H, float pulse)
{
    if (!HcTrue(q.when, true))
        return;
    bool low = HcTrue(q.warn, false);
    const unsigned char* c = low ? q.low : q.color;
    float alpha = low && q.blink ? pulse : 1;
    bool rainbow = q.rainbow && !low;
    int w = (int)(q.w * s + 0.5f), h = (int)(q.h * s + 0.5f);
    std::wstring text;
    unsigned font = 0;
    int wide = 0;
    if (q.type == 0)
    {
        if (!HcTextOf(q.text, text) || text.empty() || !(font = HcFont(surf, q.font, (std::max)(6, (int)(q.size * s + 0.5f)), q.bold)))
            return;
        for (wchar_t ch : text)
            wide += Vcall<int>(surf, 0x218, font, (int)ch);
        h = Vcall<int>(surf, 0x210, font);
        if (w < 1)
            w = wide;
    }
    int x = (int)(q.x * s), y = (int)(q.y * s);
    x = q.ax == 0 ? x : q.ax == 2 ? W - x - w : W / 2 + x - w / 2;
    y = q.ay == 0 ? y : q.ay == 2 ? H - y - h : H / 2 + y - h / 2;
    if (q.type == 0)
    {
        int align = q.align < 0 ? (q.ax == 0 ? 0 : q.ax == 2 ? 2 : 1) : q.align;
        int tx = align == 0 ? x : align == 2 ? x + w - wide : x + (w - wide) / 2;
        for (int k = q.shadow ? 0 : 1; k < 2; k++)
        {
            int by = k ? 0 : (std::max)(1, (int)(q.size * s / 22));
            unsigned a = (unsigned)(c[3] * alpha * (k ? 1 : 0.7f));
            Vcall(surf, 0xf8, font);
            if (k && rainbow)
            {
                unsigned char mine[4];
                for (int i = 0, lx = tx; i < (int)text.size(); i++)
                {
                    int letter = Vcall<int>(surf, 0x218, font, (int)text[i]);
                    HcRainbow(q, lx + letter * 0.5f, s, c[3], mine);
                    Vcall(surf, 0xfc, (unsigned)mine[0] | (unsigned)mine[1] << 8 | (unsigned)mine[2] << 16 | a << 24);
                    Vcall(surf, 0x104, lx, y);
                    Vcall(surf, 0x10c, text.c_str() + i, 1);
                    lx += letter;
                }
                continue;
            }
            Vcall(surf, 0xfc, k ? (unsigned)c[0] | (unsigned)c[1] << 8 | (unsigned)c[2] << 16 | a << 24 : a << 24);
            Vcall(surf, 0x104, tx + by, y + by);
            Vcall(surf, 0x10c, text.c_str(), (int)text.size());
        }
    }
    else if (q.type == 1)
    {
        float v = 0, most = 100;
        if (!HcValue(q.value, v))
            return;
        if (q.most.empty())
            HcValue("max" + q.value, most);
        else if (!HcValue(q.most, most))
            most = (float)atof(q.most.c_str());
        float part = most > 0 ? (std::max)(0.0f, (std::min)(1.0f, v / most)) : 0, slant = q.slant * s;
        int n = (std::max)(1, q.parts), gap = n > 1 ? (std::max)(1, (int)(2 * s)) : 0;
        bool up = q.fill >= 2;
        int all = up ? h : w, each = (std::max)(1, (all - gap * (n - 1)) / n);
        for (int k = 0; k < n; k++)
        {
            int at = k * (each + gap), size = k == n - 1 ? all - at : each;
            float mine = (std::max)(0.0f, (std::min)(1.0f, part * n - k));
            int full = (int)(size * mine + 0.5f);
            bool back = q.fill == 1 || q.fill == 2; // from the far end
            int from = back ? all - at - size : at;
            if (up)
            {
                HcFill(x, y + from, w, size, 0, q.back, 1);
                HcPaint(q, rainbow, true, x, y + from + (back ? size - full : 0), w, full, 0, c, alpha, s);
            }
            else
            {
                HcFill(x + from, y, size, h, slant, q.back, 1);
                HcPaint(q, rainbow, false, x + from + (back ? size - full : 0), y, full, h, slant, c, alpha, s);
            }
        }
    }
    else if (q.type == 2)
        HcPaint(q, rainbow, h > w * 3, x, y, w, h, q.slant * s, c, alpha, s);
    else
    {
        if (q.texture == -1)
        {
            std::string file = q.file;
            if (file.size() > 4 && !_stricmp(file.c_str() + file.size() - 4, ".tga"))
                file.resize(file.size() - 4);
            q.texture = -2;
            if (!file.empty() && file.find("..") == std::string::npos && GameFileExists((file + ".tga").c_str()))
            {
                q.texture = Vcall<int>(surf, 0x174, 0);
                Vcall(surf, 0x128, q.texture, file.c_str(), 1, 0, 0, 1);
            }
            else
                Log("HUD: there's no picture %s.tga", file.c_str());
        }
        if (q.texture < 0)
            return;
        unsigned char mine[4];
        if (rainbow)
            HcRainbow(q, x + w * 0.5f, s, c[3], mine), c = mine;
        Vcall(surf, 0xe0, (int)c[0], (int)c[1], (int)c[2], (int)(c[3] * alpha));
        Vcall(surf, 0x140, q.texture);
        Vcall(surf, 0x158, x, y, x + w, y + h);
    }
}

static void HcDrawAll()
{
    HcWatch();
    if (!g_hcHud.on || g_hcHud.elements.empty() || (VcC<int>(HC_HIDE) & 4) || !g_hmViewAt || (int)(GetTickCount() - g_hmViewAt) > 500)
        return;
    int W = VcC<int>(VC_WIDTH), H = VcC<int>(VC_HEIGHT), watching = *(const int*)(WA_OBSERVER + g_vcClient);
    if (W < 320 || H < 240 || watching || VcC<int>(HC_HEALTH) <= 0) // (somebody else's numbers don't come)
        return;
    void* surf = ((ClGetSurfaceFn)(CL_SURFACE + g_aotHud.delta))();
    if (!surf)
        return;
    float pulse = 0.55f + 0.45f * sinf(GetTickCount() % 800 / 800.0f * 6.2832f);
    for (auto& q : g_hcHud.elements)
        HcElementDraw(surf, q, H / 1080.0f, W, H, pulse);
    HcFlush();
}

static DWORD g_hcFault = 0;
static int HcFault(EXCEPTION_POINTERS* e)
{
    g_hcFault = (DWORD)e->ExceptionRecord->ExceptionAddress;
    return EXCEPTION_EXECUTE_HANDLER;
}

// from the client's HUD_Redraw (modes/attack_on_titan_hud.inl)
static void HcDraw()
{
    static int faults = 0;
    if (faults >= 3)
        return;
    __try { HcDrawAll(); }
    __except (HcFault(GetExceptionInformation()))
    {
        Log("HUD: exception at 0x%08lX (client.dll %08lX) drawing the player's own%s", g_hcFault, g_hcFault - g_vcClient, ++faults >= 3 ? ", it's off until the game starts again" : "");
    }
}
