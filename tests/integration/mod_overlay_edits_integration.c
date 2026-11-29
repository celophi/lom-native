#include "lom_native_cd.h"
#include "lom_native_mods.h"
#include "lom_native_ps1_memory.h"
#include "lom_native_unit_decode.h"

#include "common/memory_map.h"
#include "main/cd_resources.h"
#include "main/cdrom.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../support/platform/lom_test_posix.h"

#define OVERLAY_WINDOW ((u8*)OVERLAY_LOAD_BASE_ADDRESS)
#define LAND_ESSENCES 12

/**
 * @brief Read a global of a unit the way the PS1 would have it, after the port decoded the unit's file into it.
 * @param unit The unit.
 * @param name The global.
 * @param out Gets its first bytes.
 * @param size How many.
 * @return 0, or -1 when the unit has no such global or it's smaller.
 */
static int global_bytes(const LomUnit* unit, const char* name, unsigned char* out, size_t size)
{
    for (size_t i = 0; i < unit->global_count; i++)
    {
        const LomUnitGlobal* global = &unit->globals[i];

        if (strcmp(global->name, name) != 0 || global->size < size)
        {
            continue;
        }

        if (global->encode)
        {
            unsigned char* bytes = calloc(1, global->size);

            if (!bytes)
            {
                return -1;
            }

            global->encode(bytes);
            memcpy(out, bytes, size);
            free(bytes);
        }
        else
        {
            memcpy(out, global->host, size);
        }

        return 0;
    }

    fprintf(stderr, "%s has no %s\n", unit->name, name);
    return -1;
}

/**
 * @brief Stream WMAP and FIELD in the way the game does, and read the first land's essences and flags and the first
 *        two monster levels the port decoded from them.
 * @param land Gets the first land's 12 bytes.
 * @param levels Gets the first two monster levels.
 * @return 0, or -1 when an overlay didn't stream or decode.
 */
static int stream(unsigned char land[LAND_ESSENCES], unsigned char levels[2])
{
    if (cdrom_stream(CD_RES_WMAP_BIN, OVERLAY_WINDOW) <= 0 || global_bytes(&lom_unit_wmap, "g_wmap_land_attributes", land, LAND_ESSENCES))
    {
        return -1;
    }

    if (cdrom_stream(CD_RES_FIELD_BIN, OVERLAY_WINDOW) <= 0 || global_bytes(&lom_unit_field, "g_field_monster_level_by_rank", levels, 2))
    {
        return -1;
    }

    return 0;
}

/**
 * @brief Check a mod's edits to overlay tables, planned from lom.overlay's offsets, reach what the port decodes from
 *        WMAP and FIELD as they stream, and only once a game has started.
 * @param argc 3.
 * @param argv The disc, and the folder of the overlay-edits test mods.
 * @return 0, 1 when an edit didn't arrive, or 2 when the test couldn't run.
 */
int main(int argc, char** argv)
{
    unsigned char land[LAND_ESSENCES];
    unsigned char before_land[LAND_ESSENCES];
    unsigned char levels[2];
    unsigned char before_levels[2];

    if (argc != 3 || lom_native_map_ps1_ram() || lom_native_cd_set_disc_root(argv[1]) || setenv("LOM_MODS_DIR", argv[2], 1))
    {
        return 2;
    }

    cdrom_init();

    if (lom_native_mods_start("SLUS-01013") != 1 || stream(before_land, before_levels))
    {
        fprintf(stderr, "the mod or the overlays didn't load\n");
        return 2;
    }

    lom_native_mods_game_start(1, 0);

    if (!lom_native_mods_running(0) || stream(land, levels))
    {
        fprintf(stderr, "the mod stopped, or the overlays didn't load\n");
        return 2;
    }

    const uint32_t flags = (uint32_t)land[8] | (uint32_t)land[9] << 8 | (uint32_t)land[10] << 16 | (uint32_t)land[11] << 24;
    int failed = 0;

    if (levels[0] != 77 || levels[1] != before_levels[1])
    {
        fprintf(stderr, "monster levels: %u %u, expected 77 %u\n", levels[0], levels[1], before_levels[1]);
        failed = 1;
    }

    if (land[2] != 9 || land[1] != before_land[1] || flags != 0x12345678u)
    {
        fprintf(stderr, "first land: essence 2 is %u, essence 1 is %u (was %u), flags %08X\n", land[2], land[1], before_land[1], flags);
        failed = 1;
    }

    if (before_levels[0] == 77 || before_land[2] == 9)
    {
        fprintf(stderr, "the disc already had what the mod sets, so this proves nothing\n");
        failed = 1;
    }

    lom_native_mods_stop();
    printf("Overlay edits %s: monster level 0 %u -> %u, first land essence 2 %u -> %u, flags -> %08X\n", failed ? "failed" : "passed",
           before_levels[0], levels[0], before_land[2], land[2], flags);
    return failed;
}
