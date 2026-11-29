#include "scene_resources.h"

#include <stdlib.h>
#include <string.h>

typedef struct
{
    int32_t id;
    const char* name;
} KindName;

static const KindName s_kind_names[] = {
    {1, "battle"},
    {3, "guest_templates"},
    {4, "equipment_generation"},
    {5, "item_templates"},
    {6, "triggers"},
    {7, "companion_templates"},
    {8, "item_names"},
    {9, "coordinate_labels"},
    {10, "shop_lists"},
    {11, "effect_picks"},
    {12, "text"},
    {13, "weapon_templates"},
    {14, "armor_templates"},
    {15, "instrument_generation"},
    {16, "effect_thresholds"},
    {17, "item_values"},
    {18, "region_effects"},
    {19, "nibble_table"},
    {0x100, "golem_names"},
    {0x101, "object_text"},
    {0x102, "object_values"},
    {0x103, "item_entry_text"},
    {0x104, "item_column_text"},
};

static const char* const s_drop_handler_names[LOM_DROP_HANDLER_COUNT] = {
    "experience_and_money",
    "restore",
    "inventory_item",
    "template_item",
};

const char* lom_resource_kind_name(int32_t id)
{
    if (id == LOM_RESOURCE_EMPTY)
    {
        return "empty";
    }

    for (size_t i = 0; i < sizeof(s_kind_names) / sizeof(s_kind_names[0]); ++i)
    {
        if (s_kind_names[i].id == id)
        {
            return s_kind_names[i].name;
        }
    }

    return "unknown";
}

const char* lom_drop_handler_name(uint8_t handler)
{
    return handler < LOM_DROP_HANDLER_COUNT ? s_drop_handler_names[handler] : "no_drop";
}

/**
 * @brief Order offsets.
 * @param a One offset.
 * @param b The other.
 * @return Less than, equal to or more than 0, as qsort() wants.
 */
static int by_value(const void* a, const void* b)
{
    const uint32_t x = *(const uint32_t*)a;
    const uint32_t y = *(const uint32_t*)b;
    return (x > y) - (x < y);
}

/**
 * @brief Sort offsets and drop the repeats.
 * @param values The offsets, sorted in place.
 * @param count How many there are.
 * @return How many different ones there are, now at the front.
 */
static uint32_t sort_unique(uint32_t* values, uint32_t count)
{
    uint32_t unique = 0;

    qsort(values, count, sizeof(uint32_t), by_value);

    for (uint32_t i = 0; i < count; ++i)
    {
        if (unique == 0 || values[unique - 1] != values[i])
        {
            values[unique++] = values[i];
        }
    }

    return unique;
}

/**
 * @brief Find an offset in sorted, different offsets.
 * @param values The offsets.
 * @param count How many there are.
 * @param value The offset, which is one of them.
 * @return Its index.
 */
static uint32_t index_of(const uint32_t* values, uint32_t count, uint32_t value)
{
    uint32_t low = 0;
    uint32_t high = count;

    while (high - low > 1)
    {
        const uint32_t middle = low + (high - low) / 2;

        if (values[middle] <= value)
        {
            low = middle;
        }
        else
        {
            high = middle;
        }
    }

    return low;
}

const char* lom_scene_resources_read(const uint8_t* data, const LomSceneHeader* header, LomSceneResources* resources)
{
    const LomSceneSection* section = &header->sections[LOM_SCENE_RECORDS];
    const uint32_t size = section->end - section->start;
    const uint8_t* bytes = data + section->start;

    memset(resources, 0, sizeof(*resources));
    resources->offset = section->start;
    resources->size = size;

    if (size == 0)
    {
        return NULL;
    }

    if (size < 4)
    {
        return "truncated scene resource directory";
    }

    const uint32_t table = lom_data_u32(bytes);

    if (table < 4 || table % 4 || table > size)
    {
        return "invalid scene resource directory size";
    }

    const uint32_t count = table / 4;

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t offset = lom_data_u32(bytes + i * 4);

        if (offset < table || offset > size || offset % 4)
        {
            return "scene resource offset outside the section or unaligned";
        }
    }

    uint32_t* starts = malloc(count * sizeof(uint32_t));
    resources->slots = malloc(count * sizeof(LomResourceSlot));
    resources->resources = malloc(count * sizeof(LomSceneResource));

    if (!starts || !resources->slots || !resources->resources)
    {
        free(starts);
        return "out of memory";
    }

    for (uint32_t i = 0; i < count; ++i)
    {
        starts[i] = lom_data_u32(bytes + i * 4);
    }

    const uint32_t unique = sort_unique(starts, count);

    for (uint32_t i = 0; i < unique; ++i)
    {
        LomSceneResource* resource = &resources->resources[i];
        const uint32_t end = i + 1 < unique ? starts[i + 1] : size;
        resource->offset = section->start + starts[i];
        resource->size = end - starts[i];
        resource->id = resource->size ? lom_data_u16(bytes + starts[i]) : LOM_RESOURCE_EMPTY;
    }

    resources->resource_count = unique;
    resources->slot_count = count;

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t offset = lom_data_u32(bytes + i * 4);
        resources->slots[i].relative_offset = offset;
        resources->slots[i].resource = index_of(starts, unique, offset);
    }

    free(starts);
    return NULL;
}

void lom_scene_resources_free(LomSceneResources* resources)
{
    free(resources->slots);
    free(resources->resources);
    memset(resources, 0, sizeof(*resources));
}

const LomSceneResource* lom_scene_resource_find(const LomSceneResources* resources, int32_t id)
{
    for (uint32_t i = 0; i < resources->slot_count; ++i)
    {
        const LomSceneResource* resource = &resources->resources[resources->slots[i].resource];

        if (resource->id == id)
        {
            return resource;
        }
    }

    return NULL;
}

/**
 * @brief Read one monster template, after its size is known.
 * @param bytes Where it starts.
 * @param size How many bytes it has, up to the next template or the rewards.
 * @param offset Its offset in the file.
 * @param monster Gets the template.
 * @return NULL, or what's wrong with it.
 */
static const char* read_monster(const uint8_t* bytes, uint32_t size, uint32_t offset, LomMonster* monster)
{
    if (size < LOM_MONSTER_HEADER_SIZE)
    {
        return "truncated monster template";
    }

    const int32_t action_count = (int32_t)lom_data_u32(bytes + LOM_MONSTER_ACTION_COUNT_AT);

    if (action_count < 0 || LOM_MONSTER_HEADER_SIZE + (uint64_t)action_count * LOM_MONSTER_ACTION_SIZE > size)
    {
        return "monster actions exceed template";
    }

    monster->offset = offset;
    monster->size = size;
    monster->id = bytes[LOM_MONSTER_ID_AT];
    monster->action_count = action_count;

    for (int slot = 0; slot < LOM_MONSTER_DROP_SLOTS; ++slot)
    {
        monster->drops[slot].handler = bytes[LOM_MONSTER_DROPS_AT + slot * 2];
        monster->drops[slot].value = bytes[LOM_MONSTER_DROPS_AT + slot * 2 + 1];
    }

    return NULL;
}

const char* lom_battle_read(const uint8_t* data, const LomSceneResource* resource, LomBattle* battle)
{
    const uint8_t* bytes = data + resource->offset;
    const uint32_t size = resource->size;

    memset(battle, 0, sizeof(*battle));
    battle->offset = resource->offset;

    if (size < 12)
    {
        return "truncated battle resource header";
    }

    const uint32_t templates = lom_data_u32(bytes + 4);
    const uint32_t rewards = lom_data_u32(bytes + 8);

    if (templates < 12 || templates > rewards || rewards > size - 4 || templates % 4 || rewards % 4)
    {
        return "invalid battle table offsets";
    }

    const uint32_t count = lom_data_u32(bytes + templates);
    const uint32_t span = rewards - templates;

    if (4 + (uint64_t)count * 4 > span)
    {
        return "monster offset table exceeds battle templates";
    }

    const uint32_t table = 4 + count * 4;
    const uint8_t* offsets = bytes + templates + 4;

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t start = lom_data_u32(offsets + i * 4);

        if (start < table || start >= span || start % 4)
        {
            return "monster offset outside template table or unaligned";
        }
    }

    uint32_t* starts = malloc((count ? count : 1) * sizeof(uint32_t));
    battle->monsters = malloc((count ? count : 1) * sizeof(LomMonster));

    if (!starts || !battle->monsters)
    {
        free(starts);
        return "out of memory";
    }

    for (uint32_t i = 0; i < count; ++i)
    {
        starts[i] = lom_data_u32(offsets + i * 4);
    }

    const uint32_t unique = sort_unique(starts, count);

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t start = lom_data_u32(offsets + i * 4);
        const uint32_t next = index_of(starts, unique, start) + 1;
        const uint32_t end = next < unique ? starts[next] : span;
        const char* error = read_monster(bytes + templates + start, end - start, resource->offset + templates + start, &battle->monsters[i]);

        if (error)
        {
            free(starts);
            return error;
        }

        battle->monster_count = i + 1;
    }

    free(starts);
    battle->templates_offset = resource->offset + templates;
    battle->rewards_offset = resource->offset + rewards;
    battle->reward_marker = lom_data_u16(bytes + rewards);

    const uint32_t reward_count = lom_data_u16(bytes + rewards + 2);

    if (rewards + 4 + (uint64_t)reward_count * LOM_BATTLE_REWARD_SIZE > size)
    {
        return "reward items exceed battle resource";
    }

    battle->rewards = malloc((reward_count ? reward_count : 1) * sizeof(LomBattleReward));

    if (!battle->rewards)
    {
        return "out of memory";
    }

    for (uint32_t i = 0; i < reward_count; ++i)
    {
        const uint32_t start = rewards + 4 + i * LOM_BATTLE_REWARD_SIZE;
        battle->rewards[i].offset = resource->offset + start;
        battle->rewards[i].key = lom_data_u32(bytes + start);
    }

    battle->reward_count = reward_count;
    return NULL;
}

void lom_battle_free(LomBattle* battle)
{
    free(battle->monsters);
    free(battle->rewards);
    memset(battle, 0, sizeof(*battle));
}

int32_t lom_battle_reward_for(const LomBattle* battle, const LomMonster* monster, uint8_t value)
{
    const uint32_t key = (uint32_t)monster->id * LOM_MONSTER_REWARD_KEYS + value;

    for (uint32_t i = 0; i < battle->reward_count; ++i)
    {
        if (battle->rewards[i].key == key)
        {
            return (int32_t)i;
        }
    }

    return -1;
}

int lom_ascii_name(const uint8_t* bytes, uint32_t size, char* name)
{
    uint32_t length = 0;

    while (length < size && bytes[length])
    {
        if (bytes[length] < 32 || bytes[length] >= 127)
        {
            name[0] = '\0';
            return 0;
        }

        name[length] = (char)bytes[length];
        ++length;
    }

    name[length] = '\0';
    return 1;
}

const char* lom_shop_lists_read(const uint8_t* data, const LomSceneResource* resource, LomShopLists* shops)
{
    const uint8_t* bytes = data + resource->offset;
    const uint32_t size = resource->size;
    uint64_t entries = 0;

    memset(shops, 0, sizeof(*shops));
    shops->offset = resource->offset;

    if (size < 8)
    {
        return "truncated shop directory";
    }

    const uint32_t first = lom_data_u32(bytes + 4);

    if (first < 8 || first % 4 || first > size)
    {
        return "invalid shop directory size";
    }

    const uint32_t count = first / 4 - 1;

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t start = lom_data_u32(bytes + 4 + i * 4);

        if (start < first || start % 4 || (uint64_t)start + 4 > size)
        {
            return "shop list offset outside payload";
        }

        const uint32_t length = lom_data_u32(bytes + start);

        if (start + 4 + (uint64_t)length * 4 > size)
        {
            return "shop entries exceed resource";
        }

        entries += length;
    }

    shops->lists = malloc(count * sizeof(LomShopList));
    shops->entries = malloc((entries ? (size_t)entries : 1) * sizeof(LomShopEntry));

    if (!shops->lists || !shops->entries)
    {
        return "out of memory";
    }

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t start = lom_data_u32(bytes + 4 + i * 4);
        LomShopList* list = &shops->lists[i];
        list->offset = resource->offset + start;
        list->count = lom_data_u32(bytes + start);
        list->first_entry = shops->entry_count;

        for (uint32_t j = 0; j < list->count; ++j)
        {
            LomShopEntry* entry = &shops->entries[shops->entry_count++];
            entry->offset = resource->offset + start + 4 + j * 4;
            entry->word = lom_data_u32(bytes + start + 4 + j * 4);
        }
    }

    shops->list_count = count;
    return NULL;
}

void lom_shop_lists_free(LomShopLists* shops)
{
    free(shops->lists);
    free(shops->entries);
    memset(shops, 0, sizeof(*shops));
}

const char* lom_item_templates_count(const uint8_t* data, const LomSceneResource* resource, uint32_t* count)
{
    const uint8_t* bytes = data + resource->offset;

    if (resource->size < 4)
    {
        return "truncated scene resource header";
    }

    *count = lom_data_u16(bytes + 2);

    if (4 + (uint64_t)*count * LOM_ITEM_RECORD_SIZE > resource->size)
    {
        return "item templates exceed scene resource";
    }

    return NULL;
}
