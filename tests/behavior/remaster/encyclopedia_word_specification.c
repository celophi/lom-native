#include "lom_native_draw.h"
#include "lom_native_env.h"
#include "lom_native_remaster.h"
#include "lom_native_widescreen.h"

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
#define ZUKAN DATA "system/image/zukan/"
#define SPRITE_WORDS 4
#define SPRITE_CODE 0x64
#define LIT_WORD 0xE0E0FF
#define LIT 0xFFE0E0

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;

static RemasterPicture s_pictures[] = {
    {"zukan_bg", 1920, 1080, 0xF0D898FFu, 0, NULL, 0, NULL},       {"zukan_arr_l", 84, 46, 0xF0B030FFu, 0, NULL, 0, NULL},
    {"zukan_arr_r", 84, 46, 0xF0B030FFu, 0, NULL, 0, NULL},        {"zukan_page_up_icon", 57, 27, 0x8070E0FFu, 0, NULL, 0, NULL},
    {"zukan_page_down_icon", 57, 27, 0x8070E0FFu, 0, NULL, 0, NULL}, {"zukan_bar", 1300, 60, 0xF8A0F0FFu, 0, NULL, 0, NULL},
};
static int s_words_there = 1;
static int s_word = LOM_ZUKAN_WORD_PREVIOUS;
static int s_written;
static int s_width;
static SPRT s_sprite;

/**
 * @brief Put in a fake of each provider the encyclopedia's bar uses, with the happy path's defaults: the Remaster in
 *        Steam's library with the book's art, its English words for the bar, its Latin font without ○, its Japanese
 *        font with it, and a renderer that can draw them.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, REMASTER_FOLDER "/windata/hdmap");
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Give the fake the Remaster's English text file, with the encyclopedia's words for its bar in it or not.
 */
static void the_remaster_has_its_words(void)
{
    size_t size = 0;
    RemasterPsbBuilder* builder = malloc(sizeof(*builder));
    remaster_psb_start(builder);
    RemasterPsbNode* root = remaster_psb_object(builder);
    RemasterPsbNode* words = remaster_psb_add(root, "graphic_str", remaster_psb_object(builder));

    if (s_words_there)
    {
        remaster_psb_add(words, "zukan_b.png_label_001", remaster_psb_text(builder, "PREV."));
        remaster_psb_add(words, "zukan_b.png_label_002", remaster_psb_text(builder, "NEXT"));
        remaster_psb_add(words, "zukan_b.png_label_003", remaster_psb_text(builder, "<btn_cancel> BACK"));
    }
    else
    {
        remaster_psb_add(words, "font00.png_NewGame_Character_Select", remaster_psb_text(builder, "NEXT"));
    }

    unsigned char* file = remaster_psb_build(builder, root, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "text/EN_US.psb.m", file, size);
    free(builder);
}

/**
 * @brief Start the game with the launcher's settings and Widescreen on, open the encyclopedia, then have it build a
 *        sprite for one of its bar's words, lit as when it's pressed, hand it to the port and draw it, as ZUKAN does each
 *        frame.
 */
static void when_the_encyclopedia_writes_a_word(void)
{
    size_t size = 0;

    for (int i = 0; i < 6; ++i)
    {
        char path[256];
        unsigned char* file = remaster_psb_picture_file(&s_pictures[i], 1, &size);
        snprintf(path, sizeof(path), ZUKAN "%s.psb.m", s_pictures[i].label);
        remaster_files_provider_fake_add(&s_files_fake, path, file, size);
    }

    the_remaster_has_its_words();
    unsigned char* font = remaster_psb_font_file("P\0R\0E\0V\0.\0N\0X\0T\0B\0A\0C\0K\0 \0", 45, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_us.psb.m", font, size);
    unsigned char* symbols = remaster_psb_font_file("\xE2\x97\x8B\0", 52, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/font/font_jp.psb.m", symbols, size);
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_UI, "1", 1);
    lom_native_remaster_initialize();
    lom_native_widescreen_set_enabled(1);
    lom_draw_zukan_begin();
    setSprt(&s_sprite);
    setRGB0(&s_sprite, 0x80, 0x80, 0x80);
    setWH(&s_sprite, 0, 0);
    s_written = lom_draw_zukan_word(&s_sprite.r0, s_word, 20, 222, LOM_CARDS_ALIGN_LEFT, LIT_WORD, &s_width);

    if (s_written)
    {
        gpu_draw(&s_sprite.r0, SPRITE_WORDS, sizeof(SPRT), 1);
    }

    lom_draw_zukan_end();
}

/**
 * @brief Given the defaults, PREV.; when the encyclopedia writes it; then it's the Remaster's word in its font, from
 *        where it's asked, a 4.5th of the font's size and in the colour asked, and its width is given for laying the bar
 *        out.
 */
SPECIFICATION(writes_the_remasters_word, "Encyclopedia word should write the Remaster's word in its font in the colour asked")
{
    when_the_encyclopedia_writes_a_word();

    CHECK(s_written);
    CHECK(s_renderer_fake.quad_count == 1);
    CHECK(s_renderer_fake.quads[0].rgb == LIT);
    CHECK(s_renderer_fake.quads[0].xy[0] == 20);
    CHECK(s_width == s_renderer_fake.quads[0].xy[2] - s_renderer_fake.quads[0].xy[0]);
    CHECK(s_width == 51);
}

/**
 * @brief Given BACK, which the Remaster writes after its cancel button's mark; when the encyclopedia writes it; then
 *        it's written with ○, the North American disc's cancel button, from the Remaster's Japanese font, which has it.
 */
SPECIFICATION(writes_back_with_the_cancel_button, "Encyclopedia word should write BACK after the cancel button's ○")
{
    s_word = LOM_ZUKAN_WORD_BACK;

    when_the_encyclopedia_writes_a_word();

    CHECK(s_written);
    CHECK(s_renderer_fake.quad_count == 1);
}

/**
 * @brief Given the Remaster's text without the encyclopedia's words; when it writes one; then it's left to the PS1's
 *        sprite for it.
 */
SPECIFICATION(leaves_a_word_the_remaster_hasnt_got, "Encyclopedia word should leave a word the Remaster hasn't got to the PS1's")
{
    s_words_there = 0;

    when_the_encyclopedia_writes_a_word();

    CHECK(!s_written);
    CHECK(s_renderer_fake.quad_count == 0);
    CHECK(s_sprite.code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
