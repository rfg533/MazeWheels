// Maze Wheels by maze179, a ViceHook plugin for GTA VI build 1.0.2.1.
//
// Adds rims of our own to the workshops, next to the game's. A rim is a part of the car, so it is bought, saved, painted
// and changed back like the game's own ones. The models are in mods\stream\addon and use the game's paint zones, so every
// rim colour of the workshop works on them.
//
// Each rim is a copy of one of the game's: its part, its model entry and its rows in the shop tables, with our ids. The
// copies go in while the game loads its own. A save only keeps part ids, and the game skips the ones it doesn't know.
//
// The shop structures, offsets and the way to add items and pages come from Engine n' Drivetrain Swaps by Tokochev23
// (MIT, see LICENSE.txt), by way of Maze Speedworks.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <winhttp.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <share.h>
#include <string>
#include <utility>
#include <vector>
#include "main.h"
#include "natives.h"
#include "Notes.h"
#include "Late.h"
#include "Runner.h"

#define MOD_VERSION "1.1.5"

namespace {

constexpr uint32_t HashName(const char* text) {
    uint32_t hash = 0;
    for (; *text; text++) {
        hash += (uint8_t)*text;
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    return hash + (hash << 15);
}


struct Rim {
    const char* key;
    const char* title;
    uint32_t part, item, modelEntry;
    uint64_t model;     // the name of the file in mods\stream\addon
    uint64_t hi, middle; // the same for the models the game shows up to 15 and 30 m away, 0 for a rim without them
    int price;
};
constexpr Rim RIMS[] = {
    {"lemon", "Main Squeeze", 0xA187B27C, 0x3731E25A, 0x90E88931, 0x13BECCE132F88566ull, 0x70748E30C11FE20Aull, 0x11C52FD4558D9AC0ull, 350},
    {"steelie", "Bare Minimum", 0x699EB8AA, 0xB7081E67, 0xA69148F5, 0x601183AAB2C7987Dull, 0x2D72434C9D1C6B82ull, 0x05A4905645491ACAull, 400},
    {"hubcap", "Meter's Running", 0x8ED6F99E, 0x41A1A74F, 0xC526101A, 0x42542DE5C494693Bull, 0x627227E19DC08E39ull, 0xB38F75548FC1C339ull, 600},
    {"workhorse", "Blue Collar", 0xB5105E52, 0x25584437, 0x907E4712, 0x56B38EA0C2D9DFF2ull, 0x9CD4A4E1F7097711ull, 0xCE97ABE827AEF0ABull, 900},
    {"bloc", "Bloc Party", 0x151FB53C, 0x270FE6BA, 0xBF94F9CE, 0x87D3C3C35647F1DCull, 0x28A2D3492CC83673ull, 0x8A99485BDBB9EB01ull, 1200},
    {"koala", "Koalaty Time", 0xD6B19DC3, 0x14F21D6E, 0xEDDBFF59, 0x60C229B2EF802294ull, 0xF3107D315E164C6Dull, 0x38326ED2DF112282ull, 2500},
    {"gravel", "Dirt Nap", 0xC1B33122, 0x1AD30AC6, 0xC2F649CE, 0xE88AF1A2D8258C73ull, 0xE0E7EE688D51B23Eull, 0xC7C9C16C77DDA4F9ull, 3200},
    {"dial", "Missed Calls", 0x4BE37B71, 0xB0A34FC5, 0xE8325B11, 0x341ED3D23A1429A6ull, 0xBFC8F4236F8D4F2Cull, 0xF76B9EC82494C2D3ull, 3600},
    {"tarmac", "Sideways Six", 0x8246BC1C, 0xFD2C177F, 0xB1466B60, 0xD87C4B845CB30C9Bull, 0xEA833292713554DDull, 0xBDE73A0603C540BDull, 3800},
    {"snowflake", "Special Snowflake", 0xE3DF521F, 0x6D97B379, 0x40B6B7F9, 0x62E8F6C2DE4DAA79ull, 0xBAEF495E34D4AB06ull, 0x4B6FCC9475960D74ull, 4000},
    {"monoblock", "No Speed Limit", 0x2BF740DA, 0x5FE17F76, 0x466DDFC7, 0x542F3CB8B8ED498Full, 0xB06586DD3499D9D9ull, 0x7C4A01CAC7FE556Dull, 4200},
    {"onestar", "One Star Review", 0x8DFECAA2, 0x5716DF92, 0x7B51A084, 0xAD96C9D5802B6B27ull, 0x78D46557022F3344ull, 0xC095D7D5DED68608ull, 4400},
    {"boulevard", "Midlife Crisis", 0xFF776CE1, 0xE3470F82, 0xD7736479, 0xAC07A178B3A7FFE9ull, 0x28B0CAC0E1BB498Eull, 0xA9DF80AEFBF75714ull, 4500},
    {"eights", "Crazy Eights", 0x15C99976, 0x5CD9671F, 0xB97E4E6A, 0x2E6F3A6C861C2E1Aull, 0x16AEE97C2113D48Full, 0xB8B7A360CA1FA003ull, 4600},
    {"petal", "Petal to the Metal", 0xA66B7386, 0xADF2545E, 0x95ED6395, 0x3EF851012F306A14ull, 0x9469E9E0E3CD4315ull, 0x2982DBD128C035EEull, 4800},
    {"compass", "Moral Compass", 0x06CFD189, 0x0A74DBB9, 0x1AFD0FBD, 0x50AAC717EC8E7078ull, 0xF091AA5E1775DADFull, 0xCA995EA73E6B636Full, 5000},
    {"five", "High Five", 0xEB6551ED, 0x2B3109C7, 0x05C1EF6A, 0x9167541759695434ull, 0x15301D603B016081ull, 0x51B64088FA1D9BBCull, 5200},
    {"wire", "Wired and Tired", 0xC326DC51, 0xD0295C52, 0xBF93269E, 0xEA5317F5C9950027ull, 0x7452C7B513C15E9Dull, 0x36298E71F806CB73ull, 5500},
    {"bear", "Unbearable", 0x731F5B9C, 0x1C2771F2, 0xB628C267, 0xDB955E5F61C86EE7ull, 0x609A2D5F571BD939ull, 0x88AA5725D1AE4F9Full, 5900},
    {"dune", "Son of a Beach", 0xE5A6497E, 0x53C7DA1B, 0x76541247, 0xDBFDF1C6544826DDull, 0xB545E513F5B076B2ull, 0x1C997ECC793A6F35ull, 6000},
    {"twist", "Plot Twist", 0x1264C3A6, 0x928FE635, 0xA9F2FFF4, 0x85F6A5EE1C94CC72ull, 0x103D7A58B2621726ull, 0x4C655EBF23CA2545ull, 6200},
    {"groupb", "Group Therapy", 0x73665762, 0x5D9A4870, 0x51DC824D, 0x3A343B3603186678ull, 0x8C8A19F2FDAC1CADull, 0x36F4A48FFDACBB15ull, 6400},
    {"monarch", "Royal Pain", 0xAC853749, 0xF2C75003, 0x62307B69, 0xE51483527A90B181ull, 0x308662DF0F50C191ull, 0x8B81E838BEEA9F48ull, 6500},
    {"memphis", "Insert Coin", 0xB68A954A, 0x23D5E4CD, 0x94305CC4, 0x0872BE41F4084F09ull, 0xADDC18C1F87B5633ull, 0xCE2A3BC0BD41378Dull, 6600},
    {"vinyl", "Broken Record", 0xB65A4981, 0xDD3041A7, 0xD1B6D67A, 0xB00D6C4B3EAAE07Cull, 0x9B7A2BF0AD814807ull, 0xEB9DEA994539DAA0ull, 6800},
    {"hearts", "Cardiac Arrest", 0xD6D169C9, 0xEA93D66F, 0x5A21AC93, 0xD6DB63F89F78520Aull, 0x9A271E523D8F068Aull, 0x13FB166F00473391ull, 6900},
    {"deco", "Art Dealer", 0x95EA817E, 0x4A524706, 0x34F85758, 0xCCE85209AFC99ACAull, 0x2CEB574646E5753Dull, 0xF1185B5399BCBEC6ull, 7000},
    {"palm", "Shady Business", 0x76B7A3AD, 0xF2EC31EE, 0x6BC12D59, 0x8F42D7754AB8EF00ull, 0x9024F57A2B226262ull, 0xF3EE748444932C9Cull, 7200},
    {"leaf", "High Roller", 0x481C45AD, 0xA5BCDA3A, 0x74652588, 0x1AB24918F480727Eull, 0x2E66CC08116A7243ull, 0x913BC4DC03756500ull, 7400},
    {"vicemesh", "Mesh Around", 0x875D2FDB, 0x50C4EC90, 0x3C00C5AC, 0x2F3A9FE68B4EC24Dull, 0x0FEA8507E7129C0Dull, 0x63A252F7F7FEB7EBull, 7500},
    {"thunder", "Shock Therapy", 0xB9840380, 0xCF73DB77, 0x772A62BD, 0x5890BB45649DF5BDull, 0x1DC0D7B94679C5D8ull, 0xF5E94F03D47E3A15ull, 7700},
    {"flamingo", "Pink Slip", 0x1B61F3FC, 0x061D9571, 0x2374BBB0, 0x83303E95EE2A79C7ull, 0x818F957C9B475D2Eull, 0xAB4742263BCC7D37ull, 7800},
    {"cyclone", "Spin Doctor", 0x25987875, 0x9D53785B, 0xB1C21D68, 0x6CDB53309617428Aull, 0x741CC0B395DDD1C2ull, 0x987C3B898C85FE24ull, 8000},
    {"sunset", "Sunburn", 0x951122F5, 0xD298D1EE, 0xC1EDA470, 0xBE211712D66E8176ull, 0xECB113AF64916A14ull, 0x2FB85180B3679421ull, 8200},
    {"volt", "Range Anxiety", 0xBAC3115C, 0xCEDBE6C4, 0x9D857D1A, 0x5604BD4AAFFB06DDull, 0xDD2274997CCBC78Aull, 0x9B1B3266C5E96FBDull, 8500},
    {"shatter", "Seven Years Bad Luck", 0xB1FB56F6, 0x7F59FDF2, 0xC9DD2CFA, 0x62C04B0C5401238Dull, 0xED793BCFDB2F9C85ull, 0x047945A3FEE865FAull, 8800},
    {"hive", "Buzzkill", 0x289FDBD7, 0x764D1707, 0x560C000B, 0xA8C45BB5B110C78Bull, 0x35195207B53690D9ull, 0x038FAC250BA1BB3Eull, 9000},
    {"baller", "Ten Plus Tax", 0xEA3A86E9, 0xA87DC6CB, 0xE2D4CA38, 0xE4C3B62E7B9049E8ull, 0x58A22E7ECA7473B7ull, 0x3DCFFEAB705D6D39ull, 9500},
    {"labyrinth", "A-Maze-Ing", 0xEB223E3B, 0xBE987990, 0xEE243ACA, 0x08637CEA336883B9ull, 0xFDDDF301F6A75E28ull, 0x653F43B6781E761Cull, 10000},
    {"oldmoney", "Old Money", 0xEF61A46F, 0xB4429017, 0x4085C792, 0x097BCBFD7993EEC6ull, 0x77F73B5BDD9E5CCAull, 0x766DB1ACA5FC4455ull, 11000},
    {"vector", "Carbon Footprint", 0xE93C44D3, 0xB76E2878, 0x67FC8C3A, 0x264B1CBC833B11F7ull, 0xCDF7DA96D2661E89ull, 0xF6FAC70C1D18D59Dull, 12000},
    {"dragon", "Drag On", 0x5071CCC1, 0x4FD9857A, 0x3E5509BE, 0xB426F75FF1E3C07Bull, 0x30D37374DE782877ull, 0xF377B74A02596D69ull, 13500},
    {"dollar", "Dirty Money", 0xC4156003, 0x1CD19D3E, 0xA5F9434A, 0x76529ABD00472EA3ull, 0x0DED45A3CDAEDC1Dull, 0x352FFF91DB8DA5E7ull, 15000},
};
constexpr int SELL_PERCENT = 8; // like the rims of the game
constexpr int RIM_COUNT = (int)std::size(RIMS);
constexpr int SET_COUNT = (int)std::count_if(std::begin(RIMS), std::end(RIMS), [](const Rim& rim) { return rim.hi != 0; });

// rim_muscle_005: its colours are the ones most rims of the game have.
constexpr uint32_t DONOR_PART = 0x73C57F61, DONOR_ITEM = 0xBE651661, DONOR_ENTRY = 0xC110EC1C;
constexpr uint64_t DONOR_MODEL = 0x0B742DEE9F158D45ull, DONOR_HI = 0x1F96D0A188186B85ull;

constexpr uint32_t RIM_SLOT = 0x5FBD8E4D;
constexpr uint32_t RIMS_MENU = 0x8B728E2F; // the workshop's menu with a page for each style of rims
constexpr uint32_t PAGE_OF_PARTS = 0xF797A3D8;
constexpr uint32_t OWN_PAGE = HashName("maze_wheels_page"), OWN_GROUP = HashName("maze_wheels_group");
constexpr uint64_t WORKSHOP_BIT = 1ull << 11;
constexpr uint32_t DOLLARS = 0x7C407083;
constexpr uint32_t GAME_BUILD = 1794606036; // PE timestamp of 1.0.2.1

constexpr uintptr_t RVA_ADD_PART = 0xA79280;
constexpr uintptr_t RVA_ADD_MODEL_ENTRY = 0x32DBED0;
constexpr uintptr_t RVA_ADD_MODEL_SET = 0x32D3670;
constexpr uintptr_t RVA_MODEL_SETS = 0x9A631E8;
constexpr uintptr_t RVA_MODEL_FILES = 0x764AA10 + 2 * 8; // the game's store of drawables
constexpr uintptr_t RVA_MODEL_ENTRIES = 0x93F35B0;
constexpr uintptr_t RVA_PARTS_IN_GROUP = 0x4AAF800;
constexpr uintptr_t RVA_UNLOCK_ITEMS = 0x1DF7560;
constexpr uintptr_t RVA_UNLOCK_SET = 0xA922F90;
constexpr uintptr_t UNLOCK_SET_LOCK = 0x28;
constexpr uintptr_t RVA_FIND_UNLOCK = 0x93E950;
constexpr uintptr_t RVA_ADD_UNLOCK = 0x2B24F80; // the caller holds the lock
constexpr uintptr_t RVA_LOCK = 0x4B40;
constexpr uintptr_t RVA_UNLOCK = 0x4D9DAB0;
constexpr uintptr_t RVA_SHOP_PAGES = 0xABB8E50;
constexpr uintptr_t RVA_COST_DATABASE = 0xABB9AA8;
constexpr uintptr_t RVA_ITEM_DATABASE = 0xABB75A0;
constexpr uintptr_t RVA_STOCK_DATABASE = 0xABB81F8;
constexpr uintptr_t RVA_PART_CATALOGUE = 0xAB83EB8;
constexpr uintptr_t RVA_CATALOGUE_BASE = 0xAB83EC0;
constexpr uintptr_t RVA_MODEL_CATALOGUE = 0xA922F20;
constexpr uintptr_t RVA_FILL_TILE = 0x35E4850;    // works out what the picture of a shop tile is
constexpr uintptr_t RVA_MAKE_TEXTURE = 0x34BEB0;
constexpr uintptr_t RVA_FIRST_VIEW = 0xA943AA8;   // the tiles name a texture by its place after this one

struct PartDefinition {
    void* methods;
    uint32_t id;
    uint32_t slot;
    uint32_t item;
    uint8_t unknown14[0x2C];
    uint64_t shops; // one bit for each kind of shop that sells it
};
static_assert(offsetof(PartDefinition, shops) == 0x40);

struct CatalogueEntry {
    uint8_t unknown0[0x10];
    uint8_t* definition;
    uint8_t unknown18[8];
    uint32_t id;
};

struct Catalogue {
    uint8_t unknown[0x14];
    uint32_t count;
    uint32_t* offsets; // sorted by id
};

template <typename T>
struct List {
    uint32_t capacity;
    uint32_t count;
    T* items;
};

struct ItemText {
    uint32_t type;
    uint32_t* labels;
    uint16_t count;
};
struct ShopItem {
    uint32_t id;
    uint8_t unknown4[0xC];
    ItemText* texts;
    uint16_t textCount;
    uint8_t unknown1A[0x16];
};
struct Money {
    uint32_t currency;
    int amount;
};
struct Cost {
    uint8_t unknown0[0x10];
    Money* prices;
    uint16_t priceCount;
    uint8_t unknown1A[0x16];
};
struct ItemCosts {
    uint32_t id;
    uint8_t unknown4[0x14];
    Cost* costs;
    uint16_t costCount;
};
struct ItemKind {
    uint32_t id;
    uint8_t unknown4[4];
    void* category;
    uint32_t sameId;
    uint32_t categoryId;
    uint8_t unknown18[0x50];
};
struct ItemContent {
    uint32_t item;
    uint8_t unknown4[0x2C];
};
struct ItemBundle {
    uint32_t id;
    uint8_t unknown4[0x1C];
    ItemContent* contents;
    uint16_t contentCount;
    uint8_t unknown2A[0x16];
};
static_assert(sizeof(ShopItem) == 0x30 && sizeof(Cost) == 0x30 && sizeof(ItemCosts) == 0x28 && sizeof(ItemKind) == 0x68 &&
              sizeof(ItemBundle) == 0x40 && sizeof(ItemContent) == 0x30);

struct TableRows {
    uint32_t* data;
    uint16_t count;
    uint16_t capacity;
};
struct ShopTable {
    uintptr_t database;
    size_t offset;
    size_t rowSize;
};
enum { KINDS, NAMES, BUNDLES, COSTS, SELLS = 5, TABLE_COUNT };
constexpr ShopTable SHOP_TABLES[TABLE_COUNT] = {
    {RVA_ITEM_DATABASE, 0x58, 0x68}, {RVA_ITEM_DATABASE, 0x110, 0x30}, {RVA_COST_DATABASE, 0x18, 0x40},
    {RVA_COST_DATABASE, 0x30, 0x28}, {RVA_COST_DATABASE, 0x90, 0x20}, {RVA_COST_DATABASE, 0x60, 0x28},
};
struct Stock {
    uint32_t shop;
    uint8_t unknown4[0x2C];
    TableRows items;
    uint8_t unknown40[0x30];
};
static_assert(sizeof(Stock) == 0x70);
constexpr size_t STOCK_ROW_SIZE = 0x18;
struct StockDatabase {
    uint8_t unknown[0x18];
    Stock* stocks;
    uint16_t count;
};

struct ShopPageItem {
    uint32_t item;
    uint32_t unknown4[5];
};
struct ShopPage {
    uint32_t id;
    uint32_t type;
    uint32_t flags;
    uint32_t text; // the label below the title, or the slot of a page that shows a group
    uint8_t unknown10[8];
    ShopPage** pages;
    uint16_t pageCount;
    uint16_t pageCapacity;
    ShopPageItem* items;
    uint16_t itemCount;
    uint16_t itemCapacity;
};
struct ShopLayout {
    uint32_t id;
    ShopPage** pages;
    uint16_t pageCount;
    uint8_t unknown12[0x16];
};
struct ShopPages {
    uint8_t unknown[0x10];
    ShopLayout* layouts;
    uint16_t count;
};
static_assert(sizeof(ShopLayout) == 0x28);

struct PartGroup {
    const uint32_t* parts;
    uint32_t count;
    uint32_t partSize;
};


// The same, with the fields only this mod needs.
struct RimDefinition : PartDefinition {
    List<uint32_t>& Elements() { return *(List<uint32_t>*)((uint8_t*)this + 0x20); }
};
struct ModelEntryDefinition {
    void* methods;
    uint32_t id;
    uint8_t unknownC[0x14];
    uint64_t model;
    uint8_t unknown28[8];
};
static_assert(sizeof(PartDefinition) == 0x48 && offsetof(ModelEntryDefinition, model) == 0x20 && sizeof(ModelEntryDefinition) == 0x30);
// Which models belong to one name, from near to far, and how big they are.
struct ModelSetDefinition {
    void* methods;
    uint64_t model;
    uint8_t unknown10[8];
    uint8_t* names; // an object of the game: its methods, then the list
    uint8_t unknown20[0x30];
    float low[4], high[4];
    uint8_t unknown70[0x40];
};
static_assert(offsetof(ModelSetDefinition, names) == 0x18 && offsetof(ModelSetDefinition, low) == 0x50 && sizeof(ModelSetDefinition) == 0xB0);
struct Added {
    uint8_t unknown0[0x1A];
    bool isNew;
    uint8_t unknown1B[5];
    uint32_t id;
};

using AddPartFn = Added* (*)(PartDefinition* definition);
using AddModelEntryFn = Added* (*)(ModelEntryDefinition* definition);
using AddModelSetFn = Added* (*)(ModelSetDefinition* definition);
using UnlockItemsFn = uintptr_t (*)(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d);
using PartsInGroupFn = void* (*)(PartGroup* out, uint32_t group);

HMODULE g_module = nullptr;
uint8_t* g_game = nullptr;
size_t g_gameSize = 0;
bool g_ready = false, g_started = false, g_quietTry = false;
std::atomic<bool> g_failed{false}, g_stopTrying{false}, g_inTime{false};
std::vector<int> g_hookIds;
std::mutex g_startLock;
AddPartFn g_origAddPart = nullptr;
AddModelEntryFn g_origAddModelEntry = nullptr;
AddModelSetFn g_origAddModelSet = nullptr;
UnlockItemsFn g_origUnlockItems = nullptr;
PartsInGroupFn g_origPartsInGroup = nullptr;
using FillTileFn = void (*)(const uint8_t* tile, uint32_t* out);
FillTileFn g_origFillTile = nullptr;
uint8_t* (*g_findUnlock)(void* set, uint32_t id) = nullptr;
uint8_t* (*g_addUnlock)(void* set, uint32_t id) = nullptr;
void (*g_lock)(void* lock) = nullptr;
void (*g_unlock)(void* lock) = nullptr;

int g_price[RIM_COUNT];
uint32_t g_parts[RIM_COUNT];            // what our page lists
PartDefinition* g_definitions[RIM_COUNT] = {}; // the copies the game keeps
std::vector<uint32_t> g_rimItems;       // the shop items of the game's own rims
uint64_t g_rimShops = 0;                // the kinds of shops that sell any rim
std::atomic<int> g_partsAdded{0}, g_entriesAdded{0}, g_setsAdded{0}, g_pageAsked{0};

std::string PathNextToPlugin(const char* extension) {
    char path[MAX_PATH] = {};
    GetModuleFileNameA(g_module, path, MAX_PATH);
    std::string result(path);
    result.replace(result.find_last_of('.'), std::string::npos, extension);
    return result;
}

void LogLine(const char* mode, const char* fmt, ...) {
    FILE* f = nullptr;
    if (fopen_s(&f, PathNextToPlugin(".log").c_str(), mode) != 0 || !f) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fclose(f);
}


template <typename T>
T* CopyArray(const T* items, size_t count) {
    T* copy = new T[count ? count : 1];
    std::copy(items, items + count, copy);
    return copy;
}


CatalogueEntry* FindEntry(uintptr_t rva, uint32_t id) {
    auto* catalogue = *(Catalogue**)(g_game + rva);
    auto* base = *(uint8_t**)(g_game + RVA_CATALOGUE_BASE);
    if (!catalogue || !base || !catalogue->offsets) return nullptr;
    uint32_t low = 0, high = catalogue->count;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        uint32_t offset = catalogue->offsets[middle];
        if (!offset) return nullptr;
        auto* entry = (CatalogueEntry*)(base + offset);
        if (entry->id == id) return entry;
        if (entry->id < id) low = middle + 1;
        else high = middle;
    }
    return nullptr;
}


// ---- Our rims in the game's catalogues ----

void AddOwnEntries(const ModelEntryDefinition* definition) {
    for (const Rim& rim : RIMS) {
        // Never freed, the game keeps using it even after the plugin is reloaded.
        auto* own = new ModelEntryDefinition(*definition);
        own->id = rim.modelEntry;
        own->model = rim.model;
        if (Added* added = g_origAddModelEntry(own)) added->isNew = true, g_entriesAdded++;
    }
}

// The game calls this for each model entry while it loads. Ours go in right after the one they're copied from.
Added* AddModelEntryHook(ModelEntryDefinition* definition) {
    Added* entry = g_origAddModelEntry(definition);
    if (definition && definition->id == DONOR_ENTRY && definition->model == DONOR_MODEL && !maze::LATE_TEST && !g_entriesAdded) AddOwnEntries(definition);
    return entry;
}

void AddOwnParts(const PartDefinition* definition) {
    for (int i = 0; i < RIM_COUNT; i++) {
        auto* own = new PartDefinition(*definition);
        own->id = RIMS[i].part;
        own->item = RIMS[i].item;
        auto& elements = ((RimDefinition*)own)->Elements();
        elements.items = new uint32_t[1]{RIMS[i].modelEntry};
        elements.count = elements.capacity = 1;
        g_definitions[i] = own;
        if (Added* added = g_origAddPart(own)) added->isNew = true, g_partsAdded++;
    }
}

Added* AddPartHook(PartDefinition* definition) {
    Added* part = g_origAddPart(definition);
    if (!definition || definition->slot != RIM_SLOT) return part;
    if (definition->item) g_rimItems.push_back(definition->item);
    g_rimShops |= definition->shops;
    if (definition->id == DONOR_PART && !maze::LATE_TEST && !g_partsAdded) AddOwnParts(definition);
    return part;
}

// A copy of the donor's set with our three models. FALSE when the donor's doesn't look as expected.
bool MakeModelSet(const ModelSetDefinition& donor, const Rim& rim, ModelSetDefinition** out) {
    __try {
        if (!donor.names) return false;
        auto* list = (List<uint64_t>*)(donor.names + 8);
        if (list->count != 3 || !list->items || list->items[2] != DONOR_MODEL || list->items[0] != DONOR_HI) return false;
        // Never freed, like the rest.
        auto* names = (uint8_t*)calloc(1, 0x20);
        auto* models = (uint64_t*)calloc(3, sizeof(uint64_t));
        auto* own = (ModelSetDefinition*)_aligned_malloc(sizeof(ModelSetDefinition), 16);
        if (!names || !models || !own) return false;
        memcpy(names, donor.names, 0x18);
        models[0] = rim.hi, models[1] = rim.middle, models[2] = rim.model;
        ((List<uint64_t>*)(names + 8))->items = models;
        memcpy(own, &donor, sizeof(donor));
        own->model = rim.model;
        own->names = names;
        const float low[] = {-0.285f, -0.505f, -0.505f}, high[] = {0.255f, 0.505f, 0.505f};
        memcpy(own->low, low, sizeof(low));
        memcpy(own->high, high, sizeof(high));
        *out = own;
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

uint32_t SetsInGame() {
    auto* sets = *(Catalogue**)(g_game + RVA_MODEL_SETS);
    return sets ? sets->count : 0;
}

void AddOwnSets(const ModelSetDefinition* definition) {
    for (const Rim& rim : RIMS) {
        ModelSetDefinition* own = nullptr;
        if (!rim.hi) continue;
        if (!MakeModelSet(*definition, rim, &own)) {
            LogLine("a", "The game's set of models isn't the one we know, so the rims can't be shown.");
            break;
        }
        const uint32_t before = SetsInGame();
        g_origAddModelSet(own);
        g_setsAdded += SetsInGame() - before;
    }
}

// Without its set the game shows no model at all. The game's function gives nothing back, so they're counted.
Added* AddModelSetHook(ModelSetDefinition* definition) {
    Added* set = g_origAddModelSet(definition);
    if (definition && definition->model == DONOR_MODEL && !maze::LATE_TEST && !g_setsAdded) AddOwnSets(definition);
    return set;
}

// The same after the game has read its parts: first the sets, then the entries that need them, then the parts. TRUE when all are there.
bool g_late = false;
bool AddLate() {
    if (g_partsAdded == RIM_COUNT && g_entriesAdded == RIM_COUNT) return true;
    const maze::Late late(g_game);
    if (g_partsAdded || g_late || !late.Known()) return false;
    for (uintptr_t rva : {RVA_MODEL_SETS, RVA_MODEL_ENTRIES, RVA_PART_CATALOGUE, RVA_MODEL_CATALOGUE}) if (!late.Loaded(rva)) return false;
    auto* set = (ModelSetDefinition*)late.Definition<uint64_t>(RVA_MODEL_SETS, DONOR_MODEL);
    auto* entry = (ModelEntryDefinition*)late.Definition<uint32_t>(RVA_MODEL_ENTRIES, DONOR_ENTRY);
    auto* part = (PartDefinition*)late.Definition<uint32_t>(RVA_PART_CATALOGUE, DONOR_PART);
    if (!set || set->model != DONOR_MODEL || !entry || entry->id != DONOR_ENTRY || entry->model != DONOR_MODEL || !part || part->id != DONOR_PART || part->slot != RIM_SLOT) return false;
    const maze::LateCatalogue* all = late.At(RVA_PART_CATALOGUE);
    g_rimItems.clear(), g_rimShops = 0;
    for (uint32_t i = 0; i < all->count; i++) {
        auto* game = all->offsets[i] ? *(PartDefinition**)(late.Base() + all->offsets[i] + 0x10) : nullptr;
        if (!game || game->slot != RIM_SLOT) continue;
        if (game->item) g_rimItems.push_back(game->item);
        g_rimShops |= game->shops;
    }
    if (!late.MakeRoom(RVA_MODEL_SETS, RIM_COUNT) || !late.MakeRoom(RVA_MODEL_ENTRIES, RIM_COUNT) || !late.MakeRoom(RVA_PART_CATALOGUE, RIM_COUNT)) return false;
    g_late = true;
    if (!g_setsAdded) AddOwnSets(set);
    if (!late.Finish<uint64_t>(RVA_MODEL_SETS)) return false;
    if (!g_entriesAdded) AddOwnEntries(entry);
    if (!late.Finish<uint32_t>(RVA_MODEL_ENTRIES)) return false;
    AddOwnParts(part);
    return late.Finish<uint32_t>(RVA_PART_CATALOGUE) && g_partsAdded == RIM_COUNT && g_entriesAdded == RIM_COUNT;
}

void* PartsInGroupHook(PartGroup* out, uint32_t group) {
    if (group != OWN_GROUP) return g_origPartsInGroup(out, group);
    g_pageAsked++;
    *out = {g_parts, (uint32_t)RIM_COUNT, sizeof(uint32_t)};
    return out;
}

// Changes when the game loads more models or loads them again.
uint64_t LoadedModels() {
    auto* models = *(Catalogue**)(g_game + RVA_MODEL_CATALOGUE);
    auto* parts = *(Catalogue**)(g_game + RVA_PART_CATALOGUE);
    if (!models || !models->offsets || !parts) return 0;
    uint64_t loaded = std::count_if(models->offsets, models->offsets + models->count, [](uint32_t offset) { return offset != 0; });
    return loaded ^ ((uint64_t)models << 12) ^ ((uint64_t)parts << 24);
}


// A car's kits hold groups of parts, and a workshop only offers what is in one of them. Ours join every group with rims,
// so each car that can have other rims can have these. Cars share the groups' definitions.
void AddToGroups(const List<CatalogueEntry*>& groups, std::vector<uint8_t*>* found) {
    for (uint32_t i = 0; groups.items && i < groups.count; i++) {
        uint8_t* definition = groups.items[i] ? groups.items[i]->definition : nullptr;
        if (!definition || std::find(found->begin(), found->end(), definition) != found->end()) continue;
        const auto& slots = *(List<uint32_t>*)(definition + 0x10);
        if (!slots.items || std::find(slots.items, slots.items + slots.count, RIM_SLOT) == slots.items + slots.count) continue;
        found->push_back(definition);
    }
}

bool OpenRims() {
    static uint64_t seen = 0;
    static bool done = false;
    uint64_t now = LoadedModels();
    if (done && now == seen) return true;
    for (const Rim& rim : RIMS) {
        if (!FindEntry(RVA_PART_CATALOGUE, rim.part) || !FindEntry(RVA_MODEL_ENTRIES, rim.modelEntry)) return false;
    }
    for (PartDefinition* definition : g_definitions) {
        if (definition) definition->shops |= g_rimShops | WORKSHOP_BIT;
    }
    std::vector<uint8_t*> groups;
    auto* catalogue = *(Catalogue**)(g_game + RVA_MODEL_CATALOGUE);
    auto* base = *(uint8_t**)(g_game + RVA_CATALOGUE_BASE);
    if (!catalogue || !base || !catalogue->offsets) return false;
    for (uint32_t i = 0; i < catalogue->count; i++) {
        if (!catalogue->offsets[i]) continue;
        uint8_t* model = base + catalogue->offsets[i];
        auto& kits = *(List<uint8_t*>*)(model + 0x48);
        for (uint32_t j = 0; kits.items && j < kits.count; j++) {
            if (kits.items[j]) AddToGroups(*(List<CatalogueEntry*>*)(kits.items[j] + 0x28), &groups);
        }
        AddToGroups(*(List<CatalogueEntry*>*)(model + 0x58), &groups);
    }
    if (groups.empty()) return false;
    int extended = 0;
    for (uint8_t* definition : groups) {
        auto& parts = *(List<uint32_t>*)(definition + 0x20);
        if (!parts.items || !parts.count || std::find(parts.items, parts.items + parts.count, RIMS[0].part) != parts.items + parts.count) continue;
        auto* items = new uint32_t[parts.count + RIM_COUNT]; // the old list is never freed, the game may be reading it
        uint32_t* end = std::copy(parts.items, parts.items + parts.count, items);
        for (const Rim& rim : RIMS) *end++ = rim.part;
        parts.items = items;
        parts.count = parts.capacity = parts.count + RIM_COUNT;
        extended++;
    }
    LogLine("a", "Groups of rims on the cars: %d, ours added to %d. Shops 0x%llX.", (int)groups.size(), extended, (unsigned long long)g_rimShops);
    seen = now;
    return done = true;
}

// ---- Shop items ----

TableRows* RowsOf(const ShopTable& table) {
    auto* database = *(uint8_t**)(g_game + table.database);
    auto* rows = database ? (TableRows*)(database + table.offset) : nullptr;
    return rows && rows->data ? rows : nullptr;
}

uint32_t* FindIn(const TableRows& rows, size_t rowSize, uint32_t id) {
    size_t length = rowSize / sizeof(uint32_t);
    size_t low = 0, high = rows.count;
    while (low < high) {
        size_t middle = (low + high) / 2;
        uint32_t* row = rows.data + middle * length;
        if (*row == id) return row;
        if (*row < id) low = middle + 1;
        else high = middle;
    }
    return nullptr;
}

template <typename Row>
Row* FindRow(int table, uint32_t id) {
    TableRows* rows = RowsOf(SHOP_TABLES[table]);
    return rows ? (Row*)FindIn(*rows, SHOP_TABLES[table].rowSize, id) : nullptr;
}


bool Has(const std::vector<uint32_t>& items, uint32_t item) { return std::find(items.begin(), items.end(), item) != items.end(); }

// Gives each of our items that isn't there yet a copy of the row ORIGINAL has. Returns the items that got one.
std::vector<uint32_t> AddRows(TableRows* rows, size_t rowSize, uint32_t originalItem) {
    std::vector<uint32_t> items;
    if (!rows->data) return items;
    const size_t length = rowSize / sizeof(uint32_t);
    const uint32_t* original = FindIn(*rows, rowSize, originalItem);
    if (!original) return items;
    std::map<uint32_t, std::vector<uint32_t>> added;
    for (const Rim& rim : RIMS) {
        if (FindIn(*rows, rowSize, rim.item)) continue;
        std::vector<uint32_t> row(original, original + length);
        std::replace(row.begin(), row.end(), originalItem, rim.item);
        std::replace(row.begin(), row.end(), DONOR_PART, rim.part);
        for (size_t i = 0; i + 1 < length; i++) { // the model the shop shows
            if (row[i] != (uint32_t)DONOR_MODEL || row[i + 1] != (uint32_t)(DONOR_MODEL >> 32)) continue;
            row[i] = (uint32_t)rim.model;
            row[i + 1] = (uint32_t)(rim.model >> 32);
        }
        added[row[0]] = row;
        items.push_back(rim.item);
    }
    if (added.empty()) return items;
    const size_t count = rows->count + added.size();
    if (count > 0xFFFF) {
        LogLine("a", "A shop table is full (%u rows).", (unsigned)rows->count);
        return {};
    }
    auto* data = new uint32_t[count * length];
    uint32_t* end = data;
    auto next = added.begin();
    for (size_t i = 0; i <= rows->count; i++) {
        const uint32_t* row = rows->data + i * length;
        for (; next != added.end() && (i == rows->count || next->first < *row); next++) end = std::copy(next->second.begin(), next->second.end(), end);
        if (i < rows->count) end = std::copy(row, row + length, end);
    }
    // The old rows are never freed. The game may still be reading them.
    rows->data = data;
    rows->count = rows->capacity = (uint16_t)count;
    return items;
}

bool ItemsMissing() {
    for (const ShopTable& table : SHOP_TABLES) {
        const TableRows* rows = RowsOf(table);
        if (rows && FindIn(*rows, table.rowSize, DONOR_ITEM) && !FindIn(*rows, table.rowSize, RIMS[RIM_COUNT - 1].item)) return true;
    }
    return false;
}

// Another mod can rebuild a table after we filled it, so this runs again later and only adds what is missing.
void AddItems(const char* when) {
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    if (!ItemsMissing()) return;
    std::vector<uint32_t> added[TABLE_COUNT];
    for (int i = 0; i < TABLE_COUNT; i++) {
        if (TableRows* rows = RowsOf(SHOP_TABLES[i])) added[i] = AddRows(rows, SHOP_TABLES[i].rowSize, DONOR_ITEM);
    }
    // Every shop that has a rim of the game gets ours too.
    size_t shops = 0;
    if (auto* database = *(StockDatabase**)(g_game + RVA_STOCK_DATABASE)) {
        for (uint16_t i = 0; database->stocks && i < database->count; i++) {
            TableRows& rows = database->stocks[i].items;
            if (!rows.data) continue;
            uint32_t like = FindIn(rows, STOCK_ROW_SIZE, DONOR_ITEM) ? DONOR_ITEM : 0;
            for (size_t j = 0; !like && j < g_rimItems.size(); j++) {
                if (FindIn(rows, STOCK_ROW_SIZE, g_rimItems[j])) like = g_rimItems[j];
            }
            if (like && !AddRows(&rows, STOCK_ROW_SIZE, like).empty()) shops++;
        }
    }
    for (int i = 0; i < RIM_COUNT; i++) {
        const Rim& rim = RIMS[i];
        if (auto* item = Has(added[NAMES], rim.item) ? FindRow<ShopItem>(NAMES, rim.item) : nullptr) {
            item->texts = CopyArray(item->texts, item->textCount);
            for (uint16_t j = 0; j < item->textCount; j++) {
                ItemText& text = item->texts[j];
                if (!text.count) continue;
                text.labels = CopyArray(text.labels, text.count);
                text.labels[0] = rim.item; // its own id is the label of its name
            }
        }
        if (auto* bundle = Has(added[BUNDLES], rim.item) ? FindRow<ItemBundle>(BUNDLES, rim.item) : nullptr) {
            bundle->contents = CopyArray(bundle->contents, bundle->contentCount);
            for (uint16_t j = 0; j < bundle->contentCount; j++) {
                if (bundle->contents[j].item == DONOR_ITEM) bundle->contents[j].item = rim.item;
            }
        }
        // What it costs, and what the shop pays for it. A rim the shop can't buy back can't get a new colour either.
        for (int table : {COSTS, SELLS}) {
            auto* item = Has(added[table], rim.item) ? FindRow<ItemCosts>(table, rim.item) : nullptr;
            if (!item) continue;
            item->costs = CopyArray(item->costs, item->costCount);
            for (uint16_t j = 0; j < item->costCount; j++) {
                Cost& cost = item->costs[j];
                if (!cost.priceCount) continue;
                cost.prices = CopyArray(cost.prices, cost.priceCount);
                if (cost.prices[0].currency == DOLLARS) cost.prices[0].amount = table == SELLS ? g_price[i] * SELL_PERCENT / 100 : g_price[i];
            }
        }
    }
    LogLine("a", "%s: items added to the shop tables: %d, %d, %d, %d, %d, %d, shops %d.", when, (int)added[0].size(), (int)added[1].size(),
            (int)added[2].size(), (int)added[3].size(), (int)added[4].size(), (int)added[5].size(), (int)shops);
}

// The workshop leaves out an item that isn't in the game's list of unlocked ones. Returns how many of ours are missing.
int AddUnlocks() {
    auto* set = *(uint8_t**)(g_game + RVA_UNLOCK_SET);
    if (!set || !g_addUnlock) return RIM_COUNT;
    g_lock(set + UNLOCK_SET_LOCK);
    const uint8_t* like = g_findUnlock(set, DONOR_ITEM);
    const uint8_t flags = like ? *like : 0;
    int added = 0, missing = 0;
    uint8_t first = 0;
    for (const Rim& rim : RIMS) {
        if (const uint8_t* own = g_findUnlock(set, rim.item)) {
            first = *own;
            continue;
        }
        uint8_t* own = flags ? g_addUnlock(set, rim.item) : nullptr;
        if (own) *own = flags;
        own ? added++ : missing++;
    }
    g_unlock(set + UNLOCK_SET_LOCK);
    static bool told = false;
    if (added || !told) LogLine("a", "Unlocked items: added late %d, missing %d, flags %02X, the game's rim %02X.", added, missing, first, flags);
    told = true;
    return missing;
}

// ---- Workshop pages ----

ShopPage* FindPage(const ShopPage* parent, uint32_t id) {
    for (uint16_t i = 0; i < parent->pageCount; i++) {
        if (parent->pages[i] && parent->pages[i]->id == id) return parent->pages[i];
    }
    return nullptr;
}

void AppendPages(ShopPage* parent, const std::vector<ShopPage*>& added) {
    if (added.empty()) return;
    std::vector<ShopPage*> pages(parent->pages, parent->pages + parent->pageCount);
    pages.insert(pages.end(), added.begin(), added.end());
    parent->pages = CopyArray(pages.data(), pages.size());
    parent->pageCount = parent->pageCapacity = (uint16_t)pages.size();
}


int VisitPages(ShopPage* parent, int depth, bool add) {
    if (!parent || !parent->pages) return 0;
    if (parent->id == RIMS_MENU) {
        if (!add) {
            uint16_t left = 0;
            for (uint16_t i = 0; i < parent->pageCount; i++) {
                if (!parent->pages[i] || parent->pages[i]->id != OWN_PAGE) parent->pages[left++] = parent->pages[i];
            }
            parent->pageCount = left;
            return 1;
        }
        if (FindPage(parent, OWN_PAGE)) return 1;
        // A copy of one of the game's styles keeps the kind, the flags and what a page of rims needs.
        for (uint16_t i = 0; i < parent->pageCount; i++) {
            const ShopPage* style = parent->pages[i];
            if (!style || style->pageCount != 1 || !style->pages || !style->pages[0] || style->pages[0]->type != PAGE_OF_PARTS || style->pages[0]->text != RIM_SLOT) continue;
            auto* list = new ShopPage(*style->pages[0]);
            list->id = OWN_GROUP;
            auto* page = new ShopPage(*style);
            page->id = OWN_PAGE;
            page->pages = new ShopPage* {list};
            page->pageCount = page->pageCapacity = 1;
            // First in the menu.
            std::vector<ShopPage*> pages{page};
            pages.insert(pages.end(), parent->pages, parent->pages + parent->pageCount);
            parent->pages = CopyArray(pages.data(), pages.size());
            parent->pageCount = parent->pageCapacity = (uint16_t)pages.size();
            return 1;
        }
        return 0;
    }
    int found = 0;
    for (uint16_t i = 0; depth && i < parent->pageCount; i++) found += VisitPages(parent->pages[i], depth - 1, add);
    return found;
}

int UpdatePages(bool add) {
    auto* shops = *(ShopPages**)(g_game + RVA_SHOP_PAGES);
    if (!shops || !shops->layouts) return 0;
    int found = 0;
    for (uint16_t i = 0; i < shops->count; i++) {
        for (uint16_t j = 0; j < shops->layouts[i].pageCount; j++) found += VisitPages(shops->layouts[i].pages[j], 4, add);
    }
    return found;
}

Vehicle DrivenCar() {
    Entity player = PLAYER::PLAYER_PED_ID();
    if (!player.valid()) return {};
    Vehicle car = PED::GET_VEHICLE_PED_IS_USING(player, FALSE);
    return car.valid() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == player ? car : Vehicle{};
}


// For the log of a test: which of our rims the car has.
int FittedRim(Vehicle car) {
    uint32_t parts[512];
    int count = std::min(getVehicleParts(car, parts, (int)std::size(parts)), (int)std::size(parts));
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < RIM_COUNT; j++) {
            if (parts[i] == RIMS[j].part) return j;
        }
    }
    return -1;
}

// ---- One guarded entry for everything that touches the game's data ----

enum Work { ITEMS_LOADING, ITEMS_IN_GAME, PARTS, PAGES_ADD, PAGES_REMOVE, UNLOCKS, LOOK, LATE };

// For the log of a test: what the game keeps of a rim.
char FileState(uint64_t model);
void LookAt(const Rim& rim) {
    const CatalogueEntry *part = FindEntry(RVA_PART_CATALOGUE, rim.part), *entry = FindEntry(RVA_MODEL_ENTRIES, rim.modelEntry);
    auto* sets = *(Catalogue**)(g_game + RVA_MODEL_SETS);
    auto* base = *(uint8_t**)(g_game + RVA_CATALOGUE_BASE);
    const uint8_t* set = nullptr;
    for (uint32_t i = 0; sets && base && sets->offsets && i < sets->count && !set; i++) {
        const uint8_t* at = base + sets->offsets[i];
        if (sets->offsets[i] && *(uint64_t*)(at + 0x20) == rim.model) set = at;
    }
    LogLine("a", "  Part %s, model entry %s and %s, set %s (%u in the game), files %c %c %c.", part ? "found" : "missing", entry ? "found" : "missing", entry && *(void**)((uint8_t*)entry + 0x28) ? "linked" : "not linked",
            set ? set[0x19] ? "found" : "found, not in use" : "missing", sets ? sets->count : 0, FileState(rim.hi), FileState(rim.middle), FileState(rim.model));
}

// The state of a model's file: 'l' when it's loaded, '-' when it isn't, '?' when the game doesn't know it.
char FileState(uint64_t model) {
    auto* store = *(uint8_t**)(g_game + RVA_MODEL_FILES);
    if (!store || !model) return '?';
    struct Node { uint64_t model; uint32_t slot, next; };
    auto* nodes = *(Node**)(store + 0x80);
    auto* buckets = *(uint32_t**)(store + 0x90);
    const uint32_t bucketCount = *(uint32_t*)(store + 0x98);
    auto* files = *(void***)(store + 0x38);
    if (!nodes || !buckets || !bucketCount || !files) return '?';
    uint32_t at = buckets[model % bucketCount];
    for (int i = 0; at != 0xFFFFFFFF && i < 1000; i++, at = nodes[at].next)
        if (nodes[at].model == model) return files[nodes[at].slot] ? 'l' : '-';
    return '?';
}

int DoWork(Work work, int index) {
    switch (work) {
    case ITEMS_LOADING: AddItems("Loading"); return 1;
    case ITEMS_IN_GAME: AddItems("In game"); return 1;
    case PARTS: return OpenRims();
    case LATE: return AddLate();
    case PAGES_ADD: return UpdatePages(true);
    case UNLOCKS: return AddUnlocks();
    case LOOK: LookAt(RIMS[index]); return 1;
    default: return UpdatePages(false);
    }
}

int Guarded(Work work, int index = 0) {
    if (g_failed) return 0;
    __try {
        return DoWork(work, index);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        g_failed = true;
        LogLine("a", "Unexpected data in step %d. The mod stops here.", (int)work);
        return 0;
    }
}

// The game unlocks its shop items once, while loading.
uintptr_t UnlockItemsHook(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d) {
    g_inTime = true;
    if (g_partsAdded == RIM_COUNT && g_entriesAdded == RIM_COUNT) Guarded(ITEMS_LOADING);
    return g_origUnlockItems(a, b, c, d);
}

// ---- Pictures of the shop tiles ----

// The game has a list with a picture for each of its own items, and a tile whose item isn't there stays grey. Ours get
// their picture right after the game has worked out the tile. How to make a texture comes from VISE by letilav0 (MIT).
constexpr int PICTURE_SIDE = 128, PICTURE_BYTES = PICTURE_SIDE * PICTURE_SIDE * 4;
constexpr size_t TILE_ITEM = 0x38, TEXTURE_VIEW = 0x28, VIEW_PLACE = 0x18;
constexpr uint32_t TILE_HAS_PICTURE = 8;
enum TileField { TILE_TEXTURE, TILE_COLOUR, TILE_FLAGS };

struct TextureLook { // the game reads 14 bytes of it
    uint16_t width, height, mips = 1;
    uint8_t unknown6 = 1, format, unknown8 = 0xFF, unknown9 = 0, unknownA = 1, unknownB[5] = {};
};
struct TexturePixels {
    const void* pixels;
    uint64_t size;
    uint64_t unknown10[3] = {};
};
static_assert(sizeof(TextureLook) == 16 && offsetof(TextureLook, format) == 7 && sizeof(TexturePixels) == 0x28);
using MakeTextureFn = uint8_t* (*)(uint64_t name, const TextureLook* look, uint32_t a, uint32_t b, const TexturePixels* pixels, uint32_t c, uint8_t d, void* extra, uint64_t e, void* replace);

MakeTextureFn g_makeTexture = nullptr;
std::atomic<uint8_t*> g_pictures[RIM_COUNT] = {};
std::atomic<int> g_tilesFilled{0};
std::atomic<uint32_t> g_lastTile[3] = {}, g_gameTile[3] = {}; // for the log
bool g_picturesTried = false;

void FillTileHook(const uint8_t* tile, uint32_t* out) {
    g_origFillTile(tile, out);
    uint32_t item = *(const uint32_t*)(tile + TILE_ITEM);
    for (int i = 0; i < RIM_COUNT; i++) {
        if (RIMS[i].item != item) continue;
        const uint8_t* texture = g_pictures[i];
        const uint8_t* view = texture ? *(uint8_t* const*)(texture + TEXTURE_VIEW) : nullptr;
        if (!view) return;
        out[TILE_TEXTURE] = (uint32_t)((*(const uint64_t*)(view + VIEW_PLACE) - *(const uint64_t*)(g_game + RVA_FIRST_VIEW)) >> 5);
        out[TILE_COLOUR] = 0;
        out[TILE_FLAGS] |= TILE_HAS_PICTURE;
        for (int f = 0; f < 3; f++) g_lastTile[f] = out[f];
        g_tilesFilled++;
        return;
    }
    if (out[TILE_FLAGS] & TILE_HAS_PICTURE) for (int f = 0; f < 3; f++) g_gameTile[f] = out[f];
}

uint8_t* MakePicture(const uint8_t* pixels) {
    alignas(16) uint8_t extra[0x30] = {};
    TextureLook look{PICTURE_SIDE, PICTURE_SIDE};
    look.format = 0x1D; // RGBA, 8 bits each, sRGB like the game's pictures
    TexturePixels source{pixels, PICTURE_BYTES};
    uint8_t* texture = g_makeTexture(0, &look, 0, 2, &source, 8, 0, extra, 0, nullptr);
    return texture && *(uint8_t**)(texture + TEXTURE_VIEW) ? texture : nullptr;
}

int MakePictures(const uint8_t* pixels) {
    int made = 0;
    for (int i = 0; i < RIM_COUNT; i++) {
        if (!g_pictures[i]) g_pictures[i] = MakePicture(pixels + i * PICTURE_BYTES);
        made += g_pictures[i] != nullptr;
    }
    return made;
}

// The rims work without their pictures, so trouble here doesn't stop the rest of the mod.
int MakePicturesGuarded(const uint8_t* pixels) {
    __try {
        return MakePictures(pixels);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return -1;
    }
}

void AddPictures() {
    if (g_picturesTried) return;
    g_picturesTried = true;
    if (!g_makeTexture) return;
    HRSRC found = FindResourceA(g_module, "TILES", (LPCSTR)RT_RCDATA);
    HGLOBAL loaded = found && SizeofResource(g_module, found) == (DWORD)(RIM_COUNT * PICTURE_BYTES) ? LoadResource(g_module, found) : nullptr;
    const uint8_t* pixels = loaded ? (const uint8_t*)LockResource(loaded) : nullptr;
    LogLine("a", "Pictures for the shop: %d of %d.", pixels ? MakePicturesGuarded(pixels) : 0, RIM_COUNT);
}

#include "Update.h"

// Waits, and shows what there is to show meanwhile.
// A small line at the top, once, when the mod works and Maze Speedworks isn't there to say it in its own banner. It is gone before
// the question about an update can come. TRUE while it shows.
bool LoadedNote(ULONGLONG time) {
    constexpr ULONGLONG WAIT = 500, FADE = 500, STAY = 4400;
    static ULONGLONG ready;
    static bool over;
    if (over || !g_ready || g_failed || g_partsAdded != RIM_COUNT) return false;
    if (!PLAYER::PLAYER_PED_ID().valid() || CAM::IS_SCREEN_FADED_OUT() || DLC::GET_IS_LOADING_SCREEN_ACTIVE()) return ready = 0, false;
    if (!ready) {
        ready = time;
        over = FindMod("MazeSpeedworks.asi") != nullptr;
        LogLine("a", "Loaded: %s.", over ? "Maze Speedworks says so in its banner" : "said in our own line");
        return !over;
    }
    ULONGLONG age = time - ready;
    if (age < WAIT) return true;
    age -= WAIT;
    if (age >= STAY) return over = true, false;
    const float in = std::min(1.0f, std::min(age, STAY - age) / (float)FADE);
    auto faded = [in](uint32_t colour) { return (colour & 0xFFFFFF00) | (uint32_t)((colour & 0xFF) * in); };
    // Sizes in parts of the window's height, so it looks the same on a wide screen.
    constexpr int WIDE = 500, HIGH = 84; // of the picture
    static const int picture = [] {
        HRSRC found = FindResourceA(g_module, "NOTE", (LPCSTR)RT_RCDATA);
        HGLOBAL loaded = found && SizeofResource(g_module, found) == WIDE * HIGH * 4 ? LoadResource(g_module, found) : nullptr;
        return loaded ? createTextureFromPixels((const uint32_t*)LockResource(loaded), WIDE, HIGH) : -1;
    }();
    const float h = 0.036f, w = h * WIDE / HIGH / WindowShape(), x = 0.5f - w / 2;
    const float y = 0.03f;
    if (picture >= 0) drawImage(picture, x, y, w, h, in);
    else {
        drawRect(x, y, w, h, faded(0x150F24E6));
        drawTextFont("Maze Wheels", x + w * 0.05f, y + h * 0.25f, h * 0.45f, faded(0xFFFFFFFF), 0, 3);
    }
    drawTextFont(MOD_VERSION, x + w * (1 - 22.0f / WIDE), y + h * 0.36f, h * 0.29f, faded(0x1FE0D6FF), 2, 3);
    drawRect(x + w * 0.025f, y + h * 0.97f, w * 0.95f * (1 - age / (float)STAY), h * 0.03f, faded(0x1FE0D6FF)); // the time it stays
    return true;
}


void Pause(DWORD time) {
    const ULONGLONG until = GetTickCount64() + time;
    for (ULONGLONG now; (now = GetTickCount64()) < until;) {
        const bool note = LoadedNote(now), shown = Screen(now) || note;
        scriptWait(shown ? 0 : (DWORD)std::min<ULONGLONG>(until - now, 100));
    }
}

// ---- Hooks and setup ----

bool IsJump(const uint8_t* code) { return code[0] == 0xE9 || (code[0] == 0xFF && code[1] == 0x25); }

uint8_t* FollowJumps(uint8_t* code) {
    for (int i = 0; i < 6 && IsJump(code); i++) {
        if (code[0] == 0xE9) code += 5 + *(int32_t*)(code + 1);
        else code = *(uint8_t**)(code + 6 + *(int32_t*)(code + 2));
    }
    return code;
}

// Takes a function of the game after a look at its first bytes. Another mod's jump there is fine, it leads on to the game.
template <typename T>
bool Take(uintptr_t rva, const uint8_t (&expected)[7], T* function) {
    uint8_t* code = g_game + rva;
    if (!IsJump(code) && memcmp(code, expected, sizeof(expected))) return false;
    *function = (T)code;
    return true;
}

template <typename T>
bool Hook(const char* name, uintptr_t rva, const uint8_t (&expected)[7], T detour, T* original) {
    uint8_t* target = g_game + rva;
    if (memcmp(target, expected, sizeof(expected)) != 0 && !IsJump(target)) {
        if (!g_quietTry) LogLine("a", "The %s function isn't the one we know.", name);
        return false;
    }
    int id = hookInstall(g_module, target, (void*)detour, (void**)original, nullptr, 0);
    if (id <= 0 && target[0] == 0xE9) {
        // VISE's stand-in for ViceHook goes in front of another mod's jump only when it's told the bytes there.
        uint8_t there[8];
        memcpy(there, target, sizeof(there));
        id = hookInstall(g_module, target, (void*)detour, (void**)original, there, sizeof(there));
    }
    if (id <= 0) {
        // ViceHook allows one plugin per function. The engine mod is there first, so go in front of its function.
        uint8_t* next = FollowJumps(target);
        if (next != target) id = hookInstall(g_module, next, (void*)detour, (void**)original, nullptr, 0);
        if (id > 0) LogLine("a", "The %s function is shared with another mod.", name);
    }
    if (id <= 0 && maze::Share(target, (void*)detour, (void**)original)) {
        LogLine("a", "The %s function is shared with another mod, by a jump of our own.", name);
        return true;
    }
    if (id <= 0) {
        if (!g_quietTry) LogLine("a", "Couldn't hook the %s function.", name);
        return false;
    }
    g_hookIds.push_back(id);
    return true;
}


void RemoveHooks() {
    maze::Unshare();
    for (int id : g_hookIds) hookRemove(id);
    g_hookIds.clear();
}

void RestoreAll() {
    maze::LetGo();
    g_updateStop = true;
    g_stopTrying = true;
    if (g_ready) Guarded(PAGES_REMOVE);
    RemoveHooks();
}

void LoadSettings() {
    std::string ini = PathNextToPlugin(".ini");
    for (int i = 0; i < RIM_COUNT; i++) {
        char text[16];
        if (!GetPrivateProfileStringA("Prices", RIMS[i].key, "", text, sizeof(text), ini.c_str())) WritePrivateProfileStringA("Prices", RIMS[i].key, std::to_string(RIMS[i].price).c_str(), ini.c_str());
        g_price[i] = std::clamp((int)GetPrivateProfileIntA("Prices", RIMS[i].key, RIMS[i].price, ini.c_str()), 0, 10000000);
        g_parts[i] = RIMS[i].part;
    }
}

// The game shows an empty wheel for a rim without its model, so all of them have to be there.
bool ModelsThere() {
    const std::wstring files_ = FilesFolder();
    if (BringOwnFiles()) return false;
    auto there = [&](const std::string& file) { return maze::Exists(files_ + std::wstring(file.begin(), file.end())); };
    auto missing = [&](const std::string& file) {
        LogLine("a", "A file is missing: %ls%s. The mod is off.", files_.c_str(), file.c_str());
        maze::Tell("Maze Wheels is off: files are missing", {"Copy the stream and textures folders of the download into this folder:", maze::Utf8(files_), "Then restart the game."});
        return false;
    };
    for (const Rim& rim : RIMS) {
        if (rim.model == DONOR_MODEL) continue;
        for (const char* end : {"", "_hi", "_mid"}) {
            std::string file = std::string("stream\\addon\\maze_rim_") + rim.key + end + ".zdr";
            if (!there(file)) return missing(file);
        }
    }
    if (GetModuleHandleA("vise_core.dll")) return true;
    LogLine("a", "VISE isn't loaded yet. It brings the models into the game, without it the rims are invisible.");
    return true;
}

bool Start() {
    g_game = (uint8_t*)getGameImage(&g_gameSize);
    uint32_t build = getGameVersion();
    if (!g_game || !build) return false;
    if (build != GAME_BUILD) {
        LogLine("a", "This game build isn't supported: %u, the mod is made for %u. The mod is off.", build, GAME_BUILD);
        return true;
    }
    if (!maze::OnlyOne("MazeWheels")) {
        LogLine("a", "Another copy of Maze Wheels runs already, so this one is off. Keep only one, in mods or in plugins.");
        return true;
    }
    if (!ModelsThere()) return true;
    LoadSettings();
    g_ready = Hook("part groups", RVA_PARTS_IN_GROUP, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x4C}, PartsInGroupHook, &g_origPartsInGroup) &&
              Hook("item unlocks", RVA_UNLOCK_ITEMS, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41}, UnlockItemsHook, &g_origUnlockItems) &&
              Hook("model sets", RVA_ADD_MODEL_SET, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83}, AddModelSetHook, &g_origAddModelSet) &&
              Hook("model entries", RVA_ADD_MODEL_ENTRY, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53}, AddModelEntryHook, &g_origAddModelEntry) &&
              Hook("part catalogue", RVA_ADD_PART, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53}, AddPartHook, &g_origAddPart);
    if (!g_ready) {
        RemoveHooks();
        return false;
    }
    if (!Take(RVA_FIND_UNLOCK, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20}, &g_findUnlock) || !Take(RVA_LOCK, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55}, &g_lock) ||
        !Take(RVA_UNLOCK, {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75}, &g_unlock) || !Take(RVA_ADD_UNLOCK, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56}, &g_addUnlock)) g_addUnlock = nullptr;
    if (!Take(RVA_MAKE_TEXTURE, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41}, &g_makeTexture) ||
        !Hook("shop tile", RVA_FILL_TILE, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41}, FillTileHook, &g_origFillTile)) {
        g_makeTexture = nullptr;
        LogLine("a", "The rims have no pictures in the shop.");
    }
    LogLine("a", "Ready.");
    return true;
}

bool TryStart(bool quiet = false) {
    std::lock_guard<std::mutex> lock(g_startLock);
    g_quietTry = quiet;
    static int tries = 0;
    if (g_started) return true;
    if (!tries++) {
        int hook = getHookVersion();
        LogLine("a", "Maze Wheels " MOD_VERSION);
        LogLine("a", "ViceHook %d.%d.%d%s.", hook >> 16, hook >> 8 & 255, hook & 255, GetModuleHandleA("vise_core.dll") ? ", VISE is there too" : "");
    }
    g_started = Start();
    if (!g_started && tries == 1) LogLine("a", "Not ready yet (game image %s, build %u). Trying again.", g_game ? "found" : "missing", getGameVersion());
    return g_started;
}

// VISE only refuses hooks on the thread that is in ViceHookOnLoad, and the game loads its parts soon after.
DWORD WINAPI KeepTrying(void* module) {
    for (int i = 0, refused = 0; i < 3000 && refused < 5 && !g_stopTrying && !TryStart(refused < 4); i++) {
        bool found = g_game && getGameVersion();
        refused += found;
        Sleep(found ? 100 : 10);
    }
    FreeLibraryAndExitThread((HMODULE)module, 0);
}

void FirstTry() {
    if (TryStart(true)) return;
    HMODULE self = nullptr; // keeps the plugin loaded until the thread is done
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (const char*)&KeepTrying, &self)) return;
    HANDLE thread = CreateThread(nullptr, 0, KeepTrying, self, 0, nullptr);
    if (thread) CloseHandle(thread);
    else FreeLibrary(self);
}

void ScriptMain() {
    maze::TellNews(IniPath().c_str(), MOD_VERSION, "What's new in Maze Wheels " MOD_VERSION, {"Rims show up on every launcher with VISE alone.", "Finds its files by itself, also from the plugins folder.", "Tells you when files are missing."});
    StartUpdateCheck(); // a game build the mod doesn't know is when an update matters most
    for (int i = 0; !TryStart() && i < (g_game && getGameVersion() ? 1 : 20); i++) scriptWait(500);
    if (!g_ready) {
        LogLine("a", "The mod is off.");
        while (true) Pause(60000);
    }
    maze::SetName(OWN_PAGE, "Maze Wheels");
    for (const Rim& rim : RIMS) maze::SetName(rim.item, rim.title);
    if (maze::FinishNames("maze_wheels")) LogLine("a", "Names: %d refused, VISE's scripts folder got a file with them.", maze::g_namesRefused);
    // With VISE alone the mod can start after the game has read its parts. This is the game's own thread, so add them now.
    for (int i = 0; i < 240 && !g_failed && !Guarded(LATE); i++) Pause(250);
    if (g_late) LogLine("a", "The game had read its parts before the mod started, so ours were added afterwards%s.", PLAYER::PLAYER_PED_ID().valid() ? ", with the player in the world" : "");
    LogLine("a", "%s", maze::Surroundings().c_str());
    LogLine("a", "While loading: %d parts of %d, %d model entries and %d sets of %d added, %d rims of the game seen, shop items %s.", (int)g_partsAdded, RIM_COUNT, (int)g_entriesAdded, (int)g_setsAdded, SET_COUNT,
            (int)g_rimItems.size(), g_inTime ? "in time" : "late");
    int menus = -1, rim = -2, asked = 0;
    bool told = false, tilesTold = false;
    const ULONGLONG begun = GetTickCount64();
    while (!g_failed) {
        // The page comes last, so nothing is offered before it can be fitted.
        if (Guarded(PARTS)) {
            Guarded(ITEMS_IN_GAME);
            Guarded(UNLOCKS);
            AddPictures();
            int found = Guarded(PAGES_ADD);
            if (found != menus) LogLine("a", "Workshop menus with Maze Wheels: %d.", found);
            menus = found;
        } else if (!told && GetTickCount64() - begun > 60000) {
            told = true;
            LogLine("a", "The rims aren't in the game's catalogues (%d parts, %d model entries), so the workshops don't offer them. Restart the game.", (int)g_partsAdded, (int)g_entriesAdded);
        }
        for (int i = 0; i < 5 && !g_failed; i++) {
            if (!asked && g_pageAsked) LogLine("a", "The workshop asked for the rims of our page.");
            asked = g_pageAsked;
            if (!tilesTold && g_tilesFilled) {
                tilesTold = true;
                LogLine("a", "Our tiles have pictures now: %u %08X %X, one of the game's %u %08X %X.", (uint32_t)g_lastTile[0], (uint32_t)g_lastTile[1], (uint32_t)g_lastTile[2], (uint32_t)g_gameTile[0], (uint32_t)g_gameTile[1], (uint32_t)g_gameTile[2]);
            }
            Vehicle car = DrivenCar();
            int now = car.valid() ? FittedRim(car) : -2;
            if (now != rim && now != -2) {
                LogLine("a", "The car you drive has %s.", now < 0 ? "rims of the game" : RIMS[now].title);
                if (now >= 0) Guarded(LOOK, now);
            }
            if (now != -2) rim = now;
            Pause(1000);
        }
    }
    while (true) Pause(60000);
}

} // namespace

#ifndef WHEELS_TEST
extern "C" __declspec(dllexport) void ViceHookOnLoad() { FirstTry(); }

// Maze Speedworks 1.3.9 asks for this and says so in its banner. The other is for mods that use the same place on the screen.
extern "C" __declspec(dllexport) int MazeWheelsReady() { return g_ready && !g_failed && g_partsAdded == RIM_COUNT ? 1 : 0; }
extern "C" __declspec(dllexport) int MazeWheelsNote() { return MazeWheelsReady(); } // it has a line of its own, others go under it
extern "C" __declspec(dllexport) int MazeWheelsUpdating() { return g_update != UPDATE_NONE || maze::Noting() ? 1 : 0; }

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID exiting) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        MoveFileExA(PathNextToPlugin(".log").c_str(), PathNextToPlugin(".previous.log").c_str(), MOVEFILE_REPLACE_EXISTING); // for reports
        FinishUpdate();
        keyboardHandlerRegister(OnKey);
        scriptRegister(module, ScriptMain);
        unloadHandlerRegister(module, RestoreAll);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(OnKey);
        scriptUnregister(module);
        if (!exiting && g_ready) RemoveHooks();
    }
    return TRUE;
}
#endif
