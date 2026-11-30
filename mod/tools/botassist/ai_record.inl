// ai_record: the bots' doings to a file, to look at afterwards (tools/botassist/gen_ai_record.py draws it over the map).
// Bin/botassist_rec_<map>_<hhmmss>.csv, a row per bot (and per player) 4 times a second: time, name, team, player or
// bot, where, which way it looks, health, its state (the mixed control's in bomb defusal and hostage rescue: 0 the game's
// AI, 1 an enemy in view not noticed, 2 aiming within its reaction, 3 ready to fire, 4 remembering; 5 botassist drives it
// elsewhere), whom it's about, how far it got noticing them, whether it fires.
// "ai_record demo" also records the game's own demo (record / stop: playdemo <name> plays it back, ai_show's beams too).
static FILE* g_aiRecFile = nullptr;
static bool g_aiRecDemo = false;
static std::string g_aiRecName;
static float g_aiRecFlush = 0;
static int g_aiRecRows = 0;

static bool AiRecConsole(const char* text)
{
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw)
        return false;
    return CfgAddText((void*)((DWORD)hw - 0x1D00000 + HW_CBUF_ADDTEXT), text);
}

static void AiRecStop(const char* why)
{
    if (!g_aiRecFile)
        return;
    fclose(g_aiRecFile);
    g_aiRecFile = nullptr;
    if (g_aiRecDemo)
        AiRecConsole("stop\n");
    Con("ai_record: stopped (%s): %d rows in %s%s\n", why, g_aiRecRows, g_aiRecName.c_str(), g_aiRecDemo ? " and the demo" : "");
    Log("ai_record: stopped (%s): %d rows in %s", why, g_aiRecRows, g_aiRecName.c_str());
    g_aiRecDemo = false;
}

static void CmdAiRecord()
{
    const char* a = g_CmdArgv(1);
    std::string arg = a ? a : "";
    if (arg == "0" || (arg.empty() && g_aiRecFile))
    {
        AiRecStop("asked");
        return;
    }
    if (g_aiRecFile)
    {
        Con("ai_record: already recording to %s (ai_record 0 stops)\n", g_aiRecName.c_str());
        return;
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::string map = g_nav.map.empty() ? "map" : g_nav.map;
    char name[160];
    snprintf(name, sizeof(name), "botassist_rec_%s_%02d%02d%02d.csv", map.c_str(), t.wHour, t.wMinute, t.wSecond);
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s%s", g_dir, name);
    g_aiRecFile = fopen(path, "w");
    if (!g_aiRecFile)
    {
        Con("ai_record: can't write %s\n", path);
        return;
    }
    fprintf(g_aiRecFile, "t,name,team,player,x,y,z,yaw,pitch,hp,state,about,aware,firing,mode,plan,supp,conf,tilt,stress\n");
    g_aiRecName = name;
    g_aiRecRows = 0;
    g_aiRecDemo = arg == "demo";
    if (g_aiRecDemo)
    {
        char cmd[200];
        snprintf(cmd, sizeof(cmd), "record botassist_%s_%02d%02d%02d\n", map.c_str(), t.wHour, t.wMinute, t.wSecond);
        if (!AiRecConsole(cmd))
            g_aiRecDemo = false;
    }
    Con("ai_record: recording to Bin\\%s%s (ai_record 0 stops)\n", name, g_aiRecDemo ? " and a demo of the same name" : "");
    Log("ai_record: started %s%s", name, g_aiRecDemo ? " (and a demo)" : "");
}

static void AiRecRow(void* e, int state, void* about, float aware, bool firing, int plan = 0)
{
    float supp = 0, conf = 0, tilt = 0, stress = 0;
    auto md = g_pvpMood.find(e);
    if (md != g_pvpMood.end() && Now() - md->second.lastCmd < 1.0f)
        supp = md->second.supp, conf = md->second.confidence, tilt = md->second.tilt, stress = md->second.stress;
    unsigned char* v = Vars(e);
    V3 o = Origin(e);
    std::string about_ = about ? AiName(about) : "";
    fprintf(g_aiRecFile, "%.2f,%s,%d,%d,%.0f,%.0f,%.0f,%.0f,%.0f,%.0f,%d,%s,%.2f,%d,%d,%s,%.2f,%.2f,%.2f,%.2f\n", Now(), AiName(e).c_str(), TeamOf(e),
            IsHuman(e) ? 1 : 0, o.x, o.y, o.z, F<float>(v, EV_VANGLE + 4), F<float>(v, EV_VANGLE), F<float>(v, EV_HEALTH), state,
            about_.c_str(), aware, firing ? 1 : 0, GameMode(), plan > 0 && plan < PLAN_KINDS ? g_pvpPlanNames[plan] : "", supp, conf,
            tilt, stress);
    g_aiRecRows++;
}

// each bot's command (and the players with it): a row 4 times a second
static void AiRecordBot(void* bot, BotState& st, unsigned short buttons)
{
    if (!g_aiRecFile)
        return;
    float now = Now();
    static std::map<void*, float> next;
    float& n = next[bot];
    if (now < n && now > n - 2.0f)
        return;
    n = now + 0.25f;
    int state = 0, plan = 0;
    void* about = nullptr;
    float aware = 0;
    auto pv = g_pvpView.find(bot);
    if (PvpMode() && pv != g_pvpView.end() && now - pv->second.at < 0.5f)
    {
        state = pv->second.state;
        about = pv->second.about;
        plan = pv->second.plan;
        auto sb = g_pvpSeen.find(bot);
        if (about && sb != g_pvpSeen.end())
        {
            auto s = sb->second.find(about);
            if (s != sb->second.end())
                aware = s->second.spotted ? 1.0f : s->second.aware;
        }
    }
    else if (st.driven)
    {
        state = 5;
        about = st.target;
    }
    AiRecRow(bot, state, about, aware, (buttons & IN_ATTACK) != 0, plan);
    static float nextPlayers = 0;
    if (now >= nextPlayers || now < nextPlayers - 2.0f)
    {
        nextPlayers = now + 0.25f;
        ForEntitiesNear(Origin(bot), 1e6f, [&](void* e) {
            int f = F<int>(Vars(e), EV_FLAGS);
            if ((f & FL_CLIENT) && !(f & FL_FAKECLIENT) && Alive(e))
                AiRecRow(e, 0, nullptr, 0, false);
        });
    }
    if (now >= g_aiRecFlush || now < g_aiRecFlush - 5.0f)
    {
        fflush(g_aiRecFile);
        g_aiRecFlush = now + 1.0f;
    }
    if (g_aiRecRows > 400000)
        AiRecStop("400000 rows");
}
