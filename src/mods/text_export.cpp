#include "lom_native_cd.h"
#include "lom_native_mods.h"
#include "lom_native_text_export.h"
#include "mod_files_provider.h"
#include "mod_manifest.h"
#include "text_pack_file.h"

#include <cstdio>
#include <filesystem>
#include <string>

namespace
{

constexpr char text_file[] = "text/en.json";

/**
 * @brief Write the mod.json of an exported pack: a mod of the disc's own text, on its own switch, for a translator to
 *        start from.
 * @param id The mod's id, its folder's name.
 * @param pack The pack.
 * @return The JSON.
 */
std::string mod_json(const std::string& id, const LomTextPack& pack)
{
    std::string out = "{\n";
    out += "    \"id\": \"" + id + "\",\n";
    out += "    \"name\": \"English text\",\n";
    out += "    \"version\": \"1.0.0\",\n";
    out += "    \"description\": \"The disc's own text, exported by lom --export-text, to translate from.\",\n";
    out += "    \"game\": \"" LOM_NATIVE_DISC_SERIAL "\",\n";
    out += "    \"api\": " + std::to_string(lom::mods::text_api) + ",\n";
    out += "    \"in_game_toggle\": true,\n";
    out += "    \"text\": {\n";
    out += "        \"file\": \"" + std::string(text_file) + "\",\n";
    out += "        \"language\": \"" + std::string(pack.language) + "\",\n";
    out += "        \"name\": \"" + std::string(pack.name) + "\",\n";
    out += "        \"item_names\": \"" + std::string(pack.item_names) + "\"\n";
    out += "    }\n";
    out += "}\n";
    return out;
}

}

extern "C" int lom_native_mods_export_text(const char* folder_path)
{
    std::filesystem::path folder = std::filesystem::path(folder_path ? folder_path : "").lexically_normal();

    if (folder.filename().empty())
    {
        folder = folder.parent_path();
    }

    const std::string id = folder.filename().string();
    lom::mods::ModFilesProvider& files = lom::mods::mod_files_provider();

    if (!lom::mods::valid_mod_id(id))
    {
        std::fprintf(
            stderr,
            "[lom-native] The pack's folder is named for its mod's id, so \"%s\" has to be lowercase letters, digits, dashes and dots, like author.text-en.\n",
            id.c_str());
        return -1;
    }

    if (files.is_file(folder / "mod.json"))
    {
        std::fprintf(stderr, "[lom-native] %s has a mod.json already, so nothing was written.\n", folder.string().c_str());
        return -1;
    }

    LomTextPack* pack = lom_native_text_export();

    if (!pack)
    {
        return -1;
    }

    const bool written = files.make_folder(folder / "text") && files.write(folder / text_file, lom::mods::TextPackFile::json(*pack)) &&
                         files.write(folder / "mod.json", mod_json(id, *pack));
    lom_native_text_export_free(pack);

    if (!written)
    {
        std::fprintf(stderr, "[lom-native] %s can't be written.\n", folder.string().c_str());
        return -1;
    }

    std::fprintf(stderr, "[lom-native] Wrote the disc's text to %s, as the mod %s.\n", folder.string().c_str(), id.c_str());
    return 0;
}
