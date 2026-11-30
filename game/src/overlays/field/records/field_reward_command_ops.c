#include "common.h"
#include <rand.h>

#include "../internal/field_calls.h"
#include "../internal/field_effect_types.h"
#include "../internal/field_records.h"
#include "main/audio/game_audio.h"
#include "lom_native_reward_feed.h"
#include "lom_native_switches.h"

#define FIELD_DROP_HANDLER_COUNT 4

#define FIELD_DROP_LEVEL_BAND_SHIFT 4
#define FIELD_DROP_EXTRA_SLOTS 2

#define FIELD_REWARD_LEVEL_KNEE 10
#define FIELD_REWARD_LARGE_EXPERIENCE_SCALE 10
#define FIELD_REWARD_MONEY_LARGE_AMOUNT 50
#define FIELD_REWARD_MONEY_SMALL_AMOUNT 10
#define FIELD_REWARD_RESTORE_QUARTER_SHARE 64
#define FIELD_REWARD_RESTORE_HALF_SHARE 128

#define DIAG_BAD_REWARD_KIND 300

#define FIELD_TEMPLATE_PICKUP_CODES 16

typedef s32 (*FieldDropHandler)(s32 handler, s32 value, FieldStatusRecord* record);

extern FieldDropHandler g_field_drop_handlers[FIELD_DROP_HANDLER_COUNT];
extern u8 g_field_drop_slots_by_level[];

/**
 * @brief Roll the drop of a defeated monster and run the drop slot's handler.
 * @param record Status record of the defeated monster, or NULL.
 * @return The FieldPickupAction to leave, or -1 for none.
 * @note Slot n is picked when bit n is the lowest set bit of a random mask (probability 1/2^(n+1)),
 *       and the last slot taking part in the roll when none is.
 */
s32 field_roll_defeat_drop(FieldStatusRecord* record)
{
    s32 slot_count;
    s32 mask;
    s32 random;
    s32 slot;
    FieldActorTemplate* template;

    if (record == NULL)
    {
        return -1;
    }

    slot_count = g_field_drop_slots_by_level[record->state->hud.bits.level >> FIELD_DROP_LEVEL_BAND_SHIFT];

    if (record->modifier_flags & FIELD_DEFEAT_EXTRA_DROP_SLOTS)
    {
        slot_count += FIELD_DROP_EXTRA_SLOTS;
    }

    if (slot_count >= FIELD_ACTOR_DROP_SLOT_COUNT)
    {
        slot_count = FIELD_ACTOR_DROP_SLOT_COUNT - 1;
    }

    random = rand();
    mask = random & 0xFFFF;

    if (record->modifier_flags & FIELD_DEFEAT_NO_COMMON_DROPS)
    {
        mask = random & 0xFFFC;
    }

    for (slot = 0; slot < slot_count; slot++)
    {
        if (mask & 1)
        {
            break;
        }

        mask >>= 1;
    }

    template = record->template;

    if (template->drops[slot].handler < FIELD_DROP_HANDLER_COUNT)
    {
        return g_field_drop_handlers[template->drops[slot].handler](template->drops[slot].handler, template->drops[slot].value, record);
    }

    return -1;
}

/**
 * @brief Show what a party member picked up in the corner of the screen.
 * @param recipient Status record id of the party member that picked it up.
 * @param kind What it is.
 * @param text The item's name, or NULL.
 * @param amount How much, or how many.
 * @note Native: the battle_rewards_feed switch is the port's.
 */
static void field_feed_reward(s32 recipient, LomRewardFeedKind kind, const u8* text, s32 amount)
{
    if (recipient < FIELD_PARTY_SIZE && lom_native_switch(LOM_SWITCH_BATTLE_REWARDS_FEED))
    {
        lom_reward_feed_add(kind, text, amount);
    }
}

/**
 * @brief Grant the reward of a pickup.
 * @param recipient Status record id of the party member that picked it up.
 * @param owner Status record id of the actor that left it.
 * @param kind FieldRewardKind.
 * @note Native: with the battle_rewards_feed switch on, the experience, lucre
 *       or item also comes up in the corner of the screen.
 */
void field_grant_reward(s32 recipient, s32 owner, u32 kind)
{
    s32 level;
    s32 item_count;

    switch (kind)
    {
    case FIELD_REWARD_EXPERIENCE_LARGE:
        level = g_field_battle->state.level;

        if (level > FIELD_REWARD_LEVEL_KNEE)
        {
            level = ((level - FIELD_REWARD_LEVEL_KNEE) / 2) + FIELD_REWARD_LEVEL_KNEE;
        }

        field_award_experience(recipient, level * FIELD_REWARD_LARGE_EXPERIENCE_SCALE);
        field_feed_reward(recipient, LOM_REWARD_FEED_EXPERIENCE, NULL, level * FIELD_REWARD_LARGE_EXPERIENCE_SCALE);
        return;
    case FIELD_REWARD_EXPERIENCE_SMALL:
        level = g_field_battle->state.level;

        if (level > FIELD_REWARD_LEVEL_KNEE)
        {
            level = ((level - FIELD_REWARD_LEVEL_KNEE) / 2) + FIELD_REWARD_LEVEL_KNEE;
        }

        field_award_experience(recipient, level);
        field_feed_reward(recipient, LOM_REWARD_FEED_EXPERIENCE, NULL, level);
        return;
    case FIELD_REWARD_MONEY_LARGE:
        field_add_money(recipient, FIELD_REWARD_MONEY_LARGE_AMOUNT);
        field_feed_reward(recipient, LOM_REWARD_FEED_LUCRE, NULL, FIELD_REWARD_MONEY_LARGE_AMOUNT);
        return;
    case FIELD_REWARD_MONEY_SMALL:
        field_add_money(recipient, FIELD_REWARD_MONEY_SMALL_AMOUNT);
        field_feed_reward(recipient, LOM_REWARD_FEED_LUCRE, NULL, FIELD_REWARD_MONEY_SMALL_AMOUNT);
        return;
    case FIELD_REWARD_ITEM:
        item_count = g_field_dialog_item_count;
        field_grant_actor_pickup(recipient, owner);

        if (g_field_dialog_item_count > item_count)
        {
            field_feed_reward(FIELD_PARTY_HERO, LOM_REWARD_FEED_ITEM, g_field_dialog_item_texts[item_count], g_field_dialog_item_quantities[item_count]);
        }

        return;
    case FIELD_REWARD_RESTORE_QUARTER:
        field_restore_actor_capacity_fraction(recipient, FIELD_REWARD_RESTORE_QUARTER_SHARE);
        return;
    case FIELD_REWARD_RESTORE_HALF:
        field_restore_actor_capacity_fraction(recipient, FIELD_REWARD_RESTORE_HALF_SHARE);
        return;
    default:
        record_game_diagnostic(DIAG_ERROR, DIAG_BAD_REWARD_KIND, owner, kind);
        return;
    }
}

/**
 * @brief Drop handler 0: scatter experience and money pickups.
 * @param handler Drop handler index (unused).
 * @param value Experience pickups in the high nibble, money pickups in the low nibble.
 * @param record Status record of the defeated monster.
 * @return FIELD_PICKUP_EXPERIENCE_OR_CURRENCY.
 */
s32 field_drop_pickups(s32 handler, s32 value, FieldStatusRecord* record)
{
    s32 flags;
    s32 experience;

    experience = value >> 4;
    flags = record->modifier_flags;
    value = value & 0xF;

    if (flags & FIELD_DEFEAT_EXPERIENCE_AS_MONEY)
    {
        value += experience;
        experience = 0;
    }

    if (flags & FIELD_DEFEAT_MONEY_PLUS_2)
    {
        value += 2;
    }

    if (flags & FIELD_DEFEAT_MONEY_PLUS_1)
    {
        value++;
    }

    if (flags & FIELD_DEFEAT_EXPERIENCE_PLUS_2)
    {
        experience += 2;
    }

    if (flags & FIELD_DEFEAT_EXPERIENCE_PLUS_1)
    {
        experience++;
    }

    if (record->template->flags & FIELD_TEMPLATE_BOSS)
    {
        record->state->signal.reward_counters[FIELD_REWARD_EXPERIENCE_LARGE] = experience;
        record->state->signal.reward_counters[FIELD_REWARD_EXPERIENCE_SMALL] = 0;
        record->state->signal.reward_counters[FIELD_REWARD_MONEY_LARGE] = value;
        record->state->signal.reward_counters[FIELD_REWARD_MONEY_SMALL] = 0;
    }
    else
    {
        record->state->signal.reward_counters[FIELD_REWARD_EXPERIENCE_LARGE] = 0;
        record->state->signal.reward_counters[FIELD_REWARD_EXPERIENCE_SMALL] = experience;
        record->state->signal.reward_counters[FIELD_REWARD_MONEY_LARGE] = 0;
        record->state->signal.reward_counters[FIELD_REWARD_MONEY_SMALL] = value;
    }

    return FIELD_PICKUP_EXPERIENCE_OR_CURRENCY;
}

/**
 * @brief Drop handler 1: leave a restore pickup, a half restore with probability value / 256.
 * @param handler Drop handler index (unused).
 * @param value Chance of the half restore, out of 256.
 * @param record Status record of the defeated monster (unused).
 * @return FIELD_PICKUP_RESTORE_HALF or FIELD_PICKUP_RESTORE_QUARTER.
 */
s32 field_drop_restore(s32 handler, s32 value, FieldStatusRecord* record)
{
    if ((rand() & 0xFF) < value)
    {
        return FIELD_PICKUP_RESTORE_HALF;
    }

    return FIELD_PICKUP_RESTORE_QUARTER;
}

/**
 * @brief Drop handler 2: leave an item pickup for a counter.
 * @param handler Drop handler index (unused).
 * @param value Counter index.
 * @param record Status record of the defeated monster.
 * @return FIELD_PICKUP_ITEM.
 */
s32 field_drop_counter(s32 handler, s32 value, FieldStatusRecord* record)
{
    field_find_actor_record_or_default(record->meta.bytes.id)->pickup = value | FIELD_PICKUP_COUNTER;
    return FIELD_PICKUP_ITEM;
}

/**
 * @brief Drop handler 3: leave an item pickup from the monster template's reward keys.
 * @param handler Drop handler index (unused).
 * @param value Reward key within the template's FIELD_TEMPLATE_PICKUP_CODES.
 * @param record Status record of the defeated monster.
 * @return FIELD_PICKUP_ITEM.
 */
s32 field_drop_template_item(s32 handler, s32 value, FieldStatusRecord* record)
{
    field_find_actor_record_or_default(record->meta.bytes.id)->pickup = value + record->template->id * FIELD_TEMPLATE_PICKUP_CODES;
    return FIELD_PICKUP_ITEM;
}
