#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <initializer_list>
#pragma comment(lib, "comctl32.lib")
#include <objidl.h>
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <cwctype>
#include <string>
#include <vector>

#include "bridge.h"
#include "theme.inl"

namespace
{
constexpr wchar_t menuClassName[] = L"CSNZRevivedDebug";
constexpr wchar_t overlayClassName[] = L"CSNZRevivedSoloOverlay";
constexpr int searchId = 101, listId = 102, godId = 103, noclipId = 104, giveId = 105, shelterId = 106, mutationId = 107, levelId = 108, aimFirst = 201;
constexpr int botId = 111, hurtId = 112, killId = 113, killAllId = 114, unloadId = 115;
constexpr int fovId = 231, smoothId = 232, priorityId = 233, rangeId = 234, colorId = 235, glowId = 236;

struct Weapon
{
    int id;
    std::wstring label;
    std::wstring search;
};

struct OverlayState
{
    HWND window{};
    int width = 1, height = 1, count = 0;
    std::unique_ptr<Debug::OverlayMark[]> marks;
};

constexpr int firstTabId = 241, closeId = 117;

struct Menu
{
    HWND tabs[5]{}, hovered{};
    int activePage = 0;
    std::vector<HWND> pages[5];
    OverlayState overlay;
    DebugTheme theme;
    std::wstring themePath;
    FILETIME themeStamp{};
    ULONG_PTR gdiToken{};
    HINSTANCE instance{};
    HWND window{}, search{}, list{}, god{}, noclip{}, give{}, shelter{}, mutation{}, level{}, fov{}, smooth{}, priority{}, range{}, color{}, glow{}, toggles[22]{}, bots{}, hurt{}, kill{}, killAll{};
    std::vector<std::wstring> botLabels;
    std::vector<int> rosterSelections;
    static constexpr unsigned defaultOptions = Debug::OnFire | Debug::Names | Debug::Box | Debug::Health;
    static_assert(!(defaultOptions & (Debug::RecoilOverride | Debug::SpreadOverride)), "Ballistic options must be opt-in");
    unsigned options = defaultOptions;
    HBRUSH panelBrush{};
    HFONT heading{}, font{};
    std::vector<Weapon> weapons;
    long state{-1};
    bool connected{}, insertHeld{}, f7Held{}, unloadRequested{};
    HWND gameWindow{};
};

std::wstring Lower(std::wstring str)
{
    for (wchar_t& letter : str)
        letter = static_cast<wchar_t>(towlower(letter));
    return str;
}

std::vector<Weapon> ReadWeapons()
{
    wchar_t path[MAX_PATH]{};
    DWORD size = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!size || size >= MAX_PATH)
        return {};
    std::wstring index(path, size);
    index.resize(index.find_last_of(L"\\/") + 1);
    index += L"botassist_weapons.txt";
    FILE* file = nullptr;
    if (_wfopen_s(&file, index.c_str(), L"rt") != 0)
        return {};

    std::vector<Weapon> weapons;
    char line[256];
    while (fgets(line, sizeof(line), file))
    {
        int id;
        char name[128];
        const char* comment = strchr(line, ';');
        if (!comment || sscanf_s(line, "%d", &id) != 1 || id <= 0 ||
            sscanf_s(comment + 1, " %127[a-zA-Z0-9_]", name, static_cast<unsigned>(sizeof(name))) != 1)
            continue;
        std::wstring label(name, name + strlen(name));
        label += L"   #" + std::to_wstring(id);
        weapons.push_back({id, label, Lower(label)});
    }
    fclose(file);
    std::sort(weapons.begin(), weapons.end(), [](const Weapon& a, const Weapon& b) { return a.search < b.search; });
    return weapons;
}

void Filter(Menu& menu)
{
    wchar_t query[128]{};
    GetWindowTextW(menu.search, query, 128);
    const std::wstring needle = Lower(query);
    SendMessageW(menu.list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(menu.list, LB_RESETCONTENT, 0, 0);
    for (const auto& weapon : menu.weapons)
    {
        if (weapon.search.find(needle) == std::wstring::npos)
            continue;
        LRESULT row = SendMessageW(menu.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(weapon.label.c_str()));
        if (row >= 0)
            SendMessageW(menu.list, LB_SETITEMDATA, row, weapon.id);
    }
    SendMessageW(menu.list, LB_SETCURSEL, 0, 0);
    SendMessageW(menu.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(menu.list, nullptr, TRUE);
    EnableWindow(menu.give, (menu.state & Debug::DebugEnabled) && SendMessageW(menu.list, LB_GETCURSEL, 0, 0) >= 0);
}

FARPROC Bridge(const char* name)
{
    HMODULE module = GetModuleHandleW(L"botassist.asi");
    if (!module)
        return nullptr;
    return GetProcAddress(module, name);
}

void Configure(Menu& menu)
{
    auto configure = reinterpret_cast<Debug::Configure>(Bridge("RevivedDebugConfigure"));
    if (configure)
    {
        const int fovs[] = {5, 10, 15, 25, 40, 60};
        const int smooth[] = {1, 2, 3, 5, 8, 10};
        const LRESULT fov = SendMessageW(menu.fov, CB_GETCURSEL, 0, 0);
        const LRESULT speed = SendMessageW(menu.smooth, CB_GETCURSEL, 0, 0);
        configure(menu.options, fov >= 0 && fov < _countof(fovs) ? fovs[fov] : 15,
                  speed >= 0 && speed < _countof(smooth) ? smooth[speed] : 3,
                  (int)SendMessageW(menu.priority, CB_GETCURSEL, 0, 0),
                  10 + 20 * (int)SendMessageW(menu.range, CB_GETCURSEL, 0, 0),
                  (int)SendMessageW(menu.color, CB_GETCURSEL, 0, 0),
                  8 + 8 * (int)SendMessageW(menu.glow, CB_GETCURSEL, 0, 0));
    }
}

void UpdateAimLabels(Menu& menu)
{
    const wchar_t* names[] = {L"Aimbot", L"Silent aim", L"Bot ESP", L"Bot chams", L"Head target", L"Only while firing", L"Occluded ESP only", L"Bot names in ESP", L"Include friendly bots",
        L"ESP boxes", L"ESP health", L"ESP skeleton", L"ESP snap lines", L"No recoil", L"No spread", L"Capture-excluded ESP", L"Fast reload", L"No hit slowdown", L"Auto hop", L"No jump slowdown", L"Infinite skill points", L"Instant construction"};
    for (int i = 0; i < _countof(menu.toggles); ++i)
    {
        std::wstring label = names[i];
        SetWindowTextW(menu.toggles[i], label.c_str());
        InvalidateRect(menu.toggles[i], nullptr, FALSE);
    }
}

void Refresh(Menu& menu)
{
    auto status = reinterpret_cast<Debug::GetStatus>(Bridge("RevivedDebugStatus"));
    bool connected = status != nullptr;
    long state = connected ? status() : 0;
    if (menu.state == state && menu.connected == connected)
        return;
    const bool bridgeChanged = menu.connected != connected;
    menu.state = state;
    menu.connected = connected;
    EnableWindow(menu.killAll, (state & Debug::DebugEnabled) != 0);
    InvalidateRect(menu.god, nullptr, FALSE);
    InvalidateRect(menu.noclip, nullptr, FALSE);
    InvalidateRect(menu.shelter, nullptr, FALSE);
    EnableWindow(menu.shelter, state & Debug::ShelterAvailable);
    EnableWindow(menu.mutation, state & Debug::ZombieZAvailable);
    EnableWindow(menu.level, state & Debug::ZombieZAvailable);
    for (int i = 0; i < _countof(menu.toggles); ++i)
        EnableWindow(menu.toggles[i], (state & (i >= 20 ? Debug::ShelterAvailable : Debug::DebugEnabled)) != 0);
    for (HWND combo : {menu.fov, menu.smooth, menu.priority, menu.range, menu.color, menu.glow})
        EnableWindow(combo, state & Debug::DebugEnabled);
    if (bridgeChanged && connected)
        Configure(menu);
    EnableWindow(menu.god, state & Debug::DebugEnabled);
    EnableWindow(menu.noclip, state & Debug::DebugEnabled);
    EnableWindow(menu.give, (state & Debug::DebugEnabled) && SendMessageW(menu.list, LB_GETCURSEL, 0, 0) >= 0);
    InvalidateRect(menu.window, nullptr, FALSE);
}

void RefreshPlayers(Menu& menu)
{
    auto read = reinterpret_cast<Debug::ReadPlayers>(Bridge("RevivedDebugReadPlayers"));
    Debug::Player rows[64]{};
    const int count = read ? read(rows, _countof(rows)) : 0;
    LRESULT selected = SendMessageW(menu.bots, LB_GETCURSEL, 0, 0);
    const int previous = selected >= 0 ? (int)SendMessageW(menu.bots, LB_GETITEMDATA, selected, 0) : 0;
    std::vector<std::wstring> labels;
    std::vector<int> selections;
    bool botsAlive = false;
    for (int i = 0; i < count; ++i)
    {
        wchar_t name[64]{};
        MultiByteToWideChar(CP_UTF8, 0, rows[i].name, -1, name, _countof(name));
        const wchar_t* kind = rows[i].kind == Debug::BotPlayer ? L"Bot" :
                              rows[i].kind == Debug::HostPlayer ? L"Host" : L"Player";
        const std::wstring health = rows[i].health > 0 ? std::to_wstring(rows[i].health) + L" HP" : L"Dead";
        labels.push_back(std::to_wstring(rows[i].slot) + L"    " + kind + L"    " + name + L"    |    " + health);
        selections.push_back(rows[i].selection);
        botsAlive |= rows[i].kind == Debug::BotPlayer && rows[i].health > 0;
    }
    if (labels != menu.botLabels || selections != menu.rosterSelections)
    {
        SendMessageW(menu.bots, WM_SETREDRAW, FALSE, 0);
        SendMessageW(menu.bots, LB_RESETCONTENT, 0, 0);
        int restore = -1;
        for (int i = 0; i < count; ++i)
        {
            LRESULT row = SendMessageW(menu.bots, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(labels[i].c_str()));
            if (row < 0)
                continue;
            SendMessageW(menu.bots, LB_SETITEMDATA, row, rows[i].selection);
            if (rows[i].selection == previous)
                restore = (int)row;
        }
        SendMessageW(menu.bots, LB_SETCURSEL, restore, 0);
        SendMessageW(menu.bots, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(menu.bots, nullptr, FALSE);
        menu.botLabels = std::move(labels);
        menu.rosterSelections = std::move(selections);
    }
    selected = SendMessageW(menu.bots, LB_GETCURSEL, 0, 0);
    const int picked = selected >= 0 ? (int)SendMessageW(menu.bots, LB_GETITEMDATA, selected, 0) : 0;
    bool alive = false;
    for (int i = 0; i < count; ++i)
        if (rows[i].selection == picked)
            alive = rows[i].health > 0;
    const bool admin = (menu.state & Debug::RosterAdmin) != 0;
    EnableWindow(menu.hurt, admin && alive);
    EnableWindow(menu.kill, admin && alive);
    EnableWindow(menu.killAll, admin && botsAlive);
}

void Submit(Menu& menu, int action)
{
    auto submit = reinterpret_cast<Debug::Submit>(Bridge("RevivedDebugSubmit"));
    int item = 0;
    if (action == Debug::Give)
    {
        LRESULT row = SendMessageW(menu.list, LB_GETCURSEL, 0, 0);
        if (row < 0)
            return;
        item = static_cast<int>(SendMessageW(menu.list, LB_GETITEMDATA, row, 0));
    }
    if (action == Debug::HurtBot || action == Debug::KillBot)
    {
        LRESULT row = SendMessageW(menu.bots, LB_GETCURSEL, 0, 0);
        if (row < 0)
            return;
        item = (int)SendMessageW(menu.bots, LB_GETITEMDATA, row, 0);
    }
    if (!submit || !submit(action, item))
        MessageBeep(MB_ICONWARNING);
}

HWND Control(Menu& menu, const wchar_t* kind, const wchar_t* label, DWORD style,
             int x, int y, int width, int height, int id)
{
    HWND control = CreateWindowExW(0, kind, label, WS_CHILD | WS_VISIBLE | style,
        x, y, width, height, menu.window, reinterpret_cast<HMENU>(id), nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(menu.font), TRUE);
    return control;
}

void Text(HDC dc, const wchar_t* value, int x, int y, HFONT font, COLORREF color)
{
    SelectObject(dc, font);
    SetTextColor(dc, color);
    TextOutW(dc, x, y, value, lstrlenW(value));
}

static void RefreshTheme(Menu& menu)
{
    if (!menu.gdiToken)
    {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&menu.gdiToken, &input, nullptr);
    }
    if (menu.themePath.empty())
        menu.themePath = ThemeLocation();
    WIN32_FILE_ATTRIBUTE_DATA info{};
    GetFileAttributesExW(menu.themePath.c_str(), GetFileExInfoStandard, &info);
    if (menu.font && CompareFileTime(&menu.themeStamp, &info.ftLastWriteTime) == 0)
        return;
    menu.themeStamp = info.ftLastWriteTime;

    DebugTheme next = ReadTheme(menu.themePath);
    if (!next.fontFile.empty() && !AddFontResourceExW(next.fontFile.c_str(), FR_PRIVATE, nullptr))
        next.fontFile.clear();
    HFONT font = CreateFontW(-next.fontSize, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, next.fontName.c_str());
    HFONT heading = CreateFontW(-next.headingSize, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, next.fontName.c_str());
    if (menu.window)
    {
        SetWindowTextW(menu.window, next.caption.c_str());
        EnumChildWindows(menu.window, [](HWND child, LPARAM arg) -> BOOL {
            SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(arg), TRUE);
            return TRUE;
        }, reinterpret_cast<LPARAM>(font));
    }
    if (menu.font) DeleteObject(menu.font);
    if (menu.heading) DeleteObject(menu.heading);
    if (menu.panelBrush) DeleteObject(menu.panelBrush);
    if (!menu.theme.fontFile.empty())
        RemoveFontResourceExW(menu.theme.fontFile.c_str(), FR_PRIVATE, nullptr);
    menu.font = font;
    menu.heading = heading;
    menu.panelBrush = CreateSolidBrush(next.panel);
    menu.theme = std::move(next);
    if (menu.window)
        RedrawWindow(menu.window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

static void DrawOverlay(Menu& menu)
{
    auto& overlay = menu.overlay;
    PAINTSTRUCT ps;
    HDC screen = BeginPaint(overlay.window, &ps);
    RECT area;
    GetClientRect(overlay.window, &area);
    if (area.right <= 0 || area.bottom <= 0)
    {
        EndPaint(overlay.window, &ps);
        return;
    }
    HDC buffer = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, area.right, area.bottom);
    if (!buffer || !bitmap)
    {
        if (bitmap) DeleteObject(bitmap);
        if (buffer) DeleteDC(buffer);
        EndPaint(overlay.window, &ps);
        return;
    }

    auto previousBitmap = SelectObject(buffer, bitmap);
    FillRect(buffer, &area, (HBRUSH)GetStockObject(BLACK_BRUSH));
    SelectObject(buffer, menu.font);
    SetBkMode(buffer, TRANSPARENT);
    const auto X = [&](int value) { return MulDiv(value, area.right, overlay.width); };
    const auto Y = [&](int value) { return MulDiv(value, area.bottom, overlay.height); };
    SetDCPenColor(buffer, RGB(255, 255, 255));
    SelectObject(buffer, GetStockObject(DC_PEN));
    for (int i = 0; i < overlay.count; ++i)
    {
        const auto& mark = overlay.marks[i];
        const int x = X(mark.x), y = Y(mark.y);
        switch (mark.kind)
        {
            case Debug::OverlayRect:
            {
                RECT r{x, y, (std::max)(x + 1, X(mark.x + mark.a)), (std::max)(y + 1, Y(mark.y + mark.b))};
                SetDCBrushColor(buffer, mark.rgb);
                FillRect(buffer, &r, (HBRUSH)GetStockObject(DC_BRUSH));
                break;
            }
            case Debug::OverlayLine:
                SetDCPenColor(buffer, mark.rgb);
                MoveToEx(buffer, x, y, nullptr);
                LineTo(buffer, X(mark.a), Y(mark.b));
                break;
            case Debug::OverlayText:
            {
                wchar_t label[48]{};
                int n = MultiByteToWideChar(CP_UTF8, 0, mark.text, -1, label, _countof(label));
                if (n > 1)
                {
                    SetTextColor(buffer, mark.rgb);
                    TextOutW(buffer, x, y, label, n - 1);
                }
                break;
            }
        }
    }
    BitBlt(screen, 0, 0, area.right, area.bottom, buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, previousBitmap);
    DeleteObject(bitmap);
    DeleteDC(buffer);
    EndPaint(overlay.window, &ps);
}

static LRESULT CALLBACK OverlayProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE)
    {
        auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto menu = reinterpret_cast<Menu*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCHITTEST)
        return HTTRANSPARENT;
    if (message == WM_PAINT && menu && menu->overlay.window)
    {
        DrawOverlay(*menu);
        return 0;
    }
    if (message == WM_ERASEBKGND)
        return 1;
    return DefWindowProcW(window, message, wParam, lParam);
}

static void TickOverlay(Menu& menu)
{
    auto& overlay = menu.overlay;
    if (!overlay.window)
        return;
    HWND gameWindow = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(gameWindow, &process);
    RECT client{};
    POINT position{};
    auto read = reinterpret_cast<Debug::ReadOverlay>(Bridge("RevivedDebugReadOverlay"));
    const bool visible = process == GetCurrentProcessId() && gameWindow != menu.window &&
        gameWindow != overlay.window && (menu.options & Debug::Stream) && read &&
        GetClientRect(gameWindow, &client) && client.right >= 320 && client.bottom >= 240 &&
        ClientToScreen(gameWindow, &position);
    overlay.count = visible
        ? read(overlay.marks.get(), Debug::OverlayCapacity, &overlay.width, &overlay.height) : 0;
    if (!overlay.count || overlay.width <= 0 || overlay.height <= 0)
    {
        if (IsWindowVisible(overlay.window))
            ShowWindow(overlay.window, SW_HIDE);
        return;
    }

    const RECT target{position.x, position.y, position.x + client.right, position.y + client.bottom};
    RECT current{};
    GetWindowRect(overlay.window, &current);
    if (!EqualRect(&target, &current) || !IsWindowVisible(overlay.window))
        SetWindowPos(overlay.window, HWND_TOPMOST, target.left, target.top, client.right, client.bottom,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(overlay.window, nullptr, FALSE);
}

static void CloseOverlay(Menu& menu)
{
    if (menu.overlay.window)
        DestroyWindow(menu.overlay.window);
    menu.overlay = {};
}

static bool OpenOverlay(Menu& menu)
{
    RefreshTheme(menu);
    if (menu.overlay.window)
        return true;
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE |
                                  WS_EX_LAYERED | WS_EX_TRANSPARENT,
        overlayClassName, L"Revived practice overlay", WS_POPUP,
        0, 0, 1, 1, menu.gameWindow, nullptr, menu.instance, &menu);
    if (!window)
        return false;
    constexpr DWORD excludeFromCapture = 0x11;
    if (!SetLayeredWindowAttributes(window, RGB(0, 0, 0), 255, LWA_COLORKEY) ||
        !SetWindowDisplayAffinity(window, excludeFromCapture))
    {
        DestroyWindow(window);
        return false;
    }
    menu.overlay.window = window;
    menu.overlay.marks.reset(new Debug::OverlayMark[Debug::OverlayCapacity]);
    return true;
}

static bool TogglePrivateDebugOverlay(Menu& menu)
{
    auto status = reinterpret_cast<Debug::GetStatus>(Bridge("RevivedDebugStatus"));
    if (!status || !(status() & Debug::DebugEnabled))
        return false;
    const bool enable = (menu.options & Debug::Stream) == 0;
    if (enable && (!Bridge("RevivedDebugReadOverlay") || !OpenOverlay(menu)))
    {
        if (menu.window)
            MessageBoxW(menu.window, L"Windows capture exclusion or the matching BotAssist build is unavailable.",
                       L"Capture-excluded ESP", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    menu.options ^= Debug::Stream;
    if (!enable)
        CloseOverlay(menu);
    if (menu.window)
    {
        UpdateAimLabels(menu);
        Configure(menu);
        InvalidateRect(menu.window, nullptr, FALSE);
    }
    else if (auto configure = reinterpret_cast<Debug::Configure>(Bridge("RevivedDebugConfigure")))
        configure(menu.options, 15, 3, 0, 50, 0, 16);
    return true;
}

static void HideMenu(Menu& menu)
{
    ShowWindow(menu.window, SW_HIDE);
    if (menu.gameWindow && IsWindow(menu.gameWindow) && !IsIconic(menu.gameWindow))
        SetForegroundWindow(menu.gameWindow);
}

static void OpenMenu(Menu& menu)
{
    RefreshTheme(menu);
    if (!menu.window)
    {
        constexpr DWORD style = WS_POPUP | WS_CLIPCHILDREN;
        RECT bounds{0, 0, 600, 431};
        AdjustWindowRectEx(&bounds, style, FALSE, WS_EX_TOOLWINDOW | WS_EX_TOPMOST);
        menu.window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, menuClassName, menu.theme.caption.c_str(),
            style, CW_USEDEFAULT, CW_USEDEFAULT, bounds.right - bounds.left, bounds.bottom - bounds.top,
            menu.gameWindow, nullptr, menu.instance, &menu);
        if (menu.window)
        {
            RECT actual{};
            if (GetWindowRect(menu.window, &actual))
            {
                HRGN shape = CreateRoundRectRgn(0, 0, actual.right - actual.left + 1, actual.bottom - actual.top + 1, 15, 15);
                if (shape && !SetWindowRgn(menu.window, shape, FALSE)) DeleteObject(shape);
            }
        }
    }
    if (menu.window)
    {
        ShowWindow(menu.window, SW_SHOW);
        SetForegroundWindow(menu.window);
        SetFocus(menu.tabs[menu.activePage]);
    }
}

static void PollHotkeys(Menu& menu)
{
    const bool insert = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
    const bool f7 = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    const bool menuToggle = insert && !menu.insertHeld, espToggle = f7 && !menu.f7Held;
    menu.insertHeld = insert;
    menu.f7Held = f7;

    HWND front = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(front, &process);
    if (process != GetCurrentProcessId())
        return;
    if (front && front != menu.window && front != menu.overlay.window)
        menu.gameWindow = front;

    if (espToggle)
        TogglePrivateDebugOverlay(menu);
    if (!menuToggle)
        return;
    if (IsWindowVisible(menu.window))
        HideMenu(menu);
    else
        OpenMenu(menu);
}

static void ShowMenuPage(Menu& menu, int selected)
{
    menu.activePage = selected;
    for (HWND tab : menu.tabs)
        InvalidateRect(tab, nullptr, FALSE);
    for (int i = 0; i < _countof(menu.pages); ++i)
        for (HWND control : menu.pages[i])
            ShowWindow(control, i == selected ? SW_SHOWNA : SW_HIDE);
}

static void DrawDebugControl(Menu& menu, const DRAWITEMSTRUCT& item)
{
    RECT rect = item.rcItem;
    HDC dc = item.hDC;
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    const bool hover = !disabled && menu.hovered == item.hwndItem;
    const bool tab = item.CtlID >= firstTabId && item.CtlID < firstTabId + _countof(menu.tabs);
    const int option = int(item.CtlID) - aimFirst;
    const bool check = (option >= 0 && option < _countof(menu.toggles)) ||
        item.CtlID == godId || item.CtlID == noclipId || item.CtlID == shelterId;
    wchar_t label[96]{};
    bool selected = (item.itemState & ODS_SELECTED) != 0;

    SetBkMode(dc, TRANSPARENT);
    HFONT previousFont = (HFONT)SelectObject(dc, menu.font);
    if (tab)
    {
        selected = int(item.CtlID) - firstTabId == menu.activePage;
        GetWindowTextW(item.hwndItem, label, _countof(label));
        SetDCBrushColor(dc, selected ? RGB(54, 52, 47) : hover ? RGB(61, 64, 67) : RGB(33, 35, 37));
        FillRect(dc, &rect, (HBRUSH)GetStockObject(DC_BRUSH));
        if (selected)
        {
            SetDCBrushColor(dc, menu.theme.accent);
            RECT stripe{rect.left + 8, rect.bottom - 3, rect.right - 8, rect.bottom - 1};
            FillRect(dc, &stripe, (HBRUSH)GetStockObject(DC_BRUSH));
        }
    }
    else
    {
        GetWindowTextW(item.hwndItem, label, _countof(label));
        SetDCBrushColor(dc, check ? (hover ? RGB(47, 51, 54) : RGB(35, 38, 41)) : RGB(26, 29, 32));
        FillRect(dc, &rect, (HBRUSH)GetStockObject(DC_BRUSH));
        if (check)
        {
            const bool on = option >= 0 && option < _countof(menu.toggles) ?
                (menu.options & (1u << option)) != 0 :
                (menu.state & (item.CtlID == godId ? Debug::GodEnabled :
                    item.CtlID == noclipId ? Debug::NoclipEnabled : Debug::ShelterEnabled)) != 0;
            int top = (rect.top + rect.bottom - 15) / 2;
            RECT icon{rect.left + 7, top, rect.left + 22, top + 15};
            auto* bitmap = on ? menu.theme.switchOn.get() : menu.theme.switchOff.get();
            if (bitmap)
                DrawThemeImage(dc, icon, bitmap);
            else
                FrameRect(dc, &icon, (HBRUSH)GetStockObject(GRAY_BRUSH));
            rect.left += 31;
        }
        else if (item.CtlID != closeId || hover)
        {
            auto* face = selected && menu.theme.buttonPressed ? menu.theme.buttonPressed.get() :
                hover && menu.theme.buttonHover ? menu.theme.buttonHover.get() : menu.theme.button.get();
            DrawThemeImage(dc, rect, face);
        }
    }
    SetTextColor(dc, disabled ? RGB(133, 136, 137) : selected && tab ? menu.theme.accent : menu.theme.text);
    DrawTextW(dc, label, -1, &rect, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | (check ? DT_LEFT : DT_CENTER));
    if (item.itemState & ODS_FOCUS)
        DrawFocusRect(dc, &rect);
    SelectObject(dc, previousFont);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE)
    {
        auto create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto menu = reinterpret_cast<Menu*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (!menu)
        return DefWindowProcW(window, message, wParam, lParam);
    switch (message)
    {
        case WM_CREATE:
        {
            menu->window = window;
            const wchar_t* tabNames[] = {L"Practice", L"Weapons", L"Aim", L"Overlay", L"Match"};
            for (int i = 0; i < _countof(tabNames); ++i)
                menu->tabs[i] = Control(*menu, L"BUTTON", tabNames[i], WS_TABSTOP | BS_OWNERDRAW,
                    18 + 113 * i, 79, 109, 26, firstTabId + i);

            auto add = [&](int page, const wchar_t* type, const wchar_t* label, DWORD style,
                           int x, int y, int w, int h, int id = 0) {
                HWND child = Control(*menu, type, label, style, x, y, w, h, id);
                menu->pages[page].push_back(child);
                return child;
            };
            auto check = [&](int page, const wchar_t* label, int x, int y, int id) {
                return add(page, L"BUTTON", label, WS_TABSTOP | BS_OWNERDRAW, x, y, 245, 25, id);
            };
            auto button = [&](int page, const wchar_t* label, int x, int y, int w, int id) {
                return add(page, L"BUTTON", label, WS_TABSTOP | BS_OWNERDRAW, x, y, w, 29, id);
            };
            menu->god = check(0, L"God mode", 36, 126, godId);
            menu->noclip = check(0, L"Noclip", 36, 158, noclipId);
            menu->shelter = check(0, L"Shelter refill", 312, 126, shelterId);
            menu->mutation = button(0, L"Gain mutation", 312, 234, 126, mutationId);
            menu->level = button(0, L"Add level", 447, 234, 112, levelId);

            add(1, L"STATIC", L"Search by weapon name or item ID", 0, 36, 119, 520, 23);
            menu->search = add(1, L"EDIT", L"", WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 36, 148, 524, 25, searchId);
            SendMessageW(menu->search, EM_SETLIMITTEXT, 127, 0);
            menu->list = add(1, L"LISTBOX", L"", WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                             36, 182, 524, 126, listId);
            menu->give = button(1, L"Spawn selected weapon", 356, 322, 204, giveId);

            struct Position { int page, x, y; };
            const Position positions[] = {
                {2,36,126}, {2,36,156}, {3,36,126}, {3,312,126},
                {2,36,186}, {2,36,216}, {3,36,156}, {3,36,186},
                {2,36,246}, {3,36,216}, {3,36,246}, {3,36,276},
                {3,36,306}, {2,36,276}, {2,36,306}, {3,312,156},
                {0,36,190}, {0,36,222}, {0,36,254}, {0,36,286},
                {0,312,158}, {0,312,190}
            };
            static_assert(_countof(positions) == _countof(menu->toggles), "Missing menu option");
            for (int i = 0; i < _countof(positions); ++i)
            {
                const auto& p = positions[i];
                menu->toggles[i] = check(p.page, L"", p.x, p.y, aimFirst + i);
            }

            auto combo = [&](int page, const wchar_t* label, int y, int id,
                             std::initializer_list<const wchar_t*> values, int selected) {
                add(page, L"STATIC", label, 0, 312, y, 245, 20);
                HWND control = add(page, L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                                   312, y + 22, 245, 164, id);
                for (auto value : values)
                    SendMessageW(control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value));
                SendMessageW(control, CB_SETCURSEL, selected, 0);
                return control;
            };
            menu->fov = combo(2, L"Aim field of view", 120, fovId,
                              {L"5 degrees", L"10 degrees", L"15 degrees", L"25 degrees", L"40 degrees", L"60 degrees"}, 2);
            menu->smooth = combo(2, L"Smoothing", 173, smoothId, {L"Direct", L"2", L"3", L"5", L"8", L"10"}, 2);
            menu->priority = combo(2, L"Target priority", 226, priorityId, {L"Crosshair", L"Closest", L"Lowest HP"}, 0);
            menu->range = combo(2, L"Range", 279, rangeId, {L"10 m", L"30 m", L"50 m", L"70 m", L"90 m"}, 2);
            menu->color = combo(3, L"Chams color", 194, colorId, {L"Coral", L"Mint", L"Blue", L"Pink"}, 0);
            menu->glow = combo(3, L"Glow intensity", 247, glowId, {L"Low", L"Medium", L"High", L"Max"}, 1);

            add(4, L"STATIC", L"Match roster", 0, 36, 119, 525, 23);
            menu->bots = add(4, L"LISTBOX", L"", WS_TABSTOP | WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
                             36, 150, 524, 157, botId);
            menu->hurt = button(4, L"Hurt selected (25 HP)", 36, 322, 176, hurtId);
            menu->kill = button(4, L"Kill selected", 224, 322, 159, killId);
            menu->killAll = button(4, L"Kill all bots", 395, 322, 165, killAllId);
            Control(*menu, L"BUTTON", L"Unload debug", WS_TABSTOP | BS_OWNERDRAW, 445, 388, 139, 29, unloadId);
            Control(*menu, L"BUTTON", L"\u00D7", WS_TABSTOP | BS_OWNERDRAW, 549, 12, 35, 28, closeId);
            ShowMenuPage(*menu, 0);
            UpdateAimLabels(*menu);
            Filter(*menu);
            Refresh(*menu);
            RefreshPlayers(*menu);
            return 0;
        }
        case WM_CLOSE:
            HideMenu(*menu);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wParam) >= firstTabId && LOWORD(wParam) < firstTabId + _countof(menu->tabs) &&
                HIWORD(wParam) == BN_CLICKED)
            {
                ShowMenuPage(*menu, LOWORD(wParam) - firstTabId);
                return 0;
            }
            if (LOWORD(wParam) == closeId && HIWORD(wParam) == BN_CLICKED)
            {
                HideMenu(*menu);
                return 0;
            }
            if (LOWORD(wParam) == unloadId && HIWORD(wParam) == BN_CLICKED)
            {
                menu->unloadRequested = true;
                menu->options = 0;
                Configure(*menu);
                HideMenu(*menu);
                DestroyWindow(window);
                return 0;
            }
            if (LOWORD(wParam) == botId && HIWORD(wParam) == LBN_SELCHANGE)
                RefreshPlayers(*menu);
            if (HIWORD(wParam) == BN_CLICKED)
            {
                if (LOWORD(wParam) == hurtId) Submit(*menu, Debug::HurtBot);
                if (LOWORD(wParam) == killId) Submit(*menu, Debug::KillBot);
                if (LOWORD(wParam) == killAllId) Submit(*menu, Debug::KillAllBots);
            }
            if (LOWORD(wParam) == searchId && HIWORD(wParam) == EN_CHANGE)
                Filter(*menu);
            if (LOWORD(wParam) == godId && HIWORD(wParam) == BN_CLICKED)
                Submit(*menu, Debug::God);
            if (LOWORD(wParam) == noclipId && HIWORD(wParam) == BN_CLICKED)
                Submit(*menu, Debug::Noclip);
            if (LOWORD(wParam) == shelterId && HIWORD(wParam) == BN_CLICKED)
                Submit(*menu, Debug::Shelter);
            if (LOWORD(wParam) == mutationId && HIWORD(wParam) == BN_CLICKED)
                Submit(*menu, Debug::Mutation);
            if (LOWORD(wParam) == levelId && HIWORD(wParam) == BN_CLICKED)
                Submit(*menu, Debug::Level);
            if (LOWORD(wParam) >= aimFirst && LOWORD(wParam) < aimFirst + _countof(menu->toggles) && HIWORD(wParam) == BN_CLICKED)
            {
                const unsigned option = 1u << (LOWORD(wParam) - aimFirst);
                if (option == Debug::Stream)
                {
                    TogglePrivateDebugOverlay(*menu);
                    return 0;
                }
                menu->options ^= option;
                if (menu->options & option)
                {
                    if (option == Debug::ShotDirection) menu->options &= ~Debug::SilentDirection;
                    if (option == Debug::SilentDirection) menu->options &= ~Debug::ShotDirection;
                }
                UpdateAimLabels(*menu);
                Configure(*menu);
                InvalidateRect(window, nullptr, FALSE);
            }
            if ((LOWORD(wParam) >= fovId && LOWORD(wParam) <= glowId) && HIWORD(wParam) == CBN_SELCHANGE)
                Configure(*menu);
            if ((LOWORD(wParam) == giveId && HIWORD(wParam) == BN_CLICKED) ||
                (LOWORD(wParam) == listId && HIWORD(wParam) == LBN_DBLCLK))
                Submit(*menu, Debug::Give);
            return 0;
        case WM_NCHITTEST:
        {
            POINT point{(short)LOWORD(lParam), (short)HIWORD(lParam)};
            ScreenToClient(window, &point);
            return point.y >= 0 && point.y < 64 && point.x >= 0 && point.x < 540 ? HTCAPTION : HTCLIENT;
        }
        case WM_DRAWITEM:
            DrawDebugControl(*menu, *reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        case WM_CTLCOLORSTATIC:
            SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
            SetTextColor(reinterpret_cast<HDC>(wParam), menu->theme.text);
            return reinterpret_cast<LRESULT>(GetStockObject(NULL_BRUSH));
        case WM_PAINT:
        {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(window, &paint);
            RECT bounds{};
            GetClientRect(window, &bounds);
            FillRect(dc, &bounds, menu->panelBrush);
            SetDCBrushColor(dc, RGB(27, 29, 31));
            FillRect(dc, &bounds, (HBRUSH)GetStockObject(DC_BRUSH));
            DrawThemeImage(dc, bounds, menu->theme.background.get(), 0.18f);
            RECT content{17, 113, 583, 369};
            SetDCBrushColor(dc, RGB(30, 32, 34));
            FillRect(dc, &content, (HBRUSH)GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, RGB(44, 47, 49));
            FrameRect(dc, &content, (HBRUSH)GetStockObject(DC_BRUSH));
            RECT header{0, 0, bounds.right, 35};
            SetDCBrushColor(dc, RGB(37, 39, 41));
            FillRect(dc, &header, (HBRUSH)GetStockObject(DC_BRUSH));
            DrawThemeImage(dc, header, menu->theme.header.get(), 0.34f);
            RECT divider{0, 34, bounds.right, 35};
            SetDCBrushColor(dc, RGB(85, 79, 65));
            FillRect(dc, &divider, (HBRUSH)GetStockObject(DC_BRUSH));
            SetBkMode(dc, TRANSPARENT);
            Text(dc, menu->theme.caption.c_str(), 17, 7, menu->heading, menu->theme.text);
            const wchar_t* status = !menu->connected ? L"Waiting for BotAssist" :
                (menu->state & Debug::DebugEnabled) ? L"Local practice active" :
                !(menu->state & Debug::HostReady) ? L"Waiting for the local match host" :
                !(menu->state & Debug::DebugCvarOn) ? L"Run sv_cheats 1 in the local match console" :
                !(menu->state & Debug::BotsOnly) ? L"Waiting for a bots-only match" :
                L"Waiting for the practice controls";
            Text(dc, status, 18, 40, menu->font, menu->theme.accent);
            Text(dc, L"Insert closes the menu", 17, 395, menu->font, menu->theme.text);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_DESTROY:
            menu->window = nullptr;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

static bool RunWindows(HINSTANCE instance)
{
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_TAB_CLASSES};
    if (!InitCommonControlsEx(&controls))
        return false;
    Menu menu;
    menu.instance = instance;
    menu.weapons = ReadWeapons();
    menu.insertHeld = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
    menu.f7Held = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
    WNDCLASSW overlayClass{};
    overlayClass.lpfnWndProc = OverlayProc;
    overlayClass.hInstance = instance;
    overlayClass.lpszClassName = overlayClassName;
    const ATOM overlayAtom = RegisterClassW(&overlayClass);

    WNDCLASSW cls{};
    cls.lpfnWndProc = WindowProc;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    cls.lpszClassName = menuClassName;
    const ATOM menuAtom = RegisterClassW(&cls);
    if (menuAtom)
    {
        // Injection alone creates no top-level window and performs no capture setup.
        const UINT_PTR keys = SetTimer(nullptr, 0, 16, nullptr);
        const UINT_PTR refresh = SetTimer(nullptr, 0, 200, nullptr);
        if (keys && refresh)
        {
            MSG msg;
            while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            {
                if (!msg.hwnd && msg.message == WM_TIMER)
                {
                    if (msg.wParam == keys)
                    {
                        PollHotkeys(menu);
                        POINT cursor{};
                        HWND hover = menu.window && IsWindowVisible(menu.window) && GetCursorPos(&cursor) ? WindowFromPoint(cursor) : nullptr;
                        if (hover && !IsChild(menu.window, hover))
                            hover = nullptr;
                        if (hover != menu.hovered)
                        {
                            if (menu.hovered) InvalidateRect(menu.hovered, nullptr, FALSE);
                            menu.hovered = hover;
                            if (hover) InvalidateRect(hover, nullptr, FALSE);
                        }
                        TickOverlay(menu);
                    }
                    else if (msg.wParam == refresh)
                    {
                        if (menu.window)
                        {
                            if (IsWindowVisible(menu.window))
                                RefreshTheme(menu);
                            Refresh(menu);
                            RefreshPlayers(menu);
                        }
                        if (menu.overlay.window)
                        {
                            auto status = reinterpret_cast<Debug::GetStatus>(Bridge("RevivedDebugStatus"));
                            if (!status || !(status() & Debug::DebugEnabled))
                            {
                                CloseOverlay(menu);
                                if (menu.options & Debug::Stream)
                                {
                                    menu.options &= ~Debug::Stream;
                                    if (menu.window)
                                    {
                                        UpdateAimLabels(menu);
                                        Configure(menu);
                                    }
                                    else if (auto configure = reinterpret_cast<Debug::Configure>(Bridge("RevivedDebugConfigure")))
                                        configure(menu.options, 15, 3, 0, 50, 0, 16);
                                }
                            }
                        }
                    }
                    continue;
                }
                if (!menu.window || !IsDialogMessageW(menu.window, &msg))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }
        if (keys) KillTimer(nullptr, keys);
        if (refresh) KillTimer(nullptr, refresh);
        if (menu.window)
            DestroyWindow(menu.window);
        UnregisterClassW(menuClassName, instance);
    }
    CloseOverlay(menu);
    if (overlayAtom)
        UnregisterClassW(overlayClassName, instance);
    DeleteObject(menu.font);
    DeleteObject(menu.heading);
    DeleteObject(menu.panelBrush);
    if (!menu.theme.fontFile.empty())
        RemoveFontResourceExW(menu.theme.fontFile.c_str(), FR_PRIVATE, nullptr);
    menu.theme = {};
    if (menu.gdiToken)
        Gdiplus::GdiplusShutdown(menu.gdiToken);
    return menu.unloadRequested;
}

DWORD WINAPI RunMenu(void* parameter)
{
    HINSTANCE instance = static_cast<HINSTANCE>(parameter);
    if (RunWindows(instance))
    {
        HMODULE loaded = nullptr;
        // Release a normal loader reference after all windows and C++ objects are gone.
        // A manually mapped image has no loader reference to release here.
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                              GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(&RunMenu), &loaded) && loaded == instance)
            FreeLibraryAndExitThread(loaded, 0);
    }
    return 0;
}
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        wchar_t path[MAX_PATH]{};
        const DWORD size = GetModuleFileNameW(nullptr, path, MAX_PATH);
        const wchar_t* name = wcsrchr(path, L'\\');
        if (size && size < MAX_PATH && name && !_wcsicmp(name + 1, L"cstrike-online.exe"))
            if (HANDLE thread = CreateThread(nullptr, 0, RunMenu, instance, 0, nullptr))
                CloseHandle(thread);
    }
    return TRUE;
}
