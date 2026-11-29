#include "event_script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    FAMILY_NONE,
    FAMILY_FIXED,
    FAMILY_TYPED,
    FAMILY_PAIR,
    FAMILY_EXTENDED
};

enum
{
    MAX_FIELDS = 5,
    MAX_SHIFTS = 4,
    OWNER = 0xFF,
    NO_OPCODE = -1
};

typedef struct
{
    uint8_t family;
    const char* name;
    const char* format;
    const char* fields[MAX_FIELDS];
    uint8_t shifts[MAX_SHIFTS];
    uint8_t owners;
} LomOpcodeSpec;

#include "event_opcodes.inc"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

static const char* const s_encoding_names[LOM_OPERAND_ENCODING_COUNT] = {
    "reference", "variable", "u8", "u16", "s16", "s32", "u32", "u16_alt", "u16_high",
    "unchanged_6", "unchanged_7", "zero", "one", "owner_constant",
};

static const char* const s_successor_names[LOM_SUCCESSOR_KIND_COUNT] = {
    "fallthrough", "return", "jump", "call", "branch_true", "branch_false",
    "case", "call_event", "stalled", "indexed_jump", "scene_change",
};

typedef struct
{
    LomEventScripts* out;
    const uint8_t* section;
    uint32_t size;
    uint32_t base;
    uint32_t position;
    int failed;
    int out_of_memory;
    char* reason;
    uint32_t operand_capacity;
    uint32_t case_capacity;
    uint32_t successor_capacity;
} Decoder;

typedef struct
{
    int64_t* items;
    uint32_t count;
    uint32_t capacity;
} Heap;

const char* lom_operand_encoding_name(int encoding)
{
    return encoding >= 0 && encoding < LOM_OPERAND_ENCODING_COUNT ? s_encoding_names[encoding] : NULL;
}

const char* lom_successor_kind_name(int kind)
{
    return kind >= 0 && kind < LOM_SUCCESSOR_KIND_COUNT ? s_successor_names[kind] : NULL;
}

/**
 * @brief Make room for one more item in a growing array.
 * @param items The array, which may move.
 * @param capacity How many it has room for, which may grow.
 * @param count How many it holds.
 * @param item_size The size of one item.
 * @return 1, or 0 if there was no memory for it.
 */
static int grow(void** items, uint32_t* capacity, uint32_t count, size_t item_size)
{
    if (count < *capacity)
    {
        return 1;
    }

    const uint32_t next = *capacity ? *capacity * 2 : 16;
    void* moved = realloc(*items, next * item_size);

    if (!moved)
    {
        return 0;
    }

    *items = moved;
    *capacity = next;
    return 1;
}

/**
 * @brief Stop decoding the instruction, saying why.
 * @param d The decoder.
 * @param reason Why, as the Python tools say it.
 */
static void fail(Decoder* d, const char* reason)
{
    if (!d->failed)
    {
        d->failed = 1;
        snprintf(d->reason, LOM_EVENT_REASON_SIZE, "%s", reason);
    }
}

/**
 * @brief Take the next bytes of the instruction, failing it if the section ends first.
 * @param d The decoder.
 * @param size How many bytes.
 * @param offset Gets the file offset they start at.
 * @return Where they are, or NULL if the instruction has failed.
 */
static const uint8_t* take(Decoder* d, uint32_t size, uint32_t* offset)
{
    if (d->failed || size > d->size - d->position)
    {
        fail(d, "truncated_operands");
        return NULL;
    }

    const uint8_t* bytes = d->section + d->position;
    *offset = d->base + d->position;
    d->position += size;
    return bytes;
}

/**
 * @brief Read the next unsigned byte of the instruction.
 * @param d The decoder.
 * @return It, or 0 if the instruction has failed.
 */
static uint32_t take_u8(Decoder* d)
{
    uint32_t offset;
    const uint8_t* bytes = take(d, 1, &offset);
    return bytes ? bytes[0] : 0;
}

/**
 * @brief Add an operand to the instruction being decoded.
 * @param d The decoder.
 * @param name Its name from the spec.
 * @param encoding How it's stored, a LomOperandEncoding.
 * @param offset The file offset of its bytes.
 * @param size How many bytes it takes, 0 for one the descriptor alone gives.
 * @return The operand, or NULL if there was no memory for it.
 */
static LomEventOperand* add_operand(Decoder* d, const char* name, int encoding, uint32_t offset, uint32_t size)
{
    LomEventScripts* out = d->out;

    if (!grow((void**)&out->operands, &d->operand_capacity, out->operand_count, sizeof(LomEventOperand)))
    {
        d->out_of_memory = 1;
        fail(d, "out_of_memory");
        return NULL;
    }

    LomEventOperand* operand = &out->operands[out->operand_count++];
    memset(operand, 0, sizeof(*operand));
    operand->name = name;
    operand->encoding = (uint8_t)encoding;
    operand->offset = offset;
    operand->size = (uint8_t)size;
    return operand;
}

/**
 * @brief Read an operand stored as a number.
 * @param d The decoder.
 * @param name Its name.
 * @param encoding LOM_OPERAND_U8, U16, S16, S32, U32 or U16_ALT.
 * @return The operand, or NULL if the instruction has failed.
 */
static LomEventOperand* number(Decoder* d, const char* name, int encoding)
{
    static const uint8_t sizes[LOM_OPERAND_ENCODING_COUNT] = {
        [LOM_OPERAND_U8] = 1, [LOM_OPERAND_U16] = 2, [LOM_OPERAND_S16] = 2, [LOM_OPERAND_S32] = 4,
        [LOM_OPERAND_U32] = 4, [LOM_OPERAND_U16_ALT] = 2, [LOM_OPERAND_U16_HIGH] = 2,
    };
    uint32_t offset;
    const uint8_t* bytes = take(d, sizes[encoding], &offset);

    if (!bytes)
    {
        return NULL;
    }

    LomEventOperand* operand = add_operand(d, name, encoding, offset, sizes[encoding]);

    if (!operand)
    {
        return NULL;
    }

    operand->flags = LOM_OPERAND_HAS_VALUE;

    switch (encoding)
    {
    case LOM_OPERAND_U8:
        operand->value = bytes[0];
        break;
    case LOM_OPERAND_S16:
        operand->value = (int16_t)lom_data_u16(bytes);
        break;
    case LOM_OPERAND_S32:
        operand->value = (int32_t)lom_data_u32(bytes);
        break;
    case LOM_OPERAND_U32:
        operand->value = lom_data_u32(bytes);
        break;
    case LOM_OPERAND_U16_HIGH:
        operand->value = lom_data_u16(bytes) + 0x10000;
        break;
    default:
        operand->value = lom_data_u16(bytes);
        break;
    }

    return operand;
}

/**
 * @brief Read an operand stored as a variable reference: the variable's address itself, or a read of its value.
 * @param d The decoder.
 * @param name Its name.
 * @param encoding LOM_OPERAND_REFERENCE or LOM_OPERAND_VARIABLE.
 * @return The operand, or NULL if the instruction has failed.
 */
static LomEventOperand* reference(Decoder* d, const char* name, int encoding)
{
    uint32_t offset;
    const uint8_t* bytes = take(d, 2, &offset);

    if (!bytes)
    {
        return NULL;
    }

    LomEventOperand* operand = add_operand(d, name, encoding, offset, 2);

    if (operand)
    {
        operand->flags = LOM_OPERAND_HAS_REFERENCE;
        operand->reference = lom_data_u16(bytes);
    }

    return operand;
}

/**
 * @brief Read an operand whose two descriptor bits say how it's stored: a variable, or an 8, 16 or 32-bit number.
 * @param d The decoder.
 * @param name Its name.
 * @param kind The descriptor, shifted so its low two bits are the operand's.
 * @param owner Whether 255 in it means the actor running the script.
 */
static void basic(Decoder* d, const char* name, uint32_t kind, int owner)
{
    static const uint8_t encodings[4] = {LOM_OPERAND_VARIABLE, LOM_OPERAND_U8, LOM_OPERAND_U16, LOM_OPERAND_S32};
    const int encoding = encodings[kind & 3];
    LomEventOperand* operand = encoding == LOM_OPERAND_VARIABLE ? reference(d, name, encoding) : number(d, name, encoding);

    if (!operand || !owner)
    {
        return;
    }

    if (encoding == LOM_OPERAND_VARIABLE)
    {
        operand->flags |= LOM_OPERAND_OWNER_WHEN_255;
    }
    else if (operand->value == OWNER)
    {
        operand->flags |= LOM_OPERAND_MEANS_OWNER;
    }
}

/**
 * @brief Read an operand whose descriptor nibble says how it's stored, as pair and extended opcodes do.
 * @param d The decoder.
 * @param name Its name.
 * @param kind The nibble.
 * @return The operand, or NULL if the instruction has failed.
 */
static LomEventOperand* nibble(Decoder* d, const char* name, uint32_t kind)
{
    static const uint8_t encodings[11] = {
        LOM_OPERAND_U8, LOM_OPERAND_U16, LOM_OPERAND_S32, LOM_OPERAND_VARIABLE, LOM_OPERAND_U16_ALT,
        LOM_OPERAND_U16_HIGH, LOM_OPERAND_UNCHANGED_6, LOM_OPERAND_UNCHANGED_7, LOM_OPERAND_ZERO,
        LOM_OPERAND_ONE, LOM_OPERAND_OWNER_CONSTANT,
    };
    static const uint8_t constants[3] = {0, 1, OWNER};
    char reason[LOM_EVENT_REASON_SIZE];

    if (kind >= COUNT_OF(encodings))
    {
        snprintf(reason, sizeof(reason), "unknown_operand_type_0x%X", (unsigned)kind);
        fail(d, reason);
        return NULL;
    }

    const int encoding = encodings[kind];

    if (encoding == LOM_OPERAND_VARIABLE)
    {
        return reference(d, name, encoding);
    }

    if (encoding < LOM_OPERAND_UNCHANGED_6)
    {
        return number(d, name, encoding);
    }

    if (d->failed)
    {
        return NULL;
    }

    LomEventOperand* operand = add_operand(d, name, encoding, d->base + d->position, 0);

    if (operand && encoding >= LOM_OPERAND_ZERO)
    {
        operand->flags = LOM_OPERAND_HAS_VALUE;
        operand->value = constants[encoding - LOM_OPERAND_ZERO];
    }

    return operand;
}

/**
 * @brief Add a successor to the instruction being decoded.
 * @param d The decoder.
 * @param kind A LomSuccessorKind.
 * @return The successor, or NULL if there was no memory for it.
 */
static LomEventSuccessor* add_successor(Decoder* d, int kind)
{
    LomEventScripts* out = d->out;

    if (!grow((void**)&out->successors, &d->successor_capacity, out->successor_count, sizeof(LomEventSuccessor)))
    {
        d->out_of_memory = 1;
        fail(d, "out_of_memory");
        return NULL;
    }

    LomEventSuccessor* successor = &out->successors[out->successor_count++];
    memset(successor, 0, sizeof(*successor));
    successor->kind = (uint8_t)kind;
    successor->condition = LOM_SUCCESSOR_RETURN;
    return successor;
}

/**
 * @brief Work out where a branch goes: a delta of 0 returns, and any other is counted from the branch's opcode, or its
 *        case.
 * @param from The file offset the delta counts from.
 * @param delta The delta.
 * @param kind The kind of branch, a LomSuccessorKind.
 * @return The successor.
 */
static LomEventSuccessor branch(uint32_t from, int delta, int kind)
{
    LomEventSuccessor successor = {0};

    if (delta == 0)
    {
        successor.kind = LOM_SUCCESSOR_RETURN;
        successor.condition = (uint8_t)kind;
        return successor;
    }

    successor.kind = (uint8_t)kind;
    successor.condition = LOM_SUCCESSOR_RETURN;
    successor.has_target = 1;
    successor.target = (int64_t)from + delta;
    return successor;
}

/**
 * @brief Add a branch's successor to the instruction being decoded.
 * @param d The decoder.
 * @param from The file offset its delta counts from.
 * @param delta The delta.
 * @param kind The kind of branch.
 */
static void add_branch(Decoder* d, uint32_t from, int delta, int kind)
{
    LomEventSuccessor* successor = add_successor(d, kind);

    if (successor)
    {
        *successor = branch(from, delta, kind);
    }
}

/**
 * @brief Find one of the decoded instruction's operands by name.
 * @param d The decoder.
 * @param instruction The instruction.
 * @param name The operand's name.
 * @return The operand, or NULL if it hasn't one by that name.
 */
static LomEventOperand* operand_named(Decoder* d, const LomEventInstruction* instruction, const char* name)
{
    for (uint32_t i = 0; i < d->out->operand_count - instruction->first_operand; ++i)
    {
        LomEventOperand* operand = &d->out->operands[instruction->first_operand + i];

        if (strcmp(operand->name, name) == 0)
        {
            return operand;
        }
    }

    return NULL;
}

/**
 * @brief Decode a fixed opcode's operands, each stored as its spec's format says, and its successors.
 * @param d The decoder.
 * @param spec The opcode's spec.
 * @param instruction The instruction.
 * @return Whether it can go on to the next instruction.
 */
static int decode_fixed(Decoder* d, const LomOpcodeSpec* spec, LomEventInstruction* instruction)
{
    const uint8_t opcode = instruction->opcode;

    for (int i = 0; spec->format[i]; ++i)
    {
        const char* field = spec->fields[i];
        const size_t length = strlen(field);
        LomEventOperand* operand;

        if (length > 4 && strcmp(field + length - 4, "_ref") == 0)
        {
            operand = reference(d, field, LOM_OPERAND_REFERENCE);
        }
        else
        {
            const char format = spec->format[i];
            operand = number(d, field, format == 'B' ? LOM_OPERAND_U8 : format == 'H' ? LOM_OPERAND_U16 : LOM_OPERAND_S16);
        }

        if (operand && operand->value == OWNER && (strcmp(field, "actor") == 0 || strcmp(field, "speaker") == 0))
        {
            operand->flags |= LOM_OPERAND_MEANS_OWNER;
        }
    }

    if (d->failed)
    {
        return 0;
    }

    switch (opcode)
    {
    case 0x00:
        add_successor(d, LOM_SUCCESSOR_RETURN);
        return 0;
    case 0x01:
    case 0x02:
    case 0x04:
    case 0x05:
    {
        static const uint8_t kinds[6] = {0, LOM_SUCCESSOR_JUMP, LOM_SUCCESSOR_CALL, 0, LOM_SUCCESSOR_BRANCH_TRUE, LOM_SUCCESSOR_BRANCH_FALSE};
        add_branch(d, instruction->offset, (int)d->out->operands[instruction->first_operand].value, kinds[opcode]);
        return opcode != 0x01;
    }
    case 0x03:
    {
        const int64_t command = d->out->operands[instruction->first_operand].value;
        instruction->subcommand = command < (int64_t)COUNT_OF(s_field_commands) ? s_field_commands[command] : "unhandled";
        return 1;
    }
    case 0x10:
        add_successor(d, LOM_SUCCESSOR_CALL_EVENT);
        return 1;
    case 0x2E:
        add_successor(d, LOM_SUCCESSOR_STALLED);
        return 0;
    default:
        return 1;
    }
}

/**
 * @brief Decode a pair or extended opcode: a descriptor nibble for each operand, then the operands.
 * @param d The decoder.
 * @param spec The opcode's spec.
 * @param instruction The instruction.
 * @return Whether it can go on to the next instruction.
 */
static int decode_nibbles(Decoder* d, const LomOpcodeSpec* spec, LomEventInstruction* instruction)
{
    uint8_t kinds[MAX_FIELDS + 1] = {0};
    int fields = 0;

    while (fields < MAX_FIELDS && spec->fields[fields])
    {
        ++fields;
    }

    instruction->descriptor_count = (uint8_t)(fields / 2);
    instruction->descriptor_offset = d->base + d->position;

    for (int i = 0; i < fields / 2; ++i)
    {
        const uint32_t descriptor = take_u8(d);
        kinds[i * 2] = descriptor & 15;
        kinds[i * 2 + 1] = descriptor >> 4;
    }

    for (int i = 0; i < fields; ++i)
    {
        LomEventOperand* operand = nibble(d, spec->fields[i], kinds[i]);

        if (!operand || !(spec->owners & 1 << i))
        {
            continue;
        }

        if ((operand->flags & LOM_OPERAND_HAS_VALUE) && operand->value == OWNER)
        {
            operand->flags |= LOM_OPERAND_MEANS_OWNER;
        }
        else if (operand->encoding == LOM_OPERAND_VARIABLE)
        {
            operand->flags |= LOM_OPERAND_OWNER_WHEN_255;
        }
    }

    if (d->failed)
    {
        return 0;
    }

    const uint8_t opcode = instruction->opcode;

    if (opcode == 0x40 || opcode == 0x52 || opcode == 0x59 || opcode == 0x5A)
    {
        static const char* const names[2] = {"destination", "source"};

        for (int i = 0; i < (opcode == 0x52 ? 2 : 1); ++i)
        {
            LomEventOperand* operand = operand_named(d, instruction, names[i]);

            if (operand && (operand->flags & LOM_OPERAND_HAS_VALUE))
            {
                operand->flags |= LOM_OPERAND_HAS_REFERENCE;
                operand->reference = (uint16_t)(operand->value & 0xFFFF);

                if (i == 0 && (operand->value & 0xFFFFFFFF) > 0xFFFF)
                {
                    operand->flags |= LOM_OPERAND_KEEP_TOP_BIT;
                }
            }
        }
    }

    if (opcode == 0x44)
    {
        const LomEventOperand* operand = operand_named(d, instruction, "subcommand");
        const int has_value = operand && (operand->flags & LOM_OPERAND_HAS_VALUE);
        const int64_t command = has_value ? operand->value : -1;
        const char* name = command >= 0 && command < 256 ? s_misc_commands[command] : NULL;
        instruction->subcommand = name ? name : has_value ? "unhandled" : "dynamic";

        if (command == 0x4D)
        {
            add_successor(d, LOM_SUCCESSOR_SCENE_CHANGE);
            return 0;
        }
    }
    else if (opcode == 0x85)
    {
        add_successor(d, LOM_SUCCESSOR_SCENE_CHANGE);
        return 0;
    }

    return 1;
}

/**
 * @brief Decode a typed opcode: one descriptor byte, with two bits at each operand's shift saying how it's stored.
 * @param d The decoder.
 * @param spec The opcode's spec.
 * @param instruction The instruction.
 */
static void decode_typed(Decoder* d, const LomOpcodeSpec* spec, LomEventInstruction* instruction)
{
    instruction->descriptor_count = 1;
    instruction->descriptor_offset = d->base + d->position;
    const uint32_t descriptor = take_u8(d);

    for (int i = 0; i < MAX_SHIFTS && spec->fields[i]; ++i)
    {
        basic(d, spec->fields[i], descriptor >> spec->shifts[i], spec->owners & 1 << i);
    }
}

/**
 * @brief Decode one of the opcodes with a format of its own, 0x08, 0x09, 0x0B to 0x0E and 0x1B to 0x1D.
 * @param d The decoder.
 * @param instruction The instruction, its opcode read.
 * @return Whether it can go on to the next instruction.
 */
static int decode_special(Decoder* d, LomEventInstruction* instruction)
{
    const uint8_t opcode = instruction->opcode;
    uint32_t descriptor = 0;

    if (opcode == 0x0E)
    {
        instruction->command = "indexed_jump";
        reference(d, "index", LOM_OPERAND_REFERENCE);

        if (!d->failed)
        {
            LomEventSuccessor* successor = add_successor(d, LOM_SUCCESSOR_INDEXED_JUMP);

            if (successor)
            {
                successor->table_offset = d->base + d->position;
            }
        }

        return 0;
    }

    instruction->descriptor_count = 1;
    instruction->descriptor_offset = d->base + d->position;
    descriptor = take_u8(d);

    switch (opcode)
    {
    case 0x08:
        instruction->command = "test_unsigned_range";
        reference(d, "variable", LOM_OPERAND_REFERENCE);
        basic(d, "minimum", descriptor, 0);
        basic(d, "maximum", descriptor >> 2, 0);
        return 1;
    case 0x09:
        instruction->command = "switch";
        basic(d, "value", descriptor, 0);

        while (!d->failed)
        {
            uint32_t offset;
            const uint8_t* bytes = take(d, 3, &offset);

            if (!bytes)
            {
                break;
            }

            LomEventScripts* out = d->out;

            if (!grow((void**)&out->cases, &d->case_capacity, out->case_count, sizeof(LomEventCase)))
            {
                d->out_of_memory = 1;
                fail(d, "out_of_memory");
                break;
            }

            LomEventCase* item = &out->cases[out->case_count++];
            item->offset = offset;
            item->key = bytes[0];
            item->is_default = bytes[0] == 0xFF;
            item->delta = (int16_t)lom_data_u16(bytes + 1);
            item->successor = branch(offset, item->delta, LOM_SUCCESSOR_CASE);
            LomEventSuccessor* successor = add_successor(d, LOM_SUCCESSOR_CASE);

            if (successor)
            {
                *successor = item->successor;
            }

            if (item->is_default)
            {
                break;
            }
        }

        return 0;
    case 0x0B:
        instruction->command = "copy_owner_variable";
        basic(d, "source_owner", descriptor, 1);
        reference(d, "source", LOM_OPERAND_REFERENCE);
        number(d, "skipped_halfword", LOM_OPERAND_U16);
        basic(d, "destination_owner", descriptor >> 2, 1);
        reference(d, "destination", LOM_OPERAND_REFERENCE);
        return 1;
    case 0x0C:
    case 0x0D:
        instruction->command = opcode == 0x0C ? "read_record_bits" : "write_record_bits";
        number(d, "record_kind", LOM_OPERAND_U8);
        basic(d, "record_index", descriptor, 1);
        number(d, "field_spec", LOM_OPERAND_U32);

        if (opcode == 0x0C)
        {
            reference(d, "destination", LOM_OPERAND_REFERENCE);
        }
        else
        {
            basic(d, "value", descriptor >> 2, 0);
        }

        return 1;
    case 0x1B:
        instruction->command = "write_variable";
        reference(d, "destination", LOM_OPERAND_REFERENCE);
        basic(d, "value", descriptor, 0);
        return 1;
    case 0x1C:
        instruction->command = "calculate";
        basic(d, "left", descriptor, 0);
        basic(d, "right", descriptor >> 2, 0);
        reference(d, "destination", LOM_OPERAND_REFERENCE);
        instruction->calculation = (descriptor >> 4) < COUNT_OF(s_calculations) ? s_calculations[descriptor >> 4] : "unhandled";
        return 1;
    default:
        instruction->command = "read_actor_position";
        basic(d, "actor", descriptor, 1);
        reference(d, "x_destination", LOM_OPERAND_REFERENCE);
        return 1;
    }
}

/**
 * @brief Decode one instruction and the places it can go next, without running it.
 * @param d The decoder, its position at the instruction's opcode.
 * @param instruction Gets the instruction; its operands and successors are added to the decoder's output.
 * @return 1, or 0 if it doesn't decode, with the reason in the decoder.
 */
static int decode_instruction(Decoder* d, LomEventInstruction* instruction)
{
    const uint32_t start = d->position;

    memset(instruction, 0, sizeof(*instruction));
    instruction->offset = d->base + start;
    instruction->opcode = (uint8_t)take_u8(d);
    instruction->first_operand = d->out->operand_count;
    instruction->first_case = d->out->case_count;
    instruction->first_successor = d->out->successor_count;

    const uint8_t opcode = instruction->opcode;
    const LomOpcodeSpec* spec = &s_opcodes[opcode];
    int falls_through = 1;
    instruction->command = spec->name;

    switch (spec->family)
    {
    case FAMILY_FIXED:
        falls_through = decode_fixed(d, spec, instruction);
        break;
    case FAMILY_PAIR:
    case FAMILY_EXTENDED:
        falls_through = decode_nibbles(d, spec, instruction);
        break;
    case FAMILY_TYPED:
        decode_typed(d, spec, instruction);
        break;
    default:
        if (opcode == 0x08 || opcode == 0x09 || (opcode >= 0x0B && opcode <= 0x0E) || (opcode >= 0x1B && opcode <= 0x1D))
        {
            falls_through = decode_special(d, instruction);
        }
        else
        {
            fail(d, opcode < 0x40 || (opcode >= 0x60 && opcode < 0x80) || opcode >= 0xC0 ? "rejected_opcode" : "unknown_opcode");
        }
        break;
    }

    if (falls_through && !d->failed)
    {
        LomEventSuccessor* successor = add_successor(d, LOM_SUCCESSOR_FALLTHROUGH);

        if (successor)
        {
            successor->has_target = 1;
            successor->target = d->base + d->position;
        }
    }

    instruction->size = d->position - start;
    instruction->operand_count = d->out->operand_count - instruction->first_operand;
    instruction->case_count = d->out->case_count - instruction->first_case;
    instruction->successor_count = d->out->successor_count - instruction->first_successor;
    return !d->failed;
}

/**
 * @brief Add a position to the walk's queue.
 * @param heap The queue, smallest first.
 * @param position The position, counted from the start of the section.
 * @return 1, or 0 if there was no memory for it.
 */
static int heap_push(Heap* heap, int64_t position)
{
    if (!grow((void**)&heap->items, &heap->capacity, heap->count, sizeof(int64_t)))
    {
        return 0;
    }

    uint32_t i = heap->count++;

    while (i > 0 && heap->items[(i - 1) / 2] > position)
    {
        heap->items[i] = heap->items[(i - 1) / 2];
        i = (i - 1) / 2;
    }

    heap->items[i] = position;
    return 1;
}

/**
 * @brief Take the smallest position from the walk's queue.
 * @param heap The queue, not empty.
 * @return The position.
 */
static int64_t heap_pop(Heap* heap)
{
    const int64_t top = heap->items[0];
    const int64_t last = heap->items[--heap->count];
    uint32_t i = 0;

    for (;;)
    {
        uint32_t child = i * 2 + 1;

        if (child >= heap->count)
        {
            break;
        }

        if (child + 1 < heap->count && heap->items[child + 1] < heap->items[child])
        {
            ++child;
        }

        if (heap->items[child] >= last)
        {
            break;
        }

        heap->items[i] = heap->items[child];
        i = child;
    }

    if (heap->count)
    {
        heap->items[i] = last;
    }

    return top;
}

/**
 * @brief Note why a position the walk reached wasn't decoded.
 * @param scripts The scripts.
 * @param capacity The diagnostics' capacity.
 * @param offset The position's file offset.
 * @param reason Why.
 * @param opcode The byte there, or NO_OPCODE.
 * @param instruction_offset The file offset of the instruction it's inside, or -1.
 * @return 1, or 0 if there was no memory for it.
 */
static int diagnose(LomEventScripts* scripts, uint32_t* capacity, int64_t offset, const char* reason, int opcode, int64_t instruction_offset)
{
    if (!grow((void**)&scripts->diagnostics, capacity, scripts->diagnostic_count, sizeof(LomEventDiagnostic)))
    {
        return 0;
    }

    LomEventDiagnostic* diagnostic = &scripts->diagnostics[scripts->diagnostic_count++];
    diagnostic->offset = offset;
    snprintf(diagnostic->reason, sizeof(diagnostic->reason), "%s", reason);
    diagnostic->opcode = (int16_t)opcode;
    diagnostic->instruction_offset = instruction_offset;
    return 1;
}

/**
 * @brief Order instructions by their offset.
 * @param a One instruction.
 * @param b The other.
 * @return Less than, equal to or more than 0, as qsort() wants.
 */
static int by_offset(const void* a, const void* b)
{
    const uint32_t x = ((const LomEventInstruction*)a)->offset;
    const uint32_t y = ((const LomEventInstruction*)b)->offset;
    return (x > y) - (x < y);
}

/**
 * @brief Order variable references.
 * @param a One reference.
 * @param b The other.
 * @return Less than, equal to or more than 0, as qsort() wants.
 */
static int by_reference(const void* a, const void* b)
{
    return (int)*(const uint16_t*)a - (int)*(const uint16_t*)b;
}

/**
 * @brief Whether a position in the section starts a decoded instruction.
 * @param owners The instruction owning each byte of the section, or -1.
 * @param size The section's size.
 * @param position The position, counted from the start of the section.
 * @return 1 if it does.
 */
static int starts_instruction(const int32_t* owners, uint32_t size, int64_t position)
{
    return position >= 0 && position < size && owners[position] == position;
}

/**
 * @brief Read the directory at the start of the section into the scripts' entries, queueing each one that points at
 *        code.
 * @param scripts The scripts, their offset and size set.
 * @param section The section.
 * @param pending The walk's queue.
 * @return NULL, or what's wrong with the directory.
 */
static const char* read_directory(LomEventScripts* scripts, const uint8_t* section, Heap* pending)
{
    const uint32_t size = scripts->size;

    if (size < 2)
    {
        return "truncated event-script directory";
    }

    const uint32_t table_size = lom_data_u16(section);

    if (table_size < 2 || table_size % 2 || table_size > size)
    {
        return "invalid event-script directory size";
    }

    scripts->directory_size = table_size;
    scripts->entries = calloc(table_size / 2, sizeof(LomEventEntry));

    if (!scripts->entries)
    {
        return "out of memory";
    }

    scripts->entry_count = table_size / 2;

    for (uint32_t i = 0; i < scripts->entry_count; ++i)
    {
        LomEventEntry* entry = &scripts->entries[i];
        entry->index = i;
        entry->relative_offset = lom_data_u16(section + i * 2);

        if (entry->relative_offset >= table_size && entry->relative_offset < size)
        {
            entry->kind = LOM_ENTRY_CODE;
            entry->target = scripts->offset + entry->relative_offset;

            if (!heap_push(pending, entry->relative_offset))
            {
                return "out of memory";
            }
        }
        else
        {
            entry->kind = entry->relative_offset == size ? LOM_ENTRY_EMPTY : LOM_ENTRY_NOT_CODE;
        }
    }

    return NULL;
}

/**
 * @brief Whether the walk has already tried a position, marking it tried.
 * @param tried A byte for each position in the section.
 * @param outside The positions outside the section it has tried.
 * @param outside_count How many there are.
 * @param outside_capacity Their capacity.
 * @param size The section's size.
 * @param position The position.
 * @return 1 if it had, 0 if not, or -1 if there was no memory to mark it.
 */
static int tried_before(uint8_t* tried, int64_t** outside, uint32_t* outside_count, uint32_t* outside_capacity, uint32_t size, int64_t position)
{
    if (position >= 0 && position < size)
    {
        const int before = tried[position];
        tried[position] = 1;
        return before;
    }

    for (uint32_t i = 0; i < *outside_count; ++i)
    {
        if ((*outside)[i] == position)
        {
            return 1;
        }
    }

    if (!grow((void**)outside, outside_capacity, *outside_count, sizeof(int64_t)))
    {
        return -1;
    }

    (*outside)[(*outside_count)++] = position;
    return 0;
}

/**
 * @brief Follow the branches from the queued positions, decoding each instruction once.
 * @param d The decoder.
 * @param pending The walk's queue.
 * @param owners Gets the instruction owning each byte of the section.
 * @return NULL, or "out of memory".
 */
static const char* walk(Decoder* d, Heap* pending, int32_t* owners)
{
    LomEventScripts* out = d->out;
    const uint32_t size = d->size;
    const uint32_t table_size = out->directory_size;
    uint8_t* tried = calloc(size, 1);
    int64_t* outside = NULL;
    uint32_t outside_count = 0;
    uint32_t outside_capacity = 0;
    uint32_t instruction_capacity = 0;
    uint32_t diagnostic_capacity = 0;
    char reason[LOM_EVENT_REASON_SIZE];
    const char* error = NULL;

    if (!tried)
    {
        return "out of memory";
    }

    d->reason = reason;

    while (pending->count && !error)
    {
        const int64_t position = heap_pop(pending);
        const int64_t offset = d->base + position;
        const int tried_already = tried_before(tried, &outside, &outside_count, &outside_capacity, size, position);

        if (tried_already)
        {
            error = tried_already < 0 ? "out of memory" : NULL;
            continue;
        }

        if (position < table_size || position >= size)
        {
            error = diagnose(out, &diagnostic_capacity, offset, "target_outside_code", NO_OPCODE, -1) ? NULL : "out of memory";
            continue;
        }

        if (owners[position] >= 0)
        {
            error = diagnose(out, &diagnostic_capacity, offset, "target_inside_instruction", NO_OPCODE, d->base + owners[position]) ? NULL : "out of memory";
            continue;
        }

        const uint32_t operands = out->operand_count;
        const uint32_t cases = out->case_count;
        const uint32_t successors = out->successor_count;
        LomEventInstruction instruction;
        int overlaps = 0;

        d->position = (uint32_t)position;
        d->failed = 0;

        if (decode_instruction(d, &instruction))
        {
            for (uint32_t cursor = (uint32_t)position; cursor < position + instruction.size && !overlaps; ++cursor)
            {
                overlaps = owners[cursor] >= 0;
            }
        }

        if (d->failed || overlaps)
        {
            out->operand_count = operands;
            out->case_count = cases;
            out->successor_count = successors;

            if (d->out_of_memory)
            {
                error = "out of memory";
            }
            else if (!diagnose(out, &diagnostic_capacity, offset, d->failed ? reason : "overlapping_instruction", d->failed ? d->section[position] : NO_OPCODE, -1))
            {
                error = "out of memory";
            }

            continue;
        }

        if (!grow((void**)&out->instructions, &instruction_capacity, out->instruction_count, sizeof(LomEventInstruction)))
        {
            error = "out of memory";
            continue;
        }

        out->instructions[out->instruction_count++] = instruction;

        for (uint32_t cursor = (uint32_t)position; cursor < position + instruction.size; ++cursor)
        {
            owners[cursor] = (int32_t)position;
        }

        for (uint32_t i = 0; i < instruction.successor_count && !error; ++i)
        {
            const LomEventSuccessor* successor = &out->successors[instruction.first_successor + i];

            if (successor->has_target && !heap_push(pending, successor->target - d->base))
            {
                error = "out of memory";
            }
        }
    }

    free(tried);
    free(outside);
    return error;
}

/**
 * @brief Finish the scripts after the walk: instructions in file order, which branches and entries reach a decoded
 *        instruction, the variables referenced, and the spans nothing decoded.
 * @param scripts The scripts.
 * @param owners The instruction owning each byte of the section, or -1.
 * @return NULL, or "out of memory".
 */
static const char* finish(LomEventScripts* scripts, const int32_t* owners)
{
    const uint32_t size = scripts->size;
    const int64_t base = scripts->offset;
    uint32_t capacity = 0;

    if (scripts->instruction_count)
    {
        qsort(scripts->instructions, scripts->instruction_count, sizeof(LomEventInstruction), by_offset);
    }

    for (uint32_t i = 0; i < scripts->successor_count; ++i)
    {
        LomEventSuccessor* successor = &scripts->successors[i];
        successor->resolved = !successor->has_target || starts_instruction(owners, size, successor->target - base);
    }

    for (uint32_t i = 0; i < scripts->case_count; ++i)
    {
        LomEventSuccessor* successor = &scripts->cases[i].successor;
        successor->resolved = !successor->has_target || starts_instruction(owners, size, successor->target - base);
    }

    for (uint32_t i = 0; i < scripts->entry_count; ++i)
    {
        LomEventEntry* entry = &scripts->entries[i];
        entry->resolved = entry->kind != LOM_ENTRY_CODE || starts_instruction(owners, size, entry->relative_offset);
    }

    if (scripts->operand_count)
    {
        scripts->variables = malloc(scripts->operand_count * sizeof(uint16_t));

        if (!scripts->variables)
        {
            return "out of memory";
        }

        for (uint32_t i = 0; i < scripts->operand_count; ++i)
        {
            if (scripts->operands[i].flags & LOM_OPERAND_HAS_REFERENCE)
            {
                scripts->variables[scripts->variable_count++] = scripts->operands[i].reference;
            }
        }

        qsort(scripts->variables, scripts->variable_count, sizeof(uint16_t), by_reference);
        uint32_t unique = 0;

        for (uint32_t i = 0; i < scripts->variable_count; ++i)
        {
            if (unique == 0 || scripts->variables[unique - 1] != scripts->variables[i])
            {
                scripts->variables[unique++] = scripts->variables[i];
            }
        }

        scripts->variable_count = unique;
    }

    for (uint32_t position = scripts->directory_size; position < size;)
    {
        if (owners[position] >= 0)
        {
            ++position;
            continue;
        }

        const uint32_t start = position;

        while (position < size && owners[position] < 0)
        {
            ++position;
        }

        if (!grow((void**)&scripts->undecoded, &capacity, scripts->undecoded_count, sizeof(LomEventSpan)))
        {
            return "out of memory";
        }

        scripts->undecoded[scripts->undecoded_count].offset = (uint32_t)base + start;
        scripts->undecoded[scripts->undecoded_count].size = position - start;
        ++scripts->undecoded_count;
    }

    return NULL;
}

const char* lom_event_scripts_read(const uint8_t* data, const LomSceneHeader* header, LomEventScripts* scripts)
{
    const LomSceneSection* section = &header->sections[LOM_SCENE_EVENT_SCRIPTS];
    Heap pending = {0};
    const char* error;

    memset(scripts, 0, sizeof(*scripts));
    scripts->offset = section->start;
    scripts->size = section->end - section->start;

    if (!scripts->size)
    {
        return NULL;
    }

    error = read_directory(scripts, data + section->start, &pending);

    if (!error)
    {
        int32_t* owners = malloc(scripts->size * sizeof(int32_t));
        Decoder d = {scripts, data + section->start, scripts->size, section->start};

        if (!owners)
        {
            error = "out of memory";
        }
        else
        {
            memset(owners, 0xFF, scripts->size * sizeof(int32_t));
            error = walk(&d, &pending, owners);
            error = error ? error : finish(scripts, owners);
        }

        free(owners);
    }

    free(pending.items);
    return error;
}

int64_t lom_event_instruction_at(const LomEventScripts* scripts, int64_t offset)
{
    uint32_t low = 0;
    uint32_t high = scripts->instruction_count;

    while (low < high)
    {
        const uint32_t middle = low + (high - low) / 2;
        const int64_t found = scripts->instructions[middle].offset;

        if (found == offset)
        {
            return middle;
        }

        if (found < offset)
        {
            low = middle + 1;
        }
        else
        {
            high = middle;
        }
    }

    return -1;
}

uint32_t lom_event_reach(const LomEventScripts* scripts, uint32_t entry, uint8_t* reached, uint32_t* stack)
{
    uint32_t count = 0;
    uint32_t depth = 0;

    memset(reached, 0, scripts->instruction_count);

    if (entry >= scripts->entry_count || scripts->entries[entry].kind != LOM_ENTRY_CODE || !scripts->entries[entry].resolved)
    {
        return 0;
    }

    const int64_t first = lom_event_instruction_at(scripts, scripts->entries[entry].target);

    if (first < 0)
    {
        return 0;
    }

    reached[first] = 1;
    stack[depth++] = (uint32_t)first;

    while (depth)
    {
        const LomEventInstruction* instruction = &scripts->instructions[stack[--depth]];
        ++count;

        for (uint32_t i = 0; i < instruction->successor_count; ++i)
        {
            const LomEventSuccessor* successor = &scripts->successors[instruction->first_successor + i];
            const int64_t next = successor->has_target ? lom_event_instruction_at(scripts, successor->target) : -1;

            if (next >= 0 && !reached[next])
            {
                reached[next] = 1;
                stack[depth++] = (uint32_t)next;
            }
        }
    }

    return count;
}

void lom_event_scripts_free(LomEventScripts* scripts)
{
    free(scripts->entries);
    free(scripts->instructions);
    free(scripts->operands);
    free(scripts->cases);
    free(scripts->successors);
    free(scripts->diagnostics);
    free(scripts->undecoded);
    free(scripts->variables);
    memset(scripts, 0, sizeof(*scripts));
}
