#include "overlay_tables.h"

#include <string.h>

#include "mod_tables.inc"

int lom_game_from_serial(const char* serial)
{
    if (serial && strcmp(serial, "SLUS-01013") == 0)
    {
        return LOM_GAME_US;
    }

    if (serial && strcmp(serial, "SLPS-02170") == 0)
    {
        return LOM_GAME_JP;
    }

    return -1;
}

uint32_t lom_overlay_table_count(void)
{
    return sizeof(s_tables) / sizeof(s_tables[0]);
}

const LomOverlayTable* lom_overlay_table_at(uint32_t index)
{
    return index < lom_overlay_table_count() ? &s_tables[index] : NULL;
}

const LomOverlayTable* lom_overlay_table_find(const char* name)
{
    for (uint32_t i = 0; name && i < lom_overlay_table_count(); ++i)
    {
        if (strcmp(s_tables[i].name, name) == 0)
        {
            return &s_tables[i];
        }
    }

    return NULL;
}

uint32_t lom_overlay_field_size(int type)
{
    return type == LOM_OVERLAY_U32 ? 4 : type == LOM_OVERLAY_U16 ? 2 : 1;
}

uint32_t lom_overlay_value(const uint8_t* bytes, int type)
{
    uint32_t value = 0;

    for (uint32_t i = lom_overlay_field_size(type); i-- > 0;)
    {
        value = value << 8 | bytes[i];
    }

    return value;
}

const LomItemNamesPlace* lom_item_names_place(void)
{
    return &s_item_names;
}

uint32_t lom_item_kind_count(void)
{
    return sizeof(s_item_kinds) / sizeof(s_item_kinds[0]);
}

const LomItemKind* lom_item_kind_at(uint32_t index)
{
    return index < lom_item_kind_count() ? &s_item_kinds[index] : NULL;
}

const char* lom_item_kind(uint32_t id)
{
    for (uint32_t i = 0; i < lom_item_kind_count(); ++i)
    {
        if (id >= s_item_kinds[i].first && id <= s_item_kinds[i].last)
        {
            return s_item_kinds[i].kind;
        }
    }

    return NULL;
}

int lom_item_spare(uint32_t id)
{
    return id >= sizeof(s_spare_items) || s_spare_items[id];
}

const LomLandsPlace* lom_lands_place(void)
{
    return &s_lands;
}

int lom_land_spare(uint32_t land)
{
    return land >= sizeof(s_spare_lands) || s_spare_lands[land];
}

const LomTextChartPlace* lom_text_chart_place(void)
{
    return &s_text_chart;
}

uint32_t lom_text_resource_count(void)
{
    return sizeof(s_text_resources) / sizeof(s_text_resources[0]);
}

const LomTextResourcePlace* lom_text_resource_at(uint32_t index)
{
    return index < lom_text_resource_count() ? &s_text_resources[index] : NULL;
}
