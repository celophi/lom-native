#ifndef LOM_MODS_API_ITEMS_API_H
#define LOM_MODS_API_ITEMS_API_H

#include <string>
#include <vector>

struct lua_State;

namespace lom::mods
{

/**
 * @brief Push the lom.items table: the game's inventory items, their names and kinds.
 * @param state The mod's Lua state.
 * @param game The running game, a LomGame.
 */
void push_items_api(lua_State* state, int game);

/**
 * @brief List what lom.items gives a script, for ModScripts::api_surface.
 * @return "lom.items.name" for each call and value.
 */
std::vector<std::string> items_api_surface();

}
#endif
