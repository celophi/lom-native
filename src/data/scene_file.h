#ifndef LOM_DATA_SCENE_FILE_H
#define LOM_DATA_SCENE_FILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOM_SCENE_HEADER_SIZE 0x28
#define LOM_LAYOUT_RECORD_SIZE 48
#define LOM_LAYOUT_SCRIPT_COUNT 16

typedef enum
{
    LOM_SCENE_LAYOUT,
    LOM_SCENE_EVENT_SCRIPTS,
    LOM_SCENE_STRINGS,
    LOM_SCENE_ACTOR_SCRIPTS,
    LOM_SCENE_RECORDS,
    LOM_SCENE_ACTORS,
    LOM_SCENE_GEOMETRY,
    LOM_SCENE_IMAGES,
    LOM_SCENE_PORTRAITS,
    LOM_SCENE_GROUP_BOUNDS,
    LOM_SCENE_SECTION_COUNT
} LomSceneSectionKind;

typedef enum
{
    LOM_LAYOUT_CONTROL_AT = 0,
    LOM_LAYOUT_CONDITION_VARIABLE_AT = 4,
    LOM_LAYOUT_CONDITION_MINIMUM_AT = 6,
    LOM_LAYOUT_CONDITION_MAXIMUM_AT = 7,
    LOM_LAYOUT_POSITION_AT = 8,
    LOM_LAYOUT_SOURCE_AT = 12,
    LOM_LAYOUT_ENABLED_EVENTS_AT = 14,
    LOM_LAYOUT_SCRIPTS_AT = 16
} LomLayoutFieldOffset;

typedef struct
{
    uint32_t start;
    uint32_t end;
} LomSceneSection;

typedef struct
{
    size_t file_size;
    LomSceneSection sections[LOM_SCENE_SECTION_COUNT];
} LomSceneHeader;

typedef struct
{
    uint32_t offset;
    uint32_t control;
    uint16_t condition_variable;
    uint8_t condition_minimum;
    uint8_t condition_maximum;
    uint32_t position;
    uint16_t source;
    uint16_t enabled_events;
    uint16_t scripts[LOM_LAYOUT_SCRIPT_COUNT];
} LomLayoutRecord;

/**
 * @brief Read a little-endian 16-bit value.
 * @param bytes Where it starts.
 * @return The value.
 */
uint16_t lom_data_u16(const uint8_t* bytes);

/**
 * @brief Read a little-endian 32-bit value.
 * @param bytes Where it starts.
 * @return The value.
 */
uint32_t lom_data_u32(const uint8_t* bytes);

/**
 * @brief Name one of a scene file's sections, as the Python tools and the Lua API call it.
 * @param section A LomSceneSectionKind.
 * @return Its name, like "event_scripts", or NULL for a number that isn't a section.
 */
const char* lom_scene_section_name(int section);

/**
 * @brief Read a scene file's header and check its sections fit the file: the layout right after the header, every
 *        offset a multiple of 4 inside the file, and the sections in file order.
 * @param data The scene file.
 * @param size Its size in bytes.
 * @param header Gets each section's start and end, the last one ending with the file.
 * @return NULL, or what's wrong with the file.
 */
const char* lom_scene_header_read(const uint8_t* data, size_t size, LomSceneHeader* header);

/**
 * @brief Count a scene's layout records, checking the count matches the size of the layout section.
 * @param data The scene file.
 * @param header Its header, from lom_scene_header_read().
 * @param count Gets how many records there are.
 * @return NULL, or what's wrong with the section.
 */
const char* lom_layout_count(const uint8_t* data, const LomSceneHeader* header, uint32_t* count);

/**
 * @brief Read one of a scene's layout records, after lom_layout_count() has checked the section.
 * @param data The scene file.
 * @param header Its header.
 * @param index Which record, below the count.
 * @param record Gets the record and the file offset it starts at.
 */
void lom_layout_record_read(const uint8_t* data, const LomSceneHeader* header, uint32_t index, LomLayoutRecord* record);

#ifdef __cplusplus
}
#endif

#endif
