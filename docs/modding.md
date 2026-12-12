# Modding

You can change how the game plays with mods. It's early days, so there isn't a lot a mod can do yet, and what's here may still change. A mod can turn on some of the port's switches, it can run Lua scripts that hook into the game, and it can bring a translation of the game's text.

## Using mods

The launcher's Mods button opens the Mods window. It lists every mod in your mods folder, with a checkbox to turn each one on or off, and buttons to move them up and down, add a mod, remove one, and open the mods folder. Mods load when the game starts, so a change counts from the next time you press Play.

A few mods come with lom-native: Always run, Quick fights, No natural healing, Skip movies, Skip or win battles, Japanese balance and Quick room changes. They're turned off to start with. You can turn them on and off, but not remove them.

Order matters. When two mods set the same thing, the one lower in the list wins, and the Mods window says which mod overrides which.

Some mods can also be turned off and on while you play, from the Mods page in the game's menu (F1). The ones that come with lom-native all can, except Japanese balance, which is on or off for the whole time you play. Only mods you turned on in the launcher show up there. Turning one off in F1 keeps it off the next time you play too, until you turn it back on there, and the launcher's Mods window marks it as off in the game's menu. Turning a mod off in the launcher takes it out of F1, and when you turn it back on there it starts on again.

If the game won't load a mod, the Mods window grays it out and says why. The same goes for the game: it says so on screen when it starts, and the reason is in the log.

Some mods use a number called a seed, so the same seed always gives the same game. While one of those is on, the Mods window has a Seed box. A new game starts with the seed in it, so you can play one someone gave you, and if you leave it empty each new game gets its own. A game keeps its seed in its saves, so changing the box never changes a game you've already started. The Mods page in the game's menu (F1) shows the seed of the game you're playing.

A mod can bring a translation, a language pack. Turn it on in the launcher, and its language shows up in the Language row on the General page of the game's menu (F1), where you pick it.

A mod that runs scripts can change the game in ways your normal saves shouldn't see. So while one is on, your saves go in a folder of their own inside your save folder, one for each set of those mods. Turn them off and you're back to your normal saves.

## Making a mod

A mod is a folder with a `mod.json` in it, and the folder's name has to be the mod's id. To try one out, put the folder in your mods folder (or use Add mod... in the Mods window, which copies it in) and turn it on.

```
author.hard-mode/
    mod.json
    scripts/
        main.lua
        helpers.lua
```

### mod.json

```json
{
  "id": "author.hard-mode",
  "name": "Hard mode",
  "version": "1.0.0",
  "author": "Your name",
  "description": "No healing after fights, and every fight costs you 50 lucre.",
  "game": ["SLUS-01013", "SLPS-02170"],
  "api": 1,
  "switches": {
    "no_natural_healing": true
  },
  "scripts": ["scripts/main.lua"]
}
```

| Field | | What it is |
|---|---|---|
| `id` | needed | The mod's id. It has to match the folder's name. |
| `name` | needed | The name the Mods window shows. |
| `version` | needed | Three numbers, like `1.0.0`. |
| `game` | needed | The disc it's for: `"SLUS-01013"` (the North American version), `"SLPS-02170"` (the Japanese one), or a list of both. |
| `api` | needed | The mod API it was made for. See below. |
| `author` | | Who made it. |
| `description` | | A sentence or two about it, for the Mods window. |
| `switches` | | Switches it turns on or off. |
| `scripts` | | The Lua files it runs, in order, each one a path inside the mod's folder. |
| `in_game_toggle` | | `true` to give it a switch in the Mods page of the game's menu (F1). |
| `options` | | Settings the player can choose in the Mods page of the game's menu (F1). See below. |
| `seed` | | `true` if it needs a seed. See below. |
| `text` | | A translation of the game's text. See [Language packs](#language-packs). |
| `requires`, `optional`, `incompatible`, `load_after` | | How it goes with other mods. See below. |

### Ids and versions

An id is lowercase letters, digits, dashes and dots, up to 64 characters, and it starts and ends with a letter or a digit. If you're going to share your mod, I'd name it `yourname.modname`, so it doesn't clash with someone else's mod that happens to have the same name.

A version is three numbers, like `1.2.0`. Other mods can ask for a version of yours, so raise the first number when you change something they might depend on, the second when you add something, and the third when you fix something.

### Switches

A switch changes one rule of the game. A mod sets it with `true` or `false`, and it stays that way while the mod is on. Switches aren't settings, so the only way to change one is with a mod.

| Switch | What it does |
|---|---|
| `always_run` | You run without holding the run button, and holding it makes you walk. |
| `skip_battle_results` | Fights go straight back to the field, skipping the results window, except when someone learns an ability or technique. |
| `no_natural_healing` | Hit points don't come back after fights, over time or on the next screen, only from items, techniques, pets and leaving a dungeon. Someone who fell in a fight gets back up with 1 HP. |
| `skip_movies` | Every movie is skipped, the full-screen ones and the ones that play inside a scene. The game carries on as if it had played. |
| `skip_battles` | Every fight is won as soon as it starts, bosses too. The monsters are defeated the way the game's own scripts defeat them, so drops and story events still happen. |
| `win_regular_battles` | Like `skip_battles`, but only for fights without a boss in them. |
| `win_boss_battles` | Like `skip_battles`, but only for fights with a boss in them. |
| `no_regular_battles` | Walking into monsters doesn't start a fight, unless a boss is with them. Fights the story starts still happen. |
| `no_continue` | The game over screen has no Continue, only the title screen. |
| `continue_from_entrance` | Continue takes you back to the first screen since you came in from the world map or loaded your save, with everything since then undone and the party's hit points full. |
| `continue_without_healing` | Continue tries the screen again with the hit points the party came into it with, not full ones. |
| `japanese_balance` | The North American version plays with the Japanese version's combat and item numbers: monsters level up faster, have the Japanese stats and drops, stats count for more in attack and defense, weaknesses count for less, techniques hit harder, pets' armor protects them, and forging and tempering use the Japanese numbers and costs. It only works on the North American version. |
| `quick_room_changes` | Walking onto an exit to the next screen doesn't fade through black: the last picture of the old room dissolves straight into the new one. With widescreen off it's a quick fade instead. Cutscenes, conversations and the world map keep their own fades. |
| `get_up_with_quarter_hp` | With `no_natural_healing`, someone who fell in a fight gets back up with a quarter of their hit points instead of 1. |
| `battle_rewards_feed` | The experience, lucre and items you pick up in a fight come up in the bottom right corner as you get them, a line each next to the crystal, coin or sack you picked up, and fade away after a few seconds. Getting more of something adds to its line. Goes with `skip_battle_results`, so you still see what a fight gave you. |

A mod that only sets switches doesn't need any scripts. The ones that come with lom-native are like that. A mod, or one of its choices, can set more than one: in Skip or win battles, winning regular fights instantly turns on `win_regular_battles` and `skip_battle_results`, so those fights don't stop for a results window.

### Scripts

Scripts are Lua 5.4. Each one in `scripts` runs once when the game starts, and that's where you set up what should happen later, with `lom.on`.

```lua
local helpers = require("helpers")

lom.on("battle_end", function()
    if not lom.spend_money(50) then
        lom.log("couldn't pay for the fight")
    end
end)

lom.on("scene_enter", function(scene)
    lom.log("entered scene", scene)
end)
```

They run in a box. They get Lua's basic functions and its `string`, `table`, `math`, `utf8` and `coroutine` libraries, but not `io`, `os`, `debug`, `package`, `load`, `loadfile`, `dofile` or `string.dump`. So a mod can't read or write your files or start programs. `require("a.b")` loads `scripts/a/b.lua` from your own mod and nowhere else. `print` writes to the game's log, like `lom.log`.

`math.random` gives the game's own random numbers, and `math.randomseed` isn't there. That way a recording of a play session replays your mod exactly as it happened. If you need random numbers of your own, use `lom.random(seed)` instead (see Seeds below), so you don't change the game's own rolls.

Each mod gets 32 MB of memory, and each call into it can run for 10 million Lua instructions, except `game_start`, which gets 1,000 million. If a script goes past either, or throws an error, that mod's scripts stop, the game says so on screen, and the reason goes in the log. The other mods keep going.

#### Hooks

`lom.on(hook, function)` runs the function at that point in the game. You can add as many as you like, and they run in the order you added them.

| Hook | When | What it gets |
|---|---|---|
| `scene_enter` | The game has entered a scene. | The scene's number. |
| `battle_start` | A fight has started. | Nothing. |
| `battle_end` | A fight has ended, before the results window. | Nothing. |
| `frame` | Every frame the field is running. | Nothing. |
| `game_start` | A new game has started, or a save was loaded, before the field loads anything. | The game's seed, for a mod with `"seed": true`; otherwise `nil`. |
| `file_load` | The game has read a file from the disc, before it uses it. | The file's path and its bytes. Return changed bytes to change it. |
| `artifact_award` | The game is about to give or unlock a land's artifact. | The land. Return another land to give that one instead. |

The last two can change what the game does. Return `nil`, or nothing, to leave it alone. When more than one mod has the same hook, each gets what the one above it returned.

#### The lom calls

| Call | What it does |
|---|---|
| `lom.api` | The mod API this lom-native has, a number. |
| `lom.on(hook, function)` | Runs the function at a hook. |
| `lom.log(...)` | Writes to the game's log, after your mod's id. |
| `lom.switch(name)` | Whether a switch is on right now, `true` or `false`. |
| `lom.scene()` | The scene the game last entered, or `nil` before the first one. |
| `lom.money()` | The party's lucre. |
| `lom.add_money(amount)` | Gives the party lucre, up to the game's maximum. Returns whether any was added. |
| `lom.spend_money(amount)` | Takes lucre when the party has more than that, like a shop does. Returns whether it was spent. |
| `lom.party()` | The party members who are there, each a table with `slot` (0 to 2), `hp` and `max_hp`. |
| `lom.heal(slot, amount)` | Gives a party member back hit points, up to their maximum. Someone at 0 stays down. Returns whether they were healed. |
| `lom.game()` | Which disc it is: `"SLUS-01013"` or `"SLPS-02170"`. |
| `lom.seed()` | The seed of the game being played, for a mod with `"seed": true`, or `nil`. |
| `lom.option(id)` | The id of the choice one of your mod's options is on. See Options in F1 below. |
| `lom.disc_file(path)` | A file from the player's disc, as a string of bytes, or `nil` when there's no such file. |
| `lom.disc_files(folder)` | The paths of the files in a disc folder and the folders under it, sorted. Leave out the folder for the whole disc. |
| `lom.unpack(bytes)` | Unpacks a file the game keeps compressed on the disc, the way the game does. |
| `lom.bytes(bytes)` | A copy of some bytes that you can change in place. See below. |
| `lom.random(seed)` | A random number generator of your own. See Seeds below. |
| `lom.edit(path, offset, size, value)` | Plans a change to a file, made each time the game reads it. Only in `game_start`. See Planning edits below. |
| `lom.scenes` | Reads the game's scene files for you, and finds them by number. See Reading scene files below. |
| `lom.overlay`, `lom.items`, `lom.lands`, `lom.text` | Read tables from the game's code files, its items and the item records weapons and armor are kept in, its lands' artifacts, and its text. See Tables, items and text below. |

The calls that read or change the game (`money`, `add_money`, `spend_money`, `party` and `heal`) only work inside a hook, while the field is running. Calling one when a script first runs is an error.

### Changing the game's data

Most of what's in Legend of Mana, like what's in the chests, what monsters drop, what shops sell, which artifacts events give and where doors lead, is data the game reads from the disc. A mod can change it as the game reads it, with the `file_load` hook. Nothing on the disc changes, and turning the mod off gives you the game back.

```lua
lom.on("file_load", function(path, bytes)
    if path == "ANA/MAPINFO/BON_1F00.IMG" then
        local file = lom.bytes(bytes)
        file:u16(0x1234, 21)
        return file
    end
end)
```

A few things to know:

- `file_load` gets each file the way the game gets it. Most files are just as they are on the disc. The ones the game keeps compressed, like the overlays in `BIN`, come unpacked. `lom.disc_file` always gives you the disc's own bytes, so use `lom.unpack` on one of those to match.
- A file has to keep its length. If you return bytes of another length, your mod stops.
- Mods see the disc's own layout. If you use the Remaster's text, it's put in after the mods.
- Paths are as they are on the disc, with forward slashes, like `ANA/MAPINFO/BON_1F00.IMG`. Scripts can only read the disc, nothing else.
- The North American and Japanese discs don't have everything in the same place, so check `lom.game()` if you use offsets.

`lom.bytes` is for the editing. `b:u8(offset)`, `b:u16(offset)` and `b:u32(offset)` read a number, and `b:s8`, `b:s16` and `b:s32` read one that can be negative. Give a second number to write it instead: `b:u16(offset, value)`. They're little-endian, like the PS1, and offsets start at 0, the way file formats are written down, not at 1 like Lua's. `#b` is its length and `b:string()` gives you the bytes back. You can return either the buffer or a string from `file_load`.

The game's code doesn't come from the disc, so a few things it does in code have hooks of their own. Right now that's `artifact_award`, which covers every artifact the game gives or unlocks: the ones events give, and the ones a game starts with. Give the same answer for the same land each time, so the event that gives an artifact names the one it really gives. More hooks like this come when a mod needs them.

### Seeds

A mod that makes random choices of its own, like where things go, needs a seed, so the same seed always gives the same game. Put `"seed": true` in `mod.json`, and lom-native looks after it. It needs `"api": 5`.

- A new game gets the seed the player put in the launcher's Mods window, or a new one if they left it empty.
- The seed is kept in the game's saves, so loading a save gives you its seed back. A game never changes seed.
- Every mod that asks gets the same one. Use it however you like.
- `game_start` gets it, and so does `lom.seed()` from then on.

`game_start` runs before the field loads anything, so it's the place to read what you need from the disc and work out what you'll change. It has a much bigger budget than other hooks for that.

```lua
local plan = {}

lom.on("game_start", function(seed)
    local random = lom.random(seed)
    for _, path in ipairs(lom.disc_files("ANA/MAPINFO")) do
        -- read lom.disc_file(path), and decide what goes where
    end
end)
```

`lom.random(seed)` makes a random number generator of your own, separate from the game's. `r:int(n)` gives a whole number from 1 to n, and `r:int(m, n)` from m to n. `r:float()` gives one from 0 up to 1. `r:shuffle(list)` shuffles a list in place and `r:pick(list)` gives one of its items. It's PCG32, and it'll stay PCG32, so a seed gives the same numbers on every computer and every version of lom-native.

Moving things around can break the story. An event might need an artifact that's now somewhere you can't reach, or a door might lead somewhere you can't get out of. lom-native doesn't know the story's rules yet, so that's up to your mod.

### Reading scene files

Most of what a randomizer moves around is in the scene files, one for each of the game's 930 scenes: its chests and the people in it, the event scripts that give items and artifacts and lead through doors, its monsters and what they drop, and its shops. `lom.scenes` reads them for you, so you don't have to work out the format in Lua. It needs `"api": 6`.

| Call | What it does |
|---|---|
| `lom.scenes.read(bytes)` | Reads a scene file into tables. Gives back `nil` and the reason for bytes that aren't one. |
| `lom.scenes.facts(bytes)` | Only a scene's `chests`, `doors`, `artifacts`, `monsters`, `rewards`, `shops` and `resources` (see below), without everything else `read` gives. Much smaller, for reading every scene. |
| `lom.scenes.path(number)` | Where a scene's file is on the disc, by the number the game uses for it (the one `scene_enter` gets), or `nil`. |
| `lom.scenes.number(path)` | The other way round: a scene's number from its path, or `nil` for a file that isn't a scene. |
| `lom.scenes.paths()` | Every scene's path, in order, so the first one is scene 0's. |
| `lom.scenes.count` | How many scenes there are. |
| `lom.scenes.layout_fields` | Where each field of a layout record is, from the record's start: `control`, `condition_variable`, `condition_minimum`, `condition_maximum`, `position`, `source`, `enabled_events` and `scripts`. |

What `read` gives you is the file as it is, decoded but not interpreted, and everything in it has the offset it's at in the file, so you can change it with an edit:

- `sections`: each part of the file by name (`layout`, `event_scripts`, `strings` and so on), with its `offset` and `size`.
- `resources`: the scene's resources, like its monsters, shop lists and text, in the order they're in the file. Each has its `offset`, `size`, the `id` it starts with (`nil` for an empty one), its `kind`, like `"battle"` or `"shop_lists"` (`"unknown"` for an id nothing knows yet), and the `slots` of the resource directory that point at it, counted from 0. Two slots can share one.
- `layout`: one table for each layout record, which is what puts an actor or a chest in the scene. Each has the record's `index` (from 0, the way the game counts them), its `offset`, and its fields: `control`, `kind`, `condition_variable`, `condition_minimum`, `condition_maximum`, `position`, `x`, `z`, `source`, `enabled_events` and `scripts`. `scripts` is a Lua list, so the format's slot 0 is `scripts[1]`.
- `scripts`: the event scripts, decoded the way the game's event interpreter reads them. `scripts.instructions` is every instruction the scripts can reach, in file order. Each has its `offset`, `size`, `opcode` and `command`, like `"change_scene"`, and its `operands` by name. Each operand has its `value` (or the variable it names, as `reference`), how it's stored as `encoding`, and the `offset` and `size` of its bytes. Instructions also say where they can go next, as `successors`, and a switch has its `cases`.
- Also under `scripts`: `entries` is the directory the game starts scripts from, `variables` is every variable the scripts name, `undecoded` is the bytes nothing reaches, and `diagnostics` says why anything that should have decoded didn't.

It also works out what the scene means for a randomizer, and these come from `lom.scenes.facts` too, along with `resources`:

- `chests`: each of the game's common chests. Each has its layout `record` (from 0), the record's `offset`, `x` and `z`, and what it holds as `contents`, which is also `item` or, for a chest of lucre, `money`. `contents_at` is where that is, to edit it. `chest_id` is the chest's own number: the same chest can be placed in more than one version of a room, and opening it in one empties it in all of them. `kind` is `"loot"` when one of the chest's scripts hands over what's in it, or `"quest"` when none does and an event decides what happens. `reward` is `"item"` or `"money"` for loot. `givers` are the offsets of the instructions that hand it over.
- `doors`: every instruction that changes scene. `scene` is where it leads, `battle` is whether it's a way into a fight, and `spawn` is where you come in. `scene_id` is the scene with the battle flag, as it's stored. Each one's bytes are at `scene_at`, `spawn_at`, `object_at` and `audio_at`. Many doors store a spawn of 0 or 1 without any bytes for it, and then `spawn_at.size` is 0, so it can't be changed by an edit. `entries` are the directory entries whose scripts reach the door.
- `artifacts`: every instruction that makes a land's artifact available, with the `land`, where it's stored as `land_at`, and the `entries` that reach it. The `artifact_award` hook is the easier way to swap artifacts, since it also covers the ones the game gives in code.
- `monsters`: the monsters in the scene's battle resource. Each has its `index` (from 0), `offset`, `size`, `id` and `name`, which is only there when it's plain ASCII, like on the US disc. `name_at` is where the name's bytes are, and `lom.text` turns them into text on either disc. Every scene has its own copy of its monsters, so a Rabite's drops are in each scene that has a Rabite. To change what a monster drops everywhere, change it in each one, matching on `name` or `id`.
- Each monster has eight `drops`, its drop slots. Each has its `slot` (from 0), the `offset` of its two bytes (the `handler`, then its `value`), and `kind`, which says what the handler does:
  - `"inventory_item"`: drops the item `item`, stored at `item_at`. This is the one most randomizers want.
  - `"template_item"`: drops a whole item record, the `reward` (one of the scene's `rewards`) whose key is the monster's `id` times 16 plus the drop's value. The key is `key`.
  - `"experience_and_money"`: scatters `experience_pickups` and `money_pickups`.
  - `"restore"`: leaves a restore, a big one with a `half_restore_chance` out of 256.
  - `"no_drop"`: nothing.

  When a monster's beaten the game picks one slot: the first half the time, the second a quarter of the time, and so on, and the last slot taking part gets whatever's left. How many slots take part grows with the monster's level, so the later slots are the rare drops.
- `rewards`: the item records `template_item` drops hand over, each under a `key`, stored at `key_at`. `item_at` is the whole 64-byte item record, and `name` is its name when it's plain ASCII.
- `shops`: the scene's shop lists, which is what a shopkeeper sells. Each has its `index` (from 0, the way the scripts number them), `offset`, `count` and `items`. Each item is a 4-byte word at `offset`: the `item`, whether it's `generated`, and its `price`. `item_at` is the item's own byte. A generated item is one of the scene's item templates, which is how the equipment shops sell their materials, and `template_at` is where that template's 64-byte record is. `opened_by` are the `open_shop` instructions that open the list, each with its `offset`, `opcode` and `price_scale`, stored at `price_scale_at`.

  Two lists can share entries, so the same entry, at the same `offset`, can turn up in more than one list. If you change what shops sell, change each entry once.

  Every shop on both discs is opened by opcode `0x4F` with a price scale of 16, and with that opcode you pay the price times the scale divided by 8, so twice the price. For a generated item it works the price out from the template instead, and the stored price does nothing.

This one logs every item a monster can drop, scene by scene.

```lua
for _, path in ipairs(lom.scenes.paths()) do
    local facts = lom.scenes.facts(lom.disc_file(path))
    for _, monster in ipairs(facts and facts.monsters or {}) do
        for _, drop in ipairs(monster.drops) do
            if drop.kind == "inventory_item" then
                lom.log(path, monster.name or monster.id, "drops item", drop.item, "stored at", drop.item_at.offset)
            end
        end
    end
end
```

And this one finds the doors in a scene from its instructions, which is what `doors` does for you.

```lua
local scene = assert(lom.scenes.read(lom.disc_file(lom.scenes.path(16))))
for _, instruction in ipairs(scene.scripts.instructions) do
    if instruction.command == "change_scene" then
        local to = instruction.operands.scene_id
        lom.log("a door to scene", to.value, "stored at", to.offset)
    end
end
```

Reading every scene in `game_start` fits easily in its budget, and takes about 5 MB of your mod's memory at most, as long as you don't keep them all.

The reading is the same code the port's own tests check against the repo's Python tools on every scene file of both discs. The names of things come from the format, and they only ever get added to, so a mod that uses them keeps working.

### Tables, items and text

Some of what a randomizer changes isn't in the scene files but in the game's code files in `BIN`, which the game unpacks as it loads them. These need `"api": 6` too.

`lom.overlay.table(name)` reads one of the game's tables there, by a name I picked for mods, so it keeps working when the code's own names change. `lom.overlay.names` lists them:

| Name | In | What it is |
|---|---|---|
| `monster_levels` | `BIN/FIELD.BIN` | The monsters' level for each rank, 64 of them. The rank is one and a half times the lands you've placed, or how far the land is from home, depending on the fight. Each entry has a `level`. |
| `drop_slots` | `BIN/FIELD.BIN` | The last drop slot that can come up when a monster's beaten, counting from 0, for each 16 levels (1 to 15, 16 to 31, and so on). Each entry has a `last_slot`. Raise it and rarer drops come up sooner. |
| `land_essences` | `BIN/WMAP.BIN` | Each of the 64 lands' eight `essences` levels, a list, and its `flags`. |

A table has its `path`, the `offset` and `size` of the whole table, its `count`, `entry_size` and `entries`. Each entry has its `index` (from 0), its `offset` and its values. `fields` says where each value is from the start of an entry, with its `offset`, `size` and `count`. It's what the disc has, before any mod's edits. Offsets are in the file unpacked, which is what `lom.edit` and `file_load` use, and they're different on the two discs, so always take them from the table.

```lua
lom.on("game_start", function(seed)
    local levels = assert(lom.overlay.table("monster_levels"))
    for _, entry in ipairs(levels.entries) do
        lom.edit(levels.path, entry.offset, 1, math.min(99, entry.level * 2))
    end
end)
```

With Japanese balance on, the North American game takes its monster levels from the Japanese version's numbers instead, so a change to `monster_levels` does nothing there.

`lom.items.list()` gives you all 256 items the game has, the ones chests, drops and shops give by number. Each has its `id` (from 0), `name`, `kind`, `spare` and `name_at`, where its name is in `lom.items.path`. Call it once and keep what it gives you, since it reads FIELD each time. The kinds follow the game's own lists, and `lom.items.kinds` has each one's `first` and `last` id:

| Kind | Ids | What they are |
|---|---|---|
| `material` | 0 to 63 | What weapons, armor and instruments are made of: metals, woods, hides, scales, bones, fabrics and stones |
| `coin` | 64 to 79 | The elemental coins |
| `stone` | 80 to 87 | The element stones and crystals |
| `seed` | 88 to 95 | Seeds |
| `produce` | 96 to 132 | Fruit and vegetables, which also color equipment |
| `meat` | 133 to 143 | Meat |
| `secondary` | 144 to 255 | Everything else tempering uses: claws, eyes, feathers, oils, breaths, powders and so on |

Not every id is a real item. Some are spares the game never gives. On the North American disc they repeat the name of the real one after them (there are six Orihalcon and twelve Mercury) or are `"----------"`, and on the Japanese disc they have made-up names. `spare` is `true` for those, so leave them out of anything you hand out. Greenball Bun and Tako Bug (252 and 253) aren't spares, but no chest, drop or shop gives them either.

Weapons, armor and instruments aren't items like these. Each one is a 64-byte item record of its own, like the ones monsters drop (`rewards` in a scene) and the ones equipment shops make their wares from (a shop item's `template_at`). `lom.items.record(bytes, offset)` reads one, from `offset` (from 0, and 0 if you leave it out), and gives `nil` and the reason when there aren't 64 bytes there. It follows the record as the game has it:

- `name`, when it has one, and `info`, the word that holds its `category` (`"weapon"`, `"armor"`, `"instrument"` or `"other"`), its `type` and its `material`, the material's item id.
- `levels`, the eight levels it's been raised by, and `modifiers`, eight more numbers from 0 to 15, both lowest first. `specials` are its four special ids.
- A weapon's `power` and six `stats`, armor's four `defense` values, or an instrument's `spirit`, `spell` and `power`. These are the 8 bytes at `derived`, which you get as bytes too.
- `status_flags`, `element_flags`, `effect`, its four `attributes`, `value` and `key`.

`lom.items.record_fields` says where each part is from the record's start, as `offset` and `size`, so you can plan an edit to one. In `info` the category is bits 8 and 9, the type bits 10 to 15 and the material bits 16 to 21. The game works out a record's values when it makes the item, partly with scripts of its own, so if you change a record's material, its values don't change with it. You have to work them out yourself.

`lom.lands.list()` gives you the game's 64 lands, by the number the `artifact_award` hook and `artifacts` use. Each has its `land` (from 0), its `artifact`'s name and the `help` line the game shows for it, with `artifact_at` and `help_at`, where they are in `lom.lands.path`. `spare` is `true` for a land with no artifact. Some of those still have a name, so go by `spare`. Land 0 is home, the Mailbox a new game starts with.

`lom.text(bytes, offset, size)` turns the game's text into UTF-8, like a name from a scene file. It reads up to the 0 that ends it; `offset` (from 0) and `size` say where in `bytes` to look, and default to all of it. On the US disc letters are themselves and its shorthand codes are their words; on the Japanese disc each code goes through the game's own character chart, so names come out in Japanese. Anything else, like a control code, comes out in braces as hex, like `{01}`.

```lua
local path = lom.scenes.path(420)
local file = lom.disc_file(path)
for _, monster in ipairs(lom.scenes.facts(file).monsters) do
    lom.log(lom.text(file, monster.name_at.offset, monster.name_at.size))
end
```

These are checked the same way as the scene files: on both discs, against the repo's Python tools, and by a test that plans edits from these offsets and checks the game's own tables change when FIELD and WMAP load.

### Planning edits

`lom.edit` is the easier way to change the game's data. Rather than changing each file in `file_load`, you say in `game_start` what to change, and lom-native makes the change every time the game reads that file during the game. It needs `"api": 6`.

This one changes slot 4 of the first layout record in the scene file for the main room of your home. For a chest, that slot is the item in it.

```lua
lom.on("game_start", function(seed)
    local scene = assert(lom.scenes.read(lom.disc_file("ANA/MAPINFO/MHM_RM00.IMG")))
    local record = scene.layout[1]
    lom.edit("ANA/MAPINFO/MHM_RM00.IMG", record.offset + lom.scenes.layout_fields.scripts + 4 * 2, 2, 0x0021)
end)
```

- `lom.edit(path, offset, size, value)` writes a number of 1, 2 or 4 bytes, little-endian. `lom.edit(path, offset, bytes)` writes the bytes of a string, for anything else.
- Offsets are in the file as `file_load` gets it, which for the overlays in `BIN` is unpacked.
- Edits only work in `game_start`. Each new game, or each save that's loaded, starts with none, so plan them again there every time.
- Your own edits can go on top of each other, and the later one wins. If your edit touches bytes another mod already edited, your mod stops, and the log names the other mod. Each of you would only have done half of what you meant.
- If an edit doesn't fit in the file when the game reads it, your mod stops and none of your edits to that file are made.
- Your edits are made before your `file_load` hook sees the file. When your mod stops, or the player turns it off in F1, its edits aren't made any more.
- The log says how many edits each mod planned.

### An example: shuffling chests

Here's a whole mod that shuffles what's in the game's chests, using a seed so the same seed gives the same game. Its `mod.json` needs `"api": 6` and `"seed": true`.

```lua
lom.on("game_start", function(seed)
    local random = lom.random(seed)
    local places, items, chests = {}, {}, {}

    for _, path in ipairs(lom.scenes.paths()) do
        local facts = lom.scenes.facts(lom.disc_file(path))
        for _, chest in ipairs(facts and facts.chests or {}) do
            if chest.kind == "loot" and chest.reward == "item" then
                places[#places + 1] = {path = path, chest = chest}
                if not items[chest.chest_id] then
                    items[chest.chest_id] = chest.item
                    chests[#chests + 1] = chest.chest_id
                end
            end
        end
    end

    local shuffled = {}
    for i, id in ipairs(chests) do shuffled[i] = items[id] end
    random:shuffle(shuffled)

    local new_item = {}
    for i, id in ipairs(chests) do new_item[id] = shuffled[i] end

    for _, place in ipairs(places) do
        local at = place.chest.contents_at
        lom.edit(place.path, at.offset, at.size, new_item[place.chest.chest_id])
    end
end)
```

It shuffles by `chest_id`, so a chest placed in more than one version of a room holds the same thing in all of them. It leaves quest chests and chests of lucre alone. Reading every scene this way takes a couple of seconds at most in `game_start`.

### A switch in F1

With `"in_game_toggle": true`, your mod gets a switch in the Mods page of the game's menu, named after it, with its description as the help line. It needs `"api": 3`. When the player turns it off there, your switches stop counting and your hooks stop being called, until they turn it back on. Your scripts keep their state in between, they just don't get called. The game records it, so a replay of a play session plays it back the same way.

### Options in F1

A mod can give the player settings to choose in the Mods page of the game's menu. Each option is a row there, under the mod's switch if it has one, showing the choice it's on. Left and right go through the choices. Each choice can turn on its own switches, on top of the mod's, and your scripts can ask which one it's on with `lom.option(id)`, which gives the choice's id. The player's choice is saved with their other settings and kept for next time. Options need `"api": 4`, and `lom.option` needs `"api": 6`.

```json
"options": [
  {
    "id": "game_over",
    "name": "After a game over",
    "description": "What Continue does when the party falls.",
    "default": "entrance",
    "choices": [
      { "id": "entrance", "name": "Back to the entrance", "switches": { "continue_from_entrance": true } },
      { "id": "no_continue", "name": "No Continue", "switches": { "no_continue": true } }
    ]
  }
]
```

An option needs an `id`, a `name` and two or more `choices`, each with its own `id` and `name`. Ids are lowercase letters, digits and underscores, starting with a letter. `description`, on the option or a choice, is the help line F1 shows for it. `default` is the id of the choice it starts on, the first one if you leave it out. If the player turns your mod off in F1, its options stop counting too. `lom.option` errors for an id your `mod.json` doesn't have.

Some choices have to stay the same for a whole game, like what a randomizer moves around. With `"per_game": true` on an option, a new game takes the choice the option's on and keeps it in its saves, the way it keeps its seed. Loading a save gives you its choice back, and its switches with it. The player can still change the option in F1, but only for new games, and F1 says which choice the game they're playing keeps. A save from before the option existed gets the one F1 is on when it loads, and keeps that. It needs `"api": 6`.

No natural healing, which comes with lom-native, has two: what Continue does after a game over, and how much a party member who fell in a fight gets back up with.

### Language packs

A language pack is a mod that brings a translation of the game's text. It works on the North American version, with or without the Remaster. When it's on, its language shows up in the Language row on the General page of the game's menu (F1), next to the PS1's own text and, if you have the Remaster, its languages. The player picks it there, and the choice is kept. If they turn the mod off, the game goes back to the PS1's text until it's on again.

The easiest way to start is from the game's own English, which lom can write out as a pack:

```
lom --export-text path/to/yourname.text-pt-br /path/to/extracted/disc
```

It needs the North American disc as an extracted folder, the same one `lom` takes when you run it without the launcher (or set `LOM_DISC_PATH` and leave it off). It makes the mod's folder, so the folder's name has to be a mod id, and it won't touch one that already has a `mod.json`. Inside you get a `mod.json` and `text/en.json`, with every string a pack can change: the dialogue, the menus, the shops, item and ability names, the encyclopedia and the rest. Rename the file, change the `text` part of `mod.json` to your language, and translate.

```json
{
  "id": "yourname.text-pt-br",
  "name": "Português (Brasil)",
  "version": "1.0.0",
  "game": "SLUS-01013",
  "api": 7,
  "in_game_toggle": true,
  "text": {
    "file": "text/pt-BR.json",
    "language": "pt-BR",
    "name": "Português (Brasil)",
    "item_names": "{type} de {material}"
  }
}
```

| Field | | What it is |
|---|---|---|
| `file` | needed | The strings, a `.json` file inside the mod's folder. |
| `language` | needed | The language's tag, like `pt-BR`, `it` or `es-419`. Two packs for the same language don't both show up: the one lower in the Mods window wins. |
| `name` | needed | The language's name, as the Language row shows it. |
| `item_names` | | How a made item's name goes together, with `{material}` and `{type}` in it once each. Leave it out for `"{material} {type}"`. |

The file is the tables of strings, each a key and its text:

```json
{
  "itemname": {
    "itemname_27": "Fóssil"
  },
  "mon_sh00": {
    "13": "Bem-vindo à loja de magia!"
  }
}
```

The tables are named the way the Remaster names its own, so the same layout works for both. A scene's table is named for its file (`mon_sh00` is `ANA/MAPINFO/MON_SH00.IMG`), with its strings numbered from 0. The game's words are in tables like `itemname`, keyed by their number in hex. The encyclopedia's pages are in `jt`. The names of the weapons, armor and instruments you buy or find are in `wpn`, `arm` and `ist`, and the materials and types a made item's name comes from are in `name`. Anything you leave out stays the game's English, so you can work through it a bit at a time.

A few things to know as you translate:

- Keep the marks and tags where they are. `\n` starts a new line. ▲, ▽ and ● wait for a button, and ★ is a short pause. ◎ comes before each choice, and a line with a different number of choices from the English stays English. 【主人公】, 【ＮＰＣ】 and the like are names the game fills in. `<color_N>` and `<color_clear>` change the text's color. `<ps1_XX>` is a code with no character of its own, so leave it as it is.
- An encyclopedia page is paragraphs, each ending in ▼, and an empty one leaves a blank line. The game lays the page out again in its 12 lines, around its picture. A page that doesn't fit stays English.
- The game can draw the letters Western European languages use: á, à, â, ä, ã, é, ñ, ç, ß, œ, æ, ¡, ¿, ª, º, « » and so on, curly quotes, dashes and …. Japanese, Korean, Chinese and other alphabets don't work in a pack yet. A string with a letter it can't draw stays English.
- The English file joins a made item's words with no space ("MenosKnife"), and spells the bought and found ones the same way ("LorantKnife"), because that's how the disc has them. Yours don't have to be squeezed like that, so use spaces.
- To see what didn't make it, check your pack (below). While you play, `LOM_REMASTER_TEXT_LOG=1` puts the same reasons in the log as the game comes to them.

To check your pack against the game:

```
lom --check-text path/to/yourname.text-pt-br /path/to/extracted/disc
```

It reads your `mod.json` and strings the way the game does, then puts every string through the game the way it gets shown, in a second or so. It lists each one that would stay English and why: a letter the game can't draw, a tag or a name it doesn't know, a different number of choices from the English, an encyclopedia page that doesn't fit, an item's name with a new line in it. It also lists strings whose table or key the game doesn't have, which is usually a typo, since the game never shows those. Last, it says how many of the game's strings your pack doesn't have yet. It checks the encyclopedia's pages laid out beside the PS1's pictures; with the Remaster's HD encyclopedia on, the pictures are a little different, so a page that only just fits might not.

```
mon_sh00 "0": the game can't draw “ş” (U+015F)
bon_b000 "5": it has 3 choices (◎) and the game's has 2
jt "jt0001.mes": it doesn't fit in page 1's 12 lines
nosuch "1": the game has no string with this table and key, so it's never shown

Checked text/pt-BR.json, 24070 strings in pt-BR, against the game's 24243.
3 stay English and 1 isn't used by the game, listed above.
178 of the game's strings aren't in the pack, so they stay English too.
```

### Working with other mods

A mod can say how it goes with other mods. The game and the launcher both check this, and the order in the Mods window never changes because of it. The player decides the order, and gets told when something's off.

```json
{
  "id": "author.hard-mode",
  "name": "Hard mode",
  "version": "1.2.0",
  "game": "SLUS-01013",
  "api": 2,
  "requires":     { "author.core": ">=1.0.0 <2.0.0" },
  "optional":     { "someone.better-ui": ">=2.1.0" },
  "incompatible": { "someone.easy-mode": "*" },
  "load_after":   ["someone.music-pack"]
}
```

- `requires`: mods yours can't run without. If one isn't on, or its version isn't in the range, your mod is refused, and the player sees why.
- `optional`: mods yours works with when they're on. If one is on at a version outside the range, the player gets a note that they may not work together.
- `incompatible`: mods yours can't be on with. If both are on, the launcher won't start the game until the player turns one of them off.
- `load_after`: mods that should be above yours in the list. If one is below it, the player gets a note.

A version range is `*` for any version, or one or more comparisons separated by spaces, all of which have to be true: `>=1.2.0 <2.0.0`, `>1.0.0`, `<=1.9.9`, or just `1.2.3` for exactly that version.

These four need `"api": 2`. A mod that uses them with `"api": 1` is refused, so an older lom-native can't load it and quietly skip its rules.

### The mod API version

`api` says which mod API your mod was made for. Each new version of the API only adds things, so a mod made for an older one keeps working. A mod that asks for a newer one than the lom-native it's on gets refused, with a note that it needs a newer lom-native. Right now there are seven:

- `1`: switches, scripts, the first four hooks and the first ten lom calls above.
- `2`: also `requires`, `optional`, `incompatible` and `load_after`.
- `3`: also `in_game_toggle`.
- `4`: also `options`.
- `5`: also `seed`, the `game_start`, `file_load` and `artifact_award` hooks, and `lom.game`, `lom.seed`, `lom.disc_file`, `lom.disc_files`, `lom.unpack`, `lom.bytes` and `lom.random`.
- `6`: also `lom.edit` and `lom.scenes`, with the chests, doors, artifacts, monsters and their drops, and shops in a scene, `lom.overlay`, `lom.items` with item records, `lom.lands` and `lom.text`, and `lom.option` and `per_game` options.
- `7`: also `text`, for a language pack.

Use the lowest one that has everything your mod needs.

## When something's wrong

Everything about mods goes in the game's log, which Help > Open logs folder in the launcher opens. Each mod's line starts with its id: what was loaded and at which version, why one was refused, why a script stopped, and whatever your scripts wrote with `lom.log` or `print`.

The Mods window shows the same reasons before you play, so it's the quickest place to check a mod's `mod.json` is right.

## Sharing a mod

Zip up the mod's folder. Whoever gets it can unzip it into their mods folder, or use Add mod... in the Mods window and pick the unzipped folder. If they already have a mod with that id, the launcher asks before replacing it.
