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
#define IMAGES REMASTER_FOLDER "/windata/system/image/"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define UP 0xD0B060FFu
#define DOWN 0xB09040FFu

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_up[] = {{"shop_arrow_up", 37, 69, UP, 0, NULL, 0, NULL}};
static RemasterPicture s_down[] = {{"shop_arrow_down", 37, 69, DOWN, 0, NULL, 0, NULL}};
static RemasterPicture s_frame[] = {{"shop_win", 256, 256, 0xC8A040FFu, 0, NULL, 0, NULL}};
static int s_arrow_up = 1;
static int s_switch = 1;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the shop's scroll arrows use, with the happy path's defaults: the Remaster in
 *        Steam's library with its shop frame and arrows, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Add one of the Remaster's picture files.
 * @param path Where it is.
 * @param picture What's in it.
 */
static void the_remaster_has(const char* path, const RemasterPicture* picture)
{
    size_t size = 0;
    unsigned char* file = remaster_psb_picture_file(picture, 1, &size);
    remaster_files_provider_fake_add(&s_files_fake, path, file, size);
}

/**
 * @brief Start the game with the launcher's settings, then in a frame of the shop have FIELD build one of its menu
 *        scroll arrows, an 8 by 16 sprite on the middle of where it goes, hand it to the port and draw it, as the shop
 *        does when its list has more above or below.
 */
static void when_the_shop_draws_a_scroll_arrow(void)
{
    the_remaster_has(IMAGES "shop_win.psb.m", s_frame);
    the_remaster_has(IMAGES "shop_arrow_up.psb.m", s_up);
    the_remaster_has(IMAGES "shop_arrow_down.psb.m", s_down);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_SHOP, 0);
    }

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, 96, 72);
    setWH(&s_sprite, 8, 16);
    lom_draw_shop_begin();
    lom_draw_field_menu_arrow(&s_sprite.r0, sizeof(SPRT), 1, 100, 80, s_arrow_up);
    lom_draw_shop_end();
    gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
}

/**
 * @brief Given the defaults, the arrow up; when the shop draws it; then the Remaster's arrow up is drawn on the middle
 *        of where the PS1's is, at a 4.5th of its size.
 */
SPECIFICATION(draws_the_remasters_arrow, "Shop arrow should draw the Remaster's scroll arrow where the PS1's is")
{
    when_the_shop_draws_a_scroll_arrow();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == UP);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){96, 73, 104, 73, 96, 88, 104, 88}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the arrow down; when the shop draws it; then it's the Remaster's arrow down.
 */
SPECIFICATION(draws_the_arrow_down, "Shop arrow should draw the Remaster's arrow down for the PS1's")
{
    s_arrow_up = 0;

    when_the_shop_draws_a_scroll_arrow();

    CHECK(s_renderer_fake.quads[0].colour == DOWN);
}

/**
 * @brief Given Shops turned off on F1's Remaster page; when the shop draws an arrow; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Shop arrow should keep the PS1's when Shops is turned off")
{
    s_switch = 0;

    when_the_shop_draws_a_scroll_arrow();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
