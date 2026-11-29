#include "scenes_api.h"

#include "event_script.h"
#include "lom_native_mod_disc.h"
#include "scene_facts.h"
#include "scene_file.h"
#include "scene_resources.h"

extern "C"
{
#include "lauxlib.h"
#include "lua.h"
}

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace lom::mods
{

namespace
{

constexpr const char* entry_kinds[] = {"code", "empty", "not_code"};

struct LayoutField
{
    const char* name;

    int offset;
};

constexpr LayoutField layout_fields[] = {
    {"control", LOM_LAYOUT_CONTROL_AT},
    {"condition_variable", LOM_LAYOUT_CONDITION_VARIABLE_AT},
    {"condition_minimum", LOM_LAYOUT_CONDITION_MINIMUM_AT},
    {"condition_maximum", LOM_LAYOUT_CONDITION_MAXIMUM_AT},
    {"position", LOM_LAYOUT_POSITION_AT},
    {"source", LOM_LAYOUT_SOURCE_AT},
    {"enabled_events", LOM_LAYOUT_ENABLED_EVENTS_AT},
    {"scripts", LOM_LAYOUT_SCRIPTS_AT},
};

struct Scene
{
    const std::uint8_t* data;

    std::size_t size;

    LomSceneHeader header;

    std::uint32_t layout_count;

    LomEventScripts scripts;

    LomSceneFacts facts;

    bool whole;
};

/**
 * @brief Set a whole number field on the table on top of the stack.
 * @param state The state.
 * @param name The field.
 * @param value The number.
 */
void set_integer(lua_State* state, const char* name, lua_Integer value)
{
    lua_pushinteger(state, value);
    lua_setfield(state, -2, name);
}

/**
 * @brief Set a text field on the table on top of the stack.
 * @param state The state.
 * @param name The field.
 * @param value The text.
 */
void set_string(lua_State* state, const char* name, const char* value)
{
    lua_pushstring(state, value);
    lua_setfield(state, -2, name);
}

/**
 * @brief Set a field to true on the table on top of the stack, when a flag is set; otherwise leave it nil.
 * @param state The state.
 * @param name The field.
 * @param on Whether the flag is set.
 */
void set_flag(lua_State* state, const char* name, bool on)
{
    if (on)
    {
        lua_pushboolean(state, 1);
        lua_setfield(state, -2, name);
    }
}

/**
 * @brief Push a table with an offset and a size.
 * @param state The state.
 * @param offset The offset.
 * @param size The size.
 */
void push_span(lua_State* state, lua_Integer offset, lua_Integer size)
{
    lua_createtable(state, 0, 2);
    set_integer(state, "offset", offset);
    set_integer(state, "size", size);
}

/**
 * @brief Push a successor: its kind, and where it goes, whether that's a decoded instruction, the condition a return
 *        happens on, or an indexed jump's table, as each kind has.
 * @param state The state.
 * @param successor The successor.
 */
void push_successor(lua_State* state, const LomEventSuccessor& successor)
{
    lua_createtable(state, 0, 3);
    set_string(state, "kind", lom_successor_kind_name(successor.kind));

    if (successor.has_target)
    {
        set_integer(state, "target", successor.target);
        lua_pushboolean(state, successor.resolved);
        lua_setfield(state, -2, "resolved");
    }

    if (successor.kind == LOM_SUCCESSOR_RETURN && successor.condition != LOM_SUCCESSOR_RETURN)
    {
        set_string(state, "condition", lom_successor_kind_name(successor.condition));
    }

    if (successor.kind == LOM_SUCCESSOR_INDEXED_JUMP)
    {
        set_integer(state, "table_offset", successor.table_offset);
    }
}

/**
 * @brief Push an operand: how it's stored, where, and its value or the variable it names.
 * @param state The state.
 * @param operand The operand.
 */
void push_operand(lua_State* state, const LomEventOperand& operand)
{
    lua_createtable(state, 0, 5);
    set_string(state, "encoding", lom_operand_encoding_name(operand.encoding));
    set_integer(state, "offset", operand.offset);
    set_integer(state, "size", operand.size);

    if (operand.flags & LOM_OPERAND_HAS_VALUE)
    {
        set_integer(state, "value", operand.value);
    }

    if (operand.flags & LOM_OPERAND_HAS_REFERENCE)
    {
        set_integer(state, "reference", operand.reference);
    }

    set_flag(state, "owner", operand.flags & LOM_OPERAND_MEANS_OWNER);
    set_flag(state, "owner_when_255", operand.flags & LOM_OPERAND_OWNER_WHEN_255);
    set_flag(state, "keep_top_bit", operand.flags & LOM_OPERAND_KEEP_TOP_BIT);
}

/**
 * @brief Push one instruction: where it is, what it is, its operands by name, a switch's cases and where it can go
 *        next.
 * @param state The state.
 * @param scripts The scripts it's in.
 * @param instruction The instruction.
 */
void push_instruction(lua_State* state, const LomEventScripts& scripts, const LomEventInstruction& instruction)
{
    lua_createtable(state, 0, 9);
    set_integer(state, "offset", instruction.offset);
    set_integer(state, "size", instruction.size);
    set_integer(state, "opcode", instruction.opcode);
    set_string(state, "command", instruction.command);

    if (instruction.subcommand)
    {
        set_string(state, "subcommand", instruction.subcommand);
    }

    if (instruction.calculation)
    {
        set_string(state, "calculation", instruction.calculation);
    }

    if (instruction.descriptor_count)
    {
        push_span(state, instruction.descriptor_offset, instruction.descriptor_count);
        lua_setfield(state, -2, "descriptor");
    }

    lua_createtable(state, 0, static_cast<int>(instruction.operand_count));

    for (std::uint32_t i = 0; i < instruction.operand_count; ++i)
    {
        const LomEventOperand& operand = scripts.operands[instruction.first_operand + i];
        push_operand(state, operand);
        lua_setfield(state, -2, operand.name);
    }

    lua_setfield(state, -2, "operands");

    if (instruction.case_count)
    {
        lua_createtable(state, static_cast<int>(instruction.case_count), 0);

        for (std::uint32_t i = 0; i < instruction.case_count; ++i)
        {
            const LomEventCase& item = scripts.cases[instruction.first_case + i];
            push_successor(state, item.successor);
            set_integer(state, "offset", item.offset);
            set_integer(state, "key", item.key);
            set_integer(state, "delta", item.delta);
            lua_pushboolean(state, item.is_default);
            lua_setfield(state, -2, "default");
            lua_rawseti(state, -2, i + 1);
        }

        lua_setfield(state, -2, "cases");
    }

    lua_createtable(state, static_cast<int>(instruction.successor_count), 0);

    for (std::uint32_t i = 0; i < instruction.successor_count; ++i)
    {
        push_successor(state, scripts.successors[instruction.first_successor + i]);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "successors");
}

/**
 * @brief Push a scene's event scripts: the directory, the instructions in file order, and what didn't decode.
 * @param state The state.
 * @param scripts The scripts.
 */
void push_scripts(lua_State* state, const LomEventScripts& scripts)
{
    lua_createtable(state, 0, 8);
    set_integer(state, "offset", scripts.offset);
    set_integer(state, "size", scripts.size);
    set_integer(state, "directory_size", scripts.directory_size);

    lua_createtable(state, static_cast<int>(scripts.entry_count), 0);

    for (std::uint32_t i = 0; i < scripts.entry_count; ++i)
    {
        const LomEventEntry& entry = scripts.entries[i];
        lua_createtable(state, 0, 5);
        set_integer(state, "index", entry.index);
        set_integer(state, "relative_offset", entry.relative_offset);
        set_string(state, "kind", entry_kinds[entry.kind]);

        if (entry.kind == LOM_ENTRY_CODE)
        {
            set_integer(state, "target", entry.target);
            lua_pushboolean(state, entry.resolved);
            lua_setfield(state, -2, "resolved");
        }

        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "entries");
    lua_createtable(state, static_cast<int>(scripts.instruction_count), 0);

    for (std::uint32_t i = 0; i < scripts.instruction_count; ++i)
    {
        push_instruction(state, scripts, scripts.instructions[i]);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "instructions");
    lua_createtable(state, static_cast<int>(scripts.diagnostic_count), 0);

    for (std::uint32_t i = 0; i < scripts.diagnostic_count; ++i)
    {
        const LomEventDiagnostic& diagnostic = scripts.diagnostics[i];
        lua_createtable(state, 0, 4);
        set_integer(state, "offset", diagnostic.offset);
        set_string(state, "reason", diagnostic.reason);

        if (diagnostic.opcode >= 0)
        {
            set_integer(state, "opcode", diagnostic.opcode);
        }

        if (diagnostic.instruction_offset >= 0)
        {
            set_integer(state, "instruction_offset", diagnostic.instruction_offset);
        }

        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "diagnostics");
    lua_createtable(state, static_cast<int>(scripts.undecoded_count), 0);

    for (std::uint32_t i = 0; i < scripts.undecoded_count; ++i)
    {
        push_span(state, scripts.undecoded[i].offset, scripts.undecoded[i].size);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "undecoded");
    lua_createtable(state, static_cast<int>(scripts.variable_count), 0);

    for (std::uint32_t i = 0; i < scripts.variable_count; ++i)
    {
        lua_pushinteger(state, scripts.variables[i]);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "variables");
}

/**
 * @brief Set a field to a table saying where an operand a fact points at is: its offset, its size (0 for one the
 *        descriptor alone gives, which has no bytes to change), how it's stored, and the variable it reads, if any.
 * @param state The state.
 * @param name The field.
 * @param operand The operand.
 */
void set_at(lua_State* state, const char* name, const LomEventOperand& operand)
{
    if (!operand.name)
    {
        return;
    }

    lua_createtable(state, 0, 4);
    set_integer(state, "offset", operand.offset);
    set_integer(state, "size", operand.size);
    set_string(state, "encoding", lom_operand_encoding_name(operand.encoding));

    if (operand.encoding == LOM_OPERAND_VARIABLE)
    {
        set_integer(state, "variable", operand.reference);
    }

    lua_setfield(state, -2, name);
}

/**
 * @brief Set a field to an operand's value, when it has one stored in the script rather than read from a variable.
 * @param state The state.
 * @param name The field.
 * @param operand The operand.
 */
void set_value(lua_State* state, const char* name, const LomEventOperand& operand)
{
    if (operand.flags & LOM_OPERAND_HAS_VALUE)
    {
        set_integer(state, name, operand.value);
    }
}

/**
 * @brief Set a field to a list from the facts' shared list.
 * @param state The state.
 * @param name The field.
 * @param facts The facts.
 * @param first Where the list starts.
 * @param count How long it is.
 */
void set_list(lua_State* state, const char* name, const LomSceneFacts& facts, std::uint32_t first, std::uint32_t count)
{
    lua_createtable(state, static_cast<int>(count), 0);

    for (std::uint32_t i = 0; i < count; ++i)
    {
        lua_pushinteger(state, facts.list[first + i]);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, name);
}

/**
 * @brief Set a name field to a name stored in the game's text, when it's plain ASCII, as the US disc's are.
 * @param state The state.
 * @param bytes Where the name starts.
 * @param size How many bytes it can take.
 */
void set_name(lua_State* state, const std::uint8_t* bytes, std::uint32_t size)
{
    char name[LOM_MONSTER_NAME_SIZE + 1];

    if (size <= LOM_MONSTER_NAME_SIZE && lom_ascii_name(bytes, size, name))
    {
        set_string(state, "name", name);
    }
}

/**
 * @brief Push one of a monster's drop slots: where its two bytes are, the handler and its value, and what they mean.
 *        A template_item drop's reward is the same table as the one in the facts' rewards.
 * @param state The state, with the rewards table at rewards.
 * @param scene The decoded scene.
 * @param monster The monster.
 * @param slot Which slot.
 * @param rewards Where the rewards table is on the stack.
 */
void push_drop(lua_State* state, const Scene& scene, const LomMonster& monster, int slot, int rewards)
{
    const LomMonsterDrop& drop = monster.drops[slot];
    const std::uint32_t offset = monster.offset + LOM_MONSTER_DROPS_AT + slot * 2;

    lua_createtable(state, 0, 8);
    set_integer(state, "slot", slot);
    set_integer(state, "offset", offset);
    set_integer(state, "handler", drop.handler);
    set_integer(state, "value", drop.value);
    set_string(state, "kind", lom_drop_handler_name(drop.handler));

    switch (drop.handler)
    {
    case LOM_DROP_EXPERIENCE_AND_MONEY:
        set_integer(state, "experience_pickups", drop.value >> 4);
        set_integer(state, "money_pickups", drop.value & 0xF);
        break;
    case LOM_DROP_RESTORE:
        set_integer(state, "half_restore_chance", drop.value);
        break;
    case LOM_DROP_INVENTORY_ITEM:
        set_integer(state, "item", drop.value);
        push_span(state, offset + 1, 1);
        lua_setfield(state, -2, "item_at");
        break;
    case LOM_DROP_TEMPLATE_ITEM:
    {
        set_integer(state, "key", monster.id * LOM_MONSTER_REWARD_KEYS + drop.value);
        const std::int32_t reward = lom_battle_reward_for(&scene.facts.battle, &monster, drop.value);

        if (reward >= 0)
        {
            lua_rawgeti(state, rewards, reward + 1);
            lua_setfield(state, -2, "reward");
        }

        break;
    }
    default:
        break;
    }
}

/**
 * @brief Set the monsters and rewards fields on the table on top of the stack: the battle resource's monster
 *        templates with their drops, and the item records their template_item drops hand over.
 * @param state The state.
 * @param scene The decoded scene.
 */
void set_battle(lua_State* state, const Scene& scene)
{
    const LomBattle& battle = scene.facts.battle;

    lua_createtable(state, static_cast<int>(battle.reward_count), 0);
    const int rewards = lua_gettop(state);

    for (std::uint32_t i = 0; i < battle.reward_count; ++i)
    {
        const LomBattleReward& reward = battle.rewards[i];
        lua_createtable(state, 0, 6);
        set_integer(state, "index", i);
        set_integer(state, "offset", reward.offset);
        set_integer(state, "key", reward.key);
        push_span(state, reward.offset, 4);
        lua_setfield(state, -2, "key_at");
        push_span(state, reward.offset + 4, LOM_ITEM_RECORD_SIZE);
        lua_setfield(state, -2, "item_at");
        set_name(state, scene.data + reward.offset + 4, LOM_REWARD_NAME_SIZE);
        lua_rawseti(state, -2, i + 1);
    }

    lua_createtable(state, static_cast<int>(battle.monster_count), 0);

    for (std::uint32_t i = 0; i < battle.monster_count; ++i)
    {
        const LomMonster& monster = battle.monsters[i];
        lua_createtable(state, 0, 8);
        set_integer(state, "index", i);
        set_integer(state, "offset", monster.offset);
        set_integer(state, "size", monster.size);
        set_integer(state, "id", monster.id);
        set_name(state, scene.data + monster.offset, LOM_MONSTER_NAME_SIZE);
        push_span(state, monster.offset, LOM_MONSTER_NAME_SIZE);
        lua_setfield(state, -2, "name_at");
        lua_createtable(state, LOM_MONSTER_DROP_SLOTS, 0);

        for (int slot = 0; slot < LOM_MONSTER_DROP_SLOTS; ++slot)
        {
            push_drop(state, scene, monster, slot, rewards);
            lua_rawseti(state, -2, slot + 1);
        }

        lua_setfield(state, -2, "drops");
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -3, "monsters");
    lua_setfield(state, -2, "rewards");
}

/**
 * @brief Set the shops field on the table on top of the stack: each shop list, what it sells, and the open_shop
 *        instructions that open it.
 * @param state The state.
 * @param scene The decoded scene.
 */
void set_shops(lua_State* state, const Scene& scene)
{
    const LomSceneFacts& facts = scene.facts;
    const LomShopLists& shops = facts.shops;

    lua_createtable(state, static_cast<int>(shops.list_count), 0);

    for (std::uint32_t i = 0; i < shops.list_count; ++i)
    {
        const LomShopList& list = shops.lists[i];
        lua_createtable(state, 0, 6);
        set_integer(state, "index", i);
        set_integer(state, "offset", list.offset);
        set_integer(state, "count", list.count);
        lua_createtable(state, static_cast<int>(list.count), 0);

        for (std::uint32_t j = 0; j < list.count; ++j)
        {
            const LomShopEntry& entry = shops.entries[list.first_entry + j];
            const std::uint32_t item = LOM_SHOP_ENTRY_ITEM(entry.word);
            const bool generated = LOM_SHOP_ENTRY_GENERATED(entry.word);
            lua_createtable(state, 0, 9);
            set_integer(state, "index", j);
            set_integer(state, "offset", entry.offset);
            set_integer(state, "size", 4);
            set_integer(state, "word", entry.word);
            set_integer(state, "item", item);
            lua_pushboolean(state, generated);
            lua_setfield(state, -2, "generated");
            set_integer(state, "price", LOM_SHOP_ENTRY_PRICE(entry.word));
            push_span(state, entry.offset, 1);
            lua_setfield(state, -2, "item_at");

            if (generated && item < facts.item_template_count)
            {
                push_span(state, facts.item_templates_offset + 4 + item * LOM_ITEM_RECORD_SIZE, LOM_ITEM_RECORD_SIZE);
                lua_setfield(state, -2, "template_at");
            }

            lua_rawseti(state, -2, j + 1);
        }

        lua_setfield(state, -2, "items");
        lua_newtable(state);
        int opened = 0;

        for (std::uint32_t j = 0; j < facts.shop_opener_count; ++j)
        {
            const LomShopOpener& opener = facts.shop_openers[j];

            if (opener.list != i)
            {
                continue;
            }

            lua_createtable(state, 0, 4);
            set_integer(state, "offset", opener.offset);
            set_integer(state, "opcode", opener.opcode);
            set_value(state, "price_scale", opener.price_scale);
            set_at(state, "price_scale_at", opener.price_scale);
            lua_rawseti(state, -2, ++opened);
        }

        lua_setfield(state, -2, "opened_by");
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "shops");
}

/**
 * @brief Set the chests, doors, artifacts, monsters, rewards and shops fields on the table on top of the stack.
 * @param state The state.
 * @param scene The decoded scene.
 */
void set_facts(lua_State* state, const Scene& scene)
{
    static const char* const kinds[] = {"quest", "loot"};
    static const char* const rewards[] = {nullptr, "item", "money", "mixed"};
    const LomSceneFacts& facts = scene.facts;

    lua_createtable(state, static_cast<int>(facts.chest_count), 0);

    for (std::uint32_t i = 0; i < facts.chest_count; ++i)
    {
        const LomChest& chest = facts.chests[i];
        LomLayoutRecord record;
        lom_layout_record_read(scene.data, &scene.header, chest.record, &record);
        lua_createtable(state, 0, 14);
        set_integer(state, "record", chest.record);
        set_integer(state, "offset", chest.record_offset);
        set_integer(state, "x", record.position & 0xFFFF);
        set_integer(state, "z", (record.position >> 16) & 0x7FF);
        set_integer(state, "contents", chest.contents);
        set_integer(state, chest.reward == LOM_CHEST_REWARD_MONEY ? "money" : "item", chest.contents);
        push_span(state, chest.contents_offset, 2);
        lua_setfield(state, -2, "contents_at");
        set_integer(state, "chest_id", chest.chest_id);
        lua_pushboolean(state, chest.alternate_facing);
        lua_setfield(state, -2, "alternate_facing");
        push_span(state, chest.setting_offset, 2);
        lua_setfield(state, -2, "setting_at");
        set_string(state, "kind", kinds[chest.kind]);

        if (rewards[chest.reward])
        {
            set_string(state, "reward", rewards[chest.reward]);
        }

        set_list(state, "givers", facts, chest.first_giver, chest.giver_count);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "chests");
    lua_createtable(state, static_cast<int>(facts.door_count), 0);

    for (std::uint32_t i = 0; i < facts.door_count; ++i)
    {
        const LomDoor& door = facts.doors[i];
        lua_createtable(state, 0, 14);
        set_integer(state, "offset", door.offset);

        if (door.scene_id.flags & LOM_OPERAND_HAS_VALUE)
        {
            set_integer(state, "scene_id", door.scene_id.value);
            set_integer(state, "scene", door.scene_id.value & LOM_SCENE_NUMBER_MASK);
            lua_pushboolean(state, (door.scene_id.value & LOM_SCENE_BATTLE_ENTRY) != 0);
            lua_setfield(state, -2, "battle");
        }

        set_at(state, "scene_at", door.scene_id);
        set_value(state, "spawn", door.spawn_id);
        set_at(state, "spawn_at", door.spawn_id);
        set_value(state, "object", door.object_id);
        set_at(state, "object_at", door.object_id);
        set_value(state, "audio", door.audio);
        set_at(state, "audio_at", door.audio);
        set_list(state, "entries", facts, door.first_entry, door.entry_count);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "doors");
    lua_createtable(state, static_cast<int>(facts.artifact_count), 0);

    for (std::uint32_t i = 0; i < facts.artifact_count; ++i)
    {
        const LomArtifact& artifact = facts.artifacts[i];
        lua_createtable(state, 0, 4);
        set_integer(state, "offset", artifact.offset);
        set_value(state, "land", artifact.land);
        set_at(state, "land_at", artifact.land);
        set_list(state, "entries", facts, artifact.first_entry, artifact.entry_count);
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "artifacts");
    set_battle(state, scene);
    set_shops(state, scene);
}

/**
 * @brief Push a scene's resource directory: each resource in file order, with its offset, size, the id it starts
 *        with and its kind, and the directory slots that point at it, counted from 0.
 * @param state The state.
 * @param resources The resources.
 */
void push_resources(lua_State* state, const LomSceneResources& resources)
{
    lua_createtable(state, static_cast<int>(resources.resource_count), 0);

    for (std::uint32_t i = 0; i < resources.resource_count; ++i)
    {
        const LomSceneResource& resource = resources.resources[i];
        lua_createtable(state, 0, 5);
        set_integer(state, "offset", resource.offset);
        set_integer(state, "size", resource.size);

        if (resource.id != LOM_RESOURCE_EMPTY)
        {
            set_integer(state, "id", resource.id);
        }

        set_string(state, "kind", lom_resource_kind_name(resource.id));
        lua_newtable(state);
        int slots = 0;

        for (std::uint32_t slot = 0; slot < resources.slot_count; ++slot)
        {
            if (resources.slots[slot].resource == i)
            {
                lua_pushinteger(state, slot);
                lua_rawseti(state, -2, ++slots);
            }
        }

        lua_setfield(state, -2, "slots");
        lua_rawseti(state, -2, i + 1);
    }
}

/**
 * @brief Push a decoded scene as Lua tables. Run under lua_pcall, so running out of the mod's memory can't skip
 *        freeing the decoded scene.
 * @param state The state, with a light userdata to the Scene.
 * @return 1: the scene.
 */
int push_scene(lua_State* state)
{
    const Scene& scene = *static_cast<const Scene*>(lua_touserdata(state, 1));
    lua_createtable(state, 0, 8);
    set_facts(state, scene);
    push_resources(state, scene.facts.resources);
    lua_setfield(state, -2, "resources");

    if (!scene.whole)
    {
        return 1;
    }

    set_integer(state, "size", static_cast<lua_Integer>(scene.size));

    lua_createtable(state, 0, LOM_SCENE_SECTION_COUNT);

    for (int i = 0; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        const LomSceneSection& section = scene.header.sections[i];
        push_span(state, section.start, section.end - section.start);
        lua_setfield(state, -2, lom_scene_section_name(i));
    }

    lua_setfield(state, -2, "sections");
    lua_createtable(state, static_cast<int>(scene.layout_count), 0);

    for (std::uint32_t i = 0; i < scene.layout_count; ++i)
    {
        LomLayoutRecord record;
        lom_layout_record_read(scene.data, &scene.header, i, &record);
        lua_createtable(state, 0, 13);
        set_integer(state, "index", i);
        set_integer(state, "offset", record.offset);
        set_integer(state, "control", record.control);
        set_integer(state, "kind", (record.control >> 4) & 0xF);
        set_integer(state, "condition_variable", record.condition_variable);
        set_integer(state, "condition_minimum", record.condition_minimum);
        set_integer(state, "condition_maximum", record.condition_maximum);
        set_integer(state, "position", record.position);
        set_integer(state, "x", record.position & 0xFFFF);
        set_integer(state, "z", (record.position >> 16) & 0x7FF);
        set_integer(state, "source", record.source);
        set_integer(state, "enabled_events", record.enabled_events);
        lua_createtable(state, LOM_LAYOUT_SCRIPT_COUNT, 0);

        for (int slot = 0; slot < LOM_LAYOUT_SCRIPT_COUNT; ++slot)
        {
            lua_pushinteger(state, record.scripts[slot]);
            lua_rawseti(state, -2, slot + 1);
        }

        lua_setfield(state, -2, "scripts");
        lua_rawseti(state, -2, i + 1);
    }

    lua_setfield(state, -2, "layout");
    push_scripts(state, scene.scripts);
    lua_setfield(state, -2, "scripts");
    return 1;
}

/**
 * @brief Decode a scene file and push it as Lua tables, all of it or only its facts.
 * @param state The state, with the file's bytes first.
 * @param whole Whether to push all of it, or only its facts.
 * @return 1: the scene, or 2: nil and why it isn't a scene file this can read.
 */
int decode(lua_State* state, bool whole)
{
    std::size_t size = 0;
    const char* bytes = luaL_checklstring(state, 1, &size);
    Scene scene{reinterpret_cast<const std::uint8_t*>(bytes), size, {}, 0, {}, {}, whole};
    char error[128] = "";

    if (const char* problem = lom_scene_header_read(scene.data, size, &scene.header))
    {
        std::snprintf(error, sizeof(error), "its header: %s", problem);
    }
    else if (const char* problem = lom_layout_count(scene.data, &scene.header, &scene.layout_count))
    {
        std::snprintf(error, sizeof(error), "its layout: %s", problem);
    }
    else if (const char* problem = lom_event_scripts_read(scene.data, &scene.header, &scene.scripts))
    {
        std::snprintf(error, sizeof(error), "its event scripts: %s", problem);
    }
    else if (const char* problem = lom_scene_facts_read(scene.data, &scene.header, &scene.scripts, &scene.facts))
    {
        std::snprintf(error, sizeof(error), "its facts: %s", problem);
    }

    if (error[0])
    {
        lom_scene_facts_free(&scene.facts);
        lom_event_scripts_free(&scene.scripts);
        lua_pushnil(state);
        lua_pushstring(state, error);
        return 2;
    }

    lua_pushcfunction(state, push_scene);
    lua_pushlightuserdata(state, &scene);
    const int status = lua_pcall(state, 1, 1, 0);
    lom_scene_facts_free(&scene.facts);
    lom_event_scripts_free(&scene.scripts);

    if (status != LUA_OK)
    {
        return lua_error(state);
    }

    return 1;
}

/**
 * @brief lom.scenes.read(bytes): decode a scene file: its sections, its resource directory, its layout records, its
 *        event scripts and its facts, every value with the offset it's at in the file.
 * @param state The state.
 * @return 1: the scene, or 2: nil and why it isn't a scene file this can read.
 */
int read(lua_State* state)
{
    return decode(state, true);
}

/**
 * @brief lom.scenes.facts(bytes): only a scene file's chests, doors, artifacts, monsters, rewards, shops and resources, which
 *        is all most randomizers need, without the tables for every instruction.
 * @param state The state.
 * @return 1: the facts, or 2: nil and why it isn't a scene file this can read.
 */
int facts(lua_State* state)
{
    return decode(state, false);
}

/**
 * @brief Count FIELD's scenes on this disc.
 * @return How many.
 */
int scene_count()
{
    int count = 0;

    while (lom_native_mod_disc_scene_path(count))
    {
        ++count;
    }

    return count;
}

/**
 * @brief lom.scenes.path(number): where a scene's file is on the disc.
 * @param state The state.
 * @return 1: the path, like "ANA/MAPINFO/INIT_MAP.IMG", or nil for a number that isn't a scene.
 */
int path(lua_State* state)
{
    const lua_Integer number = luaL_checkinteger(state, 1);
    const char* found = number >= 0 && number <= INT32_MAX ? lom_native_mod_disc_scene_path(static_cast<int>(number)) : nullptr;

    if (found)
    {
        lua_pushstring(state, found);
    }
    else
    {
        lua_pushnil(state);
    }

    return 1;
}

/**
 * @brief Compare two disc paths, ignoring the case of their letters.
 * @param a One path.
 * @param b The other.
 * @return True when they're the same file.
 */
bool same_path(const char* a, const char* b)
{
    for (; *a && *b; ++a, ++b)
    {
        if (std::toupper(static_cast<unsigned char>(*a)) != std::toupper(static_cast<unsigned char>(*b)))
        {
            return false;
        }
    }

    return *a == *b;
}

/**
 * @brief lom.scenes.number(path): the number of the scene whose file is at a path on the disc.
 * @param state The state.
 * @return 1: the number, or nil for a file that isn't one of FIELD's scenes.
 */
int number(lua_State* state)
{
    const char* wanted = luaL_checkstring(state, 1);

    for (int scene = 0;; ++scene)
    {
        const char* found = lom_native_mod_disc_scene_path(scene);

        if (!found)
        {
            lua_pushnil(state);
            return 1;
        }

        if (same_path(found, wanted))
        {
            lua_pushinteger(state, scene);
            return 1;
        }
    }
}

/**
 * @brief lom.scenes.paths(): every scene's path on the disc, in the order of their numbers, so the list's first is
 *        scene 0's.
 * @param state The state.
 * @return 1: the list.
 */
int paths(lua_State* state)
{
    lua_newtable(state);

    for (int scene = 0;; ++scene)
    {
        const char* found = lom_native_mod_disc_scene_path(scene);

        if (!found)
        {
            return 1;
        }

        lua_pushstring(state, found);
        lua_rawseti(state, -2, scene + 1);
    }
}

const luaL_Reg functions[] = {
    {"read", read},
    {"facts", facts},
    {"path", path},
    {"number", number},
    {"paths", paths},
    {nullptr, nullptr},
};

constexpr const char* values[] = {"count", "layout_fields"};
}

void push_scenes_api(lua_State* state)
{
    luaL_newlib(state, functions);
    set_integer(state, "count", scene_count());
    lua_createtable(state, 0, static_cast<int>(sizeof(layout_fields) / sizeof(layout_fields[0])));

    for (const LayoutField& field : layout_fields)
    {
        set_integer(state, field.name, field.offset);
    }

    lua_setfield(state, -2, "layout_fields");
}

std::vector<std::string> scenes_api_surface()
{
    std::vector<std::string> names;

    for (const luaL_Reg& function : functions)
    {
        if (function.name)
        {
            names.push_back(std::string("lom.scenes.") + function.name);
        }
    }

    for (const char* value : values)
    {
        names.push_back(std::string("lom.scenes.") + value);
    }

    return names;
}

}
