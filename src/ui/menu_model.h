#ifndef LOM_UI_MENU_MODEL_H
#define LOM_UI_MENU_MODEL_H

#include "../settings/audio_level.h"
#include "../settings/display_settings.h"

#include <string>
#include <vector>

namespace lom::settings
{
struct ModOptionView
{
    std::string mod;
    std::string mod_name;
    std::string name;
    std::string description;
    std::string choice;
    std::string choice_description;
    int chosen = 0;
    int choices = 0;
    bool per_game = false;
    std::string game_choice;
};

class MenuBackend
{
  public:
    /**
     * @brief Destroy the backend.
     */
    virtual ~MenuBackend() = default;

    /**
     * @brief Read the display settings in use.
     * @return Filter, resolution, fullscreen and widescreen.
     */
    virtual DisplaySettings display() const = 0;

    /**
     * @brief Change the display settings.
     * @param display The new settings.
     */
    virtual void set_display(const DisplaySettings& display) = 0;

    /**
     * @brief Say what went wrong with the last display change.
     * @return The message, or empty when nothing did.
     */
    virtual std::string display_error() const = 0;

    /**
     * @brief Read the main volume and mute.
     * @return The level.
     */
    virtual AudioLevel audio() const = 0;

    /**
     * @brief Set the main volume and mute.
     * @param audio The new level.
     */
    virtual void set_audio(const AudioLevel& audio) = 0;

    /**
     * @brief Read the music or sound effects volume.
     * @param category LOM_AUDIO_MUSIC or LOM_AUDIO_SFX.
     * @return The level.
     */
    virtual AudioLevel category_audio(int category) const = 0;

    /**
     * @brief Set the music or sound effects volume.
     * @param category LOM_AUDIO_MUSIC or LOM_AUDIO_SFX.
     * @param audio The new level.
     */
    virtual void set_category_audio(int category, const AudioLevel& audio) = 0;

    /**
     * @brief Check whether the game pauses when its window loses focus.
     * @return True when it does.
     */
    virtual bool pause_unfocused() const = 0;

    /**
     * @brief Set whether the game pauses when its window loses focus.
     * @param value True to pause.
     */
    virtual void set_pause_unfocused(bool value) = 0;

    /**
     * @brief Check whether the player has the Remaster where the game can use
     *        it.
     * @return True when they do.
     */
    virtual bool remaster_found() const = 0;

    /**
     * @brief Check whether one of the Remaster's switches has anything to do
     *        here: the renderer can draw its part, and this game can show the
     *        Remaster's text.
     * @param which LOM_REMASTER_SWITCH_*.
     * @return True when its row shows.
     */
    virtual bool remaster_switch_available(int which) const = 0;

    /**
     * @brief Read one of the Remaster's switches, as it's set.
     * @param which LOM_REMASTER_SWITCH_*.
     * @return True when it's on.
     */
    virtual bool remaster_switch(int which) const = 0;

    /**
     * @brief Turn one of the Remaster's switches on or off, from its part's
     *        next room, screen, song, effect or scene.
     * @param which LOM_REMASTER_SWITCH_*.
     * @param value True for on.
     */
    virtual void set_remaster_switch(int which, bool value) = 0;

    /**
     * @brief Read the Remaster's language the Text switch uses.
     * @return A LOM_REMASTER_TEXT_* other than the PS1's.
     */
    virtual int text_language() const = 0;

    /**
     * @brief Choose the Remaster's language for the Text switch, from the
     *        next scene.
     * @param value A LOM_REMASTER_TEXT_* other than the PS1's.
     */
    virtual void set_text_language(int value) = 0;

    /**
     * @brief Count the language packs the mods that are on bring, one to a language, for General's Language.
     * @return How many.
     */
    virtual int language_pack_count() const = 0;

    /**
     * @brief Name one of the language packs, as its mod names its language.
     * @param index Which.
     * @return Its language's name, in that language, like "Português (Brasil)".
     */
    virtual std::string language_pack_name(int index) const = 0;

    /**
     * @brief Say which language pack the player chose, when one in that language is there.
     * @return Its index, or -1 for none.
     */
    virtual int language_pack_chosen() const = 0;

    /**
     * @brief Choose a language pack for the game's text, from the next room or menu; the choice is saved with the
     *        player's preferences.
     * @param index Which, or -1 for none.
     */
    virtual void choose_language_pack(int index) = 0;

    /**
     * @brief Count the mods that are on and asked for a switch here, in F1's
     *        Mods page.
     * @return How many.
     */
    virtual int mod_toggle_count() const = 0;

    /**
     * @brief A toggleable mod's id, to put its options under it.
     * @param index Which one.
     * @return The id.
     */
    virtual std::string mod_toggle_id(int index) const = 0;

    /**
     * @brief A toggleable mod's name.
     * @param index Which one.
     * @return The name.
     */
    virtual std::string mod_toggle_name(int index) const = 0;

    /**
     * @brief What a toggleable mod does.
     * @param index Which one.
     * @return Its description, or empty for none.
     */
    virtual std::string mod_toggle_description(int index) const = 0;

    /**
     * @brief Check whether a toggleable mod is on.
     * @param index Which one.
     * @return True when it is.
     */
    virtual bool mod_toggle_on(int index) const = 0;

    /**
     * @brief Turn a toggleable mod on or off, until the game closes.
     * @param index Which one.
     * @param value True for on.
     */
    virtual void set_mod_toggle(int index, bool value) = 0;

    /**
     * @brief Count the options of the mods that loaded, for F1's Mods page.
     * @return How many.
     */
    virtual int mod_option_count() const = 0;

    /**
     * @brief Read one of the mods' options, as F1 shows it.
     * @param index Which one.
     * @return It.
     */
    virtual ModOptionView mod_option(int index) const = 0;

    /**
     * @brief Put one of the mods' options on a choice. The player's choice is
     *        saved with their preferences.
     * @param index Which one.
     * @param choice The choice, from 0.
     */
    virtual void choose_mod_option(int index, int choice) = 0;

    /**
     * @brief Read the seed of the game being played, when a mod asks for one.
     * @param seed Set to it, as text.
     * @return True when there's one to show.
     */
    virtual bool game_seed(std::string& seed) const = 0;

    /**
     * @brief Close the menu and carry on playing.
     */
    virtual void resume() = 0;

    /**
     * @brief Ask the player to confirm quitting.
     */
    virtual void request_quit() = 0;

    /**
     * @brief Check whether the quit confirmation is showing.
     * @return True when it is.
     */
    virtual bool confirming_quit() const = 0;

    /**
     * @brief Quit the game, as the player confirmed.
     * @return True when it's quitting; false when something stopped it, which
     *        quit_error says.
     */
    virtual bool confirm_quit() = 0;

    /**
     * @brief Close the quit confirmation without quitting.
     */
    virtual void cancel_quit() = 0;

    /**
     * @brief Say what stopped the last quit.
     * @return The message, or empty when nothing did.
     */
    virtual std::string quit_error() const = 0;

    /**
     * @brief Name the key or controller button bound to a game button.
     * @param port The player, 0 or 1.
     * @param button The game button's index.
     * @param pad True for the controller binding, false for the keyboard's.
     * @return The key's or button's name, or "Unbound".
     */
    virtual std::string binding_name(int port, int button, bool pad) const = 0;

    /**
     * @brief Start waiting for the key or button to bind to a game button.
     * @param port The player, 0 or 1.
     * @param button The game button's index.
     * @param pad True to bind a controller button, false a key.
     */
    virtual void begin_binding(int port, int button, bool pad) = 0;

    /**
     * @brief Check whether the menu is waiting for a key or button to bind.
     * @return True while it is.
     */
    virtual bool binding_active() const = 0;

    /**
     * @brief Say which player the binding being made is for.
     * @return 0 or 1.
     */
    virtual int binding_port() const = 0;

    /**
     * @brief Say which game button the binding being made is for.
     * @return Its index.
     */
    virtual int binding_button() const = 0;

    /**
     * @brief Say whether the binding being made is for the controller.
     * @return True for the controller, false for the keyboard.
     */
    virtual bool binding_pad() const = 0;

    /**
     * @brief Put a player's bindings back to the defaults.
     * @param port The player, 0 or 1.
     */
    virtual void restore_bindings(int port) = 0;

    /**
     * @brief Say what happened with the last binding, like a key that's already
     *        used.
     * @return The message, or empty.
     */
    virtual std::string binding_message() const = 0;

    /**
     * @brief Name the controller a player is using.
     * @param port The player, 0 or 1.
     * @return Its name, or empty when there's none.
     */
    virtual std::string gamepad_name(int port) const = 0;
};

enum class MenuInput
{
    Up,
    Down,
    Left,
    Right,
    Select,
    Back,
};

enum class MenuDevice
{
    Keyboard,
    Gamepad,
};

enum class MenuCategory
{
    Resume,
    Display,
    Audio,
    Controls,
    General,
    Remaster,
    Mods,
    Quit,
};

struct MenuRow
{
    enum class Kind
    {
        Choice,
        Switch,
        Meter,
        Action,
        Binding,
    };

    Kind kind = Kind::Action;
    std::string label;
    std::string description;
    std::string value;
    std::string pad_value;
    bool on = false;
    int mod_toggle = -1;
    int mod_option = -1;
    int remaster_switch = -1;
    bool child = false;
    int percent = 0;
    bool dimmed = false;
    bool listening_key = false;
    bool listening_pad = false;
};

struct MenuHint
{
    enum class Control
    {
        Move,
        Change,
        Select,
        Back,
        Choose,
        Cancel,
        Clear,
        None,
    };

    Control control = Control::None;
    std::string text;
};

class MenuModel
{
  public:
    static constexpr int binding_count = 16;

    static constexpr int binding_columns = 2;

    /**
     * @brief Start on Display, with the focus on the categories.
     * @param backend What the menu reads and changes; must outlive the model.
     */
    explicit MenuModel(MenuBackend& backend);

    /**
     * @brief The menu just opened: the focus goes back to the categories, on
     *        the last category used.
     */
    void opened();

    /**
     * @brief Act on one input.
     * @param input What was pressed.
     * @param device Where it came from.
     */
    void handle(MenuInput input, MenuDevice device);

    /**
     * @brief Point at a category or row, as a mouse does, without acting on it.
     * @param category The category.
     * @param row A row in it, or -1 for the category itself.
     */
    void point(MenuCategory category, int row);

    /**
     * @brief Set a volume row straight to a level, as a click on its bar does,
     *        and point at it.
     * @param row A Meter row of the category shown.
     * @param percent 0 to 100; outside that it's clamped.
     */
    void set_meter(int row, int percent);

    /** The categories, in order. */
    static const std::vector<MenuCategory>& categories();

    /**
     * @brief Name a category, in the menu's language.
     * @param category The category.
     * @return Its name.
     */
    static const char* category_name(MenuCategory category);

    /** The category shown on the right. */
    MenuCategory category() const;

    /** Whether the focus is on the rows rather than the categories. */
    bool in_rows() const;

    /** The selected row, when in_rows(). */
    int row() const;

    /** The rows of the category shown, as they are now. */
    std::vector<MenuRow> rows() const;

    /** On the Controls page: whose bindings are shown, 0 or 1. */
    int player() const;

    /** Whether the quit question is showing, and which answer is selected (false: keep playing). */
    bool confirming_quit() const;

    /**
     * @brief Check whether the cursor is on Quit in the category list.
     * @return True when it is.
     */
    bool quit_selected() const;

    /** The device the last input came from. */
    MenuDevice device() const;

    /** The hints for what the player can do now. */
    std::vector<MenuHint> hints() const;

    /** Something to tell the player now (a display, rebind or quit error), or empty. */
    std::string message() const;

  private:
    /**
     * @brief Move up or down: through the categories, the rows, or the controls
     *        grid a column's height at a time.
     * @param step -1 for up, 1 for down.
     */
    void move_vertical(int step);

    /**
     * @brief Move left or right: into a category's rows, back out to the
     *        categories, or across the controls grid.
     * @param step -1 for left, 1 for right.
     */
    void move_horizontal(int step);

    /**
     * @brief Act on what's selected, as Cross or Enter does: resume, ask to
     *        quit, open a category, or change or start binding the row.
     */
    void select();
    void back();

    /**
     * @brief Change a row's setting by one step and pass it to the backend.
     * @param row The row.
     * @param step -1 or 1; a switch toggles either way.
     */
    void change(const MenuRow& row, int step);

    /**
     * @brief Add the Display rows.
     * @param rows Where they go.
     */
    void add_display_rows(std::vector<MenuRow>& rows) const;

    /**
     * @brief Add the Audio rows: each volume and its mute.
     * @param rows Where they go.
     */
    void add_audio_rows(std::vector<MenuRow>& rows) const;

    /**
     * @brief Add the Remaster rows, as Mods lays a mod out: the switch that
     *        turns all of it on or off, each part's switch under it while it's
     *        on, the arranged soundtrack under Music while it's on, and a row
     *        to put them back. Without the Remaster, a line saying how to link
     *        it. Its text is a choice of General's Language.
     * @param rows Where they go.
     */
    void add_remaster_rows(std::vector<MenuRow>& rows) const;

    /**
     * @brief Change one of the Remaster rows' settings.
     * @param row The row.
     * @param step -1 or 1; a switch toggles either way.
     */
    void change_remaster(const MenuRow& row, int step);

    /** @brief Turn all of the Remaster's switches back on, with the original recordings, leaving the language as it is. */
    void restore_remaster();

    /**
     * @brief Check whether Language offers the Remaster's languages: it's linked and on, and this game can show its text.
     * @return True when it does.
     */
    bool remaster_languages_offered() const;

    /**
     * @brief Name the languages General's Language offers: the PS1's own text, the Remaster's languages when it offers
     *        them, then each language pack the mods that are on bring, named in its own language.
     * @return Their names, in the menu's language for all but the packs'.
     */
    std::vector<std::string> language_choices() const;

    /**
     * @brief Say which of language_choices() the game's text is in.
     * @return Its index: a pack's when one is chosen and offered, else the Remaster's language when its text is on and
     *         offered, else 0 for the PS1's.
     */
    int language_chosen() const;

    /**
     * @brief Put the game's text in one of language_choices(): a pack's turns the Remaster's text off, so the PS1's is
     *        what's left if the pack's mod is turned off. The PS1's, while the Remaster's languages aren't offered,
     *        leaves its text switch as it is, for when they are again.
     * @param index Which.
     */
    void choose_language(int index);

    /**
     * @brief Add the Controls rows for the player chosen: their pad, and a row
     *        for each button's key and pad binding.
     * @param rows Where they go.
     */
    void add_control_rows(std::vector<MenuRow>& rows) const;

    /**
     * @brief Add the Mods rows: a switch for each mod that's on and asked for
     *        one, each with its options under it while it's turned on, then the
     *        options of mods without a switch, or a line saying how to get one
     *        there when there's nothing.
     * @param rows Where they go.
     */
    void add_mod_rows(std::vector<MenuRow>& rows) const;

    /**
     * @brief Add the row for one of the mods' options: its name, the choice
     *        it's on, and what both do. Under its mod's switch it's drawn as
     *        part of it; otherwise its name starts with the mod's.
     * @param rows Where it goes.
     * @param index The option.
     * @param under_switch True when it goes right under its mod's switch.
     */
    void add_mod_option_row(std::vector<MenuRow>& rows, int index, bool under_switch) const;

    /**
     * @brief Change one of the Display rows' settings.
     * @param row The row.
     * @param step -1 or 1.
     */
    void change_display(const MenuRow& row, int step);

    /**
     * @brief Change one of the Audio rows' settings.
     * @param row The row.
     * @param step -1 or 1.
     */
    void change_audio(const MenuRow& row, int step);

    /**
     * @brief Count the selected category's rows.
     * @return The count.
     */
    int row_count() const;

    MenuBackend& backend_;
    int category_ = 1;
    bool in_rows_ = false;
    int row_ = 0;
    int player_ = 0;
    bool quit_selected_ = false;
    MenuDevice device_ = MenuDevice::Keyboard;
};

}

#endif
