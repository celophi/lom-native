#include "lom_native_remaster.h"
#include "remaster_internal.h"
#include "remaster_text.h"
#include "lom_native_widescreen.h"
#include "lom_native_draw.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WSEL_FILE "map_select.psb.m"

enum
{
    WSEL_LAND_MAP = 0,
    WSEL_WORLD_MAP = 1,
    WSEL_CURSOR = 2
};

typedef struct
{
    int picture;
    const char* label;
    int ps1[4];
    int hd[4];
    int wide;
} WselArt;

static const WselArt s_wsel_art[] = {
    {WSEL_LAND_MAP, "worldmap_map", {0, 0, 416, 416}, {0, 0, 1920, 1920}, 0},
    {WSEL_WORLD_MAP, "map_select_bg", {0, 0, 320, 224}, {240, 36, 1440, 1008}, 1},
    {WSEL_WORLD_MAP, "map_select_map", {96, 48, 128, 120}, {5, 5, 563, 527}, 0},
    {WSEL_CURSOR, "worldmap_frame", {0, 0, 120, 118}, {0, 0, 500, 500}, 0},
};

#define WSEL_ART_COUNT ((int)(sizeof(s_wsel_art) / sizeof(s_wsel_art[0])))
#define WSEL_ZOOM_ART 2
#define SPRITE_WORDS 4
#define QUAD_WORDS 9

/**
 * @brief Check whether the Remaster's pictures are drawn on one of the screens.
 * @param screen Its switch, LOM_REMASTER_SWITCH_*.
 * @return Nonzero when the Remaster was found and the screen's switch is on.
 */
static int enabled(int screen)
{
    return lom_native_remaster_found() && lom_native_remaster_uses(screen);
}

/**
 * @brief Load all the Remaster's art for one of WSEL's pictures.
 * @param picture Which picture.
 * @return Nonzero when it has art and all of it can be drawn, so a picture is
 *         never half the PS1's and half the Remaster's.
 */
static int wsel_art_ready(int picture)
{
    int found = 0;

    for (int i = 0; i < WSEL_ART_COUNT; ++i)
    {
        if (s_wsel_art[i].picture == picture)
        {
            if (!lom_remaster_picture_ready(WSEL_FILE, s_wsel_art[i].label, NULL, NULL))
            {
                return 0;
            }

            found = 1;
        }
    }

    return found;
}

/**
 * @brief Scale a distance from one size to another, rounding.
 * @param value The distance.
 * @param from The size it's measured against.
 * @param to The size to scale it to.
 * @return The scaled distance.
 */
static int scale(int value, int from, int to)
{
    return (value * to + from / 2) / from;
}

#define WORD_BYTES 128

typedef struct
{
    int count;
    void (*key)(int which, char* key, size_t room);
    char (*texts)[WORD_BYTES];
    int language;
} RemasterWords;

/**
 * @brief Read a screen's words from one of the Remaster's text files, where its graphic_str table keeps the words its
 *        screens draw.
 * @param psb The file.
 * @param words The screen's words, set to what the file has for each key.
 */
static void read_words(const LomPsb* psb, RemasterWords* words)
{
    size_t group;
    memset(words->texts, 0, sizeof(words->texts[0]) * (size_t)words->count);

    if (lom_psb_member(psb, psb->root, "graphic_str", &group) != 0)
    {
        return;
    }

    for (int i = 0; i < words->count; ++i)
    {
        char key[64];
        size_t value;
        const char* text;

        words->key(i, key, sizeof(key));

        if (lom_psb_member(psb, group, key, &value) == 0 && (text = lom_psb_string(psb, value)) != NULL)
        {
            snprintf(words->texts[i], sizeof(words->texts[i]), "%s", text);
        }
    }
}

/**
 * @brief One of a screen's words in the language of the Remaster's names (lom_remaster_names_language), from its text
 *        file for it, read once per language: the one in use when the Remaster's text is, otherwise opened for them.
 * @param words The screen's words.
 * @param which Which.
 * @return The words in UTF-8, or NULL when the Remaster hasn't them.
 */
static const char* remaster_word(RemasterWords* words, int which)
{
    const int language = lom_remaster_names_language();

    if (language != words->language)
    {
        words->language = language;
        memset(words->texts, 0, sizeof(words->texts[0]) * (size_t)words->count);

        if (remaster_text_active() && remaster_text_language == language)
        {
            read_words(&remaster_text_psb, words);
        }
        else if (language > LOM_REMASTER_TEXT_PS1 && language < REMASTER_TEXT_LANGUAGES)
        {
            char path[PATH_SIZE];
            size_t size = 0;
            LomPsb psb;
            snprintf(path, sizeof(path), "%s/text/%s.psb.m", lom_native_remaster_root(), remaster_text_languages[language]);
            unsigned char* data = lom_remaster_load(path, &size);

            if (data && lom_psb_open(&psb, data, size) == 0)
            {
                read_words(&psb, words);
                lom_psb_close(&psb);
            }

            free(data);
        }
    }

    return which >= 0 && which < words->count && words->texts[which][0] ? words->texts[which] : NULL;
}

/**
 * @brief Make a part that covers a rectangle on the screen.
 * @param part The part, whose xy is set.
 * @param x0 The rectangle's left.
 * @param y0 Its top.
 * @param x1 Its right.
 * @param y1 Its bottom.
 */
static void set_rect_xy(LomRemasterPart* part, int x0, int y0, int x1, int y1)
{
    const int xy[8] = {x0, y0, x1, y0, x0, y1, x1, y1};
    memcpy(part->xy, xy, sizeof(xy));
}

/**
 * @brief Make the part of a repainted picture that one rectangle of the PS1's
 *        covers, scaled from where the PS1's picture is to where the
 *        Remaster's is. A picture painted wide reaches on into a wide frame's
 *        sides from the PS1 picture's edges.
 * @param file The Remaster's file.
 * @param label The picture's label in it.
 * @param ps1 Where the PS1's picture is: x, y, width and height.
 * @param hd Where the same is on the Remaster's picture.
 * @param wide Nonzero when the Remaster's picture is painted wide.
 * @param x Where the PS1's picture's top left is on the screen.
 * @param y The same, down.
 * @param rect The rectangle: x, y, width and height on the screen.
 * @param margin The wide frame's margin, or 0.
 * @param part Set to the part.
 * @return 1 when the rectangle covers some of the picture, otherwise 0.
 */
static int art_part(const char* file, const char* label, const int ps1[4], const int hd[4], int wide, int x, int y, const int rect[4], int margin,
                    LomRemasterPart* part)
{
    const int left = rect[0] - x, top = rect[1] - y;
    const int x0 = left > ps1[0] ? left : ps1[0];
    const int y0 = top > ps1[1] ? top : ps1[1];
    const int x1 = left + rect[2] < ps1[0] + ps1[2] ? left + rect[2] : ps1[0] + ps1[2];
    const int y1 = top + rect[3] < ps1[1] + ps1[3] ? top + rect[3] : ps1[1] + ps1[3];

    if (x0 >= x1 || y0 >= y1)
    {
        return 0;
    }

    const int reach = wide ? margin : 0;
    const int wide_x0 = x0 == ps1[0] ? x0 - reach : x0;
    const int wide_x1 = x1 == ps1[0] + ps1[2] ? x1 + reach : x1;
    const int u0 = hd[0] + scale(wide_x0 - ps1[0], ps1[2], hd[2]);
    const int v0 = hd[1] + scale(y0 - ps1[1], ps1[3], hd[3]);
    const int u1 = hd[0] + scale(wide_x1 - ps1[0], ps1[2], hd[2]);
    const int v1 = hd[1] + scale(y1 - ps1[1], ps1[3], hd[3]);
    memset(part, 0, sizeof(*part));
    snprintf(part->file, sizeof(part->file), "%s", file);
    snprintf(part->label, sizeof(part->label), "%s", label);
    part->area[0] = u0;
    part->area[1] = v0;
    part->area[2] = u1 - u0;
    part->area[3] = v1 - v0;
    set_rect_xy(part, x + wide_x0, y + y0, x + wide_x1, y + y1);
    return 1;
}

/**
 * @brief Make the placements that draw parts, in order, chained into one
 *        command.
 * @param parts The parts.
 * @param count How many.
 * @return The first placement, or -1 when there's nothing to draw or one of
 *         them can't be.
 */
static int place_parts(const LomRemasterPart parts[], int count)
{
    int first = -1, last = -1;

    for (int i = 0; i < count; ++i)
    {
        const int placed = lom_remaster_picture_place(parts[i].file, parts[i].label, parts[i].area, parts[i].xy, -1, last);

        if (placed < 0)
        {
            return -1;
        }

        last = placed;
        first = first < 0 ? placed : first;
    }

    return first;
}

/**
 * @note s_wsel_art says where each repainted picture goes, as x, y, width and
 *       height on the PS1's picture and on the Remaster's, found by lining the
 *       two up. The wall is the PS1's at 4.5 times, with more of the room at
 *       the sides. The small map on it is its own picture, drawn over the
 *       wall's, and it's also what the zoom stretches; it has a black edge the
 *       PS1's doesn't, which is left out. The PS1 draws the hero, the prompt,
 *       the darkening and the cell shading, which the Remaster has no art for.
 *       The wall is painted wider than the PS1's, so in a wide frame its
 *       strips at the picture's sides reach on into the frame's sides.
 */
int lom_remaster_wsel_parts(int picture, int x, int y, const int rect[4], int margin, LomRemasterPart parts[], int max)
{
    int count = 0;

    for (int i = 0; i < WSEL_ART_COUNT && count < max; ++i)
    {
        const WselArt* art = &s_wsel_art[i];

        if (art->picture == picture && art_part(WSEL_FILE, art->label, art->ps1, art->hd, art->wide, x, y, rect, margin, &parts[count]))
        {
            ++count;
        }
    }

    return count;
}

/**
 * @brief Make the placements that draw the Remaster's art for one sprite of
 *        one of WSEL's pictures: every part of the art the sprite covers, in
 *        order, chained into one command.
 * @param picture Which picture.
 * @param x Where the picture's top left is on the screen.
 * @param y The same, down.
 * @param rect The sprite: x, y, width and height on the screen.
 * @return The first placement, or -1 when there's nothing to draw.
 */
static int wsel_place(int picture, int x, int y, const int rect[4])
{
    LomRemasterPart parts[WSEL_ART_COUNT];
    return place_parts(parts, lom_remaster_wsel_parts(picture, x, y, rect, lom_native_widescreen_margin(), parts, WSEL_ART_COUNT));
}

void lom_remaster_wsel_loaded(void)
{
    if (enabled(LOM_REMASTER_SWITCH_WORLD_SELECT))
    {
        for (int picture = WSEL_LAND_MAP; picture <= WSEL_CURSOR; ++picture)
        {
            wsel_art_ready(picture);
        }
    }
}

/**
 * @brief Draw the Remaster's art for one of WSEL's pictures over the sprites
 *        the game built for it. The cursor's drop shadow draws nothing, since
 *        the Remaster's frame has its own.
 * @param code The first sprite's code word.
 * @param stride How far each next sprite's is, in bytes.
 * @param count How many sprites.
 * @param picture Which picture (WSEL_SPRITE_*).
 * @param shadow Nonzero for the cursor's drop shadow.
 * @param x Where its top left is on the screen.
 * @param y The same, down.
 */
void lom_remaster_wsel_picture(void* code, int stride, int count, int picture, int shadow, int x, int y)
{
    if (!code || count <= 0 || !enabled(LOM_REMASTER_SWITCH_WORLD_SELECT) || !wsel_art_ready(picture))
    {
        return;
    }

    for (int i = 0; i < count; ++i)
    {
        uint32_t* words = (uint32_t*)((unsigned char*)code + (size_t)i * (size_t)stride);

        if (shadow)
        {
            lom_remaster_picture_command(words, SPRITE_WORDS, -1);
            continue;
        }

        const int rect[4] = {(int16_t)(words[1] & 0xFFFF), (int16_t)(words[1] >> 16), (int)(words[3] & 0xFFFF), (int)(words[3] >> 16)};
        const int placement = wsel_place(picture, x, y, rect);

        if (placement >= 0)
        {
            lom_remaster_picture_command(words, SPRITE_WORDS, placement);
        }
    }
}

int lom_remaster_wsel_wide(void)
{
    return enabled(LOM_REMASTER_SWITCH_WORLD_SELECT) && wsel_art_ready(WSEL_WORLD_MAP);
}

void lom_remaster_wsel_zoom(void* code)
{
    if (!code || !enabled(LOM_REMASTER_SWITCH_WORLD_SELECT) || !wsel_art_ready(WSEL_WORLD_MAP))
    {
        return;
    }

    uint32_t* words = code;
    int xy[8];

    for (int corner = 0; corner < 4; ++corner)
    {
        const uint32_t point = words[1 + corner * 2];
        xy[corner * 2] = (int16_t)(point & 0xFFFF);
        xy[corner * 2 + 1] = (int16_t)(point >> 16);
    }

    const WselArt* art = &s_wsel_art[WSEL_ZOOM_ART];
    const int placement = lom_remaster_picture_place(WSEL_FILE, art->label, art->hd, xy, (int)(words[4] >> 16), -1);

    if (placement >= 0)
    {
        lom_remaster_picture_command(words, QUAD_WORDS, placement);
    }
}

#define KAMEO_FILE "kameo.psb.m"
#define CELL_W 48
#define CELL_H 56
#define KAMEO_W 260
#define KAMEO_H 300
#define DAYS 6
#define SHELL_ROW 3
#define DAY_NAME_SCALE_NUM 9
#define DAY_NAME_SCALE_DEN 2
#define DAY_NAME_DROP 4
#define DAY_NAME_ROW 32
#define HIDUKE_W 512
#define HIDUKE_H 1024
#define PANEL_FILE "mana_panel.psb.m"
#define PANEL_STAGES 10
#define LABEL_SCALE_NUM 2
#define LABEL_SCALE_DEN 9
#define LAND_CLEARED_CLUT_ROW 506
#define LANDS 64

static const char* const s_day_spirits[DAYS] = {"salamander_k", "aura_k", "gnome_k", "jinn_k", "dryad_k", "undine_k"};

static int s_status_last = -1;

static const char* const s_day_name_files[LOM_REMASTER_TEXT_COUNT] = {"hiduke_en", "hiduke_en", "hiduke_ge", "hiduke_fr", "hiduke_sp",
                                                                      "hiduke",    "hiduke_kr", "hiduke_cn", "hiduke_cn"};
static const char* const s_land_name_folders[LOM_REMASTER_TEXT_COUNT] = {"US", "US", "DE", "FR", "ES", "JP", "KR", "CN", "TW"};

int lom_remaster_names_language(void)
{
    const int text = lom_native_remaster_text_in_use();

    if (text > LOM_REMASTER_TEXT_PS1 && text < LOM_REMASTER_TEXT_COUNT)
    {
        return text;
    }

#if defined(VERSION_JP)
    return LOM_REMASTER_TEXT_JAPANESE;
#else
    return LOM_REMASTER_TEXT_ENGLISH;
#endif
}

/**
 * @brief Read a sprite's screen rectangle and texture position.
 * @param words The sprite's words from its code word.
 * @param rect Set to x, y, width and height on the screen.
 * @param u Set to its texture position across.
 * @param v And down.
 */
static void read_sprite(const uint32_t* words, int rect[4], int* u, int* v)
{
    rect[0] = (int16_t)(words[1] & 0xFFFF);
    rect[1] = (int16_t)(words[1] >> 16);
    rect[2] = (int)(words[3] & 0xFFFF);
    rect[3] = (int)(words[3] >> 16);
    *u = (int)(words[2] & 0xFF);
    *v = (int)((words[2] >> 8) & 0xFF);
}

/**
 * @note The day names are one 96 by 192 picture, a 32-pixel row a day, and
 *       the Remaster's are the same at 4.5 times, at the left of a wider
 *       picture, in each language, but each name sits 4 pixels higher in its
 *       row than the PS1's, so it's drawn that much lower to stay on the glow
 *       behind it.
 */
int lom_remaster_day_name_part(int language, int u, int v, const int rect[4], LomRemasterPart* part)
{
    if (language <= LOM_REMASTER_TEXT_PS1 || language >= LOM_REMASTER_TEXT_COUNT || v < 0 || v / DAY_NAME_ROW >= DAYS)
    {
        return -1;
    }

    memset(part, 0, sizeof(*part));
    snprintf(part->file, sizeof(part->file), "system/image/%s.psb.m", s_day_name_files[language]);
    part->area[0] = scale(u, DAY_NAME_SCALE_DEN, DAY_NAME_SCALE_NUM);
    part->area[1] = scale(v, DAY_NAME_SCALE_DEN, DAY_NAME_SCALE_NUM);
    part->area[2] = scale(rect[2], DAY_NAME_SCALE_DEN, DAY_NAME_SCALE_NUM);
    part->area[3] = scale(rect[3], DAY_NAME_SCALE_DEN, DAY_NAME_SCALE_NUM);
    set_rect_xy(part, rect[0], rect[1] + DAY_NAME_DROP, rect[0] + rect[2], rect[1] + DAY_NAME_DROP + rect[3]);
    return part->area[0] + part->area[2] <= HIDUKE_W && part->area[1] + part->area[3] <= HIDUKE_H ? 0 : -1;
}

/**
 * @note The PS1 keeps the six days' spirits in their shells as 48 by 56
 *       cells, two to a row, with the empty shell on the fourth row; each of
 *       the Remaster's spirits and its shell is one such cell at about 5.4
 *       times.
 */
int lom_remaster_kameo_part(int shell, int u, int v, const int rect[4], LomRemasterPart* part)
{
    const int column = u / CELL_W, row = v / CELL_H, day = row * 2 + column;
    const char* label = shell ? (row == SHELL_ROW && column == 0 ? "none_k" : NULL) : row < SHELL_ROW && day < DAYS ? s_day_spirits[day] : NULL;

    if (!label)
    {
        return -1;
    }

    memset(part, 0, sizeof(*part));
    snprintf(part->file, sizeof(part->file), "%s", KAMEO_FILE);
    snprintf(part->label, sizeof(part->label), "%s", label);
    part->area[0] = scale(u - column * CELL_W, CELL_W, KAMEO_W);
    part->area[1] = scale(v - row * CELL_H, CELL_H, KAMEO_H);
    part->area[2] = scale(rect[2], CELL_W, KAMEO_W);
    part->area[3] = scale(rect[3], CELL_H, KAMEO_H);
    set_rect_xy(part, rect[0], rect[1], rect[0] + rect[2], rect[1] + rect[3]);
    return part->area[0] + part->area[2] <= KAMEO_W && part->area[1] + part->area[3] <= KAMEO_H ? 0 : -1;
}

/**
 * @brief Draw the Remaster's art for a part of the world map's status corner.
 * @param code The sprite's code word.
 * @param part LOM_REMASTER_WMAP_*.
 * @note The PS1 draws the spirit, then its shell around it, through the hole
 *       in the shell. The Remaster's shell is solid inside, with the spirit on
 *       top, so the spirits are drawn after the shell, by the shell's command
 *       (s_status_last is this frame's last placement in it), each in its own
 *       color and blending for its fade.
 */
void lom_remaster_wmap_status(void* code, int part)
{
    if (!code || !enabled(LOM_REMASTER_SWITCH_WORLD_MAP))
    {
        return;
    }

    uint32_t* words = code;
    int rect[4], u, v;
    LomRemasterPart art;
    read_sprite(words, rect, &u, &v);

    if (part == LOM_REMASTER_WMAP_DAY_NAME)
    {
        if (lom_remaster_day_name_part(lom_remaster_names_language(), u, v, rect, &art) == 0)
        {
            const int placement = lom_remaster_picture_place(art.file, NULL, art.area, art.xy, -1, -1);

            if (placement >= 0)
            {
                lom_remaster_picture_command(words, SPRITE_WORDS, placement);
            }
        }

        return;
    }

    const int shell = part == LOM_REMASTER_WMAP_SHELL;
    int w = 0, h = 0;

    if (shell)
    {
        s_status_last = -1;
    }

    if (lom_remaster_kameo_part(shell, u, v, rect, &art) != 0 || !lom_remaster_picture_ready(art.file, art.label, &w, &h) || w != KAMEO_W || h != KAMEO_H)
    {
        return;
    }

    if (shell)
    {
        const int placement = lom_remaster_picture_place(art.file, art.label, art.area, art.xy, -1, -1);

        if (placement >= 0)
        {
            lom_remaster_picture_command(words, SPRITE_WORDS, placement);
            s_status_last = placement;
        }

        return;
    }

    if (s_status_last < 0)
    {
        return;
    }

    const unsigned flags = words[0] >> 24;
    const int placement = lom_remaster_picture_place(art.file, art.label, art.area, art.xy, -1, s_status_last);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, flags & 1 ? 0x808080 : (int)(words[0] & 0xFFFFFF), (flags & 2) != 0);
        lom_remaster_picture_command(words, SPRITE_WORDS, -1);
        s_status_last = placement;
    }
}

/**
 * @note A land's name glows green once it's cleared and yellow before, as the
 *       Remaster's two banners do; an artifact's name has its own.
 */
int lom_remaster_land_name_file(int language, int selection, int clut_row, char* file, size_t size)
{
    if (selection < 0 || selection >= 2 * LANDS || language <= LOM_REMASTER_TEXT_PS1 || language >= LOM_REMASTER_TEXT_COUNT)
    {
        return -1;
    }

    const char* kind = selection >= LANDS ? "artifactname" : (clut_row & ~1) == LAND_CLEARED_CLUT_ROW ? "landname" : "landname_c";
    snprintf(file, size, "system/image/land_name/%s/map_%s_%04d.psb.m", s_land_name_folders[language], kind, selection % LANDS + 1);
    return 0;
}

void lom_remaster_land_name_xy(const int text[4], int w, int h, int xy[8])
{
    const int center_x2 = 2 * text[0] + text[2], center_y2 = 2 * text[1] + text[3];
    const int width = w * LABEL_SCALE_NUM / LABEL_SCALE_DEN, height = h * LABEL_SCALE_NUM / LABEL_SCALE_DEN;
    const int x0 = (center_x2 - width) / 2, y0 = (center_y2 - height) / 2, x1 = (center_x2 + width + 1) / 2, y1 = (center_y2 + height + 1) / 2;
    const int points[8] = {x0, y0, x1, y0, x0, y1, x1, y1};
    memcpy(xy, points, sizeof(points));
}

/**
 * @brief Draw the Remaster's banner for a land's name on the world map,
 *        centered on where the PS1's name has anything drawn.
 * @param code The sprite's code word.
 * @param selection The land, or 64 plus it for its artifact's name.
 * @param tpage The name's texture page.
 * @note The PS1 adds its name to what's under it, which would wash out the
 *       banner's colors, so the banner is drawn over it instead.
 */
void lom_remaster_wmap_label(void* code, int selection, int tpage)
{
    if (!code || !enabled(LOM_REMASTER_SWITCH_WORLD_MAP))
    {
        return;
    }

    uint32_t* words = code;
    int rect[4], u, v;
    char file[96];
    int w = 0, h = 0;
    read_sprite(words, rect, &u, &v);

    if (lom_remaster_land_name_file(lom_remaster_names_language(), selection, (int)((words[2] >> 22) & 0x1FF), file, sizeof(file)) != 0 ||
        !lom_remaster_picture_ready(file, NULL, &w, &h))
    {
        return;
    }

    int bounds[4] = {0, 0, rect[2], rect[3]};
    lom_remaster_vram_bounds((tpage & 0xF) * 64, (tpage >> 4 & 1) * 256, u, v, rect[2], rect[3], bounds);
    const int text[4] = {rect[0] + bounds[0], rect[1] + bounds[1], bounds[2], bounds[3]};
    int xy[8];
    lom_remaster_land_name_xy(text, w, h, xy);
    const int placement = lom_remaster_picture_place(file, NULL, NULL, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, -1, 0);
        lom_remaster_picture_command(words, SPRITE_WORDS, placement);
    }
}

/**
 * @brief Draw the Remaster's panel in place of the world map's. It's the
 *        PS1's at 4.5 times, so it covers the same four points.
 * @param code The quad's code word.
 * @param stage The tree's growth, from 0.
 */
void lom_remaster_wmap_panel(void* code, int stage)
{
    if (!code || !enabled(LOM_REMASTER_SWITCH_WORLD_MAP))
    {
        return;
    }

    char label[16];
    snprintf(label, sizeof(label), "panel%02d", (stage < 0 ? 0 : stage >= PANEL_STAGES ? PANEL_STAGES - 1 : stage) + 1);

    uint32_t* words = code;
    int xy[8];

    for (int corner = 0; corner < 4; ++corner)
    {
        const uint32_t point = words[1 + corner * 2];
        xy[corner * 2] = (int16_t)(point & 0xFFFF);
        xy[corner * 2 + 1] = (int16_t)(point >> 16);
    }

    const int placement = lom_remaster_picture_place(PANEL_FILE, label, NULL, xy, (int)(words[4] >> 16), -1);

    if (placement >= 0)
    {
        lom_remaster_picture_command(words, QUAD_WORDS, placement);
    }
}

#define SPIRIT_FILE "spirit_anime.psb.m"
#define METER_FILE "spirit_meter.psb.m"
#define SPIRITS 8
#define SPIRIT_FRAME 24
#define ORB 16
#define ORB_U 128
#define ORB_ROWS 4
#define ORB_SPRITES 16

static const char* const s_spirit_names[SPIRITS] = {"wilowisp", "sheid", "dryad", "aura", "salamander", "gnome", "jinn", "undine"};
static const int s_spirit_ps1_frames[SPIRITS] = {4, 4, 4, 4, 4, 5, 4, 3};
static const int s_spirit_hd_frames[SPIRITS] = {4, 3, 4, 4, 4, 6, 5, 4};

static const int s_orb_fill[ORB_SPRITES] = {0, -1, -1, -1, 0, 1, -1, -1, 0, -1, 2, -1, 0, -1, -1, 3};
static const int s_orb_shade[ORB_SPRITES] = {0x80, 0, 0, 0, 0x60, 0x80, 0, 0, 0x40, 0, 0x80, 0, 0x20, 0, 0, 0x80};

static const int s_orb_art[4] = {30, 30, 68, 68};
static const int s_orb_area[4] = {2, 2, 13, 12};
static const int s_spirit_area[4] = {2, 2, 20, 20};

/**
 * @note The PS1 animates each spirit in its own row of 24 by 24 frames; the
 *       Remaster has its own frames, not always as many, so the PS1's are
 *       spread across them. A spirit's strength in a place is one of 16
 *       16-by-16 orbs, but the game only uses seven: empty for neutral, a
 *       third, two thirds or all of it in the spirit's color for stronger, and
 *       darker empty ones for weaker. The Remaster has no art for those, so
 *       its empty orb is darkened the same way (s_orb_fill and s_orb_shade,
 *       -1 for the orbs the game doesn't use). s_orb_art is where the
 *       Remaster's orb is in its picture; s_orb_area and s_spirit_area are
 *       where the PS1's orb and spirit are in their sprites. The Remaster
 *       names Salamander's two fuller orbs without the m.
 */
int lom_remaster_spirit_part(int spirit, int kind, int u, int v, const int rect[4], LomRemasterPart* part, int* shade)
{
    if (spirit < 0 || spirit >= SPIRITS)
    {
        return -1;
    }

    memset(part, 0, sizeof(*part));
    *shade = 0x80;

    if (kind == LOM_REMASTER_WMAP_SPIRIT_ICON)
    {
        const int frame = u / SPIRIT_FRAME;

        if (rect[2] != SPIRIT_FRAME || rect[3] != SPIRIT_FRAME || v / SPIRIT_FRAME != spirit || frame >= s_spirit_ps1_frames[spirit])
        {
            return -1;
        }

        snprintf(part->file, sizeof(part->file), "%s", SPIRIT_FILE);
        snprintf(part->label, sizeof(part->label), "%s%d", s_spirit_names[spirit], frame * s_spirit_hd_frames[spirit] / s_spirit_ps1_frames[spirit] + 1);
    }
    else
    {
        const int sprite = (u - ORB_U) / ORB * ORB_ROWS + v / ORB;

        if (rect[2] != ORB || rect[3] != ORB || u < ORB_U || sprite < 0 || sprite >= ORB_SPRITES || s_orb_fill[sprite] < 0)
        {
            return -1;
        }

        const int fill = s_orb_fill[sprite];
        snprintf(part->file, sizeof(part->file), "%s", METER_FILE);
        memcpy(part->area, s_orb_art, sizeof(s_orb_art));
        *shade = s_orb_shade[sprite];

        if (fill == 0)
        {
            snprintf(part->label, sizeof(part->label), "zero");
        }
        else
        {
            snprintf(part->label, sizeof(part->label), "%s%d%s", s_spirit_names[spirit], fill, spirit == 4 && fill > 1 ? "" : "m");
        }
    }

    const int* area = kind == LOM_REMASTER_WMAP_SPIRIT_ICON ? s_spirit_area : s_orb_area;
    set_rect_xy(part, rect[0] + area[0], rect[1] + area[1], rect[0] + area[0] + area[2], rect[1] + area[1] + area[3]);
    return 0;
}

/**
 * @brief Draw the Remaster's art for a world map spirit or its strength.
 * @param code The sprite's code word.
 * @param spirit Which spirit, in the game's order.
 * @param kind LOM_REMASTER_WMAP_SPIRIT_*.
 * @note The PS1 marks these sprites semi-transparent as they fade, but their
 *       texels aren't, so they stay solid and only darken, never past the art
 *       as it's painted.
 */
void lom_remaster_wmap_spirit(void* code, int spirit, int kind)
{
    if (!code || !enabled(LOM_REMASTER_SWITCH_WORLD_MAP))
    {
        return;
    }

    uint32_t* words = code;
    int rect[4], u, v, shade;
    LomRemasterPart art;
    read_sprite(words, rect, &u, &v);

    if (lom_remaster_spirit_part(spirit, kind, u, v, rect, &art, &shade) != 0)
    {
        return;
    }

    const int placement = lom_remaster_picture_place(art.file, art.label, art.area[2] ? art.area : NULL, art.xy, -1, -1);

    if (placement < 0)
    {
        return;
    }

    const unsigned flags = words[0] >> 24;
    const unsigned color = flags & 1 ? 0x808080 : words[0] & 0xFFFFFF;
    unsigned shaded = 0;

    for (int channel = 0; channel < 24; channel += 8)
    {
        const unsigned level = (color >> channel) & 0xFF;
        shaded |= ((level < 0x80 ? level : 0x80) * (unsigned)shade / 0x80) << channel;
    }

    lom_remaster_picture_style(placement, (int)shaded, 0);
    lom_remaster_picture_command(words, SPRITE_WORDS, placement);
}

#define TITLE_FILE "system/image/title/title.psb.m"
#define TITLE_BACKGROUND "background"
#define TITLE_LAYERS 2
#define TITLE_COPYRIGHT "copyright_all"
#define TITLE_CURSOR "cursor"
#define TITLE_CURSOR_SIZE 16
#define TITLE_ITEM_LEFT 1
#define TITLE_ITEM_MIDDLE 9
#define TITLE_COPYRIGHT_CENTRE 52
#define TITLE_COPYRIGHT_MIDDLE 7
#define TITLE_ITEM_DIM 0x505050

static const int s_title_ps1[4] = {0, 0, 320, 224};
static const int s_title_hd[4] = {240, 36, 1440, 1008};
static const char* const s_title_logos[LOM_REMASTER_TEXT_COUNT] = {"logo-en", "logo-en", "logo-en", "logo-en", "logo-en",
                                                                   "logo-ja", "logo-ko", "logo-cn", "logo-tw"};

/**
 * @brief The Remaster's logo for a language: its English one for the
 *        European languages, which it has no logo of their own for.
 * @param language A LOM_REMASTER_TEXT_* other than LOM_REMASTER_TEXT_PS1.
 * @return The logo's label.
 */
static const char* title_logo(int language)
{
    return language > LOM_REMASTER_TEXT_PS1 && language < LOM_REMASTER_TEXT_COUNT ? s_title_logos[language] : s_title_logos[LOM_REMASTER_TEXT_ENGLISH];
}

/**
 * @note The PS1's title backdrop is one picture with its logo painted in. The
 *       Remaster's is a background, painted wide, with a logo in each
 *       language drawn over it, each a whole frame, and both line up with the
 *       PS1's picture at 4.5 times, as WSEL's wall does. Its logo sits higher
 *       than the PS1's, above the menu and the copyright line
 *       (lom_remaster_title_menu).
 */
int lom_remaster_title_parts(int language, const int rect[4], int margin, LomRemasterPart parts[], int max)
{
    const char* const labels[TITLE_LAYERS] = {TITLE_BACKGROUND, title_logo(language)};
    int count = 0;

    for (int i = 0; i < TITLE_LAYERS && count < max; ++i)
    {
        if (art_part(TITLE_FILE, labels[i], s_title_ps1, s_title_hd, 1, 0, 0, rect, margin, &parts[count]))
        {
            ++count;
        }
    }

    return count;
}

/**
 * @brief Load the Remaster's title art for the language in use.
 * @return Nonzero when HD pictures are on and the background and the logo
 *         can both be drawn.
 */
static int title_art_ready(void)
{
    return enabled(LOM_REMASTER_SWITCH_TITLE) && lom_remaster_picture_ready(TITLE_FILE, TITLE_BACKGROUND, NULL, NULL) &&
           lom_remaster_picture_ready(TITLE_FILE, title_logo(lom_remaster_names_language()), NULL, NULL);
}

void lom_remaster_title_backdrop(void* code, int stride, int count)
{
    if (!code || count <= 0 || !title_art_ready())
    {
        return;
    }

    for (int i = 0; i < count; ++i)
    {
        uint32_t* words = (uint32_t*)((unsigned char*)code + (size_t)i * (size_t)stride);
        const int x0 = (int16_t)(words[1] & 0xFFFF), y0 = (int16_t)(words[1] >> 16);
        const int x3 = (int16_t)(words[7] & 0xFFFF), y3 = (int16_t)(words[7] >> 16);
        const int rect[4] = {x0, y0, x3 - x0, y3 - y0};
        LomRemasterPart parts[TITLE_LAYERS];
        const int placement =
            place_parts(parts, lom_remaster_title_parts(lom_remaster_names_language(), rect, lom_native_widescreen_margin(), parts, TITLE_LAYERS));

        if (placement >= 0)
        {
            lom_remaster_picture_command(words, QUAD_WORDS, placement);
        }
    }
}

int lom_remaster_title_wide(void)
{
    return title_art_ready();
}

/**
 * @brief One of the Remaster's title pictures' size on the PS1's screen, as
 *        it's drawn at 4.5 times.
 * @param label The picture.
 * @param w Set to its width.
 * @param h Set to its height.
 * @return Nonzero when it can be drawn.
 */
static int title_picture_size(const char* label, int* w, int* h)
{
    int hd_w = 0, hd_h = 0;

    if (!lom_remaster_picture_ready(TITLE_FILE, label, &hd_w, &hd_h))
    {
        return 0;
    }

    *w = (hd_w * 2 + 4) / 9;
    *h = (hd_h * 2 + 4) / 9;
    return *w > 0 && *h > 0;
}

/**
 * @note The Remaster's menu words, cursor and copyright line are drawn at the
 *       same size as the PS1's, which they replace one for one: the words from
 *       the left of the PS1's and on their middle, dimmed when not chosen as
 *       the PS1 dims them; the cursor's four frames over the PS1's; and the
 *       copyright line on the middle of the PS1's. Its words are the ones it
 *       draws for its Asian languages, in English, as both discs' are;
 *       elsewhere it writes the same in its font.
 */
void lom_remaster_title_menu(void* code, int part, int index, int selected)
{
    static const char* const items[] = {"new_game_asia", "load_game_asia"};
    uint32_t* words = code;
    const char* label;
    int w = 0, h = 0;

    if (!code || !title_art_ready())
    {
        return;
    }

    const int x0 = (int16_t)(words[1] & 0xFFFF), y0 = (int16_t)(words[1] >> 16);
    int x, y;
    int area[4] = {0, 0, 0, 0};
    const int* part_area = NULL;

    switch (part)
    {
    case LOM_TITLE_MENU_COPYRIGHT:
        label = TITLE_COPYRIGHT;

        if (!title_picture_size(label, &w, &h))
        {
            return;
        }

        x = x0 + TITLE_COPYRIGHT_CENTRE - w / 2;
        y = y0 + TITLE_COPYRIGHT_MIDDLE - h / 2;
        break;

    case LOM_TITLE_MENU_ITEM:
        if (index < 0 || index >= (int)(sizeof(items) / sizeof(items[0])))
        {
            return;
        }

        label = items[index];

        if (!title_picture_size(label, &w, &h))
        {
            return;
        }

        x = x0 + TITLE_ITEM_LEFT;
        y = y0 + TITLE_ITEM_MIDDLE - h / 2;
        break;

    case LOM_TITLE_MENU_CURSOR:
        label = TITLE_CURSOR;

        if (!lom_remaster_picture_ready(TITLE_FILE, label, NULL, NULL))
        {
            return;
        }

        area[0] = (int)(words[2] & 0xFF);
        area[2] = TITLE_CURSOR_SIZE;
        area[3] = TITLE_CURSOR_SIZE;
        part_area = area;
        x = x0;
        y = y0;
        w = TITLE_CURSOR_SIZE;
        h = TITLE_CURSOR_SIZE;
        break;

    default:
        return;
    }

    const int xy[8] = {x, y, x + w, y, x, y + h, x + w, y + h};
    const int placement = lom_remaster_picture_place(TITLE_FILE, label, part_area, xy, -1, -1);

    if (placement >= 0 && part == LOM_TITLE_MENU_ITEM && !selected)
    {
        lom_remaster_picture_style(placement, TITLE_ITEM_DIM, -1);
    }

    if (placement >= 0)
    {
        lom_remaster_picture_command(words, QUAD_WORDS, placement);
    }
}

#define GNAME_FILE "name_input.psb.m"
#define GNAME_TAB_SHIFT (-60)
#define GNAME_BUTTONS 4
#define GNAME_BUTTON_X 48
#define GNAME_BUTTON_Y 100
#define GNAME_BUTTON_STEP 16
#define GNAME_BUTTON_W 34
#define GNAME_BUTTON_H 8
#define GNAME_CURSOR_LEFT 7
#define GNAME_CURSOR_DROP 3
#define GNAME_FIRST_BUTTON_POSITION 2
#define GNAME_FIRST_TAB_POSITION 6
#define GNAME_TABS 4
#define GNAME_GLYPH_OK 30
#define GNAME_GLYPH_DELETE 31
#define GNAME_GLYPH_UNDO 33
#define GNAME_GLYPH_FIRST_TAB 26
#define GNAME_GLYPH_LAST_TAB 29
#define GNAME_GLYPH_FIRST_ORNAMENT 36
#define GNAME_GLYPH_SCROLL_UP 34
#define GNAME_GLYPH_SCROLL_DOWN 35
#define GNAME_SCROLL_HAND "downwardhand"
#define GNAME_GLYPH_LAST_ORNAMENT 38
#define GNAME_ARROW_U 9
#define GNAME_ARROW_V 4
#define GNAME_ARROW_W 21
#define GNAME_ARROW_H 9

typedef struct
{
    int glyph;
    const char* label;
    int x, y, w, h;
} GnameArt;

static const GnameArt s_gname_art[] = {
    {2, "typewriter_paper", 1, 0, 190, 33},       {3, "typewriter", 0, 0, 64, 56},
    {14, "typewriter_anim_paper1", 1, 3, 20, 34}, {15, "typewriter_anim_paper2", 2, 3, 20, 34},
    {16, "typewriter_anim_paper3", 1, 4, 20, 34}, {17, "typewriter_anim_paper4", -1, 4, 20, 34},
    {24, "typewriter_anim_hand1", 5, 1, 20, 23},  {25, "typewriter_anim_hand2", 6, 4, 20, 23},
};

#define GNAME_ART_COUNT ((int)(sizeof(s_gname_art) / sizeof(s_gname_art[0])))

static const char* const s_gname_backgrounds[LOM_REMASTER_TEXT_COUNT] = {"bg_en", "bg_en", "bg_de", "bg_fr", "bg_es", "bg_jp", "bg_kr", "bg_ch", "bg_tw"};

static int s_gname_layout;

/**
 * @brief The Remaster's name entry background for a language, which has its
 *        buttons painted in.
 * @param language A LOM_REMASTER_TEXT_* other than LOM_REMASTER_TEXT_PS1.
 * @return The background's label.
 */
static const char* gname_background(int language)
{
    return language > LOM_REMASTER_TEXT_PS1 && language < LOM_REMASTER_TEXT_COUNT ? s_gname_backgrounds[language]
                                                                                  : s_gname_backgrounds[LOM_REMASTER_TEXT_ENGLISH];
}

/**
 * @note The Remaster's name entry is painted for a wide frame: its panel is
 *       wider than a 4:3 picture, with OK, delete (a keyboard on the
 *       Remaster), AUTO and UNDO painted in a column at its left, where the
 *       PS1 has them in a row above it. Its typewriter, the paper the name is
 *       typed on and the typing animation's paper and hands are the PS1's
 *       pictures repainted, at 4.5 times, each placed as the PS1's sits in its
 *       glyph's box, which the repaint is cut tighter than.
 */
int lom_remaster_gname_part(int glyph, const int rect[4], LomRemasterPart* part)
{
    for (int i = 0; i < GNAME_ART_COUNT; ++i)
    {
        const GnameArt* art = &s_gname_art[i];

        if (art->glyph == glyph)
        {
            memset(part, 0, sizeof(*part));
            snprintf(part->file, sizeof(part->file), "%s", GNAME_FILE);
            snprintf(part->label, sizeof(part->label), "%s", art->label);
            set_rect_xy(part, rect[0] + art->x, rect[1] + art->y, rect[0] + art->x + art->w, rect[1] + art->y + art->h);
            return 1;
        }
    }

    return 0;
}

int lom_remaster_gname_cursor_at(int position, int* x, int* y)
{
    if (position >= GNAME_FIRST_BUTTON_POSITION && position < GNAME_FIRST_BUTTON_POSITION + GNAME_BUTTONS)
    {
        *x = GNAME_BUTTON_X - GNAME_CURSOR_LEFT;
        *y = GNAME_BUTTON_Y + (position - GNAME_FIRST_BUTTON_POSITION) * GNAME_BUTTON_STEP + GNAME_CURSOR_DROP;
        return 1;
    }

    if (position >= GNAME_FIRST_TAB_POSITION && position < GNAME_FIRST_TAB_POSITION + GNAME_TABS)
    {
        *x += GNAME_TAB_SHIFT;
        return 1;
    }

    return 0;
}

/**
 * @brief Load the Remaster's name entry art.
 * @return Nonzero when its background, in the language in use, and every
 *         picture that replaces one of the PS1's can be drawn.
 */
static int gname_art_ready(void)
{
    if (!lom_remaster_picture_ready(GNAME_FILE, gname_background(lom_remaster_names_language()), NULL, NULL))
    {
        return 0;
    }

    for (int i = 0; i < GNAME_ART_COUNT; ++i)
    {
        if (!lom_remaster_picture_ready(GNAME_FILE, s_gname_art[i].label, NULL, NULL))
        {
            return 0;
        }
    }

    return 1;
}

int lom_remaster_gname_begin(void)
{
    s_gname_layout = enabled(LOM_REMASTER_SWITCH_NAME_ENTRY) && lom_native_widescreen_enabled() && gname_art_ready();
    return s_gname_layout;
}

void lom_remaster_gname_end(void)
{
    s_gname_layout = 0;
}

int lom_remaster_gname_layout(void)
{
    return s_gname_layout;
}

void lom_remaster_gname_background(void* code, int stride, int count)
{
    if (!code || count <= 0 || !s_gname_layout)
    {
        return;
    }

    const int whole[4] = {s_title_ps1[0], s_title_ps1[1], s_title_ps1[2], s_title_ps1[3]};
    LomRemasterPart part;
    const int placement =
        art_part(GNAME_FILE, gname_background(lom_remaster_names_language()), s_title_ps1, s_title_hd, 1, 0, 0, whole, lom_native_widescreen_margin(), &part)
            ? place_parts(&part, 1)
            : -1;

    for (int i = 0; i < count; ++i)
    {
        lom_remaster_picture_command((unsigned char*)code + (size_t)i * (size_t)stride, SPRITE_WORDS, i == 0 ? placement : -1);
    }
}

/**
 * @brief Move a sprite across.
 * @param words The sprite's words from its code word.
 * @param dx How far.
 */
static void shift_sprite(uint32_t* words, int dx)
{
    const int x = (int16_t)(words[1] & 0xFFFF) + dx;
    words[1] = (words[1] & 0xFFFF0000u) | ((uint32_t)x & 0xFFFF);
}

/**
 * @brief One of a glyph's sprites.
 * @param code The first sprite's code word.
 * @param stride How far each next sprite's is, in bytes.
 * @param index Which.
 * @return Its words from its code word.
 */
static uint32_t* glyph_sprite(void* code, int stride, int index)
{
    return (uint32_t*)((unsigned char*)code + (size_t)index * (size_t)stride);
}

void lom_remaster_gname_glyph(void* code, int sprites, int stride, int glyph)
{
    if (!code || sprites <= 0 || !s_gname_layout)
    {
        return;
    }

    uint32_t* words = code;

    if (glyph >= GNAME_GLYPH_OK && glyph <= GNAME_GLYPH_UNDO)
    {
        for (int i = glyph == GNAME_GLYPH_DELETE ? 1 : 0; i < sprites; ++i)
        {
            lom_remaster_picture_command(glyph_sprite(code, stride, i), SPRITE_WORDS, -1);
        }

        if (glyph == GNAME_GLYPH_DELETE)
        {
            const int x = GNAME_BUTTON_X + (GNAME_BUTTON_W - GNAME_ARROW_W) / 2;
            const int y = GNAME_BUTTON_Y + GNAME_BUTTON_STEP;
            const unsigned u = (words[2] & 0xFF) + GNAME_ARROW_U, v = ((words[2] >> 8) & 0xFF) + GNAME_ARROW_V;
            words[1] = ((uint32_t)y << 16) | ((uint32_t)x & 0xFFFF);
            words[2] = (words[2] & 0xFFFF0000u) | (v & 0xFF) << 8 | (u & 0xFF);
            words[3] = (uint32_t)GNAME_ARROW_H << 16 | GNAME_ARROW_W;
        }

        return;
    }

    if ((glyph >= GNAME_GLYPH_FIRST_TAB && glyph <= GNAME_GLYPH_LAST_TAB) || (glyph >= GNAME_GLYPH_FIRST_ORNAMENT && glyph <= GNAME_GLYPH_LAST_ORNAMENT))
    {
        for (int i = 0; i < sprites; ++i)
        {
            shift_sprite(glyph_sprite(code, stride, i), GNAME_TAB_SHIFT);
        }

        return;
    }

    const int rect[4] = {(int16_t)(words[1] & 0xFFFF), (int16_t)(words[1] >> 16), (int)(words[3] & 0xFFFF), (int)(words[3] >> 16)};
    LomRemasterPart part;

    if ((glyph == GNAME_GLYPH_SCROLL_UP || glyph == GNAME_GLYPH_SCROLL_DOWN) && lom_remaster_picture_ready(GNAME_FILE, GNAME_SCROLL_HAND, NULL, NULL))
    {
        const int x0 = rect[0], y0 = rect[1], x1 = rect[0] + rect[2], y1 = rect[1] + rect[3];
        const int down[8] = {x0, y0, x1, y0, x0, y1, x1, y1};
        const int up[8] = {x0, y1, x1, y1, x0, y0, x1, y0};
        lom_remaster_picture_command(words, SPRITE_WORDS,
                                     lom_remaster_picture_place(GNAME_FILE, GNAME_SCROLL_HAND, NULL, glyph == GNAME_GLYPH_SCROLL_DOWN ? down : up, -1, -1));
        return;
    }

    if (lom_remaster_gname_part(glyph, rect, &part))
    {
        lom_remaster_picture_command(words, SPRITE_WORDS, lom_remaster_picture_place(part.file, part.label, NULL, part.xy, -1, -1));
    }
}

int lom_remaster_gname_tab_shift(void)
{
    return s_gname_layout ? GNAME_TAB_SHIFT : 0;
}

void lom_remaster_gname_cursor(int position, int* x, int* y)
{
    if (s_gname_layout && x && y)
    {
        lom_remaster_gname_cursor_at(position, x, y);
    }
}

#define HERO_FILE "hero_select.psb.m"
#define HERO_WINDOW "weaponselect_window"
#define HERO_BANNER "guidance_window"
#define HERO_ARROW_UP "arrowu"
#define HERO_ARROW_DOWN "arrowd"
#define HERO_PANEL 160
#define HERO_LIST_W 144
#define HERO_LIST_H 128
#define HERO_BANNER_X (-20)
#define HERO_BANNER_Y (-2)
#define HERO_CAPTION_CENTRE 160
#define HERO_CAPTION_BASELINE 30
#define HERO_CAPTION_FILL 0xFFFFFF
#define HERO_CAPTION_SHADOW 0x402818
#define HERO_CAPTION_JAPANESE_FILL 0x684830
#define HERO_CAPTION_JAPANESE_SHADOW 0xE0A858
#define HERO_LIGHT_STRENGTH 0xFFFFFF
#define HERO_NAMES_V 32
#define HERO_NAME_ROW 16
#define HERO_NAME_LEFT 11
#define HERO_NAME_BASELINE 13
#define HERO_NAME_FILL 0xF8F8F8
#define HERO_NAME_SHADOW 0x202020
#define HERO_WEAPONS 11
#define HERO_UP_W 7
#define HERO_UP_H 10
#define HERO_DOWN_W 9
#define HERO_DOWN_H 8

enum
{
    HERO_TEXT_HEROES,
    HERO_TEXT_WEAPONS,
    HERO_TEXT_FIRST_WEAPON,
    HERO_TEXT_COUNT = HERO_TEXT_FIRST_WEAPON + HERO_WEAPONS
};

static const int s_hero_wall_ps1[4] = {0, 0, 2 * HERO_PANEL + 320, 224};
static const char* const s_hero_wall_halves[2] = {"bg@0,0,1440,1080", "bg@1440,0,1440,1080"};
static const int s_hero_half_ps1[2][4] = {{0, 0, 320, 224}, {320, 0, 320, 224}};
static const int s_hero_half_hd[4] = {0, 36, 1440, 1008};
static const char* const s_hero_lights[2] = {"light_man@0,0,2880,1080/2", "light_woman@0,0,2880,1080/2"};
static const int s_hero_light_hd[4] = {0, 18, 1440, 504};
static const char* const s_hero_pictures[] = {
    "bg@0,0,1440,1080", "bg@1440,0,1440,1080", "light_man@0,0,2880,1080/2", "light_woman@0,0,2880,1080/2", HERO_WINDOW, HERO_BANNER,
    HERO_ARROW_UP,      HERO_ARROW_DOWN};

static char s_hero_texts[HERO_TEXT_COUNT][WORD_BYTES];

/**
 * @brief Load the Remaster's hero picker art.
 * @return Nonzero when its switch is on and every picture can be drawn, so
 *         the picker is never half the PS1's and half the Remaster's.
 */
static int hero_art_ready(void)
{
    if (!enabled(LOM_REMASTER_SWITCH_HERO_SELECT))
    {
        return 0;
    }

    for (size_t i = 0; i < sizeof(s_hero_pictures) / sizeof(s_hero_pictures[0]); ++i)
    {
        if (!lom_remaster_picture_ready(HERO_FILE, s_hero_pictures[i], NULL, NULL))
        {
            return 0;
        }
    }

    return 1;
}

/**
 * @brief The key of one of the hero picker's words in the Remaster's text files: its two captions, then the weapons'
 *        names.
 * @param which HERO_TEXT_*.
 * @param key Where it goes.
 * @param room Bytes at @p key.
 */
static void hero_key(int which, char* key, size_t room)
{
    if (which == HERO_TEXT_HEROES)
    {
        snprintf(key, room, "font00.png_NewGame_Character_Select");
    }
    else if (which == HERO_TEXT_WEAPONS)
    {
        snprintf(key, room, "font00.png_NewGame_Equipment_Select");
    }
    else
    {
        snprintf(key, room, "font00.png_NewGame_Weapon_Select_%03d", which - HERO_TEXT_FIRST_WEAPON + 1);
    }
}

static RemasterWords s_hero_words = {HERO_TEXT_COUNT, hero_key, s_hero_texts, -1};

/**
 * @brief One of the hero picker's words in the language of the Remaster's
 *        names (lom_remaster_names_language), from its text file for it.
 * @param which HERO_TEXT_*.
 * @return The words in UTF-8, or NULL when the Remaster hasn't them.
 */
static const char* hero_text(int which)
{
    return remaster_word(&s_hero_words, which);
}

/**
 * @brief Whether one of the hero picker's parts belongs to a hero's weapons.
 * @param entry LOM_HERO_SELECT_*.
 * @return 1 for the first hero's, -1 for the second's, 0 for neither.
 */
static int hero_list(int entry)
{
    if ((entry >= LOM_HERO_SELECT_HERO0_ICONS && entry <= LOM_HERO_SELECT_HERO0_UP_R) || entry == LOM_HERO_SELECT_HERO0_LIST_FRAME)
    {
        return 1;
    }

    if ((entry >= LOM_HERO_SELECT_HERO1_ICONS && entry <= LOM_HERO_SELECT_HERO1_UP_R) || entry == LOM_HERO_SELECT_HERO1_LIST_FRAME)
    {
        return -1;
    }

    return 0;
}

int lom_remaster_hero_select_shift(int entry, int slide, int margin)
{
    if (margin <= 0)
    {
        return slide;
    }

    const int side = hero_list(entry);
    const int toward = side * slide < 0 ? 0 : side * slide > HERO_PANEL ? HERO_PANEL : side * slide;
    return slide * (HERO_PANEL - margin) / HERO_PANEL - side * margin * (HERO_PANEL - toward) / HERO_PANEL;
}

int lom_remaster_hero_select_wide(void)
{
    return hero_art_ready();
}

int lom_remaster_hero_select_slide(int entry, int slide)
{
    return lom_remaster_hero_select_shift(entry, slide, lom_native_widescreen_margin());
}

/**
 * @brief One of the Remaster's hero picker pictures' size on the PS1's
 *        screen, as it's drawn at 4.5 times.
 * @param label The picture.
 * @param w Set to its width.
 * @param h Set to its height.
 * @return Nonzero when it can be drawn.
 */
static int hero_picture_size(const char* label, int* w, int* h)
{
    int hd_w = 0, hd_h = 0;

    if (!lom_remaster_picture_ready(HERO_FILE, label, &hd_w, &hd_h))
    {
        return 0;
    }

    *w = (hd_w * 2 + 4) / 9;
    *h = (hd_h * 2 + 4) / 9;
    return *w > 0 && *h > 0;
}

/**
 * @brief Place one of the Remaster's hero picker pictures over a rectangle,
 *        drawn over what's there.
 * @param label The picture.
 * @param area The part of it, or NULL for all of it.
 * @param x The rectangle's left.
 * @param y Its top.
 * @param w Its width.
 * @param h Its height.
 * @return The placement, or -1.
 */
static int hero_place(const char* label, const int area[4], int x, int y, int w, int h)
{
    const int xy[8] = {x, y, x + w, y, x, y + h, x + w, y + h};
    const int placement = lom_remaster_picture_place(HERO_FILE, label, area, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, -1, 0);
    }

    return placement;
}

/**
 * @brief Place a line of the hero picker's words, drawn over what's there.
 * @param line The line, from lom_remaster_line.
 * @param x Its left.
 * @param top Its top.
 * @param clip_top Where it's cut off above.
 * @param clip_bottom And below.
 * @param after A placement it's drawn after, or -1.
 * @return The placement, or -1 when none of it shows or it can't be drawn.
 */
static int hero_place_line(const LomRemasterLine* line, int x, int top, int clip_top, int clip_bottom, int after)
{
    const int y0 = top > clip_top ? top : clip_top;
    const int y1 = top + line->h < clip_bottom ? top + line->h : clip_bottom;

    if (y0 >= y1)
    {
        return -1;
    }

    const int v0 = scale(y0 - top, line->h, line->hd_h), v1 = scale(y1 - top, line->h, line->hd_h);
    const int area[4] = {0, v0, line->hd_w, v1 - v0};
    const int xy[8] = {x, y0, x + line->w, y0, x, y1, x + line->w, y1};
    const int placement = lom_remaster_picture_place(line->file, line->label, area, xy, -1, after);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, -1, 0);
    }

    return placement;
}

/**
 * @brief Draw a hero's weapons' names in the Remaster's lettering over the
 *        sprite the game built for the PS1's, one line a row, as far as each
 *        shows in the list.
 * @param words The sprite's words from its code word.
 * @return Nonzero when they're drawn; 0 leaves the PS1's.
 */
static int hero_names(uint32_t* words)
{
    LomRemasterLine lines[HERO_WEAPONS];
    const int language = lom_remaster_names_language();

    for (int i = 0; i < HERO_WEAPONS; ++i)
    {
        if (lom_remaster_line(language, hero_text(HERO_TEXT_FIRST_WEAPON + i), HERO_NAME_FILL, HERO_NAME_SHADOW, &lines[i]) != 0)
        {
            return 0;
        }
    }

    const int x = (int16_t)(words[1] & 0xFFFF), y = (int16_t)(words[1] >> 16), h = (int)(words[3] >> 16);
    const int scroll = (int)((words[2] >> 8) & 0xFF) - HERO_NAMES_V;
    int first = -1, last = -1;

    for (int i = 0; i < HERO_WEAPONS; ++i)
    {
        const int top = y + i * HERO_NAME_ROW - scroll + HERO_NAME_BASELINE - lines[i].ascent;
        const int placed = hero_place_line(&lines[i], x + HERO_NAME_LEFT, top, y, y + h, last);

        if (placed >= 0)
        {
            last = placed;
            first = first < 0 ? placed : first;
        }
    }

    lom_remaster_picture_command(words, SPRITE_WORDS, first);
    return 1;
}

/**
 * @brief Draw the hero picker's caption in the Remaster's lettering, on the
 *        middle of its banner, over the first of the sprites the game built
 *        for the PS1's: in white with a dark edge, or for Japanese in the
 *        brown of the Remaster's own Japanese captions.
 * @param words The sprite's words from its code word.
 * @param first Nonzero for the caption's first sprite.
 * @return Nonzero when it's drawn; 0 leaves the PS1's.
 */
static int hero_caption(uint32_t* words, int first)
{
    LomRemasterLine line;
    const int weapons = ((words[2] >> 8) & 0xFF) != 0;
    const int language = lom_remaster_names_language();
    const int japanese = language == LOM_REMASTER_TEXT_JAPANESE;

    if (lom_remaster_line(language, hero_text(weapons ? HERO_TEXT_WEAPONS : HERO_TEXT_HEROES), japanese ? HERO_CAPTION_JAPANESE_FILL : HERO_CAPTION_FILL,
                          japanese ? HERO_CAPTION_JAPANESE_SHADOW : HERO_CAPTION_SHADOW, &line) != 0)
    {
        return 0;
    }

    const int top = HERO_CAPTION_BASELINE - line.ascent;
    lom_remaster_picture_command(words, SPRITE_WORDS, first ? hero_place_line(&line, HERO_CAPTION_CENTRE - line.w / 2, top, top, top + line.h, -1) : -1);
    return 1;
}

/**
 * @brief Place the Remaster's light on a hero over the whole wall, taken off
 *        what's drawn as the PS1's darkening is (the texture page's blending),
 *        at the strength that takes off what the PS1's does.
 * @param hero 0 for the first hero, 1 for the second.
 * @param left The wall's left on the screen.
 * @param top Its top.
 * @return The placement, or -1.
 */
static int hero_light(int hero, int left, int top)
{
    const int xy[8] = {left, top, left + s_hero_wall_ps1[2], top, left, top + s_hero_wall_ps1[3], left + s_hero_wall_ps1[2], top + s_hero_wall_ps1[3]};
    const int placement = lom_remaster_picture_place(HERO_FILE, s_hero_lights[hero], s_hero_light_hd, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, HERO_LIGHT_STRENGTH, 1);
    }

    return placement;
}

/**
 * @brief Place one of the Remaster's arrows on the middle of the PS1's, added
 *        onto what's under it as the Remaster draws them, which is how the
 *        PS1's arrow sprites are set to blend (the texture page's blending).
 * @param label The arrow.
 * @param x The PS1 arrow's left.
 * @param y Its top.
 * @param w Its width.
 * @param h Its height.
 * @return The placement, or -1.
 */
static int hero_arrow(const char* label, int x, int y, int w, int h)
{
    int aw = 0, ah = 0;

    if (!hero_picture_size(label, &aw, &ah))
    {
        return -1;
    }

    const int x0 = x + (w - aw) / 2, y0 = y + (h - ah) / 2;
    const int xy[8] = {x0, y0, x0 + aw, y0, x0, y0 + ah, x0 + aw, y0 + ah};
    const int placement = lom_remaster_picture_place(HERO_FILE, label, NULL, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, -1, 1);
    }

    return placement;
}

/**
 * @note The Remaster's wall is the PS1's whole sliding wall at 4.5 times, with
 *       both heroes painted in its doors, so the PS1's two portraits draw
 *       nothing. It's too wide for one picture, so it's drawn in two halves.
 *       Its light on the chosen hero is how much to darken each part of the
 *       wall, as the PS1's darkening is, so it's taken off the wall the same
 *       way, over the whole wall where the PS1's covers three quarters of it,
 *       and at half its size, which its soft shading doesn't show. Its banner is
 *       longer than the PS1's, with its parchment on the PS1's; the captions
 *       and the weapons' names are its words in its lettering, in the language
 *       of its names. The weapon list's window and arrows are its own, over
 *       the PS1's, the arrows added onto the window as the Remaster's are. The heroes, their shadows, the weapon icons and the cursor
 *       stay the PS1's.
 */
void lom_remaster_hero_select_strip(void* code, int entry, int x, int y)
{
    if (!code || !hero_art_ready())
    {
        return;
    }

    uint32_t* words = code;
    const int rect[4] = {(int16_t)(words[1] & 0xFFFF), (int16_t)(words[1] >> 16), (int)(words[3] & 0xFFFF), (int)(words[3] >> 16)};
    const int first = rect[0] == x;
    int w = 0, h = 0;

    switch (entry)
    {
    case LOM_HERO_SELECT_BACKGROUND:
    {
        LomRemasterPart parts[2];
        int count = 0;

        for (int half = 0; half < 2; ++half)
        {
            count += art_part(HERO_FILE, s_hero_wall_halves[half], s_hero_half_ps1[half], s_hero_half_hd, 0, x, y, rect, 0, &parts[count]);
        }

        lom_remaster_picture_command(words, SPRITE_WORDS, place_parts(parts, count));
        return;
    }

    case LOM_HERO_SELECT_HERO0_PORTRAIT:
    case LOM_HERO_SELECT_HERO1_PORTRAIT:
        lom_remaster_picture_command(words, SPRITE_WORDS, -1);
        return;

    case LOM_HERO_SELECT_HERO0_SELECTED:
    case LOM_HERO_SELECT_HERO1_SELECTED:
    {
        const int hero = entry == LOM_HERO_SELECT_HERO1_SELECTED;
        const int left = hero ? x - HERO_PANEL : x;
        lom_remaster_picture_command(words, SPRITE_WORDS, first ? hero_light(hero, left, y) : -1);
        return;
    }

    case LOM_HERO_SELECT_HERO0_LIST_FRAME:
    case LOM_HERO_SELECT_HERO1_LIST_FRAME:
        lom_remaster_picture_command(words, SPRITE_WORDS, first ? hero_place(HERO_WINDOW, NULL, x, y, HERO_LIST_W, HERO_LIST_H) : -1);
        return;

    case LOM_HERO_SELECT_HERO0_UP_L:
    case LOM_HERO_SELECT_HERO0_UP_R:
    case LOM_HERO_SELECT_HERO1_UP_L:
    case LOM_HERO_SELECT_HERO1_UP_R:
        lom_remaster_picture_command(words, SPRITE_WORDS, hero_arrow(HERO_ARROW_UP, rect[0], rect[1], HERO_UP_W, HERO_UP_H));
        return;

    case LOM_HERO_SELECT_HERO0_DOWN_L:
    case LOM_HERO_SELECT_HERO0_DOWN_R:
    case LOM_HERO_SELECT_HERO1_DOWN_L:
    case LOM_HERO_SELECT_HERO1_DOWN_R:
        lom_remaster_picture_command(words, SPRITE_WORDS, hero_arrow(HERO_ARROW_DOWN, rect[0], rect[1], HERO_DOWN_W, HERO_DOWN_H));
        return;

    case LOM_HERO_SELECT_BANNER:
        lom_remaster_picture_command(words, SPRITE_WORDS,
                                     first && hero_picture_size(HERO_BANNER, &w, &h) ? hero_place(HERO_BANNER, NULL, HERO_BANNER_X, HERO_BANNER_Y, w, h) : -1);
        return;

    case LOM_HERO_SELECT_CAPTION:
        hero_caption(words, first);
        return;

    case LOM_HERO_SELECT_HERO0_NAMES:
    case LOM_HERO_SELECT_HERO1_NAMES:
        hero_names(words);
        return;

    default:
        return;
    }
}

#define WINDOW_FILE "message_window.psb.m"
#define WINDOW_PANEL "wide_3line"
#define WINDOW_PROMPT "forwardpage_on"
#define WINDOW_SLICE_HD 45
#define WINDOW_SLICE 10
#define WINDOW_ROWS 3
#define WINDOW_PROMPT_H 8
#define WINDOW_EDGES 16
#define WINDOW_LINE 16
#define WINDOW_MOST_LINES 5
#define WINDOW_LABEL_BYTES 32

/**
 * @brief Load the Remaster's dialog box art.
 * @param w Set to the panel's width in its own pixels, or NULL.
 * @param h Set to its height, or NULL.
 * @return Nonzero when its switch is on and the panel and the page arrow can be drawn.
 */
static int window_art_ready(int* w, int* h)
{
    return enabled(LOM_REMASTER_SWITCH_DIALOG) && lom_remaster_picture_ready(WINDOW_FILE, WINDOW_PANEL, w, h) &&
           lom_remaster_picture_ready(WINDOW_FILE, WINDOW_PROMPT, NULL, NULL);
}

int lom_remaster_dialog_ready(void)
{
    return window_art_ready(NULL, NULL);
}

/**
 * @brief Pick the Remaster's box for a window of some size: the one with as many lines as the window, up to its most,
 *        in whichever of its widths is nearest the window's (its widest only comes with one line), or the three-line
 *        wide one it always has when that one can't be drawn.
 * @param w The window's frame's width.
 * @param h Its height.
 * @param label Set to the box's label, WINDOW_LABEL_BYTES long.
 * @param hd_w Set to its width, in its own pixels.
 * @param hd_h Set to its height.
 * @return Nonzero when a box can be drawn.
 */
static int window_panel(int w, int h, char* label, int* hd_w, int* hd_h)
{
    static const struct
    {
        const char* name;
        int hd_w;
        int one_line;
    } widths[] = {{"narrow", 1240, 0}, {"wide", 1384, 0}, {"exlarge", 1532, 1}};
    const int lines = (h - WINDOW_EDGES + WINDOW_LINE / 2) / WINDOW_LINE;
    const int kept = lines < 1 ? 1 : lines > WINDOW_MOST_LINES ? WINDOW_MOST_LINES : lines;
    int best = -1;

    for (int i = 0; i < (int)(sizeof(widths) / sizeof(widths[0])); ++i)
    {
        if ((!widths[i].one_line || kept == 1) &&
            (best < 0 || abs(widths[i].hd_w * 2 - w * 9) < abs(widths[best].hd_w * 2 - w * 9)))
        {
            best = i;
        }
    }

    snprintf(label, WINDOW_LABEL_BYTES, "%s_%dline", widths[best].name, kept);

    if (lom_remaster_picture_ready(WINDOW_FILE, label, hd_w, hd_h))
    {
        return 1;
    }

    snprintf(label, WINDOW_LABEL_BYTES, "%s", WINDOW_PANEL);
    return lom_remaster_picture_ready(WINDOW_FILE, label, hd_w, hd_h);
}

int lom_remaster_box_slices(const LomRemasterBox* box, int x, int y, int w, int h, int row, LomRemasterPart parts[3])
{
    const int fit = w / 2 < h / 2 ? w / 2 : h / 2;
    const int corner = box->corner < fit ? box->corner : fit;
    const int hd_corner = corner * box->hd_corner / box->corner;
    const int ys[4] = {y, y + corner, y + h - corner, y + h};
    const int vs[4] = {box->area[1], box->area[1] + hd_corner, box->area[1] + box->area[3] - hd_corner, box->area[1] + box->area[3]};
    const int xs[4] = {x, x + corner, x + w - corner, x + w};
    const int us[4] = {box->area[0], box->area[0] + hd_corner, box->area[0] + box->area[2] - hd_corner, box->area[0] + box->area[2]};
    int count = 0;

    if (row < 0 || row >= WINDOW_ROWS || ys[row] >= ys[row + 1])
    {
        return 0;
    }

    for (int column = 0; column < 3; ++column)
    {
        if (xs[column] >= xs[column + 1])
        {
            continue;
        }

        LomRemasterPart* part = &parts[count++];
        memset(part, 0, sizeof(*part));
        snprintf(part->file, sizeof(part->file), "%s", box->file);
        snprintf(part->label, sizeof(part->label), "%s", box->label);
        part->area[0] = us[column];
        part->area[1] = vs[row];
        part->area[2] = us[column + 1] - us[column];
        part->area[3] = vs[row + 1] - vs[row];
        set_rect_xy(part, xs[column], ys[row], xs[column + 1], ys[row + 1]);
    }

    return count;
}

/**
 * @brief Draw one of the Remaster's boxes over a frame the game built, a row of it over each of its first three
 *        primitives, which a frame always has; the rest draw nothing. It's drawn as it is, over what's there.
 * @param box The box.
 * @param code The frame's first primitive's code word.
 * @param words How many words each primitive has from its code word on.
 * @param stride How far each next primitive's code word is, in bytes.
 * @param count How many primitives.
 * @param x Where the box goes: its left.
 * @param y Its top.
 * @param w Its width.
 * @param h Its height.
 */
static void draw_box(const LomRemasterBox* box, void* code, int words, int stride, int count, int x, int y, int w, int h)
{
    for (int i = 0; i < count; ++i)
    {
        LomRemasterPart parts[3];
        const int placed = i < WINDOW_ROWS ? lom_remaster_box_slices(box, x, y, w, h, i, parts) : 0;
        int first = -1, last = -1;

        for (int part = 0; part < placed; ++part)
        {
            const int placement = lom_remaster_picture_place(parts[part].file, parts[part].label, parts[part].area, parts[part].xy, -1, last);

            if (placement >= 0)
            {
                lom_remaster_picture_style(placement, 0x808080, 0);
                last = placement;
                first = first < 0 ? placement : first;
            }
        }

        lom_remaster_picture_command((unsigned char*)code + (size_t)i * (size_t)stride, words, first);
    }
}

/**
 * @note The Remaster's boxes come in a few fixed sizes, where the PS1 sizes its
 *       windows to their text, so the nearest of its boxes to the window's own
 *       size (window_panel) is drawn at the size asked for: its corners as they
 *       are, at 4.5 times, and its edges and middle stretched between them. It's
 *       picked by the window's size, not the frame's, so a window opening or
 *       closing keeps its box. A row of it goes over each of the frame's first
 *       three primitives, which a frame always has, and the rest draw nothing.
 *       It's drawn as it is, over what's there, as the Remaster's boxes are.
 */
void lom_remaster_text_window_frame(void* code, int words, int stride, int count, int x, int y, int w, int h, int window_w, int window_h)
{
    char label[WINDOW_LABEL_BYTES];
    int hd_w = 0, hd_h = 0;

    if (!code || count <= 0 || w <= 0 || h <= 0 || !window_art_ready(NULL, NULL) || !window_panel(window_w, window_h, label, &hd_w, &hd_h))
    {
        return;
    }

    const LomRemasterBox box = {WINDOW_FILE, label, {0, 0, hd_w, hd_h}, WINDOW_SLICE, WINDOW_SLICE_HD};
    draw_box(&box, code, words, stride, count, x, y, w, h);
}

/**
 * @note The Remaster's page arrow is the PS1's prompt at 4.5 times, so it goes
 *       where the PS1's is, on the middle of its height, over the bottom of the
 *       box. It blinks lit and dark as the PS1's does, and shows pushed in when
 *       the PS1's does, on the button being pressed; an arrow the Remaster
 *       hasn't got is drawn lit.
 */
void lom_remaster_text_window_prompt(void* code, int frame)
{
    static const char* const arrows[] = {WINDOW_PROMPT, "forwardpage_off", "forwardpage_push"};
    const char* arrow = frame > 0 && frame < 3 ? arrows[frame] : WINDOW_PROMPT;
    int aw = 0, ah = 0;

    if (!code || !window_art_ready(NULL, NULL))
    {
        return;
    }

    if (!lom_remaster_picture_ready(WINDOW_FILE, arrow, &aw, &ah))
    {
        arrow = WINDOW_PROMPT;

        if (!lom_remaster_picture_ready(WINDOW_FILE, arrow, &aw, &ah))
        {
            return;
        }
    }

    uint32_t* words = code;
    const int w = (aw * 2 + 4) / 9, h = (ah * 2 + 4) / 9;
    const int x = (int16_t)(words[1] & 0xFFFF), y = (int16_t)(words[1] >> 16) + (WINDOW_PROMPT_H - h) / 2;
    const int xy[8] = {x, y, x + w, y, x, y + h, x + w, y + h};
    const int placement = lom_remaster_picture_place(WINDOW_FILE, arrow, NULL, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, 0x808080, 0);
    }

    lom_remaster_picture_command(words, SPRITE_WORDS, placement);
}

#define SHOP_FILE "system/image/shop_win.psb.m"
#define SHOP_FRAME "shop_win"
#define SHOP_ARROW_UP_FILE "system/image/shop_arrow_up.psb.m"
#define SHOP_ARROW_UP "shop_arrow_up"
#define SHOP_ARROW_DOWN_FILE "system/image/shop_arrow_down.psb.m"
#define SHOP_ARROW_DOWN "shop_arrow_down"
#define SHOP_FRAME_OUT 3

static const LomRemasterBox s_shop_box = {SHOP_FILE, SHOP_FRAME, {13, 17, 129, 181}, 6, 27};
static int s_shop;

int lom_remaster_shop_begin(void)
{
    s_shop = enabled(LOM_REMASTER_SWITCH_SHOP) && lom_remaster_picture_ready(SHOP_FILE, SHOP_FRAME, NULL, NULL);
    return s_shop;
}

void lom_remaster_shop_end(void)
{
    s_shop = 0;
}

int lom_remaster_shop_hd(void)
{
    return s_shop;
}

/**
 * @note The Remaster's shop frame is the PS1's at 4.5 times, brass with bone corners round a darkened middle, so it
 *       goes where the PS1's does, its bar on the window's edge, cut into corners, edges and middle and stretched to
 *       the window, the corners smaller as a window opens. Its middle darkens the window as the Remaster's does, so
 *       the PS1's fill isn't drawn.
 */
int lom_remaster_field_menu_frame(void* code, int stride, int count, int x, int y, int w, int h)
{
    if (!s_shop || !code || count <= 0 || w < 0 || h < 0)
    {
        return 0;
    }

    draw_box(&s_shop_box, code, SPRITE_WORDS, stride, count, x - SHOP_FRAME_OUT, y - SHOP_FRAME_OUT, w + 2 * SHOP_FRAME_OUT, h + 2 * SHOP_FRAME_OUT);
    return 1;
}

/**
 * @note The Remaster's scroll arrows are the PS1's at 4.5 times, so each goes on the middle of where the PS1's is.
 */
void lom_remaster_field_menu_arrow(void* code, int stride, int count, int x, int y, int up)
{
    const char* file = up ? SHOP_ARROW_UP_FILE : SHOP_ARROW_DOWN_FILE;
    const char* label = up ? SHOP_ARROW_UP : SHOP_ARROW_DOWN;
    int aw = 0, ah = 0;

    if (!s_shop || !code || count <= 0 || !lom_remaster_picture_ready(file, label, &aw, &ah))
    {
        return;
    }

    const int w = (aw * 2 + 4) / 9, h = (ah * 2 + 4) / 9;
    const int x0 = x - w / 2, y0 = y - h / 2;
    const int xy[8] = {x0, y0, x0 + w, y0, x0, y0 + h, x0 + w, y0 + h};
    const int placement = lom_remaster_picture_place(file, label, NULL, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, 0x808080, 0);
    }

    for (int i = 0; i < count; ++i)
    {
        lom_remaster_picture_command((unsigned char*)code + (size_t)i * (size_t)stride, SPRITE_WORDS, i == 0 ? placement : -1);
    }
}

#define ZUKAN_DIRECTORY "system/image/zukan/"
#define ZUKAN_WORD_FILL 0xF8F8F8
#define ZUKAN_WORD_SHADOW 0x202020
#if defined(VERSION_JP)
#define ZUKAN_CANCEL_MARK "\xC3\x97"
#else
#define ZUKAN_CANCEL_MARK "\xE2\x97\x8B"
#endif
#define ZUKAN_CANCEL_TAG "<btn_cancel>"

static const char* const s_zukan_pictures[LOM_ZUKAN_PICTURE_COUNT] = {"zukan_bg", "zukan_arr_l", "zukan_arr_r", "zukan_page_up_icon",
                                                                      "zukan_page_down_icon", "zukan_bar"};
static char s_zukan_texts[LOM_ZUKAN_WORD_COUNT][WORD_BYTES];
static int s_zukan;

/**
 * @brief The key of one of the encyclopedia's words in the Remaster's text files: PREV., NEXT and BACK.
 * @param which LOM_ZUKAN_WORD_*.
 * @param key Where it goes.
 * @param room Bytes at @p key.
 */
static void zukan_key(int which, char* key, size_t room)
{
    snprintf(key, room, "zukan_b.png_label_%03d", which + 1);
}

static RemasterWords s_zukan_words = {LOM_ZUKAN_WORD_COUNT, zukan_key, s_zukan_texts, -1};

/**
 * @brief The file one of the encyclopedia's pictures is in, each in its own.
 * @param picture LOM_ZUKAN_*.
 * @param file Where it goes.
 * @param room Bytes at @p file.
 */
static void zukan_file(int picture, char* file, size_t room)
{
    snprintf(file, room, "%s%s.psb.m", ZUKAN_DIRECTORY, s_zukan_pictures[picture]);
}

int lom_remaster_zukan_begin(void)
{
    s_zukan = enabled(LOM_REMASTER_SWITCH_ENCYCLOPEDIA) && lom_native_widescreen_enabled();

    for (int i = 0; s_zukan && i < LOM_ZUKAN_PICTURE_COUNT; ++i)
    {
        char file[64];
        zukan_file(i, file, sizeof(file));
        s_zukan = lom_remaster_picture_ready(file, s_zukan_pictures[i], NULL, NULL);
    }

    return s_zukan;
}

void lom_remaster_zukan_end(void)
{
    s_zukan = 0;
}

int lom_remaster_zukan_on(void)
{
    return s_zukan;
}

/**
 * @note The book is painted for the whole of a wide screen, so it's drawn over all of it, the PS1's screen where the
 *       title's art puts it; the rest go where they're asked, drawn as they are, or tinted as the PS1 tints its bar's
 *       parts (dim, or lit as they're pressed).
 */
void lom_remaster_zukan_picture(void* code, int picture, int x, int y, int w, int h, unsigned tint)
{
    char file[64];
    LomRemasterPart part;
    int placement = -1;

    if (!code || !s_zukan || picture < 0 || picture >= LOM_ZUKAN_PICTURE_COUNT)
    {
        return;
    }

    zukan_file(picture, file, sizeof(file));

    if (picture == LOM_ZUKAN_BOOK)
    {
        const int whole[4] = {s_title_ps1[0], s_title_ps1[1], s_title_ps1[2], s_title_ps1[3]};
        placement = art_part(file, s_zukan_pictures[picture], s_title_ps1, s_title_hd, 1, 0, 0, whole, lom_native_widescreen_margin(), &part)
                        ? place_parts(&part, 1)
                        : -1;
    }
    else if (w > 0 && h > 0)
    {
        const int xy[8] = {x, y, x + w, y, x, y + h, x + w, y + h};
        placement = lom_remaster_picture_place(file, s_zukan_pictures[picture], NULL, xy, -1, -1);
    }

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, (int)(tint & 0xFFFFFF), 0);
    }

    lom_remaster_picture_command(code, SPRITE_WORDS, placement);
}

/**
 * @note The words are the Remaster's, in the language of its names, with its cancel button's mark for BACK: ○ on the
 *       North American disc and × on the Japanese one, as their games use them. A word goes on the baseline, a 4.5th of
 *       the font's size.
 */
int lom_remaster_zukan_word(void* code, int word, int x, int baseline, int align, unsigned tint, int* width)
{
    const char* text = s_zukan ? remaster_word(&s_zukan_words, word) : NULL;
    char utf8[WORD_BYTES];
    LomRemasterLine line;

    if (!text)
    {
        return 0;
    }

    const char* tag = strstr(text, ZUKAN_CANCEL_TAG);

    if (tag)
    {
        snprintf(utf8, sizeof(utf8), "%.*s%s%s", (int)(tag - text), text, ZUKAN_CANCEL_MARK, tag + strlen(ZUKAN_CANCEL_TAG));
    }
    else
    {
        snprintf(utf8, sizeof(utf8), "%s", text);
    }

    if (lom_remaster_line(lom_remaster_names_language(), utf8, ZUKAN_WORD_FILL, ZUKAN_WORD_SHADOW, &line) != 0)
    {
        return 0;
    }

    if (width)
    {
        *width = line.w;
    }

    if (!code)
    {
        return 1;
    }

    const int x0 = align == LOM_CARDS_ALIGN_RIGHT ? x - line.w : align == LOM_CARDS_ALIGN_CENTER ? x - line.w / 2 : x;
    const int top = baseline - line.ascent;
    const int xy[8] = {x0, top, x0 + line.w, top, x0, top + line.h, x0 + line.w, top + line.h};
    const int placement = lom_remaster_picture_place(line.file, line.label, NULL, xy, -1, -1);

    if (placement >= 0)
    {
        lom_remaster_picture_style(placement, (int)(tint & 0xFFFFFF), 0);
    }

    lom_remaster_picture_command(code, SPRITE_WORDS, placement);
    return placement >= 0;
}
