#ifndef LOM_NATIVE_TEXT_PACK_H
#define LOM_NATIVE_TEXT_PACK_H

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

    typedef struct
    {
        const char* key;
        const char* text;
    } LomTextPackString;

    typedef struct
    {
        const char* name;
        const LomTextPackString* strings;
        size_t count;
    } LomTextPackTable;

    typedef struct
    {
        const char* language;

        const char* name;

        const char* item_names;

        const LomTextPackTable* tables;

        size_t table_count;
    } LomTextPack;

    /**
     * @brief Put a language pack in use for the game's text, or none. A pack is the game's text in another language,
     *        laid out like the Remaster's (a table, then a key, then a string in the Remaster's markup), with its
     *        language's tag ("pt-BR"), its name in that language, and how a made item's name goes ("{type} de
     *        {material}").
     * @param pack The pack, its tables in strcmp() order of their names and each one's strings in strcmp() order of
     *        their keys, which has to stay as it is until another is put in use; NULL for none.
     */
    void lom_native_text_pack_use(const LomTextPack* pack);

    /**
     * @brief Offer the language packs of the mods that are on, for the player to choose from in F1's Language. The one in
     *        the language chosen is put in use, or none when none is in it.
     * @param packs The packs, in the mods' load order; of two in the same language, the later is offered in the earlier's
     *        place. They have to stay as they are until others are offered. NULL for none.
     * @param count How many.
     */
    void lom_native_text_pack_offer(const LomTextPack* const* packs, size_t count);

    /**
     * @brief Count the language packs offered.
     * @return How many, one to a language.
     */
    size_t lom_native_text_pack_count(void);

    /**
     * @brief One of the language packs offered.
     * @param index Which, below lom_native_text_pack_count().
     * @return It, or NULL for an index past the last.
     */
    const LomTextPack* lom_native_text_pack_at(size_t index);

    /**
     * @brief Choose the language of the pack to use, as F1's Language and the player's preferences do. It's kept while
     *        no pack offered is in it, and used once one is.
     * @param language Its tag, like "pt-BR"; NULL or "" for none, the game's own text or the Remaster's.
     */
    void lom_native_text_pack_choose(const char* language);

    /**
     * @brief The language of the pack chosen.
     * @return Its tag, or "" for none.
     */
    const char* lom_native_text_pack_chosen(void);

    /**
     * @brief The language pack in use.
     * @return It, or NULL when there's none.
     */
    const LomTextPack* lom_native_text_pack(void);

    /**
     * @brief A number that changes each time another pack is put in use, so what's made from one can be made again.
     * @return The number.
     */
    unsigned lom_native_text_pack_generation(void);

    /**
     * @brief Forget the packs offered, as their mods stop and let them go: none is offered or in use any more.
     */
    void lom_native_text_pack_forget(void);

    /**
     * @brief A number that changes each time the packs offered are forgotten, so what still reads one it was given
     *        knows to stop.
     * @return The number.
     */
    unsigned lom_native_text_pack_forgotten(void);

    /**
     * @brief Find one of a pack's tables.
     * @param pack The pack.
     * @param name The table's name.
     * @return The table, or NULL when the pack has none by that name.
     */
    const LomTextPackTable* lom_native_text_pack_table(const LomTextPack* pack, const char* name);

    /**
     * @brief Find one of a table's strings.
     * @param table The table.
     * @param key The string's key.
     * @return The string, or NULL when the table has none with that key.
     */
    const LomTextPackString* lom_native_text_pack_string(const LomTextPackTable* table, const char* key);

#ifdef __cplusplus
}
#endif
#endif
