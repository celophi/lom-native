#include "lom_native_cd.h"
#include "lom_native_mod_disc.h"
#include "lom_native_remaster.h"
#include "lom_native_text.h"
#include "lom_native_text_export.h"
#include "lom_native_text_pack.h"

#include "../../src/data/overlay_tables.h"
#include "../../src/remaster/remaster_text.h"
#include "common/memory_map.h"
#include "common/saved_game.h"
#include "main/cd_resources.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCENE_ROOM (512 * 1024)
#define MIN_STRINGS 20000
#define ITEM_TYPES 36
#define ITEM_MATERIALS 64
#define SHOWN_FAILURES 10
#define PAGE_LINES 12
#define PAGE_RESOURCES 0xBFC
#define PAGE_WORDS 4096
#define MIN_PAGES 600
#define ITEM_TEMPLATE_RECORDS 5
#define MIN_TEMPLATES 160

typedef struct
{
    int page, remaster;
} EncyclopediaPage;

static const EncyclopediaPage s_pages[] = {
#include "../../src/remaster/remaster_encyclopedia_table.inc"
};

static unsigned char* s_font;
static size_t s_font_size;
static int s_failures;
static int s_checked;

/**
 * @brief Read a little-endian word.
 * @param at Where it is.
 * @return The word.
 */
static uint32_t word_at(const unsigned char* at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

/**
 * @brief Read one of the disc's files and unpack it.
 * @param path Its path on the disc.
 * @param size Set to its unpacked size.
 * @return Its bytes, to free, or NULL when it can't be read.
 */
static unsigned char* read_unpacked(const char* path, size_t* size)
{
    size_t packed_size;
    unsigned char* packed = lom_native_mod_disc_read(path, &packed_size);
    unsigned char* data = packed ? lom_native_mod_disc_unpack(packed, packed_size, size) : NULL;
    free(packed);
    return data;
}

/**
 * @brief Check a string the language pack put in is the disc's own, its runs of letters spelled out; or, with @p kept,
 *        the disc's as it is.
 * @param where What the string is, for the report.
 * @param index Which string.
 * @param own The disc's.
 * @param own_limit Where the disc's buffer ends.
 * @param got The one now there.
 * @param got_limit Where its buffer ends.
 * @param kept Whether the string stays the disc's own, as the strings of a table that isn't words do.
 */
static void same_text(const char* where, int index, const unsigned char* own, const unsigned char* own_limit, const unsigned char* got,
                      const unsigned char* got_limit, int kept)
{
    unsigned char spelled[MAX_STRING_BYTES + 1];
    const unsigned char* expected = own;
    int length = remaster_text_ps1_length(own, own_limit);

    if (!kept && remaster_text_spell_runs(s_font, s_font_size, own, own_limit, spelled, sizeof(spelled)) == 0)
    {
        expected = spelled;
        length = remaster_text_ps1_length(spelled, spelled + sizeof(spelled));
    }

    ++s_checked;

    if (got + length <= got_limit && memcmp(got, expected, (size_t)length) == 0)
    {
        return;
    }

    if (s_failures++ < SHOWN_FAILURES)
    {
        fprintf(stderr, "%s %d isn't the disc's own text with the pack on\n", where, index);
    }
}

/**
 * @brief Check every string of each scene comes back as the disc's own with the exported pack in use, the way the game
 *        reads a scene: except the few that can't be written as markup, which stay the disc's.
 * @return How many scenes were read.
 */
static int scenes_come_back(void)
{
    static unsigned char loaded[SCENE_ROOM];
    int scenes = 0;

    for (int i = 0;; ++i)
    {
        const char* path = lom_native_mod_disc_scene_path(i);
        size_t size;

        if (!path)
        {
            break;
        }

        unsigned char* own = lom_native_mod_disc_read(path, &size);

        if (!own || size < HEADER_WORDS * 4 || size > SCENE_ROOM / 2)
        {
            free(own);
            continue;
        }

        memcpy(loaded, own, size);
        const int32_t loaded_size = lom_remaster_text_scene(path, loaded, (int32_t)size, sizeof(loaded));
        const uint32_t start = word_at(own + STRINGS_WORD * 4), end = word_at(own + (STRINGS_WORD + 1) * 4);
        const uint32_t got_start = word_at(loaded + STRINGS_WORD * 4), got_end = word_at(loaded + (STRINGS_WORD + 1) * 4);
        const int count = start < end && end <= size ? (own[start] | own[start + 1] << 8) / 2 : 0;

        for (int s = 0; s < count && loaded_size > 0 && got_end <= (uint32_t)loaded_size; ++s)
        {
            const uint32_t offset = own[start + s * 2] | own[start + s * 2 + 1] << 8;
            const uint32_t got_offset = loaded[got_start + s * 2] | loaded[got_start + s * 2 + 1] << 8;
            const int kept = strncmp(path, "ANA/MAPINFO/DMY_MAP", 19) == 0;

            if (offset < end - start)
            {
                same_text(path, s, own + start + offset, own + end, loaded + got_start + got_offset, loaded + got_end, kept);
            }
        }

        scenes += count > 0;
        free(own);
    }

    return scenes;
}

/**
 * @brief Check each table of one of the game's text resources comes back as the disc's own with the exported pack in
 *        use, through the copy the game draws from; the tables that aren't words stay as they are. The card screens'
 *        four copies of their words, and the menus', shops' and GOSUB's item names, are exported once, so this also
 *        shows they're the same.
 * @param place Where the resource is.
 * @return 0, or -1 when it can't be read.
 */
static int resource_comes_back(const LomTextResourcePlace* place)
{
    void* (*const copies[])(void*) = {lom_native_text_menu, lom_native_text_shop, lom_native_text_gosub, lom_native_text_field_ui, lom_native_text_card,
                                      lom_native_text_card, lom_native_text_card, lom_native_text_card,  lom_native_text_zukan};
    static const char* const order[] = {"menu", "shop", "gosub", "field_ui", "card", "card_cload", "card_niki", "card_addhero", "zukan"};
    size_t size;
    int tables = 0;
    const char* const* names = remaster_text_resource_names(place->name, &tables);
    unsigned char* data = read_unpacked(place->path, &size);
    int which = -1;

    for (int i = 0; i < (int)(sizeof(order) / sizeof(order[0])); ++i)
    {
        which = strcmp(order[i], place->name) == 0 ? i : which;
    }

    if (!data || !names || which < 0)
    {
        free(data);
        return -1;
    }

    unsigned char* own = data + place->offset[LOM_GAME_US];
    const unsigned char* copy = copies[which](own);

    for (int t = 0; t < (tables ? tables : 1); ++t)
    {
        const unsigned char* own_table = tables ? own + word_at(own + 4 + t * 4) : own;
        const unsigned char* copy_table = tables ? copy + word_at(copy + 4 + t * 4) : copy;
        const int count = (own_table[0] | own_table[1] << 8) / 2;
        char where[64];
        snprintf(where, sizeof(where), "%s's %s", place->path, names[t] ? names[t] : "table");

        for (int i = 0; i < count; ++i)
        {
            const unsigned char* own_string = own_table + (own_table[i * 2] | own_table[i * 2 + 1] << 8);
            const unsigned char* copy_string = copy_table + (copy_table[i * 2] | copy_table[i * 2 + 1] << 8);
            same_text(where, i, own_string, data + size, copy_string, copy_string + MAX_STRING_BYTES, !names[t]);
        }
    }

    free(data);
    return 0;
}

/**
 * @brief Check each made item's name, a material's and a type's, comes back as the disc's own with the exported pack
 *        in use, its words joined as the disc joins them, by the pack's "{material}{type}".
 * @return 0, or -1 when the workshop's names can't be read.
 */
static int made_item_names_come_back(void)
{
    size_t size;
    unsigned char* scene = lom_native_mod_disc_read("ANA/MAPINFO/MHM_ALC0.IMG", &size);
    const unsigned char* parts = NULL;

    if (!scene || size <= 0x28)
    {
        free(scene);
        return -1;
    }

    const uint32_t records = word_at(scene + 0x10), next = word_at(scene + 0x14);

    for (uint32_t i = 0; records < next && next <= size && i < word_at(scene + records) / 4 && !parts; ++i)
    {
        const uint32_t at = records + word_at(scene + records + i * 4);
        parts = at + 4 + (ITEM_TYPES + ITEM_MATERIALS) * 2 <= next && (scene[at] | scene[at + 1] << 8) == 8 ? scene + at + 4 : NULL;
    }

    for (int type = 0; parts && type < ITEM_TYPES; ++type)
    {
        const char* type_name = (const char*)parts + (parts[type * 2] | parts[type * 2 + 1] << 8);

        for (int material = 0; *type_name && material < ITEM_MATERIALS; ++material)
        {
            const int entry = ITEM_TYPES + material;
            const char* material_name = (const char*)parts + (parts[entry * 2] | parts[entry * 2 + 1] << 8);
            unsigned char name[64];

            if (!*material_name || strlen(material_name) + strlen(type_name) >= sizeof(name))
            {
                continue;
            }

            snprintf((char*)name, sizeof(name), "%s%s", material_name, type_name);
            const unsigned char* drawn = lom_native_text_item_name(name);
            same_text("made item", type * ITEM_MATERIALS + material, name, name + strlen((const char*)name) + 1, drawn, drawn + MAX_STRING_BYTES, 0);
        }
    }

    free(scene);
    return parts ? 0 : -1;
}

/**
 * @brief Write a page's words in a line, the room around them taken out: each gap, line break or run of spaces one
 *        space.
 * @param lines The page's lines.
 * @param spell Whether to spell out their runs of letters first, as the disc's own lines need.
 * @param out Where to write them.
 * @param room Bytes at @p out.
 * @return 0, or -1 when a line can't be read or they don't fit.
 */
static int page_words(const unsigned char* const lines[PAGE_LINES], int spell, char* out, size_t room)
{
    size_t length = 0;
    int gap = 0;

    for (int i = 0; i < PAGE_LINES; ++i)
    {
        unsigned char spelled[MAX_STRING_BYTES + 1];
        const unsigned char* c = lines[i];

        if (spell && remaster_text_spell_runs(s_font, s_font_size, lines[i], lines[i] + MAX_STRING_BYTES, spelled, sizeof(spelled)) != 0)
        {
            return -1;
        }

        for (c = spell ? spelled : c; *c != 0 && *c != 6;)
        {
            const size_t bytes = 1 + (*c < ' ' ? (size_t)remaster_text_argument_bytes(*c) : 0);

            if (*c == ' ' || *c == 0x80 || (*c >= 8 && *c <= 11) || *c == 19)
            {
                gap = length > 0;
                c += bytes;
                continue;
            }

            if (length + bytes + 2 > room)
            {
                return -1;
            }

            if (gap)
            {
                out[length++] = ' ';
                gap = 0;
            }

            memcpy(out + length, c, bytes);
            length += bytes;
            c += bytes;
        }

        gap = length > 0;
    }

    out[length] = 0;
    return 0;
}

/**
 * @brief Say whether a page is the one exported for its page in the Remaster, of those the Remaster made one: the page
 *        with the Remaster's number, or else the first.
 * @param index The page's place in s_pages.
 * @return 1 when it is.
 */
static int page_exported(size_t index)
{
    const EncyclopediaPage* page = &s_pages[index];

    for (size_t k = 0; k < sizeof(s_pages) / sizeof(s_pages[0]) && page->page != page->remaster; ++k)
    {
        if (k != index && s_pages[k].remaster == page->remaster && (s_pages[k].page == s_pages[k].remaster || s_pages[k].page < page->page))
        {
            return 0;
        }
    }

    return 1;
}

/**
 * @brief Check each encyclopedia page exported for its page in the Remaster is laid out again, beside its picture, in
 *        its 12 lines, with the disc's own words in the disc's order.
 * @return How many pages were checked.
 */
static int pages_come_back(void)
{
    int pages = 0;

    for (size_t i = 0; i < sizeof(s_pages) / sizeof(s_pages[0]); ++i)
    {
        const int resource = PAGE_RESOURCES + s_pages[i].page;
        const char* path = lom_native_cd_resource_name(resource);
        const unsigned char* ps1[PAGE_LINES];
        const unsigned char* lines[PAGE_LINES];
        static char own[PAGE_WORDS], drawn[PAGE_WORDS];
        size_t size = 0;
        unsigned char* data = page_exported(i) && path ? lom_native_mod_disc_read(path, &size) : NULL;
        const uint32_t section = data && size > 8 ? word_at(data + 8) : 0;

        if (!data || section + PAGE_LINES * 2 > size)
        {
            free(data);
            continue;
        }

        for (int line = 0; line < PAGE_LINES; ++line)
        {
            ps1[line] = data + section + (data[section + line * 2] | data[section + line * 2 + 1] << 8);
        }

        ++s_checked;
        ++pages;

        if (!lom_native_text_encyclopedia(resource, ps1, lines) || page_words(ps1, 1, own, sizeof(own)) != 0 ||
            page_words(lines, 0, drawn, sizeof(drawn)) != 0 || strcmp(own, drawn) != 0)
        {
            if (s_failures++ < SHOWN_FAILURES)
            {
                fprintf(stderr, "encyclopedia page %d isn't the disc's own words in its 12 lines with the pack on\n", s_pages[i].page);
            }
        }

        free(data);
    }

    return pages;
}

/**
 * @brief Write a page's text with each "a" outside a tag as "á", which the pack's letters draw as wide as "a".
 * @param text The page, in the Remaster's markup.
 * @return The page with its accents, to free, or NULL when there's no memory.
 */
static char* with_accents(const char* text)
{
    char* out = malloc(strlen(text) * 2 + 1);
    size_t length = 0;
    int in_tag = 0;

    for (const char* c = text; out && *c; ++c)
    {
        in_tag = *c == '<' ? 1 : *c == '>' ? 0 : in_tag;

        if (*c == 'a' && !in_tag)
        {
            memcpy(out + length, "\xC3\xA1", 2);
            length += 2;
        }
        else
        {
            out[length++] = *c;
        }
    }

    if (out)
    {
        out[length] = 0;
    }

    return out;
}

/**
 * @brief Check a line drawn from the accented pack is the English one with "á" for each "a".
 * @param english The line drawn from the exported pack.
 * @param accented The one drawn from the accented pack.
 * @param letter The byte after TEXT_EXTRA that stands for "á".
 * @return 1 when it is.
 */
static int same_line_but_accents(const unsigned char* english, const unsigned char* accented, int letter)
{
    for (;;)
    {
        if (accented[0] == TEXT_EXTRA && accented[1] && accented[1] == letter && *english == 'a')
        {
            accented += 2;
            ++english;
            continue;
        }

        if (*english != *accented)
        {
            return 0;
        }

        if (*english == 0)
        {
            return 1;
        }

        ++english;
        ++accented;
    }
}

/**
 * @brief Check the encyclopedia lays out a page with accented letters by their width: with each "a" of the exported
 *        pages turned into "á", which is drawn as wide, each page comes out in the same lines as the English.
 * @param pack The exported pack.
 * @return How many pages were checked, or -1 when the accented pack can't be made.
 */
static int accented_pages_lay_out_the_same(const LomTextPack* pack)
{
    enum
    {
        PAGE_COUNT = sizeof(s_pages) / sizeof(s_pages[0]),
        LINE_BYTES = 256
    };

    LomTextPackTable* tables = malloc(pack->table_count * sizeof(*tables));
    LomTextPackString* strings = NULL;
    LomTextPackTable* pages_table = NULL;
    unsigned char (*english)[PAGE_LINES][LINE_BYTES] = calloc(PAGE_COUNT, sizeof(*english));
    char* drawn = calloc(PAGE_COUNT, 1);
    const int letter = remaster_text_letter_index(0xE1);
    int pages = 0, failed = !tables || !english || !drawn || letter < 0;

    for (size_t t = 0; !failed && t < pack->table_count; ++t)
    {
        tables[t] = pack->tables[t];
        pages_table = strcmp(tables[t].name, "jt") == 0 ? &tables[t] : pages_table;
    }

    strings = !failed && pages_table ? calloc(pages_table->count, sizeof(*strings)) : NULL;
    failed |= !strings;

    for (size_t i = 0; !failed && i < pages_table->count; ++i)
    {
        strings[i].key = pages_table->strings[i].key;
        strings[i].text = with_accents(pages_table->strings[i].text);
        failed |= !strings[i].text;
    }

    LomTextPack accented = *pack;
    accented.tables = tables;

    if (!failed)
    {
        pages_table->strings = strings;
    }

    for (int pass = 0; !failed && pass < 2; ++pass)
    {
        lom_native_text_pack_use(pass == 0 ? pack : &accented);

        for (size_t i = 0; i < PAGE_COUNT; ++i)
        {
            const int resource = PAGE_RESOURCES + s_pages[i].page;
            const char* path = lom_native_cd_resource_name(resource);
            const unsigned char* ps1[PAGE_LINES];
            const unsigned char* lines[PAGE_LINES];
            size_t size = 0;
            unsigned char* data = (pass == 0 || drawn[i]) && page_exported(i) && path ? lom_native_mod_disc_read(path, &size) : NULL;
            const uint32_t section = data && size > 8 ? word_at(data + 8) : 0;

            if (!data || section + PAGE_LINES * 2 > size)
            {
                free(data);
                continue;
            }

            for (int line = 0; line < PAGE_LINES; ++line)
            {
                ps1[line] = data + section + (data[section + line * 2] | data[section + line * 2 + 1] << 8);
            }

            const int ok = lom_native_text_encyclopedia(resource, ps1, lines);

            for (int line = 0; pass == 0 && ok && line < PAGE_LINES; ++line)
            {
                snprintf((char*)english[i][line], LINE_BYTES, "%s", (const char*)lines[line]);
            }

            drawn[i] = pass == 0 ? (char)ok : drawn[i];
            int same = ok;

            for (int line = 0; pass == 1 && same && line < PAGE_LINES; ++line)
            {
                same = same_line_but_accents(english[i][line], lines[line], letter);
            }

            if (pass == 1)
            {
                ++s_checked;
                ++pages;
            }

            if (pass == 1 && !same && s_failures++ < SHOWN_FAILURES)
            {
                fprintf(stderr, "encyclopedia page %d isn't laid out like the English with its a's as á\n", s_pages[i].page);
            }

            free(data);
        }
    }

    for (size_t i = 0; strings && i < pages_table->count; ++i)
    {
        free((char*)strings[i].text);
    }

    free(strings);
    free(tables);
    free(english);
    free(drawn);
    return failed ? -1 : pages;
}

/**
 * @brief Check each of the ready-made items' names in the scenes' tables of them comes back as the disc's own with the
 *        exported pack in use, from the pack's names for them: the ones the Remaster names, each found once.
 * @return How many were found.
 */
static int templates_come_back(void)
{
    int found = 0;

    for (int i = 0;; ++i)
    {
        const char* path = lom_native_mod_disc_scene_path(i);
        size_t size = 0;

        if (!path)
        {
            break;
        }

        unsigned char* scene = lom_native_mod_disc_read(path, &size);
        const uint32_t records = scene && size > 0x18 ? word_at(scene + 0x10) : 0, next = scene && size > 0x18 ? word_at(scene + 0x14) : 0;
        const uint32_t count = records < next && next <= size ? word_at(scene + records) / 4 : 0;

        for (uint32_t r = 0; r < count && records + r * 4 + 4 <= next; ++r)
        {
            const uint32_t at = records + word_at(scene + records + r * 4);
            const uint32_t templates = at + 4 <= next && (scene[at] | scene[at + 1] << 8) == ITEM_TEMPLATE_RECORDS ? (scene[at + 2] | scene[at + 3] << 8) : 0;

            for (uint32_t t = 0; t < templates && at + 4 + (t + 1) * sizeof(FieldItemRecord) <= next; ++t)
            {
                unsigned char name[FIELD_ITEM_NAME_LENGTH + 1] = {0};
                memcpy(name, scene + at + 4 + t * sizeof(FieldItemRecord), FIELD_ITEM_NAME_LENGTH);
                const unsigned char* drawn = lom_native_text_item_name(name);

                if (drawn != name)
                {
                    ++found;
                    same_text("ready-made item", (int)t, name, name + sizeof(name), drawn, drawn + MAX_STRING_BYTES, 0);
                }
            }
        }

        free(scene);
    }

    return found;
}

/**
 * @brief Export the North American disc's text into a language pack and put it in use, and check the game's text is
 *        then the disc's own: every scene's strings, every table of words, every encyclopedia page, and every ready-made
 *        and made item's name; and that the pages are laid out the same with each "a" written as "á".
 * @param argc 2.
 * @param argv The disc.
 * @return 0, 1 when some text didn't come back, or 2 when the test couldn't run.
 */
int main(int argc, char** argv)
{
    if (argc != 2 || lom_native_cd_set_disc_root(argv[1]) != 0)
    {
        return 2;
    }

    s_font = read_unpacked(lom_native_cd_resource_name(CD_RES_FIELD_FONT), &s_font_size);
    LomTextPack* pack = lom_native_text_export();
    size_t strings = 0;

    for (size_t t = 0; pack && t < pack->table_count; ++t)
    {
        strings += pack->tables[t].count;
    }

    if (!s_font || !pack || strings < MIN_STRINGS)
    {
        fprintf(stderr, "the disc's text didn't export: %zu strings\n", strings);
        return 2;
    }

    if (s_font_size > (size_t)(RESIDENT_STATE_ADDRESS - FONT_ADDRESS))
    {
        fprintf(stderr, "FIELD's font is bigger than its room\n");
        return 2;
    }

    memcpy((void*)FONT_ADDRESS, s_font, s_font_size);
    lom_native_text_pack_use(pack);
    const int scenes = scenes_come_back();
    const int pages = pages_come_back();
    const int templates = templates_come_back();
    int unread = 0;

    for (uint32_t i = 0; i < lom_text_resource_count(); ++i)
    {
        unread |= resource_comes_back(lom_text_resource_at(i));
    }

    unread |= made_item_names_come_back();
    const int accented = accented_pages_lay_out_the_same(pack);
    lom_native_text_pack_use(NULL);
    lom_native_text_export_free(pack);
    free(s_font);

    if (unread || scenes < 900 || pages < MIN_PAGES || accented < MIN_PAGES)
    {
        fprintf(stderr, "some of the disc couldn't be read: %d scenes, %d encyclopedia pages, %d with accents\n", scenes, pages, accented);
        return 2;
    }

    if (templates < MIN_TEMPLATES)
    {
        fprintf(stderr, "only %d of the ready-made items' names came from the pack\n", templates);
        ++s_failures;
    }

    printf("Text export %s: %zu strings exported, %d checked across %d scenes, %d encyclopedia pages (%d again with accents), %d ready-made "
           "items, the tables and made items; %d not the disc's own\n",
           s_failures ? "failed" : "passed", strings, s_checked, scenes, pages, accented, templates, s_failures);
    return s_failures ? 1 : 0;
}
