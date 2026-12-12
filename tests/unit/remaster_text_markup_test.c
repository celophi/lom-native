#include "../../src/remaster/remaster_text.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../support/lom_check.h"

#define PS1_NEWLINE "\x01"
#define PS1_WAIT_NEWLINE "\x02"
#define PS1_WAIT_CLEAR "\x03"
#define PS1_CLEAR "\x04"
#define PS1_WAIT "\x05"
#define PS1_FINISH "\x06"
#define PS1_CHOICE "\x07"
#define PS1_TWO_SPACES "\x08"
#define PS1_GAP(width) "\x0B" width
#define PS1_SHORT_DELAY "\x0C"
#define PS1_DELAY(length) "\x0D" length
#define PS1_FIELD(which) "\x0E" which
#define PS1_NAME_0 PS1_FIELD("\x00")
#define PS1_WEEKDAY PS1_FIELD("\x0C")
#define PS1_NPC PS1_FIELD("\x0E")
#define PS1_HERO PS1_FIELD("\x0F")
#define PS1_NUMBER "\x0F"
#define PS1_COLOR(color) "\x10" color
#define PS1_DEFAULT_COLOR "\x11"
#define PS1_INDENT "\x13"
#define PS1_OPEN_QUOTE "\x7F"
#define PS1_CROSS "\xE1"
#define PS1_EXTRA 25

#define PS1_RUN_22 "\x16"
#define PS1_RUN_AFTER_31(number) "\x1F" number
#define PS1_SPACE_AND_RUN_AFTER_31(number) "\x12\x00" number

#define FONT_SIZE 0x1600
#define FONT_RUN_TABLE 0x1558
#define FONT_RUN_LETTERS 0x1580

#define READS_AS(ps1, markup) reads_as(ps1, sizeof(ps1), markup)
#define FINISHED_READS_AS(ps1, markup) reads_as(ps1, sizeof(ps1) - 1, markup)

/**
 * @brief Turn PS1 text into the Remaster's markup, check it's the markup expected, and check it turns back into the
 *        same PS1 bytes. Use it through READS_AS, which counts the text's length: the zero C ends a string with is the
 *        PS1's end code, so it's part of the text. Text whose last code is the finish has no end code, so it goes
 *        through FINISHED_READS_AS, which leaves the zero out.
 * @param ps1 The PS1 text, written with the PS1_ names above.
 * @param length Its length, end code included.
 * @param expected The markup it should read as.
 */
static void reads_as(const char* ps1, size_t length, const char* expected)
{
    char markup[1024];
    unsigned char back[1024];
    const int n = remaster_text_markup((const unsigned char*)ps1, (const unsigned char*)ps1 + length, markup, sizeof(markup));

    if (n < 0 || strcmp(markup, expected) != 0)
    {
        fprintf(stderr, "got \"%s\", expected \"%s\"\n", n < 0 ? "(none)" : markup, expected);
    }

    CHECK(n == (int)strlen(expected) && strcmp(markup, expected) == 0);

    const int written = remaster_text_convert(markup, back, sizeof(back));

    if (written != (int)length || memcmp(back, ps1, length) != 0)
    {
        fprintf(stderr, "\"%s\" turned back into different bytes:", markup);

        for (int i = 0; i < written; ++i)
        {
            fprintf(stderr, " %02X", back[i]);
        }

        fprintf(stderr, "\n");
    }

    CHECK(written == (int)length && memcmp(back, ps1, length) == 0);
}

/**
 * @brief Plain letters stay as they are, and the PS1's new line is a line break.
 */
static void letters_and_new_lines(void)
{
    READS_AS("Hello", "Hello");
    READS_AS("a" PS1_NEWLINE "b", "a\nb");
    READS_AS(PS1_NEWLINE "a", "\na");
}

/**
 * @brief The Remaster puts a line break after a mark that ends the line, like ▲, only to make its files easier to read.
 *        So a real new line next to one of those, or at the very end, is written as ↓, so it isn't lost.
 */
static void a_new_line_next_to_a_mark_is_an_arrow(void)
{
    READS_AS("a" PS1_WAIT_CLEAR "b", "a▲\nb");
    READS_AS("a" PS1_NEWLINE PS1_WAIT_CLEAR, "a↓\n▲");
    READS_AS("a" PS1_NEWLINE PS1_NEWLINE "b", "a↓\n↓\nb");
    READS_AS("a" PS1_NEWLINE, "a↓");
}

/**
 * @brief The codes that wait for a button, clear the box, pause or offer a choice read as the Remaster's marks.
 */
static void codes_read_as_marks(void)
{
    READS_AS(PS1_CHOICE "Yes" PS1_NEWLINE PS1_CHOICE "No", "◎Yes\n◎No");
    READS_AS("a" PS1_WAIT_NEWLINE "b" PS1_CLEAR "c", "a▽\nb■\nc");
    READS_AS(PS1_DELAY("\x32") PS1_SHORT_DELAY PS1_WAIT PS1_INDENT, "☆2★●∀");
}

/**
 * @brief The names the game fills in read as the Remaster's 【】 fields, which are in Japanese in every language.
 */
static void names_read_as_fields(void)
{
    READS_AS(PS1_NAME_0 "!", "【名前０】!");
    READS_AS(PS1_HERO PS1_WEEKDAY PS1_NPC, "【主人公】【曜日】【ＮＰＣ】");
    READS_AS(PS1_NUMBER " Lucre", "【数字】 Lucre");
}

/**
 * @brief Colors and gaps read as the Remaster's tags, and the disc's own quote and cross as those characters.
 */
static void colors_gaps_and_symbols(void)
{
    READS_AS(PS1_COLOR("\x03") "red" PS1_DEFAULT_COLOR, "<color_3>red<color_clear>");
    READS_AS(PS1_GAP("\x05") "x", "<SPACE_H_5>x");
    READS_AS(PS1_OPEN_QUOTE "Hi\"" PS1_CROSS, "“Hi\"×");
}

/**
 * @brief A code the Remaster's markup has nothing for is written as <ps1_XX>, its number, and so is its argument.
 *        That covers two spaces, a gap of 3, a delay that isn't a multiple of 25, a field with no name, and
 *        bytes past the plain letters.
 */
static void codes_without_markup_are_written_as_numbers(void)
{
    READS_AS(PS1_TWO_SPACES "x", "<ps1_08>x");
    READS_AS(PS1_GAP("\x03"), "<ps1_0B><ps1_03>");
    READS_AS(PS1_DELAY("\x07"), "<ps1_0D><ps1_07>");
    READS_AS(PS1_FIELD("\x09"), "<ps1_0E><ps1_09>");
    READS_AS("\x98\x90", "<ps1_98><ps1_90>");
}

/**
 * @brief A letter that would be read back as markup is written as <ps1_XX> too: < and { start tags, _ is in them,
 *        ~ before ◎ means something else, and [ps4] is how the Remaster names a console.
 */
static void letters_that_look_like_markup_are_written_as_numbers(void)
{
    READS_AS("a<b_{c}", "a<ps1_3C>b<ps1_5F><ps1_7B>c<ps1_7D>");
    READS_AS("~" PS1_CHOICE "x", "<ps1_7E>◎x");
    READS_AS("[ps4]", "<ps1_5B>ps4]");
}

/**
 * @brief The PS1's text ends with its end code, 0, unless its last code is the finish, 6, which ends it on its own. A
 *        color or gap of 6 is an argument and not the finish, so that text still keeps its end code.
 */
static void text_ends_with_the_finish_or_an_end_code(void)
{
    FINISHED_READS_AS("Bye" PS1_FINISH, "Bye◆");
    READS_AS(PS1_COLOR("\x06"), "<color_6>");
    READS_AS("x" PS1_GAP("\x06"), "x<SPACE_H_6>");
}

/**
 * @brief Text that has no end code, or whose markup doesn't fit where it's going, isn't written.
 */
static void text_that_cannot_be_written_is_refused(void)
{
    char markup[8];
    const unsigned char no_end_code[3] = {'a', 'b', 'c'};
    const unsigned char too_long[] = "far too long";

    CHECK(remaster_text_markup(no_end_code, no_end_code + sizeof(no_end_code), markup, sizeof(markup)) < 0);
    CHECK(remaster_text_markup(too_long, too_long + sizeof(too_long), markup, sizeof(markup)) < 0);
}

/**
 * @brief Put one of the runs of letters the North American disc packs its text with into a test font: the font has a
 *        table of where each run's letters are, and the letters themselves, each run ending with a 0.
 * @param font The font, FONT_SIZE bytes.
 * @param run The run's number.
 * @param at Where its letters go, from the start of the font's letters.
 * @param letters Its letters.
 */
static void add_run(unsigned char* font, int run, int at, const char* letters)
{
    font[FONT_RUN_TABLE + run * 2] = (unsigned char)at;
    font[FONT_RUN_TABLE + run * 2 + 1] = 0;
    memcpy(font + FONT_RUN_LETTERS + at, letters, strlen(letters) + 1);
}

/**
 * @brief The North American disc saves room by writing common runs of letters, like "in" and "le", as one code. Codes
 *        20 to 30 are runs 20 to 30, code 31 and a byte are run 31 plus that byte, and code 18, a 0 and a byte are a
 *        space and then the same run. Spelling them out from the font gives plain letters, and other codes, like a
 *        color, keep their arguments. A run past the end of the font's table isn't spelled.
 */
static void runs_of_letters_are_spelled_out_from_the_font(void)
{
    static unsigned char font[FONT_SIZE];
    unsigned char out[64];
    const char packed[] = "s" PS1_RUN_22 "g" PS1_RUN_AFTER_31("\x01") PS1_SPACE_AND_RUN_AFTER_31("\x01") PS1_COLOR("\x1B") "x";
    const char spelled[] = "single le" PS1_COLOR("\x1B") "x";
    const char run_95[] = PS1_RUN_AFTER_31("\x40");

    memset(font, 0, sizeof(font));
    add_run(font, 22, 0x50, "in");
    add_run(font, 32, 0x60, "le");

    CHECK(remaster_text_spell_runs(font, sizeof(font), (const unsigned char*)packed, (const unsigned char*)packed + sizeof(packed), out, sizeof(out)) == 0);
    CHECK(memcmp(out, spelled, sizeof(spelled)) == 0);
    CHECK(remaster_text_spell_runs(font, sizeof(font), (const unsigned char*)run_95, (const unsigned char*)run_95 + sizeof(run_95), out, sizeof(out)) != 0);
}

/**
 * @brief Write a character in UTF-8.
 * @param c Its code point, below 0x10000.
 * @param out Where to write it, with room for 4 bytes.
 */
static void utf8(uint32_t c, char* out)
{
    if (c < 0x80)
    {
        out[0] = (char)c;
        out[1] = 0;
    }
    else if (c < 0x800)
    {
        out[0] = (char)(0xC0 | c >> 6);
        out[1] = (char)(0x80 | (c & 0x3F));
        out[2] = 0;
    }
    else
    {
        out[0] = (char)(0xE0 | c >> 12);
        out[1] = (char)(0x80 | (c >> 6 & 0x3F));
        out[2] = (char)(0x80 | (c & 0x3F));
        out[3] = 0;
    }
}

/**
 * @brief Each accented letter the Remaster adds past the PS1 font is written as PS1_EXTRA and its index, and reads back
 *        as itself. No letter has index 0, which would make the byte after PS1_EXTRA the end code and cut the text
 *        there.
 */
static void accented_letters_are_never_the_end_code(void)
{
    int letters = 0;

    CHECK(remaster_text_letter_code(0) == 0);

    for (int i = 1; remaster_text_letter_code(i); ++i)
    {
        char letter[4];
        const char ps1[] = {PS1_EXTRA, (char)i, 0};

        utf8(remaster_text_letter_code(i), letter);
        CHECK(remaster_text_letter_index(remaster_text_letter_code(i)) == i);
        reads_as(ps1, sizeof(ps1), letter);
        ++letters;
    }

    CHECK(letters > 0);
    CHECK(remaster_text_letter_index(0xE1) > 0);
}

/**
 * @brief Check text that can't be turned into the PS1's says why it can't.
 * @param markup The text.
 * @param room The bytes it has to fit in.
 * @param expected Why, or NULL when it can be turned.
 */
static void says_why(const char* markup, int room, const char* expected)
{
    char why[160];
    const char* said = remaster_text_convert_why(markup, room, why, sizeof(why));

    if (expected ? !said || strcmp(said, expected) != 0 : said != NULL)
    {
        fprintf(stderr, "\"%s\" says \"%s\", expected \"%s\"\n", markup, said ? said : "(nothing)", expected ? expected : "(nothing)");
    }

    CHECK(expected ? said == why && strcmp(said, expected) == 0 : said == NULL);
}

/**
 * @brief Text the PS1 can't show says what in it it can't: a letter it can't draw, a tag or a name it hasn't got, a
 *        delay without its length, a brace written as itself, a control character, or more than fits. Text it can
 *        show says nothing.
 */
static void text_that_cannot_be_turned_says_why(void)
{
    says_why("Olá, <color_3>【主人公】<color_clear>☆2", 64, NULL);
    says_why("Ol\xC5\x9F", 64, "the game can't draw “ş” (U+015F)");
    says_why("a <negrito>b</negrito>", 64, "the game can't show the tag <negrito>");
    says_why("a 【名前９】", 64, "the game has no name for 【名前９】");
    says_why("a ☆x", 64, "☆ has to have a digit from 1 to 9 after it");
    says_why("a {b}", 64, "write “{” as <ps1_7B>");
    says_why("a\tb", 64, "the game can't show the control character U+0009");
    says_why("abcd", 4, "it's too long: the game has room for 3 bytes of its text here");
}

int main(void)
{
    letters_and_new_lines();
    a_new_line_next_to_a_mark_is_an_arrow();
    codes_read_as_marks();
    names_read_as_fields();
    colors_gaps_and_symbols();
    codes_without_markup_are_written_as_numbers();
    letters_that_look_like_markup_are_written_as_numbers();
    text_ends_with_the_finish_or_an_end_code();
    text_that_cannot_be_written_is_refused();
    runs_of_letters_are_spelled_out_from_the_font();
    accented_letters_are_never_the_end_code();
    text_that_cannot_be_turned_says_why();
    puts("remaster-text-markup: PS1 text reads as the Remaster's markup and turns back into the same bytes");
    return 0;
}
