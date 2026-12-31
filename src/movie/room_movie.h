#ifndef LOM_ROOM_MOVIE_H
#define LOM_ROOM_MOVIE_H

/**
 * @brief Start reading one of the Remaster's room movies on a thread of its
 *        own, a few frames ahead, so the fight never waits for a frame.
 * @param path The movie.
 * @return 0, or -1 when it can't be started.
 */
int lom_room_movie_open(const char* path);

/**
 * @brief Take the newest frame that's due. When the reader is behind, that's
 *        the newest one it has.
 * @param due The frame that should show now, counting from 0.
 * @return The frame, as lom_remaster_room_movie_frame takes it, good until the
 *         next call, or NULL when there's none newer than the last one taken.
 */
const void* lom_room_movie_frame(unsigned due);

/**
 * @brief Check whether the movie ended without giving a frame.
 * @return Nonzero when it did, so there's nothing of it to show.
 */
int lom_room_movie_failed(void);

/** @brief Stop reading the movie, if one's open, and free its frames. */
void lom_room_movie_close(void);

#endif
