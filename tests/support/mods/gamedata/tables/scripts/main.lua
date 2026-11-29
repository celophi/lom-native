assert(lom.api == 6)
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

assert(lom.text("Rabite\0junk") == "Rabite")
assert(lom.text("xx\x14\x1F\x03yy", 2, 3) == " theing ")
assert(lom.text("abc", 3) == "")
assert(lom.text("{}") == "{7B}{7D}")
assert(not pcall(lom.text, "abc", 2, 5), "read past the bytes")
assert(not pcall(lom.text, "abc", -1), "read before the bytes")

lom.on("game_start", function()
    lom.edit(levels.path, levels.entries[4].offset, 1, 50)
end)
