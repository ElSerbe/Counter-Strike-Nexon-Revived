// ---------------------------------------------------------------- letters the game's fonts don't have
// The menus are written in Source Sans Pro and the matches in CalibriFZY4JW, files of the game's own. The first has no Korean,
// Chinese nor Japanese, the second no Korean (nor any other alphabet that isn't Latin, Greek or Cyrillic), so a mod's item with a
// name in Korean, a player's message or a translation was a row of empty boxes.
// The engine draws each letter once, with GDI, and keeps its picture: CWin32Font (hw.dll 0x027dfa20: created; 0x027e04e0: how wide
// a letter is; 0x027e0860: its picture), and vgui2.dll has the same code. Those three calls to GDI are ours here: when the font
// chosen doesn't have the letter, one of Windows' that does takes its place for that call, as tall and as thick.
static const struct { wchar_t from, to; const wchar_t* fonts[4]; } ML_FONTS[] = {
    { 0x1100, 0x11ff, { L"Malgun Gothic", L"Gulim" } }, // Korean
    { 0x3130, 0x318f, { L"Malgun Gothic", L"Gulim" } },
    { 0xac00, 0xd7af, { L"Malgun Gothic", L"Gulim" } },
    { 0x3040, 0x30ff, { L"Yu Gothic UI", L"Meiryo", L"MS Gothic" } }, // Japanese
    { 0xff61, 0xff9f, { L"Yu Gothic UI", L"Meiryo", L"MS Gothic" } },
    { 0x2e80, 0x9fff, { L"Microsoft YaHei", L"SimSun", L"Microsoft JhengHei", L"Yu Gothic UI" } }, // Chinese characters and their signs
    { 0xf900, 0xffff, { L"Microsoft YaHei", L"SimSun", L"Malgun Gothic", L"Yu Gothic UI" } },
    { 0x0e00, 0x0e7f, { L"Leelawadee UI", L"Tahoma" } }, // Thai
    { 0x0080, 0xffff, { L"Segoe UI", L"Tahoma", L"Segoe UI Symbol", L"Arial Unicode MS" } },
};
typedef DWORD(WINAPI* MlOutlineFn)(HDC, UINT, UINT, LPGLYPHMETRICS, DWORD, LPVOID, const MAT2*);
typedef BOOL(WINAPI* MlWidthsFn)(HDC, UINT, UINT, LPABC);
typedef BOOL(WINAPI* MlTextFn)(HDC, int, int, UINT, const RECT*, LPCWSTR, UINT, const INT*);
static MlOutlineFn g_mlOutline = nullptr;
static MlWidthsFn g_mlWidths = nullptr;
static MlTextFn g_mlText = nullptr;
static CRITICAL_SECTION g_mlLock;

static bool MlHas(HDC dc, wchar_t c)
{
    WORD glyph = 0xffff;
    return GetGlyphIndicesW(dc, &c, 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS) == 1 && glyph != 0xffff;
}

// the font that has the letter, as big as the one that doesn't; null: the one it has is right (or there's none better)
static HFONT MlFont(HDC dc, wchar_t c)
{
    if (c < 0x80 || (c >= 0xd800 && c < 0xf900) || MlHas(dc, c)) // (halves of a letter, and the icons a font has of its own)
        return nullptr;
    LOGFONTW now = {};
    if (!GetObjectW(GetCurrentObject(dc, OBJ_FONT), sizeof(now), &now))
        return nullptr;
    static std::map<std::wstring, HFONT> made; // kept: the engine asks once for each letter and size
    static HDC tries = CreateCompatibleDC(nullptr);
    EnterCriticalSection(&g_mlLock);
    HFONT found = nullptr;
    for (auto& range : ML_FONTS)
    {
        if (c < range.from || c > range.to || found)
            continue;
        for (const wchar_t* name : range.fonts)
        {
            if (!name)
                break;
            wchar_t key[96];
            swprintf_s(key, L"%s %ld %ld %d %d %d", name, now.lfHeight, now.lfWeight, now.lfItalic, now.lfUnderline, now.lfQuality);
            auto it = made.find(key);
            if (it == made.end())
            {
                LOGFONTW f = now;
                wcscpy_s(f.lfFaceName, name);
                f.lfCharSet = DEFAULT_CHARSET;
                HFONT font = CreateFontIndirectW(&f);
                wchar_t face[LF_FACESIZE] = {};
                if (font)
                {
                    HGDIOBJ was = SelectObject(tries, font);
                    GetTextFaceW(tries, LF_FACESIZE, face);
                    SelectObject(tries, was);
                    if (_wcsicmp(face, name)) // this Windows doesn't have it (a name in its own language is fine: it has the letters)
                    {
                        HGDIOBJ again = SelectObject(tries, font);
                        bool has = MlHas(tries, c);
                        SelectObject(tries, again);
                        if (!has)
                            DeleteObject(font), font = nullptr;
                    }
                }
                it = made.emplace(key, font).first;
            }
            if (!it->second)
                continue;
            HGDIOBJ was = SelectObject(tries, it->second);
            bool has = MlHas(tries, c);
            SelectObject(tries, was);
            if (has)
            {
                found = it->second;
                break;
            }
        }
    }
    LeaveCriticalSection(&g_mlLock);
    static int told = 0;
    if (told < 3)
    {
        told++;
        Log("letters: U+%04X isn't in %ls: %s", c, now.lfFaceName, found ? "from another font" : "none of Windows' has it");
    }
    return found;
}

static DWORD WINAPI HookedMlOutline(HDC dc, UINT c, UINT format, LPGLYPHMETRICS gm, DWORD size, LPVOID to, const MAT2* m)
{
    HFONT font = c <= 0xffff && !(format & GGO_GLYPH_INDEX) ? MlFont(dc, (wchar_t)c) : nullptr;
    if (!font)
        return g_mlOutline(dc, c, format, gm, size, to, m);
    TEXTMETRICW tm = {};
    GetTextMetricsW(dc, &tm);
    HGDIOBJ was = SelectObject(dc, font);
    DWORD r = g_mlOutline(dc, c, format, gm, size, to, m);
    SelectObject(dc, was);
    if (gm && r != GDI_ERROR && tm.tmAscent > 0) // not above the line's top: that's before the picture's memory
    {
        int low = (int)gm->gmBlackBoxY - tm.tmHeight; // (nor below its bottom, where it's cut)
        gm->gmptGlyphOrigin.y = (std::min)((LONG)tm.tmAscent, (std::max)((LONG)(low + tm.tmAscent), gm->gmptGlyphOrigin.y));
    }
    return r;
}

static BOOL WINAPI HookedMlWidths(HDC dc, UINT first, UINT last, LPABC abc)
{
    HFONT font = first == last && first <= 0xffff ? MlFont(dc, (wchar_t)first) : nullptr;
    HGDIOBJ was = font ? SelectObject(dc, font) : nullptr;
    BOOL r = g_mlWidths(dc, first, last, abc);
    if (font)
        SelectObject(dc, was);
    return r;
}

static BOOL WINAPI HookedMlText(HDC dc, int x, int y, UINT options, const RECT* rc, LPCWSTR text, UINT count, const INT* dx)
{
    HFONT font = count == 1 && text && !(options & ETO_GLYPH_INDEX) ? MlFont(dc, *text) : nullptr;
    HGDIOBJ was = font ? SelectObject(dc, font) : nullptr;
    BOOL r = g_mlText(dc, x, y, options, rc, text, count, dx);
    if (font)
        SelectObject(dc, was);
    return r;
}

// a function a module takes from GDI, by its name in the module's own list
static bool MlTake(HMODULE m, const char* name, void* ours, void** original)
{
    unsigned char* base = (unsigned char*)m;
    IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)m)->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return false;
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++)
    {
        if (_stricmp((const char*)(base + d->Name), "gdi32.dll") || !d->OriginalFirstThunk)
            continue;
        auto* names = (IMAGE_THUNK_DATA*)(base + d->OriginalFirstThunk);
        auto* at = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, at++)
        {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) || strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, name))
                continue;
            DWORD old;
            if ((void*)at->u1.Function == ours || !VirtualProtect(&at->u1.Function, 4, PAGE_READWRITE, &old))
                return (void*)at->u1.Function == ours;
            if (!*original)
                *original = (void*)at->u1.Function;
            at->u1.Function = (DWORD)ours;
            VirtualProtect(&at->u1.Function, 4, old, &old);
            return true;
        }
    }
    return false;
}

static bool MlHook(HMODULE m)
{
    __try
    {
        return MlTake(m, "GetGlyphOutlineW", (void*)HookedMlOutline, (void**)&g_mlOutline) & MlTake(m, "GetCharABCWidthsW", (void*)HookedMlWidths, (void**)&g_mlWidths) &
               MlTake(m, "ExtTextOutW", (void*)HookedMlText, (void**)&g_mlText);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

// from the watcher: as soon as they're there (the turn after, so that they're whole), and again if they're loaded again: the game
// lets go of vgui2.dll once as it starts
static void InstallMissingLetters()
{
    static bool ready = (InitializeCriticalSection(&g_mlLock), true);
    static HMODULE seen[2] = {};
    static int told[2] = { -1, -1 };
    static const char* const names[2] = { "hw.dll", "vgui2.dll" };
    for (int i = 0; ready && i < 2; i++)
    {
        HMODULE m = nullptr;
        if (!GetModuleHandleExA(0, names[i], &m) || !m)
        {
            seen[i] = nullptr;
            continue;
        }
        if (m == seen[i])
        {
            int ok = MlHook(m);
            if (ok != told[i])
                Log("letters: %s %s", names[i], ok ? "ok" : "NOT all hooked: letters its fonts don't have are boxes");
            told[i] = ok;
        }
        seen[i] = m;
        FreeLibrary(m);
    }
}
