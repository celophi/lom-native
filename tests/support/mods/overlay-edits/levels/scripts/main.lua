lom.on("game_start", function()
    local levels = assert(lom.overlay.table("monster_levels"))
    lom.edit(levels.path, levels.entries[1].offset + levels.fields.level.offset, 1, 77)

    local lands = assert(lom.overlay.table("land_essences"))
    local first = lands.entries[1].offset
    lom.edit(lands.path, first + lands.fields.essences.offset + 2, 1, 9)
    lom.edit(lands.path, first + lands.fields.flags.offset, 4, 0x12345678)
end)
