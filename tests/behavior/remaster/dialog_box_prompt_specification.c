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
#define WINDOW_FILE REMASTER_FOLDER "/windata/message_window.psb.m"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define ARROW 0xF0A020FFu
#define DARK_ARROW 0x603010FFu
#define PUSHED_ARROW 0xC08018FFu

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_window_pictures[] = {
    {"wide_3line", 1384, 306, 0xE0D088FFu, 0, NULL, 0, NULL},
    {"forwardpage_on", 70, 32, ARROW, 0, NULL, 0, NULL},
    {"forwardpage_off", 70, 32, DARK_ARROW, 0, NULL, 0, NULL},
    {"forwardpage_push", 70, 32, PUSHED_ARROW, 0, NULL, 0, NULL},
};
static int s_window_picture_count = 4;
static int s_frame = 0;
static int s_switch = 1;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider a text window's prompt uses, with the happy path's defaults: the Remaster in
 *        Steam's library with its dialog boxes, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have one of FIELD's text windows build the prompt it shows
 *        when there's more to read, a 16 by 8 sprite below the middle of its text in one of its frames, hand it to the
 *        port and draw it, as FIELD does each frame.
 */
static void when_a_text_window_shows_its_prompt(void)
{
    size_t size = 0;
    unsigned char* file = remaster_psb_picture_file(s_window_pictures, s_window_picture_count, &size);
    remaster_files_provider_fake_add(&s_files_fake, WINDOW_FILE, file, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_DIALOG, 0);
    }

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, 112, 200);
    setWH(&s_sprite, 16, 8);
    lom_draw_text_window_prompt(&s_sprite.r0, s_frame);
    gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
}

/**
 * @brief Given the defaults; when a window shows its prompt; then the Remaster's page arrow is drawn where the PS1's
 *        is, at the PS1's size, on the middle of its height, as it is.
 */
SPECIFICATION(draws_the_page_arrow, "Dialog box prompt should draw the Remaster's page arrow where the PS1's is")
{
    when_a_text_window_shows_its_prompt();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == ARROW && s_renderer_fake.quads[0].alpha == 0xFF);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){112, 200, 128, 200, 112, 207, 128, 207}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the prompt in its second frame, dark as it blinks; when a window shows it; then the Remaster's dark
 *        arrow is drawn in the same place.
 */
SPECIFICATION(blinks_as_the_ps1s_does, "Dialog box prompt should blink between the Remaster's lit and dark arrows as the PS1's does")
{
    s_frame = 1;

    when_a_text_window_shows_its_prompt();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == DARK_ARROW);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){112, 200, 128, 200, 112, 207, 128, 207}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the prompt in its third frame, as the button to read on is pressed; when a window shows it; then the
 *        Remaster's arrow pushed in is drawn.
 */
SPECIFICATION(pushes_in_on_the_button, "Dialog box prompt should push the Remaster's arrow in when the button is pressed")
{
    s_frame = 2;

    when_a_text_window_shows_its_prompt();

    CHECK(s_renderer_fake.quads[0].colour == PUSHED_ARROW);
}

/**
 * @brief Given the Remaster with only its lit arrow; when a window shows its prompt dark; then the lit one is drawn.
 */
SPECIFICATION(draws_the_lit_arrow_without_the_others, "Dialog box prompt should draw the lit arrow when the Remaster hasn't got the others")
{
    s_frame = 1;
    s_window_picture_count = 2;

    when_a_text_window_shows_its_prompt();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == ARROW);
}

/**
 * @brief Given Dialog boxes turned off on F1's Remaster page; when a window shows its prompt; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Dialog box prompt should keep the PS1's when Dialog boxes is turned off")
{
    s_switch = 0;

    when_a_text_window_shows_its_prompt();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
