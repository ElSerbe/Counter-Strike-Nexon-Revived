// botassist: companion AI for the game's bots in modes with monsters and NPCs (zombie scenario, human scenario,
// zombie shelter...). The stock bot AI only fights enemy players and ignores radio orders there.
//
// Every bot sends its view angles, movement and buttons to the engine through enginefuncs_t::pfnRunPlayerMove
// (called only from CBot::ExecuteCommand in mp.dll). botassist replaces that pointer in mp.dll's copy of the engine
// table and, while there are monsters on the map, drives friendly bots itself:
//   - moves them along the map's navigation mesh (maps/<map>.nav, the CS:CZ format) with its own A* path finding;
//   - follows the nearest human player by default, each bot keeping its own place in the formation;
//   - obeys radio orders (detours mp.dll's ClientCommand): follow me / regroup / stick together / fall back,
//     hold this position / get in position, cover me (close escort), take point / storm the front / go go go
//     (independent: hunts the monsters itself);
//   - aims at the closest visible monster and fires; pre-aims at monsters it can't see yet, watches open
//     directions instead of walls, backs off from monsters that get too close.
// The bot's own AI still buys weapons, switches and reloads.
//
// Loaded by Miles Sound System, which loads every *.asi file in the game's Bin folder at startup.
// Build (x86, VS Build Tools): cl /nologo /O2 /EHsc /MT /LD botassist.cpp /link /out:botassist.asi user32.lib
// Settings: botassist.ini next to it (see LoadSettings), log: botassist.log. Notes: README.md.
#include <windows.h>
#include <shlwapi.h>
#include <tlhelp32.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <fstream>
#include <string>
#include <vector>
#include <deque>
#include <map>
#include <memory>
#include <array>
#include <mutex>
#include <set>
#include <unordered_map>
#include <queue>
#include <algorithm>
#include <functional>
#include <winhttp.h>
#include <intrin.h>
#pragma comment(lib, "winhttp.lib")
#include <shellapi.h>
#include <objbase.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

// ---------------------------------------------------------------- mp.dll (CSO build of 2026) facts, see README.md
static const DWORD MP_PREFERRED_BASE = 0x10000000;
static const DWORD MP_ENGFUNCS = 0x121d3a58;            // enginefuncs_t g_engfuncs
static const DWORD MP_GLOBALS = 0x121d3dac;             // globalvars_t *gpGlobals
static const DWORD MP_EXECUTECOMMAND_CALL = 0x113167f7; // "call [g_engfuncs + 0x1b8]" in CBot::ExecuteCommand
static const DWORD MP_CLIENTCOMMAND = 0x113ebc60;       // void ClientCommand(edict_t *)
// CBot::ClientCommand (0x113166e0) runs a command as a bot: argv[0..3] here, flag set while ClientCommand runs
static const DWORD MP_FAKECMD_ARGS = 0x12182f8c, MP_FAKECMD_FLAG = 0x12182f9c;
static const int ENG_FINDENTITYINSPHERE = 17, ENG_TRACELINE = 33, ENG_TRACEHULL = 36, ENG_TRACEMODEL = 37, ENG_CVARGETFLOAT = 62, ENG_CVARGETSTRING = 63,
    ENG_CVARSETSTRING = 65, ENG_SERVERCOMMAND = 42, ENG_AMBIENTSOUND = 32, ENG_DECALINDEX = 47, ENG_MESSAGEBEGIN = 49, ENG_MESSAGEEND = 50, ENG_WRITEBYTE = 51,
    ENG_WRITESHORT = 53, ENG_WRITECOORD = 58, ENG_CMD_ARGV = 88, ENG_LOADFILE = 100, ENG_FREEFILE = 101, ENG_RUNPLAYERMOVE = 110;
static const int PLAYER_TEAM = 0x6c; // CBasePlayer::m_iTeam (1 TR, 2 CT); CBaseEntity::pev is at +8
// entvars_t offsets (CSO adds fields; from mp.dll's gEntvarsDescription save table)
static const int EV_WEAPONMODEL = 0xd0, EV_CLASSNAME = 0x0, EV_ORIGIN = 0x8, EV_VELOCITY = 0x20, EV_PUNCHANGLE = 0x68, EV_VANGLE = 0x74, EV_ANGLES = 0x50, EV_ABSMIN = 0xd4,
    EV_ABSMAX = 0xe0, EV_HEALTH = 0x178, EV_TAKEDAMAGE = 0x190, EV_DEADFLAG = 0x194, EV_VIEW_OFS = 0x198,
    EV_FLAGS = 0x1c8, EV_TEAM = 0x1d8, EV_ARMORVALUE = 0x1e8, EV_NETNAME = 0x200, EV_CONTAINING_ENTITY = 0x238;
static const int GV_TIME = 0x0, GV_MAPNAME = 0xc, GV_STRINGBASE = 0x98;
static const int FL_CLIENT = 0x8, FL_INWATER = 0x10, FL_MONSTER = 0x20, FL_FROZEN = 0x1000, FL_FAKECLIENT = 0x2000;
static const int IN_ATTACK = 1, IN_JUMP = 2, IN_DUCK = 4, IN_RELOAD = 0x2000;
static const int IN_FORWARD = 8, IN_MOVELEFT = 0x200, IN_MOVERIGHT = 0x400;
static const float LADDER_TECH_TURN = 63.4f, LADDER_TECH_SLOW = 150.0f; // the fast climb (NavTraverse's ladders)
static const float RAD = 57.29578f;

struct TraceResult
{
    int fAllSolid, fStartSolid, fInOpen, fInWater;
    float flFraction;
    float vecEndPos[3];
    float flPlaneDist;
    float vecPlaneNormal[3];
    void* pHit;
    int iHitgroup;
    char pad[64]; // room in case the engine's structure is bigger
};

typedef void* (*FindEntityInSphereFn)(void* start, const float* org, float radius);
typedef void (*TraceLineFn)(const float* v1, const float* v2, int flags, void* skip, TraceResult* tr);
typedef void (*TraceHullFn)(const float* v1, const float* v2, int flags, int hull, void* skip, TraceResult* tr);
typedef void (*TraceModelFn)(const float* v1, const float* v2, int hull, void* ent, TraceResult* tr);
typedef const char* (*CmdArgvFn)(int arg);
typedef unsigned char* (*LoadFileFn)(const char* name, int* length);
typedef void (*FreeFileFn)(void* buffer);
typedef float (*CVarGetFloatFn)(const char* name);
typedef const char* (*CVarGetStringFn)(const char* name);
typedef void (*CVarSetStringFn)(const char* name, const char* value);
typedef void (*ServerCommandFn)(const char* command);
typedef void (*MessageBeginFn)(int dest, int type, const float* origin, void* edict);
typedef void (*MessageEndFn)();
typedef void (*WriteIntFn)(int value);
typedef void (*WriteCoordFn)(float value);
typedef void (*WriteStringFn)(const char* value);
static const DWORD MP_BEAM_SPRITE = 0x12183278; // short: a sprite index mp.dll uses for its own TE_BEAMPOINTS
typedef void (*RunPlayerMoveFn)(void* fakeclient, const float* angles, float fwd, float side, float up,
                                unsigned short buttons, unsigned char impulse, unsigned char msec);
typedef void (*ClientCommandFn)(void* edict);

static FindEntityInSphereFn g_FindEntityInSphere;
static MessageBeginFn g_MessageBegin;
typedef int (*DecalIndexFn)(const char* name);
typedef void (*AmbientSoundFn)(void* edict, float* at, const char* sample, float volume, float attenuation, int flags, int pitch);
static DecalIndexFn g_DecalIndex;
static AmbientSoundFn g_AmbientSound; // a sound at a point of the map, on no entity's channel
static MessageEndFn g_MessageEnd;
static WriteIntFn g_WriteByte, g_WriteShort;
static WriteCoordFn g_WriteCoord;
static WriteStringFn g_WriteString;
static TraceLineFn g_TraceLine;
static TraceHullFn g_TraceHull;
static TraceModelFn g_TraceModel;
static CmdArgvFn g_CmdArgv;
static LoadFileFn g_LoadFile;
static FreeFileFn g_FreeFile;
static CVarGetFloatFn g_CVarGetFloat;
static CVarGetStringFn g_CVarGetString;
static CVarSetStringFn g_CVarSetString;
static ServerCommandFn g_ServerCommand;
typedef void* (*GetRoomFn)(); // engine function 165: the room object; its vfunc 0x188 is the game mode
typedef int (*IndexOfEdictFn)(void* edict);
typedef char* (*GetInfoKeyBufferFn)(void* edict);
typedef void (*SetClientKeyValueFn)(int index, char* infobuffer, const char* key, const char* value);
static IndexOfEdictFn g_IndexOfEdict;
typedef void* (*CreateFakeClientFn)(const char* name);
typedef void (*EdictFn)(void* edict);
static CreateFakeClientFn g_CreateFakeClient;
static EdictFn g_FreeEntPrivateData;
static GetInfoKeyBufferFn g_GetInfoKeyBuffer;
static SetClientKeyValueFn g_SetClientKeyValue;
static GetRoomFn g_GetRoom;
static int g_edictToPrivate = -1; // offset of pvPrivateData (the CBaseEntity) inside edict_t
static RunPlayerMoveFn g_RunPlayerMove;
static ClientCommandFn g_ClientCommandTrampoline;
static DWORD** g_pGlobals;
static int g_edictToVars = -1; // offset of entvars_t inside edict_t, found at run time

// ---------------------------------------------------------------- settings / log
static struct
{
    bool enabled = true;
    bool companions = true;    // take over friendly bots (else only aim/fire)
    float radius = 2500.0f;    // how far bots look for monsters
    float awareness = 1200.0f; // monsters closer than this are watched even when not visible
    float turnRate = 540.0f;   // degrees per second
    float fireCone = 6.0f;     // widest aim error (degrees) at which they fire; narrower for small/far targets
    float fleeDistance = 350.0f; // monsters closer than this make them back away
    bool logAim = true;
    float barricadeDamage = 40.0f;  // damage per second each zombie pressed against a barricade does (0: off)
    std::string barricades = "zbsbreak"; // classnames of the barricades zombies break (comma separated)
    float extremeThreat = 160.0f;  // a monster this close takes over from the current target
    std::unordered_map<std::string, int> weaponCategory; // "p_<res>.mdl" -> 1 pistol .. 5 machine gun
    std::unordered_map<int, int> weaponNumber;            // and the other way round: an item -> its number
    std::unordered_map<int, std::string> weaponModel;     // item id -> "models/p_<res>.mdl"
    std::unordered_map<int, int> weaponOfClass;           // the weapon's number in a match (InGameID) -> an item that is it
    std::vector<int> coopModes{ 15, 17, 28, 33, 48, 52, 53, 59 }; // modes with CT spawns only: every bot plays CT
    bool roam = true;
    float objectiveRange = 1500.0f; // bots shoot objectives (breakables the players must destroy) this close
    float leash = 420.0f;
    int apiPort = 30080;            // CSNZ_Server's web API (the room's AI players: GET /api/matchbots)           // in follow mode, never farther than this from you (fighting or not)              // bots spread out around you instead of all following to the same place
    // botassist.ini DebugLog. It was "Debug", on for everyone (2 in the ini that came with the mod): each bot's lines of sight
    // and descriptions every second and a write to the disk a line, for a file no report includes. The old key is ignored.
    int debug = 0;             // 1: botassist_debug.log (what bots look at / shoot, entities around you); 2: also laser beams
    bool buyAnyWeapon = true;  // bots buy random weapons from the whole game (botassist_weapons.txt)
    float buyDelayMin = 0.2f, buyDelayMax = 1.5f;
    float buyDelayCoopMin = 1.5f, buyDelayCoopMax = 4.0f;
    bool zombieFlee = true;    // PvP zombie modes: human bots back off from zombies close by (modes/zombie_humans.inl)
    float zombieFleeDistance = 450.0f;
    std::vector<int> primaries, pistols, melees;
    int skill = -1;            // 0..7, -1: the room's bot difficulty
    std::string voices = "radio"; // radio (radio commands, shown as text; the default), normal (voice chatter), off
    bool randomCharacters = true; // any character of the game (botassist_characters.txt)
    bool emotions = true;         // the bots do an emotion now and then (bot_emotes.inl)
    float refillAfter = 6.0f;  // seconds of firing that empty about half of the ammo: then buy ammo in a buy zone
    float minArmor = 50.0f;    // below this armor, buy kevlar + helmet in a buy zone
    float wbBoss = 0.75f; // weapon balance on a boss: its share of a weapon's normal damage (botassist.ini WeaponBalanceBosses)
    float wbMin = 0.1f, wbMax = 12.0f; // weapon balance (weapon_balance.inl): the least and most a weapon's damage is scaled
    bool sameTeam = true;      // where there are monsters, every bot joins the human team (no enemy bots under the map)
    std::vector<int> characters[3]; // by team: [1] TR, [2] CT
    std::unordered_map<int, int> characterTeam; // class item id -> team
    std::unordered_map<int, int> characterClass; // class item id -> InGameID (the number joinclass takes)
    float followDistance = 180.0f;
    int zgPlayers = -1;        // Zombie Giant: room AI players that join as fake players who can be the giant (-1 all)
    bool zgPlayerGiant = true; // Zombie Giant: you can be the giant too
    float zsrEventDivisor = 3.0f; // Zombie Disaster Zone: events per round = rift level / this (the game's: 32)
    int zsrBotMoney = 10000;   // Zombie Disaster Zone: a bot's money on each new life, at least (0: the game's)
    // Zombie Disaster Zone: monsters' attack / health bonus per rift level above 1, in percent (negative: the game's)
    float zsrMonsterAttack = 2.6316f, zsrMonsterHealth = 15.7895f, zsrBossAttack = 1.3158f, zsrBossHealth = 10.5263f;
    float zsrExponent = 1.0f; // bonus = rate * (level - 1) ^ this (the game's: 1.85)
    float scenarioDropRateMult = 0.5f;
    float rescan = 0.15f;
    bool logTargets = true;
    bool logCommands = true;
    std::vector<std::string> ignore;
} cfg;

static char g_dir[MAX_PATH];
static void NchToBots(); // new_characters.inl
static bool g_aimLines = false; // the bots' aim lasers (botassist.ini AimLines; the scenario orders menu turns them on/off)
static CRITICAL_SECTION g_logLock;

// the logs only grew (23 MB of botassist.log and 227 MB of botassist_debug.log on the user's PC, 2026-12-22): past its limit
// one is kept as <name>.old.log when the game starts, in the place of the one before
static FILE* OpenLog(const char* name, unsigned limitMb)
{
    char path[MAX_PATH], old[MAX_PATH];
    snprintf(path, sizeof(path), "%s%s.log", g_dir, name);
    snprintf(old, sizeof(old), "%s%s.old.log", g_dir, name);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (GetFileAttributesExA(path, GetFileExInfoStandard, &a) && (a.nFileSizeHigh || a.nFileSizeLow > limitMb << 20))
        MoveFileExA(path, old, MOVEFILE_REPLACE_EXISTING);
    return _fsopen(path, "aN", _SH_DENYNO);
}

static void Log(const char* fmt, ...)
{
    // kept open, others can read it (opened and closed for each line it took 0.3 ms, more with an antivirus looking on)
    static FILE* f = nullptr;
    EnterCriticalSection(&g_logLock);
    if (!f)
        f = OpenLog("botassist", 10);
    if (f)
    {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(f, "[%02d:%02d:%02d] ", t.wHour, t.wMinute, t.wSecond);
        va_list ap;
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fputc('\n', f);
        fflush(f);
    }
    LeaveCriticalSection(&g_logLock);
}

static float IniFloat(const char* ini, const char* key, const char* def)
{
    char buf[64];
    GetPrivateProfileStringA("BotAssist", key, def, buf, sizeof(buf), ini);
    return (float)atof(buf);
}

// weapons the game crashes on when they're fired (gen_weapons.py CRASHING): Dual Uzi W in a zombie mode (README "Weapons
// without models of their own"). Left out whatever botassist_weapons.txt and botassist_gdm_weapons.txt say: the
// launcher keeps the player's copies of those lists, so installs made before still list it.
#include "equipment_guns.inl" // Arbalest, Ripper, Heaven Splitter... for the bots
static bool CrashingWeapon(const char* res)
{
    static const char* const kCrashing[] = { "dualuziw" };
    for (const char* c : kCrashing)
        if (!_stricmp(res, c))
            return true;
    return false;
}

static void LoadSettings()
{
    char ini[MAX_PATH], buf[1024];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    cfg.enabled = GetPrivateProfileIntA("BotAssist", "Enabled", 1, ini) != 0;
    cfg.companions = GetPrivateProfileIntA("BotAssist", "Companions", 1, ini) != 0;
    cfg.radius = IniFloat(ini, "Radius", "2500");
    cfg.awareness = IniFloat(ini, "Awareness", "1200");
    cfg.turnRate = IniFloat(ini, "TurnRate", "540");
    cfg.fireCone = IniFloat(ini, "FireCone", "6");
    cfg.fleeDistance = IniFloat(ini, "FleeDistance", "350");
    cfg.logAim = GetPrivateProfileIntA("BotAssist", "LogAim", 1, ini) != 0;
    cfg.debug = GetPrivateProfileIntA("BotAssist", "DebugLog", 0, ini);
    g_aimLines = GetPrivateProfileIntA("BotAssist", "AimLines", 0, ini) != 0;
    cfg.barricadeDamage = (float)GetPrivateProfileIntA("BotAssist", "ZombieBarricadeDamage", 40, ini);
    GetPrivateProfileStringA("BotAssist", "Barricades", "zbsbreak", buf, sizeof(buf), ini);
    cfg.barricades = buf;
    cfg.extremeThreat = (float)GetPrivateProfileIntA("BotAssist", "ExtremeThreat", 160, ini);
    cfg.roam = GetPrivateProfileIntA("BotAssist", "Roam", 1, ini) != 0;
    cfg.objectiveRange = (float)GetPrivateProfileIntA("BotAssist", "ObjectiveRange", 1500, ini);
    cfg.leash = (float)GetPrivateProfileIntA("BotAssist", "Leash", 420, ini);
    cfg.apiPort = GetPrivateProfileIntA("BotAssist", "ApiPort", 30080, ini);
    GetPrivateProfileStringA("BotAssist", "CoopModes", "15,17,28,33,48,52,53,59", buf, sizeof(buf), ini);
    cfg.coopModes.clear();
    for (char* tok = strtok(buf, ", "); tok; tok = strtok(NULL, ", "))
        cfg.coopModes.push_back(atoi(tok));
    // Zombie Files (33) is played as a co-op mode by its own code (modes/zombie_files.inl): the players' botassist.ini
    // is kept on updates, so one written before it came still lists the old modes
    if (std::find(cfg.coopModes.begin(), cfg.coopModes.end(), 33) == cfg.coopModes.end())
        cfg.coopModes.push_back(33);
    // the same for Hide-Out 2 Scenario (48, modes/hideout.inl)
    if (std::find(cfg.coopModes.begin(), cfg.coopModes.end(), 48) == cfg.coopModes.end())
        cfg.coopModes.push_back(48);
    cfg.buyAnyWeapon = GetPrivateProfileIntA("BotAssist", "BuyAnyWeapon", 1, ini) != 0;
    auto clampDelay = [](float v, float def) {
        if (!isfinite(v))
            return def;
        if (v < 0.0f)
            return 0.0f;
        if (v > 30.0f)
            return 30.0f;
        return v;
    };
    cfg.buyDelayMin = clampDelay(IniFloat(ini, "BuyDelayMin", "0.2"), 0.2f);
    cfg.buyDelayMax = clampDelay(IniFloat(ini, "BuyDelayMax", "1.5"), 1.5f);
    cfg.buyDelayCoopMin = clampDelay(IniFloat(ini, "BuyDelayCoopMin", "1.5"), 1.5f);
    cfg.buyDelayCoopMax = clampDelay(IniFloat(ini, "BuyDelayCoopMax", "4.0"), 4.0f);
    if (cfg.buyDelayMax < cfg.buyDelayMin)
        cfg.buyDelayMax = cfg.buyDelayMin;
    if (cfg.buyDelayCoopMax < cfg.buyDelayCoopMin)
        cfg.buyDelayCoopMax = cfg.buyDelayCoopMin;
    cfg.zombieFlee = GetPrivateProfileIntA("BotAssist", "ZombieFlee", 1, ini) != 0;
    cfg.zombieFleeDistance = (float)GetPrivateProfileIntA("BotAssist", "ZombieFleeDistance", 450, ini);
    cfg.skill = GetPrivateProfileIntA("BotAssist", "Skill", -1, ini);
    GetPrivateProfileStringA("BotAssist", "Voices", "radio", buf, sizeof(buf), ini);
    cfg.voices = buf;
    cfg.randomCharacters = GetPrivateProfileIntA("BotAssist", "RandomCharacters", 1, ini) != 0;
    cfg.emotions = GetPrivateProfileIntA("BotAssist", "Emotions", 1, ini) != 0;
    cfg.sameTeam = GetPrivateProfileIntA("BotAssist", "SameTeam", 1, ini) != 0;
    cfg.refillAfter = (float)GetPrivateProfileIntA("BotAssist", "RefillAfterFiring", 6, ini);
    cfg.minArmor = (float)GetPrivateProfileIntA("BotAssist", "MinArmor", 50, ini);
    // "<class item id> <team> <InGameID>" per line (1 TR, 2 CT), from Item.csv
    char chars[MAX_PATH];
    snprintf(chars, sizeof(chars), "%sbotassist_characters.txt", g_dir);
    for (auto& c : cfg.characters)
        c.clear();
    if (FILE* f = fopen(chars, "r"))
    {
        int id, team, ingame;
        char line[256];
        while (fgets(line, sizeof(line), f))
        {
            ingame = 0;
            if (line[0] != ';' && sscanf(line, "%d %d %d", &id, &team, &ingame) >= 2 && (team == 1 || team == 2))
            {
                cfg.characters[team].push_back(id);
                cfg.characterTeam[id] = team;
                if (ingame > 0)
                    cfg.characterClass[id] = ingame;
            }
        }
        fclose(f);
    }
    NchToBots(); // new_characters.inl
    // "<item id> <category>" per line (1 pistol, 2 shotgun, 3 SMG, 4 rifle, 5 machine gun, 11 melee), from Item.csv
    char list[MAX_PATH];
    snprintf(list, sizeof(list), "%sbotassist_weapons.txt", g_dir);
    cfg.primaries.clear();
    cfg.pistols.clear();
    cfg.melees.clear();
    if (FILE* f = fopen(list, "r"))
    {
        int id, cat, ingame, crashing = 0;
        char line[256], res[128];
        std::set<int> mains;
        cfg.weaponCategory.clear();
        cfg.weaponOfClass.clear();
        cfg.weaponNumber.clear();
        while (fgets(line, sizeof(line), f))
        {
            if (line[0] == ';' || sscanf(line, "%d %d", &id, &cat) != 2)
                continue;
            const char* semi = strchr(line, ';');
            bool named = semi && sscanf(semi + 1, " %127s", res) == 1;
            if (named && CrashingWeapon(res))
            {
                crashing++;
                continue;
            }
            if (cat == 6)
                continue; // (below)
            (cat == 1 ? cfg.pistols : cat == 11 ? cfg.melees : cfg.primaries).push_back(id);
            if (named)
            {
                std::string model = std::string("models/p_") + res + ".mdl";
                for (auto& ch : model)
                    ch = (char)tolower(ch);
                cfg.weaponCategory[model] = cat;
                cfg.weaponModel[id] = model;
                if (sscanf(line, "%*d %*d %d", &ingame) == 1 && ingame > 0)
                {
                    cfg.weaponOfClass.emplace(ingame, id);
                    cfg.weaponNumber[id] = ingame;
                }
            }
        }
        fclose(f);
        // The Equipment's main weapons (only when chosen, equipment_guns.inl), and the numbers the lists made before 1.1.87 don't have:
        // from the copy each update renews. An installed game keeps the player's own list (they may have taken lines out)
        snprintf(list, sizeof(list), "%sbotassist_weapon_database.txt", g_dir);
        if (FILE* all = fopen(list, "r"))
        {
            while (fgets(line, sizeof(line), all))
            {
                const char* semi = strchr(line, ';');
                if (line[0] == ';' || !semi || sscanf(line, "%d %d %d", &id, &cat, &ingame) != 3 || sscanf(semi + 1, " %127s", res) != 1)
                    continue;
                if (cat == 6)
                {
                    std::string model = std::string("models/p_") + res + ".mdl";
                    for (auto& ch : model)
                        ch = (char)tolower(ch);
                    cfg.weaponCategory[model] = cat;
                    cfg.weaponModel[id] = model;
                    mains.insert(id);
                }
                if (ingame > 0 && cfg.weaponModel.count(id))
                {
                    cfg.weaponOfClass.emplace(ingame, id);
                    cfg.weaponNumber[id] = ingame;
                }
            }
            fclose(all);
        }
        Log("bots' weapons: %d primaries, %d pistols, %d melee, and %d of the Equipment when chosen", (int)cfg.primaries.size(),
            (int)cfg.pistols.size(), (int)cfg.melees.size(), (int)mains.size());
        if (g_eqMains.empty())
            g_eqMains.swap(mains);
        if (crashing)
            Log("botassist_weapons.txt: %d weapon(s) left out: the game crashes when they're fired (Dual Uzi W)", crashing);
        // Counter-Strike's own weapons whose model isn't named after the item (usp45 -> p_usp.mdl...): the pistols
        // everyone spawns with must be known to drop them ("None" secondary)
        static const struct { const char* model; int cat; } aliases[] = {
            { "models/p_usp.mdl", 1 }, { "models/p_deagle.mdl", 1 }, { "models/p_elite.mdl", 1 },
            { "models/p_glock18.mdl", 1 }, { "models/p_p228.mdl", 1 }, { "models/p_fiveseven.mdl", 1 },
            // (and the Equipment's, asked of the game 2026-12-27)
            { "models/p_pesticidesprayer_w.mdl", 6 }, { "models/p_sgmissile_a.mdl", 6 }, { "models/p_sgmissileex_a.mdl", 6 },
            { "models/p_gungnira.mdl", 6 }, { "models/p_gungnirexa.mdl", 6 }, { "models/p_y21s3cannonexmb_b.mdl", 6 },
            { "models/p_y21s3cannonexmc_b.mdl", 6 }, { "models/p_y21s3cannonexmd_b.mdl", 6 } };
        for (auto& a : aliases)
            cfg.weaponCategory.emplace(a.model, a.cat);
    }
    cfg.followDistance = IniFloat(ini, "FollowDistance", "180");
    cfg.wbMin = (std::max)(0.05f, IniFloat(ini, "WeaponBalanceLeast", "0.1"));
    cfg.wbMax = (std::max)(cfg.wbMin, IniFloat(ini, "WeaponBalanceMost", "12"));
    cfg.wbBoss = (std::max)(0.05f, IniFloat(ini, "WeaponBalanceBosses", "0.75"));
    cfg.zgPlayers = GetPrivateProfileIntA("BotAssist", "ZombieGiantPlayers", -1, ini);
    cfg.zsrEventDivisor = IniFloat(ini, "ZSRiftEventDivisor", "3");
    cfg.zsrBotMoney = GetPrivateProfileIntA("BotAssist", "ZSRiftBotMoney", 10000, ini);
    cfg.zsrMonsterAttack = IniFloat(ini, "ZSRiftMonsterAttack", "2.6316");
    cfg.zsrMonsterHealth = IniFloat(ini, "ZSRiftMonsterHealth", "15.7895");
    cfg.zsrBossAttack = IniFloat(ini, "ZSRiftBossAttack", "1.3158");
    cfg.zsrBossHealth = IniFloat(ini, "ZSRiftBossHealth", "10.5263");
    cfg.zsrExponent = IniFloat(ini, "ZSRiftLevelExponent", "1");
    cfg.scenarioDropRateMult = IniFloat(ini, "ScenarioSupplyBoxRate", "0.5"); // (ScenarioDropRateMult=1 until 2.0.4)
    cfg.zgPlayerGiant = GetPrivateProfileIntA("BotAssist", "ZombieGiantYouCanBeGiant", 1, ini) != 0;
    cfg.logTargets = GetPrivateProfileIntA("BotAssist", "LogTargets", 1, ini) != 0;
    cfg.logCommands = GetPrivateProfileIntA("BotAssist", "LogCommands", 1, ini) != 0;
    GetPrivateProfileStringA("BotAssist", "Ignore", "hostage,airbot,turret,drone,npc_escort", buf, sizeof(buf), ini);
    cfg.ignore.clear();
    for (char* tok = strtok(buf, ", "); tok; tok = strtok(NULL, ", "))
        cfg.ignore.push_back(tok);
}

// ---------------------------------------------------------------- small vector math
struct V3
{
    float x, y, z;
};
static V3 Vec(const float* p) { return { p[0], p[1], p[2] }; }
static V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static V3 operator*(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
static float Len2D(V3 a) { return sqrtf(a.x * a.x + a.y * a.y); }
static float Len(V3 a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }
static float YawOf(V3 d) { return atan2f(d.y, d.x) * RAD; }
static float PitchOf(V3 d) { return -atan2f(d.z, Len2D(d)) * RAD; } // v_angle: positive looks down
static float AngleDiff(float a, float b) { return fmodf(a - b + 540.0f, 360.0f) - 180.0f; }
static float Approach(float cur, float goal, float step)
{
    float d = AngleDiff(goal, cur);
    return cur + (d > step ? step : d < -step ? -step : d);
}

// ---------------------------------------------------------------- entities
static inline unsigned char* Vars(void* edict) { return (unsigned char*)edict + g_edictToVars; }
template <class T> static inline T& F(unsigned char* vars, int off) { return *(T*)(vars + off); }
static float Now() { return *(float*)((DWORD)*g_pGlobals + GV_TIME); }

static const char* String(int s)
{
    const char* base = *(const char**)((DWORD)*g_pGlobals + GV_STRINGBASE);
    return s ? base + s : "";
}
static const char* ClassName(void* e) { return String(F<int>(Vars(e), EV_CLASSNAME)); }
static V3 Origin(void* e) { return Vec((float*)(Vars(e) + EV_ORIGIN)); }
static V3 Eye(void* e) { return Origin(e) + Vec((float*)(Vars(e) + EV_VIEW_OFS)); }
static V3 Center(void* e)
{
    unsigned char* v = Vars(e);
    return (Vec((float*)(v + EV_ABSMIN)) + Vec((float*)(v + EV_ABSMAX))) * 0.5f;
}
static bool Alive(void* e)
{
    unsigned char* v = Vars(e);
    return F<float>(v, EV_HEALTH) > 0.0f && F<float>(v, EV_DEADFLAG) == 0.0f;
}
// Human Scenario: see modes/human_scenario.inl
static bool HsIsEnemyClass(const char* classname);
static float HsScanRadius();
static bool DwMap();                         // modes/scenario_deep_water.inl
static const float DW_SIGHT = 4000.0f;       // how far they look for monsters on a map with deep water: that one swims far out
static bool HsFlying(void* e);
static bool HsClearShotAt(void* target, const struct TraceResult& tr, float lineLength, float targetDist);
static bool HsIsMissile(void* e);
static bool HsTooFar(void* e, float dist);
static float HsAimLead(void* target);
static void HsWatch();
// Zombie Shelter: see modes/zombie_shelter.inl (each returns at once outside the mode)
struct BotState;
static bool ShelterFriendlyClass(const char* cls);
static bool ShelterActive();
static bool ShelterGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove);
static bool ZfActive(); // modes/zombie_files.inl
static bool HideoutBossRoom(); // modes/hideout.inl
static bool HideoutRefusesBot(const char* which); // modes/hideout.inl
static bool TxRefusesBot(const char* which); // modes/scenario_tx.inl
static bool TutorialMap(); // tutorial.inl
static void ChFrame(); // modes/challenge.inl
static bool ZfGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove);
static bool ZfUse(void* bot, float* aim, float& fwd, float& side, unsigned short& buttons);
static bool ShelterLook(void* bot, BotState& st, V3 eye, float& yaw, float& pitch);
static int ShelterSwing(void* bot, BotState& st, float yaw, float pitch); // 0, IN_ATTACK or IN_ATTACK2
static void ShelterBotThink(void* bot, BotState& st);
static void ShPlantStill(void* bot, float& fwd, float& side, unsigned short& buttons); // planting its C4
static void ShelterWatch();
static bool ShelterHoldFire(void* bot, BotState& st);
static void* ShelterTarget(void* bot, V3 eye, void* best);
static bool ShelterStandGround(void* bot); // Zombie Shelter: no backing off with the axe or at night
static bool ShelterPlayerCommand(void* player, const std::string& c);

static bool IsIgnored(const char* classname)
{
    if (ShelterFriendlyClass(classname))
        return true; // the shelter's turrets, walls... are the players'
    if (!strcmp(classname, "zs_follower"))
        return true; // Zombie Scenario's survivor the players lead and protect (zs_mschoi2: Choi Ji Yoon), a FL_MONSTER
                     // the bots shot at (2026-11-28)
    if (HsIsEnemyClass(classname))
        return false;
    for (auto& s : cfg.ignore)
        if (strstr(classname, s.c_str()))
            return true;
    return false;
}
static bool IsLivingMonster(void* e)
{
    int flags = F<int>(Vars(e), EV_FLAGS);
    return (flags & FL_MONSTER) && !(flags & FL_CLIENT) && Alive(e) && F<float>(Vars(e), EV_TAKEDAMAGE) != 0.0f;
}
static void* PrivateOf(void* edict);
static bool BreakRatios(void* e, float* player, float* monster)
{
    unsigned char* p = (unsigned char*)PrivateOf(e);
    if (!p || IsBadReadPtr(p + 0xe0, 8))
        return false;
    *player = *(float*)(p + 0xe0);
    *monster = *(float*)(p + 0xe4);
    return true;
}
static bool IsObjective(void* e)
{
    unsigned char* v = Vars(e);
    if (F<float>(v, EV_HEALTH) <= 0 || F<float>(v, EV_TAKEDAMAGE) == 0.0f)
        return false;
    const char* cls = String(F<int>(v, EV_CLASSNAME));
    if (!cls)
        return false;
    if (strcmp(cls, "zbsbreak"))
        return false;
    float pr = 0, mr = 0;
    return BreakRatios(e, &pr, &mr) && pr > 0.0f && mr <= 0.0f;
}
static bool IsHuman(void* e)
{
    int flags = F<int>(Vars(e), EV_FLAGS);
    return (flags & FL_CLIENT) && !(flags & FL_FAKECLIENT);
}

// calls fn(edict) for every entity within radius; stops at the world entity the engine returns at the end
template <class Fn> static void ForEntitiesNear(V3 center, float radius, Fn fn)
{
    float c[3] = { center.x, center.y, center.z };
    void* e = nullptr;
    for (int guard = 0; guard < 2048; guard++)
    {
        e = g_FindEntityInSphere(e, c, radius);
        if (!e || !strcmp(ClassName(e), "worldspawn"))
            break;
        fn(e);
    }
}

static double PerfNow();
static double g_perfTraceSec = 0; // the lines of sight (PerfReport)
static int g_perfTraces = 0;
static bool Trace(V3 from, V3 to, void* skip, int noMonsters, TraceResult& tr)
{
    float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    memset(&tr, 0, sizeof(tr));
    double t0 = PerfNow();
    g_TraceLine(a, b, noMonsters, skip, &tr);
    g_perfTraceSec += PerfNow() - t0;
    g_perfTraces++;
    return tr.flFraction >= 0.99f;
}
#include "sight.inl" // SightLine, CanSee: what somebody sees, the walls first

// the first so many bytes of a UTF-8 text, never half a letter
static std::string Utf8Cut(const std::string& text, size_t bytes)
{
    if (text.size() > bytes)
        while (bytes && ((unsigned char)text[bytes] & 0xc0) == 0x80)
            bytes--;
    return text.substr(0, bytes);
}

// bots in each other's way: ladders taken in turn, holdout places, who steps aside (the decisions, no game calls)
#include "crowding.inl"

// ---------------------------------------------------------------- navigation mesh (CS:CZ .nav, version 5)
// area attributes (CS:CZ): crouch, jump (a jump gets there), precise (no shortcuts or steering), no jump
static const unsigned char NAV_CROUCH = 1, NAV_JUMP = 2, NAV_PRECISE = 4, NAV_NO_JUMP = 8;
struct NavArea
{
    unsigned id;
    unsigned char attr = 0; // NAV_CROUCH...
    float lo[3], hi[3];
    float neZ, swZ;
    V3 center;
    unsigned short place = 0; // g_navPlaces[place - 1]; 0: none
    std::vector<int> adj[4]; // N (-y), E (+x), S (+y), W (-x): indices into g_nav.areas
};
static std::vector<std::string> g_navPlaces; // the mesh's names for its areas ("BombsiteA", "Middle"...)
static unsigned g_navGen = 0; // counts changes of g_nav.areas (AreaAt's grid)
static size_t g_navBaseAreas = 0; // the mesh's own areas; after them, botassist's (the tops of ladders, BuildLadders)
static struct
{
    std::string map;
    std::vector<NavArea> areas;
    bool ok = false;
    int level = 0; // counts map loads: a new match on the same map is a new level too
} g_nav;
// the mesh's hiding spots (CS:CZ .nav: where a player can hide; flags 1 in cover, 2 a good sniper spot, 4 an ideal one),
// on the floor: pvp_mixed.inl's bots check them like corners (phase 7 of AI_ROADMAP.md)
struct NavHideSpot
{
    V3 pos;
    unsigned char flags;
};
static std::vector<NavHideSpot> g_navSpots;

struct Reader
{
    const unsigned char* p;
    const unsigned char* end;
    bool bad = false;
    template <class T> T get()
    {
        T v{};
        if (p + sizeof(T) > end)
        {
            bad = true;
            return v;
        }
        memcpy(&v, p, sizeof(T));
        p += sizeof(T);
        return v;
    }
    void skip(size_t n)
    {
        if (p + n > end)
            bad = true;
        else
            p += n;
    }
};

static float AreaZ(const NavArea& a, float x, float y)
{
    // the four corners: nw = lo (lo.z), se = hi (hi.z), ne (neZ), sw (swZ)
    float w = a.hi[0] - a.lo[0], h = a.hi[1] - a.lo[1];
    float u = w > 0 ? (x - a.lo[0]) / w : 0, v = h > 0 ? (y - a.lo[1]) / h : 0;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    v = v < 0 ? 0 : v > 1 ? 1 : v;
    float north = a.lo[2] + u * (a.neZ - a.lo[2]);
    float south = a.swZ + u * (a.hi[2] - a.swZ);
    return north + v * (south - north);
}

// The level's clock starts again on every map load, also when the next match plays the same map. Watched by
// the watcher thread too, so that a match without bots (nothing calls LoadNav) still counts. Returns the
// number of map loads seen.
static CRITICAL_SECTION g_clockLock;
static float g_clock = 0;
static int g_levels = 0;
static int CheckClock()
{
    if (!g_pGlobals || !*g_pGlobals)
        return g_levels;
    EnterCriticalSection(&g_clockLock);
    float now = Now();
    if (now + 1.0f < g_clock)
        g_levels++;
    g_clock = now;
    int levels = g_levels;
    LeaveCriticalSection(&g_clockLock);
    return levels;
}

static void PoiLoad(const std::string& map); // points of interest: see nav_tools.inl
static void PoiRebuild();

static void LoadRides(const std::string& map); // nav_tools.inl: the lifts, trains and teleports of a .navtxt mesh
#include "studio_nav.inl"
static void LoadNav()
{
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    int levels = CheckClock();
    bool restarted = levels != g_nav.level;
    g_nav.level = levels;
    map = NavNameOf(map, restarted); // a Studio map: studio_<its id> (studio_nav.inl)
    if (map.empty() || (map == g_nav.map && !restarted))
        return;
    if (map == g_nav.map)
    {
        Log("new match on %s", map.c_str());
        return; // same map: the navigation mesh is already loaded
    }
    g_nav.map = map;
    g_nav.areas.clear();
    g_navSpots.clear();
    g_navPlaces.clear();
    g_nav.ok = false;
    PoiLoad(map);
    std::string path = "maps/" + map + ".nav";
    int len = 0;
    unsigned char* data = g_LoadFile(path.c_str(), &len);
    if (!data || len < 16)
    {
        Log("%s: no navigation mesh, bots keep their own AI", path.c_str());
        if (data)
            g_FreeFile(data);
        return;
    }
    Reader r{ data, data + len };
    unsigned magic = r.get<unsigned>(), version = r.get<unsigned>();
    if (magic != 0xFEEDFACE || version < 2 || version > 5)
    {
        Log("%s: unsupported navigation mesh (version %u)", path.c_str(), version);
        g_FreeFile(data);
        return;
    }
    if (version >= 4)
        r.get<unsigned>(); // bsp size
    if (version >= 5)
    {
        unsigned short places = r.get<unsigned short>();
        for (unsigned i = 0; i < places && !r.bad; i++)
        {
            unsigned short size = r.get<unsigned short>();
            std::string name = !r.bad && size && size < 200 && r.p + size <= r.end ? std::string((const char*)r.p, strnlen((const char*)r.p, size)) : "";
            r.skip(size);
            g_navPlaces.push_back(name);
        }
    }
    unsigned count = r.get<unsigned>();
    std::vector<std::vector<unsigned>> adjIds;
    for (unsigned i = 0; i < count && !r.bad && i < 100000; i++)
    {
        NavArea a;
        a.id = r.get<unsigned>();
        a.attr = r.get<unsigned char>();
        for (int k = 0; k < 3; k++)
            a.lo[k] = r.get<float>();
        for (int k = 0; k < 3; k++)
            a.hi[k] = r.get<float>();
        a.neZ = r.get<float>();
        a.swZ = r.get<float>();
        std::vector<unsigned> ids[4];
        for (int d = 0; d < 4; d++)
        {
            unsigned n = r.get<unsigned>();
            for (unsigned k = 0; k < n && !r.bad && k < 10000; k++)
                ids[d].push_back(r.get<unsigned>());
        }
        unsigned char spots = r.get<unsigned char>();
        for (unsigned k = 0; k < spots && !r.bad; k++) // hiding spots: id, position, flags
        {
            r.get<unsigned>();
            NavHideSpot hs;
            hs.pos.x = r.get<float>();
            hs.pos.y = r.get<float>();
            hs.pos.z = r.get<float>();
            hs.flags = r.get<unsigned char>();
            g_navSpots.push_back(hs);
        }
        unsigned char approaches = r.get<unsigned char>();
        r.skip(approaches * 14u);                 // approach areas
        unsigned encounters = r.get<unsigned>();
        for (unsigned k = 0; k < encounters && !r.bad && k < 100000; k++)
        {
            r.skip(4 + 1 + 4 + 1);
            r.skip(r.get<unsigned char>() * 5u);  // spots along the path
        }
        if (version >= 5)
            a.place = r.get<unsigned short>();
        a.center = { (a.lo[0] + a.hi[0]) * 0.5f, (a.lo[1] + a.hi[1]) * 0.5f, 0 };
        a.center.z = AreaZ(a, a.center.x, a.center.y);
        g_nav.areas.push_back(a);
        for (int d = 0; d < 4; d++)
            adjIds.push_back(ids[d]);
    }
    g_FreeFile(data);
    if (r.bad || g_nav.areas.empty())
    {
        Log("%s: couldn't read the navigation mesh (%u areas, stopped at area %u)", path.c_str(), count, (unsigned)g_nav.areas.size());
        g_nav.areas.clear();
        g_navSpots.clear();
        return;
    }
    std::unordered_map<unsigned, int> index;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
        index[g_nav.areas[i].id] = (int)i;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
        for (int d = 0; d < 4; d++)
            for (unsigned id : adjIds[i * 4 + d])
            {
                auto it = index.find(id);
                if (it != index.end())
                    g_nav.areas[i].adj[d].push_back(it->second);
            }
    g_nav.ok = true;
    g_navBaseAreas = g_nav.areas.size();
    g_navGen++;
    PoiRebuild();
    Log("%s: %u navigation areas loaded", path.c_str(), (unsigned)g_nav.areas.size());
    LoadRides(map);
}

// ---- what time botassist takes (logged every 30 s while bots play: "perf: ...")
static LARGE_INTEGER g_perfFreq;
static double g_perfMoveSec = 0, g_perfPathSec = 0, g_perfFrameSec = 0;
// the bot move hook in parts (PerfMark): where its time goes
static const char* const g_perfPartNames[] = { "upkeep", "setup", "zombies/orders", "modes", "nav", "fire" };
static double g_perfPart[6] = {};
static int g_perfMoves = 0, g_perfPaths = 0, g_perfAreaAt = 0;
static double PerfNow()
{
    LARGE_INTEGER t;
    if (!g_perfFreq.QuadPart)
        QueryPerformanceFrequency(&g_perfFreq);
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart / (double)g_perfFreq.QuadPart;
}
static void PerfMark(int part, double& since)
{
    double now = PerfNow();
    g_perfPart[part] += now - since;
    since = now;
}

// ---- which areas lie where: a grid of cells over the mesh, each with the areas over it, so AreaAt looks at a few areas
// instead of all of them (thousands, many times per bot and frame: with many bots it was most of botassist's time). Made
// again when the areas change (g_navGen: a new mesh, the ladders' and drawn links' areas) or their number does.
static struct
{
    unsigned gen = ~0u;
    size_t count = 0;
    float x0 = 0, y0 = 0, cell = 128.0f;
    int nx = 0, ny = 0;
    std::vector<std::vector<int>> cells;
} g_areaGrid;

static void AreaGridBuild()
{
    auto& G = g_areaGrid;
    G.gen = g_navGen;
    G.count = g_nav.areas.size();
    G.cells.clear();
    G.nx = G.ny = 0;
    if (g_nav.areas.empty())
        return;
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    for (auto& a : g_nav.areas)
    {
        x0 = min(x0, a.lo[0] - 1), y0 = min(y0, a.lo[1] - 1);
        x1 = max(x1, a.hi[0] + 1), y1 = max(y1, a.hi[1] + 1);
    }
    G.cell = max(128.0f, max(x1 - x0, y1 - y0) / 512.0f);
    G.x0 = x0, G.y0 = y0;
    G.nx = (int)((x1 - x0) / G.cell) + 1;
    G.ny = (int)((y1 - y0) / G.cell) + 1;
    G.cells.assign((size_t)G.nx * G.ny, std::vector<int>());
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        const NavArea& a = g_nav.areas[i];
        int cx0 = (int)((a.lo[0] - 1 - x0) / G.cell), cx1 = (int)((a.hi[0] + 1 - x0) / G.cell);
        int cy0 = (int)((a.lo[1] - 1 - y0) / G.cell), cy1 = (int)((a.hi[1] + 1 - y0) / G.cell);
        for (int y = max(cy0, 0); y <= min(cy1, G.ny - 1); y++)
            for (int x = max(cx0, 0); x <= min(cx1, G.nx - 1); x++)
                G.cells[(size_t)y * G.nx + x].push_back((int)i);
    }
}

// the areas over the cells within `r` of p, each once at most per cell (an area may come from several cells)
template <class Fn> static void AreasNear(V3 p, float r, Fn fn)
{
    auto& G = g_areaGrid;
    if (G.gen != g_navGen || G.count != g_nav.areas.size())
        AreaGridBuild();
    if (!G.nx || !(fabsf(p.x) < 1e7f && fabsf(p.y) < 1e7f && r < 1e6f))
        return; // (nothing sensible there, and no float too big for an int)
    int cx0 = (int)floorf((p.x - r - G.x0) / G.cell), cx1 = (int)floorf((p.x + r - G.x0) / G.cell);
    int cy0 = (int)floorf((p.y - r - G.y0) / G.cell), cy1 = (int)floorf((p.y + r - G.y0) / G.cell);
    for (int y = max(cy0, 0); y <= min(cy1, G.ny - 1); y++)
        for (int x = max(cx0, 0); x <= min(cx1, G.nx - 1); x++)
            for (int i : G.cells[(size_t)y * G.nx + x])
                fn(i);
}

static int AreaAt(V3 p)
{
    g_perfAreaAt++;
    int best = -1;
    float bestScore = 1e30f;
    AreasNear(p, 0.0f, [&](int i) {
        const NavArea& a = g_nav.areas[i];
        if (p.x >= a.lo[0] - 1 && p.x <= a.hi[0] + 1 && p.y >= a.lo[1] - 1 && p.y <= a.hi[1] + 1)
        {
            // points come at floor level or at a player's origin (36 above it): the floor they belong to is the one around 18 below
            float dz = p.z - AreaZ(a, p.x, p.y), score = fabsf(dz - 18.0f);
            if (dz > -40.0f && dz < 120.0f && (score < bestScore || (score == bestScore && i < best)))
            {
                bestScore = score;
                best = i;
            }
        }
    });
    if (best >= 0)
        return best;
    AreasNear(p, 400.0f, [&](int i) { // off the mesh: the closest area (within 400 u, the cells round it)
        // to its edge: next to a big area, its centre can be thousands of units away (hs_desertstorm has one of 2500 x 5150)
        const NavArea& a = g_nav.areas[i];
        float dx = p.x < a.lo[0] ? a.lo[0] - p.x : p.x > a.hi[0] ? p.x - a.hi[0] : 0.0f;
        float dy = p.y < a.lo[1] ? a.lo[1] - p.y : p.y > a.hi[1] ? p.y - a.hi[1] : 0.0f;
        float dz = p.z - a.center.z;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d < bestScore || (d == bestScore && i < best))
        {
            bestScore = d;
            best = i;
        }
    });
    return bestScore < 400.0f ? best : -1;
}

// point on the edge shared by area a and its neighbour b (in direction d), nudged into b
static V3 Portal(int ai, int d, int bi)
{
    const NavArea& a = g_nav.areas[ai];
    const NavArea& b = g_nav.areas[bi];
    V3 p = b.center;
    if (d == 0 || d == 2) // north / south: edge along x
    {
        float x0 = max(a.lo[0], b.lo[0]), x1 = min(a.hi[0], b.hi[0]);
        if (x1 >= x0)
            p = { (x0 + x1) * 0.5f, d == 0 ? a.lo[1] - 8.0f : a.hi[1] + 8.0f, 0 };
    }
    else
    {
        float y0 = max(a.lo[1], b.lo[1]), y1 = min(a.hi[1], b.hi[1]);
        if (y1 >= y0)
            p = { d == 1 ? a.hi[0] + 8.0f : a.lo[0] - 8.0f, (y0 + y1) * 0.5f, 0 };
    }
    // into a narrow low way (a duct, a tunnel) or out of it: along its middle. The middle of the edge they share was one side of Blood Castle's
    // tunnel (#405): the bots went in rubbing against the wall's corner and most of them stuck there
    const NavArea& low = (b.attr & NAV_CROUCH) ? b : a;
    int side = d == 0 || d == 2 ? 0 : 1;
    if ((low.attr & NAV_CROUCH) && low.hi[side] - low.lo[side] <= 48.0f)
    {
        float mid = (low.lo[side] + low.hi[side]) * 0.5f;
        (side ? p.y : p.x) = (std::max)((std::max)(a.lo[side], b.lo[side]), (std::min)((std::min)(a.hi[side], b.hi[side]), mid));
    }
    p.z = AreaZ(b, p.x, p.y);
    return p;
}

// Everybody's paths went over the same point of each edge, its middle: a team ran in one line, bumping into each other at every
// door, and one grenade or one spray took them all. Each bot keeps to its own side of the way instead, where it's wide: -1 its
// left, 1 its right, 0 the middle (what a path for anything else than walking it now is made with). The idea is Loner-Strike's
static float g_navLane = 0;
// A way of one's own: each bot likes some parts of the map less than others (a number of its life; 0: the shortest way), so those who go to the same place
// don't all walk in a line down the same corridor. other_goals.inl sets it around its searches
static unsigned g_navTaste = 0;
static float NavTasteCost(const V3& c, float len)
{
    if (!g_navTaste)
        return 0;
    unsigned h = g_navTaste * 2654435761u ^ (unsigned)(int)floorf(c.x / 640.0f) * 73856093u ^ (unsigned)(int)floorf(c.y / 640.0f) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return len * 0.8f * (h % 1000) / 1000.0f;
}
static const float LANE_WALL = 32.0f, LANE_MAX = 96.0f; // from the end of an edge; from its middle, at most
static V3 LanePoint(const NavArea& a, int d, const NavArea& b, V3 middle)
{
    if (!g_navLane || d < 0 || d > 3 || ((a.attr | b.attr) & (NAV_PRECISE | NAV_CROUCH | NAV_JUMP)))
        return middle;
    int k = d == 0 || d == 2 ? 0 : 1; // the edge goes along x or y
    float half = (min(a.hi[k], b.hi[k]) - max(a.lo[k], b.lo[k])) * 0.5f, room = min(half - LANE_WALL, LANE_MAX);
    if (room < 8.0f || fabsf(middle.z - AreaZ(a, middle.x, middle.y)) > 18.0f) // (a step to jump up or drop from: in its middle)
        return middle;
    V3 p = middle;
    float right = d == 2 || d == 3 ? 1.0f : -1.0f; // its right hand, going north (-y), east, south or west
    (k ? p.y : p.x) += g_navLane * right * room;
    p.z = AreaZ(b, p.x, p.y);
    return fabsf(p.z - AreaZ(a, p.x, p.y)) > 18.0f ? middle : p;
}

// the waypoint of a link: its portal, and where it goes off a ledge, a point on the floor below that the body reaches falling.
// 8 u past the edge the body still stood on it, the waypoint counted as passed, and the bot turned to the next one, under the
// floor it stood on: to and fro at the edge for good (de_prodigy). The game's meshes mostly leave a cell between the two
// areas there (10,382 links with one in 210 maps, 9,868 of them down)
static V3 PortalPoint(int ai, int d, int bi)
{
    V3 p = Portal(ai, d, bi);
    const NavArea &a = g_nav.areas[ai], &b = g_nav.areas[bi];
    if (AreaZ(a, p.x, p.y) - p.z <= 48.0f)
        return LanePoint(a, d, b, p);
    int k = d == 1 || d == 3 ? 0 : 1; // east and west: along x
    float dir = d == 1 || d == 2 ? 1.0f : -1.0f, mid = (b.hi[k] - b.lo[k]) * 0.5f;
    float edge = dir > 0 ? a.hi[k] : a.lo[k], start = dir > 0 ? b.lo[k] : b.hi[k]; // where the ledge ends, and the floor below starts
    float gap = (start - edge) * dir, in = min(16.0f, mid);
    if (gap < 0.0f)
        in = min(24.0f, max(8.0f, mid)), start = edge;
    else if (gap + in < 24.0f)
        in = min(24.0f - gap, max(in, mid));
    if (gap > 100.0f)
        return p; // a jump across something
    (k ? p.y : p.x) = start + dir * in;
    p.z = AreaZ(b, p.x, p.y);
    return p;
}

// Low areas (crouching) are often long and narrow strips, one next to another: the middle of an edge 270 u long is far to the side,
// and every new path (one a second) started by going back to it. Under dm_magictree's stairs a bot went to and fro for 340 s (play
// data of #200). Where it's low the way crosses an edge at the place nearest to where it comes from.
static V3 LowPoint(int ai, int d, int bi, V3 p, V3 from)
{
    const NavArea &a = g_nav.areas[ai], &b = g_nav.areas[bi];
    if (d < 0 || d > 3 || !((a.attr | b.attr) & NAV_CROUCH) || ((a.attr | b.attr) & (NAV_PRECISE | NAV_JUMP)))
        return p;
    int k = d == 0 || d == 2 ? 0 : 1; // the edge goes along x or y
    float lo = max(a.lo[k], b.lo[k]) + 20.0f, hi = min(a.hi[k], b.hi[k]) - 20.0f, at = k ? from.y : from.x;
    if (hi - lo < 24.0f)
        return p;
    V3 q = p;
    (k ? q.y : q.x) = at < lo ? lo : at > hi ? hi : at;
    q.z = AreaZ(b, q.x, q.y);
    return fabsf(q.z - p.z) > 18.0f ? p : q;
}

static float NavWetCost(int area); // Zombie Giant: areas under water cost more
static float PvpDeathAreaCost(int area); // Phase 8: careful PvP bots avoid recent team death spots
// points of interest: see nav_tools.inl
static float PoiAreaCost(int area);
static bool PoiAvoidAt(V3 at);
static int PoiSpotCount();
static int LearnedSpotCount(); // where recorded players shot from (nav_tools.inl)
static V3 LearnedSpotAt(int i);
static V3 PoiSpotAt(int i);
// extra cost per nav area of the path being found, null for none (Zombie Conquest: each bot's own way, see ZConNewRoute)
static const std::vector<float>* g_navRouteCost = nullptr;
// the shut doors of the path being found (a mode's own, ZeMove): which one each area has across it (0 none), and what going into it costs.
// Once per door, however many areas it lies over
static const std::vector<int>* g_navShutOf = nullptr;
static float g_navShutCost = 0;
static float NavShutStep(int from, int to)
{
    if (!g_navShutOf || from >= (int)g_navShutOf->size() || to >= (int)g_navShutOf->size())
        return 0;
    int d = (*g_navShutOf)[to];
    return d && d != (*g_navShutOf)[from] ? g_navShutCost : 0.0f;
}
// and for each step up that takes the whole of a crouched jump (a mode's own, ZeMove): it fails as often as not from a narrow foothold
static float g_navHardJump = 0;
// the area the way begins at, when the bot swims far above the floor (a mode's own, ZeMove); -1: the one it's at
static int g_navSwimStart = -1;
static const float NAV_HARD_RISE = 50.0f;
// areas this bot couldn't get into a moment ago (see NavProgress): a path through them is the last choice, not forbidden
struct NavAvoid
{
    int area;
    float until;
};
static const float NAV_AVOID_COST = 1500.0f, NAV_AVOID_TIME = 12.0f;
static const std::vector<NavAvoid>* g_navAvoid = nullptr;
static float NavAvoidCost(int area, float now)
{
    if (g_navAvoid)
        for (auto& a : *g_navAvoid)
            if (a.area == area && now < a.until && a.until - now <= NAV_AVOID_TIME) // (a new map starts the clock again)
                return NAV_AVOID_COST;
    return 0.0f;
}

// ---- places that kill: the map's trigger_hurt brushes and drops too high to survive
// botassist's own paths (A* below: companions, Manhunt, Zombie Giant, human bots backing off from zombies) treated a
// jump off a balcony like a walk, so bots took the drop instead of the stairs, and some dropped into pits whose floor
// is a trigger_hurt (7 bots in one Mutation round). The hurt brushes (solid, entvars +0x11c != SOLID_NOT; damage at
// +0x210) are listed again every 5 s (doors and buttons can turn them on and off); nav areas inside one are left out
// of every path, a drop between areas costs extra beyond a step and drops above HURT_DROP_MAX are never taken.
static const int EV_SOLID = 0x11c, EV_DMG = 0x210;
// pev->maxspeed (entvars, CSO layout). The game holds a player in place with a max speed of 1 (the freeze time, Soccer's
// kickoff) or FL_FROZEN.
static const int EV_MAXSPEED = 0x240;
static bool HeldStill(void* e)
{
    unsigned char* v = Vars(e);
    return F<float>(v, EV_MAXSPEED) <= 1.0f || (F<int>(v, EV_FLAGS) & FL_FROZEN);
}

// ---- links nobody can walk (crowding.inl's BlockedLink): a wall the mesh doesn't know about
// The meshes link areas through func_walls, doors, barricades and breakables that came later (zm_chosun: a bot at the
// foot of func_wall *214 going for a point 93 u up, 17 stuck reports in a row), and each bot learnt it alone, for
// NAV_AVOID_TIME, at a cost too small to change its way. A stuck report whose body trace hits something marks the link
// from the bot's area to the one ahead (NavProgress); from LINK_BLOCK_HITS reports on, every bot's path costs
// NAV_BLOCK_COST more through it: any other way first, the same way as before when there is none. Kept NAV_BLOCK_KEEP
// after the last report (a door NAV_BLOCK_KEEP_DOOR: they open), and no longer once what was in the way is gone (broken
// breakables are left not solid, a func_wall_toggle turns off, a freed edict gets another class).
static const float NAV_BLOCK_COST = 20000.0f, NAV_BLOCK_KEEP = 90.0f, NAV_BLOCK_KEEP_DOOR = 20.0f;
// something that never moves or breaks (a func_wall, a func_breakable that takes no damage: zsh_deadcity_pvp's containers,
// health 50, takedamage 0): kept for the rest of the map. After 90 s each one was open again and the next bot walked into
// the same container (issue #76: *174, *179, *181, *184, *186). Still opened when it's gone (NavBlockPrune).
static const float NAV_BLOCK_KEEP_STATIC = 36000.0f;
static std::vector<BlockedLink> g_navBlocked;
// the links that cross something that never moves or breaks, all at once (NavBlockFixed): the mesh ran a row of parallel
// links through zsh_deadcity_pvp's containers (the game's mesh was made without them), and blocked one by one the bots
// walked along *186 trying the next one for minutes. Kept for the map, apart from g_navBlocked (64 at most).
static std::set<std::pair<int, int>> g_navFixed;
static std::vector<char> g_navFixedFrom; // per nav area: a link from here is in g_navFixed
static std::set<void*> g_navFixedDone;
static std::vector<char> g_navBlockFrom; // per nav area: a blocked link starts here
static int g_navBlockLevel = -1;
static int g_navBlockReports = 0;

static void NavBlockStart()
{
    if (g_navBlockLevel == g_nav.level)
        return;
    g_navBlockLevel = g_nav.level;
    g_navBlocked.clear();
    g_navBlockFrom.clear();
    g_navBlockReports = 0;
    g_navFixed.clear();
    g_navFixedFrom.clear();
    g_navFixedDone.clear();
}

// does the flat segment a-b pass through the box lo-hi (x, y)?
static bool SegmentCrossesBox2D(V3 a, V3 b, V3 lo, V3 hi)
{
    float t0 = 0.0f, t1 = 1.0f;
    float d[2] = { b.x - a.x, b.y - a.y }, s[2] = { a.x, a.y }, l[2] = { lo.x, lo.y }, h[2] = { hi.x, hi.y };
    for (int k = 0; k < 2; k++)
    {
        if (fabsf(d[k]) < 1e-4f)
        {
            if (s[k] < l[k] || s[k] > h[k])
                return false;
            continue;
        }
        float u0 = (l[k] - s[k]) / d[k], u1 = (h[k] - s[k]) / d[k];
        if (u0 > u1)
            std::swap(u0, u1);
        t0 = u0 > t0 ? u0 : t0;
        t1 = u1 < t1 ? u1 : t1;
        if (t0 > t1)
            return false;
    }
    return true;
}

// something solid that never moves or breaks: a func_wall, or a func_breakable that takes no damage (zsh_deadcity_pvp's
// containers). Doors, func_wall_toggle and anything breakable are not.
static bool NavFixedThing(void* ent)
{
    const char* cls = ent ? ClassName(ent) : nullptr;
    if (!cls || (strcmp(cls, "func_wall") && strcmp(cls, "func_breakable")))
        return false;
    unsigned char* v = Vars(ent);
    if (!F<int>(v, EV_SOLID))
        return false;
    return !strcmp(cls, "func_wall") || F<float>(v, EV_TAKEDAMAGE) == 0.0f;
}

// every link of the mesh whose way between the two areas' middles crosses ent's box (16 u wider: a body), both ends
// below its top (a link onto it, a ramp or a floor made of it, stays) and not passing under it: fn(from, dir, to)
template <class Fn>
static void NavLinksThrough(void* ent, Fn fn)
{
    unsigned char* v = Vars(ent);
    V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
    lo.x -= 16.0f, lo.y -= 16.0f, hi.x += 16.0f, hi.y += 16.0f;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
        for (int dir = 0; dir < 4; dir++)
            for (int j : g_nav.areas[i].adj[dir])
            {
                if (j < 0 || j >= (int)g_nav.areas.size())
                    continue;
                V3 a = g_nav.areas[i].center, b = g_nav.areas[j].center;
                float zLow = a.z < b.z ? a.z : b.z, zHigh = a.z > b.z ? a.z : b.z;
                // (under it: head below its bottom; onto it: an end within a step (18) of its top or above)
                if (zHigh + 72.0f < lo.z || zHigh + 18.0f >= hi.z)
                    continue;
                if (SegmentCrossesBox2D(a, b, lo, hi))
                    fn((int)i, dir, j);
            }
}

// those links, blocked for the rest of the map. report: one line for it (the map-load scan reports them all in one).
// is the way from an area to the next one clear of `ent` (something that never moves)? Its box isn't its shape: dm_gallery has one func_wall
// with pieces all over the map (284 links, nearly all of it), and Rendezvous 2's closed 19479 links of a mesh of 4930 areas, so the bots
// had no way that wasn't "closed" and walked as if there was no mesh. Here its real shape is asked, for a crouched body 32 wide
static bool NavLinkFree(void* ent, int from, int dir, int to)
{
    if (!g_TraceModel)
        return false;
    V3 p[3] = { g_nav.areas[from].center, Portal(from, dir, to), g_nav.areas[to].center };
    for (int k = 0; k < 2; k++)
    {
        float a[3] = { p[k].x, p[k].y, p[k].z + 38.0f }, b[3] = { p[k + 1].x, p[k + 1].y, p[k + 1].z + 38.0f };
        TraceResult tr;
        memset(&tr, 0, sizeof(tr));
        tr.flFraction = 1.0f;
        g_TraceModel(a, b, 3, ent, &tr); // (3: the crouched hull)
        if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 0.99f)
            return false;
    }
    return true;
}
static int g_navFreeLinks = 0; // in the box of a fixed thing and clear of its shape, since the map began
static int NavBlockFixed(void* ent, bool report = true)
{
    if (!g_navFixedDone.insert(ent).second)
        return 0;
    unsigned char* v = Vars(ent);
    if (g_navFixedFrom.size() != g_nav.areas.size())
        g_navFixedFrom.resize(g_nav.areas.size(), 0); // (the ladders' areas come after: what's closed already stays so)
    int added = 0;
    NavLinksThrough(ent, [&](int i, int dir, int j) {
        if (NavLinkFree(ent, i, dir, j))
        {
            g_navFreeLinks++; // (in its box, but not in its way)
            return;
        }
        if (g_navFixed.insert({ i, j }).second)
            added++;
        g_navFixedFrom[i] = 1;
    });
    const char* model = String(F<int>(v, 0xc8));
    if (report && added && g_navBlockReports++ < 100)
        Log("blocked: %s %s never moves or breaks: %d links through it closed for the rest of the map", ClassName(ent),
            model ? model : "", added);
    return added;
}

// at the start of each map (and match): everything that never moves or breaks closes the links through it before any
// bot walks into it. The game's meshes were made without some of them (zsh_deadcity_pvp's containers: 126 stuck reports
// in 5 minutes while the bots learned them one bump at a time, issue #76). Wherever botassist walks the bots (the zombie and
// co-op modes, and orders in every mode); in bomb defusal and hostage rescue the game's own bot code walks them with its
// own mesh, which this doesn't touch.
static int g_navFixedScanLevel = -1;
static void NavFixedScan()
{
    if (!g_nav.ok || g_nav.areas.empty() || g_navFixedScanLevel == g_nav.level || Now() < 3.0f)
        return; // (a map's clock begins at 1, and in its first frames nothing has its box yet: the scan found no fixed thing at all)
    g_navFixedScanLevel = g_nav.level;
    int things = 0, links = 0;
    g_navFreeLinks = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        if (!NavFixedThing(e))
            return;
        int n = NavBlockFixed(e, false);
        things += n > 0;
        links += n;
    });
    Log("navigation (%s): %d things that never move or break stand across the mesh: %d links through them closed for the map (%d more in their boxes are clear)",
        g_nav.map.c_str(), things, links, g_navFreeLinks);
}

static void NavCliffStart(); // nav_cliffs.inl: climbs of the mesh nobody can make
#include "nav_tough.inl" // glass and panels too tough to break on the way

static bool NavBlockDoor(const char* cls)
{
    return cls && (!strncmp(cls, "func_door", 9) || !strcmp(cls, "momentary_door"));
}

// a stuck report: the body trace from area `from` towards area `to` hit ent
static void NavBlockNote(int from, int to, void* ent, float now)
{
    NavBlockStart();
    if (from < 0 || to < 0 || from == to || !ent || from >= (int)g_nav.areas.size() || to >= (int)g_nav.areas.size())
        return;
    const char* cls = ClassName(ent);
    NavToughNote(ent);
    bool fixedThing = NavFixedThing(ent);
    float keep = NavBlockDoor(cls) ? NAV_BLOCK_KEEP_DOOR : fixedThing ? NAV_BLOCK_KEEP_STATIC : NAV_BLOCK_KEEP;
    bool was = LinkBlocked(g_navBlocked, from, to, now);
    NoteBlockedLink(g_navBlocked, from, to, now, keep, ent, F<int>(Vars(ent), EV_CLASSNAME));
    if (g_navBlockFrom.size() != g_nav.areas.size())
        g_navBlockFrom.assign(g_nav.areas.size(), 0);
    g_navBlockFrom[from] = 1;
    if (keep >= NAV_BLOCK_KEEP_STATIC && LinkBlocked(g_navBlocked, from, to, now))
        NavBlockFixed(ent);
    if (!was && LinkBlocked(g_navBlocked, from, to, now) && keep < NAV_BLOCK_KEEP_STATIC && g_navBlockReports++ < 100)
    {
        V3 at = g_nav.areas[from].center;
        const char* model = String(F<int>(Vars(ent), 0xc8));
        if (keep >= NAV_BLOCK_KEEP_STATIC)
            ; // (NavBlockFixed below says it)
        else
            Log("blocked: link %d->%d at (%.0f %.0f %.0f): %s %s in the way, every bot goes around for %.0f s", from, to, at.x,
                at.y, at.z, cls ? cls : "?", model ? model : "", keep);
    }
}

// before a path: the ones run out or whose blocker is gone leave the list
static void NavBlockPrune(float now)
{
    NavBlockStart();
    NavFixedScan();
    NavCliffStart();
    NavToughPrune();
    if (g_navBlocked.empty())
        return;
    bool changed = false;
    for (size_t i = g_navBlocked.size(); i-- > 0;)
    {
        BlockedLink& l = g_navBlocked[i];
        unsigned char* v = l.ent ? Vars(l.ent) : nullptr;
        bool gone = !v || F<int>(v, EV_CLASSNAME) != l.cls || !F<int>(v, EV_SOLID);
        if (gone && l.hits >= LINK_BLOCK_HITS && now < l.until && g_navBlockReports++ < 100)
            Log("blocked: link %d->%d open again (%s gone)", l.from, l.to, String(l.cls));
        if (gone || now >= l.until || now < l.last)
        {
            g_navBlocked.erase(g_navBlocked.begin() + i);
            changed = true;
        }
    }
    if (changed)
    {
        g_navBlockFrom.assign(g_nav.areas.size(), 0);
        for (const BlockedLink& l : g_navBlocked)
            if (l.from < (int)g_navBlockFrom.size())
                g_navBlockFrom[l.from] = 1;
    }
}

static float NavBlockCost(int from, int to, float now)
{
    if (from >= 0 && from < (int)g_navFixedFrom.size() && g_navFixedFrom[from] && g_navFixed.count({ from, to }))
        return NAV_BLOCK_COST;
    if (NavToughBlocks(from, to))
        return NAV_BLOCK_COST;
    if (from < 0 || from >= (int)g_navBlockFrom.size() || !g_navBlockFrom[from])
        return 0.0f;
    return LinkBlocked(g_navBlocked, from, to, now) ? NAV_BLOCK_COST : 0.0f;
}

// a link up a wall (areas joined by hand from the ground to a roof): the ladder, or any other way, first
static const float NAV_RISE_MAX = 80.0f;

// an area that is a wall: the game's own meshes lay one over a drop (dm_airport's basin: 153 u down in 25), linked both ways.
// True when it's entered from its foot (edgeZ: the height it's entered at)
static bool NavWallUp(const NavArea& a, float edgeZ)
{
    float lo = min(min(a.lo[2], a.hi[2]), min(a.neZ, a.swZ)), hi = max(max(a.lo[2], a.hi[2]), max(a.neZ, a.swZ));
    if (hi - lo <= NAV_RISE_MAX || edgeZ > (lo + hi) * 0.5f)
        return false;
    float wx = max(a.hi[0] - a.lo[0], 1.0f), wy = max(a.hi[1] - a.lo[1], 1.0f);
    float gx = max(fabsf(a.neZ - a.lo[2]), fabsf(a.hi[2] - a.swZ)) / wx, gy = max(fabsf(a.swZ - a.lo[2]), fabsf(a.hi[2] - a.neZ)) / wy;
    return max(gx, gy) > 1.5f; // (a floor to walk on rises 1.02 at most: 45.6 degrees)
}
static const float SAFE_DROP = 64.0f, HURT_DROP_MAX = 400.0f, DROP_COST = 4.0f;
struct HurtZone
{
    V3 lo, hi;
};
static std::vector<HurtZone> g_hurtZones;
static std::vector<char> g_navHurt; // per nav area: inside a hurt zone
static int g_hurtLevel = -1;
static float g_hurtNext = 0;

static bool InHurtZone(V3 p, float pad = 16.0f)
{
    if (g_hurtLevel != g_nav.level) // (still those of the map before)
        return false;
    for (auto& h : g_hurtZones)
        if (p.x > h.lo.x - pad && p.x < h.hi.x + pad && p.y > h.lo.y - pad && p.y < h.hi.y + pad &&
            p.z > h.lo.z - 72.0f && p.z < h.hi.z + pad)
            return true;
    return false;
}

static void UpdateHurtZones()
{
    float now = Now();
    if (g_hurtLevel == g_nav.level && now < g_hurtNext && now > g_hurtNext - 10.0f)
        return;
    bool newLevel = g_hurtLevel != g_nav.level;
    g_hurtLevel = g_nav.level;
    g_hurtNext = now + 5.0f;
    std::vector<HurtZone> zones;
    float minDmg = 1e9f, maxDmg = 0;
    int lasers = 0, movers = 0;
    // Besides trigger_hurt: beams that hurt (env_laser, env_beam between two points: the scenario maps' laser grids,
    // zs_contact 250 a touch, zs_defense 2500) while drawn, as small boxes along the beam; and moving or turning brushes
    // that hurt hard (crushers, saws: func_door 9999 in zs_behind...) where they are now. Bots walked into them (reports
    // 2026-11-27: "they keep walking on the lasers", "they go in saws"). A CBeam keeps its start in origin and its end in
    // angles (two point ends); EF_NODRAW: off.
    static const int EV_EFFECTS = 0x128, EV_AVELOCITY = 0x5c, EF_NODRAW = 128;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        unsigned char* v = Vars(e);
        float dmg = F<float>(v, EV_DMG);
        if (dmg <= 0)
            return;
        if (!strcmp(cls, "trigger_hurt"))
        {
            if (!F<int>(v, EV_SOLID))
                return;
            zones.push_back({ Vec((float*)(v + EV_ABSMIN)), Vec((float*)(v + EV_ABSMAX)) });
        }
        else if (!strcmp(cls, "env_laser") || !strcmp(cls, "env_beam"))
        {
            if ((F<int>(v, EV_EFFECTS) & EF_NODRAW) || dmg < 20.0f)
                return;
            V3 a = Vec((float*)(v + EV_ORIGIN)), b = Vec((float*)(v + EV_ANGLES));
            float len = Len(b - a);
            if (len < 16.0f || len > 4096.0f)
                return;
            int steps = (int)(len / 24.0f) + 1;
            for (int k = 0; k <= steps; k++)
            {
                V3 p = a + (b - a) * ((float)k / steps);
                zones.push_back({ p - V3{ 20, 20, 0 }, p + V3{ 20, 20, 0 } });
            }
            lasers++;
        }
        else if (dmg >= 100.0f && F<int>(v, EV_SOLID) &&
                 (!strncmp(cls, "func_door", 9) || !strcmp(cls, "func_rotating") || !strcmp(cls, "func_pendulum") ||
                  !strcmp(cls, "func_train") || !strcmp(cls, "func_tracktrain")))
        {
            // only while it moves or turns: a crusher at rest is a wall, a door that crushes when blocked is a door
            float sp = Len(Vec((float*)(v + EV_VELOCITY))) + Len(Vec((float*)(v + EV_AVELOCITY)));
            if (sp < 1.0f)
                return;
            zones.push_back({ Vec((float*)(v + EV_ABSMIN)) - V3{ 24, 24, 0 }, Vec((float*)(v + EV_ABSMAX)) + V3{ 24, 24, 0 } });
            movers++;
        }
        else
            return;
        minDmg = min(minDmg, dmg);
        maxDmg = max(maxDmg, dmg);
    });
    // (moving ones change place: the areas are worked out again whenever any zone did)
    bool same = zones.size() == g_hurtZones.size();
    for (size_t i = 0; same && i < zones.size(); i++)
        same = Len(zones[i].lo - g_hurtZones[i].lo) < 1.0f && Len(zones[i].hi - g_hurtZones[i].hi) < 1.0f;
    bool changed = !same || newLevel || g_navHurt.size() != g_nav.areas.size();
    g_hurtZones.swap(zones);
    if (!changed)
        return;
    g_navHurt.assign(g_nav.areas.size(), 0);
    int inside = 0;
    for (size_t i = 0; i < g_nav.areas.size(); i++)
    {
        const NavArea& a = g_nav.areas[i];
        if (InHurtZone(a.center, 0.0f))
            g_navHurt[i] = 1, inside++;
    }
    // nearly the whole mesh inside: a box that can't be a hazard where people walk (fun_checkmate in Bazooka Battle,
    // 2026-11-29: 408 of 408 areas, no bot moved). Paths ignore the zones then
    if (inside > 50 && inside * 10 > (int)g_nav.areas.size() * 9)
    {
        Log("hurt zones (%s): %d of %d nav areas inside them: taken for a box that isn't a hazard, paths ignore it",
            g_nav.map.c_str(), inside, (int)g_nav.areas.size());
        g_navHurt.assign(g_nav.areas.size(), 0);
        inside = 0;
    }
    static int reports = 0, reportLevel = -1;
    if (reportLevel != g_nav.level)
        reportLevel = g_nav.level, reports = 0;
    if (reports++ < 20)
        Log("hurt zones (%s): %d boxes (%d beams, %d moving brushes; damage %.0f..%.0f), %d of %d nav areas left out of paths",
            g_nav.map.c_str(), (int)g_hurtZones.size(), lasers, movers, g_hurtZones.empty() ? 0.0f : minDmg, maxDmg, inside,
            (int)g_nav.areas.size());
}

// (until they are worked out for this map, the list is that of the map before: areas with nothing in them were left out of the paths)
static bool NavAreaHurts(int i) { return g_hurtLevel == g_nav.level && i >= 0 && i < (int)g_navHurt.size() && g_navHurt[i]; }

static bool ClipFloor(void* bot, V3 at, float maxDrop, V3& floor);

// walking toward yaw from pos (feet-ish origin): would the bot drop more than maxDrop or into a hurt zone within
// `ahead` units? The ground is probed at a few points along the way.
static bool DropAhead(void* bot, V3 pos, float yaw, float ahead, float maxDrop)
{
    TraceResult tr;
    V3 dir{ cosf(yaw / RAD), sinf(yaw / RAD), 0 };
    V3 feet = pos - V3{ 0, 0, 36 };
    // (the walls by one line as far as it goes: it was one from the start to each point, half of the lines of a backing-off
    // bot, and those were most of botassist's time in a zombie match with 31 bots; #297's log)
    float room = Trace(pos, pos + dir * ahead, bot, 1, tr) ? ahead : tr.flFraction * ahead;
    for (float d = 24.0f; d <= ahead; d += 24.0f)
    {
        V3 at = pos + dir * d;
        if (room < d * 0.99f)
            return false; // a wall first: no drop that way
        V3 down = at - V3{ 0, 0, 36 + maxDrop };
        bool none = Trace(at, down, bot, 1, tr);
        V3 floor{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] };
        auto bad = [&] { return InHurtZone(floor + V3{ 0, 0, 8 }, 0.0f) || floor.z < feet.z - maxDrop; };
        // (or a clip brush over what the line found: the ledge along Hitchhiking's train, which only bodies stand on, with the
        // rails below; nobody dared to go out of its door)
        if ((none || bad()) && (!ClipFloor(bot, at + dir * 16.0f, maxDrop, floor) || bad()))
            return true; // no floor within maxDrop, or a deadly one
    }
    return false;
}

// Room for a jump that way: no drop within its length. Looked at only when a jump is wanted, and once: it was up to ten
// lines in every move of a bot backing off, nearly always for nothing.
struct JumpRoom
{
    void* bot;
    V3 pos;
    float yaw, maxDrop;
    int known = -1;
    bool operator()()
    {
        if (known < 0)
            known = !DropAhead(bot, pos, yaw, 120.0f, maxDrop);
        return known != 0;
    }
};

// ---- does a player's body fit? A line has no width: it passes a corner the 32 units of a player catch on, it doesn't see the clip
// brushes that only block players, and with "ignore monsters" it goes through every solid that isn't a brush (the engine skips all
// but SOLID_BSP). The hull is the crouching player's (32 x 32 x 36, the same width), raised to the upper half of a standing body, so
// steps and ramps pass under it and what's lower is for jumping (LedgeAhead). People and monsters move out of the way: they don't count.
static const int HULL_DUCK = 3;
static const float BODY_LIFT = 18.0f, BODY_LOOK = 32.0f, STAIRS_LIFT = 40.0f, STAIRS_RISE = 48.0f;

static void HullLine(V3 from, V3 to, int noMonsters, void* skip, TraceResult& tr)
{
    float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, noMonsters, HULL_DUCK, skip, &tr);
}

// A floor lines go through: a clip brush, which only bodies stand on (the stairs and the plane's back in dm_airport). Bots took
// it for a drop on every side and stood still at its foot. False: a body finds no floor there either.
static bool ClipFloor(void* bot, V3 at, float maxDrop, V3& floor)
{
    if (!g_TraceHull)
        return false;
    TraceResult tr;
    HullLine(at, at - V3{ 0, 0, 18 + maxDrop }, 1, bot, tr); // (18: half a ducked body)
    if (tr.fStartSolid || tr.fAllSolid)
        floor = at - V3{ 0, 0, 36 }; // it rises, or it's a wall: no drop
    else if (tr.flFraction < 1.0f)
        floor = V3{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] - 18 };
    else
        return false;
    return true;
}

// the whole standing body goes that far, its feet lifted by a step's height
static bool StandLine(void* skip, V3 feet, V3 step, float lift)
{
    float a[3] = { feet.x, feet.y, feet.z + 36.0f + lift }, b[3] = { a[0] + step.x, a[1] + step.y, a[2] + step.z };
    TraceResult tr;
    memset(&tr, 0, sizeof(tr));
    g_TraceHull(a, b, 1, 1 /* a person's */, skip, &tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
}

// how far along from -> to (player origins) the body gets, 0..1
static float BodyFraction(void* bot, V3 from, V3 to, TraceResult& tr)
{
    if (!g_TraceHull)
    {
        Trace(from, to, bot, 1, tr);
        return tr.flFraction;
    }
    V3 a = from + V3{ 0, 0, BODY_LIFT }, b = to + V3{ 0, 0, BODY_LIFT };
    HullLine(a, b, 0, bot, tr);
    bool inside = tr.fStartSolid || tr.fAllSolid;
    if (inside || (tr.flFraction < 1.0f && tr.pHit && (F<int>(Vars(tr.pHit), EV_FLAGS) & (FL_CLIENT | FL_MONSTER))))
        HullLine(a, b, 1, bot, tr);
    if (tr.fStartSolid || tr.fAllSolid)
        Trace(from, to, bot, 1, tr); // squeezed under something: all a hull can say is "stuck"
    return tr.flFraction;
}

static bool BodyClear(void* bot, V3 from, V3 to)
{
    TraceResult tr;
    return BodyFraction(bot, from, to, tr) >= 0.99f;
}

static V3 YawDir(float yaw) { return { cosf(yaw / RAD), sinf(yaw / RAD), 0 }; }

// the body can step towards yaw. Stairs and ramps rise into a level hull (the front of the box is 48 units ahead at the end of the
// look): above them it's free and the floor there is within reach, unlike a wall.
static bool BodyStep(void* bot, V3 pos, float yaw, float look = BODY_LOOK)
{
    V3 to = pos + YawDir(yaw) * look;
    if (BodyClear(bot, pos, to))
        return true;
    V3 up{ 0, 0, STAIRS_LIFT }, lift{ 0, 0, BODY_LIFT };
    TraceResult tr;
    if (g_TraceHull)
    {
        HullLine(pos + up + lift, to + up + lift, 1, bot, tr);
        if (tr.fStartSolid || tr.fAllSolid)
            return false; // a low ceiling: no room above to tell
    }
    if (!BodyClear(bot, pos + up, to + up))
        return false;
    if (Trace(to + up, to - V3{ 0, 0, 36 }, bot, 0, tr))
        return true;
    return tr.vecEndPos[2] - (pos.z - 36.0f) <= STAIRS_RISE;
}

// room for the body towards yaw, in units
static float BodyRoom(void* bot, V3 pos, float yaw, float len)
{
    TraceResult tr;
    return BodyFraction(bot, pos, pos + YawDir(yaw) * len, tr) * len;
}

// ---- ladders. This game's .nav files have none (they end after the areas), so they come from the map's func_ladder brushes:
// the area at the foot (floor within reach of the brush's bottom, at most 64 units beside it) and the area at the top (floor
// near the brush's top) are linked both ways for the A* below. A path through one gets two waypoints: where to step on and,
// flagged with the ladder, where to step off; NavTraverse climbs it (looking up or down and walking into it).
struct NavLadder
{
    V3 lo, hi;
    int bottom = -1, top = -1;
    V3 bottomPoint{}, topPoint{};
    int fails = 0; // climbs up in a row that ended back down (LadderClimbEnd)
    int face = 0;  // the side of its thin axis a body fits on halfway up (1, -1), when it's only one (LadderFace)
    int way = 0;   // LADDER_BOTH, or the only way the player lets it be taken (ladder_rules.inl)
    mutable void* ent = nullptr; // the map's func_ladder (LadderStands)
    mutable float lookAt = 0;
    mutable bool told = false;
};
static std::vector<NavLadder> g_ladders;

// ---- rides: what carries players across the meshes gen_nav.py builds (the .navtxt's "deck" and "ride" lines, LoadRides):
// a lift (func_door going up or down, func_plat) or a train (func_train along its path) has an area of its own at each stop,
// its deck, linked by walking to the floor beside it; a ride joins two decks, or a teleport's trigger to its destination. A
// path through one gets two waypoints: where to get on and, flagged NAV_RIDE_FLAG + ride, where it gets off; NavRideStep
// waits at the edge until the deck is there, steps on, stays on, and NextWaypoint neither repaths nor counts it stuck meanwhile.
struct NavDeck
{
    int area = -1;
    std::string cls;
    V3 size{}, at{};  // the mover's size; the middle of its floor at this stop
    float sink = 0;   // its floor below its top
};
struct NavRide
{
    int kind = 0;     // 0 lift, 1 train, 2 teleport
    int from = -1, to = -1, deckFrom = -1, deckTo = -1;
    V3 on{}, off{};
};
static std::vector<NavDeck> g_navDecks;
static std::vector<NavRide> g_navRides;
static const int NAV_RIDE_FLAG = 10000; // and NAV_LINK_FLAG: the links drawn with wp_link
static const int NAV_LINK_FLAG = 20000;
static const float RIDE_COST = 300.0f;
// the ride the bot is on or about to take: its waypoint is the way off (flagged), or the way on just before it; 0: none
static int RideFlagAhead(const std::vector<int>& flags, size_t index)
{
    if (index < flags.size() && flags[index] >= NAV_RIDE_FLAG && flags[index] < NAV_LINK_FLAG)
        return flags[index];
    if (index + 1 < flags.size() && flags[index] == 0 && flags[index + 1] >= NAV_RIDE_FLAG && flags[index + 1] < NAV_LINK_FLAG)
        return flags[index + 1];
    return 0;
}
// ---- links the player draws (wp_add / wp_link, nav_tools.inl; Bin\botassist_nav\<map>.links): points on the floor joined two
// by two, each way a path can take: walking straight, jumping, crouching, climbing or dropping from one to the other. A point
// belongs to the mesh's area under it, or to a small area of its own where the mesh has none (the top of a tractor), so a
// chain of points can lead where the mesh doesn't. A path through one gets two waypoints: its near point and, flagged
// NAV_LINK_FLAG + 2 x link (+ 1 the other way), its far one; NavTraverse goes straight at it the way the link says.
enum { LINK_WALK, LINK_JUMP, LINK_CROUCH, LINK_LADDER, LINK_DROP, LINK_KINDS };
struct NavLinkPoint
{
    V3 pos{};       // on the floor
    int area = -1;  // BuildLinkAreas
    bool made = false; // botassist's own (gone_floors.inl), not the file's: never saved
};
struct NavLink
{
    int a = -1, b = -1, kind = LINK_WALK;
    bool oneway = false; // only from a to b (a drop always)
    float speed = 0;     // a jump learned from a player: his speed when he took off (the run-up it needs), 0 unknown
    float cost = 0;      // FindPath's cost over its length, 0: the usual 16
    int fails = 0;       // jumps along it that fell short (NavTraverse): from LINK_JUMP_FAILS on, the other ways first
    bool off = false;    // not taken now (a way over a floor that came back)
    bool made = false;   // botassist's own (gone_floors.inl): never saved
    int over = -1;       // a ladder drawn over one of the map's: that one is taken instead (ladder_rules.inl)
    int climbs = -1;     // the map's ladder it goes up by (LadderStands), when it's a way of its own
    bool learned = false; // from players' recordings (gen_trails.py), not drawn
    bool joint = false;   // from a link's end off the mesh to the floor beside it (link_joints.inl)
};
static const int LINK_JUMP_FAILS = 2;
static std::vector<NavLinkPoint> g_linkPoints;
static std::vector<V3> g_navWalls; // "wall x y z" of <map>.links: what the mesh has there for floor is something in the way
#include "nav_cliffs.inl" // climbs of the mesh nobody can make, and those walls
static std::vector<NavLink> g_links;

static int g_laddersLevel = -1;
static std::vector<int> g_pathFlagsOut; // FindPath: per waypoint, 1 + ladder index when it is reached by that ladder, else 0

// the point of area a closest to p, pulled `into` units towards the area's centre
static V3 AreaPointNear(const NavArea& a, V3 p, float into)
{
    V3 q{ p.x < a.lo[0] ? a.lo[0] : p.x > a.hi[0] ? a.hi[0] : p.x, p.y < a.lo[1] ? a.lo[1] : p.y > a.hi[1] ? a.hi[1] : p.y, 0 };
    V3 c = a.center - q;
    c.z = 0;
    float l = Len2D(c);
    if (l > 1.0f)
        q = q + c * ((into < l ? into : l) / l);
    q.z = AreaZ(a, q.x, q.y);
    return q;
}

static float AreaGap2D(const NavArea& a, V3 lo, V3 hi)
{
    float dx = a.hi[0] < lo.x ? lo.x - a.hi[0] : a.lo[0] > hi.x ? a.lo[0] - hi.x : 0.0f;
    float dy = a.hi[1] < lo.y ? lo.y - a.hi[1] : a.lo[1] > hi.y ? a.lo[1] - hi.y : 0.0f;
    return sqrtf(dx * dx + dy * dy);
}

// The side a ladder is climbed on: the one with room for a body at more of three heights (a beam or a pipe in front of its
// middle says nothing: NaiyxYin's PR 306). 0 when both have as much, or neither
static int LadderFace(const NavLadder& l)
{
    if (!g_TraceHull)
        return 0;
    bool thinX = l.hi.x - l.lo.x < l.hi.y - l.lo.y;
    V3 mid = (l.lo + l.hi) * 0.5f;
    float off = (thinX ? l.hi.x - l.lo.x : l.hi.y - l.lo.y) * 0.5f + 18.0f;
    int face = 0;
    for (float f : { 0.25f, 0.5f, 0.75f })
        for (int s : { 1, -1 })
        {
            V3 at = mid + (thinX ? V3{ off * s, 0, 0 } : V3{ 0, off * s, 0 });
            at.z = l.lo.z + (l.hi.z - l.lo.z) * f;
            TraceResult tr;
            HullLine(at, at + V3{ 0, 0, 4 }, 1, nullptr, tr);
            if (!tr.fStartSolid && !tr.fAllSolid)
                face += s;
        }
    return face > 0 ? 1 : face < 0 ? -1 : 0;
}

// a small area of botassist's own on the platform a ladder leads to, when the mesh has none there (the watchtowers of Zombie
// Shelter: buildings of the match): floor beside the ladder's top on one of its four sides, with room to stand
static int LadderTopArea(const NavLadder& l, float bottomFloor)
{
    V3 mid{ (l.lo.x + l.hi.x) * 0.5f, (l.lo.y + l.hi.y) * 0.5f, 0 };
    float hx = (l.hi.x - l.lo.x) * 0.5f, hy = (l.hi.y - l.lo.y) * 0.5f;
    const V3 sides[4] = { { hx + 28.0f, 0, 0 }, { -hx - 28.0f, 0, 0 }, { 0, hy + 28.0f, 0 }, { 0, -hy - 28.0f, 0 } };
    for (const V3& off : sides)
    {
        V3 at{ mid.x + off.x, mid.y + off.y, l.hi.z + 48.0f };
        TraceResult tr;
        if (Trace(at, at - V3{ 0, 0, 120 }, nullptr, 1, tr) || tr.fStartSolid || tr.fAllSolid)
            continue;
        float fz = tr.vecEndPos[2];
        if (fz < l.hi.z - 72.0f || fz > l.hi.z + 24.0f || fz < bottomFloor + 64.0f)
            continue;
        V3 feet{ at.x, at.y, fz + 2.0f };
        if (!Trace(feet, feet + V3{ 0, 0, 70 }, nullptr, 1, tr))
            continue; // no room for a body
        NavArea a;
        a.id = 0xF0000000u + (unsigned)g_nav.areas.size();
        a.lo[0] = at.x - 20.0f, a.lo[1] = at.y - 20.0f, a.lo[2] = fz;
        a.hi[0] = at.x + 20.0f, a.hi[1] = at.y + 20.0f, a.hi[2] = fz;
        a.neZ = a.swZ = fz;
        a.center = { at.x, at.y, fz };
        g_nav.areas.push_back(a);
        return (int)g_nav.areas.size() - 1;
    }
    return -1;
}

// each drawn point's area: the mesh's floor under it (within 24 u), else a small one of its own
static void BuildLinkAreas()
{
    int made = 0;
    for (auto& p : g_linkPoints)
    {
        p.area = -1;
        float best = 24.0f;
        for (size_t i = 0; i < g_nav.areas.size(); i++)
        {
            const NavArea& a = g_nav.areas[i];
            if (p.pos.x < a.lo[0] - 1 || p.pos.x > a.hi[0] + 1 || p.pos.y < a.lo[1] - 1 || p.pos.y > a.hi[1] + 1)
                continue;
            float dz = fabsf(p.pos.z - AreaZ(a, p.pos.x, p.pos.y));
            if (dz < best)
            {
                best = dz;
                p.area = (int)i;
            }
        }
        if (p.area >= 0)
            continue;
        NavArea a;
        a.id = 0xE0000000u + (unsigned)g_nav.areas.size();
        a.lo[0] = p.pos.x - 16.0f, a.lo[1] = p.pos.y - 16.0f, a.lo[2] = p.pos.z;
        a.hi[0] = p.pos.x + 16.0f, a.hi[1] = p.pos.y + 16.0f, a.hi[2] = p.pos.z;
        a.neZ = a.swZ = p.pos.z;
        a.center = p.pos;
        g_nav.areas.push_back(a);
        p.area = (int)g_nav.areas.size() - 1;
        made++;
    }
    static int reports = 0;
    if (!g_linkPoints.empty() && reports++ < 40)
        Log("links (%s): %d points, %d links, %d points off the mesh (an area of their own)", g_nav.map.c_str(),
            (int)g_linkPoints.size(), (int)g_links.size(), made);
}

#include "link_joints.inl" // the ends of links off the mesh, joined to it

// getting off a ladder halfway: jumps back and steps to the side found for each ladder, ways in FindPath
#include "ladder_exits.inl"
// floors that go (a bridge that breaks under the first player, a floor that falls): no way over them, a jump across or a drop
#include "gone_floors.inl"
// the player's word on the ladders: which way each is taken, and the ones drawn over them
#include "ladder_rules.inl"
// ladders a jump over the floor
#include "ladder_high.inl"

// one entry per func_ladder of the map, in the map's order (FindPath's flags point into it), linked or not; a ladder whose top
// has no floor yet is looked at again every 20 s (built later)
static float g_laddersRetry = 0;
static int g_laddersIdleRetries = 0, g_laddersLinked = 0; // retries that linked nothing new (a map's ladder that never links)

// a ladder bots keep falling off costs more each time, so another way goes first; it stays a way when it's the only one
static float LadderFailCost(const NavLadder& l) { return l.fails < 3 ? 0.0f : 500.0f * (l.fails < 8 ? l.fails - 2 : 6); }

static float LadderQueueCost(int ladder, V3 from, float now); // the bots in line ahead of one that starts at `from`

static void BuildLadders()
{
    float now = Now();
    // (g_laddersRetry 0: no retry pending. It used to read as one for the map's first minute, the game's clock starting
    // near 0: the ladders were linked again on every call, each a full entity scan and every bot's path thrown away)
    bool retry = g_laddersLevel == g_nav.level && g_laddersRetry > 0 && now >= g_laddersRetry && now < g_laddersRetry + 60.0f;
    if ((g_laddersLevel == g_nav.level && !retry) || !g_nav.ok)
        return;
    bool firstTime = g_laddersLevel != g_nav.level;
    g_laddersLevel = g_nav.level;
    g_laddersRetry = 0;
    if (firstTime)
        g_laddersIdleRetries = g_laddersLinked = 0;
    if (g_nav.areas.size() > g_navBaseAreas)
        g_nav.areas.resize(g_navBaseAreas);
    g_ladders.clear();
    int seen = 0, made = 0;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        const char* cls = ClassName(e);
        if (!cls || strcmp(cls, "func_ladder"))
            return;
        seen++;
        unsigned char* v = Vars(e);
        g_ladders.push_back(NavLadder{});
        NavLadder& l = g_ladders.back();
        l.lo = Vec((float*)(v + EV_ABSMIN));
        l.hi = Vec((float*)(v + EV_ABSMAX));
        l.ent = e;
        if (l.hi.z - l.lo.z < 48.0f)
            return;
        V3 mid{ (l.lo.x + l.hi.x) * 0.5f, (l.lo.y + l.hi.y) * 0.5f, 0 };
        float bestB = 1e9f, bestT = 1e9f;
        for (size_t i = 0; i < g_nav.areas.size(); i++)
        {
            const NavArea& a = g_nav.areas[i];
            float gap = AreaGap2D(a, l.lo, l.hi);
            if (gap > 64.0f)
                continue;
            float floor = AreaPointNear(a, mid, 0.0f).z;
            // a scrap of floor linked to nothing (beside a pillar: Hitchhiking's two ladders behind the gate had one at each
            // foot, so no path went up them) only when there's no linked floor about as close
            float lone = a.adj[0].empty() && a.adj[1].empty() && a.adj[2].empty() && a.adj[3].empty() ? 48.0f : 0.0f;
            if (floor > l.lo.z - 40.0f && floor < l.lo.z + 40.0f && gap + fabsf(floor - l.lo.z) + lone < bestB)
            {
                bestB = gap + fabsf(floor - l.lo.z) + lone;
                l.bottom = (int)i;
            }
            if (floor > l.hi.z - 72.0f && floor < l.hi.z + 24.0f && gap + fabsf(floor - l.hi.z) + lone < bestT)
            {
                bestT = gap + fabsf(floor - l.hi.z) + lone;
                l.top = (int)i;
            }
        }
        if (l.bottom < 0)
            l.bottom = LadderHighBottom(l, mid);
        if (l.bottom >= 0 && (l.top < 0 || l.top == l.bottom))
        {
            l.top = LadderTopArea(l, AreaPointNear(g_nav.areas[l.bottom], mid, 0.0f).z);
            made += l.top >= 0;
        }
        if (l.bottom < 0 || l.top < 0 || l.bottom == l.top)
        {
            l.bottom = l.top = -1;
            g_laddersRetry = now + 20.0f;
            return;
        }
        l.bottomPoint = AreaPointNear(g_nav.areas[l.bottom], mid, 0.0f);
        l.topPoint = AreaPointNear(g_nav.areas[l.top], mid, 24.0f);
        if (l.topPoint.z - l.bottomPoint.z < 40.0f)
        {
            l.bottom = l.top = -1; // the two floors are about level: no climbing there
            return;
        }
        l.face = LadderFace(l);
        // its foot is where it's climbed from: the floor's nearest point can be behind it (cs_backalley: under the pane in front
        // of the other side)
        if (l.face)
        {
            bool thinX = l.hi.x - l.lo.x < l.hi.y - l.lo.y;
            V3 front{ mid.x, mid.y, 0 };
            (thinX ? front.x : front.y) += l.face * ((thinX ? l.hi.x - l.lo.x : l.hi.y - l.lo.y) * 0.5f + 20.0f);
            V3 foot = AreaPointNear(g_nav.areas[l.bottom], front, 0.0f);
            if (Len2D(foot - front) < 6.0f && Len2D(front - l.bottomPoint) > 6.0f && fabsf(foot.z - l.bottomPoint.z) < 24.0f)
                l.bottomPoint = foot;
        }
    });
    BuildLinkAreas();
    JoinLinkPoints();
    LadderRulesApply();
    BuildLadderExits();
    g_navGen++; // the areas after the mesh's were made again
    int linked = 0;
    for (auto& l : g_ladders)
        linked += l.bottom >= 0;
    // a retry that linked nothing new: after two the rest are left alone (user 2026-12-11, Hidden on hd_harlem: 3 of 18
    // ladders never link, so every 20 s the whole match the ladders were linked again and every bot's path thrown away,
    // part of the frame drops). Zombie Shelter keeps looking (its buildings bring ladders later)
    if (!firstTime && linked <= g_laddersLinked && ++g_laddersIdleRetries >= 2 && !ShelterActive())
        g_laddersRetry = 0;
    g_laddersLinked = max(g_laddersLinked, linked);
    static int reports = 0;
    if (seen && (firstTime || made) && reports++ < 40)
        Log("ladders (%s): %d of %d func_ladder linked into the navigation mesh (%d to a platform botassist added)", g_nav.map.c_str(),
            linked, seen, made);
}

// A* over areas; returns the waypoints from the bot's area to the goal. partial: when nothing connects to the goal, the way to the
// area closest to it (not reached: false without it)
static bool FindPathImpl(V3 from, V3 to, std::vector<V3>& out, bool partial);
#include "nav_reach.inl"
static bool FindPath(V3 from, V3 to, std::vector<V3>& out, bool partial = false)
{
    double t0 = PerfNow();
    bool ok = FindPathImpl(from, to, out, partial);
    NavReachSpent(PerfNow() - t0);
    g_perfPathSec += PerfNow() - t0;
    g_perfPaths++;
    return ok;
}
// Before a bot sets out for something: the way it would walk (FindPath, with the mode's route costs) checked every 48 u for
// danger (the mode says what: Zombie Shelter, a zombie nest turret's reach). True with the first such point: the mode
// picks something else instead of walking up to the danger, backing off and walking back (issue #76: bots stood at the
// nests for minutes on their way to a buy zone or the other team's shelter). The first `skip` units are left out (it may
// stand in it now: getting out is the mode's other job). No way at all is not this check's business: false.
template <class Fn> static bool RouteDanger(V3 from, V3 to, Fn danger, V3& where, float skip = 150.0f)
{
    std::vector<V3> path;
    if (!FindPath(from, to, path, false) || path.empty())
        return false;
    path.push_back(to);
    V3 prev = from;
    float walked = 0.0f;
    for (const V3& p : path)
    {
        float l = Len(p - prev);
        int steps = l > 48.0f ? (int)(l / 48.0f) : 1;
        for (int k = 1; k <= steps; k++)
        {
            V3 q = prev + (p - prev) * ((float)k / steps);
            if (walked + l * k / steps >= skip && danger(q))
            {
                where = q;
                return true;
            }
        }
        walked += l;
        prev = p;
    }
    return false;
}

static float g_pathCost = 0; // of the last search: NAV_BLOCK_COST or more, it goes through something closed (there's no other way)
static bool FindPathImpl(V3 from, V3 to, std::vector<V3>& out, bool partial)
{
    out.clear();
    g_pathCost = 0;
    g_pathFlagsOut.clear();
    int start = g_navSwimStart >= 0 ? g_navSwimStart : AreaAt(from), goal = AreaAt(to);
    if (start < 0 || goal < 0)
        return false;
    if (start == goal)
    {
        out.push_back(to);
        g_pathFlagsOut.push_back(0);
        return true;
    }
    BuildLadders();
    float pathNow = Now();
    NavBlockPrune(pathNow);
    GoneFloorsUpdate(pathNow);
    size_t n = g_nav.areas.size();
    // another search just walked everything that can be reached from here and the goal isn't in it (nav_reach.inl)
    bool cut = false;
    if (const NavReach* r = NavReachFind(start, goal, pathNow))
    {
        int closest = partial ? NavReachClosest(*r, start, to) : -1;
        if (closest < 0)
            return false;
        goal = closest;
        cut = true;
    }
    std::vector<float> cost(n, 1e30f);
    std::vector<int> parent(n, -1), parentDir(n, -1);
    std::vector<char> closed(n, 0);
    typedef std::pair<float, int> Node;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    cost[start] = 0;
    open.push({ Len(g_nav.areas[start].center - to), start });
    int expanded = 0;
    while (!open.empty() && expanded < 6000)
    {
        int cur = open.top().second;
        open.pop();
        if (closed[cur])
            continue;
        closed[cur] = 1;
        expanded++;
        if (cur == goal)
            break;
        for (int d = 0; d < 4; d++)
            for (int nb : g_nav.areas[cur].adj[d])
            {
                if (closed[nb] || (NavAreaHurts(nb) && nb != goal) || GoneArea(nb))
                    continue;
                // dropping down: the height between the two floors at their shared edge
                V3 edge = Portal(cur, d, nb);
                float drop = AreaZ(g_nav.areas[cur], edge.x, edge.y) - edge.z;
                if (drop > HURT_DROP_MAX)
                    continue;
                float c = cost[cur] + Len(g_nav.areas[nb].center - g_nav.areas[cur].center) + NavWetCost(nb) + NavTasteCost(g_nav.areas[nb].center, Len(g_nav.areas[nb].center - g_nav.areas[cur].center)) +
                          (g_navRouteCost && nb < (int)g_navRouteCost->size() ? (*g_navRouteCost)[nb] : 0.0f) + NavShutStep(cur, nb) +
                          (drop < -NAV_HARD_RISE ? g_navHardJump : 0.0f) +
                          (drop > SAFE_DROP ? (drop - SAFE_DROP) * DROP_COST : 0.0f) + (drop < -NAV_RISE_MAX || NavWallUp(g_nav.areas[nb], edge.z) ? NAV_BLOCK_COST : 0.0f) +
                          NavAvoidCost(nb, pathNow) + PoiAreaCost(nb) +
                          PvpDeathAreaCost(nb) + NavBlockCost(cur, nb, pathNow);
                if (c < cost[nb])
                {
                    cost[nb] = c;
                    parent[nb] = cur;
                    parentDir[nb] = d;
                    open.push({ c + Len(g_nav.areas[nb].center - to), nb });
                }
            }
        // a ride from this area (parentDir 1000 + ride)
        for (size_t ri = 0; ri < g_navRides.size(); ri++)
        {
            const NavRide& r = g_navRides[ri];
            if (r.from != cur || r.to < 0 || closed[r.to] || (NavAreaHurts(r.to) && r.to != goal))
                continue;
            float c = cost[cur] + Len(r.off - r.on) * 0.25f + RIDE_COST + NavAvoidCost(r.to, pathNow) + PoiAreaCost(r.to) +
                      PvpDeathAreaCost(r.to) + NavBlockCost(cur, r.to, pathNow);
            if (c < cost[r.to])
            {
                cost[r.to] = c;
                parent[r.to] = cur;
                parentDir[r.to] = 1000 + (int)ri;
                open.push({ c + Len(g_nav.areas[r.to].center - to), r.to });
            }
        }
        // a drawn link from this area (parentDir 2000 + 2 x link, + 1 the other way)
        for (size_t li = 0; li < g_links.size(); li++)
        {
            const NavLink& k = g_links[li];
            for (int back = 0; back < 2; back++)
            {
                if (back && (k.oneway || k.kind == LINK_DROP))
                    break;
                const NavLinkPoint& p = g_linkPoints[back ? k.b : k.a];
                const NavLinkPoint& q = g_linkPoints[back ? k.a : k.b];
                int nb = q.area;
                if (k.off || k.over >= 0 || (k.climbs >= 0 && p.area == cur && !LadderStands(g_ladders[k.climbs])) || p.area != cur || nb < 0 || nb == cur || closed[nb] || (NavAreaHurts(nb) && nb != goal) || GoneArea(nb))
                    continue;
                float c = cost[cur] + Len(q.pos - p.pos) + (k.cost > 0 ? k.cost : 16.0f) + NavAvoidCost(nb, pathNow) +
                          PoiAreaCost(nb) + PvpDeathAreaCost(nb) + NavBlockCost(cur, nb, pathNow) +
                          (k.kind == LINK_JUMP && k.fails >= LINK_JUMP_FAILS ? NAV_BLOCK_COST : 0.0f);
                if (c < cost[nb])
                {
                    cost[nb] = c;
                    parent[nb] = cur;
                    parentDir[nb] = 2000 + (int)li * 2 + back;
                    open.push({ c + Len(g_nav.areas[nb].center - to), nb });
                }
            }
        }
        // a ladder from this area (parentDir 4 + 2 x ladder, + 1 going down)
        for (size_t li = 0; li < g_ladders.size(); li++)
        {
            const NavLadder& l = g_ladders[li];
            if (l.bottom < 0)
                continue;
            int nb = l.bottom == cur ? l.top : l.top == cur ? l.bottom : -1;
            if (nb < 0 || closed[nb] || (NavAreaHurts(nb) && nb != goal) || GoneArea(nb) || !LadderGoes(l, nb == l.top))
                continue;
            float c = cost[cur] + Len(l.topPoint - l.bottomPoint) * 1.5f + 64.0f + LadderFailCost(l) + LadderQueueCost((int)li, from, pathNow) + NavAvoidCost(nb, pathNow) + PoiAreaCost(nb) +
                      PvpDeathAreaCost(nb) + NavBlockCost(cur, nb, pathNow);
            if (c < cost[nb])
            {
                cost[nb] = c;
                parent[nb] = cur;
                parentDir[nb] = 4 + (int)li * 2 + (nb == l.bottom ? 1 : 0);
                open.push({ c + Len(g_nav.areas[nb].center - to), nb });
            }
        }
        // a way off a ladder halfway (ladder_exits.inl: parentDir 3000 + 2 x exit, + 1 from the top)
        LadderExitEdges(cur, cost, [&](int nb, float c, int dir) {
            if (nb < 0 || closed[nb] || (NavAreaHurts(nb) && nb != goal))
                return;
            c += NavAvoidCost(nb, pathNow) + PoiAreaCost(nb) + PvpDeathAreaCost(nb) + LadderQueueCost(g_ladderExits[(dir - 3000) / 2].ladder, from, pathNow);
            if (c < cost[nb])
            {
                cost[nb] = c;
                parent[nb] = cur;
                parentDir[nb] = dir;
                open.push({ c + Len(g_nav.areas[nb].center - to), nb });
            }
        });
    }
    bool reached = parent[goal] >= 0;
    g_pathCost = reached ? cost[goal] : 1e9f;
    if (!reached)
    {
        if (!cut && open.empty())
            NavReachKeep(closed, pathNow);
        if (!partial)
            return false;
        int closest = -1;
        float closestDist = Len(g_nav.areas[start].center - to);
        for (size_t i = 0; i < n; i++)
            if (closed[i] && (int)i != start && Len(g_nav.areas[i].center - to) < closestDist)
            {
                closestDist = Len(g_nav.areas[i].center - to);
                closest = (int)i;
            }
        if (closest < 0)
            return false;
        goal = closest;
    }
    std::vector<int> chain;
    for (int a = goal; a != start && a >= 0; a = parent[a])
        chain.push_back(a);
    for (int i = (int)chain.size() - 1; i >= 0; i--)
    {
        int d = parentDir[chain[i]];
        if (d < 4)
        {
            // (to and from a ladder, a jump or a lift in the middle: from a side the body met the ladder's edge and hung there)
            const float lane = g_navLane;
            for (int k = max(i - 2, 0); k <= i + 1 && k < (int)chain.size(); k++)
                if (parentDir[chain[k]] >= 4)
                    g_navLane = 0;
            out.push_back(LowPoint(parent[chain[i]], d, chain[i], PortalPoint(parent[chain[i]], d, chain[i]), out.empty() ? from : out.back()));
            g_navLane = lane;
            g_pathFlagsOut.push_back(0);
            continue;
        }
        if (d >= 3000)
        {
            const NavLadderExit& x = g_ladderExits[(d - 3000) / 2];
            const NavLadder& l = g_ladders[x.ladder];
            out.push_back((d - 3000) % 2 ? l.topPoint : l.bottomPoint); // where to step on
            g_pathFlagsOut.push_back(0);
            out.push_back(x.land); // where it lands
            g_pathFlagsOut.push_back(NAV_EXIT_FLAG + (d - 3000));
            continue;
        }
        if (d >= 2000)
        {
            const NavLink& k = g_links[(d - 2000) / 2];
            bool back = (d - 2000) % 2 == 1;
            out.push_back(g_linkPoints[back ? k.b : k.a].pos); // its near point
            g_pathFlagsOut.push_back(0);
            out.push_back(g_linkPoints[back ? k.a : k.b].pos); // its far point
            g_pathFlagsOut.push_back(NAV_LINK_FLAG + (d - 2000));
            continue;
        }
        if (d >= 1000)
        {
            const NavRide& r = g_navRides[d - 1000];
            out.push_back(r.on); // where to get on
            g_pathFlagsOut.push_back(0);
            out.push_back(r.off); // where it gets off
            g_pathFlagsOut.push_back(NAV_RIDE_FLAG + (d - 1000));
            continue;
        }
        const NavLadder& l = g_ladders[(d - 4) / 2];
        bool down = (d - 4) % 2 == 1;
        out.push_back(down ? l.topPoint : l.bottomPoint); // where to step on
        g_pathFlagsOut.push_back(0);
        out.push_back(down ? l.bottomPoint : l.topPoint); // where to step off: climbed to
        g_pathFlagsOut.push_back(1 + (d - 4) / 2);
    }
    out.push_back(reached && !cut ? to : g_nav.areas[goal].center);
    g_pathFlagsOut.push_back(0);
    return true;
}

// ---------------------------------------------------------------- companions
enum Order
{
    ORDER_FOLLOW,      // default: stay near the leader
    ORDER_ESCORT,      // cover me: stay close to the leader
    ORDER_HOLD,        // hold this position
    ORDER_INDEPENDENT, // take point / storm the front: hunt monsters
};
static const char* OrderName(Order o)
{
    return o == ORDER_FOLLOW ? "follow" : o == ORDER_ESCORT ? "escort" : o == ORDER_HOLD ? "hold position" : "independent";
}

struct BotState
{
    void* edict = nullptr;
    float ladderTechSince = 0;   // climbing a ladder the fast way since (0: not), and given up on this ladder until
    float ladderPlainUntil = 0;
    int ladderTechSide = 0;
    float fireAt = -100;         // HoldFire: the last time the stock AI pressed attack
    float holdLog = -100;
    int slot = 0;                // place in the formation
    Order order = ORDER_FOLLOW;
    V3 holdSpot{};
    float holdYaw = 0;
    bool holdKept = false;       // a "hold" that ended with a change of team: it comes back (hold_orders.inl)
    int orderTeam = 0;           // what the bot was when it got its order
    bool orderZombie = false;
    void* target = nullptr;      // visible monster being shot
    void* threat = nullptr;      // closest monster, visible or not
    float nextScan = 0;
    std::vector<V3> path;
    size_t pathIndex = 0;
    V3 pathGoal{};
    float nextRepath = 0;
    V3 lastPos{};
    float lastProgress = 0;
    float unstickUntil = 0;
    float unstickSide = 1;
    // getting around (NavProgress, WalkYaw)
    V3 navAnchor{};              // where it was when the clock started: leaving this circle is progress
    float navAnchorAt = 0, navLastCall = -100;
    int navStuck = 0;            // times in a row it stayed in the circle
    void *breakWay = nullptr, *breakWayBad = nullptr; // break_way.inl: what it's breaking, what it gave up on
    float breakWayLook = 0, breakWayYaw = 0, breakWayHp = 0, breakWaySince = 0, breakWayBadUntil = 0;
    void* navHit = nullptr;      // what its body ran into the last time it was stuck (no player in the way), and when
    float navHitAt = -100;
    std::vector<V3> navCrumbs;   // places it came through: the way back is known to work
    std::vector<NavAvoid> navAvoid;
    V3 navBackTo{};
    float navBackUntil = 0;
    float navNextCheck = 0;      // shortcuts and crouching are looked at a few times a second
    V3 cornerFor{};              // corner_step.inl: the waypoint that isn't getting nearer, and the places to go by
    std::vector<V3> cornerWay;
    float cornerBest = 0, cornerSince = 0, cornerUntil = 0, cornerDone = -9;
    float duckUntil = 0;         // crouching: a low area of the mesh
    V3 bendAt{ 0, 0, -99999 }; // NextWaypoint: the waypoint it's within 20 u of, since when
    float bendSince = 0;
    std::vector<int> pathFlags;  // per waypoint of path: 1 + ladder index when reached by climbing it (FindPath)
    float gapJumpAt = -100;      // NavTraverse: the last jump over a gap or onto a ledge
    float ledgeRise = 0, ledgeZ = 0, ledgeUntil = 0, ledgeSince = 0, ledgeAirUntil = 0; // the high step in front of it (ledge_jump.inl)
    V3 ledgePos{}, ledgeTo{};
    float rideUntil = 0;         // NavRideStep: waiting for or on a lift, train or teleport: no repath, not stuck
    bool climbing = false;       // NavTraverse: on its way up or down a ladder
    int climbLadder = -1;        // the ladder it is climbing (g_ladders) and which way, since: kept to the end of the climb
    int exitDone = 0;            // LadderExitStep: off a ladder halfway by this path flag, when; its path stays till then
    float exitAt = 0, exitHoldUntil = 0;
    int jumpLink = -1;           // NavTraverse: the link it jumped along (g_links), to the far point's height: fell short?
    float jumpLinkZ = 0;
    V3 hangAt{}; // ladder_hang.inl
    float hangSince = 0;
    V3 jumpLinkFrom{};  // where it took off
    float linkHoldUntil = 0;     // in the air (or falling) along a link: the path stays till it lands
    float runupUntil = 0;        // backing off for a run-up before a long jump
    float leapAt = 0;            // the last time it did that because the leap would have missed (leap_aim.inl), and how often
    int leapTries = 0;
    bool climbUp = false;
    float climbSince = 0;
    float climbProgressZ = 0;     // NavTraverse: stuck-on-ladder detection (last Z with >= 16 u vertical progress)
    float climbProgressAt = 0;
    float climbUnstickUntil = 0;  // backing down / stepping off to clear a ladder jam
    bool climbUnstickDown = false;
    float ladderJumpAt = -100;    // LadderJumpFor
    float climbDismountUntil = 0; // airborne right after popping off the top of a ladder: steer onto topPoint till landed
    int climbTry = -1;           // LadderClimbEnd: the ladder it was last going up, when; how many climbs in a row failed
    float climbTryAt = -100;
    int climbFails = 0;
    V3 routeGoal{};              // modes/zombie_route.inl: where the human it goes up to was last
    float ladderWaitSince = -1, ladderWaitLast = -100; // LadderQueueWait: waiting for its turn at a ladder since
    float ladderWaitUntil = 0;   // waiting: no repath, not stuck (NextWaypoint, NavProgress)
    int ladderSkip = -1;         // a ladder it gave up waiting for: taken without waiting till ladderSkipUntil
    float ladderSkipUntil = 0;
    float navHeldLog = -100;     // NavProgress: when it last logged that the game holds this bot still
    int onLink = 0;             // NavTraverse: the drawn link it is taking (its path flag), 0: none
    float steerSide = 1, steerUntil = 0; // keeps going around an obstacle by the same side
    float jumpAt = -100;
    float strafeSide = 1, nextStrafe = 0;
    float lastFire = -100, nextReload = 0;
    bool firedSinceReload = false;
    float fireTime = 0;          // seconds spent firing since the last ammo purchase (ammo estimate)
    float nextRefill = 0, nextKill = 0;
    int killTries = 0;
    int roomBot = -1;            // index into g_matchBots: the room AI player this bot plays (name, weapons...)
    bool ordered = false;        // a player gave this bot an order (other modes: botassist only moves it then)
    int appliedClass = 0;        // room character already given to this bot
    float charFixAt = -100;      // ApplyTeamCharacter: last put back (not more than every 2 s)
    unsigned char* ownProfile = nullptr; // this bot's copy of its BotProfile with its room skill (see ApplyRoomSkill)
    int ownSkill = -1;
    unsigned ownTraits = 0;      // the personality written into ownProfile (its traits' stamp, see ApplyRoomSkill)
    int charTeam = 0;            // team its character belongs to (a swap to the other team gets a new one)
    bool wasAliveLoadout = false;
    float nextLoadoutCheck = 0;  // room weapons: check what it holds now and then
    int loadoutBuys = 0;         // buys of the room's weapons in this life
    int loadoutPrimary = 0, loadoutSecondary = 0, loadoutMelee = 0; // what it buys in this life
    bool nonePrimary = false, noneSecondary = false; // None drawn from its filter for this life: it drops what it gets
    float nextStrip = 0;         // "None" slots: drop that weapon
    int strips = 0;              // drops in this life
    void* commander = nullptr;   // who gave it
    bool driven = false;         // botassist drove this bot in the last command
    float modeMovedAt = -1;     // when the mode itself last moved the bot whole (Manhunt, Zombie Tag, Soccer, Prop Hunt)
    bool pvpControl = false;     // mode 0: botassist has its aim and trigger (pvp_mixed.inl)
    float nextDebug = 0, nextBeam = 0;
    float stockYaw = 0, stockPitch = 0; // angles the stock AI asked for in the last command
    int fireTick = 0;
    float idleYaw = 0, nextIdleLook = 0;
    float yaw = 0, pitch = 0;    // the aim we send
    bool aimInit = false;
    void* leader = nullptr;
    float nextLeaderScan = 0;
    bool wasAlive = false;
    float buyingSeen = 0, buyingHealth = 0; // respawns without a dead frame (UpdateBuying)
    V3 buyingOrigin = { 0, 0, 0 };
    bool newLife = false;
    float buyAt = 0, checkBuyAt = 0, buyEdgeCheck = 0;
    int boughtPrimary = 0, buyTries = 0;
    float unarmedLook = 0;       // when to look again whether a scenario bot is left without a gun (ScUnarmed)
    std::string modelBeforeBuy;
    void* lastTarget = nullptr;
    float targetSince = 0;       // when the current target was first seen (reaction time)
    float errYaw = 0, errPitch = 0, nextErr = 0; // aim error that wanders like a human's
    float flickYaw = 0, flickPitch = 0;          // error of the first snap to a new target, fades out
    float shotYaw = 0, shotPitch = 0;            // spread between shots: a new small error after each shot
    bool wasFiring = false;
    float targetLostAt = 0;                      // the target went out of sight (kept a moment)
    float burstEnd = 0, burstPause = 0;          // long range: bursts of fire
    float lastOnTarget = -100;                   // last time the line of fire was on a monster
    std::string tapModel;                        // weapon that didn't fire while held: semi-automatic
    float holdingSince = 0, punchAtHold = 0;
    int teamFixTries = 0;
    float nextTeamFix = 0;
    V3 roamGoal{};                               // spot around the leader to stand on
    bool hasRoam = false;
    float roamUntil = 0;
    V3 roamAnchor{};                             // leader position when the spot was chosen
    float lastHp = -1;
    float hurtAt = -100;                         // last damage that didn't come from a monster
    V3 safePos{};
    bool hasSafe = false;
    float safeCheck = 0;
    float escapeUntil = 0;
    float nextRoamPick = 0;
    int shots = 0, hits = 0;     // aim self-check: shots whose line actually crosses the target
    float nextAimLog = 0;
};
static BotState g_bots[64];
static Order g_teamOrder = ORDER_FOLLOW;

// another bot's state, if botassist keeps one for it (none is made)
static BotState* FindBotState(void* edict)
{
    for (auto& b : g_bots)
        if (edict && b.edict == edict)
            return &b;
    return nullptr;
}

// the order two bots in each other's way go in (crowding.inl): the formation slot, then the edict
static long long CrowdKey(const BotState& st, void* bot)
{
    return ((long long)st.slot << 32) | (long long)(DWORD)bot;
}
static float g_lastMonsterSeen = -100;
static std::vector<std::string> g_seen;

static BotState& StateFor(void* edict)
{
    int used = 0;
    for (auto& b : g_bots)
    {
        if (b.edict == edict)
            return b;
        used += b.edict != nullptr;
    }
    for (auto& b : g_bots)
        if (!b.edict)
        {
            b = BotState();
            b.edict = edict;
            b.slot = used;
            b.order = g_teamOrder;
            return b;
        }
    g_bots[0] = BotState();
    g_bots[0].edict = edict;
    return g_bots[0];
}

static void LogTarget(void* e)
{
    if (!cfg.logTargets)
        return;
    std::string cls = ClassName(e);
    for (auto& s : g_seen)
        if (s == cls)
            return;
    if (g_seen.size() < 200)
    {
        g_seen.push_back(cls);
        Log("first target of class '%s' (health %.0f, team %d)", cls.c_str(), F<float>(Vars(e), EV_HEALTH), F<int>(Vars(e), EV_TEAM));
    }
}

static int g_monsterLevel = -1; // level where monsters were seen: botassist drives the bots there all the time
static bool MonsterMap()
{
    float now = Now();
    static int seenLevel = -1;
    if (seenLevel != g_nav.level)
    {
        seenLevel = g_nav.level;
        g_lastMonsterSeen = -100;
    }
    return (now - g_lastMonsterSeen < 15.0f && now >= g_lastMonsterSeen) || g_monsterLevel == g_nav.level;
}

static void* HsMissileFirst(void* bot, V3 eye, void* best);
static bool HsNoChase(void* threat, void* target, V3 eye);

static void* FocusTarget(void* bot, V3 eye, void* best); // modes/scenario_orders.inl: the players' marked target
static bool SoIsFocus(void* e); // modes/scenario_orders.inl: e is the players' marked target (an object too)

static void ScanMonsters(void* bot, BotState& st, V3 eye)
{
    void* best = nullptr;
    void* nearest = nullptr;
    float bestDist = 1e30f, nearestDist = 1e30f;
    // the nearest one in sight: sight is checked nearest first and stops at the first seen. It was checked for each
    // monster nearer than the best so far, in the engine's order: with dozens of monsters, every bot ~7 times a second
    // (cfg.rescan), that was most of botassist's time in Zombie Scenario (up to 300 ms a second, frame drops on slower
    // PCs; reports 2026-11-27). Same pick as before.
    static std::vector<std::pair<float, void*>> found;
    found.clear();
    ForEntitiesNear(eye, HsScanRadius(), [&](void* e) {
        if (e == bot || !IsLivingMonster(e) || IsIgnored(ClassName(e)))
            return;
        g_lastMonsterSeen = Now();
        g_monsterLevel = g_nav.level;
        float d = Len(Center(e) - eye);
        if (HsTooFar(e, d))
            return;
        if (d < nearestDist)
        {
            nearestDist = d;
            nearest = e;
        }
        found.push_back({ d, e });
    });
    std::sort(found.begin(), found.end(), [](const std::pair<float, void*>& a, const std::pair<float, void*>& b) { return a.first < b.first; });
    for (auto& f : found)
        if (CanSee(bot, eye, f.second))
        {
            bestDist = f.first;
            best = f.second;
            break;
        }
    // stay on the current target until it dies or stays out of sight; switch only for an extreme threat:
    // a visible monster about to hit the bot while the current one is clearly farther away
    void* cur = st.target;
    if (cur && IsLivingMonster(cur) && best)
    {
        float curDist = Len(Center(cur) - eye);
        bool extreme = best && best != cur && bestDist < cfg.extremeThreat && curDist > bestDist * 1.8f;
        if (!extreme)
            best = cur;
    }
    else if (cur && IsLivingMonster(cur))
        best = cur;
    // objectives the players have to break (zbsbreak: the doors, gates and machines that open the way), the closest
    // visible one: when no monster is within OBJECTIVE_MONSTER_NEAR (it waited for no monster at all, which in Zombie
    // Scenario is almost never, so the way stayed shut; reports 2026-11-27). A monster that close comes first.
    static const float OBJECTIVE_MONSTER_NEAR = 600.0f;
    float monsterDist = best && IsLivingMonster(best) ? Len(Center(best) - eye) : 1e30f;
    if (nearestDist < monsterDist)
        monsterDist = nearestDist; // (one not in sight but this close is a threat too)
    if (monsterDist >= OBJECTIVE_MONSTER_NEAR && cfg.objectiveRange > 0)
    {
        float objDist = 1e30f;
        void* obj = nullptr;
        if (cur && IsObjective(cur) && CanSee(bot, eye, cur))
            obj = cur;
        else
        {
            found.clear(); // (nearest first, as above)
            ForEntitiesNear(eye, cfg.objectiveRange, [&](void* e) {
                if (IsObjective(e))
                    found.push_back({ Len(Center(e) - eye), e });
            });
            std::sort(found.begin(), found.end(), [](const std::pair<float, void*>& a, const std::pair<float, void*>& b) { return a.first < b.first; });
            for (auto& f : found)
                if (CanSee(bot, eye, f.second))
                {
                    objDist = f.first;
                    obj = f.second;
                    break;
                }
        }
        if (obj)
            best = obj;
    }
    best = HsMissileFirst(bot, eye, best);
    best = ShelterTarget(bot, eye, best); // Zombie Shelter Team Match: the other team
    best = FocusTarget(bot, eye, best);   // "shoot my target"
    st.target = best;
    st.threat = nearestDist < cfg.awareness ? nearest : (best && IsLivingMonster(best) ? best : nullptr);
    if (best)
        LogTarget(best);
}

// leader: the closest living human player
static void* FindLeader(V3 from)
{
    void* best = nullptr;
    float bestDist = 1e30f;
    ForEntitiesNear(from, 16384.0f, [&](void* e) {
        if (!IsHuman(e) || !Alive(e))
            return;
        float d = Len(Origin(e) - from);
        if (d < bestDist)
        {
            bestDist = d;
            best = e;
        }
    });
    return best;
}

// formation: spread the bots around the leader so they don't stack up
static V3 FormationSpot(void* leader, int slot, float distance)
{
    static const float offsets[] = { 140, -140, 180, 100, -100, 160, -160, 120 };
    float yaw = F<float>(Vars(leader), EV_VANGLE + 4) + offsets[slot % 8];
    V3 o = Origin(leader);
    V3 spot = { o.x + cosf(yaw / RAD) * distance, o.y + sinf(yaw / RAD) * distance, o.z };
    // stay on the leader's side of walls
    TraceResult tr;
    if (!Trace(o, spot, nullptr, 1, tr))
        spot = { o.x + (tr.vecEndPos[0] - o.x) * 0.7f, o.y + (tr.vecEndPos[1] - o.y) * 0.7f, o.z };
    // nothing to stand on (the leader is by a ledge): the bot would take the long way to the floor below
    for (float f : { 1.0f, 0.5f })
    {
        V3 s = o + (spot - o) * f;
        if (!Trace(s, s - V3{ 0, 0, 100 }, nullptr, 1, tr))
            return s;
    }
    return o;
}

// direction worth watching when nothing is around: the open one closest to the preferred yaw
static float OpenYaw(void* bot, V3 eye, float preferred)
{
    TraceResult tr;
    for (int i = 0; i < 8; i++)
    {
        float yaw = preferred + ((i & 1) ? 1 : -1) * ((i + 1) / 2) * 45.0f;
        V3 farPoint = { eye.x + cosf(yaw / RAD) * 400.0f, eye.y + sinf(yaw / RAD) * 400.0f, eye.z };
        if (Trace(eye, farPoint, bot, 1, tr) || tr.flFraction > 0.5f)
            return yaw;
    }
    return preferred;
}

// a waypoint where a body stands: the points of a path are on the floor, the last one is whatever the caller asked for
static V3 PathBody(const BotState& st, size_t i)
{
    V3 p = st.path[i];
    p.z += i + 1 == st.path.size() ? 18.0f : 36.0f;
    return p;
}

// nothing between a step's height and the waist on the straight way to waypoint i: BodyClear looks from 36 u above the feet
// up, so a kerb of 19 to 36 u was no obstacle to it, and a bot cutting the corner ran into the kerb (cs_assault's walkway at
// -640 1664, the play data of #200: a second or two there, till it jumped). The goal itself (the last one) can be at any height
static bool LegsClear(void* bot, const BotState& st, V3 pos, size_t i)
{
    if (!g_TraceHull || i + 1 >= st.path.size())
        return true;
    bool ducked = (F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */) != 0;
    float feetZ = pos.z - (ducked ? 18.0f : 36.0f);
    V3 a{ pos.x, pos.y, feetZ + 37.0f }, b = st.path[i] + V3{ 0, 0, 37 }; // the crouched hull, its bottom 19 u over the floor
    TraceResult tr;
    HullLine(a, b, 1, bot, tr);
    // under a low ceiling there's no room for it that high, and what BodyClear looks with doesn't fit either: everything looked open to who was in a
    // duct, and they cut its corners. There, the crouched body itself along the floor
    if (ducked && (tr.fStartSolid || tr.fAllSolid))
    {
        memset(&tr, 0, sizeof(tr));
        float p[3] = { pos.x, pos.y, pos.z + 1.0f }, q[3] = { b.x, b.y, st.path[i].z + 19.0f };
        g_TraceHull(p, q, 1, HULL_DUCK, bot, &tr);
    }
    return tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 0.99f;
}

// the waypoint is at the foot of an open drop the bot still stands over: not there yet (de_vertigo: a drop of 230 u was passed
// at the edge, the next point led back, and the next path to the edge again). With something over the waypoint there's no
// falling to it from here, and it's passed as any other
static bool DropAhead(void* bot, const BotState& st, V3 pos)
{
    V3 w = st.path[st.pathIndex];
    if (!g_TraceHull || (st.pathIndex < st.pathFlags.size() && st.pathFlags[st.pathIndex]) || pos.z - 36.0f - w.z <= 72.0f || Len2D(w - pos) < 12.0f)
        return false;
    TraceResult tr;
    HullLine(V3{ w.x, w.y, pos.z }, w + V3{ 0, 0, 40 }, 1, bot, tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
}

// floor all the way (no shortcut over a pit or through a hurt zone)
static bool FloorAlong(void* bot, V3 from, V3 to)
{
    TraceResult tr;
    V3 d = to - from;
    float len = Len2D(d);
    for (float s = 48.0f; s < len; s += 48.0f)
    {
        V3 at = from + d * (s / len);
        if (Trace(at, at - V3{ 0, 0, 100 }, bot, 1, tr))
            return false;
        if (InHurtZone(V3{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] + 8.0f }, 0.0f) || PoiAvoidAt(V3{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] }))
            return false;
    }
    return true;
}

#include "corner_step.inl" // round a corner the path cuts

static bool CoopUnstick(void* bot, BotState& st, V3 pos); // scenario_orders.inl
static bool HuntGoal(void* bot, BotState& st, V3 pos, V3& goal); // scenario_orders.inl
static bool BlastAway(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove); // modes/scenario_blast.inl
static bool BlastAt(V3 goal);
static bool ErGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove); // modes/scenario_errands.inl
static void DwGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove, float now); // modes/scenario_deep_water.inl
static bool CfStep(void* bot, BotState& st, V3 pos, float reach, void* leader, bool going, V3 goal, float& moveYaw, float now); // modes/scenario_fight.inl
static bool CfHands(void* bot, BotState& st, float reach, unsigned short& buttons, float now);
static void HsTargetBots(DWORD delta);                          // modes/human_scenario.inl
static bool CoopMode();
#include "key_binds.inl" // the console's bind, with any command
#include "ai_debug.inl" // the console's ai_debug: what each bot tries (ladders, jumps, stuck, idle) in botassist_ai.log; cfg files

// Every mode that walks a path goes through here, so this is where a bot that isn't getting anywhere is noticed. Moving doesn't count
// as getting anywhere: it has to leave a circle in time (a bot rubbing a corner or bouncing off it moves all the time). Then the area it
// was going into costs a lot for a while, so the new path takes another way if there is one, and the second time it also walks back
// to where it came from before trying again.
static const float NAV_STUCK_TIME = 1.5f, NAV_STUCK_MOVE = 64.0f, NAV_CRUMB_STEP = 96.0f, NAV_BACK_TIME = 1.2f, NAV_BACK_MIN = 80.0f;
static const float NAV_ASIDE = 64.0f, NAV_ASIDE_TIME = 1.0f;

// a living player in the way to wp: the body checks (BodyFraction) look through people, so a bot pressed against
// another one read as "nothing in the way of its body" and turned away from an area that was free
static void* PlayerInTheWay(void* bot, V3 pos, V3 wp)
{
    V3 to{ wp.x, wp.y, pos.z };
    float d = Len2D(to - pos);
    if (d < 1.0f)
        return nullptr;
    V3 dir = (to - pos) * (1.0f / d);
    void* found = nullptr;
    if (g_TraceHull)
    {
        TraceResult tr;
        V3 lift{ 0, 0, BODY_LIFT };
        HullLine(pos + lift, pos + dir * (std::min)(d, NAV_ASIDE) + lift, 0, bot, tr);
        if (tr.pHit && tr.pHit != bot && (F<int>(Vars(tr.pHit), EV_FLAGS) & FL_CLIENT) && Alive(tr.pHit))
            found = tr.pHit;
    }
    if (!found)
    {
        // pressed against each other (the hull starts inside them): the nearest one on the side it's going
        float best = 48.0f;
        ForEntitiesNear(pos, 48.0f, [&](void* e) {
            if (e == bot || !(F<int>(Vars(e), EV_FLAGS) & FL_CLIENT) || !Alive(e))
                return;
            V3 o = Origin(e) - pos;
            float od = Len2D(o);
            if (od < best && fabsf(o.z) < 72.0f && o.x * dir.x + o.y * dir.y > 0.0f)
            {
                best = od;
                found = e;
            }
        });
    }
    return found;
}

// steps out of the way for NAV_ASIDE_TIME: to a free side, else back (NextWaypoint walks to navBackTo meanwhile)
static void StepAside(void* bot, BotState& st, V3 pos, V3 wp, float now)
{
    V3 to{ wp.x, wp.y, pos.z };
    float d = Len2D(to - pos);
    V3 dir = d > 1.0f ? (to - pos) * (1.0f / d) : V3{ 1, 0, 0 };
    V3 perp{ -dir.y, dir.x, 0 };
    float first = st.unstickSide;
    V3 aside = pos - dir * NAV_ASIDE;
    for (float s : { first, -first })
        if (BodyClear(bot, pos, pos + perp * (s * NAV_ASIDE)))
        {
            aside = pos + perp * (s * NAV_ASIDE);
            st.unstickSide = s;
            break;
        }
    st.navBackTo = aside;
    st.navBackUntil = now + NAV_ASIDE_TIME;
}

// botassist.log's perf lines, for comparing builds: stuck reports in the last 30 s by what was in the way (the
// "stuck:" lines stop at 300 a map, these don't), and how many of them were bots the game held still
static int g_stuckCounts[4]; // a player, something, nothing; held still (of those)
// the same for ladders (the "takes a ladder" lines stop at 60 a map, the waits at 80): climbs started, waits for a
// turn, waits given up (LadderQueueWait)
static int g_ladderCounts[4]; // (and turns lost: LadderTurnLost)

static void NavProgress(void* bot, BotState& st, V3 pos, V3 goal, float now)
{
    // waiting for its turn at a ladder (LadderQueueWait; NavTraverse keeps it waiting), or held where it is by the game
    // (Soccer's kickoff: 9 bots counted "stuck" every 1.5 s for 15 s, turned off their way and walked back): not stuck
    bool held = HeldStill(bot);
    if (now < st.ladderWaitUntil || held)
    {
        st.navLastCall = now;
        st.navAnchor = pos;
        st.navAnchorAt = now;
        if (held && st.navStuck)
            st.navStuck = 0;
        static int heldReports = 0, heldLevel = -1;
        if (heldLevel != g_nav.level)
            heldLevel = g_nav.level, heldReports = 0;
        if (held && heldReports < 3 && now - st.navHeldLog > 30.0f)
        {
            st.navHeldLog = now;
            heldReports++;
            Log("stuck check: bot %d held still (max speed %.0f, flags 0x%x): not counted", st.slot,
                F<float>(Vars(bot), EV_MAXSPEED), F<int>(Vars(bot), EV_FLAGS));
        }
        return;
    }
    if (!st.navCrumbs.empty() && Len(pos - st.navCrumbs.back()) > 400.0f)
        st.navCrumbs.clear(); // respawned
    if (st.navCrumbs.empty() || Len2D(pos - st.navCrumbs.back()) > NAV_CRUMB_STEP)
    {
        st.navCrumbs.push_back(pos);
        if (st.navCrumbs.size() > 8)
            st.navCrumbs.erase(st.navCrumbs.begin());
    }
    bool paused = now - st.navLastCall > 0.5f || now < st.navLastCall; // wasn't walking
    st.navLastCall = now;
    bool moved = Len2D(pos - st.navAnchor) > NAV_STUCK_MOVE || fabsf(pos.z - st.navAnchor.z) > NAV_STUCK_MOVE; // (a ladder: up or down)
    if (paused || moved)
    {
        st.navAnchor = pos;
        st.navAnchorAt = now;
        if (moved)
            st.navStuck = 0;
        return;
    }
    if (now - st.navAnchorAt < NAV_STUCK_TIME)
        return;
    st.navAnchorAt = now;
    st.navStuck++;
    st.nextRepath = 0;
    if (st.navStuck >= 12 && CoopMode() && CoopUnstick(bot, st, pos))
        return; // ~20 s stuck in a co-op mode (a Zombie Shelter bot that spawned on a roof): put on the ground nearby
    V3 wp = st.pathIndex < st.path.size() ? st.path[st.pathIndex] : goal;
    // another player in the way (crowding.inl's WayDecision). Moving, it will be out of the way soon: the area ahead is
    // fine, so no other way and no walking back; of two bots the one with the higher key steps aside and the other keeps
    // going, for a person (or a bot botassist doesn't drive) it steps aside. Standing still (holding its holdout place,
    // waiting at a ladder), it won't move: it's gone around like a wall, the area ahead avoided and, the second time,
    // walking back. Moving: a driven bot that walked its path within 0.5 s and isn't waiting at a ladder, anyone else
    // going faster than 30 u/s.
    void* blocker = PlayerInTheWay(bot, pos, wp);
    int way = WAY_KEEP_GOING;
    if (blocker)
    {
        BotState* o = (F<int>(Vars(blocker), EV_FLAGS) & FL_FAKECLIENT) ? FindBotState(blocker) : nullptr;
        bool moving = o ? now >= o->navLastCall && now - o->navLastCall < 0.5f && now >= o->ladderWaitUntil
                        : Len2D(Vec((float*)(Vars(blocker) + EV_VELOCITY))) > 30.0f;
        way = WayDecision(o != nullptr, moving, CrowdKey(st, bot), o ? CrowdKey(*o, blocker) : 0);
        if (way == WAY_STEP_ASIDE)
            StepAside(bot, st, pos, wp, now);
    }
    bool aroundIt = !blocker || way == WAY_GO_AROUND; // (a wall, or someone standing there)
    int ahead = aroundIt ? AreaAt(wp) : -1, here = AreaAt(pos);
    // the point ahead can lie in the area it stands in (a big area the map's gate cuts through: zsh_hellride_pve, 95 stuck
    // reports against the world at one gate, 2026-11-29, and nothing marked): the next area of its path is the one ahead
    if (aroundIt && here >= 0 && (ahead < 0 || ahead == here))
        for (size_t i = st.pathIndex + 1; i < st.path.size() && i <= st.pathIndex + 4; i++)
        {
            int a = AreaAt(st.path[i]);
            if (a >= 0 && a != here)
            {
                ahead = a;
                break;
            }
        }
    // what its body runs into on its way (no player in the way): a wall or door the mesh links through marks that link for
    // every bot (NavBlockNote)
    TraceResult tr = {};
    float got = 1.0f;
    if (!blocker)
    {
        got = BodyFraction(bot, pos, V3{ wp.x, wp.y, pos.z }, tr);
        if (got < 0.99f && tr.pHit && ahead >= 0 && here >= 0 && ahead != here)
            NavBlockNote(here, ahead, tr.pHit, now);
        if (got < 0.99f && tr.pHit)
        {
            st.navHit = tr.pHit; // (Zombie Shelter breaks the barricade or the enemy building it ran into)
            st.navHitAt = now;
        }
    }
    g_stuckCounts[blocker ? 0 : got >= 0.99f || !tr.pHit ? 2 : 1]++;
    if (HeldStill(bot))
        g_stuckCounts[3]++; // (never: a held bot returns above; counted for the same line as build A)
    if (ahead >= 0 && ahead != here)
    {
        for (size_t i = st.navAvoid.size(); i-- > 0;)
            if (now >= st.navAvoid[i].until || st.navAvoid[i].until - now > NAV_AVOID_TIME || st.navAvoid[i].area == ahead)
                st.navAvoid.erase(st.navAvoid.begin() + i);
        if (st.navAvoid.size() >= 8)
            st.navAvoid.erase(st.navAvoid.begin());
        st.navAvoid.push_back({ ahead, now + NAV_AVOID_TIME });
    }
    if (st.navStuck >= 2 && aroundIt)
        for (size_t i = st.navCrumbs.size(); i-- > 0;)
            if (Len2D(st.navCrumbs[i] - pos) >= NAV_BACK_MIN)
            {
                st.navBackTo = st.navCrumbs[i];
                st.navBackUntil = now + NAV_BACK_TIME;
                break;
            }
    // botassist.log: where and against what, the next thing to look at when a bot stays stuck
    static int reports = 0, reportLevel = -1;
    if (reportLevel != g_nav.level)
        reportLevel = g_nav.level, reports = 0;
    if (blocker && reports++ < 300)
        Log("stuck: bot %d at (%.0f %.0f %.0f) going to (%.0f %.0f %.0f) by (%.0f %.0f %.0f), %d in a row: %s '%s' in the way, %s",
            st.slot, pos.x, pos.y, pos.z, goal.x, goal.y, goal.z, wp.x, wp.y, wp.z, st.navStuck,
            (F<int>(Vars(blocker), EV_FLAGS) & FL_FAKECLIENT) ? "bot" : "player", String(F<int>(Vars(blocker), EV_NETNAME)),
            way == WAY_GO_AROUND ? "standing still: goes around" : way == WAY_STEP_ASIDE ? "steps aside"
                                                                         : "keeps going (the other one steps aside)");
    if (g_aiDebug)
    {
        char what[200];
        const char* model = !blocker && tr.pHit ? String(F<int>(Vars(tr.pHit), 0xc8)) : nullptr;
        if (blocker)
            snprintf(what, sizeof(what), "%s '%s' in the way", (F<int>(Vars(blocker), EV_FLAGS) & FL_FAKECLIENT) ? "bot" : "player",
                     String(F<int>(Vars(blocker), EV_NETNAME)));
        else
            snprintf(what, sizeof(what), "%s %s", got >= 0.99f || !tr.pHit ? "nothing in the way of its body" : ClassName(tr.pHit),
                     got >= 0.99f || !model ? "" : model);
        AiStuck(bot, st, pos, goal, wp, what);
    }
    if (blocker)
        ;
    else if (reports++ < 300)
    {
        const char* model = tr.pHit ? String(F<int>(Vars(tr.pHit), 0xc8)) : nullptr;
        // (max speed: HeldStill reads it; a bot the game holds some other way would show here, not stuck yet reported)
        Log("stuck: bot %d at (%.0f %.0f %.0f) going to (%.0f %.0f %.0f) by (%.0f %.0f %.0f), %d in a row: %s %s (max speed %.0f)", st.slot, pos.x, pos.y, pos.z, goal.x, goal.y, goal.z, wp.x, wp.y, wp.z,
            st.navStuck, got >= 0.99f || !tr.pHit ? "nothing in the way of its body" : ClassName(tr.pHit), got >= 0.99f || !model ? "" : model,
            F<float>(Vars(bot), EV_MAXSPEED));
    }
}

// keeps st.path towards goal, returns the point to walk to (or false when there)
// partial: with no way to the goal, as close as it can get. Without it a one-point path means "no way": Conquest and the human bots
// of the zombie modes read it like that to choose another goal, so only who follows a player asks for this.
// on the wrong side of a ladder it's about to climb up (to height z), when its right one is known (LadderFace)
static bool LadderBehind(int ladder, V3 pos, float z)
{
    if (ladder < 0 || ladder >= (int)g_ladders.size() || !g_ladders[ladder].face || z < pos.z)
        return false;
    const NavLadder& l = g_ladders[ladder];
    bool thinX = l.hi.x - l.lo.x < l.hi.y - l.lo.y;
    float off = thinX ? pos.x - (l.lo.x + l.hi.x) * 0.5f : pos.y - (l.lo.y + l.hi.y) * 0.5f;
    return off * l.face < 0.0f;
}

// about to climb down a ladder whose mouth can't be walked to from here, crouched or not: a wall stands between
static bool LadderMouthShut(void* bot, int ladder, V3 pos, float z)
{
    if (ladder < 0 || ladder >= (int)g_ladders.size() || !g_ladders[ladder].face || z > pos.z - 72.0f || !g_TraceHull)
        return false;
    const NavLadder& l = g_ladders[ladder];
    bool thinX = l.hi.x - l.lo.x < l.hi.y - l.lo.y;
    V3 over = (l.lo + l.hi) * 0.5f;
    (thinX ? over.x : over.y) += l.face * ((thinX ? l.hi.x - l.lo.x : l.hi.y - l.lo.y) * 0.5f + 20.0f);
    V3 low = pos - V3{ 0, 0, (F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */) ? -16.0f : 2.0f }; // the crouched body over a step
    over.z = low.z;
    TraceResult tr;
    HullLine(low, over, 1, bot, tr);
    return tr.flFraction < 0.99f && !tr.fStartSolid && !tr.fAllSolid;
}

static int CwIndex(void* e); // custom_weapons.inl
static float NavLane(void* bot) // the same all match long, and well apart for players who came one after another
{
    float at = CwIndex(bot) * 0.618034f + (CwIndex(bot) ? 0.0f : 0.5f);
    return (at - floorf(at)) * 2.0f - 1.0f;
}

#include "ladder_ledge.inl" // a ladder that begins above a ledge

// The step it's beside isn't one it stands on: with the next one too high to jump onto from down here, it goes up on this one first. (By
// Hitchhiking's gate a truck goes up 48, 64, 104: a bot on the ground beside the first step had "passed" it and jumped at the second,
// 64 up where a jump reaches 63, while 28 others waited 3 minutes for the button behind it.)
static const float JUMP_REACH = 62.0f;
static bool StepUnclimbed(void* bot, const BotState& st, V3 pos, int flag)
{
    int flags = F<int>(Vars(bot), EV_FLAGS);
    if (flag || (st.pathIndex + 1 < st.pathFlags.size() && st.pathFlags[st.pathIndex + 1]) || F<int>(Vars(bot), 0x1f0 /* waterlevel */) > 1)
        return false;
    float feet = pos.z - ((flags & 0x4000 /* FL_DUCKING */) ? 18.0f : 36.0f), step = st.path[st.pathIndex].z, next = st.path[st.pathIndex + 1].z;
    return step > feet + 18.0f && next > feet + JUMP_REACH && next - step <= JUMP_REACH;
}

static bool NextWaypoint(void* bot, BotState& st, V3 pos, V3 goal, float arrive, V3& out, bool partial = false)
{
    float now = Now();
    if (Len2D(goal - pos) < arrive && fabsf(goal.z - pos.z) < 64)
    {
        st.path.clear();
        return false;
    }
    bool riding = now < st.rideUntil && RideFlagAhead(st.pathFlags, st.pathIndex) != 0;
    if (g_nav.ok && !riding)
        NavProgress(bot, st, pos, goal, now);
    if (now < st.navBackUntil && st.navBackUntil - now <= NAV_BACK_TIME && Len2D(st.navBackTo - pos) > 32.0f)
    {
        out = st.navBackTo;
        return true;
    }
    if (!g_nav.ok)
    {
        out = goal; // no mesh: straight line
        return true;
    }
    bool ladderWait = now < st.ladderWaitUntil; // (waiting for its turn at a ladder: the path through it stays)
    // climbing a ladder, or getting on one (at most LADDER_HOLD): the path through it stays too. A new path every second
    // started again at the waypoint before the ladder: at its foot the bot walked back to it and "took the ladder" again
    // (ze_bloodcastle, 2026-12-14: one bot 8 times in 10 s, the rest in a line behind it till the zombies came), and one
    // made on the ladder could lead off it, so the bot let go halfway up and fell (the user)
    // (on it at most LADDER_HOLD_ON: one stuck there gets a new path)
    const float LADDER_HOLD = 4.0f, LADDER_HOLD_ON = 15.0f;
    bool onLadderNow = F<int>(Vars(bot), 0x118 /* movetype */) == 5 /* MOVETYPE_FLY */;
    float climbFor = now - st.climbSince;
    bool climbHold = st.climbing && !st.path.empty() && climbFor >= 0 &&
                     climbFor < (onLadderNow ? LADDER_HOLD_ON : LADDER_HOLD);
    climbHold = climbHold || (now < st.exitHoldUntil && !st.path.empty()); // (off a ladder halfway, till it lands)
    climbHold = climbHold || (now < st.linkHoldUntil && !st.path.empty()); // (jumping or dropping along a link)
    climbHold = climbHold || (now < st.climbDismountUntil && !st.path.empty()); // (airborne right off a ladder's top)
    if (!riding && !climbHold &&
        (st.path.empty() || (now >= st.nextRepath && !ladderWait) || Len(goal - st.pathGoal) > 120.0f) &&
        !(NavReachBusy(now) && !st.path.empty() && now - st.nextRepath < 1.5f && Len(goal - st.pathGoal) < 400.0f))
    {
        g_navAvoid = &st.navAvoid;
        g_navLane = NavLane(bot);
        if (!FindPath(pos, goal, st.path, partial))
        {
            st.path = { goal };
            g_pathFlagsOut.assign(1, 0);
        }
        st.pathFlags = g_pathFlagsOut;
        if (st.pathFlags.size() != st.path.size())
            st.pathFlags.assign(st.path.size(), 0);
        g_navAvoid = nullptr;
        g_navLane = 0;
        st.pathIndex = 0;
        st.pathGoal = goal;
        st.nextRepath = now + 1.0f;
        st.navNextCheck = 0;
    }
    // close to this one: on to the next, unless that's round a corner the body wouldn't clear from here (or the end of a ladder
    // it hasn't climbed yet: right above or below it, the ladder still has to be climbed)
    // (the next one the top or foot of a ladder: no straight walk there to check, it's climbed, and the foot point counts
    // as passed within 80 u: the bot lines up in front of the ladder, away from it)
    auto ladderNext = [&]() {
        int nf = st.pathIndex + 1 < st.pathFlags.size() ? st.pathFlags[st.pathIndex + 1] : 0;
        return (nf > 0 && nf <= (int)g_ladders.size()) || (nf >= NAV_EXIT_FLAG && (nf - NAV_EXIT_FLAG) / 2 < (int)g_ladderExits.size());
    };
    while (st.pathIndex + 1 < st.path.size() && Len2D(st.path[st.pathIndex] - pos) < (ladderNext() ? 80.0f : 48.0f))
    {
        int curFlag = st.pathIndex < st.pathFlags.size() ? st.pathFlags[st.pathIndex] : 0;
        if (curFlag > 0 && curFlag <= (int)g_ladders.size() &&
            (onLadderNow || !(F<int>(Vars(bot), EV_FLAGS) & 0x200 /* FL_ONGROUND */)))
            break;
        // (the top of a ladder it climbed, with ground under its feet: that's it, also where the mesh lies under the floor. On
        // cs_assault's roof it lies 32 u lower: the bot turned back to the ladder to climb down to it, fell and climbed again)
        float above = pos.z - 36.0f - st.path[st.pathIndex].z;
        bool climbed = st.climbing && st.climbUp && curFlag == st.climbLadder + 1;
        if (curFlag && (above < -24.0f || above > (climbed ? 72.0f : 24.0f)))
            break;
        if (DropAhead(bot, st, pos))
            break;
        if (StepUnclimbed(bot, st, pos, curFlag))
            break;
        if (ladderNext() && !curFlag && !onLadderNow &&
            LadderHangsAbove(st.pathFlags[st.pathIndex + 1], pos.z - 36.0f, st.path[st.pathIndex].z, (F<int>(Vars(bot), EV_FLAGS) & 0x200 /* FL_ONGROUND */) != 0))
            break; // its foot is on something it has to jump onto first
        // (a ladder's foot isn't reached from behind the ladder, through the wall it's on: on cs_militia the bot stood there
        // pushing at it for good)
        if (ladderNext() && !curFlag && LadderBehind(st.pathFlags[st.pathIndex + 1] - 1, pos, st.path[st.pathIndex + 1].z) &&
            !BodyClear(bot, pos, PathBody(st, st.pathIndex)))
            break;
        // (nor its top through a wall: de_nuke's shaft that's entered from the north only)
        if (ladderNext() && !curFlag && Len2D(st.path[st.pathIndex] - pos) > 24.0f &&
            LadderMouthShut(bot, st.pathFlags[st.pathIndex + 1] >= NAV_EXIT_FLAG ? g_ladderExits[(st.pathFlags[st.pathIndex + 1] - NAV_EXIT_FLAG) / 2].ladder :
                            st.pathFlags[st.pathIndex + 1] - 1, pos, st.path[st.pathIndex + 1].z))
            break;
        float left = Len2D(st.path[st.pathIndex] - pos);
        if (!ladderNext() && left >= 20.0f && (!BodyClear(bot, pos, PathBody(st, st.pathIndex + 1)) || !LegsClear(bot, st, pos, st.pathIndex + 1)))
            break;
        // (nearer than that it's there, but crouched round a tight corner it still goes right up to it, for half a second: Blood Castle's tunnel, where
        // they turned 19 u before the bend and scraped along the wall's end, #405)
        if (!ladderNext() && !curFlag && left >= 6.0f && left < 20.0f && (F<int>(Vars(bot), EV_FLAGS) & 0x4000 /* FL_DUCKING */))
        {
            if (Len(st.bendAt - st.path[st.pathIndex]) > 1.0f)
                st.bendAt = st.path[st.pathIndex], st.bendSince = now;
            if (now - st.bendSince < 0.5f && !BodyClear(bot, pos, PathBody(st, st.pathIndex + 1)))
                break;
        }
        // (off a ladder's top: on with the way it had for a moment. A path made again on the roof's edge starts from the floor
        // nearest in height, the catwalk over cs_assault's roof: the bot walked off the edge to it)
        if (climbed)
            st.nextRepath = max(st.nextRepath, now + 1.0f);
        st.pathIndex++;
    }
    if (now >= st.navNextCheck || now < st.navNextCheck - 1.0f)
    {
        st.navNextCheck = now + 0.1f;
        // a shortcut to a later waypoint the whole body can walk to in a straight line
        size_t last = min(st.path.size() - 1, st.pathIndex + 3);
        for (size_t k = st.pathIndex; k <= last; k++)
            if (k < st.pathFlags.size() && st.pathFlags[k])
            {
                last = k > st.pathIndex ? k - 1 : st.pathIndex; // never past a ladder
                break;
            }
        // (in a precise area of the mesh, none: it keeps to the waypoints)
        int hereArea = AreaAt(pos);
        if (hereArea >= 0 && (g_nav.areas[hereArea].attr & NAV_PRECISE))
            last = st.pathIndex;
        for (size_t i = last; i > st.pathIndex; i--)
        {
            V3 body = PathBody(st, i);
            if (!st.cornerWay.empty() || (now < st.cornerDone + 2.0f && !CsFits(bot, pos, body)))
                break; // round a corner: its places first
            if (fabsf(body.z - pos.z) < 40 && BodyClear(bot, pos, body) && LegsClear(bot, st, pos, i) && FloorAlong(bot, pos, body))
            {
                st.pathIndex = i;
                break;
            }
        }
        // the mesh's low areas are for crouching
        // (and the one after this waypoint: a waypoint at the mouth of a low passage isn't passed while the bot stands, its
        // body doesn't fit the way to the next one, so the bot has to crouch before it). One higher up (a duct in a wall) is
        // jumped into standing and crouched in the air: crouching first, the jump wouldn't reach it.
        int bodyFlags = F<int>(Vars(bot), EV_FLAGS);
        float feetZ = pos.z - ((bodyFlags & 0x4000 /* FL_DUCKING */) ? 18.0f : 36.0f);
        bool grounded = (bodyFlags & 0x200 /* FL_ONGROUND */) != 0;
        auto low = [&](int area, float z) {
            return area >= 0 && (g_nav.areas[area].attr & NAV_CROUCH) && (!grounded || z <= feetZ + 20.0f);
        };
        V3 at = st.path[st.pathIndex];
        int here = AreaAt(pos), next = Len2D(at - pos) < 96.0f ? AreaAt(at) : -1;
        int after = st.pathIndex + 1 < st.path.size() && Len2D(st.path[st.pathIndex + 1] - pos) < 128.0f
                        ? AreaAt(st.path[st.pathIndex + 1]) : -1;
        // (the area it's at may be the ledge over its feet it's about to jump onto: crouched, it can't get up there, Blood Castle's
        // tunnel, #405)
        // (and what lies on the way to a waypoint further on: a shortcut to the tunnel's other end left it standing in front of its mouth)
        int mid = -1;
        V3 to{ at.x - pos.x, at.y - pos.y, 0 };
        float far_ = Len2D(to);
        for (float d : { 20.0f, 44.0f })
            if (mid < 0 && far_ > d + 10.0f)
            {
                V3 p = pos + to * (d / far_);
                int a = AreaAt(p);
                if (a >= 0 && low(a, AreaZ(g_nav.areas[a], p.x, p.y)))
                    mid = a;
            }
        if (mid >= 0 || low(here, here >= 0 ? AreaZ(g_nav.areas[here], pos.x, pos.y) : feetZ) || low(next, at.z) || (after >= 0 && low(after, st.path[st.pathIndex + 1].z)))
            st.duckUntil = now + 0.3f;
    }
    out = st.path[st.pathIndex];
    V3 by;
    if (!onLadderNow && !(st.pathIndex < st.pathFlags.size() && st.pathFlags[st.pathIndex]) &&
        CornerStep(bot, st, pos, PathBody(st, st.pathIndex), (F<int>(Vars(bot), EV_FLAGS) & 0x200 /* FL_ONGROUND */) != 0, now, by))
    {
        out.x = by.x;
        out.y = by.y;
    }
    return true;
}

// ---- places to stand: spread out around the leader, in the open, away from hurting places
struct Hazard
{
    V3 pos;
    float until;
};
static std::vector<Hazard> g_hazards;

static bool InHazard(V3 p)
{
    float now = Now();
    for (auto& h : g_hazards)
        if (now < h.until && Len2D(p - h.pos) < 170.0f && fabsf(p.z - h.pos.z) < 100.0f)
            return true;
    return false;
}

// open space around a point: free lines at waist height in most directions (not a corner)
static int OpenDirections(void* bot, V3 p)
{
    TraceResult tr;
    V3 a = p + V3{ 0, 0, 36 };
    int open = 0;
    for (int i = 0; i < 8; i++)
    {
        float y = i * 45.0f;
        if (Trace(a, a + V3{ cosf(y / RAD) * 110.0f, sinf(y / RAD) * 110.0f, 0 }, bot, 1, tr))
            open++;
    }
    return open;
}

// a spot near `around` (nav area centre) that is open, reachable, out of hazards and away from the other bots
static bool PickSpot(void* bot, BotState& st, V3 pos, V3 around, float minR, float maxR, V3& out)
{
    float now = Now();
    if (!g_nav.ok || g_nav.areas.empty() || now < st.nextRoamPick)
        return false;
    st.nextRoamPick = now + 1.5f; // retried at most this often
    // the map's points of interest first: somebody chose them
    int spots = PoiSpotCount(), firstSpot = spots ? rand() % spots : 0;
    for (int tries = 0; tries < 60 + spots; tries++)
    {
        bool chosen = tries < spots;
        V3 c = chosen ? PoiSpotAt((firstSpot + tries) % spots) : g_nav.areas[rand() % g_nav.areas.size()].center;
        float d = Len2D(c - around);
        if (d < minR || d > maxR || fabsf(c.z - around.z) > 160.0f || InHazard(c) || PoiAvoidAt(c))
            continue;
        bool crowded = false;
        for (auto& o : g_bots)
            if (&o != &st && o.edict && o.hasRoam && Len2D(o.roamGoal - c) < 200.0f)
                crowded = true;
        if (crowded || (!chosen && OpenDirections(bot, c) < 6))
            continue;
        std::vector<V3> path;
        if (!FindPath(pos, c, path) || path.size() > 60)
            continue;
        out = c;
        st.nextRoamPick = now;
        return true;
    }
    return false;
}

static const char* Str(int s);

// where to shoot: upper body, led a little by the target's movement. Bosses' boxes reach far above their bodies
// (Zombie Disaster Zone's boss: the bots shot into the air above it): on a target taller than a player the bots
// aim at most 100 units above its feet, where every big monster has a body.
static const float TALL_TARGET = 150.0f, TALL_AIM = 100.0f;
static V3 AimPoint(void* target)
{
    unsigned char* v = Vars(target);
    V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
    V3 p = (lo + hi) * 0.5f;
    float height = hi.z - lo.z;
    if (height > 600.0f && hi.x - lo.x > height * 0.9f && hi.y - lo.y > height * 0.9f)
        return p; // a ball of a box around what swims or flies (Rendezvous 3's shark: 2000 each way): 60 above its "feet" was
                  // under the sea's floor, and nobody ever fired at it (#442)
    if (height > TALL_TARGET && !HsFlying(target))
    {
        p.z = lo.z + TALL_AIM;
        static std::vector<std::string> seen;
        std::string model = Str(F<int>(v, 0xc8)); // pev->model
        if (std::find(seen.begin(), seen.end(), model) == seen.end() && seen.size() < 50)
        {
            seen.push_back(model);
            Log("tall target %s: box %.0f x %.0f x %.0f, aimed %.0f above its feet", model.c_str(), hi.x - lo.x,
                hi.y - lo.y, height, TALL_AIM);
        }
        return p;
    }
    p.z += height * 0.2f;
    return p + Vec((float*)(v + EV_VELOCITY)) * HsAimLead(target);
}

// half the target's width as seen from `dist` away, in degrees: the aim error that still hits
static float HitCone(void* target, float dist)
{
    unsigned char* v = Vars(target);
    float halfWidth = (F<float>(v, EV_ABSMAX) - F<float>(v, EV_ABSMIN)) * 0.35f;
    float cone = atan2f(halfWidth, dist > 1 ? dist : 1) * RAD;
    return cone < 1.0f ? 1.0f : cone > cfg.fireCone ? cfg.fireCone : cone;
}

static V3 Forward(float pitch, float yaw)
{
    float cp = cosf(pitch / RAD), sp = sinf(pitch / RAD), cy = cosf(yaw / RAD), sy = sinf(yaw / RAD);
    return { cp * cy, cp * sy, -sp }; // AngleVectors: positive pitch looks down
}

// a direction close to `yaw` the bot can walk without hitting a wall (knee height), or yaw itself
static float ClearYaw(void* bot, V3 pos, float yaw, float dist)
{
    TraceResult tr;
    static const float tries[] = { 0, 30, -30, 60, -60, 90, -90, 120, -120 };
    V3 knee = pos - V3{ 0, 0, 18 };
    for (float t : tries)
    {
        float y = yaw + t;
        V3 to = knee + V3{ cosf(y / RAD) * dist, sinf(y / RAD) * dist, 0 };
        if (Trace(knee, to, bot, 1, tr) && BodyStep(bot, pos, y))
            return y;
    }
    return yaw;
}

static int SightLevel() { return g_nav.level; } // sight.inl
#include "door_way.inl" // doors that open when walked into
static bool BreakWayWants(const BotState& st, void* e, float now); // break_way.inl: glass, planks it breaks when it faces them

// ClearYaw for walking a nav path: a line at knee height also hits stairs and ramps going up (40 u ahead they have
// risen above it), which sent the bot sideways instead of up them. It looks with the whole body (BodyStep), and goes round
// an obstacle by the side with more room, staying on that side: choosing again each frame had it bouncing off the middle.
static float WalkYaw(void* bot, V3 pos, float yaw, float dist)
{
    float look = dist < BODY_LOOK ? dist : BODY_LOOK;
    if (BodyStep(bot, pos, yaw, look))
        return yaw;
    BotState& st = StateFor(bot);
    float now = Now(), side = st.steerSide;
    if (now < st.duckUntil && st.duckUntil - now < 1.0f)
        return yaw; // into a low area of the mesh: to a standing body that's a wall
    TraceResult ahead;
    if (BodyFraction(bot, pos, pos + YawDir(yaw) * look, ahead) < 0.99f && (DoorOpensTouched(ahead.pHit) || BreakWayWants(st, ahead.pHit, now)))
        return yaw; // it opens when touched, or it's broken (turned aside, a bot never faced de_chateau's window)
    if (now >= st.steerUntil || st.steerUntil - now > 1.0f)
        side = BodyRoom(bot, pos, yaw + 60.0f, 160.0f) >= BodyRoom(bot, pos, yaw - 60.0f, 160.0f) ? 1.0f : -1.0f;
    static const float tries[] = { 30, 60, 90, 120 };
    for (float t : tries)
        for (float s : { side, -side })
            if (BodyStep(bot, pos, yaw + s * t, look))
            {
                st.steerSide = s;
                st.steerUntil = now + 0.6f;
                return yaw + s * t;
            }
    return yaw;
}

// something to jump onto right ahead: blocked just above a step's height (stairs pass), free at head height
static bool LedgeAhead(void* bot, V3 pos, float yaw)
{
    TraceResult tr;
    V3 dir{ cosf(yaw / RAD), sinf(yaw / RAD), 0 };
    V3 knee = pos - V3{ 0, 0, 14 }, head = pos + V3{ 0, 0, 20 };
    if (!Trace(knee, knee + dir * 24.0f, bot, 1, tr))
        return Trace(head, head + dir * 32.0f, bot, 1, tr);
    // stopped by what that line misses: a kerb between a step's height and the knee, a rail of bars, a clip brush. The legs
    // can't go on, the crouched body of a jump can (as_oilrig: against a rail over its way down for good)
    if (!g_TraceHull || Len2D(Vec((float*)(Vars(bot) + EV_VELOCITY))) > 40.0f || !(F<int>(Vars(bot), EV_FLAGS) & 0x200 /* FL_ONGROUND */))
        return false;
    V3 legs = pos + V3{ 0, 0, 1 }, over = pos + V3{ 0, 0, 38 };
    HullLine(legs, legs + dir * 16.0f, 1, bot, tr);
    if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 0.99f || tr.vecPlaneNormal[2] > 0.7f)
        return false;
    HullLine(legs, over, 1, bot, tr);
    if (tr.fStartSolid || tr.fAllSolid || tr.flFraction < 0.99f)
        return false;
    HullLine(over, over + dir * 32.0f, 1, bot, tr);
    return !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
}

// ---------------------------------------------------------------- the room's AI players
// The room list can hold AI players (CSNZ_Server: /addbot or the editor). When a match starts the server asks
// the game for as many bots per team and keeps their settings; each bot that joins takes the next AI player of
// its team: its name, character, weapons and skill.
struct MatchBot
{
    std::string name;
    int team = 2, primary = 0, secondary = 0, melee = 0, character = 0, skill = -1;
    int equipment = 0, likes = 0; // bot_equipment.inl
    std::vector<int> allowPrimary, allowSecondary, allowMelee; // weapon filter: random weapons come from these
    std::vector<int> allowCharacter; // the filter's characters (both teams): a random character comes from them
    std::vector<int> wear; // its accessories (items), none: the game's own at random (bot_costumes.inl)
    void* edict = nullptr; // the bot playing it
    bool fakePlayer = false; // Zombie Giant: played by a fake player who can be the giant (no bot), see ZgPlayer
    bool gone = false;       // a person took its place in this match: kicked, and not added again (KickForJoiners)
    bool filler = false;     // Battle Rush: one of the game's filler bots (not the room's), see BrAddFiller
    // ai_friends.inl: its things of each side (0 T, 1 CT), and, for one of the host's own, its abilities and wishes
    struct Side
    {
        int primary = 0, secondary = 0, melee = 0, character = 0, equipment = 0;
    } side[2];
    bool sides = false, own = false, thinks = true, wasAlive = false;
    int loadedSide = 0, style = 0, changes = 0, zombie = 0, overall = 50, stat[6] = {}, lives = 0, badLives = 0, kills = 0, deaths = 0;
    std::vector<int> more[2];
    float fragsAtSpawn = 0, lastFrags = 0, toughAt = 0;
};
static std::vector<MatchBot> g_matchBots;
static void AfRead(MatchBot& m, const std::string& obj); // ai_friends.inl
static void BeTastes(MatchBot& m, int share, int mode); // bot_equipment.inl
static int BeGrenade(MatchBot* m);
static void AfTakeSide(MatchBot& m, int team);
static void AfNewLife(void* bot, MatchBot* m);
static bool AfThinks(void* bot);
static float AfHears(void* bot);
static CRITICAL_SECTION g_matchLock;
static volatile LONG g_matchFetch = 0; // 0 idle, 1 fetching, 2 done
static volatile bool g_matchWear = false; // one of them has accessories of its own (bot_costumes.inl)
static bool g_matchKnown = false;      // the server answered: the room's list is the bot list of this match
static int g_matchAdded[3];            // bots the game added in this match, by team
static bool g_omWeapons;               // other_modes.inl: the plugin of the mode gives everybody their weapons
static bool g_omPlaying;               // the match is of a mode made with a plugin
static std::string g_omId;             // which one
static DWORD g_matchAsked[3];          // when it first asked for one of that team (0: any)
static int g_matchLevel = -1; // the level whose AI players were fetched

static int JsonInt(const std::string& obj, const char* key, int def)
{
    std::string k = std::string("\"") + key + "\":";
    size_t i = obj.find(k);
    return i == std::string::npos ? def : atoi(obj.c_str() + i + k.size());
}
static std::vector<int> JsonInts(const std::string& obj, const char* key)
{
    std::vector<int> out;
    std::string k = std::string("\"") + key + "\":[";
    size_t i = obj.find(k);
    if (i == std::string::npos)
        return out;
    const char* c = obj.c_str() + i + k.size();
    while (*c && *c != ']')
    {
        if ((*c >= '0' && *c <= '9') || *c == '-')
        {
            out.push_back(atoi(c));
            while ((*c >= '0' && *c <= '9') || *c == '-')
                c++;
        }
        else
            c++;
    }
    return out;
}
static std::string JsonStr(const std::string& obj, const char* key)
{
    std::string k = std::string("\"") + key + "\":\"";
    size_t i = obj.find(k);
    if (i == std::string::npos)
        return "";
    std::string out;
    for (i += k.size(); i < obj.size() && obj[i] != '"'; i++)
    {
        if (obj[i] == '\\' && i + 1 < obj.size())
            i++;
        out += obj[i];
    }
    return out;
}

static std::string HttpGet(const wchar_t* path)
{
    std::string body;
    HINTERNET ses = WinHttpOpen(L"botassist", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses)
        return body;
    WinHttpSetTimeouts(ses, 2000, 2000, 3000, 3000);
    HINTERNET con = WinHttpConnect(ses, L"127.0.0.1", (INTERNET_PORT)cfg.apiPort, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    if (req && WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(req, NULL))
    {
        char buf[4096];
        DWORD got = 0;
        while (WinHttpReadData(req, buf, sizeof(buf), &got) && got)
            body.append(buf, got);
    }
    if (req)
        WinHttpCloseHandle(req);
    if (con)
        WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return body;
}

static void WbSetMatch(int on, int applies); // weapon_balance.inl: the room's weapon balance for this match

// The room's arms restriction (CSO_WeaponRestrictType_<n>, /api/matchbots "weaponLimit"): the weapons botassist buys
// for bots keep to it. They ignored it (a Pistol Match with rifles, reports 2026-11-23): the game's buy menu keeps
// players to it, botassist's buy commands didn't. 0 none, 1 no AWP, 2 Classic, 3 Sniper Match, 4 Pistol Match, 5 Knife
// Match, 6 no flash bang, 7 AWP Match, 8 Grenade Match, 9 New Classic, 10 no AWP + no flash, 11 Classic (no flash),
// 12 New Classic (no flash), 13 Shotgun Battle, 16 New Classic (Zombie Hero): Zombie Hero Classic's, only its [ZHC] weapons
// and Counter-Strike's own, for the bots too (#356). New Classic: the game's own list (arms_list.inl, #394); pistols and melee stay in the
// Sniper, AWP and Shotgun matches.
static volatile LONG g_roomWeaponLimit = 0;
// The room's AI difficulty (/api/matchbots "botDifficulty", 0..7), -1 where the mode's room has none. Bots on "the
// room's difficulty" took the engine's bot_difficulty, which is always 0 here: they played Very easy whatever the
// room said (issue #217). Every mode's room has one (the server's GetDefaultBotAdd is 1 for all); without the server's
// answer they play Hard (ROOM_DIFFICULTY_NONE).
static volatile LONG g_roomDifficulty = -1;
static volatile LONG g_roomPlaces = 0; // the most players its room takes ("places"), 0 unknown
static volatile LONG g_roomPeople = 0; // people in the room as the match began ("people"), 0 unknown
static const int ROOM_DIFFICULTY_NONE = 4;
static volatile LONG g_roomWeaponType = 0; // "weaponRestrict", the map's own or the host's (modes/fight_yard.inl keeps its guns to it)
static bool SniperRes(const std::string& res)
{
    static const char* const kSnipers[] = { "awp", "svd", "m95", "m24", "m40", "m82", "as50", "sl8", "sg550", "g3sg1", "scout",
                                            "xm2010", "trg42", "l115", "wa2000", "dragunov", "vsk94", "sv98", "bendita",
                                            "railcannon", "crossbow", "bow" };
    for (const char* s : kSnipers)
        if (!res.compare(0, strlen(s), s))
            return true;
    return false;
}
static std::map<int, int> g_topWeapons; // item id -> grade: botassist_weapon_grades.txt (weapon_grades.inl)
static bool RoomGradeOk(int id);
static bool TypeAllowsWeapon(int id, int limit);
static bool RoomAllowsWeapon(int id)
{
    return RoomGradeOk(id) && TypeAllowsWeapon(id, (int)g_roomWeaponLimit) && TypeAllowsWeapon(id, (int)g_roomWeaponType);
}
#include "arms_list.inl" // what New Classic sells: the game's own list
static bool TypeAllowsWeapon(int id, int limit)
{
    if (id <= 0 || limit <= 0 || limit == 6)
        return true;
    int listed = ArmsListHas(id, limit);
    if (listed >= 0)
        return listed != 0;
    if (limit == 9 || limit == 12 || limit == 14 || limit == 15)
        return true;
    auto m = cfg.weaponModel.find(id);
    if (m == cfg.weaponModel.end() || m->second.size() <= 13)
        return limit == 1 || limit == 10; // (not in the list: only the AWP bans can let it through)
    std::string res = m->second.substr(9, m->second.size() - 13); // models/p_<res>.mdl, lower case
    auto c = cfg.weaponCategory.find(m->second);
    int cat = c != cfg.weaponCategory.end() ? c->second : 0;
    bool awp = !res.compare(0, 3, "awp");
    switch (limit)
    {
    case 1:
    case 10: return !awp;
    case 2:
    case 11: return cat == 11 || id <= 24; // Counter-Strike's own weapons (Item.csv 1-24)
    case 3: return cat == 1 || cat == 11 || (cat == 4 && SniperRes(res));
    case 4: return cat == 1 || cat == 11;
    case 5:
    case 8: return cat == 11;
    case 7: return cat == 1 || cat == 11 || awp;
    case 13: return cat == 1 || cat == 2 || cat == 11;
    case 16: return res.find("zhc") != std::string::npos || id <= 24;
    }
    return true;
}
static bool KnifeRoom() { return g_roomWeaponType == 5 || g_roomWeaponLimit == 5; }
// a random one of the list that the room allows, 0 none
#include "seen_weapons.inl" // random weapons: mostly ones already loaded
#include "zhc_guns.inl" // Zombie Hero Classic's own versions of the guns
static int AllowedFrom(const std::vector<int>& list)
{
    std::vector<int> ok;
    for (int x : ZhcOnce(list))
        if (RoomAllowsWeapon(x))
            ok.push_back(x);
    return ok.empty() ? 0 : SeenPick(ok);
}
static const char* TopWeaponsText(int ban)
{
    return ban == 3 ? "banned (Epic)" : ban == 2 ? "banned (Transcendence and Epic)" : ban ? "banned (Unique, Transcendence and Epic)" : "allowed";
}
#include "room_options.inl"
#include "weapon_filter.inl" // the room's weapon filters: only these weapons, or all but these
// the room option that bans the high-grade weapons (weapon_grades.inl has the purchases)
static bool RoomGradeOk(int id)
{
    if (g_filterBanned.count(id))
        return false; // (weapon_filter.inl)
    if (!g_roomOpts.noTopWeapons)
        return true;
    static bool read = false;
    if (!read)
    {
        read = true;
        char line[256];
        int item, grade;
        if (FILE* f = fopen((std::string(g_dir) + "botassist_weapon_grades.txt").c_str(), "r"))
        {
            while (fgets(line, sizeof(line), f))
                if (sscanf(line, "%d %d", &item, &grade) == 2)
                    g_topWeapons[item] = grade;
            fclose(f);
        }
        if (g_topWeapons.empty())
            Log("room options: botassist_weapon_grades.txt is missing: the high-grade weapons can't be told apart");
    }
    // Unique 4, Transcendence 5, Epic 6 and up. Unique alone are 215 of the 366: "almost every weapon" (#342)
    auto it = g_topWeapons.find(id);
    return it == g_topWeapons.end() || it->second < (g_roomOpts.noTopWeapons == 3 ? 6 : g_roomOpts.noTopWeapons == 2 ? 5 : 4);
}

static DWORD WINAPI FetchMatchBots(LPVOID)
{
    // Tutorial 1 and 2 are played alone and outside of any room: the server still had the last room's list (#360)
    std::string json = TutorialMap() ? "{\"bots\":[]}" : HttpGet(L"/api/matchbots");
    std::vector<MatchBot> bots;
    size_t i = json.find("\"bots\":[");
    if (i != std::string::npos)
        i += 8;
    while (i != std::string::npos)
    {
        // the list ends at its "]": the room's "options":{...} after it was read as one more bot, a nameless one
        // with a random look and weapons (in every match since the Extra Settings page)
        while (i < json.size() && (json[i] == ',' || json[i] == ' ' || json[i] == '\n' || json[i] == '\r' || json[i] == '\t'))
            i++;
        if (i >= json.size() || json[i] != '{')
            break;
        size_t a = i, b = json.find('}', a);
        if (a == std::string::npos || b == std::string::npos)
            break;
        std::string obj = json.substr(a, b - a + 1);
        MatchBot m;
        m.name = JsonStr(obj, "name");
        m.team = JsonInt(obj, "team", 2);
        m.primary = JsonInt(obj, "primary", 0);
        m.secondary = JsonInt(obj, "secondary", 0);
        m.melee = JsonInt(obj, "melee", 0);
        m.character = JsonInt(obj, "character", 0);
        m.skill = JsonInt(obj, "skill", -1);
        m.equipment = JsonInt(obj, "equipment", 0);
        m.likes = JsonInt(obj, "likes", 0);
        m.allowPrimary = JsonInts(obj, "allowPrimary");
        EqMerge(m.allowPrimary, JsonInts(obj, "allowEquipment"));
        m.allowSecondary = JsonInts(obj, "allowSecondary");
        m.allowMelee = JsonInts(obj, "allowMelee");
        m.allowCharacter = JsonInts(obj, "allowCharacter");
        m.wear = JsonInts(obj, "wear");
        AfRead(m, obj); // its other side's things, and the abilities of the host's own (ai_friends.inl)
        // a filter whose slot is only "None" ([-1]): a bot with a random weapon there gets none. With weapons too, None
        // stays in the list as one more draw: with 4 weapons and None, about 1 bot in 5 gets none (a new draw each life)
        auto none = [](int& slot, std::vector<int>& allow) {
            bool onlyNone = !allow.empty() && std::all_of(allow.begin(), allow.end(), [](int x) { return x == -1; });
            if (onlyNone && slot == 0)
                slot = -1;
            if (onlyNone)
                allow.clear();
        };
        none(m.primary, m.allowPrimary);
        none(m.secondary, m.allowSecondary);
        none(m.melee, m.allowMelee); // (melee None: only the default knife)
        BeTastes(m, JsonInt(json, "botTastes", 0), JsonInt(json, "mode", -1));
        bots.push_back(m);
        i = b + 1;
    }
    EnterCriticalSection(&g_matchLock);
    g_matchBots = bots;
    g_matchWear = std::any_of(bots.begin(), bots.end(), [](const MatchBot& b) { return !b.wear.empty(); });
    g_matchKnown = json.find("\"bots\":[") != std::string::npos;
    LeaveCriticalSection(&g_matchLock);
    WbSetMatch(JsonInt(json, "weaponBalance", 0), JsonInt(json, "weaponBalanceMode", 0));
    InterlockedExchange(&g_roomWeaponLimit, JsonInt(json, "weaponLimit", 0));
    InterlockedExchange(&g_roomWeaponType, JsonInt(json, "weaponRestrict", 0));
    InterlockedExchange(&g_roomDifficulty, JsonInt(json, "botDifficulty", -1));
    InterlockedExchange(&g_roomPeople, JsonInt(json, "people", 0));
    InterlockedExchange(&g_roomPlaces, JsonInt(json, "places", 0));
    if (g_roomWeaponLimit)
        Log("room arms restriction %d: bots buy only weapons it allows", (int)g_roomWeaponLimit);
    if (g_roomWeaponType)
        Log("room weapon type %d: bots buy only weapons it allows", (int)g_roomWeaponType);
    SetRoomOptions(json);
    SetRoomFilter(json);
    InterlockedExchange(&g_matchFetch, 2);
    Log("room AI players for this match: %d%s", (int)bots.size(), json.empty() ? " (server not reachable)" : "");
    for (auto& m : bots)
        Log("  '%s' team %d, primary %d, secondary %d, melee %d, character %d, skill %d, filter %d/%d/%d weapons, %d characters",
            m.name.c_str(), m.team, m.primary, m.secondary, m.melee, m.character, m.skill, (int)m.allowPrimary.size(),
            (int)m.allowSecondary.size(), (int)m.allowMelee.size(), (int)m.allowCharacter.size());
    return 0;
}

// a new map: get the room's AI players for this match (in the background)
static void UpdateMatchBots()
{
    if (g_nav.map.empty() || g_nav.level == g_matchLevel)
        return;
    g_matchLevel = g_nav.level;
    EnterCriticalSection(&g_matchLock);
    g_matchBots.clear();
    g_matchKnown = false;
    g_matchAdded[0] = g_matchAdded[1] = g_matchAdded[2] = 0;
    g_matchAsked[0] = g_matchAsked[1] = g_matchAsked[2] = 0;
    LeaveCriticalSection(&g_matchLock);
    // every bot's state goes: the last match's bots are gone, and their edicts may be too (2026-11-20: after a Gun
    // Deathmatch with 18 bots, Zombie Shelter's bots became bots 18-20 and every order read the old edicts: access
    // violations, and the bots followed no order and did no job)
    for (auto& b : g_bots)
        b = BotState();
    g_teamOrder = ORDER_FOLLOW;
    InterlockedExchange(&g_matchFetch, 1);
    FetchMatchBots(NULL);
}

static void Rename(void* bot, const std::string& name)
{
    if (!g_SetClientKeyValue || !g_GetInfoKeyBuffer || !g_IndexOfEdict || name.empty())
        return;
    char* info = g_GetInfoKeyBuffer(bot);
    int index = g_IndexOfEdict(bot);
    if (info && index > 0)
        g_SetClientKeyValue(index, info, "name", name.c_str());
}

static int TeamOf(void* e);

// an order (follow, hold...) ends when the bot and whoever gave it are no longer on one team: a bot infected while it held a
// spot stayed there as a zombie (issue #227)
#include "hold_orders.inl" // "hold this position", remembered from round to round
static void OrderTeamCheck(void* bot, BotState& st)
{
    HoldComesBack(bot, st);
    if (!st.ordered || st.order == ORDER_INDEPENDENT || !st.commander ||
        (TeamOf(st.commander) == TeamOf(bot) && (st.orderZombie || !HoZombie(bot))))
        return;
    HoldEnds(st);
    st.ordered = false;
    st.order = ORDER_INDEPENDENT;
    st.path.clear();
    static int reports = 0;
    if (reports++ < 40)
        Log("order: '%s' changed team: its order ends", String(F<int>(Vars(bot), EV_NETNAME)));
}
static bool BbHunts();         // modes/big_battle.inl
static bool BbGoal(void* bot, BotState& st, V3 pos, V3& goal, float& arrive, bool& wantMove);
static bool HdJoker(void* e);  // modes/hidden.inl
static bool HdOwns(void* bot); // modes/hidden.inl
static void HiddenWatch();     // modes/hidden.inl
static void PhFrame();         // modes/prop_hunt.inl
static void PlayRecFrame();    // play_record.inl
static bool PrSaid(void* player, const char* line, const std::string& word); // ..."/norecord"
static bool CoopMode();

// the room AI player this bot plays (assigned when its team is known), or null
static bool PtnIsPartner(void* bot); // Partner: see modes/partner.inl
static bool PtnCreatingPartner();

static const int MODE_TRAINING = 55; // Gun Range / training.
static MatchBot* RoomBotOf(void* bot, BotState& st)
{
    if (GameMode() == MODE_TRAINING || g_matchFetch != 2 || PtnIsPartner(bot))
        return nullptr;
    EnterCriticalSection(&g_matchLock);
    MatchBot* m = nullptr;
    if (st.roomBot >= 0 && st.roomBot < (int)g_matchBots.size() && g_matchBots[st.roomBot].edict == bot)
        m = &g_matchBots[st.roomBot];
    else
    {
        int team = TeamOf(bot);
        int pick = -1;
        for (size_t i = 0; team && i < g_matchBots.size() && pick < 0; i++)
            if (!g_matchBots[i].edict && !g_matchBots[i].fakePlayer && !g_matchBots[i].gone && g_matchBots[i].team == team)
                pick = (int)i;
        for (size_t i = 0; team && i < g_matchBots.size() && pick < 0; i++)
            if (!g_matchBots[i].edict && !g_matchBots[i].fakePlayer && !g_matchBots[i].gone)
                pick = (int)i;
        for (size_t i = (size_t)(pick < 0 ? g_matchBots.size() : pick); i < g_matchBots.size() && (int)i == pick; i++)
            {
                g_matchBots[i].edict = bot;
                st.roomBot = (int)i;
                m = &g_matchBots[i];
                Log("bot %d plays room AI player '%s'", st.slot, m->name.c_str());
                Rename(bot, m->name);
                break;
            }
    }
    if (m)
        AfTakeSide(*m, HoZombie(bot) ? 0 : TeamOf(bot)); // (the teams swapped: that side's weapons and character)
    LeaveCriticalSection(&g_matchLock);
    return m;
}

// skill 0..7 (the room's bot difficulty unless Skill= is set): turn speed, reaction time, aim error
struct Skill
{
    float turn, reaction, error;
    float flick;  // error of the first snap to a new target (degrees), fades out in `settle` seconds
    float settle;
    float spread; // spread between shots (degrees)
    float recoil; // part of the recoil the bot compensates
    float burst;  // seconds of fire per burst at long range
};
static float g_difficulty = 3;
static Skill CurrentSkill(int botSkill = -1)
{
    float d = botSkill >= 0 ? (float)botSkill : cfg.skill >= 0 ? (float)cfg.skill : g_difficulty;
    d = d < 0 ? 0 : d > 7 ? 7 : d;
    return { 360.0f + d * 90.0f, 0.5f - d * 0.05f, 1.6f - d * 0.18f, 6.0f - d * 0.7f, 0.45f - d * 0.04f,
             1.5f - d * 0.17f, 0.55f + d * 0.06f, 0.35f + d * 0.1f };
}
struct Personality;
static float PsClamp(float v);
static MatchBot* AfOf(void* bot);
static void AfTraits(const MatchBot& m, Personality& p);
#include "personality.inl" // the bots' personalities: six traits from each bot's name (Zombie Shelter reads them)
#include "ai_friends.inl"  // the host's own AI players: abilities, sides, changes of gun
#include "close_guns.inl"  // a saw, a flamethrower...: getting close enough
#include "bot_best_weapon.inl" // a Ripper or an Arbalest is their best weapon, not the pistol

// automatic weapons (SMGs, rifles, machine guns: miniguns need to spin up) keep the trigger held;
// pistols and shotguns are tapped. A held weapon that never kicks is semi-automatic: tapped from then on.
static bool HoldsTrigger(void* bot, BotState& st, float now)
{
    const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    std::string model = m ? m : "";
    for (auto& ch : model)
        ch = (char)tolower(ch);
    if (!model.empty() && model == st.tapModel)
        return false;
    auto it = cfg.weaponCategory.find(model);
    int cat = it != cfg.weaponCategory.end() ? it->second : 0;
    if (cat == 1 || cat == 2)
        return false;
    return true;
}

struct Command
{
    float yaw, pitch;
    float forward = 0, side = 0;
    unsigned short buttons;
};

static void Drive(void* bot, BotState& st, Command& cmd, float dt)
{
    OrderTeamCheck(bot, st);
    unsigned char* v = Vars(bot);
    float now = Now();
    V3 pos = Origin(bot), eye = Eye(bot);
    if (!st.aimInit)
    {
        st.yaw = cmd.yaw;
        st.pitch = cmd.pitch;
        st.aimInit = true;
    }
    if (now >= st.nextScan || (st.target && !IsLivingMonster(st.target) && !IsObjective(st.target) && !SoIsFocus(st.target)))
    {
        ScanMonsters(bot, st, eye);
        st.nextScan = now + cfg.rescan;
    }
    if (st.threat && !IsLivingMonster(st.threat))
        st.threat = nullptr;
    if (st.target)
    {
        TraceResult tr;
        bool seen = SightLine(eye, AimPoint(st.target), bot, st.target, tr) || tr.pHit == st.target ||
                    (tr.pHit && IsLivingMonster(tr.pHit)); // another monster in front: still there
        if (seen)
            st.targetLostAt = 0;
        else if (!st.targetLostAt)
            st.targetLostAt = now;
        else if (now - st.targetLostAt > 0.7f)
        {
            st.target = nullptr; // behind cover for a while: rescan right away
            st.targetLostAt = 0;
            st.nextScan = now;
        }
    }

    // ---- where to go
    if (now >= st.nextLeaderScan || (st.leader && (!IsHuman(st.leader) || !Alive(st.leader))))
    {
        st.leader = FindLeader(pos);
        st.nextLeaderScan = now + 0.5f;
    }
    void* leader = st.leader;
    // ordered to follow / cover someone: that player, not just the nearest one
    if (st.ordered && (st.order == ORDER_FOLLOW || st.order == ORDER_ESCORT) && st.commander && IsHuman(st.commander) &&
        Alive(st.commander) && TeamOf(st.commander) == TeamOf(bot))
        leader = st.commander;
    V3 goal = pos;
    float arrive = 60.0f;
    bool wantMove = false;

    // ---- hurt by the place (a damaging trigger, outside the shelter...): remember it and get out
    {
        float hp = F<float>(v, EV_HEALTH);
        if (st.lastHp >= 0 && hp < st.lastHp - 0.5f)
        {
            bool monsterNear = false;
            ForEntitiesNear(pos, 160.0f, [&](void* e) { monsterNear |= IsLivingMonster(e) != 0; });
            if (!monsterNear)
            {
                st.hurtAt = now;
                if (!InHazard(pos))
                {
                    g_hazards.push_back({ pos, now + 30.0f });
                    static int reports = 0;
                    if (reports++ < 30)
                        Log("bot %d hurt by the place at (%.0f %.0f %.0f): leaving it", st.slot, pos.x, pos.y, pos.z);
                }
                st.escapeUntil = now + 4.0f;
                st.hasRoam = false;
            }
        }
        st.lastHp = hp;
        if (now >= st.safeCheck)
        {
            st.safeCheck = now + 1.0f;
            if (now - st.hurtAt > 2.5f && !InHazard(pos))
            {
                st.safePos = pos;
                st.hasSafe = true;
            }
        }
        if (g_hazards.size() > 64)
            g_hazards.erase(g_hazards.begin());
    }
    if (!st.ordered && st.order != ORDER_INDEPENDENT && BbHunts())
        st.order = ORDER_INDEPENDENT;
    bool escaping = now < st.escapeUntil;
    bool blast = BlastAway(bot, st, pos, goal, arrive, wantMove); // a charge about to go off here
    if (blast)
        ;
    else if (escaping)
    {
        if (st.hasSafe && !InHazard(st.safePos))
            goal = st.safePos;
        else
        {
            V3 spot;
            if (PickSpot(bot, st, pos, pos, 150.0f, 700.0f, spot))
                st.safePos = goal = spot, st.hasSafe = true;
        }
        arrive = 40.0f;
        wantMove = true;
    }
    else if ((!st.ordered || st.order == ORDER_INDEPENDENT) && ShelterGoal(bot, st, pos, goal, arrive, wantMove))
        ; // Zombie Shelter: the mode's own tasks (gathering, warehouse, repairs...)
    else if ((!st.ordered || st.order == ORDER_INDEPENDENT) && ZfGoal(bot, st, pos, goal, arrive, wantMove))
        ; // Zombie Files: a weapon box to fetch (modes/zombie_files.inl)
    else if ((!st.ordered || st.order == ORDER_INDEPENDENT) && BbGoal(bot, st, pos, goal, arrive, wantMove))
        ; // Big Battle: its post in the front line (modes/big_battle.inl)
    else if ((!st.ordered || st.order == ORDER_INDEPENDENT) && ErGoal(bot, st, pos, goal, arrive, wantMove))
        ; // Zombie Scenario: its supply box, a health station, the barrier's machine (modes/scenario_errands.inl)
    else
    switch (st.order)
    {
    case ORDER_FOLLOW:
    case ORDER_ESCORT:
        if (leader)
        {
            float dist = st.order == ORDER_ESCORT ? 90.0f : cfg.followDistance;
            V3 lp = Origin(leader);
            float leaderDist = Len(lp - pos);
            // in a fight, stay put and shoot unless the leader walks away
            bool fighting = st.target && leaderDist < dist + 120.0f;
            // the leader stays around: spread out to an open spot near them, a different one per bot, and move
            // to another one now and then; when the leader walks away, follow in formation again
            bool leaderMoved = Len2D(lp - st.roamAnchor) > 160.0f || leaderDist > cfg.leash;
            if (st.order == ORDER_FOLLOW && cfg.roam && !leaderMoved && st.hasRoam && now < st.roamUntil)
            {
                if (!fighting)
                {
                    goal = st.roamGoal;
                    arrive = 50.0f;
                    wantMove = true;
                }
                break;
            }
            st.hasRoam = false;
            if (st.order == ORDER_FOLLOW && cfg.roam && Len2D(Vec((float*)(Vars(leader) + EV_VELOCITY))) < 40.0f &&
                leaderDist < cfg.leash)
            {
                V3 spot;
                if (PickSpot(bot, st, pos, lp, 120.0f, cfg.leash - 80.0f, spot))
                {
                    st.roamGoal = spot;
                    st.hasRoam = true;
                    st.roamAnchor = lp;
                    st.roamUntil = now + 6.0f + (rand() % 800) / 100.0f;
                    break;
                }
            }
            if (!fighting || leaderDist > dist + 120.0f)
            {
                goal = FormationSpot(leader, st.slot, dist);
                if (InHazard(goal))
                    goal = st.hasSafe ? st.safePos : pos;
                arrive = leaderDist > dist * 2 ? 50.0f : 70.0f;
                wantMove = true;
            }
        }
        break;
    case ORDER_HOLD:
        goal = st.holdSpot;
        wantMove = true;
        break;
    case ORDER_INDEPENDENT:
        if (st.threat && !st.target && !HsNoChase(st.threat, st.target, eye))
        {
            goal = Origin(st.threat);
            wantMove = true;
        }
        else if (!st.target && !st.threat && HuntGoal(bot, st, pos, goal))
            wantMove = true; // nothing in sight: towards the nearest monster of the map (Human Scenario's are far away)
        else if ((!st.threat || HsNoChase(st.threat, st.target, eye)) && leader && Len(Origin(leader) - pos) > 900.0f)
        {
            goal = FormationSpot(leader, st.slot, cfg.followDistance); // nothing to hunt: rejoin
            wantMove = true;
        }
        break;
    }
    const float reach = EqReach(bot); // (a saw, a flamethrower...: equipment_guns.inl)
    if (!blast && !escaping && EqCharge(bot, st, leader, reach, goal, arrive))
        wantMove = true;
    if (!blast)
        DwGoal(bot, st, pos, goal, arrive, wantMove, now);
    if (!blast && wantMove && BlastAt(goal))
        goal = pos, wantMove = false; // (it waits outside)

    V3 waypoint;
    bool moving = wantMove && NextWaypoint(bot, st, pos, goal, arrive, waypoint, true);
    bool walkingPath = moving; // (strafing and backing off below aren't: they don't count as being stuck)
    float moveYaw = 0;
    if (moving)
    {
        moveYaw = YawOf(waypoint - pos); // (jumps up to a waypoint above, over gaps, ladders: NavTraverse)
    }

    // ---- combat movement: get away from monsters that come close, strafe at mid range
    void* danger = st.target ? st.target : st.threat;
    if (danger && !IsLivingMonster(danger))
        danger = nullptr;
    bool leashed = (st.order == ORDER_FOLLOW || st.order == ORDER_ESCORT) && leader &&
                   Len2D(Origin(leader) - pos) > cfg.leash * 0.75f;
    if ((leashed && moving) || blast)
        danger = nullptr; // too far behind: catch up first, shoot while walking
    // (its personality, every mode: a careful bot backs off sooner, a hothead lets them come closer, personality.inl)
    float flee = cfg.fleeDistance * (1.0f - 0.35f * PsBold(PersonalityOf(bot)));
    if (reach > 0)
        flee = reach < 150.0f ? 0.0f : (std::min)(flee, reach * 0.35f);
    const bool crowd = !blast && !escaping && !(leashed && moving) && CfStep(bot, st, pos, reach, leader, wantMove, goal, moveYaw, now);
    if (crowd)
        moving = true, walkingPath = false, danger = nullptr; // (Zombie Scenario, Disaster Zone: away from all of them, not the nearest)
    if (danger)
    {
        float d = Len2D(Center(danger) - pos);
        if (d < flee && !HsFlying(danger) && !ShelterStandGround(bot))
        {
            float away = YawOf(pos - Center(danger));
            // back off towards the leader's side rather than straight away from them
            if (leader && (st.order == ORDER_FOLLOW || st.order == ORDER_ESCORT))
            {
                float toLeader = YawOf(Origin(leader) - pos);
                float diff = AngleDiff(toLeader, away);
                if (fabsf(diff) > 60.0f)
                    away += diff > 0 ? diff - 60.0f : diff + 60.0f;
            }
            moveYaw = ClearYaw(bot, pos, away, 96.0f);
            moving = true;
        }
        else if (st.target && !moving && d < 700.0f)
        {
            if (now >= st.nextStrafe)
            {
                st.strafeSide = -st.strafeSide;
                st.nextStrafe = now + 0.6f + (rand() % 60) / 100.0f;
            }
            moveYaw = ClearYaw(bot, pos, YawOf(Center(st.target) - pos) + 90.0f * st.strafeSide, 64.0f);
            moving = true;
        }
    }
    if (moving && !(danger && !HsFlying(danger) && Len2D(Center(danger) - pos) < flee && !ShelterStandGround(bot)))
    {
        moveYaw = WalkYaw(bot, pos, moveYaw, 40.0f); // walk around obstacles
        // a low ledge or a crate ahead: over it, crouching in the air to clear it
        if (LedgeAhead(bot, pos, moveYaw) && (now - st.jumpAt > 0.7f || now < st.jumpAt) && !DropAhead(bot, pos, moveYaw, 120.0f, SAFE_DROP))
        {
            st.jumpAt = now;
            cmd.buttons |= IN_JUMP;
        }
    }
    if (now - st.jumpAt > 0.1f && now - st.jumpAt < 0.5f)
        cmd.buttons |= IN_DUCK;

    // ---- stuck: jump and sidestep, then repath (only on the way somewhere: a bot strafing side to side while it shoots
    // hardly moves, and it jumped all the time as if it were stuck)
    if (moving && walkingPath)
    {
        if (Len2D(pos - st.lastPos) > 24.0f || fabsf(pos.z - st.lastPos.z) > 24.0f || st.climbing)
        {
            st.lastPos = pos;
            st.lastProgress = now;
        }
        else if (now - st.lastProgress > 1.0f && now >= st.unstickUntil)
        {
            st.unstickUntil = now + 0.5f;
            st.unstickSide = BodyRoom(bot, pos, moveYaw + 70.0f, 96.0f) >= BodyRoom(bot, pos, moveYaw - 70.0f, 96.0f) ? 1.0f : -1.0f;
            st.lastProgress = now;
            st.nextRepath = 0;
            st.jumpAt = now;
            cmd.buttons |= IN_JUMP;
        }
        if (now < st.unstickUntil)
            moveYaw += 70.0f * st.unstickSide;
    }
    else
    {
        st.lastPos = pos;
        st.lastProgress = now;
    }

    // ---- where to look
    float lookYaw, lookPitch = 0;
    if (st.target)
    {
        V3 d = AimPoint(st.target) - eye;
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d);
    }
    else if (ShelterLook(bot, st, eye, lookYaw, lookPitch))
        ; // Zombie Shelter: at the resource or building it hits
    else if (st.threat && Len(Center(st.threat) - eye) < 700.0f)
    {
        V3 d = Center(st.threat) - eye; // heard, not seen: watch where it will come from
        lookYaw = YawOf(d);
        lookPitch = PitchOf(d) * 0.3f;
    }
    else if (moving && Len2D(Vec((float*)(v + EV_VELOCITY))) > 60.0f)
    {
        lookYaw = moveYaw;
    }
    else
    {
        if (now >= st.nextIdleLook)
        {
            float base = st.order == ORDER_HOLD ? st.holdYaw
                         : leader                  ? F<float>(Vars(leader), EV_VANGLE + 4)
                                                   : st.yaw;
            static const float watch[] = { 0, 70, -70, 150, -150, 110, -110, 30 };
            st.idleYaw = OpenYaw(bot, eye, base + watch[st.slot % 8] + (rand() % 40 - 20));
            st.nextIdleLook = now + 2.0f + (rand() % 200) / 100.0f;
        }
        lookYaw = st.idleYaw;
    }
    // skill: aim error that drifts, reaction time before the first shot, turn speed
    MatchBot* rb = RoomBotOf(bot, st);
    Skill skill = CurrentSkill(rb ? rb->skill : -1);
    PsAim(bot, skill); // its personality, every mode: aim and reaction (personality.inl)
    if (now >= st.nextErr)
    {
        st.errYaw = ((rand() % 2001) / 1000.0f - 1.0f) * skill.error;
        st.errPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.error * 0.6f;
        st.nextErr = now + 0.25f + (rand() % 30) / 100.0f;
    }
    if (st.target != st.lastTarget)
    {
        st.lastTarget = st.target;
        st.targetSince = now - (now - st.lastOnTarget < 0.5f ? skill.reaction : 0.0f); // already shooting
        // snapping to a new target overshoots or falls short a little
        float r = (rand() % 2001) / 1000.0f - 1.0f;
        st.flickYaw = (r >= 0 ? 0.5f + r * 0.5f : -0.5f + r * 0.5f) * skill.flick;
        st.flickPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.flick * 0.4f;
    }
    // the flick error fades out as the bot settles on the target
    float fade = expf(-dt / (skill.settle > 0.05f ? skill.settle : 0.05f));
    st.flickYaw *= fade;
    st.flickPitch *= fade;
    if (st.target)
    {
        lookYaw += st.errYaw + st.flickYaw;
        lookPitch += st.errPitch + st.flickPitch;
    }
    float step = skill.turn * dt;
    if (st.target)
    {
        float dist = Len(AimPoint(st.target) - eye);
        step *= dist < 120.0f ? 4.0f : dist < 300.0f ? 2.5f : 1.6f;
    }
    st.yaw = Approach(st.yaw, lookYaw, step);
    st.pitch = Approach(st.pitch, lookPitch, step);
    // shots leave along view + punchangle (recoil): the bot compensates part of the recoil (like a player
    // pulling the mouse down) and its hand wanders a little after each shot
    V3 punch = Vec((float*)(v + EV_PUNCHANGLE));
    cmd.yaw = st.yaw - punch.y * skill.recoil + st.shotYaw;
    cmd.pitch = st.pitch - punch.x * skill.recoil + st.shotPitch;

    // ---- fire / reload: only when the crosshair is really on the target
    cmd.buttons &= ~IN_ATTACK;
    float cone = st.target ? HitCone(st.target, Len(AimPoint(st.target) - eye)) : 0;
    bool onTarget = false;
    if (st.target && now - st.targetSince >= skill.reaction && fabsf(AngleDiff(lookYaw, st.yaw)) < cone * 2.0f &&
        fabsf(AngleDiff(lookPitch, st.pitch)) < cone * 2.0f)
    {
        // where the bot means to shoot: fire only when that line meets a monster first (never a wall or a
        // teammate); the spread and the uncompensated recoil still make some shots miss, like a player's
        TraceResult tr;
        float aimDist = Len(AimPoint(st.target) - eye);
        V3 shot = eye + Forward(st.pitch, st.yaw) * (aimDist + 96.0f);
        // (from where it comes out of the teammates it's inside of: nine of them ringed by 39 zombies in one spot, where they can't step
        // apart, took each other for the one in the way and never fired again; zs_rendezvous1, 2027-01-01)
        Trace(SightOut(eye, shot, bot, st.target), shot, bot, 0, tr);
        onTarget = (tr.pHit && (tr.pHit == st.target ||
                                (IsLivingMonster(tr.pHit) && !IsIgnored(ClassName(tr.pHit))))) ||
                   HsClearShotAt(st.target, tr, aimDist + 96.0f, aimDist);
        st.shots++;
        st.hits += onTarget;
        if (ShelterActive())
            PsAimed(bot, onTarget); // (the match summary's aim, personality.inl)
    }
    // long range: bursts with short pauses to let the recoil settle
    float targetDist = st.target ? Len(AimPoint(st.target) - eye) : 0;
    if (onTarget && targetDist > 600.0f && !HsIsMissile(st.target))
    {
        if (now >= st.burstPause && now >= st.burstEnd)
        {
            st.burstEnd = now + skill.burst * (0.7f + (rand() % 60) / 100.0f);
            st.burstPause = st.burstEnd + 0.2f + (rand() % 25) / 100.0f;
        }
        if (now >= st.burstEnd && now < st.burstPause)
            onTarget = false;
    }
    bool firing = false;
    bool hold = HoldsTrigger(bot, st, now);
    bool meleeTooFar = ShelterHoldFire(bot, st) || (reach > 0 && st.target && EqDistance(bot, st.target) > reach); // Zombie Shelter: the axe doesn't reach from afar
    if (meleeTooFar)
        onTarget = false;
    if (onTarget)
        st.lastOnTarget = now;
    // spraying: an automatic weapon keeps firing a moment after the line leaves the target (it moves, the
    // next one is next to it), unless a wall or a teammate is right in front
    bool keepFiring = false;
    if (!onTarget && !meleeTooFar && hold && st.wasFiring && st.target && now - st.lastOnTarget < 0.35f)
    {
        TraceResult tr;
        float td = Len(AimPoint(st.target) - eye);
        const V3 shot = eye + Forward(st.pitch, st.yaw) * td;
        Trace(SightOut(eye, shot, bot, st.target), shot, bot, 0, tr);
        keepFiring = tr.flFraction > 0.6f && !(tr.pHit && IsHuman(tr.pHit)) &&
                     !(tr.pHit && (F<int>(Vars(tr.pHit), EV_FLAGS) & FL_FAKECLIENT));
    }
    if (onTarget || keepFiring)
    {
        if (hold || ++st.fireTick % 3 != 0) // tapped weapons: two commands out of three
        {
            cmd.buttons |= IN_ATTACK;
            firing = true;
        }
        if (hold && firing)
        {
            // held for a while and the weapon never kicked: semi-automatic, tap it from now on
            float kick = fabsf(punch.x) + fabsf(punch.y);
            if (!st.wasFiring)
            {
                st.holdingSince = now;
                st.punchAtHold = 0;
            }
            st.punchAtHold = st.punchAtHold > kick ? st.punchAtHold : kick;
            const char* m = String(F<int>(v, EV_WEAPONMODEL));
            std::string model = m ? m : "";
            for (auto& ch : model)
                ch = (char)tolower(ch);
            auto it = cfg.weaponCategory.find(model);
            bool machineGun = it != cfg.weaponCategory.end() && (it->second == 5 || EqReach(bot) > 0); // spins up first (or never kicks: a saw, a flame)
            if (!machineGun && now - st.holdingSince > 0.8f && st.punchAtHold < 0.05f && !model.empty())
            {
                st.tapModel = model;
                Log("bot %d: %s doesn't fire while held: tapping it", st.slot, model.c_str());
            }
        }
        st.fireTime += dt;
        st.lastFire = now;
        st.firedSinceReload = true;
        if (cfg.logAim && now >= st.nextAimLog && st.shots >= 20)
        {
            Log("aim bot %d: on target %d of %d aimed frames; target %.0f units, cone %.1f, punch (%.1f %.1f)", st.slot, st.hits, st.shots,
                Len(AimPoint(st.target) - eye), cone, punch.x, punch.y);
            st.shots = st.hits = 0;
            st.nextAimLog = now + 10.0f;
        }
    }
    // a new small error after each shot
    if (firing && !st.wasFiring || (firing && (st.fireTick % 4) == 0))
    {
        st.shotYaw = ((rand() % 2001) / 1000.0f - 1.0f) * skill.spread;
        st.shotPitch = ((rand() % 2001) / 1000.0f - 1.0f) * skill.spread * 0.7f;
    }
    else if (!firing)
    {
        st.shotYaw *= 0.8f;
        st.shotPitch *= 0.8f;
    }
    st.wasFiring = firing;
    if (onTarget)
        ;
    else if (st.firedSinceReload && now - st.lastFire > 1.5f && now >= st.nextReload)
    {
        cmd.buttons |= IN_RELOAD;
        st.firedSinceReload = false;
        st.nextReload = now + 3.0f;
    }
    CfHands(bot, st, reach, cmd.buttons, now); // Zombie Scenario, Disaster Zone: an empty gun, the pistol
    if (int swing = ShelterSwing(bot, st, st.yaw, st.pitch))
        cmd.buttons = (unsigned short)((cmd.buttons & ~(IN_ATTACK | IN_RELOAD)) | swing); // Zombie Shelter: the axe (heavy on barricades)

    // ---- movement relative to where we look
    if (moving)
    {
        float rel = (moveYaw - st.yaw) / RAD;
        cmd.forward = cosf(rel) * 250.0f;
        cmd.side = -sinf(rel) * 250.0f; // sidemove: positive is right
    }
    else
    {
        cmd.forward = cmd.side = 0;
    }
}

// ---------------------------------------------------------------- buying
static DWORD g_mpDelta;

// runs a console command as the bot, like CBot::ClientCommand does
static void FakeCommand(void* bot, const char* cmd, const char* a1 = nullptr)
{
    const char** args = (const char**)(MP_FAKECMD_ARGS + g_mpDelta);
    unsigned char* flag = (unsigned char*)(MP_FAKECMD_FLAG + g_mpDelta);
    args[0] = cmd;
    args[1] = a1;
    args[2] = nullptr;
    args[3] = nullptr;
    *flag = 1;
    g_ClientCommandTrampoline(bot);
    *flag = 0;
}

static bool EcoAllowBuy(void* bot, int item); // classic_economy.inl
static void BuyAs(void* bot, int item)
{
    if (!EcoAllowBuy(bot, item))
        return;
    SeenWeapon(item);
    char cmd[32];
    snprintf(cmd, sizeof(cmd), "item_%d", item);
    FakeCommand(bot, cmd);
}

// The buy command (item_<id>, handler around 0x113f2310) first asks the game rules: g_pGameRules (0x121cac30)
// vfunc 0x2b8 (player, command), thiscall, returns bool. 1 allowed, 0 refused, -1 unknown.
static const DWORD MP_GAMERULES = 0x121cac30;
static void* PrivateOf(void* edict);
static int BuyGate(void* bot, int item, DWORD* fnOut)
{
    __try
    {
        void* rules = *(void**)(MP_GAMERULES + g_mpDelta);
        void* player = PrivateOf(bot);
        if (!rules || !player)
            return -1;
        typedef bool(__fastcall * CanBuyFn)(void* self, void* edx, void* player, const char* cmd);
        CanBuyFn fn = (CanBuyFn)(*(void***)rules)[0x2b8 / 4];
        *fnOut = (DWORD)fn - g_mpDelta;
        char cmd[32];
        snprintf(cmd, sizeof(cmd), "item_%d", item);
        return fn(rules, nullptr, player, cmd) ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static int GameMode();
// the modes that play by another one's rules, with its bots (modes/season.inl)
static bool ZWarMode(int m) { return m == 32 || m == 35 || m == 36 || m == 43; } // Zombie War: tournament, its overtime, ranked
static bool BombRoundsMode(int m) { return m == 0 || m == 3 || m == 6 || m == 7 || m == 42; } // Original: with bots, official, ranked
static bool PvpIsSaveRound(void* bot);

// Zombie Giant doesn't sell the room's weapons to the fake players (the buy changes nothing; they keep the mode's
// AWP): the primary is given like the mode gives its soldiers theirs, GiveNamedItem (0x114bac10, thiscall
// player, "weapon_<resource>", 1), after dropping the one in hand
static const DWORD MP_GIVENAMEDITEM = 0x114bac10;
typedef void(__fastcall* GiveNamedItemFn)(void* player, void* edx, const char* name, int flag);

// What the game calls an item's weapon. Not always as the item: the FN SCAR (SCAR) is weapon_scarL, the M249 Red is weapon_m249xmas.
// 0x10ab96d0 (cdecl number) gives the weapon's record, its entity's name at +0x18; "" when there's none.
static bool Readable(const void* p, size_t n);
static std::string EntityOfItem(int item)
{
    auto n = cfg.weaponNumber.find(item);
    if (n == cfg.weaponNumber.end())
        return "";
    const DWORD* record = ((const DWORD*(__cdecl*)(int))(0x10ab96d0 + g_mpDelta))(n->second);
    const char* name = record && Readable(record, 0x1c) && Readable((void*)record[6], 8) ? (const char*)record[6] : nullptr;
    return name && !strncmp(name, "weapon_", 7) ? name : "";
}

static bool GiveRoomPrimary(void* bot, int item)
{
    auto it = cfg.weaponModel.find(item);
    void* pl = PrivateOf(bot);
    if (it == cfg.weaponModel.end() || !pl || it->second.size() <= 13)
        return false;
    std::string cls = EntityOfItem(item);
    if (cls.empty())
        cls = "weapon_" + it->second.substr(9, it->second.size() - 13); // models/p_<res>.mdl
    FakeCommand(bot, "slot1");
    const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    std::string held = m ? m : "";
    for (auto& ch : held)
        ch = (char)tolower(ch);
    auto cat = cfg.weaponCategory.find(held);
    if (cat != cfg.weaponCategory.end() && MainGun(cat->second) && held != it->second)
        FakeCommand(bot, "cl_drop");
    ((GiveNamedItemFn)(MP_GIVENAMEDITEM + g_mpDelta))(pl, nullptr, cls.c_str(), 1);
    FakeCommand(bot, cls.c_str()); // "weapon_<res>" selects it, even when the old one couldn't be dropped
    const char* now = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    static int reports = 0;
    if (reports++ < 40)
        Log("'%s': %s given directly (was holding %s, now %s)", String(F<int>(Vars(bot), EV_NETNAME)), cls.c_str(),
            held.c_str(), now ? now : "");
    return true;
}

// CSNZ's drop command is "cl_drop" (it throws the weapon in hand), thrown behind the bot: the drop goes where the
// player faces, and thrown ahead the bot and the ones it fights walked onto it, picked it up and threw it again
// The Zombie Hero Classic copies of weapons (item names ending in "zhc", e.g. janus3zhc) are drawn with the
// original's model: a bot holding models/p_janus3.mdl holds the room's janus3zhc. Taken as a wrong weapon, it was
// bought again up to 6 times each life (one weapon thrown on the ground each time) in 24-bot rooms (logs 2026-11-25).
static bool SameWeaponModel(const std::string& held, const std::string& want)
{
    auto base = [](const std::string& m) {
        std::string s = m;
        size_t dot = s.rfind(".mdl");
        if (dot != std::string::npos && dot >= 3 && !_strnicmp(s.c_str() + dot - 3, "zhc", 3))
            s.erase(dot - 3, 3);
        return s;
    };
    return !_stricmp(base(held).c_str(), base(want).c_str());
}

// The room's weapon only fits a free slot: the modes that hand out a weapon at spawn (an AWP in some rooms, e.g.
// Zombie 4: Darkness) kept it, and the bought one fell to the ground (the buy handler doesn't make room). Before
// buying, the bot throws away what its slot holds with the game's own DropPrimary / DropSecondary (0x113f1750 /
// 0x113f1790, cdecl player: DropPlayerItem 0x114b4e60 by the class name of that slot's item), whatever is in its
// hand: "slot1" + cl_drop missed whenever the switch hadn't happened yet. Its weaponbox can't be picked up (touch
// +0x50 cleared), or the bot and the ones around it grabbed it again, and goes away in a moment through its own think
// (+0x4c, CWeaponBox::Kill, which DropPlayerItem schedules for much later): Kill removes the weapon inside too. Freeing
// the box with FL_KILLME instead left that weapon behind and some (CLockOnGun) were destroyed twice: a crash.
static const DWORD MP_DROP_PRIMARY = 0x113f1750, MP_DROP_SECONDARY = 0x113f1790;
static bool Readable(const void* p, size_t n);

// CSNZ's player and item pointers are 8-byte handles {control block, pointer}, valid when the control block's +4 is
// set: the inventory has 6 slots 16 bytes apart from player +0xfb8 (1 primary, 2 pistol, 3 knife, 4 grenades), each
// item's next one at +0xd8, the item in hand at +0x1018; the player's reserve ammo per type at +0x1034.
static const int PLAYER_ITEMS = 0xfb8, PLAYER_ACTIVE_ITEM = 0x1018, ITEM_NEXT = 0xd8, PLAYER_AMMO = 0x1034;

static unsigned char* ItemHandle(unsigned char* h)
{
    unsigned char* c = *(unsigned char**)h;
    if (!c || !Readable(c + 4, 4) || !*(int*)(c + 4))
        return nullptr;
    unsigned char* p = *(unsigned char**)(h + 4);
    return p && Readable(p, 0x170) ? p : nullptr;
}

// the CSO match object ([0x121d3ec4]: +0x27c started, +0x27d over, +0x214 ...)
static const DWORD MP_CSO_RULES = 0x121d3ec4;
static bool CsoMatchOver()
{
    if (!g_mpDelta)
        return false;
    unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
    return cso && Readable(cso, 0x280) && cso[0x27d] != 0;
}

// CBasePlayer::PlayerDeathThink (0x114c3cb0, thiscall player): what the game runs each frame for a dead player
// (respawn when the rules allow it); the modes whose bots got stuck dead call it themselves
static const DWORD MP_PLAYER_DEATH_THINK = 0x114c3cb0;
static bool CallPlayerDeathThink(void* player)
{
    __try
    {
        typedef void(__thiscall * ThinkFn)(void*);
        ((ThinkFn)(MP_PLAYER_DEATH_THINK + g_mpDelta))(player);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// class name of the first item in an inventory slot (player +0xfb8 + 16 * slot: 8-byte handles), "" when empty
static bool Readable(const void* p, size_t n);
static const char* SlotClassRaw(void* bot, int slot)
{
    __try
    {
        unsigned char* pl = (unsigned char*)PrivateOf(bot);
        unsigned char* it = pl ? ItemHandle(pl + 0xfb8 + 16 * slot) : nullptr;
        unsigned char* pev = it ? *(unsigned char**)(it + 8) : nullptr;
        return pev && Readable(pev, 4) ? String(*(int*)pev) : nullptr;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}
static std::string SlotClass(void* bot, int slot)
{
    const char* c = SlotClassRaw(bot, slot);
    return c ? c : "";
}

static bool CallDropSlot(void* player, int slot)
{
    __try
    {
        typedef void(__cdecl * DropFn)(void* player);
        ((DropFn)((slot == 1 ? MP_DROP_PRIMARY : MP_DROP_SECONDARY) + g_mpDelta))(player);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// a drop that faulted inside mp.dll (0xC0000005) leaves the game's own state half-updated: from then on, for the rest
// of the match, the game's drop isn't called again and bots only get the room's weapons into empty slots (Zombie Hero
// Classic, 2026-11-26: 44 failed drops in one second from 25 bots re-buying, then the game crashed)
static int g_dropFailLevel = -1;

// true when the slot is free; false when it holds something that wasn't dropped: the drop faulted, or drops are off
// after a fault this match
static bool FreeSlot(void* bot, int slot)
{
    std::string had = SlotClass(bot, slot);
    void* pl = PrivateOf(bot);
    if (had.empty() || !pl)
        return true;
    if (g_dropFailLevel == g_nav.level)
    {
        static int reports = 0;
        if (reports++ < 30)
            Log("bot '%s' keeps its %s: drops are off after a fault", String(F<int>(Vars(bot), EV_NETNAME)), had.c_str());
        return false;
    }
    std::vector<void*> before;
    V3 me = Origin(bot);
    ForEntitiesNear(me, 300.0f, [&](void* e) {
        const char* c = ClassName(e);
        if (c && !strcmp(c, "weaponbox"))
            before.push_back(e);
    });
    float* va = (float*)(Vars(bot) + EV_VANGLE);
    float* an = (float*)(Vars(bot) + EV_ANGLES);
    float saved[6] = { va[0], va[1], va[2], an[0], an[1], an[2] };
    va[0] = an[0] = 0;
    va[1] = an[1] = AngleDiff(va[1] + 180.0f, 0.0f);
    bool ok = CallDropSlot(pl, slot);
    memcpy(va, saved, sizeof(float) * 3);
    memcpy(an, saved + 3, sizeof(float) * 3);
    ForEntitiesNear(me, 300.0f, [&](void* e) {
        const char* c = ClassName(e);
        unsigned char* p = (unsigned char*)PrivateOf(e);
        if (c && p && !strcmp(c, "weaponbox") && std::find(before.begin(), before.end(), e) == before.end())
        {
            *(void**)(p + 0x50) = nullptr; // CWeaponBox touch
            if (*(void**)(p + 0x4c))       // its think (Kill) runs in a moment
                F<float>(Vars(e), 0x114) = Now() + 0.5f;
            static int reports = 0;
            if (reports++ < 3)
                Log("thrown weaponbox: think 0x%08lx, removed in 0.5 s", *(DWORD*)(p + 0x4c) ? *(DWORD*)(p + 0x4c) - g_mpDelta : 0);
        }
    });
    std::string left = SlotClass(bot, slot);
    static int reports = 0;
    if (!left.empty() || reports++ < 30)
        Log("bot '%s' throws away its %s%s", String(F<int>(Vars(bot), EV_NETNAME)), had.c_str(),
            !ok ? " - the drop FAILED" : left.empty() ? "" : (" - still carries " + left).c_str());
    if (!ok && g_dropFailLevel != g_nav.level)
    {
        g_dropFailLevel = g_nav.level;
        Log("a weapon drop faulted in the game: room loadouts are no longer bought over the bots' weapons this match");
    }
    return ok;
}

// What SameWeaponModel (above) doesn't cover: weapons with no model of their own beyond the "zhc" copies.
// scar556limited is drawn with p_scar.mdl and buffm4a1zhc with p_buffm4.mdl, so neither the models nor the models
// without "zhc" match, and those bots dropped and bought the room's weapon again every check, though they had it.
// These count as the room's primary too: that weapon in slot 1 (weapon_<res>), or a held model whose name starts the
// room's one (3 characters at least). When slot 1 holds the base weapon itself, though, it isn't the room's variant: a
// plain M4A1 (weapon_m4a1, p_m4a1.mdl) isn't the room's M4A1 Dragon (p_m4a1dragon.mdl). Case doesn't matter.
static bool RoomPrimaryMatches(std::string held, std::string want, std::string slot1Class)
{
    for (std::string* s : { &held, &want, &slot1Class })
        for (auto& ch : *s)
            ch = (char)tolower((unsigned char)ch);
    static const size_t pre = 9, post = 4; // "models/p_" ... ".mdl"
    if (want.size() <= pre + post || held.size() <= pre + post || want.compare(0, pre, "models/p_") ||
        held.compare(0, pre, "models/p_"))
        return false;
    std::string wantRes = want.substr(pre, want.size() - pre - post);
    std::string heldRes = held.substr(pre, held.size() - pre - post);
    if (slot1Class == "weapon_" + wantRes)
        return true;
    if (slot1Class == "weapon_" + heldRes)
        return false;
    return heldRes.size() >= 3 && wantRes.size() > heldRes.size() && !wantRes.compare(0, heldRes.size(), heldRes);
}

// the room's primary is what the bot holds: the same model or its "zhc" copy (SameWeaponModel), or one of the cases
// RoomPrimaryMatches adds
static bool HoldsRoomPrimary(void* bot, const std::string& held, const std::string& want)
{
    return SameWeaponModel(held, want) || RoomPrimaryMatches(held, want, SlotClass(bot, 1));
}

// a moment after spawning (after the bot's own CS purchases), buy a random weapon from the whole game
// Zombie Disaster Zone pays money once per round, and a player who dies keeps the weapon in hand but bots come back
// with nothing (not even the knife): they buy again on each new life, so they get at least ZSRiftBotMoney then
// (player +0xca8, the money 0x114b76d0 reads)
static void ZsrBotMoney(void* bot)
{
    unsigned char* pl = (unsigned char*)PrivateOf(bot);
    if (pl && GameMode() == 59 && cfg.zsrBotMoney > 0 && *(int*)(pl + 0xca8) < cfg.zsrBotMoney)
        *(int*)(pl + 0xca8) = cfg.zsrBotMoney;
}

static const int MODE_ZHE = 51; // Manhunt: see DriveZheBot
static const int MODE_ZCON = 56; // Zombie Conquest: see modes/zombie_conquest.inl
static const int MODE_ZWAR = 32; // Zombie War: see modes/zombie_war.inl
static void SeasonRoomTeams(DWORD delta); // modes/season.inl
static bool ZWarNoMenu(); // modes/zombie_war.inl
static const int MODE_GDM = 22; // Gun Deathmatch: see modes/gun_deathmatch.inl
static const int MODE_SS = 57; // Super Soldier: see modes/super_soldier.inl
static const int MODE_PTN = 50; // Partner: see modes/partner.inl
static const int MODE_BEAST = 27; // Beast: see modes/beast.inl
static bool BeastIsBeast(void* bot);
static const int MODE_ITEM = 19; // Item Battle: see modes/item_battle.inl
static bool ItemHasSpecial(void* bot);
static const int MODE_BAZOOKA = 21; // Bazooka Battle: see modes/bazooka.inl
static const int MODE_ALLSTAR = 40; // All Star: see modes/all_star.inl
static void InstallAllStarTables(DWORD delta);
static const int MODE_BR = 25; // Battle Rush: see modes/battle_rush.inl
static void BrInstall(DWORD delta);
static void InstallSpawnRoom(DWORD delta); // spawn_room.inl
static bool BrAddFiller(int team);
static bool BrOwnWeapons(void* bot);
static void MaBotThink(void* bot); // Metal Arena: see modes/metal_arena.inl
static void MaFriendlyFire(void* bot, unsigned short& buttons); // Metal Arena: see modes/metal_arena.inl
static bool MaAim(void* bot, float& yaw, float& pitch);
static void AotPatchAppearances(DWORD delta); // modes/attack_on_titan.inl
static void InstallCustomEnemies(DWORD delta); // custom_enemies.inl
static void InstallBigBattle(); // modes/big_battle.inl
static void InstallNewCharactersServer(); // new_characters.inl
static void InstallModCharactersServer(); // mod_characters.inl
static void InstallFemaleZombieServer();  // female_zombie.inl
static void AotHookAnimations();               // modes/attack_on_titan.inl (the titans' animation names)
static bool HeroMode(int m); // Zombie Hero and its versions: see modes/zombie_hero.inl
static bool HeroIsHero(void* bot);
static void InstallBeastBotClass(DWORD delta);

static bool InBuyZoneAt(V3 o);

static void EnsureRngSeeded()
{
    static thread_local bool seeded = false;
    if (!seeded)
    {
        seeded = true;
        srand(GetTickCount() ^ GetCurrentThreadId());
    }
}

static float BuyRand(float lo, float hi)
{
    EnsureRngSeeded();
    if (hi <= lo)
        return lo;
    return lo + ((float)rand() / (float)RAND_MAX) * (hi - lo);
}

static float RandomBuyDelay(void* bot, bool coop)
{
    float lo = coop ? cfg.buyDelayCoopMin : cfg.buyDelayMin;
    float hi = coop ? cfg.buyDelayCoopMax : cfg.buyDelayMax;
    if (!coop && hi > lo && HeldStill(bot) && g_CVarGetFloat)
    {
        float ft = g_CVarGetFloat("mp_freezetime");
        if (ft > 1.0f)
        {
            float cap = ft - 0.5f;
            if (cap > 5.0f)
                cap = 5.0f;
            if (cap > hi)
                hi = cap;
        }
    }
    return BuyRand(lo, hi);
}

static const float BOT_BUY_GAP = 0.12f; // seconds between two bots buying
static bool LeavingBuyZone(void* bot)
{
    if (HeldStill(bot))
        return false;
    V3 vel = Vec((float*)(Vars(bot) + EV_VELOCITY));
    if (Len2D(vel) <= 10.0f)
        return false;
    V3 o = Origin(bot);
    V3 step = { vel.x * 0.3f, vel.y * 0.3f, 0.0f };
    return InBuyZoneAt(o) && !InBuyZoneAt(o + step);
}

#include "zombie_economy.inl" // the room option: weapons cost money in the zombie modes
#include "classic_economy.inl" // Original/Official modes: bots buy what their money pays
static bool InBuyZone(void* bot);
#include "modes/scenario_buys.inl" // the scenario modes: what the bots' money pays
static void BombToPlayersThink(void* bot, bool newLife); // bomb_to_players.inl
static void UpdateBuying(void* bot, BotState& st)
{
    if (BrOwnWeapons(bot))
        return; // Battle Rush's super bots keep the rules' weapon
    float now = Now();
    bool alive = Alive(bot);
    // A bot that respawns in these modes may never run a frame while dead: a gap in its frames, or its health
    // back up (a respawn restores it), is a new life too
    float hp = F<float>(Vars(bot), EV_HEALTH);
    // a new round (the game respawns everyone with its default weapons, no dead frame, full health): the bot
    // jumps to a spawn point, farther than it can move in a frame
    V3 at = Origin(bot);
    bool teleported = st.buyingSeen > 0 && now - st.buyingSeen < 0.5f && Len(at - st.buyingOrigin) > 300.0f;
    // (the scenario modes heal a lot: a supply box, a medic's skill... A heal counted as a new life there only when it
    // fills the health up from below a third, else every heal had the bot buy again, swapping the gun in its hand
    // 4 times; seen 2026-11-28 in Zombie Scenario. Bots brought to a player (scenario_orders.inl) aren't teleports.)
    float maxHp = F<float>(Vars(bot), 0x1dc);
    bool healed = hp > st.buyingHealth + 30.0f &&
                  (!CoopMode() || (maxHp > 0 && hp >= maxHp - 1.0f && st.buyingHealth < maxHp * 0.34f));
    bool respawned = alive && st.wasAlive && st.buyingSeen > 0 &&
                     (now - st.buyingSeen > 1.0f || now < st.buyingSeen || healed || teleported);
    st.buyingSeen = now;
    st.buyingHealth = hp;
    st.buyingOrigin = at;
    st.newLife = alive && (!st.wasAlive || respawned);
    if (alive && ScNewRound(bot))
        st.newLife = true; // modes/scenario_buys.inl
    if (st.newLife)
    {
        // stagger buys across a random window per bot (bots about to leave a buy zone buy immediately)
        st.buyAt = now + RandomBuyDelay(bot, CoopMode());
        st.buyEdgeCheck = now + 0.1f;
        st.buyTries = 0;
    }
    st.wasAlive = alive;
    EcoSettle(bot);
    ScNoSafeTime(bot);
    BombToPlayersThink(bot, st.newLife);
    if (!alive || !g_ClientCommandTrampoline)
        return;
    // a zombie (player +0x2166, every zombie mode) carries no guns: nothing to buy
    unsigned char* me = (unsigned char*)PrivateOf(bot);
    if (me && me[0x2166])
    {
        st.buyAt = 0;
        st.checkBuyAt = 0;
        return;
    }
    if (HeroIsHero(bot))
    {
        // Zombie Hero: the hero keeps the mode's weapons (its health going up when picked looked like a new life, and
        // the room's loadout dropped the hero's minigun)
        st.buyAt = 0;
        st.checkBuyAt = 0;
        st.nextLoadoutCheck = 0;
        return;
    }
    if (GameMode() == 49)
        return; // Prop Hunt: the seekers' M3 is the mode's, the hiders carry nothing
    if (GameMode() == MODE_ZHE)
        return; // Manhunt: everyone starts with bare hands, weapons come from the map's boxes (customwb)
    if (GameMode() == MODE_ZCON)
        return; // Zombie Conquest: only the mode's weapon sets can be bought (ZConBotThink)
    if (ZWarMode(GameMode()) && !ZWarNoMenu())
        return; // Zombie War: humans play the weapon picked before the round (ZWarBuyPick)
    if (GameMode() == MODE_GDM || GameMode() == MODE_SS)
        return; // Gun Deathmatch: the rules give each level's weapon. Super Soldier: its bots buy by Expert
    if (PtnIsPartner(bot))
        return; // Partner: a partner's weapons go by its player's money (ZBBot_BT_BuyWeapon_Partner)
    if (BeastIsBeast(bot))
        return; // Beast: only claws
    if (ItemHasSpecial(bot))
        return; // Item Battle: a Power AT4CS or Ripper from a box stays
    if (GameMode() == MODE_ALLSTAR)
        return; // All Star: each character has its own weapons
    if (GameMode() == MODE_BAZOOKA)
        return; // Bazooka Battle: the mode gives the bazooka
    if (g_omWeapons)
        return; // a mode of the "Other" section that hands out the weapons itself
    if (GameMode() == 18)
    {
        MaBotThink(bot); // Metal Arena: the class's weapons, its skills
        return;
    }
    MatchBot* rb = RoomBotOf(bot, st);
    bool scenario = CoopMode();
    // room AI players buy their own loadout in every mode: chosen weapons, else random ones from their filter, else
    // (BuyAnyWeapon) any weapon of the game, not only Counter-Strike's
    bool chosen = rb && (rb->primary != 0 || rb->secondary != 0 || rb->melee != 0 || rb->equipment > 0 || !rb->allowPrimary.empty() ||
                         !rb->allowSecondary.empty() || !rb->allowMelee.empty() ||
                         (cfg.buyAnyWeapon && !cfg.primaries.empty()));
    // A gun the room chose is bought only when botassist_weapons.txt lists it: the guns kept away from bots there
    // (gen_weapons.py CRASHING: Dual Uzi W crashes the game when fired in a zombie mode) count as not chosen, also in
    // rooms saved before. Every gun of the room's AI player editor is in the list; melee isn't checked (the editor
    // offers some the list leaves out: bare hands, crowbar...). Without the list, nothing is refused.
    // (and the room's arms restriction allows it: RoomAllowsWeapon)
    auto gunListed = [&](int id) {
        return id <= 0 || ((cfg.weaponModel.empty() || cfg.weaponModel.count(id) != 0) && RoomAllowsWeapon(id));
    };
    auto meleeAllowed = [](int id) { return RoomGradeOk(id) && (id <= 0 || ArmsListHas(id, (int)g_roomWeaponLimit) != 0); };
    // a slot: the room's weapon, -1 for "None", else a random one from the bot's filter, else 0
    auto pick = [&](int fixed, const std::vector<int>& allow, bool gun) {
        fixed = ZhcOf(fixed);
        if (fixed != 0 && (gun ? gunListed(fixed) : meleeAllowed(fixed)))
            return fixed;
        if (fixed != 0)
        {
            static int reports = 0;
            if (reports++ < 20)
                Log("room weapon item_%d isn't in botassist_weapons.txt (kept away from bots): another one instead", fixed);
        }
        std::vector<int> ok;
        for (int x : ZhcOnce(allow))
            if (gun ? gunListed(x) : meleeAllowed(x))
                ok.push_back(x);
        return ok.empty() ? 0 : SeenPick(ok);
    };
    // the same, falling back on any weapon of the slot (BuyAnyWeapon)
    auto pickAny = [&](int fixed, const std::vector<int>& allow, const std::vector<int>& any, bool gun) {
        int id = pick(fixed, allow, gun);
        return id != 0 || !cfg.buyAnyWeapon || any.empty() ? id : AllowedFrom(any);
    };
    // a Knife match: everybody with the plain knife, unless the room gives this bot (or everyone) a melee weapon of its own.
    // A random one of all the game's had another reach, speed and damage for each bot (a player's report, 2026-12-19)
    static const std::vector<int> noMelee;
    const std::vector<int>& anyMelee = KnifeRoom() && g_filterMelee.empty() ? noMelee : cfg.melees;
    // "None": the bot throws away its weapon of that slot (the game gives a pistol, some modes a primary, and bots pick
    // up what others drop), whatever is in its hand, and nobody picks that one up: with the drop command it lay at its feet
    // and it took it again, over and over (seen 2026-12-30)
    bool noPrimary = rb && (rb->primary < 0 || (rb->primary == 0 && st.nonePrimary));
    bool noSecondary = rb && (rb->secondary < 0 || (rb->secondary == 0 && st.noneSecondary));
    if (rb && (noPrimary || noSecondary) && now >= st.nextStrip && st.strips < 200 && g_dropFailLevel != g_nav.level)
    {
        st.nextStrip = now + 0.6f;
        for (int slot = 1; slot <= 2; slot++)
            if ((slot == 1 ? noPrimary : noSecondary) && !SlotClass(bot, slot).empty())
            {
                FreeSlot(bot, slot);
                st.strips++;
            }
    }
    if (!scenario && !chosen)
    {
        st.buyAt = 0; // other modes: the game's own buying, unless the room chose weapons for this bot
        return;
    }
    if (st.newLife)
    {
        AfNewLife(bot, rb); // one of the host's own: another gun, perhaps (ai_friends.inl)
        st.loadoutBuys = 0;
        st.strips = 0;
    }
    st.wasAliveLoadout = alive;
    // other modes: the bot must hold the room's primary (or carry it: checked when a primary is in its hands)
    if (!scenario && rb && st.loadoutPrimary > 0 && !st.buyAt && st.nextLoadoutCheck && now >= st.nextLoadoutCheck)
    {
        st.nextLoadoutCheck = now + BuyRand(2.2f, 3.2f);
        const char* m = String(F<int>(Vars(bot), EV_WEAPONMODEL));
        std::string held = m ? m : "";
        for (auto& ch : held)
            ch = (char)tolower(ch);
        auto want = cfg.weaponModel.find(st.loadoutPrimary);
        auto cat = cfg.weaponCategory.find(held);
        bool primaryInHand = cat != cfg.weaponCategory.end() && MainGun(cat->second);
        bool ok = want == cfg.weaponModel.end() || HoldsRoomPrimary(bot, held, want->second);
        if (!ok && primaryInHand && st.loadoutBuys < 6 && g_dropFailLevel != g_nav.level)
        {
            Log("bot %d '%s' holds %s instead of the room's %s: buying it again", st.slot, rb->name.c_str(), held.c_str(),
                want->second.c_str());
            st.buyAt = now;
        }
    }
    if (scenario && (!cfg.buyAnyWeapon || cfg.primaries.empty()) && !chosen)
        return;
    if (st.buyTries == 0 && st.loadoutBuys == 0 && st.buyAt > now && now >= st.buyEdgeCheck)
    {
        st.buyEdgeCheck = now + 0.05f;
        if (LeavingBuyZone(bot))
            st.buyAt = now;
    }
    if (scenario && !st.buyAt && ScCanPayNow(bot, rb))
    {
        st.buyTries = 0;
        st.buyAt = now;
    }
    if (scenario && !st.buyAt && !st.checkBuyAt && ScUnarmed(bot, st, rb))
    {
        st.buyTries = 1; // (as one try more of this life)
        st.buyAt = now;
    }
    // One bot at a time (#220, #244: the game freezes at the start of each round). With random weapons, 26 bots bought some 78
    // different ones within 2 s, and the game loads each new one's model and sounds right there; a quarter of the stalls in
    // a log came with such a second, 0.84 s long on average. One leaving the buy zone doesn't wait.
    static float lastBuyAt = -1;
    if (st.buyAt && now >= st.buyAt && now >= lastBuyAt && now - lastBuyAt < BOT_BUY_GAP && !LeavingBuyZone(bot))
        return;
    if (st.buyAt && now >= st.buyAt)
    {
        lastBuyAt = now;
        st.buyAt = 0;
        if (GameMode() == 10 && HdJoker(bot))
            return; // Hidden: the Joker has his staff and nothing else (modes/hidden.inl)
        if (GameMode() == 31 || GameMode() == 34)
            return; // Fight Yard, Sudden Death: a knife, and the guns on the floor (modes/ground_guns.inl)
        if (!scenario)
        {
            // the room's choices only; checked again in a moment
            st.buyTries = 99;
            st.nextLoadoutCheck = now + BuyRand(0.9f, 1.5f);
            // a new life: new random weapons from the filter; buying again (the game's AI changed it): the same
            if (st.loadoutBuys == 0)
            {
                st.loadoutPrimary = pickAny(rb->primary, rb->allowPrimary, AnyPrimary(), true);
                st.loadoutSecondary = pickAny(rb->secondary, rb->allowSecondary, cfg.pistols, true);
                st.loadoutMelee = pickAny(rb->melee, rb->allowMelee, anyMelee, false);
                st.nonePrimary = st.loadoutPrimary < 0;
                st.noneSecondary = st.loadoutSecondary < 0;
            }
            st.loadoutBuys++;
            if (st.loadoutBuys == 1)
                EcoPlanLoadout(bot, st.loadoutPrimary, st.loadoutSecondary, st.loadoutMelee, rb->allowPrimary);
            {
                int item = st.loadoutPrimary > 0 ? st.loadoutPrimary : st.loadoutSecondary > 0 ? st.loadoutSecondary
                                                                                                 : st.loadoutMelee;
                DWORD fn = 0;
                int gate = item > 0 ? BuyGate(bot, item, &fn) : -1;
                static int reports = 0;
                if (reports++ < 30)
                    Log("bot %d: the game rules (0x%08lx) %s item_%d", st.slot, fn,
                        gate == 1 ? "allow" : gate == 0 ? "REFUSE" : "can't tell about", item);
            }
            const char* before = String(F<int>(Vars(bot), EV_WEAPONMODEL));
            st.modelBeforeBuy = before ? before : "";
            st.boughtPrimary = st.loadoutPrimary;
            st.checkBuyAt = st.loadoutPrimary > 0 ? now + 0.6f : 0; // only a primary can be checked (in hand)
            // The buy handler (0x113f21a0) in these modes only records an item_<id> purchase for later (returns
            // "bought" and gives nothing) unless the player's internal-buy flag +0x18b4 is set: the game sets it
            // itself around its own item_<id> purchases (0x1073d0ae .. 0x1073d2bc). Same here.
            unsigned char* pl = (unsigned char*)PrivateOf(bot);
            unsigned char wasInternal = pl ? pl[0x18b4] : 0;
            if (pl)
                pl[0x18b4] = 1;
            // Zombie Giant starts everyone with little money (+0xca8, read by 0x114b76d0 against the price from
            // game rules vfunc 0x400): the room's weapons always cost too much there, so the bot gets enough
            if (pl && GameMode() == 30 && *(int*)(pl + 0xca8) < 16000)
                *(int*)(pl + 0xca8) = 16000;
            ZsrBotMoney(bot);
            // a slot whose weapon couldn't be dropped (the drop faulted, or drops are off after a fault) keeps it: the
            // room's weapon for that slot isn't bought, the others are. After slot 1's drop faults, FreeSlot(2) returns
            // before calling the game again
            int gm = GameMode();
            bool classicEco = g_roomOpts.advancedPvp && BombRoundsMode(gm); // (eco rounds: the advanced PvP AI's)
            int botMoney = (pl && Readable(pl + 0xca8, 4)) ? *(int*)(pl + 0xca8) : 0;
            bool saveRound = classicEco && (PvpIsSaveRound(bot) || botMoney < 2200);
            bool wantPrimary = !saveRound && st.loadoutPrimary > 0;
            bool buyPrimary = wantPrimary && FreeSlot(bot, 1);
            bool buySecondary = st.loadoutSecondary > 0 && FreeSlot(bot, 2);
            bool refused = (wantPrimary && !buyPrimary) || (st.loadoutSecondary > 0 && !buySecondary);
            if (refused)
            {
                st.loadoutBuys = 99; // no more checks or rebuys for this bot this life
                st.nextLoadoutCheck = 0;
            }
            if (saveRound)
                st.nextLoadoutCheck = 0;
            if (!buyPrimary)
                st.checkBuyAt = 0;
            if (refused && !buyPrimary && !buySecondary && st.loadoutMelee <= 0 && !BeGrenade(rb))
            {
                if (pl)
                    pl[0x18b4] = wasInternal;
                return;
            }
            EcoBegin(bot);
            FakeCommand(bot, "client_buy_open");
            if (buyPrimary)
                BuyAs(bot, st.loadoutPrimary);
            if (buySecondary)
                BuyAs(bot, st.loadoutSecondary);
            if (st.loadoutMelee > 0)
                BuyAs(bot, st.loadoutMelee);
            if (int thrown = BeGrenade(rb))
                BuyAs(bot, thrown);
            FakeCommand(bot, "primammo"); // full ammo for what it bought
            FakeCommand(bot, "primammo");
            FakeCommand(bot, "secammo");
            EcoEnd(bot);
            FakeCommand(bot, "client_buy_close");
            if (pl)
                pl[0x18b4] = wasInternal;
            {
                static int reports = 0;
                if (pl && reports++ < 30)
                    Log("bot %d spawned with character %d (class index %d, default flag %d)", st.slot,
                        *(int*)(pl + 0xcd4), *(unsigned short*)(pl + 0x2156), pl[0x2155]);
            }
            // in hand: what it bought; no primary: its pistol (a random one keeps the game's), else the knife
            const char* hand = buyPrimary                                              ? "slot1"
                               : st.loadoutSecondary > 0                               ? "slot2"
                               : st.loadoutPrimary < 0 && st.loadoutSecondary == 0     ? "slot2"
                               : st.loadoutPrimary < 0 || st.loadoutMelee > 0          ? "slot3"
                                                                                       : nullptr;
            if (hand)
                FakeCommand(bot, hand);
            st.nextStrip = now + 0.5f;
            Log("bot %d buys the room's weapons: %d %d %d", st.slot, buyPrimary ? st.loadoutPrimary : 0,
                buySecondary ? st.loadoutSecondary : 0, st.loadoutMelee);
            return;
        }
        int roomPrimary = rb && st.buyTries == 0 ? pick(rb->primary, rb->allowPrimary, true) : 0;
        if (rb && (rb->primary < 0 || (st.buyTries > 0 && st.nonePrimary)))
            roomPrimary = -1; // (None drawn for this life stays on the retries)
        else if (rb && !rb->allowPrimary.empty() && roomPrimary == 0)
        {
            std::vector<int> real; // retries stay within the filter's weapons
            for (int x : ZhcOnce(rb->allowPrimary))
                if (x > 0 && gunListed(x))
                    real.push_back(x);
            if (!real.empty())
                roomPrimary = SeenPick(real);
        }
        if (rb && st.buyTries == 0)
            st.nonePrimary = roomPrimary < 0;
        st.boughtPrimary = roomPrimary > 0 ? roomPrimary : roomPrimary < 0 ? 0 : AllowedFrom(AnyPrimary());
        const char* model = String(F<int>(Vars(bot), EV_WEAPONMODEL));
        st.modelBeforeBuy = model ? model : "";
        st.buyTries++;
        if (st.buyTries == 1)
            ZsrBotMoney(bot);
        if (st.buyTries == 1)
            st.boughtPrimary = EcoPlanPrimary(bot, st.boughtPrimary);
        int roomSecondary = rb ? (st.buyTries > 1 && st.noneSecondary ? -1 : pick(rb->secondary, rb->allowSecondary, true)) : 0;
        if (rb && st.buyTries == 1)
            st.noneSecondary = roomSecondary < 0;
        if (roomSecondary == 0)
            roomSecondary = AllowedFrom(cfg.pistols);
        int roomMelee = rb ? pickAny(rb->melee, rb->allowMelee, anyMelee, false) : 0;
        std::function<bool(int)> gunOk = gunListed, meleeOk = meleeAllowed;
        const bool buysPrimary = ScFit(bot, rb, st.buyTries == 1, st.boughtPrimary, roomSecondary, roomMelee, gunOk, meleeOk);
        g_scBuying = true;
        EcoBegin(bot);
        FakeCommand(bot, "client_buy_open");
        if (st.boughtPrimary > 0)
            BuyAs(bot, st.boughtPrimary);
        if (roomSecondary > 0)
            BuyAs(bot, roomSecondary);
        if (roomMelee > 0)
            BuyAs(bot, roomMelee);
        if (int thrown = BeGrenade(rb))
            BuyAs(bot, thrown);
        if (!EcoActive(bot) && !ScSaving(bot))
        {
            FakeCommand(bot, "item_28"); // kevlar + helmet (classic economy: EcoEnd, if the money pays it)
            if (ScMoney(bot) && !(rb && rb->equipment))
                FakeCommand(bot, "hegren");
        }
        FakeCommand(bot, "primammo");
        FakeCommand(bot, "primammo");
        FakeCommand(bot, "secammo");
        EcoEnd(bot);
        FakeCommand(bot, "client_buy_close");
        st.fireTime = 0;
        g_scBuying = false;
        FakeCommand(bot, "slot1");
        st.checkBuyAt = buysPrimary ? now + 0.5f : 0;
    }
    if (st.checkBuyAt && now >= st.checkBuyAt)
    {
        st.checkBuyAt = 0;
        const char* model = String(F<int>(Vars(bot), EV_WEAPONMODEL));
        std::string held = model ? model : "";
        // nothing changed (the item isn't sold here, no money...): try another weapon a few times. In the other modes
        // the room's primary must be in hand (holding another one, e.g. the spawn's, is a failure too)
        auto want = cfg.weaponModel.find(st.boughtPrimary);
        bool wrong = want != cfg.weaponModel.end() && !HoldsRoomPrimary(bot, held, want->second);
        bool failed = (held == st.modelBeforeBuy && (want == cfg.weaponModel.end() || wrong)) || (!scenario && wrong);
        static int reports = 0;
        if (reports++ < 40)
            Log("bot %d bought item %d, now holding %s%s", st.slot, st.boughtPrimary, held.c_str(),
                failed ? " (no change: trying another)" : "");
        if (failed && !scenario && GameMode() == 30 && st.boughtPrimary > 0 && GiveRoomPrimary(bot, st.boughtPrimary))
            st.nextLoadoutCheck = now + 1.0f;
        else if (failed && !scenario && st.loadoutBuys < 4 && g_dropFailLevel != g_nav.level)
            st.buyAt = now + BuyRand(0.3f, 0.7f); // the same loadout again
        else if (failed && scenario && st.buyTries < 4)
            st.buyAt = now + BuyRand(0.25f, 0.65f);
    }
}

// ---------------------------------------------------------------- voices / difficulty / characters / teams
static float g_nextCvarCheck = 0;
static void* PrivateOf(void* edict);

// Monster modes have no enemy team, but the bot manager still fills the "bot team" up to bot_max_bot_team
// (the room's enemy bots): those bots spawn under the map and the round never ends. Where there are monsters
// the quota of the other team is forced to 0, so the bot manager kicks them; stragglers are kicked by name.
// The quota is given back on the next map unless the room set it again.
static std::string g_teamsMap, g_savedMaxBotTeam, g_savedBalanceBotTeam;
// The bot manager (mp 0x1130789f) kicks the human team's bots past bot_max_human_team (4 by default): in Zombie
// Scenario only the last 4 of the room's AI players stayed (5 of 9, 6 of 10 kicked). Where everyone plays on one
// team the cap is raised to the room's AI players (RaiseHumanTeamCap) and given back on the next map.
static std::string g_savedMaxHumanTeam, g_raisedMaxHumanTeam, g_raisedMap;

static void SetCvar(const char* name, const char* value);

static void RaiseHumanTeamCap(int bots)
{
    const char* cur = g_CVarGetString("bot_max_human_team");
    if (cur && atoi(cur) >= bots)
        return;
    if (g_savedMaxHumanTeam.empty())
        g_savedMaxHumanTeam = cur && *cur ? cur : "0";
    char v[16];
    snprintf(v, sizeof(v), "%d", bots);
    SetCvar("bot_max_human_team", v);
    g_raisedMaxHumanTeam = v;
    g_raisedMap = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
}
static int g_wrongTeamChecks = 0;
static int g_humanTeam = 0;
static float g_nextKick = 0;

static int TeamOf(void* e)
{
    void* player = PrivateOf(e);
    return player ? *(int*)((unsigned char*)player + PLAYER_TEAM) : 0;
}

static void SetCvar(const char* name, const char* value)
{
    const char* cur = g_CVarGetString(name);
    if (cur && !_stricmp(cur, value))
        return;
    g_CVarSetString(name, value);
    Log("%s %s -> %s", name, cur ? cur : "?", value);
}

static bool CoopMode();
static bool CoopOneTeam();

static void UpdateTeams(void* anyPlayer)
{
    std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
    if (map != g_teamsMap)
    {
        // new map: give the quota back if it is still the one we forced
        if (!g_savedMaxBotTeam.empty())
        {
            const char* cur = g_CVarGetString("bot_max_bot_team");
            if (cur && !strcmp(cur, "0"))
                SetCvar("bot_max_bot_team", g_savedMaxBotTeam.c_str());
            cur = g_CVarGetString("bot_auto_balance_bot_team");
            if (cur && !strcmp(cur, "0"))
                SetCvar("bot_auto_balance_bot_team", g_savedBalanceBotTeam.c_str());
        }
        // (raised for this map's bots already, before this check saw the new map: kept)
        if (!g_savedMaxHumanTeam.empty() && g_raisedMap != map)
        {
            const char* cur = g_CVarGetString("bot_max_human_team");
            if (cur && g_raisedMaxHumanTeam == cur)
                SetCvar("bot_max_human_team", g_savedMaxHumanTeam.c_str());
            g_savedMaxHumanTeam.clear();
            g_raisedMaxHumanTeam.clear();
        }
        g_savedMaxBotTeam.clear();
        g_savedBalanceBotTeam.clear();
        g_teamsMap = map;
        g_wrongTeamChecks = 0;
    }
    if (!cfg.sameTeam || !CoopOneTeam())
        return;
    if (g_savedMaxBotTeam.empty())
    {
        const char* a = g_CVarGetString("bot_max_bot_team");
        const char* b = g_CVarGetString("bot_auto_balance_bot_team");
        g_savedMaxBotTeam = a && *a ? a : "0";
        g_savedBalanceBotTeam = b && *b ? b : "0";
    }
    SetCvar("bot_auto_balance_bot_team", "0");
    SetCvar("bot_max_bot_team", "0");
    SetCvar("bot_join_team", "CT");

    // the human team (the bots of the other team kill themselves as soon as they spawn, see HookedRunPlayerMove)
    int humanTeam = 0;
    std::vector<void*> wrong;
    ForEntitiesNear(Origin(anyPlayer), 16384.0f, [&](void* e) {
        int flags = F<int>(Vars(e), EV_FLAGS);
        if (!(flags & FL_CLIENT))
            return;
        int team = TeamOf(e);
        if (!(flags & FL_FAKECLIENT) && (team == 1 || team == 2))
            humanTeam = team;
        else if (flags & FL_FAKECLIENT)
            wrong.push_back(e);
    });
    // keep bot_max_human_team raised if mp.dll reset it to 4 (or bots were added via bot_add / Bot Settings)
    int wantBots = (int)wrong.size();
    if (g_matchKnown)
    {
        int roomBots = 0;
        EnterCriticalSection(&g_matchLock);
        for (auto& m : g_matchBots)
            if (!m.fakePlayer && !m.gone)
                roomBots++;
        LeaveCriticalSection(&g_matchLock);
        if (roomBots > wantBots)
            wantBots = roomBots;
    }
    if (wantBots > 0)
        RaiseHumanTeamCap(wantBots);
    g_humanTeam = humanTeam;
    if (!humanTeam)
        return;
    wrong.erase(std::remove_if(wrong.begin(), wrong.end(), [&](void* e) {
        int team = TeamOf(e);
        return team == humanTeam || (team != 1 && team != 2);
    }), wrong.end());
    if (wrong.empty())
    {
        g_wrongTeamChecks = 0;
        return;
    }
    ++g_wrongTeamChecks;
}

// a bot of the other team where there are monsters: it spawned under the map (no spawn points for that team)
// and keeps the round from ending. Kicking doesn't help (the bot manager adds another one), so it dies.
typedef int(__fastcall* RoomIntFn)(void* self, void* edx);
static int g_gameMode = -1;
static float g_nextModeCheck = 0;

static DWORD SafeGameMode(int* out)
{
    __try
    {
        void* room = g_GetRoom ? g_GetRoom() : nullptr;
        *out = room ? (*(RoomIntFn**)room)[0x188 / 4](room, nullptr) : -1;
        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GetExceptionCode();
    }
}

// Gun Deathmatch has friendly fire only when it's the one without teams (modes/gun_deathmatch_ffa.inl)
static bool g_gdmNoTeams = false;
static bool SafeRoomFriendly()
{
    __try
    {
        void* room = g_GetRoom ? g_GetRoom() : nullptr;
        return room && ((*(RoomIntFn**)room)[0xbc / 4](room, nullptr) & 0xff);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static int GameMode()
{
    float now = Now();
    if (now >= g_nextModeCheck || now < g_nextModeCheck - 10.0f)
    {
        g_nextModeCheck = now + 3.0f;
        int mode = -1;
        if (SafeGameMode(&mode))
            mode = -1;
        // "Basic" has a number of its own and the rules of the bomb, hostage and VIP rounds: the AI players, the economy and the rest
        // that ask for modes 0 to 7 left it out
        if (mode == 23)
            mode = 3;
        g_gdmNoTeams = mode == 22 && SafeRoomFriendly();
        if (mode != g_gameMode)
            Log("game mode %d%s", mode, mode >= 0 ? "" : " (unknown)");
        g_gameMode = mode;
    }
    return g_gameMode;
}

static bool NoTeams()
{
    int mode = GameMode();
    return mode == 1 || mode == 4 || (mode == 22 && g_gdmNoTeams);
}

static bool CoopMode()
{
    int mode = GameMode();
    for (int m : cfg.coopModes)
        if (m == mode)
            return true;
    return false;
}

// a co-op mode played by one team: not Zombie Shelter's Team Match maps (*_pvp), where both teams have bots
static bool CoopOneTeam()
{
    if (!CoopMode())
        return false;
    if (GameMode() == 28)
    {
        std::string map = String(*(int*)((DWORD)*g_pGlobals + GV_MAPNAME));
        if (map.size() >= 4 && map.compare(map.size() - 4, 4, "_pvp") == 0)
            return false;
    }
    return true;
}

// Scenario maps only have CT spawns (the T ones are outside the map). A bot the game puts on T in a co-op
// mode switches to CT ("jointeam 2" + a CT character), so the bot count doesn't change and the bot manager
// doesn't add another one.
static void FixCoopTeam(void* bot, BotState& st)
{
    float now = Now();
    if (now < st.nextTeamFix || TeamOf(bot) != 1)
        return;
    st.nextTeamFix = now + 2.0f;
    const char* name = String(F<int>(Vars(bot), EV_NETNAME));
    if (st.teamFixTries++ < 3)
    {
        Log("bot '%s' is a terrorist in a co-op mode: switching to CT", name ? name : "?");
        FakeCommand(bot, "jointeam", "2");
        char cls[16] = "1";
        if (!cfg.characters[2].empty())
            snprintf(cls, sizeof(cls), "%d", cfg.characters[2][rand() % cfg.characters[2].size()]);
        FakeCommand(bot, "joinclass", cls);
        return;
    }
    // no kicks: the game added another bot at once, so bots kept joining and leaving; new terrorists are
    // refused at the source instead (HookedAddBot)
}

#include "safe_kick.inl" // a bot is hidden from monsters a second before it's kicked (issue #53)

static void RemoveWrongTeamBot(void* bot, BotState& st)
{
    float now = Now();
    if (!g_humanTeam || !Alive(bot) || now < st.nextKill)
        return;
    int team = TeamOf(bot);
    if (team == g_humanTeam || (team != 1 && team != 2))
        return;
    st.nextKill = now + 1.0f;
    st.killTries++;
    const char* name = String(F<int>(Vars(bot), EV_NETNAME));
    static int reports = 0;
    if (reports++ < 20)
        Log("bot '%s' is on team %d (humans play team %d): kill", name ? name : "?", team, g_humanTeam);
    FakeCommand(bot, "kill");
    // "kill" refused (some modes): kick as a last resort, at most every 10 s
    if (st.killTries > 5 && name && *name && !strchr(name, '"') && now >= g_nextKick)
    {
        KickSoon(bot, name);
        g_nextKick = now + 10.0f;
        Log("kicked bot '%s' (kill didn't work)", name);
    }
}

// a buy zone around a point: a func_buyzone it stands in, or a spawn point close by (CS's fallback zones)
static bool InBuyZoneAt(V3 o)
{
    bool in = false;
    ForEntitiesNear(o, 400.0f, [&](void* e) {
        if (in)
            return;
        const char* cls = ClassName(e);
        if (!cls)
            return;
        unsigned char* v = Vars(e);
        if (!strcmp(cls, "func_buyzone"))
        {
            V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
            in = o.x >= lo.x - 16 && o.x <= hi.x + 16 && o.y >= lo.y - 16 && o.y <= hi.y + 16 && o.z >= lo.z - 40 &&
                 o.z <= hi.z + 40;
        }
        else if (!strcmp(cls, "info_player_start") || !strcmp(cls, "info_player_deathmatch"))
            in = Len(Origin(e) - o) < 250.0f;
    });
    return in;
}

static bool InBuyZone(void* bot)
{
    return InBuyZoneAt(Origin(bot));
}

// about half the ammo spent (estimated from the time spent firing) or little armor: refill in a buy zone
static void UpdateRefill(void* bot, BotState& st)
{
    float now = Now();
    if (now < st.nextRefill || st.target || !Alive(bot) || !g_ClientCommandTrampoline)
        return;
    st.nextRefill = now + 2.0f;
    bool lowAmmo = st.fireTime >= cfg.refillAfter;
    bool lowArmor = F<float>(Vars(bot), EV_ARMORVALUE) < cfg.minArmor;
    if ((!lowAmmo && !lowArmor) || !InBuyZone(bot))
        return;
    FakeCommand(bot, "client_buy_open");
    if (lowAmmo)
    {
        for (int i = 0; i < 4; i++)
            FakeCommand(bot, "primammo");
        FakeCommand(bot, "secammo");
        FakeCommand(bot, "secammo");
        st.fireTime = 0;
    }
    if (lowArmor)
        FakeCommand(bot, "item_28"); // kevlar + helmet
    FakeCommand(bot, "client_buy_close");
    st.nextRefill = now + 8.0f;
    static int reports = 0;
    if (reports++ < 30)
        Log("bot %d refills in a buy zone:%s%s (armor now %.0f)", st.slot, lowAmmo ? " ammo" : "", lowArmor ? " armor" : "",
            F<float>(Vars(bot), EV_ARMORVALUE));
}

// ---------------------------------------------------------------- a person takes an AI player's place
// A person joining this match while the room is full takes an AI player's place (CSNZ_Server's JoinRoom): the server
// names it in GET /api/matchkicks (asked every 3 s, on a thread of its own); here, on the game's thread, the bot that
// plays it is kicked, and the room's list no longer counts it, so the game's bot manager doesn't add another.
static std::vector<std::string> g_kickNames;
static volatile LONG g_kickFetching = 0;
static float g_nextKickPoll = 0;

static DWORD WINAPI FetchKicks(LPVOID)
{
    std::string json = HttpGet(L"/api/matchkicks");
    std::vector<std::string> names;
    size_t i = json.find("\"kicks\":[");
    if (i != std::string::npos)
    {
        i += 9;
        size_t end = json.find(']', i);
        while (end != std::string::npos)
        {
            size_t a = json.find('"', i);
            if (a == std::string::npos || a > end)
                break;
            size_t b = json.find('"', a + 1);
            if (b == std::string::npos)
                break;
            names.push_back(json.substr(a + 1, b - a - 1));
            i = b + 1;
        }
    }
    if (!names.empty())
    {
        EnterCriticalSection(&g_matchLock);
        g_kickNames.insert(g_kickNames.end(), names.begin(), names.end());
        LeaveCriticalSection(&g_matchLock);
    }
    InterlockedExchange(&g_kickFetching, 0);
    return 0;
}

static void KickForJoiners()
{
    if (!g_ServerCommand || g_matchFetch != 2)
        return;
    float now = Now();
    if (now >= g_nextKickPoll || now < g_nextKickPoll - 10.0f)
    {
        g_nextKickPoll = now + 3.0f;
        if (InterlockedCompareExchange(&g_kickFetching, 1, 0) == 0)
        {
            HANDLE h = CreateThread(NULL, 0, FetchKicks, NULL, 0, NULL);
            if (h)
                CloseHandle(h);
            else
                InterlockedExchange(&g_kickFetching, 0);
        }
    }
    std::vector<std::pair<void*, std::string>> kick;
    EnterCriticalSection(&g_matchLock);
    for (auto& n : g_kickNames)
        for (auto& m : g_matchBots)
            if (!m.gone && !m.fakePlayer && m.name == n)
            {
                m.gone = true;
                const char* net = m.edict ? String(F<int>(Vars(m.edict), EV_NETNAME)) : nullptr;
                kick.push_back({ net && *net ? m.edict : nullptr, net && *net ? net : m.name });
                break;
            }
    g_kickNames.clear();
    LeaveCriticalSection(&g_matchLock);
    for (auto& k : kick)
    {
        if (k.second.empty() || strchr(k.second.c_str(), '"'))
            continue;
        // hidden from monsters first, kicked a second later (safe_kick.inl: issue #53)
        KickSoon(k.first, k.second.c_str());
        Log("a person takes AI player '%s''s place in this match: kicked in a second", k.second.c_str());
    }
}

static void UpdateCvars(void* anyPlayer)
{
    float now = Now();
    if (now < g_nextCvarCheck && now >= g_nextCvarCheck - 10.0f)
        return;
    g_nextCvarCheck = now + 3.0f;
    float engine = g_CVarGetFloat("bot_difficulty");
    LONG room = g_roomDifficulty;
    float difficulty = room >= 0 ? (float)room : engine > 0 ? engine : (float)ROOM_DIFFICULTY_NONE;
    if (difficulty != g_difficulty)
        Log("bots on the room's difficulty play skill %.0f of 7 (%s)", difficulty,
            room >= 0 ? "the room's AI difficulty" : engine > 0 ? "bot_difficulty" : "no room difficulty in this mode: Hard");
    g_difficulty = difficulty;
    const std::string& voices = Voices();
    const char* want = voices == "off" || GameMode() == MODE_ZHE ? "off" : voices == "normal" ? "normal" : "radio";
    const char* cur = g_CVarGetString("bot_chatter");
    if (!cur || _stricmp(cur, want))
    {
        g_CVarSetString("bot_chatter", want);
        Log("bot_chatter %s -> %s", cur ? cur : "?", want);
    }
    UpdateTeams(anyPlayer);
}

// the CBaseEntity behind an edict: pvPrivateData, whose pev (+8) is the edict's entvars
static void* PrivateOf(void* edict)
{
    if (g_edictToPrivate < 0)
    {
        for (int k = 0x60; k < g_edictToVars; k += 4)
        {
            void* p = *(void**)((unsigned char*)edict + k);
            if (p && !IsBadReadPtr(p, 12) && *(void**)((unsigned char*)p + 8) == Vars(edict))
            {
                g_edictToPrivate = k;
                Log("edict_t -> private data offset: 0x%x", k);
                break;
            }
        }
        if (g_edictToPrivate < 0)
            return nullptr;
    }
    return *(void**)((unsigned char*)edict + g_edictToPrivate);
}

static char g_classArg[16];

// a bot choosing its character ("joinclass <class item id>"): give it any character of its team instead
// HandleMenu_ChooseAppearance / joinclass take the class's InGameID (Item.csv), not its item id: an item id there
// falls back to the team's default character
static int CharacterClassNumber(int id)
{
    auto it = cfg.characterClass.find(id);
    return it == cfg.characterClass.end() ? 0 : it->second;
}

static bool CharacterFits(int id, int team)
{
    auto it = cfg.characterTeam.find(id);
    return it == cfg.characterTeam.end() || it->second == team;
}

// a character somebody chose for an AI player (or put in its filter): where everybody is on one side (Zombie and Human Scenario, the
// zombie modes...) a terrorist's is worn too, as a person's is (#381). A random one is still of the side they are on.
static bool CoopMode();
static bool ZombieMode(int mode);
static bool CharacterGoes(int id, int team)
{
    return CharacterFits(id, team) || CoopMode() || ZombieMode(GameMode());
}

// a character's sex, as the game knows it (female voices and sounds): ChooseAppearance asks the class table
// ([0x121d3ec4] + 0x1f8, vfunc 0x50(class number), thiscall) whether the class is male. 1 male, 0 female, -1 unknown.
static const DWORD MP_CLASS_OWNER = 0x121d3ec4;
typedef bool(__fastcall* ClassIsMaleFn)(void* table, void* edx, int classNumber);
static int ClassSex(int number)
{
    __try
    {
        void* owner = *(void**)(MP_CLASS_OWNER + g_mpDelta);
        void* table = owner ? *(void**)((unsigned char*)owner + 0x1f8) : nullptr;
        if (!table)
            return -1;
        ClassIsMaleFn isMale = (ClassIsMaleFn)(*(void***)table)[0x50 / 4];
        return isMale(table, nullptr, number) ? 1 : 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

static int CharacterSex(int id)
{
    static std::unordered_map<int, int> known;
    auto it = known.find(id);
    if (it != known.end())
        return it->second;
    int number = CharacterClassNumber(id);
    int sex = number && g_mpDelta ? ClassSex(number) : -1;
    if (sex >= 0)
        known[id] = sex;
    return sex;
}

// a random character from the pool, as many men as women: each team's next bot gets the sex its team has fewer of
// in this match (a tie: either), then any character of that sex
static int g_sexLevel = -1;
static int g_sexPicks[3][2]; // [team][female, male]
static int PickCharacter(const std::vector<int>& pool, int team)
{
    std::vector<int> bySex[2];
    for (int id : pool)
    {
        int sex = CharacterSex(id);
        if (sex >= 0)
            bySex[sex].push_back(id);
    }
    if (bySex[0].empty() || bySex[1].empty())
        return pool[rand() % pool.size()];
    if (g_sexLevel != g_levels)
    {
        g_sexLevel = g_levels;
        memset(g_sexPicks, 0, sizeof(g_sexPicks));
        static int reports = 0;
        if (reports++ < 3)
            Log("characters for team %d: %d men, %d women (picked half and half)", team, (int)bySex[1].size(),
                (int)bySex[0].size());
    }
    int* picks = g_sexPicks[team == 1 ? 1 : 2];
    int sex = picks[0] < picks[1] ? 0 : picks[1] < picks[0] ? 1 : rand() % 2;
    picks[sex]++;
    return bySex[sex][rand() % bySex[sex].size()];
}

// the game's bots buy with Counter-Strike's aliases
static int BuyAliasSlot(const char* cmd)
{
    static const char* const primaries[] = { "m3", "xm1014", "tmp", "mac10", "mp5", "mp5navy", "ump45", "p90", "famas",
                                             "galil", "ak47", "m4a1", "sg552", "aug", "scout", "awp", "g3sg1", "sg550",
                                             "m249", "defender", "clarion", "krieg552", "bullpup", "smg", "c90", "d3au1",
                                             "krieg550", "magnum", "cv47", "mp", "autoshotgun", "12gauge", "mac" };
    static const char* const pistols[] = { "glock", "glock18", "usp", "p228", "deagle", "elites", "elite", "fn57",
                                           "fiveseven", "km45", "9x19mm", "228compact", "nighthawk" };
    for (auto a : primaries)
        if (!_stricmp(cmd, a))
            return 1;
    for (auto a : pistols)
        if (!_stricmp(cmd, a))
            return 2;
    return 0;
}

// a buy command the stock AI sends: a Counter-Strike alias, or a CSNZ weapon by its resource name (models/p_<name>.mdl
// in botassist_weapons.txt: category 1 pistol -> slot 2, 2-5 -> slot 1)
static int StockBuySlot(const char* cmd)
{
    if (int slot = BuyAliasSlot(cmd))
        return slot;
    std::string model = "models/p_" + std::string(cmd) + ".mdl";
    for (auto& ch : model)
        ch = (char)tolower(ch);
    auto cat = cfg.weaponCategory.find(model);
    return cat == cfg.weaponCategory.end() ? 0 : cat->second == 1 ? 2 : MainGun(cat->second) ? 1 : 0;
}

// zombie modes where every player starts human (CT) and the game turns some into zombies: the room's T / CT of an AI
// player only picks its character there (a terrorist's look), it joins the humans like everyone. (A bot asked for as
// T joined the zombies' side at once, and the game took it out at the round's start: half the room was gone.)
static bool HumansStartMode()
{
    static const int modes[] = { 8, 9, 14, 20, 24, 29, 44, 45, 54, 58 }; // (not 35, 36, 43: Zombie War's teams)
    int m = GameMode();
    for (int x : modes)
        if (x == m)
            return true;
    return false;
}

// the character a bot joins as: its room AI player's (if of its team); a room AI player on Random gets one of its
// filter's characters of its team, or any character of its team when the filter has none; other bots get a random
// one in co-op modes, else 0. Returns the class number the game takes (InGameID).
static int BotCharacter(void* bot, int team)
{
    LoadNav();
    UpdateMatchBots();
    MatchBot* rb = RoomBotOf(bot, StateFor(bot));
    if (rb && HumansStartMode() && (rb->team == 1 || rb->team == 2))
        team = rb->team; // on the humans' side, with the look of the room's team
    int id = 0;
    if (rb && rb->character > 0 && CharacterGoes(rb->character, team))
        id = rb->character;
    else
    {
        if (rb && rb->character > 0)
            Log("bot '%s': character %d is of the other team (bot on team %d): not used", rb->name.c_str(),
                rb->character, team);
        if (team != 1 && team != 2)
            return 0;
        std::vector<int> pool;
        if (rb)
            for (int c : rb->allowCharacter)
                if (CharacterGoes(c, team) && CharacterClassNumber(c))
                    pool.push_back(c);
        if (pool.empty() && cfg.randomCharacters && (rb || CoopMode()))
            pool = cfg.characters[team];
        if (pool.empty())
            return 0;
        id = PickCharacter(pool, team);
    }
    StateFor(bot).appliedClass = id;
    int number = CharacterClassNumber(id);
    static int reports = 0;
    if (reports++ < 40)
        Log("bot '%s' joins as character %d (class number %d, team %d)", rb ? rb->name.c_str() : "?", id, number,
            team);
    return number; // 0: unknown here, the game's own choice stays
}

static bool IsZgFakeEdict(void* e);

// returns true to drop the command
static bool OnBotCommand(void* bot)
{
    const char** args = (const char**)(MP_FAKECMD_ARGS + g_mpDelta);
    unsigned char* flag = (unsigned char*)(MP_FAKECMD_FLAG + g_mpDelta);
    if (!*flag || !args[0])
        return false;
    // what the game makes a Zombie Giant fake player run
    static const char* const equipment[] = { "buy_spawn", "vesthelm", "vest", "primammo", "secammo", "defuser",
                                             "hegren", "flash", "sgren", "nvgs", "slot1", "slot2", "cl_drop" };
    bool routine = false;
    for (const char* q : equipment)
        routine |= !_stricmp(args[0], q);
    if (IsZgFakeEdict(bot) && !routine && BuyAliasSlot(args[0]) == 0 && _strnicmp(args[0], "item_", 5) &&
        _strnicmp(args[0], "weapon_", 7))
    {
        static int reports = 0;
        if (reports++ < 150)
            Log("fake player '%s' runs: %s %s", String(F<int>(Vars(bot), EV_NETNAME)), args[0], args[1] ? args[1] : "");
    }
    // what the game's bots send (to learn their buying commands): each command once
    static std::vector<std::string> seen;
    if (seen.size() < 80 && std::find(seen.begin(), seen.end(), std::string(args[0])) == seen.end())
    {
        seen.push_back(args[0]);
        Log("bot command: %s %s", args[0], args[1] ? args[1] : "");
    }
    // Manhunt: the stock AI's radio ("hold this position", "wait for my go"...) is dropped; botassist's bots say what
    // fits (ZheRadio, sent past this hook)
    if (GameMode() == MODE_ZHE && (!_strnicmp(args[0], "radio", 5) || !_stricmp(args[0], "menuselect")))
        return true;
    if (ScWaits(bot, StateFor(bot), RoomBotOf(bot, StateFor(bot)), args[0]))
        return true; // (the scenario modes: first the weapon the player chose for it)
    if (int slot = StockBuySlot(args[0]))
    {
        // a room AI player with weapons of its own (chosen, a filter, None, or random ones with BuyAnyWeapon) doesn't
        // buy the game's ones: the stock AI buys its AWP and Deagle (or a CSNZ weapon by name) right after
        // botassist's purchase, and the game's buy throws away what the slot held, the room's weapon
        // (Super Soldier: the game's AI buys by Expert. Gun Deathmatch: the rules give each level's weapon with the
        // internal-buy flag set, and only those stay)
        if (GameMode() == MODE_SS)
            return false;
        if (BeastIsBeast(bot) || ItemHasSpecial(bot) || GameMode() == MODE_BAZOOKA)
            return true;
        if (GameMode() == MODE_GDM)
        {
            unsigned char* me = (unsigned char*)PrivateOf(bot);
            return !(me && Readable(me, 0x18b8) && me[0x18b4]);
        }
        MatchBot* rb = RoomBotOf(bot, StateFor(bot));
        bool own = rb && (slot == 1 ? rb->primary != 0 || !rb->allowPrimary.empty() ||
                                          (cfg.buyAnyWeapon && !cfg.primaries.empty())
                                    : rb->secondary != 0 || !rb->allowSecondary.empty() ||
                                          (cfg.buyAnyWeapon && !cfg.pistols.empty()));
        if (own)
        {
            static int reports = 0;
            if (reports++ < 40)
                Log("bot '%s' wanted to buy '%s': not its room loadout, dropped", rb->name.c_str(), args[0]);
            return true;
        }
        return false;
    }
    if (_stricmp(args[0], "joinclass"))
        return false;
    void* player = PrivateOf(bot);
    int id = BotCharacter(bot, player ? *(int*)((unsigned char*)player + PLAYER_TEAM) : 0);
    if (id <= 0)
        return false;
    snprintf(g_classArg, sizeof(g_classArg), "%d", id);
    args[1] = g_classArg;
    return false;
}

static const char* Str(int s);

// ---------------------------------------------------------------- zombies against barricades
// Zombie scenario barricades (CZBSBreak, "zbsbreak") scale the damage monsters do by their m_monsterRatio
// (+0xe4, set by the map) minus 10% per upgrade level; offline they never lost any health, so zombies stuck
// at one never got through. Monsters pressed against a barricade damage it here, through
// CBreakable::TakeDamage (0x1147b850, the base class: no ratio), so it breaks and fires its targets like normal.
// (It used to leave a barricade alone for good once something else took health from it, taken for the game's own zombie
// damage: a stray bullet or a blast did that, and most barricades of a match were never broken by zombies again. And it
// only ran while there were bots: the frame hook runs it now.)
static const DWORD MP_BREAKABLE_TAKEDAMAGE = 0x1147b850;
typedef int(__fastcall* TakeDamageFn)(void* self, void* edx, void* inflictor, void* attacker, float damage, int bits,
                                      int extra);
struct BarricadeState
{
    float lastHealth = -1;
};
static std::unordered_map<void*, BarricadeState> g_barricades;
static int g_barricadeLevel = -1;
static float g_nextBarricadeCheck = 0;

static bool IsBarricadeClass(const char* cls)
{
    if (!cls || !*cls)
        return false;
    size_t n = strlen(cls);
    const std::string& list = cfg.barricades;
    for (size_t i = 0; i <= list.size();)
    {
        size_t j = list.find(',', i);
        if (j == std::string::npos)
            j = list.size();
        std::string item = list.substr(i, j - i);
        while (!item.empty() && item[0] == ' ')
            item.erase(0, 1);
        while (!item.empty() && item.back() == ' ')
            item.pop_back();
        if (item.size() == n && !_stricmp(item.c_str(), cls))
            return true;
        i = j + 1;
    }
    return false;
}

// no C++ objects here: __try needs a plain function
static DWORD SafeTakeDamage(TakeDamageFn fn, void* self, void* attacker, float damage)
{
    __try
    {
        fn(self, nullptr, attacker, attacker, damage, 4 /* DMG_SLASH */, 0);
        return 0;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return GetExceptionCode();
    }
}

// The zombies' melee: Zombie Scenario's monsters (monster_entity) think through CZBSEliteMonsterImprov (vtable
// 0x117cf2a0, at the monster's +0x1294; its owner monster at +0x1d4c). Its attack (vfunc 0x1ac, 0x10a50190) swings at
// its target (+0x1d2c, an entity pointer) when it's within reach and in front: the attack animation (vfunc 0x1a4)
// and the game's melee hit (0x1076fde0). Its target is a player; one behind a barricade is out of reach, so the
// zombies only pushed against it. A zombie touching a barricade gets that barricade as its target now, so it swings
// at it (botassist's damage above still does the breaking). When the barricade goes (broken, removed), a zombie still
// aiming at it gets no target (ZbsTargetGuard, every frame, before the monsters think) and picks a player again.
static const DWORD MP_ZBS_IMPROV_VT = 0x117cf2a0;
static const int MONSTER_IMPROV = 0x1294, IMPROV_TARGET = 0x1d2c, IMPROV_OWNER = 0x1d4c;
struct ZbsAimed
{
    void* improv;
    void* monster; // edict
    void* barricade; // edict
    void* barricadePriv;
};
static std::vector<ZbsAimed> g_zbsAimed;

static unsigned char* ZbsImprov(void* monsterEdict)
{
    unsigned char* m = (unsigned char*)PrivateOf(monsterEdict);
    if (!m || !Readable(m + MONSTER_IMPROV, 4))
        return nullptr;
    unsigned char* imp = *(unsigned char**)(m + MONSTER_IMPROV);
    if (!imp || !Readable(imp, IMPROV_OWNER + 4) || *(DWORD*)imp != MP_ZBS_IMPROV_VT + g_mpDelta ||
        *(unsigned char**)(imp + IMPROV_OWNER) != m)
        return nullptr;
    return imp;
}

static bool EdictGone(void* e, void* priv)
{
    return !e || *(int*)e /* free */ || PrivateOf(e) != priv;
}

static void ZbsTargetGuard()
{
    static float last = 0;
    float now = Now();
    if (now + 1.0f < last)
        g_zbsAimed.clear(); // a new map: those entities are gone with the old one
    last = now;
    for (size_t i = 0; i < g_zbsAimed.size();)
    {
        ZbsAimed& a = g_zbsAimed[i];
        if (!Readable(a.improv, IMPROV_OWNER + 4) || !Readable(a.monster, 4) || !Readable(a.barricade, 4))
        {
            g_zbsAimed.erase(g_zbsAimed.begin() + i);
            continue;
        }
        bool monsterGone = EdictGone(a.monster, *(void**)((unsigned char*)a.improv + IMPROV_OWNER));
        bool barricadeGone = EdictGone(a.barricade, a.barricadePriv) || F<float>(Vars(a.barricade), EV_HEALTH) <= 0;
        if (!monsterGone && !barricadeGone)
        {
            i++;
            continue;
        }
        if (!monsterGone && *(void**)((unsigned char*)a.improv + IMPROV_TARGET) == a.barricadePriv)
            *(void**)((unsigned char*)a.improv + IMPROV_TARGET) = nullptr;
        g_zbsAimed.erase(g_zbsAimed.begin() + i);
    }
}

static void ZbsAimAtBarricade(void* monster, void* barricade)
{
    unsigned char* imp = ZbsImprov(monster);
    void* bp = PrivateOf(barricade);
    if (!imp || !bp)
        return;
    void* cur = *(void**)(imp + IMPROV_TARGET);
    if (cur == bp)
        return;
    *(void**)(imp + IMPROV_TARGET) = bp;
    bool known = false;
    for (auto& a : g_zbsAimed)
        if (a.improv == imp)
        {
            a.monster = monster;
            a.barricade = barricade;
            a.barricadePriv = bp;
            known = true;
        }
    if (!known)
        g_zbsAimed.push_back({ imp, monster, barricade, bp });
    static int reports = 0;
    if (reports++ < 20)
        Log("barricade: zombie %s attacks barricade '%s' (it was after %s)", ClassName(monster),
            Str(F<int>(Vars(barricade), 0x1fc)), cur ? "a player" : "nothing");
}

static void UpdateBarricades()
{
    float now = Now();
    if (cfg.barricadeDamage <= 0 || (now < g_nextBarricadeCheck && now >= g_nextBarricadeCheck - 5.0f))
        return;
    const float interval = 0.5f;
    g_nextBarricadeCheck = now + interval;
    if (g_barricadeLevel != g_nav.level)
    {
        g_barricades.clear();
        g_barricadeLevel = g_nav.level;
    }
    std::vector<void*> list;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (F<float>(v, EV_HEALTH) > 0 && F<float>(v, EV_TAKEDAMAGE) != 0.0f && IsBarricadeClass(ClassName(e)))
            list.push_back(e);
    });
    TakeDamageFn takeDamage = (TakeDamageFn)(MP_BREAKABLE_TAKEDAMAGE + g_mpDelta);
    for (void* b : list)
    {
        unsigned char* bv = Vars(b);
        BarricadeState& bs = g_barricades[b];
        float hp = F<float>(bv, EV_HEALTH);
        // only what zombies may break (map keyvalue zbdmgratio > 0), scaled by that ratio
        float playerRatio = 0, monsterRatio = 0;
        if (!BreakRatios(b, &playerRatio, &monsterRatio) || monsterRatio <= 0.0f)
            continue;
        V3 lo = Vec((float*)(bv + EV_ABSMIN)), hi = Vec((float*)(bv + EV_ABSMAX));
        V3 c = (lo + hi) * 0.5f;
        float reach = Len(hi - lo) * 0.5f + 64.0f;
        void* attacker = nullptr;
        int zombies = 0;
        ForEntitiesNear(c, reach, [&](void* m) {
            if (!IsLivingMonster(m) || IsIgnored(ClassName(m)))
                return;
            unsigned char* mv = Vars(m);
            V3 mlo = Vec((float*)(mv + EV_ABSMIN)), mhi = Vec((float*)(mv + EV_ABSMAX));
            const float t = 40.0f; // touching, give or take (a zombie's arms reach a little past its box)
            if (mlo.x > hi.x + t || mhi.x < lo.x - t || mlo.y > hi.y + t || mhi.y < lo.y - t || mlo.z > hi.z + t ||
                mhi.z < lo.z - t)
                return;
            zombies++;
            attacker = m;
            __try { ZbsAimAtBarricade(m, b); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        });
        if (!zombies)
        {
            bs.lastHealth = hp;
            continue;
        }
        float damage = cfg.barricadeDamage * interval * zombies * monsterRatio;
        void* self = PrivateOf(b);
        if (!self)
            continue;
        DWORD code = SafeTakeDamage(takeDamage, self, Vars(attacker), damage);
        if (code)
        {
            Log("barricade damage failed (exception 0x%08lX): turned off", code);
            cfg.barricadeDamage = 0;
            return;
        }
        bs.lastHealth = Alive(b) ? F<float>(bv, EV_HEALTH) : 0;
        static int reports = 0;
        if (reports++ < 40)
        {
            float pr = 0, mr = 0;
            BreakRatios(b, &pr, &mr);
            Log("barricade '%s' (player ratio %.2f, monster ratio %.2f): %d zombie(s) hit it, health %.0f -> %.0f",
                Str(F<int>(bv, 0x1fc)), pr, mr, zombies, hp, F<float>(bv, EV_HEALTH));
        }
    }
}

// ---------------------------------------------------------------- debug
static void DLog(const char* fmt, ...)
{
    static FILE* f = nullptr; // (kept open: see Log)
    EnterCriticalSection(&g_logLock);
    if (!f)
        f = OpenLog("botassist_debug", 20);
    if (f)
    {
        SYSTEMTIME t;
        GetLocalTime(&t);
        fprintf(f, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
        va_list ap;
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fputc('\n', f);
        fflush(f);
    }
    LeaveCriticalSection(&g_logLock);
}

static const char* Str(int s)
{
    const char* r = s ? String(s) : nullptr;
    return r && *r ? r : "-";
}

// one entity in a few words: class, flags, health, takedamage, team, solid/movetype, names, model
static std::string Describe(void* e)
{
    if (!e)
        return "nothing";
    unsigned char* v = Vars(e);
    char buf[512];
    snprintf(buf, sizeof(buf), "%s [flags 0x%x hp %.0f/%.0f takedmg %.0f dead %.0f team %d solid %d move %d name '%s' target '%s' model '%s'%s%s]",
             Str(F<int>(v, EV_CLASSNAME)), F<int>(v, EV_FLAGS), F<float>(v, EV_HEALTH), F<float>(v, 0x1dc),
             F<float>(v, EV_TAKEDAMAGE), F<float>(v, EV_DEADFLAG), F<int>(v, EV_TEAM), F<int>(v, 0x11c),
             F<int>(v, 0x118), Str(F<int>(v, 0x1fc)), Str(F<int>(v, 0x1f8)), Str(F<int>(v, 0xc8)),
             IsLivingMonster(e) ? " MONSTER" : "", IsIgnored(Str(F<int>(v, EV_CLASSNAME))) ? " IGNORED" : "");
    float pr, mr;
    if (!strcmp(Str(F<int>(v, EV_CLASSNAME)), "zbsbreak") && BreakRatios(e, &pr, &mr))
    {
        size_t n = strlen(buf);
        snprintf(buf + n, sizeof(buf) - n, " (player ratio %.2f, monster ratio %.2f%s)", pr, mr,
                 IsObjective(e) ? ", OBJECTIVE" : "");
    }
    else if (IsObjective(e))
        strncat(buf, " (OBJECTIVE)", sizeof(buf) - strlen(buf) - 1);
    return buf;
}

// what a line from `eye` along (pitch, yaw) hits first
static std::string LookingAt(void* self, V3 eye, float pitch, float yaw, float* dist)
{
    TraceResult tr;
    V3 end = eye + Forward(pitch, yaw) * 4096.0f;
    Trace(eye, end, self, 0, tr);
    *dist = tr.flFraction * 4096.0f;
    if (tr.flFraction >= 1.0f)
        return "nothing (open space)";
    return Describe(tr.pHit);
}

// laser from a to b, visible to everyone (TE_BEAMPOINTS); life in tenths of a second
static void Beam(V3 a, V3 b, int r, int g, int bl, int life)
{
    short sprite = *(short*)(MP_BEAM_SPRITE + g_mpDelta);
    if (sprite <= 0 || !g_MessageBegin)
        return;
    g_MessageBegin(0 /* MSG_BROADCAST */, 23 /* SVC_TEMPENTITY */, nullptr, nullptr);
    g_WriteByte(0); // TE_BEAMPOINTS
    g_WriteCoord(a.x);
    g_WriteCoord(a.y);
    g_WriteCoord(a.z);
    g_WriteCoord(b.x);
    g_WriteCoord(b.y);
    g_WriteCoord(b.z);
    g_WriteShort(sprite);
    g_WriteByte(0);    // start frame
    g_WriteByte(10);   // frame rate
    g_WriteByte(life); // life
    g_WriteByte(8);    // width
    g_WriteByte(0);    // noise
    g_WriteByte(r);
    g_WriteByte(g);
    g_WriteByte(bl);
    g_WriteByte(220);  // brightness
    g_WriteByte(0);    // scroll speed
    g_MessageEnd();
}

// after the command ran: where the bot really looks (v_angle) and what that line hits
static void DebugBot(void* bot, BotState& st, const float* sent, unsigned short buttons)
{
    float now = Now();
    if ((!cfg.debug && !g_aimLines) || !Alive(bot))
        return;
    unsigned char* v = Vars(bot);
    V3 eye = Eye(bot);
    V3 va = Vec((float*)(v + EV_VANGLE)), punch = Vec((float*)(v + EV_PUNCHANGLE));
    if (g_aimLines && now >= st.nextBeam)
    {
        st.nextBeam = now + 0.2f;
        TraceResult tr;
        V3 end = eye + Forward(va.x + punch.x, va.y + punch.y) * 4096.0f;
        Trace(eye, end, bot, 0, tr);
        V3 hit = eye + (end - eye) * tr.flFraction;
        bool firing = (buttons & IN_ATTACK) != 0;
        // red: firing, green: has a target, white: no target
        Beam(eye, hit, firing ? 255 : st.target ? 40 : 200, firing ? 40 : st.target ? 255 : 200, firing ? 40 : st.target ? 40 : 200, 2);
        if (st.target) // yellow: from the bot to the point it wants to hit
            Beam(eye, AimPoint(st.target), 255, 220, 0, 2);
    }
    if (!cfg.debug || now < st.nextDebug)
        return;
    st.nextDebug = now + 1.0f;
    float dView = 0, dSent = 0;
    std::string view = LookingAt(bot, eye, va.x + punch.x, va.y + punch.y, &dView);
    std::string want = LookingAt(bot, eye, sent[0] + punch.x, sent[1] + punch.y, &dSent);
    const char* name = String(F<int>(v, EV_NETNAME));
    DLog("bot %d '%s' team %d hp %.0f weapon %s | driven %d order %d | stock (%.1f %.1f) sent (%.1f %.1f) v_angle (%.1f %.1f) "
         "punch (%.1f %.1f) fixangle %d | buttons 0x%x%s",
         st.slot, name ? name : "?", TeamOf(bot), F<float>(v, EV_HEALTH), Str(F<int>(v, EV_WEAPONMODEL)), st.driven,
         (int)st.order, st.stockPitch, st.stockYaw, sent[0], sent[1], va.x, va.y, punch.x, punch.y, F<int>(v, 0xb0),
         buttons, (buttons & IN_ATTACK) ? " ATTACK" : "");
    DLog("    view line hits (%.0f u): %s", dView, view.c_str());
    if (fabsf(AngleDiff(va.y, sent[1])) > 0.5f || fabsf(va.x - sent[0]) > 0.5f)
        DLog("    sent line hits (%.0f u): %s", dSent, want.c_str());
    if (st.target)
        DLog("    target (%.0f u, visible %d): %s", Len(AimPoint(st.target) - eye), CanSee(bot, eye, st.target),
             Describe(st.target).c_str());
    else if (st.threat)
        DLog("    threat, not visible (%.0f u): %s", Len(Center(st.threat) - eye), Describe(st.threat).c_str());
}

// every few seconds: what the human looks at, and every entity that can take damage around them
static float g_nextCensus = 0;
static std::string g_lastHumanLook;

static void DebugCensus(void* anyBot)
{
    float now = Now();
    if (!cfg.debug)
        return;
    // 10 times a second at most, whichever bot moves: it ran on every bot's move (a search over every entity of the
    // map, a trace and a long text each time). With 31 bots in Soccer that was ~650 times a second and most of
    // botassist's time (200-300 ms a second, the frame drops reported 2026-11-28)
    static float nextLook = 0;
    if (now < nextLook && now >= nextLook - 1.0f)
        return;
    nextLook = now + 0.1f;
    void* human = FindLeader(Origin(anyBot));
    if (!human)
        return;
    unsigned char* hv = Vars(human);
    V3 eye = Eye(human);
    V3 va = Vec((float*)(hv + EV_VANGLE));
    float d = 0;
    std::string look = LookingAt(human, eye, va.x, va.y, &d);
    if (look != g_lastHumanLook)
    {
        g_lastHumanLook = look;
        DLog("YOU look at (%.0f u): %s", d, look.c_str());
    }
    if (now < g_nextCensus && now >= g_nextCensus - 10.0f)
        return;
    g_nextCensus = now + 5.0f;
    struct Item
    {
        float dist;
        void* e;
    };
    std::vector<Item> items;
    ForEntitiesNear(eye, 1500.0f, [&](void* e) {
        if (e == human)
            return;
        unsigned char* v = Vars(e);
        const char* cls = Str(F<int>(v, EV_CLASSNAME));
        int flags = F<int>(v, EV_FLAGS);
        bool interesting = F<float>(v, EV_TAKEDAMAGE) != 0.0f || (flags & (FL_MONSTER | FL_CLIENT)) ||
                           strstr(cls, "break") || strstr(cls, "monster") || strstr(cls, "npc") || strstr(cls, "zombie");
        if (interesting)
            items.push_back({ Len(Center(e) - eye), e });
    });
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.dist < b.dist; });
    DLog("CENSUS around you (%s, %d entities that can take damage within 1500 u):", g_nav.map.c_str(), (int)items.size());
    int n = 0;
    for (auto& it : items)
    {
        if (n++ >= 20)
            break;
        TraceResult tr;
        bool visible = Trace(eye, Center(it.e), human, 0, tr) || tr.pHit == it.e;
        DLog("    %5.0f u %s %s", it.dist, visible ? "VISIBLE" : "hidden ", Describe(it.e).c_str());
    }
}

// ---------------------------------------------------------------- bot manager
// CSOZBBotManager (and its voxel variant) add bots through vfunc 2, AddBot(team): 0 T, 1 CT, 2 by bot_join_team
// / balance ("bot_add_t" passes 0, "bot_add_ct" 1, "bot_add" 2). In the co-op modes the T spawns are outside the
// map: terrorists are refused, automatic ones join CT.
static const DWORD MP_ZBBOTMGR_VTABLES[] = { 0x11991964, 0x119400e8 };
static const DWORD MP_ZBBOTMGR_ADDBOT = 0x1155cc20;
typedef int(__fastcall* AddBotFn)(void* self, void* edx, int team);
static AddBotFn g_AddBot;

// The game fills rooms with bots on its own (bot quota per team: 4 + 5 by default, even with no AI players in
// the room). Bots are added only for the room's AI players: per team, as many as the room has. team: 0 T, 1 CT,
// 2 any; returns the team to add (0/1) or -1 to refuse.
static const int MODE_ZOMBIE_GIANT = 30; // Zombie Giant: see HookZombieGiant
static void MarkZgPlayers();
static int g_consoleBotAdd = 0; // inside "bot_add" / "bot_add_t" / "bot_add_ct" typed in the console
static int g_consoleBotKick = 0; // inside "bot_kick" typed in the console
// Inside a player's "DSBot" command (HookedClientCommand). Hide-Out's (modes 41, 48, 55) V menu, Set route > Call bot,
// sends "DSBot Add <route 1-3> <zombie>"; mp.dll's handler (0x10746760) asks the bot manager for a bot, CCSBotManager
// vfunc 0x8 (0x11306ac0) = BotAddCommand(0, 0), and when it gets none it stops without a word (0x1074686d). The room's
// AI players are 0 there, so this quota refused every one: no zombie ever came (issue #27). The player asked for it.
static int g_playerBotCall = 0;
static thread_local int g_trainingMenuSpawn = 0;

static void FixUnionZombieRows(); // modes/zombie_union.inl
static int ZWarSide(); // modes/zombie_war.inl
static int RoomBotQuota(int team, const char* which)
{
    if (!cfg.enabled)
        return team;
    if (g_consoleBotAdd)
    {
        if (CoopOneTeam())
        {
            const char* cur = g_CVarGetString("bot_max_human_team");
            RaiseHumanTeamCap((cur ? atoi(cur) : 0) + 1);
        }
        Log("console bot_add (%s, team %d): added past the room's AI players", which, team);
        return team;
    }
    if (g_playerBotCall || g_trainingMenuSpawn)
    {
        Log("a player called a bot (Hide-Out's Call bot, %s, team %d): added past the room's AI players", which, team);
        return team;
    }
    if (PtnCreatingPartner())
    {
        Log("the game adds a player's partner (%s, team %d)", which, team);
        return team;
    }
    LoadNav();
    if (HideoutRefusesBot(which) || TxRefusesBot(which))
        return -1;
    UpdateMatchBots();
    FixUnionZombieRows(); // modes/zombie_union.inl: before a bot spawns as a zombie class the table lacks
    if (g_matchFetch != 2 || !g_matchKnown)
        return team; // server not reachable: the game decides
    MarkZgPlayers();
    // Zombie Conquest and Zombie War merge the lobby's teams: the room lists its AI players on the host's side, while the
    // game asks for bots on both sides to balance them (T are the zombies). The list only says how many: each bot joins
    // the side asked for (RoomBotOf takes any free AI player), the emptier one when the game doesn't say.
    // (Partner: PtnWatch asks for each side itself)
    if (GameMode() == MODE_ZCON || ZWarMode(GameMode()) || GameMode() == MODE_SS || GameMode() == MODE_PTN ||
        GameMode() == MODE_BEAST || GameMode() == MODE_ITEM || GameMode() == 46 || GameMode() == 47)
    {
        int total = 0;
        EnterCriticalSection(&g_matchLock);
        for (auto& m : g_matchBots)
            if (!m.fakePlayer && !m.gone)
                total++;
        LeaveCriticalSection(&g_matchLock);
        if (g_matchAdded[1] + g_matchAdded[2] >= total)
            return -1;
        // (Super Soldier keeps asking for CT while the list lasts: there the sides are simply kept even)
        // (Beast and Item Battle too: their bot manager asks for each side, and the room's list has them all on one)
        // (Zombie Touchdown, 46/47: its "Bot" command asks for both sides until each has half the room)
        bool even = GameMode() == MODE_SS || GameMode() == MODE_BEAST || GameMode() == MODE_ITEM || GameMode() == 46 ||
                    GameMode() == 47;
        int t = !even && team == 0 ? 1 : !even && team == 1 ? 2 : g_matchAdded[1] <= g_matchAdded[2] ? 1 : 2;
        if (ZWarMode(GameMode()) || GameMode() == MODE_ZCON)
            t = ZWarSide(); // (it asks for half of a full room on one side first: 8 against 2 with 10 players in a room for 16; 6 against 4 in Conquest)
        g_matchAdded[t]++;
        Log("the game adds a bot (%s): %s, %d T and %d CT of %d", which, t == 1 ? "T (zombies)" : "CT (humans)",
            g_matchAdded[1], g_matchAdded[2], total);
        return t == 1 ? 0 : 1;
    }
    int want[3] = { 0, 0, 0 };
    EnterCriticalSection(&g_matchLock);
    for (auto& m : g_matchBots)
        if (!m.fakePlayer && !m.gone)
            want[m.team == 1 ? 1 : 2]++;
    LeaveCriticalSection(&g_matchLock);
    // Manhunt starts when everyone in the room is in (humans on CT, the zombie is drawn from them); the game asks
    // for its bots as terrorists to balance the teams
    bool oneTeam = GameMode() == MODE_ZOMBIE_GIANT || GameMode() == MODE_ZHE || GameMode() == 49 /* Prop Hunt: it picks the hiders itself */ || HumansStartMode();
    if (CoopOneTeam() || oneTeam)
    {
        want[2] += want[1]; // co-op, Zombie Giant (the giant comes from the CT players), Manhunt: everyone on CT
        want[1] = 0;
    }
    if (CoopOneTeam() && team == 0)
        team = 2; // Zombie Disaster Zone asks for its bots as terrorists: they join CT like the others
    if (oneTeam)
        team = 1; // Zombie Giant's soldier bots, Manhunt's players, the zombie modes' humans: the room's AI players
    // team index 0 (T) -> 1, 1 (CT) -> 2
    int t = team == 0 ? 1 : team == 1 ? 2 : (want[2] - g_matchAdded[2] >= want[1] - g_matchAdded[1] ? 2 : 1);
    for (int i : { 0, t })
        if (!g_matchAsked[i])
            g_matchAsked[i] = GetTickCount() | 1;
    // Battle Rush: past the room's AI players, up to 3 of the game's filler bots per side (modes/battle_rush.inl)
    if (GameMode() == MODE_BR && g_matchAdded[t] >= want[t] && (team == 0 || team == 1) && BrAddFiller(t))
        want[t]++;
    if (g_matchAdded[t] >= want[t])
    {
        int other = t == 1 ? 2 : 1;
        if (team == 2 && g_matchAdded[other] < want[other])
            t = other;
        // (Team Deathmatch asks for CT until its half of the room is full, and only then for T: with fewer AI players than
        // places every terrorist joined CT. So the other side's turn comes first; one it hasn't had in 3 s isn't coming.)
        else if ((team == 0 || team == 1) && g_matchAdded[other] < want[other] &&
                 (g_matchAsked[other] || (int)(GetTickCount() - g_matchAsked[0]) > 3000)) // (signed: "| 1" may be a millisecond ahead)
        {
            // The room put more AI players on one side than the match lets in (Metal Arena, 2026-12-11: 8 Blue AI players
            // and the host on Blue, 7 Red: the game filled Blue up to 8 with the host, then asked for Red bots to even the
            // teams, all refused, so one AI player never came in): the other side's leftover one joins the side the game
            // asks for (RoomBotOf takes any free AI player when none of that side is left).
            g_matchAdded[other]++;
            Log("the game adds a bot (%s): %s, past the room's %d there: one of the other side's AI players (%d of %d)", which,
                t == 1 ? "T" : "CT", want[t], g_matchAdded[other], want[other]);
            return t == 1 ? 0 : 1;
        }
        else
        {
            static int reports = 0, reportLevel = -1;
            if (reportLevel != g_nav.level)
                reportLevel = g_nav.level, reports = 0;
            if (reports++ < 10)
                Log("the game asked for a bot (%s, team %d) beyond the room's AI players (%d T, %d CT): refused", which,
                    team, want[1], want[2]);
            return -1;
        }
    }
    g_matchAdded[t]++;
    if (CoopOneTeam() || oneTeam)
        RaiseHumanTeamCap(want[2]); // (before the bot is in: the bot manager would kick it on its next check)
    Log("the game adds a bot (%s): %s %d of %d", which, t == 1 ? "T" : "CT", g_matchAdded[t], want[t]);
    return t == 1 ? 0 : 1;
}

// Native DSBot Add handlers check lane 1..3 and reject occupied lanes,
// then call old BotManager::AddBot through its vtable. Its wrapper at
// 0x11306ac0 is also used by unrelated code. Admit only these native menu
// return sites (0x1074686b, 0x1083187b), scoped to the original call. Automatic
// fill calls at 0x11307851/0x113091e8 and later frames get no exemption.
static bool HideoutRange();
static AddBotFn g_trainingAddTrampoline;

static bool TrainingMenuSpawnCaller(DWORD caller)
{
    return caller == 0x1074686b || caller == 0x1083187b;
}

static int __fastcall HookedTrainingAddBot(void* self, void* edx, int team)
{
    bool menu = HideoutRange() &&
                TrainingMenuSpawnCaller((DWORD)_ReturnAddress() - g_mpDelta);
    if (!menu)
        return g_trainingAddTrampoline(self, edx, team);
    g_trainingMenuSpawn++;
    __try
    {
        return g_trainingAddTrampoline(self, edx, team);
    }
    __finally
    {
        g_trainingMenuSpawn--;
    }
}

static int g_creatingBot = 0; // inside the game's AddBot

static void BotNotMade(const int before[3]); // bot_seats.inl

static int __fastcall HookedAddBot(void* self, void* edx, int team)
{
    int before[3];
    memcpy(before, g_matchAdded, sizeof(before));
    team = RoomBotQuota(team, "new manager");
    if (team < 0)
        return 0;
    if (cfg.enabled && cfg.sameTeam && CoopOneTeam())
    {
        static int reports = 0;
        if (team == 0)
        {
            if (reports++ < 10)
                Log("co-op mode: the game asked for a terrorist bot, refused");
            return 0;
        }
        if (team == 2)
            team = 1;
    }
    g_creatingBot++;
    int r = g_AddBot(self, edx, team);
    g_creatingBot--;
    if (!r && memcmp(before, g_matchAdded, sizeof(before)))
        BotNotMade(before);
    return r;
}

static bool Readable(const void* p, size_t n);

static const DWORD MP_BOTADDCOMMAND = 0x11306ae0;
typedef int (*BotAddCommandFn)(int team, int fromConsole);
static BotAddCommandFn g_BotAddCommandTrampoline;

static int HookedBotAddCommand(int team, int fromConsole)
{
    int before[3];
    memcpy(before, g_matchAdded, sizeof(before));
    team = RoomBotQuota(team, "old manager");
    if (team < 0)
        return 0;
    if (cfg.enabled && cfg.sameTeam && CoopOneTeam())
    {
        static int reports = 0;
        if (team == 0)
        {
            if (reports++ < 10)
                Log("co-op mode: the game asked for a terrorist bot (old manager), refused");
            return 0;
        }
        if (team == 2)
            team = 1;
    }
    g_creatingBot++;
    int r = g_BotAddCommandTrampoline(team, fromConsole);
    g_creatingBot--;
    if (!r && memcmp(before, g_matchAdded, sizeof(before)))
        BotNotMade(before);
    return r;
}

// push ebp; mov ebp, esp; push ecx; cmp byte ptr [abs32], 0 (11 bytes) run from a trampoline
static void DetourBotAddCommand(DWORD delta)
{
    unsigned char* fn = (unsigned char*)(MP_BOTADDCOMMAND + delta);
    if (!Readable(fn, 11) || fn[0] == 0xe9)
        return;
    static const unsigned char expect[] = { 0x55, 0x8b, 0xec, 0x51, 0x80, 0x3d };
    if (memcmp(fn, expect, sizeof(expect)) || fn[10] != 0x00)
    {
        Log("BotAddCommand has unexpected code: not hooked");
        return;
    }
    unsigned char* tramp = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp)
        return;
    memcpy(tramp, fn, 11);
    tramp[11] = 0xe9;
    *(int*)(tramp + 12) = (int)((fn + 11) - (tramp + 16));
    g_BotAddCommandTrampoline = (BotAddCommandFn)tramp;
    DWORD old;
    VirtualProtect(fn, 11, PAGE_EXECUTE_READWRITE, &old);
    unsigned char patch[11] = { 0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 };
    *(int*)(patch + 1) = (int)((unsigned char*)HookedBotAddCommand - (fn + 5));
    memcpy(fn, patch, 11);
    VirtualProtect(fn, 11, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 11);
    Log("old bot manager hooked too");
}

// The game's bots never send "joinclass": the bot manager picks their character while creating them with a direct
// call to HandleMenu_ChooseAppearance(player, class) (0x113f2cb0, cdecl; old manager call site 0x11306a3f, class =
// the bot profile's skin). Humans only reach it through "joinclass" while the class menu is open (m_iMenu +0xe10
// == 3; otherwise the command is refused, so a joinclass sent to a bot in game does nothing). A bot being created
// gets its room AI player's character there. Other callers (zombie infection, mode changes) are left alone.
static const DWORD MP_CHOOSEAPPEARANCE = 0x113f2cb0, MP_CHOOSEAPPEARANCE_BOTSITE = 0x11306a44;
typedef int (*ChooseAppearanceFn)(void* player, int cls);
static ChooseAppearanceFn g_ChooseAppearanceTrampoline;

static int RoomAppearance(void* player, int cls, bool creating)
{
    __try
    {
        if (!cfg.enabled || !creating || !player)
            return cls;
        unsigned char* pev = *(unsigned char**)((unsigned char*)player + 8);
        if (!pev || !(F<int>(pev, EV_FLAGS) & FL_FAKECLIENT))
            return cls;
        void* edict = *(void**)(pev + EV_CONTAINING_ENTITY);
        if (!edict)
            return cls;
        if (g_edictToVars < 0)
        {
            g_edictToVars = (int)(pev - (unsigned char*)edict);
            Log("edict_t -> entvars_t offset: 0x%x (from a new bot)", g_edictToVars);
        }
        int id = BotCharacter(edict, *(int*)((unsigned char*)player + PLAYER_TEAM));
        return id > 0 ? id : cls;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return cls;
    }
}

static int HookedChooseAppearance(void* player, int cls)
{
    bool creating = g_creatingBot > 0 || (DWORD)_ReturnAddress() == MP_CHOOSEAPPEARANCE_BOTSITE + g_mpDelta;
    int asked = RoomAppearance(player, cls, creating);
    int r = g_ChooseAppearanceTrampoline(player, asked);
    if (creating && asked != cls && player)
    {
        // what the game made of it: +0xcd4 / +0x1fb8 the class item, +0x2156 the class index, +0x2155 set when it
        // fell back to the team's default character (an id the class manager didn't know)
        unsigned char* p = (unsigned char*)player;
        Log("bot appearance: profile skin %d -> asked %d; game stored %d, class index %d, default flag %d", cls, asked,
            *(int*)(p + 0xcd4), *(unsigned short*)(p + 0x2156), p[0x2155]);
    }
    return r;
}

// push ebp; mov ebp, esp; sub esp, 8 (6 bytes) run from a trampoline
static void DetourChooseAppearance(DWORD delta)
{
    unsigned char* fn = (unsigned char*)(MP_CHOOSEAPPEARANCE + delta);
    if (!Readable(fn, 6) || fn[0] == 0xe9)
        return;
    static const unsigned char expect[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x08 };
    if (memcmp(fn, expect, sizeof(expect)))
    {
        Log("HandleMenu_ChooseAppearance has unexpected code: room characters off");
        return;
    }
    unsigned char* tramp = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp)
        return;
    memcpy(tramp, fn, 6);
    tramp[6] = 0xe9;
    *(int*)(tramp + 7) = (int)((fn + 6) - (tramp + 11));
    g_ChooseAppearanceTrampoline = (ChooseAppearanceFn)tramp;
    DWORD old;
    VirtualProtect(fn, 6, PAGE_EXECUTE_READWRITE, &old);
    unsigned char patch[6] = { 0xe9, 0, 0, 0, 0, 0x90 };
    *(int*)(patch + 1) = (int)((unsigned char*)HookedChooseAppearance - (fn + 5));
    memcpy(fn, patch, 6);
    VirtualProtect(fn, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 6);
    Log("bot characters hooked: new bots join as their room AI player's character");
}

// redirects a function's first len bytes (whole instructions, no relative jumps) to hook; returns a trampoline that
// runs them and goes on with the rest (the original)
static void* DetourCdecl(unsigned char* fn, int len, void* hook)
{
    unsigned char* tramp = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp)
        return nullptr;
    memcpy(tramp, fn, len);
    tramp[len] = 0xe9;
    *(int*)(tramp + len + 1) = (int)((fn + len) - (tramp + len + 5));
    DWORD old;
    VirtualProtect(fn, len, PAGE_EXECUTE_READWRITE, &old);
    fn[0] = 0xe9;
    *(int*)(fn + 1) = (int)((unsigned char*)hook - (fn + 5));
    for (int i = 5; i < len; i++)
        fn[i] = 0x90;
    VirtualProtect(fn, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, len);
    return tramp;
}

#include "weapon_parts.inl" // weapon parts' strength by weapon quality

#include "modes/zombie_giant.inl"

#include "modes/manhunt.inl"


// ---------------------------------------------------------------- table overrides
// The games' data tables (Zombie Scenario's maps/ZBS_*_<map>, resource/...) are CSV files encrypted with TEA (.cso).
// mp.dll asks for them through 0x1146cb10(table, name, encrypted); all of them end in hw.dll's .cso loader 0x027583e0
// (thiscall table, "<name>.cso", returns rows && columns): it reads the file, decrypts it (0x02758c80, the only other
// caller is unrelated) and hands the text to the CSV parser 0x02758ba0 (thiscall table, text, size). botassist
// detours that loader: a file botassist_tables/<name>.csv next to botassist.asi goes to the parser instead.
// Zombie Disaster Zone's waves come from there (tables/maps/ZBS_WAVE_zsrift_splinter.csv, gen_zsrift_waves.py).
static const DWORD HW_LOADCSO = 0x027583e0, HW_PARSETABLE = 0x02758ba0, HW_BASE = 0x1d00000;
typedef bool(__thiscall* LoadCsoFn)(void* table, const char* file);
typedef void(__thiscall* ParseTableFn)(void* table, const char* text, int size);
static LoadCsoFn g_LoadCsoTramp;

// botassist_tables\<name> next to botassist.asi, read whole
static bool ReadOverride(const char* name, std::string& text)
{
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%sbotassist_tables\\%s", g_dir, name);
    for (char* c = path; *c; c++)
        if (*c == '/')
            *c = '\\';
    FILE* f = fopen(path, "rb");
    if (!f)
        return false;
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;)
        text.append(buf, n);
    fclose(f);
    return !text.empty();
}

static bool LoadTableOverride(void* table, const char* file)
{
    size_t len = file ? strlen(file) : 0;
    if (len < 5 || (_stricmp(file + len - 4, ".cso") && _stricmp(file + len - 4, ".csv")))
        return false;
    std::string raw, text;
    if (!ReadOverride((std::string(file, len - 4) + ".csv").c_str(), raw))
        return false;
    // the parser splits rows on "\r\n" only (the game's tables have them; a file with bare "\n" became one column of
    // 2535 cells and the rift spawned nothing)
    for (size_t i = 0; i < raw.size(); i++)
    {
        if (raw[i] == '\n' && (i == 0 || raw[i - 1] != '\r'))
            text += '\r';
        text += raw[i];
    }
    ((DWORD*)table)[2] = ((DWORD*)table)[3] = 0; // rows, columns: what the .cso loader clears first
    ((ParseTableFn)(g_hwLo + HW_PARSETABLE - HW_BASE))(table, text.c_str(), (int)text.size());
    Log("table %s: loaded from botassist_tables (%lu rows, %lu columns)", file, ((DWORD*)table)[2], ((DWORD*)table)[3]);
    return true;
}

static bool __fastcall HookedLoadCso(void* table, void*, const char* file)
{
    if (LoadTableOverride(table, file))
        return ((DWORD*)table)[2] && ((DWORD*)table)[3];
    return g_LoadCsoTramp(table, file);
}

// the same loader for plain .csv tables (All Star's AllStar_Status-Dedi.csv, which the game never shipped)
static const DWORD HW_LOADCSV = 0x027584f0;
static LoadCsoFn g_LoadCsvTramp;
static bool __fastcall HookedLoadCsv(void* table, void*, const char* file)
{
    if (LoadTableOverride(table, file))
        return ((DWORD*)table)[2] && ((DWORD*)table)[3];
    return g_LoadCsvTramp(table, file);
}

static void InstallTableOverrides()
{
    if (g_LoadCsoTramp)
        return; // hw.dll stays loaded across matches
    if (!g_hwLo)
        ModuleRange("hw.dll", g_hwLo, g_hwHi);
    unsigned char* csv = (unsigned char*)(g_hwLo + HW_LOADCSV - HW_BASE);
    static const unsigned char csvCode[] = { 0x55, 0x8b, 0xec, 0x53, 0x56, 0x8b, 0xf1 };
    if (g_hwLo && Readable(csv, sizeof(csvCode)) && !memcmp(csv, csvCode, sizeof(csvCode)))
        g_LoadCsvTramp = (LoadCsoFn)DetourCdecl(csv, sizeof(csvCode), (void*)HookedLoadCsv);
    Log("table overrides for .csv: %s", g_LoadCsvTramp ? "on" : "NOT hooked (unexpected code)");
    unsigned char* fn = (unsigned char*)(g_hwLo + HW_LOADCSO - HW_BASE);
    unsigned char* parse = (unsigned char*)(g_hwLo + HW_PARSETABLE - HW_BASE);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x51, 0x53, 0x8b, 0xd9 };
    static const unsigned char parseCode[] = { 0x55, 0x8b, 0xec, 0x56, 0x57, 0x8b, 0x7d, 0x0c, 0x8b, 0xf1 };
    if (g_hwLo && Readable(fn, sizeof(code)) && !memcmp(fn, code, sizeof(code)) && Readable(parse, sizeof(parseCode)) &&
        !memcmp(parse, parseCode, sizeof(parseCode)))
        g_LoadCsoTramp = (LoadCsoFn)DetourCdecl(fn, sizeof(code), (void*)HookedLoadCso);
    Log("table overrides: %s", g_LoadCsoTramp ? "botassist_tables\\<table>.csv replaces the game's table" : "NOT hooked (unexpected code)");
}

#include "amxx.inl" // AMX Mod X, when asked for

// Plain data files the game reads whole through SharedDataMgr (hw.dll vtable 0x2c05d3c) vfunc 0x4c8 (0x025b3c70,
// stdcall: std::string path, std::string out: open, size, read into out). Zombie Disaster Zone's random events come
// from maps/ZBS_ENC_<map>_dedi.json that way (mp.dll 0x107633d0), a file Nexon kept on its dedicated servers: without
// it the mode has no hazards, special zombies or modifiers. botassist_tables\<path> is read instead when it exists
// (tables/maps/ZBS_ENC_zsrift_splinter_dedi.json). The output string grows with the game's own append (0x01ea1d30,
// thiscall string, count, char), as the original does, so its memory stays the game's.
struct MsvcString
{
    union
    {
        char buf[16];
        char* ptr;
    };
    unsigned size, capacity;
    char* data() { return capacity > 15 ? ptr : buf; }
};
static const DWORD HW_SHAREDDATA_VT = 0x2c05d3c, HW_READPLAIN = 0x025b3c70, HW_STRING_APPEND = 0x01ea1d30;
typedef void(__stdcall* ReadPlainFn)(MsvcString* path, MsvcString* out);
typedef void(__thiscall* StringAppendFn)(MsvcString* s, unsigned count, char ch);
static ReadPlainFn g_ReadPlain;

static void __stdcall HookedReadPlain(MsvcString* path, MsvcString* out)
{
    std::string text;
    if (path && out && ReadOverride(path->data(), text))
    {
        if (out->size < text.size())
            ((StringAppendFn)(g_hwLo + HW_STRING_APPEND - HW_BASE))(out, (unsigned)text.size() - out->size, 0);
        else
            out->size = (unsigned)text.size();
        memcpy(out->data(), text.data(), text.size());
        out->data()[text.size()] = 0;
        Log("file %s: read from botassist_tables (%u bytes)", path->data(), (unsigned)text.size());
        return;
    }
    g_ReadPlain(path, out);
}

static void InstallFileOverrides()
{
    if (g_ReadPlain || !g_hwLo)
        return;
    void** slot = (void**)(g_hwLo + HW_SHAREDDATA_VT - HW_BASE + 0x4c8);
    static const unsigned char append[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x10, 0x53, 0x8b, 0x5d, 0x08 };
    unsigned char* app = (unsigned char*)(g_hwLo + HW_STRING_APPEND - HW_BASE);
    if (Readable(slot, 4) && *slot == (void*)(g_hwLo + HW_READPLAIN - HW_BASE) && Readable(app, sizeof(append)) &&
        !memcmp(app, append, sizeof(append)))
    {
        g_ReadPlain = (ReadPlainFn)*slot;
        PatchSlot(slot, (void*)HookedReadPlain);
    }
    Log("file overrides: %s", g_ReadPlain ? "botassist_tables\\<file> replaces the game's plain data files" : "NOT hooked (unexpected code)");
}

// The zombie class skills' values (every zombie mode): hw.dll's ZombieSkillTable (SharedDataMgr at 0x3f25310, +0x1778,
// vtable 0x2c21ac4: a std::map keyed by mode, evolution level and round) is filled by its vfunc 1 (0x26af410) from 32
// files resource/zombi/ZombieSkillProperty_Dedi/ZombieSkillProperty_<skill>.csv, but only on a dedicated server
// (byte 0x3f26248). Offline it stayed empty: "useitem zb_skill0" found no row and did nothing (no zombie could use its
// skill) and the skills that read their row every frame without checking crashed the game (Stamper, Banshee, Flying
// zombie: mp+0xa28d63, mp+0x94791a). botassist runs the loader past that check (0x26af420) once the file overrides
// are on; the files come from botassist_tables (gen_zombie_skills.py). A missing column throws a C++ exception.
static const DWORD HW_SHAREDDATA = 0x3f25310, HW_ZBSKILL_TABLE_VT = 0x2c21ac4, HW_ZBSKILL_LOAD = 0x26af420;
static unsigned g_zbSkillRows;

static void LoadZombieSkillTable()
{
    static bool tried = false;
    if (tried || !g_hwLo || !g_ReadPlain)
        return;
    unsigned char* mgr = nullptr;
    unsigned char* table = nullptr;
    unsigned char* load = (unsigned char*)(g_hwLo + HW_ZBSKILL_LOAD - HW_BASE);
    static const unsigned char code[] = { 0x53, 0x56, 0x8b, 0xd9, 0x8b, 0x73, 0x04 }; // push ebx; push esi; mov ebx,ecx..
    __try
    {
        mgr = *(unsigned char**)(g_hwLo + HW_SHAREDDATA - HW_BASE);
        if (mgr)
            table = mgr + 0x1778;
        if (!table || *(DWORD*)table != g_hwLo + HW_ZBSKILL_TABLE_VT - HW_BASE || memcmp(load, code, sizeof(code)))
        {
            Log("zombie skill table: %s", mgr ? "NOT loaded (unexpected code)" : "not created yet");
            tried = mgr != nullptr;
            return;
        }
        tried = true;
        g_zbSkillRows = *(unsigned*)(table + 8);
        if (!g_zbSkillRows)
        {
            ((void(__thiscall*)(void*))load)(table);
            g_zbSkillRows = *(unsigned*)(table + 8);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Log("zombie skill table: exception 0x%08lX while loading (a file with a missing column?)", GetExceptionCode());
        g_zbSkillRows = table ? *(unsigned*)(table + 8) : 0;
        return;
    }
    Log("zombie skill table: %u rows%s", g_zbSkillRows,
        g_zbSkillRows ? "" : " - zombie skills won't work (botassist_tables\\resource\\zombi\\ZombieSkillProperty_Dedi missing?)");
}

// How many random events a Zombie Disaster Zone round gets (0x10769630): rift level / a tweakable value (a vector of
// floats at 0x11e438f8, 32 from mp.dll's static init 0x1004f7f0, no callback), at most 10, the remainder a chance of
// one more. 32 was made for rift levels up to 100; ZSRiftEventDivisor replaces it.
static const DWORD MP_ZSRIFT_EVENT_DIVISOR = 0x11e438f8;
static void SetZsrEventDivisor(DWORD delta)
{
    float** vec = (float**)(MP_ZSRIFT_EVENT_DIVISOR + delta);
    bool ok = cfg.zsrEventDivisor > 0 && Readable(vec, 8) && vec[0] && vec[1] > vec[0] && Readable(vec[0], 4) &&
              *vec[0] == 32.0f;
    if (ok)
        *vec[0] = cfg.zsrEventDivisor;
    Log("ZSRift: events per round = rift level / %.1f%s", ok ? cfg.zsrEventDivisor : 32.0f, ok ? "" : " (game's value kept)");
}

// How much stronger Zombie Disaster Zone's monsters get with the rift level. mp.dll's monster setup (0x11360de0)
// multiplies a monster's attack, health, armour and speed by 1 + rate * (level - 1) ^ 1.85, with its kind's rates from
// resource/ZSRift/ZSRIFT_Monster (hw SharedDataMgr vfunc 0x8ac(type) -> float attack, health, armor, speed; type 0 the
// common zombies, 1 and 2 the special ones, 3 the bosses). The room's difficulty tooltip (GameUI 0x105b4c50) shows the
// same formula for types 0 and 3: +325% attack and +2321% health at level 20. botassist makes the growth linear (the
// 1.85, read only there: mp 0x11945470, GameUI 0x1096ff50, becomes ZSRiftLevelExponent) and hands out the ini's
// attack and health rates (percent per level); armour and speed keep the game's rates.
static const DWORD HW_SDM_MONSTER_RATES = 0x2590e20, MP_ZSRIFT_EXPONENT = 0x11945470, GAMEUI_ZSRIFT_EXPONENT = 0x1096ff50;
typedef float*(__thiscall* MonsterRatesFn)(void* sdm, unsigned type);
static MonsterRatesFn g_MonsterRates;

static float* __fastcall HookedMonsterRates(void* sdm, void*, unsigned type)
{
    float* r = g_MonsterRates(sdm, type);
    if (r && type <= 3)
    {
        float attack = type == 3 ? cfg.zsrBossAttack : cfg.zsrMonsterAttack;
        float health = type == 3 ? cfg.zsrBossHealth : cfg.zsrMonsterHealth;
        if (attack >= 0)
            r[0] = attack / 100;
        if (health >= 0)
            r[1] = health / 100;
    }
    return r;
}

static void InstallZsrMonsterRates()
{
    if (g_MonsterRates)
        return; // hw.dll stays loaded
    if (!g_hwLo)
        ModuleRange("hw.dll", g_hwLo, g_hwHi);
    void** slot = (void**)(g_hwLo + HW_SHAREDDATA_VT - HW_BASE + 0x8ac);
    if (g_hwLo && Readable(slot, 4) && *slot == (void*)(g_hwLo + HW_SDM_MONSTER_RATES - HW_BASE))
    {
        g_MonsterRates = (MonsterRatesFn)*slot;
        PatchSlot(slot, (void*)HookedMonsterRates);
    }
    Log("ZSRift: monster bonus per level: attack %.1f%%, health %.1f%%, boss attack %.1f%%, boss health %.1f%%%s",
        cfg.zsrMonsterAttack, cfg.zsrMonsterHealth, cfg.zsrBossAttack, cfg.zsrBossHealth,
        g_MonsterRates ? "" : " NOT set (unexpected code)");
}

static void SetZsrExponent(double* c, const char* where)
{
    bool ok = cfg.zsrExponent > 0 && Readable(c, 8) && (*c == 1.85 || *c == (double)cfg.zsrExponent);
    if (ok)
    {
        DWORD old;
        VirtualProtect(c, 8, PAGE_READWRITE, &old);
        *c = cfg.zsrExponent;
        VirtualProtect(c, 8, old, &old);
    }
    Log("ZSRift: %s: monster bonus = rate * (level - 1) ^ %.2f%s", where, ok ? cfg.zsrExponent : 1.85,
        ok ? "" : " (game's value kept)");
}

// The room panel redraws itself (GameUI 0x105b4c50, the difficulty tooltip with the monsters' bonuses too) after a
// room settings change only when the changed options include bit 59: 0x105bcd10 ands them with the mask at 0x10aff218
// (movups xmm1, [mask] at 0x105bcd2b). The bits are the server's room setting flags (low, lowMid, highMid, high), so a
// new rift level (lowMid ZSDIFFICULTY, bit 45) left the tooltip on the level the room was made with. botassist points
// the instruction at its own mask with bit 45 added.
static const DWORD GAMEUI_REDRAW_MASK_LOAD = 0x105bcd2b, GAMEUI_REDRAW_MASK = 0x10aff218;
static DWORD g_redrawMask[4];

// Create room dialog: "Random Map" sent the wrong mode in Item Battle and the other fun modes. Which mode the dialog creates comes from the
// selected map tile (GameUI 0x10571030, thiscall dialog, flag: tile +0x14) or, when that is 0, from the selected mode tab. Fun modes' maps
// carry their mode in the tile, but the random tile has none, so the tab's mode came out (Zombie Mutant from Item Battle).
// Now a tile without a mode takes it from the other tiles of the list when they have one.
static const DWORD GAMEUI_SELECTED_MODE = 0x10571030;
typedef int(__fastcall* SelectedModeFn)(unsigned char* dialog, void* edx, char flag);
static SelectedModeFn g_SelectedModeTramp;

static int __fastcall HookedSelectedMode(unsigned char* dialog, void* edx, char flag)
{
    __try
    {
        unsigned char* grid = *(unsigned char**)(dialog + 0x1b8);
        unsigned char* first = *(unsigned char**)(grid + 0x164);
        unsigned char* last = *(unsigned char**)(grid + 0x168);
        unsigned selected = *(unsigned*)(grid + 0x170);
        unsigned count = first && last > first ? (unsigned)(last - first) / 0x50 : 0;
        if (selected < count && *(int*)(first + selected * 0x50 + 0x14) == 0)
            for (unsigned i = 0; i < count; i++)
            {
                int mode = *(int*)(first + i * 0x50 + 0x14);
                if (mode > 0)
                    return mode;
            }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    return g_SelectedModeTramp(dialog, edx, flag);
}

static void FixRandomMapMode(HMODULE gameUi)
{
    if (g_SelectedModeTramp)
        return;
    unsigned char* fn = (unsigned char*)(GAMEUI_SELECTED_MODE + ((DWORD)gameUi - 0x10000000));
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff };
    if (!Readable(fn, sizeof(code)) || memcmp(fn, code, sizeof(code)))
    {
        Log("GameUI create room dialog has unexpected code: Random Map left as it is");
        return;
    }
    g_SelectedModeTramp = (SelectedModeFn)DetourCdecl(fn, sizeof(code), (void*)HookedSelectedMode);
    Log("GameUI create room dialog: Random Map keeps a fun mode %s", g_SelectedModeTramp ? "on" : "NOT hooked");
}

static void FixRiftTooltip(HMODULE gameUi)
{
    DWORD delta = (DWORD)gameUi - 0x10000000; // GameUI.dll's preferred base
    FixRandomMapMode(gameUi);
    SetZsrExponent((double*)(GAMEUI_ZSRIFT_EXPONENT + delta), "difficulty tooltip");
    unsigned char* p = (unsigned char*)(GAMEUI_REDRAW_MASK_LOAD + delta);
    DWORD* mask = (DWORD*)(GAMEUI_REDRAW_MASK + delta);
    if (!Readable(p, 7) || p[0] != 0x0f || p[1] != 0x10 || p[2] != 0x0d || *(DWORD**)(p + 3) != mask ||
        !Readable(mask, 16))
    {
        Log("GameUI room panel has unexpected code: difficulty tooltip left as it is");
        return;
    }
    memcpy(g_redrawMask, mask, sizeof(g_redrawMask));
    g_redrawMask[1] |= 1u << (59 - 32) | 1u << (45 - 32);
    DWORD old;
    VirtualProtect(p + 3, 4, PAGE_EXECUTE_READWRITE, &old);
    *(DWORD**)(p + 3) = g_redrawMask;
    VirtualProtect(p + 3, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 7);
    Log("GameUI room panel: redrawn after a new rift level too (difficulty tooltip)");
}

// The classic crossbow (item 8977, CCrossBowCls) crashed the game on every shot: its bolt class
// ("crossbowcls_bolt", vfunc 0x344 0x10c43cc0) isn't in this mp.dll, so CBaseEntity::Create returns null and its
// attack (0x10c495a0, from CCrossbow's 0x1100de40) writes through it (mp+0xc49926). Two vtables have that slot:
// CCrossBowCls (0x1183991c, the "weapon_crossbowcls" entity) and CSimpleWpn<CCrossBowCls> (0x118391fc, what the
// item factory 0x10c43c20 makes when the weapon is bought by item id, as the bots' room loadouts do); both fire
// CCrossbow's "crossbow_bolt" (0x1100ead0) instead. Every mode.
static const DWORD MP_CROSSBOWCLS_VTABLES[] = { 0x1183991c, 0x118391fc };
static const DWORD MP_CROSSBOWCLS_BOLT = 0x10c43cc0, MP_CROSSBOW_BOLT = 0x1100ead0;
static void FixCrossbowCls(DWORD delta)
{
    int patched = 0;
    for (DWORD vt : MP_CROSSBOWCLS_VTABLES)
    {
        void** slot = (void**)(vt + delta + 0x344);
        if (Readable(slot, 4) && *slot == (void*)(MP_CROSSBOWCLS_BOLT + delta))
        {
            PatchSlot(slot, (void*)(MP_CROSSBOW_BOLT + delta));
            patched++;
        }
    }
    Log("classic crossbow: %s (%d of 2 vtables)", patched == 2 ? "fires crossbow_bolt (its own bolt class doesn't exist)"
                                                              : "NOT fully patched (unexpected code)", patched);
}

// Zombie class skills that read a per-round row (zombie modes such as Zombie 2: Mutation): FUN_10948aa0 (thiscall
// obj, player: classes 14 and 15) and FUN_10948f90 (thiscall obj, player: class 1) look up a row in a game table
// through the engine's data manager ([0x121d3cfc]() -> vfunc 0x1c8 -> vfunc 8 (table CSO match +0x4f0, the player's
// level 0x114b9ed0, round CSO +0x4cc + 1)) and use it without checking: offline the row can be missing (null), and
// picking such a class crashed the game (mp+0xa28d63, from the player's think). They are skipped while it's missing.
// The cause was the empty table itself (LoadZombieSkillTable fills it now); this stays as a fallback.
static const DWORD MP_ZB_SKILL_THINK_A = 0x10948aa0, MP_ZB_SKILL_THINK_B = 0x10948f90, MP_PLAYER_LEVEL = 0x114b9ed0,
                   MP_DATA_MANAGER = 0x121d3cfc;
typedef void(__fastcall* ZbSkillThinkFn)(void* obj, void* edx, void* player);
static ZbSkillThinkFn g_ZbSkillThinkA, g_ZbSkillThinkB;

// the row those skills read, null when the table has none (or on any fault)
static void* ZbSkillRow(void* player)
{
    __try
    {
        typedef void*(__cdecl * GetMgrFn)();
        typedef void*(__thiscall * SubFn)(void*);
        typedef void*(__thiscall * RowFn)(void*, int, int, int);
        typedef int(__thiscall * LevelFn)(void*);
        unsigned char* cso = *(unsigned char**)(MP_CSO_RULES + g_mpDelta);
        GetMgrFn getMgr = *(GetMgrFn*)(MP_DATA_MANAGER + g_mpDelta);
        if (!cso || !getMgr)
            return nullptr;
        void* mgr = getMgr();
        void* sub = mgr ? ((SubFn)(*(void***)mgr)[0x1c8 / 4])(mgr) : nullptr;
        if (!sub)
            return nullptr;
        int level = ((LevelFn)(MP_PLAYER_LEVEL + g_mpDelta))(player);
        return ((RowFn)(*(void***)sub)[8 / 4])(sub, *(int*)(cso + 0x4f0), level, *(int*)(cso + 0x4cc) + 1);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return nullptr;
    }
}

static bool ZbSkillRowMissing(void* player, int cls, const char* which)
{
    unsigned char* p = (unsigned char*)player;
    if (!p || !p[0x2166] || ZbSkillRow(player))
        return false;
    static int reports = 0;
    if (reports++ < 10)
        Log("zombie class %d skill (%s): the game table has no row for this level / round: skipped instead of crashing",
            cls, which);
    return true;
}

static void __fastcall HookedZbSkillThinkA(void* obj, void* edx, void* player)
{
    unsigned char* p = (unsigned char*)player;
    int cls = p ? (signed char)p[0x218e] : -1;
    if ((cls == 14 || cls == 15) && ZbSkillRowMissing(player, cls, "0x10948aa0"))
        return;
    g_ZbSkillThinkA(obj, edx, player);
}

static void __fastcall HookedZbSkillThinkB(void* obj, void* edx, void* player)
{
    unsigned char* p = (unsigned char*)player;
    int cls = p ? (signed char)p[0x218e] : -1;
    if (cls == 1 && ZbSkillRowMissing(player, cls, "0x10948f90"))
        return;
    g_ZbSkillThinkB(obj, edx, player);
}

static void GuardZbSkillThinks(DWORD delta)
{
    unsigned char* a = (unsigned char*)(MP_ZB_SKILL_THINK_A + delta);
    unsigned char* b = (unsigned char*)(MP_ZB_SKILL_THINK_B + delta);
    static const unsigned char codeA[] = { 0x55, 0x8b, 0xec, 0x83, 0xe4, 0xc0 };       // push ebp; mov ebp,esp; and esp,-40
    static const unsigned char codeB[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x0c };       // push ebp; mov ebp,esp; sub esp,0c
    if (Readable(a, sizeof(codeA)) && !memcmp(a, codeA, sizeof(codeA)))
        g_ZbSkillThinkA = (ZbSkillThinkFn)DetourCdecl(a, sizeof(codeA), (void*)HookedZbSkillThinkA);
    if (Readable(b, sizeof(codeB)) && !memcmp(b, codeB, sizeof(codeB)))
        g_ZbSkillThinkB = (ZbSkillThinkFn)DetourCdecl(b, sizeof(codeB), (void*)HookedZbSkillThinkB);
    Log("zombie class skills: %s", g_ZbSkillThinkA && g_ZbSkillThinkB ? "a missing table row no longer crashes"
                                                                       : "NOT guarded (unexpected code)");
}

static void InstallFrameHook(DWORD delta);
static void ScFrame();                   // modes/soccer.inl: the hands only in mode 16
static void InstallScHooks(DWORD delta); // modes/soccer.inl: bots count as their team's players in mode 16
static void InstallShContribution(DWORD delta); // modes/zombie_shelter_combat.inl: enemy buildings without the contribution check
static void CmdShDay(); // modes/zombie_shelter_combat.inl: sh_day <n>, a test command (sv_cheats 1)
static void CmdAiShow(); // pvp_mixed.inl: ai_show / ai_look, the bots' perception on screen
static void CmdAiLook();
static void CmdAiRecord(); // ai_record.inl
static void InstallZtHooks(DWORD delta); // modes/zombie_tag.inl: what each player looks like, bumps into and carries in mode 37

// (moved up from the cheats section below: knife_fixes.inl's probe reads every player's melee type)
static const int ENG_PENTITYOFENTINDEX = 77, GV_MAXCLIENTS = 0x90;
typedef void* (*EntityOfIndexFn)(int index);
static void CalibrateEdict(void* edict);

#include "modes/zombie_ai.inl" // Zombie (mode 24): zombie skills work
static void InstallUnionCommand(DWORD delta); // modes/zombie_union.inl
static void UnionWatch();                      // modes/zombie_union.inl
static void UnionCensus();                     // modes/zombie_union.inl
static void UnionPlayerCommand(void* player, const std::string& c); // modes/zombie_union.inl
static void Z4PlayerCommand(void* player, const std::string& c);    // modes/zombie4_darkness.inl
#include "mp_fixes.inl"
#include "lost_content.inl"
static int ExceptNote(EXCEPTION_POINTERS* ep, const char* where, int& faults); // crash_watch.inl
static int g_faultsFrame = 0, g_faultsBot = 0, g_faultsPrices = 0, g_faultsScifi = 0;
static void HwFileTime(double sec, const char* opened, int bytes); // hitch_watch.inl
static void CmdHitchMs();
static bool HwGameThread();
#include "disk_ahead.inl" // a slow disk: what made a match wait is read ahead the next time
#include "custom_files.inl"
#include "new_content.inl"
#include "model_aliases.inl"
#include "knife_fixes.inl"
#include "war_fan.inl" // War Fan Mountainscape: the War Fan's attacks (#183)
#include "gpu_memory.inl" // how much the game has on the graphics card
#include "weapon_json_guard.inl" // a weapons/*.json with no "ingameID" closed the game at start (#416)
#include "vfx_guard.inl"  // whether the map is drawn with the game's VFX, for the crashes inside a graphics driver
#include "crash_watch.inl"
#include "gun_fixes.inl"
static void ZdzFixPrice(); // item_prices.inl
#include "grenade_fixes.inl"
#include "new_characters.inl" // Nexon's last characters in the game's list of classes
#include "new_sprays.inl"     // and their sprays
#include "scifi_weapons.inl"
#include "bomb_to_players.inl" // bomb modes: the round's C4 goes to a player, not a bot
#include "studio_guns.inl" // Studio's rifle, pistol and minigun outside Studio: exploding objects and blocks
#include "modes/zombie_union_texts.inl" // Zombie Union's Korean pictures, in English

// CSOZBBotManager's update (vtable slot 13: 0x1155d9e0, the voxel variant's 0x1156a800) keeps each player's nav area
// at +0x1c (one per player, gpGlobals->maxClients) and next frame asks that area whether the player is still on it.
// The nav editor's bot_nav_delete / merge / split / splice free areas without telling it: the next update read a freed
// area and the game crashed (mp.dll+0x1321ae0, address 0x8, issue #213). When the mesh's area count changes the
// cache is emptied first: an empty entry is looked up again (0x11326da0).
static const DWORD MP_ZBBOTMGR_UPDATE[] = { 0x1155d9e0, 0x1156a800 };
static const int ZBBOTMGR_AREAS = 0x1c, ZBBOTMGR_UPDATE_SLOT = 13;
static const DWORD MP_NAV_AREAS_NOW = 0x121836d4; // the mesh's area count (nav_tools.inl's MP_NAV_AREA_COUNT)
typedef void(__fastcall* ZbUpdateFn)(void* self, void* edx);
static ZbUpdateFn g_ZbUpdate[2];
static void ZbAreaCacheCheck(void* self)
{
    static int lastCount = -1;
    int count = *(int*)(MP_NAV_AREAS_NOW + g_mpDelta);
    if (count == lastCount)
        return;
    bool changed = lastCount != -1;
    lastCount = count;
    int players = g_pGlobals && *g_pGlobals ? *(int*)((DWORD)*g_pGlobals + 0x90) : 32;
    if (players < 1 || players > 64)
        players = 32;
    if (Readable((char*)self + ZBBOTMGR_AREAS, players * 4))
        memset((char*)self + ZBBOTMGR_AREAS, 0, players * 4);
    if (changed)
        Log("nav mesh changed (%d areas): the bot manager's player areas looked up again", count);
}
static void __fastcall HookedZbUpdate0(void* self, void* edx) { ZbAreaCacheCheck(self); g_ZbUpdate[0](self, edx); }
static void __fastcall HookedZbUpdate1(void* self, void* edx) { ZbAreaCacheCheck(self); g_ZbUpdate[1](self, edx); }

static void HookRandomArea(); // no_mesh_spawns.inl
static void FixStockBots(); // stock_bot_fixes.inl
static void FixJumpRules(DWORD delta); // jump_rules.inl
static void InstallTrainingMenuSpawns(DWORD delta)
{
    if (g_trainingAddTrampoline)
        return;
    const unsigned char menuCall[] = { 0xff, 0x50, 0x08, 0x8b, 0xd8 };
    for (DWORD address : { 0x10746868UL, 0x10831878UL })
        if (!Readable((void*)(address + delta), sizeof(menuCall)) ||
            memcmp((void*)(address + delta), menuCall, sizeof(menuCall)))
        {
            Log("training: menu spawn hook unavailable (unsupported handler)");
            return;
        }
    const unsigned char prolog[] = { 0x55, 0x8b, 0xec, 0x6a, 0x00 };
    g_trainingAddTrampoline = (AddBotFn)DetourChecked(0x11306ac0, prolog, sizeof(prolog),
                                                   (void*)HookedTrainingAddBot, "Training menu spawns");
    Log("training: %s", g_trainingAddTrampoline ? "menu-only target spawning installed; automatic fill blocked"
                                               : "menu spawn hook not installed");
}

static void HookBotManager(DWORD delta)
{
    FixDivineTitanEx(delta);
    FixRoundsPast31(delta);
    GuardTimerCalls(delta);
    GuardObjectListCall(delta);
    FixScenarioDropBoxes(delta);
    FixSpaceArbalest(delta);
    InstallCrashWatch();
    HookRandomArea();
    FixStockBots();
    FixSciFiGuns();
    FixFrostbite(delta);
    FixJanus1(delta);
    FixVortexDrill(delta);
    FixAugGuardians(delta);
    FixTyrantMace(delta);
    FixDemolitionHammer(delta);
    FixIgnite7(delta);
    FixDesertHammer(delta);
    FixM3DragonEx(delta);
    FixIgniteBomb(delta);
    FixBestWeapon(delta);
    FixJumpRules(delta);
    FixDrakars(delta);
    FixM249Ra(delta);
    FixDualKatana(delta);
    FixHuntingDaggerRefined(delta);
    FixPhotonLauncher(delta);
    FixElectronIII(delta);
    FixElectronXI(delta);
    FixDualSwordMagma(delta);
    FixIceCreamBlade(delta);
    FixHyperGaebolg(delta);
    FixRollingVulcan(delta);
    FixMinigunUmbra(delta);
    FixNaberius(delta);
    FixSylphid(delta);
    FixConqueror(delta);
    FixPulseReactor(delta);
    FixWindWalker(delta);
    FixBrionac(delta);
    FixHellfire(delta);
    FixTurtleRabbit(delta);
    FixArcanaFamily(delta);
    FixThunderFlash(delta);
    FixDestroyer(delta);
    FixStarForge(delta);
    FixFireFox(delta);
    FixAscalon(delta);
    FixPrometheus(delta);
    FixGenocider(delta);
    FixLycaon(delta);
    FixThunderfall(delta);
    FixInkDragon(delta);
    FixMurasame(delta);
    FixGnoass(delta);
    FixKraken(delta);
    FixElectronVII(delta);
    FixGunPrices();
    ZdzFixPrice(); // item_prices.inl
    PartInstallHooks(); // weapon_parts.inl: weapon parts weaker on better weapons
    FixGrenades();
    FixStudioGuns();
    InitKnifeAnimations(delta);
    FixPrismSwords(delta);
    FixCoinDart(delta);
    FixWhipFlail(delta);
    FixM32(delta);
    FixRecoilBlitz(delta);
    GuardZbSkillThinks(delta);
    FixCrossbowCls(delta);
    HsTargetBots(delta);
    InstallTableOverrides();
    InstallFileOverrides();
    LoadZombieSkillTable();
    FixUnionZombieRows(); // modes/zombie_union.inl
    SetZsrEventDivisor(delta);
    InstallZsrMonsterRates();
    SetZsrExponent((double*)(MP_ZSRIFT_EXPONENT + delta), "mp.dll");
    DetourBotAddCommand(delta);
    InstallTrainingMenuSpawns(delta);
    InstallZombieAiSkills(delta);
    InstallUnionCommand(delta); // modes/zombie_union.inl
    HookZombieGiant(delta);
    InstallZgDebug(delta);
    InstallZgPlayers(delta);
    InstallFrameHook(delta);
    InstallZtHooks(delta);
    InstallScHooks(delta);
    InstallShContribution(delta);
    InstallBeastBotClass(delta);
    SeasonRoomTeams(delta); // the ranked modes: players join the room's team
    InstallAllStarTables(delta);
    BrInstall(delta);
    InstallSpawnRoom(delta); // spawn_room.inl
    AotPatchAppearances(delta);
    InstallCustomEnemies(delta); // (after it: the table is copied)
    InstallBigBattle(); // modes/big_battle.inl
    InstallNewCharactersServer(); // new_characters.inl
    InstallModCharactersServer(); // mod_characters.inl
    InstallFemaleZombieServer();  // female_zombie.inl
    AotHookAnimations();
    InstallZgDropGuard();
    DetourChooseAppearance(delta);
    for (DWORD vt : MP_ZBBOTMGR_VTABLES)
    {
        void** slot = (void**)(vt + delta) + 2;
        if (!Readable(slot, 4))
            continue;
        if (*slot == (void*)HookedAddBot)
            continue;
        if (*slot != (void*)(MP_ZBBOTMGR_ADDBOT + delta))
        {
            Log("bot manager vtable 0x%08lX: unexpected AddBot, not hooked", vt);
            continue;
        }
        g_AddBot = (AddBotFn)*slot;
        DWORD old;
        VirtualProtect(slot, 4, PAGE_READWRITE, &old);
        *slot = (void*)HookedAddBot;
        VirtualProtect(slot, 4, old, &old);
    }
    for (int i = 0; i < 2; i++)
    {
        void** slot = (void**)(MP_ZBBOTMGR_VTABLES[i] + delta) + ZBBOTMGR_UPDATE_SLOT;
        void* hook = i == 0 ? (void*)HookedZbUpdate0 : (void*)HookedZbUpdate1;
        if (!Readable(slot, 4) || *slot == hook)
            continue;
        if (*slot != (void*)(MP_ZBBOTMGR_UPDATE[i] + delta))
        {
            Log("bot manager vtable 0x%08lX: unexpected update, its nav area cache not guarded", MP_ZBBOTMGR_VTABLES[i]);
            continue;
        }
        g_ZbUpdate[i] = (ZbUpdateFn)*slot;
        DWORD old;
        VirtualProtect(slot, 4, PAGE_READWRITE, &old);
        *slot = hook;
        VirtualProtect(slot, 4, old, &old);
    }
    if (g_AddBot)
        Log("bot manager hooked: no terrorist bots in co-op modes");
}

// ---------------------------------------------------------------- console: cheats and bot_add
// Nexon's hw.dll keeps god, noclip, notarget, fly and kill registered but empty (each handler is a bare "ret").
// botassist puts its own handlers in those entries of the engine's command list (head at hw rva 0x14aa068, entries
// {next, name, function, flags}) and adds "give" (engine function 146, AddServerCommand). Like in CS 1.6 they act on
// your player in the server the game hosts, and all but kill need sv_cheats 1. A toggle is applied every server frame
// (the game resets movetype and takedamage on respawn) until it is turned off or a new map starts.
// "bot_add", "bot_add_t" and "bot_add_ct" (mp.dll's bot command handler 0x11317980) go past the room's AI players:
// g_consoleBotAdd is set while they run. The list is checked every 2 s (game commands come and go with mp.dll).
static const DWORD HW_CMD_LIST = 0x31aa068 - 0x1d00000, HW_CON_PRINTF = 0x23e0d70 - 0x1d00000;
static const DWORD MP_BOT_COMMAND = 0x11317980, MP_CLIENTKILL = 0x113efaf0;
static const DWORD MP_SV_CHEATS_COPY = 0x1220f318; // the game rules' sv_cheats, read when a player's HUD starts (0x11414c5e)
static const int ENG_ADDSERVERCOMMAND = 146, EV_MOVETYPE = 0x118;
static const int FL_GODMODE = 0x40, FL_NOTARGET = 0x80, MOVETYPE_WALK = 3, MOVETYPE_FLY = 5, MOVETYPE_NOCLIP = 8;
static const float DAMAGE_NO = 0.0f, DAMAGE_AIM = 2.0f;
struct CmdFunction
{
    CmdFunction* next;
    const char* name;
    void (*fn)();
    int flags;
};
typedef void (*ConPrintfFn)(const char* fmt, ...);
typedef void (*AddServerCommandFn)(const char* name, void (*fn)());
static struct
{
    bool god, noclip, notarget, fly;
    float lastFrame = -1; // gpGlobals->time of the last server frame (it starts again with each map)
    DWORD lastTick = 0;   // GetTickCount of the last server frame: is a match running?
} g_cheats;
static float g_consoleNextCheck = -1;
static bool HttpPost(const wchar_t* path, const char* body, std::string* reply = nullptr);
static volatile LONG g_cheatsReported = 0; // 0 not yet in this match, 1 sending or told

// sv_cheats is on: CSNZ_Server cuts this match's medals (POST /api/cheats); a failed call is tried again later
static DWORD WINAPI ReportCheats(LPVOID)
{
    bool told = HttpPost(L"/api/cheats", "{}");
    Log("sv_cheats is on: %s", told ? "the server cuts this match's medals" : "server not reachable, trying again");
    if (!told)
        InterlockedExchange(&g_cheatsReported, 0);
    return 0;
}

static void Con(const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_hwLo)
        ((ConPrintfFn)(g_hwLo + HW_CON_PRINTF))("%s", buf);
}

// your player: the first client that isn't a bot or a fake player
static void* YourEdict()
{
    if (!g_hwLo || !g_mpDelta || !g_pGlobals || !*g_pGlobals || GetTickCount() - g_cheats.lastTick > 2000)
        return nullptr;
    void* found = nullptr;
    __try
    {
        auto entOf = (EntityOfIndexFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_PENTITYOFENTINDEX];
        int maxClients = *(int*)((DWORD)*g_pGlobals + GV_MAXCLIENTS);
        for (int i = 1; i <= maxClients && i <= 64 && !found; i++)
        {
            void* e = entOf(i);
            if (!e)
                continue;
            if (g_edictToVars < 0)
                CalibrateEdict(e);
            if (g_edictToVars < 0)
                return nullptr;
            int flags = F<int>(Vars(e), EV_FLAGS);
            if ((flags & FL_CLIENT) && !(flags & FL_FAKECLIENT) && PrivateOf(e))
                found = e;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        found = nullptr;
    }
    return found;
}

static void* CheatTarget(bool cheat)
{
    void* e = YourEdict();
    if (!e)
        Con("Only in a match you host.\n");
    else if (cheat && g_CVarGetFloat && g_CVarGetFloat("sv_cheats") == 0.0f)
    {
        Con("Cheats are off: type sv_cheats 1 first.\n");
        e = nullptr;
    }
    return e;
}

static void SetMovetype(void* e)
{
    F<int>(Vars(e), EV_MOVETYPE) = g_cheats.noclip ? MOVETYPE_NOCLIP : g_cheats.fly ? MOVETYPE_FLY : MOVETYPE_WALK;
}

static void CmdGod()
{
    void* e = CheatTarget(true);
    if (!e)
        return;
    g_cheats.god = !g_cheats.god;
    unsigned char* v = Vars(e);
    if (g_cheats.god)
    {
        F<int>(v, EV_FLAGS) |= FL_GODMODE;
        F<float>(v, EV_TAKEDAMAGE) = DAMAGE_NO;
    }
    else
    {
        F<int>(v, EV_FLAGS) &= ~FL_GODMODE;
        if (F<float>(v, EV_TAKEDAMAGE) == DAMAGE_NO)
            F<float>(v, EV_TAKEDAMAGE) = DAMAGE_AIM;
    }
    Con("godmode %s\n", g_cheats.god ? "ON" : "OFF");
    Log("console: godmode %s", g_cheats.god ? "on" : "off");
}

static void CmdNoclip()
{
    void* e = CheatTarget(true);
    if (!e)
        return;
    g_cheats.noclip = !g_cheats.noclip;
    SetMovetype(e);
    Con("noclip %s\n", g_cheats.noclip ? "ON" : "OFF");
    Log("console: noclip %s", g_cheats.noclip ? "on" : "off");
}

static void CmdFly()
{
    void* e = CheatTarget(true);
    if (!e)
        return;
    g_cheats.fly = !g_cheats.fly;
    SetMovetype(e);
    Con("flymode %s\n", g_cheats.fly ? "ON" : "OFF");
    Log("console: flymode %s", g_cheats.fly ? "on" : "off");
}

static void CmdNotarget()
{
    void* e = CheatTarget(true);
    if (!e)
        return;
    g_cheats.notarget = !g_cheats.notarget;
    if (g_cheats.notarget)
        F<int>(Vars(e), EV_FLAGS) |= FL_NOTARGET;
    else
        F<int>(Vars(e), EV_FLAGS) &= ~FL_NOTARGET;
    Con("notarget %s\n", g_cheats.notarget ? "ON" : "OFF");
    Log("console: notarget %s", g_cheats.notarget ? "on" : "off");
}

// mp.dll's ClientKill (DLL function 20)
static void CmdKill()
{
    void* e = CheatTarget(false);
    if (!e)
        return;
    unsigned char* fn = (unsigned char*)(MP_CLIENTKILL + g_mpDelta);
    if (fn[0] != 0x55 || fn[1] != 0x8b || fn[2] != 0xec)
    {
        Con("kill: unexpected game code\n");
        return;
    }
    Log("console: kill");
    ((EdictFn)fn)(e);
}

static bool GiveItem(void* player, const char* name)
{
    __try
    {
        ((GiveNamedItemFn)(MP_GIVENAMEDITEM + g_mpDelta))(player, nullptr, name, 1);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// give <weapon_x | item_x | ammo_x | x (weapon_x) | item id (Item.csv, the wiki)>
static bool GiveItemNumber(void* player, int item); // weapon_grades.inl
static void CmdGive()
{
    void* e = CheatTarget(true);
    if (!e)
        return;
    const char* a = g_CmdArgv(1);
    if (!a || !*a)
    {
        Con("Usage: give <name> (weapon_ak47, ak47, item_kevlar...) or give <item id>\n");
        return;
    }
    std::string name = a;
    for (auto& ch : name)
        ch = (char)tolower(ch);
    if (name.find_first_not_of("0123456789") == std::string::npos)
    {
        if (GiveItemNumber(PrivateOf(e), atoi(name.c_str())))
        {
            Con("give %s\n", name.c_str());
            Log("console: give item %s", name.c_str());
            return;
        }
        auto it = cfg.weaponModel.find(atoi(name.c_str()));
        if (it == cfg.weaponModel.end() || it->second.size() <= 13)
        {
            Con("give: no weapon with item id %s\n", name.c_str());
            return;
        }
        name = "weapon_" + it->second.substr(9, it->second.size() - 13); // models/p_<res>.mdl
    }
    else if (name.compare(0, 7, "weapon_") && name.compare(0, 5, "item_") && name.compare(0, 5, "ammo_"))
        name = "weapon_" + name;
    if (!name.compare(0, 10, "weapon_vxl") && GameMode() != 38 && GameMode() != 39)
    {
        Con("give %s: only in Studio\n", name.c_str()); // (their entities need its block world: the game closed)
        return;
    }
    static std::vector<char*> names; // the entity's classname may keep pointing at it
    char* keep = nullptr;
    for (char* s : names)
        if (name == s)
            keep = s;
    if (!keep)
        names.push_back(keep = _strdup(name.c_str()));
    void* pl = PrivateOf(e);
    bool ok = pl && GiveItem(pl, keep);
    Con(ok ? "give %s\n" : "give %s: failed\n", keep);
    Log("console: give %s%s", keep, ok ? "" : " (failed)");
}

static void ConsoleBotAdd()
{
    g_consoleBotAdd++;
    ((void (*)())(MP_BOT_COMMAND + g_mpDelta))();
    g_consoleBotAdd--;
}

static void ConsoleBotKick()
{
    g_consoleBotKick++;
    ((void (*)())(MP_BOT_COMMAND + g_mpDelta))();
    g_consoleBotKick--;
}

static bool IsEmptyHandler(void (*fn)())
{
    unsigned char* p = (unsigned char*)fn;
    return Readable(p, 3) && (p[0] == 0xc3 || (p[0] == 0xc2 && p[1] == 0 && p[2] == 0));
}

#include "bot_give.inl"
#include "nav_tools.inl"
#include "no_mesh_spawns.inl" // maps without a mesh: the zombie modes start players by the map's own starting points (#258)
#include "nav_live.inl"
#include "sf_effects.inl"

// ---------------------------------------------------------------- console: bot_stop, bot_resume, bot_team, bot_scramble
// For debugging. "bot_stop [t|ct]" freezes the bots of a team (no team: both): no moving, jumping or shooting, applied
// last in HookedRunPlayerMove, so every mode's driving is overridden; "bot_resume [t|ct]" lets them go. It lasts until
// resumed (new maps too). "bot_team t|ct" moves every bot to that team, "bot_team" alone swaps each bot to the other one;
// "bot_scramble" deals the bots out at random so both teams have as many players as they can (humans count, they stay).
// A switch is the bot's own "jointeam" + "joinclass" (a character of the new team): a living bot dies and joins the
// other team, as a player would.
// mp.dll has a cvar "bot_stop" (the game's bots, all of them, 1 / 0) and the engine won't add a command named like a cvar,
// so botassist's "bot_stop" is put at the head of the engine's command list itself: commands are looked up before cvars.
static bool g_botStop[3]; // by team: [1] T, [2] CT

static bool BotStopped(void* bot)
{
    int team = TeamOf(bot);
    return team >= 1 && team <= 2 && g_botStop[team];
}

// the team argument: 1 T, 2 CT, 0 none (both), -1 not a team
static int ConsoleTeamArg(const char* cmd)
{
    const char* a = g_CmdArgv(1);
    if (!a || !*a)
        return 0;
    if (!_stricmp(a, "t") || !_stricmp(a, "tr") || !_stricmp(a, "terrorist") || !_stricmp(a, "terrorists") || !strcmp(a, "1"))
        return 1;
    if (!_stricmp(a, "ct") || !_stricmp(a, "cts") || !strcmp(a, "2"))
        return 2;
    Con("%s: the team is t or ct (nothing: both)\n", cmd);
    return -1;
}

static const char* ConsoleTeamName(int team)
{
    return team == 1 ? "T" : team == 2 ? "CT" : "both teams";
}

static void ConsoleBotStop(bool stop)
{
    const char* cmd = stop ? "bot_stop" : "bot_resume";
    int team = ConsoleTeamArg(cmd);
    if (team < 0)
        return;
    for (int t = 1; t <= 2; t++)
        if (!team || team == t)
            g_botStop[t] = stop;
    Con("%s: the bots of %s %s\n", cmd, ConsoleTeamName(team), stop ? "are stopped (bot_resume to let them go)" : "play again");
    Log("console: %s %s (T %s, CT %s)", cmd, ConsoleTeamName(team), g_botStop[1] ? "stopped" : "playing",
        g_botStop[2] ? "stopped" : "playing");
}
static void CmdBotStop() { ConsoleBotStop(true); }
static void CmdBotResume() { ConsoleBotStop(false); }

static std::vector<void*> ConsoleBots()
{
    std::vector<void*> bots;
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int flags = F<int>(Vars(e), EV_FLAGS);
        int team = TeamOf(e);
        if ((flags & FL_CLIENT) && (flags & FL_FAKECLIENT) && (team == 1 || team == 2))
            bots.push_back(e);
    });
    return bots;
}

static void ConsoleMoveBot(void* bot, int team)
{
    char t[4], cls[16] = "1";
    snprintf(t, sizeof(t), "%d", team);
    if (!cfg.characters[team].empty())
        snprintf(cls, sizeof(cls), "%d", cfg.characters[team][rand() % cfg.characters[team].size()]);
    FakeCommand(bot, "jointeam", t);
    FakeCommand(bot, "joinclass", cls);
}

static void CmdBotTeam()
{
    int team = ConsoleTeamArg("bot_team");
    if (team < 0)
        return;
    int moved = 0;
    for (void* b : ConsoleBots())
    {
        int now = TeamOf(b), want = team ? team : 3 - now;
        if (now != want)
            ConsoleMoveBot(b, want), moved++;
    }
    Con("bot_team: %d bots %s\n", moved, team ? (team == 1 ? "moved to T" : "moved to CT") : "swapped to the other team");
    Log("console: bot_team %s: %d bots", team ? ConsoleTeamName(team) : "(swap)", moved);
}

static void CmdBotScramble()
{
    std::vector<void*> bots = ConsoleBots();
    int humans[3] = {};
    ForEntitiesNear(V3{ 0, 0, 0 }, 1e6f, [&](void* e) {
        int flags = F<int>(Vars(e), EV_FLAGS), team = TeamOf(e);
        if ((flags & FL_CLIENT) && !(flags & FL_FAKECLIENT) && (team == 1 || team == 2))
            humans[team]++;
    });
    for (size_t i = bots.size(); i > 1; i--)
        std::swap(bots[i - 1], bots[rand() % i]);
    int total = (int)bots.size() + humans[1] + humans[2];
    int wantT = total / 2 + ((total % 2) && (rand() % 2) ? 1 : 0); // an odd one out goes to a random side
    int botsT = wantT - humans[1];
    botsT = botsT < 0 ? 0 : botsT > (int)bots.size() ? (int)bots.size() : botsT;
    int moved = 0;
    for (size_t i = 0; i < bots.size(); i++)
    {
        int want = (int)i < botsT ? 1 : 2;
        if (TeamOf(bots[i]) != want)
            ConsoleMoveBot(bots[i], want), moved++;
    }
    Con("bot_scramble: %d bots on T, %d on CT (%d moved)\n", botsT, (int)bots.size() - botsT, moved);
    Log("console: bot_scramble: %d bots T, %d CT, %d moved (humans T %d, CT %d)", botsT, (int)bots.size() - botsT, moved,
        humans[1], humans[2]);
}

static void BotControlCommands()
{
    static CmdFunction stopNode = { nullptr, "bot_stop", CmdBotStop, 0 };
    static const struct { const char* name; void (*fn)(); } cmds[] = {
        { "bot_resume", CmdBotResume }, { "bot_team", CmdBotTeam }, { "bot_scramble", CmdBotScramble } };
    CmdFunction** head = (CmdFunction**)(g_hwLo + HW_CMD_LIST);
    bool haveStop = false, have[sizeof(cmds) / sizeof(cmds[0])] = {};
    int n = 0;
    for (CmdFunction* c = *head; c && n < 4096; c = c->next, n++)
    {
        if (!Readable(c, sizeof(*c)) || !Readable(c->name, 1))
            return;
        haveStop |= c == &stopNode;
        for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++)
            have[i] |= !_stricmp(c->name, cmds[i].name);
    }
    if (!haveStop)
    {
        stopNode.next = *head; // ahead of everything, the cvar bot_stop included
        *head = &stopNode;
    }
    auto add = (AddServerCommandFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_ADDSERVERCOMMAND];
    if (add)
        for (size_t i = 0; i < sizeof(cmds) / sizeof(cmds[0]); i++)
            if (!have[i])
                add(cmds[i].name, cmds[i].fn);
    if (!haveStop)
        Log("console: bot_stop, bot_resume, bot_team and bot_scramble set up");
}

static void CmdCwList(); // custom_weapons.inl
static void CmdCwGive();
static void CmdDiceGive(); // dice.inl
static void CmdEventStart();
static void InstallConsoleCommands()
{
    static const struct { const char* name; void (*fn)(); } cheats[] = {
        { "god", CmdGod }, { "noclip", CmdNoclip }, { "notarget", CmdNotarget }, { "fly", CmdFly }, { "kill", CmdKill } };
    static const char* botAdds[] = { "bot_add", "bot_add_t", "bot_add_ct" };
    void (*botCommand)() = (void (*)())(MP_BOT_COMMAND + g_mpDelta);
    bool give = false;
    int n = 0, patched = 0;
    for (CmdFunction* c = *(CmdFunction**)(g_hwLo + HW_CMD_LIST); c && n < 4096; c = c->next, n++)
    {
        if (!Readable(c, sizeof(*c)) || !Readable(c->name, 1))
            break;
        give |= !_stricmp(c->name, "give");
        for (auto& ch : cheats)
            if (!_stricmp(c->name, ch.name) && c->fn != ch.fn && IsEmptyHandler(c->fn))
                c->fn = ch.fn, patched++;
        for (auto b : botAdds)
            if (!_stricmp(c->name, b) && c->fn == botCommand)
                c->fn = ConsoleBotAdd, patched++;
        if (!_stricmp(c->name, "bot_kick") && c->fn == botCommand)
            c->fn = ConsoleBotKick, patched++;
    }
    if (!give)
    {
        auto add = (AddServerCommandFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_ADDSERVERCOMMAND];
        if (add)
            add("give", CmdGive), patched++;
    }
    NavAddCommands();
    BotControlCommands();
    if (auto add2 = (AddServerCommandFn)((void**)(MP_ENGFUNCS + g_mpDelta))[ENG_ADDSERVERCOMMAND])
    {
        // (ai_debug.inl; each mp.dll load is a new server: its command list starts empty)
        static const struct { const char* name; void (*fn)(); } ai[] = {
            { "ai_debug", CmdAiDebug }, { "ai_personalities", CmdAiPersonalities }, { "ai_personality", CmdAiPersonality }, { "ai_why", CmdAiWhy }, { "ai_summary", CmdAiSummary }, { "ai_show", CmdAiShow }, { "ai_look", CmdAiLook }, { "ai_record", CmdAiRecord }, { "ai_debug_report", CmdAiDebugReport }, { "ai_debug_dump", CmdAiDebugDump }, { "exec_cfg", CmdExecCfg },
            { "cw_list", CmdCwList }, { "cw_give", CmdCwGive }, { "bot_give", CmdBotGive }, // (cw_*: custom_weapons.inl)
            { "dice_give", CmdDiceGive }, { "event_start", CmdEventStart }, // (dice.inl)
            { "sh_day", CmdShDay }, { "hitch_ms", CmdHitchMs } };
        // (every entry: a fixed 5 left sh_day, exec_cfg and the ai_debug report/dump out once the list grew, 2026-11-29)
        const int count = (int)(sizeof(ai) / sizeof(*ai));
        bool have[32] = {};
        static_assert(sizeof(ai) / sizeof(*ai) <= 32, "have[] too small");
        int m = 0;
        for (CmdFunction* c = *(CmdFunction**)(g_hwLo + HW_CMD_LIST); c && m < 4096; c = c->next, m++)
        {
            if (!Readable(c, sizeof(*c)) || !Readable(c->name, 1))
                break;
            for (int i = 0; i < count; i++)
                have[i] |= !_stricmp(c->name, ai[i].name);
        }
        for (int i = 0; i < count; i++)
            if (!have[i])
                add2(ai[i].name, ai[i].fn);
    }
    SfFxProbeCommands();
    if (patched)
        Log("console: %d commands set up (god, noclip, notarget, fly, kill, give, bot_add*)", patched);
}

// every server frame: keeps the toggles on your player, checks the command list every 2 s
static void ConsoleFrame()
{
    if (!g_hwLo || !g_mpDelta)
        return;
    float now = Now();
    if (now < g_cheats.lastFrame - 1.0f || g_cheats.lastFrame < 0) // a new map (or the first one)
    {
        // every match starts without cheats (the engine turns sv_cheats on by itself with -dev, and it stays on from
        // an earlier match): the player has to turn it on again in this one
        if (g_CVarGetFloat && g_CVarSetString && g_CVarGetFloat("sv_cheats") != 0.0f)
        {
            g_CVarSetString("sv_cheats", "0");
            Log("console: new match, sv_cheats 0 (it was on; command line: %.200s)", GetCommandLineA());
        }
        // mp.dll keeps its own copy, taken when the game rules were made (0x11539743), before this frame: with it still
        // on, joining players were told the match used sv_cheats ("using sv_cheats" just for adding bots, report
        // 2026-11-25). It follows the cvar now.
        __try
        {
            float* cached = (float*)(MP_SV_CHEATS_COPY + g_mpDelta);
            if (*cached != 0.0f && g_CVarGetFloat && g_CVarGetFloat("sv_cheats") == 0.0f)
            {
                *cached = 0.0f;
                Log("console: mp.dll's copy of sv_cheats set to 0 too");
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (g_cheats.god || g_cheats.noclip || g_cheats.notarget || g_cheats.fly)
            Log("console: new map, cheats off");
        g_cheats.god = g_cheats.noclip = g_cheats.notarget = g_cheats.fly = false;
        g_consoleNextCheck = -1;
        InterlockedExchange(&g_cheatsReported, 0);
    }
    g_cheats.lastFrame = now;
    g_cheats.lastTick = GetTickCount();
    if (g_consoleNextCheck < 0 || now >= g_consoleNextCheck)
    {
        g_consoleNextCheck = now + 2.0f;
        InstallConsoleCommands();
        if (g_CVarGetFloat && g_CVarGetFloat("sv_cheats") != 0.0f && !InterlockedExchange(&g_cheatsReported, 1))
        {
            HANDLE h = CreateThread(NULL, 0, ReportCheats, NULL, 0, NULL);
            if (h)
                CloseHandle(h);
            else
                InterlockedExchange(&g_cheatsReported, 0);
        }
    }
    if (!(g_cheats.god || g_cheats.noclip || g_cheats.notarget || g_cheats.fly))
        return;
    void* e = YourEdict();
    if (!e || !Alive(e))
        return;
    unsigned char* v = Vars(e);
    if (g_cheats.god)
    {
        F<int>(v, EV_FLAGS) |= FL_GODMODE;
        F<float>(v, EV_TAKEDAMAGE) = DAMAGE_NO;
    }
    if (g_cheats.notarget)
        F<int>(v, EV_FLAGS) |= FL_NOTARGET;
    if (g_cheats.noclip || g_cheats.fly)
        SetMovetype(e);
}

// ---------------------------------------------------------------- diagnostics
// botassist_cmd.txt next to botassist.asi: each line runs as a server console command (then the file is deleted),
// so a test can be driven without input to the (elevated) game window
static void CommandFile()
{
    static DWORD next = 0;
    if (GetTickCount() < next)
        return;
    next = GetTickCount() + 1000;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%sbotassist_cmd.txt", g_dir);
    FILE* f = fopen(path, "r");
    if (!f)
        return;
    char line[512];
    std::vector<std::string> cmds;
    while (fgets(line, sizeof(line), f))
    {
        std::string c = line;
        while (!c.empty() && (c.back() == '\n' || c.back() == '\r' || c.back() == ' '))
            c.pop_back();
        if (!c.empty())
            cmds.push_back(c);
    }
    fclose(f);
    DeleteFileA(path);
    for (auto& c : cmds)
    {
        Log("command file: %s", c.c_str());
        if (g_ServerCommand)
            g_ServerCommand((c + "\n").c_str());
    }
}

#include "modes/zombie_disaster_zone.inl"

#include "modes/zombie4_darkness.inl"

#include "modes/zombie_humans.inl"
#include "studio_hotspots.inl" // Studio maps: more than 4 Hotspot Blocks, four drawn for the bots each round
#include "round_end.inl" // the zombie rounds' winner and each player's side, for the server's rounds won
#include "match_events.inl" // Soccer's score and bombs planted / defused, for the server's orders and missions
#include "weaponbox_list.inl" // the game's list of weapons on the ground emptied at each map (issues #35, #37)
#include "tutorial.inl"    // Tutorial 1 and 2 finished: the tutorial window's bits
#include "modes/zombie_holdout.inl"

#include "modes/zombie2_mutation.inl"

#include "modes/zombie_hero.inl"
#include "weapon_balance.inl"
#include "zombie_health.inl" // the room option for the zombies' health
static void SafeLeftBehindFrame();
#include "boss_health.inl" // the room option for the bosses' health
#include "bot_costumes.inl" // the room option for the bots' accessories
static void OmBeforeMap(); // other_modes.inl
static void OmFrame();
static void SafeBcFrame();
static void BcHeard(void* player, const std::string& t);
#include "studio_base_map.inl" // Studio maps over one of the game's maps (Prop Hunt on de_dust2...)
#include "studio_player.inl" // Studio maps: the room options for the players' health, armor and falls

#include "modes/zombie_conquest.inl"

#include "modes/zombie_war.inl"
#include "modes/season.inl" // tournament and ranked versions of other modes (35, 36, 42, 43, 44)

#include "modes/zombie_touchdown.inl" // Zombie Touchdown (46/47): the flag and the goal on ordinary maps, the bots

#include "modes/zombie_escape.inl"

enum WtKind // weapon_tactics.inl
{
    WT_NONE, // no gun with rounds
    WT_SHOTGUN,
    WT_SMG,
    WT_RIFLE,
    WT_SNIPER,
    WT_MG,
    WT_PISTOL,
    WT_KINDS
};
struct WtMove // weapon_tactics.inl (bots that fight by their weapon): where to walk, or to stand
{
    float yaw = 0, way = 0, drop = 120.0f; // way: to its goal, without the side steps
    bool still = false, duck = false;
};
static bool WtOn();
static int WtKindOf(void* bot);
static bool WtFootwork(void* bot, BotState& st, void* enemy, V3 me, V3 at, float now, WtMove& m);
#include "modes/gun_deathmatch.inl"
#include "room_weapon_type.inl" // the room's weapon type and the game's own bots
#include "weapon_grades.inl" // the room option that bans the high-grade weapons
#include "weapon_filter_menu.inl" // the room's weapon filters in the buy menu
#include "modes/metal_arena.inl" // (after it: GdmWalk)
static const int WT_ENEMY = 0x5728, WT_ENEMY_POS = 0x5738, WT_ENEMY_SEEN = 0x5734, WT_ATTACKING = 0x3960, WT_ESCORTS = 0x5360; // CCSBot
static bool WtRespawnMode();
static bool OmDriven(void* bot); // other_goals.inl
#include "nav_hints.inl" // the places a player wants held, and the snipers' posts he put
#include "weapon_tactics.inl" // the room option: shotguns close in, snipers wait behind...
#include "dead_watch.inl"
#include "endless_rounds.inl" // the room option: the match goes on round after round (issue #212)
#include "zombie_weapons.inl" // the room option: the zombie modes' melee and grenades in every mode
#include "modes/ground_guns.inl" // guns on the floor: Fight Yard and Sudden Death
#include "modes/fight_yard.inl" // Fight Yard (31): knife start, the guns by the spawns
#include "modes/sudden_death.inl" // Sudden Death (34): eight arenas, the gun in the middle
#include "other_goals.inl" // the modes made with plugins: where their match is

#include "modes/super_soldier.inl"

#include "modes/partner.inl"

#include "modes/beast.inl"

#include "modes/item_battle.inl"
#include "modes/bazooka.inl"
#include "modes/zombie_union.inl" // Zombie Union (11/13): the top scoreboard's crash
#include "modes/hidden.inl" // Hidden (10): the Joker and the Betrayer played by bots
#include "team_play.inl" // bomb, hostage and VIP rounds: each side plays them together
#include "modes/prop_hunt.inl" // Prop Hunt (49): hiders and seekers played by bots
#include "respawn_buys.inl" // Hidden (10), Battle Rush (25), Zombie Union: the loadout sent while dead bought at the respawn (#218)
#include "fun_modes.inl" // Hidden, Fight Yard, Sudden Death: their own map lists in the create-room window

#include "modes/zombie_evolution.inl" // Zombie Evolution (54): zombies fetch the virus boxes, humans' Deadly Shot
#include "modes/all_star.inl"
#include "modes/battle_rush.inl" // Battle Rush (25): fillers, the room's AI players do the objectives

#include "modes/human_scenario.inl"

#include "pass_mates.inl" // the room option to walk through one's own side
#include "modes/zombie_tag.inl"

#include "modes/soccer.inl"

#include "modes/zombie_shelter.inl"
#include "modes/zombie_files.inl"
#include "modes/scenario_tx.inl" // Scenario TX (53): the room's AI players as players of the mode, their own paths on the blocks
#include "modes/hideout.inl" // Hide-Out (41, 48, 55): the targets left alone, companions for the boss room

static void GiveOrder(Order order, void* by, const std::vector<void*>* only); // (below)
#include "modes/scenario_orders.inl"
#include "modes/scenario_deep_water.inl" // the co-op modes: out of deep water
#include "modes/scenario_turrets.inl" // the turrets people place: quicker, and not broken by their own side
#include "modes/scenario_left_behind.inl" // the co-op modes: bots far behind come along
#include "modes/scenario_result.inl" // the scenarios' own result window
#include "modes/scenario_counts.inl" // how many medkits, respawns... each person has, told again when it changes (#434)
#include "modes/scenario_retry.inl"
#include "modes/scenario_stuck_monsters.inl" // Zombie Scenario: monsters frozen where they spawned (#160)
#include "modes/scenario_errands.inl" // Zombie Scenario: the bots take their supply boxes, use the stations and pay for the barrier (#438, #439)
#include "modes/scenario_fight.inl" // Zombie Scenario, Disaster Zone: keeping clear of the crowd, empty guns
#include "modes/scenario_spread.inl" // the scenario modes: the AI players don't stand inside each other
#include "modes/scenario_drop_boxes.inl" // Zombie Scenario: supply boxes out of reach moved to the players (#159)
#include "custom_weapons.inl" // weapons of our own from mods (mod.json), played on the server on a carrier knife
#include "bot_damage.inl" // the room options for what the AI players do to zombies
#include "recoil.inl" // the room option for how much the weapons kick
#include "custom_shots.inl"   // what they can fire: projectiles, beams, flames
#include "custom_guns.inl"    // and guns, each on one of the classic ones, with their script
#include "custom_powers.inl"  // leaps, guardians, bombardments, moments in which nothing hurts...
#include "custom_effects.inl" // auras, held shots, models on the ground, gauges by the crosshair
#include "pulse_looks.inl"    // the Pulse Reactor SIGNAL LOST's own parts
static V3 ApMoved(const std::string& model, bool back); // accessory_places.inl
#include "custom_looks.inl"   // and characters, accessories and pets
#include "mod_items.inl"      // all of them as items: inventory, weapon sets, buy menu
#include "item_prices.inl"    // and what they cost in a match
#include "mod_paints.inl"     // and paints for the game's own weapons
static int CeSequence(void* studio, const char* label, int seq);
#include "modes/attack_on_titan.inl"
#include "custom_enemies.inl" // the enemies of the mods, for the scenario modes
#include "modes/big_battle.inl" // Human Scenario (17) on a classic map: 32 people against as many soldiers
#include "no_way_out.inl"     // Adamant, of Nexon's last scenario maps
#include "chat_commands.inl" // the server's chat commands (/addpoints...) typed in a match
#include "dice.inl" // the room options for the dice and the events of the room
#include "darkness.inl" // the zombie modes in the dark (#432)
#include "movement.inl" // the room options for a parachute and jumps in a row
#include "jump_rules.inl" // jumps in a row on the server and on each player's screen
#include "gore.inl" // the room option of more blood
#include "gibs.inl" // the room option of the bodies that burst
#include "bot_seats.inl" // the AI players of a full room all stay
#include "spawn_room.inl" // a player who comes in where somebody stands is put beside, and nobody is killed for it
#include "click_log.inl" // how many of a pistol's clicks become shots (#345)
static std::map<std::string, std::wstring>* ParseTexts(const std::string& json);
static bool VcHook(DWORD at, const unsigned char* code, int size, int len, void* hook, void** original);
static DWORD VcDelta(HMODULE m);
#include "translation.inl" // what's new here, in the player's language
#include "view_options.inl" // less camera shake, the player's own crosshair
#include "modes/gun_deathmatch_ffa.inl" // without teams (it hooks client.dll too)
#include "server_places.inl" // a match's number of players after another one
#include "model_boxes.inl" // no invisible box around the map's objects
#include "mod_hands.inl"    // the hands of the mods' characters
#include "driver_questions.inl"
#include "first_sight.inl" // a character, a weapon, an explosion: read from the disk before the frame that shows them
#include "map_load.inl" // a map's load without the characters nobody is playing with
#include "mod_portrait.inl" // and their portrait in the match
#include "woman_arm.inl"    // a woman's arm with the weapons whose first choice isn't the arm
#include "mod_characters.inl" // and their voices, ability and scenario levels
#include "female_zombie.inl"  // the Female Normal Zombie's own voice
#include "mod_model_names.inl" // their model's name, whole, to every player
#include "resource_list.inl"  // the list of a map's files, with room for all of them
#include "connection_lost.inl" // why a match was left, in the log; time for slow loads
#include "wide_screen.inl"     // ultrawide sizes in the options (#404)
#include "slow_links.inl"      // a person whose link stalls isn't thrown out (#390)
#include "menu_left_open.inl" // a menu left open as the match ends
#include "missing_letters.inl" // letters the game's fonts don't have, from Windows' own
#include "accessory_places.inl" // where they wear the game's accessories
#include "mod_class_names.inl" // and their names and pictures in the match's class menu
#include "mod_pictures.inl"   // the mods' weapons on the HUD and in the kills
#include "kill_panel.inl"     // ...and their names in a kill's panel
#include "hud_custom.inl"     // a HUD of the player's own
#include "mission_panel.inl"  // the orders and missions in the middle of a match, with F7
#include "texture_filter.inl" // textures sharp in the distance
#include "music_kit.inl"      // songs of the player's own for the moments of a round
#include "bot_mind.inl" // what the bots of modes 0-7 do when nobody is in their sights
#include "custom_guns_guest.inl" // and their names and sounds in somebody else's match
#include "unscoped_crosshair.inl" // a crosshair on a mod's sniper rifle
#include "missing_models.inl" // a match whose host has files this PC doesn't

// ---------------------------------------------------------------- the frame hook (every mode)
// The end of mp.dll's StartFrame (DLL function 0x113f8a80) runs botassist's per-frame work: the console, the command
// file, and each mode's watcher (each returns at once outside its mode).
static const DWORD MP_STARTFRAME = 0x113f8a80;
static void (*g_StartFrameTramp)();
static void ConsoleFrame();
static void CommandFile();

// how much of the 4 GB a 32-bit game can have is left: near the end, the game closes on the next thing it loads
static std::string MemoryUsed()
{
    MEMORYSTATUSEX m = { sizeof(m) };
    if (!GlobalMemoryStatusEx(&m))
        return "memory unknown";
    char b[192]; // (the PC's: a graphics card without memory of its own takes its buffers from there, #297 #301 #302)
    snprintf(b, sizeof(b), "the game's memory: %u MB used, %u MB free; the PC's: %u of %u MB free, %u MB with the page file",
             (unsigned)((m.ullTotalVirtual - m.ullAvailVirtual) >> 20), (unsigned)(m.ullAvailVirtual >> 20), (unsigned)(m.ullAvailPhys >> 20),
             (unsigned)(m.ullTotalPhys >> 20), (unsigned)(m.ullAvailPageFile >> 20));
    return b + GpuMemoryText();
}

// every 30 s with bots playing: how many bot moves, and the time botassist took in them, in paths and in the frame hook
static int g_perfFrames = 0;            // server frames since the last report
static std::string HwPartsText(double span); // hitch_watch.inl
static void TextureReport();                 // texture_memory.inl

// Watches of the players that needn't run in every frame (at 500 frames a second they looked at 32 players 500 times):
// true once in `ms`.
static bool EveryMs(DWORD& last, DWORD ms)
{
    DWORD now = GetTickCount();
    if (now - last < ms)
        return false;
    last = now;
    return true;
}

static void PerfReport()
{
    g_perfFrames++;
    static double next = 0, since = 0;
    double now = PerfNow();
    if (!since)
        since = now, next = now + 30.0;
    if (now < next)
        return;
    double span = now - since;
    if (g_perfMoves > 0 && span > 1.0)
    {
        static int reports = 0;
        if (reports++ < 400)
            Log("perf: %.0f bot moves/s, botassist %.1f ms/s in them (%.0f us each), of which paths %.1f ms/s (%.0f/s); "
                "AreaAt %.0f/s; frame hook %.1f ms/s; %d areas, mode %d", g_perfMoves / span, g_perfMoveSec * 1000.0 / span,
                g_perfMoveSec * 1e6 / g_perfMoves, g_perfPathSec * 1000.0 / span, g_perfPaths / span, g_perfAreaAt / span,
                g_perfFrameSec * 1000.0 / span, (int)g_nav.areas.size(), GameMode());
        if (reports < 400)
        {
            std::string parts;
            char b[64];
            for (int i = 0; i < 6; i++)
            {
                snprintf(b, sizeof(b), "%s%s %.1f", i ? ", " : "", g_perfPartNames[i], g_perfPart[i] * 1000.0 / span);
                parts += b;
            }
            Log("perf: bot move hook by part (ms/s): %s", parts.c_str());
            Log("perf: frame hook by part (ms/s, %.0f frames/s): %s", g_perfFrames / span, HwPartsText(span).c_str());
            Log("perf: lines of sight %.1f ms/s (%.0f/s); %s", g_perfTraceSec * 1000.0 / span, g_perfTraces / span,
                MemoryUsed().c_str());
            TextureReport(); // texture_memory.inl
            Log("perf: stuck reports %d (a player in the way %d, something %d, nothing %d; %d of them held still)",
                g_stuckCounts[0] + g_stuckCounts[1] + g_stuckCounts[2], g_stuckCounts[0], g_stuckCounts[1], g_stuckCounts[2],
                g_stuckCounts[3]);
            Log("perf: ladders: %d climbs, %d waits for a turn, %d gave up waiting, %d turns lost", g_ladderCounts[0],
                g_ladderCounts[1], g_ladderCounts[2], g_ladderCounts[3]);
        }
    }
    for (double& d : g_perfPart)
        d = 0;
    g_perfMoves = g_perfPaths = g_perfAreaAt = g_perfTraces = 0;
    g_perfTraceSec = 0;
    for (int& c : g_stuckCounts)
        c = 0;
    for (int& c : g_ladderCounts)
        c = 0;
    g_perfMoveSec = g_perfPathSec = g_perfFrameSec = 0;
    g_perfFrames = 0;
    since = now;
    next = now + 30.0;
}

// ---------------------------------------------------------------- the game's own mesh: the same links closed
// In bomb defusal, hostage rescue and the zombie modes' zombie side the game's own bot code walks the bots, with its own
// copy of the same maps/<map>.nav. mp.dll keeps it as TheNavAreaList (0x121836d0, MSVC std::list<CNavArea*>: {head
// node, size}, nodes {next, prev, value}), each CNavArea (0x218 bytes, made at 0x1132bc50) with its id at +0x4, its
// middle at +0x20 and its links to the next areas as four std::list<NavConnect> at +0x1c8 (N, E, S, W, {head, size}
// each, a node's value the next CNavArea* after the load: LoadNavigationMap 0x1132b7d0, CNavArea::Load 0x1132a5d0).
// The links NavFixedScan closed (through something that never moves or breaks) are taken out of those lists too, so
// the game's own bots walk around the containers as well. Only when the game's areas are botassist's (same count, ids
// and middles), and never a link whose loss would cut a part of the mesh off (botassist's graph without them checked
// first). The nodes taken out are left allocated (a few KB a map: freeing them would need mp.dll's own allocator).
static const DWORD MP_NAV_AREA_LIST = 0x121836d0;
static const int NAVAREA_ID = 0x4, NAVAREA_CENTER = 0x20, NAVAREA_CONNECT = 0x1c8;
struct MsNode
{
    MsNode* next;
    MsNode* prev;
    void* value;
};
struct MsList
{
    MsNode* head;
    unsigned size;
};

// the game's areas into ids[]/areas[]/mids[] (at most cap): their count, -1 when unreadable or more than cap
static int GameNavAreas(unsigned* ids, unsigned char** areas, V3* mids, int cap)
{
    __try
    {
        MsList* list = (MsList*)(MP_NAV_AREA_LIST + g_mpDelta);
        if (!Readable(list, sizeof(MsList)) || !list->head || list->size == 0 || (int)list->size > cap)
            return -1;
        int n = 0;
        for (MsNode* node = list->head->next; node && node != list->head && n < cap; node = node->next)
        {
            unsigned char* a = (unsigned char*)node->value;
            if (!Readable(a, 0x218))
                return -1;
            ids[n] = *(unsigned*)(a + NAVAREA_ID);
            areas[n] = a;
            float* c = (float*)(a + NAVAREA_CENTER);
            mids[n] = V3{ c[0], c[1], c[2] };
            n++;
        }
        return n == (int)list->size ? n : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

// takes the link from -> to out of from's lists: true when found
#include "stock_bot_fixes.inl" // mistakes of the game's own bots put right (after Loner-Strike)

static bool GameNavUnlink(unsigned char* from, unsigned char* to)
{
    __try
    {
        for (int dir = 0; dir < 4; dir++)
        {
            MsList* list = (MsList*)(from + NAVAREA_CONNECT + dir * 8);
            if (!list->head)
                continue;
            unsigned steps = 0;
            for (MsNode* node = list->head->next; node && node != list->head && steps <= list->size; node = node->next, steps++)
                if (node->value == to)
                {
                    node->prev->next = node->next;
                    node->next->prev = node->prev;
                    list->size--;
                    return true;
                }
        }
        return false;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static int g_gameNavLevel = -1;
static void* g_gameNavHead = nullptr;
static unsigned g_gameNavSize = 0;
static float g_gameNavNext = 0;

static int UfFind(std::vector<int>& p, int x)
{
    while (p[x] != x)
        x = p[x] = p[p[x]];
    return x;
}

static std::string ShFmtMid(V3 m)
{
    char b[96];
    snprintf(b, sizeof(b), "at %.0f %.0f %.0f in the game's", m.x, m.y, m.z);
    return b;
}

// every second: once per load of the game's mesh (a new map, a new match), after botassist's own scan
static void GameNavFrame()
{
    float now = Now();
    if (!g_mpDelta || !g_nav.ok || g_nav.areas.empty() || (now < g_gameNavNext && now > g_gameNavNext - 2.0f))
        return;
    g_gameNavNext = now + 1.0f;
    MsList* list = (MsList*)(MP_NAV_AREA_LIST + g_mpDelta);
    if (!Readable(list, sizeof(MsList)) || !list->head || list->size == 0)
        return;
    if (g_gameNavLevel == g_nav.level && g_gameNavHead == list->head)
        return; // (done for this load of the game's mesh)
    NavBlockStart();
    NavFixedScan();
    if (g_navFixedScanLevel != g_nav.level)
        return;
    NavCliffStart();
    g_gameNavLevel = g_nav.level;
    g_gameNavHead = list->head;
    int base = (int)g_navBaseAreas;
    std::vector<unsigned> ids(base + 1);
    std::vector<unsigned char*> areas(base + 1);
    std::vector<V3> mids(base + 1);
    int n = GameNavAreas(ids.data(), areas.data(), mids.data(), base + 1);
    // the same mesh? (botassist may walk its own generated mesh on some maps: then the ids mean other areas)
    std::map<unsigned, int> gameById;
    for (int i = 0; i < n; i++)
        gameById[ids[i]] = i;
    // (the middles flat: the game's z is its box's middle, botassist's the floor under it)
    bool same = n == base;
    int bad = -1;
    for (int i = 0; same && i < base; i++)
    {
        auto g = gameById.find(g_nav.areas[i].id);
        same = g != gameById.end() && Len2D(mids[g->second] - g_nav.areas[i].center) < 2.0f;
        if (!same)
            bad = i;
    }
    if (!same)
    {
        if (bad >= 0)
        {
            auto g = gameById.find(g_nav.areas[bad].id);
            V3 b = g_nav.areas[bad].center;
            Log("game's mesh (%s): area id %u at %.0f %.0f %.0f in botassist's, %s", g_nav.map.c_str(), g_nav.areas[bad].id, b.x, b.y, b.z,
                g == gameById.end() ? "no such id in the game's" : ShFmtMid(mids[g->second]).c_str());
        }
        Log("game's mesh (%s): %d areas, botassist's %d: not the same mesh, the game's bots keep all their links", g_nav.map.c_str(), n, base);
        return;
    }
    // botassist's mesh without the closed links: a closed link between two parts nothing else joins is kept
    std::vector<int> parent(base);
    for (int i = 0; i < base; i++)
        parent[i] = i;
    for (int i = 0; i < base; i++)
        for (int dir = 0; dir < 4; dir++)
            for (int j : g_nav.areas[i].adj[dir])
                if (j >= 0 && j < base && !g_navFixed.count({ i, j }))
                    parent[UfFind(parent, i)] = UfFind(parent, j);
    int removed = 0, kept = 0;
    for (const auto& l : g_navFixed)
    {
        if (l.first >= base || l.second >= base)
            continue;
        if (UfFind(parent, l.first) != UfFind(parent, l.second))
        {
            kept++;
            continue;
        }
        unsigned char* from = areas[gameById[g_nav.areas[l.first].id]];
        unsigned char* to = areas[gameById[g_nav.areas[l.second].id]];
        removed += GameNavUnlink(from, to) ? 1 : 0;
    }
    Log("game's mesh (%s): %d links through things that never move or break taken out for the game's own bots (%d kept: "
        "the only way between two parts)", g_nav.map.c_str(), removed, kept);
}

#include "hitch_watch.inl" // the long frames in the log, and what they were doing
#include "taunt_menus.inl" // the taunts' menus that skip a number (#436)

static void HookedStartFrame()
{
    double gameStart = PerfNow();
    g_StartFrameTramp();
    double perfStart = PerfNow();
    HitchWatch(gameStart, perfStart - gameStart);
    __try
    {
        HwPart("the room's options");
        // asked for at the match's first frame, not when its first bot shows up: until then the last match's were in force, and
        // for the whole match in a room with no bots (issue 317: Gun Deathmatch's first weapon came from the last room's set)
        if (GameMode() >= 0)
        {
            LoadNav();
            UpdateMatchBots();
        }
        TauntMenusFrame(); // taunt_menus.inl
        GradeHookFrame(); // weapon_grades.inl: the rooms that ban the high-grade weapons
        FilterFrame(); // weapon_grades.inl: starting pistols the room's filter leaves out
        GradeMeleeFrame(); // weapon_grades.inl: a banned melee from the weapon set, swapped at the spawn (#225)
        FilterMenuFrame(); // weapon_filter_menu.inl: the buy menu keeps to the room's filter
        ZombieHealthFrame(); // zombie_health.inl: the rooms that set the zombies' health
        SafeZeFrame(); // zombie_economy.inl: the rooms whose zombie mode has an economy
        SafeLeftBehindFrame(); // modes/scenario_left_behind.inl
        ScenarioTurretsFrame(); // modes/scenario_turrets.inl
        SafeBossHealthFrame(); // boss_health.inl: the rooms that set the bosses' health
        BotCostumesFrame(); // bot_costumes.inl: the rooms whose bots wear no accessories
        StudioPlayerFrame(); // studio_player.inl: Studio rooms that set the players' health and armor
        SafeDcFrame(); // dice.inl: the rooms with dice or events
        DarknessFrame(); // darkness.inl: the zombie modes' rooms in the dark
        SafeMovementFrame(); // movement.inl: the rooms with parachutes or jumps in a row
        JrAsk(); // jump_rules.inl
        SafeJumpRules(g_jrServer);
        PassMatesFrame(); // pass_mates.inl
        SafeGoreFrame(); // gore.inl: the rooms with more blood
        SafeGibsFrame(); // gibs.inl: the rooms whose bodies burst
        BotSeatsFrame(); // bot_seats.inl
        SafeSpawnHome(); // spawn_room.inl
        SafeSpawnNowhere();
        DeadWatchFrame(); // dead_watch.inl: the dead who wait see through somebody alive
        EndlessFrame(); // endless_rounds.inl: the rooms whose match never ends
        HwPart("weapon boxes, console");
        WeaponBoxListFrame(); // first: before anything this frame hands out weapons
        TdmDropCleanupFrame();
        ConsoleFrame();
        CommandFile();
        HwPart("the mode's watch");
        static int lastFrameMode = -99;
        int fm = GameMode();
        bool runNonPvp = !(fm >= 0 && fm <= 7) || lastFrameMode != fm;
        lastFrameMode = fm;
        OmFrame(); // other_modes.inl: modes made with plugins
        SafeBcFrame(); // bot_chat.inl
        RoomTypeFrame(); // room_weapon_type.inl: the game's own bots in knife, AWP... matches
        if (runNonPvp)
        {
            ZSRiftWatch();
            Z4Watch();
            ZombieAiWatch(); // Zombie (24): the room's AI players all in (modes/zombie_ai.inl)
            ZB2Watch(); ZbClassicArmor();
            ZConWatch();
            ZWarWatch();
            ZtdWatch(); // modes/zombie_touchdown.inl: the flag's home and the goal placed, T bots made zombies
            UnionWatch(); // modes/zombie_union.inl: the match's win limit
            PhFrame();     // modes/prop_hunt.inl: the round, the hiders' choice of a prop
            TxFrame();     // modes/scenario_tx.inl: the AI players join and play
            HiddenWatch(); // modes/hidden.inl: the Joker's health, the bots' flashlights
            RespawnBuysWatch(); // respawn_buys.inl: a person's guns at each respawn (Hidden, Battle Rush, Zombie Union)
            UnionCensus(); // modes/zombie_union.inl: what the supply boxes are, once a map
            GdmWatch();
            SSWatch();
            PtnWatch();
            MaWatch(); // modes/metal_arena.inl: the bases, the robots' sounds
            SafeFyFrame(); // modes/fight_yard.inl: the guns each round starts with
            SafeSdFrame(); // modes/sudden_death.inl: the clock, the C4, one clip a gun
            BeastWatch();
            ShelterWatch();
            ItemWatch();
            AsWatch();
            HsWatch();
            ZtFrame();
            ScFrame();
            ZheWatch(); // modes/manhunt.inl: it starts without those who never get in
            ZgFrame();
            SafeAotFrame(); // modes/attack_on_titan.inl: the 3D Maneuver Gear
            BzFrame(); // modes/bazooka.inl: everyone gets the bazooka
            ChFrame(); // modes/challenge.inl: the person's runs of the course
            SsmFrame(); // modes/scenario_stuck_monsters.inl: monsters frozen in a corner moved out (#160)
            SdbFrame(); // modes/scenario_drop_boxes.inl: supply boxes out of reach (#159)
        }
        HwPart("personalities");
        SrwFrame(); // the scenarios' result window (modes/scenario_result.inl)
        CountsFrame(); // the scenarios' bar of items (modes/scenario_counts.inl)
        RetryFrame(); // a Round Retry that got no answer (modes/scenario_retry.inl)
        AfFrame(); // the host's own AI players: what they did, for the server (ai_friends.inl)
        PsFrame(ShelterActive(), CsoMatchOver()); // the personalities' match summary at its end (personality.inl)
        HwPart("navigation tools");
        NavToolsFrame();
        NavLiveFrame();
        HwPart("the game's mesh");
        GameNavFrame(); // the game's own mesh: the links through what never moves or breaks out (its own bots)
        HwPart("weapon balance");
        WbFrame();
        HwPart("the mods' weapons and looks");
        SafeCwFrame();  // custom_weapons.inl: the custom weapons in hand
        SafeCgFrame();  // custom_guns.inl: the guns of the mods
        ConnectionFrame(); // connection_lost.inl
        SlowLinksFrame();  // slow_links.inl
        SafeCsFrame();  // custom_shots.inl: what they fired
        SafeRcFrame();  // recoil.inl: how much the weapons kick
        SafeClickFrame(); // click_log.inl
        SafeMiFrame();  // mod_items.inl: what the players have on in their inventory
        NchModels();    // new_characters.inl: the models of Nexon's last characters
        SafeCeFrame();  // custom_enemies.inl: what the enemies of the mods fire, and how they end
        SafeBigBattleFrame(); // modes/big_battle.inl: as many soldiers as people
        SafeNwFrame();  // no_way_out.inl: Adamant's attacks, the silos
        SafeClFrame();  // custom_looks.inl: the characters, accessories and pets of the mods
        SafeMpFrame();  // mod_paints.inl: the mods' paints that change the model
        HwPart("weapon fixes");
        WarFanFrame();
        GrenadeFixFrame();
        SfFrame();
        HostIdleHere(); // host_idle.inl
        HwPart("play record");
        PlayRecFrame(); // play_record.inl: off unless botassist.ini [PlayData] Enabled=1
        HwPart("Studio guns");
        StudioGunsFrame();
        HwPart("reports, match events");
        CrowdReport();
        static DWORD tutorAt = 0, eventsAt = 0;
        if (EveryMs(tutorAt, 50))
        {
            TutorialFrame();
            TutorAmmoNoticeFrame();
        }
        if (EveryMs(eventsAt, 20)) // (a death is seen between two spawns)
            MatchEventsFrame();
        PendingKicksFrame();
        HwPart("barricades");
        if (CoopMode())
        {
            UpdateBarricades(); // zombies against barricades, bots or not
            ZbsTargetGuard();
        }
        else
            g_zbsAimed.clear();
    }
    __except (ExceptNote(GetExceptionInformation(), "the frame hook", g_faultsFrame))
    {
    }
    HwPart("");
    g_lastHookSec = PerfNow() - perfStart;
    g_perfFrameSec += g_lastHookSec;
    PerfReport();
}

static void InstallRadioFilter(DWORD delta); // below
static void InstallFrameHook(DWORD delta)
{
    if (g_StartFrameTramp)
        return;
    unsigned char* sf = (unsigned char*)(MP_STARTFRAME + delta);
    static const unsigned char sfCode[] = { 0x8b, 0x0d };
    if (!memcmp(sf, sfCode, 2))
        g_StartFrameTramp = (void (*)())DetourCdecl(sf, 6, (void*)HookedStartFrame);
    Log("frame hook: %s", g_StartFrameTramp ? "on" : "NOT hooked (unexpected code)");
    InstallRadioFilter(delta);
    InstallRoundEndHook(delta);
    InstallTeamPlay(); // team_play.inl: the VIP
    InstallHiddenBlow(); // modes/hidden.inl: the Betrayer's melee weapons
}

// ---------------------------------------------------------------- bots' radio: no "Get in position and wait for my go"
// CBasePlayer::Radio 0x114c7700 (thiscall: message id "%!MRAD_...", text "#...", pitch, show icon; ret 0x10). The game's bots
// send "%!MRAD_GETINPOS" (0x113f40c7, 0x113f67ff) again and again in every mode: a bot's is dropped, a player's goes through.
// The rest of a bot's radio is spaced out: the same message from the same bot once in 20 s, from its team once in 5 s
// (one bot said "Enemy spotted" over and over, in every mode, until players muted the bots; issue #76's test, 2026-11-29).
static const float RADIO_BOT_GAP = 20.0f, RADIO_TEAM_GAP = 5.0f;
typedef void(__fastcall* RadioFn)(void* player, void* edx, const char* id, const char* text, int pitch, int icon);
static RadioFn g_RadioTramp;

// a bot's radio message said again too soon (RADIO_BOT_GAP by it, RADIO_TEAM_GAP by its team): dropped
static bool BotRadioTooSoon(void* player, const char* id)
{
    unsigned char* pev = Readable((unsigned char*)player + 8, 4) ? *(unsigned char**)((unsigned char*)player + 8) : nullptr;
    if (!cfg.enabled || !id || !pev || !Readable(pev + EV_FLAGS, 4) || !(*(int*)(pev + EV_FLAGS) & FL_FAKECLIENT))
        return false;
    static std::map<std::pair<void*, std::string>, float> byBot;
    static std::map<std::pair<int, std::string>, float> byTeam;
    static int level = -1, dropped = 0;
    if (level != g_nav.level)
        level = g_nav.level, byBot.clear(), byTeam.clear();
    float now = Now();
    int team = Readable((unsigned char*)player + PLAYER_TEAM, 4) ? *(int*)((unsigned char*)player + PLAYER_TEAM) : 0;
    auto b = byBot.find({ player, id });
    auto t = byTeam.find({ team, id });
    bool botSoon = b != byBot.end() && now >= b->second && now - b->second < RADIO_BOT_GAP;
    bool teamSoon = t != byTeam.end() && now >= t->second && now - t->second < RADIO_TEAM_GAP;
    if (botSoon || teamSoon)
    {
        if (dropped++ < 5)
            Log("radio: a bot's %s dropped (said %s)", id, botSoon ? "by it less than 20 s ago" : "by its team less than 5 s ago");
        return true;
    }
    byBot[{ player, id }] = now;
    byTeam[{ team, id }] = now;
    return false;
}

static void __fastcall HookedRadio(void* player, void* edx, const char* id, const char* text, int pitch, int icon)
{
    __try
    {
        if (cfg.enabled && id && !_stricmp(id, "%!MRAD_GETINPOS"))
        {
            unsigned char* pev = Readable((unsigned char*)player + 8, 4) ? *(unsigned char**)((unsigned char*)player + 8) : nullptr;
            if (pev && Readable(pev + EV_FLAGS, 4) && (*(int*)(pev + EV_FLAGS) & FL_FAKECLIENT))
            {
                static int reports = 0;
                if (reports++ < 3)
                    Log("radio: a bot's \"Get in position and wait for my go\" dropped");
                return;
            }
        }
        if (BotRadioTooSoon(player, id))
            return;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    g_RadioTramp(player, edx, id, text, pitch, icon);
}

static void InstallRadioFilter(DWORD delta)
{
    if (g_RadioTramp)
        return;
    unsigned char* fn = (unsigned char*)(MP_PLAYER_RADIO + delta);
    static const unsigned char code[] = { 0x55, 0x8b, 0xec, 0x6a, 0xff, 0x68 }; // push ebp; mov ebp, esp; push -1; push imm32
    if (Readable(fn, 10) && !memcmp(fn, code, sizeof(code)))
        g_RadioTramp = (RadioFn)DetourCdecl(fn, 10, (void*)HookedRadio);
    Log("bots' radio filter: %s", g_RadioTramp ? "on (no \"Get in position\"; the rest once in 20 s per bot, 5 s per team)" : "NOT hooked (unexpected code)");
}

// ---------------------------------------------------------------- orders in the other modes
// follow / cover me: back to a formation spot near the commander when it got farther than that; hold: stay on
// the spot (it can still turn and shoot); go / take point: the game's AI again. Movement is given relative to
// the view the game's AI chose this command.
// a step towards a goal. false: it's there
static bool OrderWalk(void* bot, BotState& st, V3 goal, float arrive, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    V3 pos = Origin(bot);
    float now = Now();
    bool onLadder = F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY;
    bool ladderActive = onLadder || st.climbing || now < st.ladderWaitUntil || now < st.exitHoldUntil || now < st.climbDismountUntil;
    V3 wp;
    if (!NextWaypoint(bot, st, pos, goal, arrive, wp, true))
        return false;
    int wpFlag = st.pathIndex < st.pathFlags.size() ? st.pathFlags[st.pathIndex] : 0;
    bool isLadderWp = (wpFlag > 0 && wpFlag <= (int)g_ladders.size()) ||
                      (wpFlag >= NAV_EXIT_FLAG && (wpFlag - NAV_EXIT_FLAG) / 2 < (int)g_ladderExits.size());
    bool onLadderPath = ladderActive || isLadderWp;
    float moveYaw = YawOf(wp - pos);
    if (!onLadderPath && wp.z > pos.z + 24.0f && Len2D(wp - pos) < 120.0f)
        buttons |= IN_JUMP;
    moveYaw = WalkYaw(bot, pos, moveYaw, 40.0f);
    if (now < st.ladderWaitUntil || Len2D(pos - st.lastPos) > 24.0f || (onLadder && fabsf(pos.z - st.lastPos.z) > 24.0f))
    {
        st.lastPos = pos;
        st.lastProgress = now;
    }
    else if (now - st.lastProgress > 1.0f)
    {
        st.lastProgress = now;
        st.nextRepath = 0;
        if (!onLadderPath)
            buttons |= IN_JUMP;
    }
    float rel = (moveYaw - viewYaw) / RAD;
    fwd = cosf(rel) * 250.0f;
    side = -sinf(rel) * 250.0f;
    return true;
}

static bool OrderedMove(void* bot, BotState& st, float viewYaw, float& fwd, float& side, unsigned short& buttons)
{
    OrderTeamCheck(bot, st);
    if (!st.ordered || st.order == ORDER_INDEPENDENT)
        return false;
    V3 pos = Origin(bot);
    float now = Now();
    bool onLadder = F<int>(Vars(bot), EV_MOVETYPE) == MOVETYPE_FLY;
    bool ladderActive = onLadder || st.climbing || now < st.ladderWaitUntil || now < st.exitHoldUntil || now < st.climbDismountUntil;
    V3 goal;
    float arrive;
    if (st.order == ORDER_HOLD)
    {
        goal = st.holdSpot;
        arrive = 48.0f;
    }
    else
    {
        void* leader = st.commander;
        if (!leader || !IsHuman(leader) || !Alive(leader) || TeamOf(leader) != TeamOf(bot))
            return false;
        float dist = st.order == ORDER_ESCORT ? 100.0f : cfg.followDistance;
        if (!ladderActive && Len2D(Origin(leader) - pos) < dist + 90.0f && fabsf(Origin(leader).z - pos.z) < 80.0f)
            return false; // close enough: the game's AI does the rest
        goal = FormationSpot(leader, st.slot, dist);
        arrive = 60.0f;
    }
    if (OrderWalk(bot, st, goal, arrive, viewYaw, fwd, side, buttons))
        return true;
    if (st.order != ORDER_HOLD)
        return false;
    fwd = side = 0; // on the spot: stay
    return true;
}

// a bot that took its room AI player after choosing its character gets the room's character now
static void ApplyRoomCharacter(void* bot, BotState& bs)
{
    MatchBot* rb = RoomBotOf(bot, bs);
    // with the appearance hook the character is chosen when the bot is created (joinclass in game is refused)
    if (!rb || rb->character <= 0 || bs.appliedClass == rb->character || !g_ClientCommandTrampoline ||
        g_ChooseAppearanceTrampoline)
        return;
    if (!CharacterGoes(rb->character, TeamOf(bot)))
    {
        bs.appliedClass = rb->character; // don't try again
        Log("bot '%s': character %d is of the other team: not used", rb->name.c_str(), rb->character);
        return;
    }
    unsigned char* v = Vars(bot);
    bs.appliedClass = rb->character;
    char id[16];
    snprintf(id, sizeof(id), "%d", rb->character);
    const char* before = String(F<int>(v, 0xc8));
    std::string was = before ? before : "";
    FakeCommand(bot, "joinclass", id);
    const char* after = String(F<int>(v, 0xc8));
    Log("bot %d '%s': room character %d (model %s -> %s)", bs.slot, rb->name.c_str(), rb->character, was.c_str(),
        after ? after : "");
}

// The game's own AI (every PvP mode) aims and reacts by the bot's BotProfile (CBot::m_profile, player +0x3700;
// profiles are shared by every bot with the same name). A room AI player with a skill gets its own copy:
//   +0x08 skill 0..1 (aim error: 1 = none), +0x64 reaction time (BotProfile.db value - 0.1), +0x68 attack delay.
// Skill 0..7 -> the game's own templates in testbotprofile.db (Easy, Fair, Normal, Tough, Hard, VeryHard, Expert,
// Elite). It was a straight line from skill 0.2 / attack delay 0.7 s to skill 1 / reaction 0 / delay 0: Very Easy aimed
// better than the game's Easy and the top level better than its Elite ("one-shots on Very Easy", reports 2026-11-26).
static const float ROOM_SKILL[8][3] = {
    // skill, reaction (file value - 0.1), attack delay
    { 0.00f, 0.40f, 1.50f }, // Easy
    { 0.25f, 0.30f, 1.00f }, // Fair
    { 0.50f, 0.30f, 0.70f }, // Normal
    { 0.60f, 0.20f, 0.35f }, // Tough
    { 0.75f, 0.15f, 0.00f }, // Hard
    { 0.80f, 0.15f, 0.00f }, // VeryHard
    { 0.90f, 0.10f, 0.00f }, // Expert
    { 1.00f, 0.10f, 0.00f }, // Elite
};
static const int PLAYER_BOT_PROFILE = 0x3700;
static const int PROFILE_COPY = 0x200;
// Its personality (personality.inl) in the same copy, read where the game's AI plays (bomb defusal, hostage rescue,
// deathmatch, the zombie side...). BotProfile's fields, from the BotProfile.db parser (mp.dll 0x11319b85..0x11319e21,
// each "value / 100.0" from the file): +0x04 aggression (fstp [ebx+4]), +0x08 skill, +0x0c teamwork (fstp [ebx+0xc]),
// +0x64 reaction time, +0x68 attack delay. Aggression and teamwork are the bot's own; skill, reaction and attack delay
// stay the room's difficulty (or the profile's own) bent by its aim and reaction like botassist's own aim (PsAim).
static const int PROFILE_AGGRESSION = 0x04, PROFILE_SKILL = 0x08, PROFILE_TEAMWORK = 0x0c, PROFILE_REACTION = 0x64,
                 PROFILE_ATTACK_DELAY = 0x68;
static unsigned PsStamp(const Personality& p)
{
    unsigned h = 2166136261u;
    for (float v : { p.aggression, p.caution, p.patience, p.teamwork, p.aim, p.reaction })
        h = (h ^ (unsigned)(v * 1000.0f)) * 16777619u;
    return h ? h : 1;
}
static void PsProfile(unsigned char* prof, const Personality& p)
{
    *(float*)(prof + PROFILE_AGGRESSION) = p.aggression;
    *(float*)(prof + PROFILE_TEAMWORK) = p.teamwork;
    float sk = *(float*)(prof + PROFILE_SKILL) + (p.aim - 0.5f) * 0.3f;
    *(float*)(prof + PROFILE_SKILL) = sk < 0.0f ? 0.0f : sk > 1.0f ? 1.0f : sk;
    float react = 1.45f - 0.9f * p.reaction;
    *(float*)(prof + PROFILE_REACTION) *= react;
    *(float*)(prof + PROFILE_ATTACK_DELAY) *= react;
}
static bool SetRoomProfile(unsigned char* player, BotState& bs, int skill, float* was, const Personality* ps = nullptr)
{
    __try
    {
        unsigned char** slot = (unsigned char**)(player + PLAYER_BOT_PROFILE);
        unsigned char* cur = *slot;
        if (!cur)
            return false;
        if (cur != bs.ownProfile)
        {
            float s = *(float*)(cur + 8), r = *(float*)(cur + 0x64);
            if (!(s >= 0.0f && s <= 1.0f) || !(r >= -1.0f && r <= 5.0f))
                return false; // not a BotProfile
            // (the game's is smaller than ours: with one at the end of the heap's memory the copy failed, time after time, and that
            // bot never had the room's difficulty, 2026-12-24)
            MEMORY_BASIC_INFORMATION mem = {};
            VirtualQuery(cur, &mem, sizeof(mem));
            size_t there = (std::min)((size_t)PROFILE_COPY, (size_t)((unsigned char*)mem.BaseAddress + mem.RegionSize - cur));
            memset(bs.ownProfile, 0, PROFILE_COPY);
            memcpy(bs.ownProfile, cur, there);
            memcpy(bs.ownProfile + PROFILE_COPY, bs.ownProfile, PROFILE_COPY); // (the profile as it came: the base when the room has no skill)
        }
        was[0] = *(float*)(bs.ownProfile + 8);
        was[1] = *(float*)(bs.ownProfile + 0x64);
        was[2] = *(float*)(bs.ownProfile + 0x68);
        if (skill >= 0)
        {
            const float* t = ROOM_SKILL[skill > 7 ? 7 : skill];
            *(float*)(bs.ownProfile + 8) = t[0];
            *(float*)(bs.ownProfile + 0x64) = t[1];
            *(float*)(bs.ownProfile + 0x68) = t[2];
        }
        else
        {
            const unsigned char* orig = bs.ownProfile + PROFILE_COPY;
            for (int off : { PROFILE_AGGRESSION, PROFILE_SKILL, PROFILE_TEAMWORK, PROFILE_REACTION, PROFILE_ATTACK_DELAY })
                *(float*)(bs.ownProfile + off) = *(const float*)(orig + off);
        }
        if (ps)
            PsProfile(bs.ownProfile, *ps);
        *slot = bs.ownProfile;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void ApplyRoomSkill(void* bot, BotState& bs)
{
    MatchBot* rb = RoomBotOf(bot, bs);
    if (!rb)
        return;
    // Zombie Conquest: a room AI player without a skill of its own plays hard whatever the room's difficulty
    int skill = rb->skill < 0 && GameMode() == MODE_ZCON ? ZCON_SKILL : rb->skill;
    // (its personality too, with or without a room skill: personality.inl; not before it has its room name: the traits
    // come from the name, and under the game's name it got first each bot's profile was written twice, 2026-11-29)
    const char* nn = String(F<int>(Vars(bot), EV_NETNAME));
    bool named = nn && !_stricmp(nn, rb->name.c_str());
    const Personality& ps = PersonalityOf(bot);
    bool usePs = named && (g_roomOpts.advancedPvp || rb->own); // (the room's advanced AI off: the profile as before, no traits)
    unsigned traits = usePs ? PsStamp(ps) : 0; // (0: the room skill alone for now)
    unsigned char* player = (unsigned char*)PrivateOf(bot);
    if (!player || IsBadReadPtr(player + PLAYER_BOT_PROFILE, 4))
        return;
    unsigned char* cur = *(unsigned char**)(player + PLAYER_BOT_PROFILE);
    if (cur && cur == bs.ownProfile && bs.ownSkill == skill && bs.ownTraits == traits)
        return;
    if (!bs.ownProfile)
        bs.ownProfile = new unsigned char[PROFILE_COPY * 2];
    float was[3] = {};
    if (!SetRoomProfile(player, bs, skill, was, usePs ? &ps : nullptr))
    {
        static int fails = 0;
        if (fails++ < 5)
            Log("bot '%s': no bot profile at +0x%x: room skill not applied", rb->name.c_str(), PLAYER_BOT_PROFILE);
        bs.ownSkill = skill; // don't try every frame
        bs.ownTraits = traits;
        return;
    }
    bs.ownSkill = skill;
    bs.ownTraits = traits;
    if (!named)
        return; // (logged once it has its name and its personality)
    Log("bot %d '%s': room skill %d and its personality (%s) in its profile: skill %.2f -> %.2f, reaction %.2f -> %.2f, attack "
        "delay %.2f -> %.2f, aggression %.2f, teamwork %.2f", bs.slot, rb->name.c_str(), skill, PsKind(ps).c_str(), was[0],
        *(float*)(bs.ownProfile + PROFILE_SKILL), was[1], *(float*)(bs.ownProfile + PROFILE_REACTION), was[2],
        *(float*)(bs.ownProfile + PROFILE_ATTACK_DELAY), *(float*)(bs.ownProfile + PROFILE_AGGRESSION),
        *(float*)(bs.ownProfile + PROFILE_TEAMWORK));
}

// the launcher's own zombie-mode list (read out of its .data, 2026-12-01: 0x777000): 25 entries. botassist's old
// list (24) both had wrong members ({15,17,28,37,52,59} are not zombie modes there) and lacked real ones
// ({11,13,41,46,47,55,60}): fixed here once for every caller (ZombieMode is also the team-swap guard's, so the
// list is above it). The launcher's co-op/scenario list (0x777100) is {15,17,48,59}; botassist's own co-op
// handling keeps using the CoopModes ini (bot spawns), not this.
static const int ZOMBIE_MODES[] = { 8, 9, 11, 13, 14, 20, 24, 29, 30, 32, 35, 36, 41, 43, 44, 45, 46, 47, 51,
                                   54, 55, 56, 57, 58, 60 };

// Modes that swap the teams in the middle of the match give everyone the default character of the new team
// (mp.dll 0x114d66e1: class number = class table vfunc 0x24(team), male, then player vfunc 0x220 sets the model).
// A bot that ends up on the other team with that default character gets a character of its new team instead:
// its room character if it fits, else one from its filter or any (half men, half women). Zombie modes are left
// alone (infection changes the team and the model).
// the weapons' numbers (scifi_weapons.inl, gun_fixes.inl) use the launcher's list alone
static bool LauncherZombieMode(int mode)
{
    for (int z : ZOMBIE_MODES)
        if (mode == z)
            return true;
    return false;
}
// the bots' (character fix, fleeing, crowd reports) keep the modes they were made for on top of it: the
// scenarios and Zombie Disaster Zone (15, 17, 59), Zombie Shelter (28, 52) and Hide and Seek (37)
static bool ZombieMode(int mode)
{
    static const int botsToo[] = { 15, 17, 28, 37, 52, 59 };
    for (int z : botsToo)
        if (mode == z)
            return true;
    return LauncherZombieMode(mode);
}

typedef int(__fastcall* TeamDefaultClassFn)(void* table, void* edx, int team);
typedef void(__fastcall* PlayerVoidFn)(void* player, void* edx);
// the class number of the team's default character, or -1
static int TeamDefaultClass(int team)
{
    __try
    {
        void* owner = *(void**)(MP_CLASS_OWNER + g_mpDelta);
        void* table = owner ? *(void**)((unsigned char*)owner + 0x1f8) : nullptr;
        return table ? ((TeamDefaultClassFn)(*(void***)table)[0x24 / 4])(table, nullptr, team) : -1;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return -1;
    }
}

// what the team swap does, with our class: class number (+0xcd4, +0x1fb8), sex (+0x1fb5 bit 0, +0x2155), model
static bool SetPlayerClass(unsigned char* player, int number, int male)
{
    __try
    {
        *(int*)(player + 0xcd4) = number;
        *(int*)(player + 0x1fb8) = number;
        player[0x1fb5] = (unsigned char)((player[0x1fb5] & ~1) | (male ? 1 : 0));
        player[0x2155] = (unsigned char)(male ? 1 : 0);
        ((PlayerVoidFn)(*(void***)player)[0x220 / 4])(player, nullptr);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

static void ApplyTeamCharacter(void* bot, BotState& bs)
{
    int team = TeamOf(bot);
    if (team != 1 && team != 2)
        return;
    if (!bs.charTeam)
    {
        bs.charTeam = team; // the character it was created with
        return;
    }
    unsigned char* player = (unsigned char*)PrivateOf(bot);
    if (!player || IsBadReadPtr(player + 0xcd4, 4) || ZombieMode(GameMode()))
    {
        bs.charTeam = team;
        return;
    }
    float now = Now();
    if (team == bs.charTeam && (bs.appliedClass <= 0 || now - bs.charFixAt < 2.0f))
        return;
    int current = *(int*)(player + 0xcd4);
    int def = TeamDefaultClass(team);
    if (def <= 0 || current != def)
        return; // not swapped yet (or it already has a character of its own)
    MatchBot* rb = RoomBotOf(bot, bs);
    int id = 0;
    if (team == bs.charTeam)
    {
        // same team, back on the team's default character (a new round of Team Deathmatch did it): its own again
        int want = bs.appliedClass;
        if (!CharacterGoes(want, team) || !CharacterClassNumber(want) || CharacterClassNumber(want) == def)
            return;
        id = want;
    }
    else if (rb && rb->character > 0 && CharacterGoes(rb->character, team) && CharacterClassNumber(rb->character))
        id = rb->character;
    else
    {
        std::vector<int> pool;
        if (rb)
            for (int c : rb->allowCharacter)
                if (CharacterGoes(c, team) && CharacterClassNumber(c))
                    pool.push_back(c);
        if (pool.empty() && cfg.randomCharacters)
            pool = cfg.characters[team];
        if (pool.empty())
            return;
        id = PickCharacter(pool, team);
    }
    int number = CharacterClassNumber(id);
    int sex = CharacterSex(id);
    bool swapped = team != bs.charTeam;
    bs.charTeam = team;
    bs.charFixAt = now;
    if (!number || !SetPlayerClass(player, number, sex != 0))
        return;
    bs.appliedClass = id;
    static int reports = 0;
    if (reports++ < 60)
        Log("bot %d '%s' %s team %d: character %d (class %d) instead of the team's default %d", bs.slot,
            rb ? rb->name.c_str() : "?", swapped ? "swapped to" : "put back on its own character on", team, id, number, def);
}

// ---------------------------------------------------------------- hooks
// ---------------------------------------------------------------- crossing the map: ladders and jumps
// Runs for every bot after its mode's driver (they all walk paths through NextWaypoint), so climbing and jumping work the
// same in every mode:
//  - a ladder of the path (FindPath's flagged waypoint): walk into it, look up (or down) and hold forward until the floor of
//    the other end; at the top, over the lip towards where it steps off
//  - a ledge too high to walk up, up to 60 units (a crouch jump: the legs tucked in the air clear 18 more than a jump), on the
//    way to a waypoint above: jump
//  - a gap: no floor (or a fall) just ahead and the waypoint across it, at most 240 away and not above a jump: a running jump
//  - the mesh's "jump" areas: jump into them; "no jump" areas: no jumping at all
//  - every jump tucks the legs in the air (duck 0.1 to 0.5 s after it)
static const int NAV_EV_MOVETYPE = 0x118, NAV_MOVETYPE_FLY = 5, FL_ONGROUND = 0x200, FL_DUCKING = 0x4000;
static const float JUMP_RISE = 60.0f, GAP_JUMP_MAX = 240.0f;

// the floor under a point (z), or -1e9 when there's none within depth; hurts: it is in a hurt zone
static float FloorUnder(void* bot, V3 at, float depth, bool& hurts)
{
    TraceResult tr;
    hurts = false;
    if (Trace(at, at - V3{ 0, 0, depth }, bot, 1, tr) || tr.fStartSolid || tr.fAllSolid)
        return -1e9f;
    V3 f{ tr.vecEndPos[0], tr.vecEndPos[1], tr.vecEndPos[2] };
    hurts = InHurtZone(f + V3{ 0, 0, 8 }, 0.0f);
    return f.z;
}

static void NavJump(BotState& st, unsigned short& buttons, float now, const char* why, V3 pos)
{
    buttons |= IN_JUMP;
    st.jumpAt = now;
    st.gapJumpAt = now;
    AiJump(st.edict, st, why, pos); // (ai_debug: how it went)
    static int reports = 0, reportLevel = -1;
    if (reportLevel != g_nav.level)
        reportLevel = g_nav.level, reports = 0;
    if (reports++ < 60)
        Log("bot %d jumps (%s) at (%.0f %.0f %.0f)", st.slot, why, pos.x, pos.y, pos.z);
}

#include "ledge_jump.inl" // onto a high step: on its feet, rested, straight

// the mover of a deck: the entity of its class and size closest to `around` (its bounds are the model's grown by 1 on each side)
static void* DeckEntity(const NavDeck& d, V3 around, float radius)
{
    void* best = nullptr;
    float bestDist = 1e30f;
    ForEntitiesNear(around, radius, [&](void* e) {
        if (d.cls != ClassName(e))
            return;
        unsigned char* v = Vars(e);
        V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
        V3 s = hi - lo;
        if (fabsf(s.x - d.size.x) > 6.0f || fabsf(s.y - d.size.y) > 6.0f || fabsf(s.z - d.size.z) > 6.0f)
            return;
        float dist = Len((lo + hi) * 0.5f - around);
        if (dist < bestDist)
        {
            bestDist = dist;
            best = e;
        }
    });
    return best;
}
static V3 DeckFloor(const NavDeck& d, void* e) // the middle of the mover's floor where it is now
{
    unsigned char* v = Vars(e);
    V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
    return V3{ (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, hi.z - 1.0f - d.sink };
}
static bool OnDeck(const NavDeck& d, void* e, V3 feet)
{
    unsigned char* v = Vars(e);
    V3 lo = Vec((float*)(v + EV_ABSMIN)), hi = Vec((float*)(v + EV_ABSMAX));
    float floor = hi.z - 1.0f - d.sink;
    return feet.x > lo.x && feet.x < hi.x && feet.y > lo.y && feet.y < hi.y && feet.z > floor - 12.0f && feet.z < floor + 30.0f;
}

// one frame of a ride: true when it moved the bot (NavTraverse stops there)
static bool NavRideStep(void* bot, BotState& st, const NavRide& r, V3 pos, V3 feet, float& fwd, float& side, unsigned short& buttons)
{
    float now = Now();
    float viewYaw = F<float>(Vars(bot), EV_VANGLE + 4);
    auto walkTo = [&](V3 p, float speed) {
        float rel = (YawOf(p - pos) - viewYaw) / RAD;
        fwd = cosf(rel) * speed;
        side = -sinf(rel) * speed;
    };
    static int reports = 0, reportLevel = -1;
    if (reportLevel != g_nav.level)
        reportLevel = g_nav.level, reports = 0;
    st.rideUntil = now + 1.0f;
    if (r.kind == 2)
    {
        // a teleport: into the trigger; on the other side NextWaypoint is at the way off already
        walkTo(r.on, 250.0f);
        if (Len2D(r.on - pos) < 24.0f)
            walkTo(r.on + (r.on - pos) * 4.0f, 250.0f);
        return true;
    }
    if (r.deckFrom < 0 || r.deckFrom >= (int)g_navDecks.size())
        return false;
    const NavDeck& from = g_navDecks[r.deckFrom];
    void* mover = DeckEntity(from, pos, 2000.0f);
    if (!mover)
        return false; // gone (a train that left for good): the path goes elsewhere next time
    V3 deck = DeckFloor(from, mover);
    if (OnDeck(from, mover, feet))
    {
        // aboard: to its middle, and stay
        if (Len2D(deck - pos) > 24.0f)
            walkTo(deck, 120.0f);
        else
            fwd = side = 0;
        buttons &= ~(IN_JUMP | IN_DUCK);
        if (reports++ < 40 && Len2D(deck - pos) <= 24.0f && Len(deck - from.at) < 8.0f)
            Log("bot %d is aboard the %s at (%.0f %.0f %.0f), going to (%.0f %.0f %.0f)", st.slot, from.cls.c_str(), deck.x,
                deck.y, deck.z, r.off.x, r.off.y, r.off.z);
        return true;
    }
    bool here = Len2D(deck - from.at) < 12.0f && fabsf(deck.z - from.at.z) < 10.0f;
    float edge = max(fabsf(pos.x - from.at.x) - from.size.x * 0.5f, fabsf(pos.y - from.at.y) - from.size.y * 0.5f);
    if (here)
    {
        // it's at this stop: on board (a jump if its floor is higher than this one)
        walkTo(from.at, 250.0f);
        if (from.at.z > feet.z + 18.0f && edge < 48.0f && now - st.jumpAt > 0.8f)
        {
            st.jumpAt = now;
            buttons |= IN_JUMP;
        }
        return true;
    }
    // not here yet: wait by its edge (the shaft or the track is no floor)
    if (edge > 72.0f)
        walkTo(from.at, 200.0f);
    else
        fwd = side = 0;
    return true;
}

// ---- ladders in turn (crowding.inl decides): every bot whose path went up a ladder walked into it at once, so five bots
// on zm_chosun's ladders pushed into each other, the ones climbing up into the ones coming down. A bot within
// LADDER_QUEUE of a ladder on its path waits while someone is on it the other way (or stopped, or still at this end),
// or another bot walking up to it is nearer: LADDER_WAIT_BACK from the ladder, out of the way of whoever gets off.
// After LadderWaitLimit (8 s, 3 s more for each bot ahead of it, at most 20) it takes another way if there is one (the
// ladder's ends cost NAV_AVOID_COST), else this ladder without waiting. One at the foot that doesn't get on for
// LADDER_TURN_TIME (zm_chosun: a bot tried to get on at the top 12 times in 15 s) loses its turn, and the next one goes.
static const float LADDER_QUEUE = 200.0f, LADDER_WAIT_BACK = 96.0f;
struct LadderApproach
{
    void* bot;
    int ladder;
    float dist;
    long long key;
    float at;
    bool waiting = false;    // it waited for its turn last move
    float best = 0, bestAt = 0; // its nearest to the ladder, and when it last got LADDER_CLOSER nearer (or waited)
    bool lostLogged = false;
};
static std::vector<LadderApproach> g_ladderQueue; // bots walking up to a ladder, refreshed each move
#include "bodies_pass.inl" // players of one side walk through each other: no turns then

// 2D distance from p to the ladder's brush
static float LadderGap(const NavLadder& l, V3 p)
{
    float dx = p.x < l.lo.x ? l.lo.x - p.x : p.x > l.hi.x ? p.x - l.hi.x : 0.0f;
    float dy = p.y < l.lo.y ? l.lo.y - p.y : p.y > l.hi.y ? p.y - l.hi.y : 0.0f;
    return sqrtf(dx * dx + dy * dy);
}

// What the line at a ladder adds to a way over it (FindPath). cs_assault, 15 bots of one team (#200, 2026-12-22): all of them took
// the ladder to the roof, 8 to 14 stood at its foot for minutes and 19 got up in 510 s
static float LadderQueueCost(int ladder, V3 from, float now)
{
    if (g_ladderQueue.empty())
        return 0.0f;
    float mine = LadderGap(g_ladders[ladder], from);
    int ahead = 0;
    for (const LadderApproach& a : g_ladderQueue)
        ahead += a.ladder == ladder && now >= a.at && now - a.at <= 1.0f && a.dist + LADDER_TIE < mine; // (never itself)
    return LadderLineCost(ahead);
}

// true: the bot waits this move (fwd/side set)
static bool LadderQueueWait(void* bot, BotState& st, V3 pos, V3 feet, const float* aim, float& fwd, float& side,
                            unsigned short& buttons, float now)
{
    int ladder = -1;
    bool up = false;
    size_t last = (std::min)(st.path.size() - 1, st.pathIndex + 2);
    for (size_t k = st.pathIndex; k <= last && k < st.pathFlags.size(); k++)
    {
        int f = st.pathFlags[k];
        if (f > 0 && f <= (int)g_ladders.size())
        {
            ladder = f - 1;
            up = st.path[k].z > feet.z;
            break;
        }
        if (f >= NAV_EXIT_FLAG && (f - NAV_EXIT_FLAG) / 2 < (int)g_ladderExits.size())
        {
            // a way off it halfway: the same ladder, climbed from its foot or its top
            ladder = g_ladderExits[(f - NAV_EXIT_FLAG) / 2].ladder;
            up = ((f - NAV_EXIT_FLAG) & 1) == 0;
            break;
        }
        if (f)
            break; // a ride or a drawn link comes first
    }
    if (now - st.ladderWaitLast > 0.5f || now < st.ladderWaitLast)
        st.ladderWaitSince = -1; // (it wasn't waiting a moment ago)
    if (ladder < 0 || BodiesPass())
        return false;
    bool skipQueue = ladder == st.ladderSkip && now < st.ladderSkipUntil;
    const NavLadder& l = g_ladders[ladder];
    float entryZ = up ? l.lo.z : l.hi.z;
    float gap = LadderGap(l, pos);
    if (gap > LADDER_QUEUE || fabsf(feet.z - entryZ) > 100.0f)
        return false;
    long long key = CrowdKey(st, bot);
    std::vector<LadderOther> others;
    // on it: anyone climbing (movetype fly) or elevated on the ladder (e.g. standing on another bot's head) within the ladder's brush
    V3 c{ (l.lo.x + l.hi.x) * 0.5f, (l.lo.y + l.hi.y) * 0.5f, (l.lo.z + l.hi.z) * 0.5f };
    ForEntitiesNear(c, Len(l.hi - l.lo) * 0.5f + 64.0f, [&](void* e) {
        unsigned char* v = Vars(e);
        if (e == bot || !(F<int>(v, EV_FLAGS) & FL_CLIENT) || !Alive(e))
            return;
        V3 o = Origin(e);
        if (LadderGap(l, o) > 24.0f || o.z < l.lo.z - 40.0f || o.z > l.hi.z + 76.0f)
            return;
        bool onFly = F<int>(v, NAV_EV_MOVETYPE) == NAV_MOVETYPE_FLY;
        bool onBody = o.z >= l.lo.z + 48.0f && o.z <= l.hi.z + 76.0f;
        if (!onFly && !onBody)
            return;
        float vz = ((float*)(v + EV_VELOCITY))[2];
        others.push_back({ true, vz > 20.0f ? 1 : vz < -20.0f ? -1 : 0, o.z - 36.0f, 0.0f, 0 });
    });
    // walking up to it: the other bots here that were in the line a moment ago (an entry is kept LADDER_KEEP for its
    // clock, through a try to get on); one at the foot that isn't getting on has lost its turn (crowding.inl's
    // LadderTurnLost)
    for (size_t i = g_ladderQueue.size(); i-- > 0;)
    {
        LadderApproach& a = g_ladderQueue[i];
        if (a.bot == bot)
            continue;
        if (now < a.at || now - a.at > LADDER_KEEP)
        {
            g_ladderQueue.erase(g_ladderQueue.begin() + i);
            continue;
        }
        if (a.ladder == ladder && now - a.at <= 0.3f)
            others.push_back({ false, 0, 0.0f, a.dist, a.key, LadderTurnLost(a.waiting, a.dist, a.bestAt, now) });
    }
    // this bot's own entry: new, for another ladder, or back after more than LADDER_KEEP starts its clock (back sooner,
    // from a try to get on, it keeps it: LadderClockKeeps); waiting, or LADDER_CLOSER nearer than its nearest, starts it
    // again
    LadderApproach* me = nullptr;
    for (LadderApproach& a : g_ladderQueue)
        if (a.bot == bot)
            me = &a;
    if (!me)
    {
        g_ladderQueue.push_back({ bot, ladder, gap, key, now });
        me = &g_ladderQueue.back();
        me->best = gap, me->bestAt = now;
    }
    else if (!LadderClockKeeps(me->ladder, ladder, me->at, now))
    {
        *me = { bot, ladder, gap, key, now };
        me->best = gap, me->bestAt = now;
    }
    me->dist = gap, me->key = key, me->at = now;
    if (me->waiting || gap < me->best - LADDER_CLOSER)
        me->best = gap, me->bestAt = now;
    if (!LadderTurnLost(me->waiting, gap, me->bestAt, now))
        me->lostLogged = false;
    else if (!me->lostLogged)
    {
        me->lostLogged = true;
        g_ladderCounts[3]++;
        static int lostReports = 0, lostLevel = -1;
        if (lostLevel != g_nav.level)
            lostLevel = g_nav.level, lostReports = 0;
        if (lostReports++ < 40)
            Log("bot %d lost its turn at ladder %d (%s): at its foot %.0f s without getting on, the next one goes (it at %.0f %.0f %.0f, "
                "ladder %.0f %.0f %.0f .. %.0f %.0f %.0f)", st.slot, ladder, up ? "up" : "down", LADDER_TURN_TIME, pos.x, pos.y, pos.z,
                g_ladders[ladder].lo.x, g_ladders[ladder].lo.y, g_ladders[ladder].lo.z, g_ladders[ladder].hi.x, g_ladders[ladder].hi.y,
                g_ladders[ladder].hi.z);
    }
    bool blockedOn = LadderBlockedOn(up ? 1 : -1, entryZ, others);
    if (skipQueue)
    {
        me->waiting = blockedOn;
        if (!blockedOn)
            return false;
        st.ladderWaitUntil = now + 0.3f;
        fwd = side = 0;
        buttons &= ~IN_JUMP;
        if (gap < LADDER_WAIT_BACK)
        {
            float yaw = YawOf(pos - c);
            if (!DropAhead(bot, pos, yaw, 72.0f, SAFE_DROP))
            {
                float rel = AngleDiff(yaw, aim[1]) / RAD;
                fwd = cosf(rel) * 150.0f;
                side = -sinf(rel) * 150.0f;
            }
        }
        return true;
    }
    me->waiting = LadderMustWait(up ? 1 : -1, gap, key, entryZ, others);
    if (!me->waiting)
        return false;
    static int reports = 0, reportLevel = -1;
    if (reportLevel != g_nav.level)
        reportLevel = g_nav.level, reports = 0;
    if (st.ladderWaitSince < 0)
    {
        st.ladderWaitSince = now;
        g_ladderCounts[1]++;
        int on = 0;
        for (const LadderOther& o : others)
            on += o.on;
        if (reports++ < 80)
            Log("bot %d waits for its turn at ladder %d (%s, %.0f u from it): %d on it, %d walking up to it", st.slot, ladder,
                up ? "up" : "down", gap, on, (int)others.size() - on);
    }
    st.ladderWaitLast = now;
    float limit = LadderWaitLimit(LadderAhead(gap, key, others)); // (longer the more are ahead of it)
    if (now - st.ladderWaitSince > limit)
    {
        // waited long enough: another way if there is one (the ends of this ladder cost more for a while), else this one
        for (int area : { l.bottom, l.top })
            if (area >= 0)
            {
                if (st.navAvoid.size() >= 8)
                    st.navAvoid.erase(st.navAvoid.begin());
                st.navAvoid.push_back({ area, now + NAV_AVOID_TIME });
            }
        g_ladderCounts[2]++;
        float waited = now - st.ladderWaitSince;
        st.ladderSkip = ladder;
        st.ladderSkipUntil = now + NAV_AVOID_TIME;
        st.ladderWaitSince = -1;
        st.ladderWaitUntil = 0;
        st.nextRepath = 0;
        if (reports++ < 80)
        {
            // who it waited for: the ones ahead of it in line (distance, waiting or not) and how many were on it
            std::string ahead;
            int on = 0;
            for (const LadderOther& o : others)
                on += o.on;
            for (const LadderApproach& a : g_ladderQueue)
            {
                if (a.bot == bot || a.ladder != ladder || now - a.at > 0.3f)
                    continue;
                bool lost = LadderTurnLost(a.waiting, a.dist, a.bestAt, now);
                if (lost || !(a.dist + LADDER_TIE < gap || (fabsf(a.dist - gap) <= LADDER_TIE && a.key < key)))
                    continue;
                BotState* o = FindBotState(a.bot);
                char b[64];
                snprintf(b, sizeof(b), "%sbot %d %.0f u%s", ahead.empty() ? "" : ", ", o ? o->slot : -1, a.dist,
                         a.waiting ? " waiting" : "");
                ahead += b;
            }
            Log("bot %d gave up waiting for ladder %d after %.0f s: another way, or this ladder without waiting (ahead: %s; %d on "
                "it)", st.slot, ladder, waited, ahead.empty() ? "nobody" : ahead.c_str(), on);
        }
        return false;
    }
    st.ladderWaitUntil = now + 0.3f;
    fwd = side = 0;
    buttons &= ~IN_JUMP;
    if (gap < LADDER_WAIT_BACK)
    {
        // too close: out of the way of whoever gets off (away from the ladder, if the floor goes on)
        float yaw = YawOf(pos - c);
        if (!DropAhead(bot, pos, yaw, 72.0f, SAFE_DROP))
        {
            float rel = AngleDiff(yaw, aim[1]) / RAD;
            fwd = cosf(rel) * 150.0f;
            side = -sinf(rel) * 150.0f;
        }
    }
    return true;
}

#include "ladder_exits_move.inl" // off a ladder halfway: LadderExitStep

// how a climb up a ladder ended, once the bot stands somewhere again: at its top, or back down (it fell, or was knocked off)
static void LadderClimbEnd(BotState& st, V3 feet, bool onLadder, bool grounded, float now)
{
    if (st.climbTry < 0)
        return;
    if (st.climbTry >= (int)g_ladders.size() || now < st.climbTryAt || now - st.climbTryAt > 4.0f)
    {
        st.climbTry = -1;
        return;
    }
    if (onLadder || !grounded || now - st.climbTryAt < 0.15f)
        return;
    NavLadder& l = g_ladders[st.climbTry];
    int ladder = st.climbTry;
    st.climbTry = -1;
    if (feet.z > l.topPoint.z - 40.0f)
    {
        l.fails = st.climbFails = 0;
        return;
    }
    if (Len2D(feet - l.bottomPoint) > 300.0f)
        return; // a new life somewhere else
    l.fails++;
    st.climbFails++;
    st.nextRepath = 0;
    static int reports = 0;
    if (reports++ < 60)
        Log("bot %d fell off ladder %d: stands %.0f u under its top at (%.0f %.0f %.0f) (%d in a row there, %d of its own)", st.slot,
            ladder, l.topPoint.z - feet.z, feet.x, feet.y, feet.z, l.fails, st.climbFails);
}

#include "leap_aim.inl" // over something that kills: only when the run leads where the link does

#include "ladder_hang.inl" // on a ladder it didn't mean to climb
#include "link_walls.inl" // links with a wall between their ends
static void NavTraverse(void* bot, BotState& st, float* aim, float& fwd, float& side, unsigned short& buttons)
{
    unsigned char* v = Vars(bot);
    float now = Now();
    int flags = F<int>(v, EV_FLAGS);
    bool onLadder = F<int>(v, NAV_EV_MOVETYPE) == NAV_MOVETYPE_FLY;
    if (now - st.jumpAt > 0.1f && now - st.jumpAt < 0.5f && !onLadder)
        buttons |= IN_DUCK; // tucked legs: a crouch jump
    LadderClimbEnd(st, Origin(bot) - V3{ 0, 0, (flags & FL_DUCKING) ? 18.0f : 36.0f }, onLadder, (flags & FL_ONGROUND) != 0, now);
    // landed after a jump along a link: well below where it leads, it fell short (from LINK_JUMP_FAILS on, other ways first)
    if (st.jumpLink >= 0 && (((flags & FL_ONGROUND) && now - st.jumpAt > 0.25f) || now - st.jumpAt > 3.0f || now < st.jumpAt))
    {
        float feetZ = Origin(bot).z - ((flags & FL_DUCKING) ? 18.0f : 36.0f);
        if (st.jumpLink < (int)g_links.size() && feetZ < st.jumpLinkZ - 48.0f)
        {
            NavLink& k = g_links[st.jumpLink];
            k.fails++;
            st.linkHoldUntil = 0;
            st.nextRepath = 0;
            static int reports = 0;
            if (reports++ < 60)
                Log("bot %d fell short of the jump to (%.0f %.0f %.0f): landed %.0f u lower (%d of %d before the other ways go first)",
                    st.slot, g_linkPoints[k.b].pos.x, g_linkPoints[k.b].pos.y, g_linkPoints[k.b].pos.z, st.jumpLinkZ - feetZ,
                    k.fails, LINK_JUMP_FAILS);
        }
        else
            LinkJumpEnded(bot, st, Origin(bot));
        st.jumpLink = -1;
    }
    if (!g_nav.ok || st.path.empty() || st.pathIndex >= st.path.size() || now - st.navLastCall > 0.3f || now < st.navLastCall)
        return;
    V3 pos = Origin(bot);
    V3 feet = pos - V3{ 0, 0, (flags & FL_DUCKING) ? 18.0f : 36.0f };
    V3 wp = st.path[st.pathIndex];
    int flag = st.pathIndex < st.pathFlags.size() ? st.pathFlags[st.pathIndex] : 0;
    float* va = (float*)(v + EV_VANGLE);
    float* ang = (float*)(v + EV_ANGLES);

    // ---- a lift, a train, a teleport
    int ride = RideFlagAhead(st.pathFlags, st.pathIndex);
    if (ride && (flag == ride || Len2D(wp - pos) < 300.0f) && ride - NAV_RIDE_FLAG < (int)g_navRides.size() &&
        NavRideStep(bot, st, g_navRides[ride - NAV_RIDE_FLAG], pos, feet, fwd, side, buttons))
        return;
    // ---- a link drawn with wp_link: straight at its far point, jumping, crouching or climbing as it says
    if (flag >= NAV_LINK_FLAG && (flag - NAV_LINK_FLAG) / 2 < (int)g_links.size())
    {
        const NavLink& k = g_links[(flag - NAV_LINK_FLAG) / 2];
        bool back = ((flag - NAV_LINK_FLAG) & 1) != 0;
        V3 from = g_linkPoints[back ? k.b : k.a].pos;
        int kind = k.kind;
        if (back && kind == LINK_JUMP && wp.z < from.z - 18.0f)
            kind = LINK_WALK; // a jump up taken the other way: off the ledge
        static const char* const names[] = { "walk", "jump", "crouch", "ladder", "drop" };
        static int reports = 0, reportLevel = -1;
        if (reportLevel != g_nav.level)
            reportLevel = g_nav.level, reports = 0;
        if (st.onLink != flag && reports++ < 80)
            Log("bot %d takes a drawn %s link from (%.0f %.0f %.0f) to (%.0f %.0f %.0f)", st.slot, names[kind], from.x, from.y, from.z,
                wp.x, wp.y, wp.z);
        st.onLink = flag;
        float yaw = YawOf(wp - pos);
        if (kind == LINK_LADDER)
        {
            bool up = wp.z > feet.z;
            float pitch = onLadder ? (up ? -60.0f : 60.0f) : (up ? -20.0f : 30.0f);
            if (onLadder && up && feet.z > wp.z - 24.0f)
                pitch = -40.0f; // at the top: over the lip
            aim[0] = va[0] = pitch;
            aim[1] = va[1] = AngleDiff(yaw, 0.0f);
            va[2] = 0;
            ang[0] = pitch / -3.0f;
            ang[1] = va[1];
            fwd = 250.0f;
            side = 0;
            buttons &= ~(IN_JUMP | IN_DUCK);
            st.duckUntil = 0;
            if (!st.climbing)
                AiLadderStart(bot, st, -1, up, pos, wp);
            st.climbing = true;
            return;
        }
        float rel = AngleDiff(yaw, aim[1]) / RAD;
        fwd = cosf(rel) * 250.0f;
        side = -sinf(rel) * 250.0f;
        if (kind != LINK_JUMP)
            buttons &= ~IN_JUMP;
        if (kind == LINK_CROUCH)
        {
            buttons |= IN_DUCK;
            st.duckUntil = now + 0.3f;
        }
        if (kind == LINK_DROP && !(flags & FL_ONGROUND))
            st.linkHoldUntil = now + 0.3f; // falling: the same path till it lands
        if (kind == LINK_JUMP && (flags & FL_ONGROUND) && now - st.jumpAt > 0.8f)
        {
            V3 ab = wp - from, ap = pos - from;
            float abl = Len2D(ab), along = abl > 1.0f ? (ap.x * ab.x + ap.y * ab.y) / abl : 0.0f;
            bool upJump = wp.z > from.z + 18.0f;
            // a long jump needs a run-up: the player's speed when he took off (a learned one), else most of a run's
            float speed = Len2D(Vec((float*)(v + EV_VELOCITY))), maxSpeed = F<float>(v, EV_MAXSPEED);
            float need = k.speed > 0.0f ? (k.speed < 250.0f ? k.speed : 250.0f) * 0.85f : abl > 96.0f ? 190.0f : 0.0f;
            // (what the player had, not what it takes: 253 for the 87 u between Hitchhiking's trains, which 130 go over. There
            // was no room for such a run in a doorway full of people)
            const float rise = wp.z - from.z;
            if (k.speed > 0.0f && rise < 40.0f)
                need = (std::min)(need, (abl - 16.0f) / ((268.0f + sqrtf(268.0f * 268.0f - 1600.0f * rise)) / 800.0f) * 1.25f);
            if (maxSpeed > 1.0f && need > maxSpeed * 0.9f)
                need = maxSpeed * 0.9f; // (a heavy gun: as fast as it goes)
            if (!upJump && need > 0.0f && speed < need && Len2D(ap) < 56.0f && now >= st.runupUntil + 0.6f)
            {
                st.runupUntil = now + 0.45f; // standing at the take-off: back off along the link, then run at it
                static int reports = 0;
                if (reports++ < 40)
                    Log("bot %d backs off for a run-up (%.0f u/s, the jump wants %.0f) at (%.0f %.0f %.0f)", st.slot, speed, need,
                        pos.x, pos.y, pos.z);
            }
            if (now < st.runupUntil && now >= st.runupUntil - 1.0f)
            {
                float backRel = AngleDiff(YawOf(from - wp), aim[1]) / RAD;
                fwd = cosf(backRel) * 250.0f;
                side = -sinf(backRel) * 250.0f;
                buttons &= ~IN_JUMP;
                return;
            }
            bool takeoff;
            if (upJump)
                // at the near point (or just past it, on the way), or against the ledge it leads up to
                takeoff = Len2D(ap) < 32.0f || (along > 0.0f && along < abl * 0.5f && Len2D(ap) < 80.0f) ||
                          (wp.z > feet.z + 16.0f && Len2D(wp - pos) < 72.0f);
            else
            {
                // across or down: at the edge (no floor just ahead), or once past the take-off point. Jumping 32 u early,
                // as a jump up does, falls short of a gap a run carries over (the user: Skyline's broken bridge)
                bool hurts = false;
                float fz = FloorUnder(bot, pos + YawDir(YawOf(ab)) * 20.0f, 36.0f + 40.0f, hurts);
                bool edgeAhead = fz < -1e8f || fz < feet.z - 24.0f;
                takeoff = (edgeAhead && along > -32.0f) || (along >= 0.0f && along < abl * 0.5f && Len2D(ap) < 80.0f);
            }
            if (now - st.leapAt > 6.0f || now < st.leapAt)
                st.leapTries = 0;
            if (takeoff && !upJump && st.leapTries < LEAP_TRIES && LeapMisses(bot, pos, feet, wp))
            {
                static int reports = 0;
                if (st.leapTries == 0 && reports++ < 40)
                    Log("bot %d steps back at (%.0f %.0f %.0f): its run (%.0f u/s) doesn't lead to (%.0f %.0f %.0f)", st.slot, pos.x, pos.y, pos.z,
                        speed, wp.x, wp.y, wp.z);
                st.leapTries++;
                st.leapAt = now;
                st.runupUntil = now + LEAP_BACK;
                float backRel = AngleDiff(YawOf(from - wp), aim[1]) / RAD;
                fwd = cosf(backRel) * 250.0f;
                side = -sinf(backRel) * 250.0f;
                buttons &= ~IN_JUMP;
                return;
            }
            if (takeoff && (upJump || need <= 0.0f || speed >= need * 0.8f))
            {
                NavJump(st, buttons, now, k.made ? "across a floor that went" : k.speed > 0.0f ? "where players jump" :
                        "along a drawn link", pos);
                st.jumpLink = (flag - NAV_LINK_FLAG) / 2;
                st.jumpLinkZ = wp.z;
                st.jumpLinkFrom = pos;
                st.linkHoldUntil = now + 1.5f;
            }
        }
        return;
    }
    st.onLink = 0;
    // ---- off a ladder halfway (ladder_exits_move.inl): climbed to its height first, by the ladder climb below
    bool toExit = flag >= NAV_EXIT_FLAG && (flag - NAV_EXIT_FLAG) / 2 < (int)g_ladderExits.size();
    if (!toExit)
        st.exitDone = 0;
    // ---- a ladder someone else is using, or will first: wait for the turn
    if (!onLadder && st.exitDone != flag && LadderQueueWait(bot, st, pos, feet, aim, fwd, side, buttons, now))
        return;
    if (toExit)
    {
        int ladderFlag = 0;
        V3 climbTo{};
        if (LadderExitStep(bot, st, flag, pos, feet, onLadder, aim, fwd, side, buttons, ladderFlag, climbTo))
            return;
        flag = ladderFlag;
        wp = climbTo;
    }
    // ---- a ladder. On one it started climbing, whatever the waypoint now says (a path made again, a waypoint passed), it
    // climbs on to that ladder's end: never let go halfway (the user, 2026-12-14: bots fell off ladders where getting
    // off brought them nothing)
    bool grounded = (flags & FL_ONGROUND) != 0;
    if (grounded)
        st.climbDismountUntil = 0;
    if (onLadder && !st.climbing && !(flag > 0 && flag <= (int)g_ladders.size()))
        LadderHang(bot, st, pos, feet, wp, now, buttons); // ladder_hang.inl
    if (onLadder && st.climbing && st.climbLadder >= 0 && st.climbLadder < (int)g_ladders.size() &&
        !(flag > 0 && flag <= (int)g_ladders.size()) && g_ladders[st.climbLadder].bottom >= 0)
    {
        const NavLadder& l = g_ladders[st.climbLadder];
        flag = st.climbLadder + 1;
        wp = st.climbUp ? l.topPoint : l.bottomPoint;
        static int kept = 0;
        if (kept++ < 30)
            Log("bot %d keeps climbing ladder %d %s to its end (its waypoint had moved off it)", st.slot, st.climbLadder,
                st.climbUp ? "up" : "down");
    }
    // airborne right after popping off the top of a ladder: steer onto topPoint until grounded (instead of flipping to climbing down)
    if (!onLadder && !grounded && st.climbing && st.climbUp && st.climbLadder >= 0 && st.climbLadder < (int)g_ladders.size() &&
        now < st.climbDismountUntil && st.climbDismountUntil - now < 2.0f)
    {
        const NavLadder& l = g_ladders[st.climbLadder];
        V3 topWp = (flag == st.climbLadder + 1) ? wp : l.topPoint;
        if (feet.z >= topWp.z - 40.0f)
        {
            float yaw = YawOf(topWp - pos);
            aim[0] = va[0] = 0.0f;
            aim[1] = va[1] = AngleDiff(yaw, 0.0f);
            va[2] = 0;
            ang[0] = 0.0f;
            ang[1] = va[1];
            fwd = 250.0f;
            side = 0;
            buttons &= ~IN_JUMP;
            if (now >= st.duckUntil)
                buttons &= ~IN_DUCK;
            return;
        }
        st.climbDismountUntil = 0; // fell off below the top
    }
    // (still on it in the last 24 u of the climb: over the lip first. The bot was let go there, with the keys and the view of
    // the game's AI: it hung at the top or fell all the way, again and again. Play data of 2026-12-20: 9 bots did that for
    // 19 minutes at one ladder of zm_forbidden)
    bool overLip = onLadder && st.climbing && st.climbUp && st.climbLadder == flag - 1 && feet.z >= wp.z - 24.0f && feet.z < wp.z + 60.0f;
    if (flag > 0 && flag <= (int)g_ladders.size() && (overLip || fabsf(feet.z - wp.z) > 24.0f))
    {
        const NavLadder& l = g_ladders[flag - 1];
        bool up = overLip || wp.z > feet.z;
        bool wasClimbing = st.climbing;
        if (!st.climbing || st.climbLadder != flag - 1)
        {
            g_ladderCounts[0]++;
            AiLadderStart(bot, st, flag - 1, up, pos, wp);
            st.climbLadder = flag - 1;
            st.climbUp = up;
            st.climbSince = now;
            st.climbProgressZ = pos.z;
            st.climbProgressAt = now;
            st.climbUnstickUntil = 0;
        }
        if (up && onLadder && (feet.z >= l.hi.z - 32.0f || feet.z >= wp.z - 24.0f))
            st.climbDismountUntil = now + 1.2f;
        if (up && onLadder && !toExit && feet.z > l.bottomPoint.z + 48.0f)
        {
            st.climbTry = flag - 1;
            st.climbTryAt = now;
        }
        V3 mid{ (l.lo.x + l.hi.x) * 0.5f, (l.lo.y + l.hi.y) * 0.5f, pos.z };
        float dx = pos.x < l.lo.x ? l.lo.x - pos.x : pos.x > l.hi.x ? pos.x - l.hi.x : 0.0f;
        float dy = pos.y < l.lo.y ? l.lo.y - pos.y : pos.y > l.hi.y ? pos.y - l.hi.y : 0.0f;
        float gap = sqrtf(dx * dx + dy * dy);
        float yaw = YawOf(mid - pos), pitch;
        // going up, not on it yet: straight at its face from in front (the floor's side). Walking at its middle from the side
        // pushed the body into the wall beside it, and the bot stood at the foot (br_urban's container, 2026-12-10).
        bool thinX = l.hi.x - l.lo.x < l.hi.y - l.lo.y;
        float halfWide = thinX ? (l.hi.y - l.lo.y) * 0.5f : (l.hi.x - l.lo.x) * 0.5f;
        float lateral = thinX ? pos.y - mid.y : pos.x - mid.x;
        float halfThin = thinX ? (l.hi.x - l.lo.x) * 0.5f : (l.hi.y - l.lo.y) * 0.5f;
        // its front: the side of the floor it starts from. When that floor runs under the ladder (zs_chaser2's sewer,
        // #211) its nearest point is the ladder's middle and says nothing: the side away from where it leads at the top
        // then, or failing that the bot's own side. (A tie picked the wall's side: the bot turned its back on the ladder.)
        auto sideOf = [&](V3 p) { return thinX ? p.x - mid.x : p.y - mid.y; };
        float front = l.face ? l.face * (halfThin + 8.0f) : sideOf(l.bottomPoint);
        if (fabsf(front) < halfThin + 4.0f)
            front = fabsf(sideOf(l.topPoint)) >= halfThin + 4.0f ? -sideOf(l.topPoint) : sideOf(pos);
        V3 face = thinX ? V3{ front >= 0 ? 1.0f : -1.0f, 0, 0 } : V3{ 0, front >= 0 ? 1.0f : -1.0f, 0 };
        bool aligning = false, lowMouth = false;
        if (up && !onLadder)
        {
            float outOf = thinX ? (pos.x - mid.x) * face.x : (pos.y - mid.y) * face.y; // in front of it: > 0
            if (fabsf(lateral) > halfWide - 4.0f || outOf < halfThin + 8.0f)
            {
                V3 front = mid + face * (halfThin + 24.0f);
                if (fabsf(lateral) > halfWide - 4.0f && Len2D(front - pos) > 10.0f)
                {
                    yaw = YawOf(front - pos); // around to its front first
                    aligning = true;
                }
            }
            if (!aligning)
                yaw = YawOf(V3{ -face.x, -face.y, 0 });
        }
        else if (!up && !onLadder)
        {
            // going down, not on it yet: over its face, past the edge. Walking at its middle, the bot stood on the floor
            // above the ladder and never took hold (ze_skyline, 2026-12-14: 21 turns lost at one ladder, 4 bots on top of it)
            V3 over = mid + face * (halfThin + 20.0f);
            yaw = Len2D(over - pos) > 8.0f ? YawOf(over - pos) : YawOf(face);
            // there, and still standing: on the floor across the shaft, it goes on until it's off its edge. Turned away from
            // the ladder it went back and forth at the mouth of cs_backalley's shafts, 32 u wide, for good
            float before = (pos.x - mid.x) * face.x + (pos.y - mid.y) * face.y, touch = halfThin + 16.5f;
            if (g_TraceHull && grounded && Len2D(over - pos) <= 8.0f && before > touch)
            {
                TraceResult tr; // (a body's trace: that floor can be a clip brush)
                V3 at = V3{ pos.x, pos.y, feet.z + 19.0f } - face * (before - touch);
                HullLine(at, at - V3{ 0, 0, 12 }, 1, bot, tr);
                if (!tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f)
                    yaw = YawOf(V3{ -face.x, -face.y, 0 });
            }
            // through an opening too low to stand in (de_nuke's two shafts, behind a grille: 64 u high): crouched
            if (g_TraceHull && gap < 96.0f && Len2D(over - pos) > 8.0f)
            {
                V3 step = YawDir(yaw) * min(Len2D(over - pos), 40.0f), low{ pos.x, pos.y, feet.z + 18.0f + 16.0f };
                if (!StandLine(bot, feet, step, 1.0f) && !StandLine(bot, feet, step, 18.0f))
                {
                    TraceResult tr;
                    HullLine(low, low + step, 1, bot, tr);
                    lowMouth = !tr.fStartSolid && !tr.fAllSolid && tr.flFraction >= 0.99f;
                }
            }
        }
        bool atTop = up && (feet.z > l.hi.z - 24.0f || (onLadder && feet.z >= wp.z + 8.0f));
        // stuck-on-ladder / jam recovery: stalled vertically for >3.5 s (blocked ahead) or >4.5 s (stuck at top/lip)
        if (onLadder)
        {
            if (st.climbProgressAt <= 0 || now < st.climbProgressAt || fabsf(pos.z - st.climbProgressZ) >= 16.0f)
            {
                st.climbProgressZ = pos.z;
                st.climbProgressAt = now;
            }
            if (now >= st.climbUnstickUntil && now - st.climbProgressAt > 3.5f)
            {
                bool blockedAhead = false;
                ForEntitiesNear(pos, 100.0f, [&](void* e) {
                    unsigned char* ev = Vars(e);
                    if (e == bot || !(F<int>(ev, EV_FLAGS) & FL_CLIENT) || !Alive(e))
                        return;
                    V3 o = Origin(e);
                    if (Len2D(o - pos) < 40.0f && (up ? (o.z > pos.z + 24.0f && o.z < pos.z + 96.0f) : (o.z < pos.z - 24.0f && o.z > pos.z - 96.0f)))
                        blockedAhead = true;
                });
                if (blockedAhead || now - st.climbProgressAt > 4.5f)
                {
                    for (int area : { l.bottom, l.top })
                        if (area >= 0)
                        {
                            if (st.navAvoid.size() >= 8)
                                st.navAvoid.erase(st.navAvoid.begin());
                            st.navAvoid.push_back({ area, now + NAV_AVOID_TIME });
                        }
                    st.nextRepath = 0;
                    st.climbProgressAt = now;
                    if (up && atTop && !blockedAhead)
                    {
                        g_ladders[flag - 1].fails++;
                        st.climbUnstickUntil = now + 0.5f;
                        st.climbUnstickDown = false;
                    }
                    else
                    {
                        st.climbUnstickUntil = now + 1.8f;
                        st.climbUnstickDown = up;
                    }
                    static int jamReports = 0, jamLevel = -1;
                    if (jamLevel != g_nav.level)
                        jamLevel = g_nav.level, jamReports = 0;
                    if (jamReports++ < 40)
                        Log("bot %d stuck on ladder %d at (%.0f %.0f %.0f) (%s): %s", st.slot, flag - 1, pos.x, pos.y, pos.z,
                            blockedAhead ? "blocked ahead" : "no vertical progress",
                            st.climbUnstickDown ? "backing down" : "jumping off");
                }
            }
            if (now < st.climbUnstickUntil && st.climbUnstickUntil - now < 3.0f)
            {
                float ujYaw = YawOf(V3{ -face.x, -face.y, 0 });
                float ujPitch;
                if (st.climbUnstickDown && feet.z > l.lo.z + 48.0f)
                {
                    ujPitch = 60.0f;
                    fwd = 250.0f;
                    side = 0;
                    buttons &= ~(IN_JUMP | IN_DUCK);
                }
                else
                {
                    ujPitch = 0.0f;
                    fwd = side = 0;
                    buttons |= IN_JUMP;
                    buttons &= ~IN_DUCK;
                }
                aim[0] = va[0] = ujPitch;
                aim[1] = va[1] = AngleDiff(ujYaw, 0.0f);
                va[2] = 0;
                ang[0] = ujPitch / -3.0f;
                ang[1] = va[1];
                st.duckUntil = 0;
                st.climbing = true;
                return;
            }
        }
        if (aligning)
            pitch = 0.0f;
        else if (onLadder || gap < 40.0f)
        {
            if (atTop)
            {
                // at the top: over the lip, straight across it when its floor is behind the ladder (towards a point to the
                // side the body caught on the opening's edge: zm_forbidden's window)
                bool behind = -((wp.x - mid.x) * face.x + (wp.y - mid.y) * face.y) > halfThin + 8.0f;
                if (behind)
                    yaw = YawOf(V3{ -face.x, -face.y, 0 });
                else
                {
                    V3 dir{ wp.x - pos.x, wp.y - pos.y, 0 };
                    float away = dir.x * face.x + dir.y * face.y;
                    if (away > 0.0f && onLadder && (feet.z <= l.hi.z - 12.0f || away > 0.6f * Len2D(dir)))
                    {
                        // side-exit roof: slide along ladder while staying pressed into its face until clearing the top
                        // (its floor behind the bot: all the way over the top. Looking away from a ladder 40 degrees up goes
                        // down 25 u/s: it went up and down 2 u at the lip of cs_backalley's shafts for good)
                        dir.x -= face.x * (away + 8.0f);
                        dir.y -= face.y * (away + 8.0f);
                    }
                    yaw = Len2D(dir) > 1.0f ? YawOf(dir) : YawOf(V3{ -face.x, -face.y, 0 });
                }
                pitch = -40.0f;
            }
            else
                pitch = up ? -60.0f : 60.0f;
            // down: looking away from it. The game turns what pushes into a ladder into climbing up, and what pulls off it
            // into going down: facing it and looking down 60 degrees the two nearly cancelled (73 u/s, away from it 273), and a
            // bot that took hold with its feet still on the edge never left it (cs_assault's air duct, the play data of #200)
            if (!up && onLadder)
                yaw = YawOf(face);
        }
        else
            pitch = up ? -20.0f : 30.0f;
        // The players' fast climb (2026-12-14, from the shared play data: recorded people went up ladders at 258 u/s holding
        // forward and at 349 holding forward and a side key, turned part of the way from the ladder; the user: "teach the
        // bots the movement tech people do, like going up ladders twice as fast"). On a ladder the game adds what the
        // forward key gives along the view and what the side key gives along its right (200 each), and turns all that
        // goes into the ladder into climbing: looking up 60 degrees, turned LADDER_TECH_TURN from the ladder with the side
        // key towards it, both keys push into it and their sideways parts cancel (tan(turn) = 1 / cos(pitch)): 397 u/s
        // against the 273 of forward alone. Only going up, on the ladder, under its top; a climb that gets slow that way
        // (a ladder whose front was guessed wrong) goes on the plain way.
        bool tech = false;
        if (up && onLadder && !aligning && !atTop && now >= st.ladderPlainUntil)
        {
            if (!st.ladderTechSide)
                st.ladderTechSide = (st.slot & 1) ? 1 : -1;
            if (st.ladderTechSince == 0)
                st.ladderTechSince = now;
            if (now - st.ladderTechSince > 0.7f && F<float>(v, EV_VELOCITY + 8) < LADDER_TECH_SLOW)
            {
                st.ladderPlainUntil = now + 8.0f;
                static int slow = 0;
                if (slow++ < 20)
                    Log("bot %d: the fast climb is slow on the ladder at (%.0f %.0f %.0f): the plain way", st.slot, pos.x, pos.y, pos.z);
            }
            else
            {
                tech = true;
                yaw = YawOf(V3{ -face.x, -face.y, 0 }) + LADDER_TECH_TURN * st.ladderTechSide; // (turned left: the ladder at its right)
            }
        }
        else if (!onLadder || !up)
            st.ladderTechSince = 0;
        aim[0] = va[0] = pitch;
        aim[1] = va[1] = AngleDiff(yaw, 0.0f);
        va[2] = 0;
        ang[0] = pitch / -3.0f;
        ang[1] = va[1];
        fwd = 250.0f;
        side = tech ? 250.0f * st.ladderTechSide : 0.0f;
        if (tech)
        {
            buttons |= IN_FORWARD | (st.ladderTechSide > 0 ? IN_MOVERIGHT : IN_MOVELEFT);
            static int told = 0;
            if (now - st.ladderTechSince < 0.05f && told++ < 30)
                Log("bot %d climbs the ladder at (%.0f %.0f %.0f) the fast way (forward and a side key, turned %.0f degrees)", st.slot,
                    pos.x, pos.y, pos.z, LADDER_TECH_TURN);
        }
        buttons &= ~(IN_JUMP | IN_DUCK);
        if (up && !onLadder && !aligning && LadderJumpFor(st.slot, st.ladderJumpAt, l, feet, gap, grounded, now))
            buttons |= IN_JUMP;
        st.duckUntil = lowMouth ? now + 0.3f : 0.0f;
        if (lowMouth)
            buttons |= IN_DUCK;
        if (overLip)
        {
            // a low opening at the top (zm_forbidden's window, 52 u high, under a ceiling): through it crouched
            TraceResult tr;
            float head = (flags & FL_DUCKING) ? 18.0f : 36.0f;
            if (!Trace(pos + V3{ 0, 0, head - 4.0f }, V3{ pos.x, pos.y, max(feet.z, wp.z) + 74.0f }, bot, 1, tr))
            {
                buttons |= IN_DUCK;
                st.duckUntil = now + 0.6f;
            }
        }
        static int reports = 0, reportLevel = -1;
        if (reportLevel != g_nav.level)
            reportLevel = g_nav.level, reports = 0;
        if (!wasClimbing && reports++ < 60)
            Log("bot %d takes a ladder %s at (%.0f %.0f %.0f) to (%.0f %.0f %.0f)", st.slot, up ? "up" : "down", pos.x, pos.y, pos.z,
                wp.x, wp.y, wp.z);
        st.climbing = true;
        return;
    }
    st.climbing = false;
    st.climbLadder = -1;
    st.ladderTechSince = 0;
    st.climbProgressAt = 0;
    st.climbUnstickUntil = 0;
    if (onLadder)
        return;
    int here = AreaAt(pos);
    if (here >= 0 && (g_nav.areas[here].attr & NAV_NO_JUMP))
    {
        buttons &= ~IN_JUMP;
        return;
    }
    // a high step between it and the waypoint: ledge_jump.inl takes it from here
    if ((flags & FL_ONGROUND) && wp.z > feet.z + LJ_HIGH && Len2D(wp - pos) < 64.0f && Len2D(wp - pos) > 4.0f)
    {
        const float rise = LedgeAhead(bot, pos, feet, YawDir(YawOf(wp - pos)));
        if (rise > LJ_HIGH)
        {
            LedgeNote(st, pos, feet.z, rise, wp, now);
            return;
        }
    }
    if (!(flags & FL_ONGROUND) || (fabsf(fwd) < 1.0f && fabsf(side) < 1.0f) || now - st.gapJumpAt < 0.8f || now - st.jumpAt < 0.6f)
        return;
    // the way it walks: its view plus the move keys (sidemove positive is right)
    float moveYaw = va[1] + atan2f(-side, fwd) * RAD;
    V3 dir = YawDir(moveYaw);
    float toWp = fabsf(AngleDiff(YawOf(wp - pos), moveYaw));
    bool hurts = false;

    // crouched it doesn't jump that high: where there's room it stands up first
    auto standFirst = [&](float rise) {
        TraceResult up;
        if (rise <= 42.0f || ((flags & FL_DUCKING) && !Trace(pos, V3{ pos.x, pos.y, feet.z + 74.0f }, bot, 1, up)))
            return false;
        buttons &= ~(IN_DUCK | IN_JUMP); // (and the crouch comes in the air: pressed with the jump, it's a crouched one again)
        st.duckUntil = 0;
        return (flags & FL_DUCKING) != 0;
    };

    // a ledge to climb with a crouch jump
    if (wp.z > feet.z + 12.0f && toWp < 60.0f)
        for (float d : { 20.0f, 36.0f })
        {
            V3 probe = pos + dir * d;
            probe.z = feet.z + JUMP_RISE + 8.0f;
            float fz = FloorUnder(bot, probe, JUMP_RISE + 72.0f, hurts);
            if (fz < -1e8f || hurts)
                break;
            float rise = fz - feet.z;
            if (rise > 20.0f && rise <= JUMP_RISE)
            {
                TraceResult tr;
                V3 head{ pos.x, pos.y, feet.z + 64.0f };
                if (Trace(head, head + dir * (d + 16.0f), bot, 1, tr)) // room for the head
                {
                    if (!standFirst(rise))
                        NavJump(st, buttons, now, "onto a ledge", pos);
                    return;
                }
            }
            if (rise > 4.0f)
                break; // something lower was in the way first
        }

    // a gap with the waypoint across it
    float speed = Len2D(Vec((float*)(v + EV_VELOCITY)));
    float horiz = Len2D(wp - pos);
    if (speed > 160.0f && toWp < 30.0f && horiz > 56.0f && horiz < GAP_JUMP_MAX && wp.z < feet.z + 40.0f && wp.z > feet.z - 120.0f)
    {
        V3 ahead = pos + dir * 28.0f;
        float fz = FloorUnder(bot, ahead, 36.0f + 96.0f, hurts);
        if (fz < -1e8f || fz < feet.z - 64.0f || hurts)
        {
            bool landHurts = false;
            float lz = FloorUnder(bot, wp + V3{ 0, 0, 36 }, 100.0f, landHurts);
            TraceResult tr;
            if (lz > -1e8f && !landHurts && Trace(pos + V3{ 0, 0, 16 }, wp + V3{ 0, 0, 40 }, bot, 1, tr))
            {
                NavJump(st, buttons, now, "over a gap", pos);
                return;
            }
        }
    }

    // the mesh marks the next area as one to jump into
    int next = AreaAt(wp);
    if (next >= 0 && next != here && (g_nav.areas[next].attr & NAV_JUMP) && horiz < 56.0f && wp.z > feet.z + 10.0f && toWp < 60.0f && !standFirst(wp.z - feet.z))
        NavJump(st, buttons, now, "into a jump area", pos);
}

#include "bot_skills.inl" // the room option: what their guns do with the right button
#include "break_way.inl" // glass, grilles, crates in the way of a bot botassist walks
#include "wall_free.inl" // a bot whose body is inside a wall
#include "bunny_hop.inl" // the room option for AI players that jump as they run
#include "still_help.inl" // one crouched before what it has to jump on, and one on a ladder with its head against the ceiling

// ---- holding the trigger (every mode)
// The stock AI taps the trigger: short bursts, released between them. A minigun (M134, Gatling, Vulcanus...) only
// fires once its barrel has spun up with the trigger held, so bots spun it, let go, spun it again and never shot; the
// automatic weapons only gave short bursts. HoldFire keeps attack pressed a moment after the AI lets go (HOLD_AUTO, a
// spin-up weapon HOLD_SPIN_TURN) while an enemy is still in front of the aim (HOLD_CONE degrees, HOLD_RANGE units) and the
// weapon in hand has rounds in its clip. Only automatic weapons: SMGs and machine guns, rifles that aren't snipers
// (botassist_weapons.txt category by the model in hand) and the spin-up ones by name. Semi-automatic and bolt guns
// need the release between shots: they're left as the AI fires them. Not for zombies or the reload key.
static const float HOLD_AUTO = 0.45f, HOLD_SPIN_TURN = 3.0f, HOLD_SPIN_SEEN = 2000.0f, HOLD_CONE = 14.0f,
                   HOLD_RANGE = 3000.0f;

static bool HoldSpinWeapon(const std::string& m)
{
    static const char* const spin[] = { "m134", "gatling", "vulcan", "minigun", "m61", "mg3", "minigatling", "gungnir" };
    for (const char* s : spin)
        if (m.find(s) != std::string::npos)
            return true;
    return false;
}

static bool HoldSniper(const std::string& m)
{
    static const char* const semi[] = { "awp", "scout", "sg550", "g3sg1", "sl8", "m24", "m400", "svd", "dragunov",
                                        "barrett", "m95", "m82", "xm2010", "as50", "trg", "m200", "tac", "crossbow",
                                        "bow", "sniper", "kar98", "m1garand", "mosin", "railgun", "deagle", "anaconda" };
    for (const char* s : semi)
        if (m.find(s) != std::string::npos)
            return true;
    return false;
}

static void HoldFire(void* bot, BotState& st, const float* aim, unsigned short& buttons)
{
    float now = Now();
    if (buttons & IN_ATTACK)
    {
        st.fireAt = now;
        return;
    }
    if (buttons & IN_RELOAD)
        return;
    unsigned char* p = (unsigned char*)PrivateOf(bot);
    if (!p || !Readable(p, 0x2170) || p[0x2166] || !Alive(bot))
        return;
    const char* model = String(F<int>(Vars(bot), EV_WEAPONMODEL));
    if (!model || !*model)
        return;
    std::string m = model;
    for (auto& ch : m)
        ch = (char)tolower(ch);
    bool spin = HoldSpinWeapon(m);
    float window = spin ? HOLD_SPIN_TURN : HOLD_AUTO;
    if (now - st.fireAt > window)
        return;
    if (!spin)
    {
        auto cat = cfg.weaponCategory.find(m);
        int c = cat != cfg.weaponCategory.end() ? cat->second : 0;
        if (!(c == 3 || c == 5 || (c == 4 && !HoldSniper(m))))
            return;
    }
    // rounds in the clip of the weapon in hand (an empty one reloads instead)
    unsigned char* w = ItemHandle(p + PLAYER_ACTIVE_ITEM);
    if (!w || !Readable(w + 0x160, 4) || *(int*)(w + 0x160) <= 0)
        return;
    // an enemy still in front of the aim
    V3 eye = Eye(bot);
    int team = TeamOf(bot);
    bool ahead = false, seen = false, alone = NoTeams();
    ForEntitiesNear(eye, HOLD_RANGE, [&](void* e) {
        if (ahead || e == bot)
            return;
        int flags = F<int>(Vars(e), EV_FLAGS);
        bool enemy = (flags & FL_CLIENT) ? Alive(e) && (alone || TeamOf(e) != team) : IsLivingMonster(e);
        // a monster of the bot's own team (Metal Arena's robots, Human Scenario's soldiers): not an enemy
        if (enemy && !(flags & FL_CLIENT) && team && F<int>(Vars(e), EV_TEAM) == team)
            enemy = false;
        if (!enemy)
            return;
        V3 to = Center(e) - eye;
        if (fabsf(AngleDiff(YawOf(to), aim[1])) < HOLD_CONE && fabsf(PitchOf(to) - aim[0]) < HOLD_CONE + 6.0f)
            ahead = true;
        else if (spin && !seen && Len(to) < HOLD_SPIN_SEEN && CanSee(bot, eye, e))
            seen = true;
    });
    // A minigun keeps spinning while the bot turns to the next enemy it sees (user, 2026-12-11: "when they change
    // targets after a kill they stop firing and have to spin up again from the start, and they die before firing");
    // for HOLD_SPIN_TURN after the last shot, the enemy in front of the aim or any other in sight.
    if (!ahead && !(spin && seen))
        return;
    buttons |= IN_ATTACK;
    if (now - st.holdLog > 30.0f)
    {
        st.holdLog = now;
        static int reports = 0;
        if (reports++ < 40)
            Log("bot '%s' holds the trigger of its %s (%s)", String(F<int>(Vars(bot), EV_NETNAME)), model,
                spin ? "spin-up weapon" : "automatic");
    }
}

#include "modes/zombie_skills.inl" // zombie bots use their class's skills (every PvP zombie mode but Darkness)
#include "modes/zombie_pile.inl" // ...and climb on each other to a human they can't reach (human_ladder.inl: the moves)
#include "modes/zombie_route.inl" // ...or take the ladder that leads up to him
#include "modes/zombie_claws.inl" // ...and at arm's length, go for him and claw
#include "pvp_mixed.inl" // bomb defusal and hostage rescue: the game's AI moves, botassist aims and fires (perception, memory)
#include "other_aim.inl" // the modes made with plugins: at the head, ahead of who runs, or only when it's sure
#include "knife_fight.inl" // modes 0-7: at the enemy with the knife in a Knife match or with no gun left
#include "bot_equipment.inl" // the AI players' own grenade, thrown; pistols or a knife for the ones who like them
#include "bot_emotes.inl" // the bots do an emotion now and then (a round won, a quiet moment)
#include "play_record.inl" // the player's play to a file when he agreed (launcher option), to teach the bots
#include "play_weapons.inl" // ...the weapons of the player, the bots and the monsters and their damage, for the balance
#include "modes/challenge.inl" // Challenge (12): the bots follow the fastest run of the course (after play_record: PrIsMe)
#include "ai_record.inl" // ai_record: the bots' doings to a file (and a demo), drawn afterwards by gen_ai_record.py

#include "trap_step.inl" // around the zombies' traps on the floor (#393)
#include "narrow_footing.inl" // no sidestep off a beam (after Loner-Strike)
#include "crawl_ways.inl" // narrow holes and ducts: each by their right, or in turns
#include "modes/scenario_blast.inl" // the co-op bots get away from a charge about to go off (#355)

#include "heavy_crouch.inl" // the knife out where a heavy gun doesn't let a crouched body walk
static void HookedRunPlayerMove(void* fakeclient, const float* angles, float fwd, float side, float up,
                                unsigned short buttons, unsigned char impulse, unsigned char msec)
{
    if (GameMode() == MODE_TRAINING)
    {
        // Preserve Stand up/Crouch, Stop/Move Forward and the training lane's
        // own behavior. Companion/room AI movement must not drive these bots.
        g_RunPlayerMove(fakeclient, angles, fwd, side, up, buttons, impulse, msec);
        return;
    }
    float aim[3] = { angles[0], angles[1], angles[2] };
    BotState* dbg = nullptr;
    bool practice = false; // a target of Hide-Out's shooting range: only the game moves it (modes/hideout.inl)
    double perfStart = PerfNow(), perfPart = perfStart;
    __try
    {
        if (cfg.enabled && fakeclient && g_edictToVars >= 0)
        {
            unsigned char* v = Vars(fakeclient);
            UpdateCvars(fakeclient);
            LoadNav();
            UpdateHurtZones();
            UpdateMatchBots();
            KickForJoiners();
            UpdateZgPlayers();
            PerfMark(0, perfPart);
            practice = HideoutTarget(fakeclient);
            if (!practice && (F<int>(v, EV_FLAGS) & FL_FAKECLIENT))
            {
                BotState& bs = StateFor(fakeclient);
                PtnBotThink(fakeclient);
                BeastBotThink(fakeclient);
                // (Partner: a partner keeps the character it was chosen for. Beast: a beast keeps its model)
                if (!PtnIsPartner(fakeclient) && !BeastIsBeast(fakeclient) && GameMode() != 49 /* a prop stays a prop */)
                {
                    ApplyRoomCharacter(fakeclient, bs);
                    ApplyTeamCharacter(fakeclient, bs);
                }
                ApplyRoomSkill(fakeclient, bs);
                if (cfg.sameTeam && CoopOneTeam())
                    FixCoopTeam(fakeclient, bs);
                UpdateBuying(fakeclient, bs);
                ShelterBotThink(fakeclient, bs);
                if (CoopMode() && MonsterMap())
                {
                    UpdateRefill(fakeclient, bs);
                }
            }
            PerfMark(1, perfPart);
            if (!practice && (F<int>(v, EV_FLAGS) & FL_FAKECLIENT) && Alive(fakeclient))
            {
                LoadNav();
                BotState& st = StateFor(fakeclient);
                st.stockPitch = aim[0];
                st.stockYaw = aim[1];
                st.driven = false;
                dbg = &st;
                DebugCensus(fakeclient);
                // take the bots over only in the scenario modes (monsters); elsewhere they play normally
                bool scenario = CoopMode();
                // (the shelter: its tasks even with no zombie around; Zombie Files: its zombies come by script, the bots follow before)
                bool monsters = scenario && (MonsterMap() || ShelterActive() || ZfActive() || HideoutBossRoom());
                if (scenario && !monsters && Now() >= st.nextScan)
                {
                    ScanMonsters(fakeclient, st, Eye(fakeclient));
                    st.nextScan = Now() + 1.0f;
                    monsters = st.threat != nullptr;
                }
                if (scenario && !monsters)
                    monsters = FirstDoor(st); // modes/scenario_left_behind.inl: the one that starts the match
                int gm = GameMode();
                bool pvp = (gm >= 0 && gm <= 7) || gm == 42;
                float stockYaw = aim[1];
                if (!scenario && !pvp && ZombieCloakAim(fakeclient, st, aim, buttons))
                {
                    // the stock AI's move was meant for its own view: keep its direction on the ground for the new
                    // view (turned to a zombie, a bot backing off kept "backwards" and ran into it)
                    float speed = sqrtf(fwd * fwd + side * side);
                    if (speed > 1.0f)
                    {
                        float moveYaw = stockYaw + atan2f(-side, fwd) * RAD;
                        float rel = (moveYaw - aim[1]) / RAD;
                        fwd = cosf(rel) * speed;
                        side = -sinf(rel) * speed;
                    }
                    float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                    float* ang = (float*)(v + EV_ANGLES);
                    va[0] = aim[0];
                    va[1] = aim[1];
                    va[2] = 0;
                    ang[0] = aim[0] / -3.0f;
                    ang[1] = aim[1];
                    ang[2] = 0;
                }
                if (!scenario && gm != 49 && (pvp || !PtnIsPartner(fakeclient)))
                {
                    float f = fwd, sd = side;
                    unsigned short bt = buttons;
                    // (a mode that moves its bots whole threw this walk away, and the two took turns at the bot's one path: two
                    // searches a move. modes/manhunt.inl follows orders itself)
                    bool modeMoves = Now() >= st.modeMovedAt && Now() - st.modeMovedAt < 0.5f;
                    if (modeMoves)
                        OrderTeamCheck(fakeclient, st);
                    else if (OrderedMove(fakeclient, st, aim[1], f, sd, bt))
                    {
                        fwd = f;
                        side = sd;
                        buttons = bt;
                    }
                    // zombies close: backing off comes before orders
                    f = fwd, sd = side, bt = buttons;
                    if (!pvp && ZombieFlee(fakeclient, st, aim[1], f, sd, bt))
                    {
                        fwd = f;
                        side = sd;
                        buttons = bt;
                    }
                }
                PerfMark(2, perfPart);
                if (!scenario && GameMode() == MODE_ZOMBIE_GIANT)
                {
                    float y = aim[1], p = aim[0], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    if (DriveZgBot(fakeclient, y, p, f, sd, bt))
                    {
                        aim[0] = p < -89.0f ? -89.0f : p > 89.0f ? 89.0f : p;
                        aim[1] = y;
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        st.driven = true;
                        float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                        float* ang = (float*)(v + EV_ANGLES);
                        va[0] = aim[0];
                        va[1] = aim[1];
                        va[2] = 0;
                        ang[0] = aim[0] / -3.0f;
                        ang[1] = aim[1];
                        ang[2] = 0;
                    }
                }
                if (!scenario && GameMode() == MODE_ZHE)
                {
                    float y = aim[1], p = aim[0], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    if (DriveZheBot(fakeclient, y, p, f, sd, bt))
                    {
                        st.modeMovedAt = Now();
                        aim[0] = p;
                        aim[1] = y;
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        st.driven = true;
                        float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                        float* ang = (float*)(v + EV_ANGLES);
                        va[0] = aim[0];
                        va[1] = aim[1];
                        va[2] = 0;
                        ang[0] = aim[0] / -3.0f;
                        ang[1] = aim[1];
                        ang[2] = 0;
                    }
                }
                if (!scenario && GameMode() == MODE_ZE)
                {
                    float y = aim[1], p = aim[0], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    bool setView = false;
                    if (ZeMove(fakeclient, st, y, p, setView, f, sd, bt))
                    {
                        if (float dive = ZeSwimUpMove(fakeclient, Now()))
                            up = dive;
                        if (float swim = ZePoolUp(fakeclient, Now()))
                            up = swim;
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        if (setView)
                        {
                            aim[0] = p < -89.0f ? -89.0f : p > 89.0f ? 89.0f : p;
                            aim[1] = AngleDiff(y, 0.0f);
                            st.driven = true;
                            float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                            float* ang = (float*)(v + EV_ANGLES);
                            va[0] = aim[0];
                            va[1] = aim[1];
                            va[2] = 0;
                            ang[0] = aim[0] / -3.0f;
                            ang[1] = aim[1];
                            ang[2] = 0;
                        }
                    }
                }
                if (!scenario && (GameMode() == MODE_ZTAG || GameMode() == MODE_SOCCER))
                {
                    float y = aim[1], p = aim[0], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    if (GameMode() == MODE_ZTAG ? DriveZtBot(fakeclient, y, p, f, sd, bt) : DriveSoccerBot(fakeclient, y, p, f, sd, bt))
                    {
                        st.modeMovedAt = Now();
                        aim[0] = p;
                        aim[1] = y;
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        st.driven = true;
                        float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                        float* ang = (float*)(v + EV_ANGLES);
                        va[0] = aim[0];
                        va[1] = aim[1];
                        va[2] = 0;
                        ang[0] = aim[0] / -3.0f;
                        ang[1] = aim[1];
                        ang[2] = 0;
                    }
                }
                if (!scenario && (GameMode() == MODE_BEAST || GameMode() == MODE_ITEM || GameMode() == MODE_BAZOOKA || GameMode() == MODE_BR ||
                                  UnionMode(GameMode()) || GameMode() == MODE_HIDDEN || GameMode() == MODE_FY || GameMode() == MODE_SD ||
                                  GameMode() == MODE_CHALLENGE || GameMode() == MODE_PH || GameMode() == MODE_ZB5))
                {
                    float y = aim[1], p = aim[0], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    if (GameMode() == MODE_BEAST  ? DriveBeast(fakeclient, st, y, p, f, sd, bt)
                        : GameMode() == MODE_ITEM ? DriveItem(fakeclient, st, y, p, f, sd, bt)
                        : GameMode() == MODE_BR   ? DriveBattleRush(fakeclient, st, y, p, f, sd, bt)
                        : UnionMode(GameMode())   ? DriveUnionBox(fakeclient, st, y, p, f, sd, bt) // modes/zombie_union.inl
                        : GameMode() == MODE_HIDDEN ? DriveHidden(fakeclient, st, y, p, f, sd, bt) // modes/hidden.inl
                        : GameMode() == MODE_FY     ? DriveFightYard(fakeclient, st, y, p, f, sd, bt)
                        : GameMode() == MODE_SD     ? DriveSuddenDeath(fakeclient, st, y, p, f, sd, bt)
                        : GameMode() == MODE_PH     ? DriveProp(fakeclient, st, y, p, f, sd, bt) // modes/prop_hunt.inl
                        : GameMode() == MODE_ZB5    ? DriveEvolution(fakeclient, st, y, p, f, sd, bt) // modes/zombie_evolution.inl
                        : GameMode() == MODE_CHALLENGE ? DriveChallenge(fakeclient, st, y, p, f, sd, bt) // modes/challenge.inl
                                                  : DriveBazooka(fakeclient, st, y, p, f, sd, bt))
                    {
                        if (GameMode() == MODE_PH)
                            st.modeMovedAt = Now();
                        aim[0] = p;
                        aim[1] = y;
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        st.driven = true;
                        float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                        float* ang = (float*)(v + EV_ANGLES);
                        va[0] = aim[0];
                        va[1] = aim[1];
                        va[2] = 0;
                        ang[0] = aim[0] / -3.0f;
                        ang[1] = aim[1];
                        ang[2] = 0;
                    }
                }
                if (!scenario && GameMode() == MODE_Z4)
                    Z4BotSkills(fakeclient);
                if (!scenario && ZombieSkillsMode(GameMode()))
                    ZombieBotSkills(fakeclient);
                if (!scenario && UnionMode(GameMode()))
                    UnionBotKeys(fakeclient, buttons); // modes/zombie_union.inl: items and the other skill keys
                if (!scenario && GameMode() == MODE_HIDDEN)
                {
                    float y = aim[1], p = aim[0];
                    unsigned short bt = buttons;
                    bool setView = HdHumanCmd(fakeclient, y, p, bt); // modes/hidden.inl: the humans' sight of the Joker
                    buttons = bt;
                    if (setView)
                    {
                        aim[0] = p < -89.0f ? -89.0f : p > 89.0f ? 89.0f : p;
                        aim[1] = AngleDiff(y, 0.0f);
                        st.driven = true;
                        float* va = (float*)(v + EV_VANGLE); // fixangle: see below
                        float* ang = (float*)(v + EV_ANGLES);
                        va[0] = aim[0];
                        va[1] = aim[1];
                        va[2] = 0;
                        ang[0] = aim[0] / -3.0f;
                        ang[1] = aim[1];
                        ang[2] = 0;
                    }
                }
                if (!scenario && g_omPlaying && GameMode() <= 2) // other_goals.inl: where the plugin's match is
                {
                    float y = aim[1], p = aim[0], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    if (DriveOmGoal(fakeclient, st, y, p, f, sd, bt))
                    {
                        aim[0] = p;
                        aim[1] = y;
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        st.driven = true;
                        PvpApplyView(v, aim);
                    }
                }
                bool held = !scenario && !OmDriven(fakeclient) && HintThink(fakeclient, st), knives = false; // nav_hints.inl: it holds a place of the player's
                if (!scenario && !OmDriven(fakeclient) && KnifeFight(fakeclient, st, aim, fwd, side, buttons)) // knife_fight.inl
                {
                    st.driven = true;
                    st.pvpControl = true; // (HoldFire keeps off the trigger)
                    PvpApplyView(v, aim);
                    knives = true;
                }
                else if (held && (!PvpMode() || HintKnifeOut(fakeclient)) && HintStep(fakeclient, st, aim, fwd, side, buttons, msec))
                {
                    st.pvpControl = false;
                    st.driven = true;
                    PvpApplyView(v, aim);
                }
                else if (!scenario && PvpMode() && !HdOwns(fakeclient)) // (Hidden: not the Joker or a stalking Betrayer)
                    PvpMixed(fakeclient, st, v, aim, fwd, side, buttons, msec);
                else
                {
                    st.pvpControl = false;
                    if (!scenario && (MdStep(fakeclient, st, aim, fwd, side, buttons, msec) || // bot_mind.inl
                                      TpStep(fakeclient, st, aim, fwd, side, buttons, msec) || // team_play.inl
                                      WtStep(fakeclient, st, aim, fwd, side, buttons, msec))) // weapon_tactics.inl
                    {
                        st.driven = true;
                        PvpApplyView(v, aim);
                    }
                }
                if (held && !knives)
                    HintKeep(fakeclient, aim, fwd, side, buttons);
                if (!scenario && (GameMode() == MODE_ZB2 || GameMode() == MODE_ZB5 || HeroMode(GameMode())))
                    ZB2BotThink(fakeclient); // (Zombie Hero's versions too: modes/zombie_hero.inl)
                if (!scenario && (GameMode() == MODE_ZCON || ZWarMode(GameMode()) || GameMode() == MODE_GDM ||
                                  GameMode() == MODE_SS || GameMode() == MODE_PTN || GameMode() == MODE_MA || GameMode() == MODE_FY ||
                                  GameMode() == MODE_SD || ZtdMode() || UnionMode(GameMode())))
                {
                    if (GameMode() == MODE_ZCON)
                        ZConBotThink(fakeclient, st);
                    else if (ZWarMode(GameMode()))
                    {
                        ZB2BotThink(fakeclient);
                        ZWarBuyPick(fakeclient);
                    }
                    float y = aim[1], f = fwd, sd = side;
                    unsigned short bt = buttons;
                    bool setView = false, moved = false;
                    if (GameMode() == MODE_ZCON   ? ZConMove(fakeclient, st, y, setView, f, sd, bt)
                        : ZWarMode(GameMode())     ? ZWarMove(fakeclient, st, y, setView, f, sd, bt)
                        : ZtdMode()               ? ZtdMove(fakeclient, st, y, setView, f, sd, bt)
                        : UnionMode(GameMode())   ? UnionMove(fakeclient, st, y, setView, f, sd, bt) // modes/zombie_union.inl
                        : GameMode() == MODE_PTN  ? PtnMove(fakeclient, st, y, setView, f, sd, bt)
                        : GameMode() == MODE_MA   ? MaMove(fakeclient, st, y, setView, f, sd, bt)
                        : GameMode() == MODE_FY   ? FyMove(fakeclient, st, y, setView, f, sd, bt)
                        : GameMode() == MODE_SD   ? SdMove(fakeclient, st, y, setView, f, sd, bt)
                                                  : GdmMove(fakeclient, st, y, setView, f, sd, bt))
                    {
                        fwd = f;
                        side = sd;
                        buttons = bt;
                        if (setView)
                        {
                            aim[1] = y;
                            float* ang = (float*)(v + EV_ANGLES);
                            ang[1] = aim[1];
                        }
                        moved = true;
                    }
                    if (GameMode() == MODE_SS)
                        SsFire(fakeclient, v, aim, fwd, side, buttons, msec);
                    float my, mp;
                    if (GameMode() == MODE_MA && MaAim(fakeclient, my, mp))
                    {
                        // modes/metal_arena.inl: the robot it shoots, where the game shoots (fixangle: v_angle); the
                        // game's AI walking (MaMove false): its moves turned from its view to this one
                        if (!moved)
                        {
                            float d = (my - aim[1]) / RAD, c = cosf(d), s = sinf(d);
                            float f2 = fwd * c - side * s, s2 = fwd * s + side * c;
                            fwd = f2;
                            side = s2;
                        }
                        aim[0] = mp;
                        aim[1] = my;
                        float* va = (float*)(v + EV_VANGLE);
                        float* ang = (float*)(v + EV_ANGLES);
                        va[0] = mp;
                        va[1] = my;
                        va[2] = 0;
                        ang[0] = mp / -3.0f;
                        ang[1] = my;
                        st.driven = true;
                    }
                }
                if (!scenario && BeStep(fakeclient, st, aim, fwd, side, buttons, false)) // bot_equipment.inl: a grenade
                {
                    st.driven = true;
                    st.pvpControl = true; // (HoldFire keeps off the trigger)
                    PvpApplyView(v, aim);
                }
                // zombie bots throw their zombie bombs (modes/zombie_skills.inl), over the modes' driving
                if (!scenario && !ZombieRouteStep(fakeclient, st, aim[1], fwd, side, buttons) && // modes/zombie_route.inl: up the ladder to a human
                    !ZombiePileStep(fakeclient, st, v, aim, fwd, side, buttons) &&
                    !(ZombieBombMode(GameMode()) && ZombieBombStep(fakeclient, st, v, aim, fwd, side, buttons)))
                    ZombieClawStep(fakeclient, st, v, aim, fwd, side, buttons); // modes/zombie_claws.inl
                if (monsters)
                {
                    Command cmd{ aim[1], aim[0], fwd, side, buttons };
                    float dt = msec ? msec / 1000.0f : 0.016f;
                    if (cfg.companions)
                    {
                        Drive(fakeclient, st, cmd, dt);
                        fwd = cmd.forward;
                        side = cmd.side;
                    }
                    else
                    {
                        float keepFwd = fwd, keepSide = side;
                        Drive(fakeclient, st, cmd, dt);
                        fwd = keepFwd;
                        side = keepSide;
                    }
                    aim[0] = cmd.pitch < -89.0f ? -89.0f : cmd.pitch > 89.0f ? 89.0f : cmd.pitch;
                    aim[1] = AngleDiff(cmd.yaw, 0.0f); // -180..180
                    buttons = cmd.buttons;
                    st.driven = true;
                    // bots run with pev->fixangle set, so the engine ignores the command's view angles and keeps
                    // pev->v_angle (what the stock AI chose): that is where the bot looks and shoots. Write ours there,
                    // like CBot::ExecuteCommand does with its own (model angles: pitch / -3)
                    float* va = (float*)(v + EV_VANGLE);
                    float* ang = (float*)(v + EV_ANGLES);
                    va[0] = aim[0];
                    va[1] = aim[1];
                    va[2] = 0;
                    ang[0] = aim[0] / -3.0f;
                    ang[1] = aim[1];
                    ang[2] = 0;
                }
                if (monsters && ZfUse(fakeclient, aim, fwd, side, buttons))
                {
                    // Zombie Files: E at a weapon box (modes/zombie_files.inl), over the companion's driving
                    st.driven = true;
                    float* va = (float*)(v + EV_VANGLE);
                    float* ang = (float*)(v + EV_ANGLES);
                    va[0] = aim[0];
                    va[1] = aim[1];
                    va[2] = 0;
                    ang[0] = aim[0] / -3.0f;
                    ang[1] = aim[1];
                    ang[2] = 0;
                }
                if (monsters && scenario && BeStep(fakeclient, st, aim, fwd, side, buttons, true)) // bot_equipment.inl: a grenade
                {
                    st.driven = true;
                    PvpApplyView(v, aim);
                }
                if (monsters && AotDriveBot(fakeclient, st, aim, fwd, side, buttons))
                {
                    // Attack on Titan: the titans' napes (modes/attack_on_titan.inl), over the scenario's driving
                    st.driven = true;
                    float* va = (float*)(v + EV_VANGLE);
                    float* ang = (float*)(v + EV_ANGLES);
                    va[0] = aim[0];
                    va[1] = aim[1];
                    va[2] = 0;
                    ang[0] = aim[0] / -3.0f;
                    ang[1] = aim[1];
                    ang[2] = 0;
                }
            }
        }
    }
    __except (ExceptNote(GetExceptionInformation(), "the bot hook", g_faultsBot))
    {
    }
    PerfMark(3, perfPart);
    if (dbg)
        __try { NavTraverse(fakeclient, *dbg, aim, fwd, side, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && g_aiDebug)
        __try { AiTick(fakeclient, *dbg); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    PerfMark(4, perfPart);
    if (dbg && Now() < dbg->duckUntil && dbg->duckUntil - Now() < 1.0f)
        buttons |= IN_DUCK;
    if (dbg && !dbg->pvpControl && !PvpMode() && GameMode() != 49) // (mode 0: the game's fire stays held, botassist shoots: pvp_mixed.inl)
        __try { HoldFire(fakeclient, *dbg, aim, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg)
        __try { ShPlantStill(fakeclient, fwd, side, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg) // break_way.inl: what it can break in its way
        __try { BreakWay(fakeclient, *dbg, aim, fwd, side, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg) // bot_skills.inl: what its gun does with the right button
        __try { BotSkills(fakeclient, aim, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0 && !practice) // crawl_ways.inl: past each other in a narrow hole
        __try { CrawlWays(fakeclient, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && GameMode() == MODE_MA) // modes/metal_arena.inl: not at its own side's robots and turrets
        __try { MaFriendlyFire(fakeclient, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    PerfMark(5, perfPart);
    // bot_stop and an emotion playing (bot_emotes.inl): last, over every mode's driving
    __try
    {
        if (cfg.enabled && fakeclient && g_edictToVars >= 0 && (F<int>(Vars(fakeclient), EV_FLAGS) & FL_FAKECLIENT) &&
            (BotStopped(fakeclient) || (!practice && BotEmoteStep(fakeclient))))
        {
            fwd = side = up = 0;
            buttons = 0;
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    // on a ladder the game moves a player by the keys held, not by the speeds: the ones of the move decided here, not the
    // game's AI's (it held "back" or a side key in half of the climbs of the play data, and the bot went down or stayed)
    __try
    {
        if (cfg.enabled && fakeclient && g_edictToVars >= 0 && dbg && F<int>(Vars(fakeclient), NAV_EV_MOVETYPE) == NAV_MOVETYPE_FLY)
        {
            buttons &= ~(IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT);
            buttons |= (fwd > 20.0f ? IN_FORWARD : fwd < -20.0f ? IN_BACK : 0) | (side > 20.0f ? IN_MOVERIGHT : side < -20.0f ? IN_MOVELEFT : 0);
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    if (dbg && cfg.enabled && g_edictToVars >= 0)
        __try { WallFreeBot(fakeclient, *dbg, fwd, side, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0 && !practice)
        __try { StillHelp(fakeclient, *dbg, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0 && !practice)
        __try { NarrowFooting(fakeclient, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0 && !practice && g_roomOpts.botHops && !g_omPlaying && BhMode(GameMode()))
        __try { BunnyHop(fakeclient, *dbg, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0 && !practice)
        __try { LedgeJump(fakeclient, *dbg, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0)
        __try { SoStep(fakeclient, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (fwd == 0 && side == 0 && g_edictToVars >= 0 && F<int>(Vars(fakeclient), 0x118) != 5 /* not on a ladder */)
        buttons &= ~(8 | 16 | 512 | 1024); // standing still: no movement keys either (the recordings showed them running against a wall)
    if (dbg && cfg.enabled && g_edictToVars >= 0)
        __try { ErStep(fakeclient, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0)
        __try { DwStep(fakeclient, *dbg, aim, fwd, side, up, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0)
        __try { TrapStep(fakeclient, aim, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && cfg.enabled && g_edictToVars >= 0)
        __try { HeavyCrouch(fakeclient, fwd, side, buttons, Now()); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && g_aiRecFile)
        __try { AiRecordBot(fakeclient, *dbg, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_perfMoveSec += PerfNow() - perfStart;
    g_perfMoves++;
    float omView[3] = {};
    bool omShot = false;
    if (dbg && cfg.enabled && g_edictToVars >= 0 && g_omPlaying)
        __try { omShot = OmAimShot(fakeclient, *dbg, aim, fwd, side, buttons, omView); } __except (EXCEPTION_EXECUTE_HANDLER) {} // other_aim.inl
    g_RunPlayerMove(fakeclient, aim, fwd, side, up, buttons, impulse, msec);
    if (omShot)
        __try { PvpApplyView(Vars(fakeclient), omView); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (dbg && CoopMode()) // debugging is about the scenario modes
        __try { DebugBot(fakeclient, *dbg, aim, buttons); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// radio menus: radio1 = cover me, take point, hold position, regroup, follow me, taking fire;
// radio2 = go, fall back, stick together, get in position, storm the front, report in
static int g_openMenu = 0;
static std::vector<std::string> g_seenCommands;

// only: the bots told by their names (order_words.inl)
static void GiveOrder(Order order, void* by, const std::vector<void*>* only)
{
    int n = 0, all = 0;
    int team = TeamOf(by);
    void* answer = nullptr;
    std::vector<void*> mates;
    for (auto& b : g_bots)
        if (b.edict && (F<int>(Vars(b.edict), EV_FLAGS) & FL_FAKECLIENT) && (!team || TeamOf(b.edict) == team))
            mates.push_back(b.edict);
    all = (int)mates.size();
    if (only)
        mates.erase(std::remove_if(mates.begin(), mates.end(), [&](void* e) { return std::find(only->begin(), only->end(), e) == only->end(); }), mates.end());
    std::vector<void*> reach = only ? mates : OrderReach(by, team, mates); // the room's option: every bot, or the N nearest
    // the room's chances: a bot it reaches may not obey, one further away may obey anyway (each keeps what it was doing)
    std::vector<void*> obey;
    void* refuser = nullptr;
    int farOk = 0, refused = 0;
    for (void* e : mates)
    {
        bool reached = std::find(reach.begin(), reach.end(), e) != reach.end();
        if (OrderObeyed(reached, AfHears(e)))
        {
            obey.push_back(e);
            farOk += !reached;
        }
        else if (reached)
        {
            refused++;
            if (!refuser && Alive(e))
                refuser = e;
        }
    }
    HoldForget(by);
    if ((int)obey.size() == all)
        g_teamOrder = order;
    for (auto& b : g_bots)
    {
        if (!b.edict || std::find(obey.begin(), obey.end(), b.edict) == obey.end())
            continue;
        if (!answer && Alive(b.edict))
            answer = b.edict;
        b.order = order;
        b.ordered = true;
        b.commander = by;
        HoldGiven(b.edict, b);
        b.path.clear();
        if (order == ORDER_HOLD)
        {
            b.holdSpot = Origin(b.edict);
            b.holdYaw = F<float>(Vars(by), EV_VANGLE + 4);
        }
        n++;
    }
    Log("order: %s (%d of %d bots: %d of them further away; %d near ones said no)", OrderName(order), n, all, farOk, refused);
    if (Voices() != "off" && answer)
        FakeCommand(answer, "roger");
    if (Voices() != "off" && refuser)
        FakeCommand(refuser, "negative");
}

#include "order_words.inl" // orders in ordinary words (after Loner-Strike's)
static void OrderInWords(void* player, const char* said)
{
    if (!said || !*said || said[0] == '/' || GameMode() == 16 /* Soccer: its own orders */)
        return;
    std::vector<std::string> names;
    std::vector<void*> who, only;
    int team = TeamOf(player);
    for (auto& b : g_bots)
        if (b.edict && (F<int>(Vars(b.edict), EV_FLAGS) & FL_FAKECLIENT) && (!team || TeamOf(b.edict) == team))
        {
            names.push_back(String(F<int>(Vars(b.edict), EV_NETNAME)));
            who.push_back(b.edict);
        }
    std::vector<int> to;
    int order = OwOrder(said, names, to);
    if (order < 0 || who.empty())
        return;
    for (int i : to)
        only.push_back(who[i]);
    GiveOrder((Order)order, player, only.empty() ? nullptr : &only);
}

// true: the command stops here (botassist's own menu took it)
static bool OnPlayerCommand(void* player)
{
    const char* cmd = g_CmdArgv(0);
    if (!cmd || !*cmd)
        return false;
    std::string c = cmd;
    for (auto& ch : c)
        ch = (char)tolower(ch);
    if (ZombieAiPlayerCommand(player, c)) // Zombie (mode 24): kicks of the room's AI players refused
        return true;
    if (ClPlayerCommand(player, c)) // custom_looks.inl: /mods and /looks
        return true;
    if (CgPlayerCommand(player, c)) // custom_guns.inl: /guns, the guns of the mods
        return true;
    if (ShelterPlayerCommand(player, c)) // Zombie Shelter: the orders menu
        return true;
    if (ScenarioPlayerCommand(player, c)) // the scenario modes: the orders menu
        return true;
    if (SoccerPlayerCommand(player, c)) // Soccer: the orders menu
        return true;
    UnionPlayerCommand(player, c); // modes/zombie_union.inl: a bought gun with its whole ammo
    Z4PlayerCommand(player, c); // modes/zombie4_darkness.inl: the two grenades of the buy window
    RespawnBuysCommand(player, c); // respawn_buys.inl: Hidden and Battle Rush keep the loadout sent while dead
    if (c == "joinclass")
    {
        // what a player's character choice looks like, next to what botassist gives the bots
        const char* a1 = g_CmdArgv(1);
        void* pl = PrivateOf(player);
        unsigned char* p = (unsigned char*)pl;
        Log("player joinclass %s (now: +0xcd4 %d, class index +0x2156 %d, default flag +0x2155 %d)", a1 ? a1 : "",
            p ? *(int*)(p + 0xcd4) : -1, p ? *(unsigned short*)(p + 0x2156) : -1, p ? p[0x2155] : -1);
        if (int i = CwIndex(player))
            if (i > 0 && i < 65 && MiJoin(player, i, a1)) // mod_items.inl: the mods' characters
                return true;
    }
    else if (cfg.logCommands && (c == "menuselect" || c.compare(0, 5, "radio") == 0))
    {
        const char* a1 = g_CmdArgv(1);
        Log("player command: %s %s (open menu %d)", c.c_str(), a1 ? a1 : "", g_openMenu);
    }
    else if (cfg.logCommands && c == "useitem")
    {
        static int reports = 0; // which skill or item key (Zombie Union's items come through here)
        const char* a1 = g_CmdArgv(1);
        if (reports++ < 40)
            Log("player command: useitem %s (mode %d)", a1 ? a1 : "", GameMode());
    }
    else if (cfg.logCommands && g_seenCommands.size() < 60)
    {
        bool known = false;
        for (auto& s : g_seenCommands)
            known |= s == c;
        if (!known)
        {
            g_seenCommands.push_back(c);
            Log("player command: %s", c.c_str());
        }
    }
    if (c == "radio1" || c == "radio2" || c == "radio3")
    {
        if (GameMode() != MODE_PTN) // there they are the partner's orders
            g_openMenu = c[5] - '0';
        return false;
    }
    // chat orders: "/follow", "/hold", "/cover", "/free" (also without the slash, in any case)
    if (c == "say" || c == "say_team")
    {
        const char* a = g_CmdArgv(1);
        std::string t = a ? a : "";
        for (auto& ch : t)
            ch = (char)tolower(ch);
        while (!t.empty() && (t[0] == '/' || t[0] == '!' || t[0] == ' ' || t[0] == '"'))
            t.erase(0, 1);
        while (!t.empty() && (t.back() == ' ' || t.back() == '"'))
            t.pop_back();
        BcHeard(player, t); // bot_chat.inl
        if (DcSaid(player, t) || PrSaid(player, a, t)) // dice.inl: "!rtd"; play_record.inl: "/norecord"
            return true;
        if (t == "follow" || t == "followme" || t == "regroup")
            GiveOrder(ORDER_FOLLOW, player);
        else if (t == "cover" || t == "coverme")
            GiveOrder(ORDER_ESCORT, player);
        else if (t == "hold" || t == "holdpos" || t == "stay")
            GiveOrder(ORDER_HOLD, player);
        else if (t == "free" || t == "go" || t == "takepoint")
            GiveOrder(ORDER_INDEPENDENT, player);
        else
        {
            // the whole line (argv past the last one is "": say "/additem 5 1" or say /additem 5 1)
            std::string all = a ? a : "";
            for (int i = 2; i < 16; i++)
            {
                const char* more = g_CmdArgv(i);
                if (!more || !*more)
                    break;
                all += std::string(" ") + more;
            }
            if (ChatCommandInMatch(player, all.c_str()))
                return true; // the server's command: done, not said
            OrderInWords(player, all.c_str());
        }
        return false;
    }
    int pick = -1;
    if (c == "menuselect")
    {
        const char* a = g_CmdArgv(1);
        pick = a ? atoi(a) : -1;
        int menu = g_openMenu;
        g_openMenu = 0;
        if (menu == 1)
            c = pick == 1 ? "coverme" : pick == 2 ? "takepoint" : pick == 3 ? "holdpos" : pick == 4 ? "regroup" : pick == 5 ? "followme" : "";
        else if (menu == 2)
            c = pick == 1 ? "go" : pick == 2 ? "fallback" : pick == 3 ? "sticktog" : pick == 4 ? "getinpos" : pick == 5 ? "stormfront" : "";
        else
            return false;
    }
    if (c == "followme" || c == "regroup" || c == "sticktog" || c == "fallback")
        GiveOrder(ORDER_FOLLOW, player);
    else if (c == "coverme")
        GiveOrder(ORDER_ESCORT, player);
    else if (c == "holdpos" || c == "getinpos")
        GiveOrder(ORDER_HOLD, player);
    else if (c == "takepoint" || c == "stormfront" || c == "go")
        GiveOrder(ORDER_INDEPENDENT, player);
    return false;
}

// "DSBot": Hide-Out's Call bot / Remove bot (see g_playerBotCall)
static bool IsPlayerBotCall()
{
    const char* cmd = g_CmdArgv(0);
    return cmd && !_stricmp(cmd, "dsbot");
}

#include "command_mark.inl" // the engine's mark on a player's command: taken down for the ones botassist keeps too
static void HookedClientCommand(void* player)
{
    bool botCall = false;
    __try
    {
        // (a command the game says for a player, "respawn" at the end of the wait, isn't in the engine's words, which still
        // hold what the player typed last: nothing for botassist's menus)
        const bool own = *(unsigned char*)(MP_FAKECMD_FLAG + g_mpDelta);
        if (own)
            TakeCommandMark(); // (whatever a player said before)
        if (player && g_CmdArgv && !own && GnoBlocksCommand(player, g_CmdArgv(0)))
        {
            TakeCommandMark();
            return;
        }
        if (cfg.enabled && player && g_edictToVars >= 0 && IsHuman(player))
        {
            if (own)
            {
                g_ClientCommandTrampoline(player);
                return;
            }
            if (OnPlayerCommand(player))
            {
                TakeCommandMark();
                return; // botassist's own menu took it
            }
            botCall = IsPlayerBotCall();
        }
        else if (cfg.enabled && player && g_edictToVars >= 0 && (F<int>(Vars(player), EV_FLAGS) & FL_FAKECLIENT))
        {
            if (OnBotCommand(player))
            {
                TakeCommandMark();
                return; // dropped
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
    if (!botCall)
    {
        g_ClientCommandTrampoline(player);
        return;
    }
    // the bot the game adds now was asked for by the player (RoomBotQuota lets it in)
    g_playerBotCall++;
    __try
    {
        g_ClientCommandTrampoline(player);
    }
    __finally
    {
        g_playerBotCall--;
    }
}

// ---------------------------------------------------------------- installation
#include "readable.inl" // Readable: whether memory can be read, at the same small cost however much is loaded

// entvars_t lives inside edict_t; pev->pContainingEntity points back to the edict
static void CalibrateEdict(void* edict)
{
    for (int k = 0; k <= 0x400; k += 4)
    {
        unsigned char* v = (unsigned char*)edict + k;
        if (Readable(v + EV_CONTAINING_ENTITY, 4) && *(void**)(v + EV_CONTAINING_ENTITY) == edict)
        {
            g_edictToVars = k;
            Log("edict_t -> entvars_t offset: 0x%x", k);
            return;
        }
    }
}

static void CalibratingRunPlayerMove(void* fakeclient, const float* angles, float fwd, float side, float up,
                                     unsigned short buttons, unsigned char impulse, unsigned char msec)
{
    if (g_edictToVars < 0 && fakeclient)
        __try { CalibrateEdict(fakeclient); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    HookedRunPlayerMove(fakeclient, angles, fwd, side, up, buttons, impulse, msec);
}

static void CalibratingClientCommand(void* player)
{
    if (g_edictToVars < 0 && player)
        __try { CalibrateEdict(player); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    HookedClientCommand(player);
}

// ClientCommand starts with "push ebp; mov ebp, esp; push -1; push imm32" (10 bytes): those run from a trampoline
static bool DetourClientCommand(unsigned char* fn)
{
    if (fn[0] == 0xe9) // already detoured by an earlier load of this mp.dll
        return true;
    if (!(fn[0] == 0x55 && fn[1] == 0x8b && fn[2] == 0xec && fn[3] == 0x6a && fn[4] == 0xff && fn[5] == 0x68))
    {
        Log("ClientCommand has unexpected code; radio orders disabled");
        return false;
    }
    unsigned char* tramp = (unsigned char*)VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp)
        return false;
    memcpy(tramp, fn, 10);
    tramp[10] = 0xe9;
    *(int*)(tramp + 11) = (int)((fn + 10) - (tramp + 15));
    g_ClientCommandTrampoline = (ClientCommandFn)tramp;
    DWORD old;
    VirtualProtect(fn, 10, PAGE_EXECUTE_READWRITE, &old);
    unsigned char patch[10] = { 0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90 };
    *(int*)(patch + 1) = (int)((unsigned char*)CalibratingClientCommand - (fn + 5));
    memcpy(fn, patch, 10);
    VirtualProtect(fn, 10, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 10);
    return true;
}

static bool SafeEdictNameAndTeam(void* edict, const char* name, bool* nameMatch, int* outTeam)
{
    *nameMatch = false;
    *outTeam = 0;
    if (!edict || g_edictToVars < 0)
        return false;
    __try
    {
        const char* cur = String(F<int>(Vars(edict), EV_NETNAME));
        if (cur && !strcmp(cur, name))
            *nameMatch = true;
        if (g_edictToPrivate >= 0)
            *outTeam = TeamOf(edict);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// In one-team co-op modes (Zombie Scenario, Zombie Shelter Co-op, etc.), mp.dll's old bot manager can hit a
// split-quota path that budgets half the room for CT (e.g. 10 / 2 = 5 seats including the host) and kicks
// the remaining friendly bots via ServerCommand("kick \"<name>\"\n") (issue #162). Refuse automatic mp.dll
// kicks of active room AI players on the co-op team; console bot_kick, kick, KickForJoiners, and wrong-team
// T kicks continue to run normally.
static bool CoopQuotaKickRefused(const char* cmd, DWORD ret)
{
    if (!cfg.enabled || !cmd || g_consoleBotKick || !CoopOneTeam() || !g_matchKnown || _strnicmp(cmd, "kick ", 5))
        return false;
    const char* p = cmd + 5;
    while (*p == ' ' || *p == '\t')
        p++;
    std::string name;
    if (*p == '"')
    {
        p++;
        const char* end = strchr(p, '"');
        if (end)
            name.assign(p, end - p);
    }
    else
    {
        const char* end = p;
        while (*end && *end != ' ' && *end != '\t' && *end != '\r' && *end != '\n' && *end != ';')
            end++;
        name.assign(p, end - p);
    }
    if (name.empty())
        return false;
    bool isRoomBot = false;
    int team = 0;
    EnterCriticalSection(&g_matchLock);
    for (auto& m : g_matchBots)
    {
        if (m.fakePlayer || m.gone)
            continue;
        bool nameMatch = m.name == name;
        int botTeam = 0;
        if (m.edict)
        {
            bool edictMatch = false;
            SafeEdictNameAndTeam(m.edict, name.c_str(), &edictMatch, &botTeam);
            nameMatch |= edictMatch;
        }
        if (nameMatch)
        {
            isRoomBot = true;
            team = botTeam;
            break;
        }
    }
    LeaveCriticalSection(&g_matchLock);
    if (!isRoomBot || team == 1)
        return false;
    static int loggedLevel = -1;
    static std::vector<std::string> logged;
    if (loggedLevel != g_nav.level)
    {
        loggedLevel = g_nav.level;
        logged.clear();
    }
    if (std::find(logged.begin(), logged.end(), name) == logged.end() && logged.size() < 64)
    {
        logged.push_back(name);
        Log("co-op quota kick of '%s' from mp:%08lx refused (room AI player)", name.c_str(),
            ret >= g_mpLo && ret < g_mpHi ? ret - g_mpDelta : ret);
    }
    return true;
}

static bool Install(HMODULE mp)
{
    DWORD base = (DWORD)mp;
    DWORD delta = base - MP_PREFERRED_BASE;
    void** table = (void**)(MP_ENGFUNCS + delta);
    unsigned char* site = (unsigned char*)(MP_EXECUTECOMMAND_CALL + delta);

    // only touch the mp.dll this was written for: CBot::ExecuteCommand must call g_engfuncs.pfnRunPlayerMove here
    if (!Readable(site, 6) || site[0] != 0xff || site[1] != 0x15 || *(void***)(site + 2) != &table[ENG_RUNPLAYERMOVE])
    {
        Log("mp.dll at 0x%08lx is not the expected build; bots left unchanged", base);
        return false;
    }
    if (!table[ENG_RUNPLAYERMOVE] || !table[ENG_TRACELINE] || !table[ENG_FINDENTITYINSPHERE] || !table[ENG_CMD_ARGV] ||
        !table[ENG_LOADFILE] || !table[ENG_FREEFILE] || !table[ENG_CVARGETFLOAT] || !table[ENG_CVARGETSTRING] ||
        !table[ENG_CVARSETSTRING] || !table[ENG_SERVERCOMMAND])
        return false; // engine functions not handed over yet (GiveFnptrsToDll)

    g_FindEntityInSphere = (FindEntityInSphereFn)table[ENG_FINDENTITYINSPHERE];
    g_TraceLine = (TraceLineFn)table[ENG_TRACELINE];
    g_TraceHull = (TraceHullFn)table[ENG_TRACEHULL];
    g_TraceModel = (TraceModelFn)table[ENG_TRACEMODEL];
    g_CmdArgv = (CmdArgvFn)table[ENG_CMD_ARGV];
    NavHookFiles(table);
    g_CVarGetFloat = (CVarGetFloatFn)table[ENG_CVARGETFLOAT];
    g_CVarGetString = (CVarGetStringFn)table[ENG_CVARGETSTRING];
    g_CVarSetString = (CVarSetStringFn)table[ENG_CVARSETSTRING];
    g_ServerCommand = (ServerCommandFn)table[ENG_SERVERCOMMAND];
    g_GetRoom = (GetRoomFn)table[165];
    g_IndexOfEdict = (IndexOfEdictFn)table[76];
    g_GetInfoKeyBuffer = (GetInfoKeyBufferFn)table[112];
    g_SetClientKeyValue = (SetClientKeyValueFn)table[115];
    g_CreateFakeClient = (CreateFakeClientFn)table[ENG_CREATEFAKECLIENT];
    g_FreeEntPrivateData = (EdictFn)table[ENG_FREEENTPRIVATEDATA];
    g_SetClientMaxspeed = (SetClientMaxspeedFn)table[ENG_SETCLIENTMAXSPEED];
    g_MessageBegin = (MessageBeginFn)table[ENG_MESSAGEBEGIN];
    g_DecalIndex = (DecalIndexFn)table[ENG_DECALINDEX];
    g_AmbientSound = (AmbientSoundFn)table[ENG_AMBIENTSOUND];
    g_MessageEnd = (MessageEndFn)table[ENG_MESSAGEEND];
    g_WriteByte = (WriteIntFn)table[ENG_WRITEBYTE];
    g_WriteShort = (WriteIntFn)table[ENG_WRITESHORT];
    g_WriteCoord = (WriteCoordFn)table[ENG_WRITECOORD];
    g_WriteString = (WriteStringFn)table[59]; // pfnWriteString (mp.dll's ShowMenu writes its text with it)
    if (table[ENG_RUNPLAYERMOVE] != (void*)CalibratingRunPlayerMove)
        g_RunPlayerMove = (RunPlayerMoveFn)table[ENG_RUNPLAYERMOVE];
    g_pGlobals = (DWORD**)(MP_GLOBALS + delta);
    g_mpDelta = delta;

    bool orders = DetourClientCommand((unsigned char*)(MP_CLIENTCOMMAND + delta));
    DWORD old;
    VirtualProtect(&table[ENG_RUNPLAYERMOVE], 4, PAGE_READWRITE, &old);
    InterlockedExchangePointer(&table[ENG_RUNPLAYERMOVE], (void*)CalibratingRunPlayerMove);
    VirtualProtect(&table[ENG_RUNPLAYERMOVE], 4, old, &old);
    Log("hooked mp.dll at 0x%08lx: companions %s, radio orders %s, follow distance %.0f, buying from %d weapons",
        base, cfg.companions ? "on" : "off (aim only)", orders ? "on" : "off", cfg.followDistance,
        cfg.buyAnyWeapon ? (int)(cfg.primaries.size() + cfg.pistols.size()) : 0);
    HookBotManager(delta);
    return true;
}

// ---------------------------------------------------------------- the room's "AI settings" button
// GameUI's room panel runs the "BotSetting" command (CRoomPanel OnCommand, 0x105b8816: strcmp, then the dialog
// code at 0x105b884d). It now tells CSNZ_Server to show the AI player editor and opens the game's browser window
// (CCSOMainPanel::OpenWebEvent 0x105a9020 on the main panel [0x10b844fc], like the patched Shop button); the
// shop page sees the request in /api/state and goes to /bots/.
static const DWORD GAMEUI_PREFERRED_BASE = 0x10000000;
static const DWORD GAMEUI_BOTSETTING = 0x105b884d;  // a1 c8 44 b8 10 (mov eax, [0x10b844c8])
static const DWORD GAMEUI_ONCOMMAND_EPILOGUE = 0x105b88ad;
static const DWORD GAMEUI_OPENWEBEVENT = 0x105a9020;
static const DWORD GAMEUI_MAINPANEL = 0x10b844fc;
static DWORD g_gameUiDelta;
static DWORD g_botSettingReturn;

static bool HttpPost(const wchar_t* path, const char* body, std::string* reply)
{
    bool ok = false;
    HINTERNET ses = WinHttpOpen(L"botassist", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses)
        return false;
    WinHttpSetTimeouts(ses, 1000, 1000, 2000, 2000);
    HINTERNET con = WinHttpConnect(ses, L"127.0.0.1", (INTERNET_PORT)cfg.apiPort, 0);
    HINTERNET req = con ? WinHttpOpenRequest(con, L"POST", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    if (req && WinHttpSendRequest(req, L"Content-Type: application/json\r\n", (DWORD)-1L, (LPVOID)body, (DWORD)strlen(body),
                                  (DWORD)strlen(body), 0) &&
        WinHttpReceiveResponse(req, NULL))
    {
        ok = true;
        char buf[4096];
        DWORD got = 0;
        while (reply && WinHttpReadData(req, buf, sizeof(buf), &got) && got)
            reply->append(buf, got);
    }
    if (req)
        WinHttpCloseHandle(req);
    if (con)
        WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

typedef void(__fastcall* OpenWebEventFn)(void* mainPanel, void* edx);

static void __cdecl OnAiSettingsButton()
{
    bool told = HttpPost(L"/api/openview", "{\"view\":\"bots\"}");
    Log("room AI settings button: opening the AI player editor%s", told ? "" : " (server not reachable)");
    void* panel = *(void**)(GAMEUI_MAINPANEL + g_gameUiDelta);
    if (panel)
        ((OpenWebEventFn)(GAMEUI_OPENWEBEVENT + g_gameUiDelta))(panel, nullptr);
}

// The taskbar's VIP and Missions buttons (CSOTaskbar::OnCommand "OpenVIPInfo" / "OpenQuestDlg") open a main panel
// page (0x15 / 0xf, page manager 0x104528c0 vfunc 0x64) the offline game has nothing for: they open the game's
// browser window instead, on the profile page (statistics, medals) and the missions page.
static const DWORD GAMEUI_VIP_PAGE = 0x10597976, GAMEUI_VIP_RETURN = 0x10597984;
static const DWORD GAMEUI_QUEST_PAGE = 0x105972a3, GAMEUI_QUEST_RETURN = 0x105972b1;
static const DWORD GAMEUI_PAGE_MANAGER = 0x104528c0;
static DWORD g_vipReturn, g_questReturn;

static void OpenWebView(const char* view)
{
    char body[64];
    snprintf(body, sizeof(body), "{\"view\":\"%s\"}", view);
    bool told = HttpPost(L"/api/openview", body);
    Log("taskbar: opening the %s page%s", view, told ? "" : " (server not reachable)");
    void* panel = *(void**)(GAMEUI_MAINPANEL + g_gameUiDelta);
    if (panel)
        ((OpenWebEventFn)(GAMEUI_OPENWEBEVENT + g_gameUiDelta))(panel, nullptr);
}
static void __cdecl OnVipButton() { OpenWebView("profile"); }
static void __cdecl OnMissionsButton() { OpenWebView("missions"); }

#include "web_window.inl" // the browser window's own Close button (#226)

static __declspec(naked) void VipStub()
{
    __asm {
        pushad
        call OnVipButton
        popad
        jmp dword ptr [g_vipReturn]
    }
}

static __declspec(naked) void MissionsStub()
{
    __asm {
        pushad
        call OnMissionsButton
        popad
        jmp dword ptr [g_questReturn]
    }
}

// jumped to from the BotSetting branch: run the C++ side, then leave OnCommand through its own epilogue
static __declspec(naked) void BotSettingStub()
{
    __asm {
        pushad
        call OnAiSettingsButton
        popad
        jmp dword ptr [g_botSettingReturn]
    }
}

// ---------------------------------------------------------------- client.dll scoreboard
// The scoreboard builder (client.dll RVA 0x1100e20) formats every team row with an unbounded swprintf helper
// (RVA 0xc5aca0: count 0x7fffffff) into small stack buffers. The spectators row (team 3) can carry an
// uninitialised score (seen: 1650543732, the text "tLab"), and "1650543732 (Muertes)" plus its terminator is
// 42 bytes in a 40-byte buffer: the stack cookie fails and the game closes while loading the match. Those calls
// go through bounded copies (the row shows a cut text instead).
static int __cdecl ScoreFmt20(wchar_t* buf, const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnwprintf_s(buf, 20, _TRUNCATE, fmt, ap);
    va_end(ap);
    return r;
}
static int __cdecl ScoreFmt50(wchar_t* buf, const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnwprintf_s(buf, 50, _TRUNCATE, fmt, ap);
    va_end(ap);
    return r;
}
static int __cdecl ScoreFmt1024(wchar_t* buf, const wchar_t* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = _vsnwprintf_s(buf, 1024, _TRUNCATE, fmt, ap);
    va_end(ap);
    return r;
}

static void FixScoreboard(HMODULE client)
{
    const DWORD helper = 0xc5aca0;
    struct Site
    {
        DWORD rva;
        void* fn;
    } sites[] = {
        { 0x110153e, (void*)ScoreFmt1024 }, // ebp-0x914 (team name)
        { 0x11015af, (void*)ScoreFmt20 },   // ebp-0x38: 0x28 bytes
        { 0x1101760, (void*)ScoreFmt20 },
        { 0x11017f1, (void*)ScoreFmt20 },
        { 0x110183d, (void*)ScoreFmt20 },
        { 0x11016f0, (void*)ScoreFmt50 },   // ebp-0x114: 0x64 bytes
        { 0x1101724, (void*)ScoreFmt50 },
        { 0x11018dd, (void*)ScoreFmt50 },   // ebp-0xb0: 0x64 bytes
        { 0x1101911, (void*)ScoreFmt50 },
        { 0x11019ce, (void*)ScoreFmt50 },
    };
    unsigned char* base = (unsigned char*)client;
    for (auto& s : sites)
    {
        unsigned char* p = base + s.rva;
        if (!Readable(p, 5) || p[0] != 0xe8 || p + 5 + *(int*)(p + 1) != base + helper)
        {
            Log("client.dll scoreboard: unexpected code at +0x%lx, not fixed", s.rva);
            return;
        }
    }
    for (auto& s : sites)
    {
        unsigned char* p = base + s.rva;
        DWORD old;
        VirtualProtect(p + 1, 4, PAGE_EXECUTE_READWRITE, &old);
        *(int*)(p + 1) = (int)((unsigned char*)s.fn - (p + 5));
        VirtualProtect(p + 1, 4, old, &old);
    }
    FlushInstructionCache(GetCurrentProcess(), base + 0x1100e20, 0x1000);
    Log("client.dll scoreboard: team rows formatted with bounds (no crash on a bad spectators score)");
}

#include "shop_poses.inl" // how the inventory's character holds each weapon
#include "gameui_guards.inl"
#include "client_guards.inl" // a monster's shot that closed the game
#include "missing_records.inl" // three tables' missing entries the game crashed on
#include "sprite_blend.inl" // the new effects' black squares
#include "item_extend.inl" // the inventory's [Extend] button for anything with days (#355)
#include "texture_memory.inl" // smaller textures when the game is running out of memory
#include "texture_names.inl" // two models with a texture of the same name
#include "lobby_window.inl" // the lobby's window after alt-tab
#include "room_password.inl" // a room's password reaches the server (#381)
#include "missing_sprites.inl" // a model's sprite that isn't there

static void HookAiSettingsButton(HMODULE gameUi)
{
    g_gameUiDelta = (DWORD)gameUi - GAMEUI_PREFERRED_BASE;
    unsigned char* site = (unsigned char*)(GAMEUI_BOTSETTING + g_gameUiDelta);
    if (!Readable(site, 5))
        return;
    if (site[0] == 0xe9)
        return; // already hooked
    DWORD expectAbs = 0x10b844c8 + g_gameUiDelta;
    if (site[0] != 0xa1 || *(DWORD*)(site + 1) != expectAbs)
    {
        Log("GameUI room panel has unexpected code: AI settings button left as it is");
        return;
    }
    g_botSettingReturn = GAMEUI_ONCOMMAND_EPILOGUE + g_gameUiDelta;
    DWORD old;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)((unsigned char*)BotSettingStub - (site + 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("room AI settings button opens the AI player editor");
}

#include "room_settings_button.inl"
#include "family_button.inl"
#include "mission_chain_button.inl" // the tutorial window's Go to Mission Chain (#155)
#include "info_button.inl"          // the taskbar's Info (#153)
#include "random_weapons.inl" // the buy menu's and the inventory's
#include "friend_buttons.inl"       // the lobby's Add/Accept Friend and My Ban List (#156)
#include "room_owner.inl"           // the room given to another player; what leaving means for whoever runs the match
#include "room_numbers.inl"         // how many players the room's window offers
#include "patreon_banner.inl"       // the lobby's banner: Patreon, and the Season Pass on the next page
#include "room_arms.inl"            // Zombie Hero Classic's arms restriction can be off
#include "room_mods.inl"            // the page about the mods of a room's host
#include "several_games.inl"        // -nomutex: more than one game at once
#include "craft_page.inl"
#include "shop_redirect.inl"

// "call <page manager>" in the button's branch becomes "jmp stub"; the stub jumps back past the page call
static void HookTaskbarButton(DWORD siteVa, DWORD returnVa, void* stub, DWORD* returnSlot, const char* what)
{
    unsigned char* site = (unsigned char*)(siteVa + g_gameUiDelta);
    if (!Readable(site, 5) || site[0] == 0xe9)
        return;
    if (site[0] != 0xe8 || site + 5 + *(int*)(site + 1) != (unsigned char*)(GAMEUI_PAGE_MANAGER + g_gameUiDelta))
    {
        Log("GameUI taskbar has unexpected code: %s button left as it is", what);
        return;
    }
    *returnSlot = returnVa + g_gameUiDelta;
    DWORD old;
    VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
    site[0] = 0xe9;
    *(int*)(site + 1) = (int)((unsigned char*)stub - (site + 5));
    VirtualProtect(site, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    Log("taskbar %s button opens its web page", what);
}

// ---------------------------------------------------------------- create-room mode list: scrolling
// The "Other modes" entries are in the mode grid now (CSNZ_Server Data/GameModeList.csv: mode_fun_order 0), more
// rows than CModeSelectDialogV2 has room for. Its tiles are made in code (0x102e5cc0: slot s at
// (s % 4) * 224, (s / 4) * 58 below the first row) and kept in a vector at +0x1bc / +0x1c0 of 0x34-byte entries
// (+0x20 background, +0x24 icon, +0x2c label, +0x30 check button: only grid tiles have one; the 4 hot modes come
// first). The dialog gets a vgui ScrollBar and the mouse wheel; rows outside the window are hidden.
// Panel vtable: 43 SetVisible, 104 OnThink, 117 OnMouseWheeled (159 slots); ScrollBar adds 159 SetValue,
// 160 GetValue, 161 SetRange, 163 SetRangeWindow, 171 SetButtonPressedScrollValue.
static const DWORD GAMEUI_MODEDLG_VTABLES[] = { 0x108d287c, 0x108d2c74, 0x108d3074 }; // V2, _Select, _Check
static const DWORD GAMEUI_NEW = 0x107b1428;            // operator new (cdecl)
static const DWORD GAMEUI_SCROLLBAR_CTOR = 0x1071f8c0; // ScrollBar(Panel* parent, const char* name, bool vertical)
static const DWORD GAMEUI_SETBOUNDS = 0x106f84e0;      // Panel::SetBounds(x, y, w, h)
static const int MODE_ROW = 58, MODE_COLUMN = 224;
static void* g_ipanel;                                  // vgui2 IPanel (VGUI_Panel007)
static void* g_modeThink[3];
static void* g_modeWheel[3];

typedef void(__fastcall* PanelVoidFn)(void*, void*);
typedef void(__fastcall* PanelIntArgFn)(void*, void*, int);
typedef void(__fastcall* Panel2IntFn)(void*, void*, int, int);
typedef int(__fastcall* PanelGetIntFn)(void*, void*);
typedef void(__fastcall* PanelBoundsFn)(void*, void*, int, int, int, int);
typedef void*(__fastcall* ScrollBarCtorFn)(void*, void*, void*, const char*, bool);
typedef void*(__cdecl* GameNewFn)(size_t);
typedef void(__fastcall* IPanelPosFn)(void*, void*, DWORD, int*, int*);
typedef void(__fastcall* IPanelSetPosFn)(void*, void*, DWORD, int, int);
typedef bool(__fastcall* IPanelBoolFn)(void*, void*, DWORD);

static void** Vt(void* obj) { return *(void***)obj; }
static DWORD VPanelOf(void* panel) { return *(DWORD*)((unsigned char*)panel + 0x28); }
static void IPanelGetPos(void* p, int& x, int& y) { ((IPanelPosFn)Vt(g_ipanel)[3])(g_ipanel, nullptr, VPanelOf(p), &x, &y); }
static void IPanelSetPos(void* p, int x, int y) { ((IPanelSetPosFn)Vt(g_ipanel)[2])(g_ipanel, nullptr, VPanelOf(p), x, y); }
static void IPanelGetSize(void* p, int& w, int& h) { ((IPanelPosFn)Vt(g_ipanel)[5])(g_ipanel, nullptr, VPanelOf(p), &w, &h); }
static bool IPanelVisible(void* p) { return ((IPanelBoolFn)Vt(g_ipanel)[19])(g_ipanel, nullptr, VPanelOf(p)); }
static void SetVisibleV(void* p, bool on) { ((PanelIntArgFn)Vt(p)[43])(p, nullptr, on ? 1 : 0); }

struct ModeTile
{
    void* panel[4];   // background, icon, label, check button
    int x[4], y[4];   // where each is in its tile
    bool hidden[4];   // hidden by the scrolling
    int view;         // the page it's on: 0 the game's modes, 1 those of the "Other" section (other_modes.inl)
};
static struct
{
    unsigned char* dlg = nullptr;
    unsigned char* begin = nullptr;
    int entries = 0;
    void* firstPanel = nullptr;
    std::vector<ModeTile> tiles;
    int x = 0, y = 0; // the first tile
    int rows = 0, shown = 0, top = -1, view = 0;
    DWORD seen = 0;
    void* bar = nullptr;
} g_modes;

static int ModeVtableIndex(void* dlg)
{
    for (int i = 0; i < 3; i++)
        if (*(DWORD*)dlg == GAMEUI_MODEDLG_VTABLES[i] + g_gameUiDelta)
            return i;
    return 0;
}

static void ModeScrollApply(int top)
{
    g_modes.top = top;
    int slot = 0;
    for (size_t i = 0; i < g_modes.tiles.size(); i++)
    {
        ModeTile& t = g_modes.tiles[i];
        bool mine = t.view == g_modes.view;
        int place = mine ? slot++ : 0, row = place / 4;
        bool in = mine && row >= top && row < top + g_modes.shown;
        for (int k = 0; k < 4; k++)
        {
            if (!t.panel[k])
                continue;
            IPanelSetPos(t.panel[k], g_modes.x + place % 4 * MODE_COLUMN + t.x[k], g_modes.y + (row - top) * MODE_ROW + t.y[k]);
            if (k < 3)
                SetVisibleV(t.panel[k], in);
            else if (!in && IPanelVisible(t.panel[k]))
            {
                SetVisibleV(t.panel[k], false); // the check button is only shown in some dialogs: keep that
                t.hidden[k] = true;
            }
            else if (in && t.hidden[k])
            {
                SetVisibleV(t.panel[k], true);
                t.hidden[k] = false;
            }
        }
    }
}

#include "other_modes.inl"
#include "bot_chat.inl" // the AI players write in the chat
#include "other_maps.inl"
#include "other_rounds.inl"
#include "other_names.inl" // their names in the list of rooms and in the room

static void ModeTurnPage(int view)
{
    int count = 0;
    for (auto& t : g_modes.tiles)
        count += t.view == view;
    g_modes.view = view;
    g_modes.rows = (count + 3) / 4;
    if (g_modes.bar)
    {
        void** v = Vt(g_modes.bar);
        ((Panel2IntFn)v[161])(g_modes.bar, nullptr, 0, g_modes.rows);         // SetRange
        ((PanelIntArgFn)v[163])(g_modes.bar, nullptr, g_modes.shown);          // SetRangeWindow
        ((PanelIntArgFn)v[171])(g_modes.bar, nullptr, 1);                      // SetButtonPressedScrollValue
        ((PanelIntArgFn)v[159])(g_modes.bar, nullptr, 0);                      // SetValue
        SetVisibleV(g_modes.bar, g_modes.rows > g_modes.shown);
    }
    ModeScrollApply(0);
}

// the dialog (re)built its tiles: read them, add the scroll bar when they don't fit
static void ModeScrollBuild(unsigned char* dlg, unsigned char* begin, int entries)
{
    for (int i = 0; i < entries; i++)
    {
        unsigned char* e = begin + i * 0x34;
        if (!*(void**)(e + 0x30) || !*(void**)(e + 0x20))
            continue; // a hot mode
        IPanelGetPos(*(void**)(e + 0x20), g_modes.x, g_modes.y);
        break;
    }
    if (entries && *(int*)(begin + (entries - 1) * 0x34) < OTHER_TILE) // (once: the game's own are made again without ours)
    {
        OmAddTiles(dlg, g_modes.x, g_modes.y);
        begin = *(unsigned char**)(dlg + 0x1bc);
        entries = (int)((*(unsigned char**)(dlg + 0x1c0) - begin) / 0x34);
    }
    if (g_modes.dlg != dlg)
        g_modes.bar = nullptr; // another dialog object: its own scroll bar
    g_modes.dlg = dlg;
    g_modes.begin = begin;
    g_modes.entries = entries;
    g_modes.firstPanel = entries ? *(void**)(begin + 0x20) : nullptr;
    g_modes.tiles.clear();
    g_modes.top = -1;
    for (int i = 0; i < entries; i++)
    {
        unsigned char* e = begin + i * 0x34;
        if (!*(void**)(e + 0x30) || !*(void**)(e + 0x20))
            continue; // a hot mode
        ModeTile t = {};
        static const int offs[4] = { 0x20, 0x24, 0x2c, 0x30 };
        for (int k = 0; k < 4; k++)
        {
            t.panel[k] = *(void**)(e + offs[k]);
            if (t.panel[k])
                IPanelGetPos(t.panel[k], t.x[k], t.y[k]);
        }
        for (int k = 3; k >= 0; k--)
            t.x[k] -= t.x[0], t.y[k] -= t.y[0];
        t.view = *(int*)e >= OTHER_BACK ? 1 : 0;
        g_modes.tiles.push_back(t);
    }
    if (g_modes.tiles.empty())
        return;
    int w = 0, h = 0;
    IPanelGetSize(dlg, w, h);
    int firstY = g_modes.y;
    int own = 0;
    for (auto& t : g_modes.tiles)
        own += !t.view;
    g_modes.rows = (own + 3) / 4;
    g_modes.shown = max(1, (h - firstY - 8) / MODE_ROW);
    bool scroll = max(g_modes.rows, ((int)g_modes.tiles.size() - own + 3) / 4) > g_modes.shown;
    if (scroll && !g_modes.bar)
    {
        void* mem = ((GameNewFn)(GAMEUI_NEW + g_gameUiDelta))(0xd0);
        g_modes.bar = mem ? ((ScrollBarCtorFn)(GAMEUI_SCROLLBAR_CTOR + g_gameUiDelta))(mem, nullptr, dlg, "ModeScrollBar", true)
                          : nullptr;
        if (g_modes.bar)
            ((PanelBoundsFn)(GAMEUI_SETBOUNDS + g_gameUiDelta))(g_modes.bar, nullptr, w - 24, firstY, 16,
                                                                  g_modes.shown * MODE_ROW - 10);
    }
    Log("mode list: %d modes in %d rows, %d shown%s", own, g_modes.rows, g_modes.shown, scroll ? ": scroll bar added" : "");
    ModeTurnPage(0);
}

static void ModeScrollUpdate(unsigned char* dlg, int wheel)
{
    __try
    {
        unsigned char* begin = *(unsigned char**)(dlg + 0x1bc);
        unsigned char* end = *(unsigned char**)(dlg + 0x1c0);
        int entries = begin && end > begin ? (int)((end - begin) / 0x34) : 0;
        if (entries > 400)
            return;
        void* first = entries ? *(void**)(begin + 0x20) : nullptr;
        if (dlg != g_modes.dlg || begin != g_modes.begin || entries != g_modes.entries || first != g_modes.firstPanel)
            ModeScrollBuild(dlg, begin, entries);
        else if (g_modes.view && GetTickCount() - g_modes.seen > 700)
            ModeTurnPage(0); // (the window was closed meanwhile)
        g_modes.seen = GetTickCount();
        if (!g_modes.bar || g_modes.rows <= g_modes.shown)
            return;
        void** v = Vt(g_modes.bar);
        if (wheel)
            ((PanelIntArgFn)v[159])(g_modes.bar, nullptr, ((PanelGetIntFn)v[160])(g_modes.bar, nullptr) - wheel);
        int top = ((PanelGetIntFn)v[160])(g_modes.bar, nullptr);
        top = max(0, min(top, g_modes.rows - g_modes.shown));
        if (top != g_modes.top)
            ModeScrollApply(top);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        static int reports = 0;
        if (reports++ < 3)
            Log("mode list: scrolling failed (exception)");
    }
}

static void __fastcall ModeDlgThink(unsigned char* dlg, void*)
{
    ((PanelVoidFn)g_modeThink[ModeVtableIndex(dlg)])(dlg, nullptr);
    ModeScrollUpdate(dlg, 0);
}

static void __fastcall ModeDlgWheel(unsigned char* dlg, void*, int delta)
{
    ModeScrollUpdate(dlg, delta); // the dialog itself does nothing with the wheel (Panel's passes it to the parent)
}

// false: not yet (vgui2.dll comes a second or two after GameUI.dll: asked for only once, the grid was left without scrolling now and then)
static bool HookModeDialog()
{
    HMODULE vgui = GetModuleHandleA("vgui2.dll");
    if (!vgui)
        return false;
    typedef void*(__cdecl * CreateInterfaceFn)(const char*, int*);
    CreateInterfaceFn ci = vgui ? (CreateInterfaceFn)GetProcAddress(vgui, "CreateInterface") : nullptr;
    g_ipanel = ci ? ci("VGUI_Panel007", nullptr) : nullptr;
    if (!g_ipanel)
    {
        Log("mode list: vgui2 IPanel not found, no scrolling");
        return true;
    }
    for (int i = 0; i < 3; i++)
    {
        void** vt = (void**)(GAMEUI_MODEDLG_VTABLES[i] + g_gameUiDelta);
        if (!Readable(vt + 117, 4) || vt[104] == (void*)ModeDlgThink)
            return true;
        g_modeThink[i] = vt[104];
        g_modeWheel[i] = vt[117];
        DWORD old;
        VirtualProtect(vt + 104, 14 * 4, PAGE_READWRITE, &old);
        vt[104] = (void*)ModeDlgThink;
        vt[117] = (void*)ModeDlgWheel;
        VirtualProtect(vt + 104, 14 * 4, old, &old);
    }
    Log("mode list: the create-room mode grid scrolls");
    return true;
}

// ---------------------------------------------------------------- medal texts
// My Info's Medals tab shows each medal (an honor quest of CSNZ_Server) with the game's texts CSO_Quest<2000+id>_Desc1
// / _Cond<n>, which describe the original online conditions. CSNZ_Server's offline ones (GET /api/questtexts)
// replace them: vgui2's ILocalize (VGUI_Localize003, CSO build) finds strings with vtable slots 3 and 4 (both
// (const char* token) -> wchar_t*, "#" optional); both are hooked and answer these tokens first. The table is
// built once and never changed afterwards, so the game's threads can read it freely.
static std::map<std::string, std::wstring>* g_questTexts;
static void* g_locFind[2];
typedef const wchar_t*(__fastcall* LocFindFn)(void* self, void* edx, const char* token);

static const wchar_t* QuestText(const char* token)
{
    if (const wchar_t* leave = LeaveText(token)) // room_owner.inl
        return leave;
    std::map<std::string, std::wstring>* texts = g_questTexts;
    if (!texts || !token)
        return nullptr;
    if (*token == '#')
        token++;
    // the medals' texts and a few others CSNZ_Server changes (the tutorial's rewards, the Point Coupon) are CSO_ tokens; the names and
    // stories in the class menu (classes2/<class>.res, those of the characters the game doesn't have) are Cstrike_ ones
    if (_strnicmp(token, "CSO_", 4) != 0 && _strnicmp(token, "Cstrike_", 8) != 0)
        return nullptr;
    std::string key(token);
    for (char& c : key)
        c = (char)tolower((unsigned char)c);
    if (FvGuideToken(key)) // viper_looks.inl
        token = key.c_str();
    auto it = texts->find(key);
    const std::wstring* english = it == texts->end() ? nullptr : &it->second;
    const wchar_t* own = TrToken(token, english);
    return own ? own : english ? english->c_str() : nullptr;
}

static const wchar_t* __fastcall LocFind3(void* self, void*, const char* token)
{
    const wchar_t* text = QuestText(token);
    return text ? text : ((LocFindFn)g_locFind[0])(self, nullptr, token);
}

// The room's panels show the room's AI difficulty (GameUI 0x10442bd0 and 0x10446080: "#CSO_Bot_Difficulty_<n>"), whatever skill
// each AI player has on the AI players page. Asked from those two, the answer is the bots' own: their common skill, or
// "Random" if they differ; only bots with the room's skill keep the room's text. The server sends the room's bot settings
// when the list changes, which makes the panel ask again (the answer is kept 300 ms, it may ask several times).
static const wchar_t* RoomBotLevelText(void* self, const char* token, void* from)
{
    static const char PREFIX[] = "CSO_Bot_Difficulty_";
    if (*token == '#')
        token++;
    if (_strnicmp(token, PREFIX, sizeof(PREFIX) - 1) || !isdigit((unsigned char)token[sizeof(PREFIX) - 1]))
        return nullptr;
    HMODULE ui = GetModuleHandleA("GameUI.dll");
    DWORD at = ui ? (DWORD)from - (DWORD)ui + 0x10000000 : 0;
    if (!(at >= 0x10442bd0 && at < 0x10443100) && !(at >= 0x10446080 && at < 0x10446800))
        return nullptr;
    static DWORD askedAt = 0;
    static int level = -1; // -1 the room's, -2 random, else the bots' common skill
    DWORD tick = GetTickCount();
    if (!askedAt || tick - askedAt > 300)
    {
        askedAt = tick;
        std::string json = HttpGet(L"/api/roombots");
        int common = -1, seen = 0;
        bool differ = false;
        for (size_t i = json.find("\"skill\":"); i != std::string::npos; i = json.find("\"skill\":", i + 1))
        {
            int skill = atoi(json.c_str() + i + 8);
            differ |= seen && skill != common;
            common = skill;
            seen++;
        }
        level = !seen ? -1 : differ ? -2 : common >= 0 && common < 8 ? common : -1;
    }
    if (level == -1)
        return nullptr;
    if (level == -2)
        return L"Random";
    char own[40];
    snprintf(own, sizeof(own), "#%s%d", PREFIX, level);
    return ((LocFindFn)g_locFind[1])(self, nullptr, own);
}

static const wchar_t* __fastcall LocFind4(void* self, void*, const char* token)
{
    const wchar_t* text = QuestText(token);
    if (!text && token)
        text = RoomBotLevelText(self, token, _ReturnAddress());
    return text ? text : ((LocFindFn)g_locFind[1])(self, nullptr, token);
}

// a flat JSON object of strings ({"key":"text",...}) -> lowercase key -> UTF-16 text
static std::map<std::string, std::wstring>* ParseTexts(const std::string& json)
{
    auto* out = new std::map<std::string, std::wstring>();
    size_t i = 0;
    auto readString = [&](std::string& s) -> bool {
        i = json.find('"', i);
        if (i == std::string::npos)
            return false;
        for (i++; i < json.size() && json[i] != '"'; i++)
        {
            if (json[i] != '\\' || i + 1 >= json.size())
            {
                s += json[i];
                continue;
            }
            char e = json[++i];
            if (e == 'n')
                s += '\n';
            else if (e == 't')
                s += '\t';
            else if (e == 'u' && i + 4 < json.size())
            {
                unsigned cp = strtoul(json.substr(i + 1, 4).c_str(), nullptr, 16);
                i += 4;
                if (cp < 0x80)
                    s += (char)cp;
                else if (cp < 0x800)
                    s += (char)(0xc0 | (cp >> 6)), s += (char)(0x80 | (cp & 0x3f));
                else
                    s += (char)(0xe0 | (cp >> 12)), s += (char)(0x80 | ((cp >> 6) & 0x3f)), s += (char)(0x80 | (cp & 0x3f));
            }
            else
                s += e;
        }
        i++;
        return true;
    };
    for (;;)
    {
        std::string key, value;
        if (!readString(key))
            break;
        size_t colon = json.find(':', i);
        if (colon == std::string::npos)
            break;
        i = colon + 1;
        if (!readString(value))
            break;
        int n = MultiByteToWideChar(CP_UTF8, 0, value.c_str(), (int)value.size(), nullptr, 0);
        std::wstring w(n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, value.c_str(), (int)value.size(), &w[0], n);
        for (char& c : key)
            c = (char)tolower((unsigned char)c);
        (*out)[key] = w;
    }
    return out;
}

// The game's ILocalize. The game loads vgui2.dll as it starts, lets go of it and loads it again some seconds later: one asked for
// in between was read when it was no longer there, and the game closed as it started (seen 2026-12-24, with the server's answer
// ready at once). So: only once GameUI.dll, which comes after it, and the same vgui2.dll have been there for a while; and held
// from then on.
static void** FindLocalize()
{
    typedef void*(__cdecl * CreateInterfaceFn)(const char*, int*);
    HMODULE seen = nullptr;
    int times = 0;
    for (int i = 0; i < 2400; i++)
    {
        HMODULE vgui = GetModuleHandleA("GameUI.dll") ? GetModuleHandleA("vgui2.dll") : nullptr;
        times = vgui && vgui == seen ? times + 1 : 0;
        seen = vgui;
        HMODULE held = nullptr;
        if (times >= 8 && GetModuleHandleExA(0, "vgui2.dll", &held))
        {
            CreateInterfaceFn ci = (CreateInterfaceFn)GetProcAddress(held, "CreateInterface");
            void** loc = ci ? (void**)ci("VGUI_Localize003", nullptr) : nullptr;
            if (loc)
                return loc;
            FreeLibrary(held);
        }
        Sleep(250);
    }
    return nullptr;
}

static DWORD WINAPI QuestTexts(LPVOID)
{
    std::string json;
    for (int i = 0; i < 120 && json.size() < 2; i++)
    {
        json = HttpGet(L"/api/questtexts");
        if (json.size() < 2)
            Sleep(5000);
    }
    if (json.size() < 2)
    {
        Log("medal texts: CSNZ_Server didn't answer /api/questtexts, the Medals tab keeps the game's texts");
        return 0;
    }
    g_questTexts = ParseTexts(json);
    if (g_questTexts) FvTrialTexts(*g_questTexts);
    TrLoad(HttpGet(L"/api/translation")); // translation.inl

    void** loc = FindLocalize();
    if (!loc)
    {
        Log("medal texts: vgui2 ILocalize not found");
        return 0;
    }
    InstallMenuLeftOpen(); // (vgui2.dll stays from here on)
    void** vt = *(void***)loc;
    if (vt[3] == (void*)LocFind3)
        return 0;
    g_locFind[0] = vt[3];
    g_locFind[1] = vt[4];
    DWORD old;
    VirtualProtect(vt + 3, 2 * sizeof(void*), PAGE_READWRITE, &old);
    vt[3] = (void*)LocFind3;
    vt[4] = (void*)LocFind4;
    VirtualProtect(vt + 3, 2 * sizeof(void*), old, &old);
    Log("game texts: %d texts replaced (the Medals tab's offline conditions, the tutorial's rewards...)", (int)g_questTexts->size());
    return 0;
}

// Steam achievements: CSNZ_Server sends the game's Steam packet (192) only to a client whose Steam API is up (the
// game's handler has no ISteamUserStats otherwise and crashes). The login doesn't say it (user name + password), so
// botassist checks SteamAPI_GetHSteamPipe like the game does and tells the server (POST /api/steam, answered once a
// character is logged in on this computer); again now and then, for a new login.
static DWORD WINAPI ReportSteam(LPVOID)
{
    bool told = false;
    for (;;)
    {
        Sleep(told ? 30000 : 5000);
        HMODULE api = GetModuleHandleA("steam_api.dll");
        typedef int(__cdecl * PipeFn)();
        PipeFn pipe = api ? (PipeFn)GetProcAddress(api, "SteamAPI_GetHSteamPipe") : nullptr;
        if (!pipe || !pipe())
            continue;
        std::string reply;
        bool ok = HttpPost(L"/api/steam", "{\"steam\":true}", &reply) && reply.find("\"ok\":true") != std::string::npos;
        if (ok && !told)
            Log("Steam: the Steam API is up, CSNZ_Server sends the Steam achievements");
        told = ok;
    }
}

// The lobby's Decoder window (GameUI CGachaponDecoderDlg) lists a decoder when the name in its item row (ItemBoxName,
// item vfunc 0x74) is in hw's item box registry (0x2e2adc0: a vector of boxes at +4/+8, each with its name as a
// std::string at +4), which the server's Metadata ItemBox fills (one box per decoder id, hw 0x255fb40), and, for the ones
// the player owns, when the item's vfunc 0x78 is true (and its id was over 954: patched, apply_patches.py). Logged once
// per change of the registry, with each decoder's name and vfunc 0x78, so the next test tells which condition still fails.
static const DWORD HW_ITEMBOX_REGISTRY = 0x2e2adc0, HW_ITEM_TABLE = 0x3f24638, HW_ITEM_TABLE_LOADED = 0x3f24628;
static const char* StdStringAt(unsigned char* s)
{
    unsigned size = *(unsigned*)(s + 0x10), cap = *(unsigned*)(s + 0x14);
    const char* p = cap > 15 ? *(const char**)s : (const char*)s;
    return size < 256 && Readable(p, size + 1) ? p : "?";
}
// appends to a fixed buffer (no C++ objects: the caller runs under __try)
static void Cat(char* out, size_t cap, const char* fmt, ...)
{
    size_t len = strlen(out);
    if (len + 1 >= cap)
        return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(out + len, cap - len, fmt, ap);
    va_end(ap);
}
static int DecoderDiagRaw(char* out, size_t cap)
{
    __try
    {
        unsigned char* reg = (unsigned char*)(g_hwLo + HW_ITEMBOX_REGISTRY - HW_BASE);
        unsigned char** b = *(unsigned char***)(reg + 4);
        unsigned char** e = *(unsigned char***)(reg + 8);
        int n = b && e > b && e - b < 4096 ? (int)(e - b) : 0;
        for (int i = 0; i < n && i < 120; i++)
            if (Readable(b[i], 0x24))
                Cat(out, cap, "%s%s", i ? ", " : "", StdStringAt(b[i] + 4));
        unsigned char* loaded = (unsigned char*)(g_hwLo + HW_ITEM_TABLE_LOADED - HW_BASE);
        if (!n || (!*(int*)loaded && !*(int*)(loaded + 4)))
            return n;
        static const int ids[] = { 165,  173,  396,  533,  552,  555,  576,  774,  803,  806,  871,  872,  886,  955,  956,
                                   957,  958,  975,  976,  985,  2198, 2599, 8097, 8261, 8292, 8293, 8308, 8309, 8310, 8311,
                                   8312, 8453, 8616, 8617, 8898, 9053, 9084, 9116, 9144, 9184, 9330, 9633, 9706, 9707 };
        typedef void*(__thiscall * GetFn)(void*, int);
        typedef const char*(__thiscall * NameFn)(void*);
        typedef char(__thiscall * FlagFn)(void*);
        void* table = (void*)(g_hwLo + HW_ITEM_TABLE - HW_BASE);
        GetFn get = (GetFn)(*(void***)table)[0xc / 4];
        Cat(out, cap, " | decoders (id name vfunc78):");
        for (int id : ids)
        {
            void* item = get(table, id);
            if (!item)
            {
                Cat(out, cap, " %d -;", id);
                continue;
            }
            void** vt = *(void***)item;
            const char* name = ((NameFn)vt[0x74 / 4])(item);
            char flag = ((FlagFn)vt[0x78 / 4])(item);
            Cat(out, cap, " %d %s %d;", id, name && Readable(name, 1) ? name : "?", (int)flag);
        }
        return n;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        Cat(out, cap, " (exception)");
        return -1;
    }
}
static void DecoderDiag()
{
    static int last = 0, reports = 0;
    if (!g_hwLo)
        ModuleRange("hw.dll", g_hwLo, g_hwHi);
    if (!g_hwLo || reports >= 6)
        return;
    __try
    {
        unsigned char* reg = (unsigned char*)(g_hwLo + HW_ITEMBOX_REGISTRY - HW_BASE);
        unsigned char** b = *(unsigned char***)(reg + 4);
        unsigned char** e = *(unsigned char***)(reg + 8);
        int n = b && e > b ? (int)(e - b) : 0;
        // only a list that is whole and has stopped growing: this runs on our own thread, and while the game was still
        // filling it an empty entry threw (caught, but it took the session's crash dump from the real crash, #243)
        static int seen = -1;
        bool settled = n == seen;
        seen = n;
        if (n == last || !settled)
            return;
        for (int i = 0; i < n; i++)
            if (!b[i] || !*(void**)b[i])
                return;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return;
    }
    static char text[6000];
    text[0] = 0;
    int n = DecoderDiagRaw(text, sizeof(text));
    last = n;
    reports++;
    Log("decoder window: %d item boxes registered: %s", n, text);
}

// ---------------------------------------------------------------- the player's field of view and frame rate
// botassist.ini [Display] (the launcher's More > Field of view / Uncapped frame rate): Fov -> default_fov (the client's
// field of view when the server sets none), FpsMax -> fps_max (the game's is 101; it raises anything under 60 to 60).
// 0 = the game's own. Typed into hw.dll's command buffer (Cbuf_AddText 0x23d8710) a while after the game started and
// again when a match's server starts (its configs may set them back). The console takes them too.
static void ApplyDisplay()
{
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%sbotassist.ini", g_dir);
    int fov = GetPrivateProfileIntA("Display", "Fov", 0, ini);
    int fps = GetPrivateProfileIntA("Display", "FpsMax", 0, ini);
    HMODULE hw = GetModuleHandleA("hw.dll");
    if (!hw || (fov <= 0 && fps <= 0))
        return;
    typedef void (*CbufAddTextFn)(const char* text);
    auto addText = (CbufAddTextFn)((DWORD)hw - 0x1D00000 + 0x23D8710);
    char cmd[96] = "";
    if (fov >= 60 && fov <= 150)
        snprintf(cmd + strlen(cmd), sizeof(cmd) - strlen(cmd), "default_fov %d\n", fov);
    if (fps >= 60 && fps <= 1000)
        snprintf(cmd + strlen(cmd), sizeof(cmd) - strlen(cmd), "fps_max %d\n", fps);
    if (!*cmd)
        return;
    __try { addText(cmd); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    Log("display: field of view %d, fps_max %d (botassist.ini [Display])", fov, fps);
}

// The frame rate stuck at 64-65 for many players, uncapped or not (reports 2026-11-25/26): the engine waits between
// frames with Sleep, and Sleep lasts at least one tick of the system timer, 15.6 ms (64 per second) unless the
// process asks for 1 ms ticks. Windows 10 2004 and later honour that per process only, and Windows 11 drops it for a
// process whose window isn't visible unless it opts out (ProcessPowerThrottling, IGNORE_TIMER_RESOLUTION).
static void AskForFineTimer()
{
    HMODULE winmm = LoadLibraryA("winmm.dll");
    typedef UINT(WINAPI * TimeBeginPeriodFn)(UINT);
    auto begin = winmm ? (TimeBeginPeriodFn)GetProcAddress(winmm, "timeBeginPeriod") : nullptr;
    UINT r = begin ? begin(1) : (UINT)-1;
    struct
    {
        ULONG Version, ControlMask, StateMask;
    } throttling = { 1, 0x4 /* PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION */, 0 /* off: keep honouring it */ };
    typedef BOOL(WINAPI * SetProcessInformationFn)(HANDLE, int, void*, DWORD);
    auto setInfo = (SetProcessInformationFn)GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessInformation");
    BOOL t = setInfo ? setInfo(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &throttling, sizeof(throttling)) : FALSE;
    Log("timer: 1 ms ticks %s%s (the frame rate is no longer held at 64)", r == 0 ? "on" : "NOT on",
        t ? ", kept while the window is hidden" : "");
}

static void InstallUnionPanelReload(); // modes/zombie_union_texts.inl
static DWORD WINAPI Watcher(LPVOID)
{
    AskForFineTimer();
    HMODULE hooked = NULL;
    HMODULE uiHooked = NULL;
    bool modesHooked = false;
    HMODULE clientFixed = NULL;
    DWORD uiSince = 0;
    bool displayDone = false;
    InstallGameCrashWatch(); // crash_watch.inl: the game's crashes and hangs, for problem reports
    InstallWeaponJsonGuard(); // weapon_json_guard.inl
    InstallVfxGuard();       // vfx_guard.inl
    InstallVfxErrors();
    for (;;)
    {
        CrashWatchTick();
        TxKindAway(); // modes/scenario_tx_kind.inl
        VcReadFile(); // view_options.inl
        HudStyleWatch(GetModuleHandleA("client.dll"), (int)Vc().hud); // hud_style.inl
        MnAsk(); // mod_class_names.inl
        LzAsk(); // female_zombie.inl
        InstallMissingLetters(); // missing_letters.inl
        TrTick();                // translation.inl
        KtTick();                // music_kit.inl
        if (!displayDone && GetModuleHandleA("GameUI.dll"))
        {
            if (!uiSince)
                uiSince = GetTickCount();
            else if (GetTickCount() - uiSince > 15000)
            {
                ApplyDisplay();
                CfgRun("autoexec.cfg", true); // (ai_debug.inl: Bin\autoexec.cfg, the player's commands)
                displayDone = true;
            }
        }
        InstallStudioBaseMap(); // studio_base_map.inl
        InstallModelAliases(); // weapons this client has no model for
        MiHookMenu(); // mod_items.inl: the mods' knives and grenades in the buy menu and in the sets
        InstallUnionPanelReload(); // modes/zombie_union_texts.inl: the team panels loaded before botassist
        HMODULE client = GetModuleHandleA("client.dll");
        if (client && client != clientFixed)
        {
            clientFixed = client;
            FixScoreboard(client);
            InstallViewOptions(client); // view_options.inl: camera shake, own crosshair
            InstallRandomWeapons(client); // random_weapons.inl: the buy menu's "Random weapons"
            InstallServerPlaces();      // server_places.inl: a match's number of players after another one
            MiHookSets(client);         // mod_items.inl: the mods' knives and grenades in a set, from inside a match
            InstallModHands(client);    // mod_hands.inl
            InstallDriverQuestions();   // driver_questions.inl (after mod_hands.inl: hw.dll's place)
            InstallFirstSight();        // first_sight.inl (the same)
            InstallMapLoad();           // map_load.inl
            InstallModelBoxes(GetModuleHandleA("hw.dll")); // model_boxes.inl
            InstallModPortrait(client); // mod_portrait.inl
            InstallModModelNames();     // mod_model_names.inl
            InstallResourceList();      // resource_list.inl
            InstallConnectionLost(); // connection_lost.inl
            InstallSlowLinks(GetModuleHandleA("hw.dll")); // slow_links.inl
            InstallWideScreen(GetModuleHandleA("hw.dll")); // wide_screen.inl
            InstallGravity(GetModuleHandleA("hw.dll")); // jump_rules.inl
            InstallAccessoryPlaces(client); // accessory_places.inl
            InstallModClassNames(client); // mod_class_names.inl
            InstallModPictures(client); // mod_pictures.inl
            InstallUnscopedCrosshair(client); // unscoped_crosshair.inl (after it)
            InstallMissingModels(); // missing_models.inl
            InstallSpriteBlend();    // sprite_blend.inl
            InstallItemExtend();     // item_extend.inl
            InstallTextureMemory();  // texture_memory.inl (after mod_hands.inl, which checks the same function)
            InstallTextureNames();   // texture_names.inl
            InstallLobbyWindow();    // lobby_window.inl
            InstallRoomPassword();   // room_password.inl
            InstallMissingSprites(); // missing_sprites.inl
            GuardWeaponFiles();      // missing_records.inl
            InstallNewCharacterVoices(client); // new_characters.inl
            InstallModCharacters(client); // mod_characters.inl
            InstallFemaleZombieClient(client); // female_zombie.inl
            FixGrenadesClient(client);  // grenade_fixes.inl: a grenade without a type closed the game
            FixDrakarClientModels(client);
            FixWeaponNetClient(client);
            FixConquerorClientModels(client);
            FixFireFoxClientModels(client);
            FixWindWalkerClient(client);
            FixBrionacClient(client);
            GuardClientFlashes(client); // client_guards.inl
            FixViperClient(client); // viper_looks.inl
            FixPulseLooks(client);
            FixHellfireClient(client);
            FixArcanaClient(client);
            FixThunderFlashClient(client);
            FixStarForgeClient(client);
            FixAscalonClient(client);
            FixPrometheusClient(client);
            FixGenociderClient(client);
            FixLycaonClient(client);
            FixThunderfallClient(client);
            FixInkDragonClient(client);
            FixMurasameClient(client);
            FixGnoassClient(client);
            FixKrakenClient(client);
            FixElectronIIIClient(client);
            FixElectronVIIClient(client);
            FixPrismClient(client);
            FixCoinDartClient(client);
            FixM32Client(client);
            FixRecoilBlitzClient(client);
            FixGigaBreakClient(client);
            FixUnionScoreboard(client); // modes/zombie_union.inl
            FixUnionBuyWindow(client);
            FixUnionPanel(client);
            FixUnionClassIcons(client);
            FixMetalArenaBuyMenu(client); // modes/metal_arena.inl
        }
        if (cfg.enabled)
            DiskAheadHook(); // disk_ahead.inl
        HMODULE ui = GetModuleHandleA("GameUI.dll");
        if (ui && uiHooked == ui && cfg.enabled)
            HookShopPage(); // (its vtable may be set after GameUI loads: tried until it's hooked)
        if (ui && ui != uiHooked && cfg.enabled)
        {
            uiHooked = ui;
            HookAiSettingsButton(ui);
            HookWebDlgClose(); // web_window.inl: a Close button on the browser window (#226)
            HookExtraSettingsButton();
            HookViewBenefitsButton();
            HookMissionChainButton();
            HookFriendButtons();
            HookRecommendSet(); // random_weapons.inl
            HookRoomOwner();
            HookRoomNumbers();
            HookOtherRounds(); // other_rounds.inl
            HookOtherNames(); // other_names.inl
            HookRoomArms();
            HookPatreonBanner();
            HookMakePage();
            HookFarmTabs();
            GuardGameUiImages(ui);
            HookShopPoses(ui);
            GuardGameUiRandomMap(ui);
            GuardGameUiCards(ui);
            ShowGameUiCardParts(ui);
            FixGameUiFusion(ui);
            GuardGameUiTransfer(ui);
            FfaResultWindow(ui);
            GuardGameUiNoMaps(ui); // missing_records.inl
            HookTaskbarButton(GAMEUI_VIP_PAGE, GAMEUI_VIP_RETURN, (void*)VipStub, &g_vipReturn, "VIP");
            HookTaskbarButton(GAMEUI_QUEST_PAGE, GAMEUI_QUEST_RETURN, (void*)MissionsStub, &g_questReturn, "Missions");
            HookTaskbarButton(GAMEUI_STATISTIC_PAGE, GAMEUI_STATISTIC_RETURN, (void*)StatisticStub, &g_statisticReturn, "Info");
            modesHooked = false;
            InstallZsrMonsterRates();
            FixRiftTooltip(ui);
            BzMapColumn(ui); // modes/bazooka.inl: mode 21's map list
            FunModeMapColumns(ui); // fun_modes.inl: Hidden, Fight Yard, Sudden Death
        }
        if (ui && ui == uiHooked && !modesHooked)
        {
            modesHooked = HookModeDialog();
            OmHookWindow(); // other_modes.inl
        }
        HMODULE mp = GetModuleHandleA("mp.dll");
        // amxx.inl: Metamod is putting itself between the engine and the game. Hands off meanwhile, but what is hooked still is: taking
        // it for a new game DLL put every hook in twice, each calling itself through Metamod until the stack was full (loading it
        // between two matches, on a disk slow enough for this loop to see it)
        bool busy = g_amxBusy != 0;
        if (mp && mp != hooked && !busy)
        {
            g_edictToVars = -1;
            g_edictToPrivate = -1;
            for (auto& b : g_bots)
                b = BotState();
            g_nav.map.clear();
            if (Install(mp))
                hooked = mp;
            ApplyDisplay(); // a match's server: its configs may have set them back
        }
        else if (!mp)
            hooked = NULL;
        if (mp && mp == hooked && !busy)
        {
            // Bin\mapstart.cfg each time a map's navigation is loaded (ai_debug.inl), a few seconds in
            static int cfgLevel = -1;
            static DWORD cfgSince = 0;
            if (g_nav.level != cfgLevel && !g_nav.map.empty())
            {
                if (!cfgSince)
                    cfgSince = GetTickCount();
                else if (GetTickCount() - cfgSince > 3000)
                {
                    cfgLevel = g_nav.level;
                    cfgSince = 0;
                    CfgRun("mapstart.cfg", true);
                }
            }
            CheckClock();
            GuardMissingRecords(mp); // missing_records.inl
            IpHookMenu();       // item_prices.inl: and the ones of the mods' guns
            FixBuyMenuPrices(); // gun_fixes.inl: the buy menu shows the new prices
        }
        if (cfg.enabled)
            DecoderDiag();
        SgClientAmmoTick(); // studio_guns.inl: the Studio guns' rounds on this client's HUD
        if (cfg.enabled)
            ZombieWeaponsTick(); // zombie_weapons.inl: the zombie modes' melee and grenades in every mode
        // until the file system is hooked: every 10 ms, so the hook is in before the client's HUD loads its pictures
        // (Zombie Union's team panels are loaded once, at the start: a late hook left them in Korean)
        Sleep(g_fsOpen ? 500 : 10);
    }
}

BOOL APIENTRY DllMain(HMODULE self, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        // Miles may unload ASI files it doesn't recognise: keep this one loaded for the whole session
        HMODULE pinned;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&DllMain, &pinned);
        DisableThreadLibraryCalls(self);
        EnsureRngSeeded();
        InitializeCriticalSection(&g_logLock);
        InitializeCriticalSection(&g_matchLock);
        InitializeCriticalSection(&g_clockLock);
        GetModuleFileNameA(self, g_dir, sizeof(g_dir));
        char* slash = strrchr(g_dir, '\\');
        if (slash)
            slash[1] = 0;
        LoadSettings();
        char platform[160];
        PlatformText(platform, sizeof(platform)); // Windows, or Wine/Proton (Linux, Steam Deck): for problem reports
        Log("botassist loaded (%s), %s", cfg.enabled ? "enabled" : "disabled in botassist.ini", platform);
        SeveralGamesInit();
        AmxInit(); // amxx.inl
        OmStart(); // other_modes.inl
        CreateThread(NULL, 0, Watcher, NULL, 0, NULL);
        if (cfg.enabled)
        {
            CreateThread(NULL, 0, QuestTexts, NULL, 0, NULL);
            CreateThread(NULL, 0, ReportSteam, NULL, 0, NULL);
            CreateThread(NULL, 0, RoomModsWait, NULL, 0, NULL);
        }
    }
    return TRUE;
}
