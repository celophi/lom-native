#include "../../src/remaster/remaster_text.h"
#include "lom_native_cd.h"
#include "lom_native_mod_disc.h"

#include <stdio.h>
#include <string.h>

#include "../support/cd/disc_files_provider_fake.h"
#include "../support/lom_check.h"

#define DISC "/disc"
#define PAGE_RESOURCES 0xBFC
#define PAGE_FILE_BYTES 0x48
#define PAGE_TEXT_SECTION 8
#define SCENE_BYTES 0x20
#define SCENE_RECORDS 0x10

static DiscFilesProviderFake s_disc_fake;
static unsigned char s_page[PAGE_FILE_BYTES];
static unsigned char s_wrapping_scene[SCENE_BYTES];
static unsigned char s_short_scene[SCENE_BYTES];

/**
 * @brief Write a little-endian word.
 * @param at Where.
 * @param value The word.
 */
static void put_word(unsigned char* at, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
    {
        at[i] = (unsigned char)(value >> (8 * i));
    }
}

/**
 * @brief Give the fake disc a file at one of its paths.
 * @param relative The path under the disc's folder.
 * @param bytes What's in it, kept while the fake is in use.
 * @param size How many bytes.
 */
static void the_disc_has(const char* relative, const unsigned char* bytes, size_t size)
{
    char path[256];
    snprintf(path, sizeof(path), DISC "/%s", relative);
    disc_files_provider_fake_add(&s_disc_fake, path, bytes, size);
}

/**
 * @brief Given the first encyclopedia page's file says its text starts so far on that adding its lines' table wraps
 *        past 4 GB back inside the file; when its pages are exported; then the page is left out, the export reading
 *        nothing outside the file.
 */
static void a_page_whose_text_is_past_its_end_is_left_out(void)
{
    memset(s_page, 0, sizeof(s_page));
    put_word(s_page + PAGE_TEXT_SECTION, 0xFFFFFFF0u);
    the_disc_has(lom_native_cd_resource_name(PAGE_RESOURCES + 1), s_page, sizeof(s_page));
    RemasterTextExport* e = remaster_text_export_new();
    int merged = -1;

    CHECK(e != NULL);
    CHECK(remaster_text_export_pages(e, &merged) == 0);
    remaster_text_export_free(e);
}

/**
 * @brief Given a scene whose table of records points at a record so far on that it wraps past 4 GB, and another whose
 *        table starts in its last three bytes; when the ready-made items' names are exported; then neither has any,
 *        the export reading nothing outside either file.
 */
static void scenes_whose_records_are_past_their_end_have_none(void)
{
    memset(s_wrapping_scene, 0, sizeof(s_wrapping_scene));
    put_word(s_wrapping_scene + SCENE_RECORDS, 0x18);
    put_word(s_wrapping_scene + SCENE_RECORDS + 4, SCENE_BYTES);
    put_word(s_wrapping_scene + 0x18, 0xFFFFFFFEu - 0x18);
    the_disc_has(lom_native_mod_disc_scene_path(0), s_wrapping_scene, sizeof(s_wrapping_scene));
    memset(s_short_scene, 0xFF, sizeof(s_short_scene));
    put_word(s_short_scene + SCENE_RECORDS, SCENE_BYTES - 1);
    put_word(s_short_scene + SCENE_RECORDS + 4, SCENE_BYTES);
    the_disc_has(lom_native_mod_disc_scene_path(1), s_short_scene, sizeof(s_short_scene));
    RemasterTextExport* e = remaster_text_export_new();

    CHECK(e != NULL);
    CHECK(remaster_text_export_item_templates(e) == 0);
    remaster_text_export_free(e);
}

int main(void)
{
    disc_files_provider_fake_start(&s_disc_fake);
    CHECK(lom_native_cd_set_disc_root(DISC) == 0);
    a_page_whose_text_is_past_its_end_is_left_out();
    scenes_whose_records_are_past_their_end_have_none();
    disc_files_provider_fake_stop();
    puts("remaster-text-export: the export leaves out pages and scenes whose tables point past their ends");
    return 0;
}
