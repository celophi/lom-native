assert(lom.api >= 6)
local names = lom.overlay.names
assert(#names == 3 and names[1] == "monster_levels" and names[2] == "drop_slots" and names[3] == "land_essences")

local levels = assert(lom.overlay.table("monster_levels"))
assert(levels.name == "monster_levels" and levels.path == "BIN/FIELD.BIN")
assert(levels.count == 64 and levels.entry_size == 1 and levels.size == 64)
assert(levels.fields.level.offset == 0 and levels.fields.level.size == 1 and levels.fields.level.count == 1)
assert(#levels.entries == 64 and levels.entries[1].index == 0 and levels.entries[1].offset == levels.offset)
assert(levels.entries[1].level == 1 and levels.entries[64].level == 64 and levels.entries[4].offset == levels.offset + 3)

local drops = assert(lom.overlay.table("drop_slots"))
assert(drops.count == 8 and drops.entries[1].last_slot == 3 and drops.entries[8].last_slot == 7)

local lands = assert(lom.overlay.table("land_essences"))
assert(lands.path == "BIN/WMAP.BIN" and lands.entry_size == 12 and lands.size == 768 and lands.count == 64)
assert(lands.fields.essences.count == 8 and lands.fields.essences.size == 1)
assert(lands.fields.flags.offset == 8 and lands.fields.flags.size == 4)
local first = lands.entries[1]
assert(#first.essences == 8 and first.essences[1] == 1 and first.essences[8] == 8 and first.flags == 0x300)
assert(lands.entries[2].offset == lands.offset + 12 and lands.entries[2].essences[1] == 0)

local none, why = lom.overlay.table("nothing")
assert(none == nil and why == "there's no overlay table called nothing", why)

assert(lom.items.count == 256 and lom.items.path == "BIN/FIELD.BIN" and #lom.items.kinds == 7)
local material = lom.items.kinds[1]
assert(material.kind == "material" and material.first == 0 and material.last == 63)
assert(lom.items.kinds[7].kind == "secondary" and lom.items.kinds[7].last == 255)

local items = assert(lom.items.list())
assert(#items == 256)
assert(items[1].id == 0 and items[1].name == "Menos Bronze" and items[1].kind == "material")
assert(items[1].name_at.size == 12 and items[2].name_at.offset == items[1].name_at.offset + 13)
assert(items[3].name == "Bag of Tricks" and items[3].name_at.size == 12)
assert(items[0x59].id == 0x58 and items[0x59].kind == "seed" and items[0x59].name == "X")
assert(items[256].kind == "secondary" and items[256].name_at.offset == items[4].name_at.offset)
assert(items[1].spare == false and items[0x0B].spare and items[0x10].spare == false and items[256].spare)

assert(lom.items.record_size == 64)
local fields = lom.items.record_fields
assert(fields.name.offset == 0 and fields.name.size == 20 and fields.info.offset == 0x14 and fields.derived.offset == 0x24)
assert(fields.derived.size == 8 and fields.attributes.offset == 0x30 and fields.value.offset == 0x34 and fields.key.size == 8)

--- An item record: a name, then the rest from the info word on.
local function record(name, category, item_type, material, derived)
    local info = category << 8 | item_type << 10 | material << 16
    return name .. string.rep("\0", 20 - #name) .. string.pack("<I4I4I4", info, 0x87654321, 0x00000F01) .. "\1\2\3\4" .. derived
        .. string.pack("<I1I1I2", 0x11, 0x22, 0x0305) .. "\5\6\7\8" .. string.pack("<i4I4I4", -2, 9, 10)
end

local sword = assert(lom.items.record("xx" .. record("Iron Sword", 0, 3, 1, string.pack("<I2", 300) .. "\1\2\3\4\5\6"), 2))
assert(sword.offset == 2 and sword.name == "Iron Sword" and sword.category == "weapon" and sword.type == 3 and sword.material == 1)
assert(sword.info == 3 << 10 | 1 << 16 and sword.power == 300 and #sword.stats == 6 and sword.stats[6] == 6 and sword.defense == nil)
assert(#sword.levels == 8 and sword.levels[1] == 1 and sword.levels[2] == 2 and sword.levels[8] == 8)
assert(sword.modifiers[1] == 1 and sword.modifiers[2] == 0 and sword.modifiers[3] == 15 and sword.modifiers[4] == 0)
assert(sword.specials[1] == 1 and sword.specials[4] == 4 and sword.status_flags == 0x11 and sword.element_flags == 0x22)
assert(sword.effect == 0x0305 and sword.attributes[1] == 5 and sword.attributes[4] == 8 and sword.value == -2)
assert(sword.key[1] == 9 and sword.key[2] == 10 and #sword.derived == 8 and sword.derived[1] == 300 & 0xFF)

local helm = assert(lom.items.record(record("", 1, 2, 0x3F, string.pack("<I2I2I2I2", 1, 2, 3, 999))))
assert(helm.name == nil and helm.category == "armor" and helm.material == 0x3F and helm.power == nil)
assert(#helm.defense == 4 and helm.defense[1] == 1 and helm.defense[4] == 999)

local harp = assert(lom.items.record(record("Harp", 2, 1, 5, "\7\8\9\0\0\0\0\0")))
assert(harp.category == "instrument" and harp.spirit == 7 and harp.spell == 8 and harp.power == 9 and harp.defense == nil)
assert(assert(lom.items.record(record("Odd", 3, 0, 0, string.rep("\0", 8)))).category == "other")

local short, why = lom.items.record(string.rep("\0", 63))
assert(short == nil and why == "there's no whole item record there", why)
assert(lom.items.record("x" .. string.rep("\0", 64), 2) == nil and lom.items.record(string.rep("\0", 64), -1) == nil)

assert(lom.lands.count == 64 and lom.lands.path == "BIN/MENU.BIN")
local lands_list = assert(lom.lands.list())
assert(#lands_list == 64 and lands_list[1].land == 0 and lands_list[1].artifact == "Mailbox" and lands_list[1].help == "Mail.")
assert(lands_list[2].artifact == "Colorblocks" and lands_list[2].artifact_at.size == 11 and lands_list[2].help_at.size == 7)
assert(lands_list[1].spare == false and lands_list[7].spare and lands_list[7].artifact == "" and lands_list[64].spare)

assert(lom.text("Rabite\0junk") == "Rabite")
assert(lom.text("xx\x14\x1F\x03yy", 2, 3) == " theing ")
assert(lom.text("abc", 3) == "")
assert(lom.text("{}") == "{7B}{7D}")
assert(not pcall(lom.text, "abc", 2, 5), "read past the bytes")
assert(not pcall(lom.text, "abc", -1), "read before the bytes")

lom.on("game_start", function()
    lom.edit(levels.path, levels.entries[4].offset, 1, 50)
end)
