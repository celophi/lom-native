#ifndef LOM_NATIVE_DRAW_H
#define LOM_NATIVE_DRAW_H

#ifdef __cplusplus
extern "C"
{
#endif

    enum
    {
        LOM_MENU_PROMPT_STATUS_VIEW,
        LOM_MENU_PROMPT_WEAPON,
        LOM_MENU_PROMPT_ARMOR,
        LOM_MENU_PROMPT_INSTRUMENT,
        LOM_MENU_PROMPT_COUNT
    };

    enum
    {
        LOM_CARDS_ROW_DARK,
        LOM_CARDS_ROW_SELECTED,
        LOM_CARDS_FACE_HERO,
        LOM_CARDS_FACE_HEROINE,
        LOM_CARDS_ARROW_UP,
        LOM_CARDS_ARROW_DOWN,
        LOM_CARDS_WINDOW,
        LOM_CARDS_PICTURE_COUNT
    };

    enum
    {
        LOM_CARDS_TEXT_ROW,
        LOM_CARDS_TEXT_TITLE,
        LOM_CARDS_TEXT_DIM,
        LOM_CARDS_TEXT_FAINT,
        LOM_CARDS_TEXT_COUNT
    };

    enum
    {
        LOM_CARDS_ALIGN_LEFT,
        LOM_CARDS_ALIGN_RIGHT,
        LOM_CARDS_ALIGN_CENTER
    };

    enum
    {
        LOM_TITLE_MENU_COPYRIGHT,
        LOM_TITLE_MENU_ITEM,
        LOM_TITLE_MENU_CURSOR
    };

    enum
    {
        LOM_HERO_SELECT_CAPTION,
        LOM_HERO_SELECT_BANNER,
        LOM_HERO_SELECT_HERO0_ICONS,
        LOM_HERO_SELECT_HERO0_NAMES,
        LOM_HERO_SELECT_HERO0_DOWN_L,
        LOM_HERO_SELECT_HERO0_DOWN_R,
        LOM_HERO_SELECT_HERO0_CURSOR,
        LOM_HERO_SELECT_HERO0_UP_L,
        LOM_HERO_SELECT_HERO0_UP_R,
        LOM_HERO_SELECT_HERO1_ICONS,
        LOM_HERO_SELECT_HERO1_NAMES,
        LOM_HERO_SELECT_HERO1_DOWN_L,
        LOM_HERO_SELECT_HERO1_DOWN_R,
        LOM_HERO_SELECT_HERO1_CURSOR,
        LOM_HERO_SELECT_HERO1_UP_L,
        LOM_HERO_SELECT_HERO1_UP_R,
        LOM_HERO_SELECT_HERO0_LIST_FRAME,
        LOM_HERO_SELECT_HERO1_LIST_FRAME,
        LOM_HERO_SELECT_HERO0_SELECTED,
        LOM_HERO_SELECT_HERO1_SELECTED,
        LOM_HERO_SELECT_HERO0_FIGURE,
        LOM_HERO_SELECT_HERO1_FIGURE,
        LOM_HERO_SELECT_HERO0_LABEL,
        LOM_HERO_SELECT_HERO1_LABEL,
        LOM_HERO_SELECT_HERO0_PORTRAIT,
        LOM_HERO_SELECT_HERO1_PORTRAIT,
        LOM_HERO_SELECT_BACKGROUND,
        LOM_HERO_SELECT_ENTRY_COUNT
    };

    /**
     * @brief Draw one of FIELD's actor or effect sprites.
     * @param list The drawing list entry for its depth.
     * @param quad Its screen quad, a textured four-point packet the game built.
     * @param resource The FIELD resource it's from.
     * @param frame Its frame, in the resource's frame data.
     * @param x Where it is in the room, across.
     * @param y Up.
     * @param z And into the room, which is also what sorts it.
     */
    void lom_draw_field_sprite(void* list, void* quad, int resource, const void* frame, int x, int y, int z);

    /**
     * @brief Draw a run of one of FIELD's background layers' tiles.
     * @param list The drawing list entry for the run's shade.
     * @param first The run's first packet; the game has chained them.
     * @param last Its last.
     * @param part The layer part they're from (FieldPart).
     * @param shade Which of the layer's palettes it's drawn with, from the
     *              room's lighting.
     */
    void lom_draw_field_tiles(void* list, void* first, void* last, const void* part, int shade);

    /**
     * @brief The room's map is loaded and its images are in video memory,
     *        recolored if the scene asked (field_apply_pixel_lookup), so a
     *        renderer drawing the room from other art can do the same.
     * @param lookup The color table the images went through: 32 colors, one
     *               per level of a pixel's brightest component, 15-bit PS1
     *               colors. NULL when they weren't recolored.
     */
    void lom_draw_field_map_ready(const unsigned short* lookup);

    /**
     * @brief Say which tile a background tile record was built from, each
     *        time the game builds or rebuilds one, so a renderer can draw it
     *        from other art (the Remaster's).
     * @param desc The tile's four-byte descriptor in the room's map.
     * @param record The record built from it (FieldTileRec).
     */
    void lom_draw_field_tile_record(const void* desc, const void* record);

    /**
     * @brief Say a tile record was copied over another, as FIELD's tile
     *        animations do each frame from the records they built for every
     *        frame, so the copy is drawn as the tile it now is.
     * @param to The record copied into (FieldTileRec).
     * @param from The record it was copied from.
     */
    void lom_draw_field_tile_copied(const void* to, const void* from);

    /**
     * @brief How many more pixels to scroll a scenery layer sideways, for a
     *        renderer whose art was placed for another camera (the
     *        Remaster's). 0 when there's none.
     * @param scale How the layer scrolls with the camera, in sixteenths,
     *              bit 7 for the other way (FieldObjDef's scroll scales).
     * @param camera_x The camera as FIELD keeps it: minus how far the view
     *                 has scrolled across the room, in pixels.
     * @param room_width The room's size (FieldSceneHeader's map_width and
     * @param room_depth map_depth), to tell which of the map's rooms it is.
     */
    int lom_draw_field_layer_shift(int scale, int camera_x, int room_width, int room_depth);

    /**
     * @brief How far across the room's art reaches, when it's drawn from art
     *        that reaches past the room (the Remaster's, made for a wide
     *        view), so a wide view can show it.
     * @param room_width The room's size (FieldSceneHeader's map_width and
     * @param room_depth map_depth), to tell which of the map's rooms it is.
     * @param left Set to where the art starts, in pixels from the room's left.
     * @param right Set to where it ends.
     * @return 1 when there's art past the room, else 0 and the room is all.
     */
    int lom_draw_field_room_extent(int room_width, int room_depth, int* left, int* right);

    /**
     * @brief Whether the room's movie is drawn from one made for a wide view,
     *        so it covers the sides too.
     * @return Nonzero when it is. The PS1's movies are as wide as its screen.
     */
    int lom_draw_field_movie_wide(void);

    /**
     * @brief Let the renderer take over one background tile's packet, just
     *        built from @p record, before it's chained into a run.
     * @param code The packet's code word: a 16 pixel sprite's (then its
     *             position and texture words) or a four-point textured
     *             polygon's (then its points and texture words in turn).
     * @param record The tile record it was built from.
     */
    void lom_draw_field_tile(void* code, const void* record);

    /**
     * @brief Draw the picture on an encyclopedia page, which the game has
     *        built as sprites and linked, so a renderer can draw it from
     *        other art (the Remaster's).
     * @param code The first sprite's code word (its color and code).
     * @param stride How far each next sprite's is, in bytes.
     * @param count How many sprites the picture is.
     * @param resource The disc resource the page came from.
     */
    void lom_draw_encyclopedia_picture(void* code, int stride, int count, int resource);

    /**
     * @brief WSEL, the world select, has loaded its pictures into video
     *        memory, so a renderer can get its own ready too.
     */
    void lom_draw_wsel_loaded(void);

    /**
     * @brief Draw one of WSEL's pictures, which the game has built as sprites
     *        and linked, so a renderer can draw it from other art.
     * @param code The first sprite's code word.
     * @param stride How far each next sprite's is, in bytes.
     * @param count How many sprites.
     * @param picture Which of WSEL's pictures it is (WSEL_SPRITE_*).
     * @param shadow Nonzero for the cursor's drop shadow, drawn as a second
     *        pass of the same picture.
     * @param x Where the picture's top left is on the screen.
     * @param y The same, down.
     */
    void lom_draw_wsel_picture(void* code, int stride, int count, int picture, int shadow, int x, int y);

    /**
     * @brief Draw the title's backdrop, which the game has built as quads and
     *        linked, so a renderer can draw it from other art.
     * @param code The first quad's code word.
     * @param stride How far each next quad's is, in bytes.
     * @param count How many quads.
     */
    void lom_draw_title_backdrop(void* code, int stride, int count);

    /**
     * @brief Draw a part of the title screen's menu, which the game has built
     *        and linked as one quad, so a renderer can draw it from other art.
     * @param code The quad's code word.
     * @param part LOM_TITLE_MENU_*.
     * @param index For an item, which: 0 New Game, 1 Continue.
     * @param selected For an item, nonzero when it's the one chosen.
     */
    void lom_draw_title_menu(void* code, int part, int index, int selected);

    /**
     * @brief Draw the frame of one of FIELD's text windows, which the game has
     *        built from tiles of its window texture, so a renderer can draw it
     *        from other art.
     * @param code The frame's first primitive's code word.
     * @param words How many words each primitive has from its code word on:
     *              4 for the sprites of a window on screen, 9 for the warped
     *              quads of one opening or closing.
     * @param stride How far each next primitive's code word is, in bytes.
     * @param count How many primitives the frame is.
     * @param x The frame's left on the screen.
     * @param y Its top.
     * @param w Its width.
     * @param h Its height.
     * @param window_w The window's own frame's width, the same as @p w unless
     *              it's opening or closing.
     * @param window_h Its height.
     */
    void lom_draw_text_window_frame(void* code, int words, int stride, int count, int x, int y, int w, int h, int window_w, int window_h);

    /**
     * @brief Draw the prompt one of FIELD's text windows shows when there's
     *        more to read, a sprite the game has built, so a renderer can draw
     *        it from other art.
     * @param code The sprite's code word.
     * @param frame Which of its frames: 0 and 1 as it blinks, 2 pushed in.
     */
    void lom_draw_text_window_prompt(void* code, int frame);

    /** @brief Note the shop is starting to draw a frame, so a renderer can draw it from other art. */
    void lom_draw_shop_begin(void);

    enum
    {
        LOM_ZUKAN_BOOK,
        LOM_ZUKAN_ARROW_PREVIOUS,
        LOM_ZUKAN_ARROW_NEXT,
        LOM_ZUKAN_SCROLL_UP,
        LOM_ZUKAN_SCROLL_DOWN,
        LOM_ZUKAN_HIGHLIGHT,
        LOM_ZUKAN_PICTURE_COUNT
    };

    enum
    {
        LOM_ZUKAN_WORD_PREVIOUS,
        LOM_ZUKAN_WORD_NEXT,
        LOM_ZUKAN_WORD_BACK,
        LOM_ZUKAN_WORD_COUNT
    };

    /**
     * @brief Note the encyclopedia is opening, so a renderer can decide whether to lay it out from other art.
     * @return Nonzero when it does, until lom_draw_zukan_end.
     */
    int lom_draw_zukan_begin(void);

    /** @brief Note the encyclopedia has closed. */
    void lom_draw_zukan_end(void);

    /** @brief Nonzero while the encyclopedia is laid out from other art. */
    int lom_draw_zukan_on(void);

    /**
     * @brief Draw one of the encyclopedia's pictures from other art over a sprite the game has built for it.
     * @param code The sprite's code word.
     * @param picture LOM_ZUKAN_*.
     * @param x Its left on the screen; the book covers the whole screen.
     * @param y Its top.
     * @param w Its width.
     * @param h Its height.
     * @param tint The colour to draw it in, 0x808080 as it is.
     */
    void lom_draw_zukan_picture(void* code, int picture, int x, int y, int w, int h, unsigned tint);

    /**
     * @brief Write one of the encyclopedia's words for its bar from other art over a sprite the game has built for it.
     * @param code The sprite's code word, or NULL only to measure it.
     * @param word LOM_ZUKAN_WORD_*.
     * @param x Its left, right or middle (@p align).
     * @param baseline Its baseline.
     * @param align LOM_CARDS_ALIGN_*.
     * @param tint The colour to draw it in, 0x808080 as it is.
     * @param width Set to its width, or NULL.
     * @return Nonzero when it's written.
     */
    int lom_draw_zukan_word(void* code, int word, int x, int baseline, int align, unsigned tint, int* width);

    /** @brief Note the shop has finished drawing a frame. */
    void lom_draw_shop_end(void);

    /**
     * @brief Draw the border of one of FIELD's menu frames, sprites the game has
     *        built from tiles of its frame texture, so a renderer can draw it
     *        from other art.
     * @param code The border's first sprite's code word.
     * @param stride How far each next sprite's code word is, in bytes.
     * @param count How many sprites the border is.
     * @param x The window's left.
     * @param y Its top.
     * @param w Its width.
     * @param h Its height.
     * @return Nonzero when it's drawn from other art, whose own middle darkens the window, so the game leaves its fill
     *         out.
     */
    int lom_draw_field_menu_frame(void* code, int stride, int count, int x, int y, int w, int h);

    /**
     * @brief Draw one of FIELD's menu scroll arrows, sprites the game has built,
     *        so a renderer can draw it from other art.
     * @param code The arrow's first sprite's code word.
     * @param stride How far each next sprite's code word is, in bytes.
     * @param count How many sprites.
     * @param x The arrow's middle.
     * @param y The same, down.
     * @param up Nonzero for the arrow up.
     */
    void lom_draw_field_menu_arrow(void* code, int stride, int count, int x, int y, int up);

    /**
     * @brief How far one of the letters in one of FIELD's text windows moves
     *        the next along, so a renderer writing them in another font can
     *        have the game wrap its lines to that font's widths.
     * @param window The window's slot, or -1 for text no renderer draws.
     * @param line Which of the window's lines the letter goes on.
     * @param x Where along it, or -1 when the game is only looking ahead.
     * @param code The letter's code, as FIELD's text has it.
     * @param width How far it moves along in the PS1's font.
     * @return How far it moves along.
     */
    int lom_draw_text_window_advance(int window, int line, int x, int code, int width);

    /**
     * @brief Note a letter one of FIELD's text windows has just typed into its
     *        line, so a renderer can write it in another font.
     * @param window The window's slot, or -1 for text no renderer draws.
     * @param line Which of the window's lines, from its top.
     * @param x How far along the line it is.
     * @param code The letter's code, as FIELD's text has it.
     * @param colour Its colour, FIELD_TEXT_COLOR_*.
     */
    void lom_draw_text_window_glyph(int window, int line, int x, int code, int colour);

    /**
     * @brief Note one of FIELD's text windows has rubbed out all its lines.
     * @param window The window's slot.
     */
    void lom_draw_text_window_clear(int window);

    /**
     * @brief Note one of FIELD's text windows has moved its lines up one,
     *        rubbing out its last.
     * @param window The window's slot.
     */
    void lom_draw_text_window_scroll(int window);

    /**
     * @brief Draw a line of one of FIELD's text windows, primitives the game
     *        has built to draw it from the PS1's lettering, so a renderer can
     *        write it in another font.
     * @param code The line's first primitive's code word.
     * @param words How many words each primitive has from its code word on.
     * @param stride How far each next primitive's code word is, in bytes.
     * @param count How many primitives the line is.
     * @param window The window's slot, or -1 for text no renderer draws.
     * @param line Which of the window's lines, from its top.
     * @param clut The text's palette, as a primitive has it.
     * @param area Where the line's lettering goes on the screen, as its left,
     *        top, width and height: @p span of the line's pixels across and
     *        FIELD_TEXT_LINE_HEIGHT down.
     * @param span How many of the line's pixels @p area is across.
     * @param clip_top Nothing above this is drawn, for a line scrolling out.
     */
    void lom_draw_text_window_line(void* code, int words, int stride, int count, int window, int line, int clut, const int area[4], int span, int clip_top);

    /**
     * @brief How far to slide one of the new game's hero picker's parts across,
     *        so a renderer laying it out for a wide frame can move it.
     * @param entry LOM_HERO_SELECT_*.
     * @param slide How far the game has slid the picker: 0 on the heroes, 160
     *              on the first hero's weapons and -160 on the second's, or on
     *              the way.
     * @return How far to slide the part.
     */
    int lom_draw_hero_select_slide(int entry, int slide);

    /**
     * @brief Draw one sprite of one of the hero picker's parts, which the game
     *        draws as a strip of sprites, each up to 128 wide, so a renderer
     *        can draw it from other art.
     * @param code The sprite's code word.
     * @param entry LOM_HERO_SELECT_*.
     * @param x Where the part's top left is on the screen.
     * @param y The same, down.
     */
    void lom_draw_hero_select_strip(void* code, int entry, int x, int y);

    /** @brief Start a save or load screen, deciding whether it's laid out as the Remaster's. */
    void lom_draw_cards_begin(void);

    /** @brief End a save or load screen. */
    void lom_draw_cards_end(void);

    /** @brief Nonzero when the save and load screens are laid out as the Remaster's. */
    int lom_draw_cards_on(void);

    /** @brief Start one of a save or load screen's frames, wide or not. */
    void lom_draw_cards_frame(void);

    /**
     * @brief Draw a save or load screen's backdrop sprites, which the game has
     *        built and linked, so a renderer can draw them from other art.
     * @param code The first sprite's code word.
     * @param stride How far each next sprite's is, in bytes.
     * @param count How many sprites.
     */
    void lom_draw_cards_background(void* code, int stride, int count);

    /**
     * @brief Draw one of the pictures of the Remaster's save and load screens
     *        over a sprite the game has built and linked.
     * @param code The sprite's code word.
     * @param picture LOM_CARDS_*.
     * @param x Where it goes: its left.
     * @param y Its top.
     * @param w Its width.
     * @param h Its height.
     */
    void lom_draw_cards_picture(void* code, int picture, int x, int y, int w, int h);

    /**
     * @brief Write a line of a save or load screen's text in the Remaster's
     *        font, over a sprite the game has built but not linked.
     * @param code The sprite's code word.
     * @param text The game's text.
     * @param x Where: its left, right or middle (@p align).
     * @param baseline The line's baseline.
     * @param align LOM_CARDS_ALIGN_*.
     * @param style LOM_CARDS_TEXT_*.
     * @return Nonzero when it's written; 0 to draw it in the PS1's font, as
     *         when the Remaster's font can't write it.
     */
    int lom_draw_cards_text(void* code, const unsigned char* text, int x, int baseline, int align, int style);

    /**
     * @brief Draw a fade to black over a sprite the game has built but not
     *        linked, darkening in proportion rather than as the PS1, which
     *        takes the same amount off every colour.
     * @param code The sprite's code word.
     * @param brightness The fade's level: 0x100 not faded, 0 black.
     * @param x The faded area's left.
     * @param y Its top.
     * @param w Its width.
     * @param h Its height.
     * @return Nonzero when it's drawn this way (with the Remaster in use);
     *         0 to draw the PS1's fade.
     */
    int lom_draw_fade(void* code, int brightness, int x, int y, int w, int h);

    /** @brief Nonzero while the game's menu writes its text in the Remaster's fonts. */
    int lom_draw_menu_hd(void);

    /**
     * @brief Nonzero while the screen on show writes the game's text in the
     *        Remaster's fonts: the game's menu with the Remaster's art, or a
     *        name entry laid out as the Remaster's.
     */
    int lom_draw_text_hd(void);

    /**
     * @brief Write a line of the game's text in the Remaster's fonts while the
     *        screen on show does, over a sprite the game has built but not
     *        linked, as lom_draw_menu_text.
     * @param code The sprite's code word, or NULL only to measure it.
     * @param text The game's text.
     * @param colour The PS1's text style, as field_draw_text takes it.
     * @param x Its left, right or middle (@p align).
     * @param baseline Its baseline.
     * @param align LOM_CARDS_ALIGN_*, which match FIELD_TEXT_ALIGN_*.
     * @param left Set to its left, or NULL.
     * @param width Set to its width, or NULL.
     * @return Nonzero when it's written; 0 to draw it in the PS1's font.
     */
    int lom_draw_text(void* code, const unsigned char* text, int colour, int x, int baseline, int align, int* left, int* width);

    /**
     * @brief Write a line of the menu's text in the Remaster's fonts, over a
     *        sprite the game has built but not linked.
     * @param code The sprite's code word, or NULL only to measure it.
     * @param text The game's text.
     * @param colour The PS1's text style, as field_draw_text takes it.
     * @param x Its left, right or middle (@p align).
     * @param baseline Its baseline.
     * @param align LOM_CARDS_ALIGN_*, which match FIELD_TEXT_ALIGN_*.
     * @param left Set to its left, or NULL.
     * @param width Set to its width, or NULL.
     * @return Nonzero when it's written; 0 to draw it in the PS1's font.
     */
    int lom_draw_menu_text(void* code, const unsigned char* text, int colour, int x, int baseline, int align, int* left, int* width);

    /**
     * @brief Draw name entry's fixed background sprites, which the game has
     *        built and linked, so a renderer can draw them from other art.
     * @param code The first sprite's code word.
     * @param stride How far each next sprite's is, in bytes.
     * @param count How many sprites.
     */
    void lom_draw_gname_background(void* code, int stride, int count);

    /**
     * @brief Draw one of name entry's glyphs, which the game has built and
     *        linked, so a renderer can draw or place it otherwise.
     * @param code The glyph's sprite's code word.
     * @param sprites How many sprites: 2 when it has a shadow after it, else 1.
     * @param stride How far the shadow's code word is, in bytes.
     * @param glyph The glyph.
     */
    void lom_draw_gname_glyph(void* code, int sprites, int stride, int glyph);

    /**
     * @brief Where name entry's buttons and tabs are, for a layout that moves
     *        them: nonzero when its buttons are a column between the tabs and
     *        the letters, so they're stepped through up and down.
     */
    int lom_draw_gname_column(void);

    /** @brief Start the game's menu, deciding whether it's laid out as the Remaster's. */
    void lom_draw_menu_begin(void);

    /** @brief End the game's menu, leaving the display where the field shows its frames. */
    void lom_draw_menu_end(void);

    /** @brief Start one of the menu's frames, wide or not. */
    void lom_draw_menu_frame(void);

    /** @brief Nonzero when the menu's tabs are in two columns, the Remaster's layout. */
    int lom_draw_menu_columns(void);

    /**
     * @brief Where a tab goes in the two-column layout.
     * @param column 0 or 1 for the columns, 2 for Return's box.
     * @param row Its row.
     * @param x Set to its left on the screen.
     * @param y Set to its top.
     */
    void lom_draw_menu_tab_xy(int column, int row, int* x, int* y);

    /**
     * @brief Draw the menu's frame sprites, which the game has built and
     *        linked, so a renderer can draw them from other art.
     * @param code The first sprite's code word.
     * @param stride How far each next sprite's is, in bytes.
     * @param count How many sprites.
     */
    void lom_draw_menu_background(void* code, int stride, int count);

    /**
     * @brief Draw one of the menu's icons, which the game has built and
     *        linked, so a renderer can draw it from other art.
     * @param code The icon's sprite's code word.
     * @param sprites How many sprites: 2 with its highlight or shadow, else 1.
     * @param stride How far the second one's code word is, in bytes.
     * @param icon The icon.
     * @param mirror Nonzero when it repeats the open page at the top of the
     *        second column.
     */
    void lom_draw_menu_icon(void* code, int sprites, int stride, int icon, int mirror);

    /**
     * @brief Draw a button's key cap with its name in the menu, from four
     *        sprites the game has built and linked (the name's first, so it's
     *        drawn over the cap's three), so a renderer can draw it from other
     *        art.
     * @param code The first sprite's code word.
     * @param stride How far each next one's is, in bytes.
     * @param x The cap's left.
     * @param y Its top.
     * @param w Its width.
     * @param h Its height.
     * @param name The button's name.
     */
    void lom_draw_menu_key(void* code, int stride, int x, int y, int w, int h, const char* name);

    /**
     * @brief The words beside a button prompt in the menu, in the game's own
     *        text, or NULL to show the PS1's button icons.
     * @param which LOM_MENU_PROMPT_*.
     * @return The text.
     */
    const unsigned char* lom_draw_menu_prompt(int which);

    /** @brief How far across name entry's tabs and the label above them are moved. */
    int lom_draw_gname_tab_shift(void);

    /**
     * @brief Move name entry's cursor target for a button or tab to where the
     *        layout has it.
     * @param position The target's position in the screen's table.
     * @param x Its x, moved.
     * @param y Its y, moved.
     */
    void lom_draw_gname_cursor(int position, int* x, int* y);

    /**
     * @brief Draw WSEL's zoom, the map on the wall stretched over a textured
     *        four-point packet the game built and linked.
     * @param code The packet's code word.
     */
    void lom_draw_wsel_zoom(void* code);

    enum
    {
        LOM_DRAW_WMAP_SHELL,
        LOM_DRAW_WMAP_DAY_ICON,
        LOM_DRAW_WMAP_DAY_NAME
    };

    /**
     * @brief Draw a part of the world map's status corner, the day's spirit
     *        in its shell and the day's name, which the game has built as a
     *        sprite and linked.
     * @param code The sprite's code word.
     * @param part Which part (LOM_DRAW_WMAP_*). Which day it shows is in the
     *        sprite's texture position.
     */
    void lom_draw_wmap_status(void* code, int part);

    /**
     * @brief Draw a land's name on the world map, which the game has built as
     *        a sprite and linked.
     * @param code The sprite's code word.
     * @param selection The land, or 64 plus the land for the name of the
     *        artifact that makes it.
     * @param tpage The texture page the name is on.
     */
    void lom_draw_wmap_label(void* code, int selection, int tpage);

    /**
     * @brief Draw the world map's panel, the disc with the Mana Tree on it in
     *        the corner, which the game has built as a textured four-point
     *        packet and linked.
     * @param code The packet's code word.
     * @param stage How far the tree has grown, from 0, which picks the
     *        panel's picture.
     */
    void lom_draw_wmap_panel(void* code, int stage);

    enum
    {
        LOM_DRAW_WMAP_SPIRIT_ICON,
        LOM_DRAW_WMAP_SPIRIT_LEVEL
    };

    /**
     * @brief Draw one of the world map's spirits, or how strong it is in a
     *        place, which the game has built as a sprite and linked.
     * @param code The sprite's code word.
     * @param spirit Which spirit, in the game's order: Wisp, Shade, Dryad,
     *        Aura, Salamander, Gnome, Jinn, Undine.
     * @param kind LOM_DRAW_WMAP_SPIRIT_*. Which frame or level it shows is in
     *        the sprite's texture position.
     */
    void lom_draw_wmap_spirit(void* code, int spirit, int kind);

#ifdef __cplusplus
}
#endif
#endif
