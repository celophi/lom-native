#ifndef LOM_REMASTER_TEXT_H
#define LOM_REMASTER_TEXT_H
#include "remaster_internal.h"
#include "lom_native_text.h"
#include "lom_native_text_pack.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define PATH_SIZE 4096
#define MAX_STRINGS 1024
#define MAX_STRING_BYTES 2048
#define HEADER_WORDS 10
#define STRINGS_WORD 2
#define FONT_WIDTHS 0x80
#define REMASTER_TEXT_LANGUAGES 9

enum
{
    TEXT_END = 0,
    TEXT_NEWLINE = 1,
    TEXT_WAIT_NEWLINE = 2,
    TEXT_WAIT_CLEAR = 3,
    TEXT_CLEAR = 4,
    TEXT_WAIT = 5,
    TEXT_FINISH = 6,
    TEXT_CHOICE = 7,
    TEXT_SPACES = 11,
    TEXT_SHORT_DELAY = 12,
    TEXT_DELAY = 13,
    TEXT_MACRO = 14,
    TEXT_INLINE = 15,
    TEXT_COLOR = 16,
    TEXT_DEFAULT_COLOR = 17,
    TEXT_INDENT = 19,
    TEXT_EXTRA = 25,
    TEXT_WIDE = 31,
    GLYPH_OPEN_QUOTE = 0x7F,
    GLYPH_CIRCLE = 0xE0,
    GLYPH_CROSS = 0xE1,
    GLYPH_TRIANGLE = 0xE2,
    GLYPH_SQUARE = 0xE3,
    GLYPH_HEART = 0xE4,
    GLYPH_NOTE = 0xE5
};

extern const char* const remaster_text_languages[REMASTER_TEXT_LANGUAGES];

extern const char* const remaster_text_fonts[REMASTER_TEXT_LANGUAGES];

typedef struct
{
    const LomPsb* psb;
    const LomTextPack* pack;
} RemasterTextSource;

extern LomPsb remaster_text_psb;

extern RemasterTextSource remaster_text_source;

extern int remaster_text_language;

typedef struct
{
    void (*refused)(void* context, const char* table, const char* key, const char* why);
    void (*read)(void* context, const LomTextPackString* string);
    void* context;
} RemasterTextListener;

/**
 * @brief Have what the text code turns down, and the language pack's strings it reads, told to a listener instead of
 *        the log, for lom --check-text.
 * @param listener The listener, which has to stay as it is until another is set; NULL to go back to the log.
 */
void remaster_text_listen(const RemasterTextListener* listener);

/**
 * @brief Say whether a listener is set, so the lines saying what each scene and table got are left out of the log.
 * @return 1 when one is.
 */
int remaster_text_listening(void);

/**
 * @brief Say that a string the text has stays the PS1's, and why: to the listener, or with LOM_REMASTER_TEXT_LOG on,
 *        to the log.
 * @param table The table it's in.
 * @param key Its key, or NULL when the whole table stays the PS1's.
 * @param why Why, in a few words a translator can act on.
 */
void remaster_text_refuse(const char* table, const char* key, const char* why);

/**
 * @brief Find one of the text's tables, like a scene's ("bon_1f00") or one of the menu's ("itemname").
 * @param source The text.
 * @param name The table's name.
 * @param table Set to the table.
 * @return 0, or -1 when there's no table by that name.
 */
int remaster_text_table(const RemasterTextSource* source, const char* name, size_t* table);

/**
 * @brief Find one of a table's strings.
 * @param source The text.
 * @param table The table, from remaster_text_table().
 * @param key The string's key.
 * @param value Set to the string, for remaster_text_string().
 * @return 0, or -1 when the table has no string with that key.
 */
int remaster_text_member(const RemasterTextSource* source, size_t table, const char* key, size_t* value);

/**
 * @brief Count a table's strings.
 * @param source The text.
 * @param table The table.
 * @return How many it has.
 */
size_t remaster_text_members(const RemasterTextSource* source, size_t table);

/**
 * @brief One of a table's strings, by its place in the table.
 * @param source The text.
 * @param table The table.
 * @param index Its place, below remaster_text_members().
 * @param key Set to its key.
 * @param value Set to the string, for remaster_text_string().
 * @return 0, or -1 when there's no string there.
 */
int remaster_text_member_at(const RemasterTextSource* source, size_t table, size_t index, const char** key, size_t* value);

/**
 * @brief Read a string.
 * @param source The text.
 * @param value The string, from remaster_text_member() or remaster_text_member_at().
 * @return Its UTF-8, or NULL when it isn't a string.
 */
const char* remaster_text_string(const RemasterTextSource* source, size_t value);

/**
 * @brief Name a language for the log: the Remaster's file of it ("DE_DE"), or the pack's tag ("pt-BR").
 * @param language LOM_REMASTER_TEXT_* or LOM_NATIVE_TEXT_PACK.
 * @return The name.
 */
const char* remaster_text_label(int language);

/**
 * @brief Find the CJK font a language uses.
 * @param language LOM_REMASTER_TEXT_*.
 * @return The font's name ("jp", "kr", "cn" or "tw"), or NULL for a language
 *         that uses the PS1's font.
 */
static inline const char* remaster_text_font(int language)
{
    return language > 0 && language < REMASTER_TEXT_LANGUAGES ? remaster_text_fonts[language] : NULL;
}

/**
 * @brief Open the text in a language, unless it's the one open: the Remaster's file of it, or the language pack in use.
 * @param language LOM_REMASTER_TEXT_* or LOM_NATIVE_TEXT_PACK. The PS1's text, or anything out of range, closes it.
 * @return Nonzero when that language's text is open, in remaster_text_source.
 */
int remaster_text_open(int language);

/**
 * @brief Check whether one of the Remaster's languages or a language pack is open, so its text, and the extra letters
 *        it needs, are in use.
 * @note It stays open when the player picks another language, until remaster_text_open opens that one with the next
 *       room, as the text already on screen was made from it. A pack also stops being open when the mods stop.
 * @return 1 when one is; 0 when the game's text is the PS1's.
 */
int remaster_text_active(void);

/**
 * @brief Close the CJK font of the language that was loaded, if any.
 */
void remaster_text_close_font(void);

/**
 * @brief Find a character in the loaded language's CJK font, shrinking its
 *        glyph to the PS1's size the first time it's asked for.
 * @param c The character, as a Unicode code point.
 * @return Its wide code (LOM_NATIVE_TEXT_WIDE_BASE and up), or -1 when the font
 *         doesn't have it, can't be read, or has no room for more glyphs.
 */
int remaster_text_wide_code(uint32_t c);

/**
 * @brief The character a wide code stands for, the other way from
 *        remaster_text_wide_code.
 * @param index The code's index past LOM_NATIVE_TEXT_WIDE_BASE.
 * @return Its Unicode code point, or 0 when there's no such code.
 */
uint32_t remaster_text_wide_char(int index);

/**
 * @brief Say where a line may break around a character, by the rules of
 *        Japanese and Chinese text.
 * @param c The character, as a Unicode code point.
 * @return LOM_NATIVE_TEXT_BREAK_BEFORE, LOM_NATIVE_TEXT_BREAK_AFTER, both, or
 *         0 for letters, digits and Hangul, which only break at spaces.
 */
int remaster_text_char_breaks(uint32_t c);

/**
 * @brief Find the PS1 font's extra character for an accented letter or a
 *        symbol drawn to match it.
 * @param c The character, as a Unicode code point.
 * @return Its index past the end of the PS1 font (after TEXT_EXTRA), or -1
 *         when there's none. It's never 0, so the byte after TEXT_EXTRA is
 *         never the end code: the first entry of the table is left empty.
 */
int remaster_text_letter_index(uint32_t c);

/**
 * @brief The character one of the PS1 font's extra characters stands for, the
 *        other way from remaster_text_letter_index.
 * @param index Its index past the end of the PS1 font (after TEXT_EXTRA).
 * @return Its Unicode code point, or 0 when there's no such character.
 */
uint32_t remaster_text_letter_code(int index);

/**
 * @brief Keep only the [ps4] part of a string that has [ps4], [switch] and
 *        [pc] versions, since its button names are the PlayStation's.
 * @param s The string.
 * @param out Where to write the result.
 * @param room Bytes at @p out.
 * @return @p s when it has no versions, @p out with the PS4's, or NULL when
 *         that doesn't fit in @p room.
 */
const char* remaster_text_one_platform(const char* s, char* out, size_t room);

/**
 * @brief Turn a string of the Remaster's markup into the PS1's text codes.
 * @param s The string, in UTF-8.
 * @param out Where to write the PS1 text, ended by TEXT_END unless the
 *        markup ends it with TEXT_FINISH.
 * @param room Bytes at @p out.
 * @return The PS1 text's length in bytes, or -1 when it has something the PS1
 *         can't show or doesn't fit.
 */
int remaster_text_convert(const char* s, unsigned char* out, int room);

/**
 * @brief Say why a string of the Remaster's markup can't be turned into the PS1's text codes, as
 *        remaster_text_convert() would turn it: the first character, tag or name it can't show, or that it's too long.
 * @param s The string, in UTF-8.
 * @param room The bytes it has to fit in, as PS1 text.
 * @param why Where to write why.
 * @param why_room Bytes at @p why.
 * @return @p why, or NULL when the string can be turned.
 */
const char* remaster_text_convert_why(const char* s, int room, char* why, size_t why_room);

/**
 * @brief Turn PS1 text into the Remaster's markup, the other way from remaster_text_convert: what a language pack would
 *        have to say to show it just as it is. A code the markup has no mark, tag or field for is written as
 *        <ps1_XX>, its byte in hex, and so is a character that would otherwise read as markup ('<', '_', '{', '}').
 * @param ps1 The text.
 * @param limit Where its buffer ends.
 * @param out Where to write the markup, in UTF-8.
 * @param room Bytes at @p out.
 * @return The markup's length in bytes, or -1 when it doesn't fit or the PS1 text has no end code.
 * @note The markup is checked by turning it back, as a language pack's text is turned, and has to give the very same
 *       bytes.
 */
int remaster_text_markup(const unsigned char* ps1, const unsigned char* limit, char* out, size_t room);

typedef struct RemasterTextExport RemasterTextExport;

/**
 * @brief Start an export with nothing in it and no font, for exporting a part of the disc's text on its own.
 * @return The export, to free with remaster_text_export_free(), or NULL when there's no memory.
 */
RemasterTextExport* remaster_text_export_new(void);

/**
 * @brief Free an export remaster_text_export_new() started, and what it has made.
 * @param e The export, or NULL.
 */
void remaster_text_export_free(RemasterTextExport* e);

/**
 * @brief Write PS1 text with each run of letters the North American disc packs it with spelled out, as FIELD draws
 *        it: codes 20 to 24 and 26 to 30 each stand for a run, code 31 and a byte for a later one, and code 18 for one
 *        too, after a space when its first byte is 0. The runs are in FIELD's font.
 * @param font FIELD's font (MAP/FDATA/FONT.PRS), unpacked.
 * @param font_size Its size.
 * @param s The text.
 * @param limit Where its buffer ends.
 * @param out Where to write it, up to and including its end code.
 * @param room Bytes at @p out.
 * @return 0, or -1 when a run isn't in the font, the text has no end code or it doesn't fit.
 */
int remaster_text_spell_runs(const unsigned char* font, size_t font_size, const unsigned char* s, const unsigned char* limit, unsigned char* out, size_t room);

/**
 * @brief Start, or go back to, one of the tables lom_native_text_export() is writing.
 * @param e The export.
 * @param name The table's name.
 * @return 0 for a new table, 1 for one there was already (whose strings then stay as they are, the new ones only
 *         counted when they differ), or -1 when there's no memory.
 */
int remaster_text_export_table(RemasterTextExport* e, const char* name);

/**
 * @brief Add a string to the table being exported.
 * @param e The export.
 * @param key The string's key.
 * @param text The string, in the Remaster's markup.
 */
void remaster_text_export_text(RemasterTextExport* e, const char* key, const char* text);

/**
 * @brief Add a string of PS1 text to the table being exported, as markup.
 * @param e The export.
 * @param key The string's key.
 * @param ps1 The text.
 * @param limit Where its buffer ends.
 * @return 0, or -1 when it can't be written as markup and is left out.
 */
int remaster_text_export_ps1(RemasterTextExport* e, const char* key, const unsigned char* ps1, const unsigned char* limit);

/**
 * @brief Say which of the Remaster's tables one of the game's text resources has its words in.
 * @param name The resource's name, from lom_text_resource_at().
 * @param tables Set to how many tables the resource has, or 0 for one that's a table on its own.
 * @return The Remaster's name for each table (NULL for one whose strings aren't words and stay the PS1's), one for a
 *         resource that's a table on its own; NULL when there's no resource by that name.
 */
const char* const* remaster_text_resource_names(const char* name, int* tables);

/**
 * @brief Read one of the disc's files, through the disc's provider.
 * @param path Its path on the disc.
 * @param size Set to its size.
 * @return Its bytes, to free, or NULL when it can't be read.
 */
unsigned char* remaster_text_read_disc_file(const char* path, size_t* size);

/**
 * @brief The copy of one of the game's text resources in the language chosen, as the game asks for it.
 * @param name Its name for lom_text_resource_at(), like "menu" or "card_cload".
 * @param resources The game's own.
 * @return The copy, or @p resources when the text is the PS1's, the copy can't be made, or there's no resource by
 *         that name.
 */
void* remaster_text_table_copy(const char* name, void* resources);

/**
 * @brief Say whether the game finds a language pack's string for one of the strings lom --export-text writes, the way
 *        it looks for one: a table of words by the number at the end of its key ("itemname_27" or "27"), anything
 *        else by its key.
 * @param pack_table The pack's table of that name.
 * @param table The table's name.
 * @param key The key lom --export-text writes.
 * @return 1 when it does.
 */
int remaster_text_pack_has(const LomTextPackTable* pack_table, const char* table, const char* key);

/**
 * @brief Lay out every encyclopedia page in the language chosen, as the game does when one is opened, for lom
 *        --check-text.
 * @return How many pages were read.
 */
int remaster_text_check_pages(void);

/**
 * @brief Export the text of one of the overlays' resources, its tables named as the Remaster's are and its strings
 *        keyed by their number in hex ("itemname_1A"). An empty string is left out, except the ones a made item's name
 *        is joined by.
 * @param e The export.
 * @param name The resource's name, from lom_text_resource_at().
 * @param data The resource.
 * @param size Bytes from @p data to the end of the overlay.
 * @return 0, or -1 when it isn't a resource there's text for, or doesn't fit in @p size.
 */
int remaster_text_export_resource(RemasterTextExport* e, const char* name, const unsigned char* data, size_t size);

/**
 * @brief Export the names of the materials and types made items are named from, the workshop's, as the "name" table:
 *        "mtr_00:" for a material and "wpn_00:", "arm_00:" or "ist_00:" for a type, without the spaces around them.
 * @param e The export.
 * @return 0, or -1 when the workshop's names can't be read.
 */
int remaster_text_export_item_words(RemasterTextExport* e);

/**
 * @brief Export the names of the weapons, armor and instruments the game hands out ready made, bought or found: each
 *        template in the scenes' tables of them that the Remaster has a name for, in its "wpn", "arm" or "ist" table
 *        and keyed as the Remaster keys it ("wpn5_005.mes"), its name as the disc spells it ("LorantKnife").
 * @param e The export.
 * @return How many were exported.
 */
int remaster_text_export_item_templates(RemasterTextExport* e);

/**
 * @brief Spell out the runs of letters in PS1 text with the font the export reads them from.
 * @param e The export.
 * @param ps1 The text.
 * @param limit Where its buffer ends.
 * @param out Where to write it, up to and including its end code.
 * @param room Bytes at @p out.
 * @return 0, or -1 as remaster_text_spell_runs() says.
 */
int remaster_text_export_spell(const RemasterTextExport* e, const unsigned char* ps1, const unsigned char* limit, unsigned char* out, size_t room);

/**
 * @brief Export the encyclopedia's pages as the "jt" table, keyed as the Remaster keys them ("jt0001.mes"): each page
 *        a paragraph to a ▼, its lines joined back up and the room it left beside its picture taken out, since a page is
 *        laid out again from its text. A line starts a paragraph after a blank one or one ending in a colon, when it
 *        starts with + or -, or when it has no small letters, as a heading or an entry in a list has none; the first
 *        line is a heading on its own when its first word is in capitals. Where the Remaster made two of the PS1's
 *        pages one, the page with its number is kept, or else the first.
 * @param e The export.
 * @param merged Set to how many pages were left out for sharing the Remaster's page with another.
 * @return How many pages were exported, or -1 when no page could be read.
 */
int remaster_text_export_pages(RemasterTextExport* e, int* merged);

/**
 * @brief Say how many bytes of arguments follow a PS1 text code, as FIELD reads them.
 * @param code The code.
 * @return 2 for code 18, 1 for the codes with one (25 and 31 among them, but not 26 to 30, which stand for a run of
 *         letters on their own), otherwise 0.
 */
int remaster_text_argument_bytes(unsigned code);

/**
 * @brief Measure PS1 text, up to and including its end code.
 * @param s The text.
 * @param limit Where its buffer ends.
 * @return Its length in bytes, no further than @p limit.
 */
int remaster_text_ps1_length(const unsigned char* s, const unsigned char* limit);

/**
 * @brief Read one UTF-8 character.
 * @param s Where it starts.
 * @param bytes Set to how many bytes it takes.
 * @return Its code point, or 0xFFFD for a byte that doesn't start one.
 */
static inline uint32_t remaster_text_next_char(const char* s, int* bytes)
{
    const unsigned char* u = (const unsigned char*)s;

    if (u[0] < 0x80)
    {
        *bytes = 1;
        return u[0];
    }

    if ((u[0] & 0xE0) == 0xC0 && u[1])
    {
        *bytes = 2;
        return (uint32_t)(u[0] & 0x1F) << 6 | (u[1] & 0x3F);
    }

    if ((u[0] & 0xF0) == 0xE0 && u[1] && u[2])
    {
        *bytes = 3;
        return (uint32_t)(u[0] & 0x0F) << 12 | (uint32_t)(u[1] & 0x3F) << 6 | (u[2] & 0x3F);
    }

    *bytes = 1;
    return 0xFFFD;
}

/**
 * @brief Check whether a string starts with another.
 * @param s The string.
 * @param prefix What it might start with.
 * @return Nonzero when it does.
 */
static inline int remaster_text_starts(const char* s, const char* prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

/**
 * @brief Read a little-endian 32-bit word from a PS1 file.
 * @param p Its first byte.
 * @return The word.
 */
static inline uint32_t remaster_text_read_word(const unsigned char* p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/**
 * @brief Write a little-endian 32-bit word into a PS1 file.
 * @param p Its first byte.
 * @param v The word.
 */
static inline void remaster_text_write_word(unsigned char* p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

#endif
