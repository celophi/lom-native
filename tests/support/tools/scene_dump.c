#include "scene_facts.h"

#include <stdio.h>
#include <stdlib.h>

/**
 * @brief Print a string as a JSON string, escaping what JSON needs escaped.
 * @param text The string, or NULL for JSON's null.
 */
static void print_string(const char* text)
{
    if (!text)
    {
        fputs("null", stdout);
        return;
    }

    putchar('"');

    for (const unsigned char* c = (const unsigned char*)text; *c; ++c)
    {
        if (*c == '"' || *c == '\\')
        {
            printf("\\%c", *c);
        }
        else if (*c < 0x20)
        {
            printf("\\u%04x", *c);
        }
        else
        {
            putchar(*c);
        }
    }

    putchar('"');
}

/**
 * @brief Print a number, or JSON's null.
 * @param has Whether there's a number.
 * @param value The number.
 */
static void print_number(int has, long long value)
{
    if (has)
    {
        printf("%lld", value);
    }
    else
    {
        fputs("null", stdout);
    }
}

/**
 * @brief Print a successor as [kind, condition, target, resolved, table offset].
 * @param successor The successor.
 */
static void print_successor(const LomEventSuccessor* successor)
{
    printf("[");
    print_string(lom_successor_kind_name(successor->kind));
    printf(",");
    print_string(successor->kind == LOM_SUCCESSOR_RETURN && successor->condition != LOM_SUCCESSOR_RETURN ? lom_successor_kind_name(successor->condition) : NULL);
    printf(",");
    print_number(successor->has_target, successor->target);
    printf(",");
    print_number(successor->has_target, successor->resolved);
    printf(",");
    print_number(successor->kind == LOM_SUCCESSOR_INDEXED_JUMP, successor->table_offset);
    printf("]");
}

/**
 * @brief Print one instruction, with its operands, cases and successors.
 * @param scripts The scripts.
 * @param instruction The instruction.
 */
static void print_instruction(const LomEventScripts* scripts, const LomEventInstruction* instruction)
{
    printf("{\"offset\":%u,\"opcode\":%u,\"size\":%u,\"command\":", instruction->offset, instruction->opcode, instruction->size);
    print_string(instruction->command);
    printf(",\"subcommand\":");
    print_string(instruction->subcommand);
    printf(",\"calculation\":");
    print_string(instruction->calculation);
    printf(",\"descriptor\":[%u,%u],\"operands\":[", instruction->descriptor_offset, instruction->descriptor_count);

    for (uint32_t i = 0; i < instruction->operand_count; ++i)
    {
        const LomEventOperand* operand = &scripts->operands[instruction->first_operand + i];
        printf("%s[", i ? "," : "");
        print_string(operand->name);
        printf(",");
        print_string(lom_operand_encoding_name(operand->encoding));
        printf(",");
        print_number(operand->flags & LOM_OPERAND_HAS_VALUE, operand->value);
        printf(",");
        print_number(operand->flags & LOM_OPERAND_HAS_REFERENCE, operand->reference);
        printf(",%d,%d,%d,%u,%u]", !!(operand->flags & LOM_OPERAND_MEANS_OWNER), !!(operand->flags & LOM_OPERAND_OWNER_WHEN_255),
               !!(operand->flags & LOM_OPERAND_KEEP_TOP_BIT), operand->offset, operand->size);
    }

    printf("],\"cases\":[");

    for (uint32_t i = 0; i < instruction->case_count; ++i)
    {
        const LomEventCase* item = &scripts->cases[instruction->first_case + i];
        printf("%s[%u,%u,%d,%d,", i ? "," : "", item->offset, item->key, item->is_default, item->delta);
        print_successor(&item->successor);
        printf("]");
    }

    printf("],\"successors\":[");

    for (uint32_t i = 0; i < instruction->successor_count; ++i)
    {
        printf("%s", i ? "," : "");
        print_successor(&scripts->successors[instruction->first_successor + i]);
    }

    printf("]}");
}

/**
 * @brief Print a scene's decoded event scripts.
 * @param scripts The scripts.
 */
static void print_scripts(const LomEventScripts* scripts)
{
    printf("{\"offset\":%u,\"size\":%u,\"directory_size\":%u,\"entries\":[", scripts->offset, scripts->size, scripts->directory_size);

    for (uint32_t i = 0; i < scripts->entry_count; ++i)
    {
        static const char* const kinds[] = {"code", "empty", "not_code"};
        const LomEventEntry* entry = &scripts->entries[i];
        printf("%s[%u,%u,\"%s\",", i ? "," : "", entry->index, entry->relative_offset, kinds[entry->kind]);
        print_number(entry->kind == LOM_ENTRY_CODE, entry->target);
        printf(",");
        print_number(entry->kind == LOM_ENTRY_CODE, entry->resolved);
        printf("]");
    }

    printf("],\"instructions\":[");

    for (uint32_t i = 0; i < scripts->instruction_count; ++i)
    {
        printf("%s", i ? "," : "");
        print_instruction(scripts, &scripts->instructions[i]);
    }

    printf("],\"diagnostics\":[");

    for (uint32_t i = 0; i < scripts->diagnostic_count; ++i)
    {
        const LomEventDiagnostic* diagnostic = &scripts->diagnostics[i];
        printf("%s[%lld,", i ? "," : "", (long long)diagnostic->offset);
        print_string(diagnostic->reason);
        printf(",");
        print_number(diagnostic->opcode >= 0, diagnostic->opcode);
        printf(",");
        print_number(diagnostic->instruction_offset >= 0, diagnostic->instruction_offset);
        printf("]");
    }

    printf("],\"variables\":[");

    for (uint32_t i = 0; i < scripts->variable_count; ++i)
    {
        printf("%s%u", i ? "," : "", scripts->variables[i]);
    }

    printf("],\"undecoded\":[");

    for (uint32_t i = 0; i < scripts->undecoded_count; ++i)
    {
        printf("%s[%u,%u]", i ? "," : "", scripts->undecoded[i].offset, scripts->undecoded[i].size);
    }

    printf("]}");
}

/**
 * @brief Print an operand a fact points at as [value, reference, encoding, offset, size].
 * @param operand The operand.
 */
static void print_fact_operand(const LomEventOperand* operand)
{
    printf("[");
    print_number(operand->flags & LOM_OPERAND_HAS_VALUE, operand->value);
    printf(",");
    print_number(operand->flags & LOM_OPERAND_HAS_REFERENCE, operand->reference);
    printf(",");
    print_string(operand->name ? lom_operand_encoding_name(operand->encoding) : NULL);
    printf(",%u,%u]", operand->offset, operand->size);
}

/**
 * @brief Print some of the facts' shared list as a JSON list.
 * @param facts The facts.
 * @param first Where in the list.
 * @param count How many.
 */
static void print_list(const LomSceneFacts* facts, uint32_t first, uint32_t count)
{
    printf("[");

    for (uint32_t i = 0; i < count; ++i)
    {
        printf("%s%u", i ? "," : "", facts->list[first + i]);
    }

    printf("]");
}

/**
 * @brief Print a scene's resource directory: each resource as [offset, size, id, kind, slots].
 * @param resources The resources.
 */
static void print_resources(const LomSceneResources* resources)
{
    printf("[");

    for (uint32_t i = 0; i < resources->resource_count; ++i)
    {
        const LomSceneResource* resource = &resources->resources[i];
        printf("%s[%u,%u,", i ? "," : "", resource->offset, resource->size);
        print_number(resource->id != LOM_RESOURCE_EMPTY, resource->id);
        printf(",");
        print_string(lom_resource_kind_name(resource->id));
        printf(",[");
        int first = 1;

        for (uint32_t slot = 0; slot < resources->slot_count; ++slot)
        {
            if (resources->slots[slot].resource == i)
            {
                printf("%s%u", first ? "" : ",", slot);
                first = 0;
            }
        }

        printf("]]");
    }

    printf("]");
}

/**
 * @brief Print a name stored in the game's text when it's plain ASCII, or JSON's null.
 * @param bytes Where it starts.
 * @param size How many bytes it can take.
 */
static void print_name(const uint8_t* bytes, uint32_t size)
{
    char name[LOM_MONSTER_NAME_SIZE + 1];
    print_string(size <= LOM_MONSTER_NAME_SIZE && lom_ascii_name(bytes, size, name) ? name : NULL);
}

/**
 * @brief Print the battle resource's monsters as [offset, size, id, name, action count, drops], each drop
 *        [handler, value, reward], and its rewards as [offset, key, name].
 * @param data The scene file.
 * @param battle The battle resource.
 */
static void print_battle(const uint8_t* data, const LomBattle* battle)
{
    printf(",\"monsters\":[");

    for (uint32_t i = 0; i < battle->monster_count; ++i)
    {
        const LomMonster* monster = &battle->monsters[i];
        printf("%s[%u,%u,%u,", i ? "," : "", monster->offset, monster->size, monster->id);
        print_name(data + monster->offset, LOM_MONSTER_NAME_SIZE);
        printf(",%d,[", monster->action_count);

        for (int slot = 0; slot < LOM_MONSTER_DROP_SLOTS; ++slot)
        {
            const LomMonsterDrop* drop = &monster->drops[slot];
            const int32_t reward = drop->handler == LOM_DROP_TEMPLATE_ITEM ? lom_battle_reward_for(battle, monster, drop->value) : -1;
            printf("%s[%u,%u,", slot ? "," : "", drop->handler, drop->value);
            print_number(reward >= 0, reward);
            printf("]");
        }

        printf("]]");
    }

    printf("],\"rewards\":[");

    for (uint32_t i = 0; i < battle->reward_count; ++i)
    {
        const LomBattleReward* reward = &battle->rewards[i];
        printf("%s[%u,%u,", i ? "," : "", reward->offset, reward->key);
        print_name(data + reward->offset + 4, LOM_REWARD_NAME_SIZE);
        printf("]");
    }

    printf("]");
}

/**
 * @brief Print the shop lists as [offset, count, entries], each entry [offset, word], the shop openers as
 *        [offset, opcode, list index, price scale, list], and the item templates as [offset, count] or null.
 * @param facts The facts.
 */
static void print_shops(const LomSceneFacts* facts)
{
    printf(",\"shops\":[");

    for (uint32_t i = 0; i < facts->shops.list_count; ++i)
    {
        const LomShopList* list = &facts->shops.lists[i];
        printf("%s[%u,%u,[", i ? "," : "", list->offset, list->count);

        for (uint32_t j = 0; j < list->count; ++j)
        {
            const LomShopEntry* entry = &facts->shops.entries[list->first_entry + j];
            printf("%s[%u,%u]", j ? "," : "", entry->offset, entry->word);
        }

        printf("]]");
    }

    printf("],\"shop_openers\":[");

    for (uint32_t i = 0; i < facts->shop_opener_count; ++i)
    {
        const LomShopOpener* opener = &facts->shop_openers[i];
        printf("%s[%u,%u,", i ? "," : "", opener->offset, opener->opcode);
        print_fact_operand(&opener->list_index);
        printf(",");
        print_fact_operand(&opener->price_scale);
        printf(",");
        print_number(opener->list != LOM_SHOP_NO_LIST, opener->list);
        printf("]");
    }

    printf("],\"item_templates\":");

    if (lom_scene_resource_find(&facts->resources, LOM_RESOURCE_ITEM_TEMPLATES))
    {
        printf("[%u,%u]", facts->item_templates_offset, facts->item_template_count);
    }
    else
    {
        fputs("null", stdout);
    }
}

/**
 * @brief Print a scene's facts: its chests, doors, artifacts, monsters, rewards and shops.
 * @param data The scene file.
 * @param facts The facts.
 */
static void print_facts(const uint8_t* data, const LomSceneFacts* facts)
{
    static const char* const kinds[] = {"quest", "loot"};
    static const char* const rewards[] = {NULL, "item", "money", "mixed"};

    printf("{\"chests\":[");

    for (uint32_t i = 0; i < facts->chest_count; ++i)
    {
        const LomChest* chest = &facts->chests[i];
        printf("%s[%u,%u,%u,%u,%u,%d,%u,\"%s\",", i ? "," : "", chest->record, chest->record_offset, chest->contents, chest->contents_offset,
               chest->chest_id, chest->alternate_facing, chest->setting_offset, kinds[chest->kind]);
        print_string(rewards[chest->reward]);
        printf(",");
        print_list(facts, chest->first_giver, chest->giver_count);
        printf("]");
    }

    printf("],\"doors\":[");

    for (uint32_t i = 0; i < facts->door_count; ++i)
    {
        const LomDoor* door = &facts->doors[i];
        printf("%s[%u,", i ? "," : "", door->offset);
        print_fact_operand(&door->scene_id);
        printf(",");
        print_fact_operand(&door->object_id);
        printf(",");
        print_fact_operand(&door->audio);
        printf(",");
        print_fact_operand(&door->spawn_id);
        printf(",");
        print_list(facts, door->first_entry, door->entry_count);
        printf("]");
    }

    printf("],\"artifacts\":[");

    for (uint32_t i = 0; i < facts->artifact_count; ++i)
    {
        const LomArtifact* artifact = &facts->artifacts[i];
        printf("%s[%u,", i ? "," : "", artifact->offset);
        print_fact_operand(&artifact->land);
        printf(",");
        print_list(facts, artifact->first_entry, artifact->entry_count);
        printf("]");
    }

    printf("]");
    print_battle(data, &facts->battle);
    print_shops(facts);
    printf("}");
}

/**
 * @brief Decode one scene file and print it as one line of JSON: its sections, layout records, resource directory,
 *        event scripts and facts, or the error each part of it stopped at.
 * @param path The file.
 * @return 0, or 1 if it couldn't be read.
 */
static int dump(const char* path)
{
    FILE* file = fopen(path, "rb");

    if (!file)
    {
        fprintf(stderr, "%s: can't open\n", path);
        return 1;
    }

    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    uint8_t* data = malloc(size > 0 ? (size_t)size : 1);

    if (!data || fread(data, 1, (size_t)size, file) != (size_t)size)
    {
        fprintf(stderr, "%s: can't read\n", path);
        fclose(file);
        free(data);
        return 1;
    }

    fclose(file);
    printf("{\"file\":");
    print_string(path);

    LomSceneHeader header;
    const char* error = lom_scene_header_read(data, (size_t)size, &header);
    printf(",\"header_error\":");
    print_string(error);

    if (!error)
    {
        uint32_t count = 0;
        error = lom_layout_count(data, &header, &count);
        printf(",\"layout_error\":");
        print_string(error);
        printf(",\"layout\":[");

        for (uint32_t i = 0; !error && i < count; ++i)
        {
            LomLayoutRecord record;
            lom_layout_record_read(data, &header, i, &record);
            printf("%s[%u,%u,%u,%u,%u,%u,%u,%u", i ? "," : "", record.offset, record.control, record.condition_variable,
                   record.condition_minimum, record.condition_maximum, record.position, record.source, record.enabled_events);

            for (int j = 0; j < LOM_LAYOUT_SCRIPT_COUNT; ++j)
            {
                printf(",%u", record.scripts[j]);
            }

            printf("]");
        }

        LomSceneResources resources;
        error = lom_scene_resources_read(data, &header, &resources);
        printf("],\"resources_error\":");
        print_string(error);
        printf(",\"resources\":");
        print_resources(&resources);
        lom_scene_resources_free(&resources);

        LomEventScripts scripts;
        error = lom_event_scripts_read(data, &header, &scripts);
        printf(",\"scripts_error\":");
        print_string(error);
        printf(",\"scripts\":");

        if (error)
        {
            fputs("null", stdout);
        }
        else
        {
            print_scripts(&scripts);
        }

        if (!error && !lom_layout_count(data, &header, &count))
        {
            LomSceneFacts facts;
            const char* problem = lom_scene_facts_read(data, &header, &scripts, &facts);
            printf(",\"facts_error\":");
            print_string(problem);
            printf(",\"facts\":");

            if (problem)
            {
                fputs("null", stdout);
            }
            else
            {
                print_facts(data, &facts);
            }

            lom_scene_facts_free(&facts);
        }

        lom_event_scripts_free(&scripts);
    }

    printf("}\n");
    free(data);
    return 0;
}

int main(int argc, char** argv)
{
    int failed = 0;

    if (argc < 2)
    {
        fprintf(stderr, "usage: %s scene.IMG...\n", argv[0]);
        return 2;
    }

    for (int i = 1; i < argc; ++i)
    {
        failed |= dump(argv[i]);
    }

    return failed;
}
