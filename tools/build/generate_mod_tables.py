#!/usr/bin/env python3
import json
import re
import sys
from pathlib import Path

DESCRIPTION = """Write what mods can read from the game's overlays as C tables for src/data/overlay_tables.c.

    generate_mod_tables.py SPEC GAME_CONFIG LAYOUT_DIR OUT

SPEC is game/tools/data/overlays/mod_tables.json, GAME_CONFIG is game/config,
LAYOUT_DIR holds unit_globals_layout.txt and unit_globals_layout_jp.txt.

Each symbol's offset is in the overlay as the game unpacks it, which is what
file_load and lom.unpack give a mod: the splat config puts the overlay's first
segment at `start` in a file that keeps the packed file's first byte, so the
offset is the address minus the segment's vram, plus start, less that byte.
A table whose symbol the port decodes has its size checked against the port's
layout, so a table that grew or shrank in the decomp is caught here.
"""

VERSIONS = ("us", "jp")
TYPES = {"u8": 1, "u16": 2, "u32": 4}
SYMBOL = re.compile(r"^\s*([A-Za-z_]\w*)\s*=\s*(0x[0-9A-Fa-f]+)\s*;", re.MULTILINE)
SEGMENT = re.compile(r"^segments:\s*\n\s*-[^\n]*\n(?:\s+[^\n]*\n)*?\s+start:\s*(0x[0-9A-Fa-f]+)\s*\n\s+vram:\s*(0x[0-9A-Fa-f]+)", re.MULTILINE)
LAYOUT = re.compile(r"^(0x[0-9A-Fa-f]+) (\d+) ")


def fail(message):
    """Stop the build with a message.

    @param message What's wrong.
    """
    sys.exit(f"generate_mod_tables.py: {message}")


def literal(text):
    """Write a name as a C string literal.

    @param text The name.
    @return The literal.
    """
    if not re.fullmatch(r"[A-Za-z0-9_./]+", text):
        fail(f"names and paths are plain, not {text!r}")
    return f'"{text}"'


class Overlay:
    def __init__(self, config, layout, version, name):
        """Read the overlay's symbols, splat config and layout.

        @param config game/config.
        @param layout The layout directory.
        @param version "us" or "jp".
        @param name The overlay, like "FIELD".
        """
        self.version = version
        self.name = name
        symbols = (config / version / "symbols" / f"{name.lower()}_symbol_addrs.txt").read_text(encoding="utf-8")
        self.symbols = {match[1]: int(match[2], 16) for match in SYMBOL.finditer(symbols)}
        segment = SEGMENT.search((config / version / "overlays" / f"{name}.BIN.yaml").read_text(encoding="utf-8"))
        if not segment:
            fail(f"can't find the first segment's start and vram in {version}/overlays/{name}.BIN.yaml")
        self.start, self.vram = int(segment[1], 16), int(segment[2], 16)
        self.sizes = {}
        text = (layout / ("unit_globals_layout.txt" if version == "us" else f"unit_globals_layout_{version}.txt")).read_text(encoding="utf-8")
        section = re.search(rf"^\[{name.lower()}\]\n(.*?)(?=^\[|\Z)", text, re.MULTILINE | re.DOTALL)
        for line in (section[1] if section else "").splitlines():
            match = LAYOUT.match(line)
            if match:
                self.sizes[int(match[1], 16)] = int(match[2])

    def offset(self, symbol):
        """Where a symbol is in the overlay as the game unpacks it.

        @param symbol The symbol.
        @return The offset.
        """
        if symbol not in self.symbols:
            fail(f"{self.version} {self.name} has no {symbol}. If it was renamed, update game/tools/data/overlays/mod_tables.json.")
        return self.symbols[symbol] - self.vram + self.start - 1

    def check_size(self, symbol, size):
        """Check a table's size against the port's layout, when the port decodes it.

        @param symbol The table's symbol.
        @param size Its size from the spec.
        """
        found = self.sizes.get(self.symbols[symbol])
        if found is not None and found != size:
            fail(f"{self.version} {symbol} is {found} bytes in the port's layout, but mod_tables.json makes it {size}")


def layout_fields(table):
    """Place a table's fields in order with their natural alignment, like the C struct.

    @param table The table from the spec.
    @return The fields as (name, type, count, offset), and the entry's size.
    """
    fields, offset, largest = [], 0, 1
    for field in table["fields"]:
        size = TYPES[field["type"]]
        offset = (offset + size - 1) // size * size
        count = field.get("count", 1)
        fields.append((field["name"], field["type"], count, offset))
        offset += size * count
        largest = max(largest, size)
    return fields, (offset + largest - 1) // largest * largest


def offsets(overlays, overlay, symbol):
    """A symbol's offset on each disc, as a C initializer.

    @param overlays The overlays read so far, by (version, name).
    @param overlay The overlay's name.
    @param symbol The symbol.
    @return Like "{0xA0E79, 0xA0821}".
    """
    return "{%s}" % ", ".join(f"0x{overlays[version, overlay].offset(symbol):X}" for version in VERSIONS)


def spares(ranges, count, name):
    """The ids a list of [first, last] ranges covers.

    @param ranges The ranges.
    @param count How many ids there are.
    @param name The list's name, for the error.
    @return The ids, a set.
    """
    ids = set()
    for first, last in ranges:
        if not 0 <= first <= last < count:
            fail(f"{name} has a range outside 0 to {count - 1}: {first} to {last}")
        ids |= set(range(first, last + 1))
    return ids


def main():
    """Write the tables."""
    if len(sys.argv) != 5:
        fail(DESCRIPTION)
    spec = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
    config, layout, out = Path(sys.argv[2]), Path(sys.argv[3]), Path(sys.argv[4])
    names = {table["overlay"] for table in spec["tables"]} | {spec[key]["overlay"] for key in ("item_names", "lands", "text_chart")}
    names |= {resource["overlay"] for resource in spec["text_resources"]}
    overlays = {(version, name): Overlay(config, layout, version, name) for version in VERSIONS for name in names}
    lines = ["/* Generated by tools/build/generate_mod_tables.py from game/tools/data/overlays/mod_tables.json. */"]
    rows = []
    for table in spec["tables"]:
        fields, entry_size = layout_fields(table)
        for version in VERSIONS:
            overlays[version, table["overlay"]].offset(table["symbol"])
            overlays[version, table["overlay"]].check_size(table["symbol"], entry_size * table["count"])
        lines.append("static const LomOverlayField s_fields_%s[] = {%s};" % (
            table["name"], ", ".join("{%s, LOM_OVERLAY_%s, %d, %d}" % (literal(n), t.upper(), c, o) for n, t, c, o in fields)))
        rows.append("    {%s, %s, %s, %d, %d, s_fields_%s, %d}," % (
            literal(table["name"]), literal(f"BIN/{table['overlay']}.BIN"), offsets(overlays, table["overlay"], table["symbol"]),
            entry_size, table["count"], table["name"], len(fields)))
    lines += ["static const LomOverlayTable s_tables[] = {", *rows, "};"]
    names_spec = spec["item_names"]
    lines.append("static const LomItemNamesPlace s_item_names = {%s, %s, %d};" % (
        literal(f"BIN/{names_spec['overlay']}.BIN"), offsets(overlays, names_spec["overlay"], names_spec["symbol"]), names_spec["count"]))
    covered = []
    for kind in spec["item_kinds"]:
        covered += range(kind["first"], kind["last"] + 1)
    if covered != list(range(names_spec["count"])):
        fail("item_kinds must cover every item id once, in order")
    lines.append("static const LomItemKind s_item_kinds[] = {%s};" % ", ".join(
        "{%s, %d, %d}" % (literal(kind["kind"]), kind["first"], kind["last"]) for kind in spec["item_kinds"]))
    lines.append("static const uint8_t s_spare_items[%d] = {%s};" % (names_spec["count"], ", ".join(
        str(int(id in spares(spec["spare_items"], names_spec["count"], "spare_items"))) for id in range(names_spec["count"]))))
    lands = spec["lands"]
    if not lands["artifact_names"] < lands["table_count"] or not lands["artifact_help"] < lands["table_count"]:
        fail("lands' artifact tables have to be among its tables")
    lines.append("static const LomLandsPlace s_lands = {%s, %s, %d, %d, %d, %d};" % (
        literal(f"BIN/{lands['overlay']}.BIN"), offsets(overlays, lands["overlay"], lands["symbol"]), lands["table_count"], lands["artifact_names"],
        lands["artifact_help"], lands["count"]))
    lines.append("static const uint8_t s_spare_lands[%d] = {%s};" % (lands["count"], ", ".join(
        str(int(land in spares(lands["spare_lands"], lands["count"], "spare_lands"))) for land in range(lands["count"]))))
    chart = spec["text_chart"]
    lines.append("static const LomTextChartPlace s_text_chart = {%s, %s, %s, %s};" % (
        literal(f"BIN/{chart['overlay']}.BIN"), *(offsets(overlays, chart["overlay"], chart[key]) for key in ("chart", "double_byte", "end"))))
    lines.append("static const LomTextResourcePlace s_text_resources[] = {%s};" % ", ".join(
        "{%s, %s, %s}" % (literal(resource["name"]), literal(f"BIN/{resource['overlay']}.BIN"), offsets(overlays, resource["overlay"], resource["symbol"]))
        for resource in spec["text_resources"]))
    lines.append("")
    out.write_text("\n".join(lines), encoding="utf-8")


if __name__ == "__main__":
    main()
