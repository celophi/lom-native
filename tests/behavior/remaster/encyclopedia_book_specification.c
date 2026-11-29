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
#define ZUKAN REMASTER_FOLDER "/windata/system/image/zukan/"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define BOOK 0xF0D898FFu
#define ARROW 0xF0B030FFu
#define DIM 0x303030

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_pictures[] = {
    {"zukan_bg", 1920, 1080, BOOK, 0, NULL, 0, NULL},          {"zukan_arr_l", 84, 46, ARROW, 0, NULL, 0, NULL},
    {"zukan_arr_r", 84, 46, ARROW, 0, NULL, 0, NULL},          {"zukan_page_up_icon", 57, 27, 0x8070E0FFu, 0, NULL, 0, NULL},
    {"zukan_page_down_icon", 57, 27, 0x8070E0FFu, 0, NULL, 0, NULL}, {"zukan_bar", 1300, 60, 0xF8A0F0FFu, 0, NULL, 0, NULL},
};
static int s_pictures_there = 6;
static int s_switch = 1;
static int s_widescreen = 1;
static int s_picture = LOM_ZUKAN_BOOK;
static int s_on;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the encyclopedia's book uses, with the happy path's defaults: the Remaster in
 *        Steam's library with all the book's art, and a renderer that can draw it.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings and the player's Widescreen setting, open the encyclopedia, which
 *        is when it decides whether it's laid out as the Remaster's book, then have it build a sprite for one of its
 *        pictures, hand it to the port and draw it: the book, or the arrow by PREV. dimmed, as in the list.
 */
static void when_the_encyclopedia_draws_a_picture(void)
{
    for (int i = 0; i < s_pictures_there; ++i)
    {
        char path[256];
        size_t size = 0;
        unsigned char* file = remaster_psb_picture_file(&s_pictures[i], 1, &size);
        snprintf(path, sizeof(path), ZUKAN "%s.psb.m", s_pictures[i].label);
        remaster_files_provider_fake_add(&s_files_fake, path, file, size);
    }

    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();
    lom_native_widescreen_set_enabled(s_widescreen);

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_ENCYCLOPEDIA, 0);
    }

    s_on = lom_draw_zukan_begin();
    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setWH(&s_sprite, 0, 0);
    lom_draw_zukan_picture(&s_sprite.r0, s_picture, 10, 213, 19, 10, DIM);
    gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
    lom_draw_zukan_end();
}

/**
 * @brief Given the defaults; when the encyclopedia draws its book; then it's laid out as the Remaster's, with its
 *        lettering in the Remaster's fonts, and the Remaster's book is drawn over the whole screen, where the title's art
 *        puts the PS1's screen.
 */
SPECIFICATION(draws_the_remasters_book, "Encyclopedia book should draw the Remaster's book over the whole screen")
{
    when_the_encyclopedia_draws_a_picture();

    CHECK(s_on);
    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == BOOK);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){0, 0, 320, 0, 0, 224, 320, 224}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the arrow by PREV., dimmed as it is in the list; when it's drawn; then the Remaster's arrow is drawn
 *        where the encyclopedia asks, in the dim colour.
 */
SPECIFICATION(draws_an_arrow_where_asked_in_its_colour, "Encyclopedia book should draw the Remaster's arrow where it's asked, dimmed as the PS1's")
{
    s_picture = LOM_ZUKAN_ARROW_PREVIOUS;

    when_the_encyclopedia_draws_a_picture();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == ARROW && s_renderer_fake.quads[0].rgb == DIM);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){10, 213, 29, 213, 10, 223, 29, 223}, sizeof(int[8])) == 0);
}

/**
 * @brief Given Encyclopedia turned off on F1's Remaster page; when the encyclopedia opens and draws its book; then it's
 *        the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Encyclopedia book should keep the PS1's when Encyclopedia is turned off")
{
    s_switch = 0;

    when_the_encyclopedia_draws_a_picture();

    CHECK(!s_on);
    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

/**
 * @brief Given Widescreen off; when the encyclopedia opens and draws its book; then it's the PS1's, since the
 *        Remaster's book is painted for a wide screen.
 */
SPECIFICATION(keeps_the_ps1s_in_4_3, "Encyclopedia book should keep the PS1's with Widescreen off")
{
    s_widescreen = 0;

    when_the_encyclopedia_draws_a_picture();

    CHECK(!s_on);
    CHECK(s_renderer_fake.quad_count == 0);
}

/**
 * @brief Given the Remaster without its highlight; when the encyclopedia opens and draws its book; then it's the PS1's,
 *        so the book is never half one and half the other.
 */
SPECIFICATION(keeps_the_ps1s_without_all_the_art, "Encyclopedia book should keep the PS1's when the Remaster is missing any of its art")
{
    s_pictures_there = 5;

    when_the_encyclopedia_draws_a_picture();

    CHECK(!s_on);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
