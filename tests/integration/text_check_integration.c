#include "lom_native_cd.h"
#include "lom_native_text_check.h"
#include "lom_native_text_export.h"
#include "lom_native_text_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SAID 64
#define LINE_BYTES 256
#define PAGE_WORDS 400

typedef struct
{
    const char* table;
    const char* key;
    const char* text;
} Change;

static char s_said[MAX_SAID][LINE_BYTES];
static int s_said_count;
static int s_failures;
static char s_long_page[PAGE_WORDS * 8 + 8];
static char s_more_choices[1024];

/**
 * @brief Keep a line the check says about a string that stays English.
 * @param context Unused.
 * @param table The table it's in.
 * @param key Its key, or NULL.
 * @param why Why.
 */
static void stays_english(void* context, const char* table, const char* key, const char* why)
{
    (void)context;

    if (s_said_count < MAX_SAID)
    {
        snprintf(s_said[s_said_count++], LINE_BYTES, "%s \"%s\": %s", table, key ? key : "", why);
    }
}

/**
 * @brief Keep a line the check says about a string the game never reads.
 * @param context Unused.
 * @param table The table it's in.
 * @param key Its key.
 */
static void unused(void* context, const char* table, const char* key)
{
    (void)context;

    if (s_said_count < MAX_SAID)
    {
        snprintf(s_said[s_said_count++], LINE_BYTES, "%s \"%s\": unused", table, key);
    }
}

/**
 * @brief Check something holds, and say what didn't when it doesn't.
 * @param ok Whether it holds.
 * @param what What should hold.
 */
static void check(int ok, const char* what)
{
    if (!ok)
    {
        fprintf(stderr, "%s\n", what);
        ++s_failures;
    }
}

/**
 * @brief Order a pack's tables by name, for qsort(), as the pack's lookups want them.
 * @param a A LomTextPackTable.
 * @param b Another.
 * @return Less than, equal to or greater than 0.
 */
static int compare_tables(const void* a, const void* b)
{
    return strcmp(((const LomTextPackTable*)a)->name, ((const LomTextPackTable*)b)->name);
}

/**
 * @brief Order a table's strings by key, for qsort(), as the pack's lookups want them.
 * @param a A LomTextPackString.
 * @param b Another.
 * @return Less than, equal to or greater than 0.
 */
static int compare_strings(const void* a, const void* b)
{
    return strcmp(((const LomTextPackString*)a)->key, ((const LomTextPackString*)b)->key);
}

/**
 * @brief Make a copy of a pack with some of its strings changed, a string added where the game has none, and a table
 *        the game doesn't have.
 * @param pack The pack.
 * @param changes The strings to change or add.
 * @param count How many.
 * @return The copy, to free with free_copy(), or NULL when there's no memory.
 */
static LomTextPack* changed_copy(const LomTextPack* pack, const Change* changes, size_t count)
{
    static LomTextPackString s_no_such_strings[] = {{"1", "Nada"}};
    LomTextPack* copy = malloc(sizeof(*copy));
    LomTextPackTable* tables = calloc(pack->table_count + 1, sizeof(*tables));

    if (!copy || !tables)
    {
        free(copy);
        free(tables);
        return NULL;
    }

    *copy = *pack;

    for (size_t t = 0; t < pack->table_count; ++t)
    {
        tables[t] = pack->tables[t];
        size_t added = 0;

        for (size_t c = 0; c < count; ++c)
        {
            added += strcmp(changes[c].table, tables[t].name) == 0 && !lom_native_text_pack_string(&pack->tables[t], changes[c].key);
        }

        LomTextPackString* strings = malloc((tables[t].count + added) * sizeof(*strings));

        if (!strings)
        {
            continue;
        }

        memcpy(strings, pack->tables[t].strings, tables[t].count * sizeof(*strings));

        for (size_t c = 0; c < count; ++c)
        {
            if (strcmp(changes[c].table, tables[t].name) != 0)
            {
                continue;
            }

            LomTextPackString* found = bsearch(&(LomTextPackString){changes[c].key, NULL}, strings, pack->tables[t].count, sizeof(*strings), compare_strings);

            if (found)
            {
                found->text = changes[c].text;
            }
            else
            {
                strings[tables[t].count++] = (LomTextPackString){changes[c].key, changes[c].text};
            }
        }

        qsort(strings, tables[t].count, sizeof(*strings), compare_strings);
        tables[t].strings = strings;
    }

    tables[pack->table_count] = (LomTextPackTable){"nosuch", s_no_such_strings, 1};
    qsort(tables, pack->table_count + 1, sizeof(*tables), compare_tables);
    copy->tables = tables;
    copy->table_count = pack->table_count + 1;
    return copy;
}

/**
 * @brief Free a copy changed_copy() made.
 * @param copy The copy.
 */
static void free_copy(LomTextPack* copy)
{
    for (size_t t = 0; copy && t < copy->table_count; ++t)
    {
        if (strcmp(copy->tables[t].name, "nosuch") != 0)
        {
            free((void*)copy->tables[t].strings);
        }
    }

    free(copy ? (void*)copy->tables : NULL);
    free(copy);
}

/**
 * @brief Check the exported English pack goes in whole: nothing stays English, the game reads every string, and the
 *        pack has every string the game has.
 * @param pack The exported pack.
 */
static void english_goes_in_whole(const LomTextPack* pack)
{
    const LomTextCheckReport report = {stays_english, unused, NULL};
    LomTextCheckCounts counts;

    s_said_count = 0;
    check(lom_native_text_check(pack, &report, &counts) == 0, "the exported pack couldn't be checked");
    check(s_said_count == 0 && counts.stays_english == 0 && counts.unused == 0, "something in the exported pack stays English or isn't used");
    check(counts.strings > 0 && counts.read == counts.strings && counts.game_strings == counts.strings && counts.missing == 0,
          "the game doesn't read every string of the exported pack, or the pack hasn't every string it has");
    check(lom_native_text_pack() == NULL, "the check left its pack in use");

    for (int i = 0; i < s_said_count; ++i)
    {
        fprintf(stderr, "  said: %s\n", s_said[i]);
    }
}

/**
 * @brief Check a pack with one of each mistake a translator can make has each said once, with its reason, and
 *        nothing else.
 * @param pack The exported pack, to make the pack with mistakes from.
 */
static void each_mistake_is_said(const LomTextPack* pack)
{
    static const char* const expected[] = {
        "mon_sh00 \"0\": the game can't draw “ş” (U+015F)",
        "mon_sh00 \"1\": the game has no name for 【名前９】",
        "mon_sh00 \"2\": ☆ has to have a digit from 1 to 9 after it",
        "bon_b000 \"5\": it has 3 choices (◎) and the game's has 2",
        "itemhlp \"itemhlp_03\": it's empty, so the game's own is shown",
        "itemname \"itemname_01\": the game can't show the tag <negrito>",
        "itemname \"itemname_02\": write “{” as <ps1_7B>",
        "jt \"jt0001.mes\": it doesn't fit in page 1's 12 lines",
        "name \"mtr_00:\": it has a new line or a choice (◎) in it, which an item's name can't",
        "mon_sh00 \"9999\": unused",
        "nosuch \"1\": unused",
    };
    const LomTextPackString* choices = lom_native_text_pack_string(lom_native_text_pack_table(pack, "bon_b000"), "5");

    for (int i = 0; i < PAGE_WORDS; ++i)
    {
        strcat(s_long_page, "Palavra ");
    }

    strcat(s_long_page, "▼");
    snprintf(s_more_choices, sizeof(s_more_choices), "%s\n∀◎Talvez", choices ? choices->text : "");

    const Change changes[] = {
        {"mon_sh00", "0", "Itens “Caçador de Múmias” ş"},
        {"mon_sh00", "1", "Você ganhou 【名前９】"},
        {"mon_sh00", "2", "Espere☆x"},
        {"bon_b000", "5", s_more_choices},
        {"itemhlp", "itemhlp_03", ""},
        {"itemname", "itemname_01", "Ferro <negrito>"},
        {"itemname", "itemname_02", "Chave {A}"},
        {"jt", "jt0001.mes", s_long_page},
        {"name", "mtr_00:", "Bronze\nde Menos"},
        {"mon_sh00", "9999", "Nada"},
    };
    LomTextPack* mistakes = changed_copy(pack, changes, sizeof(changes) / sizeof(changes[0]));
    const LomTextCheckReport report = {stays_english, unused, NULL};
    LomTextCheckCounts counts;

    check(choices != NULL, "the exported pack has no bon_b000 5, a string with two choices");
    check(mistakes != NULL, "there's no memory for the pack with mistakes");

    if (!mistakes || !choices)
    {
        free_copy(mistakes);
        return;
    }

    s_said_count = 0;
    check(lom_native_text_check(mistakes, &report, &counts) == 0, "the pack with mistakes couldn't be checked");

    for (size_t e = 0; e < sizeof(expected) / sizeof(expected[0]); ++e)
    {
        int found = 0;

        for (int i = 0; i < s_said_count; ++i)
        {
            found += strcmp(s_said[i], expected[e]) == 0;
        }

        if (found != 1)
        {
            fprintf(stderr, "said %d times, not once: %s\n", found, expected[e]);
            ++s_failures;
        }
    }

    if (s_said_count != (int)(sizeof(expected) / sizeof(expected[0])))
    {
        fprintf(stderr, "said %d things, not %zu:\n", s_said_count, sizeof(expected) / sizeof(expected[0]));

        for (int i = 0; i < s_said_count; ++i)
        {
            fprintf(stderr, "  %s\n", s_said[i]);
        }

        ++s_failures;
    }

    check(counts.stays_english == 9 && counts.unused == 2 && counts.missing == 0,
          "the counts of the pack with mistakes aren't 9 English, 2 unused, none missing");
    free_copy(mistakes);
}

/**
 * @brief Export the North American disc's text into a language pack and check it with lom --check-text's check: it
 *        all goes in. Then check a copy with one of each mistake a translator can make: each is said, with its reason.
 * @param argc 2.
 * @param argv The disc.
 * @return 0, 1 when the check didn't say what it should, or 2 when the test couldn't run.
 */
int main(int argc, char** argv)
{
    if (argc != 2 || lom_native_cd_set_disc_root(argv[1]) != 0)
    {
        return 2;
    }

    LomTextPack* pack = lom_native_text_export();

    if (!pack)
    {
        fprintf(stderr, "the disc's text didn't export\n");
        return 2;
    }

    english_goes_in_whole(pack);
    each_mistake_is_said(pack);
    lom_native_text_export_free(pack);
    printf("Text check %s: the exported pack goes in whole, and each of a pack's mistakes is said with its reason\n", s_failures ? "failed" : "passed");
    return s_failures ? 1 : 0;
}
