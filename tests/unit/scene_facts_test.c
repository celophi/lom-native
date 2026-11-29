#include "scene_facts.h"

#include <stdint.h>
#include <string.h>

#include "../support/lom_check.h"

#define RECORDS 3
#define LAYOUT_END (LOM_SCENE_HEADER_SIZE + 4 + RECORDS * LOM_LAYOUT_RECORD_SIZE)
#define FILE_SIZE (LAYOUT_END + sizeof(s_scripts))
#define RECORD(index) (LOM_SCENE_HEADER_SIZE + 4 + (index) * LOM_LAYOUT_RECORD_SIZE)

static const uint8_t s_scripts[] = {
    0x08, 0x00, 0x10, 0x00, 0x29, 0x00, 0x2F, 0x00,
    0x85, 0x01, 0x00, 0x10, 0x80, 0x03, 0x04, 0x05,
    0x40, 0x84, 0x20, 0xC0, 0x0C, 0x01, 0x02, 0xFF, 0x10, 0x00, 0x08, 0x40,
    0x40, 0xE0, 0x0C, 0x01, 0x02, 0xFF, 0x10, 0x00, 0x09, 0x40, 0x50, 0xE0, 0x00,
    0x44, 0x30, 0x13, 0x40, 0xE0, 0x00,
    0x44, 0x00, 0x0F, 0x0D, 0x00,
};

static uint8_t s_file[FILE_SIZE];
static LomSceneHeader s_header;
static LomEventScripts s_events;
static LomSceneFacts s_facts;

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
 * @brief Write a layout record that places a chest drawn with the shared chest resource, holding item 0x21, its chest
 *        id 7 with the alternate facing bit, initialized by entry 1 and handed over by entry 2 when it's touched.
 * @param index Which record.
 * @param events Its enabled events.
 */
static void put_chest(int index, uint16_t events)
{
    const size_t record = RECORD(index);
    put(record, 0x70, 4);
    put(record + 12, 5, 2);
    put(record + 14, events, 2);

    for (int slot = 0; slot < LOM_LAYOUT_SCRIPT_COUNT; ++slot)
    {
        put(record + 16 + slot * 2, 0xFFFF, 2);
    }

    put(record + 16, 0x8002, 2);
    put(record + 16 + 4 * 2, 0x21, 2);
    put(record + 16 + 5 * 2, 0x8007, 2);
    put(record + 16 + 15 * 2, 0x8001, 2);
}

/**
 * @brief Build the scene: a loot chest, the same chest with its touch switched off, an actor that isn't a chest, and
 *        scripts with a door into a battle, the chest's initializer, the script that hands its item over and one
 *        that makes land 13's artifact available. Then decode it and work out its facts.
 */
static void build_and_read(void)
{
    memset(s_file, 0, sizeof(s_file));
    put(0, LOM_SCENE_HEADER_SIZE, 4);
    put(4, LAYOUT_END, 4);

    for (int section = 2; section < LOM_SCENE_SECTION_COUNT; ++section)
    {
        put((size_t)section * 4, (uint32_t)FILE_SIZE, 4);
    }

    put(LOM_SCENE_HEADER_SIZE, RECORDS, 4);
    put_chest(0, 0x8001);
    put_chest(1, 0x8000);
    put_chest(2, 0x8001);
    put(RECORD(2) + 12, 4, 2);
    memcpy(s_file + LAYOUT_END, s_scripts, sizeof(s_scripts));

    CHECK(lom_scene_header_read(s_file, sizeof(s_file), &s_header) == NULL);
    CHECK(lom_event_scripts_read(s_file, &s_header, &s_events) == NULL);
    CHECK(s_events.diagnostic_count == 0);
    CHECK(lom_scene_facts_read(s_file, &s_header, &s_events, &s_facts) == NULL);
}

/**
 * @brief Check the chests: what each holds and where, its id and facing, and loot when an enabled script hands its
 *        contents over, quest when none can.
 */
static void finds_the_chests(void)
{
    CHECK(s_facts.chest_count == 2);

    const LomChest* loot = &s_facts.chests[0];
    CHECK(loot->record == 0 && loot->record_offset == RECORD(0));
    CHECK(loot->contents == 0x21 && loot->contents_offset == RECORD(0) + 24);
    CHECK(loot->chest_id == 7 && loot->alternate_facing && loot->setting_offset == RECORD(0) + 26);
    CHECK(loot->kind == LOM_CHEST_LOOT && loot->reward == LOM_CHEST_REWARD_ITEM);
    CHECK(loot->giver_count == 1 && s_facts.list[loot->first_giver] == LAYOUT_END + 41);

    const LomChest* quest = &s_facts.chests[1];
    CHECK(quest->record == 1 && quest->kind == LOM_CHEST_QUEST && quest->reward == LOM_CHEST_REWARD_NONE && quest->giver_count == 0);
}

/**
 * @brief Check the door: where it leads, with the battle entry flag, each operand where it's stored, and the entry
 *        whose script reaches it.
 */
static void finds_the_door(void)
{
    CHECK(s_facts.door_count == 1);

    const LomDoor* door = &s_facts.doors[0];
    CHECK(door->offset == LAYOUT_END + 8);
    CHECK(door->scene_id.value == 0x8010 && door->scene_id.offset == LAYOUT_END + 11 && door->scene_id.size == 2);
    CHECK((door->scene_id.value & LOM_SCENE_NUMBER_MASK) == 16 && (door->scene_id.value & LOM_SCENE_BATTLE_ENTRY));
    CHECK(door->object_id.value == 3 && door->audio.value == 4);
    CHECK(door->spawn_id.value == 5 && door->spawn_id.offset == LAYOUT_END + 15 && door->spawn_id.size == 1);
    CHECK(door->entry_count == 1 && s_facts.list[door->first_entry] == 0);
}

/**
 * @brief Check the artifact: the land, where it's stored, and the entry whose script reaches it.
 */
static void finds_the_artifact(void)
{
    CHECK(s_facts.artifact_count == 1);

    const LomArtifact* artifact = &s_facts.artifacts[0];
    CHECK(artifact->offset == LAYOUT_END + 47);
    CHECK(artifact->land.value == 13 && artifact->land.offset == LAYOUT_END + 50 && artifact->land.size == 1);
    CHECK(artifact->entry_count == 1 && s_facts.list[artifact->first_entry] == 3);
}

/**
 * @brief Check a chest whose initializer isn't the chest's own, or whose script slot points past the directory, isn't
 *        taken for one.
 */
static void refuses_what_isnt_a_chest(void)
{
    LomLayoutRecord record;
    lom_layout_record_read(s_file, &s_header, 0, &record);
    CHECK(lom_layout_record_is_chest(s_file, &s_header, &record));

    s_file[LAYOUT_END + 16] = 0x41;
    CHECK(!lom_layout_record_is_chest(s_file, &s_header, &record));
    s_file[LAYOUT_END + 16] = 0x40;

    record.scripts[15] = 0x8000 | 0x7FFF;
    CHECK(!lom_layout_record_is_chest(s_file, &s_header, &record));
    record.scripts[15] = 0x0001;
    CHECK(!lom_layout_record_is_chest(s_file, &s_header, &record));
}

/**
 * @brief Check a scene's facts when it has no layout records and no scripts: none, and no error.
 */
static void reads_an_empty_scene(void)
{
    LomSceneHeader header;
    LomEventScripts events;
    LomSceneFacts facts;

    memset(s_file, 0, sizeof(s_file));
    put(0, LOM_SCENE_HEADER_SIZE, 4);

    for (int section = 1; section < LOM_SCENE_SECTION_COUNT; ++section)
    {
        put((size_t)section * 4, LOM_SCENE_HEADER_SIZE + 4, 4);
    }

    CHECK(lom_scene_header_read(s_file, LOM_SCENE_HEADER_SIZE + 4, &header) == NULL);
    CHECK(lom_event_scripts_read(s_file, &header, &events) == NULL);
    CHECK(lom_scene_facts_read(s_file, &header, &events, &facts) == NULL);
    CHECK(facts.chest_count == 0 && facts.door_count == 0 && facts.artifact_count == 0);
    lom_scene_facts_free(&facts);
    lom_event_scripts_free(&events);
}

int main(void)
{
    build_and_read();
    finds_the_chests();
    finds_the_door();
    finds_the_artifact();
    refuses_what_isnt_a_chest();
    lom_scene_facts_free(&s_facts);
    lom_event_scripts_free(&s_events);
    reads_an_empty_scene();
    puts("Scene facts passed.");
    return 0;
}
