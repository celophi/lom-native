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
#define HERO_FILE REMASTER_FOLDER "/windata/hero_select.psb.m"
#define FIRST_HEROS_WEAPONS 160

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_hero_pictures[] = {
    {"bg", 2880, 1080, 0x806040FFu, 0, NULL, 0, NULL},
    {"light_man", 2880, 1080, 0x101060FFu, 0, NULL, 0, NULL},
    {"light_woman", 2880, 1080, 0x602020FFu, 0, NULL, 0, NULL},
    {"weaponselect_window", 650, 584, 0x707070FFu, 0, NULL, 0, NULL},
    {"guidance_window", 1640, 299, 0xE0A858FFu, 0, NULL, 0, NULL},
    {"arrowu", 46, 48, 0xF000F0FFu, 0, NULL, 0, NULL},
    {"arrowd", 43, 45, 0xA000F0FFu, 0, NULL, 0, NULL},
};
static int s_switch = 1;
static int s_renderer_draws_hd = 1;
static int s_wide;
static int s_slide;

/**
 * @brief Put in a fake of each provider the hero picker uses, with the happy path's defaults: the Remaster in Steam's
 *        library with the picker's art, and a renderer that can draw it.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have the hero picker start a frame: ask whether it's wide,
 *        and how far to slide the first hero's weapon window, the picker slid all the way to it, outside a wide frame.
 */
static void when_the_picker_starts_a_frame(void)
{
    size_t size = 0;
    unsigned char* file = remaster_psb_picture_file(s_hero_pictures, 7, &size);
    remaster_files_provider_fake_add(&s_files_fake, HERO_FILE, file, size);

    if (!s_renderer_draws_hd)
    {
        hd_renderer_provider_fake_without_hd(&s_renderer_fake);
    }

    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_HERO_SELECT, 0);
    }

    s_wide = lom_remaster_hero_select_wide();
    s_slide = lom_draw_hero_select_slide(LOM_HERO_SELECT_HERO0_LIST_FRAME, FIRST_HEROS_WEAPONS);
}

/**
 * @brief Given the defaults, the Remaster's picker art and a renderer that can draw it; when the picker starts a frame;
 *        then it's wide, since the Remaster's wall reaches past a wide frame's sides, and outside a wide frame the
 *        weapon window slides as far as the PS1's does.
 */
SPECIFICATION(is_wide_with_the_remasters_art, "Character select should be wide with the Remaster's art and slide as the PS1's outside a wide frame")
{
    when_the_picker_starts_a_frame();

    CHECK(s_wide);
    CHECK(s_slide == FIRST_HEROS_WEAPONS);
}

/**
 * @brief Given Character select turned off on F1's Remaster page; when the picker starts a frame; then it isn't wide,
 *        as the PS1's isn't.
 */
SPECIFICATION(keeps_the_ps1_view_with_its_switch_off, "Character select should keep the PS1's view when Character select is turned off")
{
    s_switch = 0;

    when_the_picker_starts_a_frame();

    CHECK(!s_wide);
    CHECK(s_slide == FIRST_HEROS_WEAPONS);
}

/**
 * @brief Given a renderer that can't draw the Remaster's pictures; when the picker starts a frame; then it isn't wide.
 */
SPECIFICATION(keeps_the_ps1_view_without_hd_pictures, "Character select should keep the PS1's view when the renderer can't draw the Remaster's art")
{
    s_renderer_draws_hd = 0;

    when_the_picker_starts_a_frame();

    CHECK(!s_wide);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
