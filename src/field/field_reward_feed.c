#include "lom_native_reward_feed.h"

#include <stddef.h>
#include <string.h>

enum
{
    GONE_AT = LOM_REWARD_FEED_SLIDE_FRAMES + LOM_REWARD_FEED_HOLD_FRAMES + LOM_REWARD_FEED_FADE_FRAMES,
    FADE_FROM = LOM_REWARD_FEED_SLIDE_FRAMES + LOM_REWARD_FEED_HOLD_FRAMES,
    AMOUNT_MAX = 99999999
};

typedef struct
{
    LomRewardFeedKind kind;
    const unsigned char* text;
    int amount;
    int frames;
} Row;

static Row s_rows[LOM_REWARD_FEED_CAPACITY];

static int s_count;

/**
 * @brief How many of the rows are on screen.
 * @return The count.
 */
static int on_screen(void)
{
    return s_count < LOM_REWARD_FEED_VISIBLE ? s_count : LOM_REWARD_FEED_VISIBLE;
}

/**
 * @brief Take a row out, moving the ones after it up.
 * @param index The row.
 */
static void remove_row(int index)
{
    memmove(&s_rows[index], &s_rows[index + 1], (size_t)(s_count - index - 1) * sizeof(s_rows[0]));
    s_count--;
}

void lom_reward_feed_add(LomRewardFeedKind kind, const unsigned char* text, int amount)
{
    if (kind == LOM_REWARD_FEED_ITEM && text == NULL)
    {
        return;
    }

    if (kind != LOM_REWARD_FEED_ITEM)
    {
        text = NULL;
    }

    for (int i = 0; i < s_count; i++)
    {
        Row* row = &s_rows[i];

        if (row->kind == kind && row->text == text)
        {
            row->amount = amount > AMOUNT_MAX - row->amount ? AMOUNT_MAX : row->amount + amount;

            if (i < LOM_REWARD_FEED_VISIBLE && row->frames > LOM_REWARD_FEED_SLIDE_FRAMES)
            {
                row->frames = LOM_REWARD_FEED_SLIDE_FRAMES;
            }

            return;
        }
    }

    if (s_count == LOM_REWARD_FEED_CAPACITY)
    {
        remove_row(0);
    }

    s_rows[s_count].kind = kind;
    s_rows[s_count].text = text;
    s_rows[s_count].amount = amount;
    s_rows[s_count].frames = 0;
    s_count++;
}

int lom_reward_feed_advance(void)
{
    int i = 0;

    for (int left = on_screen(); left > 0; left--)
    {
        s_rows[i].frames++;

        if (s_rows[i].frames >= GONE_AT)
        {
            remove_row(i);
            continue;
        }

        i++;
    }

    return on_screen();
}

int lom_reward_feed_visible(void)
{
    return on_screen();
}

int lom_reward_feed_row(int index, LomRewardFeedRow* row)
{
    if (index < 0 || index >= on_screen() || row == NULL)
    {
        return 0;
    }

    const Row* source = &s_rows[index];
    row->kind = source->kind;
    row->text = source->text;
    row->amount = source->amount;
    row->brightness = LOM_REWARD_FEED_FULL;
    row->slide = 0;

    if (source->frames < LOM_REWARD_FEED_SLIDE_FRAMES)
    {
        row->slide = (LOM_REWARD_FEED_SLIDE_FRAMES - source->frames) * LOM_REWARD_FEED_SLIDE_DISTANCE / LOM_REWARD_FEED_SLIDE_FRAMES;
        row->brightness = (source->frames + 1) * LOM_REWARD_FEED_FULL / (LOM_REWARD_FEED_SLIDE_FRAMES + 1);
    }
    else if (source->frames >= FADE_FROM)
    {
        row->brightness = (GONE_AT - source->frames) * LOM_REWARD_FEED_FULL / LOM_REWARD_FEED_FADE_FRAMES;
    }

    return 1;
}

void lom_reward_feed_clear(void)
{
    s_count = 0;
}
