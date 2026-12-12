#ifndef LOM_NATIVE_TEXT_CHECK_H
#define LOM_NATIVE_TEXT_CHECK_H

#include "lom_native_text_pack.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

    typedef struct
    {
        void (*stays_english)(void* context, const char* table, const char* key, const char* why);
        void (*unused)(void* context, const char* table, const char* key);
        void* context;
    } LomTextCheckReport;

    typedef struct
    {
        size_t strings;
        size_t read;
        size_t stays_english;
        size_t unused;
        size_t game_strings;
        size_t missing;
    } LomTextCheckCounts;

    /**
     * @brief Put a language pack through everything the game shows from one, as the game does: every scene, every
     *        table of words, every encyclopedia page, every item's name and the menu's button prompts. Say each of its
     *        strings that stays the game's own and why, once, and each one the game never reads.
     * @param pack The pack.
     * @param report Where to say them, each call taking its @c context first: @c stays_english(context, table, key,
     *        why) for a string that stays the game's own, its table (or "mod.json" for the pack's item_names), its key
     *        (NULL when a whole table or scene stays the game's), and why, in a few words a translator can act on;
     *        @c unused(context, table, key) for a string whose table or key the game doesn't have. Either may be NULL.
     * @param counts Set to how many strings the pack has, how many of them the game reads, how many reasons it said
     *        for strings staying the game's own, how many strings it never reads, how many strings the game has that
     *        a pack can change, and how many of those the pack doesn't have.
     * @return 0, or -1 when the disc isn't the North American one or can't be read, said on stderr.
     * @note Reads the disc at lom_native_cd_get_disc_root(), and puts FIELD's font where the game keeps it. The pack
     *       in use before is put back.
     */
    int lom_native_text_check(const LomTextPack* pack, const LomTextCheckReport* report, LomTextCheckCounts* counts);

#ifdef __cplusplus
}
#endif
#endif
