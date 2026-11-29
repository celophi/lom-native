#include "scene_resources.h"

#include <stdint.h>
#include <string.h>

#include "../support/lom_check.h"

#define RES (LOM_SCENE_HEADER_SIZE + 4)
#define BATTLE 20
#define TEMPLATES (BATTLE + 12)
#define MONSTER (BATTLE + 24)
#define REWARDS (MONSTER + LOM_MONSTER_HEADER_SIZE)
#define BATTLE_SIZE (REWARDS - BATTLE + 4 + LOM_BATTLE_REWARD_SIZE)
#define SHOP (BATTLE + BATTLE_SIZE)
#define SHOP_SIZE 20
#define ITEMS (SHOP + SHOP_SIZE)
#define ITEMS_SIZE (4 + LOM_ITEM_RECORD_SIZE)
#define RES_SIZE (ITEMS + ITEMS_SIZE)
#define FILE_SIZE (RES + RES_SIZE)

static uint8_t s_file[FILE_SIZE];
static LomSceneHeader s_header;

/**
 * @brief Write a little-endian value into the file.
 * @param at Where.
 * @param value The value.
 * @param width How many bytes.
 */
static void put(size_t at, uint32_t value, int width)
{
    for (int i = 0; i < width; ++i)
    {
        s_file[at + i] = (uint8_t)(value >> (i * 8));
    }
}

/**
 * @brief Build a scene whose only non-empty section is its resources: a directory of five slots, then a battle
 *        resource with one monster and one reward, a shop lists resource with one list of two entries, and item
 *        templates with one record. The fourth slot shares the shop lists, and the fifth points at the section's end,
 *        an empty resource. The monster is RABITE, id 3, dropping pickups, item 0x25, the reward under key 3 * 16 + 1
 *        and a restore, its other slots no drop. The shop sells item 0x21 for 100 and item template 0 for 50.
 */
static void build(void)
{
    memset(s_file, 0, sizeof(s_file));
    put(0, LOM_SCENE_HEADER_SIZE, 4);

    for (int section = 1; section < LOM_SCENE_SECTION_COUNT; ++section)
    {
        put((size_t)section * 4, section <= LOM_SCENE_RECORDS ? RES : FILE_SIZE, 4);
    }

    put(RES + 0, BATTLE, 4);
    put(RES + 4, SHOP, 4);
    put(RES + 8, ITEMS, 4);
    put(RES + 12, SHOP, 4);
    put(RES + 16, RES_SIZE, 4);

    put(RES + BATTLE, LOM_RESOURCE_BATTLE, 4);
    put(RES + BATTLE + 4, TEMPLATES - BATTLE, 4);
    put(RES + BATTLE + 8, REWARDS - BATTLE, 4);
    put(RES + TEMPLATES, 1, 4);
    put(RES + TEMPLATES + 4, MONSTER - TEMPLATES, 4);
    memcpy(s_file + RES + MONSTER, "RABITE", 6);
    s_file[RES + MONSTER + LOM_MONSTER_ID_AT] = 3;

    const uint8_t drops[LOM_MONSTER_DROP_SLOTS * 2] = {0, 0x12, 2, 0x25, 3, 1, 1, 0x80, 4, 0, 4, 0, 4, 0, 4, 0};
    memcpy(s_file + RES + MONSTER + LOM_MONSTER_DROPS_AT, drops, sizeof(drops));
    put(RES + REWARDS, 0xAAAA, 2);
    put(RES + REWARDS + 2, 1, 2);
    put(RES + REWARDS + 4, 3 * LOM_MONSTER_REWARD_KEYS + 1, 4);
    memcpy(s_file + RES + REWARDS + 8, "CLAW", 4);

    put(RES + SHOP, 0xAAAA000Au, 4);
    put(RES + SHOP + 4, 8, 4);
    put(RES + SHOP + 8, 2, 4);
    put(RES + SHOP + 12, 0x21 | 100u << 9, 4);
    put(RES + SHOP + 16, 0 | 1u << 8 | 50u << 9, 4);

    put(RES + ITEMS, LOM_RESOURCE_ITEM_TEMPLATES | 1u << 16, 4);

    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &s_header) == NULL);
}

/**
 * @brief Read the directory, checking it decodes.
 * @param resources Gets it.
 */
static void read_directory(LomSceneResources* resources)
{
    CHECK(lom_scene_resources_read(s_file, &s_header, resources) == NULL);
}

/**
 * @brief Check the directory: four resources in file order with their ids and kinds, a slot shared by two, the empty
 *        one at the end, and the one the game finds for each id.
 */
static void reads_the_directory(void)
{
    LomSceneResources resources;
    build();
    read_directory(&resources);

    CHECK(resources.offset == RES && resources.size == RES_SIZE);
    CHECK(resources.slot_count == 5 && resources.resource_count == 4);
    CHECK(resources.resources[0].offset == RES + BATTLE && resources.resources[0].size == BATTLE_SIZE);
    CHECK(resources.resources[0].id == LOM_RESOURCE_BATTLE);
    CHECK(strcmp(lom_resource_kind_name(resources.resources[0].id), "battle") == 0);
    CHECK(resources.resources[1].offset == RES + SHOP && resources.resources[1].size == SHOP_SIZE);
    CHECK(resources.resources[1].id == LOM_RESOURCE_SHOP_LISTS);
    CHECK(resources.resources[2].id == LOM_RESOURCE_ITEM_TEMPLATES && resources.resources[2].size == ITEMS_SIZE);
    CHECK(resources.resources[3].size == 0 && resources.resources[3].id == LOM_RESOURCE_EMPTY);
    CHECK(strcmp(lom_resource_kind_name(LOM_RESOURCE_EMPTY), "empty") == 0);
    CHECK(strcmp(lom_resource_kind_name(2), "unknown") == 0);
    CHECK(strcmp(lom_resource_kind_name(0x104), "item_column_text") == 0);
    CHECK(resources.slots[1].resource == 1 && resources.slots[3].resource == 1 && resources.slots[3].relative_offset == SHOP);
    CHECK(resources.slots[4].resource == 3);
    CHECK(lom_scene_resource_find(&resources, LOM_RESOURCE_BATTLE) == &resources.resources[0]);
    CHECK(lom_scene_resource_find(&resources, LOM_RESOURCE_SHOP_LISTS) == &resources.resources[1]);
    CHECK(lom_scene_resource_find(&resources, 7) == NULL);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Check an empty resource section has no resources and no error.
 */
static void reads_no_resources(void)
{
    LomSceneResources resources;
    build();
    put(LOM_SCENE_RECORDS * 4, FILE_SIZE, 4);
    put((LOM_SCENE_RECORDS - 1) * 4, FILE_SIZE, 4);
    put((LOM_SCENE_RECORDS - 2) * 4, FILE_SIZE, 4);
    put((LOM_SCENE_RECORDS - 3) * 4, FILE_SIZE, 4);
    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &s_header) == NULL);
    read_directory(&resources);
    CHECK(resources.resource_count == 0 && resources.slot_count == 0);
    CHECK(lom_scene_resource_find(&resources, LOM_RESOURCE_BATTLE) == NULL);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Change a word of the directory and check what reading it says.
 * @param at Where in the section.
 * @param value The word.
 * @param expected The error.
 */
static void directory_refused(uint32_t at, uint32_t value, const char* expected)
{
    LomSceneResources resources;
    build();
    put(RES + at, value, 4);
    const char* error = lom_scene_resources_read(s_file, &s_header, &resources);
    CHECK_DETAIL(error && strcmp(error, expected) == 0, error ? error : "no error");
    CHECK(resources.resource_count == 0);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Check a directory whose size or offsets don't fit the section is refused.
 */
static void refuses_broken_directories(void)
{
    directory_refused(0, 2, "invalid scene resource directory size");
    directory_refused(0, RES_SIZE + 4, "invalid scene resource directory size");
    directory_refused(4, 2, "scene resource offset outside the section or unaligned");
    directory_refused(4, 202, "scene resource offset outside the section or unaligned");
    directory_refused(4, RES_SIZE + 4, "scene resource offset outside the section or unaligned");
}

/**
 * @brief Check the battle resource: its monster with each drop slot, its reward, and which reward a template_item drop
 *        hands over.
 */
static void reads_the_battle(void)
{
    LomSceneResources resources;
    LomBattle battle;
    char name[LOM_MONSTER_NAME_SIZE + 1];
    build();
    read_directory(&resources);
    CHECK(lom_battle_read(s_file, &resources.resources[0], &battle) == NULL);

    CHECK(battle.offset == RES + BATTLE && battle.templates_offset == RES + TEMPLATES && battle.rewards_offset == RES + REWARDS);
    CHECK(battle.reward_marker == 0xAAAA);
    CHECK(battle.monster_count == 1);

    const LomMonster* monster = &battle.monsters[0];
    CHECK(monster->offset == RES + MONSTER && monster->size == LOM_MONSTER_HEADER_SIZE);
    CHECK(monster->id == 3 && monster->action_count == 0);
    CHECK(monster->drops[0].handler == LOM_DROP_EXPERIENCE_AND_MONEY && monster->drops[0].value == 0x12);
    CHECK(monster->drops[1].handler == LOM_DROP_INVENTORY_ITEM && monster->drops[1].value == 0x25);
    CHECK(monster->drops[2].handler == LOM_DROP_TEMPLATE_ITEM && monster->drops[2].value == 1);
    CHECK(monster->drops[3].handler == LOM_DROP_RESTORE && monster->drops[3].value == 0x80);
    CHECK(strcmp(lom_drop_handler_name(monster->drops[1].handler), "inventory_item") == 0);
    CHECK(strcmp(lom_drop_handler_name(monster->drops[4].handler), "no_drop") == 0);
    CHECK(lom_ascii_name(s_file + monster->offset, LOM_MONSTER_NAME_SIZE, name) && strcmp(name, "RABITE") == 0);

    CHECK(battle.reward_count == 1);
    CHECK(battle.rewards[0].offset == RES + REWARDS + 4 && battle.rewards[0].key == 3 * LOM_MONSTER_REWARD_KEYS + 1);
    CHECK(lom_ascii_name(s_file + battle.rewards[0].offset + 4, LOM_REWARD_NAME_SIZE, name) && strcmp(name, "CLAW") == 0);
    CHECK(lom_battle_reward_for(&battle, monster, 1) == 0);
    CHECK(lom_battle_reward_for(&battle, monster, 2) == -1);

    lom_battle_free(&battle);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Check two template table slots can share a monster, which runs to the rewards.
 */
static void shares_a_monster(void)
{
    LomSceneResources resources;
    LomBattle battle;
    build();
    put(RES + TEMPLATES, 2, 4);
    put(RES + TEMPLATES + 8, MONSTER - TEMPLATES, 4);
    read_directory(&resources);
    CHECK(lom_battle_read(s_file, &resources.resources[0], &battle) == NULL);
    CHECK(battle.monster_count == 2 && battle.monsters[1].offset == RES + MONSTER && battle.monsters[1].size == LOM_MONSTER_HEADER_SIZE);
    lom_battle_free(&battle);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Change a word of the battle resource and check what reading it says.
 * @param at Where in the section.
 * @param value The word.
 * @param expected The error.
 */
static void battle_refused(uint32_t at, uint32_t value, const char* expected)
{
    LomSceneResources resources;
    LomBattle battle;
    build();
    read_directory(&resources);
    put(RES + at, value, 4);
    const char* error = lom_battle_read(s_file, &resources.resources[0], &battle);
    CHECK_DETAIL(error && strcmp(error, expected) == 0, error ? error : "no error");
    lom_battle_free(&battle);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Check a battle resource whose tables don't fit is refused, never read past.
 */
static void refuses_broken_battles(void)
{
    LomBattle battle;
    build();
    const LomSceneResource small = {RES + BATTLE, 8, LOM_RESOURCE_BATTLE};
    CHECK(strcmp(lom_battle_read(s_file, &small, &battle), "truncated battle resource header") == 0);
    lom_battle_free(&battle);

    battle_refused(BATTLE + 4, 8, "invalid battle table offsets");
    battle_refused(BATTLE + 4, 14, "invalid battle table offsets");
    battle_refused(BATTLE + 8, BATTLE_SIZE, "invalid battle table offsets");
    battle_refused(BATTLE + 8, 8, "invalid battle table offsets");
    battle_refused(TEMPLATES, 0x40000000, "monster offset table exceeds battle templates");
    battle_refused(TEMPLATES, 100, "monster offset table exceeds battle templates");
    battle_refused(TEMPLATES + 4, 4, "monster offset outside template table or unaligned");
    battle_refused(TEMPLATES + 4, 14, "monster offset outside template table or unaligned");
    battle_refused(TEMPLATES + 4, REWARDS - TEMPLATES, "monster offset outside template table or unaligned");
    battle_refused(TEMPLATES + 4, REWARDS - TEMPLATES - 4, "truncated monster template");
    battle_refused(MONSTER + LOM_MONSTER_ACTION_COUNT_AT, 1, "monster actions exceed template");
    battle_refused(MONSTER + LOM_MONSTER_ACTION_COUNT_AT, 0xFFFFFFFFu, "monster actions exceed template");
    battle_refused(REWARDS, 0xAAAA | 2u << 16, "reward items exceed battle resource");
}

/**
 * @brief Check the shop list: where it is, and each entry's word, item, whether it's an item template, and price.
 */
static void reads_the_shops(void)
{
    LomSceneResources resources;
    LomShopLists shops;
    build();
    read_directory(&resources);
    CHECK(lom_shop_lists_read(s_file, &resources.resources[1], &shops) == NULL);

    CHECK(shops.offset == RES + SHOP && shops.list_count == 1 && shops.entry_count == 2);
    CHECK(shops.lists[0].offset == RES + SHOP + 8 && shops.lists[0].count == 2 && shops.lists[0].first_entry == 0);
    CHECK(shops.entries[0].offset == RES + SHOP + 12 && shops.entries[1].offset == RES + SHOP + 16);
    CHECK(LOM_SHOP_ENTRY_ITEM(shops.entries[0].word) == 0x21 && !LOM_SHOP_ENTRY_GENERATED(shops.entries[0].word));
    CHECK(LOM_SHOP_ENTRY_PRICE(shops.entries[0].word) == 100);
    CHECK(LOM_SHOP_ENTRY_ITEM(shops.entries[1].word) == 0 && LOM_SHOP_ENTRY_GENERATED(shops.entries[1].word));
    CHECK(LOM_SHOP_ENTRY_PRICE(shops.entries[1].word) == 50);

    lom_shop_lists_free(&shops);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Change a word of the shop lists and check what reading them says.
 * @param at Where in the section.
 * @param value The word.
 * @param expected The error.
 */
static void shops_refused(uint32_t at, uint32_t value, const char* expected)
{
    LomSceneResources resources;
    LomShopLists shops;
    build();
    read_directory(&resources);
    put(RES + at, value, 4);
    const char* error = lom_shop_lists_read(s_file, &resources.resources[1], &shops);
    CHECK_DETAIL(error && strcmp(error, expected) == 0, error ? error : "no error");
    lom_shop_lists_free(&shops);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Check shop lists whose offsets or counts don't fit are refused.
 */
static void refuses_broken_shops(void)
{
    LomShopLists shops;
    build();
    const LomSceneResource small = {RES + SHOP, 4, LOM_RESOURCE_SHOP_LISTS};
    CHECK(strcmp(lom_shop_lists_read(s_file, &small, &shops), "truncated shop directory") == 0);
    lom_shop_lists_free(&shops);

    shops_refused(SHOP + 4, 6, "invalid shop directory size");
    shops_refused(SHOP + 4, 4, "invalid shop directory size");
    shops_refused(SHOP + 4, SHOP_SIZE + 4, "invalid shop directory size");
    shops_refused(SHOP + 4, 20, "shop list offset outside payload");
    shops_refused(SHOP + 8, 3, "shop entries exceed resource");
    shops_refused(SHOP + 8, 0x40000000, "shop entries exceed resource");
}

/**
 * @brief Check the item templates are counted, and a count that doesn't fit is refused.
 */
static void counts_the_item_templates(void)
{
    LomSceneResources resources;
    uint32_t count = 0;
    build();
    read_directory(&resources);
    CHECK(lom_item_templates_count(s_file, &resources.resources[2], &count) == NULL && count == 1);

    put(RES + ITEMS + 2, 2, 2);
    CHECK(strcmp(lom_item_templates_count(s_file, &resources.resources[2], &count), "item templates exceed scene resource") == 0);

    const LomSceneResource small = {RES + ITEMS, 0, LOM_RESOURCE_EMPTY};
    CHECK(strcmp(lom_item_templates_count(s_file, &small, &count), "truncated scene resource header") == 0);
    lom_scene_resources_free(&resources);
}

/**
 * @brief Check names that aren't plain ASCII aren't read as text, and one that fills its bytes ends there.
 */
static void reads_only_ascii_names(void)
{
    char name[5];
    const uint8_t japanese[] = {0x82, 0xA0, 0};
    const uint8_t full[] = {'A', 'B', 'C', 'D'};
    CHECK(!lom_ascii_name(japanese, sizeof(japanese), name) && name[0] == '\0');
    CHECK(lom_ascii_name(full, sizeof(full), name) && strcmp(name, "ABCD") == 0);
}

int main(void)
{
    reads_the_directory();
    reads_no_resources();
    refuses_broken_directories();
    reads_the_battle();
    shares_a_monster();
    refuses_broken_battles();
    reads_the_shops();
    refuses_broken_shops();
    counts_the_item_templates();
    reads_only_ascii_names();
    puts("Scene resources passed.");
    return 0;
}
