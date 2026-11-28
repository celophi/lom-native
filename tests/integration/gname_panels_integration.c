#include "lom_native_cd.h"
#include "lom_native_resident.h"
#include "lom_native_unit_decode.h"

#include "common/memory_map.h"
#include "main/cd_resources.h"
#include "main/cdrom.h"

#include <stdint.h>
#include <stdio.h>

#define STANDARD_PANELS 3

extern uint32_t g_panel_char_offsets[];
extern int32_t g_kanji_cat_names_offset;

/**
 * @brief Load name entry from the disc and check every one of its standard letter panels ends where the next record
 *        starts. The last one's end is the word after the PS1's three starts, which is also where the kanji
 *        categories' names start, so a panel that ended at 0 would run its letter loop forever.
 * @param argc The argument count.
 * @param argv The arguments: the extracted disc's root.
 * @return 0 when every panel has an end past its start.
 */
int main(int argc, char** argv)
{
    if (argc != 2)
    {
        printf("usage: %s <extracted-disc-root>\n", argv[0]);
        return 2;
    }

    if (lom_native_cd_set_disc_root(argv[1]) != 0)
    {
        printf("Invalid extracted-disc root: %s\n", argv[1]);
        return 3;
    }

    cdrom_init();

    if (lom_native_load_resident(argv[1]) != 0)
    {
        return 4;
    }

    unsigned char* window = (unsigned char*)MEMORY_MAP_RAM(lom_unit_gname.vram);
    const s32 size = cdrom_stream(CD_RES_GNAME_BIN, window);

    if (size != (s32)lom_unit_gname.image_size)
    {
        printf("GNAME.BIN is %d bytes; this build expects %u.\n", size, lom_unit_gname.image_size);
        return 5;
    }

    lom_unit_load(&lom_unit_gname, window, window);
    int failures = 0;

    for (int panel = 0; panel < STANDARD_PANELS; ++panel)
    {
        const uint32_t start = g_panel_char_offsets[panel], end = g_panel_char_offsets[panel + 1];
        printf("panel %d: records %u to %u\n", panel, start, end);

        if (end <= start)
        {
            printf("  ends at or before its start\n");
            ++failures;
        }
    }

    if ((int32_t)g_panel_char_offsets[STANDARD_PANELS] != g_kanji_cat_names_offset)
    {
        printf("the last panel ends at %u, not where the kanji categories' names start (%d)\n", g_panel_char_offsets[STANDARD_PANELS],
               g_kanji_cat_names_offset);
        ++failures;
    }

    printf("gname-panels: %s\n", failures ? "FAILED" : "every panel ends past its start");
    return failures ? 1 : 0;
}
