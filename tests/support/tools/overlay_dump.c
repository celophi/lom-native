#include "game_text.h"
#include "overlay_tables.h"
#include "scene_resources.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    uint8_t* data;
    size_t size;
} File;

/**
 * @brief Read a whole file.
 * @param path The file.
 * @param file Gets its bytes, to free.
 * @return 1, or 0 if it couldn't be read.
 */
static int read_file(const char* path, File* file)
{
    FILE* stream = fopen(path, "rb");

    if (!stream)
    {
        fprintf(stderr, "%s: can't open\n", path);
        return 0;
    }

    fseek(stream, 0, SEEK_END);
    const long size = ftell(stream);
    fseek(stream, 0, SEEK_SET);
    file->data = malloc(size > 0 ? (size_t)size : 1);
    file->size = size > 0 ? (size_t)size : 0;

    if (!file->data || fread(file->data, 1, file->size, stream) != file->size)
    {
        fprintf(stderr, "%s: can't read\n", path);
        fclose(stream);
        free(file->data);
        return 0;
    }

    fclose(stream);
    return 1;
}

/**
 * @brief Print a string as a JSON string, escaping what JSON needs escaped. UTF-8 passes through.
 * @param text The string, or NULL for JSON's null.
 */
static void print_string(const char* text)
{
    if (!text)
    {
        fputs("null", stdout);
        return;
    }

    putchar('"');

    for (const unsigned char* c = (const unsigned char*)text; *c; ++c)
    {
        if (*c == '"' || *c == '\\')
        {
            printf("\\%c", *c);
        }
        else if (*c < 0x20)
        {
            printf("\\u%04x", *c);
        }
        else
        {
            putchar(*c);
        }
    }

    putchar('"');
}

/**
 * @brief Print a string of the game's text, decoded to UTF-8.
 * @param bytes The text.
 * @param size How many bytes it can take.
 * @param game The game.
 * @param chart CLOAD's chart, or NULL.
 */
static void print_text(const uint8_t* bytes, size_t size, int game, const LomTextChart* chart)
{
    char* text = lom_text_decode(bytes, size, game, chart);
    print_string(text);
    free(text);
}

/**
 * @brief Print each overlay table as [name, offset, entries], each entry its fields' values in order.
 * @param game The game.
 * @param field FIELD, unpacked.
 * @param wmap WMAP, unpacked.
 */
static void print_tables(int game, const File* field, const File* wmap)
{
    printf("\"tables\":[");

    for (uint32_t i = 0; i < lom_overlay_table_count(); ++i)
    {
        const LomOverlayTable* table = lom_overlay_table_at(i);
        const File* file = strstr(table->path, "WMAP") ? wmap : field;
        const uint32_t offset = table->offset[game];
        printf("%s[", i ? "," : "");
        print_string(table->name);
        printf(",%u,[", offset);

        for (uint32_t entry = 0; offset + (uint64_t)(entry + 1) * table->entry_size <= file->size && entry < table->count; ++entry)
        {
            const uint8_t* bytes = file->data + offset + entry * table->entry_size;
            int first = 1;
            printf("%s[", entry ? "," : "");

            for (uint32_t f = 0; f < table->field_count; ++f)
            {
                const LomOverlayField* field_spec = &table->fields[f];

                for (uint32_t j = 0; j < field_spec->count; ++j)
                {
                    printf("%s%u", first ? "" : ",", lom_overlay_value(bytes + field_spec->offset + j * lom_overlay_field_size(field_spec->type), field_spec->type));
                    first = 0;
                }
            }

            printf("]");
        }

        printf("]]");
    }

    printf("]");
}

/**
 * @brief Print the items as [name, kind, offset, size, spare], or the error reading their names stopped at.
 * @param game The game.
 * @param field FIELD, unpacked.
 * @param chart CLOAD's chart, or NULL.
 */
static void print_items(int game, const File* field, const LomTextChart* chart)
{
    const LomItemNamesPlace* place = lom_item_names_place();
    LomTextSpan* spans = malloc(place->count * sizeof(LomTextSpan));
    const char* error = spans ? lom_text_table_read(field->data, field->size, place->offset[game], game, place->count, spans) : "out of memory";

    printf(",\"items_error\":");
    print_string(error);
    printf(",\"items\":[");

    for (uint32_t id = 0; !error && id < place->count; ++id)
    {
        printf("%s[", id ? "," : "");
        print_text(field->data + spans[id].offset, spans[id].size, game, chart);
        printf(",");
        print_string(lom_item_kind(id));
        printf(",%u,%u,%s]", spans[id].offset, spans[id].size, lom_item_spare(id) ? "true" : "false");
    }

    printf("]");
    free(spans);
}

/**
 * @brief Print the lands as [artifact, help, artifact offset, artifact size, help offset, help size, spare], or the
 *        error reading MENU's text stopped at.
 * @param game The game.
 * @param menu MENU, unpacked.
 * @param chart CLOAD's chart, or NULL.
 */
static void print_lands(int game, const File* menu, const LomTextChart* chart)
{
    const LomLandsPlace* place = lom_lands_place();
    LomTextSpan* names = malloc(place->count * sizeof(LomTextSpan));
    LomTextSpan* help = malloc(place->count * sizeof(LomTextSpan));
    uint32_t names_at = 0;
    uint32_t help_at = 0;
    const char* error = names && help ? NULL : "out of memory";

    if (!error)
    {
        error = lom_text_resource_table(menu->data, menu->size, place->offset[game], place->table_count, place->artifact_names, &names_at);
    }

    if (!error)
    {
        error = lom_text_resource_table(menu->data, menu->size, place->offset[game], place->table_count, place->artifact_help, &help_at);
    }

    if (!error)
    {
        error = lom_text_table_read(menu->data, menu->size, names_at, game, place->count, names);
    }

    if (!error)
    {
        error = lom_text_table_read(menu->data, menu->size, help_at, game, place->count, help);
    }

    printf(",\"lands_error\":");
    print_string(error);
    printf(",\"lands\":[");

    for (uint32_t land = 0; !error && land < place->count; ++land)
    {
        printf("%s[", land ? "," : "");
        print_text(menu->data + names[land].offset, names[land].size, game, chart);
        printf(",");
        print_text(menu->data + help[land].offset, help[land].size, game, chart);
        printf(",%u,%u,%u,%u,%s]", names[land].offset, names[land].size, help[land].offset, help[land].size, lom_land_spare(land) ? "true" : "false");
    }

    printf("]");
    free(names);
    free(help);
}

/**
 * @brief Print a scene's monster and reward names, decoded, as [monsters, rewards], or null when it has no battle
 *        resource that reads.
 * @param path The scene file.
 * @param game The game.
 * @param chart CLOAD's chart, or NULL.
 */
static void print_scene_names(const char* path, int game, const LomTextChart* chart)
{
    File scene;
    LomSceneHeader header;
    LomSceneResources resources;
    LomBattle battle;
    int read = 0;

    if (!read_file(path, &scene))
    {
        fputs("null", stdout);
        return;
    }

    memset(&resources, 0, sizeof(resources));
    memset(&battle, 0, sizeof(battle));

    if (!lom_scene_header_read(scene.data, scene.size, &header) && !lom_scene_resources_read(scene.data, &header, &resources))
    {
        const LomSceneResource* resource = lom_scene_resource_find(&resources, LOM_RESOURCE_BATTLE);
        read = resource && !lom_battle_read(scene.data, resource, &battle);
    }

    if (!read)
    {
        fputs("null", stdout);
    }
    else
    {
        printf("[[");

        for (uint32_t i = 0; i < battle.monster_count; ++i)
        {
            printf("%s", i ? "," : "");
            print_text(scene.data + battle.monsters[i].offset, LOM_MONSTER_NAME_SIZE, game, chart);
        }

        printf("],[");

        for (uint32_t i = 0; i < battle.reward_count; ++i)
        {
            printf("%s", i ? "," : "");
            print_text(scene.data + battle.rewards[i].offset + 4, LOM_REWARD_NAME_SIZE, game, chart);
        }

        printf("]]");
    }

    lom_battle_free(&battle);
    lom_scene_resources_free(&resources);
    free(scene.data);
}

int main(int argc, char** argv)
{
    File field;
    File wmap;
    File cload;
    File menu;
    LomTextChart chart;

    if (argc < 6 || (strcmp(argv[1], "us") != 0 && strcmp(argv[1], "jp") != 0))
    {
        fprintf(stderr, "usage: %s us|jp FIELD WMAP CLOAD MENU [scene.IMG...]\n  FIELD, WMAP, CLOAD and MENU unpacked, as the game unpacks them.\n", argv[0]);
        return 2;
    }

    const int game = strcmp(argv[1], "jp") == 0 ? LOM_GAME_JP : LOM_GAME_US;

    if (!read_file(argv[2], &field) || !read_file(argv[3], &wmap) || !read_file(argv[4], &cload) || !read_file(argv[5], &menu))
    {
        return 1;
    }

    const LomTextChartPlace* place = lom_text_chart_place();
    chart.image = cload.data;
    chart.size = cload.size;
    chart.chart = place->chart[game];
    chart.double_byte = place->double_byte[game];
    chart.end = place->end[game];
    const LomTextChart* used = game == LOM_GAME_JP ? &chart : NULL;

    printf("{");
    print_tables(game, &field, &wmap);
    print_items(game, &field, used);
    print_lands(game, &menu, used);
    printf(",\"scenes\":[");

    for (int i = 6; i < argc; ++i)
    {
        printf("%s", i > 6 ? "," : "");
        print_scene_names(argv[i], game, used);
    }

    printf("]}\n");
    free(field.data);
    free(wmap.data);
    free(cload.data);
    free(menu.data);
    return 0;
}
