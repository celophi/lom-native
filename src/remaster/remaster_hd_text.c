#include "lom_native_remaster.h"
#include "lom_native_draw.h"
#include "lom_native_text.h"
#include "remaster_internal.h"
#include "remaster_text.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FONT_LATIN "system/font/font_us.psb.m"
#define FONT_FILE "system/font/font_%s.psb.m"
#define TEXT_ASCENT 60
#define DIALOG_BASELINE 42
#define TEXT_BYTES 256
#define LABEL_BYTES 384
#define LINE_COLOUR '\x01'
#define PS1_COLOURS 8
#define PALETTE_X 304
#define PALETTE_Y 511
#define PALETTE_TEXT_Y 508
#define PALETTE_LAST_COLOUR 6
#define PACKED_FIRST 0x14
#define BOLD_FIRST 0x80
#define BOLD_LAST 0xDE
#define BOLD_OFFSET 0x60
#define OPEN_QUOTE 0x201C
#define CLOSE_QUOTE 0x201D
#define SYMBOL_FIRST 0xE0
#define TEXT_CMD_TWO_SPACES 8
#define TEXT_CMD_FOUR_SPACES 10
#define PS1_W 320
#define PS1_H 224
#define HD_W 1440
#define HD_H 1008

static const uint32_t s_symbols[] = {0x25CB, 0xD7, 0x25B3, 0x25A1, 0x2665, 0x266A};

/**
 * @brief The character one of the PS1 font's own symbols is: its button marks, heart and note (GLYPH_CIRCLE on), and
 *        its quotes, the opening one and '"', which it draws as a closing one.
 * @param code The game's single-byte code.
 * @return The character, a Unicode code point, or 0 when it isn't one of them.
 */
static uint32_t ps1_symbol(unsigned code)
{
    if (code == GLYPH_OPEN_QUOTE)
    {
        return OPEN_QUOTE;
    }

    if (code == '"')
    {
        return CLOSE_QUOTE;
    }

    return code >= SYMBOL_FIRST && code < SYMBOL_FIRST + sizeof(s_symbols) / sizeof(s_symbols[0]) ? s_symbols[code - SYMBOL_FIRST] : 0;
}

/**
 * @brief Add a character to UTF-8 being put together.
 * @param c The character, a Unicode code point.
 * @param out The UTF-8.
 * @param at Where it goes, moved past it.
 * @param room Bytes at @p out.
 * @return 0, or -1 when it doesn't fit.
 */
static int put_utf8(uint32_t c, char* out, size_t* at, size_t room)
{
    if (c == 0 || *at + 4 >= room)
    {
        return -1;
    }

    if (c < 0x80)
    {
        out[(*at)++] = (char)c;
    }
    else if (c < 0x800)
    {
        out[(*at)++] = (char)(0xC0 | c >> 6);
        out[(*at)++] = (char)(0x80 | (c & 0x3F));
    }
    else
    {
        out[(*at)++] = (char)(0xE0 | c >> 12);
        out[(*at)++] = (char)(0x80 | ((c >> 6) & 0x3F));
        out[(*at)++] = (char)(0x80 | (c & 0x3F));
    }

    return 0;
}

/**
 * @brief Add a string of plain characters to UTF-8 being put together.
 * @param s The characters.
 * @param out The UTF-8.
 * @param at Where they go, moved past them.
 * @param room Bytes at @p out.
 * @return 0, or -1 when they don't fit.
 */
static int put_ascii(const char* s, char* out, size_t* at, size_t room)
{
    for (; *s; ++s)
    {
        if (put_utf8((unsigned char)*s, out, at, room) != 0)
        {
            return -1;
        }
    }

    return 0;
}

/**
 * @brief Turn the game's text into UTF-8 for the Remaster's fonts: its letters, the bolder capitals and letters names
 *        are written in (0x80 on), the PS1 font's symbols and quotes (ps1_symbol), its extra accented letters, the letter pairs and short words it packs into
 *        one character (0x14 " the", 0x16 "in", and so on), the Remaster's Japanese, Korean and Chinese characters,
 *        spaces, and colour changes, as LINE_COLOUR and a digit (0 the line's own colour, 1 to 8 the PS1's colours).
 * @param text The game's text.
 * @param out Where the UTF-8 goes.
 * @param room Bytes at @p out.
 * @param coloured Set to nonzero when it changes colour.
 * @return 0, or -1 when it has something else (the Japanese disc's own text) or doesn't fit.
 */
static int text_utf8(const unsigned char* text, char* out, size_t room, int* coloured)
{
    static const char* const packed[] = {" the", " you", "in", " to ", "'s ", NULL, NULL, " and ", "is ", " so", " it"};
    size_t at = 0;

    *coloured = 0;

    for (const unsigned char* p = text; *p; ++p)
    {
        uint32_t c = *p;

        if (c == TEXT_COLOR && p[1] < PS1_COLOURS)
        {
            if (at + 2 >= room)
            {
                return -1;
            }

            out[at++] = LINE_COLOUR;
            out[at++] = (char)('1' + *++p);
            *coloured = 1;
            continue;
        }

        if (c == TEXT_DEFAULT_COLOR)
        {
            if (at + 2 >= room)
            {
                return -1;
            }

            out[at++] = LINE_COLOUR;
            out[at++] = '0';
            continue;
        }

        if (c >= TEXT_CMD_TWO_SPACES && c <= TEXT_CMD_FOUR_SPACES)
        {
            for (uint32_t n = 0; n < c - TEXT_CMD_TWO_SPACES + 2; ++n)
            {
                if (put_utf8(' ', out, &at, room) != 0)
                {
                    return -1;
                }
            }

            continue;
        }

        if (c == TEXT_WIDE)
        {
            if (p[1] < LOM_NATIVE_TEXT_WIDE_LEAD || p[2] == 0)
            {
                return -1;
            }

            c = remaster_text_wide_char(((p[1] - LOM_NATIVE_TEXT_WIDE_LEAD) << 7) | (p[2] & 0x7F));
            p += 2;
        }
        else if (c == TEXT_EXTRA)
        {
            if (p[1] == 0)
            {
                return -1;
            }

            c = remaster_text_letter_code(*++p);
        }
        else if (c >= PACKED_FIRST && c < PACKED_FIRST + sizeof(packed) / sizeof(packed[0]) && packed[c - PACKED_FIRST])
        {
            if (put_ascii(packed[c - PACKED_FIRST], out, &at, room) != 0)
            {
                return -1;
            }

            continue;
        }
        else if (ps1_symbol(c))
        {
            c = ps1_symbol(c);
        }
        else if (c >= BOLD_FIRST && c <= BOLD_LAST)
        {
            c -= BOLD_OFFSET;
        }
        else if (c < 0x20 || c > 0x7E)
        {
            return -1;
        }

        if (put_utf8(c, out, &at, room) != 0)
        {
            return -1;
        }
    }

    out[at] = 0;
    return at ? 0 : -1;
}

/**
 * @brief Where a PS1 text colour's fill is in its text palette; its shadow is the next. Each colour has two, after the
 *        two the font's background takes, and the last ones share the palette's last pair.
 * @param colour FIELD_TEXT_COLOR_*, 0 to 7.
 * @return The fill's entry.
 */
static int palette_fill(int colour)
{
    return 2 + 2 * (colour < PALETTE_LAST_COLOUR ? colour : PALETTE_LAST_COLOUR);
}

/**
 * @brief The Remaster's font for the language the game's text is in: its Japanese, Korean or Chinese one, or its own
 *        for English and the European languages.
 * @param file Where the font's file goes.
 * @param room Bytes at @p file.
 */
static void text_font(char* file, size_t room)
{
    const int language = lom_native_remaster_text_in_use();
    const char* font = language > LOM_REMASTER_TEXT_PS1 && language < LOM_REMASTER_TEXT_COUNT ? remaster_text_font(language) : NULL;

    if (font)
    {
        snprintf(file, room, FONT_FILE, font);
    }
    else
    {
        snprintf(file, room, "%s", FONT_LATIN);
    }
}

int lom_remaster_line(int language, const char* utf8, unsigned fill, unsigned shadow, LomRemasterLine* line)
{
    const char* font = remaster_text_font(language);

    if (!utf8 || !*utf8 || !line)
    {
        return -1;
    }

    if (font)
    {
        snprintf(line->file, sizeof(line->file), FONT_FILE, font);
    }
    else
    {
        snprintf(line->file, sizeof(line->file), "%s", FONT_LATIN);
    }

    const int length = snprintf(line->label, sizeof(line->label), "%%%06X%06X|%s", fill & 0xFFFFFF, shadow & 0xFFFFFF, utf8);

    if (length <= 0 || (size_t)length >= sizeof(line->label) || !lom_remaster_picture_ready(line->file, line->label, &line->hd_w, &line->hd_h))
    {
        return -1;
    }

    line->w = (line->hd_w * PS1_W + HD_W / 2) / HD_W;
    line->h = (line->hd_h * PS1_H + HD_H / 2) / HD_H;
    line->ascent = (TEXT_ASCENT * PS1_H + HD_H / 2) / HD_H;
    return line->w > 0 && line->h > 0 ? 0 : -1;
}

/**
 * @note The text goes through lom_native_text_item_name first, as the PS1's does, for the names a save keeps of its
 *       items. A line's picture is its text at the fonts' own size, so its width on
 *       the PS1's screen is a 4.5th of it; it sits on the PS1's baseline.
 *       The PS1's colours come from its text palette as the game last loaded
 *       it, each a fill and a shadow.
 */
int lom_remaster_text_place(void* code, const unsigned char* text, unsigned fill, unsigned shadow, int palette_y, int x, int baseline, int align, int* left,
                            int* width)
{
#if defined(VERSION_JP)
    (void)code;
    (void)text;
    (void)fill;
    (void)shadow;
    (void)palette_y;
    (void)x;
    (void)baseline;
    (void)align;
    (void)left;
    (void)width;
    return 0;
#else
    char utf8[TEXT_BYTES];
    char label[LABEL_BYTES];
    char font[64];
    int coloured = 0;
    int w = 0, h = 0;

    if (!text || text_utf8(lom_native_text_item_name(text), utf8, sizeof(utf8), &coloured) != 0)
    {
        return 0;
    }

    size_t at = (size_t)snprintf(label, sizeof(label), "%%%06X%06X", fill & 0xFFFFFF, shadow & 0xFFFFFF);

    for (int c = 0; coloured && c < PS1_COLOURS && at < sizeof(label); ++c)
    {
        at += (size_t)snprintf(label + at, sizeof(label) - at, "%06X%06X", lom_remaster_vram_colour(PALETTE_X + palette_fill(c), palette_y),
                               lom_remaster_vram_colour(PALETTE_X + palette_fill(c) + 1, palette_y));
    }

    if (at + strlen(utf8) + 2 >= sizeof(label))
    {
        return 0;
    }

    snprintf(label + at, sizeof(label) - at, "|%s", utf8);
    text_font(font, sizeof(font));

    if (!lom_remaster_picture_ready(font, label, &w, &h))
    {
        return 0;
    }

    const int pw = (w * PS1_W + HD_W / 2) / HD_W, ph = (h * PS1_H + HD_H / 2) / HD_H;
    const int x0 = align == LOM_CARDS_ALIGN_RIGHT ? x - pw : align == LOM_CARDS_ALIGN_CENTER ? x - pw / 2 : x;
    const int top = baseline - (TEXT_ASCENT * PS1_H + HD_H / 2) / HD_H;

    if (left)
    {
        *left = x0;
    }

    if (width)
    {
        *width = pw;
    }

    if (!code)
    {
        return 1;
    }

    const int xy[8] = {x0, top, x0 + pw, top, x0, top + ph, x0 + pw, top + ph};
    const int placement = lom_remaster_picture_place(font, label, NULL, xy, -1, -1);

    if (placement < 0)
    {
        return 0;
    }

    lom_remaster_picture_command(code, 4, placement);
    return 1;
#endif
}

/**
 * @brief Write a line of the game's text in the Remaster's fonts in one of the PS1's text styles, its colours from the
 *        PS1's text palette.
 * @param code The sprite's code word, or NULL only to measure it.
 * @param text The game's text.
 * @param colour The PS1's text style, as field_draw_text takes it.
 * @param x Its left, right or middle (@p align).
 * @param baseline Its baseline.
 * @param align LOM_CARDS_ALIGN_*.
 * @param left Set to its left, or NULL.
 * @param width Set to its width, or NULL.
 * @return Nonzero when it's written.
 */
static int styled_text(void* code, const unsigned char* text, int colour, int x, int baseline, int align, int* left, int* width)
{
    const int palette_y = colour >= PS1_COLOURS ? PALETTE_TEXT_Y : PALETTE_Y;
    const int entry = palette_fill(colour & (PS1_COLOURS - 1));

    if (colour < 0 || colour >= PS1_COLOURS * 2)
    {
        return 0;
    }

    return lom_remaster_text_place(code, text, lom_remaster_vram_colour(PALETTE_X + entry, palette_y),
                                   lom_remaster_vram_colour(PALETTE_X + entry + 1, palette_y), palette_y, x, baseline, align, left, width);
}

int lom_remaster_menu_text(void* code, const unsigned char* text, int colour, int x, int baseline, int align, int* left, int* width)
{
    return lom_remaster_menu_hd() && styled_text(code, text, colour, x, baseline, align, left, width);
}

int lom_remaster_screen_text_hd(void)
{
    return lom_remaster_menu_hd() || lom_remaster_gname_layout() || lom_remaster_shop_hd() || lom_remaster_zukan_on();
}

int lom_remaster_screen_text(void* code, const unsigned char* text, int colour, int x, int baseline, int align, int* left, int* width)
{
    return lom_remaster_screen_text_hd() && styled_text(code, text, colour, x, baseline, align, left, width);
}

#define DIALOG_WINDOWS 4
#define DIALOG_LINES 8
#define DIALOG_GLYPHS 128
#define DIALOG_ROWS 12
#define DIALOG_WIDE_SPACE 0x80
#define DIALOG_LABEL_BYTES 320
#define DIALOG_MOVE '\x02'
#define DIALOG_SHADOW 3
#define DIALOG_STEP (HD_W * 2 / PS1_W)

typedef struct
{
    uint32_t c;
    unsigned char colour;
    unsigned short x;
    unsigned short hd;
} DialogGlyph;

typedef struct
{
    DialogGlyph glyphs[DIALOG_GLYPHS];
    int count;
} DialogLine;

static DialogLine s_dialog[DIALOG_WINDOWS][DIALOG_LINES];

/**
 * @brief The character one of FIELD's letter codes is, for the Remaster's fonts: its letters, its symbols and quotes
 *        (ps1_symbol), the bolder capitals names are written in (0x80 on, the first a wide space), and, with the
 *        Remaster's text, the port's extra letters and Japanese, Korean and Chinese characters.
 * @param code The code, as FIELD's text has it.
 * @return The character, a Unicode code point, or 0 for one the fonts can't write (the Japanese disc's own text).
 */
static uint32_t field_char(int code)
{
#if defined(VERSION_JP)
    (void)code;
    return 0;
#else
    if (code > 0 && code < 0x100 && ps1_symbol((unsigned)code))
    {
        return ps1_symbol((unsigned)code);
    }

    if (code >= 0x20 && code <= 0x7E)
    {
        return (uint32_t)code;
    }

    if (code >= DIALOG_WIDE_SPACE && code <= BOLD_LAST)
    {
        return (uint32_t)(code - BOLD_OFFSET);
    }

    if (!lom_native_text_in_use())
    {
        return 0;
    }

    if (code >= LOM_NATIVE_TEXT_WIDE_BASE)
    {
        return remaster_text_wide_char(code - LOM_NATIVE_TEXT_WIDE_BASE);
    }

    return code >= 0x100 && code < 0x200 ? remaster_text_letter_code(code - 0x100) : 0;
#endif
}

/**
 * @brief Find the line kept for one of a window's lines.
 * @param window The window's slot.
 * @param line Which of its lines.
 * @return The line, or NULL for one that isn't kept.
 */
static DialogLine* dialog_line(int window, int line)
{
    return window >= 0 && window < DIALOG_WINDOWS && line >= 0 && line < DIALOG_LINES ? &s_dialog[window][line] : NULL;
}

/**
 * @brief Put together the label of a window's line, as the Remaster's fonts write it: the colours of the window's
 *        palette it uses, then its letters, each word moved to where the game put it so the line keeps the game's
 *        spacing between words and the font's own inside them, then a move that makes its picture a whole number of
 *        DIALOG_STEPs wide, two of the PS1's pixels, so it's drawn at exactly a 4.5th however long it gets as it's
 *        typed and the letters already there don't shift.
 * @param line The line.
 * @param clut The window's text palette, as a primitive has it.
 * @param label Where it goes.
 * @param room Bytes at @p label.
 * @return 0, or -1 when the line has nothing to write, something the fonts can't, or doesn't fit.
 */
static int dialog_label(const DialogLine* line, int clut, char* label, size_t room)
{
    const int palette_x = (clut & 0x3F) << 4, palette_y = (clut >> 6) & 0x1FF;
    int colours = 0, letters = 0, colour = 0, word_start = 1, pen = 0, written;
    size_t at;

    for (int i = 0; i < line->count; ++i)
    {
        if (line->glyphs[i].c == 0)
        {
            return -1;
        }

        if (line->glyphs[i].c != ' ')
        {
            const int k = line->glyphs[i].colour < PALETTE_LAST_COLOUR ? line->glyphs[i].colour : PALETTE_LAST_COLOUR;
            colours = k + 1 > colours ? k + 1 : colours;
            ++letters;
        }
    }

    if (letters == 0)
    {
        return -1;
    }

    at = (size_t)snprintf(label, room, "%%");

    for (int k = 0; k < colours && at < room; ++k)
    {
        at += (size_t)snprintf(label + at, room - at, "%06X%06X", lom_remaster_vram_colour(palette_x + palette_fill(k), palette_y),
                               lom_remaster_vram_colour(palette_x + palette_fill(k) + 1, palette_y));
    }

    if (at + 1 >= room)
    {
        return -1;
    }

    label[at++] = '|';

    for (int i = 0; i < line->count; ++i)
    {
        const DialogGlyph* glyph = &line->glyphs[i];
        const int k = glyph->colour < PALETTE_LAST_COLOUR ? glyph->colour : PALETTE_LAST_COLOUR;

        if (glyph->c == ' ')
        {
            word_start = 1;
            continue;
        }

        if (word_start && (glyph->x != 0 || i != 0))
        {
            pen = glyph->x * HD_W / PS1_W;
            written = snprintf(label + at, room - at, "%c%d;", DIALOG_MOVE, pen);

            if (written <= 0 || at + (size_t)written >= room)
            {
                return -1;
            }

            at += (size_t)written;
        }

        pen += glyph->hd;

        word_start = 0;

        if (k != colour)
        {
            if (at + 2 >= room)
            {
                return -1;
            }

            label[at++] = LINE_COLOUR;
            label[at++] = (char)('0' + k);
            colour = k;
        }

        if (put_utf8(glyph->c, label, &at, room) != 0)
        {
            return -1;
        }
    }

    written = snprintf(label + at, room - at, "%c%d;", DIALOG_MOVE, (pen + DIALOG_SHADOW + DIALOG_STEP - 1) / DIALOG_STEP * DIALOG_STEP - DIALOG_SHADOW);
    return written > 0 && at + (size_t)written < room ? 0 : -1;
}

/**
 * @brief Where a line's next letter starts in the Remaster's font, in half its pixels: its last word's start, where the
 *        game put it, then that word's letters at the font's widths. A letter starting a word, or one the game put
 *        somewhere else, starts where the game put it.
 * @param line The line, or NULL.
 * @param x Where the game puts the next letter, in the PS1's pixels.
 * @return Where it starts.
 */
static int dialog_pen(const DialogLine* line, int x)
{
    const int at = x * HD_W * 2 / PS1_W;
    int last = line ? line->count - 1 : -1, pen = 0;

    while (last >= 0 && line->glyphs[last].x >= x)
    {
        --last;
    }

    if (last < 0 || line->glyphs[last].c == ' ')
    {
        return at;
    }

    int first = last;

    while (first > 0 && line->glyphs[first - 1].c != ' ')
    {
        --first;
    }

    for (int i = first; i <= last; ++i)
    {
        pen += line->glyphs[i].hd * 2;
    }

    pen += line->glyphs[first].x * HD_W * 2 / PS1_W;
    return pen > at + HD_W * 2 * 2 / PS1_W || pen < at - HD_W * 2 * 2 / PS1_W ? at : pen;
}

/**
 * @note With the window's line and where the letter goes, its width is where it ends in the font, rounded, less where
 *       it starts, so the game's lines keep up with the font's along the whole line, never more than half a pixel out.
 *       Without them (the game looking ahead along a word), it's the font's width, rounded.
 */
int lom_remaster_text_window_advance(int window, int line, int x, int code, int width)
{
    const uint32_t c = field_char(code);
    char font[64];

    if (window < 0 || window >= DIALOG_WINDOWS || c == 0 || code == DIALOG_WIDE_SPACE || !lom_remaster_dialog_ready())
    {
        return width;
    }

    text_font(font, sizeof(font));
    const int hd = lom_remaster_font_width(font, c);

    if (hd <= 0)
    {
        return width;
    }

    const DialogLine* kept = x >= 0 ? dialog_line(window, line) : NULL;
    const int start = kept ? dialog_pen(kept, x) : 0, from = kept ? x : 0;
    const int advance = ((start + hd * 2) * PS1_W + HD_W) / (HD_W * 2) - from;
    return advance > 0 ? advance : 1;
}

void lom_remaster_text_window_glyph(int window, int line, int x, int code, int colour)
{
    DialogLine* kept = dialog_line(window, line);

    if (!kept || x < 0)
    {
        return;
    }

    while (kept->count > 0 && kept->glyphs[kept->count - 1].x >= x)
    {
        --kept->count;
    }

    if (kept->count == DIALOG_GLYPHS)
    {
        kept->glyphs[DIALOG_GLYPHS - 1].c = 0;
        return;
    }

    const uint32_t c = field_char(code);
    char font[64];
    text_font(font, sizeof(font));
    kept->glyphs[kept->count].c = c;
    kept->glyphs[kept->count].colour = (unsigned char)(colour & 7);
    kept->glyphs[kept->count].x = (unsigned short)x;
    kept->glyphs[kept->count].hd = (unsigned short)(c ? lom_remaster_font_width(font, c) : 0);
    ++kept->count;
}

void lom_remaster_text_window_clear(int window)
{
    if (window >= 0 && window < DIALOG_WINDOWS)
    {
        memset(s_dialog[window], 0, sizeof(s_dialog[window]));
    }
}

void lom_remaster_text_window_scroll(int window)
{
    if (window >= 0 && window < DIALOG_WINDOWS)
    {
        memmove(&s_dialog[window][0], &s_dialog[window][1], sizeof(s_dialog[window][0]) * (DIALOG_LINES - 1));
        memset(&s_dialog[window][DIALOG_LINES - 1], 0, sizeof(s_dialog[window][0]));
    }
}

/**
 * @note A line's picture is its letters at the fonts' own size, so it's a 4.5th of that on the PS1's screen, scaled
 *       again when @p area is (a window opening or closing). It starts above the line, by the room the picture leaves
 *       over the fonts' capitals for their accents, which puts the fonts' baseline where the PS1 font's is. Only a line
 *       scrolling out of the window (@p clip_top below the line's top) is cut, at @p clip_top. A line the fonts can't
 *       write keeps the PS1's lettering.
 */
void lom_remaster_text_window_line(void* code, int words, int stride, int count, int window, int line, int clut, const int area[4], int span, int clip_top)
{
    const DialogLine* kept = dialog_line(window, line);
    char label[DIALOG_LABEL_BYTES];
    char font[64];
    int w = 0, h = 0;

    if (!code || count <= 0 || !kept || !area || span <= 0 || area[2] <= 0 || area[3] <= 0 || !lom_remaster_dialog_ready() ||
        dialog_label(kept, clut, label, sizeof(label)) != 0)
    {
        return;
    }

    text_font(font, sizeof(font));

    if (!lom_remaster_picture_ready(font, label, &w, &h))
    {
        return;
    }

    const int room =
        (int)(((long long)(TEXT_ASCENT - DIALOG_BASELINE) * PS1_H * area[3] + (long long)HD_H * DIALOG_ROWS / 2) / ((long long)HD_H * DIALOG_ROWS));
    const int x0 = area[0], y0 = area[1] - room;
    const int x1 = x0 + (int)(((long long)w * PS1_W * area[2] + (long long)HD_W * span / 2) / ((long long)HD_W * span));
    const int y1 = y0 + (int)(((long long)h * PS1_H * area[3] + (long long)HD_H * DIALOG_ROWS / 2) / ((long long)HD_H * DIALOG_ROWS));
    const int clip = area[1] < clip_top ? clip_top : y0;
    int part[4] = {0, 0, w, h};
    int top = y0, placement = -1;

    if (top < clip)
    {
        const int cut = (int)(((long long)(clip - top) * HD_H * DIALOG_ROWS + (long long)PS1_H * area[3] / 2) / ((long long)PS1_H * area[3]));
        part[1] = cut;
        part[3] = h - cut;
        top = clip;
    }

    if (part[3] > 0 && y1 > top)
    {
        const int xy[8] = {x0, top, x1, top, x0, y1, x1, y1};

        if ((placement = lom_remaster_picture_place(font, label, part, xy, -1, -1)) < 0)
        {
            return;
        }

        lom_remaster_picture_style(placement, 0x808080, 0);
    }

    for (int i = 0; i < count; ++i)
    {
        lom_remaster_picture_command((unsigned char*)code + (size_t)i * (size_t)stride, words, i == 0 ? placement : -1);
    }
}
