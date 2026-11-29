#include "event_script.h"

#include <stdint.h>
#include <string.h>

#include "../support/lom_check.h"

#define BASE (LOM_SCENE_HEADER_SIZE + 4)
#define FILE_SIZE 0x100

static uint8_t s_file[FILE_SIZE];
static LomSceneHeader s_header;
static LomEventScripts s_scripts;

/**
 * @brief Write a little-endian 32-bit value into the file.
 * @param at Where.
 * @param value The value.
 */
static void put_u32(size_t at, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
    {
        s_file[at + i] = (uint8_t)(value >> (i * 8));
    }
}

/**
 * @brief Build a scene file with no layout records and the given event scripts section, then decode its scripts.
 * @param section The section's bytes, starting with its directory.
 * @param size Its size, a multiple of 4.
 * @return What lom_event_scripts_read() returns.
 */
static const char* decode(const uint8_t* section, uint32_t size)
{
    memset(s_file, 0, sizeof(s_file));
    put_u32(0, LOM_SCENE_HEADER_SIZE);
    put_u32(4, BASE);

    for (int i = 2; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        put_u32((size_t)i * 4, BASE + size);
    }

    memcpy(s_file + BASE, section, size);
    lom_event_scripts_free(&s_scripts);
    CHECK(lom_scene_header_read(s_file, BASE + size, &s_header) == NULL);
    return lom_event_scripts_read(s_file, &s_header, &s_scripts);
}

/**
 * @brief One of an instruction's operands.
 * @param instruction The instruction.
 * @param index Which.
 * @return The operand.
 */
static const LomEventOperand* operand(const LomEventInstruction* instruction, uint32_t index)
{
    CHECK(index < instruction->operand_count);
    return &s_scripts.operands[instruction->first_operand + index];
}

/**
 * @brief One of an instruction's successors.
 * @param instruction The instruction.
 * @param index Which.
 * @return The successor.
 */
static const LomEventSuccessor* successor(const LomEventInstruction* instruction, uint32_t index)
{
    CHECK(index < instruction->successor_count);
    return &s_scripts.successors[instruction->first_successor + index];
}

/**
 * @brief Check a short script decodes with each operand's value, offset and size, its branches followed, the
 *        variables it names listed, and the bytes it never reaches left undecoded.
 */
static void decodes_a_script(void)
{
    static const uint8_t section[] = {
        0x04, 0x00, 0x14, 0x00,
        0x1B, 0x01, 0x34, 0x12, 0x05,
        0x04, 0x08, 0x00,
        0x40, 0x01, 0x78, 0x56, 0x07,
        0x00,
        0x06, 0x06,
    };

    CHECK(decode(section, sizeof(section)) == NULL);
    CHECK(s_scripts.offset == BASE && s_scripts.size == sizeof(section) && s_scripts.directory_size == 4);
    CHECK(s_scripts.entry_count == 2);
    CHECK(s_scripts.entries[0].kind == LOM_ENTRY_CODE && s_scripts.entries[0].target == BASE + 4 && s_scripts.entries[0].resolved);
    CHECK(s_scripts.entries[1].kind == LOM_ENTRY_EMPTY);
    CHECK(s_scripts.instruction_count == 4);
    CHECK(s_scripts.diagnostic_count == 0);

    const LomEventInstruction* write = &s_scripts.instructions[0];
    CHECK(write->offset == BASE + 4 && write->size == 5 && strcmp(write->command, "write_variable") == 0);
    CHECK(write->descriptor_count == 1 && write->descriptor_offset == BASE + 5);
    CHECK(strcmp(operand(write, 0)->name, "destination") == 0);
    CHECK(operand(write, 0)->encoding == LOM_OPERAND_REFERENCE && operand(write, 0)->reference == 0x1234);
    CHECK(operand(write, 0)->offset == BASE + 6 && operand(write, 0)->size == 2);
    CHECK(operand(write, 1)->encoding == LOM_OPERAND_U8 && operand(write, 1)->value == 5);
    CHECK(operand(write, 1)->offset == BASE + 8 && operand(write, 1)->size == 1);

    const LomEventInstruction* branch = &s_scripts.instructions[1];
    CHECK(strcmp(branch->command, "branch_if_true") == 0 && operand(branch, 0)->encoding == LOM_OPERAND_S16);
    CHECK(successor(branch, 0)->kind == LOM_SUCCESSOR_BRANCH_TRUE && successor(branch, 0)->target == BASE + 17);
    CHECK(successor(branch, 0)->resolved);
    CHECK(successor(branch, 1)->kind == LOM_SUCCESSOR_FALLTHROUGH && successor(branch, 1)->target == BASE + 12);

    const LomEventInstruction* set = &s_scripts.instructions[2];
    CHECK(strcmp(set->command, "set_variable") == 0);
    CHECK(operand(set, 0)->encoding == LOM_OPERAND_U16 && operand(set, 0)->value == 0x5678);
    CHECK((operand(set, 0)->flags & LOM_OPERAND_HAS_REFERENCE) && operand(set, 0)->reference == 0x5678);
    CHECK(operand(set, 1)->offset == BASE + 16);

    CHECK(strcmp(s_scripts.instructions[3].command, "return") == 0);
    CHECK(s_scripts.instructions[3].successor_count == 1 && successor(&s_scripts.instructions[3], 0)->kind == LOM_SUCCESSOR_RETURN);
    CHECK(s_scripts.variable_count == 2 && s_scripts.variables[0] == 0x1234 && s_scripts.variables[1] == 0x5678);
    CHECK(s_scripts.undecoded_count == 1 && s_scripts.undecoded[0].offset == BASE + 18 && s_scripts.undecoded[0].size == 2);
}

/**
 * @brief Check a switch's cases, an indexed jump's table and an instruction that changes scene, none of which go on to
 *        the next instruction, and an actor given as the script's owner.
 */
static void decodes_branches_that_dont_fall_through(void)
{
    static const uint8_t section[] = {
        0x02, 0x00,
        0x09, 0x01, 0x03, 0x00, 0x0C, 0x00, 0x01, 0x0F, 0x00, 0x02, 0x12, 0x00, 0xFF, 0x00, 0x00,
        0x0E, 0x00, 0xE0,
        0x06, 0x06, 0x06,
        0x44, 0x80, 0x4D,
        0x06, 0x06, 0x06,
        0x43, 0xA0, 0x02,
        0x00,
        0x06, 0x06, 0x06,
    };

    CHECK(decode(section, sizeof(section)) == NULL);
    CHECK(s_scripts.instruction_count == 5);
    CHECK(s_scripts.diagnostic_count == 0);

    const LomEventInstruction* choice = &s_scripts.instructions[0];
    CHECK(strcmp(choice->command, "switch") == 0 && choice->size == 15);
    CHECK(choice->case_count == 4 && choice->successor_count == 4);
    const LomEventCase* first = &s_scripts.cases[choice->first_case];
    CHECK(first->offset == BASE + 5 && first->key == 0 && !first->is_default && first->delta == 12);
    CHECK(first->successor.kind == LOM_SUCCESSOR_CASE && first->successor.target == BASE + 17 && first->successor.resolved);
    CHECK(first[1].successor.target == BASE + 23 && first[1].successor.resolved);
    const LomEventCase* fallback = &first[3];
    CHECK(fallback->is_default && fallback->successor.kind == LOM_SUCCESSOR_RETURN && fallback->successor.condition == LOM_SUCCESSOR_CASE);

    const LomEventInstruction* indexed = &s_scripts.instructions[1];
    CHECK(indexed->offset == BASE + 17 && strcmp(indexed->command, "indexed_jump") == 0);
    CHECK(operand(indexed, 0)->encoding == LOM_OPERAND_REFERENCE && operand(indexed, 0)->reference == 0xE000);
    CHECK(indexed->successor_count == 1 && successor(indexed, 0)->kind == LOM_SUCCESSOR_INDEXED_JUMP);
    CHECK(successor(indexed, 0)->table_offset == BASE + 20 && !successor(indexed, 0)->has_target);

    const LomEventInstruction* misc = &s_scripts.instructions[2];
    CHECK(strcmp(misc->command, "misc_command") == 0 && strcmp(misc->subcommand, "open_carda_scene") == 0);
    CHECK(misc->successor_count == 1 && successor(misc, 0)->kind == LOM_SUCCESSOR_SCENE_CHANGE);
    CHECK(operand(misc, 1)->encoding == LOM_OPERAND_ZERO && operand(misc, 1)->size == 0 && operand(misc, 1)->value == 0);

    const LomEventInstruction* position = &s_scripts.instructions[3];
    CHECK(operand(position, 0)->value == 2 && operand(position, 0)->offset == BASE + 31);
    CHECK(operand(position, 1)->encoding == LOM_OPERAND_OWNER_CONSTANT && operand(position, 1)->value == 0xFF);
    CHECK((operand(position, 1)->flags & LOM_OPERAND_MEANS_OWNER) && operand(position, 1)->offset == BASE + 32);

    CHECK(s_scripts.undecoded_count == 3);
    CHECK(s_scripts.undecoded[0].offset == BASE + 20 && s_scripts.undecoded[0].size == 3);
    CHECK(s_scripts.undecoded[1].offset == BASE + 26 && s_scripts.undecoded[2].offset == BASE + 33);
}

/**
 * @brief Check what can't be decoded is a diagnostic, in the order the walk meets it: a branch into the middle of an
 *        instruction, an opcode FIELD rejects and operands the section ends in the middle of.
 */
static void diagnoses_what_doesnt_decode(void)
{
    static const uint8_t section[] = {
        0x06, 0x00, 0x0A, 0x00, 0x0C, 0x00,
        0x01, 0x02, 0x00,
        0x00,
        0x30, 0x00,
        0x1B, 0x00, 0x34, 0x12,
    };

    CHECK(decode(section, sizeof(section)) == NULL);
    CHECK(s_scripts.instruction_count == 1);
    CHECK(s_scripts.diagnostic_count == 3);
    CHECK(s_scripts.diagnostics[0].offset == BASE + 8 && strcmp(s_scripts.diagnostics[0].reason, "target_inside_instruction") == 0);
    CHECK(s_scripts.diagnostics[0].instruction_offset == BASE + 6);
    CHECK(s_scripts.diagnostics[1].offset == BASE + 10 && strcmp(s_scripts.diagnostics[1].reason, "rejected_opcode") == 0);
    CHECK(s_scripts.diagnostics[1].opcode == 0x30);
    CHECK(s_scripts.diagnostics[2].offset == BASE + 12 && strcmp(s_scripts.diagnostics[2].reason, "truncated_operands") == 0);
    CHECK(!successor(&s_scripts.instructions[0], 0)->resolved);
    CHECK(!s_scripts.entries[1].resolved && !s_scripts.entries[2].resolved);
    CHECK(s_scripts.operand_count == 1 && s_scripts.successor_count == 1);
    CHECK(s_scripts.undecoded_count == 1 && s_scripts.undecoded[0].offset == BASE + 9 && s_scripts.undecoded[0].size == 7);
}

/**
 * @brief Check a descriptor nibble FIELD has no encoding for is a diagnostic.
 */
static void diagnoses_an_unknown_operand_type(void)
{
    static const uint8_t section[] = {0x02, 0x00, 0x40, 0x0B, 0x00, 0x00, 0x00, 0x00};

    CHECK(decode(section, sizeof(section)) == NULL);
    CHECK(s_scripts.diagnostic_count == 1 && strcmp(s_scripts.diagnostics[0].reason, "unknown_operand_type_0xB") == 0);
    CHECK(s_scripts.operand_count == 0);
}

/**
 * @brief Check a broken directory is an error, and an empty section isn't.
 */
static void refuses_a_broken_directory(void)
{
    static const uint8_t odd[] = {0x03, 0x00, 0x00, 0x00};
    static const uint8_t past_the_end[] = {0x08, 0x00, 0x00, 0x00};

    CHECK(strcmp(decode(odd, sizeof(odd)), "invalid event-script directory size") == 0);
    CHECK(strcmp(decode(past_the_end, sizeof(past_the_end)), "invalid event-script directory size") == 0);
    CHECK(decode(odd, 0) == NULL);
    CHECK(s_scripts.entry_count == 0 && s_scripts.instruction_count == 0);
}

int main(void)
{
    decodes_a_script();
    decodes_branches_that_dont_fall_through();
    diagnoses_what_doesnt_decode();
    diagnoses_an_unknown_operand_type();
    refuses_a_broken_directory();
    lom_event_scripts_free(&s_scripts);
    CHECK(lom_operand_encoding_name(LOM_OPERAND_U16_HIGH) && strcmp(lom_operand_encoding_name(LOM_OPERAND_U16_HIGH), "u16_high") == 0);
    CHECK(strcmp(lom_successor_kind_name(LOM_SUCCESSOR_SCENE_CHANGE), "scene_change") == 0);
    puts("Event script decoding passed.");
    return 0;
}
