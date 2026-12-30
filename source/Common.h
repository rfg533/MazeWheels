// What the Maze mods have in common: sharing a function of the game with other mods, finding the mod's files in every launcher,
// and the notes on the screen. The same file is in the source of each mod. Include it after ViceHook's main.h.
#pragma once
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <string>
#include <vector>

namespace maze {

// ---- One function of the game for more than one mod ----

// VISE's own ViceHook gives a function to one plugin only, so the second Maze mod got nothing there (VISE 1.1.0 to 1.2.2 at least).
// When another mod's jump is at the start of a function, this puts a jump of our own there, and "original" leads on to the
// other mod's. Nothing of the game's code is moved, only the five bytes of that jump change, all at once.
struct Shared {
    volatile LONG64* code; // the eight bytes that hold the jump
    LONG64 before, ours;
    void* volatile* leads; // where our jump goes
    void* next;
};
inline std::vector<Shared> g_shared;

// Two pages a jump can reach: the first for code, the second for the address it leads to.
inline uint8_t* PagesNear(const uint8_t* target) {
    constexpr uintptr_t STEP = 0x10000, REACH = 0x7FF00000;
    const uintptr_t at = (uintptr_t)target & ~(STEP - 1);
    for (int way = -1; way <= 1; way += 2) {
        uintptr_t place = at;
        while (place > STEP * 2 && (way < 0 ? at - place : place - at) < REACH) {
            MEMORY_BASIC_INFORMATION info;
            if (!VirtualQuery((void*)place, &info, sizeof(info))) break;
            const uintptr_t base = (uintptr_t)info.BaseAddress, end = base + info.RegionSize;
            if (info.State == MEM_FREE) {
                uintptr_t from = way < 0 ? (end - 0x2000) & ~(STEP - 1) : (base + STEP - 1) & ~(STEP - 1);
                if (from >= base && from + 0x2000 <= end) {
                    if (void* pages = VirtualAlloc((void*)from, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return (uint8_t*)pages;
                }
            }
            if (way < 0) {
                const uintptr_t before = info.State == MEM_FREE ? base : (uintptr_t)info.AllocationBase;
                if (before <= STEP) break;
                place = before - 1;
            } else {
                place = end;
            }
        }
    }
    return nullptr;
}

inline bool Swap(volatile LONG64* code, LONG64 from, LONG64 to) {
    DWORD old = 0, other = 0;
    if (!VirtualProtect((void*)code, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    const bool good = InterlockedCompareExchange64(code, to, from) == from;
    VirtualProtect((void*)code, 8, old, &other);
    FlushInstructionCache(GetCurrentProcess(), (void*)code, 8);
    return good;
}

inline bool Share(uint8_t* target, void* detour, void** original) {
    const uintptr_t part = (uintptr_t)target & 7;
    if (part > 3 || target[0] != 0xE9) return false;
    auto* code = (volatile LONG64*)((uintptr_t)target - part);
    Shared s{};
    s.code = code;
    s.before = *code;
    uint8_t bytes[8];
    memcpy(bytes, &s.before, 8);
    if (bytes[part] != 0xE9) return false;
    int32_t far_ = 0;
    memcpy(&far_, bytes + part + 1, 4);
    s.next = target + 5 + far_;
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQuery(s.next, &info, sizeof(info)) || info.State != MEM_COMMIT || !(info.Protect & 0xF0)) return false;
    uint8_t* pages = PagesNear(target);
    if (!pages) return false;
    s.leads = (void* volatile*)(pages + 0x1000);
    *s.leads = detour;
    const uint8_t jump[] = {0xFF, 0x25, 0xFA, 0x0F, 0x00, 0x00, 0xCC, 0xCC}; // jmp [the second page]
    memcpy(pages, jump, sizeof(jump));
    DWORD old = 0;
    const int64_t way = (int64_t)(pages - (target + 5));
    if (way != (int32_t)way || !VirtualProtect(pages, 0x1000, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(pages, 0, MEM_RELEASE);
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), pages, sizeof(jump));
    far_ = (int32_t)way;
    memcpy(bytes + part + 1, &far_, 4);
    memcpy(&s.ours, bytes, 8);
    *original = s.next; // before the first call can come
    if (!Swap(code, s.before, s.ours)) {
        VirtualFree(pages, 0, MEM_RELEASE);
        return false;
    }
    g_shared.push_back(s);
    return true;
}

// The newest first. When another mod came after us, its jump stays and ours only leads on. The pages stay too, the game may be in them.
inline void Unshare(size_t keep = 0) {
    for (; g_shared.size() > keep; g_shared.pop_back()) {
        Shared& s = g_shared.back();
        InterlockedExchangePointer(s.leads, s.next);
        Swap(s.code, s.ours, s.before);
    }
}

// ---- Folders ----

inline bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

// ViceHook takes its text as UTF-8.
inline std::string Utf8(const std::wstring& text) {
    std::string out(WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), (int)out.size(), nullptr, nullptr);
    return out;
}

inline std::wstring FolderOf(HMODULE module) {
    wchar_t path[MAX_PATH] = {};
    const DWORD size = GetModuleFileNameW(module, path, MAX_PATH);
    if (!size || size >= MAX_PATH) return {};
    std::wstring all = path;
    return all.substr(0, all.find_last_of(L"\\/") + 1);
}

inline std::wstring Up(std::wstring folder) {
    if (!folder.empty()) folder.pop_back();
    const size_t cut = folder.find_last_of(L"\\/");
    return cut == std::wstring::npos ? std::wstring() : folder.substr(0, cut + 1);
}

// The launcher's folder that VISE works in, empty without VISE.
inline std::wstring ViseFolder() {
    HMODULE vise = GetModuleHandleW(L"vise_core.dll");
    return vise ? FolderOf(vise) : std::wstring();
}

// True when the ViceHook in use is the one that comes with VISE. "imported" is any function of ViceHook.
inline bool ViseHook(const void* imported) {
    HMODULE hook = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)imported, &hook)) return false;
    const std::wstring vise = ViseFolder();
    return !vise.empty() && _wcsicmp(FolderOf(hook).c_str(), vise.c_str()) == 0;
}

// Where the models and textures belong. VISE reads them from the mods folder beside it, wherever the plugin itself is:
// with ViceHook it is in mods too, with VISE alone it has to be in plugins.
inline std::wstring FilesFolder(const std::wstring& own) {
    const std::wstring vise = ViseFolder();
    if (!vise.empty()) return vise + L"mods\\";
    std::wstring last = own.substr(Up(own).size());
    if (_wcsicmp(last.c_str(), L"plugins\\") == 0) return Up(own) + L"mods\\";
    return own;
}

inline bool SameFolder(const std::wstring& a, const std::wstring& b) {
    auto real = [](const std::wstring& path) {
        HANDLE folder = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (folder == INVALID_HANDLE_VALUE) return path;
        wchar_t name[1024];
        const DWORD size = GetFinalPathNameByHandleW(folder, name, 1024, 0);
        CloseHandle(folder);
        return size && size < 1024 ? std::wstring(name) + L"\\" : path;
    };
    return _wcsicmp(real(a).c_str(), real(b).c_str()) == 0;
}

// Moves the mod's own files, "name" says which, from beside the plugin to where VISE reads them. An update of an older version
// or the player put them there. The newer file wins. Returns how many were moved and -1 when one couldn't be.
inline int BringFiles(const std::wstring& from, const std::wstring& to, const std::wstring& folder, const wchar_t* name) {
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((from + folder + name).c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return 0;
    std::vector<WIN32_FIND_DATAW> all;
    do {
        if (!(found.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) all.push_back(found);
    } while (FindNextFileW(search, &found));
    FindClose(search);
    if (all.empty()) return 0;
    const std::wstring at = to + folder;
    for (size_t i = to.size() - 1; i < at.size(); i++) if (at[i] == L'\\') CreateDirectoryW(at.substr(0, i).c_str(), nullptr);
    int moved = 0;
    bool good = true;
    for (const WIN32_FIND_DATAW& file : all) {
        const std::wstring here = from + folder + file.cFileName, there = at + file.cFileName;
        const std::wstring_view full = file.cFileName;
        if (full.ends_with(L".new") || full.ends_with(L".old") || full.ends_with(L".next")) continue;
        WIN32_FILE_ATTRIBUTE_DATA old;
        if (GetFileAttributesExW(there.c_str(), GetFileExInfoStandard, &old) && CompareFileTime(&old.ftLastWriteTime, &file.ftLastWriteTime) >= 0) {
            DeleteFileW(here.c_str()); // the one in place is as new or newer
            continue;
        }
        if (MoveFileExW(here.c_str(), there.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH)) moved++;
        else good = false;
    }
    for (std::wstring empty = from + folder; empty.size() > from.size(); empty = Up(empty)) RemoveDirectoryW(empty.substr(0, empty.size() - 1).c_str()); // only when nothing is left in it
    return good ? moved : -1;
}

// ---- Names ----

struct Name {
    uint32_t label;
    std::string text;
};

// Names of parts set through VISE's own ViceHook don't always reach the shop. A small script that VISE runs sets the same names in
// VISE's way, so write it into its scripts folder. True when it is there now but wasn't before.
inline bool WriteNames(const char* mod, const std::vector<Name>& names) {
    const std::wstring vise = ViseFolder();
    if (vise.empty() || !Exists(vise + L"scripts")) return false;
    std::string text = std::string("-- Names of parts for ") + mod + ", written by the mod itself. Delete it when you remove the mod.\nlocal LABELS = {\n";
    for (const Name& name : names) {
        char label[16];
        sprintf_s(label, "%08X", name.label);
        text += std::string("    [0x") + label + "] = \"";
        for (char c : name.text) {
            if (c == '"' || c == '\\') text += '\\';
            text += c;
        }
        text += "\",\n";
    }
    text += R"(}
local ok, ui = pcall(function() return vise.gameui end)
if not ok then ui = nil end
local ours, tries, wait = {}, 0, 0
vise.on_tick(function()
    if tries >= 6 then return end
    wait -= 1
    if wait > 0 then return end
    wait = 300
    tries += 1
    if not (ui and ui.text_override) then
        tries = 6
        return
    end
    local left = 0
    for label, text in LABELS do
        if not ours[label] then
            local fine, done = pcall(ui.text_override, label, text)
            if fine and done then ours[label] = true else left += 1 end
        end
    end
    if left == 0 then tries = 6 end
end)
vise.on_unload(function()
    if not (ui and ui.text_clear) then return end
    for label in ours do pcall(ui.text_clear, label) end
end)
)";
    const std::wstring path = vise + L"scripts\\" + std::wstring(mod, mod + strlen(mod)) + L"_names.luau";
    std::string now;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD size = GetFileSize(file, nullptr), got = 0;
        if (size < 1 << 20) now.resize(size);
        if (!ReadFile(file, now.data(), (DWORD)now.size(), &got, nullptr)) got = 0;
        now.resize(got);
        CloseHandle(file);
    }
    if (now == text) return false;
    const std::wstring fresh = path + L".new"; // whole or not at all: VISE reads scripts as soon as they change
    file = CreateFileW(fresh.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool good = WriteFile(file, text.data(), (DWORD)text.size(), &wrote, nullptr) && wrote == text.size();
    CloseHandle(file);
    if (good && MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DeleteFileW(fresh.c_str());
    return false;
}

inline std::vector<Name> g_names;
inline int g_namesRefused = 0;
inline void SetName(uint32_t label, const char* text) {
    g_names.push_back({label, text});
    if (!textLabelSet(label, text)) g_namesRefused++;
}
// After the last SetName. VISE's own ViceHook takes names it then doesn't show, so there the script is always written.
inline bool FinishNames(const char* mod) {
    return (g_namesRefused || ViseHook((const void*)&textLabelSet)) && WriteNames(mod, g_names);
}

// ---- One copy of the mod ----

// Launchers and VISE load from two folders, and a mod in both would add everything twice. FALSE for the second copy.
inline HANDLE g_only = nullptr;
inline bool OnlyOne(const char* mod) {
    if (g_only) return true;
    char name[64];
    sprintf_s(name, "Local\\%s-%u", mod, (unsigned)GetCurrentProcessId());
    HANDLE mutex = CreateMutexA(nullptr, FALSE, name);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) return CloseHandle(mutex), false;
    g_only = mutex;
    return true;
}
// For what one of the Maze mods says for all of them. TRUE for the first that asks.
inline bool FirstToSay(const char* what) {
    char name[64];
    sprintf_s(name, "Local\\Maze-%s-%u", what, (unsigned)GetCurrentProcessId());
    HANDLE mutex = CreateMutexA(nullptr, FALSE, name); // stays until the game ends
    return mutex && GetLastError() != ERROR_ALREADY_EXISTS;
}
inline void LetGo() {
    if (g_only) CloseHandle(g_only);
    g_only = nullptr;
}

// ---- Notes on the screen ----

struct Note {
    std::string title;
    std::vector<std::string> lines;
    bool news = false; // filled in when its turn comes
};
inline std::mutex g_noteLock;
inline std::vector<Note> g_notes;
inline std::atomic<int> g_noteCount{0};

inline void Tell(const char* title, std::vector<std::string> lines) {
    std::lock_guard<std::mutex> lock(g_noteLock);
    for (const Note& note : g_notes) if (note.title == title) return;
    g_notes.push_back({title, std::move(lines)});
    g_noteCount = (int)g_notes.size();
}
inline bool Noting() { return g_noteCount > 0; }

// Where the Maze mods leave their news for each other, so that five updated mods don't show five notes.
struct Board {
    volatile LONG count, told;
    struct Entry {
        volatile LONG ready;
        char name[40], line[84];
    } entries[8];
};
inline Board* TheBoard() {
    static Board* board = [] {
        char name[64];
        sprintf_s(name, "Local\\Maze-News-%u", (unsigned)GetCurrentProcessId());
        HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Board), name); // stays until the game ends
        return map ? (Board*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Board)) : nullptr;
    }();
    return board;
}
inline std::string g_ownTitle;
inline std::vector<std::string> g_ownLines;
inline void AddNews(const char* title, std::vector<std::string> lines) {
    if (Board* board = TheBoard()) {
        const LONG slot = InterlockedIncrement(&board->count) - 1;
        if (slot < 8) {
            const char* name = strstr(title, "Maze ");
            strncpy_s(board->entries[slot].name, name ? name + 5 : title, _TRUNCATE);
            strncpy_s(board->entries[slot].line, lines.empty() ? "" : lines[0].c_str(), _TRUNCATE);
            InterlockedExchange(&board->entries[slot].ready, 1);
        }
    }
    std::lock_guard<std::mutex> lock(g_noteLock);
    g_ownTitle = title;
    g_ownLines = std::move(lines);
    g_notes.push_back({"", {}, true});
    g_noteCount = (int)g_notes.size();
}

// After an update, once: what is new. A first installation has nothing to tell. Before anything else writes to the ini file.
inline void TellNews(const wchar_t* ini, const char* version, const char* title, std::vector<std::string> lines) {
    wchar_t last[32], check[16];
    GetPrivateProfileStringW(L"Updates", L"LastVersion", L"", last, 32, ini);
    const std::wstring now(version, version + strlen(version));
    if (now == last) return;
    GetPrivateProfileStringW(L"Updates", L"CheckAtStart", L"", check, 16, ini); // every version so far has written it
    WritePrivateProfileStringW(L"Updates", L"LastVersion", now.c_str(), ini);
    if (*last || *check) AddNews(title, std::move(lines));
}
inline void TellNews(const char* ini, const char* version, const char* title, std::vector<std::string> lines) {
    wchar_t wide[1024] = {};
    MultiByteToWideChar(CP_ACP, 0, ini, -1, wide, 1023);
    TellNews(wide, version, title, std::move(lines));
}

} // namespace maze
