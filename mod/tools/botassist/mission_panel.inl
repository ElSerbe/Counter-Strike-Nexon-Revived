// ---------------------------------------------------------------- the orders and missions, in the middle of a match
// The Missions page is the lobby's, and it only moves when a match ends: to know whether an order was done already the match had to be
// left (Discord, 2026-12-31). F7, or any key with "bind <key> missions", shows a list at the right of the screen: the orders and
// missions not done yet that this mode counts for, each with what this match has added so far; the same key takes it away. The server
// makes the list (GET /api/missions/match, matchmissions.cpp: a guest's is asked to the host's, like the page), again every 4 seconds
// while it is on the screen. Nothing is asked nor drawn while it isn't.
// F7 is ours only while nothing else is bound to it (key_binds.inl).
struct MpRow
{
    std::wstring text, count;
    float part = 0;
    bool head = false, moved = false, done = false;
};
static bool g_mpShown = false;
static DWORD g_mpAskedAt = 0;
static volatile LONG g_mpAsking = 0;
static std::vector<MpRow> g_mpRows; // (g_mpLock)
static CRITICAL_SECTION g_mpLock;
static bool g_mpLockMade = false;

static std::wstring MpWide(const std::string& s)
{
    wchar_t wide[256];
    int n = s.empty() ? 0 : MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)(std::min)(s.size(), (size_t)250), wide, 255);
    return std::wstring(wide, (std::max)(0, n));
}

// in the player's language; as it is when there's no translation of it
static std::wstring MpSaid(const std::string& s)
{
    std::string t = Tr(s);
    return MpWide(t.empty() ? s : t);
}

static std::vector<MpRow> MpRead(const Jv& j)
{
    std::vector<MpRow> rows;
    auto line = [&](const std::string& text, bool head) {
        MpRow r;
        r.text = MpSaid(text);
        r.head = head;
        rows.push_back(r);
    };
    const Jv *list = j.get("list"), *pays = j.get("pays"), *match = j.get("match");
    if (match && match->b && pays && !pays->b)
        line("This match gives no rewards: nothing here moves with it", false);
    static const char* const GROUPS[][2] = { { "Daily", "Daily orders" }, { "Requests", "Mission requests" }, { "Daily Challenges", "Daily Challenges" },
                                             { "Event", "Event of the week" }, { "Weekly", "Weekly orders" } };
    int elsewhere = 0, left = 0;
    for (auto& g : GROUPS)
    {
        bool headed = false;
        for (int first = 1; first >= 0; first--) // (the ones that this match has moved go first)
            for (size_t i = 0; list && i < list->a.size(); i++)
            {
                const Jv& m = list->a[i];
                const Jv *moved = m.get("moved"), *here = m.get("here"), *done = m.get("done"), *have = m.get("have"), *need = m.get("need");
                if (m.str("group") != g[0] || (moved && moved->b) != (first == 1))
                    continue;
                if (here && !here->b)
                {
                    elsewhere++;
                    continue;
                }
                if (rows.size() >= 24)
                {
                    left++;
                    continue;
                }
                if (!headed)
                    headed = true, line(g[1], true);
                MpRow r;
                r.text = MpSaid(m.str("text"));
                r.moved = moved && moved->b;
                r.done = done && done->b;
                size_t n = have && need ? (std::min)(have->a.size(), need->a.size()) : 0;
                bool all = n > 0;
                for (size_t k = 0; k < n; k++)
                {
                    double h = have->a[k].n, t = (std::max)(1.0, need->a[k].n);
                    wchar_t c[48];
                    swprintf_s(c, L"%s%.0f / %.0f", k ? L"   " : L"", h, t);
                    r.count += c;
                    r.part += (float)((std::min)(1.0, h / t) / n);
                    all = all && h >= t;
                }
                r.done = r.done || all;
                if (r.done)
                    r.part = 1, r.count = MpSaid("Done");
                rows.push_back(r);
            }
    }
    char said[64];
    if (left)
    {
        snprintf(said, sizeof(said), "and %d more", left);
        line(said, false);
    }
    if (elsewhere)
    {
        snprintf(said, sizeof(said), elsewhere == 1 ? "%d more that counts in other modes" : "%d more that count in other modes", elsewhere);
        line(said, false);
    }
    if (rows.empty())
        line("Every order and mission of today is done", false);
    return rows;
}

static DWORD WINAPI MpAsk(void*)
{
    std::string body = HttpGet(L"/api/missions/match");
    Jv j;
    const char* p = body.c_str();
    std::vector<MpRow> rows;
    if (!body.empty() && JvParse(p, p + body.size(), j, 0) && j.get("list"))
        rows = MpRead(j);
    else
    {
        MpRow r;
        r.text = MpSaid("The server didn't answer");
        rows.push_back(r);
    }
    EnterCriticalSection(&g_mpLock);
    g_mpRows.swap(rows);
    LeaveCriticalSection(&g_mpLock);
    InterlockedExchange(&g_mpAsking, 0);
    return 0;
}

// the console's "missions"
static void MpCommand()
{
    if (!g_mpLockMade)
        InitializeCriticalSection(&g_mpLock), g_mpLockMade = true;
    g_mpShown = !g_mpShown;
    g_mpAskedAt = 0;
}

static void MpText(void* surf, unsigned font, int x, int y, const std::wstring& t, int r, int g, int b)
{
    for (int k = 0; k < 2; k++) // (a shadow first)
    {
        Vcall(surf, 0xf8, font);
        Vcall(surf, 0xfc, k ? (unsigned)r | (unsigned)g << 8 | (unsigned)b << 16 | 255u << 24 : 180u << 24);
        Vcall(surf, 0x104, x + 1 - k, y + 1 - k);
        Vcall(surf, 0x10c, t.c_str(), (int)t.size());
    }
}

static int MpWidth(void* surf, unsigned font, const std::wstring& t)
{
    int w = 0;
    for (wchar_t c : t)
        w += Vcall<int>(surf, 0x218, font, (int)c);
    return w;
}

static void MpDrawAll()
{
    if (!g_mpShown || !g_mpLockMade)
        return;
    if (!g_hmViewAt || (int)(GetTickCount() - g_hmViewAt) > 500) // (no match on the screen)
        return;
    DWORD now = GetTickCount() | 1;
    if ((!g_mpAskedAt || now - g_mpAskedAt > 4000) && !InterlockedExchange(&g_mpAsking, 1))
    {
        g_mpAskedAt = now;
        HANDLE h = CreateThread(NULL, 0, MpAsk, nullptr, 0, NULL);
        if (h)
            CloseHandle(h);
        else
            g_mpAsking = 0;
    }
    int W = VcC<int>(VC_WIDTH), H = VcC<int>(VC_HEIGHT);
    void* surf = W < 320 || H < 240 ? nullptr : ((ClGetSurfaceFn)(CL_SURFACE + g_aotHud.delta))();
    if (!surf)
        return;
    float s = (std::max)(0.62f, H / 1080.0f);
    unsigned font = HcFont(surf, "Tahoma", (std::max)(11, (int)(17 * s)), false), bold = HcFont(surf, "Tahoma", (std::max)(11, (int)(17 * s)), true);
    if (!font || !bold)
        return;
    EnterCriticalSection(&g_mpLock);
    std::vector<MpRow> rows = g_mpRows;
    LeaveCriticalSection(&g_mpLock);
    if (rows.empty())
        return; // (the first answer is on its way)
    int line = Vcall<int>(surf, 0x210, font), edge = (int)(12 * s), bar = (std::max)(2, (int)(3 * s)), gap = (int)(5 * s);
    int wide = (std::min)(W - 2 * edge, (int)(440 * s)), tall = edge * 2;
    for (auto& r : rows)
        tall += line + gap + (r.head ? gap : 0) + (r.count.empty() ? 0 : bar);
    int x = W - wide - (int)(20 * s), y = (std::max)(edge, (H - tall) / 2);
    static const unsigned char back[4] = { 8, 10, 13, 205 }, top[4] = { 255, 200, 40, 255 }, dark[4] = { 60, 64, 70, 255 }, blue[4] = { 110, 160, 210, 255 },
                               gold[4] = { 255, 200, 40, 255 }, green[4] = { 130, 200, 90, 255 };
    HcFill(x, y, wide, tall, 0, back, 1);
    HcFill(x, y, wide, (std::max)(1, (int)(2 * s)), 0, top, 1);
    int at = y + edge, in = wide - 2 * edge;
    for (auto& r : rows)
    {
        if (r.head)
            at += gap;
        int cw = r.count.empty() ? 0 : MpWidth(surf, bold, r.count), room = in - (cw ? cw + edge : 0);
        std::wstring t = r.text;
        unsigned f = r.head ? bold : font;
        if (MpWidth(surf, f, t) > room)
        {
            while (t.size() > 4 && MpWidth(surf, f, t + L"...") > room)
                t.pop_back();
            t += L"...";
        }
        if (r.head)
            MpText(surf, f, x + edge, at, t, 255, 200, 40);
        else if (r.count.empty())
            MpText(surf, f, x + edge, at, t, 150, 155, 160);
        else
            MpText(surf, f, x + edge, at, t, 232, 234, 236);
        if (cw)
        {
            const unsigned char* c = r.done ? green : r.moved ? gold : blue;
            MpText(surf, bold, x + wide - edge - cw, at, r.count, c[0], c[1], c[2]);
            HcFill(x + edge, at + line, in, bar, 0, dark, 1);
            HcFill(x + edge, at + line, (int)(in * r.part), bar, 0, c, 1);
            at += bar;
        }
        at += line + gap;
    }
    HcFlush();
}

// from the client's HUD_Redraw (modes/attack_on_titan_hud.inl), after the player's own HUD
static int MpFault()
{
    Log("mission panel: exception drawing it, it goes away");
    return EXCEPTION_EXECUTE_HANDLER;
}
static void MpDraw()
{
    __try { MpDrawAll(); }
    __except (MpFault()) { g_mpShown = false; }
}
