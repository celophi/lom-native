#ifndef LOM_MODS_API_SCENES_API_H
#define LOM_MODS_API_SCENES_API_H

#include <string>
#include <vector>

struct lua_State;

namespace lom::mods
{

/**
 * @brief Push the lom.scenes table: reading FIELD's scene files into Lua tables, and finding them on the disc by number.
 * @param state The mod's Lua state.
 */
void push_scenes_api(lua_State* state);

/**
 * @brief List what lom.scenes gives a script, for ModScripts::api_surface.
 * @return "lom.scenes.name" for each call and value.
 */
std::vector<std::string> scenes_api_surface();

}
#endif
