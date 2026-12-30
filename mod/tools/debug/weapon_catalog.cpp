#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

#pragma comment(linker, "/EXPORT:OpenWeaponCatalog=_OpenWeaponCatalog@16")

namespace
{
struct Weapon
{
    std::wstring label;
    std::wstring search;
};

struct Catalog
{
    std::vector<Weapon> weapons;
    HWND search{}, list{}, result{};
};

std::wstring Lower(std::wstring value)
{
    for (auto& character : value)
        character = static_cast<wchar_t>(towlower(character));
    return value;
}

std::vector<Weapon> ReadWeapons(HINSTANCE module)
{
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(module, path, _countof(path));
    if (!length || length >= _countof(path))
        return {};
    std::wstring dataPath(path, length);
    dataPath.resize(dataPath.find_last_of(L"\\/") + 1);
    dataPath += L"botassist_weapon_database.txt";

    FILE* file = nullptr;
    if (_wfopen_s(&file, dataPath.c_str(), L"rt") != 0)
        return {};

    std::vector<Weapon> weapons;
    char line[256]{};
    while (fgets(line, sizeof(line), file))
    {
        char name[128]{};
        int id = 0;
        if (sscanf_s(line, "%d %*d %*d ; %127[a-zA-Z0-9_]",
                     &id, name, static_cast<unsigned>(sizeof(name))) != 2 || id <= 0)
            continue;
        std::wstring label(name, name + strlen(name));
        label += L"   #" + std::to_wstring(id);
        weapons.push_back({label, Lower(label)});
    }
    fclose(file);
    std::sort(weapons.begin(), weapons.end(), [](const Weapon& a, const Weapon& b) {
        return a.search < b.search;
    });
    return weapons;
}

void Filter(Catalog& catalog)
{
    wchar_t query[128]{};
    GetWindowTextW(catalog.search, query, _countof(query));
    const auto needle = Lower(query);
    SendMessageW(catalog.list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(catalog.list, LB_RESETCONTENT, 0, 0);
    for (const auto& weapon : catalog.weapons)
        if (weapon.search.find(needle) != std::wstring::npos)
            SendMessageW(catalog.list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(weapon.label.c_str()));
    SendMessageW(catalog.list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(catalog.list, nullptr, TRUE);
    const auto count = SendMessageW(catalog.list, LB_GETCOUNT, 0, 0);
    const auto status = catalog.weapons.empty() ? std::wstring(L"Weapon database missing or empty.") :
        std::to_wstring(count) + L" matching weapons";
    SetWindowTextW(catalog.result, status.c_str());
}

LRESULT CALLBACK CatalogWindow(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* catalog = reinterpret_cast<Catalog*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message)
    {
    case WM_CREATE:
    {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        catalog = static_cast<Catalog*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(catalog));
        auto add = [&](const wchar_t* type, const wchar_t* text, DWORD style, int id, int y, int height) {
            HWND control = CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | style,
                12, y, 400, height, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                create->hInstance, nullptr);
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
            return control;
        };
        add(L"STATIC", L"Search by weapon name or item ID", 0, 0, 12, 19);
        catalog->search = add(L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 101, 32, 25);
        catalog->list = add(L"LISTBOX", L"", WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY, 102, 66, 245);
        catalog->result = add(L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_READONLY | ES_AUTOHSCROLL, 103, 324, 25);
        if (!catalog->search || !catalog->list || !catalog->result)
            return -1;
        Filter(*catalog);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == 101 && HIWORD(wParam) == EN_CHANGE && catalog->result)
            Filter(*catalog);
        if (LOWORD(wParam) == 102 && HIWORD(wParam) == LBN_SELCHANGE)
        {
            const auto selected = SendMessageW(catalog->list, LB_GETCURSEL, 0, 0);
            wchar_t label[160]{};
            if (selected != LB_ERR && SendMessageW(catalog->list, LB_GETTEXT, selected,
                reinterpret_cast<LPARAM>(label)) != LB_ERR)
            {
                SetWindowTextW(catalog->result, label);
                SendMessageW(catalog->result, EM_SETSEL, 0, -1);
            }
        }
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
}

extern "C" void CALLBACK OpenWeaponCatalog(HWND parent, HINSTANCE, LPSTR, int)
{
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&OpenWeaponCatalog), &module))
        return;
    constexpr wchar_t className[] = L"RevivedIndependentWeaponCatalog";
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = CatalogWindow;
    windowClass.hInstance = module;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = className;
    if (!RegisterClassW(&windowClass))
        return;

    Catalog catalog;
    catalog.weapons = ReadWeapons(module);
    RECT rect{0, 0, 424, 361};
    constexpr DWORD style = WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&rect, style, FALSE);
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, className, L"Weapon Catalog", style,
        CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
        parent, nullptr, module, &catalog);
    if (window)
    {
        ShowWindow(window, SW_SHOW);
        SetFocus(catalog.search);
        MSG message{};
        while (IsWindow(window) && GetMessageW(&message, nullptr, 0, 0) > 0)
            if (!IsDialogMessageW(window, &message))
            {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        if (IsWindow(window))
            DestroyWindow(window);
        if (message.message == WM_QUIT)
            PostQuitMessage(static_cast<int>(message.wParam));
    }
    UnregisterClassW(className, module);
}
