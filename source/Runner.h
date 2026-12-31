// Finds out what the game runs on and makes up for what differs there. It looks at what a launcher does, not at its name.
// The same file is in the source of each mod that brings textures. Include it after Common.h.
#pragma once
#include <windows.h>
#include <psapi.h>
#include <atomic>
#include <cwchar>
#include <string>

namespace maze {

// Native launchers read the game's texture files with code of their own, and vise-textures.asi shows them our textures there: it
// sits in that module's CreateFileW, ReadFile and CloseHandle. For several reads at once Vodka Continued's native renderer opens
// the file again with ReOpenFile, which VISE (up to 1.2.5) doesn't know. Those reads saw the stock file without our textures, so
// a model stayed black or blurred. Here such a file is opened again through the module's CreateFileW, the way VISE watches.
using ReOpenFn = HANDLE(WINAPI*)(HANDLE, DWORD, DWORD, DWORD);
struct Reopen {
    void** slot = nullptr; // the runner's import of ReOpenFile
    void** create = nullptr;
    void** read = nullptr;
    void** close = nullptr;
    ReOpenFn original = nullptr;
    std::atomic<int> inside{0};
    std::atomic<int> led{0}, refused{0};
    std::atomic<uint64_t> plain[64]{}; // files with nothing of VISE's in them, by their path
};
inline Reopen g_reopen;

inline HMODULE ModuleAt(const void* code) {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)code, &module);
    return module;
}

inline std::wstring ModuleName(HMODULE module) {
    wchar_t path[1024];
    const DWORD size = GetModuleFileNameW(module, path, 1024);
    if (!size || size >= 1024) return {};
    const std::wstring all = path;
    return all.substr(all.find_last_of(L"\\/") + 1);
}

// The module's import slot of a function, nullptr when it has none.
inline void** ImportSlot(HMODULE module, const char* function) {
    auto* base = (uint8_t*)module;
    auto* dos = (const IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    auto* nt = (const IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    const IMAGE_DATA_DIRECTORY& imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imports.VirtualAddress) return nullptr;
    for (auto* library = (const IMAGE_IMPORT_DESCRIPTOR*)(base + imports.VirtualAddress); library->Name; library++) {
        const char* name = (const char*)base + library->Name;
        if (!library->OriginalFirstThunk || (_stricmp(name, "kernel32.dll") && _stricmp(name, "kernelbase.dll") && _strnicmp(name, "api-ms-win-core-", 16))) continue;
        auto* names = (const IMAGE_THUNK_DATA*)(base + library->OriginalFirstThunk);
        auto* slots = (IMAGE_THUNK_DATA*)(base + library->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (!IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) && !strcmp(((const IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, function)) return (void**)&slots->u1.Function;
        }
    }
    return nullptr;
}

inline bool FromWindows(const void* code) {
    HMODULE module = ModuleAt(code);
    return module && (module == GetModuleHandleW(L"kernel32.dll") || module == GetModuleHandleW(L"kernelbase.dll"));
}

inline bool FromViseTextures(const void* code) {
    HMODULE module = ModuleAt(code);
    return module && module == GetModuleHandleW(L"vise-textures.asi");
}

// The module whose file reads VISE has taken over, nullptr when the game reads its files itself (VODKA and Legacy).
inline HMODULE FileRunner() {
    if (!GetModuleHandleW(L"vise-textures.asi")) return nullptr;
    HMODULE all[1024];
    DWORD size = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all, sizeof(all), &size)) return nullptr;
    const DWORD count = size / sizeof(HMODULE) < 1024 ? size / sizeof(HMODULE) : 1024;
    for (DWORD i = 0; i < count; i++) {
        HMODULE held = nullptr; // it can't go while its imports are read
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)all[i], &held)) continue;
        void** create = held == all[i] ? ImportSlot(held, "CreateFileW") : nullptr;
        const bool found = create && FromViseTextures(*create);
        FreeLibrary(held);
        if (found) return all[i];
    }
    return nullptr;
}

// Whether a reader of this handle gets anything behind the end of the real file. VISE puts the new textures there.
inline bool SeesNewTextures(HANDLE file) {
    LARGE_INTEGER end;
    if (!GetFileSizeEx(file, &end)) return false;
    OVERLAPPED place{};
    place.Offset = end.LowPart;
    place.OffsetHigh = (DWORD)end.HighPart;
    uint8_t some[16];
    DWORD got = 0;
    return ((decltype(&ReadFile))*g_reopen.read)(file, some, sizeof(some), &got, &place) && got;
}

inline HANDLE WINAPI ReOpenHook(HANDLE file, DWORD access, DWORD share, DWORD flags) {
    struct Inside {
        Inside() { g_reopen.inside++; }
        ~Inside() { g_reopen.inside--; }
    } inside;
    wchar_t path[1024];
    // the kind of launcher is looked at each time: VISE can come and go
    const bool watched = FromViseTextures(*g_reopen.create);
    const DWORD size = watched ? GetFinalPathNameByHandleW(file, path, 1024, FILE_NAME_NORMALIZED) : 0;
    if (size < 6 || size >= 1024 || _wcsicmp(path + size - 5, L".ttpf") || (flags & FILE_FLAG_OVERLAPPED)) return g_reopen.original(file, access, share, flags);
    HANDLE again = ((decltype(&CreateFileW))*g_reopen.create)(path, access, share, nullptr, OPEN_EXISTING, flags, nullptr);
    if (again != INVALID_HANDLE_VALUE) {
        // The first handle is busy with a read, so asking it means waiting. Once for each file is enough.
        uint64_t name = 14695981039346656037ull;
        for (DWORD i = 0; i < size; i++) name = (name ^ path[i]) * 1099511628211ull;
        auto& plain = g_reopen.plain[name % 64];
        const bool sees = SeesNewTextures(again);
        if (sees || plain == name || !SeesNewTextures(file)) {
            if (sees) g_reopen.led++;
            else plain = name;
            return again;
        }
    }
    if (again != INVALID_HANDLE_VALUE) ((decltype(&CloseHandle))*g_reopen.close)(again);
    g_reopen.refused++;
    SetLastError(ERROR_NOT_SUPPORTED); // the runner reads through the first handle then
    return INVALID_HANDLE_VALUE;
}

inline bool PutSlot(void** slot, void* from, void* to) {
    DWORD old = 0, other = 0;
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) return false;
    const bool done = InterlockedCompareExchangePointer(slot, to, from) == from;
    VirtualProtect(slot, sizeof(*slot), old, &other);
    return done;
}

// True once, when this mod starts to look after the runner's reads. Cheap enough to ask every few seconds: when the Maze mod that
// did it goes, another one takes over. A later VISE that looks after ReOpenFile itself is left alone.
inline bool MindTextures() {
    if (g_reopen.slot) return false;
    HMODULE runner = FileRunner();
    if (!runner) return false;
    void** slot = ImportSlot(runner, "ReOpenFile");
    void** read = ImportSlot(runner, "ReadFile");
    void** close = ImportSlot(runner, "CloseHandle");
    if (!slot || !read || !close || !FromWindows(*slot)) return false;
    void* before = *slot;
    g_reopen.create = ImportSlot(runner, "CreateFileW");
    g_reopen.read = read;
    g_reopen.close = close;
    g_reopen.original = (ReOpenFn)before;
    if (!PutSlot(slot, before, (void*)&ReOpenHook)) return false;
    g_reopen.slot = slot;
    return true;
}

// For DllMain when the plugin goes while the game runs on.
inline void LeaveTextures() {
    if (!g_reopen.slot) return;
    PutSlot(g_reopen.slot, (void*)&ReOpenHook, (void*)g_reopen.original);
    g_reopen.slot = nullptr;
    for (int i = 0; g_reopen.inside && i < 500; i++) Sleep(1);
    Sleep(1);
}

// For the mod's own loop. Looks for the runner in the first minute, after that only whether the mod that looked after it has gone.
// Returns a line for the log when there is something to say, otherwise nullptr.
inline const char* TendTextures(unsigned long long clock) {
    static unsigned long long begun = 0, next = 0;
    static void** seen = nullptr;
    static bool told = false, toldRefused = false;
    if (clock < next) return nullptr;
    next = clock + 2000;
    if (!begun) begun = clock;
    if (!g_reopen.slot && (seen ? FromWindows(*seen) : clock - begun < 60000)) {
        if (MindTextures()) return "Textures: the launcher's second way to open them is led through VISE now.";
        if (!seen) {
            if (HMODULE runner = FileRunner()) seen = ImportSlot(runner, "ReOpenFile");
        }
    }
    if (!told && g_reopen.led) return told = true, "Textures: files opened a second time show ours too.";
    if (!toldRefused && g_reopen.refused) return toldRefused = true, "Textures: the launcher reads through its first handle only, the game's folder is reached through a link.";
    return nullptr;
}

// One line for the log: what the game runs on.
inline std::string Surroundings() {
    std::string line = "Runs in " + Utf8(ModuleName(nullptr));
    HMODULE runner = FileRunner();
    if (runner) line += ", " + Utf8(ModuleName(runner)) + " reads the game's files";
    else if (GetModuleHandleW(L"vise-textures.asi")) line += ", the game reads its files itself";
    else line += ", VISE's textures plugin isn't there";
    if (g_reopen.slot) line += ", its second way to open textures is led through VISE";
    else if (runner && ImportSlot(runner, "ReOpenFile")) line += ", another mod looks after its second way to open textures";
    return line + ".";
}

} // namespace maze
