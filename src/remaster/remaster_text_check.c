#include "lom_native_cd.h"
#include "lom_native_mod_disc.h"
#include "lom_native_text.h"
#include "lom_native_text_check.h"
#include "lom_native_text_export.h"
#include "lom_native_text_pack.h"
#include "remaster_text.h"
#include "../data/overlay_tables.h"
#include "common/memory_map.h"
#include "main/cd_resources.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCENE_ROOM (4 * 1024 * 1024)

typedef struct
{
    const LomTextPackTable* table;
    unsigned char* read;
} CheckedTable;

typedef struct
{
    const LomTextCheckReport* report;
    LomTextCheckCounts* counts;
    CheckedTable* tables;
    size_t table_count;
    uint64_t* said;
    size_t said_room;
    size_t said_count;
} Check;

/**
 * @brief Hash one more string into a hash, with a 0 after it so "ab", "c" and "a", "bc" differ.
 * @param hash The hash so far.
 * @param s The string, or NULL for none.
 * @return The hash.
 */
static uint64_t hash_string(uint64_t hash, const char* s)
{
    for (; s && *s; ++s)
    {
        hash = (hash ^ (unsigned char)*s) * 0x100000001B3ull;
    }

    return (hash ^ 0xFF) * 0x100000001B3ull;
}

/**
 * @brief Put a hash in the set of what's been said, unless it's there.
 * @param check The check.
 * @param hash The hash, not 0.
 * @return 1 when it was put in, 0 when it was there already or there's no memory.
 */
static int said_first(Check* check, uint64_t hash)
{
    if ((check->said_count + 1) * 2 > check->said_room)
    {
        const size_t room = check->said_room ? check->said_room * 2 : 1024;
        uint64_t* said = calloc(room, sizeof(*said));

        if (!said)
        {
            return 0;
        }

        for (size_t i = 0; i < check->said_room; ++i)
        {
            size_t slot = (size_t)check->said[i] & (room - 1);

            if (!check->said[i])
            {
                continue;
            }

            while (said[slot])
            {
                slot = (slot + 1) & (room - 1);
            }

            said[slot] = check->said[i];
        }

        free(check->said);
        check->said = said;
        check->said_room = room;
    }

    size_t slot = (size_t)hash & (check->said_room - 1);

    while (check->said[slot] && check->said[slot] != hash)
    {
        slot = (slot + 1) & (check->said_room - 1);
    }

    if (check->said[slot])
    {
        return 0;
    }

    check->said[slot] = hash;
    ++check->said_count;
    return 1;
}

/**
 * @brief Pass on a string staying the game's own, the first time it's said for that string with that reason.
 * @param context The check.
 * @param table The table it's in.
 * @param key Its key, or NULL.
 * @param why Why.
 */
static void refused(void* context, const char* table, const char* key, const char* why)
{
    Check* check = context;
    uint64_t hash = hash_string(hash_string(hash_string(0xCBF29CE484222325ull, table), key), why);

    if (!said_first(check, hash ? hash : 1))
    {
        return;
    }

    ++check->counts->stays_english;

    if (check->report->stays_english)
    {
        check->report->stays_english(check->report->context, table, key, why);
    }
}

/**
 * @brief Order the pack's tables by where their strings are, for qsort() and bsearch().
 * @param a A CheckedTable.
 * @param b Another.
 * @return Less than, equal to or greater than 0.
 */
static int compare_tables(const void* a, const void* b)
{
    const uintptr_t x = (uintptr_t)((const CheckedTable*)a)->table->strings, y = (uintptr_t)((const CheckedTable*)b)->table->strings;
    return x < y ? -1 : x > y;
}

/**
 * @brief Find the pack's table a string is in, for bsearch().
 * @param key The string.
 * @param entry A CheckedTable.
 * @return Less than, equal to or greater than 0.
 */
static int compare_string_to_table(const void* key, const void* entry)
{
    const LomTextPackString* string = key;
    const LomTextPackTable* table = ((const CheckedTable*)entry)->table;
    return string < table->strings ? -1 : string >= table->strings + table->count;
}

/**
 * @brief Mark one of the pack's strings as read by the game.
 * @param context The check.
 * @param string The string.
 */
static void string_read(void* context, const LomTextPackString* string)
{
    Check* check = context;
    CheckedTable* found = bsearch(string, check->tables, check->table_count, sizeof(*check->tables), compare_string_to_table);

    if (found)
    {
        found->read[string - found->table->strings] = 1;
    }
}

/**
 * @brief Count the strings the game has that a pack can change, and those of them the pack doesn't have, from what
 *        lom --export-text writes.
 * @param pack The pack.
 * @param counts Where to count them.
 * @return 0, or -1 when the disc's text can't be read.
 */
static int count_game_strings(const LomTextPack* pack, LomTextCheckCounts* counts)
{
    LomTextPack* english = lom_native_text_export();

    if (!english)
    {
        return -1;
    }

    for (size_t t = 0; t < english->table_count; ++t)
    {
        const LomTextPackTable* table = &english->tables[t];
        const LomTextPackTable* mine = lom_native_text_pack_table(pack, table->name);

        for (size_t i = 0; i < table->count; ++i)
        {
            ++counts->game_strings;
            counts->missing += !remaster_text_pack_has(mine, table->name, table->strings[i].key);
        }
    }

    lom_native_text_export_free(english);
    return 0;
}

/**
 * @brief Put FIELD's font where the game keeps it, for the letters' widths and the accented letters made from it.
 * @return 0, or -1 when it can't be read or doesn't fit.
 */
static int load_font(void)
{
    const char* path = lom_native_cd_resource_name(CD_RES_FIELD_FONT);
    size_t packed_size = 0, size = 0;
    unsigned char* packed = path ? remaster_text_read_disc_file(path, &packed_size) : NULL;
    unsigned char* font = packed ? lom_native_mod_disc_unpack(packed, packed_size, &size) : NULL;
    free(packed);

    if (!font || size > (size_t)(RESIDENT_STATE_ADDRESS - FONT_ADDRESS))
    {
        free(font);
        fprintf(stderr, "[lom-native] FIELD's font (%s) can't be read.\n", path ? path : "?");
        return -1;
    }

    memcpy((void*)FONT_ADDRESS, font, size);
    free(font);
    return 0;
}

/**
 * @brief Read every scene as the game does when it loads one, with the pack's strings put in.
 * @return How many scenes were read.
 */
static int check_scenes(void)
{
    unsigned char* loaded = malloc(SCENE_ROOM);
    int scenes = 0;

    for (int i = 0; loaded; ++i)
    {
        const char* path = lom_native_mod_disc_scene_path(i);
        size_t size = 0;

        if (!path)
        {
            break;
        }

        unsigned char* data = remaster_text_read_disc_file(path, &size);

        if (data && size >= HEADER_WORDS * 4 && size <= SCENE_ROOM / 2)
        {
            memcpy(loaded, data, size);
            lom_remaster_text_scene(path, loaded, (int32_t)size, SCENE_ROOM);
            ++scenes;
        }

        free(data);
    }

    free(loaded);
    return scenes;
}

/**
 * @brief Make each of the game's text resources' copy in the pack's words, as the game does when it shows one. Each
 *        file is kept until all are done, so no two are read into the same memory and taken for the same file.
 * @return How many were read.
 */
static int check_tables(void)
{
    const uint32_t count = lom_text_resource_count();
    unsigned char** files = calloc(count ? count : 1, sizeof(*files));
    int read = 0;

    for (uint32_t i = 0; files && i < count; ++i)
    {
        const LomTextResourcePlace* place = lom_text_resource_at(i);
        size_t packed_size = 0, size = 0;
        unsigned char* packed = remaster_text_read_disc_file(place->path, &packed_size);
        files[i] = packed ? lom_native_mod_disc_unpack(packed, packed_size, &size) : NULL;
        free(packed);

        if (files[i] && place->offset[LOM_GAME_US] < size)
        {
            remaster_text_table_copy(place->name, files[i] + place->offset[LOM_GAME_US]);
            ++read;
        }
    }

    for (uint32_t i = 0; files && i < count; ++i)
    {
        free(files[i]);
    }

    free(files);
    return read;
}

/**
 * @brief Say each of the pack's strings the game never read.
 * @param check The check.
 */
static void say_unused(Check* check)
{
    for (size_t t = 0; t < check->table_count; ++t)
    {
        const LomTextPackTable* table = check->tables[t].table;

        for (size_t i = 0; i < table->count; ++i)
        {
            if (check->tables[t].read[i])
            {
                ++check->counts->read;
                continue;
            }

            ++check->counts->unused;

            if (check->report->unused)
            {
                check->report->unused(check->report->context, table->name, table->strings[i].key);
            }
        }
    }
}

/**
 * @brief Free what a check keeps.
 * @param check The check.
 */
static void free_check(Check* check)
{
    for (size_t t = 0; check->tables && t < check->table_count; ++t)
    {
        free(check->tables[t].read);
    }

    free(check->tables);
    free(check->said);
}

int lom_native_text_check(const LomTextPack* pack, const LomTextCheckReport* report, LomTextCheckCounts* counts)
{
    Check check = {report, counts, NULL, 0, NULL, 0, 0};
    const RemasterTextListener listener = {refused, string_read, &check};
    int failed = 0;

    memset(counts, 0, sizeof(*counts));

    if (lom_game_from_serial(LOM_NATIVE_DISC_SERIAL) != LOM_GAME_US)
    {
        fprintf(stderr, "[lom-native] Only a pack for the North American disc can be checked.\n");
        return -1;
    }

    check.tables = calloc(pack->table_count ? pack->table_count : 1, sizeof(*check.tables));

    for (size_t t = 0; check.tables && t < pack->table_count && !failed; ++t)
    {
        check.tables[t].table = &pack->tables[t];
        check.tables[t].read = calloc(pack->tables[t].count ? pack->tables[t].count : 1, 1);
        failed = !check.tables[t].read;
        counts->strings += pack->tables[t].count;
    }

    check.table_count = check.tables ? pack->table_count : 0;

    if (!check.tables || failed)
    {
        fprintf(stderr, "[lom-native] There isn't the memory to check the pack.\n");
        free_check(&check);
        return -1;
    }

    qsort(check.tables, check.table_count, sizeof(*check.tables), compare_tables);
    remaster_text_listen(&listener);

    if (count_game_strings(pack, counts) != 0 || load_font() != 0)
    {
        remaster_text_listen(NULL);
        free_check(&check);
        return -1;
    }

    const LomTextPack* before = lom_native_text_pack();
    lom_native_text_pack_use(pack);
    const int scenes = check_scenes();
    const int tables = check_tables();
    const int pages = remaster_text_check_pages();
    lom_native_text_item_name((const unsigned char*)"?");
    lom_remaster_menu_check_prompts();
    lom_native_text_pack_use(before);
    remaster_text_listen(NULL);

    if (!scenes || !tables || !pages)
    {
        fprintf(stderr, "[lom-native] The disc's %s can't be read.\n", !scenes ? "scenes" : !tables ? "menus" : "encyclopedia");
        free_check(&check);
        return -1;
    }

    say_unused(&check);
    free_check(&check);
    return 0;
}
