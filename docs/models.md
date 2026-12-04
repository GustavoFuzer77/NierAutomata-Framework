# Character and NPC models

Model ids, meshes and bone counts seen in the running game (build `0x6AC89519`), kept for future skin / model swap
work. Everything here was read from runtime memory with the framework (`entity:get_meshes()`, `get_bones()`,
`get_motion()`) and Cheat Engine; no game asset file was opened.

- **Model id**: `cObj+0x5B8` (`sdk::offsets::cObj::model_index`).
- **Naming** (from code): the game builds a model's file path with `+0x84AAC0`: `"%s\%s%04x%s"` = prefix, prefix,
  `id & 0xFFFF`, `.dat` / `.dtt`, the prefix coming from a 12-entry table at `+0xF64980` keyed by `id & 0xFFFF0000`:
  `0x1` pl, `0x2` em, `0x3` wp, `0x4` et, `0x5` ef, `0x6` es, `0x7` it, `0x9` sc, `0xA` um, `0xC` bg, `0xE` bh, `0xF` ba
  (`0x11020` = `pl1020`, `0x12021` = `pl2021`, `0xF0150` = `ba0150`). Matches every motion prefix seen live.
- **Meshes**: a `+` in the game was visible, `-` hidden. Outfits and NPC looks are combinations of meshes of one model
  (see `nier.player.set_costume`).
- **Motions**: NPCs often reuse another model's motion set (Bunker NPCs play `pl0000_e0xx`, camp members `pl1020_e0xx`).

## Playable characters

| Who | Class | Model id | Bones | Meshes |
|---|---|---|---|---|
| 2B | `Pl0000` | `0x10000` | 198 | Body, Hair, Eyelash, Skirt, Eyemask, Feather, Broken, facial_normal, facial_serious, Armor_Body, Armor_Head, DLC_Skirt, DLC_Broken, DLC_Body |
| 9S | `Pl0000` | `0x10200` (`0x10203` also tested by the code) | 114 | Pants, Body, Leg, Eyemask, Eyelash, Eyelash_serious, facial_normal, facial_serious, mesh_es0200, mesh_es0201, mesh_es0202, mesh_es0206, mesh_pl0200, and a DLC_ copy of Pants, Body, Leg and the five mesh_* |
| A2 | `Pl0000` | `0x10100` (`0x10101` also tested by the code) | 144 | Hair, Body, facial_normal, Cloth, facial_serious, DLC_Body, DLC_Cloth |

Outfit values (`Pl0000+0x170C4`, all checked in game): 2B `0` normal, `1` DLC, `2` Armor_Body + Armor_Head
(hair and face hidden), `3` Armor_Body only; 9S and A2 `0` normal, `1` DLC.
9S has a second selector at `Pl0000+0x177D8` that switches the `mesh_es02xx` / `mesh_pl0200` meshes (value 0 at the
Resistance Camp, meaning unknown). Any single mesh can be shown or hidden over the outfit with
`entity:set_mesh_visible(name, on)` (validated on 2B: `Eyemask`, `Feather`, `Skirt` over the DLC outfit; a helmet with any
outfit = `Armor_Head` on plus `Hair` and `facial_normal` off, as outfit 2 does).

## Story NPCs

| Who | Class | Model id | Bones | Meshes | Motion seen |
|---|---|---|---|---|---|
| Commander (Bunker) | `NPC` | `0x11020` | 184 | body, facial_normal | `pl1020_0000` |
| Anemone (Resistance Camp) | `NPC` | `0x11030` | 154 | body | `pl1020_e000` |

## Generic NPCs

| Where / who | Class | Model id | Bones | Meshes (variants picked per NPC) |
|---|---|---|---|---|
| Bunker, YoRHa members | `NPC` | `0x12000` | 162 | Head, Eyemask, Eyelash, Hair_000..003, UpperBody_000..003, LowerBody_000..003, Hand_000/001, Deco_000..007, Skirt_000/001 |
| Bunker, operator bodies | `NPC` | `0x12020` | 107 | Body |
| Bunker, their heads / hair (separate entities) | `EmParts` | `0x12021` (106 bones, head), `0x12022` (111, hair), `0x12023` (150, hair) | | head / hair |
| Resistance Camp members | `NPC` | `0x12030` | 123 | main, Head, megane, megane_Lopen, body01..04, hair1..3, manto..manto5, food..food5 |
| Resistance Camp members, second type | `NPC` | `0x12040` | 117 | main, megane, hare, hat, soubi, bag, body, body2..4, manto..manto5, food..food5 |
| Resistance Camp, small NPCs | `NPC` | `0x12050` | 75 | face, megane, main, soubi, bag, here, hige, body1..4, Zakohead (a machine-head mask, seen worn in game) |
| Resistance Camp, one more | `NPC` | `0x12031` | 89 | (not dumped) |
| Resistance Camp, vehicle attachments | `EmParts` (`NPCAttachment`) | `0xF0150` (driver), `0xF0151`, `0xF0152` (mecha) | 1 | driver / mecha |

## Other

| What | Class | Model id | Bones | Meshes |
|---|---|---|---|---|
| Flight unit (prologue ship) | `BehaviorFlightUnit` | `0x10010` | | (motion `pl0010_a500`) |
| Pod | `BehaviorFunnel` | | 77 | Body, Mode_000_face, Mode_001_gatling, Mode_002_laser, Mode_003_rocket, Mode_004_bomb, Mode_005_thunder, Mode_006_radar, Pod001_LaserUnit, Pod002_RocketUnit |

## How to add more

Stand near the characters, log `e:get_class()`, `e:get_motion().name`, `#e:get_bones()` and `e:get_meshes()` for each
entity in `nier.get_entities()`, and read the model id at `+0x5B8` of the object (Cheat Engine: scan for the class
vtable from RTTI, e.g. `NPC`, `EmParts`). Still to capture: the named NPCs met later in the story (A2's save).
