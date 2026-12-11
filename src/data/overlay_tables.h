#ifndef LOM_DATA_OVERLAY_TABLES_H
#define LOM_DATA_OVERLAY_TABLES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    LOM_GAME_US,
    LOM_GAME_JP,
    LOM_GAME_COUNT
} LomGame;

typedef enum
{
    LOM_OVERLAY_U8,
    LOM_OVERLAY_U16,
    LOM_OVERLAY_U32
} LomOverlayFieldType;

typedef struct
{
    const char* name;
    int type;
    uint32_t count;
    uint32_t offset;
} LomOverlayField;

typedef struct
{
    const char* name;
    const char* path;
    uint32_t offset[LOM_GAME_COUNT];
    uint32_t entry_size;
    uint32_t count;
    const LomOverlayField* fields;
    uint32_t field_count;
} LomOverlayTable;

typedef struct
{
    const char* path;
    uint32_t offset[LOM_GAME_COUNT];
    uint32_t count;
} LomItemNamesPlace;

typedef struct
{
    const char* kind;
    uint32_t first;
    uint32_t last;
} LomItemKind;

typedef struct
{
    const char* path;
    uint32_t offset[LOM_GAME_COUNT];
    uint32_t table_count;
    uint32_t artifact_names;
    uint32_t artifact_help;
    uint32_t count;
} LomLandsPlace;

typedef struct
{
    const char* path;
    uint32_t chart[LOM_GAME_COUNT];
    uint32_t double_byte[LOM_GAME_COUNT];
    uint32_t end[LOM_GAME_COUNT];
} LomTextChartPlace;

typedef struct
{
    const char* name;
    const char* path;
    uint32_t offset[LOM_GAME_COUNT];
} LomTextResourcePlace;

/**
 * @brief Which game a disc serial is.
 * @param serial "SLUS-01013" or "SLPS-02170".
 * @return LOM_GAME_US or LOM_GAME_JP, or -1 for another serial.
 */
int lom_game_from_serial(const char* serial);

/**
 * @brief Count the overlay tables mods can read, from game/tools/data/overlays/mod_tables.json.
 * @return How many.
 */
uint32_t lom_overlay_table_count(void);

/**
 * @brief One of the overlay tables mods can read.
 * @param index Which, below lom_overlay_table_count().
 * @return The table: its name for mods, the overlay's path on the disc, its offset in the unpacked overlay on each
 *         disc, and its entries' size, count and fields.
 */
const LomOverlayTable* lom_overlay_table_at(uint32_t index);

/**
 * @brief Find an overlay table by its name for mods.
 * @param name Like "monster_levels".
 * @return The table, or NULL for a name there isn't one by.
 */
const LomOverlayTable* lom_overlay_table_find(const char* name);

/**
 * @brief How many bytes a field type takes.
 * @param type A LomOverlayFieldType.
 * @return 1, 2 or 4.
 */
uint32_t lom_overlay_field_size(int type);

/**
 * @brief Read a little-endian value of a field type.
 * @param bytes Where it starts.
 * @param type A LomOverlayFieldType.
 * @return The value.
 */
uint32_t lom_overlay_value(const uint8_t* bytes, int type);

/**
 * @brief Where the inventory items' names are: a table of 16-bit offsets, one for each item, then the names.
 * @return The overlay's path, the table's offset on each disc, and how many items there are.
 */
const LomItemNamesPlace* lom_item_names_place(void);

/**
 * @brief Count the kinds of inventory item.
 * @return How many.
 */
uint32_t lom_item_kind_count(void);

/**
 * @brief One kind of inventory item, with the item ids it covers. The kinds cover every id once, in order.
 * @param index Which, below lom_item_kind_count().
 * @return The kind.
 */
const LomItemKind* lom_item_kind_at(uint32_t index);

/**
 * @brief The kind of an inventory item.
 * @param id The item, 0 to 255.
 * @return Its kind, like "material" or "produce", or NULL for an id past the last item.
 */
const char* lom_item_kind(uint32_t id);

/**
 * @brief Whether an inventory item id is a spare the game never uses, which repeats another item's name or is dashes.
 * @param id The item.
 * @return 1 for a spare or an id past the last item, otherwise 0.
 */
int lom_item_spare(uint32_t id);

/**
 * @brief Where the lands' artifact names and help are: MENU's text resource, a count of tables and each one's offset
 *        from its start, and which tables have the artifacts, by land.
 * @return The overlay's path, the resource's offset on each disc, how many tables it has, which two have the
 *         artifacts' names and help, and how many lands there are.
 */
const LomLandsPlace* lom_lands_place(void);

/**
 * @brief Whether a land has no artifact.
 * @param land The land.
 * @return 1 for one without, or a land past the last, otherwise 0.
 */
int lom_land_spare(uint32_t land);

/**
 * @brief Where CLOAD's character chart is, which the Japanese disc's text codes go through.
 * @return The overlay's path, and the offsets of the one-byte chart, the two-byte chart and the chart's end on each
 *         disc.
 */
const LomTextChartPlace* lom_text_chart_place(void);

/**
 * @brief Count the text resources the game's words come from, which a language pack replaces.
 * @return How many.
 */
uint32_t lom_text_resource_count(void);

/**
 * @brief One of the text resources the game's words come from. Most are a count of tables and each one's offset from
 *        the resource's start; FIELD's and the card screens' are one table on their own.
 * @param index Which, below lom_text_resource_count().
 * @return Its name, like "menu", the overlay's path, and the resource's offset in the unpacked overlay on each disc.
 */
const LomTextResourcePlace* lom_text_resource_at(uint32_t index);

#ifdef __cplusplus
}
#endif

#endif
