assert(lom.api == 6)
assert(lom.scenes.count == 2)
assert(lom.scenes.path(0) == "ANA/MAPINFO/S.IMG" and lom.scenes.path(1) == "ANA/MAPINFO/A.IMG")
assert(lom.scenes.path(2) == nil and lom.scenes.path(-1) == nil)
assert(lom.scenes.number("ana/mapinfo/a.img") == 1 and lom.scenes.number("ANA/MAPINFO/B.IMG") == nil)
local paths = lom.scenes.paths()
assert(#paths == 2 and paths[1] == "ANA/MAPINFO/S.IMG" and paths[2] == "ANA/MAPINFO/A.IMG")
assert(lom.scenes.layout_fields.scripts == 16 and lom.scenes.layout_fields.position == 8)

local scene = assert(lom.scenes.read(lom.disc_file("ANA/MAPINFO/S.IMG")))
assert(scene.size == 384 and scene.sections.layout.offset == 0x28 and scene.sections.layout.size == 52)
assert(scene.sections.event_scripts.offset == 0x5C and scene.sections.event_scripts.size == 16)
assert(scene.sections.group_bounds.size == 0 and scene.sections.records.offset == 0x6C and scene.sections.records.size == 276)

assert(#scene.resources == 3)
local battle = scene.resources[1]
assert(battle.offset == 0x6C + 12 and battle.size == 176 and battle.id == 1 and battle.kind == "battle")
assert(#battle.slots == 1 and battle.slots[1] == 0)
assert(scene.resources[2].kind == "shop_lists" and scene.resources[2].id == 10)
assert(scene.resources[3].kind == "item_templates" and scene.resources[3].slots[1] == 2)

assert(#scene.layout == 1)
local record = scene.layout[1]
assert(record.index == 0 and record.offset == 0x2C and record.kind == 7 and record.x == 100 and record.z == 5)
assert(record.condition_variable == 0x1234 and record.condition_minimum == 1 and record.condition_maximum == 2)
assert(record.source == 5 and record.enabled_events == 0)
assert(#record.scripts == 16 and record.scripts[1] == 0x8000 and record.scripts[5] == 0x21 and record.scripts[16] == 0xFFFF)

local scripts = scene.scripts
assert(scripts.offset == 0x5C and scripts.size == 16 and scripts.directory_size == 2)
assert(#scripts.entries == 1 and scripts.entries[1].kind == "code" and scripts.entries[1].target == 0x5E and scripts.entries[1].resolved)
assert(#scripts.instructions == 2 and #scripts.diagnostics == 0)

local write = scripts.instructions[1]
assert(write.offset == 0x5E and write.size == 5 and write.command == "write_variable")
assert(write.descriptor.offset == 0x5F and write.descriptor.size == 1)
assert(write.operands.destination.encoding == "reference" and write.operands.destination.reference == 0x1234)
assert(write.operands.value.encoding == "u8" and write.operands.value.value == 5)
assert(write.operands.value.offset == 0x62 and write.operands.value.size == 1)
assert(#write.successors == 1 and write.successors[1].kind == "fallthrough")
assert(write.successors[1].target == 0x63 and write.successors[1].resolved)

local door = scripts.instructions[2]
assert(door.command == "change_scene" and door.descriptor.offset == 0x64 and door.descriptor.size == 2)
local scene_id = door.operands.scene_id
assert(scene_id.encoding == "u16" and scene_id.value == 0x0102 and scene_id.offset == 0x66 and scene_id.size == 2)
assert(door.operands.spawn_id.value == 9 and door.operands.spawn_id.offset == 0x6A)
assert(#door.successors == 1 and door.successors[1].kind == "scene_change" and door.successors[1].target == nil)

assert(#scripts.undecoded == 1 and scripts.undecoded[1].offset == 0x6B and scripts.undecoded[1].size == 1)
assert(#scripts.variables == 1 and scripts.variables[1] == 0x1234)

assert(#scene.chests == 0 and #scene.artifacts == 0 and #scene.doors == 1)
local exit = scene.doors[1]
assert(exit.offset == 0x63 and exit.scene_id == 0x0102 and exit.scene == 0x0102 and exit.battle == false)
assert(exit.scene_at.offset == 0x66 and exit.scene_at.size == 2 and exit.scene_at.encoding == "u16")
assert(exit.spawn == 9 and exit.spawn_at.offset == 0x6A and exit.spawn_at.size == 1)
assert(exit.object == 3 and exit.audio == 4)
assert(#exit.entries == 1 and exit.entries[1] == 0)

assert(#scene.monsters == 1 and #scene.rewards == 1)
local rabite = scene.monsters[1]
assert(rabite.index == 0 and rabite.offset == 0x6C + 32 and rabite.size == 84 and rabite.id == 3 and rabite.name == "RABITE")
assert(rabite.name_at.offset == rabite.offset and rabite.name_at.size == 21 and #rabite.drops == 8)
local pickups, item, template, restore, none = rabite.drops[1], rabite.drops[2], rabite.drops[3], rabite.drops[4], rabite.drops[5]
assert(pickups.slot == 0 and pickups.kind == "experience_and_money" and pickups.experience_pickups == 1 and pickups.money_pickups == 2)
assert(item.kind == "inventory_item" and item.item == 0x25 and item.offset == rabite.offset + 0x42)
assert(item.item_at.offset == rabite.offset + 0x43 and item.item_at.size == 1)
assert(template.kind == "template_item" and template.value == 1 and template.key == 49 and template.reward == scene.rewards[1])
assert(restore.kind == "restore" and restore.half_restore_chance == 0x80)
assert(none.kind == "no_drop" and none.slot == 4 and none.handler == 4 and none.item == nil)
local claw = scene.rewards[1]
assert(claw.index == 0 and claw.offset == 0x6C + 12 + 108 and claw.key == 49 and claw.name == "CLAW")
assert(claw.key_at.offset == claw.offset and claw.key_at.size == 4 and claw.item_at.offset == claw.offset + 4 and claw.item_at.size == 64)

assert(#scene.shops == 1)
local shop = scene.shops[1]
assert(shop.index == 0 and shop.offset == 0x6C + 196 and shop.count == 2 and #shop.items == 2 and #shop.opened_by == 0)
local bought, made = shop.items[1], shop.items[2]
assert(bought.index == 0 and bought.item == 0x21 and bought.generated == false and bought.price == 100 and bought.word == 0x21 + 100 * 512)
assert(bought.offset == shop.offset + 4 and bought.size == 4 and bought.item_at.offset == bought.offset and bought.item_at.size == 1)
assert(bought.template_at == nil)
assert(made.item == 0 and made.generated and made.price == 50)
assert(made.template_at.offset == 0x6C + 208 + 4 and made.template_at.size == 64)

local facts = assert(lom.scenes.facts(lom.disc_file("ANA/MAPINFO/S.IMG")))
assert(#facts.resources == 3 and facts.resources[2].kind == "shop_lists" and facts.resources[3].offset == scene.resources[3].offset)
assert(facts.sections == nil and #facts.monsters == 1 and facts.monsters[1].drops[3].reward == facts.rewards[1] and #facts.shops == 1)
assert(facts.scripts == nil and facts.layout == nil and #facts.doors == 1 and facts.doors[1].spawn_at.offset == 0x6A)
assert(lom.scenes.facts("ABCDEFGH") == nil)

local none, why = lom.scenes.read("ABCDEFGH")
assert(none == nil and why == "its header: truncated scene header", why)
assert(not pcall(lom.scenes.read), "read without bytes")
