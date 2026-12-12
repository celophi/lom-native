#include "lom_native_cd.h"
#include "lom_native_mods.h"
#include "lom_native_text_check.h"
#include "mod_manifest.h"
#include "text_pack_file.h"

#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace
{

/**
 * @brief Write a string that stays the game's own, and why, as a line of the check's list.
 * @param context Unused.
 * @param table The table it's in.
 * @param key Its key, or NULL when the whole table stays the game's.
 * @param why Why.
 */
void say_stays_english(void* context, const char* table, const char* key, const char* why)
{
    static_cast<void>(context);
    if (key)
    {
        std::printf("%s \"%s\": %s\n", table, key, why);
    }
    else
    {
        std::printf("%s: %s\n", table, why);
    }
}

/**
 * @brief Write a string the game never reads as a line of the check's list.
 * @param context Unused.
 * @param table The table it's in.
 * @param key Its key.
 */
void say_unused(void* context, const char* table, const char* key)
{
    static_cast<void>(context);
    std::printf("%s \"%s\": the game has no string with this table and key, so it's never shown\n", table, key);
}

}

extern "C" int lom_native_mods_check_text(const char* folder_path)
{
    const std::filesystem::path folder = std::filesystem::path(folder_path ? folder_path : "").lexically_normal();
    std::string error;
    std::optional<lom::mods::ModManifest> manifest = lom::mods::read_manifest(folder, LOM_NATIVE_DISC_SERIAL, error);

    if (!manifest)
    {
        std::fprintf(stderr, "[lom-native] %s can't be checked: %s\n", folder.string().c_str(), error.c_str());
        return -1;
    }

    if (!manifest->text)
    {
        std::fprintf(stderr, "[lom-native] %s's mod.json has no \"text\", so it isn't a language pack.\n", folder.string().c_str());
        return -1;
    }

    std::unique_ptr<lom::mods::TextPackFile> pack = lom::mods::TextPackFile::read(folder, *manifest->text, error);

    if (!pack)
    {
        std::fprintf(stderr, "[lom-native] %s can't be checked: %s\n", folder.string().c_str(), error.c_str());
        return -1;
    }

    const LomTextCheckReport report = {say_stays_english, say_unused, nullptr};
    LomTextCheckCounts counts;

    if (lom_native_text_check(pack->pack(), &report, &counts) != 0)
    {
        return -1;
    }

    std::printf("\nChecked %s, %zu strings in %s, against the game's %zu.\n", manifest->text->file.c_str(), counts.strings, manifest->text->language.c_str(),
                counts.game_strings);

    if (counts.stays_english || counts.unused)
    {
        std::printf("%zu stay%s English and %zu %s used by the game, listed above.\n", counts.stays_english, counts.stays_english == 1 ? "s" : "",
                    counts.unused, counts.unused == 1 ? "isn't" : "aren't");
    }
    else
    {
        std::printf("Every one of them goes in.\n");
    }

    if (counts.missing)
    {
        std::printf(counts.missing == 1 ? "%zu of the game's strings isn't in the pack, so it stays English too.\n"
                                        : "%zu of the game's strings aren't in the pack, so they stay English too.\n",
                    counts.missing);
    }

    return counts.stays_english || counts.unused ? 1 : 0;
}
