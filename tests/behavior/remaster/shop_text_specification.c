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
#define TEXT_NORMAL 4

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_frame[] = {{"shop_win", 256, 256, 0xC8A040FFu, 0, NULL, 0, NULL}};
static int s_in_the_shop = 1;
static int s_switch = 1;
static int s_written;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the shop's lettering uses, with the happy path's defaults: the Remaster in
 *        Steam's library with its shop frame and its font, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have a line of text written, "Buy", the way the shop's
 *        files write all of theirs (common/hd_text.h), in a frame of the shop or not, and draw it.
 */
static void when_the_shop_writes_a_line(void)
{
    size_t size = 0;
    unsigned char* frame = remaster_psb_picture_file(s_frame, 1, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/image/shop_win.psb.m", frame, size);
    unsigned char* font = remaster_psb_font_file("B\0u\0y\0", 45, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_us.psb.m", font, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_SHOP, 0);
    }

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, 40, 2);

    if (s_in_the_shop)
    {
        lom_draw_shop_begin();
    }

    s_written = lom_draw_text_hd() && lom_draw_text(&s_sprite.r0, (const unsigned char*)"Buy", TEXT_NORMAL, 40, 12, LOM_CARDS_ALIGN_LEFT, NULL, NULL);
    lom_draw_shop_end();

    if (s_written)
    {
        gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
    }
}

/**
 * @brief Given the defaults, a frame of the shop; when it writes a line; then it's written in the Remaster's font.
 */
SPECIFICATION(writes_in_the_remasters_font, "Shop text should be written in the Remaster's font while the shop draws")
{
    when_the_shop_writes_a_line();

    CHECK(s_written);
    CHECK(s_renderer_fake.quad_count == 1);
}

/**
 * @brief Given the line written outside a frame of the shop; when it's written; then it's left to the PS1's font.
 */
SPECIFICATION(leaves_other_text_alone, "Shop text should leave text outside the shop in the PS1's font")
{
    s_in_the_shop = 0;

    when_the_shop_writes_a_line();

    CHECK(!s_written);
    CHECK(s_renderer_fake.quad_count == 0);
}

/**
 * @brief Given Shops turned off on F1's Remaster page; when the shop writes a line; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Shop text should stay in the PS1's font when Shops is turned off")
{
    s_switch = 0;

    when_the_shop_writes_a_line();

    CHECK(!s_written);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
