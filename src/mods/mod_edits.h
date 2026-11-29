#ifndef LOM_MODS_MOD_EDITS_H
#define LOM_MODS_MOD_EDITS_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace lom::mods
{

class ModEdits
{
  public:
    /**
     * @brief Plan a change to a file, made as the game loads it: bytes to put at an offset. Edits from two mods can't
     *        touch the same bytes; a mod's own later edit simply goes on top of its earlier one.
     * @param mod_id The mod planning it.
     * @param path The file's path on the disc, as file_load gets it; letters are compared without case.
     * @param offset Where in the file, from 0.
     * @param bytes What to put there, not empty.
     * @param error Set to why it can't be planned.
     * @return True when it's planned.
     */
    bool add(const std::string& mod_id, const std::string& path, std::uint32_t offset, const std::string& bytes, std::string& error);

    /**
     * @brief Make a mod's planned edits to a file it's loading, in the order it planned them. When one of them doesn't
     *        fit in the file, none of them are made.
     * @param mod_id The mod.
     * @param path The file's path on the disc.
     * @param data Its bytes, changed in place.
     * @param size How many.
     * @param error Set to why they couldn't be made.
     * @return 1 when they changed the file, 0 when there were none or they changed nothing, -1 when one doesn't fit.
     */
    int apply(const std::string& mod_id, const char* path, unsigned char* data, std::size_t size, std::string& error) const;

    /**
     * @brief Forget a mod's planned edits.
     * @param mod_id The mod.
     */
    void clear(const std::string& mod_id);

    /**
     * @brief Forget every mod's planned edits.
     */
    void clear_all();

    /**
     * @brief Count a mod's planned edits.
     * @param mod_id The mod.
     * @return How many.
     */
    std::size_t count(const std::string& mod_id) const;

  private:
    struct Edit
    {
        std::string mod_id;

        std::uint32_t offset;

        std::string bytes;
    };

    std::map<std::string, std::vector<Edit>> by_path_;
};

/**
 * @brief The edits every running mod has planned for the game being played.
 * @return The edits.
 */
ModEdits& mod_edits();

}
#endif
