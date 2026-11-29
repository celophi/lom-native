#!/usr/bin/env python3
import argparse
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "game"))

from tools.data.scenes.event_scripts import read_event_scripts
from tools.data.scenes.layout import LAYOUT_RECORD, read_layout_records
from tools.data.scenes.resource_payloads import RESOURCE_NAMES, counted_records, read_shop_lists
from tools.data.scenes.scene_format import SceneHeader
from tools.data.scenes.scene_report import CHEST_REWARD_COMMANDS, is_chest_reward, link_scripts
from tools.data.scenes.scene_resources import read_battle_resource, read_resource_directory
from tools.data.scenes.script_links import EventLinks

DESCRIPTION = """Check the port's scene decoders (src/data) agree with the Python tools on a whole disc.

Every .IMG file on each disc is decoded by both: the header, the layout records,
the resource directory, the event scripts and the facts (chests, doors,
artifacts, monsters and their drops, rewards and shops), or the error each
stops at. The port also says where
each operand is in the file, which the Python tools don't, so those offsets are
checked by reading the operand back from the file.
"""

BATCH = 100
SHOWN = 10
OPERAND_FORMATS = {
    "reference": "<H", "variable": "<H", "u8": "<B", "u16": "<H", "u16_alt": "<H", "u16_high": "<H",
    "s16": "<h", "s32": "<i", "u32": "<I",
}
NO_BYTES = ("unchanged_6", "unchanged_7", "zero", "one", "owner_constant")
BATTLE, ITEM_TEMPLATES, SHOP_LISTS = 1, 5, 10


def scene_files(disc: Path) -> list[Path]:
    """Every .IMG file on a disc, in a fixed order.

    @param disc The extracted disc.
    @return The files.
    """
    return sorted(path for path in disc.rglob("*") if path.is_file() and path.suffix.upper() == ".IMG")


def successor(edge: dict, case: bool = False) -> list:
    """A Python successor in the port's shape.

    @param edge The Python edge.
    @param case Whether it's a switch case's copy, which the Python tools never mark unresolved.
    @return [kind, condition, target, resolved, table offset].
    """
    has_target = "target_offset" in edge
    resolved = None if case or not has_target else int("unresolved" not in edge)
    return [edge["kind"], edge.get("condition"), edge.get("target_offset"), resolved, edge.get("table_offset")]


def python_scripts(scripts: dict) -> dict:
    """The Python tools' event scripts in the port's shape, leaving out what only the port knows.

    @param scripts What read_event_scripts() returned.
    @return The scripts.
    """
    entries = []
    for entry in scripts["entries"]:
        code = "target_offset" in entry
        kind = "code" if code else "empty" if entry.get("empty") else "not_code"
        entries.append([entry["index"], entry["relative_offset"], kind, entry.get("target_offset"),
                        int("unresolved" not in entry) if code else None])
    instructions = []
    for instruction in scripts["instructions"]:
        operands = [[name, operand["encoding"], operand.get("value"), operand.get("reference"),
                     int(operand.get("meaning") == "owner"), int(bool(operand.get("owner_when_255"))),
                     int(bool(operand.get("keep_top_bit")))]
                    for name, operand in instruction["operands"].items()]
        cases = [[case["offset"], case["key"], int(case["default"]), case["delta"], successor(case, case=True)]
                 for case in instruction.get("cases", [])]
        instructions.append({
            "offset": instruction["offset"], "opcode": instruction["opcode"], "size": instruction["size"],
            "command": instruction["command"], "subcommand": instruction.get("subcommand_name"),
            "calculation": instruction.get("calculation"), "descriptor": instruction.get("descriptor_bytes", ""),
            "operands": operands, "cases": cases,
            "successors": [successor(edge) for edge in instruction["successors"]],
        })
    return {
        "offset": scripts["offset"], "size": scripts["size"], "directory_size": scripts["directory_size"],
        "entries": entries, "instructions": instructions,
        "diagnostics": [[d["offset"], d["reason"], d.get("opcode"), d.get("instruction_offset")] for d in scripts["diagnostics"]],
        "variables": [variable["reference"] for variable in scripts["variables"]],
        "undecoded": [[span["offset"], span["size"]] for span in scripts["undecoded"]],
    }


def check_offsets(data: bytes, scripts: dict) -> list[str]:
    """Check each operand the port decoded is in its instruction, at the offset it says, with the value it says.

    @param data The scene file.
    @param scripts The port's event scripts, as scene_dump printed them.
    @return What's wrong, if anything.
    """
    problems = []
    for instruction in scripts["instructions"]:
        start, end = instruction["offset"], instruction["offset"] + instruction["size"]
        for name, encoding, value, reference, _, _, _, offset, size in instruction["operands"]:
            where = f"{start:08X} {instruction['command']}.{name}"
            if not start < offset <= end or offset + size > end:
                problems.append(f"{where}: operand at {offset:08X}+{size} is outside its instruction")
                continue
            if encoding in NO_BYTES:
                if size:
                    problems.append(f"{where}: {encoding} should take no bytes")
                continue
            format = OPERAND_FORMATS[encoding]
            if size != struct.calcsize(format):
                problems.append(f"{where}: {encoding} should take {struct.calcsize(format)} bytes, not {size}")
                continue
            stored = struct.unpack_from(format, data, offset)[0]
            expected = reference if encoding in ("reference", "variable") else value - 0x10000 if encoding == "u16_high" else value
            if stored != expected:
                problems.append(f"{where}: the file has {stored} at {offset:08X}, not {expected}")
        descriptor_offset, descriptor_count = instruction.pop("descriptor")
        instruction["descriptor"] = data[descriptor_offset:descriptor_offset + descriptor_count].hex(" ")
        for operand in instruction["operands"]:
            del operand[7:]
        for case in instruction["cases"]:
            case[4][3] = None
    return problems


def fact_operand(operand: dict | None) -> list:
    """A Python operand in the shape the port's facts print, leaving out its offset and size.

    @param operand The operand, or None when the instruction hasn't it.
    @return [value, reference, encoding].
    """
    if operand is None:
        return [None, None, None]
    return [operand.get("value"), operand.get("reference"), operand["encoding"]]


def resource_id(data: bytes) -> int | None:
    """The id a resource starts with.

    @param data The resource.
    @return The id, or None for an empty one.
    """
    return struct.unpack_from("<H", data)[0] if data else None


def python_resources(data: bytes, header: SceneHeader) -> tuple[list[int], list]:
    """The Python tools' resource directory, in the port's shape.

    @param data The scene file.
    @param header Its header.
    @return The directory's offsets, and its resources as [offset, size, id, kind, slots].
    """
    offsets, resources = read_resource_directory(data[header.records:header.actors])
    shaped = []
    for resource in resources:
        number = resource_id(resource.data)
        kind = RESOURCE_NAMES.get(number, "empty" if not resource.data else "unknown")
        shaped.append([header.records + resource.offset, len(resource.data), number, kind, list(resource.slots)])
    return offsets, shaped


def find_resource(data: bytes, header: SceneHeader, wanted: int):
    """The resource the game uses for an id: the first slot in the directory whose resource starts with it.

    @param data The scene file.
    @param header Its header.
    @param wanted The id.
    @return The resource, or None.
    """
    offsets, resources = read_resource_directory(data[header.records:header.actors])
    by_offset = {resource.offset: resource for resource in resources}
    for offset in offsets:
        resource = by_offset[offset]
        if resource_id(resource.data) == wanted:
            return resource
    return None


def without_offset(error: ValueError) -> str:
    """A Python decoder's error without the offset some of them end with, which the port's leave out.

    @param error The error.
    @return Its message.
    """
    return re.sub(r" at 0x[0-9A-F]+$", "", str(error))


def python_resource_facts(data: bytes, header: SceneHeader, events: dict) -> dict:
    """The Python tools' monsters, rewards and shops for a scene, in the port's shape.

    @param data The scene file.
    @param header Its header.
    @param events What read_event_scripts() returned for it.
    @return The facts.
    @throws ValueError When a resource doesn't decode, with the port's message.
    """
    try:
        battle = find_resource(data, header, BATTLE)
        monsters, rewards = [], []
        if battle is not None:
            decoded = read_battle_resource(battle.data, header.records + battle.offset)
            for monster in decoded["monsters"]:
                drops = []
                for drop in monster["drops"]:
                    found = drop.get("reward_indices") or [None]
                    drops.append([drop["handler"], drop["value"], found[0] if drop["handler"] == 3 else None])
                monsters.append([int(monster["offset"], 16), monster["size"], monster["id"], monster["name_ascii"],
                                 monster["action_count"], drops])
            rewards = [[int(reward["offset"], 16), reward["key"], reward["name_ascii"]] for reward in decoded["rewards"]]
        shop = find_resource(data, header, SHOP_LISTS)
        lists = []
        if shop is not None:
            decoded = read_shop_lists(shop.data, header.records + shop.offset)
            lists = [[entries["offset"], entries["count"], [[entry["offset"], entry["word"]] for entry in entries["entries"]]]
                     for entries in decoded["lists"]]
        templates = find_resource(data, header, ITEM_TEMPLATES)
        item_templates = None
        if templates is not None:
            if len(templates.data) < 4:
                raise ValueError("truncated scene resource header")
            try:
                count, _ = counted_records(templates.data, 64)
            except ValueError:
                raise ValueError("item templates exceed scene resource") from None
            item_templates = [header.records + templates.offset, count]
    except ValueError as error:
        raise ValueError(without_offset(error)) from None
    openers = []
    for instruction in events["instructions"]:
        if instruction["command"] != "open_shop":
            continue
        index = instruction["operands"]["list_index"].get("value")
        opens = index if isinstance(index, int) and 0 <= index < len(lists) else None
        openers.append([instruction["offset"], instruction["opcode"], fact_operand(instruction["operands"]["list_index"]),
                        fact_operand(instruction["operands"]["price_scale"]), opens])
    return {"monsters": monsters, "rewards": rewards, "shops": lists, "shop_openers": openers, "item_templates": item_templates}


def python_facts(data: bytes, header: SceneHeader, records: list, events: dict) -> dict:
    """The Python tools' facts for a scene, in the port's shape.

    @param data The scene file.
    @param header Its header.
    @param records Its layout records.
    @param events What read_event_scripts() returned for it.
    @return The facts.
    @throws ValueError When a resource doesn't decode, with the port's message.
    """
    section = data[header.event_scripts:header.strings]
    links = EventLinks(events)
    chests = []
    for index, record in enumerate(records):
        if not record.is_common_chest(section):
            continue
        offset = header.layout + 4 + index * LAYOUT_RECORD.size
        givers, rewards = set(), set()
        for script in link_scripts(record, True, links)[0]:
            if script["kind"] != "event_script" or not script["enabled"]:
                continue
            for instruction in links.resolve(script["entry"])["instructions"]:
                if is_chest_reward(instruction):
                    givers.add(instruction["offset"])
                    rewards.add(CHEST_REWARD_COMMANDS[instruction["operands"]["subcommand"]["value"]])
        chests.append([index, offset, record.scripts[4], offset + 24, record.scripts[5] & 0x7FFF, int(bool(record.scripts[5] & 0x8000)),
                       offset + 26, "loot" if givers else "quest", "mixed" if len(rewards) > 1 else next(iter(rewards), None), sorted(givers)])
    reach = [{instruction["offset"] for instruction in links.resolve(entry)["instructions"]} for entry in range(len(events["entries"]))]
    doors, artifacts = [], []
    for instruction in events["instructions"]:
        entries = [entry for entry, reached in enumerate(reach) if instruction["offset"] in reached]
        operands = instruction["operands"]
        if instruction["command"] == "change_scene":
            doors.append([instruction["offset"], *(fact_operand(operands.get(name)) for name in ("scene_id", "object_id", "audio", "spawn_id")), entries])
        elif instruction.get("subcommand_name") == "make_land_available":
            artifacts.append([instruction["offset"], fact_operand(operands.get("argument")), entries])
    return {"chests": chests, "doors": doors, "artifacts": artifacts, **python_resource_facts(data, header, events)}


def check_fact_offsets(scripts: dict, facts: dict) -> list[str]:
    """Check each operand a door, artifact or shop opener points at is the one in its instruction, at the same offset
    and size, then leave out the offsets so the facts compare with the Python tools'.

    @param scripts The port's event scripts, as scene_dump printed them (before check_offsets trims them).
    @param facts The port's facts, as scene_dump printed them.
    @return What's wrong, if anything.
    """
    problems = []
    instructions = {instruction["offset"]: instruction for instruction in scripts["instructions"]}
    for kind, names, first in (("doors", ("scene_id", "object_id", "audio", "spawn_id"), 1), ("artifacts", ("argument",), 1),
                               ("shop_openers", ("list_index", "price_scale"), 2)):
        for fact in facts[kind]:
            operands = {operand[0]: operand for operand in instructions[fact[0]]["operands"]}
            for position, name in enumerate(names, start=first):
                value, reference, encoding, offset, size = fact[position]
                expected = operands.get(name)
                if expected is not None and (offset, size) != (expected[7], expected[8]):
                    problems.append(f"{fact[0]:08X} {kind} {name}: at {offset:08X}+{size}, but the instruction has it at {expected[7]:08X}+{expected[8]}")
                fact[position] = [value, reference, encoding]
    return problems


def python_scene(path: Path, data: bytes) -> dict:
    """Decode a scene file with the Python tools, in the port's shape.

    @param path The file, as given to scene_dump.
    @param data Its bytes.
    @return The decoded file.
    """
    result = {"file": str(path)}
    try:
        header = SceneHeader.parse(data)
    except ValueError as error:
        result["header_error"] = str(error)
        return result
    result["header_error"] = None
    try:
        records = read_layout_records(data, header)
        result["layout_error"] = None
        result["layout"] = [[header.layout + 4 + index * LAYOUT_RECORD.size, record.control, record.condition_variable_ref,
                             record.condition_minimum, record.condition_maximum, record.position, record.source,
                             record.enabled_events, *record.scripts] for index, record in enumerate(records)]
    except ValueError as error:
        result["layout_error"] = str(error)
        result["layout"] = []
    try:
        result["resources"] = python_resources(data, header)[1]
        result["resources_error"] = None
    except ValueError as error:
        result["resources_error"] = str(error)
        result["resources"] = []
    try:
        events = read_event_scripts(data, header)
        result["scripts"] = python_scripts(events)
        result["scripts_error"] = None
    except ValueError as error:
        result["scripts_error"] = str(error)
        result["scripts"] = None
        return result
    if result["layout_error"] is None:
        try:
            result["facts"] = python_facts(data, header, records, events)
            result["facts_error"] = None
        except ValueError as error:
            result["facts_error"] = str(error)
            result["facts"] = None
    return result


def first_difference(left, right, where: str = "") -> str:
    """Find where two decoded files first differ.

    @param left The port's.
    @param right The Python tools'.
    @param where The path to them so far.
    @return The path and both values.
    """
    if isinstance(left, dict) and isinstance(right, dict):
        for key in sorted(set(left) | set(right)):
            if left.get(key) != right.get(key):
                return first_difference(left.get(key), right.get(key), f"{where}.{key}")
    if isinstance(left, list) and isinstance(right, list):
        for index, (a, b) in enumerate(zip(left, right)):
            if a != b:
                return first_difference(a, b, f"{where}[{index}]")
        if len(left) != len(right):
            return f"{where}: the port has {len(left)} items, Python {len(right)}"
    return f"{where}: the port has {left!r}, Python {right!r}"


def check_disc(dump: Path, disc: Path) -> tuple[int, list[str]]:
    """Compare the port's decoding of every scene file on a disc with the Python tools'.

    @param dump The scene_dump program.
    @param disc The extracted disc.
    @return How many files were compared, and what differed.
    """
    files = scene_files(disc)
    problems = []
    for start in range(0, len(files), BATCH):
        batch = files[start:start + BATCH]
        output = subprocess.run([str(dump), *map(str, batch)], check=True, capture_output=True, text=True).stdout
        lines = output.splitlines()
        if len(lines) != len(batch):
            problems.append(f"{disc}: scene_dump printed {len(lines)} lines for {len(batch)} files")
            continue
        for path, line in zip(batch, lines):
            native = json.loads(line)
            data = path.read_bytes()
            name = path.relative_to(disc)
            if native.get("facts"):
                problems.extend(f"{name}: {problem}" for problem in check_fact_offsets(native["scripts"], native["facts"]))
            if native.get("scripts"):
                problems.extend(f"{name}: {problem}" for problem in check_offsets(data, native["scripts"]))
            python = python_scene(path, data)
            if native != python:
                problems.append(f"{name}: {first_difference(native, python)}")
    return len(files), problems


def main() -> int:
    """Run the check on each disc given, printing what differs."""
    parser = argparse.ArgumentParser(description=DESCRIPTION, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dump", type=Path, required=True, help="the lom-scene-dump program")
    parser.add_argument("discs", type=Path, nargs="+", help="extracted discs")
    args = parser.parse_args()
    failed = False
    for disc in args.discs:
        count, problems = check_disc(args.dump, disc)
        if not count:
            print(f"{disc}: no .IMG files; is this an extracted disc?")
            failed = True
            continue
        print(f"{disc}: {count} files, {len(problems)} differences")
        for problem in problems[:SHOWN]:
            print("  " + problem)
        failed |= bool(problems)
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
