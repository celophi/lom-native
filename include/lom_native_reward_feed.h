#ifndef LOM_NATIVE_REWARD_FEED_H
#define LOM_NATIVE_REWARD_FEED_H

#ifdef __cplusplus
extern "C"
{
#endif

    typedef enum
    {
        LOM_REWARD_FEED_EXPERIENCE,
        LOM_REWARD_FEED_LUCRE,
        LOM_REWARD_FEED_ITEM
    } LomRewardFeedKind;

    enum
    {
        LOM_REWARD_FEED_VISIBLE = 4,
        LOM_REWARD_FEED_CAPACITY = 16,
        LOM_REWARD_FEED_SLIDE_FRAMES = 6,
        LOM_REWARD_FEED_HOLD_FRAMES = 90,
        LOM_REWARD_FEED_FADE_FRAMES = 20,
        LOM_REWARD_FEED_SLIDE_DISTANCE = 48,
        LOM_REWARD_FEED_FULL = 128
    };

    typedef struct
    {
        LomRewardFeedKind kind;
        const unsigned char* text;
        int amount;
        int brightness;
        int slide;
    } LomRewardFeedRow;

    /**
     * @brief Show something the party just got. Experience and lucre each keep
     *        one row, and an item one row per name, so getting more of
     *        something adds to its row and keeps it on screen.
     * @param kind What it is.
     * @param text The item's name, which has to stay where it is while the
     *        row shows; NULL for experience and lucre.
     * @param amount How much, or how many of the item.
     */
    void lom_reward_feed_add(LomRewardFeedKind kind, const unsigned char* text, int amount);

    /**
     * @brief Move the feed on a frame: rows slide in, wait, fade and go, and
     *        waiting rows come on screen as others go.
     * @return How many rows are on screen now.
     */
    int lom_reward_feed_advance(void);

    /**
     * @brief How many rows are on screen, without moving the feed on.
     * @return The count.
     */
    int lom_reward_feed_visible(void);

    /**
     * @brief Read a row on screen.
     * @param index 0 for the oldest on screen, up to lom_reward_feed_visible() - 1 for the newest.
     * @param row Filled in.
     * @return 1, or 0 for an index that isn't on screen.
     */
    int lom_reward_feed_row(int index, LomRewardFeedRow* row);

    /** @brief Forget every row, as when the field starts again. */
    void lom_reward_feed_clear(void);

#ifdef __cplusplus
}
#endif
#endif
