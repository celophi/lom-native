#include "menu_backend.h"

#include "../settings/service.h"
#include "lom_native_mod_options.h"
#include "lom_native_mod_seed.h"
#include "lom_native_mod_toggles.h"
#include "lom_native_controls.h"
#include "lom_native_display.h"
#include "lom_native_menu.h"
#include "lom_native_host_audio.h"
#include "lom_native_remaster.h"
#include "lom_native_text_pack.h"
#include "lom_native_widescreen.h"
#include "menu_glyphs.h"
#include "menu_runtime.h"
#include "menu_text.h"

#include <cstring>
#include <string>

namespace lom::settings
{
namespace
{
LOM_MENU_TEXT(unbound_text, "Unbound");
}

DisplaySettings GameBackend::display() const
{
    return DisplaySettings{lom_native_display_filter(), lom_native_display_resolution(), lom_native_display_fullscreen(), lom_native_widescreen_enabled() != 0};
}

void GameBackend::set_display(const DisplaySettings& value)
{
    lom_native_display_set(value.filter, value.resolution, value.fullscreen);
    lom_native_widescreen_set_enabled(value.widescreen);
}

std::string GameBackend::display_error() const
{
    return lom_native_display_error();
}

AudioLevel GameBackend::audio() const
{
    return AudioLevel{lom_native_audio_volume(), lom_native_audio_muted()};
}

void GameBackend::set_audio(const AudioLevel& value)
{
    lom_native_audio_set(value.volume, value.muted);
}

AudioLevel GameBackend::category_audio(int category) const
{
    return AudioLevel{lom_native_audio_category_volume(category), lom_native_audio_category_muted(category)};
}

void GameBackend::set_category_audio(int category, const AudioLevel& value)
{
    lom_native_audio_category_set(category, value.volume, value.muted);
}

bool GameBackend::pause_unfocused() const
{
    return settings().values().pause_unfocused;
}

void GameBackend::set_pause_unfocused(bool value)
{
    menu_runtime().set_pause_unfocused(value);
}

bool GameBackend::remaster_found() const
{
    return lom_native_remaster_found() != 0;
}

bool GameBackend::remaster_switch_available(int which) const
{
    switch (which)
    {
    case LOM_REMASTER_SWITCH_BACKGROUNDS:
        return lom_native_remaster_hd_supported() != 0;

    case LOM_REMASTER_SWITCH_FACES:
    case LOM_REMASTER_SWITCH_ENCYCLOPEDIA:
    case LOM_REMASTER_SWITCH_TITLE:
    case LOM_REMASTER_SWITCH_HERO_SELECT:
    case LOM_REMASTER_SWITCH_DIALOG:
    case LOM_REMASTER_SWITCH_SHOP:
    case LOM_REMASTER_SWITCH_NAME_ENTRY:
    case LOM_REMASTER_SWITCH_WORLD_SELECT:
    case LOM_REMASTER_SWITCH_WORLD_MAP:
        return lom_native_remaster_hd_ui_supported() != 0;

    case LOM_REMASTER_SWITCH_MOVIES:
        return lom_native_remaster_hd_movies_supported() != 0;

    case LOM_REMASTER_SWITCH_TEXT:
        return lom_native_remaster_text_supported() != 0;

    default:
        return true;
    }
}

bool GameBackend::remaster_switch(int which) const
{
    return lom_native_remaster_switch(which) != 0;
}

void GameBackend::set_remaster_switch(int which, bool value)
{
    lom_native_remaster_set_switch(which, value);
}

int GameBackend::text_language() const
{
    return lom_native_remaster_text_language();
}

int GameBackend::mod_toggle_count() const
{
    return lom_native_mod_toggles_count();
}

std::string GameBackend::mod_toggle_id(int index) const
{
    const char* id = lom_native_mod_toggles_id(index);
    return id ? id : "";
}

std::string GameBackend::mod_toggle_name(int index) const
{
    const char* name = lom_native_mod_toggles_name(index);
    return name ? name : "";
}

std::string GameBackend::mod_toggle_description(int index) const
{
    const char* description = lom_native_mod_toggles_description(index);
    return description ? description : "";
}

bool GameBackend::mod_toggle_on(int index) const
{
    return lom_native_mod_toggles_wanted(index) != 0;
}

void GameBackend::set_mod_toggle(int index, bool value)
{
    lom_native_mod_toggles_set(index, value);
}

int GameBackend::mod_option_count() const
{
    return lom_native_mod_options_count();
}

ModOptionView GameBackend::mod_option(int index) const
{
    auto text = [](const char* value) { return std::string(value ? value : ""); };
    ModOptionView view;
    view.mod = text(lom_native_mod_options_mod(index));
    view.mod_name = text(lom_native_mod_options_mod_name(index));
    view.name = text(lom_native_mod_options_name(index));
    view.description = text(lom_native_mod_options_description(index));
    view.chosen = lom_native_mod_options_chosen(index);
    view.choices = lom_native_mod_options_choice_count(index);
    view.choice = text(lom_native_mod_options_choice_name(index, view.chosen));
    view.choice_description = text(lom_native_mod_options_choice_description(index, view.chosen));
    view.per_game = lom_native_mod_options_per_game(index) != 0;
    const int game_choice = lom_native_mod_options_game_choice(index);

    if (game_choice >= 0)
    {
        view.game_choice = text(lom_native_mod_options_choice_name(index, game_choice));
    }

    return view;
}

void GameBackend::choose_mod_option(int index, int choice)
{
    lom_native_mod_options_choose(index, choice);
}

bool GameBackend::game_seed(std::string& seed) const
{
    uint32_t value = 0;

    if (!lom_native_mod_seed_wanted() || !lom_native_mod_seed_current(&value))
    {
        return false;
    }

    seed = std::to_string(value);
    return true;
}

void GameBackend::set_text_language(int value)
{
    lom_native_remaster_set_text_language(value);
}

int GameBackend::language_pack_count() const
{
    return static_cast<int>(lom_native_text_pack_count());
}

std::string GameBackend::language_pack_name(int index) const
{
    const LomTextPack* pack = index >= 0 ? lom_native_text_pack_at(static_cast<std::size_t>(index)) : nullptr;
    return pack ? pack->name : "";
}

int GameBackend::language_pack_chosen() const
{
    for (std::size_t i = 0; i < lom_native_text_pack_count(); ++i)
    {
        if (std::strcmp(lom_native_text_pack_at(i)->language, lom_native_text_pack_chosen()) == 0)
        {
            return static_cast<int>(i);
        }
    }

    return -1;
}

void GameBackend::choose_language_pack(int index)
{
    const LomTextPack* pack = index >= 0 ? lom_native_text_pack_at(static_cast<std::size_t>(index)) : nullptr;
    lom_native_text_pack_choose(pack ? pack->language : nullptr);
}

void GameBackend::resume()
{
    menu_runtime().set_open(false);
}

void GameBackend::request_quit()
{
    menu_runtime().request_quit();
}

bool GameBackend::confirming_quit() const
{
    return menu_runtime().confirming_quit();
}

bool GameBackend::confirm_quit()
{
    return menu_runtime().confirm_quit();
}

void GameBackend::cancel_quit()
{
    menu_runtime().cancel_quit();
}

std::string GameBackend::quit_error() const
{
    return menu_runtime().quit_error();
}

std::string GameBackend::binding_name(int port, int button, bool pad) const
{
    const auto& bindings = menu_runtime().controls().bindings();
    const int value = (pad ? bindings.pads : bindings.keys)[port][button];

    if (!pad)
    {
        return value != SDL_SCANCODE_UNKNOWN ? SDL_GetScancodeName(static_cast<SDL_Scancode>(value)) : static_cast<const char*>(unbound_text);
    }

    SDL_JoystickID id = lom_native_psyz_pad_device_id(port);
    return pad_binding_name(id ? SDL_GetGamepadTypeForID(id) : SDL_GAMEPAD_TYPE_UNKNOWN, value);
}

void GameBackend::begin_binding(int port, int button, bool pad)
{
    menu_runtime().controls().begin(port, button, pad);
}

bool GameBackend::binding_active() const
{
    return menu_runtime().controls().capture().active();
}

int GameBackend::binding_port() const
{
    return menu_runtime().controls().capture().port;
}

int GameBackend::binding_button() const
{
    return menu_runtime().controls().capture().button;
}

bool GameBackend::binding_pad() const
{
    return menu_runtime().controls().capture().pad;
}

void GameBackend::restore_bindings(int port)
{
    menu_runtime().controls().restore(port);
}

std::string GameBackend::binding_message() const
{
    return menu_runtime().controls().message();
}

bool GameBackend::circle_confirms() const
{
    return lom_native_menu_circle_confirms();
}

std::string GameBackend::gamepad_name(int port) const
{
    SDL_JoystickID id = lom_native_psyz_pad_device_id(port);
    SDL_Gamepad* pad = id ? SDL_GetGamepadFromID(id) : nullptr;
    const char* name = pad ? SDL_GetGamepadName(pad) : nullptr;
    return name ? name : "";
}

}
