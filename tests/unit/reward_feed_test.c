#include "lom_native_reward_feed.h"
#include <stdio.h>

#define CHECK(condition)                                                                                                                                       \
    do                                                                                                                                                         \
    {                                                                                                                                                          \
        if (!(condition))                                                                                                                                      \
        {                                                                                                                                                      \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                                                                                    \
            return 1;                                                                                                                                          \
        }                                                                                                                                                      \
    } while (0)

enum
{
    IN_FRAMES = LOM_REWARD_FEED_SLIDE_FRAMES,
    LIFE_FRAMES = LOM_REWARD_FEED_SLIDE_FRAMES + LOM_REWARD_FEED_HOLD_FRAMES + LOM_REWARD_FEED_FADE_FRAMES
};

static const unsigned char s_mint[] = "Mint";

static const unsigned char s_bellgrapes[] = "Bellgrapes";

/**
 * @brief Move the feed on some frames.
 * @param frames How many.
 */
static void advance(int frames)
{
    for (int i = 0; i < frames; i++)
    {
        lom_reward_feed_advance();
    }
}

/**
 * @brief A row slides in brightening, holds, fades and goes.
 * @return 0 when it does.
 */
static int test_lifetime(void)
{
    LomRewardFeedRow row;
    lom_reward_feed_clear();
    lom_reward_feed_add(LOM_REWARD_FEED_LUCRE, NULL, 10);
    CHECK(lom_reward_feed_visible() == 1);
    CHECK(lom_reward_feed_row(0, &row));
    CHECK(row.kind == LOM_REWARD_FEED_LUCRE && row.amount == 10 && row.text == NULL);
    CHECK(row.slide == LOM_REWARD_FEED_SLIDE_DISTANCE);
    CHECK(row.brightness > 0 && row.brightness < LOM_REWARD_FEED_FULL);

    advance(IN_FRAMES);
    CHECK(lom_reward_feed_row(0, &row));
    CHECK(row.slide == 0 && row.brightness == LOM_REWARD_FEED_FULL);

    advance(LOM_REWARD_FEED_HOLD_FRAMES + 1);
    CHECK(lom_reward_feed_row(0, &row));
    CHECK(row.brightness > 0 && row.brightness < LOM_REWARD_FEED_FULL);

    advance(LOM_REWARD_FEED_FADE_FRAMES);
    CHECK(lom_reward_feed_visible() == 0);
    CHECK(!lom_reward_feed_row(0, &row));
    return 0;
}

/**
 * @brief More of something adds to its row and keeps it from fading; items
 *        merge by name, experience and lucre each have one row.
 * @return 0 when they do.
 */
static int test_merging(void)
{
    LomRewardFeedRow row;
    lom_reward_feed_clear();
    lom_reward_feed_add(LOM_REWARD_FEED_EXPERIENCE, NULL, 12);
    lom_reward_feed_add(LOM_REWARD_FEED_ITEM, s_mint, 1);
    lom_reward_feed_add(LOM_REWARD_FEED_LUCRE, NULL, 50);
    advance(LIFE_FRAMES - 5);

    lom_reward_feed_add(LOM_REWARD_FEED_EXPERIENCE, NULL, 3);
    lom_reward_feed_add(LOM_REWARD_FEED_ITEM, s_mint, 1);
    lom_reward_feed_add(LOM_REWARD_FEED_ITEM, s_bellgrapes, 1);
    CHECK(lom_reward_feed_visible() == 4);
    CHECK(lom_reward_feed_row(0, &row) && row.kind == LOM_REWARD_FEED_EXPERIENCE && row.amount == 15);
    CHECK(row.slide == 0 && row.brightness == LOM_REWARD_FEED_FULL);
    CHECK(lom_reward_feed_row(1, &row) && row.text == s_mint && row.amount == 2);
    CHECK(lom_reward_feed_row(2, &row) && row.kind == LOM_REWARD_FEED_LUCRE && row.amount == 50);
    CHECK(lom_reward_feed_row(3, &row) && row.text == s_bellgrapes && row.amount == 1);

    advance(5);
    CHECK(lom_reward_feed_visible() == 3);
    CHECK(lom_reward_feed_row(1, &row) && row.text == s_mint);
    CHECK(lom_reward_feed_row(2, &row) && row.text == s_bellgrapes);

    lom_reward_feed_add(LOM_REWARD_FEED_ITEM, NULL, 1);
    CHECK(lom_reward_feed_visible() == 3);
    return 0;
}

/**
 * @brief Rows past the ones on screen wait, without their time running, and
 *        come on as others go.
 * @return 0 when they do.
 */
static int test_queue(void)
{
    static const unsigned char names[LOM_REWARD_FEED_CAPACITY + 1][4] = {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o", "p", "q"};
    LomRewardFeedRow row;
    lom_reward_feed_clear();

    for (int i = 0; i < LOM_REWARD_FEED_VISIBLE + 1; i++)
    {
        lom_reward_feed_add(LOM_REWARD_FEED_ITEM, names[i], 1);
    }

    CHECK(lom_reward_feed_visible() == LOM_REWARD_FEED_VISIBLE);
    advance(LIFE_FRAMES - 1);
    CHECK(lom_reward_feed_visible() == LOM_REWARD_FEED_VISIBLE);
    advance(1);
    CHECK(lom_reward_feed_visible() == 1);
    CHECK(lom_reward_feed_row(0, &row) && row.text == names[LOM_REWARD_FEED_VISIBLE]);
    CHECK(row.slide == LOM_REWARD_FEED_SLIDE_DISTANCE);

    lom_reward_feed_clear();

    for (int i = 0; i < LOM_REWARD_FEED_CAPACITY + 1; i++)
    {
        lom_reward_feed_add(LOM_REWARD_FEED_ITEM, names[i], 1);
    }

    CHECK(lom_reward_feed_row(0, &row) && row.text == names[1]);
    return 0;
}

int main(void)
{
    if (test_lifetime() || test_merging() || test_queue())
    {
        return 1;
    }

    puts("Reward feed timing, merging and queueing passed.");
    return 0;
}
