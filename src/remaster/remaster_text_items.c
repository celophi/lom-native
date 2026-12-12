#include "lom_native_remaster.h"
#include "lom_native_text.h"
#include "remaster_text.h"
#include "../cd/disc_files_provider.h"
#include "lom_native_cd.h"
#include "lom_native_mod_disc.h"
#include "common/memory_map.h"
#include "common/saved_game.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    uint64_t hash;
    const char* key;
} ItemTemplate;

static const ItemTemplate s_item_templates[] = {
#include "remaster_item_table.inc"
};

#define ITEM_NAMES 8192
#define ITEM_NAME_BYTES 32
#define ITEM_TYPES 36
#define ITEM_MATERIALS 64
#define ITEM_TEMPLATE_RECORDS 5
#define SCENE_RECORDS 0x10

typedef struct
{
    uint64_t hash;
    unsigned char* text;
} ItemName;

static ItemName* s_item_names[LOM_REMASTER_TEXT_COUNT];

static ItemName* s_pack_item_names;

static unsigned s_pack_item_names_generation;

/**
 * @brief Hash an item's PS1 name, with 64-bit FNV-1a.
 * @param s The name, in the PS1's codes.
 * @param n Its length.
 * @return The hash.
 */
static uint64_t item_hash(const unsigned char* s, size_t n)
{
    uint64_t h = 0xCBF29CE484222325ull;

    for (size_t i = 0; i < n; ++i)
    {
        h = (h ^ s[i]) * 0x100000001B3ull;
    }

    return h;
}

/**
 * @brief Say whether PS1 text has a code that starts a new line or a choice, which an item's name can't have, stepping
 *        over each code's arguments so a letter's index after TEXT_EXTRA isn't read as one.
 * @param s The text.
 * @param n Its length.
 * @return 1 when it has.
 */
static int breaks_line(const unsigned char* s, int n)
{
    for (int i = 0; i < n; i += 1 + remaster_text_argument_bytes(s[i]))
    {
        if (s[i] == TEXT_NEWLINE || s[i] == TEXT_CHOICE)
        {
            return 1;
        }
    }

    return 0;
}

/**
 * @brief Say why a name can't be an item's: something in it the game can't show, nothing in it, or a new line or a
 *        choice.
 * @param text The name in the Remaster's markup.
 * @param why Where to write why.
 * @param room Bytes at @p why.
 * @return @p why, or NULL when it can be an item's name.
 */
static const char* item_name_why(const char* text, char* why, size_t room)
{
    unsigned char converted[MAX_STRING_BYTES];
    const int n = remaster_text_convert(text, converted, sizeof(converted));

    if (n < 0)
    {
        return remaster_text_convert_why(text, sizeof(converted), why, room) ? why : NULL;
    }

    if (n <= 1 || breaks_line(converted, n))
    {
        snprintf(why, room, n <= 1 ? "it's empty" : "it has a new line or a choice (◎) in it, which an item's name can't");
        return why;
    }

    return NULL;
}

/**
 * @brief Add an item's name in the language chosen, as PS1 text, unless it has
 *        a name for that item already, or the name won't fit on one line.
 * @param names The table, ITEM_NAMES long.
 * @param hash The hash of the item's PS1 name.
 * @param text Its name in the Remaster's markup, or NULL for none.
 * @return 0, or -1 when the name won't do.
 */
static int add_item_name(ItemName* names, uint64_t hash, const char* text)
{
    unsigned char converted[MAX_STRING_BYTES];
    const int n = text ? remaster_text_convert(text, converted, sizeof(converted)) : -1;

    if (n <= 1 || breaks_line(converted, n))
    {
        return -1;
    }

    unsigned slot = (unsigned)hash & (ITEM_NAMES - 1);

    while (names[slot].text && names[slot].hash != hash)
    {
        slot = (slot + 1) & (ITEM_NAMES - 1);
    }

    if (!names[slot].text && (names[slot].text = malloc((size_t)n)) != NULL)
    {
        memcpy(names[slot].text, converted, (size_t)n);
        names[slot].hash = hash;
    }

    return 0;
}

/**
 * @brief Say why an item's name from a word, or a made item's from two, stays the PS1's: the word it's the fault of,
 *        or, when neither is on its own, the pack's item_names.
 * @param table The first word's table.
 * @param key The first word's key.
 * @param word The first word.
 * @param type_key The second word's key, in "name", or NULL for none.
 * @param type The second word, or NULL.
 * @param joined The two joined, or NULL.
 */
static void refuse_item_name(const char* table, const char* key, const char* word, const char* type_key, const char* type, const char* joined)
{
    char why[160];

    if (item_name_why(word, why, sizeof(why)))
    {
        remaster_text_refuse(table, key, why);
    }
    else if (type && item_name_why(type, why, sizeof(why)))
    {
        remaster_text_refuse(table, type_key, why);
    }
    else if (joined)
    {
        snprintf(why, sizeof(why), "a made item's name, “%s”, can't be shown: ", joined);
        const size_t length = strlen(why);

        if (!item_name_why(joined, why + length, sizeof(why) - length))
        {
            snprintf(why + length, sizeof(why) - length, "it's too long");
        }

        remaster_text_refuse("mod.json", "item_names", why);
    }
}

/**
 * @brief Look up one of the Remaster's words, without anything after a ▼.
 * @param table The table it's in.
 * @param key Its key.
 * @param out Where to write it.
 * @param room Bytes at @p out.
 * @return 1, or 0 when it isn't there, is empty or doesn't fit.
 */
static int remaster_word(const char* table, const char* key, char* out, size_t room)
{
    size_t object, value;
    const char* text;

    if (remaster_text_table(&remaster_text_source, table, &object) != 0 || remaster_text_member(&remaster_text_source, object, key, &value) != 0 ||
        !(text = remaster_text_string(&remaster_text_source, value)))
    {
        return 0;
    }

    const char* end = strstr(text, "▼");
    const size_t length = end ? (size_t)(end - text) : strlen(text);

    if (length + 1 > room)
    {
        remaster_text_refuse(table, key, "it's too long for an item's name");
        return 0;
    }

    if (length == 0)
    {
        return 0;
    }

    memcpy(out, text, length);
    out[length] = 0;
    return 1;
}

/**
 * @brief Name a made item from its material and type the way a language pack says, its "{material}" and "{type}" put
 *        in: "{type} de {material}" makes "Faca de Menos".
 * @param pattern The pack's item_names.
 * @param material The material's name.
 * @param type The type's name.
 * @param out Where to write the name.
 * @param room Bytes at @p out, at least 1.
 */
static void join_by_pattern(const char* pattern, const char* material, const char* type, char* out, size_t room)
{
    size_t at = 0;

    while (*pattern && at + 1 < room)
    {
        const char* word = remaster_text_starts(pattern, "{material}") ? material : remaster_text_starts(pattern, "{type}") ? type : NULL;

        if (!word)
        {
            out[at++] = *pattern++;
            continue;
        }

        pattern += word == material ? strlen("{material}") : strlen("{type}");

        for (; *word && at + 1 < room; ++word)
        {
            out[at++] = *word;
        }
    }

    out[at] = 0;
}

/**
 * @brief Name a made item from its material and type, in the language's order:
 *        "Menos Knife", "Menos-Messer", "Couteau de Ménos", "Daga Menos".
 * @param language LOM_REMASTER_TEXT_*.
 * @param material The material's name.
 * @param type The type's name.
 * @param out Where to write the name.
 * @param room Bytes at @p out.
 */
static void join_item_name(int language, const char* material, const char* type, char* out, size_t room)
{
    const LomTextPack* pack = language == LOM_NATIVE_TEXT_PACK ? lom_native_text_pack() : NULL;

    if (pack && pack->item_names)
    {
        join_by_pattern(pack->item_names, material, type, out, room);
        return;
    }

    switch (language)
    {
    case LOM_REMASTER_TEXT_GERMAN:
        snprintf(out, room, "%s-%s", material, type);
        break;
    case LOM_REMASTER_TEXT_FRENCH:
    {
        const unsigned char first = (unsigned char)material[0];
        const int vowel = strchr("AEIOUYaeiouy", first) != NULL || (first == 0xC3 && strchr("\x80\x82\x89\x88\x8A\x8E\x94\x9B", material[1]));
        snprintf(out, room, "%s %s%s", type, vowel ? "d'" : "de ", material);
        break;
    }
    case LOM_REMASTER_TEXT_SPANISH:
        snprintf(out, room, "%s %s", type, material);
        break;
    case LOM_REMASTER_TEXT_JAPANESE:
    case LOM_REMASTER_TEXT_CHINESE_SIMPLIFIED:
    case LOM_REMASTER_TEXT_CHINESE_TRADITIONAL:
        snprintf(out, room, "%s%s", material, type);
        break;
    default:
        snprintf(out, room, "%s %s", material, type);
        break;
    }
}

/**
 * @brief Read the PS1's names of materials and types, from the workshop's scene
 *        file, MHM_ALC0.IMG.
 * @param table Set to the table of their offsets: types first, then materials.
 * @param size Set to the file's size.
 * @return The file, for the caller to free, or NULL when it can't be read or
 *        has no table.
 */
static unsigned char* read_item_parts(const unsigned char** table, size_t* size)
{
    char path[PATH_SIZE];
    const char* root = lom_native_cd_get_disc_root();

    if (!root || !*root)
    {
        return NULL;
    }

    snprintf(path, sizeof(path), "%s/ANA/MAPINFO/MHM_ALC0.IMG", root);
    const LomDiscFilesProvider* disc_files = lom_disc_files_provider();
    size_t length = 0;
    unsigned char* data = disc_files->read(disc_files->context, path, &length);

    if (!data || length <= 0x28)
    {
        free(data);
        return NULL;
    }

    *size = length;

    const uint32_t records = remaster_text_read_word(data + 0x10), next = remaster_text_read_word(data + 0x14);

    if (records < next && next <= (uint32_t)length)
    {
        const uint32_t count = remaster_text_read_word(data + records) / 4;

        for (uint32_t i = 0; i < count && records + i * 4 + 4 <= next; ++i)
        {
            const uint32_t at = records + remaster_text_read_word(data + records + i * 4);

            if (at + 4 + (ITEM_TYPES + ITEM_MATERIALS) * 2 <= next && (data[at] | data[at + 1] << 8) == 8)
            {
                *table = data + at + 4;
                return data;
            }
        }
    }

    free(data);
    return NULL;
}

/**
 * @brief Add the names of the weapons, armor and instruments the game names
 *        itself (Earthsplitter, Sweet Revenge and the like), found by their
 *        English name: an item keeps the name it was given in the save, which
 *        is its English one on the North American disc, often with its spaces
 *        taken out to fit ("PegasusHelm"), so both are looked for.
 * @param names The table to fill, ITEM_NAMES long.
 * @note After the templates, so their names win where both have one. The
 *       Remaster's English is read from its own file, so the language being
 *       built stays open for remaster_word.
 */
static void add_named_items(ItemName* names)
{
    static const char* const groups[] = {"wpn", "arm", "ist"};
    char path[PATH_SIZE];
    size_t size = 0;
    LomPsb english;

    snprintf(path, sizeof(path), "%s/text/%s.psb.m", lom_native_remaster_root(), remaster_text_languages[LOM_REMASTER_TEXT_ENGLISH]);
    unsigned char* data = lom_remaster_load(path, &size);

    if (!data || lom_psb_open(&english, data, size) != 0)
    {
        free(data);
        return;
    }

    for (size_t g = 0; g < sizeof(groups) / sizeof(groups[0]); ++g)
    {
        size_t object;

        if (lom_psb_member(&english, english.root, groups[g], &object) != 0)
        {
            continue;
        }

        for (size_t i = 0; i < lom_psb_members(&english, object); ++i)
        {
            const char* key;
            size_t value;
            const char* text;
            char word[128];
            unsigned char ps1[MAX_STRING_BYTES];

            if (lom_psb_member_at(&english, object, i, &key, &value) != 0 || !(text = lom_psb_string(&english, value)))
            {
                continue;
            }

            const char* end = strstr(text, "▼");
            const size_t length = end ? (size_t)(end - text) : strlen(text);

            if (length == 0 || length >= sizeof(word))
            {
                continue;
            }

            memcpy(word, text, length);
            word[length] = 0;
            const int n = remaster_text_convert(word, ps1, sizeof(ps1));
            unsigned char ps1_spaced[MAX_STRING_BYTES];

            if (n <= 1)
            {
                continue;
            }

            memcpy(ps1_spaced, ps1, (size_t)n);

            size_t squeezed = 0;

            for (int c = 0; c < n - 1; ++c)
            {
                if (ps1[c] != ' ')
                {
                    ps1[squeezed++] = ps1[c];
                }
            }

            if (n > 1 && remaster_word(groups[g], key, word, sizeof(word)))
            {
                if ((size_t)(n - 1) <= ITEM_NAME_BYTES)
                {
                    add_item_name(names, item_hash(ps1_spaced, (size_t)(n - 1)), word);
                }

                if (squeezed != (size_t)(n - 1) && squeezed <= ITEM_NAME_BYTES)
                {
                    add_item_name(names, item_hash(ps1, squeezed), word);
                }
            }
        }
    }

    lom_psb_close(&english);
    free(data);
}

/**
 * @brief Build the table of item names in a language: the items the game names
 *        from a template, then every material and type a made item can have,
 *        then the items it names itself (add_named_items).
 * @param language LOM_REMASTER_TEXT_*.
 * @param names The table to fill, ITEM_NAMES long.
 */
static void build_item_names(int language, ItemName* names)
{
    char word_a[128], word_b[128], joined[300];

    for (size_t i = 0; i < sizeof(s_item_templates) / sizeof(s_item_templates[0]); ++i)
    {
        const char* key = s_item_templates[i].key;
        char table[4] = {key[0], key[1], key[2], 0};

        if (remaster_word(table, key, word_a, sizeof(word_a)) && add_item_name(names, s_item_templates[i].hash, word_a) != 0)
        {
            refuse_item_name(table, key, word_a, NULL, NULL, NULL);
        }
    }

    const unsigned char* parts = NULL;
    size_t size = 0;
    unsigned char* scene = read_item_parts(&parts, &size);

    if (!scene)
    {
        fprintf(stderr, "[lom-native] The workshop's names of materials and types aren't readable, so made items keep the PS1's names.\n");
        return;
    }

    const unsigned char* end = scene + size;

    for (int type = 0; type < ITEM_TYPES; ++type)
    {
        const unsigned char* type_name = parts + (parts[type * 2] | parts[type * 2 + 1] << 8);
        static const char* const groups[] = {"wpn", "arm", "ist"};
        char type_key[16];
        snprintf(type_key, sizeof(type_key), "%s_%02x:", groups[type / 16], type % 16);

        if (type_name >= end || !*type_name || !remaster_word("name", type_key, word_b, sizeof(word_b)))
        {
            continue;
        }

        for (int material = 0; material < ITEM_MATERIALS; ++material)
        {
            const int entry = ITEM_TYPES + material;
            const unsigned char* material_name = parts + (parts[entry * 2] | parts[entry * 2 + 1] << 8);
            char material_key[16];
            snprintf(material_key, sizeof(material_key), "mtr_%02x:", material);

            if (material_name >= end || !*material_name || !remaster_word("name", material_key, word_a, sizeof(word_a)))
            {
                continue;
            }

            unsigned char ps1[ITEM_NAME_BYTES * 2];
            const size_t m = strnlen((const char*)material_name, (size_t)(end - material_name));
            const size_t t = strnlen((const char*)type_name, (size_t)(end - type_name));

            if (m + t >= sizeof(ps1))
            {
                continue;
            }

            memcpy(ps1, material_name, m);
            memcpy(ps1 + m, type_name, t);
            join_item_name(language, word_a, word_b, joined, sizeof(joined));

            if (add_item_name(names, item_hash(ps1, m + t), joined) != 0)
            {
                refuse_item_name("name", material_key, word_a, type_key, word_b, joined);
            }
        }
    }

    free(scene);
    add_named_items(names);
}

/**
 * @brief The table of item names for a language, built the first time it's asked for. A language pack's is built again
 *        when another pack is put in use.
 * @param language LOM_REMASTER_TEXT_* other than the PS1's, or LOM_NATIVE_TEXT_PACK.
 * @return The table, or NULL when the language's text can't be opened.
 */
static const ItemName* item_names(int language)
{
    ItemName** names = language == LOM_NATIVE_TEXT_PACK ? &s_pack_item_names : &s_item_names[language];

    if (language == LOM_NATIVE_TEXT_PACK && *names && s_pack_item_names_generation != lom_native_text_pack_generation())
    {
        for (size_t slot = 0; slot < ITEM_NAMES; ++slot)
        {
            free((*names)[slot].text);
        }

        free(*names);
        *names = NULL;
    }

    if (!*names)
    {
        if (!remaster_text_open(language) || !(*names = calloc(ITEM_NAMES, sizeof(ItemName))))
        {
            return NULL;
        }

        if (language == LOM_NATIVE_TEXT_PACK)
        {
            s_pack_item_names_generation = lom_native_text_pack_generation();
        }

        build_item_names(language, *names);
    }

    return *names;
}

const unsigned char* lom_native_text_item_name(const unsigned char* name)
{
    const int language = lom_native_text_language();

    if (!name || !*name || (language != LOM_NATIVE_TEXT_PACK && (language <= LOM_REMASTER_TEXT_PS1 || language >= LOM_REMASTER_TEXT_COUNT)))
    {
        return name;
    }

    const ItemName* names = item_names(language);

    if (!names)
    {
        return name;
    }

    const size_t length = strnlen((const char*)name, ITEM_NAME_BYTES + 1);

    if (length > ITEM_NAME_BYTES)
    {
        return name;
    }

    const uint64_t hash = item_hash(name, length);

    for (unsigned slot = (unsigned)hash & (ITEM_NAMES - 1); names[slot].text; slot = (slot + 1) & (ITEM_NAMES - 1))
    {
        if (names[slot].hash == hash)
        {
            return names[slot].text;
        }
    }

    return name;
}

int lom_native_text_type_first(void)
{
    const int language = lom_native_text_language();
    const LomTextPack* pack = language == LOM_NATIVE_TEXT_PACK ? lom_native_text_pack() : NULL;

    if (pack && pack->item_names)
    {
        const char* material = strstr(pack->item_names, "{material}");
        const char* type = strstr(pack->item_names, "{type}");
        return material && type && type < material;
    }

    return language == LOM_REMASTER_TEXT_FRENCH || language == LOM_REMASTER_TEXT_SPANISH;
}

/**
 * @brief Export one of the workshop's names of a material or a type, without the spaces around it.
 * @param e The export.
 * @param key Its key.
 * @param name The name, in the PS1's codes.
 * @param end Where the workshop's file ends.
 */
static void export_item_word(RemasterTextExport* e, const char* key, const unsigned char* name, const unsigned char* end)
{
    unsigned char word[ITEM_NAME_BYTES + 1];
    size_t length = strnlen((const char*)name, (size_t)(end - name));
    size_t first = 0;

    while (first < length && name[first] == ' ')
    {
        ++first;
    }

    while (length > first && name[length - 1] == ' ')
    {
        --length;
    }

    if (length == first || length - first > ITEM_NAME_BYTES)
    {
        return;
    }

    memcpy(word, name + first, length - first);
    word[length - first] = TEXT_END;
    remaster_text_export_ps1(e, key, word, word + length - first + 1);
}

int remaster_text_export_item_words(RemasterTextExport* e)
{
    static const char* const groups[] = {"wpn", "arm", "ist"};
    const unsigned char* parts = NULL;
    size_t size = 0;
    unsigned char* scene = read_item_parts(&parts, &size);

    if (!scene || remaster_text_export_table(e, "name") < 0)
    {
        free(scene);
        fprintf(stderr, "[lom-native] The workshop's names of materials and types can't be read.\n");
        return -1;
    }

    const unsigned char* end = scene + size;

    for (int entry = 0; entry < ITEM_TYPES + ITEM_MATERIALS; ++entry)
    {
        const unsigned char* name = parts + (parts[entry * 2] | parts[entry * 2 + 1] << 8);
        char key[16];

        if (entry < ITEM_TYPES)
        {
            snprintf(key, sizeof(key), "%s_%02x:", groups[entry / 16], entry % 16);
        }
        else
        {
            snprintf(key, sizeof(key), "mtr_%02x:", entry - ITEM_TYPES);
        }

        if (name < end)
        {
            export_item_word(e, key, name, end);
        }
    }

    free(scene);
    return 0;
}

/**
 * @brief Export the templates in one scene's table of them, the ones the Remaster has a name for that aren't exported
 *        yet.
 * @param e The export.
 * @param data The scene's file.
 * @param size Its size.
 * @param done Which of the Remaster's templates are exported; set for each one this exports.
 * @return How many it exported.
 */
static int export_scene_templates(RemasterTextExport* e, const unsigned char* data, size_t size, unsigned char* done)
{
    const size_t known = sizeof(s_item_templates) / sizeof(s_item_templates[0]);
    int exported = 0;

    if (size < SCENE_RECORDS + 8)
    {
        return 0;
    }

    const uint64_t records = remaster_text_read_word(data + SCENE_RECORDS), next = remaster_text_read_word(data + SCENE_RECORDS + 4);
    const uint32_t count = records + 4 <= next && next <= size ? remaster_text_read_word(data + records) / 4 : 0;

    for (uint32_t i = 0; i < count && records + (uint64_t)i * 4 + 4 <= next; ++i)
    {
        const uint64_t at = records + remaster_text_read_word(data + records + (uint64_t)i * 4);

        if (at + 4 > next || (data[at] | data[at + 1] << 8) != ITEM_TEMPLATE_RECORDS)
        {
            continue;
        }

        const uint32_t templates = data[at + 2] | data[at + 3] << 8;

        for (uint32_t t = 0; t < templates && at + 4 + (t + 1) * sizeof(FieldItemRecord) <= next; ++t)
        {
            const unsigned char* name = data + at + 4 + t * sizeof(FieldItemRecord);
            const size_t length = strnlen((const char*)name, FIELD_ITEM_NAME_LENGTH);
            const uint64_t hash = item_hash(name, length);
            size_t k = 0;

            while (k < known && s_item_templates[k].hash != hash)
            {
                ++k;
            }

            if (length == 0 || k == known || done[k])
            {
                continue;
            }

            const char* key = s_item_templates[k].key;
            const char table[4] = {key[0], key[1], key[2], 0};
            unsigned char word[FIELD_ITEM_NAME_LENGTH + 1];
            memcpy(word, name, length);
            word[length] = TEXT_END;

            if (remaster_text_export_table(e, table) >= 0 && remaster_text_export_ps1(e, key, word, word + length + 1) == 0)
            {
                done[k] = 1;
                ++exported;
            }
        }
    }

    return exported;
}

int remaster_text_export_item_templates(RemasterTextExport* e)
{
    unsigned char done[sizeof(s_item_templates) / sizeof(s_item_templates[0])] = {0};
    const char* root = lom_native_cd_get_disc_root();
    const LomDiscFilesProvider* disc_files = lom_disc_files_provider();
    int exported = 0;

    for (int i = 0; root && *root; ++i)
    {
        const char* scene = lom_native_mod_disc_scene_path(i);
        char path[PATH_SIZE];
        size_t size = 0;

        if (!scene)
        {
            break;
        }

        snprintf(path, sizeof(path), "%s/%s", root, scene);
        unsigned char* data = disc_files->read(disc_files->context, path, &size);

        if (data)
        {
            exported += export_scene_templates(e, data, size, done);
        }

        free(data);
    }

    return exported;
}
