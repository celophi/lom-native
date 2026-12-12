#include "lom_native_remaster.h"
#include "lom_native_text.h"
#include "remaster_text.h"
#include "lom_native_cd.h"
#include "lom_native_env.h"
#include "common/memory_map.h"
#include "common/saved_game.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* const remaster_text_languages[REMASTER_TEXT_LANGUAGES] = {NULL, "EN_US", "DE_DE", "FR_FR", "ES_ES", "JA_JP", "KO_KR", "ZH_CN", "ZH_TW"};
const char* const remaster_text_fonts[REMASTER_TEXT_LANGUAGES] = {NULL, NULL, NULL, NULL, NULL, "jp", "kr", "cn", "tw"};

static unsigned char* s_data;
static unsigned s_pack_generation;
static unsigned s_pack_forgotten;
LomPsb remaster_text_psb;
RemasterTextSource remaster_text_source;
int remaster_text_language = -1;
static const RemasterTextListener* s_listener;

int remaster_text_open(int language)
{
    const unsigned generation = lom_native_text_pack_generation();

    if (language != remaster_text_language || (language == LOM_NATIVE_TEXT_PACK && generation != s_pack_generation))
    {
        char path[PATH_SIZE];
        size_t size = 0;

        if (s_data)
        {
            lom_psb_close(&remaster_text_psb);
            free(s_data);
            s_data = NULL;
        }

        remaster_text_source.psb = NULL;
        remaster_text_source.pack = NULL;
        remaster_text_language = language;

        if (!remaster_text_font(language))
        {
            remaster_text_close_font();
        }

        if (language == LOM_NATIVE_TEXT_PACK)
        {
            s_pack_generation = generation;
            s_pack_forgotten = lom_native_text_pack_forgotten();
            remaster_text_source.pack = lom_native_text_pack();
            return remaster_text_active();
        }

        if (language <= 0 || language >= (int)(sizeof(remaster_text_languages) / sizeof(remaster_text_languages[0])))
        {
            return 0;
        }

        snprintf(path, sizeof(path), "%s/text/%s.psb.m", lom_native_remaster_root(), remaster_text_languages[language]);
        s_data = lom_remaster_load(path, &size);

        if (s_data && lom_psb_open(&remaster_text_psb, s_data, size) != 0)
        {
            free(s_data);
            s_data = NULL;
        }

        remaster_text_source.psb = s_data ? &remaster_text_psb : NULL;
    }

    return remaster_text_active();
}

int remaster_text_active(void)
{
    if (remaster_text_source.pack)
    {
        return s_pack_forgotten == lom_native_text_pack_forgotten();
    }

    return s_data != NULL;
}

int remaster_text_table(const RemasterTextSource* source, const char* name, size_t* table)
{
    if (source->pack)
    {
        const LomTextPackTable* found = lom_native_text_pack_table(source->pack, name);

        if (!found)
        {
            return -1;
        }

        *table = (size_t)(uintptr_t)found;
        return 0;
    }

    return source->psb ? lom_psb_member(source->psb, source->psb->root, name, table) : -1;
}

int remaster_text_member(const RemasterTextSource* source, size_t table, const char* key, size_t* value)
{
    if (source->pack)
    {
        const LomTextPackString* found = lom_native_text_pack_string((const LomTextPackTable*)(uintptr_t)table, key);

        if (!found)
        {
            return -1;
        }

        *value = (size_t)(uintptr_t)found;
        return 0;
    }

    return source->psb ? lom_psb_member(source->psb, table, key, value) : -1;
}

size_t remaster_text_members(const RemasterTextSource* source, size_t table)
{
    if (source->pack)
    {
        return ((const LomTextPackTable*)(uintptr_t)table)->count;
    }

    return source->psb ? lom_psb_members(source->psb, table) : 0;
}

int remaster_text_member_at(const RemasterTextSource* source, size_t table, size_t index, const char** key, size_t* value)
{
    if (source->pack)
    {
        const LomTextPackTable* pack_table = (const LomTextPackTable*)(uintptr_t)table;

        if (index >= pack_table->count)
        {
            return -1;
        }

        *key = pack_table->strings[index].key;
        *value = (size_t)(uintptr_t)&pack_table->strings[index];
        return 0;
    }

    return source->psb ? lom_psb_member_at(source->psb, table, index, key, value) : -1;
}

const char* remaster_text_string(const RemasterTextSource* source, size_t value)
{
    if (source->pack)
    {
        const LomTextPackString* string = (const LomTextPackString*)(uintptr_t)value;

        if (string && s_listener && s_listener->read)
        {
            s_listener->read(s_listener->context, string);
        }

        return string ? string->text : NULL;
    }

    return source->psb ? lom_psb_string(source->psb, value) : NULL;
}

const char* remaster_text_label(int language)
{
    if (language == LOM_NATIVE_TEXT_PACK)
    {
        const LomTextPack* pack = lom_native_text_pack();
        return pack && pack->language ? pack->language : "pack";
    }

    return language > 0 && language < REMASTER_TEXT_LANGUAGES ? remaster_text_languages[language] : "PS1";
}

void remaster_text_listen(const RemasterTextListener* listener)
{
    s_listener = listener;
}

int remaster_text_listening(void)
{
    return s_listener != NULL;
}

void remaster_text_refuse(const char* table, const char* key, const char* why)
{
    static int s_log = -1;

    if (s_listener)
    {
        if (s_listener->refused)
        {
            s_listener->refused(s_listener->context, table, key, why);
        }

        return;
    }

    if (s_log < 0)
    {
        s_log = lom_native_env_on(LOM_ENV_REMASTER_TEXT_LOG);
    }

    if (s_log)
    {
        fprintf(stderr, "[lom-native] Text %s%s%s keeps the PS1's: %s\n", table ? table : "?", key ? " " : "", key ? key : "", why);
    }
}
