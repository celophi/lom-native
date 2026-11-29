#include "mod_edits.h"

#include <cctype>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace lom::mods
{

namespace
{

/**
 * @brief A path with its letters in capitals, so paths that differ only in case are one file, as they are on the disc.
 * @param path The path.
 * @return The path in capitals.
 */
std::string upper(const std::string& path)
{
    std::string result = path;

    for (char& c : result)
    {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }

    return result;
}

/**
 * @brief Write an offset the way the docs and the Python tools do, as hex.
 * @param offset The offset.
 * @return Like "0x1234".
 */
std::string hex(std::uint64_t offset)
{
    char text[24];
    std::snprintf(text, sizeof(text), "0x%llX", static_cast<unsigned long long>(offset));
    return text;
}
}

bool ModEdits::add(const std::string& mod_id, const std::string& path, std::uint32_t offset, const std::string& bytes, std::string& error)
{
    const std::uint64_t end = static_cast<std::uint64_t>(offset) + bytes.size();
    std::vector<Edit>& edits = by_path_[upper(path)];

    for (const Edit& edit : edits)
    {
        if (edit.mod_id != mod_id && offset < edit.offset + edit.bytes.size() && edit.offset < end)
        {
            error = "its edit to " + path + " at " + hex(offset) + " overlaps one " + edit.mod_id + " made at " + hex(edit.offset) +
                    "; two mods can't change the same bytes";
            return false;
        }
    }

    edits.push_back({mod_id, offset, bytes});
    return true;
}

int ModEdits::apply(const std::string& mod_id, const char* path, unsigned char* data, std::size_t size, std::string& error) const
{
    const auto found = by_path_.find(upper(path));

    if (found == by_path_.end())
    {
        return 0;
    }

    for (const Edit& edit : found->second)
    {
        if (edit.mod_id == mod_id && edit.offset + edit.bytes.size() > size)
        {
            error = "its edit to " + std::string(path) + " at " + hex(edit.offset) + " (" + std::to_string(edit.bytes.size()) +
                    " bytes) is past the end of the file, which has " + std::to_string(size);
            return -1;
        }
    }

    int changed = 0;

    for (const Edit& edit : found->second)
    {
        if (edit.mod_id == mod_id && std::memcmp(data + edit.offset, edit.bytes.data(), edit.bytes.size()) != 0)
        {
            std::memcpy(data + edit.offset, edit.bytes.data(), edit.bytes.size());
            changed = 1;
        }
    }

    return changed;
}

void ModEdits::clear(const std::string& mod_id)
{
    for (auto file = by_path_.begin(); file != by_path_.end();)
    {
        std::vector<Edit>& edits = file->second;

        for (auto edit = edits.begin(); edit != edits.end();)
        {
            edit = edit->mod_id == mod_id ? edits.erase(edit) : edit + 1;
        }

        file = edits.empty() ? by_path_.erase(file) : std::next(file);
    }
}

void ModEdits::clear_all()
{
    by_path_.clear();
}

std::size_t ModEdits::count(const std::string& mod_id) const
{
    std::size_t total = 0;

    for (const auto& file : by_path_)
    {
        for (const Edit& edit : file.second)
        {
            total += edit.mod_id == mod_id;
        }
    }

    return total;
}

ModEdits& mod_edits()
{
    static ModEdits edits;
    return edits;
}

}
