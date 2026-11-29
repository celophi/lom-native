#ifndef LOM_DATA_SCENE_FACTS_H
#define LOM_DATA_SCENE_FACTS_H

#include "event_script.h"
#include "scene_file.h"
#include "scene_resources.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOM_CHEST_REWARD_VARIABLE 0xE040
#define LOM_SCENE_NUMBER_MASK 0x7FFF
#define LOM_SCENE_BATTLE_ENTRY 0x8000
#define LOM_SHOP_NO_LIST UINT32_MAX

typedef enum
{
    LOM_CHEST_QUEST,
    LOM_CHEST_LOOT
} LomChestKind;

typedef enum
{
    LOM_CHEST_REWARD_NONE,
    LOM_CHEST_REWARD_ITEM,
    LOM_CHEST_REWARD_MONEY,
    LOM_CHEST_REWARD_MIXED
} LomChestReward;

typedef struct
{
    uint32_t record;
    uint32_t record_offset;
    uint16_t contents;
    uint32_t contents_offset;
    uint16_t chest_id;
    uint8_t alternate_facing;
    uint32_t setting_offset;
    uint8_t kind;
    uint8_t reward;
    uint32_t first_giver;
    uint32_t giver_count;
} LomChest;

typedef struct
{
    uint32_t instruction;
    uint32_t offset;
    LomEventOperand scene_id;
    LomEventOperand object_id;
    LomEventOperand audio;
    LomEventOperand spawn_id;
    uint32_t first_entry;
    uint32_t entry_count;
} LomDoor;

typedef struct
{
    uint32_t instruction;
    uint32_t offset;
    LomEventOperand land;
    uint32_t first_entry;
    uint32_t entry_count;
} LomArtifact;

typedef struct
{
    uint32_t offset;
    uint8_t opcode;
    uint32_t list;
    LomEventOperand list_index;
    LomEventOperand price_scale;
} LomShopOpener;

typedef struct
{
    LomChest* chests;
    uint32_t chest_count;
    LomDoor* doors;
    uint32_t door_count;
    LomArtifact* artifacts;
    uint32_t artifact_count;
    uint32_t* list;
    uint32_t list_count;
    LomSceneResources resources;
    LomBattle battle;
    LomShopLists shops;
    LomShopOpener* shop_openers;
    uint32_t shop_opener_count;
    uint32_t item_templates_offset;
    uint32_t item_template_count;
} LomSceneFacts;

/**
 * @brief Whether a layout record places one of the game's common chests: an actor drawn with the shared chest
 *        resource whose initialization script starts with the chest's own initializer.
 * @param data The scene file.
 * @param header Its header.
 * @param record The record.
 * @return 1 if it does.
 */
int lom_layout_record_is_chest(const uint8_t* data, const LomSceneHeader* header, const LomLayoutRecord* record);

/**
 * @brief Work out what a scene's data means for a mod: its chests and what they hold, its doors and where they lead,
 *        the artifacts its events make available, its monsters and what they drop, and its shops and what they sell,
 *        each with the offset of the bytes it comes from. A chest is loot when one of its enabled scripts can hand
 *        over what it holds, and a quest chest when none can. A door or artifact lists the directory entries whose
 *        scripts can reach it. The monsters and shops come from the battle and shop lists resources the game uses,
 *        the first in the resource directory; a scene without one has none. Each open_shop instruction is a shop
 *        opener, with the list it opens when its list index is stored in the script. A shop's generated entries pick
 *        from the item templates resource, whose first record is at item_templates_offset + 4.
 * @param data The scene file.
 * @param header Its header.
 * @param scripts Its event scripts, from lom_event_scripts_read().
 * @param facts Gets the facts. Free them with lom_scene_facts_free(), whatever this returns. A chest's givers are the
 *        offsets of the instructions that hand over its contents, and a door's or artifact's entries are directory
 *        entries, both kept in facts->list.
 * @return NULL, or what's wrong: the layout's count, the resource directory, the battle, shop lists or item
 *         templates resource, or "out of memory".
 */
const char* lom_scene_facts_read(const uint8_t* data, const LomSceneHeader* header, const LomEventScripts* scripts, LomSceneFacts* facts);

/**
 * @brief Free what lom_scene_facts_read() made, leaving the facts empty.
 * @param facts The facts.
 */
void lom_scene_facts_free(LomSceneFacts* facts);

#ifdef __cplusplus
}
#endif

#endif
