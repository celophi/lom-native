#include "lom_native_diagnostics.h"
#include "lom_native_cd.h"
#include "lom_native_game.h"
#include "lom_native_mods.h"
#include "lom_native_env.h"
#include "lom_native_session.h"

#include <stdio.h>
#include <string.h>
#ifdef LOM_NATIVE_MENU
#include "lom_native_menu.h"
#include "lom_native_portable.h"
#include "lom_native_remaster.h"
#endif

static const int maximum_argument_count = 2;

static const int usage_exit_code = 2;

static const int unsupported_exit_code = 3;

static const int graphics_unavailable_exit_code = 4;

static const char usage_message[] =
    "usage: %s [extracted-disc-root]\n       %s --export-text mod-folder [extracted-disc-root]\n       %s --check-text mod-folder [extracted-disc-root]\n";

static const char export_text_option[] = "--export-text";

static const char check_text_option[] = "--check-text";

static const char quit_reason[] = "quit";

static const char unsupported_reason[] = "unsupported-state";

static const char error_reason[] = "error";

static const char graphics_unavailable_reason[] = "graphics-unavailable";

#ifdef LOM_NATIVE_MENU
static const char preferences_name[] = "preferences.ini";
#endif

/**
 * @brief Use the extracted-disc root a text command was given, or LOM_DISC_PATH's.
 * @param argc Process argument count.
 * @param argv The option, the mod's folder, and optionally the extracted-disc root.
 * @return 0, the usage exit code when the arguments aren't right, or 1 when the root isn't a disc.
 */
static int text_command_disc(int argc, char** argv)
{
    if (argc < 3 || argc > 4)
    {
        fprintf(stderr, usage_message, argv[0], argv[0], argv[0]);
        return usage_exit_code;
    }

    const char* disc_root = argc == 4 ? argv[3] : lom_native_env_value(LOM_ENV_DISC_PATH);

    if (disc_root && lom_native_cd_set_disc_root(disc_root) != 0)
    {
        fprintf(stderr, "[lom-native] Invalid extracted-disc root: %s\n", disc_root);
        return 1;
    }

    return 0;
}

/**
 * @brief Write the disc's own text as a language pack mod, for lom --export-text, without starting the game.
 * @param argc Process argument count.
 * @param argv The option, the mod's folder, and optionally the extracted-disc root.
 * @return 0 when it was written, 1 when it couldn't be, or the usage exit code.
 */
static int export_text(int argc, char** argv)
{
    const int disc = text_command_disc(argc, argv);

    if (disc != 0)
    {
        return disc;
    }

    return lom_native_mods_export_text(argv[2]) == 0 ? 0 : 1;
}

/**
 * @brief Check a language pack mod against the disc, for lom --check-text, without starting the game.
 * @param argc Process argument count.
 * @param argv The option, the mod's folder, and optionally the extracted-disc root.
 * @return 0 when every string goes in, 1 when some don't or the pack can't be checked, or the usage exit code.
 */
static int check_text(int argc, char** argv)
{
    const int disc = text_command_disc(argc, argv);

    if (disc != 0)
    {
        return disc;
    }

    return lom_native_mods_check_text(argv[2]) == 0 ? 0 : 1;
}

/**
 * @brief Run the currently ported portion of LoM's resident game-state loop.
 * @param argc Process argument count.
 * @param argv Optional extracted-disc root in argv[1].
 * @return Zero after a native window-close request, otherwise nonzero on an unsupported/error state.
 */
int main(int argc, char** argv)
{
    LomNativeGameStatus status;
    const char* disc_root;

    if (argc > 1 && strcmp(argv[1], export_text_option) == 0)
    {
        return export_text(argc, argv);
    }

    if (argc > 1 && strcmp(argv[1], check_text_option) == 0)
    {
        return check_text(argc, argv);
    }

    if (argc > maximum_argument_count)
    {
        fprintf(stderr, usage_message, argv[0], argv[0], argv[0]);
        return usage_exit_code;
    }

    lom_native_diagnostics_start();
    const char* settings_path = NULL;

#ifdef LOM_NATIVE_MENU
    const char* portable = lom_native_portable_folder();
    char preferences[4200];

    if (portable)
    {
        snprintf(preferences, sizeof(preferences), "%s/%s", portable, preferences_name);
    }

    lom_native_menu_enable(portable ? preferences : NULL);
    lom_native_menu_set_circle_confirms(lom_native_game_circle_confirms() != 0);
    settings_path = lom_native_menu_settings_path();
#endif
    disc_root = argc == maximum_argument_count ? argv[1] : NULL;
    lom_native_mods_start(LOM_NATIVE_DISC_SERIAL);
    lom_native_remaster_initialize();
    lom_native_session_record_start(disc_root);
    lom_native_diagnostics_describe_system(disc_root, settings_path);
    status = lom_native_game_initialize(disc_root);

    if (status == LOM_NATIVE_GAME_RUNNING)
    {
#ifdef LOM_NATIVE_MENU
        lom_native_diagnostics_describe_platform(lom_native_menu_gpu_device());
#else
        lom_native_diagnostics_describe_platform(NULL);
#endif
    }

    while (status == LOM_NATIVE_GAME_RUNNING)
    {
        status = lom_native_game_step();
    }

    lom_native_game_shutdown();
    switch (status)
    {
    case LOM_NATIVE_GAME_QUIT:
        lom_native_session_finish(quit_reason);
        return 0;
    case LOM_NATIVE_GAME_UNSUPPORTED_STATE:
        lom_native_session_finish(unsupported_reason);
        return unsupported_exit_code;
    case LOM_NATIVE_GAME_GRAPHICS_UNAVAILABLE:
        lom_native_session_finish(graphics_unavailable_reason);
        return graphics_unavailable_exit_code;
    default:
        lom_native_session_finish(error_reason);
        return 1;
    }
}
