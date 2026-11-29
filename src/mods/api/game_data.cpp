#include "game_data.h"

#include "lom_native_mod_disc.h"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cstdio>
#include <cstdlib>

namespace lom::mods
{

namespace
{

const char chart_key = 0;

struct Unpacked
{
    unsigned char* bytes;

    std::size_t size;
};

/**
 * @brief Push unpacked bytes as a Lua string. Run under lua_pcall, so running out of memory can't skip freeing them.
 * @param state The state, with a light userdata to the Unpacked.
 * @return 1: the string.
 */
int push_unpacked(lua_State* state)
{
    const Unpacked& unpacked = *static_cast<const Unpacked*>(lua_touserdata(state, 1));
    lua_pushlstring(state, reinterpret_cast<const char*>(unpacked.bytes), unpacked.size);
    return 1;
}
}

bool push_overlay(lua_State* state, const char* path, char* error, std::size_t error_size)
{
    std::size_t size = 0;
    unsigned char* packed = lom_native_mod_disc_read(path, &size);

    if (!packed)
    {
        std::snprintf(error, error_size, "the disc has no %s", path);
        return false;
    }

    Unpacked unpacked = {nullptr, 0};
    unpacked.bytes = lom_native_mod_disc_unpack(packed, size, &unpacked.size);
    std::free(packed);

    if (!unpacked.bytes)
    {
        std::snprintf(error, error_size, "%s didn't unpack", path);
        return false;
    }

    lua_pushcfunction(state, push_unpacked);
    lua_pushlightuserdata(state, &unpacked);
    const int status = lua_pcall(state, 1, 1, 0);
    std::free(unpacked.bytes);

    if (status != LUA_OK)
    {
        lua_error(state);
    }

    return true;
}

bool text_chart(lua_State* state, int game, LomTextChart* chart, char* error, std::size_t error_size)
{
    const LomTextChartPlace* place = lom_text_chart_place();

    lua_rawgetp(state, LUA_REGISTRYINDEX, &chart_key);

    if (lua_isnil(state, -1))
    {
        lua_pop(state, 1);

        if (!push_overlay(state, place->path, error, error_size))
        {
            return false;
        }

        lua_pushvalue(state, -1);
        lua_rawsetp(state, LUA_REGISTRYINDEX, &chart_key);
    }

    std::size_t size = 0;
    const char* image = lua_tolstring(state, -1, &size);
    lua_pop(state, 1);

    chart->image = reinterpret_cast<const std::uint8_t*>(image);
    chart->size = size;
    chart->chart = place->chart[game];
    chart->double_byte = place->double_byte[game];
    chart->end = place->end[game];

    if (chart->end > size || chart->chart >= chart->end)
    {
        std::snprintf(error, error_size, "%s is too small for its character chart", place->path);
        return false;
    }

    return true;
}

void push_text(lua_State* state, const std::uint8_t* bytes, std::size_t size, int game, const LomTextChart* chart)
{
    luaL_Buffer buffer;
    char* text = luaL_buffinitsize(state, &buffer, lom_text_decoded_capacity(bytes, size, game));
    const std::size_t length = lom_text_decode_into(bytes, size, game, chart, text);

    if (length == static_cast<std::size_t>(-1))
    {
        luaL_error(state, "the Japanese disc's text needs CLOAD's character chart");
        return;
    }

    luaL_pushresultsize(&buffer, length);
}

int game_upvalue(lua_State* state)
{
    return static_cast<int>(lua_tointeger(state, lua_upvalueindex(1)));
}

}
