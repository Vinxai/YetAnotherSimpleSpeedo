// Whether the title's picture is HDR10. The title decides this once, at the start:
// HDR must be asked for, and the display its window is on must be in HDR mode. Otherwise it presents SDR.
// This asks the same two questions; nothing in the title or its swap chain is touched.
// The title's HUD has a fixed brightness ("paper white", in nits), which can change while playing.
#pragma once
#include <windows.h>
#include <dxgi1_6.h>
#include <share.h>
#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <string>
#pragma comment(lib, "dxgi.lib")

namespace speedo {

inline bool says_yes(std::wstring text)
{
    for (wchar_t& c : text) c = static_cast<wchar_t>(towlower(c));
    return text == L"1" || text == L"on" || text == L"true" || text == L"yes";
}

inline std::wstring program_path()
{
    wchar_t exe[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return length && length < MAX_PATH ? std::wstring(exe, length) : std::wstring();
}

// A variable of the program this runs in: its own name in capitals comes first, as in PROGRAM_HDR
inline std::wstring environment(const wchar_t* name)
{
    static const std::wstring prefix = [] {
        std::wstring stem = program_path();
        stem.erase(0, stem.find_last_of(L'\\') + 1);
        stem.resize(std::min(stem.size(), stem.find_last_of(L'.')));
        for (wchar_t& c : stem) c = static_cast<wchar_t>(towupper(c));
        return stem + L"_";
    }();
    wchar_t text[MAX_PATH] = L"";
    const DWORD length = GetEnvironmentVariableW((prefix + name).c_str(), text, MAX_PATH);
    return length && length < MAX_PATH ? std::wstring(text, length) : std::wstring();
}

// The settings file, with rows such as `hdr = 1`: in a folder of the data folder, which is next to the program's folder.
// If there are several, the one that was saved last.
inline std::wstring settings_path()
{
    std::wstring data = environment(L"DATA_DIR");
    if (data.empty()) {
        data = program_path();
        if (data.empty()) return {};
        data.resize(data.find_last_of(L'\\') + 1);
        data += L"..\\data";
    }
    std::wstring found;
    FILETIME newest{};
    WIN32_FIND_DATAW folder;
    const HANDLE search = FindFirstFileW((data + L"\\*").c_str(), &folder);
    if (search == INVALID_HANDLE_VALUE) return {};
    do {
        const std::wstring file = data + L"\\" + folder.cFileName + L"\\settings.ini";
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (!(folder.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || folder.cFileName[0] == L'.' ||
            !GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &info) || CompareFileTime(&info.ftLastWriteTime, &newest) <= 0)
            continue;
        found = file;
        newest = info.ftLastWriteTime;
    } while (FindNextFileW(search, &folder));
    FindClose(search);
    return found;
}

inline std::wstring settings_row(const char* name)
{
    FILE* file = _wfsopen(settings_path().c_str(), L"rt", _SH_DENYNO); // never in the way of the title saving it
    if (!file) return {};
    std::wstring found;
    char line[512], key[64], value[64];
    while (fgets(line, sizeof(line), file))
        if (sscanf_s(line, " %63[A-Za-z0-9_] = %63[^ ;\r\n\t]", key, 64u, value, 64u) == 2 && strcmp(key, name) == 0)
            found.assign(value, value + strlen(value));
    fclose(file);
    return found;
}

inline bool hdr_asked()
{
    const std::wstring variable = environment(L"HDR"); // wins over the file
    if (!variable.empty()) return says_yes(variable);
    if (wcsstr(GetCommandLineW(), L" --hdr")) return true;
    return says_yes(settings_row("hdr"));
}

// A row of the settings that can change while playing. A variable wins over the file.
class Setting {
public:
    Setting(const wchar_t* variable, const char* row) : variable_(variable), row_(row) {}
    std::wstring now()
    {
        const std::wstring variable = environment(variable_);
        if (!variable.empty()) return variable;
        WIN32_FILE_ATTRIBUTE_DATA file{};
        const std::wstring path = settings_path();
        if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &file)) return {};
        if (!read_ || CompareFileTime(&file.ftLastWriteTime, &written_) != 0) { // only read again when it was saved
            read_ = true;
            written_ = file.ftLastWriteTime;
            text_ = settings_row(row_);
        }
        return text_;
    }

private:
    const wchar_t* variable_;
    const char* row_;
    bool read_ = false;
    FILETIME written_{};
    std::wstring text_;
};

// How bright the title's HUD is, in nits
class HudWhite {
public:
    static constexpr float kUsual = 203, kLowest = 50, kHighest = 500;
    float now() // "default" or nonsense gives the usual white
    {
        const float value = wcstof(setting_.now().c_str(), nullptr);
        return value > 0 ? std::min(std::max(value, kLowest), kHighest) : kUsual;
    }

private:
    Setting setting_{L"HDR_PAPER_WHITE", "hdr_paper_white"};
};

// Whether the minimap is at the edge of the screen (`hud_placement = screen edges`) instead of in the centred 16:9 area
class MapPlacement {
public:
    bool at_edge()
    {
        std::wstring text = setting_.now();
        for (wchar_t& c : text) c = static_cast<wchar_t>(towlower(c));
        return text.compare(0, 6, L"screen") == 0;
    }

private:
    Setting setting_{L"HUD_PLACEMENT", "hud_placement"};
};

// VISE 0.9.7 and newer convert what plugins draw to HDR themselves. Earlier ones do not, and the plugin interface does not tell (nor has
// the file a version number), but the module that converts knows the name of the variable for its brightness.
inline bool vise_converts(HMODULE core)
{
    static const char name[] = "VISE_OVERLAY_HDR_NITS";
    if (!core) return false;
    const auto* const base = reinterpret_cast<const char*>(core);
    const auto* const headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(headers);
    for (WORD i = 0; i < headers->FileHeader.NumberOfSections; ++i, ++section) { // constants: readable, and nothing else
        if ((section->Characteristics & (IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_DISCARDABLE)) != IMAGE_SCN_MEM_READ) continue;
        const char* const first = base + section->VirtualAddress;
        const char* const last = first + section->Misc.VirtualSize;
        if (std::search(first, last, name, name + sizeof(name)) != last) return true;
    }
    return false;
}

// How bright VISE makes white, in nits, read the way VISE reads it. 0: it leaves the colours to us.
inline float vise_white(bool converts)
{
    if (!converts) return 0;
    const auto variable = [](const char* name) {
        char text[64] = "";
        const DWORD length = GetEnvironmentVariableA(name, text, sizeof(text));
        std::string found(text, length < sizeof(text) ? length : 0);
        found.erase(0, found.find_first_not_of(" \t\r\n"));
        found.erase(found.find_last_not_of(" \t\r\n") + 1);
        for (char& c : found) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        return found;
    };
    const std::string on = variable("VISE_OVERLAY_HDR"), white = variable("VISE_OVERLAY_HDR_NITS");
    if (on == "off" || on == "0" || on == "false" || on == "no") return 0;
    char* end = nullptr;
    const float value = strtof(white.c_str(), &end);
    const bool number = !white.empty() && !*end && white.find_first_not_of("+.0123456789") == std::string::npos && value <= 100000;
    return number ? std::min(std::max(value, 80.f), 1000.f) : 200;
}

inline HWND game_window()
{
    struct Found { HWND window = nullptr; LONGLONG area = 0; } found;
    EnumWindows([](HWND window, LPARAM out) {
        auto& best = *reinterpret_cast<Found*>(out);
        DWORD process = 0;
        RECT r;
        GetWindowThreadProcessId(window, &process);
        if (process == GetCurrentProcessId() && IsWindowVisible(window) && GetClientRect(window, &r) &&
            static_cast<LONGLONG>(r.right) * r.bottom > best.area)
            best = {window, static_cast<LONGLONG>(r.right) * r.bottom};
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found.area >= 320 * 240 ? found.window : nullptr;
}

inline bool display_in_hdr(HMONITOR monitor)
{
    bool hdr = false;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &adapter)); ++i) {
        IDXGIOutput* output = nullptr;
        for (UINT j = 0; SUCCEEDED(adapter->EnumOutputs(j, &output)); ++j) {
            IDXGIOutput6* output6 = nullptr;
            DXGI_OUTPUT_DESC1 desc;
            if (SUCCEEDED(output->QueryInterface(IID_PPV_ARGS(&output6)))) {
                if (SUCCEEDED(output6->GetDesc1(&desc)) && desc.Monitor == monitor)
                    hdr = hdr || desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
                output6->Release();
            }
            output->Release();
        }
        adapter->Release();
    }
    factory->Release();
    return hdr;
}

} // namespace speedo
