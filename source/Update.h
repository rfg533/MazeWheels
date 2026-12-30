// ---- Updates ----
//
// The updater of Maze Speedworks, for a mod of many files. At start, a thread of its own asks GitHub for the newest release (nothing
// else is sent). When it is newer, the player is asked. Only after a yes is anything downloaded. The release has the plugin and
// MazeWheels-files.txt, the list of the models with their SHA-256. Both are checked against GitHub's own SHA-256.
// Then only the models that changed are downloaded, and each is checked against the list. All of them are put in place
// or none. The new version starts with the next game. [Updates] CheckAtStart=0 in MazeWheels.ini turns it off, and so does a "no" to
// ViceHook's own update check.

void Log(const char* fmt, ...) {
    static std::atomic<int> lines;
    if (++lines > 500) return;
    FILE* f = _fsopen(PathNextToPlugin(".log").c_str(), "a", _SH_DENYNO); // the thread of the updates writes too
    if (!f) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}

float WindowShape() {
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    RECT r{};
    if (window && GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId() && GetClientRect(window, &r) && r.right > 0 && r.bottom > 0) return (float)r.right / r.bottom;
    return 16.0f / 9;
}
// Another mod in the game, by the name of its file. ViceHook loads plugins its own way, so this looks at all modules.
HMODULE FindMod(const char* name) {
    HMODULE all[1024];
    DWORD size = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), all, sizeof(all), &size)) return GetModuleHandleA(name);
    for (DWORD i = 0; i < std::min<DWORD>(size / sizeof(HMODULE), (DWORD)std::size(all)); i++) {
        char path[MAX_PATH];
        if (!GetModuleFileNameA(all[i], path, MAX_PATH)) continue;
        const char* file = strrchr(path, '\\');
        if (!_stricmp(file ? file + 1 : path, name)) return all[i];
    }
    return GetModuleHandleA(name);
}

constexpr const char* ASK_TITLE = "Maze Wheels %s is out";
constexpr const char* ASK_TEXT = "You have %s. Download the new one from GitHub?";
constexpr const char* ASK_KEYS = "Hold:  Enter or %s = download    Backspace or %s = not now    Delete or %s = skip this version";
constexpr const char* LOADING_TITLE = "Downloading Maze Wheels %s";
constexpr const char* LOADING_TEXT = "You can keep playing.";
constexpr const char* DONE_TITLE = "Maze Wheels %s is ready";
constexpr const char* DONE_TEXT = "It starts working when you restart the game.";
constexpr const char* FAILED_TITLE = "The Maze Wheels update didn't work";
constexpr const char* FAILED_TEXT = "Your current version stays. Details are in MazeWheels.log.";

constexpr const wchar_t* RELEASE_PATH = L"/repos/rfg533/MazeWheels/releases/latest";
constexpr const char* DOWNLOAD_PATH = "/rfg533/MazeWheels/releases/download/";
constexpr const char* FILES_PATH = "/rfg533/MazeWheels/"; // then the version, /mods/ and the file, on raw.githubusercontent.com
constexpr const char* LIST_NAME = "MazeWheels-files.txt";
constexpr size_t BIGGEST_FILE = 20 << 20, MOST_FILES = 2000;

std::string IniPath() { return PathNextToPlugin(".ini"); }
std::wstring ModFolder() {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    std::wstring own = path;
    return own.substr(0, own.find_last_of(L"\\/") + 1);
}
std::wstring FilesFolder() { return maze::FilesFolder(ModFolder()); }

struct UpdateFile {
    std::string name; // in the release
    std::wstring target;
    std::string sha256;
    size_t size = 0;
    std::vector<uint8_t> data;
};
enum UpdateState { UPDATE_NONE, UPDATE_OFFERED, UPDATE_LOADING, UPDATE_DONE, UPDATE_FAILED };
std::atomic<int> g_update{UPDATE_NONE};
std::atomic<bool> g_updateStop{false};
std::atomic<size_t> g_updateGot{0}, g_updateSize{0};
std::string g_updateTag; // these two are written before g_update says OFFERED, and only read after that
std::vector<UpdateFile> g_updateFiles;

bool WebGet(const wchar_t* host, const std::wstring& path, size_t most, std::vector<uint8_t>* out, std::atomic<size_t>* got) {
    out->clear();
    bool good = false;
    HINTERNET session = WinHttpOpen(L"MazeWheels", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    HINTERNET server = session ? WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    HINTERNET request = server ? WinHttpOpenRequest(server, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE) : nullptr;
    DWORD status = 0, size = sizeof(status);
    if (request) WinHttpSetTimeouts(request, 8000, 8000, 10000, 15000);
    if (request && WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr) &&
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr) && status == 200) {
        std::vector<uint8_t> part(64 << 10);
        DWORD count = 0;
        while (!g_updateStop && WinHttpReadData(request, part.data(), (DWORD)part.size(), &count)) {
            if (!count) {
                good = true;
                break;
            }
            if (out->size() + count > most) break;
            out->insert(out->end(), part.begin(), part.begin() + count);
            if (got) *got += count;
        }
    }
    if (!good) Log("Update: no answer from GitHub (status %u, error %u).", (unsigned)status, (unsigned)GetLastError());
    for (HINTERNET handle : {request, server, session}) if (handle) WinHttpCloseHandle(handle);
    return good;
}

// The value of the first "key": after FROM, and before END. A key inside a text has its quotes escaped, so it doesn't match.
std::string JsonValue(const std::string& json, const char* key, size_t from, size_t end, size_t* after = nullptr) {
    const std::string wanted = std::string("\"") + key + "\"";
    for (size_t at = json.find(wanted, from); at != std::string::npos && at < end; at = json.find(wanted, at + 1)) {
        size_t next = json.find_first_not_of(" \r\n\t", at + wanted.size());
        if ((at && json[at - 1] == '\\') || next == std::string::npos || json[next] != ':') continue;
        next = json.find_first_not_of(" \r\n\t", next + 1);
        if (next == std::string::npos) return {};
        size_t stop = json[next] == '"' ? json.find('"', next + 1) : json.find_first_of(",}] \r\n\t", next);
        if (stop == std::string::npos) return {};
        if (after) *after = stop;
        return json[next] == '"' ? json.substr(next + 1, stop - next - 1) : json.substr(next, stop - next);
    }
    return {};
}

// "v1.2.3" as numbers. FALSE for anything else: the tag also goes into an address.
bool ReadVersion(const std::string& text, int (&parts)[3]) {
    char rest = 0;
    const char* start = text.c_str() + (text[0] == 'v');
    return *start >= '0' && *start <= '9' && text.find_first_not_of("v.0123456789") == std::string::npos &&
           sscanf_s(start, "%5d.%5d.%5d%c", &parts[0], &parts[1], &parts[2], &rest, 1) == 3;
}

bool IsNewer(const std::string& tag, const char* current) {
    int theirs[3] = {}, ours[3] = {};
    if (!ReadVersion(tag, theirs) || !ReadVersion(current, ours)) return false;
    return std::lexicographical_compare(ours, ours + 3, theirs, theirs + 3);
}

// Fills in size and SHA-256 of each file. FALSE when the release doesn't have them all.
bool FindFiles(const std::string& json, std::vector<UpdateFile>* files) {
    size_t assets = json.find("\"assets\"");
    if (assets == std::string::npos) return false;
    for (UpdateFile& file : *files) {
        file.sha256.clear();
        for (size_t at = assets; at != std::string::npos;) {
            size_t after = std::string::npos;
            std::string name = JsonValue(json, "name", at, json.size(), &after);
            if (after == std::string::npos) break;
            at = after;
            if (name != file.name) continue;
            size_t end = std::min(json.find("\"browser_download_url\"", at), json.size());
            std::string digest = JsonValue(json, "digest", at, end);
            file.size = strtoul(JsonValue(json, "size", at, end).c_str(), nullptr, 10);
            if (digest.rfind("sha256:", 0) == 0 && digest.size() == 71 && file.size && file.size <= BIGGEST_FILE) file.sha256 = digest.substr(7);
            break;
        }
        if (file.sha256.empty()) return false;
    }
    return true;
}

std::string Sha256(const std::vector<uint8_t>& data) {
    uint8_t hash[32] = {};
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data.data(), (ULONG)data.size(), hash, sizeof(hash)) != 0) return {};
    char text[65] = {};
    for (int i = 0; i < 32; i++) sprintf_s(text + i * 2, 3, "%02x", hash[i]);
    return text;
}

bool WriteFileAt(const std::wstring& path, const std::vector<uint8_t>& data) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool good = WriteFile(file, data.data(), (DWORD)data.size(), &written, nullptr) && written == data.size() && FlushFileBuffers(file);
    CloseHandle(file);
    return good;
}

bool FileExists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

bool ReadFileAt(const std::wstring& path, std::vector<uint8_t>* data) {
    data->clear();
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(file, nullptr), got = 0;
    bool good = size <= BIGGEST_FILE;
    if (good) data->resize(size), good = ReadFile(file, data->data(), size, &got, nullptr) && got == size;
    CloseHandle(file);
    return good;
}

// The .new files in place of the old ones: all or none. The old ones wait as .old until all is well. The game may keep a model open
// while it runs, so a file like that waits as .next, and FinishUpdate puts it in place at the next start. The plugin comes last.
bool InstallFiles(const std::vector<UpdateFile>& files) {
    bool good = true;
    DWORD error = 0;
    std::string at;
    std::vector<std::pair<std::wstring, bool>> done; // and if there was an old one
    std::vector<std::wstring> waiting;
    for (const UpdateFile& file : files) {
        const std::wstring &target = file.target, fresh = target + L".new", next = target + L".next", old = target + L".old";
        bool had = FileExists(target);
        good = !had || MoveFileExW(target.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (good && MoveFileExW(fresh.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(next.c_str()); // from an update before this one
            done.push_back({target, had});
            continue;
        }
        error = GetLastError(), at = file.name;
        if (good && had) MoveFileExW(old.c_str(), target.c_str(), 0);
        bool open = !good && (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION || error == ERROR_USER_MAPPED_FILE);
        good = open && &file != &files.back() && MoveFileExW(fresh.c_str(), next.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!good) break;
        waiting.push_back(next);
        Log("Update: %s is in use, it is put in place at the next start.", at.c_str());
    }
    if (good) {
        for (size_t i = 0; i + 1 < done.size(); i++) if (done[i].second) DeleteFileW((done[i].first + L".old").c_str()); // not the plugin's
        return true;
    }
    Log("Update: couldn't write %s (error %u). The old files are put back.", at.c_str(), (unsigned)error);
    for (auto& [target, had] : done) {
        if (had) MoveFileExW((target + L".old").c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
        else DeleteFileW(target.c_str());
    }
    for (const std::wstring& next : waiting) DeleteFileW(next.c_str());
    return false;
}

// What a release must have.
std::vector<UpdateFile> OwnFiles() { return {{LIST_NAME}, {"MazeWheels.asi", ModFolder() + L"MazeWheels.asi"}}; }


void LookForUpdate() {
    std::vector<uint8_t> answer;
    if (!WebGet(L"api.github.com", RELEASE_PATH, 2 << 20, &answer, nullptr)) return;
    std::string json(answer.begin(), answer.end()), tag = JsonValue(json, "tag_name", 0, json.size());
    if (!IsNewer(tag, MOD_VERSION)) {
        Log("Update: %s is the newest release, this is " MOD_VERSION ".", tag.c_str());
        return;
    }
    char skipped[32];
    GetPrivateProfileStringA("Updates", "Skip", "", skipped, sizeof(skipped), IniPath().c_str());
    if (tag == skipped) return Log("Update: %s is out, but you skipped it.", skipped);
    std::vector<UpdateFile> files = OwnFiles();
    if (!FindFiles(json, &files)) return Log("Update: %s is out, but without the files for this copy.", tag.c_str());
    Log("Update: %s is out.", tag.c_str());
    g_updateTag = tag;
    g_updateFiles = files;
    g_update = UPDATE_OFFERED;
}

// Where the models are, and the only names they may have: the list must not reach any other file.
constexpr const char* FOLDERS[] = {"stream/addon/"};
bool GoodPath(const std::string& path) {
    for (const char* folder : FOLDERS) {
        if (path.rfind(folder, 0) != 0) continue;
        std::string name = path.substr(strlen(folder));
        size_t dot = name.find('.');
        if (name.rfind("maze_rim_", 0) != 0 || name.size() > 80 || dot == std::string::npos) return false;
        std::string end = name.substr(dot);
        return name.substr(0, dot).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos && end == ".zdr";
    }
    return false;
}

// Files that lie beside the plugin while VISE reads another folder go there. TRUE when some did: VISE has looked already, so
// they work from the next start.
bool BringOwnFiles() {
    const std::wstring own = ModFolder(), files = FilesFolder();
    if (maze::SameFolder(own, files)) return false;
    int moved = 0;
    bool good = true;
    for (const char* folder : FOLDERS) {
        std::wstring at(folder, folder + strlen(folder));
        for (wchar_t& c : at) if (c == L'/') c = L'\\';
        const int count = maze::BringFiles(own, files, at, L"maze_rim*");
        if (count < 0) good = false;
        else moved += count;
    }
    if (!good) Log("Files: not all could be moved to %s.", maze::Utf8(files).c_str());
    if (!moved) return false;
    Log("Files: %d moved to %s, where VISE reads them.", moved, maze::Utf8(files).c_str());
    maze::Tell("Maze Wheels: restart the game once", {"The mod moved its models and textures to where VISE reads them.", "They work after you restart the game."});
    return true;
}

// Once the player is in the world VISE has had its time.
void NoteNoVise() {
    if (GetModuleHandleA("vise_core.dll")) return;
    Log("VISE isn't in the game, so nothing brings the models in.");
    if (maze::FirstToSay("VISE")) maze::Tell("The Maze mods need VISE", {"VISE brings the models into the game, and it isn't running.", "Get it at github.com/letilav0/VISE/releases, then restart the game."});
}

// Before the game opens the files: those that an update couldn't replace while it ran.
void FinishUpdate() {
    for (const char* folder : FOLDERS) {
        std::wstring at = FilesFolder() + std::wstring(folder, folder + strlen(folder));
        WIN32_FIND_DATAW found;
        HANDLE search = FindFirstFileW((at + L"maze_rim_*.next").c_str(), &found);
        if (search == INVALID_HANDLE_VALUE) continue;
        do {
            std::wstring next = at + found.cFileName, target = next.substr(0, next.size() - 5);
            bool good = MoveFileExW(next.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
            Log("Update: %ls %s.", found.cFileName, good ? "is in place now" : "still can't be replaced");
        } while (FindNextFileW(search, &found));
        FindClose(search);
    }
}

// The list: a line for each file with its SHA-256, size and path.
bool ReadList(const std::vector<uint8_t>& data, std::vector<UpdateFile>* files) {
    std::string text(data.begin(), data.end());
    const std::wstring folder = FilesFolder();
    for (size_t at = 0; at < text.size();) {
        size_t end = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t space = line.find(' '), second = line.find(' ', space + 1);
        if (space != 64 || second == std::string::npos || line.substr(0, 64).find_first_not_of("0123456789abcdef") != std::string::npos) return false;
        UpdateFile file;
        file.sha256 = line.substr(0, 64);
        file.size = strtoul(line.c_str() + 65, nullptr, 10);
        file.name = line.substr(second + 1);
        if (!file.size || file.size > BIGGEST_FILE || !GoodPath(file.name) || files->size() >= MOST_FILES) return false;
        file.target = folder + std::wstring(file.name.begin(), file.name.end());
        files->push_back(std::move(file));
    }
    return !files->empty();
}

bool IsThere(const std::wstring& path, const UpdateFile& file, std::vector<uint8_t>* data) {
    WIN32_FILE_ATTRIBUTE_DATA about;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &about) || about.nFileSizeHigh || about.nFileSizeLow != file.size) return false;
    return ReadFileAt(path, data) && Sha256(*data) == file.sha256;
}

// Downloads one file and checks it. GitHub may turn down many downloads in a row for a while, so it gets three more tries.
bool Fetch(const wchar_t* host, const std::string& path, UpdateFile* file) {
    const size_t before = g_updateGot;
    for (int tries = 0; !WebGet(host, std::wstring(path.begin(), path.end()), BIGGEST_FILE, &file->data, &g_updateGot); tries++) { // plain ASCII
        g_updateGot = before;
        if (tries == 3) return false;
        for (int i = 0; i < (5 << tries * 2) && !g_updateStop; i++) Sleep(1000); // 5, 20 and 80 seconds
        if (g_updateStop) return false;
    }
    if (file->data.size() == file->size && _stricmp(Sha256(file->data).c_str(), file->sha256.c_str()) == 0) return true;
    Log("Update: %s isn't the file it should be. Nothing is changed.", file->name.c_str());
    return false;
}

bool LoadUpdate() {
    std::vector<UpdateFile> release = g_updateFiles, listed, changed;
    for (UpdateFile& file : release) if (!Fetch(L"github.com", DOWNLOAD_PATH + g_updateTag + "/" + file.name, &file)) return false;
    if (!ReadList(release[0].data, &listed)) return Log("Update: the list of files can't be read. Nothing is changed."), false;
    std::vector<uint8_t> data;
    size_t size = g_updateGot;
    for (UpdateFile& file : listed) {
        if (g_updateStop) return false;
        if (IsThere(file.target, file, &data)) continue; // what is the same already stays as it is
        size += file.size;
        changed.push_back(std::move(file));
    }
    Log("Update: %d of %d models changed, %.1f MB.", (int)changed.size(), (int)listed.size(), size / 1e6);
    ULARGE_INTEGER room;
    if (GetDiskFreeSpaceExW(FilesFolder().c_str(), &room, nullptr, nullptr) && room.QuadPart < (uint64_t)size + (200ull << 20)) return Log("Update: not enough room on the drive."), false;
    g_updateSize = size;
    bool good = true;
    for (const char* folder : FOLDERS) {
        std::wstring at = FilesFolder() + std::wstring(folder, folder + strlen(folder));
        for (size_t i = 0; i < at.size(); i++) if (at[i] == L'/') CreateDirectoryW(at.substr(0, i).c_str(), nullptr);
    }
    changed.push_back(release[1]); // the plugin last, so it never comes without the others
    for (UpdateFile& file : changed) {
        std::wstring fresh = file.target + L".new";
        if (g_updateStop) good = false;
        else if (&file == &changed.back()) good = WriteFileAt(fresh, file.data);
        else if (IsThere(fresh, file, &data)) g_updateGot += file.size; // from an update that was broken off
        else good = Fetch(L"raw.githubusercontent.com", FILES_PATH + g_updateTag + "/mods/" + file.name, &file) && WriteFileAt(fresh, file.data);
        file.data = {};
        if (!good) break;
    }
    good = good && !g_updateStop && InstallFiles(changed);
    if (!good && !g_updateStop) for (const UpdateFile& file : changed) DeleteFileW((file.target + L".new").c_str());
    return good;
}

// The thread keeps the plugin loaded until it ends, also when ViceHook reloads its plugins meanwhile.
DWORD WINAPI UpdateThread(void* load) {
    if (load) {
        bool good = LoadUpdate();
        Log(good ? "Update: %s is installed. It starts with the next game." : "Update: %s is not installed.", g_updateTag.c_str());
        g_update = good ? UPDATE_DONE : UPDATE_FAILED;
    } else {
        LookForUpdate();
    }
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&UpdateThread, &self);
    FreeLibraryAndExitThread(self, 0);
}

bool StartUpdateThread(bool load) {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)&UpdateThread, &self)) return false;
    HANDLE thread = CreateThread(nullptr, 0, UpdateThread, load ? self : nullptr, 0, nullptr);
    if (thread) CloseHandle(thread);
    else FreeLibrary(self);
    return thread != nullptr;
}

// Off when the player turned it off here, or said no to ViceHook's own check.
void StartUpdateCheck() {
    std::string ini = IniPath();
    char text[16];
    if (!GetPrivateProfileStringA("Updates", "CheckAtStart", "", text, sizeof(text), ini.c_str())) WritePrivateProfileStringA("Updates", "CheckAtStart", "1", ini.c_str());
    if (!GetPrivateProfileIntA("Updates", "CheckAtStart", 1, ini.c_str()) || updatesState() == 0) return Log("Update: the check is off.");
    StartUpdateThread(false);
}

// The three answers and their keys. Pad buttons come to the same handler. The handler runs on the script thread.
enum { ANSWER_YES, ANSWER_LATER, ANSWER_SKIP, ANSWER_COUNT };
constexpr int ANSWER_KEYS[ANSWER_COUNT][2] = {{VK_RETURN, VK_GAMEPAD_A}, {VK_BACK, VK_GAMEPAD_B}, {VK_DELETE, VK_GAMEPAD_X}};
constexpr uint32_t ANSWER_PAD = 0x1000 | 0x2000 | 0x4000; // XINPUT_GAMEPAD_A, B and X
constexpr uint64_t HOLD = 800;
bool g_keyDown[ANSWER_COUNT];

void OnKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUp) {
    maze::NoteKey(key, isUp);
    for (int i = 0; i < ANSWER_COUNT; i++) {
        if ((int)key == ANSWER_KEYS[i][0] || (int)key == ANSWER_KEYS[i][1]) g_keyDown[i] = !isUp;
    }
}

// The answer whose key was held long enough, or -1. A key that was already down when the question came doesn't count.
int HeldAnswer(uint64_t time, bool listening, float* progress) {
    static bool fresh[ANSWER_COUNT];
    static uint64_t since[ANSWER_COUNT];
    int answer = -1;
    *progress = 0;
    for (int i = 0; i < ANSWER_COUNT; i++) {
        if (!listening) fresh[i] = false;
        else if (!g_keyDown[i]) fresh[i] = true;
        if (!listening || !fresh[i] || !g_keyDown[i]) {
            since[i] = 0;
            continue;
        }
        if (!since[i]) since[i] = time;
        *progress = std::max(*progress, std::min(1.0f, (time - since[i]) / (float)HOLD));
        if (time - since[i] >= HOLD) answer = i;
    }
    return answer;
}

void DrawFitted(const char* text, float middle, float y, float size, float room, uint32_t colour, int font) {
    float width = getTextWidthFont(text, size, font);
    if (width > room) size *= room / width;
    drawTextFont(text, middle, y, size, colour, 1, font);
}

void DrawPanel(const char* title, const char* text, const char* keys, float progress) {
    float screen = WindowShape(), h = keys ? 0.135f : 0.1f, w = std::min(0.95f / screen, 0.95f) * (keys ? 1 : 0.62f), x = 0.5f - w / 2, y = 0.04f;
    drawRect(x, y, w, h, 0x1A0638EB);
    drawRect(x, y, w, 0.004f, 0xFF4FB4FF);
    DrawFitted(title, 0.5f, y + 0.018f, 0.03f, w * 0.94f, 0xFFFFFFFF, 2);
    DrawFitted(text, 0.5f, y + 0.058f, 0.021f, w * 0.94f, 0xE9DDF7FF, 0);
    if (keys) DrawFitted(keys, 0.5f, y + 0.097f, 0.018f, w * 0.94f, 0x62FFF2FF, 0);
    if (progress > 0) drawRect(x, y + h - 0.005f, w * std::min(progress, 1.0f), 0.005f, 0x62FFF2FF);
}

// Every frame once the player is in the world. TRUE while there is something on the screen.
bool ShowUpdate(uint64_t time) {
    constexpr uint64_t ASK_FOR = 40000, TELL_FOR = 9000;
    static int shown = UPDATE_NONE;
    static uint64_t start = 0;
    int state = g_update;
    if (state != shown) shown = state, start = time;
    if (state == UPDATE_NONE) return false;
    char title[96], text[128], keys[256];
    float progress = 0;
    if (state == UPDATE_OFFERED) {
        // Not while a menu has the keys.
        int answer = HeldAnswer(time, time - start > 500 && !inputOwnerTop(nullptr, 0), &progress);
        blockGameKey(VK_RETURN), blockGameKey(VK_BACK), blockGameKey(VK_DELETE);
        holdGamePad(g_module, nullptr, ANSWER_PAD);
        if (answer == ANSWER_YES) {
            g_updateGot = 0;
            g_updateSize = 0;
            g_update = UPDATE_LOADING;
            if (!StartUpdateThread(true)) g_update = UPDATE_FAILED;
            return true;
        }
        if (answer == ANSWER_SKIP) WritePrivateProfileStringA("Updates", "Skip", g_updateTag.c_str(), IniPath().c_str());
        if (answer >= 0 || time - start > ASK_FOR) {
            Log(answer == ANSWER_SKIP ? "Update: skipped." : "Update: not now.");
            g_update = UPDATE_NONE;
            return false;
        }
        bool playstation = getPadKind() == VH_PAD_PLAYSTATION;
        sprintf_s(title, ASK_TITLE, g_updateTag.c_str() + (g_updateTag[0] == 'v'));
        sprintf_s(text, ASK_TEXT, MOD_VERSION);
        sprintf_s(keys, ASK_KEYS, playstation ? "X" : "A", playstation ? "O" : "B", playstation ? "[]" : "X");
        DrawPanel(title, text, keys, progress);
        return true;
    }
    if (state != UPDATE_LOADING && time - start > TELL_FOR) {
        g_update = UPDATE_NONE;
        return false;
    }
    const char* format = state == UPDATE_LOADING ? LOADING_TITLE : state == UPDATE_DONE ? DONE_TITLE : FAILED_TITLE;
    snprintf(title, sizeof(title), format, g_updateTag.c_str() + (g_updateTag[0] == 'v'));
    size_t size = g_updateSize;
    if (state == UPDATE_LOADING && size) progress = (float)g_updateGot / size;
    DrawPanel(title, state == UPDATE_LOADING ? LOADING_TEXT : state == UPDATE_DONE ? DONE_TEXT : FAILED_TEXT, nullptr, progress);
    return true;
}

// Maze Speedworks and Maze Engines ask at the same place on the screen with the same keys, so they go first. Speedworks says when it
// is done. Maze Engines 1.0.0 doesn't, so its question gets the time it can take.
bool OurTurn(uint64_t time, uint64_t ready) {
    static uint64_t quiet;
    uint64_t wait = 5000;
    for (auto [file, name] : {std::pair{"MazeSpeedworks.asi", "MazeSpeedworksUpdating"}, std::pair{"MazeEngines.asi", "MazeEnginesUpdating"}}) {
        HMODULE module = FindMod(file);
        if (!module) continue;
        auto busy = (int (*)())GetProcAddress(module, name);
        if (busy && busy()) quiet = time;
        wait = std::max<uint64_t>(wait, busy ? 17000 : 75000);
    }
    return time - ready > wait && time - quiet > 1000;
}

// What the mod shows on the screen, every frame. TRUE while there is something.
bool Screen(uint64_t clock) {
    static uint64_t ready;
    static bool turn;
    static bool looked;
    if (looked && !turn && g_update == UPDATE_NONE && !maze::Noting()) return false;
    if (!PLAYER::PLAYER_PED_ID().valid() || CAM::IS_SCREEN_FADED_OUT() || DLC::GET_IS_LOADING_SCREEN_ACTIVE()) return ready = 0, false;
    if (!ready) ready = clock;
    if (!looked && clock - ready > 5000) looked = true, NoteNoVise();
    if (!turn && (g_update != UPDATE_NONE || maze::Noting())) turn = OurTurn(clock, ready);
    return turn && (ShowUpdate(clock) || maze::ShowNote(g_module, clock));
}
