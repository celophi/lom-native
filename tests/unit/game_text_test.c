#include "game_text.h"
#include "overlay_tables.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../support/lom_check.h"

#define CHART 0x10
#define DOUBLE_BYTE 0x200
#define CHART_END 0x800

static uint8_t s_cload[CHART_END + 0x20];

/**
 * @brief Decode text and check what comes out.
 * @param bytes The text.
 * @param size How many bytes.
 * @param game The game.
 * @param chart The chart, or NULL.
 * @param expected The UTF-8 text.
 */
static void decodes(const uint8_t* bytes, size_t size, int game, const LomTextChart* chart, const char* expected)
{
    char* text = lom_text_decode(bytes, size, game, chart);
    CHECK_DETAIL(text && strcmp(text, expected) == 0, text ? text : "NULL");
    free(text);
}

/**
 * @brief Check which codes start a two-byte code on each disc, and that a string's length steps over them, so the 0 in
 *        " for" (0x1F 0x00) doesn't end it, nor the one after 0x1A on the Japanese disc.
 */
static void measures_text(void)
{
    const uint8_t text[] = {'A', 0x1F, 0x00, 'B', 0x00, 'C'};
    const uint8_t japanese[] = {'A', 0x1A, 0x00, 'B', 0x00};
    int ended = 0;

    CHECK(lom_text_two_byte(LOM_GAME_US, 0x19) && lom_text_two_byte(LOM_GAME_US, 0x1F) && !lom_text_two_byte(LOM_GAME_US, 0x1A));
    CHECK(lom_text_two_byte(LOM_GAME_JP, 0x19) && lom_text_two_byte(LOM_GAME_JP, 0x1C) && !lom_text_two_byte(LOM_GAME_JP, 0x20));
    CHECK(lom_text_length(text, sizeof(text), LOM_GAME_US, &ended) == 4 && ended);
    CHECK(lom_text_length(text, 3, LOM_GAME_US, &ended) == 3 && !ended);
    CHECK(lom_text_length(japanese, sizeof(japanese), LOM_GAME_US, &ended) == 2 && ended);
    CHECK(lom_text_length(japanese, sizeof(japanese), LOM_GAME_JP, &ended) == 4 && ended);
    CHECK(lom_text_length((const uint8_t*)"AB", 2, LOM_GAME_US, NULL) == 2);
}

/**
 * @brief Check the US disc's text: letters as themselves, the dictionary codes as their words, and everything else
 *        in braces, up to the 0.
 */
static void decodes_us_text(void)
{
    const uint8_t name[] = {'R', 'a', 'b', 'i', 't', 'e', 0, 'X'};
    const uint8_t words[] = {0x14, 0x1A, 0x1F, 0x03, 0x1F, 0x00, 'x', 0x1E};
    const uint8_t others[] = {'{', '}', 0x01, 0x19, 0x0A, 0x7F, 0x80};
    const uint8_t unknown_word[] = {0x1F, 0x05, 0x1F};

    decodes(name, sizeof(name), LOM_GAME_US, NULL, "Rabite");
    decodes(words, sizeof(words), LOM_GAME_US, NULL, " the I ing  forx it");
    decodes(others, sizeof(others), LOM_GAME_US, NULL, "{7B}{7D}{01}{19 0A}{7F}{80}");
    decodes(unknown_word, sizeof(unknown_word), LOM_GAME_US, NULL, "{1F 05}{1F}");
    decodes(name, 0, LOM_GAME_US, NULL, "");
}

/**
 * @brief Check the Japanese disc's text through a chart built by hand: one-byte codes from the chart's rows,
 *        two-byte codes from its pages, a cell that isn't a Shift-JIS character in braces, a cell past the chart as
 *        {??}, and nothing without a chart.
 */
static void decodes_jp_text(void)
{
    LomTextChart chart = {s_cload, sizeof(s_cload), CHART, DOUBLE_BYTE, CHART_END};
    const uint8_t text[] = {0x20, 0x21, 0x31, 0x19, 0x01, 0x05, 0x1A, 0x00, 0};
    const uint8_t past[] = {0x1F, 0xFF};

    memset(s_cload, 0, sizeof(s_cload));
    s_cload[CHART] = 0x82;
    s_cload[CHART + 1] = 0xA0;
    s_cload[CHART + 2] = 0x41;
    s_cload[CHART + 3] = 0x42;
    s_cload[CHART + LOM_TEXT_CHART_ROW_BYTES + 2] = 0x88;
    s_cload[CHART + LOM_TEXT_CHART_ROW_BYTES + 3] = 0x9F;
    s_cload[DOUBLE_BYTE + 2] = 0x83;
    s_cload[DOUBLE_BYTE + 3] = 0x41;
    s_cload[DOUBLE_BYTE + LOM_TEXT_CHART_PAGE_BYTES] = 0x82;
    s_cload[DOUBLE_BYTE + LOM_TEXT_CHART_PAGE_BYTES + 1] = 0xA2;

    decodes(text, sizeof(text), LOM_GAME_JP, &chart, "\xE3\x81\x82{41 42}\xE4\xBA\x9C\xE3\x82\xA2{05}\xE3\x81\x84");
    decodes(past, sizeof(past), LOM_GAME_JP, &chart, "{??}");
    CHECK(lom_text_decode(text, sizeof(text), LOM_GAME_JP, NULL) == NULL);

    char out[64];
    CHECK(lom_text_decoded_capacity(text, sizeof(text), LOM_GAME_JP) == 8 * 7 + 1);
    CHECK(lom_text_decode_into(text, 1, LOM_GAME_JP, &chart, out) == 3 && strcmp(out, "\xE3\x81\x82") == 0);
}

/**
 * @brief Check a text table: each string's offset and size, and tables that don't fit refused.
 */
static void reads_text_tables(void)
{
    uint8_t image[32] = {0};
    LomTextSpan spans[3];

    image[4] = 6;
    image[6] = 10;
    image[8] = 6;
    memcpy(image + 10, "Ab", 2);
    memcpy(image + 14, "C\x1F", 2);

    CHECK(lom_text_table_read(image, sizeof(image), 4, LOM_GAME_US, 3, spans) == NULL);
    CHECK(spans[0].offset == 10 && spans[0].size == 2 && spans[1].offset == 14 && spans[1].size == 3 && spans[2].offset == 10);

    CHECK(strcmp(lom_text_table_read(image, sizeof(image), 31, LOM_GAME_US, 3, spans), "text table starts past the end of the overlay") == 0);
    CHECK(strcmp(lom_text_table_read(image, sizeof(image), 4, LOM_GAME_US, 2, spans), "text table doesn't have the strings it should") == 0);
    image[6] = 2;
    CHECK(strcmp(lom_text_table_read(image, sizeof(image), 4, LOM_GAME_US, 3, spans), "text table string outside the overlay") == 0);
    image[6] = 28;
    CHECK(strcmp(lom_text_table_read(image, sizeof(image), 4, LOM_GAME_US, 3, spans), "text table string outside the overlay") == 0);
    image[6] = 24;
    memset(image + 28, 'x', 4);
    CHECK(strcmp(lom_text_table_read(image, sizeof(image), 4, LOM_GAME_US, 3, spans), "text table string has no end") == 0);
}

/**
 * @brief Check the overlay tables mods can read, the item kinds and the games' serials.
 */
static void knows_the_tables(void)
{
    const uint8_t bytes[] = {0x78, 0x56, 0x34, 0x12};

    CHECK(lom_game_from_serial("SLUS-01013") == LOM_GAME_US && lom_game_from_serial("SLPS-02170") == LOM_GAME_JP);
    CHECK(lom_game_from_serial("SLES-00000") == -1 && lom_game_from_serial(NULL) == -1);

    const LomOverlayTable* levels = lom_overlay_table_find("monster_levels");
    CHECK(levels && strcmp(levels->path, "BIN/FIELD.BIN") == 0 && levels->entry_size == 1 && levels->count == 64);
    CHECK(levels->offset[LOM_GAME_US] != levels->offset[LOM_GAME_JP]);

    const LomOverlayTable* essences = lom_overlay_table_find("land_essences");
    CHECK(essences && essences->entry_size == 12 && essences->field_count == 2);
    CHECK(essences->fields[0].count == 8 && essences->fields[1].offset == 8 && essences->fields[1].type == LOM_OVERLAY_U32);
    CHECK(lom_overlay_table_find("nothing") == NULL && lom_overlay_table_find(NULL) == NULL);
    CHECK(lom_overlay_table_at(lom_overlay_table_count()) == NULL);

    CHECK(lom_overlay_value(bytes, LOM_OVERLAY_U8) == 0x78 && lom_overlay_value(bytes, LOM_OVERLAY_U16) == 0x5678);
    CHECK(lom_overlay_value(bytes, LOM_OVERLAY_U32) == 0x12345678 && lom_overlay_field_size(LOM_OVERLAY_U16) == 2);

    CHECK(strcmp(lom_item_kind(0), "material") == 0 && strcmp(lom_item_kind(0x40), "coin") == 0);
    CHECK(strcmp(lom_item_kind(0x58), "seed") == 0 && strcmp(lom_item_kind(0x84), "produce") == 0);
    CHECK(strcmp(lom_item_kind(0x85), "meat") == 0 && strcmp(lom_item_kind(255), "secondary") == 0);
    CHECK(lom_item_kind(256) == NULL && lom_item_names_place()->count == 256);
    CHECK(strcmp(lom_text_chart_place()->path, "BIN/CLOAD.BIN") == 0);
}

int main(void)
{
    measures_text();
    decodes_us_text();
    decodes_jp_text();
    reads_text_tables();
    knows_the_tables();
    puts("Game text passed.");
    return 0;
}
