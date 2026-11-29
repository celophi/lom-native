#include "items_api.h"

#include "game_data.h"
#include "game_text.h"
#include "overlay_tables.h"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cstdint>
#include <iterator>
#include <string_view>

namespace lom::mods
{

namespace
{

constexpr std::uint32_t most_items = 256;

constexpr std::size_t record_size = 0x40;

constexpr std::size_t name_size = 0x14;

struct RecordField
{
    const char* name;

    std::uint32_t offset;

    std::uint32_t size;
};

constexpr RecordField record_fields[] = {
    {"name", 0x00, name_size}, {"info", 0x14, 4},          {"levels", 0x18, 4}, {"modifiers", 0x1C, 4},  {"specials", 0x20, 4}, {"derived", 0x24, 8},
    {"status_flags", 0x2C, 1}, {"element_flags", 0x2D, 1}, {"effect", 0x2E, 2}, {"attributes", 0x30, 4}, {"value", 0x34, 4},    {"key", 0x38, 8},
};

/**
 * @brief Where a field of an item record is.
 * @param name The field.
 * @return Its offset from the record's start.
 */
constexpr std::uint32_t field_at(const char* name)
{
    for (const RecordField& field : record_fields)
    {
        if (std::string_view(field.name) == name)
        {
            return field.offset;
        }
    }

    return record_size;
}

constexpr const char* categories[] = {"weapon", "armor", "instrument", "other"};

/**
 * @brief Set a whole number field on the table on top of the stack.
 * @param state The state.
 * @param name The field.
 * @param value The number.
 */
void set_integer(lua_State* state, const char* name, lua_Integer value)
{
    lua_pushinteger(state, value);
    lua_setfield(state, -2, name);
}

/**
 * @brief Push nil and why, for a call that couldn't do what it was asked.
 * @param state The state.
 * @param why Why.
 * @return 2.
 */
int fail(lua_State* state, const char* why)
{
    lua_pushnil(state);
    lua_pushstring(state, why);
    return 2;
}

/**
 * @brief lom.items.list(): every inventory item, by id from 0: its name as UTF-8, its kind, and where its name is in
 *        FIELD, as the disc has them.
 * @param state The state.
 * @return 1: the list, or 2: nil and why it couldn't be read.
 */
int list(lua_State* state)
{
    const int game = game_upvalue(state);
    const LomItemNamesPlace* place = lom_item_names_place();
    LomTextChart chart;
    const LomTextChart* chart_used = nullptr;
    LomTextSpan spans[most_items];
    char error[160];

    if (place->count > most_items)
    {
        return fail(state, "there are more items than lom.items can read");
    }

    if (game == LOM_GAME_JP)
    {
        if (!text_chart(state, game, &chart, error, sizeof(error)))
        {
            return fail(state, error);
        }

        chart_used = &chart;
    }

    if (!push_overlay(state, place->path, error, sizeof(error)))
    {
        return fail(state, error);
    }

    std::size_t size = 0;
    const auto* image = reinterpret_cast<const std::uint8_t*>(lua_tolstring(state, -1, &size));

    if (const char* problem = lom_text_table_read(image, size, place->offset[game], game, place->count, spans))
    {
        return fail(state, problem);
    }

    lua_createtable(state, static_cast<int>(place->count), 0);

    for (std::uint32_t id = 0; id < place->count; ++id)
    {
        lua_createtable(state, 0, 5);
        set_integer(state, "id", id);
        lua_pushboolean(state, lom_item_spare(id));
        lua_setfield(state, -2, "spare");
        push_text(state, image + spans[id].offset, spans[id].size, game, chart_used);
        lua_setfield(state, -2, "name");
        lua_pushstring(state, lom_item_kind(id));
        lua_setfield(state, -2, "kind");
        lua_createtable(state, 0, 2);
        set_integer(state, "offset", spans[id].offset);
        set_integer(state, "size", spans[id].size);
        lua_setfield(state, -2, "name_at");
        lua_rawseti(state, -2, id + 1);
    }

    return 1;
}

/**
 * @brief Read a little-endian number from bytes.
 * @param bytes Where it starts.
 * @param size How many bytes, up to 4.
 * @return The number.
 */
std::uint32_t little(const std::uint8_t* bytes, std::uint32_t size)
{
    std::uint32_t value = 0;

    for (std::uint32_t i = size; i-- > 0;)
    {
        value = value << 8 | bytes[i];
    }

    return value;
}

/**
 * @brief Set a field to a list of numbers on the table on top of the stack.
 * @param state The state.
 * @param name The field.
 * @param values The numbers.
 * @param count How many.
 */
void set_list(lua_State* state, const char* name, const std::uint32_t* values, int count)
{
    lua_createtable(state, count, 0);

    for (int i = 0; i < count; ++i)
    {
        lua_pushinteger(state, values[i]);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, name);
}

/**
 * @brief Set a field to a list of the numbers in each 4 bits of a 32-bit word, the lowest first.
 * @param state The state.
 * @param name The field.
 * @param word The word.
 */
void set_nibbles(lua_State* state, const char* name, std::uint32_t word)
{
    std::uint32_t values[8];

    for (int i = 0; i < 8; ++i)
    {
        values[i] = word >> (4 * i) & 0xF;
    }

    set_list(state, name, values, 8);
}

/**
 * @brief Set a field to a list of bytes.
 * @param state The state.
 * @param name The field.
 * @param bytes The bytes.
 * @param count How many.
 */
void set_bytes(lua_State* state, const char* name, const std::uint8_t* bytes, int count)
{
    std::uint32_t values[8];

    for (int i = 0; i < count; ++i)
    {
        values[i] = bytes[i];
    }

    set_list(state, name, values, count);
}

/**
 * @brief lom.items.record(bytes [, offset]): decode a 64-byte item record, like a monster's reward or a shop's item
 *        template, following FieldItemRecord in the decomp. offset is from 0 and defaults to 0.
 * @param state The state.
 * @return 1: the record, or 2: nil and why for bytes too short to hold one.
 */
int record(lua_State* state)
{
    std::size_t size = 0;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(luaL_checklstring(state, 1, &size));
    const lua_Integer offset = luaL_optinteger(state, 2, 0);

    if (offset < 0 || static_cast<std::size_t>(offset) > size || size - static_cast<std::size_t>(offset) < record_size)
    {
        return fail(state, "there's no whole item record there");
    }

    const int game = game_upvalue(state);
    const std::uint8_t* at = bytes + offset;
    const std::uint32_t info = little(at + field_at("info"), 4);
    const std::uint32_t category = info >> 8 & 3;
    const std::uint8_t* derived = at + field_at("derived");
    LomTextChart chart;
    const LomTextChart* chart_used = nullptr;
    char error[160];

    if (at[0] && game == LOM_GAME_JP)
    {
        if (!text_chart(state, game, &chart, error, sizeof(error)))
        {
            return fail(state, error);
        }

        chart_used = &chart;
    }

    lua_createtable(state, 0, 20);
    set_integer(state, "offset", offset);

    if (at[0])
    {
        push_text(state, at, name_size, game, chart_used);
        lua_setfield(state, -2, "name");
    }

    set_integer(state, "info", info);
    lua_pushstring(state, categories[category]);
    lua_setfield(state, -2, "category");
    set_integer(state, "type", info >> 10 & 0x3F);
    set_integer(state, "material", info >> 16 & 0x3F);
    set_nibbles(state, "levels", little(at + field_at("levels"), 4));
    set_nibbles(state, "modifiers", little(at + field_at("modifiers"), 4));
    set_bytes(state, "specials", at + field_at("specials"), 4);

    if (category == 0)
    {
        set_integer(state, "power", little(derived, 2));
        set_bytes(state, "stats", derived + 2, 6);
    }
    else if (category == 1)
    {
        const std::uint32_t values[] = {little(derived, 2), little(derived + 2, 2), little(derived + 4, 2), little(derived + 6, 2)};
        set_list(state, "defense", values, 4);
    }
    else if (category == 2)
    {
        set_integer(state, "spirit", derived[0]);
        set_integer(state, "spell", derived[1]);
        set_integer(state, "power", derived[2]);
    }

    set_bytes(state, "derived", derived, 8);
    set_integer(state, "status_flags", at[field_at("status_flags")]);
    set_integer(state, "element_flags", at[field_at("element_flags")]);
    set_integer(state, "effect", little(at + field_at("effect"), 2));
    set_bytes(state, "attributes", at + field_at("attributes"), 4);
    set_integer(state, "value", static_cast<std::int32_t>(little(at + field_at("value"), 4)));
    const std::uint32_t key[] = {little(at + field_at("key"), 4), little(at + field_at("key") + 4, 4)};
    set_list(state, "key", key, 2);
    return 1;
}

/**
 * @brief Push lom.items.record_fields: where each part of an item record is, {offset, size} by name, for planning
 *        edits to one.
 * @param state The state.
 */
void push_record_fields(lua_State* state)
{
    lua_createtable(state, 0, static_cast<int>(std::size(record_fields)));

    for (const RecordField& field : record_fields)
    {
        lua_createtable(state, 0, 2);
        set_integer(state, "offset", field.offset);
        set_integer(state, "size", field.size);
        lua_setfield(state, -2, field.name);
    }
}

const luaL_Reg functions[] = {
    {"list", list},
    {"record", record},
    {nullptr, nullptr},
};

constexpr const char* values[] = {"count", "path", "kinds", "record_size", "record_fields"};
}

void push_items_api(lua_State* state, int game)
{
    const LomItemNamesPlace* place = lom_item_names_place();

    lua_newtable(state);
    lua_pushinteger(state, game);
    luaL_setfuncs(state, functions, 1);
    set_integer(state, "count", place->count);
    lua_pushstring(state, place->path);
    lua_setfield(state, -2, "path");
    lua_createtable(state, static_cast<int>(lom_item_kind_count()), 0);

    for (std::uint32_t i = 0; i < lom_item_kind_count(); ++i)
    {
        const LomItemKind* kind = lom_item_kind_at(i);
        lua_createtable(state, 0, 3);
        lua_pushstring(state, kind->kind);
        lua_setfield(state, -2, "kind");
        set_integer(state, "first", kind->first);
        set_integer(state, "last", kind->last);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "kinds");
    set_integer(state, "record_size", record_size);
    push_record_fields(state);
    lua_setfield(state, -2, "record_fields");
}

std::vector<std::string> items_api_surface()
{
    std::vector<std::string> names;

    for (const luaL_Reg& function : functions)
    {
        if (function.name)
        {
            names.push_back(std::string("lom.items.") + function.name);
        }
    }

    for (const char* value : values)
    {
        names.push_back(std::string("lom.items.") + value);
    }

    return names;
}

}
