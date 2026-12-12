#include "lom_native_cd.h"
#include "lom_native_mod_disc.h"
#include "lom_native_text_export.h"
#include "lom_native_text_pack.h"
#include "remaster_text.h"
#include "../cd/disc_files_provider.h"
#include "../data/overlay_tables.h"
#include "main/cd_resources.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MARKUP_BYTES (MAX_STRING_BYTES * 8 + 1)
#define FONT_RUN_OFFSETS 0x1558
#define FONT_RUNS 0x1580
#define FIRST_RUN 20
#define LAST_SHORT_RUN 30
#define EXTENDED_RUN 31
#define PREFIXED_RUN 18

typedef struct
{
    char* name;
    LomTextPackString* strings;
    size_t count, room;
} ExportTable;

struct RemasterTextExport
{
    ExportTable* tables;
    size_t count, room;
    size_t table;
    int repeat;
    int failed;
    int strings;
    int differences;
    unsigned char* font;
    size_t font_size;
};

/**
 * @brief Copy a string onto the heap.
 * @param s The string.
 * @return The copy, or NULL when there's no memory.
 */
static char* copy_text(const char* s)
{
    const size_t length = strlen(s) + 1;
    char* copy = malloc(length);

    if (copy)
    {
        memcpy(copy, s, length);
    }

    return copy;
}

int remaster_text_export_table(RemasterTextExport* e, const char* name)
{
    for (size_t i = 0; i < e->count; ++i)
    {
        if (strcmp(e->tables[i].name, name) == 0)
        {
            e->table = i;
            e->repeat = 1;
            return 1;
        }
    }

    if (e->count == e->room)
    {
        const size_t room = e->room ? e->room * 2 : 64;
        ExportTable* tables = realloc(e->tables, room * sizeof(*tables));

        if (!tables)
        {
            e->failed = 1;
            return -1;
        }

        e->tables = tables;
        e->room = room;
    }

    ExportTable* table = &e->tables[e->count];
    memset(table, 0, sizeof(*table));

    if (!(table->name = copy_text(name)))
    {
        e->failed = 1;
        return -1;
    }

    e->table = e->count++;
    e->repeat = 0;
    return 0;
}

void remaster_text_export_text(RemasterTextExport* e, const char* key, const char* text)
{
    if (e->failed || e->table >= e->count)
    {
        return;
    }

    ExportTable* table = &e->tables[e->table];

    for (size_t i = 0; e->repeat && i < table->count; ++i)
    {
        if (strcmp(table->strings[i].key, key) == 0)
        {
            e->differences += strcmp(table->strings[i].text, text) != 0;
            return;
        }
    }

    if (table->count == table->room)
    {
        const size_t room = table->room ? table->room * 2 : 32;
        LomTextPackString* strings = realloc(table->strings, room * sizeof(*strings));

        if (!strings)
        {
            e->failed = 1;
            return;
        }

        table->strings = strings;
        table->room = room;
    }

    char* const key_copy = copy_text(key);
    char* const text_copy = copy_text(text);

    if (!key_copy || !text_copy)
    {
        free(key_copy);
        free(text_copy);
        e->failed = 1;
        return;
    }

    table->strings[table->count].key = key_copy;
    table->strings[table->count].text = text_copy;
    ++table->count;
    ++e->strings;
}

/**
 * @brief Find one of the runs of letters the North American disc packs its text with, in FIELD's font: " the", "ing ".
 * @param font FIELD's font, unpacked.
 * @param font_size Its size.
 * @param index The run's number: its code for codes 20 to 30, otherwise 31 and the byte after code 31.
 * @param run Set to its letters.
 * @param length Set to how many there are.
 * @return 0, or -1 when the font has no such run or it isn't only letters.
 */
static int glyph_run(const unsigned char* font, size_t font_size, unsigned index, const unsigned char** run, size_t* length)
{
    const size_t table = FONT_RUN_OFFSETS + (size_t)index * 2;

    if (!font || table + 2 > font_size)
    {
        return -1;
    }

    const size_t at = FONT_RUNS + (size_t)(font[table] | font[table + 1] << 8);
    size_t n = 0;

    while (at + n < font_size && font[at + n] != TEXT_END)
    {
        if (font[at + n] < 0x20)
        {
            return -1;
        }

        ++n;
    }

    if (at + n >= font_size)
    {
        return -1;
    }

    *run = font + at;
    *length = n;
    return 0;
}

int remaster_text_spell_runs(const unsigned char* font, size_t font_size, const unsigned char* s, const unsigned char* limit, unsigned char* out, size_t room)
{
    size_t n = 0;

    while (s < limit)
    {
        const unsigned code = *s;
        int index = -1, space = 0, used = 1;

        if ((code >= FIRST_RUN && code <= LAST_SHORT_RUN && code != TEXT_EXTRA) || ((code == EXTENDED_RUN || code == PREFIXED_RUN) && s + 1 < limit))
        {
            used = code == PREFIXED_RUN ? 3 : code == EXTENDED_RUN ? 2 : 1;
            space = code == PREFIXED_RUN && s[1] == 0;
            index = code <= LAST_SHORT_RUN && code != PREFIXED_RUN ? (int)code : s[used - 1] + EXTENDED_RUN;
        }

        if (index >= 0)
        {
            const unsigned char* run;
            size_t length;

            if (s + used > limit || glyph_run(font, font_size, (unsigned)index, &run, &length) != 0 || n + (size_t)space + length + 1 > room)
            {
                return -1;
            }

            if (space)
            {
                out[n++] = ' ';
            }

            memcpy(out + n, run, length);
            n += length;
            s += used;
            continue;
        }

        const int bytes = 1 + remaster_text_argument_bytes(code);

        if (s + bytes > limit || n + (size_t)bytes + 1 > room)
        {
            return -1;
        }

        memcpy(out + n, s, (size_t)bytes);
        n += (size_t)bytes;
        s += bytes;

        if (code == TEXT_END || code == TEXT_FINISH)
        {
            return 0;
        }
    }

    return -1;
}

int remaster_text_export_spell(const RemasterTextExport* e, const unsigned char* ps1, const unsigned char* limit, unsigned char* out, size_t room)
{
    return remaster_text_spell_runs(e->font, e->font_size, ps1, limit, out, room);
}

int remaster_text_export_ps1(RemasterTextExport* e, const char* key, const unsigned char* ps1, const unsigned char* limit)
{
    static char markup[MARKUP_BYTES];
    static unsigned char spelled[MAX_STRING_BYTES + 1];

    if (remaster_text_spell_runs(e->font, e->font_size, ps1, limit, spelled, sizeof(spelled)) != 0)
    {
        if (!remaster_text_listening())
        {
            fprintf(stderr, "[lom-native] Text %s %s has a run of letters the font doesn't, so it's left out.\n",
                    e->table < e->count ? e->tables[e->table].name : "?", key);
        }

        return -1;
    }

    if (remaster_text_markup(spelled, spelled + sizeof(spelled), markup, sizeof(markup)) < 0)
    {
        fprintf(stderr, "[lom-native] Text %s %s can't be written as markup, so it's left out.\n", e->table < e->count ? e->tables[e->table].name : "?", key);
        return -1;
    }

    remaster_text_export_text(e, key, markup);
    return 0;
}

unsigned char* remaster_text_read_disc_file(const char* path, size_t* size)
{
    char full[PATH_SIZE];
    const LomDiscFilesProvider* disc_files = lom_disc_files_provider();
    const int written = snprintf(full, sizeof(full), "%s/%s", lom_native_cd_get_disc_root(), path);

    *size = 0;
    return written > 0 && (size_t)written < sizeof(full) ? disc_files->read(disc_files->context, full, size) : NULL;
}

/**
 * @brief Write the strings of one of the game's scene files: a table named for the file, its strings keyed by their
 *        number. An empty string is left out, since leaving it out keeps it empty.
 * @param e The export.
 * @param path The file's path on the disc.
 * @return 0, or -1 when it can't be read or has no strings.
 */
static int export_scene(RemasterTextExport* e, const char* path)
{
    char name[32], key[16];
    size_t size;
    const char* base = strrchr(path, '/');
    size_t length = 0;
    base = base ? base + 1 : path;

    for (; base[length] && base[length] != '.' && length + 1 < sizeof(name); ++length)
    {
        name[length] = (char)(base[length] >= 'A' && base[length] <= 'Z' ? base[length] - 'A' + 'a' : base[length]);
    }

    name[length] = 0;
    unsigned char* data = remaster_text_read_disc_file(path, &size);

    if (!data || size < HEADER_WORDS * 4)
    {
        free(data);
        return -1;
    }

    const uint32_t start = remaster_text_read_word(data + STRINGS_WORD * 4), end = remaster_text_read_word(data + (STRINGS_WORD + 1) * 4);

    if (start >= end || end > size || end - start < 2)
    {
        free(data);
        return -1;
    }

    const unsigned char* strings = data + start;
    const unsigned char* limit = data + end;
    const int count = (strings[0] | strings[1] << 8) / 2;

    if (remaster_text_export_table(e, name) != 0)
    {
        fprintf(stderr, "[lom-native] Scene %s has the name of a table there is already, so it's left out.\n", path);
        free(data);
        return -1;
    }

    for (int i = 0; i < count && (uint32_t)(i * 2 + 2) <= end - start; ++i)
    {
        const uint32_t offset = (uint32_t)(strings[i * 2] | strings[i * 2 + 1] << 8);

        if (offset >= end - start || strings[offset] == TEXT_END)
        {
            continue;
        }

        snprintf(key, sizeof(key), "%d", i);
        remaster_text_export_ps1(e, key, strings + offset, limit);
    }

    free(data);
    return 0;
}

/**
 * @brief Write the text of one of the overlays' resources: unpack the overlay and find the resource where it is on
 *        this disc.
 * @param e The export.
 * @param place Where the resource is.
 * @param game LOM_GAME_US or LOM_GAME_JP.
 * @return 0, or -1 when it can't be read.
 */
static int export_resource(RemasterTextExport* e, const LomTextResourcePlace* place, int game)
{
    size_t packed_size, size;
    unsigned char* packed = remaster_text_read_disc_file(place->path, &packed_size);
    unsigned char* data = packed ? lom_native_mod_disc_unpack(packed, packed_size, &size) : NULL;
    free(packed);

    const uint32_t offset = place->offset[game];
    const int result = data && offset < size ? remaster_text_export_resource(e, place->name, data + offset, size - offset) : -1;

    if (result != 0)
    {
        fprintf(stderr, "[lom-native] %s's text (%s) can't be read.\n", place->path, place->name);
    }

    free(data);
    return result;
}

/**
 * @brief Order a pack's strings by their keys, for qsort().
 * @param a A LomTextPackString.
 * @param b Another.
 * @return Less than, equal to or greater than 0.
 */
static int compare_strings(const void* a, const void* b)
{
    return strcmp(((const LomTextPackString*)a)->key, ((const LomTextPackString*)b)->key);
}

/**
 * @brief Order a pack's tables by their names, for qsort().
 * @param a A LomTextPackTable.
 * @param b Another.
 * @return Less than, equal to or greater than 0.
 */
static int compare_tables(const void* a, const void* b)
{
    return strcmp(((const LomTextPackTable*)a)->name, ((const LomTextPackTable*)b)->name);
}

/**
 * @brief Free what an export has made.
 * @param e The export.
 */
static void free_export(RemasterTextExport* e)
{
    for (size_t t = 0; t < e->count; ++t)
    {
        for (size_t i = 0; i < e->tables[t].count; ++i)
        {
            free((char*)e->tables[t].strings[i].key);
            free((char*)e->tables[t].strings[i].text);
        }

        free(e->tables[t].strings);
        free(e->tables[t].name);
    }

    free(e->tables);
    free(e->font);
    memset(e, 0, sizeof(*e));
}

RemasterTextExport* remaster_text_export_new(void)
{
    return calloc(1, sizeof(RemasterTextExport));
}

void remaster_text_export_free(RemasterTextExport* e)
{
    if (e)
    {
        free_export(e);
        free(e);
    }
}

/**
 * @brief Make a language pack of what an export found, handing it its strings.
 * @param e The export, emptied.
 * @return The pack, or NULL when there's no memory.
 */
static LomTextPack* make_pack(RemasterTextExport* e)
{
    LomTextPack* pack = calloc(1, sizeof(*pack));
    LomTextPackTable* tables = calloc(e->count ? e->count : 1, sizeof(*tables));

    if (!pack || !tables)
    {
        free(pack);
        free(tables);
        free_export(e);
        return NULL;
    }

    for (size_t t = 0; t < e->count; ++t)
    {
        qsort(e->tables[t].strings, e->tables[t].count, sizeof(LomTextPackString), compare_strings);
        tables[t].name = e->tables[t].name;
        tables[t].strings = e->tables[t].strings;
        tables[t].count = e->tables[t].count;
    }

    qsort(tables, e->count, sizeof(*tables), compare_tables);
    pack->language = "en";
    pack->name = "English";
    pack->item_names = "{material}{type}";
    pack->tables = tables;
    pack->table_count = e->count;
    free(e->tables);
    free(e->font);
    memset(e, 0, sizeof(*e));
    return pack;
}

LomTextPack* lom_native_text_export(void)
{
    RemasterTextExport e = {0};
    const int game = lom_game_from_serial(LOM_NATIVE_DISC_SERIAL);
    int scenes = 0;

    if (game != LOM_GAME_US)
    {
        fprintf(stderr, "[lom-native] Only the North American disc's text can be exported.\n");
        return NULL;
    }

    const char* font = lom_native_cd_resource_name(CD_RES_FIELD_FONT);
    size_t packed_size;
    unsigned char* packed = font ? remaster_text_read_disc_file(font, &packed_size) : NULL;
    e.font = packed ? lom_native_mod_disc_unpack(packed, packed_size, &e.font_size) : NULL;
    free(packed);

    if (!e.font)
    {
        fprintf(stderr, "[lom-native] FIELD's font (%s), which has the runs of letters the text is packed with, can't be read.\n", font ? font : "?");
        return NULL;
    }

    for (uint32_t i = 0; i < lom_text_resource_count(); ++i)
    {
        e.differences = 0;

        if (export_resource(&e, lom_text_resource_at(i), game) != 0)
        {
            free_export(&e);
            return NULL;
        }

        if (e.differences && !remaster_text_listening())
        {
            fprintf(stderr, "[lom-native] %d of %s's strings aren't the same as the ones exported before them, which are kept.\n", e.differences,
                    lom_text_resource_at(i)->path);
        }
    }

    if (remaster_text_export_item_words(&e) != 0)
    {
        free_export(&e);
        return NULL;
    }

    const int templates = remaster_text_export_item_templates(&e);
    int merged = 0;
    const int pages = remaster_text_export_pages(&e, &merged);

    if (pages < 0)
    {
        fprintf(stderr, "[lom-native] No encyclopedia page could be read, so the pages aren't exported.\n");
    }
    else if (merged && !remaster_text_listening())
    {
        fprintf(stderr, "[lom-native] %d of the encyclopedia's pages share one of the Remaster's with another page, whose text is kept.\n", merged);
    }

    for (int i = 0;; ++i)
    {
        const char* path = lom_native_mod_disc_scene_path(i);

        if (!path)
        {
            break;
        }

        scenes += export_scene(&e, path) == 0;
    }

    if (e.failed || scenes == 0)
    {
        fprintf(stderr, "[lom-native] The disc's text can't be exported%s.\n", e.failed ? ": out of memory" : ": no scene could be read");
        free_export(&e);
        return NULL;
    }

    if (!remaster_text_listening())
    {
        fprintf(stderr, "[lom-native] Exported %d strings: %d scenes, %d encyclopedia pages, %d ready-made items' names and the game's words.\n", e.strings,
                scenes, pages > 0 ? pages : 0, templates);
    }

    return make_pack(&e);
}

void lom_native_text_export_free(LomTextPack* pack)
{
    if (!pack)
    {
        return;
    }

    for (size_t t = 0; t < pack->table_count; ++t)
    {
        for (size_t i = 0; i < pack->tables[t].count; ++i)
        {
            free((char*)pack->tables[t].strings[i].key);
            free((char*)pack->tables[t].strings[i].text);
        }

        free((LomTextPackString*)pack->tables[t].strings);
        free((char*)pack->tables[t].name);
    }

    free((LomTextPackTable*)pack->tables);
    free(pack);
}
