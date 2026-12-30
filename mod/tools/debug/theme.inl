// Theme settings are shared with the standalone editor via Bin/debug-theme.ini.
struct DebugTheme
{
    COLORREF window = RGB(19, 25, 33), panel = RGB(41, 49, 59);
    COLORREF text = RGB(230, 238, 247), accent = RGB(232, 179, 82);
    std::wstring caption = L"Counter-Strike Nexon | Debug";
    std::wstring fontFile, fontName = L"Segoe UI";
    int fontSize = 16, headingSize = 29;
    std::unique_ptr<Gdiplus::Bitmap> background, header, button, buttonHover, buttonPressed, switchOn, switchOff;
};

static std::wstring ThemeLocation()
{
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return L"debug-theme.ini";
    std::wstring file(path, length);
    file.resize(file.find_last_of(L"\\/") + 1);
    return file + L"debug-theme.ini";
}

static std::wstring ThemeValue(const std::wstring& path, const wchar_t* name, const wchar_t* fallback = L"")
{
    wchar_t value[1024]{};
    GetPrivateProfileStringW(L"Theme", name, fallback, value, _countof(value), path.c_str());
    return value;
}

static COLORREF ThemeColor(const std::wstring& path, const wchar_t* name, COLORREF fallback)
{
    const auto value = ThemeValue(path, name);
    if (value.length() != 6 || value.find_first_not_of(L"0123456789abcdefABCDEF") != std::wstring::npos)
        return fallback;
    const unsigned rgb = wcstoul(value.c_str(), nullptr, 16);
    return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}

static std::wstring ThemeAsset(const std::wstring& ini, const wchar_t* name)
{
    auto value = ThemeValue(ini, name);
    if (!value.empty() && value.find(L':') == std::wstring::npos &&
        value.front() != L'\\' && value.front() != L'/')
        value = ini.substr(0, ini.find_last_of(L"\\/") + 1) + value;
    return value;
}

static std::unique_ptr<Gdiplus::Bitmap> ThemeImage(const std::wstring& ini, const wchar_t* name)
{
    const auto path = ThemeAsset(ini, name);
    if (path.empty())
        return {};
    Gdiplus::Bitmap file(path.c_str());
    const UINT w = file.GetWidth(), h = file.GetHeight();
    if (file.GetLastStatus() != Gdiplus::Ok || !w || !h || w > 8192 || h > 8192)
        return {};
    std::unique_ptr<Gdiplus::Bitmap> image(new Gdiplus::Bitmap(w, h, PixelFormat32bppPARGB));
    Gdiplus::Graphics graphics(image.get());
    if (graphics.DrawImage(&file, 0, 0, w, h) != Gdiplus::Ok)
        return {};
    return image;
}

static DebugTheme ReadTheme(const std::wstring& path)
{
    DebugTheme theme;
    theme.window = ThemeColor(path, L"WindowColor", theme.window);
    theme.panel = ThemeColor(path, L"PanelColor", theme.panel);
    theme.text = ThemeColor(path, L"TextColor", theme.text);
    theme.accent = ThemeColor(path, L"AccentColor", theme.accent);
    theme.caption = ThemeValue(path, L"Caption", theme.caption.c_str());
    theme.fontName = ThemeValue(path, L"FontName", theme.fontName.c_str());
    theme.fontFile = ThemeAsset(path, L"FontFile");
    const int fontSize = GetPrivateProfileIntW(L"Theme", L"FontSize", theme.fontSize, path.c_str());
    const int headingSize = GetPrivateProfileIntW(L"Theme", L"HeadingSize", theme.headingSize, path.c_str());
    theme.fontSize = (std::max)(10, (std::min)(23, fontSize));
    theme.headingSize = (std::max)(16, (std::min)(48, headingSize));
    theme.background = ThemeImage(path, L"Background");
    theme.header = ThemeImage(path, L"Header");
    theme.button = ThemeImage(path, L"Button");
    theme.buttonHover = ThemeImage(path, L"ButtonHover");
    theme.buttonPressed = ThemeImage(path, L"ButtonPressed");
    theme.switchOn = ThemeImage(path, L"SwitchOn");
    theme.switchOff = ThemeImage(path, L"SwitchOff");
    return theme;
}

static void DrawThemeImage(HDC dc, const RECT& rect, Gdiplus::Bitmap* bitmap, float opacity = 1.0f)
{
    if (!bitmap)
        return;
    Gdiplus::Graphics graphics(dc);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    Gdiplus::ImageAttributes attributes;
    Gdiplus::ColorMatrix matrix{{{1,0,0,0,0},{0,1,0,0,0},{0,0,1,0,0},{0,0,0,opacity,0},{0,0,0,0,1}}};
    attributes.SetColorMatrix(&matrix);
    graphics.DrawImage(bitmap, Gdiplus::Rect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top),
                       0, 0, bitmap->GetWidth(), bitmap->GetHeight(), Gdiplus::UnitPixel, &attributes);
}
