#!/usr/bin/env python3
import argparse
import json
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "game"))

import yaml

from tools.compression.decompress import decompress
from tools.data.overlays import cload, symbols, text_table
from tools.data.overlays.card_data import Chart
from tools.data.overlays.resources import Blob
from tools.data.scenes.reference_data import decode_name
from tools.data.scenes.scene_format import SceneHeader
from tools.data.scenes.scene_resources import read_battle_resource, read_resource_directory

DESCRIPTION = """Check what mods read from the game's overlays (src/data) agrees with the Python tools on a whole disc.

For each disc, the port reads the overlay tables, the item names and kinds,
the lands' artifact names and help, and every monster's and reward's name in
the scene files, decoding the text to UTF-8. The Python side reads the same from the decomp's own layout of each
overlay (the packed file's first byte, then the unpacked bytes, as splat
sees it), finding each symbol through the splat config, and decodes the text
with reference_data.decode_name, which uses CLOAD's chart on the Japanese
disc. So the port's offsets, in the overlay as the game unpacks it, are
checked against the decomp's.

It also checks the spare items and lands in mod_tables.json against each
disc's own text. On the US disc a spare item repeats the name of the item
after it or is dashes. On the Japanese disc a spare item's name is a
placeholder or dashes. On both, a spare land's artifact has no help: it's
empty, or only the code 0x80 on the US disc or a wide space on the Japanese
one.
"""

CONFIG = REPO / "game" / "config"
SPEC = json.loads((REPO / "game" / "tools" / "data" / "overlays" / "mod_tables.json").read_text(encoding="utf-8"))
FORMATS = {"u8": "B", "u16": "H", "u32": "I"}
BATCH = 100
SHOWN = 10


class Overlay:
    def __init__(self, disc: Path, version: str, name: str):
        """Read and unpack the overlay.

        @param disc The extracted disc.
        @param version "us" or "jp".
        @param name Like "FIELD".
        """
        packed = (disc / "BIN" / f"{name}.BIN").read_bytes()
        self.unpacked = bytes(decompress(packed[1:]))
        self.data = packed[:1] + self.unpacked
        config = yaml.safe_load((CONFIG / version / "overlays" / f"{name}.BIN.yaml").read_text(encoding="utf-8"))
        segment = config["segments"][0]
        self.address = segment["vram"] - segment["start"]
        self.symbols = symbols.load(CONFIG / version / "symbols" / f"{name.lower()}_symbol_addrs.txt")

    def offset(self, symbol: str) -> int:
        """Where a symbol is in the decomp's layout of the overlay.

        @param symbol The symbol.
        @return The offset.
        """
        return self.symbols[symbol] - self.address


def python_tables(overlays: dict) -> list:
    """Each overlay table as [name, offset in the unpacked overlay, entries].

    @param overlays The disc's overlays by name.
    @return The tables.
    """
    result = []
    for table in SPEC["tables"]:
        overlay = overlays[table["overlay"]]
        start = overlay.offset(table["symbol"])
        fields, offset = [], 0
        for field in table["fields"]:
            size = struct.calcsize(FORMATS[field["type"]])
            offset = (offset + size - 1) // size * size
            fields.append((FORMATS[field["type"]], field.get("count", 1), offset))
            offset += size * field.get("count", 1)
        largest = max(struct.calcsize(format) for format, _, _ in fields)
        entry_size = (offset + largest - 1) // largest * largest
        entries = []
        for index in range(table["count"]):
            at = start + index * entry_size
            values = []
            for format, count, field_offset in fields:
                values += struct.unpack_from(f"<{count}{format}", overlay.data, at + field_offset)
            entries.append(values)
        result.append([table["name"], start - 1, entries])
    return result


def chart_for(overlays: dict, version: str) -> Chart | None:
    """CLOAD's chart on the Japanese disc, read the Python tools' way.

    @param overlays The disc's overlays by name.
    @param version "us" or "jp".
    @return The chart, or None on the US disc.
    """
    if version != "jp":
        return None
    overlay = overlays["CLOAD"]
    names = cload.CloadSymbols.load(CONFIG / version / "symbols" / "cload_symbol_addrs.txt")
    return Chart(Blob(overlay.data, overlay.address, "CLOAD.BIN", version, names))


def decoded(raw: bytes, version: str, chart: Chart | None) -> str:
    """A string of the game's text decoded the Python tools' way, up to the 0 that ends it.

    @param raw The bytes it can take.
    @param version "us" or "jp".
    @param chart CLOAD's chart on the Japanese disc.
    @return The text.
    """
    end = text_table.string_end(raw, 0, text_table.TWO_BYTE_CODES[version])
    return decode_name(raw if end < 0 else raw[:end], version, chart)


def spare_ids(ranges: list) -> set:
    """The ids a list of [first, last] ranges in mod_tables.json covers.

    @param ranges The ranges.
    @return The ids.
    """
    return {id for first, last in ranges for id in range(first, last + 1)}


def python_items(overlays: dict, version: str, chart: Chart | None) -> list:
    """The items as [name, kind, offset in the unpacked overlay, size, spare].

    @param overlays The disc's overlays by name.
    @param version "us" or "jp".
    @param chart CLOAD's chart on the Japanese disc.
    @return The items.
    """
    spec = SPEC["item_names"]
    overlay = overlays[spec["overlay"]]
    start = overlay.offset(spec["symbol"])
    table = text_table.parse(overlay.data, start, text_table.TWO_BYTE_CODES[version])
    kinds = {}
    for kind in SPEC["item_kinds"]:
        kinds.update({id: kind["kind"] for id in range(kind["first"], kind["last"] + 1)})
    spares = spare_ids(SPEC["spare_items"])
    return [[decode_name(entry.data, version, chart), kinds[entry.index], start + entry.offset - 1, len(entry.data), entry.index in spares]
            for entry in table.entries]


def python_lands(overlays: dict, version: str, chart: Chart | None) -> list:
    """The lands as [artifact, help, artifact offset, artifact size, help offset, help size, spare], read from MENU's
    text resource: a count of tables, then each one's offset from the resource's start.

    @param overlays The disc's overlays by name.
    @param version "us" or "jp".
    @param chart CLOAD's chart on the Japanese disc.
    @return The lands.
    """
    spec = SPEC["lands"]
    overlay = overlays[spec["overlay"]]
    start = overlay.offset(spec["symbol"])
    count = struct.unpack_from("<I", overlay.data, start)[0]
    tables = struct.unpack_from(f"<{count}I", overlay.data, start + 4)
    names, help = (text_table.parse(overlay.data, start + tables[spec[key]], text_table.TWO_BYTE_CODES[version]).entries
                   for key in ("artifact_names", "artifact_help"))
    spares = spare_ids(spec["spare_lands"])
    return [[decode_name(name.data, version, chart), decode_name(line.data, version, chart), start + tables[spec["artifact_names"]] + name.offset - 1,
             len(name.data), start + tables[spec["artifact_help"]] + line.offset - 1, len(line.data), name.index in spares]
            for name, line in zip(names, help)]


def spare_problems(items: list, lands: list, version: str) -> list[str]:
    """Check the spare items and lands in mod_tables.json against the disc's own text.

    @param items The items, as python_items gives them.
    @param lands The lands, as python_lands gives them.
    @param version "us" or "jp".
    @return What's wrong.
    """
    problems = []
    for id, item in enumerate(items):
        name = item[0]
        if version == "us":
            spare = set(name) == {"-"} or (id + 1 < len(items) and items[id + 1][0] == name)
        else:
            spare = set(name) == {"\u2212"} or re.fullmatch("(\u30a2\u30a4\u30c6\u30e0|\u91d1\u5c5e|\u4ed6)[\uff10-\uff19\uff21-\uff26]+", name) is not None
        if spare != item[4]:
            problems.append(f"spare_items: item {id} ({name}) is {'' if spare else 'not '}a spare on this disc")
    for land, entry in enumerate(lands):
        spare = entry[1] in ("", "{80}" if version == "us" else "\u3000")
        if spare != entry[6]:
            problems.append(f"spare_lands: land {land} ({entry[0]}) is {'' if spare else 'not '}a spare on this disc")
    return problems


def python_names(path: Path, version: str, chart: Chart | None) -> list | None:
    """A scene's monster and reward names, decoded.

    @param path The scene file.
    @param version "us" or "jp".
    @param chart CLOAD's chart on the Japanese disc.
    @return [monsters, rewards], or None when the scene has no battle resource that reads.
    """
    data = path.read_bytes()
    try:
        header = SceneHeader.parse(data)
        offsets, resources = read_resource_directory(data[header.records:header.actors])
    except ValueError:
        return None
    by_offset = {resource.offset: resource for resource in resources}
    battle = next((by_offset[offset] for offset in offsets if by_offset[offset].data[:2] == b"\1\0"), None)
    if battle is None:
        return None
    try:
        decoded_battle = read_battle_resource(battle.data, 0)
    except ValueError:
        return None
    monsters = [decoded(bytes.fromhex(monster["name_bytes"]), version, chart) for monster in decoded_battle["monsters"]]
    rewards = [decoded(bytes.fromhex(reward["item_bytes"])[:20], version, chart) for reward in decoded_battle["rewards"]]
    return [monsters, rewards]


def first_difference(left, right, where: str = "") -> str:
    """Find where two results first differ.

    @param left The port's.
    @param right The Python tools'.
    @param where The path to them so far.
    @return The path and both values.
    """
    if isinstance(left, list) and isinstance(right, list):
        for index, (a, b) in enumerate(zip(left, right)):
            if a != b:
                return first_difference(a, b, f"{where}[{index}]")
        if len(left) != len(right):
            return f"{where}: the port has {len(left)} items, Python {len(right)}"
    return f"{where}: the port has {left!r}, Python {right!r}"


def check_disc(dump: Path, disc: Path) -> tuple[str, int, list[str]]:
    """Compare the port's overlay data and names on a disc with the Python tools'.

    @param dump The lom-overlay-dump program.
    @param disc The extracted disc.
    @return The disc's version, how many scene files were compared, and what differed.
    """
    version = "jp" if (disc / "SLPS_021.70").exists() else "us"
    overlays = {name: Overlay(disc, version, name) for name in ("FIELD", "WMAP", "CLOAD", "MENU")}
    chart = chart_for(overlays, version)
    scenes = sorted(path for path in disc.rglob("*") if path.is_file() and path.suffix.upper() == ".IMG")
    problems = []
    with tempfile.TemporaryDirectory() as folder:
        paths = []
        for name, overlay in overlays.items():
            path = Path(folder) / f"{name}.BIN"
            path.write_bytes(overlay.unpacked)
            paths.append(str(path))
        for start in range(0, len(scenes), BATCH):
            batch = scenes[start:start + BATCH]
            output = subprocess.run([str(dump), version, *paths, *map(str, batch)], check=True, capture_output=True,
                                    text=True, encoding="utf-8").stdout
            native = json.loads(output)
            if start == 0:
                items, lands = python_items(overlays, version, chart), python_lands(overlays, version, chart)
                for key, python in (("tables", python_tables(overlays)), ("items", items), ("lands", lands)):
                    if native[key] != python:
                        problems.append(f"{key}{first_difference(native[key], python)}")
                for key in ("items", "lands"):
                    if native[f"{key}_error"]:
                        problems.append(f"{key}: {native[key + '_error']}")
                problems += spare_problems(items, lands, version)
            for path, names in zip(batch, native["scenes"]):
                python = python_names(path, version, chart)
                if names != python:
                    problems.append(f"{path.relative_to(disc)}{first_difference(names, python)}")
    return version, len(scenes), problems


def main() -> int:
    """Run the check on each disc given, printing what differs."""
    parser = argparse.ArgumentParser(description=DESCRIPTION, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--dump", type=Path, required=True, help="the lom-overlay-dump program")
    parser.add_argument("discs", type=Path, nargs="+", help="extracted discs")
    args = parser.parse_args()
    failed = False
    for disc in args.discs:
        version, count, problems = check_disc(args.dump, disc)
        print(f"{disc} ({version}): tables, items, lands and {count} scene files, {len(problems)} differences")
        for problem in problems[:SHOWN]:
            print("  " + problem)
        failed |= bool(problems)
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
