// ---------------------------------------------------------------- the scenarios' result window
// When a scenario's match ends the game has a window of its own: the three who hurt the bosses the most, one's own score and what
// was won (client.dll ZbsVer2ResultPanelContainer 0x028439c0 with ZBS_RewardResultPanel 0x02c61710). It never came up:
//   - who's in it and the rewards come from the server, packet UMsg 73 (hw.dll 0x02677aaa), which no server sent. Ours does now
//     (CPacketManager::SendUMsgScenarioResult), with what this file tells it, POST /api/scenarioresult
//   - what opens it is the user message ZBSVer2 with 0x16 (0x17 closes it; client 0x0284bd40), which mp.dll has no code for: sent
//     from here once the server answered
// mp.dll keeps what each player did to the bosses: a list at 0x11e65ed4 of records of 0xd0 bytes, +0 the player's number, +0x10
// the damage (the bosses' total is the sum of all, as 0x109373f0 does it). That function is called once, as the match ends, and
// tells each player their own damage and the total (ZBSVer2 0x18), which the window needs: ours goes after it. The game sends that
// damage as it is and its window reads a percentage ("30000 %"), so each person gets it again as one before the window opens.
static const DWORD MP_ZBS_TOTALS = 0x109373f0, MP_ZBS_PLAYERS = 0x11e65ed4, MP_MSG_ZBSVER2 = 0x121d2a08, SRW_CLIENT_SCORES = 0x03de9230, MP_WRITE_LONG = 0x121d3b30;
static const int SRW_SCORE_SIZE = 0x298, SRW_SHOW = 0x16, SRW_TOTALS = 0x18;
static void(__cdecl* g_srwTotals)();
static DWORD VcDelta(HMODULE m); // view_options.inl
static volatile DWORD g_srwShowAt;
static int g_srwPart[65], g_srwTotal; // by player number, % of the bosses; the bosses' total

static DWORD WINAPI SrwPost(LPVOID arg)
{
    std::string* body = (std::string*)arg;
    std::string reply;
    bool ok = HttpPost(L"/api/scenarioresult", body->c_str(), &reply) && reply.find("true") != std::string::npos;
    Log("scenario result: %s", ok ? "the players have it" : "the server didn't take it");
    if (ok)
        g_srwShowAt = (GetTickCount() + 700) | 1; // (the guests' copy has to reach them first)
    delete body;
    return 0;
}

// each player's number, damage to the bosses and deaths, from memory that may not be there
static int SrwRead(int* who, float* damage, int* deaths, int most)
{
    int n = 0;
    HMODULE client = GetModuleHandleA("client.dll");
    DWORD scores = client ? SRW_CLIENT_SCORES + VcDelta(client) : 0;
    __try
    {
        int** at = *(int***)(MP_ZBS_PLAYERS + g_mpDelta);
        int** end = *(int***)(MP_ZBS_PLAYERS + 4 + g_mpDelta);
        for (; at && at < end && n < most; at++)
        {
            int i = (*at)[0];
            if (i < 1 || i > 64)
                continue;
            who[n] = i;
            damage[n] = *(float*)(*at + 4);
            deaths[n] = scores ? *(short*)(scores + i * SRW_SCORE_SIZE + 4) : 0;
            n++;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0;
    }
    return n;
}

static void __cdecl SrwTotals()
{
    g_srwTotals();
    int mode = GameMode();
    if (mode != 15 && mode != 17)
        return;
    int who[64], deaths[64];
    float damage[64], total = 0;
    int n = SrwRead(who, damage, deaths, 64);
    std::string list;
    for (int k = 0; k < n; k++)
        total += damage[k];
    memset(g_srwPart, 0, sizeof(g_srwPart));
    g_srwTotal = (int)total;
    for (int k = 0; k < n; k++)
    {
        void* e = SfEdictOf(who[k]);
        if (!e || !Vars(e) || !(F<int>(Vars(e), EV_FLAGS) & 8)) // FL_CLIENT
            continue;
        const char* name = String(F<int>(Vars(e), EV_NETNAME));
        if (!name || !*name)
            continue;
        int part = total > 0 ? (int)(damage[k] * 100.0f / total + 0.5f) : 0;
        g_srwPart[who[k]] = part;
        list += (list.empty() ? "" : ",") + std::string("{\"name\":") + MeJsonString(name) + ",\"kills\":" +
                std::to_string((int)F<float>(Vars(e), AF_EV_FRAGS)) + ",\"deaths\":" + std::to_string((std::max)(0, deaths[k])) +
                ",\"boss\":" + std::to_string(part) + "}";
    }
    Log("scenario result: %d players, %.0f damage to the bosses", n, total);
    if (list.empty())
        return;
    std::string* body = new std::string("{\"seconds\":" + std::to_string((int)Now()) + ",\"players\":[" + list + "]}");
    HANDLE t = CreateThread(nullptr, 0, SrwPost, body, 0, nullptr);
    if (t)
        CloseHandle(t);
    else
        delete body;
}

// each frame
static void SrwFrame()
{
    static bool tried = false;
    if (!tried && g_mpDelta)
    {
        tried = true;
        static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
        g_srwTotals = (void(__cdecl*)())DetourChecked(MP_ZBS_TOTALS, code, sizeof(code), (void*)SrwTotals, "the scenarios' result window");
    }
    DWORD at = g_srwShowAt;
    if (!at || (int)(GetTickCount() - at) < 0)
        return;
    g_srwShowAt = 0;
    int message = *(int*)(MP_MSG_ZBSVER2 + g_mpDelta);
    if (message <= 0 || !g_MessageBegin || !g_WriteByte || !g_MessageEnd)
        return;
    void(__cdecl* writeLong)(int) = *(void(__cdecl**)(int))(MP_WRITE_LONG + g_mpDelta);
    for (int i = 1; i <= 64 && writeLong && g_WriteString; i++)
    {
        void* e = SfEdictOf(i);
        if (!e || !PrivateOf(e) || !Vars(e) || !(F<int>(Vars(e), EV_FLAGS) & 8) || (F<int>(Vars(e), EV_FLAGS) & 0x2000)) // people only
            continue;
        g_MessageBegin(1 /* MSG_ONE */, message, nullptr, e);
        g_WriteByte(SRW_TOTALS);
        g_WriteString("");
        writeLong(g_srwPart[i]);
        writeLong(g_srwTotal);
        for (int k = 0; k < 3; k++)
            writeLong(0);
        g_MessageEnd();
    }
    g_MessageBegin(2 /* MSG_ALL */, message, nullptr, nullptr);
    g_WriteByte(SRW_SHOW);
    g_MessageEnd();
}
