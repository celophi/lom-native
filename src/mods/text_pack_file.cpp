#include "text_pack_file.h"
#include "mod_files_provider.h"
#include "lom/launcher/common/json.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>

namespace lom::mods
{

namespace
{

using ::lom::launcher::Json;

constexpr std::uintmax_t max_pack_bytes = 32 * 1024 * 1024;

}

std::unique_ptr<TextPackFile> TextPackFile::read(const std::filesystem::path& folder, const ModText& text, std::string& error)
{
    const std::filesystem::path path = folder / text.file;
    const std::optional<std::uintmax_t> size = mod_files_provider().size(path);
    std::string bytes;

    if (size && *size > max_pack_bytes)
    {
        error = "its language pack " + text.file + " is bigger than 32 MB";
        return nullptr;
    }

    if (!size || !mod_files_provider().read(path, bytes))
    {
        error = "its language pack " + text.file + " can't be read";
        return nullptr;
    }

    std::string parse_error;
    const std::optional<Json> document = Json::parse(bytes, &parse_error);

    if (!document || document->type() != Json::Type::Object)
    {
        error = "its language pack " + text.file + " isn't a JSON object" + (parse_error.empty() ? "" : ": " + parse_error);
        return nullptr;
    }

    std::unique_ptr<TextPackFile> file(new TextPackFile());
    std::vector<std::pair<std::size_t, std::size_t>> spans;

    for (const auto& [name, table] : document->as_object())
    {
        if (table.type() != Json::Type::Object)
        {
            error = "its language pack's \"" + name + "\" has to be an object of keys and strings";
            return nullptr;
        }

        const std::size_t first = file->keys_.size();

        for (const auto& [key, value] : table.as_object())
        {
            if (value.type() != Json::Type::String)
            {
                error = "its language pack's \"" + name + "\" has a \"" + key + "\" that isn't a string";
                return nullptr;
            }

            file->keys_.push_back(key);
            file->texts_.push_back(value.as_string());
        }

        file->names_.push_back(name);
        spans.emplace_back(first, file->keys_.size() - first);
    }

    if (file->names_.empty())
    {
        error = "its language pack " + text.file + " has no tables";
        return nullptr;
    }

    file->strings_.reserve(file->keys_.size());

    for (std::size_t i = 0; i < file->keys_.size(); ++i)
    {
        file->strings_.push_back({file->keys_[i].c_str(), file->texts_[i].c_str()});
    }

    const auto by_key = [](const LomTextPackString& a, const LomTextPackString& b) { return std::strcmp(a.key, b.key) < 0; };

    for (std::size_t t = 0; t < file->names_.size(); ++t)
    {
        LomTextPackString* first = file->strings_.data() + spans[t].first;
        std::sort(first, first + spans[t].second, by_key);
        file->tables_.push_back({file->names_[t].c_str(), first, spans[t].second});
    }

    std::sort(file->tables_.begin(), file->tables_.end(), [](const LomTextPackTable& a, const LomTextPackTable& b) { return std::strcmp(a.name, b.name) < 0; });
    file->language_ = text.language;
    file->name_ = text.name;
    file->item_names_ = text.item_names.empty() ? default_item_names : text.item_names;
    file->pack_.language = file->language_.c_str();
    file->pack_.name = file->name_.c_str();
    file->pack_.item_names = file->item_names_.c_str();
    file->pack_.tables = file->tables_.data();
    file->pack_.table_count = file->tables_.size();
    return file;
}

const LomTextPack* TextPackFile::pack() const
{
    return &pack_;
}

std::size_t TextPackFile::string_count() const
{
    return strings_.size();
}

namespace
{

/**
 * @brief Write a string as JSON, in quotes, with what has to be escaped escaped.
 * @param out Where to write it.
 * @param text The string, in UTF-8.
 */
void put_json_string(std::string& out, const char* text)
{
    static const char hex[] = "0123456789abcdef";
    out += '"';

    for (const char* p = text; *p; ++p)
    {
        const unsigned char c = static_cast<unsigned char>(*p);

        if (c == '"' || c == '\\')
        {
            out += '\\';
            out += static_cast<char>(c);
        }
        else if (c == '\n')
        {
            out += "\\n";
        }
        else if (c < 0x20)
        {
            out += "\\u00";
            out += hex[c >> 4];
            out += hex[c & 15];
        }
        else
        {
            out += static_cast<char>(c);
        }
    }

    out += '"';
}

/**
 * @brief Order two of a table's keys so its strings read in order: a shorter key first, since a table's keys are one
 *        name and a number ("2" before "10", "itemname_FF" before "itemname_100"), then by their bytes.
 * @param a A key.
 * @param b Another.
 * @return Whether @p a goes before @p b.
 */
bool key_before(const char* a, const char* b)
{
    const std::size_t a_length = std::strlen(a), b_length = std::strlen(b);
    return a_length != b_length ? a_length < b_length : std::strcmp(a, b) < 0;
}

}

std::string TextPackFile::json(const LomTextPack& pack)
{
    std::string out = "{";

    for (std::size_t t = 0; t < pack.table_count; ++t)
    {
        const LomTextPackTable& table = pack.tables[t];
        std::vector<const LomTextPackString*> strings;

        for (std::size_t i = 0; i < table.count; ++i)
        {
            strings.push_back(&table.strings[i]);
        }

        std::sort(strings.begin(), strings.end(), [](const LomTextPackString* a, const LomTextPackString* b) { return key_before(a->key, b->key); });
        out += t ? ",\n    " : "\n    ";
        put_json_string(out, table.name);
        out += ": {";

        for (std::size_t i = 0; i < strings.size(); ++i)
        {
            out += i ? ",\n        " : "\n        ";
            put_json_string(out, strings[i]->key);
            out += ": ";
            put_json_string(out, strings[i]->text);
        }

        out += strings.empty() ? "}" : "\n    }";
    }

    out += pack.table_count ? "\n}\n" : "}\n";
    return out;
}

}
