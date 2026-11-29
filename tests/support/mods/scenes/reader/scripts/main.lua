assert(lom.api == 6)
assert(lom.scenes.count == 2)
assert(lom.scenes.path(0) == "ANA/MAPINFO/S.IMG" and lom.scenes.path(1) == "ANA/MAPINFO/A.IMG")
assert(lom.scenes.path(2) == nil and lom.scenes.path(-1) == nil)
assert(lom.scenes.number("ana/mapinfo/a.img") == 1 and lom.scenes.number("ANA/MAPINFO/B.IMG") == nil)
local paths = lom.scenes.paths()
assert(#paths == 2 and paths[1] == "ANA/MAPINFO/S.IMG" and paths[2] == "ANA/MAPINFO/A.IMG")
assert(lom.scenes.layout_fields.scripts == 16 and lom.scenes.layout_fields.position == 8)

local scene = assert(lom.scenes.read(lom.disc_file("ANA/MAPINFO/S.IMG")))
assert(scene.size == 108 and scene.sections.layout.offset == 0x28 and scene.sections.layout.size == 52)
assert(scene.sections.event_scripts.offset == 0x5C and scene.sections.event_scripts.size == 16)
assert(scene.sections.group_bounds.size == 0)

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

local facts = assert(lom.scenes.facts(lom.disc_file("ANA/MAPINFO/S.IMG")))
assert(facts.scripts == nil and facts.layout == nil and #facts.doors == 1 and facts.doors[1].spawn_at.offset == 0x6A)
assert(lom.scenes.facts("ABCDEFGH") == nil)

local none, why = lom.scenes.read("ABCDEFGH")
assert(none == nil and why == "its header: truncated scene header", why)
assert(not pcall(lom.scenes.read), "read without bytes")
