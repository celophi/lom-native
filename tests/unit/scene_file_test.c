#include "scene_file.h"

#include <stdint.h>
#include <string.h>

#include "../support/lom_check.h"

#define FILE_SIZE 0x80

static uint8_t s_file[FILE_SIZE];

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
 * @brief Build a scene file with one layout record and the other sections empty, each after the one before.
 */
static void build_scene(void)
{
    const uint32_t layout_end = LOM_SCENE_HEADER_SIZE + 4 + LOM_LAYOUT_RECORD_SIZE;

    memset(s_file, 0, sizeof(s_file));
    put_u32(0, LOM_SCENE_HEADER_SIZE);

    for (int i = 1; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        put_u32((size_t)i * 4, layout_end + (uint32_t)(i - 1) * 4);
    }

    put_u32(LOM_SCENE_HEADER_SIZE, 1);
    const size_t record = LOM_SCENE_HEADER_SIZE + 4;
    put_u32(record, 0x8012F375u);
    s_file[record + 4] = 0x34;
    s_file[record + 5] = 0x12;
    s_file[record + 6] = 2;
    s_file[record + 7] = 9;
    put_u32(record + 8, 0x40C80140u);
    s_file[record + 12] = 0x05;
    s_file[record + 14] = 0x0F;

    for (int i = 0; i < LOM_LAYOUT_SCRIPT_COUNT; ++i)
    {
        s_file[record + 16 + i * 2] = (uint8_t)i;
        s_file[record + 17 + i * 2] = 0x80;
    }
}

/**
 * @brief Check the header of a well formed scene file gives each section's start and end.
 */
static void reads_the_sections(void)
{
    LomSceneHeader header;
    build_scene();

    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &header) == NULL);
    CHECK(header.sections[LOM_SCENE_LAYOUT].start == LOM_SCENE_HEADER_SIZE);
    CHECK(header.sections[LOM_SCENE_LAYOUT].end == LOM_SCENE_HEADER_SIZE + 4 + LOM_LAYOUT_RECORD_SIZE);
    CHECK(header.sections[LOM_SCENE_EVENT_SCRIPTS].end == header.sections[LOM_SCENE_STRINGS].start);
    CHECK(header.sections[LOM_SCENE_GROUP_BOUNDS].end == FILE_SIZE);
    CHECK(strcmp(lom_scene_section_name(LOM_SCENE_ACTOR_SCRIPTS), "actor_scripts") == 0);
    CHECK(lom_scene_section_name(LOM_SCENE_SECTION_COUNT) == NULL);
}

/**
 * @brief Check a broken header is an error, never a crash: too short, the layout somewhere else, an offset past the end
 *        or not a multiple of 4, and sections out of order.
 */
static void refuses_a_broken_header(void)
{
    LomSceneHeader header;

    build_scene();
    CHECK(strcmp(lom_scene_header_read(s_file, 16, &header), "truncated scene header") == 0);
    CHECK(strcmp(lom_scene_header_read(NULL, 0, &header), "truncated scene header") == 0);

    put_u32(0, 0x2C);
    CHECK(strcmp(lom_scene_header_read(s_file, sizeof(s_file), &header), "expected scene layout offset 0x28") == 0);

    build_scene();
    put_u32(9 * 4, FILE_SIZE + 4);
    CHECK(strcmp(lom_scene_header_read(s_file, sizeof(s_file), &header), "section offsets must be aligned and within the file") == 0);

    build_scene();
    put_u32(5 * 4, 0x5A);
    CHECK(strcmp(lom_scene_header_read(s_file, sizeof(s_file), &header), "section offsets must be aligned and within the file") == 0);

    build_scene();
    put_u32(2 * 4, LOM_SCENE_HEADER_SIZE + 4);
    CHECK(strcmp(lom_scene_header_read(s_file, sizeof(s_file), &header), "section offsets must be in file order") == 0);
}

/**
 * @brief Check a layout record's fields and where it starts.
 */
static void reads_a_layout_record(void)
{
    LomSceneHeader header;
    LomLayoutRecord record;
    uint32_t count = 0;
    build_scene();

    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &header) == NULL);
    CHECK(lom_layout_count(s_file, &header, &count) == NULL);
    CHECK(count == 1);

    lom_layout_record_read(s_file, &header, 0, &record);

    CHECK(record.offset == LOM_SCENE_HEADER_SIZE + 4);
    CHECK(record.control == 0x8012F375u);
    CHECK(record.condition_variable == 0x1234);
    CHECK(record.condition_minimum == 2 && record.condition_maximum == 9);
    CHECK(record.position == 0x40C80140u);
    CHECK(record.source == 5 && record.enabled_events == 0x0F);
    CHECK(record.scripts[0] == 0x8000 && record.scripts[15] == 0x800F);
}

/**
 * @brief Check a layout count that doesn't fit the section is an error, including one so big it would wrap.
 */
static void refuses_a_wrong_layout_count(void)
{
    LomSceneHeader header;
    uint32_t count = 0;

    build_scene();
    put_u32(LOM_SCENE_HEADER_SIZE, 2);
    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &header) == NULL);
    CHECK(strcmp(lom_layout_count(s_file, &header, &count), "layout count does not match the section size") == 0);

    put_u32(LOM_SCENE_HEADER_SIZE, 0x10000001u);
    CHECK(strcmp(lom_layout_count(s_file, &header, &count), "layout count does not match the section size") == 0);

    build_scene();
    put_u32(4, LOM_SCENE_HEADER_SIZE);
    put_u32(8, LOM_SCENE_HEADER_SIZE);
    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &header) == NULL);
    CHECK(strcmp(lom_layout_count(s_file, &header, &count), "missing layout record count") == 0);
}

int main(void)
{
    reads_the_sections();
    refuses_a_broken_header();
    reads_a_layout_record();
    refuses_a_wrong_layout_count();
    puts("Scene file header and layout records passed.");
    return 0;
}
