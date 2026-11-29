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
 * @brief Print the items as [name, kind, offset, size], or the error reading their names stopped at.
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
        printf(",%u,%u]", spans[id].offset, spans[id].size);
    }

    printf("]");
    free(spans);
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
    LomTextChart chart;

    if (argc < 5 || (strcmp(argv[1], "us") != 0 && strcmp(argv[1], "jp") != 0))
    {
        fprintf(stderr, "usage: %s us|jp FIELD WMAP CLOAD [scene.IMG...]\n  FIELD, WMAP and CLOAD unpacked, as the game unpacks them.\n", argv[0]);
        return 2;
    }

    const int game = strcmp(argv[1], "jp") == 0 ? LOM_GAME_JP : LOM_GAME_US;

    if (!read_file(argv[2], &field) || !read_file(argv[3], &wmap) || !read_file(argv[4], &cload))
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
    printf(",\"scenes\":[");

    for (int i = 5; i < argc; ++i)
    {
        printf("%s", i > 5 ? "," : "");
        print_scene_names(argv[i], game, used);
    }

    printf("]}\n");
    free(field.data);
    free(wmap.data);
    free(cload.data);
    return 0;
}
