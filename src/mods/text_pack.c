#include "lom_native_text_pack.h"

#include <stdlib.h>
#include <string.h>

#define MAX_OFFERED 64
#define MAX_LANGUAGE 64

static const LomTextPack* s_pack;

static unsigned s_generation;

static unsigned s_forgotten;

static const LomTextPack* s_offered[MAX_OFFERED];

static size_t s_offered_count;

static char s_chosen[MAX_LANGUAGE];

/**
 * @brief Put in use the offered pack in the language chosen, or none when no pack offered is in it.
 */
static void use_chosen(void)
{
    const LomTextPack* pack = NULL;

    for (size_t i = 0; i < s_offered_count && s_chosen[0]; ++i)
    {
        pack = strcmp(s_offered[i]->language, s_chosen) == 0 ? s_offered[i] : pack;
    }

    lom_native_text_pack_use(pack);
}

void lom_native_text_pack_offer(const LomTextPack* const* packs, size_t count)
{
    s_offered_count = 0;

    for (size_t i = 0; packs && i < count; ++i)
    {
        size_t at = 0;

        while (at < s_offered_count && strcmp(s_offered[at]->language, packs[i]->language) != 0)
        {
            ++at;
        }

        if (at == MAX_OFFERED)
        {
            continue;
        }

        s_offered[at] = packs[i];
        s_offered_count += at == s_offered_count;
    }

    use_chosen();
}

size_t lom_native_text_pack_count(void)
{
    return s_offered_count;
}

const LomTextPack* lom_native_text_pack_at(size_t index)
{
    return index < s_offered_count ? s_offered[index] : NULL;
}

void lom_native_text_pack_choose(const char* language)
{
    const size_t length = language ? strlen(language) : 0;

    if (length < sizeof(s_chosen))
    {
        memcpy(s_chosen, language ? language : "", length + 1);
    }

    use_chosen();
}

const char* lom_native_text_pack_chosen(void)
{
    return s_chosen;
}

void lom_native_text_pack_use(const LomTextPack* pack)
{
    if (pack != s_pack)
    {
        s_pack = pack;
        ++s_generation;
    }
}

const LomTextPack* lom_native_text_pack(void)
{
    return s_pack;
}

unsigned lom_native_text_pack_generation(void)
{
    return s_generation;
}

void lom_native_text_pack_forget(void)
{
    lom_native_text_pack_offer(NULL, 0);
    ++s_forgotten;
}

unsigned lom_native_text_pack_forgotten(void)
{
    return s_forgotten;
}

/**
 * @brief Order a name against a table's, for bsearch().
 * @param key The name.
 * @param entry A LomTextPackTable.
 * @return Less than, equal to or greater than 0.
 */
static int compare_table(const void* key, const void* entry)
{
    return strcmp((const char*)key, ((const LomTextPackTable*)entry)->name);
}

/**
 * @brief Order a key against a string's, for bsearch().
 * @param key The key.
 * @param entry A LomTextPackString.
 * @return Less than, equal to or greater than 0.
 */
static int compare_string(const void* key, const void* entry)
{
    return strcmp((const char*)key, ((const LomTextPackString*)entry)->key);
}

const LomTextPackTable* lom_native_text_pack_table(const LomTextPack* pack, const char* name)
{
    if (!pack || !name || !pack->table_count)
    {
        return NULL;
    }

    return bsearch(name, pack->tables, pack->table_count, sizeof(*pack->tables), compare_table);
}

const LomTextPackString* lom_native_text_pack_string(const LomTextPackTable* table, const char* key)
{
    if (!table || !key || !table->count)
    {
        return NULL;
    }

    return bsearch(key, table->strings, table->count, sizeof(*table->strings), compare_string);
}
