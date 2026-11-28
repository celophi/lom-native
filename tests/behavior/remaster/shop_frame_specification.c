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
#define FRAME_FILE REMASTER_FOLDER "/windata/system/image/shop_win.psb.m"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define BORDER_SPRITES 12
#define FRAME 0xC8A040FFu

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_frame_picture[] = {{"shop_win", 256, 256, FRAME, 0, NULL, 0, NULL}};
static int s_frame_pictures = 1;
static int s_switch = 1;
static int s_in_the_shop = 1;
static int s_frame[4] = {40, 60, 100, 50};
static int s_drawn;
static SPRT s_sprites[BORDER_SPRITES];

/**
 * @brief Put in a fake of each provider the shop's windows use, with the happy path's defaults: the Remaster in Steam's
 *        library with its shop frame, and a renderer that can draw it.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have FIELD build one of its menu frames' border from tiles
 *        of its frame texture, in a frame of the shop or not, hand it to the port and draw it, as the shop does for
 *        each of its windows each frame.
 */
static void when_a_menu_frame_is_drawn(void)
{
    size_t size = 0;
    unsigned char* file = remaster_psb_picture_file(s_frame_picture, s_frame_pictures, &size);
    remaster_files_provider_fake_add(&s_files_fake, FRAME_FILE, file, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_SHOP, 0);
    }

    for (int i = 0; i < BORDER_SPRITES; ++i)
    {
        setSprt(&s_sprites[i]);
        setRGB0(&s_sprites[i], 0x80, 0x80, 0x80);
        setXY0(&s_sprites[i], s_frame[0] + i * 8, s_frame[1]);
        setWH(&s_sprites[i], 8, 8);
    }

    if (s_in_the_shop)
    {
        lom_draw_shop_begin();
    }

    s_drawn = lom_draw_field_menu_frame(&s_sprites[0].r0, sizeof(SPRT), BORDER_SPRITES, s_frame[0], s_frame[1], s_frame[2], s_frame[3]);
    lom_draw_shop_end();
    gpu_draw(&s_sprites[0].r0, SPRITE_WORDS, sizeof(SPRT), BORDER_SPRITES);
}

/**
 * @brief Check one of the quads drawn covers a rectangle.
 * @param index Which quad.
 * @param x0 The rectangle's left.
 * @param y0 Its top.
 * @param x1 Its right.
 * @param y1 Its bottom.
 */
static void covers(int index, int x0, int y0, int x1, int y1)
{
    CHECK(memcmp(s_renderer_fake.quads[index].xy, (int[8]){x0, y0, x1, y0, x0, y1, x1, y1}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the defaults, a window's frame in a frame of the shop; when it's drawn; then the Remaster's shop frame is
 *        drawn in nine pieces, its bar on the window's edge, its corners at 4.5 times and its edges and middle stretched
 *        between them, none of the PS1's tiles are left, and the game is told to leave its fill out.
 */
SPECIFICATION(draws_the_remasters_frame, "Shop frame should draw the Remaster's frame over a shop window's and leave the PS1's fill out")
{
    when_a_menu_frame_is_drawn();

    CHECK(s_drawn);
    CHECK(s_renderer_fake.quad_count == 9);
    CHECK(s_renderer_fake.quads[0].colour == FRAME);
    covers(0, 37, 57, 43, 63);
    covers(4, 43, 63, 137, 107);
    covers(8, 137, 107, 143, 113);

    for (int i = 0; i < BORDER_SPRITES; ++i)
    {
        CHECK(s_sprites[i].code != SPRITE_CODE);
    }
}

/**
 * @brief Given a menu frame drawn outside a frame of the shop; when it's drawn; then it's the PS1's, with its fill.
 */
SPECIFICATION(keeps_the_ps1s_outside_the_shop, "Shop frame should keep the PS1's for FIELD's other menus")
{
    s_in_the_shop = 0;

    when_a_menu_frame_is_drawn();

    CHECK(!s_drawn);
    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

/**
 * @brief Given Shops turned off on F1's Remaster page; when a shop window's frame is drawn; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Shop frame should keep the PS1's when Shops is turned off")
{
    s_switch = 0;

    when_a_menu_frame_is_drawn();

    CHECK(!s_drawn);
    CHECK(s_renderer_fake.quad_count == 0);
}

/**
 * @brief Given the Remaster without its shop frame; when a shop window's frame is drawn; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_without_the_art, "Shop frame should keep the PS1's when the Remaster hasn't got its frame")
{
    s_frame_pictures = 0;

    when_a_menu_frame_is_drawn();

    CHECK(!s_drawn);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
