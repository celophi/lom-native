#ifndef LOM_MODS_API_OVERLAY_API_H
#define LOM_MODS_API_OVERLAY_API_H

#include <string>
#include <vector>

struct lua_State;

namespace lom::mods
{

/**
 * @brief Push the lom.overlay table: the game's tables in its overlays, by names chosen for mods.
 * @param state The mod's Lua state.
 * @param game The running game, a LomGame, which says where each table is.
 */
void push_overlay_api(lua_State* state, int game);

/**
 * @brief List what lom.overlay gives a script, for ModScripts::api_surface.
 * @return "lom.overlay.name" for each call and value.
 */
std::vector<std::string> overlay_api_surface();

}
#endif
