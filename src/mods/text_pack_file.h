#ifndef LOM_MODS_TEXT_PACK_FILE_H
#define LOM_MODS_TEXT_PACK_FILE_H

#include "lom_native_text_pack.h"
#include "mod_manifest.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace lom::mods
{
class TextPackFile
{
  public:
    /**
     * @brief Read and check a mod's language pack: a JSON object of tables, each an object of keys and strings.
     * @param folder The mod's folder.
     * @param text What mod.json says about the pack.
     * @param error Set to why the pack can't be used, in a sentence a translator can act on, when it can't.
     * @return The pack, or nothing when it can't be used.
     */
    static std::unique_ptr<TextPackFile> read(const std::filesystem::path& folder, const ModText& text, std::string& error);

    /**
     * @brief Write a language pack as the JSON read() reads: its tables in order of their names, and each one's
     *        strings in order of their keys' numbers ("2" before "10"), so a scene reads in order.
     * @param pack The pack.
     * @return The JSON, in UTF-8, four spaces to a level.
     */
    static std::string json(const LomTextPack& pack);

    TextPackFile(const TextPackFile&) = delete;

    TextPackFile& operator=(const TextPackFile&) = delete;

    /**
     * @brief The pack, for lom_native_text_pack_offer().
     * @return It.
     */
    const LomTextPack* pack() const;

    /**
     * @brief Count its strings.
     * @return How many it has, in all its tables.
     */
    std::size_t string_count() const;

  private:
    TextPackFile() = default;

    std::string language_;

    std::string name_;

    std::string item_names_;

    std::vector<std::string> names_;

    std::vector<std::string> keys_;

    std::vector<std::string> texts_;

    std::vector<LomTextPackString> strings_;

    std::vector<LomTextPackTable> tables_;

    LomTextPack pack_{};
};

}

#endif
