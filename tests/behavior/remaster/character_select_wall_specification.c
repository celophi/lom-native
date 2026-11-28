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
#define LEFT_WALL 0x806040FFu
#define RIGHT_WALL 0x604080FFu
#define MAN_LIGHT 0x101060FFu
#define WOMAN_LIGHT 0x602020FFu

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static const uint32_t s_wall_halves[] = {LEFT_WALL, RIGHT_WALL};
static RemasterPicture s_hero_pictures[] = {
    {"bg", 2880, 1080, 0, 2, s_wall_halves, 0, NULL},
    {"light_man", 2880, 1080, MAN_LIGHT, 0, NULL, 0, NULL},
    {"light_woman", 2880, 1080, WOMAN_LIGHT, 0, NULL, 0, NULL},
    {"weaponselect_window", 650, 584, 0x707070FFu, 0, NULL, 0, NULL},
    {"guidance_window", 1640, 299, 0xE0A858FFu, 0, NULL, 0, NULL},
    {"arrowu", 46, 48, 0xF000F0FFu, 0, NULL, 0, NULL},
    {"arrowd", 43, 45, 0xF000F0FFu, 0, NULL, 0, NULL},
};
static int s_hero_picture_count = 7;
static int s_hd_screens = 1;
static int s_switch = 1;
static int s_entry = LOM_HERO_SELECT_BACKGROUND;
static int s_part_x = -160;
static int s_part_y = 0;
static int s_rect[4] = {-160, 0, 128, 224};
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the hero picker's wall uses, with the happy path's defaults: the Remaster in
 *        Steam's library with the picker's art, and a renderer that can draw it.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Start the game with the launcher's settings, then have the hero picker build one sprite of a part of its wall
 *        from the PS1's picture, hand it to the port and draw it, as TITLE does each frame.
 */
static void when_the_picker_draws_part_of_its_wall(void)
{
    size_t size = 0;
    char hd_screens[8];
    unsigned char* file = remaster_psb_picture_file(s_hero_pictures, s_hero_picture_count, &size);
    remaster_files_provider_fake_add(&s_files_fake, HERO_FILE, file, size);
    snprintf(hd_screens, sizeof(hd_screens), "%d", s_hd_screens);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, hd_screens, 1);
    lom_native_remaster_initialize();

    if (!s_switch)
    {
        lom_native_remaster_set_switch(LOM_REMASTER_SWITCH_HERO_SELECT, 0);
    }

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, s_rect[0], s_rect[1]);
    setWH(&s_sprite, s_rect[2], s_rect[3]);
    setUV0(&s_sprite, 0, 0);
    lom_draw_hero_select_strip(&s_sprite.r0, s_entry, s_part_x, s_part_y);
    gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
}

/**
 * @brief Given the defaults, the wall's first sprite; when the picker draws it; then it's drawn from the left half of
 *        the Remaster's wall, which is the PS1's at 4.5 times, over the sprite.
 */
SPECIFICATION(draws_the_wall_from_the_remasters, "Character select wall should draw the Remaster's wall over the PS1's")
{
    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == LEFT_WALL);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){-160, 0, -32, 0, -160, 224, -32, 224}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the sprite across the wall's middle; when the picker draws it; then it's drawn from both halves of the
 *        Remaster's wall, which is too wide for one picture, meeting where the halves meet.
 */
SPECIFICATION(draws_across_both_halves, "Character select wall should draw a sprite across the wall's middle from both of its halves")
{
    s_rect[0] = 96;

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 2);
    CHECK(s_renderer_fake.quads[0].colour == LEFT_WALL && s_renderer_fake.quads[1].colour == RIGHT_WALL);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){96, 0, 160, 0, 96, 224, 160, 224}, sizeof(int[8])) == 0);
    CHECK(memcmp(s_renderer_fake.quads[1].xy, (int[8]){160, 0, 224, 0, 160, 224, 224, 224}, sizeof(int[8])) == 0);
}

/**
 * @brief Given a hero's portrait; when the picker draws it; then nothing is drawn for it, since the Remaster's wall has
 *        both heroes painted in its doors.
 */
SPECIFICATION(draws_no_portraits, "Character select wall should draw nothing for a portrait the Remaster's wall has painted in")
{
    s_entry = LOM_HERO_SELECT_HERO1_PORTRAIT;
    s_part_x = 184;
    s_part_y = 40;
    memcpy(s_rect, (int[4]){184, 40, 112, 152}, sizeof(s_rect));

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code != SPRITE_CODE);
}

/**
 * @brief Given the second hero chosen, and the first sprite of the PS1's darkening that leaves them lit; when the
 *        picker draws it; then the Remaster's light on them is drawn over the whole wall, not just the three quarters
 *        the PS1's covers, blended as the PS1's darkening is, at twice its colour, which takes off what the PS1's does.
 */
SPECIFICATION(lights_the_chosen_hero, "Character select wall should draw the Remaster's light on the chosen hero over the whole wall")
{
    s_entry = LOM_HERO_SELECT_HERO1_SELECTED;
    s_part_x = 0;
    s_rect[0] = 0;

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == WOMAN_LIGHT);
    CHECK(s_renderer_fake.quads[0].alpha == 0x80 && s_renderer_fake.quads[0].rgb == 0xFFFFFF);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){-160, 0, 480, 0, -160, 224, 480, 224}, sizeof(int[8])) == 0);
}

/**
 * @brief Given a later sprite of the PS1's darkening; when the picker draws it; then nothing is drawn for it, since the
 *        light is drawn whole with the first.
 */
SPECIFICATION(lights_once, "Character select wall should draw the light once, with the darkening's first sprite")
{
    s_entry = LOM_HERO_SELECT_HERO0_SELECTED;
    s_rect[0] = -32;

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code != SPRITE_CODE);
}

/**
 * @brief Given HD screens turned off; when the picker draws its wall; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_when_hd_screens_are_off, "Character select wall should keep the PS1's when HD screens are turned off")
{
    s_hd_screens = 0;

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

/**
 * @brief Given Character select turned off on F1's Remaster page; when the picker draws its wall; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_with_its_switch_off, "Character select wall should keep the PS1's when Character select is turned off")
{
    s_switch = 0;

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

/**
 * @brief Given the Remaster missing one of the picker's pictures; when the picker draws its wall; then it's the PS1's,
 *        so the screen is never half one and half the other.
 */
SPECIFICATION(keeps_the_ps1s_without_all_the_art, "Character select wall should keep the PS1's when the Remaster is missing any of its art")
{
    s_hero_picture_count = 6;

    when_the_picker_draws_part_of_its_wall();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
