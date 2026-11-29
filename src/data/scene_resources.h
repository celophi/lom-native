#ifndef LOM_DATA_SCENE_RESOURCES_H
#define LOM_DATA_SCENE_RESOURCES_H

#include "scene_file.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOM_RESOURCE_EMPTY (-1)
#define LOM_RESOURCE_BATTLE 1
#define LOM_RESOURCE_ITEM_TEMPLATES 5
#define LOM_RESOURCE_SHOP_LISTS 10

#define LOM_ITEM_RECORD_SIZE 0x40
#define LOM_BATTLE_REWARD_SIZE (4 + LOM_ITEM_RECORD_SIZE)
#define LOM_REWARD_NAME_SIZE 20

#define LOM_MONSTER_HEADER_SIZE 0x54
#define LOM_MONSTER_NAME_SIZE 21
#define LOM_MONSTER_ID_AT 0x18
#define LOM_MONSTER_DROPS_AT 0x40
#define LOM_MONSTER_DROP_SLOTS 8
#define LOM_MONSTER_ACTION_COUNT_AT 0x50
#define LOM_MONSTER_ACTION_SIZE 8
#define LOM_MONSTER_REWARD_KEYS 16

#define LOM_SHOP_ENTRY_ITEM(word) ((word) & 0xFFu)
#define LOM_SHOP_ENTRY_GENERATED(word) (((word) >> 8) & 1u)
#define LOM_SHOP_ENTRY_PRICE(word) ((word) >> 9)

typedef enum
{
    LOM_DROP_EXPERIENCE_AND_MONEY,
    LOM_DROP_RESTORE,
    LOM_DROP_INVENTORY_ITEM,
    LOM_DROP_TEMPLATE_ITEM,
    LOM_DROP_HANDLER_COUNT
} LomDropHandler;

typedef struct
{
    uint32_t offset;
    uint32_t size;
    int32_t id;
} LomSceneResource;

typedef struct
{
    uint32_t relative_offset;
    uint32_t resource;
} LomResourceSlot;

typedef struct
{
    uint32_t offset;
    uint32_t size;
    LomResourceSlot* slots;
    uint32_t slot_count;
    LomSceneResource* resources;
    uint32_t resource_count;
} LomSceneResources;

typedef struct
{
    uint8_t handler;
    uint8_t value;
} LomMonsterDrop;

typedef struct
{
    uint32_t offset;
    uint32_t size;
    uint8_t id;
    int32_t action_count;
    LomMonsterDrop drops[LOM_MONSTER_DROP_SLOTS];
} LomMonster;

typedef struct
{
    uint32_t offset;
    uint32_t key;
} LomBattleReward;

typedef struct
{
    uint32_t offset;
    uint32_t templates_offset;
    uint32_t rewards_offset;
    uint16_t reward_marker;
    LomMonster* monsters;
    uint32_t monster_count;
    LomBattleReward* rewards;
    uint32_t reward_count;
} LomBattle;

typedef struct
{
    uint32_t offset;
    uint32_t count;
    uint32_t first_entry;
} LomShopList;

typedef struct
{
    uint32_t offset;
    uint32_t word;
} LomShopEntry;

typedef struct
{
    uint32_t offset;
    LomShopList* lists;
    uint32_t list_count;
    LomShopEntry* entries;
    uint32_t entry_count;
} LomShopLists;

/**
 * @brief Name a kind of scene resource by its id, as the Python tools and the Lua API call it.
 * @param id The id the resource starts with, or LOM_RESOURCE_EMPTY for an entry with no bytes.
 * @return Its name, like "battle" or "shop_lists", "empty", or "unknown" for an id nothing knows.
 */
const char* lom_resource_kind_name(int32_t id);

/**
 * @brief Name a monster's drop handler, as the Python tools and the Lua API call it.
 * @param handler The handler byte of a drop slot.
 * @return Its name, like "inventory_item", or "no_drop" for a handler the game doesn't run.
 */
const char* lom_drop_handler_name(uint8_t handler);

/**
 * @brief Read a scene's resource directory: a table of offsets into the resource section, which may share a resource
 *        or point at an empty one. Each resource runs from its offset to the next one's, or to the section's end.
 * @param data The scene file.
 * @param header Its header.
 * @param resources Gets the directory's slots and its resources, in file order, each with the id it starts with. Free
 *        them with lom_scene_resources_free(), whatever this returns.
 * @return NULL, or what's wrong with the directory, or "out of memory".
 */
const char* lom_scene_resources_read(const uint8_t* data, const LomSceneHeader* header, LomSceneResources* resources);

/**
 * @brief Free what lom_scene_resources_read() made, leaving it empty.
 * @param resources The resources.
 */
void lom_scene_resources_free(LomSceneResources* resources);

/**
 * @brief Find the resource the game uses for an id: the first slot in the directory whose resource starts with it.
 * @param resources The resources.
 * @param id The id, like LOM_RESOURCE_BATTLE.
 * @return The resource, or NULL when the scene hasn't one.
 */
const LomSceneResource* lom_scene_resource_find(const LomSceneResources* resources, int32_t id);

/**
 * @brief Read a battle resource: its monster templates, with their drop slots, and the item records its template_item
 *        drops hand over, each under a key.
 * @param data The scene file.
 * @param resource The resource, from lom_scene_resources_read().
 * @param battle Gets the battle resource, every offset in the file. Free it with lom_battle_free(), whatever this
 *        returns.
 * @return NULL, or what's wrong with the resource, or "out of memory".
 */
const char* lom_battle_read(const uint8_t* data, const LomSceneResource* resource, LomBattle* battle);

/**
 * @brief Free what lom_battle_read() made, leaving it empty.
 * @param battle The battle resource.
 */
void lom_battle_free(LomBattle* battle);

/**
 * @brief Find the item record a template_item drop hands over: the first reward whose key is the monster's id times 16
 *        plus the drop's value, the one the game finds.
 * @param battle The battle resource.
 * @param monster The monster.
 * @param value The drop's value.
 * @return The reward's index, or -1 when no reward has that key.
 */
int32_t lom_battle_reward_for(const LomBattle* battle, const LomMonster* monster, uint8_t value);

/**
 * @brief Read a name stored in the game's text as plain ASCII, when it is: the US disc's monster and item names are.
 * @param bytes Where the name starts.
 * @param size How many bytes it can take.
 * @param name Gets the name and a NUL, so needs size + 1 bytes.
 * @return 1, or 0 for a name that isn't plain ASCII, like the Japanese disc's.
 */
int lom_ascii_name(const uint8_t* bytes, uint32_t size, char* name);

/**
 * @brief Read a shop lists resource: a header word, then offsets to each list, then the lists, each a count and the
 *        entries. Each entry is a word holding an item, whether it's one of the scene's item templates, and a price.
 * @param data The scene file.
 * @param resource The resource, from lom_scene_resources_read().
 * @param shops Gets the lists in the order the scripts number them, every offset in the file. Free them with
 *        lom_shop_lists_free(), whatever this returns.
 * @return NULL, or what's wrong with the resource, or "out of memory".
 */
const char* lom_shop_lists_read(const uint8_t* data, const LomSceneResource* resource, LomShopLists* shops);

/**
 * @brief Free what lom_shop_lists_read() made, leaving it empty.
 * @param shops The shop lists.
 */
void lom_shop_lists_free(LomShopLists* shops);

/**
 * @brief Count the item records in an item templates resource, which a shop's generated entries pick from. The first
 *        record starts 4 bytes into the resource.
 * @param data The scene file.
 * @param resource The resource, from lom_scene_resources_read().
 * @param count Gets how many records there are.
 * @return NULL, or what's wrong with the resource.
 */
const char* lom_item_templates_count(const uint8_t* data, const LomSceneResource* resource, uint32_t* count);

#ifdef __cplusplus
}
#endif

#endif
