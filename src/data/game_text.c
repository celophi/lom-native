#include "game_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shift_jis.inc"

static const char* const s_dictionary[] = {
    " the", " you", "in", " to ", "'s ", NULL, " I ", " and ", "is ", " so", " it",
};

static const char* const s_dictionary_two_byte[] = {" for", "er ", "ed ", "ing ", " of"};

enum
{
    DICTIONARY_FIRST = 0x14,
    DICTIONARY_TWO_BYTE = 0x1F,
    US_GLYPH_TWO_BYTE = 0x19,
    JP_LAST_LEAD = 0x1F,
};

typedef struct
{
    char* text;
    size_t length;
    size_t capacity;
} Output;

int lom_text_two_byte(int game, uint8_t code)
{
    if (game == LOM_GAME_JP)
    {
        return code >= LOM_TEXT_CHART_FIRST_LEAD && code <= JP_LAST_LEAD;
    }

    return code == US_GLYPH_TWO_BYTE || code == DICTIONARY_TWO_BYTE;
}

size_t lom_text_length(const uint8_t* bytes, size_t size, int game, int* ended)
{
    size_t position = 0;

    while (position < size)
    {
        if (bytes[position] == 0)
        {
            if (ended)
            {
                *ended = 1;
            }

            return position;
        }

        position += lom_text_two_byte(game, bytes[position]) ? 2 : 1;
    }

    if (ended)
    {
        *ended = 0;
    }

    return size;
}

/**
 * @brief Add text to the output, which was made big enough for any decoding.
 * @param out The output.
 * @param text The text.
 */
static void put(Output* out, const char* text)
{
    const size_t length = strlen(text);
    memcpy(out->text + out->length, text, length);
    out->length += length;
}

/**
 * @brief Add bytes the decoder can't show as text, in braces as hex.
 * @param out The output.
 * @param bytes The bytes.
 * @param count 1 or 2.
 */
static void put_hex(Output* out, const uint8_t* bytes, int count)
{
    char text[8];

    if (count == 2)
    {
        snprintf(text, sizeof(text), "{%02X %02X}", bytes[0], bytes[1]);
    }
    else
    {
        snprintf(text, sizeof(text), "{%02X}", bytes[0]);
    }

    put(out, text);
}

/**
 * @brief Add a character as UTF-8.
 * @param out The output.
 * @param code The character's code point, below 0x10000.
 */
static void put_code_point(Output* out, uint32_t code)
{
    char* at = out->text + out->length;

    if (code < 0x80)
    {
        at[0] = (char)code;
        out->length += 1;
    }
    else if (code < 0x800)
    {
        at[0] = (char)(0xC0 | code >> 6);
        at[1] = (char)(0x80 | (code & 0x3F));
        out->length += 2;
    }
    else
    {
        at[0] = (char)(0xE0 | code >> 12);
        at[1] = (char)(0x80 | ((code >> 6) & 0x3F));
        at[2] = (char)(0x80 | (code & 0x3F));
        out->length += 3;
    }
}

/**
 * @brief The character two Shift-JIS bytes make.
 * @param lead The first byte.
 * @param trail The second.
 * @return Its code point, or 0 when they aren't one character.
 */
static uint32_t shift_jis(uint8_t lead, uint8_t trail)
{
    int row;

    if (lead >= 0x81 && lead <= 0x9F)
    {
        row = lead - 0x81;
    }
    else if (lead >= 0xE0 && lead <= 0xFC)
    {
        row = lead - 0xE0 + (0x9F - 0x81 + 1);
    }
    else
    {
        return 0;
    }

    if (trail < LOM_SHIFT_JIS_TRAIL_FIRST || trail >= LOM_SHIFT_JIS_TRAIL_FIRST + LOM_SHIFT_JIS_TRAILS)
    {
        return 0;
    }

    return s_shift_jis[row][trail - LOM_SHIFT_JIS_TRAIL_FIRST];
}

/**
 * @brief Decode the US disc's text.
 * @param out The output.
 * @param bytes The text, without its 0.
 * @param length How many bytes.
 */
static void decode_us(Output* out, const uint8_t* bytes, size_t length)
{
    for (size_t i = 0; i < length;)
    {
        const uint8_t code = bytes[i];

        if (lom_text_two_byte(LOM_GAME_US, code))
        {
            if (i + 1 >= length)
            {
                put_hex(out, bytes + i, 1);
                i += 1;
            }
            else if (code == DICTIONARY_TWO_BYTE && bytes[i + 1] < sizeof(s_dictionary_two_byte) / sizeof(s_dictionary_two_byte[0]))
            {
                put(out, s_dictionary_two_byte[bytes[i + 1]]);
                i += 2;
            }
            else
            {
                put_hex(out, bytes + i, 2);
                i += 2;
            }

            continue;
        }

        if (code >= DICTIONARY_FIRST && code < DICTIONARY_FIRST + sizeof(s_dictionary) / sizeof(s_dictionary[0]) && s_dictionary[code - DICTIONARY_FIRST])
        {
            put(out, s_dictionary[code - DICTIONARY_FIRST]);
        }
        else if (code >= 0x20 && code < 0x7F && code != '{' && code != '}')
        {
            put_code_point(out, code);
        }
        else
        {
            put_hex(out, bytes + i, 1);
        }

        i += 1;
    }
}

/**
 * @brief Decode the Japanese disc's text through CLOAD's chart.
 * @param out The output.
 * @param bytes The text, without its 0.
 * @param length How many bytes.
 * @param chart The chart.
 */
static void decode_jp(Output* out, const uint8_t* bytes, size_t length, const LomTextChart* chart)
{
    for (size_t i = 0; i < length;)
    {
        const uint8_t code = bytes[i];
        uint64_t cell;

        if (lom_text_two_byte(LOM_GAME_JP, code) && i + 1 < length)
        {
            const uint8_t second = bytes[i + 1];
            cell = (uint64_t)chart->double_byte + (uint64_t)(code - LOM_TEXT_CHART_FIRST_LEAD) * LOM_TEXT_CHART_PAGE_BYTES +
                   (uint64_t)(second >> 4) * LOM_TEXT_CHART_ROW_BYTES + (uint64_t)(second & 0xF) * 2;
            i += 2;
        }
        else if (code >= LOM_TEXT_CHART_FIRST_CODE)
        {
            const uint32_t index = code - LOM_TEXT_CHART_FIRST_CODE;
            cell = (uint64_t)chart->chart + (index / LOM_TEXT_CHART_COLUMNS) * LOM_TEXT_CHART_ROW_BYTES + (index % LOM_TEXT_CHART_COLUMNS) * 2;
            i += 1;
        }
        else
        {
            put_hex(out, bytes + i, 1);
            i += 1;
            continue;
        }

        if (cell < chart->chart || cell + 2 > chart->end || cell + 2 > chart->size)
        {
            put(out, "{??}");
            continue;
        }

        const uint8_t* pair = chart->image + cell;
        const uint32_t character = shift_jis(pair[0], pair[1]);

        if (character)
        {
            put_code_point(out, character);
        }
        else
        {
            put_hex(out, pair, 2);
        }
    }
}

size_t lom_text_decoded_capacity(const uint8_t* bytes, size_t size, int game)
{
    return lom_text_length(bytes, size, game, NULL) * 7 + 1;
}

size_t lom_text_decode_into(const uint8_t* bytes, size_t size, int game, const LomTextChart* chart, char* text)
{
    const size_t length = lom_text_length(bytes, size, game, NULL);
    Output out = {text, 0, length * 7 + 1};

    if (game == LOM_GAME_JP && !chart)
    {
        return (size_t)-1;
    }

    if (game == LOM_GAME_JP)
    {
        decode_jp(&out, bytes, length, chart);
    }
    else
    {
        decode_us(&out, bytes, length);
    }

    out.text[out.length] = '\0';
    return out.length;
}

char* lom_text_decode(const uint8_t* bytes, size_t size, int game, const LomTextChart* chart)
{
    char* text = malloc(lom_text_decoded_capacity(bytes, size, game));

    if (text && lom_text_decode_into(bytes, size, game, chart, text) == (size_t)-1)
    {
        free(text);
        return NULL;
    }

    return text;
}

const char* lom_text_table_read(const uint8_t* image, size_t size, uint32_t offset, int game, uint32_t count, LomTextSpan* spans)
{
    if ((uint64_t)offset + 2 > size)
    {
        return "text table starts past the end of the overlay";
    }

    const uint32_t first = image[offset] | image[offset + 1] << 8;

    if (first != count * 2 || (uint64_t)offset + first > size)
    {
        return "text table doesn't have the strings it should";
    }

    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t relative = image[offset + i * 2] | image[offset + i * 2 + 1] << 8;
        const uint64_t start = (uint64_t)offset + relative;
        int ended = 0;

        if (relative < first || start >= size)
        {
            return "text table string outside the overlay";
        }

        const size_t length = lom_text_length(image + start, size - (size_t)start, game, &ended);

        if (!ended)
        {
            return "text table string has no end";
        }

        spans[i].offset = (uint32_t)start;
        spans[i].size = (uint32_t)length;
    }

    return NULL;
}

/**
 * @brief Read a little-endian 32-bit number.
 * @param bytes Where it starts.
 * @return The number.
 */
static uint32_t read_u32(const uint8_t* bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

const char* lom_text_resource_table(const uint8_t* image, size_t size, uint32_t resource, uint32_t table_count, uint32_t table, uint32_t* offset)
{
    if ((uint64_t)resource + 4 + 4 * (uint64_t)table_count > size)
    {
        return "text resource runs past the end of the overlay";
    }

    if (read_u32(image + resource) != table_count || table >= table_count)
    {
        return "text resource doesn't have the tables it should";
    }

    const uint64_t start = (uint64_t)resource + read_u32(image + resource + 4 + 4 * table);

    if (start >= size)
    {
        return "text resource table outside the overlay";
    }

    *offset = (uint32_t)start;
    return NULL;
}
