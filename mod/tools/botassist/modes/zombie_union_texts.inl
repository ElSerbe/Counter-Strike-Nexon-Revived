// botassist: Zombie Union's pictures with Korean text, in English (test 2026-12-10: "the interface messages are in
// Korean"). Included by botassist.cpp after model_aliases.inl (its file Open hook asks UnionTextData first).
//
// Six pictures with text in them exist only in Korean (cstrike) and Turkish (cstrike_na_tr), no other language:
//   resource/zombi/ct_tdm, tr_tdm  - the panel on joining a team in Zombie Union (Team)
//   resource/zombi/ct_odm, tr_odm  - the same in Annihilation
//   resource/maploading/tip/tooltip_zombieunite     - the loading screen's item list (Team)
//   resource/maploading/tip/tooltip_zombieunite_dm  - the loading screen's note (Annihilation)
// No game file is shipped: the first time the game opens one of them, botassist reads the game's own picture, paints
// the Korean text out (each row of a box blended from the pixels just left and right of it, so the panel's gradient
// goes on; or a dark box where the text sits over artwork), writes the English with GDI and saves the result in
// botassist_tables\union_text\ (a copy to look at). The FS opens nothing loose, so the game is served it by the
// Read hook: the pack's own picture is opened and the made bytes (the same size, header and footer) replace the
// ones read (test 2026-12-11: a loose copy was made but the Korean one still shown). Only a file whose FNV-1a hash
// is the Korean original's is changed (the boxes below were measured on it); the Turkish ones, or anything else, are
// left as they are. The loading-screen wording is the original North American client's (as on the CSO wiki); this
// client has only the Korean and Turkish pictures.
#pragma comment(lib, "gdi32.lib")

struct UtSeg
{
    const char* text;
    COLORREF color;
};
struct UtText
{
    RECT box;           // where the text may go
    int maxPx, minPx;   // font height range, tried from the largest down
    bool center, bold;
    UtSeg line[3][3];   // up to three lines of up to three coloured parts; a single part may be split in two
};
struct UtErase
{
    RECT r;
    int dark; // 0: rows blended from both sides; -1: columns blended from above and below; >0: a dark box of that
              // opacity (0-255)
};
struct UtPicture
{
    const char* name; // lower case, forward slashes
    unsigned hash;    // FNV-1a of the Korean file
    UtErase erase[24];
    UtText text[24];
};

static const COLORREF UT_WHITE = RGB(240, 240, 240), UT_LABEL = RGB(225, 225, 225), UT_RED = RGB(255, 96, 96),
                      UT_BLUE = RGB(110, 185, 255), UT_CT_TITLE = RGB(200, 230, 255), UT_TR_TITLE = RGB(255, 125, 135),
                      UT_HEADER = RGB(232, 150, 150);

#define UT_PANEL_ERASE { { { 98, 26, 427, 51 }, 0 }, { { 118, 59, 425, 100 }, 0 } }
// the Terrorists' panel has streaks behind its title: blended from above and below instead
#define UT_PANEL_ERASE_TR { { { 98, 27, 427, 50 }, -1 }, { { 118, 59, 425, 100 }, 0 } }
static const UtPicture g_utPictures[] = {
    { "resource/zombi/ct_tdm.tga", 0xa5f97565u, UT_PANEL_ERASE,
      { { { 102, 26, 432, 51 }, 19, 13, true, true, { { { "Joined the Counter-Terrorists (Blue)!", UT_CT_TITLE } } } },
        { { 118, 60, 430, 100 }, 14, 11, true, true,
          { { { "Collect items or kill the ", UT_WHITE }, { "Terrorists (Red)", UT_RED } },
            { { "to reach the victory condition first.", UT_WHITE } } } } } },
    { "resource/zombi/tr_tdm.tga", 0xaf271962u, UT_PANEL_ERASE_TR,
      { { { 102, 26, 432, 51 }, 19, 13, true, true, { { { "Joined the Terrorists (Red)!", UT_TR_TITLE } } } },
        { { 118, 60, 430, 100 }, 14, 11, true, true,
          { { { "Collect items or kill the ", UT_WHITE }, { "Counter-Terrorists (Blue)", UT_BLUE } },
            { { "to reach the victory condition first.", UT_WHITE } } } } } },
    { "resource/zombi/ct_odm.tga", 0x05813960u, UT_PANEL_ERASE,
      { { { 102, 26, 432, 51 }, 19, 13, true, true, { { { "Joined the Counter-Terrorists (Blue)!", UT_CT_TITLE } } } },
        { { 118, 60, 430, 100 }, 14, 11, true, true,
          { { { "Kill all the ", UT_WHITE }, { "Terrorists (Red)", UT_RED } }, { { "to win.", UT_WHITE } } } } } },
    { "resource/zombi/tr_odm.tga", 0x9f72d205u, UT_PANEL_ERASE_TR,
      { { { 102, 26, 432, 51 }, 19, 13, true, true, { { { "Joined the Terrorists (Red)!", UT_TR_TITLE } } } },
        { { 118, 60, 430, 100 }, 14, 11, true, true,
          { { { "Kill all the ", UT_WHITE }, { "Counter-Terrorists (Blue)", UT_BLUE } }, { { "to win.", UT_WHITE } } } } } },
    { "resource/maploading/tip/tooltip_zombieunite_dm.tga", 0x1360e9eeu,
      { { { 26, 7, 172, 31 }, 0 }, { { 72, 38, 190, 84 }, 250 } },
      { { { 28, 7, 250, 31 }, 14, 9, false, true, { { { "Zombie: The Union (Annihilation)", UT_HEADER } } } },
        { { 82, 44, 176, 78 }, 12, 9, true, true, { { { "Will not be", UT_WHITE } }, { { "respawned", UT_WHITE } }, { { "after death", UT_WHITE } } } } } },
    { "resource/maploading/tip/tooltip_zombieunite.tga", 0x4e4be54fu,
      { { { 13, 7, 116, 31 }, 0 },
        { { 194, 45, 268, 69 }, 0 },
        { { 60, 98, 154, 118 }, -1 }, { { 60, 142, 154, 162 }, -1 }, { { 60, 188, 154, 208 }, -1 },
        { { 60, 234, 154, 254 }, -1 }, { { 60, 280, 154, 300 }, -1 },
        { { 196, 98, 304, 118 }, -1 }, { { 196, 142, 304, 162 }, -1 }, { { 196, 188, 304, 208 }, -1 },
        { { 196, 234, 304, 254 }, -1 }, { { 196, 280, 304, 300 }, -1 },
        { { 348, 98, 432, 118 }, -1 }, { { 348, 142, 432, 162 }, -1 }, { { 348, 188, 432, 208 }, -1 },
        { { 354, 238, 420, 298 }, 0 },
        { { 84, 322, 398, 345 }, 0 } },
      { { { 15, 7, 132, 31 }, 17, 12, false, true, { { { "Zombie: The Union", UT_HEADER } } } },
        { { 196, 45, 300, 69 }, 13, 10, false, true, { { { "Use Item", UT_LABEL } } } },
        { { 61, 96, 156, 120 }, 12, 9, false, true, { { { "Invincibility", UT_LABEL } } } },
        { { 61, 140, 156, 164 }, 12, 9, false, true, { { { "Speed Up", UT_LABEL } } } },
        { { 61, 186, 156, 210 }, 12, 9, false, true, { { { "Jump Up", UT_LABEL } } } },
        { { 61, 232, 156, 256 }, 12, 9, false, true, { { { "Recover Team Health", UT_LABEL } } } },
        { { 61, 278, 156, 302 }, 12, 9, false, true, { { { "Unlimited Hand Grenades", UT_LABEL } } } },
        { { 197, 96, 306, 120 }, 12, 9, false, true, { { { "Attack Damage 3x", UT_LABEL } } } },
        { { 197, 140, 306, 164 }, 12, 9, false, true, { { { "Lower the health of whole enemy forces", UT_LABEL } } } },
        { { 197, 186, 306, 210 }, 12, 9, false, true, { { { "Makes the enemy blind", UT_LABEL } } } },
        { { 197, 232, 306, 256 }, 12, 9, false, true, { { { "Lower the enemy's hit accuracy", UT_LABEL } } } },
        { { 197, 278, 306, 302 }, 12, 9, false, true, { { { "Invert mouse direction", UT_LABEL } } } },
        { { 349, 96, 436, 120 }, 12, 9, false, true, { { { "Landmine", UT_LABEL } } } },
        { { 349, 140, 436, 164 }, 12, 9, false, true, { { { "Stun Self-destruct", UT_LABEL } } } },
        { { 349, 186, 436, 210 }, 12, 9, false, true, { { { "Nuclear Bomb", UT_LABEL } } } },
        { { 352, 236, 422, 300 }, 14, 10, true, true,
          { { { "Gain 1 point", UT_WHITE } }, { { "when the item", UT_WHITE } }, { { "is acquired", UT_WHITE } } } },
        { { 84, 322, 410, 345 }, 13, 9, false, true,
          { { { "Items cannot be used when a Voodoo zombie attacks", UT_LABEL } } } } } },
};

// ---- the picture: 32-bit pixels, top row first, BGRA
struct UtImage
{
    int w = 0, h = 0;
    std::vector<unsigned char> px;
    unsigned char* at(int x, int y) { return &px[((size_t)y * w + x) * 4]; }
};

static bool UtDecode(const std::vector<unsigned char>& f, UtImage& img, unsigned char& desc)
{
    if (f.size() < 18 || f[1] != 0 || f[2] != 2 || f[16] != 32)
        return false;
    int idLen = f[0], w = f[12] | f[13] << 8, h = f[14] | f[15] << 8;
    desc = f[17];
    size_t need = 18 + idLen + (size_t)w * h * 4;
    if (w <= 0 || h <= 0 || f.size() < need)
        return false;
    img.w = w, img.h = h;
    img.px.resize((size_t)w * h * 4);
    bool topFirst = (desc & 0x20) != 0;
    for (int y = 0; y < h; y++)
    {
        int src = topFirst ? y : h - 1 - y;
        memcpy(img.at(0, y), &f[18 + idLen + (size_t)src * w * 4], (size_t)w * 4);
    }
    return true;
}

static std::vector<unsigned char> UtEncode(UtImage& img, unsigned char desc)
{
    std::vector<unsigned char> f(18 + img.px.size());
    f[2] = 2, f[12] = (unsigned char)img.w, f[13] = (unsigned char)(img.w >> 8), f[14] = (unsigned char)img.h,
    f[15] = (unsigned char)(img.h >> 8), f[16] = 32, f[17] = desc;
    bool topFirst = (desc & 0x20) != 0;
    for (int y = 0; y < img.h; y++)
    {
        int dst = topFirst ? y : img.h - 1 - y;
        memcpy(&f[18 + (size_t)dst * img.w * 4], img.at(0, y), (size_t)img.w * 4);
    }
    return f;
}

static void UtErasePart(UtImage& img, const UtErase& e)
{
    RECT r = e.r;
    r.left = max(r.left, 1L), r.top = max(r.top, 0L), r.right = min(r.right, (LONG)img.w - 2),
    r.bottom = min(r.bottom, (LONG)img.h - 1);
    for (int y = r.top; y <= r.bottom; y++)
    {
        unsigned char L[4], R[4];
        memcpy(L, img.at(r.left - 1, y), 4);
        memcpy(R, img.at(r.right + 1, y), 4);
        for (int x = r.left; x <= r.right; x++)
        {
            unsigned char* p = img.at(x, y);
            if (e.dark < 0)
            {
                // between two clean rows (the item labels sit next to glowing icons: their sides aren't clean)
                const unsigned char* T = img.at(x, max((int)r.top - 1, 0));
                const unsigned char* B = img.at(x, min((int)r.bottom + 1, img.h - 1));
                float t = (float)(y - r.top + 1) / (float)(r.bottom - r.top + 2);
                for (int c = 0; c < 4; c++)
                    p[c] = (unsigned char)(T[c] + (B[c] - T[c]) * t + 0.5f);
                continue;
            }
            if (e.dark)
            {
                // a dark box with soft edges over artwork
                int ex = min(x - r.left, r.right - x), ey = min(y - r.top, r.bottom - y);
                int a = e.dark * min(min(ex, ey), 4) / 4;
                for (int c = 0; c < 3; c++)
                    p[c] = (unsigned char)(p[c] * (255 - a) / 255);
                p[3] = (unsigned char)max((int)p[3], a);
                continue;
            }
            float t = (float)(x - r.left + 1) / (float)(r.right - r.left + 2);
            for (int c = 0; c < 4; c++)
                p[c] = (unsigned char)(L[c] + (R[c] - L[c]) * t + 0.5f);
        }
    }
}

// GDI draws white on black in a DIB of the picture's size; its brightness is the text's coverage
struct UtCanvas
{
    HDC dc = nullptr;
    HBITMAP bmp = nullptr, old = nullptr;
    unsigned char* bits = nullptr;
    int w = 0, h = 0;
    bool Make(int cw, int ch)
    {
        w = cw, h = ch;
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w, bi.bmiHeader.biHeight = -h, bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 32;
        dc = CreateCompatibleDC(nullptr);
        bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&bits, nullptr, 0);
        if (!dc || !bmp)
            return false;
        old = (HBITMAP)SelectObject(dc, bmp);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        return true;
    }
    ~UtCanvas()
    {
        if (old)
            SelectObject(dc, old);
        if (bmp)
            DeleteObject(bmp);
        if (dc)
            DeleteDC(dc);
    }
    void Clear() { memset(bits, 0, (size_t)w * h * 4); }
};

static HFONT UtFont(int px, bool bold)
{
    return CreateFontA(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH, "Tahoma");
}

static int UtWidth(HDC dc, const std::vector<UtSeg>& line)
{
    int w = 0;
    for (auto& s : line)
    {
        SIZE sz;
        GetTextExtentPoint32A(dc, s.text, (int)strlen(s.text), &sz);
        w += sz.cx;
    }
    return w;
}

static void UtBlend(UtImage& img, UtCanvas& cv, COLORREF color, int dx, int dy, int strength)
{
    unsigned char cb = GetBValue(color), cg = GetGValue(color), cr = GetRValue(color);
    for (int y = 0; y < img.h; y++)
        for (int x = 0; x < img.w; x++)
        {
            int sx = x - dx, sy = y - dy;
            if (sx < 0 || sy < 0 || sx >= cv.w || sy >= cv.h)
                continue;
            int a = cv.bits[((size_t)sy * cv.w + sx) * 4 + 1] * strength / 255;
            if (!a)
                continue;
            unsigned char* p = img.at(x, y);
            p[0] = (unsigned char)((p[0] * (255 - a) + cb * a) / 255);
            p[1] = (unsigned char)((p[1] * (255 - a) + cg * a) / 255);
            p[2] = (unsigned char)((p[2] * (255 - a) + cr * a) / 255);
            p[3] = (unsigned char)max((int)p[3], a);
        }
}

static void UtDrawText(UtImage& img, UtCanvas& cv, const UtText& t)
{
    std::vector<std::vector<UtSeg>> lines;
    for (int l = 0; l < 3; l++)
    {
        std::vector<UtSeg> line;
        for (int s = 0; s < 3; s++)
            if (t.line[l][s].text)
                line.push_back(t.line[l][s]);
        if (!line.empty())
            lines.push_back(line);
    }
    if (lines.empty())
        return;
    int boxW = t.box.right - t.box.left, boxH = t.box.bottom - t.box.top;
    // the largest font the lines fit at; a single one-part line that doesn't fit is split at its middle space
    HFONT font = nullptr;
    int px = t.maxPx;
    for (int pass = 0; pass < 2 && !font; pass++)
    {
        for (px = t.maxPx; px >= t.minPx; px--)
        {
            HFONT f = UtFont(px, t.bold);
            HFONT prev = (HFONT)SelectObject(cv.dc, f);
            bool fits = (int)lines.size() * (px + 2) <= boxH + 2;
            for (auto& l : lines)
                fits = fits && UtWidth(cv.dc, l) <= boxW;
            SelectObject(cv.dc, prev);
            if (fits)
            {
                font = f;
                break;
            }
            DeleteObject(f);
        }
        if (!font && pass == 0 && lines.size() == 1 && lines[0].size() == 1)
        {
            static std::string halves[2]; // static: the parts point into them
            std::string s = lines[0][0].text;
            size_t best = std::string::npos;
            for (size_t i = s.find(' '); i != std::string::npos; i = s.find(' ', i + 1))
                if (best == std::string::npos || abs((int)i - (int)s.size() / 2) < abs((int)best - (int)s.size() / 2))
                    best = i;
            if (best == std::string::npos)
                break;
            halves[0] = s.substr(0, best), halves[1] = s.substr(best + 1);
            COLORREF c = lines[0][0].color;
            lines = { { { halves[0].c_str(), c } }, { { halves[1].c_str(), c } } };
        }
    }
    if (!font)
        font = UtFont(px = t.minPx, t.bold);
    HFONT prev = (HFONT)SelectObject(cv.dc, font);
    int lineH = px + 2, top = t.box.top + (boxH - (int)lines.size() * lineH) / 2;
    // per colour: the shadow first, then the text
    for (int shadow = 1; shadow >= 0; shadow--)
        for (size_t l = 0; l < lines.size(); l++)
        {
            int x = t.center ? t.box.left + (boxW - UtWidth(cv.dc, lines[l])) / 2 : t.box.left;
            for (auto& s : lines[l])
            {
                cv.Clear();
                TextOutA(cv.dc, x, top + (int)l * lineH, s.text, (int)strlen(s.text));
                GdiFlush();
                if (shadow)
                    UtBlend(img, cv, RGB(0, 0, 0), 1, 1, 200);
                else
                    UtBlend(img, cv, s.color, 0, 0, 255);
                SIZE sz;
                GetTextExtentPoint32A(cv.dc, s.text, (int)strlen(s.text), &sz);
                x += sz.cx;
            }
        }
    SelectObject(cv.dc, prev);
    DeleteObject(font);
}

static unsigned UtHash(const std::vector<unsigned char>& f)
{
    unsigned h = 0x811c9dc5u;
    for (unsigned char b : f)
        h = (h ^ b) * 0x01000193u;
    return h;
}

// the English picture for the Korean file's bytes, or empty if the bytes aren't the expected file
static std::vector<unsigned char> UtTranslate(const UtPicture& p, const std::vector<unsigned char>& file)
{
    UtImage img;
    unsigned char desc = 0;
    if (UtHash(file) != p.hash || !UtDecode(file, img, desc))
        return {};
    for (auto& e : p.erase)
        if (e.r.right > e.r.left)
            UtErasePart(img, e);
    UtCanvas cv;
    if (!cv.Make(img.w, img.h))
        return {};
    for (auto& t : p.text)
        if (t.line[0][0].text)
            UtDrawText(img, cv, t);
    return UtEncode(img, desc);
}

static void UtTranslateInto(const UtPicture* p, const std::vector<unsigned char>* in, std::vector<unsigned char>* out)
{
    *out = UtTranslate(*p, *in);
}

static bool UtTranslateSafe(const UtPicture* p, const std::vector<unsigned char>* in, std::vector<unsigned char>* out)
{
    __try
    {
        UtTranslateInto(p, in, out);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

#ifndef UT_TEST
// HookedFsOpen (model_aliases.inl) asks this for every read-open with "zombi" in the name: the English picture's
// bytes to serve instead of the pack file's (exactly its size: the TGA footer the original carries is kept), or null.
// Made once per picture; a picture that isn't the expected Korean one (another language's) is left as it is.
static const std::vector<unsigned char>* UnionTextData(void* self, const char* name, const char* pathID)
{
    std::string n = name;
    for (auto& ch : n)
        ch = ch == '\\' ? '/' : (char)tolower((unsigned char)ch);
    const UtPicture* pic = nullptr;
    for (auto& p : g_utPictures)
        if (n == p.name || (n.size() > strlen(p.name) && n.compare(n.size() - strlen(p.name), std::string::npos, p.name) == 0 &&
                            n[n.size() - strlen(p.name) - 1] == '/'))
            pic = &p;
    if (!pic || !g_fsOpen)
        return nullptr;
    static std::map<std::string, std::vector<unsigned char>> done; // picture -> bytes (empty = left as it is)
    auto it = done.find(pic->name);
    if (it != done.end())
        return it->second.empty() ? nullptr : &it->second;
    std::vector<unsigned char>& result = done[pic->name];
    void* h = g_fsOpen(self, nullptr, name, "rb", pathID);
    if (!h)
    {
        done.erase(pic->name); // not there yet (asked before the packs were mounted?): try again next time
        return nullptr;
    }
    void** vt = *(void***)self;
    unsigned int size = ((FsSizeFn)vt[0x44 / 4])(self, nullptr, h);
    std::vector<unsigned char> file(size);
    int got = size && size < 8u << 20 ? g_fsRead(self, nullptr, file.data(), (int)size, h) : 0;
    g_fsClose(self, nullptr, h);
    std::vector<unsigned char> out;
    if (got == (int)size && !UtTranslateSafe(pic, &file, &out))
        out.clear();
    if (out.size() > file.size() || (out.size() >= 18 && memcmp(out.data(), file.data(), 18) != 0))
        out.clear(); // not a same-layout copy: it can't stand in for the pack file's bytes
    if (out.empty())
    {
        Log("Zombie Union: %s isn't the Korean picture expected (another language's?): left as it is", pic->name);
        return nullptr;
    }
    out.insert(out.end(), file.begin() + out.size(), file.end()); // the original's TGA footer
    std::string dir = std::string(g_dir) + "botassist_tables\\union_text\\";
    CreateDirectoryA((std::string(g_dir) + "botassist_tables").c_str(), nullptr);
    CreateDirectoryA(dir.c_str(), nullptr);
    if (FILE* f = fopen((dir + (strrchr(pic->name, '/') + 1)).c_str(), "wb")) // a copy to look at
    {
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
    }
    Log("Zombie Union: %s shown in English (made from the game's Korean one, served as it is read)", pic->name);
    result.swap(out);
    return &result;
}
// The team panels already loaded (test 5, 2026-12-11: the loading tip came out in English, the team panel still Korean):
// botassist is loaded with the sound system, after client.dll, whose HUD makes the panels' pictures at its start
// (vgui's Bitmap uploads in GetSize), so they were read before the file hook was in. hw.dll's EngineSurface reads a
// picture file with its vtable slot 0x8c (0x024ae280: id, name, size, filter, force reload, ?; ret 0x18), skipped when
// the id is loaded unless forced. It is hooked: on its first call after botassist is in (on the game's thread, with
// the GL context: a picture first drawn in the menus), the four panels' textures are found and read again, forced,
// so the file hook serves them in English. A panel's texture id is found in its Bitmap (client.dll's scheme manager,
// DAT_03e3b380, GetImage at +0x14 returns the cached one) as the first field that is a loaded texture
// (0x024aac70 by id: [id, width, height]) of the picture's size. The call's size/filter arguments are this call's.
static const DWORD HW_ES_VTABLE = 0xeebef4, HW_ES_SET_TEXTURE_FILE = 0x7ae280, HW_ES_TEXTURE_OF = 0x7aac70,
                   CL_SCHEME_MANAGER = 0x253b380;
typedef void(__fastcall* EsSetTextureFileFn)(void* self, void* edx, int id, const char* name, int size, int filter,
                                              int force, int p7);
typedef int*(__fastcall* EsTextureOfFn)(void* self, void* edx, int id);
static EsSetTextureFileFn g_esSetTextureFile = nullptr;
static EsTextureOfFn g_esTextureOf = nullptr;
static int g_utReloadTries = 0;
static bool g_utReloadDone = false;

// a thiscall through a vtable whose argument count isn't certain: esp is put back after it
static void* UtCallKeepEsp(void* fn, void* self, const char* name)
{
    void* r = nullptr;
    __asm {
        push esi
        mov esi, esp
        push 0
        push 0
        push name
        mov ecx, self
        call fn
        mov esp, esi
        pop esi
        mov r, eax
    }
    return r;
}

static void UtReloadPanels(void* es, int size, int filter, int p7)
{
    HMODULE client = GetModuleHandleA("client.dll");
    void* sm = client ? *(void**)((unsigned char*)client + CL_SCHEME_MANAGER) : nullptr;
    if (!sm || !Readable(sm, 4) || !Readable(*(void***)sm + 5, 4))
    {
        if (++g_utReloadTries < 200)
            return; // the client not up yet: next call
        g_utReloadDone = true;
        Log("Zombie Union: client.dll's scheme manager not found: the team panels stay as loaded");
        return;
    }
    g_utReloadDone = true;
    void* getImage = (*(void***)sm)[0x14 / 4];
    static const char* panels[] = { "resource/zombi/ct_tdm", "resource/zombi/tr_tdm", "resource/zombi/ct_odm",
                                    "resource/zombi/tr_odm" };
    int done = 0;
    for (const char* name : panels)
    {
        std::string file = std::string(name) + ".tga";
        const std::vector<unsigned char>* data = UnionTextData(g_fsSelf, file.c_str(), nullptr);
        if (!data || data->size() < 18)
            continue; // not the Korean picture (or no file system): left as it is
        int w = (*data)[12] | (*data)[13] << 8, h = (*data)[14] | (*data)[15] << 8;
        unsigned char* img = (unsigned char*)UtCallKeepEsp(getImage, sm, name);
        int id = 0;
        for (int off = 4; img && Readable(img, 0x40) && off < 0x40 && !id; off += 4)
        {
            int c = *(int*)(img + off);
            if (c <= 0 || c > 0x100000)
                continue;
            int* t = g_esTextureOf(es, nullptr, c);
            if (t && Readable(t, 12) && t[0] == c && t[1] == w && t[2] == h)
                id = c;
        }
        if (!id)
        {
            Log("Zombie Union: %s isn't loaded yet (it will be read in English when it is)", name);
            continue;
        }
        g_esSetTextureFile(es, nullptr, id, name, size, filter, 1, p7);
        done++;
        Log("Zombie Union: %s (texture %d, %dx%d) read again, in English", name, id, w, h);
    }
    Log("Zombie Union: %d of 4 team panels loaded before botassist read again", done);
}

static void __fastcall HookedEsSetTextureFile(void* self, void* edx, int id, const char* name, int size, int filter,
                                              int force, int p7)
{
    g_esSetTextureFile(self, edx, id, name, size, filter, force, p7);
    if (g_utReloadDone || !g_fsOpen || !g_fsSelf)
        return;
    __try
    {
        UtReloadPanels(self, size, filter, p7);
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        g_utReloadDone = true;
        Log("Zombie Union: reading the team panels again failed (exception): they stay as loaded");
    }
}

// botassist.cpp's watcher loop, after the file hook
static void InstallUnionPanelReload()
{
    static bool done = false;
    HMODULE hw = done ? NULL : GetModuleHandleA("hw.dll");
    if (!hw)
        return;
    done = true;
    unsigned char* base = (unsigned char*)hw;
    void** slot = (void**)(base + HW_ES_VTABLE + 0x8c);
    if (!Readable(slot, 4) || *slot != base + HW_ES_SET_TEXTURE_FILE)
    {
        Log("Zombie Union: hw.dll's picture loading isn't the expected one: the team panels can't be read again");
        return;
    }
    g_esSetTextureFile = (EsSetTextureFileFn)*slot;
    g_esTextureOf = (EsTextureOfFn)(base + HW_ES_TEXTURE_OF);
    DWORD old;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    *slot = (void*)HookedEsSetTextureFile;
    VirtualProtect(slot, 4, old, &old);
    Log("Zombie Union: the team panels loaded before botassist are read again in English at the next picture loaded");
}

#endif
