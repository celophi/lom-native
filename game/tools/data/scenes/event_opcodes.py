import json
from pathlib import Path
from typing import NamedTuple


class FixedOpcode(NamedTuple):
    name: str
    format: str
    fields: tuple[str, ...]


class TypedOpcode(NamedTuple):
    name: str
    fields: tuple[str, ...]
    shifts: tuple[int, ...]
    owners: tuple[str, ...] = ()


SPEC = json.loads((Path(__file__).with_name("event_opcodes.json")).read_text())

FIXED = {int(key, 16): FixedOpcode(value["name"], value["format"], tuple(value["fields"])) for key, value in SPEC["fixed"].items()}
TYPED = {int(key, 16): TypedOpcode(value["name"], tuple(value["fields"]), tuple(value["shifts"]), tuple(value["owners"]))
         for key, value in SPEC["typed"].items()}
PAIR = {int(key, 16): (value["name"], tuple(value["fields"])) for key, value in SPEC["pair"].items()}
EXTENDED = {int(key, 16): (value["name"], tuple(value["fields"])) for key, value in SPEC["extended"].items()}
OWNER_FIELDS = {int(key, 16): tuple(value) for key, value in SPEC["owner_fields"].items()}
CALCULATIONS = tuple(SPEC["calculations"])
FIELD_COMMANDS = tuple(SPEC["field_commands"])
MISC_COMMANDS = {int(key, 16): value for key, value in SPEC["misc_commands"].items()}
