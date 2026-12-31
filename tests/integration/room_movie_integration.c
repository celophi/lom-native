#define _GNU_SOURCE
#include "room_movie.h"
#include "lom_native_remaster.h"

#include <SDL3/SDL_timer.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
int lom_test_executable_path(char* path, size_t size);
int lom_test_copy_file(const char* from, const char* to);
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include "../support/lom_check.h"
#include "../support/platform/lom_test_posix.h"

#define MOVIE_WIDTH 1920
#define MOVIE_HEIGHT 1080
#define MOVIE_FRAMES 9
#define PIXEL_BYTES 4
#define SLOT_WIDTH (LOM_REMASTER_ROOM_MOVIE_WIDTH + 2 * LOM_REMASTER_ROOM_MOVIE_MARGIN)
#define SLOT_HEIGHT (LOM_REMASTER_ROOM_MOVIE_HEIGHT + 2 * LOM_REMASTER_ROOM_MOVIE_MARGIN)
#define FIRST_ROW ((MOVIE_HEIGHT - SLOT_HEIGHT) / 2)
#define WAIT_STEP_MS 2
#define WAIT_LIMIT_MS 10000
#define PATH_SIZE 4096

/**
 * @brief Stand in for ffmpeg: write frames whose red is the column, green the
 *        row and blue the frame's number.
 * @param argc The arguments' count.
 * @param argv The arguments ffmpeg would get.
 * @return 0, 7 for the broken movie, or 61 when it can't write.
 */
static int decoder_child(int argc, char** argv)
{
    static unsigned char s_row[MOVIE_WIDTH * PIXEL_BYTES];
    const char* input = "";

    for (int i = 1; i + 1 < argc; ++i)
    {
        if (strcmp(argv[i], "-i") == 0)
        {
            input = argv[i + 1];
        }
    }

#ifdef _WIN32
    _setmode(STDOUT_FILENO, _O_BINARY);
#endif

    if (strcmp(input, "broken") == 0)
    {
        return 7;
    }

    for (int frame = 0; frame < MOVIE_FRAMES || strcmp(input, "endless") == 0; ++frame)
    {
        for (int y = 0; y < MOVIE_HEIGHT; ++y)
        {
            for (int x = 0; x < MOVIE_WIDTH; ++x)
            {
                s_row[x * PIXEL_BYTES] = (unsigned char)x;
                s_row[x * PIXEL_BYTES + 1] = (unsigned char)y;
                s_row[x * PIXEL_BYTES + 2] = (unsigned char)frame;
                s_row[x * PIXEL_BYTES + 3] = 0;
            }

            if (fwrite(s_row, sizeof(s_row), 1, stdout) != 1)
            {
                return 61;
            }
        }
    }

    return fflush(stdout) == 0 ? 0 : 61;
}

/**
 * @brief Wait for a frame that's due.
 * @param due The frame that's due.
 * @return The frame, or NULL when none came in time.
 */
static const unsigned char* wait_for_frame(unsigned due)
{
    for (int waited = 0; waited < WAIT_LIMIT_MS; waited += WAIT_STEP_MS)
    {
        const unsigned char* frame = lom_room_movie_frame(due);

        if (frame)
        {
            return frame;
        }

        SDL_Delay(WAIT_STEP_MS);
    }

    return NULL;
}

/**
 * @brief Check a frame's pixels are the movie's, blue first and opaque, with
 *        the margin's columns repeating the edges.
 * @param frame The frame.
 * @param number Which frame it should be.
 * @return 1 when they are.
 */
static int is_frame(const unsigned char* frame, int number)
{
    for (int y = 0; y < SLOT_HEIGHT; ++y)
    {
        for (int x = 0; x < SLOT_WIDTH; ++x)
        {
            const unsigned char* pixel = frame + ((size_t)y * SLOT_WIDTH + x) * PIXEL_BYTES;
            int column = x - LOM_REMASTER_ROOM_MOVIE_MARGIN;
            column = column < 0 ? 0 : column >= MOVIE_WIDTH ? MOVIE_WIDTH - 1 : column;

            if (pixel[0] != number || pixel[1] != (unsigned char)(y + FIRST_ROW) || pixel[2] != (unsigned char)column || pixel[3] != 0xFF)
            {
                return 0;
            }
        }
    }

    return 1;
}

/** @brief Check every frame comes once, in order, and none before it's due. */
static void check_frames_in_order(void)
{
    CHECK(lom_room_movie_open("movie") == 0);

    for (int i = 0; i < MOVIE_FRAMES; ++i)
    {
        const unsigned char* frame = wait_for_frame((unsigned)i);
        CHECK(frame != NULL && is_frame(frame, i));
        CHECK(lom_room_movie_frame((unsigned)i) == NULL);
    }

    CHECK(lom_room_movie_frame(MOVIE_FRAMES + 10) == NULL);
    CHECK(!lom_room_movie_failed());
    lom_room_movie_close();
}

/** @brief Check a reader that's behind skips ahead and still gets to the last frame. */
static void check_catching_up(void)
{
    int last = -1;

    CHECK(lom_room_movie_open("movie") == 0);

    while (last < MOVIE_FRAMES - 1)
    {
        const unsigned char* frame = wait_for_frame(MOVIE_FRAMES + 10);
        CHECK(frame != NULL && frame[0] > last && is_frame(frame, frame[0]));
        last = frame[0];
    }

    lom_room_movie_close();
}

/** @brief Check a movie closes at any point, and that a broken one says so. */
static void check_closing_and_failing(void)
{
    for (int i = 0; i < 4; ++i)
    {
        CHECK(lom_room_movie_open("endless") == 0);
        CHECK(i == 0 || wait_for_frame((unsigned)i) != NULL);
        lom_room_movie_close();
        CHECK(lom_room_movie_frame(0) == NULL);
    }

    CHECK(lom_room_movie_open("broken") == 0);

    for (int waited = 0; waited < WAIT_LIMIT_MS && !lom_room_movie_failed(); waited += WAIT_STEP_MS)
    {
        SDL_Delay(WAIT_STEP_MS);
    }

    CHECK(lom_room_movie_failed());
    CHECK(lom_room_movie_frame(0) == NULL);
    lom_room_movie_close();
    lom_room_movie_close();
}

/**
 * @brief Find this program's file.
 * @param path Set to it.
 * @param size Room in @p path.
 * @return 0, or -1.
 */
static int program_path(char* path, size_t size)
{
#if defined(_WIN32)
    return lom_test_executable_path(path, size);
#elif defined(__APPLE__)
    uint32_t capacity = (uint32_t)size;
    return _NSGetExecutablePath(path, &capacity);
#else
    const ssize_t length = readlink("/proc/self/exe", path, size - 1);

    if (length <= 0 || (size_t)length >= size - 1)
    {
        return -1;
    }

    path[length] = '\0';
    return 0;
#endif
}

/**
 * @brief Put this program in a folder as its ffmpeg, and the folder on the PATH.
 * @param directory The folder.
 * @param decoder Set to the ffmpeg's path.
 * @param size Room in @p decoder.
 */
static void stand_in_for_ffmpeg(const char* directory, char* decoder, size_t size)
{
    char executable[PATH_SIZE];

    CHECK(program_path(executable, sizeof(executable)) == 0);
#ifdef _WIN32
    const char* old_path = getenv("PATH");
    const size_t bytes = strlen(directory) + (old_path ? strlen(old_path) : 0) + 2;
    char* path = malloc(bytes);

    CHECK(path != NULL);
    snprintf(path, bytes, "%s;%s", directory, old_path ? old_path : "");
    snprintf(decoder, size, "%s/ffmpeg.exe", directory);
    CHECK(lom_test_copy_file(executable, decoder) == 0);
    CHECK(setenv("PATH", path, 1) == 0);
    free(path);
#else
    snprintf(decoder, size, "%s/ffmpeg", directory);
    CHECK(symlink(executable, decoder) == 0);
    CHECK(setenv("PATH", directory, 1) == 0);
#endif
    CHECK(setenv("LOM_MOVIE_TEST_DECODER", "1", 1) == 0);
}

int main(int argc, char** argv)
{
    char directory[PATH_SIZE];
    char decoder[PATH_SIZE + 16];

    if (getenv("LOM_MOVIE_TEST_DECODER"))
    {
        return decoder_child(argc, argv);
    }

    CHECK(lom_test_make_temp_folder(directory, sizeof(directory), "lom-room-movie-test") != NULL);
    stand_in_for_ffmpeg(directory, decoder, sizeof(decoder));
    check_frames_in_order();
    check_catching_up();
    check_closing_and_failing();
    CHECK(unlink(decoder) == 0 && rmdir(directory) == 0);
    puts("room movie: frames in order, catching up, closing early and a broken movie passed");
    return 0;
}
