#include "lom_native_boundary.h"
#include "lom_native_draw.h"
#include "lom_native_env.h"
#include "lom_native_graphics.h"
#include "lom_native_remaster.h"
#include "lom_native_widescreen.h"
#include "main/display.h"

#include <libgpu.h>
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
#define ICONS 31
#define MOST_DISPLAYS 8

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static const char* const s_icon_labels[ICONS] = {
    "1p_male",     "1p_male_stat", "1p_female",  "1p_female_stat", "npc",       "skill",          "equip",     "pet",
    "pet_stat",    "pet_golem_stat", "golem",    "golem_logic",    "item",      "weapon",         "weapon_list", "armer",
    "armer_list",  "instr",        "instr_list", "artifact",       "weapon_stat", "armer_stat",   "instr_stat", "weapon_arm_stat",
    "return",      "diary",        "event",      "2p_male",        "2p_male_stat", "2p_female",   "2p_female_stat"};
static RemasterPicture s_background[] = {{"mainmenu_bg", 1920, 1080, 0x202840FFu, 0, NULL, 0, NULL}};
static RemasterPicture s_keys[] = {
    {"left", 26, 76, 0x111111FFu, 0, NULL, 0, NULL},
    {"mid", 40, 76, 0x222222FFu, 0, NULL, 0, NULL},
    {"right", 26, 76, 0x333333FFu, 0, NULL, 0, NULL},
};
static int s_widescreen = 1;
static unsigned s_displays[MOST_DISPLAYS][2];
static int s_display_count;

/**
 * @brief Put in a fake of each provider the ring menu uses, with the happy path's defaults: the Remaster in Steam's
 *        library with the menu's icons, background and key caps, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Give the fake one of the Remaster's picture files.
 * @param path The file.
 * @param pictures Its pictures.
 * @param count How many.
 */
static void the_remaster_has(const char* path, const RemasterPicture* pictures, int count)
{
    size_t size = 0;
    unsigned char* file = remaster_psb_picture_file(pictures, count, &size);
    remaster_files_provider_fake_add(&s_files_fake, path, file, size);
}

/**
 * @brief Note each place in VRAM the display is set to show, as its x and y, and its width and height.
 * @param boundary Which boundary the call crossed.
 * @param what The call.
 * @param a The place's x and y.
 * @param b Its width and height.
 */
static void note_display(LomBoundary boundary, unsigned what, unsigned a, unsigned b)
{
    if (boundary == LOM_BOUNDARY_GRAPHICS && what == LOM_GRAPHICS_SET_DISPLAY && s_display_count < MOST_DISPLAYS)
    {
        s_displays[s_display_count][0] = a;
        s_displays[s_display_count][1] = b;
        s_display_count++;
    }
}

/**
 * @brief Start the game with the launcher's settings and the player's Widescreen setting, open the ring menu, which is
 *        when it decides how it's laid out, then close it, as MENU does when the player leaves it for the field.
 */
static void when_the_menu_closes(void)
{
    static RemasterPicture icons[ICONS];

    for (int i = 0; i < ICONS; ++i)
    {
        icons[i] = (RemasterPicture){s_icon_labels[i], 153, 72, 0x10000000u + (unsigned)i, 0, NULL, 0, NULL};
    }

    the_remaster_has(DATA "micon_en.psb.m", icons, ICONS);
    the_remaster_has(DATA "system/image/mainmenu_bg.psb.m", s_background, 1);
    the_remaster_has(DATA "system/image/keytop.psb.m", s_keys, 3);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();
    lom_native_widescreen_set_enabled(s_widescreen);
    ResetGraph(0);
    lom_draw_menu_begin();
    lom_native_boundary_set_observer(note_display);
    lom_draw_menu_end();
    lom_native_boundary_set_observer(NULL);
}

/**
 * @brief Given the defaults, the menu laid out in the Remaster's two columns, which show its second frame at
 *        SCREEN_HEIGHT; when it closes; then the display is set to the field's two places, the top one and then
 *        VRAM_BACK_DISP_Y, so the renderer's wide pictures are the field's before it draws again.
 */
SPECIFICATION(shows_the_fields_places_again, "Ring menu should show the field's places in VRAM again when its two columns close")
{
    when_the_menu_closes();

    CHECK(s_display_count == 2);
    CHECK(s_displays[0][0] == 0 && s_displays[0][1] == ((unsigned)SCREEN_HEIGHT << 16 | SCREEN_WIDTH));
    CHECK(s_displays[1][0] == ((unsigned)VRAM_BACK_DISP_Y << 16) && s_displays[1][1] == ((unsigned)SCREEN_HEIGHT << 16 | SCREEN_WIDTH));
}

/**
 * @brief Given Widescreen off, the menu laid out as the PS1's, which shows its frames where the field does; when it
 *        closes; then the display is left alone.
 */
SPECIFICATION(leaves_the_display_after_the_ps1s, "Ring menu should leave the display alone when it closes from the PS1's layout")
{
    s_widescreen = 0;

    when_the_menu_closes();

    CHECK(s_display_count == 0);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
