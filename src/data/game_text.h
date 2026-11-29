#ifndef LOM_DATA_GAME_TEXT_H
#define LOM_DATA_GAME_TEXT_H

#include "overlay_tables.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LOM_TEXT_CHART_FIRST_CODE 0x20
#define LOM_TEXT_CHART_COLUMNS 16
#define LOM_TEXT_CHART_ROW_BYTES 33
#define LOM_TEXT_CHART_PAGE_BYTES (16 * LOM_TEXT_CHART_ROW_BYTES)
#define LOM_TEXT_CHART_FIRST_LEAD 0x19

typedef struct
{
    const uint8_t* image;
    size_t size;
    uint32_t chart;
    uint32_t double_byte;
    uint32_t end;
} LomTextChart;

typedef struct
{
    uint32_t offset;
    uint32_t size;
} LomTextSpan;

/**
 * @brief Whether a code starts a two-byte code in a game's text: 0x19 and 0x1F on the US disc, 0x19 to 0x1F on the
 *        Japanese one.
 * @param game The game.
 * @param code The code.
 * @return 1 if it does.
 */
int lom_text_two_byte(int game, uint8_t code);

/**
 * @brief Measure a string of the game's text: the bytes before the 0 that ends it, stepping over each two-byte code
 *        whole, so a 0 inside one doesn't end it.
 * @param bytes The text.
 * @param size How many bytes there are.
 * @param game The game.
 * @param ended Gets 1 when a 0 ends it, or 0 when it runs to size. May be NULL.
 * @return How many bytes it has, without the 0.
 */
size_t lom_text_length(const uint8_t* bytes, size_t size, int game, int* ended);

/**
 * @brief How much room lom_text_decode_into() can need for a string of the game's text, with its NUL.
 * @param bytes The text.
 * @param size How many bytes there are.
 * @param game The game.
 * @return The bytes.
 */
size_t lom_text_decoded_capacity(const uint8_t* bytes, size_t size, int game);

/**
 * @brief Turn a string of the game's text into UTF-8 in a buffer of the caller's, as lom_text_decode() does.
 * @param bytes The text.
 * @param size How many bytes there are.
 * @param game The game.
 * @param chart CLOAD's chart, which the Japanese disc needs; NULL on the US disc.
 * @param text Gets the text and a NUL; it needs lom_text_decoded_capacity() bytes.
 * @return How many bytes of text it wrote, without the NUL, or (size_t)-1 when the Japanese disc has no chart.
 */
size_t lom_text_decode_into(const uint8_t* bytes, size_t size, int game, const LomTextChart* chart, char* text);

/**
 * @brief Turn a string of the game's text into UTF-8, up to the 0 that ends it. On the US disc, letters and
 *        punctuation are themselves and the dictionary codes are their words, like " the". On the Japanese disc,
 *        each code is the Shift-JIS character in its cell of CLOAD's chart. Anything else, like a control code, a
 *        glyph or "{" and "}" themselves, is written in braces as its hex bytes, like "{01}" or "{19 0A}", and a
 *        Japanese code whose cell is outside the chart is "{??}".
 * @param bytes The text.
 * @param size How many bytes there are.
 * @param game The game.
 * @param chart CLOAD's chart, which the Japanese disc needs; NULL on the US disc.
 * @return The UTF-8 text, to free(), or NULL when there's no memory or the Japanese disc has no chart.
 */
char* lom_text_decode(const uint8_t* bytes, size_t size, int game, const LomTextChart* chart);

/**
 * @brief Read a table of the game's text: 16-bit offsets from the table's start, one for each string, then the
 *        strings, each ending with a 0.
 * @param image The overlay the table is in.
 * @param size Its size.
 * @param offset Where the table starts.
 * @param game The game, whose two-byte codes a string steps over.
 * @param count How many strings the table has.
 * @param spans Gets each string's offset in the overlay and its size without the 0, count of them.
 * @return NULL, or what's wrong with the table.
 */
const char* lom_text_table_read(const uint8_t* image, size_t size, uint32_t offset, int game, uint32_t count, LomTextSpan* spans);

/**
 * @brief Find one table of a text resource, like MENU's: a 32-bit count of tables, then each table's 32-bit offset
 *        from the resource's start.
 * @param image The overlay the resource is in.
 * @param size Its size.
 * @param resource Where the resource starts.
 * @param table_count How many tables it has.
 * @param table Which one, from 0.
 * @param offset Gets where that table starts in the overlay.
 * @return NULL, or what's wrong with the resource.
 */
const char* lom_text_resource_table(const uint8_t* image, size_t size, uint32_t resource, uint32_t table_count, uint32_t table, uint32_t* offset);

#ifdef __cplusplus
}
#endif

#endif
