// The Maze mods' notes on the screen: what is new after an update, and what to do when something is missing.
// The same file is in the source of each mod.
#pragma once
#include "Common.h"

namespace maze {

inline std::atomic<bool> g_noteKey{false};
inline std::atomic<bool> g_noteUp{false};

// From the mod's keyboard handler. Pad buttons come there too.
inline void NoteKey(DWORD key, bool up) {
    if (key == VK_RETURN || key == VK_GAMEPAD_A) g_noteKey = !up;
}

inline float NoteShape() {
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    RECT r{};
    if (window && GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId() && GetClientRect(window, &r) && r.right > 0 && r.bottom > 0) return (float)r.right / r.bottom;
    return 16.0f / 9;
}

inline void NoteText(const char* text, float left, float y, float size, float room, uint32_t colour, int align, int font) {
    const float width = getTextWidthFont(text, size, font);
    if (width > room && width > 0) size *= room / width;
    drawTextFont(text, left, y, size, colour, align, font);
}

// Another Maze mod has something at the same place of the screen. "order" is the list of those that go first.
inline bool OthersFirst(std::initializer_list<const char*> order) {
    HMODULE all[1024];
    DWORD size = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all, sizeof(all), &size)) return false;
    for (DWORD i = 0; i < std::min<DWORD>(size / sizeof(HMODULE), 1024); i++) {
        for (const char* name : order) {
            auto busy = (int (*)())GetProcAddress(all[i], name);
            if (busy && busy()) return true;
        }
    }
    return false;
}

// The news of all Maze mods in one note, shown by the mod that gets there first. FALSE when it has been told already.
inline bool GatherNews(Note& note) {
    Board* board = TheBoard();
    if (!board) { note = {g_ownTitle, g_ownLines}; return true; }
    if (InterlockedExchange(&board->told, 1)) return false;
    const LONG added = board->count, count = added < 8 ? added : 8;
    int ready = 0;
    note = {"Maze mods updated", {}};
    for (LONG i = 0; i < count; i++) {
        const Board::Entry& entry = board->entries[i];
        if (!entry.ready) continue;
        ready++;
        note.lines.push_back(std::string(entry.name) + ": " + entry.line);
    }
    if (ready <= 1) note = {g_ownTitle, g_ownLines}; // the only one, so it has room for more
    return true;
}

// Every frame once the player is in the world and nothing else of ours is on the screen. TRUE while a note is shown.
// Holding Enter or A closes it, and it goes by itself after a while.
inline bool ShowNote(HMODULE module, uint64_t time) {
    constexpr uint64_t HOLD = 800;
    static uint64_t start, last, since;
    static bool fresh;
    Note note;
    {
        std::lock_guard<std::mutex> lock(g_noteLock);
        if (g_notes.empty()) return false;
        if (g_notes.front().news && g_notes.front().lines.empty() && !GatherNews(g_notes.front())) {
            g_notes.erase(g_notes.begin());
            g_noteCount = (int)g_notes.size();
            return false;
        }
        g_notes.front().news = false;
        note = g_notes.front();
    }
    const uint64_t STAY = note.title.find("updated") != std::string::npos || note.title.rfind("What's new", 0) == 0 ? 12000 : 18000;
    if (!start || time - last > 1000) start = start ? start + (time - last) : time, fresh = false, since = 0; // something else was on the screen
    last = time;
    const bool listening = time - start > 500 && !inputOwnerTop(nullptr, 0);
    if (!listening) fresh = false;
    else if (!g_noteKey) fresh = true;
    if (!fresh || !g_noteKey) since = 0;
    else if (!since) since = time;
    if (listening) blockGameKey(VK_RETURN), holdGamePad(module, nullptr, 0x1000); // XINPUT_GAMEPAD_A
    const float held = since ? std::min(1.0f, (time - since) / (float)HOLD) : 0;
    if (held >= 1 || time - start > STAY) {
        std::lock_guard<std::mutex> lock(g_noteLock);
        g_notes.erase(g_notes.begin());
        g_noteCount = (int)g_notes.size();
        start = 0, since = 0;
        return g_noteCount > 0;
    }
    // Sizes in parts of the window's height, so it looks the same on a wide screen.
    const float screen = NoteShape(), row = 0.031f, h = 0.062f + row * note.lines.size() + 0.042f, w = std::min(0.95f, 0.86f / screen), x = 0.5f - w / 2, y = 0.04f, pad = w * 0.03f;
    drawRect(x, y, w, h, 0x1A0638EB);
    drawRect(x, y, w, 0.004f, 0xFF4FB4FF);
    NoteText(note.title.c_str(), 0.5f, y + 0.017f, 0.03f, w - pad * 2, 0xFFFFFFFF, 1, 2);
    float at = y + 0.060f;
    for (const std::string& line : note.lines) NoteText(line.c_str(), x + pad, at, 0.021f, w - pad * 2, 0xE9DDF7FF, 0, 0), at += row;
    char keys[64];
    sprintf_s(keys, "Hold:  Enter or %s = close", getPadKind() == VH_PAD_PLAYSTATION ? "X" : "A");
    NoteText(keys, 0.5f, at + 0.006f, 0.018f, w - pad * 2, 0x62FFF2FF, 1, 0);
    drawRect(x, y + h - 0.005f, w * (held > 0 ? held : 1 - (time - start) / (float)STAY), 0.005f, held > 0 ? 0x62FFF2FF : 0xFF4FB4FF);
    return true;
}

} // namespace maze
