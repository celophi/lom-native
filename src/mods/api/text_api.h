#ifndef LOM_MODS_API_TEXT_API_H
#define LOM_MODS_API_TEXT_API_H

#include <string>
#include <vector>

struct lua_State;

namespace lom::mods
{

/**
 * @brief Push lom.text, the function that turns the game's text into UTF-8.
 * @param state The mod's Lua state.
 * @param game The running game, a LomGame, whose text it decodes.
 */
void push_text_api(lua_State* state, int game);

/**
 * @brief List what lom.text gives a script, for ModScripts::api_surface.
 * @return "lom.text".
 */
std::vector<std::string> text_api_surface();

}
#endif
