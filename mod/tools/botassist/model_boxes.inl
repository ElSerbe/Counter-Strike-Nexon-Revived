// ---------------------------------------------------------------- objects with an invisible box around them (included by botassist.cpp)
// "Invisible block around C4 in Zombie Scenario" (#359, and #338): in Pursuit: Abandoned Hound nobody got within reach of the charge on the
// rocks, nor of the one on the fan in Dangerous Plan. An entity takes the size of its model when it gets one (the engine's SetModel, hw.dll
// 0x02441250), which for a model that isn't a brush is nothing: whoever wants a size sets it later. But the client writes the drawn size of
// the map's fixed decorations in the models' own records (CL_ParseStatic, 0x023c2d40), and here the server shares them: from the first round
// on (the round's start gives everything its model again), whatever has the same model as a decoration was a solid box as big as all of it.
// In Nexon's servers, another process, it never happened. So: no size, as there.
static const DWORD MB_SET_MODEL = 0x02441250, MB_SET_SIZE = 0x02442aa0, MB_MODELS = 0x04199430; // hw.dll's; the server's models
static const int MB_INDEX = 0x148, MB_TYPE = 0x88, MB_MINS = 0x98, MB_STUDIO = 3; // of an edict; of a model's record
typedef void(__cdecl* MbSetModelFn)(unsigned char* e, const char* model);
typedef void(__cdecl* MbSetSizeFn)(unsigned char* e, const float* mins, const float* maxs, int link);
static MbSetModelFn g_mbSetModel = nullptr;
static DWORD g_mbHw = 0;

static void __cdecl HookedMbSetModel(unsigned char* e, const char* model)
{
    g_mbSetModel(e, model);
    short index = *(short*)(e + MB_INDEX);
    unsigned char* m = index > 0 ? *(unsigned char**)(MB_MODELS + g_mbHw + index * 4) : nullptr;
    if (!m || *(int*)(m + MB_TYPE) != MB_STUDIO)
        return;
    static const float none[6] = {};
    if (memcmp(m + MB_MINS, none, sizeof(none)))
        ((MbSetSizeFn)(MB_SET_SIZE + g_mbHw))(e, none, none, 1);
}

static void InstallModelBoxes(HMODULE hw)
{
    static const unsigned char model[] = { 0x55, 0x8b, 0xec, 0x53, 0x56, 0x8b, 0x75, 0x0c }, size[] = { 0x55, 0x8b, 0xec, 0x51, 0x8b, 0x45, 0x08 };
    if (g_mbSetModel || !hw)
        return;
    g_mbHw = VcDelta(hw);
    if (!Readable((void*)(MB_SET_SIZE + g_mbHw), sizeof(size)) || memcmp((void*)(MB_SET_SIZE + g_mbHw), size, sizeof(size)) ||
        !VcHook(MB_SET_MODEL + g_mbHw, model, sizeof(model), 5, (void*)HookedMbSetModel, (void**)&g_mbSetModel))
        Log("objects' boxes: this isn't the hw.dll known, left as it is");
}
