#ifndef LOM_DATA_EVENT_SCRIPT_H
#define LOM_DATA_EVENT_SCRIPT_H

#include "scene_file.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOM_EVENT_REASON_SIZE 32

typedef enum
{
    LOM_OPERAND_REFERENCE,
    LOM_OPERAND_VARIABLE,
    LOM_OPERAND_U8,
    LOM_OPERAND_U16,
    LOM_OPERAND_S16,
    LOM_OPERAND_S32,
    LOM_OPERAND_U32,
    LOM_OPERAND_U16_ALT,
    LOM_OPERAND_U16_HIGH,
    LOM_OPERAND_UNCHANGED_6,
    LOM_OPERAND_UNCHANGED_7,
    LOM_OPERAND_ZERO,
    LOM_OPERAND_ONE,
    LOM_OPERAND_OWNER_CONSTANT,
    LOM_OPERAND_ENCODING_COUNT
} LomOperandEncoding;

typedef enum
{
    LOM_OPERAND_HAS_VALUE = 1,
    LOM_OPERAND_HAS_REFERENCE = 2,
    LOM_OPERAND_MEANS_OWNER = 4,
    LOM_OPERAND_OWNER_WHEN_255 = 8,
    LOM_OPERAND_KEEP_TOP_BIT = 16
} LomOperandFlag;

typedef enum
{
    LOM_SUCCESSOR_FALLTHROUGH,
    LOM_SUCCESSOR_RETURN,
    LOM_SUCCESSOR_JUMP,
    LOM_SUCCESSOR_CALL,
    LOM_SUCCESSOR_BRANCH_TRUE,
    LOM_SUCCESSOR_BRANCH_FALSE,
    LOM_SUCCESSOR_CASE,
    LOM_SUCCESSOR_CALL_EVENT,
    LOM_SUCCESSOR_STALLED,
    LOM_SUCCESSOR_INDEXED_JUMP,
    LOM_SUCCESSOR_SCENE_CHANGE,
    LOM_SUCCESSOR_KIND_COUNT
} LomSuccessorKind;

typedef enum
{
    LOM_ENTRY_CODE,
    LOM_ENTRY_EMPTY,
    LOM_ENTRY_NOT_CODE
} LomEntryKind;

typedef struct
{
    const char* name;
    uint8_t encoding;
    uint8_t flags;
    uint8_t size;
    uint16_t reference;
    int64_t value;
    uint32_t offset;
} LomEventOperand;

typedef struct
{
    uint8_t kind;
    uint8_t condition;
    uint8_t has_target;
    uint8_t resolved;
    int64_t target;
    uint32_t table_offset;
} LomEventSuccessor;

typedef struct
{
    uint32_t offset;
    uint8_t key;
    uint8_t is_default;
    int16_t delta;
    LomEventSuccessor successor;
} LomEventCase;

typedef struct
{
    uint32_t offset;
    uint32_t size;
    uint8_t opcode;
    uint8_t descriptor_count;
    uint32_t descriptor_offset;
    const char* command;
    const char* subcommand;
    const char* calculation;
    uint32_t first_operand;
    uint32_t operand_count;
    uint32_t first_case;
    uint32_t case_count;
    uint32_t first_successor;
    uint32_t successor_count;
} LomEventInstruction;

typedef struct
{
    uint32_t index;
    uint16_t relative_offset;
    uint8_t kind;
    uint8_t resolved;
    uint32_t target;
} LomEventEntry;

typedef struct
{
    int64_t offset;
    char reason[LOM_EVENT_REASON_SIZE];
    int16_t opcode;
    int64_t instruction_offset;
} LomEventDiagnostic;

typedef struct
{
    uint32_t offset;
    uint32_t size;
} LomEventSpan;

typedef struct
{
    uint32_t offset;
    uint32_t size;
    uint32_t directory_size;
    LomEventEntry* entries;
    uint32_t entry_count;
    LomEventInstruction* instructions;
    uint32_t instruction_count;
    LomEventOperand* operands;
    uint32_t operand_count;
    LomEventCase* cases;
    uint32_t case_count;
    LomEventSuccessor* successors;
    uint32_t successor_count;
    LomEventDiagnostic* diagnostics;
    uint32_t diagnostic_count;
    LomEventSpan* undecoded;
    uint32_t undecoded_count;
    uint16_t* variables;
    uint32_t variable_count;
} LomEventScripts;

/**
 * @brief Name an operand encoding, as the Python tools and the Lua API call it.
 * @param encoding A LomOperandEncoding.
 * @return Its name, like "variable" or "u16", or NULL for a number that isn't one.
 */
const char* lom_operand_encoding_name(int encoding);

/**
 * @brief Name a kind of successor, as the Python tools and the Lua API call it.
 * @param kind A LomSuccessorKind.
 * @return Its name, like "branch_true", or NULL for a number that isn't one.
 */
const char* lom_successor_kind_name(int kind);

/**
 * @brief Decode a scene's event scripts the way FIELD's event interpreter reads them, without running them: the
 *        directory, then every instruction reachable from it by the branches that are known without running, once per
 *        address. Bytes nothing reaches, or that don't decode, are listed as undecoded, and why as diagnostics.
 * @param data The scene file.
 * @param header Its header, from lom_scene_header_read().
 * @param scripts Gets the decoded scripts, with every offset in it counted from the start of the file. Free it with
 *        lom_event_scripts_free(), whatever this returns.
 * @return NULL, or what's wrong with the section's directory, or "out of memory".
 */
const char* lom_event_scripts_read(const uint8_t* data, const LomSceneHeader* header, LomEventScripts* scripts);

/**
 * @brief Find the decoded instruction that starts at an offset.
 * @param scripts The scripts.
 * @param offset The file offset.
 * @return The instruction's index in scripts->instructions, or -1 when none starts there.
 */
int64_t lom_event_instruction_at(const LomEventScripts* scripts, int64_t offset);

/**
 * @brief Mark every decoded instruction the scripts can reach from one directory entry, following each successor
 *        that has a target: falling through, branches, calls and a switch's cases. Nothing is run.
 * @param scripts The scripts.
 * @param entry The directory entry, from 0.
 * @param reached Gets 1 for each instruction reached and 0 for the rest, one byte for each of scripts->instructions.
 * @param stack Room for the walk, one for each of scripts->instructions.
 * @return How many instructions were reached; 0 for an entry that isn't decoded code.
 */
uint32_t lom_event_reach(const LomEventScripts* scripts, uint32_t entry, uint8_t* reached, uint32_t* stack);

/**
 * @brief Free what lom_event_scripts_read() made, leaving the scripts empty.
 * @param scripts The scripts.
 */
void lom_event_scripts_free(LomEventScripts* scripts);

#ifdef __cplusplus
}
#endif

#endif
