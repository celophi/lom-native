#include "lom_native_draw.h"
#include "lom_native_env.h"
#include "lom_native_remaster.h"
#include "lom_native_widescreen.h"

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
#define TEXT_STYLE 1

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_naming_pictures[] = {
    {"bg_en", 1920, 1080, 0x806040FFu, 0, NULL, 0, NULL},
    {"typewriter_paper", 190, 33, 0xF0F0E0FFu, 0, NULL, 0, NULL},
    {"typewriter", 64, 56, 0x303030FFu, 0, NULL, 0, NULL},
    {"typewriter_anim_paper1", 20, 34, 0x101010FFu, 0, NULL, 0, NULL},
    {"typewriter_anim_paper2", 20, 34, 0x202020FFu, 0, NULL, 0, NULL},
    {"typewriter_anim_paper3", 20, 34, 0x303030FFu, 0, NULL, 0, NULL},
    {"typewriter_anim_paper4", 20, 34, 0x404040FFu, 0, NULL, 0, NULL},
    {"typewriter_anim_hand1", 20, 23, 0x505050FFu, 0, NULL, 0, NULL},
    {"typewriter_anim_hand2", 20, 23, 0x606060FFu, 0, NULL, 0, NULL},
};
static int s_widescreen = 1;
static int s_closed = 0;
static int s_written;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the naming screen's text uses, with the happy path's defaults: the Remaster in
 *        Steam's library with the naming screen's art and its font, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings and the player's Widescreen setting, open the naming screen, then
 *        have it build a sprite for a line of its text, the name being typed, hand it to the port with the text and
 *        draw it, as GNAME does each frame for its letters, the name and its help line.
 */
static void when_the_naming_screen_writes_a_line(void)
{
    size_t size = 0;
    unsigned char* art = remaster_psb_picture_file(s_naming_pictures, 9, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "name_input.psb.m", art, size);
    unsigned char* font = remaster_psb_font_file("Y\0O\0U\0", 45, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_us.psb.m", font, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    setenv(LOM_ENV_REMASTER_TEXT, "1", 1);
    lom_native_remaster_initialize();
    lom_native_widescreen_set_enabled(s_widescreen);
    lom_remaster_gname_begin();

    if (s_closed)
    {
        lom_remaster_gname_end();
    }

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, 16, 8);
    s_written = lom_draw_text_hd() && lom_draw_text(&s_sprite.r0, (const unsigned char*)"YOU", TEXT_STYLE, 16, 18, LOM_CARDS_ALIGN_LEFT, NULL, NULL);

    if (s_written)
    {
        gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
    }
}

/**
 * @brief Given the defaults, the naming screen laid out as the Remaster's; when it writes the name being typed; then
 *        it's written in the Remaster's font, from where the PS1's starts and on the PS1's baseline, a 4.5th of the
 *        font's size.
 */
SPECIFICATION(writes_in_the_remasters_font, "Naming screen text should be written in the Remaster's font when it's laid out as the Remaster's")
{
    when_the_naming_screen_writes_a_line();

    CHECK(s_written);
    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){16, 5, 47, 5, 16, 21, 47, 21}, sizeof(int[8])) == 0);
}

/**
 * @brief Given Widescreen off, so the naming screen keeps the PS1's layout; when it writes the name; then it's left to
 *        the PS1's font.
 */
SPECIFICATION(keeps_the_ps1s_font_with_the_ps1s_layout, "Naming screen text should stay in the PS1's font when it keeps the PS1's layout")
{
    s_widescreen = 0;

    when_the_naming_screen_writes_a_line();

    CHECK(!s_written);
    CHECK(s_renderer_fake.quad_count == 0);
}

/**
 * @brief Given the naming screen closed again; when text is written; then it's left to the PS1's font, as on the
 *        screens after it.
 */
SPECIFICATION(keeps_the_ps1s_font_after_it_closes, "Naming screen text should leave the next screen's text in the PS1's font")
{
    s_closed = 1;

    when_the_naming_screen_writes_a_line();

    CHECK(!s_written);
    CHECK(s_renderer_fake.quad_count == 0);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
