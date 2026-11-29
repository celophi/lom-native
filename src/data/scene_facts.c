#include "scene_facts.h"

#include <stdlib.h>
#include <string.h>

enum
{
    CHEST_KIND_ACTOR = 0,
    CHEST_KIND_GROUP_ACTOR = 7,
    CHEST_RESOURCE = 5,
    CONTENTS_SLOT = 4,
    SETTING_SLOT = 5,
    INITIALIZER_SLOT = 15,
    NO_SCRIPT = 0xFFFF,
    EVENT_SCRIPT = 0x8000,
    FACING_BIT = 0x8000,
    INTERACTION_EVENTS = 3,
};

static const uint8_t s_chest_initializer[] = {
    0x40, 0x84, 0x20, 0xC0, 0x0C, 0x01, 0x02, 0xFF, 0x10, 0x00, 0x08, 0x40,
    0x40, 0xE0, 0x0C, 0x01, 0x02, 0xFF, 0x10, 0x00, 0x09, 0x40, 0x50, 0xE0,
};

static const uint8_t s_event_slots[] = {0, 2, 3, 8, 13, 14, 15};

typedef struct
{
    LomSceneFacts* facts;
    const LomEventScripts* scripts;
    uint32_t list_capacity;
    uint8_t* reached;
    uint32_t* stack;
} Builder;

/**
 * @brief Find one of an instruction's operands by name.
 * @param scripts The scripts.
 * @param instruction The instruction.
 * @param name The operand's name.
 * @return The operand, or NULL when it hasn't one by that name.
 */
static const LomEventOperand* operand_named(const LomEventScripts* scripts, const LomEventInstruction* instruction, const char* name)
{
    for (uint32_t i = 0; i < instruction->operand_count; ++i)
    {
        const LomEventOperand* operand = &scripts->operands[instruction->first_operand + i];

        if (strcmp(operand->name, name) == 0)
        {
            return operand;
        }
    }

    return NULL;
}

/**
 * @brief Copy one of an instruction's operands into a fact, or leave the fact's copy empty when it hasn't that operand.
 * @param scripts The scripts.
 * @param instruction The instruction.
 * @param name The operand's name.
 * @param into Gets the operand.
 */
static void copy_operand(const LomEventScripts* scripts, const LomEventInstruction* instruction, const char* name, LomEventOperand* into)
{
    const LomEventOperand* operand = operand_named(scripts, instruction, name);
    memset(into, 0, sizeof(*into));

    if (operand)
    {
        *into = *operand;
    }
}

/**
 * @brief Which of the two ways a chest hands over what it holds an instruction is: a misc command giving the item or
 *        the lucre in the chest's reward variable.
 * @param scripts The scripts.
 * @param instruction The instruction.
 * @return LOM_CHEST_REWARD_ITEM or LOM_CHEST_REWARD_MONEY, or LOM_CHEST_REWARD_NONE for any other instruction.
 */
static int chest_reward(const LomEventScripts* scripts, const LomEventInstruction* instruction)
{
    if (instruction->opcode != 0x44 || !instruction->subcommand)
    {
        return LOM_CHEST_REWARD_NONE;
    }

    const int item = strcmp(instruction->subcommand, "receive_item") == 0;
    const int money = strcmp(instruction->subcommand, "receive_money") == 0;
    const LomEventOperand* argument = operand_named(scripts, instruction, "argument");

    if ((!item && !money) || !argument || !(argument->flags & LOM_OPERAND_HAS_REFERENCE) || argument->reference != LOM_CHEST_REWARD_VARIABLE)
    {
        return LOM_CHEST_REWARD_NONE;
    }

    return item ? LOM_CHEST_REWARD_ITEM : LOM_CHEST_REWARD_MONEY;
}

/**
 * @brief Add a number to the facts' shared list.
 * @param b The builder.
 * @param value The number.
 * @return 1, or 0 if there was no memory for it.
 */
static int add_to_list(Builder* b, uint32_t value)
{
    LomSceneFacts* facts = b->facts;

    if (facts->list_count == b->list_capacity)
    {
        const uint32_t next = b->list_capacity ? b->list_capacity * 2 : 64;
        uint32_t* moved = realloc(facts->list, next * sizeof(uint32_t));

        if (!moved)
        {
            return 0;
        }

        facts->list = moved;
        b->list_capacity = next;
    }

    facts->list[facts->list_count++] = value;
    return 1;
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

int lom_layout_record_is_chest(const uint8_t* data, const LomSceneHeader* header, const LomLayoutRecord* record)
{
    const LomSceneSection* section = &header->sections[LOM_SCENE_EVENT_SCRIPTS];
    const uint32_t size = section->end - section->start;
    const uint8_t* scripts = data + section->start;
    const unsigned kind = (record->control >> 4) & 0xF;
    const uint16_t initializer = record->scripts[INITIALIZER_SLOT];

    if ((kind != CHEST_KIND_ACTOR && kind != CHEST_KIND_GROUP_ACTOR) || (record->source & 7) != CHEST_RESOURCE)
    {
        return 0;
    }

    if (initializer == NO_SCRIPT || !(initializer & EVENT_SCRIPT))
    {
        return 0;
    }

    const uint32_t table_offset = (uint32_t)(initializer & 0x7FFF) * 2;

    if (table_offset + 2 > size)
    {
        return 0;
    }

    const uint32_t script_offset = lom_data_u16(scripts + table_offset);

    return script_offset >= table_offset + 2 && script_offset <= size && size - script_offset >= sizeof(s_chest_initializer) &&
           memcmp(scripts + script_offset, s_chest_initializer, sizeof(s_chest_initializer)) == 0;
}

/**
 * @brief Work out what a chest holds and whether one of its enabled scripts hands it over, and add it to the facts.
 * @param b The builder.
 * @param record The chest's layout record.
 * @param index The record's index.
 * @return 1, or 0 if there was no memory.
 */
static int add_chest(Builder* b, const LomLayoutRecord* record, uint32_t index)
{
    LomSceneFacts* facts = b->facts;
    const LomEventScripts* scripts = b->scripts;
    LomChest chest = {0};
    int item = 0;
    int money = 0;

    chest.record = index;
    chest.record_offset = record->offset;
    chest.contents = record->scripts[CONTENTS_SLOT];
    chest.contents_offset = record->offset + LOM_LAYOUT_SCRIPTS_AT + CONTENTS_SLOT * 2;
    chest.chest_id = record->scripts[SETTING_SLOT] & 0x7FFF;
    chest.alternate_facing = (record->scripts[SETTING_SLOT] & FACING_BIT) != 0;
    chest.setting_offset = record->offset + LOM_LAYOUT_SCRIPTS_AT + SETTING_SLOT * 2;
    chest.first_giver = facts->list_count;

    for (uint32_t slot = 0; slot < LOM_LAYOUT_SCRIPT_COUNT; ++slot)
    {
        const uint16_t raw = record->scripts[slot];
        const int event_slot = memchr(s_event_slots, (int)slot, sizeof(s_event_slots)) != NULL;
        const unsigned enabled = record->enabled_events & (slot == 0 ? INTERACTION_EVENTS : 1u << slot);

        if (raw == NO_SCRIPT || slot == CONTENTS_SLOT || slot == SETTING_SLOT || (!event_slot && !(raw & EVENT_SCRIPT)) ||
            (slot == 0 && !(raw & EVENT_SCRIPT)) || !enabled)
        {
            continue;
        }

        lom_event_reach(scripts, raw & 0x7FFF, b->reached, b->stack);

        for (uint32_t i = 0; i < scripts->instruction_count; ++i)
        {
            const int reward = b->reached[i] ? chest_reward(scripts, &scripts->instructions[i]) : LOM_CHEST_REWARD_NONE;

            if (reward == LOM_CHEST_REWARD_NONE)
            {
                continue;
            }

            item |= reward == LOM_CHEST_REWARD_ITEM;
            money |= reward == LOM_CHEST_REWARD_MONEY;

            if (!add_to_list(b, scripts->instructions[i].offset))
            {
                return 0;
            }
        }
    }

    uint32_t* givers = facts->list + chest.first_giver;
    uint32_t count = facts->list_count - chest.first_giver;

    if (count)
    {
        qsort(givers, count, sizeof(uint32_t), by_value);
        uint32_t unique = 0;

        for (uint32_t i = 0; i < count; ++i)
        {
            if (unique == 0 || givers[unique - 1] != givers[i])
            {
                givers[unique++] = givers[i];
            }
        }

        count = unique;
        facts->list_count = chest.first_giver + count;
    }

    chest.giver_count = count;
    chest.kind = count ? LOM_CHEST_LOOT : LOM_CHEST_QUEST;
    chest.reward = item && money ? LOM_CHEST_REWARD_MIXED : item ? LOM_CHEST_REWARD_ITEM : money ? LOM_CHEST_REWARD_MONEY : LOM_CHEST_REWARD_NONE;
    facts->chests[facts->chest_count++] = chest;
    return 1;
}

/**
 * @brief Find the scene's doors and artifacts: every change_scene instruction, and every misc command that makes a
 *        land's artifact available.
 * @param b The builder.
 * @return 1, or 0 if there was no memory.
 */
static int find_doors_and_artifacts(Builder* b)
{
    LomSceneFacts* facts = b->facts;
    const LomEventScripts* scripts = b->scripts;

    for (uint32_t i = 0; i < scripts->instruction_count; ++i)
    {
        const LomEventInstruction* instruction = &scripts->instructions[i];

        if (strcmp(instruction->command, "change_scene") == 0)
        {
            LomDoor* door = &facts->doors[facts->door_count++];
            memset(door, 0, sizeof(*door));
            door->instruction = i;
            door->offset = instruction->offset;
            copy_operand(scripts, instruction, "scene_id", &door->scene_id);
            copy_operand(scripts, instruction, "object_id", &door->object_id);
            copy_operand(scripts, instruction, "audio", &door->audio);
            copy_operand(scripts, instruction, "spawn_id", &door->spawn_id);
        }
        else if (instruction->subcommand && strcmp(instruction->subcommand, "make_land_available") == 0)
        {
            LomArtifact* artifact = &facts->artifacts[facts->artifact_count++];
            memset(artifact, 0, sizeof(*artifact));
            artifact->instruction = i;
            artifact->offset = instruction->offset;
            copy_operand(scripts, instruction, "argument", &artifact->land);
        }
    }

    const uint32_t found = facts->door_count + facts->artifact_count;

    if (!found)
    {
        return 1;
    }

    uint8_t* hits = calloc((size_t)scripts->entry_count * found + 1, 1);

    if (!hits)
    {
        return 0;
    }

    for (uint32_t entry = 0; entry < scripts->entry_count; ++entry)
    {
        if (!lom_event_reach(scripts, entry, b->reached, b->stack))
        {
            continue;
        }

        for (uint32_t f = 0; f < found; ++f)
        {
            const uint32_t instruction = f < facts->door_count ? facts->doors[f].instruction : facts->artifacts[f - facts->door_count].instruction;
            hits[(size_t)entry * found + f] = b->reached[instruction];
        }
    }

    int ok = 1;

    for (uint32_t f = 0; f < found && ok; ++f)
    {
        uint32_t* first = f < facts->door_count ? &facts->doors[f].first_entry : &facts->artifacts[f - facts->door_count].first_entry;
        uint32_t* count = f < facts->door_count ? &facts->doors[f].entry_count : &facts->artifacts[f - facts->door_count].entry_count;
        *first = facts->list_count;

        for (uint32_t entry = 0; entry < scripts->entry_count && ok; ++entry)
        {
            if (hits[(size_t)entry * found + f])
            {
                ok = add_to_list(b, entry);
            }
        }

        *count = facts->list_count - *first;
    }

    free(hits);
    return ok;
}

/**
 * @brief Find the scene's shop openers: every open_shop instruction, with the list it opens when the script stores
 *        the list's index rather than reading it from a variable.
 * @param b The builder.
 * @return 1, or 0 if there was no memory.
 */
static int find_shop_openers(Builder* b)
{
    LomSceneFacts* facts = b->facts;
    const LomEventScripts* scripts = b->scripts;

    facts->shop_openers = malloc((scripts->instruction_count ? scripts->instruction_count : 1) * sizeof(LomShopOpener));

    if (!facts->shop_openers)
    {
        return 0;
    }

    for (uint32_t i = 0; i < scripts->instruction_count; ++i)
    {
        const LomEventInstruction* instruction = &scripts->instructions[i];

        if (strcmp(instruction->command, "open_shop") != 0)
        {
            continue;
        }

        LomShopOpener* opener = &facts->shop_openers[facts->shop_opener_count++];
        opener->offset = instruction->offset;
        opener->opcode = instruction->opcode;
        copy_operand(scripts, instruction, "list_index", &opener->list_index);
        copy_operand(scripts, instruction, "price_scale", &opener->price_scale);
        opener->list = LOM_SHOP_NO_LIST;

        if (opener->list_index.flags & LOM_OPERAND_HAS_VALUE && opener->list_index.value >= 0 &&
            (uint32_t)opener->list_index.value < facts->shops.list_count)
        {
            opener->list = (uint32_t)opener->list_index.value;
        }
    }

    return 1;
}

/**
 * @brief Read the resources the scene's monsters and shops come from: the battle resource, the shop lists and the
 *        item templates the game finds, each the first of its kind in the resource directory.
 * @param data The scene file.
 * @param header Its header.
 * @param facts Gets the resources, the battle, the shop lists and where the item templates are.
 * @return NULL, or what's wrong with one of them.
 */
static const char* read_resources(const uint8_t* data, const LomSceneHeader* header, LomSceneFacts* facts)
{
    const char* error = lom_scene_resources_read(data, header, &facts->resources);

    if (error)
    {
        return error;
    }

    const LomSceneResource* battle = lom_scene_resource_find(&facts->resources, LOM_RESOURCE_BATTLE);

    if (battle && (error = lom_battle_read(data, battle, &facts->battle)) != NULL)
    {
        return error;
    }

    const LomSceneResource* shops = lom_scene_resource_find(&facts->resources, LOM_RESOURCE_SHOP_LISTS);

    if (shops && (error = lom_shop_lists_read(data, shops, &facts->shops)) != NULL)
    {
        return error;
    }

    const LomSceneResource* templates = lom_scene_resource_find(&facts->resources, LOM_RESOURCE_ITEM_TEMPLATES);

    if (templates)
    {
        facts->item_templates_offset = templates->offset;
        return lom_item_templates_count(data, templates, &facts->item_template_count);
    }

    return NULL;
}

const char* lom_scene_facts_read(const uint8_t* data, const LomSceneHeader* header, const LomEventScripts* scripts, LomSceneFacts* facts)
{
    uint32_t records = 0;
    const char* error;

    memset(facts, 0, sizeof(*facts));
    error = lom_layout_count(data, header, &records);

    if (error)
    {
        return error;
    }

    Builder b = {facts, scripts, 0, NULL, NULL};
    const size_t instructions = scripts->instruction_count ? scripts->instruction_count : 1;
    b.reached = malloc(instructions);
    b.stack = malloc(instructions * sizeof(uint32_t));
    facts->chests = malloc((records ? records : 1) * sizeof(LomChest));
    facts->doors = malloc(instructions * sizeof(LomDoor));
    facts->artifacts = malloc(instructions * sizeof(LomArtifact));

    int ok = b.reached && b.stack && facts->chests && facts->doors && facts->artifacts;

    for (uint32_t i = 0; ok && i < records; ++i)
    {
        LomLayoutRecord record;
        lom_layout_record_read(data, header, i, &record);

        if (lom_layout_record_is_chest(data, header, &record))
        {
            ok = add_chest(&b, &record, i);
        }
    }

    ok = ok && find_doors_and_artifacts(&b);
    free(b.reached);
    free(b.stack);

    if (!ok)
    {
        return "out of memory";
    }

    error = read_resources(data, header, facts);

    if (error)
    {
        return error;
    }

    return find_shop_openers(&b) ? NULL : "out of memory";
}

void lom_scene_facts_free(LomSceneFacts* facts)
{
    free(facts->chests);
    free(facts->doors);
    free(facts->artifacts);
    free(facts->list);
    free(facts->shop_openers);
    lom_scene_resources_free(&facts->resources);
    lom_battle_free(&facts->battle);
    lom_shop_lists_free(&facts->shops);
    memset(facts, 0, sizeof(*facts));
}
