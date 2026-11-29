#include "text_api.h"

#include "game_data.h"
#include "game_text.h"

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
 * @brief lom.text(bytes, offset, size): turn a string of the game's text, like a monster's name from a scene file,
 *        into UTF-8, up to the 0 that ends it. offset counts from 0 and size is how many bytes it can take; they
 *        default to the whole string.
 * @param state The state.
 * @return 1: the text, or 2: nil and why it couldn't be decoded.
 */
int text(lua_State* state)
{
    std::size_t size = 0;
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(luaL_checklstring(state, 1, &size));
    const lua_Integer offset = luaL_optinteger(state, 2, 0);
    const lua_Integer length = luaL_optinteger(state, 3, offset >= 0 && static_cast<std::uint64_t>(offset) <= size ? static_cast<lua_Integer>(size) - offset : 0);
    const int game = game_upvalue(state);
    LomTextChart chart;
    char error[160];

    if (offset < 0 || length < 0 || static_cast<std::uint64_t>(offset) + static_cast<std::uint64_t>(length) > size)
    {
        return luaL_error(state, "lom.text's offset and size are outside the bytes");
    }

    if (game == LOM_GAME_JP && !text_chart(state, game, &chart, error, sizeof(error)))
    {
        lua_pushnil(state);
        lua_pushstring(state, error);
        return 2;
    }

    push_text(state, bytes + offset, static_cast<std::size_t>(length), game, game == LOM_GAME_JP ? &chart : nullptr);
    return 1;
}
}

void push_text_api(lua_State* state, int game)
{
    lua_pushinteger(state, game);
    lua_pushcclosure(state, text, 1);
}

std::vector<std::string> text_api_surface()
{
    return {"lom.text"};
}

}
