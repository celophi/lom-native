local items = assert(lom.items.list())
assert(items[1].name == "\u{3042}\u{30A2}" and items[2].name == "\u{3044}" and items[256].name == "\u{3044}")

assert(lom.text("\x20\x21\x00\x20") == "\u{3042}\u{3044}")
assert(lom.text("\x19\x01") == "\u{30A2}")
assert(lom.text("\x05") == "{05}")

local levels = assert(lom.overlay.table("monster_levels"))
assert(levels.entries[1].level == 9 and levels.entries[64].level == 72)
local lands = assert(lom.overlay.table("land_essences"))
assert(lands.entries[1].essences[8] == 8 and lands.entries[1].flags == 0x300)

local record = "\x20\x21" .. string.rep("\0", 62)
assert(assert(lom.items.record(record)).name == "\u{3042}\u{3044}")

local lands_list = assert(lom.lands.list())
assert(lands_list[1].artifact == "\u{3042}" and lands_list[1].help == "\u{3044}" and lands_list[2].artifact == "")
