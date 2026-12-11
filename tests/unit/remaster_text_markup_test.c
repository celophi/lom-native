#include "../../src/remaster/remaster_text.h"

#include <stdio.h>
#include <string.h>

#include "../support/lom_check.h"

/**
 * @brief Turn PS1 text into markup, check the markup is what's expected, and that it turns back into the same text.
 * @param ps1 The text, up to and including its end code.
 * @param length Its length.
 * @param expected The markup it should be.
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
    CHECK(remaster_text_convert(markup, back, sizeof(back)) == (int)length && memcmp(back, ps1, length) == 0);
}

/**
 * @brief Check plain letters stay as they are, and a newline is a line break unless a mark next to it ends the line,
 *        when it's an arrow, the marks then followed by a line break that's only for reading.
 */
static void letters_and_line_breaks_read_as_themselves(void)
{
    reads_as("Hello", 6, "Hello");
    reads_as("a\x01"
             "b",
             4, "a\nb");
    reads_as("a\x03"
             "b",
             4, "a▲\nb");
    reads_as("a\x01\x03", 4, "a↓\n▲");
    reads_as("a\x01\x01"
             "b",
             5, "a↓\n↓\nb");
    reads_as("\x01"
             "a",
             3, "\na");
    reads_as("a\x01", 3, "a↓");
}

/**
 * @brief Check the codes the Remaster's markup has a mark, tag or field for are written that way.
 */
static void codes_read_as_marks_tags_and_fields(void)
{
    reads_as("\x07Yes\x01\x07No", 9, "◎Yes\n◎No");
    reads_as("\x0E\x00!", 4, "【名前０】!");
    reads_as("\x0E\x0F\x0E\x0C\x0E\x0E", 7, "【主人公】【曜日】【ＮＰＣ】");
    reads_as("\x0F Lucre", 8, "【数字】 Lucre");
    reads_as("\x10\x03red\x11", 7, "<color_3>red<color_clear>");
    reads_as("\x0D\x32\x0C\x05\x13", 6, "☆2★●∀");
    reads_as("\x0B\x05x", 4, "<SPACE_H_5>x");
    reads_as("\x7F"
             "Hi\"\xE1",
             6, "“Hi\"×");
    reads_as("Bye\x06", 4, "Bye◆");
    reads_as("a\x02"
             "b\x04"
             "c",
             6, "a▽\nb■\nc");
}

/**
 * @brief Check what has no markup of its own, or would read as markup, is written as <ps1_XX>, arguments and all.
 */
static void the_rest_reads_as_raw_bytes(void)
{
    reads_as("\x08x", 3, "<ps1_08>x");
    reads_as("\x0B\x03", 3, "<ps1_0B><ps1_03>");
    reads_as("\x0D\x07", 3, "<ps1_0D><ps1_07>");
    reads_as("\x0E\x09", 3, "<ps1_0E><ps1_09>");
    reads_as("a<b_{c}", 8, "a<ps1_3C>b<ps1_5F><ps1_7B>c<ps1_7D>");
    reads_as("~\x07"
             "x",
             4, "<ps1_7E>◎x");
    reads_as("[ps4]", 6, "<ps1_5B>ps4]");
    reads_as("\x98\x90", 3, "<ps1_98><ps1_90>");
}

/**
 * @brief Check a code whose argument is the byte of the finish code still ends with the end code, which a string ends
 *        without only when its last code is the finish.
 */
static void an_argument_of_six_is_not_the_finish(void)
{
    reads_as("\x10\x06", 3, "<color_6>");
    reads_as("x\x0B\x06", 4, "x<SPACE_H_6>");
}

/**
 * @brief Check text without an end code, or whose markup doesn't fit, isn't written.
 */
static void text_that_cannot_be_written_is_refused(void)
{
    char markup[8];
    const unsigned char endless[3] = {'a', 'b', 'c'};
    const unsigned char long_text[] = "far too long";

    CHECK(remaster_text_markup(endless, endless + sizeof(endless), markup, sizeof(markup)) < 0);
    CHECK(remaster_text_markup(long_text, long_text + sizeof(long_text), markup, sizeof(markup)) < 0);
}

/**
 * @brief Check the runs of letters the disc packs its text with are spelled out from the font, with code 18's space,
 *        and that other codes keep their arguments.
 */
static void runs_are_spelled_out_from_the_font(void)
{
    static unsigned char font[0x1600];
    unsigned char out[64];
    const unsigned char text[] = {'s', 0x16, 'g', 0x1F, 0x01, 0x12, 0x00, 0x01, 0x10, 0x1B, 'x', 0x00};
    const unsigned char missing[] = {0x1F, 0x40, 0x00};

    memset(font, 0, sizeof(font));
    font[0x1558 + 0x16 * 2] = 0x50;
    memcpy(font + 0x1580 + 0x50, "in", 3);
    font[0x1558 + 32 * 2] = 0x60;
    memcpy(font + 0x1580 + 0x60, "le", 3);

    CHECK(remaster_text_spell_runs(font, sizeof(font), text, text + sizeof(text), out, sizeof(out)) == 0);
    CHECK(memcmp(out, "single le\x10\x1Bx", 13) == 0);
    CHECK(remaster_text_spell_runs(font, sizeof(font), missing, missing + sizeof(missing), out, sizeof(out)) != 0);
}

int main(void)
{
    letters_and_line_breaks_read_as_themselves();
    codes_read_as_marks_tags_and_fields();
    the_rest_reads_as_raw_bytes();
    an_argument_of_six_is_not_the_finish();
    text_that_cannot_be_written_is_refused();
    runs_are_spelled_out_from_the_font();
    puts("remaster-text-markup: PS1 text reads as the Remaster's markup and turns back into the same bytes");
    return 0;
}
