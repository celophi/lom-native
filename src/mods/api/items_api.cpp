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

namespace lom::mods
{

namespace
{

constexpr std::uint32_t most_items = 256;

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
        lua_createtable(state, 0, 4);
        set_integer(state, "id", id);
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

const luaL_Reg functions[] = {
    {"list", list},
    {nullptr, nullptr},
};

constexpr const char* values[] = {"count", "path", "kinds"};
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
