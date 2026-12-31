#include "../../../src/gpu/hd_movie.h"
#include "common/memory_map.h"
#include "lom_native_cd.h"
#include "lom_native_draw.h"
#include "lom_native_env.h"
#include "lom_native_remaster.h"
#include "main/cdrom.h"

#include <libgpu.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../support/behavior/specification.h"
#include "../../support/cd/disc_files_provider_fake.h"
#include "../../support/gpu/gpu_draw.h"
#include "../../support/gpu/hd_renderer_provider_fake.h"
#include "../../support/lom_check.h"
#include "../../support/platform/lom_test_posix.h"
#include "../../support/platform/remaster_files_provider_fake.h"
#include "../../support/remaster/remaster_psb_builder.h"

#define REMASTER_FOLDER "/steam/steamapps/common/Legend of Mana"
#define DATA REMASTER_FOLDER "/windata/"
#define DISC "/disc"
#define BOSS_ROOM_MAP 0x0280
#define BOSS_ROOM_FILE DISC "/MAP/MAP4/DRL_BSS3.PRS"
#define HD_MAP "hdmap/drl_bss3_pack.psb.m"
#define HD_IMAGES "hdmapimg/drl_bss3_pack.psb.m"
#define TIAMAT_NUMBER 4

#define MAP_ADDRESS 0x80180000u
#define ROOMS 0x40
#define ROOM 0x50
#define OBJECTS 0x90
#define OBJECT 0xA0
#define PARTS 0xC0
#define FIRST_PART 0xD0
#define SECOND_PART 0xF0
#define ANIMATION 0x110
#define SCENERY_TILE 0x130
#define FIRST_TILES 0x140
#define COLUMNS 20
#define ROWS 14
#define TILES (COLUMNS * ROWS)
#define SECOND_TILES (FIRST_TILES + TILES * 4)
#define MAP_SIZE (SECOND_TILES + TILES * 4)
#define PART_SHAPE ((uint32_t)ROWS << 24 | COLUMNS << 16 | 0x20)
#define MOVIE_RECT ((uint32_t)ROWS << 24 | 80 << 16)
#define MOVIE_KIND 4
#define BLANK_TILE 0x007B0080u
#define ROOM_WIDTH 480

#define SPRITE_WORDS 3
#define SPRITE_CODE 0x7C
#define PAGE_SIDE 1024
#define FRAME_WIDTH (LOM_REMASTER_ROOM_MOVIE_WIDTH + 2 * LOM_REMASTER_ROOM_MOVIE_MARGIN)
#define FRAME_HEIGHT (LOM_REMASTER_ROOM_MOVIE_HEIGHT + 2 * LOM_REMASTER_ROOM_MOVIE_MARGIN)
#define FIRST_FRAME 0x1030E0FFu
#define NEXT_FRAME 0x20C040FFu
#define NO_FRAME 0u

static RemasterFilesProviderFake s_files_fake;
static DiscFilesProviderFake s_disc_fake;
static HdRendererProviderFake s_renderer_fake;

static unsigned char s_ps1_map[MAP_SIZE];
static unsigned char s_hd_map[MAP_SIZE];
static unsigned char s_page[PAGE_SIDE * PAGE_SIDE * 4];
static unsigned char s_packed[MAP_SIZE * 2];
static unsigned char s_frame[FRAME_WIDTH * FRAME_HEIGHT * 4];
static int s_records[TILES + 1][3];
static SPRT_16 s_sprites[TILES + 1];

static const char* s_hd_backgrounds = "1";
static int s_movie_starts = 1;
static uint32_t s_frames[2] = {FIRST_FRAME, NO_FRAME};
static int s_movie_stops;
static int s_screen_shake;
static int s_fade = 0x80;

/**
 * @brief A renderer that can show the Remaster's movies.
 * @param width Unused.
 * @param height Unused.
 * @return 0.
 */
int lom_hd_movie_begin(unsigned width, unsigned height)
{
    (void)width;
    (void)height;
    return 0;
}

/** @brief Unused. @param rgba Unused. */
void lom_hd_movie_frame(const void* rgba)
{
    (void)rgba;
}

/** @brief Unused. */
void lom_hd_movie_end(void)
{
}

/**
 * @brief Put in a fake of each provider a boss room uses, with the happy path's defaults: the Remaster in Steam's
 *        library, the disc, and a renderer that can draw the Remaster's art.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, DATA "hdmap");
    disc_files_provider_fake_start(&s_disc_fake);
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/**
 * @brief Write a little-endian word in a map.
 * @param map The map.
 * @param at Where.
 * @param value The word.
 */
static void put_word(unsigned char* map, size_t at, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
    {
        map[at + (size_t)i] = (unsigned char)(value >> (8 * i));
    }
}

/**
 * @brief Lay out a boss room's map as the PS1's are: one room, whose first object is a movie of the whole screen, in
 *        two grids of tiles the movie's frames take turns in.
 * @param map The map.
 * @param blank Nonzero to have every tile of the movie the same blank one, as the Remaster's maps do.
 */
static void make_map(unsigned char* map, int blank)
{
    memcpy(map, "SKmapDat", 8);
    put_word(map, 0x20, MAP_ADDRESS + ROOMS);
    put_word(map, ROOMS, MAP_ADDRESS + ROOM);
    put_word(map, ROOM, MAP_ADDRESS + OBJECTS);
    put_word(map, ROOM + 0x14, MAP_ADDRESS + ANIMATION);
    put_word(map, ROOM + 0x30, ROOM_WIDTH << 16 | ROOM_WIDTH);
    put_word(map, OBJECTS, MAP_ADDRESS + OBJECT);
    put_word(map, OBJECT, MAP_ADDRESS + PARTS);
    put_word(map, PARTS, MAP_ADDRESS + FIRST_PART);
    put_word(map, PARTS + 4, MAP_ADDRESS + SECOND_PART);
    put_word(map, FIRST_PART, MAP_ADDRESS + FIRST_TILES);
    put_word(map, FIRST_PART + 8, PART_SHAPE);
    put_word(map, SECOND_PART, MAP_ADDRESS + SECOND_TILES);
    put_word(map, SECOND_PART + 8, PART_SHAPE);
    put_word(map, ANIMATION, 1 << 16 | TIAMAT_NUMBER << 8);
    put_word(map, ANIMATION + 4, MOVIE_KIND);
    put_word(map, ANIMATION + 0xC, MOVIE_RECT);
    put_word(map, ANIMATION + 0x10, MAP_ADDRESS + FIRST_PART);
    put_word(map, SCENERY_TILE, BLANK_TILE);

    for (int i = 0; i < 2 * TILES; ++i)
    {
        put_word(map, FIRST_TILES + (size_t)i * 4, blank ? BLANK_TILE : (uint32_t)i << 8 | 0x80);
    }
}

/**
 * @brief Give the disc fake the boss room's map, packed as the disc's are, in runs of bytes that stand for themselves.
 */
static void the_disc_has_the_boss_room(void)
{
    enum
    {
        RUN = 0xF0,
        END = 0xFF
    };

    size_t size = 0;
    make_map(s_ps1_map, 0);
    s_packed[size++] = 1;

    for (size_t at = 0; at < MAP_SIZE; at += RUN)
    {
        const size_t run = MAP_SIZE - at < RUN ? MAP_SIZE - at : RUN;
        s_packed[size++] = (unsigned char)(run - 1);
        memcpy(s_packed + size, s_ps1_map + at, run);
        size += run;
    }

    s_packed[size++] = END;
    disc_files_provider_fake_add(&s_disc_fake, BOSS_ROOM_FILE, s_packed, size);
}

/**
 * @brief Give the Remaster's fake its version of the boss room: its map, with the movie's tiles all blank, and the one
 *        page of art it draws with.
 */
static void the_remaster_has_the_boss_room(void)
{
    static RemasterPsbBuilder s_map, s_images;
    size_t size = 0;
    make_map(s_hd_map, 1);

    remaster_psb_start(&s_map);
    RemasterPsbNode* root = remaster_psb_object(&s_map);
    remaster_psb_add(root, "mpd", remaster_psb_chunk(&s_map, s_hd_map, MAP_SIZE));
    RemasterPsbNode* pages = remaster_psb_add(root, "tex", remaster_psb_list(&s_map));
    remaster_psb_add(remaster_psb_add(pages, NULL, remaster_psb_object(&s_map)), "label", remaster_psb_text(&s_map, "page0"));
    unsigned char* file = remaster_psb_build(&s_map, root, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA HD_MAP, file, size);

    remaster_psb_start(&s_images);
    root = remaster_psb_object(&s_images);
    RemasterPsbNode* images = remaster_psb_add(root, "imageList", remaster_psb_list(&s_images));
    RemasterPsbNode* page = remaster_psb_add(images, NULL, remaster_psb_object(&s_images));
    remaster_psb_add(page, "label", remaster_psb_text(&s_images, "page0"));
    RemasterPsbNode* textures = remaster_psb_add(page, "texture", remaster_psb_list(&s_images));
    RemasterPsbNode* image = remaster_psb_add(remaster_psb_add(textures, NULL, remaster_psb_object(&s_images)), "image", remaster_psb_object(&s_images));
    remaster_psb_add(image, "pixel", remaster_psb_chunk(&s_images, s_page, sizeof(s_page)));
    remaster_psb_add(image, "type", remaster_psb_text(&s_images, "RGBA8"));
    file = remaster_psb_build(&s_images, root, &size);
    remaster_files_provider_fake_add(&s_files_fake, DATA HD_IMAGES, file, size);
}

/**
 * @brief Hand the port a frame of the Remaster's movie, of one colour.
 * @param colour The colour, or NO_FRAME for none.
 */
static void a_frame_comes(uint32_t colour)
{
    if (colour == NO_FRAME)
    {
        return;
    }

    for (size_t i = 0; i < sizeof(s_frame); ++i)
    {
        s_frame[i] = (unsigned char)(colour >> (24 - i % 4 * 8));
    }

    lom_remaster_room_movie_frame(s_frame);
}

/**
 * @brief Start the game with the launcher's settings, have it read the boss room and build its tiles, play the movie as
 *        far as the test says, then have the room draw the movie's first grid of tiles and one tile of scenery.
 */
static void when_the_boss_room_draws_its_movie(void)
{
    the_disc_has_the_boss_room();
    the_remaster_has_the_boss_room();
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    setenv(LOM_ENV_REMASTER_HD, s_hd_backgrounds, 1);
    lom_native_cd_set_disc_root(DISC);
    lom_native_remaster_initialize();
    unsigned char* map = (unsigned char*)LOAD_BUFFER_ADDRESS;
    cdrom_stream(BOSS_ROOM_MAP, map);
    lom_draw_field_map_ready(NULL);

    for (int i = 0; i <= TILES; ++i)
    {
        lom_draw_field_tile_record(map + (i < TILES ? FIRST_TILES + i * 4 : SCENERY_TILE), s_records[i]);
    }

    if (s_movie_starts)
    {
        lom_remaster_room_movie_start();
    }

    a_frame_comes(s_frames[0]);
    a_frame_comes(s_frames[1]);

    if (s_movie_stops)
    {
        lom_remaster_room_movie_stop();
    }

    for (int i = 0; i <= TILES; ++i)
    {
        SPRT_16* sprite = &s_sprites[i];
        setSprt16(sprite);
        sprite->code = SPRITE_CODE;
        setRGB0(sprite, s_fade, s_fade, s_fade);
        setXY0(sprite, i % COLUMNS * 16, i / COLUMNS * 16 + s_screen_shake);
        lom_draw_field_tile(&sprite->r0, s_records[i]);
    }

    gpu_draw(&s_sprites[0].r0, SPRITE_WORDS, sizeof(SPRT_16), TILES + 1);
}

/**
 * @brief Count the quads drawn of the Remaster's pictures, which the movie's frame is one of.
 * @return How many.
 */
static int pictures_drawn(void)
{
    int count = 0;

    for (int i = 0; i < s_renderer_fake.quad_count; ++i)
    {
        count += (s_renderer_fake.quads[i].flags & HD_RENDERER_FAKE_PICTURE_BITS) != 0;
    }

    return count;
}

/**
 * @brief Given the Remaster's movie has its first frame; when the boss room draws its movie; then the frame is drawn
 *        once, before the scenery, over the whole of a wide view, four and a half of its pixels to each of the PS1's.
 */
SPECIFICATION(draws_the_remasters_frame, "Room movie should draw the Remaster's frame once over the whole wide view")
{
    when_the_boss_room_draws_its_movie();

    const HdRendererFakeQuad* frame = &s_renderer_fake.quads[0];
    CHECK(pictures_drawn() == 1);
    CHECK(frame->colour == FIRST_FRAME);
    CHECK(memcmp(frame->xy, (int[8]){-53, 0, 373, 0, -53, 224, 373, 224}, sizeof(int[8])) == 0);
    CHECK(frame->uv[6] - frame->uv[0] == 1918 && frame->uv[7] - frame->uv[1] == 1008);
    CHECK(frame->rgb == 0x808080);
}

/**
 * @brief Given the movie's next frame came too; when the boss room draws its movie; then it's the next frame that's
 *        drawn, and it went in the first one's place in the texture.
 */
SPECIFICATION(draws_the_newest_frame, "Room movie should draw the newest frame, in the last one's place in the texture")
{
    s_frames[1] = NEXT_FRAME;

    when_the_boss_room_draws_its_movie();

    CHECK(pictures_drawn() == 1);
    CHECK(s_renderer_fake.quads[0].colour == NEXT_FRAME);
    CHECK(s_renderer_fake.uploads[s_renderer_fake.upload_count - 1].x == s_renderer_fake.uploads[s_renderer_fake.upload_count - 2].x);
    CHECK(s_renderer_fake.uploads[s_renderer_fake.upload_count - 1].layer == s_renderer_fake.uploads[s_renderer_fake.upload_count - 2].layer);
}

/**
 * @brief Given the scene is fading and the screen is shaking; when the boss room draws its movie; then the frame is
 *        drawn as dark as the tiles, and moves with them.
 */
SPECIFICATION(fades_and_shakes_with_the_room, "Room movie should fade and shake the Remaster's frame with the room")
{
    s_fade = 0x20;
    s_screen_shake = -16;

    when_the_boss_room_draws_its_movie();

    CHECK(s_renderer_fake.quads[0].rgb == 0x202020);
    CHECK(s_renderer_fake.quads[0].xy[1] == -16 && s_renderer_fake.quads[0].xy[7] == 208);
}

/**
 * @brief Given the Remaster's movie has started and has no frame yet; when the boss room draws its movie; then it's
 *        black, not the PS1's movie for a moment.
 */
SPECIFICATION(stays_black_before_the_first_frame, "Room movie should stay black until the Remaster's first frame")
{
    s_frames[0] = NO_FRAME;

    when_the_boss_room_draws_its_movie();

    CHECK(pictures_drawn() == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE && s_sprites[0].r0 == 0 && s_sprites[0].g0 == 0 && s_sprites[0].b0 == 0);
    CHECK(s_sprites[TILES - 1].r0 == 0);
}

/**
 * @brief Given the Remaster's backgrounds are on and its movie isn't playing; when the boss room draws its movie; then
 *        the PS1's movie is drawn from the PS1's tiles, though the Remaster's map has them all blank, and the scenery
 *        is still the Remaster's.
 */
SPECIFICATION(draws_the_ps1_movie_in_a_remaster_room, "Room movie should draw the PS1's movie in a Remaster room when the Remaster's isn't playing")
{
    s_movie_starts = 0;
    s_frames[0] = NO_FRAME;

    when_the_boss_room_draws_its_movie();

    CHECK(memcmp((const unsigned char*)LOAD_BUFFER_ADDRESS + FIRST_TILES, s_ps1_map + FIRST_TILES, 2 * TILES * 4) == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE && s_sprites[0].r0 == 0x80);
    CHECK(s_sprites[TILES - 1].code == SPRITE_CODE);
    CHECK(s_renderer_fake.quad_count == 1 && pictures_drawn() == 0);
}

/**
 * @brief Given the Remaster's movie stopped, as when it can't be read; when the boss room draws its movie; then the
 *        PS1's is drawn.
 */
SPECIFICATION(goes_back_to_the_ps1_movie, "Room movie should go back to the PS1's movie when the Remaster's stops")
{
    s_movie_stops = 1;

    when_the_boss_room_draws_its_movie();

    CHECK(pictures_drawn() == 0);
    CHECK(s_sprites[0].code == SPRITE_CODE && s_sprites[0].r0 == 0x80);
}

/**
 * @brief Given the Remaster's backgrounds are off and its movies on; when the boss room draws its movie; then the
 *        Remaster's frame is drawn, and the scenery is the PS1's.
 */
SPECIFICATION(draws_the_frame_over_a_ps1_room, "Room movie should draw the Remaster's frame in a room with the PS1's background")
{
    s_hd_backgrounds = "0";

    when_the_boss_room_draws_its_movie();

    CHECK(s_renderer_fake.quad_count == 1 && pictures_drawn() == 1);
    CHECK(s_renderer_fake.quads[0].colour == FIRST_FRAME);
    CHECK(s_sprites[TILES].code == SPRITE_CODE);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
