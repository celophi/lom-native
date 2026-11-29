#ifndef LOM_MODS_API_LANDS_API_H
#define LOM_MODS_API_LANDS_API_H

#include <string>
#include <vector>

struct lua_State;

namespace lom::mods
{

/**
 * @brief Push the lom.lands table: the game's lands, by number, with the artifact each one has.
 * @param state The mod's Lua state.
 * @param game The running game, a LomGame.
 */
void push_lands_api(lua_State* state, int game);

/**
 * @brief List what lom.lands gives a script, for ModScripts::api_surface.
 * @return "lom.lands.name" for each call and value.
 */
std::vector<std::string> lands_api_surface();

}
#endif
