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
#define SPRITE_CODE 0x64
#define WEAPONS 11
#define CAPTION_COLOUR 0xFFFFFF
#define JAPANESE_CAPTION_COLOUR 0x684830
#define NAME_COLOUR 0xF8F8F8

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
static const char* s_english_names[WEAPONS] = {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K"};
static const char* const s_name_keys[WEAPONS] = {
    "font00.png_NewGame_Weapon_Select_001", "font00.png_NewGame_Weapon_Select_002", "font00.png_NewGame_Weapon_Select_003",
    "font00.png_NewGame_Weapon_Select_004", "font00.png_NewGame_Weapon_Select_005", "font00.png_NewGame_Weapon_Select_006",
    "font00.png_NewGame_Weapon_Select_007", "font00.png_NewGame_Weapon_Select_008", "font00.png_NewGame_Weapon_Select_009",
    "font00.png_NewGame_Weapon_Select_010", "font00.png_NewGame_Weapon_Select_011"};
static int s_english_name_count = WEAPONS;
static int s_english_words = 1;
static int s_text = 0;
static int s_entry = LOM_HERO_SELECT_CAPTION;
static int s_part_x = 80;
static int s_part_y = 18;
static int s_rect[4] = {80, 18, 128, 16};
static int s_v = 0;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the hero picker's words use, with the happy path's defaults: the Remaster in
 *        Steam's library with the picker's art, its font and its English words, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Give the fake one of the Remaster's text files with the hero picker's words in it.
 * @param path The file.
 * @param heroes The caption over the heroes.
 * @param weapons The caption over the weapons.
 * @param names The weapons' names.
 * @param count How many of them it has.
 */
static void the_remaster_has_words(const char* path, const char* heroes, const char* weapons, const char* const names[], int count)
{
    size_t size = 0;
    RemasterPsbBuilder* builder = malloc(sizeof(*builder));
    remaster_psb_start(builder);
    RemasterPsbNode* root = remaster_psb_object(builder);
    RemasterPsbNode* words = remaster_psb_add(root, "graphic_str", remaster_psb_object(builder));
    remaster_psb_add(words, "font00.png_NewGame_Character_Select", remaster_psb_text(builder, heroes));
    remaster_psb_add(words, "font00.png_NewGame_Equipment_Select", remaster_psb_text(builder, weapons));

    for (int i = 0; i < count; ++i)
    {
        remaster_psb_add(words, s_name_keys[i], remaster_psb_text(builder, names[i]));
    }

    unsigned char* file = remaster_psb_build(builder, root, &size);
    remaster_files_provider_fake_add(&s_files_fake, path, file, size);
    free(builder);
}

/**
 * @brief Start the game with the launcher's settings, then have the hero picker build one sprite of its caption or of
 *        a hero's weapons' names from the PS1's pictures, hand it to the port and draw it, as TITLE does each frame.
 */
static void when_the_picker_writes_its_words(void)
{
    size_t size = 0;
    char text[8];
    unsigned char* pictures = remaster_psb_picture_file(s_hero_pictures, 7, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "hero_select.psb.m", pictures, size);
    unsigned char* font = remaster_psb_font_file("A\0B\0C\0D\0E\0F\0G\0H\0I\0J\0K\0X\0Y\0Z\0Q\0", 45, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_us.psb.m", font, size);

    if (s_english_words)
    {
        the_remaster_has_words(DATA "text/EN_US.psb.m", "XY", "XYZ", s_english_names, s_english_name_count);
    }

    the_remaster_has_words(DATA "text/DE_DE.psb.m", "XYZQ", "Q", s_english_names, WEAPONS);
    the_remaster_has_words(DATA "text/JA_JP.psb.m", "XY", "XYZ", s_english_names, WEAPONS);
    unsigned char* japanese_font = remaster_psb_font_file("X\0Y\0Z\0", 45, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_jp.psb.m", japanese_font, size);
    snprintf(text, sizeof(text), "%d", s_text);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    setenv(LOM_ENV_REMASTER_TEXT, text, 1);
    lom_native_remaster_initialize();

    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setXY0(&s_sprite, s_rect[0], s_rect[1]);
    setWH(&s_sprite, s_rect[2], s_rect[3]);
    setUV0(&s_sprite, 16, s_v);
    lom_draw_hero_select_strip(&s_sprite.r0, s_entry, s_part_x, s_part_y);
    gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
}

/**
 * @brief Given the defaults, the caption over the heroes; when the picker writes it; then the Remaster's English words
 *        for it are written in its font, in white, on the middle of the banner and the PS1's baseline.
 */
SPECIFICATION(writes_the_heroes_caption, "Character select words should write the Remaster's caption over the heroes on the banner")
{
    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == hd_renderer_fake_written(CAPTION_COLOUR));
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){150, 17, 171, 17, 150, 33, 171, 33}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the caption over the weapons, the PS1's second row of captions; when the picker writes it; then it's
 *        the Remaster's words for the weapons, on the middle of the banner.
 */
SPECIFICATION(writes_the_weapons_caption, "Character select words should write the Remaster's caption over the weapons")
{
    s_v = 16;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){145, 17, 176, 17, 145, 33, 176, 33}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the Remaster's text in German; when the picker writes its caption; then it's the Remaster's German.
 */
SPECIFICATION(writes_in_the_text_language, "Character select words should be in the language of the Remaster's text when it's in use")
{
    s_text = LOM_REMASTER_TEXT_GERMAN;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){140, 17, 181, 17, 140, 33, 181, 33}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the Remaster's text in Japanese; when the picker writes its caption; then it's written in the brown of
 *        the Remaster's own Japanese captions, in its Japanese font.
 */
SPECIFICATION(writes_japanese_in_its_own_brown, "Character select words should write the Japanese caption in the brown of the Remaster's own")
{
    s_text = LOM_REMASTER_TEXT_JAPANESE;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].colour == hd_renderer_fake_written(JAPANESE_CAPTION_COLOUR));
}

/**
 * @brief Given the caption's next sprite; when the picker writes it; then nothing is drawn for it, since the caption is
 *        written whole with the first.
 */
SPECIFICATION(writes_the_caption_once, "Character select words should write the caption once, with its first sprite")
{
    s_rect[0] = 208;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code != SPRITE_CODE);
}

/**
 * @brief Given a hero's weapons' names, the list at its top; when the picker writes them; then each is the Remaster's
 *        word in its font, in white, one a row from where the PS1's start, as many as the list shows.
 */
SPECIFICATION(writes_a_name_a_row, "Character select words should write the Remaster's weapon names a row each, as many as the list shows")
{
    s_entry = LOM_HERO_SELECT_HERO0_NAMES;
    s_part_x = 52;
    s_part_y = 64;
    memcpy(s_rect, (int[4]){52, 64, 96, 112}, sizeof(s_rect));
    s_v = 32;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 7);
    CHECK(s_renderer_fake.quads[0].colour == hd_renderer_fake_written(NAME_COLOUR));
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){63, 64, 74, 64, 63, 80, 74, 80}, sizeof(int[8])) == 0);
    CHECK(memcmp(s_renderer_fake.quads[6].xy, (int[8]){63, 160, 74, 160, 63, 176, 74, 176}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the list scrolled half a row; when the picker writes its names; then the rows at its top and bottom are
 *        cut off where the list ends.
 */
SPECIFICATION(cuts_names_at_the_list, "Character select words should cut the weapon names off where the list ends")
{
    s_entry = LOM_HERO_SELECT_HERO1_NAMES;
    s_part_x = 52;
    s_part_y = 64;
    memcpy(s_rect, (int[4]){52, 64, 96, 112}, sizeof(s_rect));
    s_v = 40;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 8);
    CHECK(memcmp(s_renderer_fake.quads[0].xy, (int[8]){63, 64, 74, 64, 63, 72, 74, 72}, sizeof(int[8])) == 0);
    CHECK(memcmp(s_renderer_fake.quads[7].xy, (int[8]){63, 168, 74, 168, 63, 176, 74, 176}, sizeof(int[8])) == 0);
}

/**
 * @brief Given the Remaster missing one of the weapons' names; when the picker writes them; then they're the PS1's, so
 *        the list is never half one and half the other.
 */
SPECIFICATION(keeps_the_ps1s_names_without_them_all, "Character select words should keep the PS1's weapon names when the Remaster is missing one")
{
    s_entry = LOM_HERO_SELECT_HERO0_NAMES;
    memcpy(s_rect, (int[4]){52, 64, 96, 112}, sizeof(s_rect));
    s_v = 32;
    s_english_name_count = WEAPONS - 1;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

/**
 * @brief Given the Remaster without its English words; when the picker writes its caption; then it's the PS1's.
 */
SPECIFICATION(keeps_the_ps1s_caption_without_words, "Character select words should keep the PS1's caption when the Remaster hasn't the words")
{
    s_english_words = 0;

    when_the_picker_writes_its_words();

    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
