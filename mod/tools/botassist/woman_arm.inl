// ---------------------------------------------------------------- the woman's arm of the weapon in hand (#325)
// The game puts 1 in the body number of the weapon in hand for a woman, and that's her arm in a model whose only choice is the arm.
// About thirty have another choice before it (a glow, a charge: Lycaon, Blackwater, Accelerator, Fire Fox...), so 1 is that one's
// and the arm has another number. Some weapons' own code knows (Void Pistol, Soul Reaper); with the rest a woman had the man's arm
// with her picture on it, the sleeve where the fingers are. The arm is chosen here, as it's drawn, by who's holding it.
// The Blackwater is ours, made from Nexon's model: nothing lit its sails, so they always shone for a woman and never for a man.
// They shine while the ship does something, as Lycaon does.
static const DWORD WA_MAN = 0x03de9298, WA_LOCAL = 0x03b45a88, WA_OBSERVER = 0x039e6540; // client.dll; a player is 0x298 bytes
static bool g_waLog = GetEnvironmentVariableA("CSNZ_ARMS", nullptr, 0) > 0; // (tests: what each part is asked with)

struct WaModel
{
    int count = 0, parts = 0, arm = -1, base = 0, glow = -1; // glow: the Blackwater's
};

// the part that is the arm, if body 1 isn't the woman's (-1: nothing to do)
static WaModel WaRead(unsigned char* header)
{
    WaModel m;
    m.count = *(int*)(header + 0xcc), m.parts = *(int*)(header + 0xd0);
    if (m.count < 2 || m.count > 32 || m.parts < 244 || !Readable(header + m.parts, m.count * 76))
        return m;
    bool ship = !_strnicmp((const char*)header + 8, "v_blackwater", 12);
    for (int i = 0; i < m.count; i++)
    {
        const unsigned char* bp = header + m.parts + i * 76;
        int models = *(int*)(bp + 64), base = *(int*)(bp + 68), at = *(int*)(bp + 72);
        if (ship && models == 2 && base == 1 && !strncmp((const char*)bp, "effect", 64))
            m.glow = i;
        if (models != 2 || base < 2 || at < 244 || !Readable(header + at, 224))
            continue;
        std::string second((const char*)header + at + 112, strnlen((const char*)header + at + 112, 64));
        std::transform(second.begin(), second.end(), second.begin(), [](unsigned char c) { return (char)tolower(c); });
        if (second.find("female") != std::string::npos)
            m.arm = i, m.base = base;
    }
    return m;
}

static bool WaSelectArm(unsigned char* header, unsigned char* entity, int part, CqcStudioFn draw)
{
    static DWORD client = 0;
    if (!client)
    {
        HMODULE dll = GetModuleHandleA("client.dll");
        if (!dll)
            return false;
        client = (DWORD)dll - 0x01900000;
    }
    CqcEntityFn view = *(CqcEntityFn*)(VC_GET_VIEW_MODEL + client);
    if (!header || !entity || !view || view() != entity)
        return false;
    // (a model's address can be another's later: known by its name and size too)
    static std::map<std::string, WaModel> known;
    static unsigned char* last = nullptr;
    static char lastName[65];
    static WaModel m;
    if (header != last || strncmp(lastName, (const char*)header + 8, 64))
    {
        if (!Readable(header, 244) || memcmp(header, "IDST", 4))
            return false;
        last = header;
        strncpy_s(lastName, (const char*)header + 8, 64);
        auto it = known.find(lastName);
        if (it == known.end() || it->second.count != *(int*)(header + 0xcc) || it->second.parts != *(int*)(header + 0xd0))
            it = known.insert_or_assign(lastName, WaRead(header)).first;
        m = it->second;
    }
    if (m.arm < 0)
        return false;
    const int* observer = (const int*)(WA_OBSERVER + client);
    int who = observer[0] == 4 ? observer[1] : *(int*)(WA_LOCAL + client); // (4: through somebody's eyes)
    if (who < 1 || who > 32)
        return false;
    bool woman = !*(char*)(WA_MAN + client + who * 0x298);
    int& body = *(int*)(entity + 0x344);
    if (g_waLog)
    {
        static std::set<std::string> said;
        char line[160];
        sprintf_s(line, "woman's arm: %s, part %d%s, body %d, a %s", lastName, part, part == m.arm ? " (the arm)" : "", body, woman ? "woman" : "man");
        if (said.size() < 200 && said.insert(line).second)
            Log("%s", line);
    }
    if (part != m.arm && part != m.glow)
        return false;
    int asked = body;
    if (part == m.glow)
    {
        body = *(int*)(entity + 0x300) >= 2 ? 1 : 0; // (its animations: idle, draw, and then what it does)
        draw(part);
        body = asked;
        return true;
    }
    body = asked - asked / m.base % 2 * m.base + (woman ? m.base : 0);
    draw(part);
    body = asked;
    return true;
}
