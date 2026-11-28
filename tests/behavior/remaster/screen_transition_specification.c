#include "lom_native_boundary.h"
#include "lom_native_env.h"
#include "lom_native_graphics.h"
#include "lom_native_remaster.h"
#include "main/display.h"
#include "main/screen_transition.h"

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

#define REMASTER_FOLDER "/steam/steamapps/common/Legend of Mana"
#define BOTH_BUFFERS_HEIGHT (VRAM_BACK_DISP_Y + SCREEN_HEIGHT)

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;
static int s_whole_remaster = 1;
static int s_fills;
static unsigned s_last_fill[2];

/**
 * @brief Put in a fake of each provider a change of screen uses, with the happy path's defaults: the Remaster in
 *        Steam's library, and a renderer that can draw pictures.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Note each area of video memory filled, the last one's place and size.
 * @param boundary Which boundary the call crossed.
 * @param what The call.
 * @param a The area's x and y.
 * @param b Its width and height.
 */
static void note_fill(LomBoundary boundary, unsigned what, unsigned a, unsigned b)
{
    if (boundary == LOM_BOUNDARY_GRAPHICS && what == LOM_GRAPHICS_FILL)
    {
        s_fills++;
        s_last_fill[0] = a;
        s_last_fill[1] = b;
    }
}

/**
 * @brief Start the game with the launcher's settings and the player's choice of the whole Remaster in the in-game
 *        menu, then change screens with a fade, as the game does between the hero picker and name entry.
 */
static void when_the_screen_changes(void)
{
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();
    lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_ALL, s_whole_remaster);
    ResetGraph(0);
    lom_native_boundary_set_observer(note_fill);
    screen_transition(0);
    lom_native_boundary_set_observer(NULL);
}

/**
 * @brief Given the defaults, the Remaster in use; when the screen changes; then it fades the last frame as the Remaster
 *        does, and then both of the display buffers are filled black, so the next screen doesn't show the one the fade
 *        didn't darken before it draws.
 */
SPECIFICATION(blackens_both_buffers, "Screen transition should leave both display buffers black after the Remaster's fade")
{
    when_the_screen_changes();

    CHECK(s_renderer_fake.quad_count > 0);
    CHECK(s_fills > 0);
    CHECK(s_last_fill[0] == 0);
    CHECK(s_last_fill[1] == ((unsigned)BOTH_BUFFERS_HEIGHT << 16 | SCREEN_WIDTH));
}

/**
 * @brief Given the whole Remaster turned off; when the screen changes; then it's the PS1's fade, which darkens both
 *        buffers itself, and nothing else is filled.
 */
SPECIFICATION(leaves_the_ps1s_fade_alone, "Screen transition should leave the PS1's fade as it was without the Remaster")
{
    s_whole_remaster = 0;

    when_the_screen_changes();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_fills == 0);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
