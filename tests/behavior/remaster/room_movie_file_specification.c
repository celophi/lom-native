#include "../../../src/gpu/hd_movie.h"
#include "lom_native_env.h"
#include "lom_native_remaster.h"

#include <stdlib.h>
#include <string.h>

#include "../../support/behavior/specification.h"
#include "../../support/gpu/hd_renderer_provider_fake.h"
#include "../../support/lom_check.h"
#include "../../support/platform/lom_test_posix.h"
#include "../../support/platform/remaster_files_provider_fake.h"

#define REMASTER_FOLDER "/steam/steamapps/common/Legend of Mana"
#define DATA REMASTER_FOLDER "/windata/"
#define GAIA 0x16A6
#define TRENT 0x16A8
#define HOUSEKI 0x16AA
#define AWIN 0x16AC
#define TIAMAT 0x16AE
#define MANA 0x16B0
#define FIRST_MOVIE GAIA
#define MOVIES 6
#define PATH_SIZE 256

static RemasterFilesProviderFake s_files_fake;
static HdRendererProviderFake s_renderer_fake;
static int s_hd_movies = 1;
static char s_paths[MOVIES][PATH_SIZE];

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
 * @brief Put in a fake of each provider a room's movie uses, with the happy path's defaults: the Remaster in Steam's
 *        library with its four boss movies, and a renderer that can draw its art.
 */
static void setup(void)
{
    remaster_files_provider_fake_start(&s_files_fake);
    remaster_files_provider_fake_add_folder(&s_files_fake, DATA "hdmap");
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/movie/houseki", NULL, 0);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/movie/awin", NULL, 0);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/movie/tiamat", NULL, 0);
    remaster_files_provider_fake_add(&s_files_fake, DATA "system/movie/mana", NULL, 0);
    hd_renderer_provider_fake_start(&s_renderer_fake);
}

/** @brief Start the game with the Remaster, and have each of the PS1's room movies look for the Remaster's. */
static void when_each_room_movie_starts(void)
{
    setenv(LOM_ENV_REMASTER_ROOT, REMASTER_FOLDER, 1);
    lom_native_remaster_initialize();
    lom_native_remaster_set_hd_movies(s_hd_movies);

    for (unsigned i = 0; i < MOVIES; ++i)
    {
        if (!lom_native_remaster_room_movie_path(FIRST_MOVIE + i * 2, s_paths[i], PATH_SIZE))
        {
            s_paths[i][0] = '\0';
        }
    }
}

/**
 * @brief The file a room's movie plays from.
 * @param movie The PS1 movie's resource.
 * @return The Remaster's file, or "" for the PS1's movie.
 */
static const char* file_of(unsigned movie)
{
    return s_paths[(movie - FIRST_MOVIE) / 2];
}

/**
 * @brief Given the Remaster has its boss movies; when each room's movie starts; then each boss's is the Remaster's of
 *        the same name.
 */
SPECIFICATION(plays_each_bosss_movie, "Room movie file should be the Remaster's of the same name for each boss")
{
    when_each_room_movie_starts();

    CHECK(strcmp(file_of(HOUSEKI), DATA "system/movie/houseki") == 0);
    CHECK(strcmp(file_of(AWIN), DATA "system/movie/awin") == 0);
    CHECK(strcmp(file_of(TIAMAT), DATA "system/movie/tiamat") == 0);
    CHECK(strcmp(file_of(MANA), DATA "system/movie/mana") == 0);
}

/**
 * @brief Given the Remaster has its boss movies; when each room's movie starts; then Gaia's and Trent's, which only
 *        fill part of the screen, stay the PS1's.
 */
SPECIFICATION(leaves_gaia_and_trent, "Room movie file should stay the PS1's for Gaia and Trent")
{
    when_each_room_movie_starts();

    CHECK(strcmp(file_of(GAIA), "") == 0 && strcmp(file_of(TRENT), "") == 0);
}

/**
 * @brief Given the player turned the Remaster's movies off; when each room's movie starts; then they're the PS1's.
 */
SPECIFICATION(follows_the_movies_setting, "Room movie file should stay the PS1's with the Remaster's movies off")
{
    s_hd_movies = 0;

    when_each_room_movie_starts();

    CHECK(strcmp(file_of(HOUSEKI), "") == 0 && strcmp(file_of(MANA), "") == 0);
}

/**
 * @brief Given the Remaster's movie files are missing; when each room's movie starts; then they're the PS1's.
 */
SPECIFICATION(needs_the_file, "Room movie file should stay the PS1's when the Remaster's file is missing")
{
    s_files_fake.file_count = 0;

    when_each_room_movie_starts();

    CHECK(strcmp(file_of(AWIN), "") == 0 && strcmp(file_of(TIAMAT), "") == 0);
}

int main(int argc, char** argv)
{
    return lom_specifications_main(argc, argv, setup);
}
