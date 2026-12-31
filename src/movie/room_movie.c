#include "room_movie.h"
#include "movie_decoder.h"
#include "movie_process.h"
#include "lom_native_remaster.h"

#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_thread.h>

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOVIE_HEIGHT 1080
#define PIXEL_BYTES 4
#define FRAMES_AHEAD 4
#define MARGIN LOM_REMASTER_ROOM_MOVIE_MARGIN
#define SLOT_WIDTH (LOM_REMASTER_ROOM_MOVIE_WIDTH + 2 * MARGIN)
#define SLOT_HEIGHT (LOM_REMASTER_ROOM_MOVIE_HEIGHT + 2 * MARGIN)
#define SLOT_ROW_BYTES ((size_t)SLOT_WIDTH * PIXEL_BYTES)
#define SLOT_BYTES (SLOT_ROW_BYTES * SLOT_HEIGHT)
#define MOVIE_ROW_BYTES ((size_t)LOM_REMASTER_ROOM_MOVIE_WIDTH * PIXEL_BYTES)
#define FIRST_ROW ((MOVIE_HEIGHT - SLOT_HEIGHT) / 2)

_Static_assert(SLOT_HEIGHT <= MOVIE_HEIGHT, "a slot's rows, margins too, come from the movie");

static struct
{
    FILE* pipe;
    pid_t child;
    SDL_Thread* thread;
    SDL_Semaphore* room;
    unsigned char* slots;
    atomic_uint read;
    atomic_int ended;
    atomic_int stop;
    unsigned taken;
    int holding;
} s_movie;

/**
 * @brief Write one row of the movie into a slot, blue first as the Remaster's
 *        pictures are, repeating its ends in the margin.
 * @param row The movie's row, as RGBA.
 * @param out The slot's row.
 */
static void write_row(const unsigned char* row, unsigned char* out)
{
    unsigned char* picture = out + MARGIN * PIXEL_BYTES;

    for (size_t i = 0; i < MOVIE_ROW_BYTES; i += PIXEL_BYTES)
    {
        picture[i] = row[i + 2];
        picture[i + 1] = row[i + 1];
        picture[i + 2] = row[i];
        picture[i + 3] = 0xFF;
    }

    for (int i = 0; i < MARGIN; ++i)
    {
        memcpy(out + i * PIXEL_BYTES, picture, PIXEL_BYTES);
        memcpy(picture + MOVIE_ROW_BYTES + i * PIXEL_BYTES, picture + MOVIE_ROW_BYTES - PIXEL_BYTES, PIXEL_BYTES);
    }
}

/**
 * @brief Read the movie's next frame into a slot, leaving out the rows above
 *        and below the ones the room shows.
 * @param slot The slot.
 * @return Nonzero when it got all of it.
 */
static int read_frame(unsigned char* slot)
{
    static unsigned char s_row[MOVIE_ROW_BYTES];

    for (int y = 0; y < MOVIE_HEIGHT; ++y)
    {
        if (lom_movie_decoder_read_frame(s_movie.pipe, s_row, sizeof(s_row)).bytes != sizeof(s_row))
        {
            return 0;
        }

        if (y >= FIRST_ROW && y < FIRST_ROW + SLOT_HEIGHT)
        {
            write_row(s_row, slot + (size_t)(y - FIRST_ROW) * SLOT_ROW_BYTES);
        }
    }

    return 1;
}

/**
 * @brief The reader thread: fill each slot as it comes free, until the movie
 *        ends or is closed.
 * @param unused Nothing.
 * @return 0.
 */
static int reader(void* unused)
{
    (void)unused;

    for (unsigned frame = 0;; ++frame)
    {
        SDL_WaitSemaphore(s_movie.room);

        if (atomic_load(&s_movie.stop) || !read_frame(s_movie.slots + frame % FRAMES_AHEAD * SLOT_BYTES))
        {
            break;
        }

        atomic_store(&s_movie.read, frame + 1);
    }

    atomic_store(&s_movie.ended, 1);
    return 0;
}

int lom_room_movie_open(const char* path)
{
    lom_room_movie_close();
    atomic_store(&s_movie.read, 0);
    atomic_store(&s_movie.ended, 0);
    atomic_store(&s_movie.stop, 0);
    s_movie.taken = 0;
    s_movie.holding = 0;
    s_movie.slots = malloc(SLOT_BYTES * FRAMES_AHEAD);
    s_movie.room = SDL_CreateSemaphore(FRAMES_AHEAD);

    if (s_movie.slots && s_movie.room)
    {
        s_movie.pipe = lom_movie_decoder_open_hd(path, 0, LOM_REMASTER_ROOM_MOVIE_WIDTH, MOVIE_HEIGHT, &s_movie.child);
    }

    if (s_movie.pipe)
    {
        s_movie.thread = SDL_CreateThread(reader, "room movie", NULL);
    }

    if (!s_movie.thread)
    {
        fprintf(stderr, "[lom-native] The Remaster's %s couldn't be started; the room plays the PS1's movie.\n", path);
        lom_room_movie_close();
        return -1;
    }

    return 0;
}

const void* lom_room_movie_frame(unsigned due)
{
    const void* newest = NULL;

    while (s_movie.thread && s_movie.taken <= due && s_movie.taken < atomic_load(&s_movie.read))
    {
        if (s_movie.holding)
        {
            SDL_SignalSemaphore(s_movie.room);
        }

        newest = s_movie.slots + s_movie.taken % FRAMES_AHEAD * SLOT_BYTES;
        s_movie.holding = 1;
        ++s_movie.taken;
    }

    return newest;
}

int lom_room_movie_failed(void)
{
    return !s_movie.thread || (atomic_load(&s_movie.ended) && atomic_load(&s_movie.read) == 0);
}

void lom_room_movie_close(void)
{
    if (s_movie.thread)
    {
        atomic_store(&s_movie.stop, 1);
        lom_movie_process_cancel(s_movie.child);
        SDL_SignalSemaphore(s_movie.room);
        SDL_WaitThread(s_movie.thread, NULL);
        s_movie.thread = NULL;
    }

    if (s_movie.pipe)
    {
        lom_movie_decoder_close(s_movie.pipe, s_movie.child, 1);
        s_movie.pipe = NULL;
    }

    if (s_movie.room)
    {
        SDL_DestroySemaphore(s_movie.room);
        s_movie.room = NULL;
    }

    free(s_movie.slots);
    s_movie.slots = NULL;
}
