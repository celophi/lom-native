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
#define QUAD_WORDS 9
#define SPRITE_CODE 0x64
#define FRAME_PIECES 12
#define PANEL 0xE0D088FFu
#define ONE_LINE_PANEL 0xD8C880FFu
#define NARROW_PANEL 0xC8B870FFu

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_window_pictures[] = {
    {"wide_3line", 1384, 306, PANEL, 0, NULL, 0, NULL},
    {"forwardpage_on", 70, 32, 0xF0A020FFu, 0, NULL, 0, NULL},
    {"wide_1line", 1384, 150, ONE_LINE_PANEL, 0, NULL, 0, NULL},
    {"narrow_3line", 1240, 306, NARROW_PANEL, 0, NULL, 0, NULL},
};
static int s_window_picture_count = 4;
static int s_switch = 1;
static int s_opening = 0;
static int s_frame[4] = {20, 150, 300, 64};
static int s_window[2] = {300, 64};
static SPRT s_sprites[FRAME_PIECES];
static POLY_FT4 s_quads[FRAME_PIECES];

/**
 * @brief Put in a fake of each provider a text window's frame uses, with the happy path's defaults: the Remaster in
 *        Steam's library with its dialog boxes, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have one of FIELD's text windows build its frame from tiles
 *        of its window texture, as sprites on screen or, while it opens, as warped quads, hand it to the port and draw
 *        it, as FIELD does each frame.
 */
static void when_a_text_window_draws_its_frame(void)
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

    for (int i = 0; i < FRAME_PIECES; ++i)
    {
        setSprt(&s_sprites[i]);
        setRGB0(&s_sprites[i], 0x80, 0x80, 0x80);
        setXY0(&s_sprites[i], s_frame[0] + i * 8, s_frame[1]);
        setWH(&s_sprites[i], 8, 8);
        SetPolyFT4(&s_quads[i]);
        setRGB0(&s_quads[i], 0x80, 0x80, 0x80);
        setXYWH(&s_quads[i], s_frame[0] + i * 8, s_frame[1], 8, 8);
    }

    if (s_opening)
    {
        lom_draw_text_window_frame(&s_quads[0].r0, QUAD_WORDS, sizeof(POLY_FT4), FRAME_PIECES, s_frame[0], s_frame[1], s_frame[2], s_frame[3], s_window[0],
                                   s_window[1]);
        gpu_draw(&s_quads[0].r0, QUAD_WORDS, sizeof(POLY_FT4), FRAME_PIECES);
    }
    else
    {
        lom_draw_text_window_frame(&s_sprites[0].r0, SPRITE_WORDS, sizeof(SPRT), FRAME_PIECES, s_frame[0], s_frame[1], s_frame[2], s_frame[3], s_window[0],
                                   s_window[1]);
        gpu_draw(&s_sprites[0].r0, SPRITE_WORDS, sizeof(SPRT), FRAME_PIECES);
    }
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
 * @brief Given the defaults, a window's frame on screen; when it's drawn; then the Remaster's box is drawn over it in
 *        nine pieces, its corners at 4.5 times and its edges and middle stretched between them, as it is, and none of
 *        the PS1's tiles are left.
 */
SPECIFICATION(draws_the_remasters_box, "Dialog box frame should draw the Remaster's box stretched over the window's frame")
{
    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quad_count == 9);
    CHECK(s_renderer_fake.quads[0].colour == PANEL && s_renderer_fake.quads[0].rgb == 0x808080 && s_renderer_fake.quads[0].alpha == 0xFF);
    covers(0, 20, 150, 30, 160);
    covers(4, 30, 160, 310, 204);
    covers(8, 310, 204, 320, 214);

    for (int i = 0; i < FRAME_PIECES; ++i)
    {
        CHECK(s_sprites[i].code != SPRITE_CODE);
    }
}

/**
 * @brief Given a three-line window still opening, its frame warped quads in a small rectangle; when it's drawn; then
 *        the window's own box is drawn over the rectangle, its corners made small enough to fit, and with no room
 *        between them for its middle row, just its top and bottom.
 */
SPECIFICATION(draws_the_box_while_it_opens, "Dialog box frame should draw the window's Remaster box over it as it opens")
{
    s_opening = 1;
    memcpy(s_frame, (int[4]){100, 100, 12, 8}, sizeof(s_frame));

    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quad_count == 6);
    CHECK(s_renderer_fake.quads[0].colour == PANEL);
    covers(0, 100, 100, 104, 104);
    covers(5, 108, 104, 112, 108);
}

/**
 * @brief Given a window with one line; when its frame is drawn; then it's the Remaster's one-line box.
 */
SPECIFICATION(draws_the_box_with_the_windows_lines, "Dialog box frame should draw the Remaster's box with as many lines as the window")
{
    memcpy(s_frame, (int[4]){20, 150, 300, 32}, sizeof(s_frame));
    memcpy(s_window, (int[2]){300, 32}, sizeof(s_window));

    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quad_count == 9);
    CHECK(s_renderer_fake.quads[0].colour == ONE_LINE_PANEL);
}

/**
 * @brief Given a window narrower than the Remaster's wide box, nearer its narrow one; when its frame is drawn; then it's
 *        the narrow one.
 */
SPECIFICATION(draws_the_box_nearest_the_windows_width, "Dialog box frame should draw the Remaster's box nearest the window's width")
{
    memcpy(s_frame, (int[4]){20, 150, 260, 64}, sizeof(s_frame));
    memcpy(s_window, (int[2]){260, 64}, sizeof(s_window));

    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quads[0].colour == NARROW_PANEL);
}

/**
 * @brief Given a window with four lines and the Remaster without its four-line box; when its frame is drawn; then it's
 *        the three-line one, stretched.
 */
SPECIFICATION(draws_the_three_line_box_without_the_windows, "Dialog box frame should draw the three-line box when the Remaster hasn't got the window's")
{
    memcpy(s_frame, (int[4]){20, 150, 300, 80}, sizeof(s_frame));
    memcpy(s_window, (int[2]){300, 80}, sizeof(s_window));

    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quad_count == 9);
    CHECK(s_renderer_fake.quads[0].colour == PANEL);
}

/**
 * @brief Given Dialog boxes turned off on F1's Remaster page; when a window's frame is drawn; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Dialog box frame should keep the PS1's when Dialog boxes is turned off")
{
    s_switch = 0;

    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

/**
 * @brief Given the Remaster without its page arrow; when a window's frame is drawn; then it's the PS1's, so a window is
 *        never half one and half the other.
 */
SPECIFICATION(keeps_the_ps1s_without_all_the_art, "Dialog box frame should keep the PS1's when the Remaster is missing any of its art")
{
    s_window_picture_count = 1;

    when_a_text_window_draws_its_frame();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
