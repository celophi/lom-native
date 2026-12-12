#include "lom_native_draw.h"
#include "lom_native_env.h"
#include "lom_native_remaster.h"

#include <libgpu.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../support/behavior/specification.h"
#include "../../support/gpu/gpu_draw.h"
#include "../../support/gpu/hd_renderer_provider_fake.h"
#include "../../support/lom_check.h"
#include "../../support/platform/lom_test_posix.h"
#include "../../support/platform/remaster_files_provider_fake.h"
#include "../../support/remaster/remaster_psb_builder.h"

#define REMASTER_FOLDER "/steam/steamapps/common/Legend of Mana"
#define DATA REMASTER_FOLDER "/windata/"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define LINE_SPRITES 2
#define WINDOW 0
#define PALETTE_X 256
#define PALETTE_Y 480
#define PALETTE ((PALETTE_Y << 6) | (PALETTE_X >> 4))
#define PS1_COLOUR(r, g, b) ((r) | (g) << 5 | (b) << 10)

void lom_gpu_image_loaded(int x, int y, int w, int h, const void* data);

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_window_pictures[] = {
    {"wide_3line", 1384, 306, 0xE0D088FFu, 0, NULL, 0, NULL},
    {"forwardpage_on", 70, 32, 0xF0A020FFu, 0, NULL, 0, NULL},
};
static const uint16_t s_palette[16] = {0, 0, PS1_COLOUR(13, 9, 6), PS1_COLOUR(22, 17, 12)};
static const char* s_typed = "YOU";
static int s_typed_line = 1;
static int s_window = WINDOW;
static int s_switch = 1;
static int s_cleared = 0;
static int s_scrolled = 0;
static int s_clip_top = 150;
static int s_rise = 0;
static SPRT s_sprites[LINE_SPRITES];

/**
 * @brief Put in a fake of each provider a text window's lettering uses, with the happy path's defaults: the Remaster in
 *        Steam's library with its dialog boxes, its Latin font with a few letters and its Japanese one with only ○ and
 *        ”, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, its Latin font's letters reaching s_rise above a capital's top,
 *        then have one of FIELD's text windows type some letters into one
 *        of its lines with its text palette loaded, ten pixels apart, perhaps rub its lines out or scroll them, and then
 *        build its second line's sprites from its text cache, hand them to the port and draw them, as FIELD does each
 *        frame.
 */
static void when_a_text_window_draws_a_line(void)
{
    size_t size = 0;
    unsigned char* art = remaster_psb_picture_file(s_window_pictures, 2, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "message_window.psb.m", art, size);
    unsigned char* font = remaster_psb_font_file_rising("Y\0O\0U\0", 45, s_rise, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_us.psb.m", font, size);
    unsigned char* symbols = remaster_psb_font_file("\xE2\x97\x8B\0\xE2\x80\x9D\0", 52, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_jp.psb.m", symbols, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();
    lom_gpu_image_loaded(PALETTE_X, PALETTE_Y, 16, 1, s_palette);

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_DIALOG, 0);
    }

    lom_draw_text_window_clear(WINDOW);

    for (int i = 0; s_typed[i]; ++i)
    {
        lom_draw_text_window_glyph(s_window, s_typed_line, i * 10, (unsigned char)s_typed[i], 0);
    }

    if (s_cleared)
    {
        lom_draw_text_window_clear(WINDOW);
    }

    if (s_scrolled)
    {
        lom_draw_text_window_scroll(WINDOW);
    }

    for (int i = 0; i < LINE_SPRITES; ++i)
    {
        setSprt(&s_sprites[i]);
        setRGB0(&s_sprites[i], 0x80, 0x80, 0x80);
        setXY0(&s_sprites[i], 20 + i * 100, 150);
        setWH(&s_sprites[i], 100, 12);
    }

    lom_draw_text_window_line(&s_sprites[0].r0, SPRITE_WORDS, sizeof(SPRT), LINE_SPRITES, s_window, 1, PALETTE, (int[4]){20, 150, 200, 12}, 200, s_clip_top);
    gpu_draw(&s_sprites[0].r0, SPRITE_WORDS, sizeof(SPRT), LINE_SPRITES);
}

/**
 * @brief Given the defaults, "YOU" typed into the line; when it's drawn; then it's written in the Remaster's font over
 *        the line's sprites, as one picture a 4.5th of the font's size from the line's left and from 4 pixels above its
 *        top, the room an accent over a capital takes, in its palette's colour, and none of the PS1's lettering is left.
 */
SPECIFICATION(writes_the_line_in_the_remasters_font, "Dialog text line should write what's typed in the Remaster's font in the window's colours")
{
    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){20, 146, 52, 146, 20, 162, 52, 162}, sizeof(int[8])) == 0);
    CHECK(s_renderer_fake.quads[0].colour == hd_renderer_fake_written(0x6A4A31));
    CHECK(s_sprites[0].code != SPRITE_CODE && s_sprites[1].code != SPRITE_CODE);
}

/**
 * @brief Given "YO" typed, a line whose letters alone would be 20.7 of the PS1's pixels across; when it's drawn; then
 *        its picture is made a whole number of the PS1's pixels wide and drawn at exactly a 4.5th, as every line is
 *        however long it is, so the letters already typed don't shift as each new one goes on.
 */
SPECIFICATION(draws_every_length_at_the_same_size, "Dialog text line should draw a line at the same size however long it is as it's typed")
{
    s_typed = "YO";

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK((s_renderer_fake.quads[0].uv[2] - s_renderer_fake.quads[0].uv[0]) * 2 == (s_renderer_fake.quads[0].xy[2] - s_renderer_fake.quads[0].xy[0]) * 9);
}

/**
 * @brief Given the PS1 font's circle button mark typed after a letter, which the Remaster's Latin font hasn't got; when
 *        the line is drawn; then it's written, the mark from the Remaster's Japanese font, which has it.
 */
SPECIFICATION(writes_a_symbol_from_the_japanese_font, "Dialog text line should write the PS1's button marks from the Remaster's Japanese font")
{
    s_typed = "Y\xE0";

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
}

/**
 * @brief Given '"' typed after a letter, which the PS1 font draws as a closing quote; when the line is drawn; then it's
 *        written as the Remaster's closing quote.
 */
SPECIFICATION(writes_the_closing_quote_curly, "Dialog text line should write the PS1's '\"' as a curly closing quote")
{
    s_typed = "Y\"";

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
}

/**
 * @brief Given letters that reach 8 of the font's pixels above a capital's top, as an accent over a capital does; when
 *        the line is drawn; then the whole of each is written, as tall as the letter is, with no rows cut off its top.
 */
SPECIFICATION(writes_an_accent_over_a_capital_whole, "Dialog text line should write an accent over a capital without cutting off its top")
{
    s_rise = 8;

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
    const HdRendererFakeQuad* quad = &s_renderer_fake.quads[0];
    int rows = 0;

    for (int v = quad->uv[1]; v < quad->uv[7]; ++v)
    {
        rows +=
            hd_renderer_fake_uploaded(&s_renderer_fake, HD_RENDERER_FAKE_PICTURES, (int)quad->clut, quad->uv[0] + 10, v) == hd_renderer_fake_written(0x6A4A31);
    }

    CHECK(rows == 52 + 8);
}

/**
 * @brief Given the line scrolling out of the top of the window, so only its lower part is shown; when it's drawn; then
 *        only that part of it is written.
 */
SPECIFICATION(writes_only_what_shows_of_a_line_scrolling_out, "Dialog text line should write only the part of a line scrolling out that still shows")
{
    s_clip_top = 156;

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){20, 156, 52, 156, 20, 162, 52, 162}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the letters typed into the line below, and the window's lines then scrolled up one; when the line is
 *        drawn; then it has them.
 */
SPECIFICATION(moves_the_letters_up_as_it_scrolls, "Dialog text line should move the letters up a line as the window scrolls")
{
    s_typed_line = 2;
    s_scrolled = 1;

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 1);
}

/**
 * @brief Given the window's lines rubbed out after the letters were typed; when the line is drawn; then nothing is
 *        written over the PS1's, which is empty too.
 */
SPECIFICATION(forgets_the_letters_when_rubbed_out, "Dialog text line should forget the letters when the window rubs its lines out")
{
    s_cleared = 1;

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

/**
 * @brief Given a letter the Remaster's font doesn't have in the line; when it's drawn; then it's the PS1's, so a line
 *        is never half one font and half the other.
 */
SPECIFICATION(keeps_the_ps1s_for_a_letter_the_font_lacks, "Dialog text line should keep the PS1's when the font lacks one of its letters")
{
    s_typed = "YOZ";

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

/**
 * @brief Given text the port doesn't letter (a bold or plain window's, or a menu's); when the window draws the line;
 *        then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_for_text_it_doesnt_letter, "Dialog text line should keep the PS1's for text the port doesn't letter")
{
    s_window = -1;

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

/**
 * @brief Given Dialog boxes turned off on F1's Remaster page; when the line is drawn; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Dialog text line should keep the PS1's when Dialog boxes is turned off")
{
    s_switch = 0;

    when_a_text_window_draws_a_line();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
