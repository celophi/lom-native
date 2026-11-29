#include "lom_native_draw.h"
#include "lom_native_env.h"
#include "lom_native_remaster.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../support/behavior/specification.h"
#include "../../support/gpu/hd_renderer_provider_fake.h"
#include "../../support/lom_check.h"
#include "../../support/platform/lom_test_posix.h"
#include "../../support/platform/remaster_files_provider_fake.h"
#include "../../support/remaster/remaster_psb_builder.h"

#define REMASTER_FOLDER "/steam/steamapps/common/Legend of Mana"
#define DATA REMASTER_FOLDER "/windata/"
#define WINDOW 0
#define LINE 0
#define PS1_WIDTH 7

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_window_pictures[] = {
    {"wide_3line", 1384, 306, 0xE0D088FFu, 0, NULL, 0, NULL},
    {"forwardpage_on", 70, 32, 0xF0A020FFu, 0, NULL, 0, NULL},
};
static const char* s_typed = "YOUY";
static int s_letter = 'O';
static int s_window = WINDOW;
static int s_looking_ahead = 0;
static int s_switch = 1;
static int s_width;

/**
 * @brief Put in a fake of each provider a text window's lettering uses, with the happy path's defaults: the Remaster in
 *        Steam's library with its dialog boxes and a font whose letters are each 40 of its pixels wide, and a renderer
 *        that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have one of FIELD's text windows type a word into its first
 *        line, each letter as far along as the port says, and ask how far the next letter moves the one after it along,
 *        either as it goes on the line or looking ahead along the word, as FIELD's text does to wrap its lines.
 */
static void when_the_game_measures_a_letter(void)
{
    size_t size = 0;
    int x = 0;
    unsigned char* art = remaster_psb_picture_file(s_window_pictures, 2, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "message_window.psb.m", art, size);
    unsigned char* font = remaster_psb_font_file("Y\0O\0U\0", 40, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_us.psb.m", font, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_DIALOG, 0);
    }

    lom_draw_text_window_clear(WINDOW);

    for (int i = 0; s_typed[i]; ++i)
    {
        const int width = lom_draw_text_window_advance(s_window, LINE, x, (unsigned char)s_typed[i], PS1_WIDTH);
        lom_draw_text_window_glyph(s_window, LINE, x, (unsigned char)s_typed[i], 0);
        x += width;
    }

    s_width = lom_draw_text_window_advance(s_window, LINE, s_looking_ahead ? -1 : x, s_letter, PS1_WIDTH);
}

/**
 * @brief Given the defaults, four letters typed, each 40 of the font's pixels, 8.9 of the PS1's; when the game measures
 *        a fifth going on; then it's 8 across, so the line ends where the font's would, 44.4 along, not at 45 as five
 *        9s would put it.
 */
SPECIFICATION(keeps_the_line_with_the_fonts, "Dialog text width should keep the game's line as long as the Remaster font's")
{
    when_the_game_measures_a_letter();

    CHECK(s_width == 8);
}

/**
 * @brief Given the game looking ahead along the word; when it measures the letter; then it's the font's width,
 *        rounded.
 */
SPECIFICATION(rounds_the_fonts_width_looking_ahead, "Dialog text width should give the font's width, rounded, when looking ahead")
{
    s_looking_ahead = 1;

    when_the_game_measures_a_letter();

    CHECK(s_width == 9);
}

/**
 * @brief Given a letter the Remaster's font doesn't have; when the game measures it; then it's the PS1's width, as the
 *        line it's in keeps the PS1's lettering.
 */
SPECIFICATION(keeps_the_ps1s_for_a_letter_the_font_lacks, "Dialog text width should keep the PS1's for a letter the font lacks")
{
    s_letter = 'Z';

    when_the_game_measures_a_letter();

    CHECK(s_width == PS1_WIDTH);
}

/**
 * @brief Given text the port doesn't letter; when the game measures a letter; then it's the PS1's width.
 */
SPECIFICATION(keeps_the_ps1s_for_text_it_doesnt_letter, "Dialog text width should keep the PS1's for text the port doesn't letter")
{
    s_window = -1;

    when_the_game_measures_a_letter();

    CHECK(s_width == PS1_WIDTH);
}

/**
 * @brief Given Dialog boxes turned off on F1's Remaster page; when the game measures a letter; then it's the PS1's
 *        width.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Dialog text width should keep the PS1's when Dialog boxes is turned off")
{
    s_switch = 0;

    when_the_game_measures_a_letter();

    CHECK(s_width == PS1_WIDTH);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
