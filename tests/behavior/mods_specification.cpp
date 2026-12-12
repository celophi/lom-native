#include "../../include/lom_native_mod_disc.h"
#include "../../include/lom_native_mod_game.h"
#include "../../include/lom_native_mod_options.h"
#include "../../include/lom_native_mod_seed.h"
#include "../../include/lom_native_mod_toggles.h"
#include "../../include/lom_native_mods.h"
#include "../../include/lom_native_notices.h"
#include "../../include/lom_native_random.h"
#include "../../include/lom_native_switches.h"
#include "../../include/lom_native_text_pack.h"
#include "../../src/mods/mod_files_provider.h"
#include "../../src/mods/mod_manifest.h"
#include "../../src/mods/mod_scripts.h"
#include "../../src/mods/text_pack_file.h"
#include "../../src/data/overlay_tables.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../support/lom_check.h"
#include "../support/mods/mod_files_provider_fake.h"
#include "../support/platform/lom_test_posix.h"

static std::string s_mods_root;

class KeepWrites : public lom::mods::ModFilesProvider
{
  public:
    /**
     * @brief Read the mods from the disk but keep what the game writes in memory, so the test sets in the source tree
     *        stay as they are and a check can read what was written.
     * @param disk The disk's provider.
     */
    explicit KeepWrites(lom::mods::ModFilesProvider& disk) : disk_(disk)
    {
    }

    bool read(const std::filesystem::path& path, std::string& bytes) override
    {
        const auto kept = written.find(path.lexically_normal().generic_string());

        if (kept == written.end())
        {
            return disk_.read(path, bytes);
        }

        bytes = kept->second;
        return true;
    }

    std::optional<std::uintmax_t> size(const std::filesystem::path& path) override
    {
        return disk_.size(path);
    }

    bool is_file(const std::filesystem::path& path) override
    {
        return disk_.is_file(path);
    }

    bool is_folder(const std::filesystem::path& path) override
    {
        return disk_.is_folder(path);
    }

    bool files_under(const std::filesystem::path& folder, std::vector<std::filesystem::path>& files) override
    {
        return disk_.files_under(folder, files);
    }

    bool write(const std::filesystem::path& path, const std::string& bytes) override
    {
        written[path.lexically_normal().generic_string()] = bytes;
        return true;
    }

    bool make_folder(const std::filesystem::path&) override
    {
        return true;
    }

    std::map<std::string, std::string> written;

  private:
    lom::mods::ModFilesProvider& disk_;
};

static KeepWrites* s_files;

/**
 * @brief What the game last wrote to a test set's mods.ini.
 * @param set The set.
 * @return The file, or "(unwritten)" when the game hasn't written it.
 */
static std::string written_list(const char* set)
{
    const auto kept = s_files->written.find((std::filesystem::path(s_mods_root) / set / "mods.ini").lexically_normal().generic_string());
    return kept == s_files->written.end() ? std::string("(unwritten)") : kept->second;
}

static std::string s_examples_root;

/**
 * @brief A mod API version's list: the one before it and what it adds.
 * @param before The version before's list.
 * @param added What this version adds.
 * @return The list.
 */
static std::set<std::string> grown(std::set<std::string> before, std::initializer_list<const char*> added)
{
    before.insert(added.begin(), added.end());
    return before;
}

static const std::set<std::string> s_api_1 = {"lom.api",
                                              "lom.on",
                                              "lom.log",
                                              "lom.switch",
                                              "lom.money",
                                              "lom.add_money",
                                              "lom.spend_money",
                                              "lom.party",
                                              "lom.heal",
                                              "lom.scene",
                                              "hook scene_enter",
                                              "hook battle_start",
                                              "hook battle_end",
                                              "hook frame",
                                              "mod.json id",
                                              "mod.json name",
                                              "mod.json version",
                                              "mod.json author",
                                              "mod.json description",
                                              "mod.json game",
                                              "mod.json api",
                                              "mod.json switches",
                                              "mod.json scripts"};

static const std::set<std::string> s_api_2 = grown(s_api_1, {"mod.json requires", "mod.json optional", "mod.json incompatible", "mod.json load_after"});

static const std::set<std::string> s_api_3 = grown(s_api_2, {"mod.json in_game_toggle"});

static const std::set<std::string> s_api_4 = grown(s_api_3, {"mod.json options"});

static const std::set<std::string> s_api_5 = grown(s_api_4, {"lom.game", "lom.seed", "lom.disc_file", "lom.disc_files", "lom.unpack", "lom.bytes", "lom.random",
                                                             "hook game_start", "hook file_load", "hook artifact_award", "mod.json seed"});

static const std::set<std::string> s_api_6 = grown(
    s_api_5, {"lom.edit",         "lom.scenes.read",          "lom.scenes.facts",  "lom.scenes.path",   "lom.scenes.number",        "lom.scenes.paths",
              "lom.scenes.count", "lom.scenes.layout_fields", "lom.overlay.table", "lom.overlay.names", "lom.items.list",           "lom.items.count",
              "lom.items.path",   "lom.items.kinds",          "lom.text",          "lom.items.record",  "lom.items.record_size",    "lom.items.record_fields",
              "lom.lands.list",   "lom.lands.count",          "lom.lands.path",    "lom.option",        "mod.json options per_game"});

static const std::set<std::string> s_api_7 = grown(s_api_6, {"mod.json text"});

static const std::map<int, std::set<std::string>> s_api_versions = {{1, s_api_1}, {2, s_api_2}, {3, s_api_3}, {4, s_api_4},
                                                                    {5, s_api_5}, {6, s_api_6}, {7, s_api_7}};

/**
 * @brief A small scene file: its header, one layout record placing a chest-like actor, an event script that writes
 *        a variable and then changes scene, and its resources: a battle resource with RABITE and the reward its
 *        template_item drop hands over, a shop list selling item 0x21 and item template 0, and that template.
 * @return The file's bytes.
 */
static std::string scene_file()
{
    std::string file(384, '\0');
    const auto put = [&file](std::size_t at, std::uint32_t value, int width)
    {
        for (int i = 0; i < width; ++i)
        {
            file[at + i] = static_cast<char>((value >> (i * 8)) & 0xFFu);
        }
    };
    put(0, 0x28, 4);
    put(4, 0x5C, 4);

    for (int section = 2; section < 10; ++section)
    {
        put(section * 4, section <= 4 ? 0x6C : 384, 4);
    }

    put(0x28, 1, 4);
    put(0x2C, 0x70, 4);
    put(0x30, 0x1234, 2);
    put(0x32, 1, 1);
    put(0x33, 2, 1);
    put(0x34, 0x00050064, 4);
    put(0x38, 5, 2);

    for (int slot = 0; slot < 16; ++slot)
    {
        put(0x3C + slot * 2, slot == 0 ? 0x8000 : slot == 4 ? 0x21 : 0xFFFF, 2);
    }

    const unsigned char scripts[] = {0x02, 0x00, 0x1B, 0x01, 0x34, 0x12, 0x05, 0x85, 0x01, 0x00, 0x02, 0x01, 0x03, 0x04, 0x09, 0x00};
    file.replace(0x5C, sizeof(scripts), reinterpret_cast<const char*>(scripts), sizeof(scripts));

    const std::size_t resources = 0x6C;
    const std::size_t battle = resources + 12;
    const std::size_t monster = battle + 20;
    const std::size_t rewards = battle + 104;
    const std::size_t shop = battle + 176;
    const std::size_t items = shop + 20;
    put(resources, 12, 4);
    put(resources + 4, 188, 4);
    put(resources + 8, 208, 4);
    put(battle, 1, 4);
    put(battle + 4, 12, 4);
    put(battle + 8, 104, 4);
    put(battle + 12, 1, 4);
    put(battle + 16, 8, 4);
    file.replace(monster, 6, "RABITE");
    put(monster + 0x18, 3, 1);
    const unsigned char drops[] = {0, 0x12, 2, 0x25, 3, 1, 1, 0x80, 4, 0, 4, 0, 4, 0, 4, 0};
    file.replace(monster + 0x40, sizeof(drops), reinterpret_cast<const char*>(drops), sizeof(drops));
    put(rewards, 0xAAAA, 2);
    put(rewards + 2, 1, 2);
    put(rewards + 4, 3 * 16 + 1, 4);
    file.replace(rewards + 8, 4, "CLAW");
    put(shop, 0xAAAA000Au, 4);
    put(shop + 4, 8, 4);
    put(shop + 8, 2, 4);
    put(shop + 12, 0x21 | 100u << 9, 4);
    put(shop + 16, 1u << 8 | 50u << 9, 4);
    put(items, 5 | 1u << 16, 4);
    return file;
}

/**
 * @brief Write bytes into an overlay image, growing it to fit.
 * @param image The image.
 * @param at Where.
 * @param bytes The bytes.
 */
static void put_bytes(std::string& image, std::size_t at, const std::string& bytes)
{
    if (image.size() < at + bytes.size())
    {
        image.resize(at + bytes.size(), '\0');
    }

    image.replace(at, bytes.size(), bytes);
}

/**
 * @brief Write a text table of the game's for its 256 items: the first ones named, every other one sharing one name.
 * @param image The image.
 * @param at Where the table starts.
 * @param names The first items' names, in the game's text, without their 0.
 * @param rest Every other item's name.
 */
static void put_item_names(std::string& image, std::size_t at, const std::vector<std::string>& names, const std::string& rest)
{
    std::string table(512, '\0');
    std::string strings;
    const auto add = [&](const std::string& name)
    {
        const std::size_t offset = table.size() + strings.size();
        strings += name + std::string(1, '\0');
        return offset;
    };
    std::vector<std::size_t> offsets;

    for (const std::string& name : names)
    {
        offsets.push_back(add(name));
    }

    const std::size_t shared = add(rest);

    for (std::size_t id = 0; id < 256; ++id)
    {
        const std::size_t offset = id < offsets.size() ? offsets[id] : shared;
        table[id * 2] = static_cast<char>(offset & 0xFF);
        table[id * 2 + 1] = static_cast<char>(offset >> 8);
    }

    put_bytes(image, at, table + strings);
}

/**
 * @brief FIELD as the test's disc has it, unpacked, with its tables where the generated offsets say on both discs:
 *        monster levels counting up from 1 (from 9 on the Japanese disc), drop slots 3 to 7, and item names, the
 *        first three Menos Bronze, Forsena Iron and Bag of Tricks (with the dictionary's " of") and the rest X on the
 *        US disc, and two through CLOAD's chart on the Japanese one.
 * @return The image.
 */
static std::string field_overlay()
{
    std::string image;
    const LomOverlayTable* levels = lom_overlay_table_find("monster_levels");
    const LomOverlayTable* drops = lom_overlay_table_find("drop_slots");
    const std::string slots = "\x03\x04\x05\x06\x07\x07\x07\x07";

    for (int game = 0; game < LOM_GAME_COUNT; ++game)
    {
        std::string values;

        for (int rank = 0; rank < 64; ++rank)
        {
            values += static_cast<char>((game == LOM_GAME_JP ? 9 : 1) + rank);
        }

        put_bytes(image, levels->offset[game], values);
        put_bytes(image, drops->offset[game], slots);
    }

    put_item_names(image, lom_item_names_place()->offset[LOM_GAME_US], {"Menos Bronze", "Forsena Iron", "Bag\x1F\x04 Tricks"}, "X");
    put_item_names(image, lom_item_names_place()->offset[LOM_GAME_JP], {std::string("\x20\x19\x01")}, "\x21");
    return image;
}

/**
 * @brief WMAP as the test's disc has it, unpacked: the first land's essences 1 to 8 and its flags 0x300, on both discs,
 *        the other lands 0. The two discs' tables overlap, so each disc's first land is all that's written.
 * @return The image.
 */
static std::string wmap_overlay()
{
    std::string image;
    const LomOverlayTable* lands = lom_overlay_table_find("land_essences");

    for (int game = 0; game < LOM_GAME_COUNT; ++game)
    {
        image.resize(std::max<std::size_t>(image.size(), lands->offset[game] + lands->entry_size * lands->count), '\0');
    }

    for (int game = 0; game < LOM_GAME_COUNT; ++game)
    {
        put_bytes(image, lands->offset[game], std::string("\x01\x02\x03\x04\x05\x06\x07\x08\x00\x03\x00\x00", 12));
    }

    return image;
}

/**
 * @brief Write a little-endian 32-bit number into an image, growing it as needed.
 * @param image The image.
 * @param at Where.
 * @param value The number.
 */
static void put_u32(std::string& image, std::size_t at, std::uint32_t value)
{
    const char bytes[] = {static_cast<char>(value), static_cast<char>(value >> 8), static_cast<char>(value >> 16), static_cast<char>(value >> 24)};
    put_bytes(image, at, std::string(bytes, 4));
}

/**
 * @brief Write a text table with a string for each land: the first ones given, every other one empty.
 * @param image The image.
 * @param at Where.
 * @param strings The first lands' strings.
 */
static void put_land_table(std::string& image, std::size_t at, const std::vector<std::string>& strings)
{
    const std::size_t count = lom_lands_place()->count;
    std::string table(count * 2, '\0');
    std::string text;

    for (std::size_t land = 0; land < count; ++land)
    {
        const std::size_t offset = table.size() + text.size();
        table[land * 2] = static_cast<char>(offset & 0xFF);
        table[land * 2 + 1] = static_cast<char>(offset >> 8);
        text += (land < strings.size() ? strings[land] : std::string()) + std::string(1, '\0');
    }

    put_bytes(image, at, table + text);
}

/**
 * @brief MENU as the test's disc has it, unpacked: its text resource where the generated offsets say on both discs,
 *        with the lands' artifact names and help. On the US disc land 0's artifact is Mailbox and land 1's
 *        Colorblocks, and on the Japanese one land 0's is code 0x20 through CLOAD's chart; every other land's is
 *        empty. The two discs' resources overlap, so only the words each one's tables need are written.
 * @return The image.
 */
static std::string menu_overlay()
{
    std::string image;
    const LomLandsPlace* lands = lom_lands_place();
    const std::size_t past = std::max(lands->offset[LOM_GAME_US], lands->offset[LOM_GAME_JP]) + 4 + 4 * lands->table_count;
    const std::vector<std::string> names[LOM_GAME_COUNT] = {{"Mailbox", "Colorblocks"}, {"\x20"}};
    const std::vector<std::string> help[LOM_GAME_COUNT] = {{"Mail.", "Blocks."}, {"\x21"}};

    for (int game = 0; game < LOM_GAME_COUNT; ++game)
    {
        const std::size_t resource = lands->offset[game];
        const std::size_t names_at = past + 0x400 * game;
        const std::size_t help_at = names_at + 0x200;
        put_u32(image, resource, lands->table_count);
        put_u32(image, resource + 4 + 4 * lands->artifact_names, static_cast<std::uint32_t>(names_at - resource));
        put_u32(image, resource + 4 + 4 * lands->artifact_help, static_cast<std::uint32_t>(help_at - resource));
        put_land_table(image, names_at, names[game]);
        put_land_table(image, help_at, help[game]);
    }

    return image;
}

/**
 * @brief CLOAD as the test's disc has it, unpacked: the Japanese disc's chart, code 0x20 as \u3042, 0x21 as \u3044
 *        and the two-byte 0x19 0x01 as \u30A2, in Shift-JIS.
 * @return The image.
 */
static std::string cload_overlay()
{
    std::string image;
    const LomTextChartPlace* chart = lom_text_chart_place();
    put_bytes(image, chart->end[LOM_GAME_JP], std::string(4, '\0'));
    put_bytes(image, chart->chart[LOM_GAME_JP], "\x82\xA0\x82\xA2");
    put_bytes(image, chart->double_byte[LOM_GAME_JP] + 2, "\x83\x41");
    return image;
}

static const std::string s_field_overlay = field_overlay();

static const std::map<std::string, std::string> s_disc = {
    {"ANA/INFO_BON/C.IMG", "CCCC"},
    {"ANA/MAPINFO/A.IMG", "ABCDEFGH"},
    {"ANA/MAPINFO/B.IMG", "BBBB"},
    {"ANA/MAPINFO/S.IMG", scene_file()},
    {"BIN/CLOAD.BIN", "packed:" + cload_overlay()},
    {"BIN/FIELD.BIN", "packed:" + s_field_overlay},
    {"BIN/MENU.BIN", "packed:" + menu_overlay()},
    {"BIN/PACKED.BIN", "packed:unpacked"},
    {"BIN/WMAP.BIN", "packed:" + wmap_overlay()},
};

static const char* const s_scene_paths[] = {"ANA/MAPINFO/S.IMG", "ANA/MAPINFO/A.IMG"};

static int s_money = 1000;

static int s_hp[3] = {10, 0, 0};

static const int s_maximum_hp[3] = {50, 0, 40};

static const bool s_present[3] = {true, false, true};

static const int money_maximum = 9999999;

extern "C"
{
    /**
     * @brief The test's FIELD: the lucre.
     * @return The lucre.
     */
    int field_mod_money(void)
    {
        return s_money;
    }

    /**
     * @brief The test's FIELD: add lucre, up to the game's maximum.
     * @param amount How much.
     * @return 1 when it added any.
     */
    int field_mod_add_money(int amount)
    {
        if (amount <= 0)
        {
            return 0;
        }

        s_money = s_money + amount > money_maximum ? money_maximum : s_money + amount;
        return 1;
    }

    /**
     * @brief The test's FIELD: spend lucre when there's more than the amount,
     *        as field_spend_money does.
     * @param amount How much.
     * @return 1 when it was spent.
     */
    int field_mod_spend_money(int amount)
    {
        if (amount <= 0 || amount >= s_money)
        {
            return 0;
        }

        s_money -= amount;
        return 1;
    }

    /**
     * @brief The test's FIELD: a party member's hit points.
     * @param slot The slot.
     * @param hp Set to their hit points.
     * @param maximum_hp Set to their maximum.
     * @return 1 when the slot has someone in it.
     */
    int field_mod_party_member(int slot, int* hp, int* maximum_hp)
    {
        if (slot < 0 || slot > 2 || !s_present[slot])
        {
            return 0;
        }

        *hp = s_hp[slot];
        *maximum_hp = s_maximum_hp[slot];
        return 1;
    }

    /**
     * @brief The test's FIELD: heal someone who isn't down, up to their maximum.
     * @param slot The slot.
     * @param amount How many hit points.
     * @return 1 when they were healed.
     */
    int field_mod_heal(int slot, int amount)
    {
        if (amount <= 0 || slot < 0 || slot > 2 || !s_present[slot] || s_hp[slot] == 0)
        {
            return 0;
        }

        s_hp[slot] = s_hp[slot] + amount > s_maximum_hp[slot] ? s_maximum_hp[slot] : s_hp[slot] + amount;
        return 1;
    }

    /**
     * @brief The test's disc: a file from s_disc.
     * @param path Its path.
     * @param size Set to its size.
     * @return A copy, to free, or NULL.
     */
    unsigned char* lom_native_mod_disc_read(const char* path, size_t* size)
    {
        const auto found = s_disc.find(path);

        if (found == s_disc.end())
        {
            return nullptr;
        }

        unsigned char* data = static_cast<unsigned char*>(std::malloc(found->second.size() + 1));
        std::memcpy(data, found->second.data(), found->second.size());
        *size = found->second.size();
        return data;
    }

    /**
     * @brief The test's disc: list s_disc's files under a folder.
     * @param folder The folder, or "" for all.
     * @param found Called with each path.
     * @param context Passed on.
     * @return 0, or -1 when no file is under it.
     */
    int lom_native_mod_disc_list(const char* folder, void (*found)(const char* path, void* context), void* context)
    {
        const std::string prefix = *folder ? std::string(folder) + "/" : std::string();
        int count = 0;

        for (auto file = s_disc.rbegin(); file != s_disc.rend(); ++file)
        {
            if (file->first.compare(0, prefix.size(), prefix) == 0)
            {
                found(file->first.c_str(), context);
                ++count;
            }
        }

        return count ? 0 : -1;
    }

    /**
     * @brief The test's disc: its two scenes, S.IMG and A.IMG.
     * @param scene The scene's number.
     * @return Its path, or NULL past the last.
     */
    const char* lom_native_mod_disc_scene_path(int scene)
    {
        return scene >= 0 && scene < 2 ? s_scene_paths[scene] : nullptr;
    }

    /**
     * @brief The test's disc: "packed:" and the unpacked bytes.
     * @param data The packed file.
     * @param size Its size.
     * @param unpacked_size Set to the unpacked size.
     * @return The unpacked bytes, to free, or NULL.
     */
    unsigned char* lom_native_mod_disc_unpack(const unsigned char* data, size_t size, size_t* unpacked_size)
    {
        const std::string text(reinterpret_cast<const char*>(data), size);

        if (text.compare(0, 7, "packed:") != 0)
        {
            return nullptr;
        }

        *unpacked_size = size - 7;
        unsigned char* unpacked = static_cast<unsigned char*>(std::malloc(*unpacked_size + 1));
        std::memcpy(unpacked, data + 7, *unpacked_size);
        return unpacked;
    }
}

/**
 * @brief Point the game at one of the test mod sets and load it.
 * @param set The set's folder under tests/support/mods.
 * @param game The serial of the game the mods load for; the US one by default.
 * @return How many mods loaded.
 */
static int load(const char* set, const char* game = "SLUS-01013")
{
    const std::string folder = s_mods_root + "/" + set;
    CHECK(setenv("LOM_MODS_DIR", folder.c_str(), 1) == 0);
    return lom_native_mods_start(game);
}

/**
 * @brief Find a loaded mod's index by its id.
 * @param id The mod.
 * @return Its index, or -1 when it isn't loaded.
 */
static int index_of(const char* id)
{
    for (int i = 0; i < lom_native_mods_count(); ++i)
    {
        if (std::strcmp(lom_native_mods_id(i), id) == 0)
        {
            return i;
        }
    }

    return -1;
}

/**
 * @brief Check mods set switches over the player's settings, a later mod
 *        winning, and that stopping the mods gives the switches back.
 * @return 0. A failed check stops the test.
 */
static int switches()
{
    lom_native_switch_set_setting(LOM_SWITCH_SKIP_BATTLE_RESULTS, 1);
    CHECK(load("switches") == 3);
    CHECK(lom_native_mods_refused_count() == 0);
    CHECK(std::strcmp(lom_native_mods_id(0), "always-run") == 0 && std::strcmp(lom_native_mods_id(2), "slow-results") == 0);
    CHECK(std::strcmp(lom_native_mods_version(0), "1.0.0") == 0 && std::strlen(lom_native_mods_digest(0)) == 64);
    CHECK(lom_native_mods_running(0) && !lom_native_mods_running(3));
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && std::strcmp(lom_native_switch_mod(LOM_SWITCH_ALWAYS_RUN), "always-run") == 0);
    CHECK(!lom_native_switch(LOM_SWITCH_SKIP_BATTLE_RESULTS) && std::strcmp(lom_native_switch_mod(LOM_SWITCH_SKIP_BATTLE_RESULTS), "slow-results") == 0);
    CHECK(lom_native_switch_setting(LOM_SWITCH_SKIP_BATTLE_RESULTS) && !lom_native_switch_setting(LOM_SWITCH_ALWAYS_RUN));
    CHECK(lom_native_mods_cards_name() == nullptr);

    lom_native_mods_stop();
    CHECK(lom_native_mods_count() == 0 && lom_native_switch_mod(LOM_SWITCH_ALWAYS_RUN) == nullptr);
    CHECK(!lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && lom_native_switch(LOM_SWITCH_SKIP_BATTLE_RESULTS));
    return 0;
}

/**
 * @brief Check each kind of broken mod is refused with a reason that says what
 *        to fix, and doesn't stop the good one after them from loading.
 * @return 0. A failed check stops the test.
 */
static int refused()
{
    const std::map<std::string, std::string> reasons = {
        {"no-manifest", "has no mod.json"},
        {"not-json", "isn't a JSON object"},
        {"wrong-folder", "says its id is some-other-id"},
        {"no-name", "has no \"name\""},
        {"other-game", "it's for SLPS-01740"},
        {"newer-api", "needs a newer lom-native"},
        {"no-api", "which mod API"},
        {"unknown-switch", "doesn't have: fly"},
        {"switch-not-bool", "has to be true or false"},
        {"script-outside", "isn't a path inside its folder"},
        {"missing-script", "scripts/nope.lua is missing"},
        {"not-lua", "isn't a .lua file"},
        {"Bad_Id", "no mod by that name"},
        {"not-installed", "no mod by that name"},
        {"bad-version", "has to be three numbers"},
        {"author.dotted", "says its id is author.other"},
        {"toggle-old-api", "needs \"api\": 3"},
        {"seed-old-api", "asks for a seed, which needs \"api\": 5"},
    };

    CHECK(load("refused") == 1 && index_of("fine") == 0);
    CHECK(lom_native_mods_refused_count() == static_cast<int>(reasons.size()));

    for (int i = 0; i < lom_native_mods_refused_count(); ++i)
    {
        const std::string line = lom_native_mods_refused(i);
        const std::string id = line.substr(0, line.find(':'));
        const auto reason = reasons.find(id);
        CHECK_DETAIL(reason != reasons.end() && line.find(reason->second) != std::string::npos, line.c_str());
    }

    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check the scripts' sandbox, hooks in order, and that a script that
 *        runs forever, uses too much memory, raises an error or doesn't load
 *        stops on its own while the others carry on.
 * @return 0. A failed check stops the test.
 */
static int scripts()
{
    CHECK(load("scripts") == 6);
    CHECK(lom_native_mods_running(index_of("sandbox")));
    CHECK(!lom_native_mods_running(index_of("does-not-load")));

    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 42);
    lom_native_mods_hook(LOM_MOD_HOOK_FRAME, 0);
    CHECK(!lom_native_mods_running(index_of("runaway")) && !lom_native_mods_running(index_of("hungry")));
    lom_native_mods_hook(LOM_MOD_HOOK_FRAME, 0);
    CHECK(lom_native_mods_running(index_of("broken")));
    lom_native_mods_hook(LOM_MOD_HOOK_BATTLE_START, 0);
    CHECK(!lom_native_mods_running(index_of("broken")));
    lom_native_mods_hook(LOM_MOD_HOOK_BATTLE_END, 0);

    CHECK(lom_native_mods_running(index_of("hooks")) && lom_native_mods_running(index_of("sandbox")));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check math.random in a script follows the game's random numbers, two
 *        15-bit draws for each roll, so a recording replays it the same.
 * @return 0. A failed check stops the test.
 */
static int dice()
{
    lom_native_srand(5);
    const int high = lom_native_rand() & 0x7FFF;
    const int low = lom_native_rand() & 0x7FFF;
    const int expected = 1 + ((high << 15) | low) % 1000;

    CHECK(load("dice") == 1);
    lom_native_srand(5);
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, expected);
    CHECK(lom_native_mods_running(0));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check the game-state calls work inside a hook and only there, and keep
 *        the game's rules: the lucre cap, spending only when there's more, and
 *        healing up to the maximum without bringing anyone back.
 * @return 0. A failed check stops the test.
 */
static int api()
{
    CHECK(load("api") == 1 && lom_native_mods_running(0));
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 7);
    CHECK(lom_native_mods_running(0));
    CHECK(s_money == 1100 && s_hp[0] == 50 && s_hp[2] == 0);
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Find the newest notice about something.
 * @param subject What it's about.
 * @return Its place, or -1 when there's none.
 */
static int notice_about(const char* subject)
{
    for (int i = lom_native_notice_count() - 1; i >= 0; --i)
    {
        if (std::strcmp(lom_native_notice_subject(i), subject) == 0)
        {
            return i;
        }
    }

    return -1;
}

/**
 * @brief Check refused and stopped mods are put on screen: a refusal with its
 *        reason, a stop with only the first line of its error, and only the
 *        newest few kept.
 * @return 0. A failed check stops the test.
 */
static int notices()
{
    load("refused");
    const int refused = notice_about("not-lua");
    CHECK(refused >= 0 && lom_native_notice_kind(refused) == LOM_NOTICE_MOD_REFUSED);
    CHECK(std::strstr(lom_native_notice_detail(refused), "isn't a .lua file") != nullptr);
    CHECK(lom_native_notice_count() == 8 && notice_about("no-manifest") < 0 && notice_about("fine") < 0);

    load("scripts");
    lom_native_mods_hook(LOM_MOD_HOOK_FRAME, 0);
    lom_native_mods_hook(LOM_MOD_HOOK_BATTLE_START, 0);
    const int stopped = notice_about("broken");
    CHECK(stopped >= 0 && lom_native_notice_kind(stopped) == LOM_NOTICE_MOD_STOPPED);
    CHECK(std::strcmp(lom_native_notice_detail(stopped), "battle_start: scripts/main.lua:2: this mod breaks on purpose") == 0);
    CHECK(notice_about("does-not-load") >= 0 && notice_about("runaway") >= 0);
    CHECK(lom_native_notice_number(lom_native_notice_count() - 1) > lom_native_notice_number(0));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check the mod API is what its version says: the build's mod_api has a
 *        list here, scripts and mod.json get exactly that, and each version
 *        keeps all of the one before, since mod APIs only grow. Adding a hook,
 *        a lom call or a mod.json field means raising mod_api and adding the
 *        new version's list.
 * @return 0. A failed check stops the test.
 */
static int surface()
{
    const auto expected = s_api_versions.find(lom::mods::mod_api);
    CHECK_DETAIL(expected != s_api_versions.end(), "mod_api has no list in s_api_versions; add what the new version has");
    std::vector<std::string> listed = lom::mods::ModScripts::api_surface();
    const std::vector<std::string> fields = lom::mods::manifest_surface();
    listed.insert(listed.end(), fields.begin(), fields.end());
    const std::set<std::string> actual(listed.begin(), listed.end());

    for (const std::string& name : actual)
    {
        if (!expected->second.count(name))
        {
            std::fprintf(stderr, "%s is new: raise mod_api and list it under the new version\n", name.c_str());
        }
    }

    for (const std::string& name : expected->second)
    {
        if (!actual.count(name))
        {
            std::fprintf(stderr, "%s is gone, and a mod API only grows\n", name.c_str());
        }
    }

    CHECK(actual == expected->second);

    for (auto later = std::next(s_api_versions.begin()); later != s_api_versions.end(); ++later)
    {
        const std::set<std::string>& before = std::prev(later)->second;
        CHECK_DETAIL(std::includes(later->second.begin(), later->second.end(), before.begin(), before.end()), "a later mod API dropped something");
    }

    return 0;
}

/**
 * @brief Check the example mods that come with lom-native load the way the
 *        launcher starts the game, from the bundled folder, and turn on their
 *        switches, on both the US and the Japanese game, except Japanese
 *        balance, which is only for the US game.
 * @return 0. A failed check stops the test.
 */
static int examples()
{
    CHECK(setenv("LOM_BUNDLED_MODS_DIR", s_examples_root.c_str(), 1) == 0);
    CHECK(load("examples") == 3 && lom_native_mods_refused_count() == 0);

    for (int i = 0; i < lom_native_mods_count(); ++i)
    {
        CHECK_DETAIL(lom_native_mods_running(i), lom_native_mods_id(i));
    }

    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && lom_native_switch(LOM_SWITCH_SKIP_BATTLE_RESULTS));
    CHECK(lom_native_switch(LOM_SWITCH_NO_NATURAL_HEALING));
    CHECK(std::strcmp(lom_native_switch_mod(LOM_SWITCH_NO_NATURAL_HEALING), "no-natural-healing") == 0);
    lom_native_mods_stop();

    CHECK(load("examples", "SLPS-02170") == 3 && lom_native_mods_refused_count() == 0);
    lom_native_mods_stop();

    for (const char* game : {"SLUS-01013", "SLPS-02170"})
    {
        CHECK(load("skip-movies", game) == 1 && lom_native_switch(LOM_SWITCH_SKIP_MOVIES));
        lom_native_mods_stop();
        CHECK(load("skip-battles", game) == 1 && lom_native_switch(LOM_SWITCH_WIN_REGULAR_BATTLES) && lom_native_switch(LOM_SWITCH_WIN_BOSS_BATTLES));
        CHECK(lom_native_switch(LOM_SWITCH_SKIP_BATTLE_RESULTS) && !lom_native_switch(LOM_SWITCH_NO_REGULAR_BATTLES));
        lom_native_mods_stop();
        CHECK(load("quick-room-changes", game) == 1 && lom_native_switch(LOM_SWITCH_QUICK_ROOM_CHANGES) && lom_native_mod_toggles_count() == 1);
        lom_native_mods_stop();
    }

    CHECK(load("japanese-balance") == 1 && lom_native_switch(LOM_SWITCH_JAPANESE_BALANCE));
    lom_native_mods_stop();
    CHECK(load("japanese-balance", "SLPS-02170") == 0 && lom_native_mods_refused_count() == 1 && !lom_native_switch(LOM_SWITCH_JAPANESE_BALANCE));
    lom_native_mods_stop();

    return 0;
}

/**
 * @brief Check mods with scripts get a card folder of their own, named the same
 *        each time for the same mods.
 * @return 0. A failed check stops the test.
 */
static int cards()
{
    load("dice");
    const std::string first = lom_native_mods_cards_name() ? lom_native_mods_cards_name() : "";
    load("dice");
    CHECK(first.size() == 17 && first.compare(0, 5, "mods-") == 0 && first == lom_native_mods_cards_name());
    load("switches");
    CHECK(lom_native_mods_cards_name() == nullptr);
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check a mod loads only on the games its mod.json names, one serial
 *        or a list, and that one for the other game says which it's for.
 * @return 0. A failed check stops the test.
 */
static int games()
{
    CHECK(load("games") == 2 && index_of("both-games") == 0 && index_of("us-only") == 1);
    CHECK(lom_native_mods_refused_count() == 1);
    CHECK_DETAIL(std::strstr(lom_native_mods_refused(0), "jp-only: it's for SLPS-02170, and this is the North American Legend of Mana (SLUS-01013)") != nullptr,
                 lom_native_mods_refused(0));
    lom_native_mods_stop();

    CHECK(load("games", "SLPS-02170") == 2 && index_of("both-games") == 0 && index_of("jp-only") == 1);
    CHECK(lom_native_mods_refused_count() == 1);
    CHECK_DETAIL(std::strstr(lom_native_mods_refused(0), "us-only: it's for SLUS-01013, and this is the Japanese Legend of Mana (SLPS-02170)") != nullptr,
                 lom_native_mods_refused(0));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check what each mod.json says about the others decides which mods
 *        run, in the order mods.ini has: one whose requirement is missing or
 *        too old is refused, as is one needing a mod that's refused, and the
 *        lower of two that are incompatible; one using these fields with an
 *        older "api" is refused too. Ranges and versions are read right.
 * @return 0. A failed check stops the test.
 */
static int relations()
{
    const std::map<std::string, std::string> reasons = {
        {"needs-newer", "it needs base (>=2.0.0), and base is 1.2.0"},
        {"needs-ghost", "it needs ghost, which isn't on"},
        {"needs-chain", "it needs needs-ghost"},
        {"clash-b", "it can't be on with clash-a, higher in the list"},
        {"old-api", "needs \"api\": 2"},
    };

    CHECK(load("relations") == 5);
    CHECK(index_of("order-first") == 0 && index_of("base") == 1 && index_of("needs-base") == 2 && index_of("clash-a") == 3 && index_of("optional-old") == 4);
    CHECK(lom_native_mods_refused_count() == static_cast<int>(reasons.size()));

    for (int i = 0; i < lom_native_mods_refused_count(); ++i)
    {
        const std::string line = lom_native_mods_refused(i);
        const auto reason = reasons.find(line.substr(0, line.find(':')));
        CHECK_DETAIL(reason != reasons.end() && line.find(reason->second) != std::string::npos, line.c_str());
    }

    lom_native_mods_stop();

    using lom::mods::in_range;
    using lom::mods::parse_version;
    CHECK(!parse_version("1.0") && !parse_version("1.0.0.0") && !parse_version("v1.0.0") && !parse_version("1..0"));
    CHECK(parse_version("10.20.30") && parse_version("10.20.30")->minor == 20);
    CHECK(in_range(*parse_version("1.4.0"), ">=1.2.0 <2.0.0") && !in_range(*parse_version("2.0.0"), ">=1.2.0 <2.0.0"));
    CHECK(in_range(*parse_version("1.2.3"), "1.2.3") && !in_range(*parse_version("1.2.4"), "=1.2.3") && in_range(*parse_version("0.0.1"), "*"));
    CHECK(lom::mods::valid_range(">1.0.0 <=1.9.9") && !lom::mods::valid_range("~1.0") && !lom::mods::valid_range(""));
    CHECK(lom::mods::valid_mod_id("author.mod-name") && !lom::mods::valid_mod_id("author..mod") && !lom::mods::valid_mod_id(".mod"));
    return 0;
}

/**
 * @brief Check the mods that ask for a switch in F1 get one, and only those:
 *        turning a mod off there takes its switches away and stops its hooks,
 *        and turning it back on brings them back. A mod turned off is kept off
 *        in mods.ini, with an "off=" line the launcher's Mods window shows,
 *        leaving its list of mods and the rest of the file as they are, and
 *        the next game starts it off.
 * @return 0. A failed check stops the test.
 */
static int toggles()
{
    s_money = 1000;
    CHECK(load("toggles") == 3 && lom_native_mod_toggles_count() == 2);
    CHECK(std::strcmp(lom_native_mod_toggles_id(0), "runner") == 0 && std::strcmp(lom_native_mod_toggles_name(1), "Earner") == 0);
    CHECK(std::strcmp(lom_native_mod_toggles_description(0), "A test mod.") == 0 && lom_native_mod_toggles_wanted(0));
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && lom_native_switch(LOM_SWITCH_SKIP_MOVIES));

    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 1);
    CHECK(s_money == 1010);

    CHECK(written_list("toggles") == "(unwritten)");

    lom_native_mod_toggles_set(0, 0);
    CHECK(written_list("toggles") == "runner\nearner\nfixed\noff=runner\n");
    lom_native_mod_toggles_set(1, 0);
    CHECK(written_list("toggles") == "runner\nearner\nfixed\noff=runner\noff=earner\n");
    CHECK(!lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && lom_native_switch_mod(LOM_SWITCH_ALWAYS_RUN) == nullptr && lom_native_switch(LOM_SWITCH_SKIP_MOVIES));
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 2);
    CHECK(s_money == 1010);

    lom_native_mod_toggles_set(1, 1);
    CHECK(written_list("toggles") == "runner\nearner\nfixed\noff=runner\n");
    lom_native_mod_toggles_set(0, 1);
    CHECK(written_list("toggles") == "runner\nearner\nfixed\n");
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && std::strcmp(lom_native_switch_mod(LOM_SWITCH_ALWAYS_RUN), "runner") == 0);
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 3);
    CHECK(s_money == 1020);

    lom_native_mods_stop();
    CHECK(lom_native_mod_toggles_count() == 0);

    CHECK(setenv("LOM_BUNDLED_MODS_DIR", (s_mods_root + "/toggles").c_str(), 1) == 0);
    CHECK(load("toggles-kept") == 2 && lom_native_mod_toggles_count() == 1);
    lom_native_mod_toggles_set(0, 0);
    CHECK(written_list("toggles-kept") == "# Picked in the launcher\nfixed\nrunner\nseed=42\noff=runner\n");
    lom_native_mod_toggles_set(0, 1);
    CHECK(written_list("toggles-kept") == "# Picked in the launcher\nfixed\nrunner\nseed=42\n");
    lom_native_mods_stop();

    s_money = 1000;
    CHECK(load("toggles-off") == 3 && lom_native_mod_toggles_count() == 2);
    CHECK(lom_native_mod_toggles_wanted(0) && !lom_native_mod_toggles_wanted(1));
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && written_list("toggles-off") == "(unwritten)");
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 1);
    CHECK(s_money == 1000);
    lom_native_mod_toggles_set(1, 1);
    CHECK(written_list("toggles-off") == "runner\nearner\nfixed\n");
    lom_native_mods_stop();
    CHECK(unsetenv("LOM_BUNDLED_MODS_DIR") == 0);
    return 0;
}

/**
 * @brief Find whether some refused mod's reason has a piece of text in it.
 * @param id The mod.
 * @param text The text.
 * @return True when it does.
 */
static bool refused_because(const char* id, const char* text)
{
    for (int i = 0; i < lom_native_mods_refused_count(); ++i)
    {
        const std::string reason = lom_native_mods_refused(i);

        if (reason.rfind(std::string(id) + ": ", 0) == 0 && reason.find(text) != std::string::npos)
        {
            return true;
        }
    }

    return false;
}

/**
 * @brief Check a mod's options: F1 can read each one and its choices, each
 *        starts on its default or the player's preferred choice (given before
 *        or after the mods start), the chosen choice's switches count only
 *        while the mod is on, and mod.json's options are checked.
 * @return 0. A failed check stops the test.
 */
static int options()
{
    lom_native_mod_options_prefer("picker", "mode", "second");
    CHECK(load("options") == 1 && lom_native_mod_options_count() == 2);
    CHECK(std::strcmp(lom_native_mod_options_mod(0), "picker") == 0 && std::strcmp(lom_native_mod_options_id(0), "speed") == 0);
    CHECK(std::strcmp(lom_native_mod_options_name(0), "Speed") == 0 && std::strcmp(lom_native_mod_options_description(0), "How fast.") == 0);
    CHECK(lom_native_mod_options_choice_count(0) == 2 && std::strcmp(lom_native_mod_options_choice_id(0, 0), "slow") == 0);
    CHECK(std::strcmp(lom_native_mod_options_choice_name(0, 1), "Fast") == 0 && std::strcmp(lom_native_mod_options_choice_description(0, 1), "Runs.") == 0);
    CHECK(lom_native_mod_options_chosen(0) == 1 && lom_native_mod_options_chosen(1) == 1);
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && !lom_native_switch(LOM_SWITCH_SKIP_MOVIES));

    lom_native_mod_options_choose(0, 0);
    CHECK(!lom_native_switch(LOM_SWITCH_ALWAYS_RUN) && lom_native_switch(LOM_SWITCH_SKIP_MOVIES));
    CHECK(std::strcmp(lom_native_switch_mod(LOM_SWITCH_SKIP_MOVIES), "picker") == 0);
    lom_native_mod_toggles_set(0, 0);
    CHECK(!lom_native_switch(LOM_SWITCH_SKIP_MOVIES));
    lom_native_mod_toggles_set(0, 1);
    CHECK(lom_native_switch(LOM_SWITCH_SKIP_MOVIES));

    lom_native_mod_options_prefer("picker", "speed", "fast");
    CHECK(lom_native_mod_options_chosen(0) == 1 && lom_native_switch(LOM_SWITCH_ALWAYS_RUN));
    lom_native_mod_options_prefer("picker", "speed", "sideways");
    lom_native_mod_options_choose(0, 5);
    CHECK(lom_native_mod_options_chosen(0) == 1 && lom_native_mod_options_chosen(7) == -1 && lom_native_mod_options_name(7) == nullptr);

    lom_native_mods_stop();
    CHECK(lom_native_mod_options_count() == 0 && !lom_native_switch(LOM_SWITCH_ALWAYS_RUN));

    CHECK(load("options-wrong") == 0);
    CHECK(refused_because("old-api", "options, which need \"api\": 4"));
    CHECK(refused_because("one-choice", "two or more choices"));
    CHECK(refused_because("bad-default", "\"default\" has to be the id of one of its choices"));
    CHECK(refused_because("same-choice", "two choices called a"));
    CHECK(refused_because("bad-id", "lowercase letters, digits and underscores"));
    CHECK(refused_because("unknown-switch", "a switch this lom-native doesn't have: fly"));
    CHECK(refused_because("kept-old-api", "its option x is kept per game, which needs \"api\": 6"));
    CHECK(refused_because("kept-not-bool", "its option x's \"per_game\" has to be true or false"));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check the keeper mod's option is on a choice right now, as lom.option gives it.
 * @param option The option's id.
 * @param choice The choice's id.
 * @return Whether it's on that choice.
 */
static bool keeper_on(const char* option, const char* choice)
{
    const char* found = lom_native_mods_option("keeper", option);
    return found && std::strcmp(found, choice) == 0;
}

/**
 * @brief The choices a game keeps, as a save gets them.
 * @param game_id The game.
 * @return Its lines.
 */
static std::string kept_choices(unsigned game_id)
{
    char text[256];
    const int length = lom_native_mods_save_choices(game_id, text, sizeof(text));
    return std::string(text, static_cast<std::size_t>(length > 0 ? length : 0));
}

/**
 * @brief Check options a game keeps: a new game takes the choice F1 is on and keeps it, with its switches, whatever F1
 *        says later; another option still follows F1; the choices go into a save and come back with it, a choice the
 *        mod no longer has gives way to F1's, and another mod's choices are kept as they are; and lom.option gives the
 *        choice that counts, and stops a mod that asks for an option it hasn't got.
 * @return 0. A failed check stops the test.
 */
static int options_kept()
{
    CHECK(load("options-kept") == 1);
    CHECK_DETAIL(lom_native_mods_running(0), notice_about("keeper") >= 0 ? lom_native_notice_detail(notice_about("keeper")) : "");
    const int doors = lom_native_mod_options_find("keeper", "doors");
    const int speed = lom_native_mod_options_find("keeper", "speed");
    CHECK(doors >= 0 && speed >= 0 && lom_native_mod_options_per_game(doors) && !lom_native_mod_options_per_game(speed));
    CHECK(lom_native_mod_options_find("keeper", "nope") < 0 && lom_native_mods_option("keeper", "nope") == nullptr);
    CHECK(keeper_on("doors", "off") && lom_native_mod_options_game_choice(doors) == -1 && kept_choices(7).empty());

    lom_native_mod_options_choose(doors, 1);
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN));
    lom_native_mods_game_start(7, 0);
    CHECK(lom_native_mod_options_game_choice(doors) == 1 && keeper_on("doors", "local"));
    lom_native_mod_options_choose(doors, 0);
    lom_native_mod_options_choose(speed, 1);
    CHECK(keeper_on("doors", "local") && keeper_on("speed", "fast") && lom_native_mod_options_chosen(doors) == 0);
    CHECK(lom_native_switch(LOM_SWITCH_ALWAYS_RUN));
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 2);
    CHECK(lom_native_mods_running(0));
    CHECK(kept_choices(7) == "keeper:doors=local\n");
    char small[8];
    CHECK(lom_native_mods_save_choices(7, small, sizeof(small)) == 0);

    const std::string saved = "other:mode=x\nkeeper:doors=off\nnot a choice\n";
    lom_native_mods_choices_loaded(8, saved.data(), static_cast<int>(saved.size()));
    lom_native_mod_options_choose(doors, 1);
    lom_native_mods_game_start(8, 0);
    CHECK(keeper_on("doors", "off") && !lom_native_switch(LOM_SWITCH_ALWAYS_RUN));
    CHECK(kept_choices(8) == "keeper:doors=off\nother:mode=x\n");

    const std::string gone = "keeper:doors=gone\n";
    lom_native_mods_choices_loaded(9, gone.data(), static_cast<int>(gone.size()));
    lom_native_mods_game_start(9, 0);
    CHECK(keeper_on("doors", "local") && kept_choices(9) == "keeper:doors=local\n");

    lom_native_mod_options_choose(doors, 0);
    lom_native_mods_game_start(8, 0);
    CHECK(keeper_on("doors", "off"));
    lom_native_mods_game_start(7, 0);
    CHECK(keeper_on("doors", "local") && lom_native_switch(LOM_SWITCH_ALWAYS_RUN));
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 1);
    CHECK(!lom_native_mods_running(0));
    CHECK(std::strstr(lom_native_notice_detail(notice_about("keeper")), "there's no option nope") != nullptr);

    lom_native_mods_stop();
    CHECK(lom_native_mod_options_count() == 0 && kept_choices(7).empty());
    return 0;
}

/**
 * @brief Check the mod API 5 calls that don't need a game: lom.game, reading
 *        the disc (only the disc), unpacking, byte buffers and seeded random
 *        numbers, whose sequence is PCG32's and doesn't touch the game's own
 *        random numbers. The test mod's script checks each one as it starts.
 * @return 0. A failed check stops the test.
 */
static int api5()
{
    lom_native_srand(11);
    const int first = lom_native_rand();
    lom_native_srand(11);
    CHECK(load("api5") == 1);
    CHECK(lom_native_mods_running(0));
    CHECK(lom_native_rand() == first);
    CHECK(!lom_native_mod_seed_wanted());
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check seeds: mods.ini's seed starts a new game, a save's seed comes
 *        back with its game, a game keeps its seed, a game without one gets
 *        the fallback when mods.ini has none, only mods that ask get it, and
 *        game_start gets a bigger budget than other hooks.
 * @return 0. A failed check stops the test.
 */
static int seeds()
{
    std::uint32_t seed = 0;
    CHECK(load("seeds") == 3 && lom_native_mods_refused_count() == 0);
    CHECK(lom_native_mod_seed_wanted() && lom_native_mods_seed_setting(&seed) && seed == 4000123456u);
    CHECK(!lom_native_mod_seed_current(&seed));
    CHECK(!lom_native_mods_save_seed(7, &seed));

    lom_native_mods_game_start(7, 99);
    CHECK(lom_native_mod_seed_current(&seed) && seed == 4000123456u);
    CHECK(lom_native_mods_save_seed(7, &seed) && seed == 4000123456u);
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 123456);
    CHECK(lom_native_mods_running(index_of("shuffler")) && lom_native_mods_running(index_of("plain")));
    CHECK(lom_native_mods_running(index_of("thinker")));

    lom_native_mods_save_loaded(8, 555);
    lom_native_mods_game_start(8, 99);
    CHECK(lom_native_mod_seed_current(&seed) && seed == 555);
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 555);
    CHECK(lom_native_mods_running(index_of("shuffler")));

    lom_native_mods_game_start(7, 1);
    CHECK(lom_native_mod_seed_current(&seed) && seed == 4000123456u);
    CHECK(!lom_native_mods_save_seed(10, &seed));

    lom_native_mods_hook(LOM_MOD_HOOK_FRAME, 0);
    CHECK(!lom_native_mods_running(index_of("thinker")) && lom_native_mods_running(index_of("shuffler")));
    lom_native_mods_stop();

    CHECK(load("seeds-random") == 1 && !lom_native_mods_seed_setting(&seed));
    lom_native_mods_game_start(9, 777);
    CHECK(lom_native_mod_seed_current(&seed) && seed == 777);
    lom_native_mods_hook(LOM_MOD_HOOK_SCENE_ENTER, 777);
    CHECK(lom_native_mods_running(0));
    lom_native_mods_stop();

    CHECK(load("api5") == 1 && !lom_native_mod_seed_wanted());
    lom_native_mods_game_start(7, 99);
    CHECK(!lom_native_mod_seed_current(&seed) && !lom_native_mods_save_seed(7, &seed));
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check file_load: mods change a file in order, each seeing the one
 *        before's change; a file no mod changes is left alone; and a mod that
 *        changes a file's length stops, leaving the file as it was.
 * @return 0. A failed check stops the test.
 */
static int files()
{
    CHECK(load("files") == 3);
    unsigned char a[] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'};
    CHECK(lom_native_mods_file_load("ANA/MAPINFO/A.IMG", a, 8) == 1);
    CHECK(std::memcmp(a,
                      "AZ\xEF\xBE"
                      "EFGH",
                      8) == 0);
    CHECK(lom_native_mods_running(index_of("second")));

    unsigned char c[] = {'C', 'C'};
    CHECK(lom_native_mods_file_load("ANA/INFO_BON/C.IMG", c, 2) == 0 && c[0] == 'C');

    unsigned char b[] = {'B', 'B', 'B', 'B'};
    CHECK(lom_native_mods_file_load("ANA/MAPINFO/B.IMG", b, 4) == 0 && std::memcmp(b, "BBBB", 4) == 0);
    CHECK(!lom_native_mods_running(index_of("liar")) && lom_native_mods_running(index_of("changer")));
    lom_native_mods_stop();

    CHECK(lom_native_mods_file_load("ANA/MAPINFO/A.IMG", a, 8) == 0);
    return 0;
}

/**
 * @brief Check artifact_award: a mod swaps a land for another, a later mod
 *        gets the swapped one, and one that answers with a land that doesn't
 *        exist stops, leaving the game's own.
 * @return 0. A failed check stops the test.
 */
static int artifacts()
{
    CHECK(load("artifacts") == 2);
    CHECK(lom_native_mods_artifact_award(3, 64) == 9);
    CHECK(lom_native_mods_artifact_award(4, 64) == 4);
    CHECK(lom_native_mods_running(index_of("wrong")));
    CHECK(lom_native_mods_artifact_award(5, 64) == 5);
    CHECK(!lom_native_mods_running(index_of("wrong")) && lom_native_mods_running(index_of("swapper")));
    CHECK(lom_native_mods_artifact_award(3, 64) == 9);
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check lom.overlay, lom.items and lom.text on both games, through the mods' own scripts, and that an edit a
 *        mod plans from an overlay table's offset changes FIELD as it loads.
 * @return 0. A failed check stops the test.
 */
static int game_data()
{
    CHECK(load("gamedata") == 1);
    CHECK_DETAIL(lom_native_mods_running(0), notice_about("tables") >= 0 ? lom_native_notice_detail(notice_about("tables")) : "");
    lom_native_mods_game_start(1, 0);

    std::string field = s_field_overlay;
    const std::uint32_t level = lom_overlay_table_find("monster_levels")->offset[LOM_GAME_US] + 3;
    CHECK(field[level] == 4);
    CHECK(lom_native_mods_file_load("BIN/FIELD.BIN", reinterpret_cast<unsigned char*>(field.data()), static_cast<int>(field.size())) == 1);
    CHECK(field[level] == 50);
    lom_native_mods_stop();

    CHECK(load("gamedata-jp", "SLPS-02170") == 1);
    CHECK_DETAIL(lom_native_mods_running(0), notice_about("tables-jp") >= 0 ? lom_native_notice_detail(notice_about("tables-jp")) : "");
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check lom.scenes: the scenes' paths by number and back, and a scene file read into tables with each value's
 *        offset, all checked by the mod's own script, which stops the mod if one is wrong.
 * @return 0. A failed check stops the test.
 */
static int scenes()
{
    CHECK(load("scenes") == 1);
    CHECK_DETAIL(lom_native_mods_running(0), notice_about("reader") >= 0 ? lom_native_notice_detail(notice_about("reader")) : "");
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check lom.edit: edits are only planned in game_start and made as the file loads, without a file_load hook; a
 *        mod's later edit goes on top of its own earlier one; a mod whose edit overlaps another mod's stops, and none of
 *        its edits are made; a mod whose edit doesn't fit in the file stops when it loads, leaving the file as it was;
 *        and the next game forgets the last one's edits.
 * @return 0. A failed check stops the test.
 */
static int edits()
{
    CHECK(load("edits") == 3);
    unsigned char a[] = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H'};
    CHECK(lom_native_mods_file_load("ANA/MAPINFO/A.IMG", a, 8) == 0);

    lom_native_mods_game_start(1, 0);
    CHECK_DETAIL(lom_native_mods_running(index_of("planner")), notice_about("planner") >= 0 ? lom_native_notice_detail(notice_about("planner")) : "");
    CHECK(!lom_native_mods_running(index_of("clasher")) && lom_native_mods_running(index_of("late")));
    CHECK(std::strstr(lom_native_notice_detail(notice_about("clasher")), "overlaps one planner made at 0x2") != nullptr);
    CHECK(lom_native_mods_file_load("ANA/MAPINFO/A.IMG", a, 8) == 1);
    CHECK(std::memcmp(a, "AB\xEF\xBE" "EX\xFFH", 8) == 0);

    unsigned char b[] = {'B', 'B', 'B', 'B'};
    CHECK(lom_native_mods_file_load("ANA/MAPINFO/B.IMG", b, 4) == 0 && std::memcmp(b, "BBBB", 4) == 0);
    CHECK(!lom_native_mods_running(index_of("late")));
    CHECK(std::strstr(lom_native_notice_detail(notice_about("late")), "past the end of the file, which has 4") != nullptr);

    lom_native_mods_game_start(2, 0);
    std::memcpy(a, "ABCDEFGH", 8);
    CHECK(lom_native_mods_file_load("ANA/MAPINFO/A.IMG", a, 8) == 0 && std::memcmp(a, "ABCDEFGH", 8) == 0);
    lom_native_mods_stop();
    return 0;
}

/**
 * @brief Check a mod's language pack: it's read and offered, one to a language in load order, and put in use only once
 *        the player chooses its language, the choice kept while its mod is off; its tables and strings are found by
 *        name and key whatever order its file has them in, stopping the mods puts none in use, and each kind of broken
 *        pack is refused with a reason that says what to fix.
 * @return 0. A failed check stops the test.
 */
static int text()
{
    const std::map<std::string, std::string> reasons = {
        {"text-old-api", "brings a language pack (\"text\"), which needs \"api\": 7"},
        {"text-missing", "text/nope.json is missing"},
        {"text-not-json-file", "text/pack.txt isn't a .json file"},
        {"text-bad-language", "needs a \"language\" tag"},
        {"text-no-name", "needs the language's \"name\""},
        {"text-bad-items", "has to have {material} and {type} in it once each"},
        {"text-not-object", "text/pack.json isn't a JSON object"},
        {"text-bad-table", "\"mid_menu\" has to be an object of keys and strings"},
        {"text-bad-string", "has a \"0\" that isn't a string"},
        {"text-empty", "has no tables"},
    };

    CHECK(load("text") == 2 && index_of("pt") == 0 && index_of("es") == 1);
    CHECK(lom_native_mods_refused_count() == static_cast<int>(reasons.size()));

    for (int i = 0; i < lom_native_mods_refused_count(); ++i)
    {
        const std::string line = lom_native_mods_refused(i);
        const std::string id = line.substr(0, line.find(':'));
        const auto reason = reasons.find(id);
        CHECK_DETAIL(reason != reasons.end() && line.find(reason->second) != std::string::npos, line.c_str());
    }

    CHECK(lom_native_text_pack() == nullptr && lom_native_text_pack_count() == 2);
    CHECK(std::strcmp(lom_native_text_pack_at(0)->language, "pt-BR") == 0 && std::strcmp(lom_native_text_pack_at(1)->language, "es") == 0);

    lom_native_text_pack_choose("es");
    const LomTextPack* pack = lom_native_text_pack();
    CHECK(pack && std::strcmp(pack->language, "es") == 0 && std::strcmp(pack->item_names, "{material} {type}") == 0);

    lom_native_mod_toggles_set(0, 0);
    CHECK(lom_native_text_pack() == nullptr && lom_native_text_pack_count() == 1 && std::strcmp(lom_native_text_pack_chosen(), "es") == 0);
    lom_native_mod_toggles_set(0, 1);
    CHECK(lom_native_text_pack() && std::strcmp(lom_native_text_pack()->language, "es") == 0);

    lom_native_text_pack_choose("pt-BR");
    pack = lom_native_text_pack();
    CHECK(pack && std::strcmp(pack->language, "pt-BR") == 0 && std::strcmp(pack->name, "Portugu\xC3\xAAs (Brasil)") == 0);
    CHECK(std::strcmp(pack->item_names, "{type} de {material}") == 0 && pack->table_count == 2);
    const LomTextPackTable* scene = lom_native_text_pack_table(pack, "mid_menu");
    CHECK(scene && scene->count == 2 && std::strcmp(scene->strings[0].key, "0") == 0);
    const LomTextPackString* hello = lom_native_text_pack_string(scene, "0");
    CHECK(hello && std::strcmp(hello->text, "Ol\xC3\xA1") == 0);
    CHECK(lom_native_text_pack_string(scene, "2") == nullptr && lom_native_text_pack_table(pack, "nope") == nullptr);
    CHECK(lom_native_text_pack_string(lom_native_text_pack_table(pack, "itemname"), "item_1A:") != nullptr);

    lom_native_text_pack_choose(nullptr);
    CHECK(lom_native_text_pack() == nullptr && lom_native_text_pack_chosen()[0] == 0);
    lom_native_text_pack_choose("pt-BR");
    lom_native_mods_stop();
    CHECK(lom_native_text_pack() == nullptr && lom_native_text_pack_count() == 0);
    return 0;
}

/**
 * @brief Check a language pack written as JSON, as lom --export-text writes one, reads back as the same pack: its
 *        strings in order of their keys' numbers so a scene reads in order, and quotes, backslashes, line breaks,
 *        other control characters and letters past ASCII coming back as they were.
 * @return 0. A failed check stops the test.
 */
static int text_json()
{
    const LomTextPackString words[] = {{"itemname_0A", "Knife"}, {"itemname_100", "Past"}, {"itemname_FF", "Last"}};
    const LomTextPackString lines[] = {{"10", "One\nand \"two\" \\ \x01"}, {"2", "Ol\xC3\xA1"}};
    const LomTextPackTable tables[] = {{"itemname", words, 3}, {"mid_menu", lines, 2}};
    const LomTextPack pack = {"en", "English", "{material}{type}", tables, 2};
    const std::string json = lom::mods::TextPackFile::json(pack);

    CHECK(json.find("\"itemname_0A\"") < json.find("\"itemname_FF\"") && json.find("\"itemname_FF\"") < json.find("\"itemname_100\""));
    CHECK(json.find("\"2\"") < json.find("\"10\"") && json.find("\"itemname\"") < json.find("\"mid_menu\""));
    CHECK(json.find("One\\nand \\\"two\\\" \\\\ \\u0001") != std::string::npos);

    ModFilesProviderFake files;
    files.add_file("en/text/en.json", json);
    const lom::mods::ModText text = {"text/en.json", "en", "English", "{material}{type}"};
    std::string error;
    const std::unique_ptr<lom::mods::TextPackFile> read = lom::mods::TextPackFile::read("en", text, error);
    CHECK_DETAIL(read && read->string_count() == 5, error.c_str());

    for (const LomTextPackTable& table : tables)
    {
        for (std::size_t i = 0; i < table.count; ++i)
        {
            const LomTextPackString* found = lom_native_text_pack_string(lom_native_text_pack_table(read->pack(), table.name), table.strings[i].key);
            CHECK_DETAIL(found && std::strcmp(found->text, table.strings[i].text) == 0, table.strings[i].key);
        }
    }

    return 0;
}

/**
 * @brief Check that with 64 languages offered, as many as F1's Language holds, a later pack in one of them still takes
 *        the earlier one's place, and a pack in a 65th language is left out.
 * @return 0. A failed check stops the test.
 */
static int text_offer()
{
    static char languages[65][8];
    static LomTextPack packs[66];
    const LomTextPack* offered[66];

    for (int i = 0; i < 65; ++i)
    {
        std::snprintf(languages[i], sizeof(languages[i]), "x%02d", i);
        packs[i] = {languages[i], languages[i], "{material}{type}", nullptr, 0};
    }

    packs[65] = {languages[0], "Later", "{material}{type}", nullptr, 0};

    for (int i = 0; i < 64; ++i)
    {
        offered[i] = &packs[i];
    }

    offered[64] = &packs[64];
    offered[65] = &packs[65];
    lom_native_text_pack_offer(offered, 66);

    CHECK(lom_native_text_pack_count() == 64);
    CHECK(lom_native_text_pack_at(0) == &packs[65] && lom_native_text_pack_at(63) == &packs[63]);
    lom_native_text_pack_offer(nullptr, 0);
    return 0;
}

/**
 * @brief Check a language pack bigger than 32 MB is refused for its size before any of it is read.
 * @return 0. A failed check stops the test.
 */
static int text_too_big()
{
    class BigFiles : public ModFilesProviderFake
    {
      public:
        bool read(const std::filesystem::path& path, std::string& bytes) override
        {
            ++reads;
            return ModFilesProviderFake::read(path, bytes);
        }

        std::optional<std::uintmax_t> size(const std::filesystem::path&) override
        {
            return std::uintmax_t{33} * 1024 * 1024;
        }

        int reads = 0;
    };

    BigFiles files;
    files.add_file("big/text/big.json", "{}");
    const lom::mods::ModText text = {"text/big.json", "xx", "Big", "{material}{type}"};
    std::string error;
    const std::unique_ptr<lom::mods::TextPackFile> read = lom::mods::TextPackFile::read("big", text, error);

    CHECK_DETAIL(!read && error.find("bigger than 32 MB") != std::string::npos, error.c_str());
    CHECK(files.reads == 0);
    return 0;
}

int main(int argc, char** argv)
{
    CHECK(argc == 4);
    s_mods_root = argv[2];
    s_examples_root = argv[3];
    const std::map<std::string, int (*)()> cases = {
        {"switches", switches},   {"refused", refused},     {"scripts", scripts}, {"dice", dice},   {"api", api},
        {"examples", examples},   {"notices", notices},     {"surface", surface}, {"cards", cards}, {"games", games},
        {"relations", relations}, {"toggles", toggles},     {"options", options}, {"api5", api5},   {"seeds", seeds},
        {"files", files},         {"artifacts", artifacts}, {"scenes", scenes}, {"game-data", game_data}, {"edits", edits},
        {"options-kept", options_kept}, {"text", text}, {"text-json", text_json}, {"text-offer", text_offer}, {"text-too-big", text_too_big},
    };
    const auto found = cases.find(argv[1]);

    if (found == cases.end())
    {
        std::fprintf(stderr, "unknown case %s\n", argv[1]);
        return 1;
    }

    KeepWrites files(lom::mods::mod_files_provider());
    s_files = &files;
    lom::mods::use_mod_files_provider(&files);
    const int result = found->second();
    lom::mods::use_mod_files_provider(nullptr);

    if (result == 0)
    {
        std::printf("mods %s: ok\n", argv[1]);
    }

    return result;
}
