#include "scene_file.h"

static const char* const s_section_names[LOM_SCENE_SECTION_COUNT] = {
    "layout", "event_scripts", "strings", "actor_scripts", "records",
    "actors", "geometry", "images", "portraits", "group_bounds",
};

uint16_t lom_data_u16(const uint8_t* bytes)
{
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

uint32_t lom_data_u32(const uint8_t* bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

const char* lom_scene_section_name(int section)
{
    return section >= 0 && section < LOM_SCENE_SECTION_COUNT ? s_section_names[section] : NULL;
}

const char* lom_scene_header_read(const uint8_t* data, size_t size, LomSceneHeader* header)
{
    uint32_t offsets[LOM_SCENE_SECTION_COUNT];

    if (!data || size < LOM_SCENE_HEADER_SIZE)
    {
        return "truncated scene header";
    }

    for (int i = 0; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        offsets[i] = lom_data_u32(data + i * 4);
    }

    if (offsets[LOM_SCENE_LAYOUT] != LOM_SCENE_HEADER_SIZE)
    {
        return "expected scene layout offset 0x28";
    }

    for (int i = 0; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        if (offsets[i] % 4 || offsets[i] > size)
        {
            return "section offsets must be aligned and within the file";
        }
    }

    for (int i = 1; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        if (offsets[i] < offsets[i - 1])
        {
            return "section offsets must be in file order";
        }
    }

    header->file_size = size;

    for (int i = 0; i < LOM_SCENE_SECTION_COUNT; ++i)
    {
        header->sections[i].start = offsets[i];
        header->sections[i].end = i + 1 < LOM_SCENE_SECTION_COUNT ? offsets[i + 1] : (uint32_t)size;
    }

    return NULL;
}

const char* lom_layout_count(const uint8_t* data, const LomSceneHeader* header, uint32_t* count)
{
    const LomSceneSection* layout = &header->sections[LOM_SCENE_LAYOUT];
    const uint32_t size = layout->end - layout->start;

    if (size < 4)
    {
        return "missing layout record count";
    }

    *count = lom_data_u32(data + layout->start);

    if (*count > (size - 4) / LOM_LAYOUT_RECORD_SIZE || size != 4 + *count * LOM_LAYOUT_RECORD_SIZE)
    {
        return "layout count does not match the section size";
    }

    return NULL;
}

void lom_layout_record_read(const uint8_t* data, const LomSceneHeader* header, uint32_t index, LomLayoutRecord* record)
{
    const uint32_t offset = header->sections[LOM_SCENE_LAYOUT].start + 4 + index * LOM_LAYOUT_RECORD_SIZE;
    const uint8_t* bytes = data + offset;

    record->offset = offset;
    record->control = lom_data_u32(bytes + LOM_LAYOUT_CONTROL_AT);
    record->condition_variable = lom_data_u16(bytes + LOM_LAYOUT_CONDITION_VARIABLE_AT);
    record->condition_minimum = bytes[LOM_LAYOUT_CONDITION_MINIMUM_AT];
    record->condition_maximum = bytes[LOM_LAYOUT_CONDITION_MAXIMUM_AT];
    record->position = lom_data_u32(bytes + LOM_LAYOUT_POSITION_AT);
    record->source = lom_data_u16(bytes + LOM_LAYOUT_SOURCE_AT);
    record->enabled_events = lom_data_u16(bytes + LOM_LAYOUT_ENABLED_EVENTS_AT);

    for (int i = 0; i < LOM_LAYOUT_SCRIPT_COUNT; ++i)
    {
        record->scripts[i] = lom_data_u16(bytes + LOM_LAYOUT_SCRIPTS_AT + i * 2);
    }
}
