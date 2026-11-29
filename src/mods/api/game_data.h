#ifndef LOM_MODS_API_GAME_DATA_H
#define LOM_MODS_API_GAME_DATA_H

#include "game_text.h"

#include <cstddef>
#include <cstdint>

struct lua_State;

namespace lom::mods
{

/**
 * @brief Read one of the overlays in BIN from the player's disc, unpack it the way the game does, so offsets in it are
 *        the ones file_load and lom.edit use, and push it as a Lua string. Nothing of ours is held while Lua
 *        allocates, so running out of the mod's memory raises a Lua error without leaking.
 * @param state The mod's Lua state.
 * @param path Its path on the disc, like "BIN/FIELD.BIN".
 * @param error Gets why it couldn't be read, when it couldn't.
 * @param error_size The room in error.
 * @return Whether it was read and pushed; nothing is pushed when it wasn't.
 */
bool push_overlay(lua_State* state, const char* path, char* error, std::size_t error_size);

/**
 * @brief Get CLOAD's character chart, which the Japanese disc's text goes through. The unpacked CLOAD is kept in the
 *        mod's Lua registry after the first time, so the chart stays valid as long as the mod's state does.
 * @param state The mod's Lua state.
 * @param game The game, a LomGame.
 * @param chart Gets the chart.
 * @param error Gets why it couldn't be read, when it couldn't.
 * @param error_size The room in error.
 * @return Whether there's a chart.
 */
bool text_chart(lua_State* state, int game, LomTextChart* chart, char* error, std::size_t error_size);

/**
 * @brief Push a string of the game's text as UTF-8, decoded straight into the mod's own memory.
 * @param state The state.
 * @param bytes The text.
 * @param size How many bytes it can take.
 * @param game The game, a LomGame.
 * @param chart CLOAD's chart on the Japanese disc, or NULL.
 */
void push_text(lua_State* state, const std::uint8_t* bytes, std::size_t size, int game, const LomTextChart* chart);

/**
 * @brief Which game a mod's Lua functions are for, from the upvalue they were registered with.
 * @param state The state, inside one of those functions.
 * @return A LomGame.
 */
int game_upvalue(lua_State* state);

}
#endif
