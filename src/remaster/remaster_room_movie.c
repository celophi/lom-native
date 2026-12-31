#include "lom_native_remaster.h"
#include "lom_native_widescreen.h"
#include "remaster_internal.h"

#include <stdint.h>
#include <string.h>

#define PICTURE_NAME "room movie"

#define GRIDS 2
#define COLUMNS 20
#define ROWS 14
#define TILES (COLUMNS * ROWS)
#define TILE_SIZE 16
#define DESC_BYTES 4
#define VIEW_HEIGHT (ROWS * TILE_SIZE)

#define ROOM_OBJECTS 0x00
#define ROOM_TILE_ANIMATIONS 0x14
#define OBJECT_PARTS 0x00
#define PART_TILES 0x00
#define PART_SHAPE 0x08
#define ANIMATION_HEAD 0x00
#define ANIMATION_FLAGS 0x04
#define ANIMATION_NEXT 0x08
#define ANIMATION_RECT 0x0C
#define ANIMATION_GRID 0x10
#define ANIMATION_KIND_MASK 7
#define ANIMATION_MOVIE 4
#define MOVIE_RECT ((uint32_t)ROWS << 24 | (uint32_t)(COLUMNS * TILE_SIZE / 4) << 16)
#define PART_SHAPE_SHIFT 16
#define PART_SHAPE_MOVIE (ROWS << 8 | COLUMNS)
#define LIST_LIMIT 256
#define MOVIE_NUMBER_SHIFT 8
#define MOVIE_NUMBER_MASK 0xFF
#define FIRST_MOVIE_RESOURCE 0x16A6
#define PATH_SIZE 4096

#define SPRITE_OP 0x60
#define SPRITE_OP_MASK 0xE0
#define OP_FLAGS 3
#define OP_BLENDED_OR_RAW 0x03000000u
#define OP_ONLY 0xFF000000u

#define SHOWN_LEFT 1
#define SHOWN_WIDTH (LOM_REMASTER_ROOM_MOVIE_WIDTH - 2 * SHOWN_LEFT)

typedef enum
{
    SHOW_PS1,
    SHOW_BLACK,
    SHOW_HD
} Shown;

static unsigned char s_tiles[GRIDS][TILES * DESC_BYTES];
static uint32_t s_offsets[GRIDS];
static int s_found;
static unsigned s_resource;
static int s_has_hd;
static Shown s_shown;
static int s_last_tile;

/**
 * @brief Find a movie's two grids of tiles among an object's parts: the one
 *        its animation names, and the part after it.
 * @param map The map file.
 * @param size Its size.
 * @param parts The PS1 address of the object's list of parts.
 * @param grid The PS1 address of the part the animation names.
 * @param offsets Set to where each grid's tiles are in the file.
 * @return Nonzero when both are there and are the size of the screen.
 */
static int find_grids(const unsigned char* map, size_t size, uint32_t parts, uint32_t grid, uint32_t offsets[GRIDS])
{
    for (uint32_t i = 0; parts && i < LIST_LIMIT; ++i)
    {
        const uint32_t part = lom_remaster_map_word(map, size, parts + i * 4);

        if (part == 0)
        {
            return 0;
        }

        if (part != grid)
        {
            continue;
        }

        for (uint32_t g = 0; g < GRIDS; ++g)
        {
            const uint32_t buffer = lom_remaster_map_word(map, size, parts + (i + g) * 4);
            const uint32_t shape = lom_remaster_map_word(map, size, buffer + PART_SHAPE) >> PART_SHAPE_SHIFT;
            const uint32_t tiles = lom_remaster_map_word(map, size, buffer + PART_TILES);

            if (buffer == 0 || shape != PART_SHAPE_MOVIE || tiles < LOM_REMASTER_MAP_ADDRESS ||
                (size_t)(tiles - LOM_REMASTER_MAP_ADDRESS) + TILES * DESC_BYTES > size)
            {
                return 0;
            }

            offsets[g] = tiles - LOM_REMASTER_MAP_ADDRESS;
        }

        return 1;
    }

    return 0;
}

/**
 * @brief Find the movie that fills the screen in one of a map's rooms, and
 *        note which it is.
 * @param map The map file.
 * @param size Its size.
 * @param room The room's PS1 address.
 * @param offsets Set to where the tiles of its two grids are in the file.
 * @return Nonzero when the room has one.
 */
static int find_in_room(const unsigned char* map, size_t size, uint32_t room, uint32_t offsets[GRIDS])
{
    const uint32_t objects = lom_remaster_map_word(map, size, room + ROOM_OBJECTS);
    uint32_t animation = lom_remaster_map_word(map, size, room + ROOM_TILE_ANIMATIONS);

    for (int a = 0; animation && a < LIST_LIMIT; ++a)
    {
        const uint32_t kind = lom_remaster_map_word(map, size, animation + ANIMATION_FLAGS) & ANIMATION_KIND_MASK;
        const uint32_t grid = lom_remaster_map_word(map, size, animation + ANIMATION_GRID);

        if (kind == ANIMATION_MOVIE && lom_remaster_map_word(map, size, animation + ANIMATION_RECT) == MOVIE_RECT)
        {
            uint32_t object;

            for (uint32_t o = 0; objects && o < LIST_LIMIT && (object = lom_remaster_map_word(map, size, objects + o * 4)) != 0; ++o)
            {
                if (find_grids(map, size, lom_remaster_map_word(map, size, object + OBJECT_PARTS), grid, offsets))
                {
                    const uint32_t head = lom_remaster_map_word(map, size, animation + ANIMATION_HEAD);
                    s_resource = FIRST_MOVIE_RESOURCE + (head >> MOVIE_NUMBER_SHIFT & MOVIE_NUMBER_MASK) * 2;
                    return 1;
                }
            }
        }

        animation = lom_remaster_map_word(map, size, animation + ANIMATION_NEXT);
    }

    return 0;
}

/**
 * @brief Find the movie that fills the screen in any of a map's rooms.
 * @param map The map file.
 * @param size Its size.
 * @param offsets Set to where the tiles of its two grids are in the file.
 * @return Nonzero when there is one.
 */
static int find_movie(const unsigned char* map, size_t size, uint32_t offsets[GRIDS])
{
    const uint32_t rooms = lom_remaster_map_word(map, size, LOM_REMASTER_MAP_ADDRESS + LOM_REMASTER_MAP_ROOMS);
    uint32_t room;

    for (uint32_t i = 0; rooms && i < LIST_LIMIT && (room = lom_remaster_map_word(map, size, rooms + i * 4)) != 0; ++i)
    {
        if (find_in_room(map, size, room, offsets))
        {
            return 1;
        }
    }

    return 0;
}

void lom_remaster_room_movie_forget(void)
{
    s_found = 0;
    s_has_hd = 0;
    lom_remaster_room_movie_stop();
}

int lom_remaster_room_movie_find(const unsigned char* map, size_t size)
{
    s_found = find_movie(map, size, s_offsets);

    for (int g = 0; s_found && g < GRIDS; ++g)
    {
        memcpy(s_tiles[g], map + s_offsets[g], sizeof(s_tiles[g]));
    }

    char path[PATH_SIZE];
    s_has_hd = s_found && lom_native_remaster_room_movie_path(s_resource, path, sizeof(path));
    return s_found;
}

int lom_remaster_room_movie_wide(void)
{
    return s_found && s_has_hd && lom_native_remaster_hd_movies();
}

void lom_remaster_room_movie_restore(unsigned char* map, size_t size)
{
    s_found = s_found && find_movie(map, size, s_offsets);

    for (int g = 0; s_found && g < GRIDS; ++g)
    {
        memcpy(map + s_offsets[g], s_tiles[g], sizeof(s_tiles[g]));
    }
}

int lom_remaster_room_movie_index(size_t offset)
{
    for (int g = 0; s_found && g < GRIDS; ++g)
    {
        if (offset >= s_offsets[g] && offset < s_offsets[g] + sizeof(s_tiles[g]))
        {
            return (int)((offset - s_offsets[g]) / DESC_BYTES);
        }
    }

    return -1;
}

int lom_remaster_room_movie_tile(void* code, int index)
{
    uint32_t* words = code;

    if (s_shown == SHOW_PS1 || (words[0] >> 24 & SPRITE_OP_MASK) != SPRITE_OP)
    {
        return LOM_REMASTER_ROOM_MOVIE_PS1;
    }

    if (s_shown == SHOW_BLACK)
    {
        words[0] = words[0] & OP_ONLY & ~OP_BLENDED_OR_RAW;
        return LOM_REMASTER_ROOM_MOVIE_PS1;
    }

    const int first = index <= s_last_tile;
    s_last_tile = index;

    if (!first)
    {
        return LOM_REMASTER_ROOM_MOVIE_COVERED;
    }

    const int x = (int16_t)(words[1] & 0xFFFF) - index % COLUMNS * TILE_SIZE - LOM_WIDESCREEN_MARGIN;
    const int y = (int16_t)(words[1] >> 16) - index / COLUMNS * TILE_SIZE;
    const int right = x + LOM_WIDESCREEN_WIDTH, bottom = y + VIEW_HEIGHT;
    const int xy[8] = {x, y, right, y, x, bottom, right, bottom};
    const int part[4] = {SHOWN_LEFT, 0, SHOWN_WIDTH, LOM_REMASTER_ROOM_MOVIE_HEIGHT};
    const int placement = lom_remaster_picture_place(PICTURE_NAME, NULL, part, xy, -1, -1);

    if (placement < 0)
    {
        s_shown = SHOW_PS1;
        return LOM_REMASTER_ROOM_MOVIE_PS1;
    }

    return placement;
}

void lom_remaster_room_movie_start(void)
{
    s_shown = SHOW_BLACK;
    s_last_tile = TILES;
}

void lom_remaster_room_movie_frame(const void* pixels)
{
    if (lom_remaster_picture_put(PICTURE_NAME, LOM_REMASTER_ROOM_MOVIE_WIDTH, LOM_REMASTER_ROOM_MOVIE_HEIGHT, pixels) != 0)
    {
        s_shown = SHOW_PS1;
        return;
    }

    s_shown = SHOW_HD;
}

void lom_remaster_room_movie_stop(void)
{
    s_shown = SHOW_PS1;
}
