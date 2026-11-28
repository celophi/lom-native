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
#define HERO_FILE REMASTER_FOLDER "/windata/hero_select.psb.m"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define WINDOW 0x707070FFu
#define BANNER 0xE0A858FFu
#define ARROW_UP 0xF000F0FFu
#define ARROW_DOWN 0xA000F0FFu

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_hero_pictures[] = {
    {"bg", 2880, 1080, 0x806040FFu, 0, NULL, 0, NULL},          {"light_man", 2880, 1080, 0x101060FFu, 0, NULL, 0, NULL},
    {"light_woman", 2880, 1080, 0x602020FFu, 0, NULL, 0, NULL}, {"weaponselect_window", 650, 584, WINDOW, 0, NULL, 0, NULL},
    {"guidance_window", 1640, 299, BANNER, 0, NULL, 0, NULL},   {"arrowu", 46, 48, ARROW_UP, 0, NULL, 0, NULL},
    {"arrowd", 43, 45, ARROW_DOWN, 0, NULL, 0, NULL},
};
static int s_entry = LOM_HERO_SELECT_BANNER;
static int s_part_x = 0;
static int s_part_y = 0;
static int s_rect[4] = {0, 0, 128, 80};
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the hero picker's pictures use, with the happy path's defaults: the Remaster in
 *        Steam's library with the picker's art, and a renderer that can draw it.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have the hero picker build one sprite of one of its parts
 *        from the PS1's pictures, hand it to the port and draw it, as TITLE does each frame.
 */
static void when_the_picker_draws_one_of_its_parts(void)
{
    size_t size = 0;
    unsigned char* file = remaster_psb_picture_file(s_hero_pictures, 7, &size);
    remaster_files_provider_fake_add(&s_files_fake, HERO_FILE, file, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, s_rect[0], s_rect[1]);
    setWH(&s_sprite, s_rect[2], s_rect[3]);
    setUV0(&s_sprite, 0, 0);
    lom_draw_hero_select_strip(&s_sprite.r0, s_entry, s_part_x, s_part_y);
    gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
}

/**
 * @brief Given the defaults, the banner's first sprite; when the picker draws it; then the Remaster's banner is drawn
 *        at 4.5 times, longer than the PS1's, with its parchment over the PS1's.
 */
SPECIFICATION(draws_the_banner, "Character select pictures should draw the Remaster's banner with its parchment over the PS1's")
{
    when_the_picker_draws_one_of_its_parts();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == BANNER);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){-20, -2, 344, -2, -20, 64, 344, 64}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the banner's next sprite; when the picker draws it; then nothing is drawn for it, since the banner is
 *        drawn whole with the first.
 */
SPECIFICATION(draws_the_banner_once, "Character select pictures should draw the banner once, with its first sprite")
{
    s_rect[0] = 128;

    when_the_picker_draws_one_of_its_parts();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code != SPRITE_CODE);
}

/**
 * @brief Given the first hero's weapon list's frame; when the picker draws it; then the Remaster's window is drawn over
 *        it, as it is.
 */
SPECIFICATION(draws_the_weapon_window, "Character select pictures should draw the Remaster's window over the weapon list's frame")
{
    s_entry = LOM_HERO_SELECT_HERO0_LIST_FRAME;
    s_part_x = 16;
    s_part_y = 56;
    memcpy(s_rect, (int[4]){16, 56, 128, 128}, sizeof(s_rect));

    when_the_picker_draws_one_of_its_parts();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == WINDOW);
    CHECK(s_renderer_fake.quads[0].alpha == 0xFF);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){16, 56, 160, 56, 16, 184, 160, 184}, sizeof(int[8])) == 0);
}

/**
 * @brief Given an up arrow; when the picker draws it; then the Remaster's up arrow is drawn at the PS1's size on the
 *        middle of the PS1's, blended as the PS1's arrow sprite is set to, which adds it onto the window.
 */
SPECIFICATION(draws_the_up_arrow, "Character select pictures should draw the Remaster's up arrow on the PS1's")
{
    s_entry = LOM_HERO_SELECT_HERO0_UP_L;
    memcpy(s_rect, (int[4]){21, 60, 8, 12}, sizeof(s_rect));

    when_the_picker_draws_one_of_its_parts();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == ARROW_UP);
    CHECK(s_renderer_fake.quads[0].alpha == 0x80);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){20, 60, 30, 60, 20, 71, 30, 71}, sizeof(int[8])) == 0);
}

/**
 * @brief Given a down arrow; when the picker draws it; then the Remaster's down arrow is drawn at the PS1's size on the
 *        middle of the PS1's.
 */
SPECIFICATION(draws_the_down_arrow, "Character select pictures should draw the Remaster's down arrow on the PS1's")
{
    s_entry = LOM_HERO_SELECT_HERO1_DOWN_R;
    memcpy(s_rect, (int[4]){292, 171, 10, 12}, sizeof(s_rect));

    when_the_picker_draws_one_of_its_parts();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == ARROW_DOWN);
    CHECK(s_renderer_fake.quads[0].alpha == 0x80);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){292, 170, 302, 170, 292, 180, 302, 180}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the weapon icons; when the picker draws them; then they're the PS1's, which the Remaster has no art for.
 */
SPECIFICATION(keeps_the_ps1s_icons, "Character select pictures should keep the PS1's weapon icons")
{
    s_entry = LOM_HERO_SELECT_HERO0_ICONS;
    memcpy(s_rect, (int[4]){36, 64, 16, 112}, sizeof(s_rect));

    when_the_picker_draws_one_of_its_parts();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
