#include "lom_native_remaster.h"
#include "lom_native_text.h"
#include "remaster_text.h"
#include "lom_native_cd.h"
#include "common/memory_map.h"
#include "common/saved_game.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Find the PS1 text code for one of the Remaster's marks, like ▲ to wait
 *        and clear.
 * @param c The mark, as a Unicode code point.
 * @return Its TEXT_* code, or -1 when it isn't a mark.
 */
static int mark_code(uint32_t c)
{
    switch (c)
    {
    case 0x25B2:
        return TEXT_WAIT_CLEAR;
    case 0x25BD:
        return TEXT_WAIT_NEWLINE;
    case 0x2605:
        return TEXT_SHORT_DELAY;
    case 0x25A0:
        return TEXT_CLEAR;
    case 0x25C6:
        return TEXT_FINISH;
    case 0x25CE:
        return TEXT_CHOICE;
    case 0x2200:
        return TEXT_INDENT;
    case 0x25CF:
        return TEXT_WAIT;
    case 0x2193:
        return TEXT_NEWLINE;
    default:
        return -1;
    }
}

/**
 * @brief Check whether a mark ends a line or a box of text.
 * @param c The character, as a Unicode code point.
 * @return 1 when it does.
 */
static int is_break(uint32_t c)
{
    return c == 0x25BC || c == 0x25B2 || c == 0x25BD || c == 0x25C6 || c == 0x25A0 || c == 0x2193;
}

typedef struct
{
    unsigned char* out;
    int n, room;
    int language;
    int full;
} Output;

/**
 * @brief Write one byte of PS1 text, leaving room for its end code.
 * @param o The output.
 * @param byte The byte.
 * @return 0, or -1 when there's no room.
 */
static int put(Output* o, int byte)
{
    if (o->n + 2 > o->room)
    {
        o->full = 1;
        return -1;
    }

    o->out[o->n++] = (unsigned char)byte;
    return 0;
}

/**
 * @brief Write a string of plain ASCII as PS1 text.
 * @param o The output.
 * @param text The string.
 * @return 0, or -1 when there's no room.
 */
static int put_text(Output* o, const char* text)
{
    for (; *text; ++text)
    {
        if (put(o, (unsigned char)*text))
        {
            return -1;
        }
    }

    return 0;
}

/**
 * @brief Write a character as PS1 text: as itself, as a CJK glyph, as one of
 *        the PS1 font's symbols, spelled out ("..." for …), or as an extra
 *        letter.
 * @param o The output.
 * @param c The character, as a Unicode code point.
 * @return 0, or -1 when the PS1 can't show it or there's no room.
 */
static int put_char(Output* o, uint32_t c)
{
    static const struct
    {
        uint32_t code_point;
        int glyph;
    } glyphs[] = {{0x201C, GLYPH_OPEN_QUOTE},
                  {0x201E, GLYPH_OPEN_QUOTE},
                  {0x201D, '"'},
                  {0x2018, '\''},
                  {0x2019, '\''},
                  {0x266A, GLYPH_NOTE},
                  {0x25CB, GLYPH_CIRCLE},
                  {0xD7, GLYPH_CROSS},
                  {0x25B3, GLYPH_TRIANGLE},
                  {0x25A1, GLYPH_SQUARE},
                  {0x2665, GLYPH_HEART},
                  {0x2013, '-'},
                  {0x2010, '-'},
                  {'_', ' '}};

    if (c >= 32 && c < 127 && c != '{' && c != '}' && c != '_')
    {
        return put(o, (int)c);
    }

    if (remaster_text_font(o->language) && c != '_')
    {
        const int code = remaster_text_wide_code(c);

        if (code >= 0)
        {
            const int index = code - LOM_NATIVE_TEXT_WIDE_BASE;
            return put(o, TEXT_WIDE) || put(o, LOM_NATIVE_TEXT_WIDE_LEAD + (index >> 7)) || put(o, 0x80 | (index & 0x7F));
        }
    }

    for (size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i)
    {
        if (glyphs[i].code_point == c)
        {
            return put(o, glyphs[i].glyph);
        }
    }

    if (c == 0x2014)
    {
        return put_text(o, "--");
    }

    if (c == 0x2026)
    {
        return put_text(o, "...");
    }

    if (c == 0xA9)
    {
        return put_text(o, "(c)");
    }

    if (c >= 0xFF01 && c <= 0xFF5E)
    {
        return put_char(o, c - 0xFEE0);
    }

    if (c == 0x3000)
    {
        return put(o, ' ');
    }

    const int letter = remaster_text_letter_index(c);

    if (letter >= 0)
    {
        return put(o, TEXT_EXTRA) || put(o, letter);
    }

    return -1;
}

static const struct
{
    const char* tag;
    int glyph;
    const char* text;
} s_buttons[] = {{"<btn_decide>", GLYPH_CROSS, NULL},
                 {"<btn_attack>", GLYPH_CROSS, NULL},
                 {"<btn_cancel>", GLYPH_CIRCLE, NULL},
                 {"<btn_artifact>", GLYPH_TRIANGLE, NULL},
                 {"<btn_menu>", 0, "START"},
                 {"<btn_pause>", 0, "START"},
                 {"<btn_help>", 0, "START"},
                 {"<btn_l1>", 0, "L1"},
                 {"<btn_l2>", 0, "L2"},
                 {"<btn_r1>", 0, "R1"},
                 {"<btn_r2>", 0, "R2"},
                 {"<btn_p_attack>", GLYPH_SQUARE, NULL},
                 {"<btn_skill_1>", 0, "L1"},
                 {"<btn_skill_2>", 0, "L2"},
                 {"<btn_skill_3>", 0, "R1"},
                 {"<btn_skill_4>", 0, "R2"}};

/**
 * @brief Write one of the two words in a tag that picks between them: the
 *        hero's gender (<MFN_his/her>) or a plural (<SP1_one/many>), which
 *        always takes the second.
 * @param o The output.
 * @param s The tag, from its <.
 * @param length How many bytes it takes.
 * @param plural Whether it's a plural.
 * @return 0, or -1 when it has no slash or there's no room.
 */
static int put_word_choice(Output* o, const char* s, int length, int plural)
{
    const char* end = s + length - 1;
    const char* slash = memchr(s, '/', (size_t)length);

    if (!slash)
    {
        return -1;
    }

    const int second = plural || (g_saved_game.layout.words[SAVED_GAME_WORD_MODE_FLAGS] & 1);
    const char* word = second ? slash + 1 : s + 5;
    const char* word_end = second ? end : slash;

    for (const char* p = word; p < word_end;)
    {
        int bytes;
        const uint32_t c = remaster_text_next_char(p, &bytes);

        if (put_char(o, c))
        {
            return -1;
        }

        p += bytes;
    }

    return 0;
}

/**
 * @brief Write one of the Remaster's tags as PS1 text: colors, spaces, button
 *        names, the words that change with the hero's gender or a number, and
 *        <ps1_XX>, one byte of PS1 text as it is, in hex.
 * @param o The output.
 * @param s The tag, from its <.
 * @return How many bytes of @p s the tag takes, or -1 when it's one the PS1
 *        can't show or there's no room.
 */
static int put_tag(Output* o, const char* s)
{
    int number, used = 0;
    const char* end = strchr(s, '>');

    if (!end)
    {
        return -1;
    }

    const int length = (int)(end - s) + 1;

    if (remaster_text_starts(s, "<WIDE"))
    {
        return length;
    }

    if (remaster_text_starts(s, "<color_clear>"))
    {
        return put(o, TEXT_DEFAULT_COLOR) ? -1 : length;
    }

    if (sscanf(s, "<color_%d>%n", &number, &used) == 1 && used == length)
    {
        return put(o, TEXT_COLOR) || put(o, number) ? -1 : length;
    }

    if (sscanf(s, "<SPACE_H_%d>%n", &number, &used) == 1 && used == length)
    {
        if (number == 3)
        {
            return put(o, TEXT_INDENT) ? -1 : length;
        }

        return put(o, TEXT_SPACES) || put(o, number) ? -1 : length;
    }

    if (sscanf(s, "<SPACE_Z_%d>%n", &number, &used) == 1 && used == length && number > 0 && number < 100)
    {
        return put(o, TEXT_SPACES) || put(o, number * 2) ? -1 : length;
    }

    unsigned byte;

    if (length == 8 && sscanf(s, "<ps1_%2x>%n", &byte, &used) == 1 && used == length)
    {
        return put(o, (int)byte) ? -1 : length;
    }

    for (size_t i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); ++i)
    {
        if (remaster_text_starts(s, s_buttons[i].tag))
        {
            return (s_buttons[i].text ? put_text(o, s_buttons[i].text) : put(o, s_buttons[i].glyph)) ? -1 : length;
        }
    }

    const int gender = remaster_text_starts(s, "<MFN_"), plural = remaster_text_starts(s, "<SP") && s[3] >= '0' && s[3] <= '9' && s[4] == '_';

    if (gender || plural)
    {
        return put_word_choice(o, s, length, plural) ? -1 : length;
    }

    return -1;
}

const char* remaster_text_one_platform(const char* s, char* out, size_t room)
{
    static const char* const tags[] = {"[ps4]", "[switch]", "[pc]"};

    if (!strstr(s, "[ps4]") && !strstr(s, "[switch]") && !strstr(s, "[pc]"))
    {
        return s;
    }

    size_t n = 0;

    for (const char* p = s; *p;)
    {
        int tag = -1;

        for (int k = 0; k < 3 && tag < 0; ++k)
        {
            tag = remaster_text_starts(p, tags[k]) ? k : -1;
        }

        const char* from = p;
        const char* to = p + 1;

        if (tag >= 0)
        {
            const char* text = p + strlen(tags[tag]);
            const char* next = NULL;

            for (int k = 0; k < 3; ++k)
            {
                const char* found = strstr(text, tags[k]);
                next = found && (!next || found < next) ? found : next;
            }

            const char* line = strchr(text, '\n');
            to = next && (!line || next <= line + 1) ? next : line ? line + 1 : text + strlen(text);
            from = tag == 0 ? text : to;
        }

        if (n + (size_t)(to - from) + 1 > room)
        {
            return NULL;
        }

        memcpy(out + n, from, (size_t)(to - from));
        n += (size_t)(to - from);
        p = to;
    }

    out[n] = 0;
    return out;
}

/**
 * @brief Write one of the Remaster's 【】 fields as PS1 text: the names, the
 *        hero, the person spoken to, the weekday, and a number.
 * @param o The output.
 * @param s The field, from its 【.
 * @return How many bytes of @p s the field takes, or -1 when it's one the PS1
 *         can't show or there's no room.
 */
static int put_field(Output* o, const char* s)
{
    static const struct
    {
        const char* field;
        int macro;
    } fields[] = {{"【名前０】", 0}, {"【名前１】", 1},  {"【名前２】", 2},  {"【名前３】", 3}, {"【名前４】", 4},
                  {"【名字０】", 0}, {"【主人公】", 15}, {"【ＮＰＣ】", 14}, {"【曜日】", 12}};

    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i)
    {
        if (remaster_text_starts(s, fields[i].field))
        {
            return put(o, TEXT_MACRO) || put(o, fields[i].macro) ? -1 : (int)strlen(fields[i].field);
        }
    }

    if (remaster_text_starts(s, "【数字】"))
    {
        return put(o, TEXT_INLINE) ? -1 : (int)strlen("【数字】");
    }

    return -1;
}

/**
 * @brief Write a run of line breaks as one PS1 newline, or as nothing when a
 *        mark on either side already ends the line.
 * @param o The output.
 * @param s The first line break; moved past the run.
 * @param last The last character written; set to the newline when this writes one.
 * @return 0, or -1 when there's no room.
 */
static int put_line_break(Output* o, const char** s, uint32_t* last)
{
    const char* ahead = *s;

    while (*ahead == '\n')
    {
        ++ahead;
    }

    int ahead_bytes;
    const uint32_t following = *ahead ? remaster_text_next_char(ahead, &ahead_bytes) : 0x25BC;

    if (!is_break(*last) && !is_break(following))
    {
        if (put(o, TEXT_NEWLINE))
        {
            return -1;
        }

        *last = '\n';
    }

    *s = ahead;
    return 0;
}

/**
 * @brief In Japanese text, find the PS1 button a ○, × or △ stands for: one
 *        followed by ボタン, or after はい or いいえ in a choice. The Remaster's
 *        marks follow its own layout, so ○ is the PS1's ×, and so on.
 * @param language The text's language, LOM_REMASTER_TEXT_* or LOM_NATIVE_TEXT_PACK.
 * @param begin The start of the text.
 * @param s The mark.
 * @param c The mark, as a Unicode code point.
 * @param bytes How many bytes the mark takes.
 * @return The PS1 glyph, or -1 when the mark isn't a button here.
 */
static int japanese_button(int language, const char* begin, const char* s, uint32_t c, int bytes)
{
    if (language != LOM_REMASTER_TEXT_JAPANESE || (c != 0x25CB && c != 0xD7 && c != 0x25B3))
    {
        return -1;
    }

    if (!remaster_text_starts(s + bytes, "ボタン") && !(s - begin >= 6 && memcmp(s - 6, "はい", 6) == 0) &&
        !(s - begin >= 9 && memcmp(s - 9, "いいえ", 9) == 0))
    {
        return -1;
    }

    return c == 0x25CB ? GLYPH_CROSS : c == 0xD7 ? GLYPH_CIRCLE : GLYPH_SQUARE;
}

/**
 * @brief Write the markup at one point of the Remaster's text as PS1 text: a
 *        tag, a delay (☆ and a digit), a 【】 field, a button in Japanese, an
 *        indent, one of the marks, or a character.
 * @param o The output.
 * @param begin The start of the text, for a button after はい or いいえ.
 * @param s Where in it.
 * @param c The character there, as a Unicode code point.
 * @param bytes How many bytes that character takes.
 * @param last Set to what the line-break rule should see as written last.
 * @return How many bytes of @p s it took, or -1 when the PS1 can't show it or
 *         there's no room.
 */
static int put_markup(Output* o, const char* begin, const char* s, uint32_t c, int bytes, uint32_t* last)
{
    *last = c;

    if (c == '<')
    {
        return put_tag(o, s);
    }

    if (c == 0x2606)
    {
        return s[3] < '1' || s[3] > '9' || put(o, TEXT_DELAY) || put(o, (s[3] - '0') * 25) ? -1 : 4;
    }

    if (remaster_text_starts(s, "【"))
    {
        *last = '?';
        return put_field(o, s);
    }

    const int button = japanese_button(o->language, begin, s, c, bytes);

    if (button >= 0)
    {
        return put(o, button) ? -1 : bytes;
    }

    if (c == '~' && remaster_text_starts(s + 1, "◎"))
    {
        return put(o, TEXT_INDENT) ? -1 : 1;
    }

    const int code = mark_code(c);
    return (code >= 0 ? put(o, code) : put_char(o, c)) ? -1 : bytes;
}

/**
 * @brief Turn a string of the Remaster's markup into the PS1's text codes, as a language reads it.
 * @param s The string, in UTF-8.
 * @param language LOM_REMASTER_TEXT_* or LOM_NATIVE_TEXT_PACK: its CJK font, if it has one, and its buttons.
 * @param out Where to write the PS1 text.
 * @param room Bytes at @p out.
 * @param stopped Set, when it can't be turned, to the character, tag or name in the string it can't show, or to NULL
 *        when it doesn't fit; NULL for neither.
 * @return The PS1 text's length in bytes, or -1 when it has something the PS1 can't show or doesn't fit.
 */
static int convert(const char* s, int language, unsigned char* out, int room, const char** stopped)
{
    char platform[MAX_STRING_BYTES * 2];
    Output o = {out, 0, room, language, 0};
    const char* unused;

    stopped = stopped ? stopped : &unused;
    *stopped = NULL;

    if (!(s = remaster_text_one_platform(s, platform, sizeof(platform))))
    {
        return -1;
    }

    const char* const begin = s;
    uint32_t last = 0;
    int finished = 0;

    while (*s)
    {
        int bytes;
        const uint32_t c = remaster_text_next_char(s, &bytes);

        if (c == 0x25BC)
        {
            break;
        }

        if (c == '\n')
        {
            const int before = o.n;

            if (put_line_break(&o, &s, &last))
            {
                return -1;
            }

            finished = finished && o.n == before;
            continue;
        }

        const int start = o.n;
        const int used = put_markup(&o, begin, s, c, bytes, &last);

        if (used < 0)
        {
            *stopped = o.full ? NULL : s;
            return -1;
        }

        if (o.n != start)
        {
            finished = o.n == start + 1 && out[start] == TEXT_FINISH;
        }

        s += used;
    }

    if (!finished && put(&o, TEXT_END))
    {
        return -1;
    }

    return o.n;
}

int remaster_text_convert(const char* s, unsigned char* out, int room)
{
    return convert(s, remaster_text_language, out, room, NULL);
}

/**
 * @brief Copy a tag or name out of a string, up to the mark that ends it, to say it in a sentence.
 * @param s Where it starts.
 * @param end The mark that ends it, like ">".
 * @param out Where to write it.
 * @param room Bytes at @p out.
 * @return @p out.
 */
static const char* piece(const char* s, const char* end, char* out, size_t room)
{
    const char* found = strstr(s, end);
    size_t length = found ? (size_t)(found - s) + strlen(end) : strlen(s);

    if (length >= room)
    {
        length = room - 1;
    }

    while (length > 0 && (s[length] & 0xC0) == 0x80)
    {
        --length;
    }

    memcpy(out, s, length);
    out[length] = 0;
    return out;
}

const char* remaster_text_convert_why(const char* s, int room, char* why, size_t why_room)
{
    static unsigned char out[MAX_STRING_BYTES * 2];
    const char* stopped = NULL;
    char what[48];
    int bytes = 0;

    if (room > (int)sizeof(out))
    {
        room = (int)sizeof(out);
    }

    if (convert(s, remaster_text_language, out, room, &stopped) >= 0)
    {
        return NULL;
    }

    const uint32_t c = stopped ? remaster_text_next_char(stopped, &bytes) : 0;

    if (!stopped)
    {
        snprintf(why, why_room, "it's too long: the game has room for %d bytes of its text here", room - 1);
    }
    else if (c == '<')
    {
        snprintf(why, why_room, "the game can't show the tag %s", piece(stopped, ">", what, sizeof(what)));
    }
    else if (remaster_text_starts(stopped, "【"))
    {
        snprintf(why, why_room, "the game has no name for %s", piece(stopped, "】", what, sizeof(what)));
    }
    else if (c == 0x2606)
    {
        snprintf(why, why_room, "☆ has to have a digit from 1 to 9 after it");
    }
    else if (c == '{' || c == '}')
    {
        snprintf(why, why_room, "write “%c” as <ps1_%02X>", (char)c, (unsigned)c);
    }
    else if (c < 32)
    {
        snprintf(why, why_room, "the game can't show the control character U+%04X", (unsigned)c);
    }
    else
    {
        snprintf(why, why_room, "the game can't draw “%.*s” (U+%04X)", bytes, stopped, (unsigned)c);
    }

    return why;
}

typedef struct
{
    char* out;
    size_t n, room;
    int broken;
} Markup;

/**
 * @brief Write some markup.
 * @param m The markup.
 * @param text What to write.
 * @param broken Whether it ends a line, as the marks ▼▲▽◆■↓ do.
 */
static void markup_put(Markup* m, const char* text, int broken)
{
    const size_t length = strlen(text);

    if (m->n + length < m->room)
    {
        memcpy(m->out + m->n, text, length + 1);
    }

    m->n += length;
    m->broken = broken;
}

/**
 * @brief Write one byte of PS1 text as it is, as <ps1_XX>.
 * @param m The markup.
 * @param byte The byte.
 */
static void markup_raw(Markup* m, unsigned byte)
{
    char tag[16];
    snprintf(tag, sizeof(tag), "<ps1_%02X>", byte & 0xFF);
    markup_put(m, tag, 0);
}

/**
 * @brief Write a code point as UTF-8.
 * @param m The markup.
 * @param c The code point, below 0x10000.
 */
static void markup_char(Markup* m, uint32_t c)
{
    char text[4] = {0};

    if (c < 0x80)
    {
        text[0] = (char)c;
    }
    else if (c < 0x800)
    {
        text[0] = (char)(0xC0 | c >> 6);
        text[1] = (char)(0x80 | (c & 0x3F));
    }
    else
    {
        text[0] = (char)(0xE0 | c >> 12);
        text[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        text[2] = (char)(0x80 | (c & 0x3F));
    }

    markup_put(m, text, 0);
}

/**
 * @brief Check whether a PS1 code ends a line where it is, so a newline before it has to be written as ↓.
 * @param code The code, or TEXT_END at the end of the text.
 * @return 1 when it does.
 */
static int ends_line(unsigned code)
{
    return code == TEXT_END || code == TEXT_NEWLINE || code == TEXT_WAIT_NEWLINE || code == TEXT_WAIT_CLEAR || code == TEXT_CLEAR || code == TEXT_FINISH;
}

/**
 * @brief Write one of the PS1's codes, with its arguments, as the Remaster's markup: a mark, a tag or a 【】 field.
 * @param m The markup.
 * @param s The code.
 * @param end Where the text ends.
 * @return How many bytes of PS1 text it took, or 0 when it has no markup of its own.
 */
static int markup_code(Markup* m, const unsigned char* s, const unsigned char* end)
{
    static const char* const marks[] = {NULL, NULL, "▽", "▲", "■", "●", "◆", "◎"};
    static const char* const names[] = {"【名前０】", "【名前１】", "【名前２】", "【名前３】", "【名前４】"};
    char tag[32];
    const unsigned code = s[0];
    const unsigned argument = s + 1 < end ? s[1] : 0;
    const int has_argument = s + 1 < end;

    if (code < sizeof(marks) / sizeof(marks[0]) && marks[code])
    {
        markup_put(m, marks[code], code != TEXT_WAIT && code != TEXT_CHOICE);

        if (m->broken && s + 1 < end)
        {
            markup_put(m, "\n", 1);
        }

        return 1;
    }

    switch (code)
    {
    case TEXT_SHORT_DELAY:
        markup_put(m, "★", 0);
        return 1;
    case TEXT_INDENT:
        markup_put(m, "∀", 0);
        return 1;
    case TEXT_INLINE:
        markup_put(m, "【数字】", 0);
        return 1;
    case TEXT_DEFAULT_COLOR:
        markup_put(m, "<color_clear>", 0);
        return 1;
    case TEXT_COLOR:
        if (!has_argument)
        {
            return 0;
        }

        snprintf(tag, sizeof(tag), "<color_%u>", argument);
        markup_put(m, tag, 0);
        return 2;
    case TEXT_SPACES:
        if (!has_argument || argument == 3)
        {
            return 0;
        }

        snprintf(tag, sizeof(tag), "<SPACE_H_%u>", argument);
        markup_put(m, tag, 0);
        return 2;
    case TEXT_DELAY:
        if (!has_argument || argument % 25 || argument < 25 || argument > 225)
        {
            return 0;
        }

        snprintf(tag, sizeof(tag), "☆%u", argument / 25);
        markup_put(m, tag, 0);
        return 2;
    case TEXT_MACRO:
        if (!has_argument || (argument > 4 && argument != 12 && argument != 14 && argument != 15))
        {
            return 0;
        }

        markup_put(m, argument <= 4 ? names[argument] : argument == 12 ? "【曜日】" : argument == 14 ? "【ＮＰＣ】" : "【主人公】", 0);
        return 2;
    case TEXT_EXTRA:
    {
        const uint32_t c = has_argument ? remaster_text_letter_code((int)argument) : 0;

        if (!c || remaster_text_letter_index(c) != (int)argument)
        {
            return 0;
        }

        markup_char(m, c);
        return 2;
    }
    default:
        return 0;
    }
}

/**
 * @brief Write one character of PS1 text as the Remaster's markup, or as <ps1_XX> when it would read as markup.
 * @param m The markup.
 * @param s The character.
 * @param end Where the text ends.
 * @return 1, or 0 when it isn't a character the markup has.
 */
static int markup_glyph(Markup* m, const unsigned char* s, const unsigned char* end)
{
    static const uint32_t symbols[] = {0x25CB, 0xD7, 0x25B3, 0x25A1, 0x2665, 0x266A};
    static const char* const platforms[] = {"[ps4]", "[switch]", "[pc]"};
    const unsigned c = s[0];

    if (c == GLYPH_OPEN_QUOTE)
    {
        markup_char(m, 0x201C);
        return 1;
    }

    if (c >= GLYPH_CIRCLE && c <= GLYPH_NOTE)
    {
        markup_char(m, symbols[c - GLYPH_CIRCLE]);
        return 1;
    }

    if (c < 32 || c > 126 || c == '{' || c == '}' || c == '_' || c == '<' || (c == '~' && s + 1 < end && s[1] == TEXT_CHOICE))
    {
        return 0;
    }

    for (size_t k = 0; c == '[' && k < sizeof(platforms) / sizeof(platforms[0]); ++k)
    {
        const size_t length = strlen(platforms[k]);

        if ((size_t)(end - s) >= length && memcmp(s, platforms[k], length) == 0)
        {
            return 0;
        }
    }

    markup_char(m, c);
    return 1;
}

/**
 * @brief Write PS1 text as the Remaster's markup, as close as it can be read, every code that has no markup of its own
 *        as <ps1_XX>; or, with @p raw, all of it that way.
 * @param m The markup, empty.
 * @param s The text.
 * @param length Its length, up to and including its end code.
 * @param raw Whether to write every byte as <ps1_XX>.
 */
static void write_markup(Markup* m, const unsigned char* s, int length, int raw)
{
    const unsigned char* end = s + length;

    if (length > 0 && end[-1] == TEXT_END)
    {
        --end;
    }

    for (const unsigned char* p = s; p < end;)
    {
        int used = 0;

        if (raw)
        {
            markup_raw(m, *p++);
            continue;
        }

        if (*p == TEXT_NEWLINE)
        {
            const unsigned next = p + 1 < end ? p[1] : TEXT_END;
            const int arrow = m->broken || ends_line(next);
            markup_put(m, arrow ? "↓" : "\n", arrow);

            if (arrow && p + 1 < end)
            {
                markup_put(m, "\n", 1);
            }

            ++p;
            continue;
        }

        used = markup_code(m, p, end);

        if (!used)
        {
            used = markup_glyph(m, p, end);
        }

        if (!used)
        {
            const int arguments = remaster_text_argument_bytes(*p);

            for (int k = 0; k <= arguments && p < end; ++k)
            {
                markup_raw(m, *p++);
            }

            continue;
        }

        p += used;
    }
}

int remaster_text_markup(const unsigned char* ps1, const unsigned char* limit, char* out, size_t room)
{
    unsigned char back[MAX_STRING_BYTES + 2];
    const int length = remaster_text_ps1_length(ps1, limit);

    if (length <= 0 || length > MAX_STRING_BYTES || room == 0)
    {
        return -1;
    }

    for (int raw = 0; raw < 2; ++raw)
    {
        Markup m = {out, 0, room, 0};
        out[0] = 0;
        write_markup(&m, ps1, length, raw);

        if (m.n < room && convert(out, LOM_NATIVE_TEXT_PACK, back, (int)sizeof(back), NULL) == length && memcmp(back, ps1, (size_t)length) == 0)
        {
            return (int)m.n;
        }
    }

    out[0] = 0;
    return -1;
}
