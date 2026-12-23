// How much memory the game has on the graphics card, and how much Windows lets it have. Intel's driver closes the game after
// 5 to 15 s frozen (#297, #301, #302, #304, #305), writing in a buffer it hadn't got; in #304 it said GL_OUT_OF_MEMORY one
// second before, with 1.9 GB of the game's own memory free: what ran out is the card's, or the PC's that such a card uses.
// Windows counts it per program, OpenGL's too (DXGI). Asked every 2 s in a thread of its own: in a crash there's no asking
// (it can be the driver that crashed), so the report has the last numbers and the highest ones.
#include <dxgi1_4.h>

struct GpuMemory
{
    char name[64];
    DWORD own, ownMax, shared, sharedMax; // MB in use and allowed: the card's own (or, without its own, what it takes of the PC's), and the PC's
    DWORD peak, peakMax;                  // the highest of `own`, and what was allowed then
    DWORD at;                             // GetTickCount of the last sample; 0: none
};
static GpuMemory g_gpuMemory = {};

static DWORD WINAPI GpuMemoryThread(LPVOID)
{
    Sleep(8000); // the game's start first
    HMODULE lib = LoadLibraryExA("dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto create = lib ? (HRESULT(WINAPI*)(REFIID, void**))GetProcAddress(lib, "CreateDXGIFactory1") : nullptr;
    IDXGIFactory1* factory = nullptr;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), (void**)&factory)) || !factory)
        return 0;
    IDXGIAdapter3* cards[4] = {};
    char names[4][64] = {};
    int n = 0;
    IDXGIAdapter1* a = nullptr;
    for (UINT i = 0; n < 4 && factory->EnumAdapters1(i, &a) == S_OK; i++)
    {
        DXGI_ADAPTER_DESC1 d = {};
        if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && SUCCEEDED(a->QueryInterface(__uuidof(IDXGIAdapter3), (void**)&cards[n])))
        {
            WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, names[n], sizeof(names[n]) - 1, nullptr, nullptr);
            n++;
        }
        a->Release();
    }
    if (!n)
        return 0;
    bool told = false, near90 = false;
    for (;; Sleep(2000))
    {
        GpuMemory best = {};
        for (int i = 0; i < n; i++)
        {
            DXGI_QUERY_VIDEO_MEMORY_INFO own = {}, shared = {};
            if (FAILED(cards[i]->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &own)))
                continue;
            cards[i]->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared);
            if (best.at && (own.CurrentUsage + shared.CurrentUsage) >> 20 <= best.own + best.shared)
                continue; // the card the game draws with: the one it uses the most
            lstrcpynA(best.name, names[i], sizeof(best.name));
            best.own = (DWORD)(own.CurrentUsage >> 20), best.ownMax = (DWORD)(own.Budget >> 20);
            best.shared = (DWORD)(shared.CurrentUsage >> 20), best.sharedMax = (DWORD)(shared.Budget >> 20);
            best.at = GetTickCount() | 1;
        }
        if (!best.at)
            continue;
        best.peak = g_gpuMemory.peak, best.peakMax = g_gpuMemory.peakMax;
        if (best.own > best.peak)
            best.peak = best.own, best.peakMax = best.ownMax;
        g_gpuMemory = best;
        bool now90 = best.ownMax && best.own > best.ownMax / 10 * 9;
        if (!told || now90 != near90)
        {
            Log("graphics card %s: %u of %u MB allowed in use, and %u of %u MB of the PC's%s", best.name, best.own, best.ownMax, best.shared, best.sharedMax,
                now90 ? ": NEARLY FULL" : "");
            told = true, near90 = now90;
        }
    }
}

// for the log's lines every 30 s: "; the graphics card's: ..."
static std::string GpuMemoryText()
{
    GpuMemory m = g_gpuMemory;
    if (!m.at)
        return "";
    char b[160];
    snprintf(b, sizeof(b), "; the graphics card's: %u of %u MB allowed, and %u of %u MB of the PC's", m.own, m.ownMax, m.shared, m.sharedMax);
    return b;
}
