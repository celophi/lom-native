#include "overlay_api.h"

#include "game_data.h"
#include "overlay_tables.h"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cstdint>

namespace lom::mods
{

namespace
{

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
 * @brief Push one entry of a table: its index, its offset in the overlay, and each field's value, or a list of them
 *        for a field with more than one.
 * @param state The state.
 * @param table The table.
 * @param bytes Where the entry starts in the overlay.
 * @param index Which entry.
 * @param offset Its offset in the overlay.
 */
void push_entry(lua_State* state, const LomOverlayTable& table, const std::uint8_t* bytes, std::uint32_t index, std::uint32_t offset)
{
    lua_createtable(state, 0, static_cast<int>(table.field_count + 2));
    set_integer(state, "index", index);
    set_integer(state, "offset", offset);

    for (std::uint32_t i = 0; i < table.field_count; ++i)
    {
        const LomOverlayField& field = table.fields[i];
        const std::uint32_t size = lom_overlay_field_size(field.type);

        if (field.count == 1)
        {
            set_integer(state, field.name, lom_overlay_value(bytes + field.offset, field.type));
            continue;
        }

        lua_createtable(state, static_cast<int>(field.count), 0);

        for (std::uint32_t j = 0; j < field.count; ++j)
        {
            lua_pushinteger(state, lom_overlay_value(bytes + field.offset + j * size, field.type));
            lua_rawseti(state, -2, j + 1);
        }

        lua_setfield(state, -2, field.name);
    }
}

/**
 * @brief lom.overlay.table(name): one of the game's tables in an overlay, as the disc has it, with where it is so a
 *        mod can change it with lom.edit.
 * @param state The state.
 * @return 1: the table, or 2: nil and why there isn't one.
 */
int table(lua_State* state)
{
    const char* name = luaL_checkstring(state, 1);
    const int game = game_upvalue(state);
    const LomOverlayTable* table = lom_overlay_table_find(name);
    char error[160];

    if (!table)
    {
        lua_pushnil(state);
        lua_pushfstring(state, "there's no overlay table called %s", name);
        return 2;
    }

    if (!push_overlay(state, table->path, error, sizeof(error)))
    {
        lua_pushnil(state);
        lua_pushstring(state, error);
        return 2;
    }

    std::size_t size = 0;
    const auto* image = reinterpret_cast<const std::uint8_t*>(lua_tolstring(state, -1, &size));
    const std::uint32_t offset = table->offset[game];
    const std::uint64_t bytes = static_cast<std::uint64_t>(table->entry_size) * table->count;

    if (offset + bytes > size)
    {
        lua_pushnil(state);
        lua_pushfstring(state, "%s is too small for %s", table->path, name);
        return 2;
    }

    lua_createtable(state, 0, 8);
    lua_pushstring(state, table->name);
    lua_setfield(state, -2, "name");
    lua_pushstring(state, table->path);
    lua_setfield(state, -2, "path");
    set_integer(state, "offset", offset);
    set_integer(state, "size", static_cast<lua_Integer>(bytes));
    set_integer(state, "count", table->count);
    set_integer(state, "entry_size", table->entry_size);
    lua_createtable(state, 0, static_cast<int>(table->field_count));

    for (std::uint32_t i = 0; i < table->field_count; ++i)
    {
        const LomOverlayField& field = table->fields[i];
        lua_createtable(state, 0, 3);
        set_integer(state, "offset", field.offset);
        set_integer(state, "size", lom_overlay_field_size(field.type));
        set_integer(state, "count", field.count);
        lua_setfield(state, -2, field.name);
    }

    lua_setfield(state, -2, "fields");
    lua_createtable(state, static_cast<int>(table->count), 0);

    for (std::uint32_t i = 0; i < table->count; ++i)
    {
        const std::uint32_t at = offset + i * table->entry_size;
        push_entry(state, *table, image + at, i, at);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "entries");
    return 1;
}

const luaL_Reg functions[] = {
    {"table", table},
    {nullptr, nullptr},
};

constexpr const char* values[] = {"names"};
}

void push_overlay_api(lua_State* state, int game)
{
    lua_newtable(state);
    lua_pushinteger(state, game);
    luaL_setfuncs(state, functions, 1);
    lua_createtable(state, static_cast<int>(lom_overlay_table_count()), 0);

    for (std::uint32_t i = 0; i < lom_overlay_table_count(); ++i)
    {
        lua_pushstring(state, lom_overlay_table_at(i)->name);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "names");
}

std::vector<std::string> overlay_api_surface()
{
    std::vector<std::string> names;

    for (const luaL_Reg& function : functions)
    {
        if (function.name)
        {
            names.push_back(std::string("lom.overlay.") + function.name);
        }
    }

    for (const char* value : values)
    {
        names.push_back(std::string("lom.overlay.") + value);
    }

    return names;
}

}
