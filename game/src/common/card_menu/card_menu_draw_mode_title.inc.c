#include "common/card_menu.h"

/**
 * @brief Draw the header glyph that reflects the current mode (load vs save).
 * @param ot   Ordering table the glyph is linked into.
 * @param prim Primitive-buffer cursor.
 * @param x_offset Horizontal offset; screen X is derived from it.
 * @param y_offset Vertical offset.
 * @return The updated primitive pointer.
 * @note An overlay that defines CARD_MENU_TITLE_REMASTER_TEXT(prim, ot, text, x, y) draws it that way in the port's
 *       Remaster layout.
 */
void* card_menu_draw_mode_title(OT_TYPE* ot, void* prim, s32 x_offset, s32 y_offset)
{
    RECT unused;
    u8* text;

    if (g_card_menu_mode == 1)
    {
        text = CARD_MENU_TEXT_AT(g_card_menu_text_select_item, CARD_MENU_TEXT_SELECT_ITEM);
    }
    else
    {
        text = CARD_MENU_TEXT_AT(g_card_menu_text_select_save_data, CARD_MENU_TEXT_SELECT_SAVE_DATA);
    }

#ifdef CARD_MENU_TITLE_REMASTER_TEXT
    if (lom_draw_cards_on())
    {
        return CARD_MENU_TITLE_REMASTER_TEXT(prim, ot, text, -x_offset + CARD_MENU_EXCHANGE_TITLE_WIDTH / 2, -y_offset);
    }
#endif

    return field_draw_text(prim, ot, text, FIELD_TEXT_COLOR_NORMAL, -x_offset + CARD_MENU_EXCHANGE_TITLE_WIDTH / 2, -y_offset, FIELD_TEXT_ALIGN_CENTER);
}
