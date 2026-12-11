#ifndef LOM_NATIVE_TEXT_EXPORT_H
#define LOM_NATIVE_TEXT_EXPORT_H

#include "lom_native_text_pack.h"

#ifdef __cplusplus
extern "C"
{
#endif

    /**
     * @brief Read the disc's own text into a language pack, every string the game's text comes from written as
     *        the Remaster's markup, so a translator can start from it: the scenes' (a table for each, named for its
     *        file in lower case, its strings keyed by number), the menus', shops' and other screens' words (tables
     *        named as the Remaster's), and the workshop's names of materials and types ("name").
     * @return The pack, its language "en", to free with lom_native_text_export_free(); NULL when the disc isn't the
     *         North American one or its text can't be read, said on stderr.
     * @note Reads the disc at lom_native_cd_get_disc_root(), through its provider. Each string is checked to come back
     *       as the very same PS1 text when the pack is in use.
     */
    LomTextPack* lom_native_text_export(void);

    /**
     * @brief Free a pack lom_native_text_export() made.
     * @param pack The pack, or NULL.
     */
    void lom_native_text_export_free(LomTextPack* pack);

#ifdef __cplusplus
}
#endif
#endif
