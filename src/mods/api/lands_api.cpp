#include "lands_api.h"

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

constexpr std::uint32_t most_lands = 64;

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
 * @brief Set a field to a table of where some bytes are, {offset, size}, on the table on top of the stack.
 * @param state The state.
 * @param name The field.
 * @param span The bytes.
 */
void set_span(lua_State* state, const char* name, const LomTextSpan& span)
{
    lua_createtable(state, 0, 2);
    set_integer(state, "offset", span.offset);
    set_integer(state, "size", span.size);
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
 * @brief Read one of MENU's text tables with an entry for each land.
 * @param image MENU, unpacked.
 * @param size Its size.
 * @param game The game.
 * @param table Which table.
 * @param spans Gets each land's string.
 * @return NULL, or what's wrong.
 */
const char* read_land_table(const std::uint8_t* image, std::size_t size, int game, std::uint32_t table, LomTextSpan* spans)
{
    const LomLandsPlace* place = lom_lands_place();
    std::uint32_t offset = 0;

    if (const char* problem = lom_text_resource_table(image, size, place->offset[game], place->table_count, table, &offset))
    {
        return problem;
    }

    return lom_text_table_read(image, size, offset, game, place->count, spans);
}

/**
 * @brief lom.lands.list(): every land, by number from 0: its artifact's name and help as UTF-8, where they are in MENU,
 *        and whether it has an artifact at all, as the disc has them.
 * @param state The state.
 * @return 1: the list, or 2: nil and why it couldn't be read.
 */
int list(lua_State* state)
{
    const int game = game_upvalue(state);
    const LomLandsPlace* place = lom_lands_place();
    LomTextChart chart;
    const LomTextChart* chart_used = nullptr;
    LomTextSpan names[most_lands];
    LomTextSpan help[most_lands];
    char error[160];

    if (place->count > most_lands)
    {
        return fail(state, "there are more lands than lom.lands can read");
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

    for (const auto& [table, spans] : {std::pair{place->artifact_names, names}, std::pair{place->artifact_help, help}})
    {
        if (const char* problem = read_land_table(image, size, game, table, spans))
        {
            return fail(state, problem);
        }
    }

    lua_createtable(state, static_cast<int>(place->count), 0);

    for (std::uint32_t land = 0; land < place->count; ++land)
    {
        lua_createtable(state, 0, 6);
        set_integer(state, "land", land);
        lua_pushboolean(state, lom_land_spare(land));
        lua_setfield(state, -2, "spare");
        push_text(state, image + names[land].offset, names[land].size, game, chart_used);
        lua_setfield(state, -2, "artifact");
        set_span(state, "artifact_at", names[land]);
        push_text(state, image + help[land].offset, help[land].size, game, chart_used);
        lua_setfield(state, -2, "help");
        set_span(state, "help_at", help[land]);
        lua_rawseti(state, -2, land + 1);
    }

    return 1;
}

const luaL_Reg functions[] = {
    {"list", list},
    {nullptr, nullptr},
};

constexpr const char* values[] = {"count", "path"};
}

void push_lands_api(lua_State* state, int game)
{
    const LomLandsPlace* place = lom_lands_place();

    lua_newtable(state);
    lua_pushinteger(state, game);
    luaL_setfuncs(state, functions, 1);
    set_integer(state, "count", place->count);
    lua_pushstring(state, place->path);
    lua_setfield(state, -2, "path");
}

std::vector<std::string> lands_api_surface()
{
    std::vector<std::string> names;

    for (const luaL_Reg& function : functions)
    {
        if (function.name)
        {
            names.push_back(std::string("lom.lands.") + function.name);
        }
    }

    for (const char* value : values)
    {
        names.push_back(std::string("lom.lands.") + value);
    }

    return names;
}

}
