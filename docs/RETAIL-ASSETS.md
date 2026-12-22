# Retail assets

The `dev` branch of this fork can draw retail World of Warcraft creatures, mounts and gear in the 3.3.5a client. It
reads them straight from a retail CASC storage, either a local retail install or Blizzard's CDN, and converts them
in memory into files the stock 3.3.5 engine accepts. It has been tested against retail 12.x (Midnight) builds, for
example 12.1.5.70529.

Nothing here is part of the original client. It is all behind a CMake option that is off by default, and stock data
always wins: a retail row or file is only used where the 3.3.5 client has none.

## Enabling it

Configure with the option on. CascLib 3.0 (MIT) is downloaded at configure time, pinned by hash, and patched to fetch
single files by HTTP range (`cmake/casclib-range-fetch.patch`).

```powershell
cmake -S . -B build/x64 -G "Visual Studio 17 2022" -A x64 -DWOWDECOMP_RETAIL_ASSETS=ON
cmake --build build/x64 --config Release --target WowClient --parallel
```

| CMake option | Default | Effect |
|---|---|---|
| `WOWDECOMP_RETAIL_ASSETS` | `OFF` | Build the CASC source, the converter and the retail tools into the client |
| `WOWDECOMP_RETAIL_SOURCE_HASH` | `ON` | Key the converted cache by a hash of the converter's sources too, so an edited converter never serves a stale entry |
| `WOWDECOMP_CASCLIB_SOURCE_DIR` | empty | Build from an existing CascLib 3.0 checkout instead of downloading it (it must already carry the range patch) |

Then create `Data/Retail/RetailCasc.ini` beside the client, or point the `WOW_RETAIL_CONFIG` environment variable at
an ini anywhere. Without a config file the client handles no retail paths at all. A broken one, or a storage that
fails to open, is reported in `Logs/RetailAssets.log`, which also collects every conversion warning, and in chat by
the Retail Browser addon 15 seconds after login (`RetailAssetsProblem()` returns the same text).

The ini is `key=value` lines; `#` starts a comment. Relative paths resolve against the ini's folder.

| Key | Default | Meaning |
|---|---|---|
| `mode` | `online` | `local` reads a retail install, `online` reads Blizzard's CDN |
| `path` | required | Local: the retail install folder (the one holding `.build.info`). Online: the folder CascLib keeps its CDN downloads in |
| `build` | empty | Build config key, 32 hex digits. Required online, so a CDN update never changes what you see. Local mode reads the active build from `.build.info` instead |
| `product` | `wow` | CASC product to open |
| `region` | `us` | CDN region (online mode) |
| `locale` | `2` | CASC locale mask in hex (`2` is enUS) |
| `cache` | `Cache` beside the ini | Where the decoded and converted caches live. Never inside a local install |
| `seed` | `Seed` beside the ini | Read-only decoded originals that ship with the client, laid out as a cache folder (`<seed>/<product>-<build key>/decoded/<FileDataID>`). Read before the decoded cache, never written or trimmed |
| `decoded_cache_mb` | `4096` | Cap of the decoded cache in MB, `0` for no cap |
| `converted_cache_mb` | `2048` | Cap of the converted cache in MB, `0` for no cap |
| `aliases` | empty | Optional file of `FDID;client\path` rows that serve a retail file in place of a stock path |

A local install:

```ini
mode=local
path=C:\Program Files (x86)\World of Warcraft
```

Blizzard's CDN:

```ini
mode=online
path=CdnCache
build=0123456789abcdef0123456789abcdef
```

**Local or online.** Local mode needs a retail install but no network, and a Battle.net patch moves it to the new
build (and a fresh cache) on its own. Online mode needs no install, but opening the storage downloads about 300 MB of
build metadata once, and Blizzard removes old builds from its CDN after a few weeks, so a pinned build stops working
for new caches. Online reads fetch only the bytes of each file (a 46 KB model used to cost a whole 256 MB archive; the
range patch took a test run from 945 MB to 10 MB of downloads).

## What it serves

The client claims two kinds of path before the MPQs are searched:

- `retail/<FileDataID>.<ext>` directly under `retail/`, and `retail-<FileDataID>` file names in any folder (the form
  served display rows use, since the client puts a stock folder in front of item names).
- Stock paths listed in the `aliases` file.

Named paths under `Retail\` (for example downported content in a patch MPQ) stay with the MPQs.

### Creatures and mounts

`CreatureDisplayInfo` and `CreatureModelData` fall back to the retail tables of the pinned build when the stock DBC has
no row. So any retail CreatureDisplayInfo id works anywhere the client takes a display: `.morph <id>`, a creature
whose server row uses it (TrinityCore's `creature_template` model id, `modelid1` on older schemas), mounts, forms and
model frames. Served models take synthetic model ids from `0x01000000` upward, default skins are named per model, and
geoset variants are packed the way the 3.3.5 row expects. Retail fields the client has no tables for (sounds, blood,
footprints, particle colours, extended display) are left 0.

- Model frames (the Retail Browser preview, `SetCreature`) apply the display's geosets as the unit does. They drew
  every geoset before, so a mount showed all its armour variants at once and a banner its display hides, untextured.
- Retail's fourth texture variation fills model texture type 5, which the 3.3.5 row has no field for; it is served
  beside the row and replaced with the other three (`ReplaceMonsterSkin`). 953 retail displays have one.

### Items

`ItemDisplayInfo` falls back the same way, so retail item display ids show without a downported DBC:

- Weapons, shields, held items, shoulders and cloaks, with their object skins and extra layers (glow, collection
  slots).
- Armour body textures for each body section, by gender. The texture compositor now decodes DXT and raw textures and
  fits any size to its section.
- Helms by race and gender. The client's race-named helm request is answered with that race's file, never another
  race's; a race without a file shows the error cube. Retail `HelmetGeosetData` hides hair, beards, sideburns,
  moustaches, ears, facial jewellery and eye effects per race. Retail helms are made for the HD heads, so each helm is
  moved (and for tauren and gnomes scaled) onto the installed head: read off the body when it is an HD port with the
  retail skeleton, else from a measured per-race table.
- Icons from retail `ItemAppearance`. A retail display with no icon borrows one from a display with the same models,
  and a stock row with an empty icon takes the retail icon of its id.

### Humanoid NPCs

Retail displays that name a `CreatureDisplayInfoExtra` row (player-race NPCs) used to draw as the missing-model cube,
because their model is a retail `*_HD.m2` the converter refuses. The client now draws them the way it draws a stock
3.3.5 NPC, with no server change:

- The served display points at the installed body of the NPC's race and gender (stock `CreatureModelData` ids) and at a
  served Extra row. Served Extra ids are `1,000,000 + the retail Extra id`.
- The served Extra row carries race, sex, hair style, hair colour, facial hair, the 11 worn items and a baked skin name
  under `Textures\BakedNpcTextures\`. The character component replaces the skin with the bake, sets the hair and
  facial hair geosets and attaches the items, as for a stock NPC.
- Races 1 to 8, 10 and 11 use the installed HD-port bodies. The HD bake (retail's 2:1 layout) is warped onto the
  installed body's classic square layout, 512x512. Each installed skin vertex is matched to the retail vertex at the
  same position, and each installed triangle resamples the bake under the retail UVs of its matched vertices. The
  warp is used only when at least 60% of the body's skin vertices match (the log says which bodies pass). Tauren and
  Gnome are scaled first, by the helm fit table's scale. Eyes keep the installed base skin's eyes.
- Races 12 to 21 (Fel Orc, Naga, Broken, Skeleton, Vrykul, Tuskarr, Forest Troll, Taunka, Northrend Skeleton, Ice
  Troll) use their stock bodies with the SD bake as is. So do the few SD-only displays of the other races.
- Goblin (9) and races 22 and up (Worgen, Pandaren, the allied races, Dracthyr, Earthen, ...) draw on the display's own
  retail model, through the same character component. Their bakes are in that model's 2:1 layout and are used as is.
  When the display's model is the retail body an installed HD port was made from (Mag'har on `OrcMale_HD`), the NPC is
  drawn as that race instead (the installed orc, warped bake). The details:
  - The model is served under its own name, `Character\retail-<fdid>_npcbody.m2`, which converts with its character
    textures. The same file asked for as a plain model is still refused as a player race model.
  - Races the installed `ChrRaces.dbc` lacks get a served row from the retail one: the retail id and ClientPrefix,
    flag 0x1 (hidden from character creation), and the race's body displays. Installed rows win. The client's
    race-sized tables (CharSections variations, facial hair counts) are sized for the highest served race; a race
    past them is refused with a log line instead of read out of bounds.
  - A baked NPC of a served race needs no CharSections rows. Its geosets come from its customization choices: per
    geoset group of the model, the chosen mesh, else x01 (else the group's lowest mesh). Choice id 0 shows no mesh,
    and the eye glow group (17xx, an additive glow on retail bodies) shows only when chosen.
  - Textures other than the skin (hair 6, facial hair 7, Worgen fur 8, eyes 19, jewelry 20, ...) come from the chosen
    materials, placed by the model's `ChrModelTextureLayer` rows; facial hair without a choice takes the hair's file.
    The bake name is `retail-<fdid>_npc<extra>.blp`, by which the client finds the row's look.
  - Helms: masks cover races 1 to 31; for races 32 and up the served helm's own retail rows decide what it hides.
    Served races ask for helm files by their retail ClientPrefix, and retail helms hang unmoved on retail bodies
    (goblins included). A helm with no file for the race (retail ships none for some Earthen helms) is left off.
- Hair style is matched by geoset id (Tauren horns one above). Facial hair takes the installed combination that matches
  beard, moustache and sideburns, else the closest. Hair colour is the installed colour index and texture. A style the
  installed body lacks draws style 0 and logs a line.
- The 11 item slots come from `NPCModelItemSlotDisplayInfo`. An item display that is neither stock nor served leaves
  its slot empty and logs a line.
- Warped bakes are cached in the converted cache (`converted/bake-<bake FileDataID>-<race>-<gender>`), so the warp
  runs once.
- The NPC tables are encrypted for unreleased content. Their still-locked rows are skipped, with one log line per
  table.

### Customizable creatures

The dragonriding drakes (Renewed Proto-Drake 107058 and 113594, the Swift Spectral Drake of mount 1607, displays 107020
to 107211, and the other display ids of their models) are retail bodies too: their display names a
`CreatureDisplayInfoExtra` row of a creature race (72 for the proto-drake, on ChrModel 124) with a bake and customization
choices, and no texture variations. Their character texture types (skin 1, fur 8, feathers 6, armour plates 7, eyes 19)
are filled from those choices, as for a retail race NPC above.

- In-world units (`.morph`, a creature spawn) and `DressUpModel` frames (the Retail Browser preview and hover) draw them
  through the character component. A group the choices name shows the chosen mesh over what the component's items and
  defaults set, so a drake no longer draws the x01 jaw spikes (401), brow (501) and chin crest (801) its choices of id 0
  hide. Face and hair groups stay with the component, so a helm still hides them.
- Mounts, `PlayerModel` frames and the other places that draw a display without the component (corpses, character
  select pets, effect models) used to show the whole model white with every variant of every group at once:
  `ReplaceMonsterSkin` only knows texture variations. A display whose served Extra row draws on a retail body now gets
  the same look there: the bake on the skin, the chosen materials on the other types (placed by the ChrModel's texture
  layers), and the body mesh with one mesh per geoset group (`RetailCreatureLook`).
- Displays with no Extra row, and NPCs drawn on an installed body, keep the old behaviour.

Log lines in `Logs/RetailAssets.log` show what was decided:

```
Character\Human\Male\HumanMale.m2: 97.0% of its skin vertices lie on retail 1011653, so HD bakes are warped onto it (10578 triangles)
race 1 sex 0: hair style geoset 25 has no installed style, style 0 drawn
Character\Orc\Male\OrcMale.m2: 81.0% of its skin vertices lie on retail 917116, so HD bakes are warped onto it (10128 triangles)
extra 156199: helm display 672219 has no file for race 84 male, slot left empty
table 1340661: skipped 8 still-locked rows
```

### Server rows: `Tools/RetailServerDisplays`

The client can show a retail creature display, but a TrinityCore 3.3.5 worldserver drops a `creature_template` model it
cannot find in its own `CreatureDisplayInfo.dbc`, and refuses a spawn without a `creature_model_info` row.
`RetailServerDisplays` (built with the option on) writes what the server needs:

```powershell
RetailServerDisplays <RetailCasc.ini> <server dbc dir> <out dir> [--exclude-client <client CreatureDisplayInfo.dbc>] <id>...
RetailServerDisplays <RetailCasc.ini> <server dbc dir> <out dir> --ids <file>
RetailServerDisplays <RetailCasc.ini> <server dbc dir> <out dir> --all-missing
```

It writes copies of the server's `CreatureDisplayInfo.dbc` and `CreatureModelData.dbc` with a row per retail display
(its retail scale) and one placeholder model row per retail model (collision box, model scale, geobox, mount height),
plus `creature_model_info.sql`. Ids the server already has are refused, `--exclude-client` skips ids the client's own
DBC has, and `--all-missing` covers every retail display of the build. Copy the two DBCs into the worldserver's `dbc`
folder and run the SQL on the world database.

`Tools/RetailAssetProbe` reads paths through the same source, to check a file, prefetch it before playing, print the
animation fallback table (`--animation-fallbacks`) or save what the client would read (`--save <dir>`). For
investigating displays it prints the served rows (`--displays <id>...`: model, variations, packed geosets and the
model's geosets), the displays of a CreatureModelData id (`--model-displays <id>`) and every column of DB2 rows
(`--rows <table FileDataID> <id>... | all`).

### Conversion

Retail models (MD21, versions 272 to 274) become MD20 version 264. Among other things the converter:

- inlines `.anim` files and remaps animation ids past 505 through retail `AnimationData` fallbacks
- merges shared skeletons (`.skel` files and their parent chain) into the model
- keeps retail's blend add (blend 7, One + InvSrcAlpha) on materials and emitters: the client draws it as
  `GxBlend_BlendAdd` (D3D9, D3D9Ex, Vulkan and OpenGL), not alpha-tested and fogged toward black. Earlier converters
  wrote it as additive (4), which multiplies the colour by its alpha, so glow painted where the alpha is 0 vanished.
  Blend-add ribbons are not alpha-tested either (`CGxDevice::s_alphaRef` has an entry per blend). A ribbon fogs
  toward black when its first material is blend add: the client takes a ribbon's fog colour from its first material,
  so a later blend-add material of a ribbon whose first is not keeps that one's fog. A fading model's blend-add
  particles draw with `GxBlend_BlendAddFaded` (blend factor + InvSrcAlpha, the fade as the device's blend factor), so
  their colour fades with the model (`ParticleFade.h`; retail's shader scales it by a fade not confirmed to be the
  model's); a device without a blend factor keeps the whole glow. The Vulkan device's blend table lives in WarcraftXL
  core (`src/gx/vk/pipelines/Pipelines.cpp`)
- converts particle emitters and cameras, and masks flags to what 3.3.5 knows; an emitter of several textures keeps
  its first in the 3.3.5 record, and the fields the record has no room for ride after the records (see below)
- cuts each ribbon emitter's textures to the ones it has a material for: retail ribbons list more textures than
  materials (one shader combines them), and the client draws a pass per texture with the material of the same slot,
  so the Voidwing Dragonhawk's ribbons drew their flat grey 8x8 helper texture as large grey quads; a ribbon of three
  or more keeps the others in a carried block and draws them combined (see below)
- shades batches through a fixed combiner table, maps the 36 retail shader effects to 3.3.5 ones, draws extra effect
  textures as overlay passes, and copies UV1 into UV2 where a batch samples UV1 twice
- splits submeshes wider than their view's bone palette into pieces
- lays out large skins (past 65,535 indices) so the 3.3.5 index buffer can hold them, keeps the views and LOD skins
  that fit (at most four), and as a last resort decimates the smaller submeshes by edge collapse

On a survey of 1,376 retail creature models, 5 skins are still refused, all of them a multi-texture shader case.

### Edge fade

Retail effects 19, 21, 25 and 33 fade a batch toward its silhouette, by how squarely its surface faces the eye. A batch
whose second flags carry 0x8 takes its numbers from the model's `EDGF` chunk; the others fade by the older programs'
curve. The converter resolves each batch's fade on the view's original skin, follows it through the bone split and the
effect passes, and writes every view's fading batches after the converted model and before the physics rig
(`Engine/Source/Model2/M2EdgeFade.h`, ported from wxl-modern-m2's `render/EdgeFade.hpp`).

The client draws the fade (`Engine/Source/Model2/M2EdgeFadeDraw.h`). When a skin loads, each fading batch's stock
effect is swapped for one that keeps its pixel program and replaces Diffuse_T1, Diffuse_T1_T2 or Diffuse_Env with
`Programs/EdgeFadeVertex.hlsl` (ported from wxl-modern-m2's `programs/ModelFade.hlsl`), which scales the vertex colour
by the fade. Alpha and Add blends fade the alpha; NoAlphaAdd and BlendAdd fade the colour too; opaque, alpha-keyed and
Mod blends do not fade. Merged geometry keeps batches of different fades apart. It needs a device that runs vs_3_0 and ps_3_0
programs; elsewhere the batches draw as before. `modelEdgeFade`: 0 off, 1 on (the default), 2 only the batches
with an `EDGF` record. Models loaded while it is 0 keep their stock effects.

Not confirmed, taken from upstream's reading (retail's code is not available): a flagged batch takes the record whose
index is the number of flagged batches before it in its skin, the last when it is past them; a record's first three
floats are the dot product of full opacity, the one the fade starts at, and the exponent; the older curve is
`saturate(2.7 d^2 - 0.4)`, written as retail's most common record (start 0.385, full 0.72, exponent 1.22).

### Physics (capes, plumes, chains)

A retail model with physics (a PFDC chunk, or the `.phys` file its PFID names) has its moving bones baked into the
pose gravity settles them in, and carries the rig itself at the end of the converted file (`Engine/Source/Model2/M2Rig.h`:
the rig's bytes, then a footer with its size, a fit and `RIG1`). The 3.3.5 loader never reads past the data its header
points to. A helm fitted onto a 3.3.5 head records the fit, so its rig moves with it.

The client simulates the rig each frame (`Engine/Source/Model2/M2Physics*`, ported from WarcraftXL-Extensions'
wxl-modern-m2): the bodies after the model's own animation, written back to their bones and the bones below them, kept
apart and off the wearer's legs, and pushed by the wind (`M2Wind`) in the world scene. Models past 100 yards or past 64
a frame keep their animated pose. `modelPhysics 0` leaves every model in its baked pose; `modelWind 0` stills the air.

The wind blows by a retail `WindSettings.db2` row (`Engine/Source/Retail/WindTables.*`, read with `Weather.db2` and
`AreaTable.db2` off the main thread after the first world frame): the weather's row, else the subzone's or zone's own
(or a parent area's, 8 levels up at most), else row 1. A weather that names no row of its own (rain, snow or sand)
blows the area's row up to 3 times as hard at full intensity. The weather id is the one the server sends, looked up in
retail's table. Until the tables are read, or when they cannot be (no install, another layout), the built-in breeze
(row 1's numbers) blows everywhere. What it did goes to `Logs/M2Physics.log` (each rig once, the tables read, each row
change, a minute's numbers).

### Particles of several textures

A retail emitter flagged multi-texture (0x10000000) names three textures, 5 bits each, and combines them. The converter
writes, straight after the converted emitter records, a `PLY1` block (`Engine/Source/Services/ParticleLayers.h`): the
emitter count, then 24 bytes an emitter with retail's flags, texture field, layer scales (0x2C) and the 16 bytes of
scroll that end the retail record. The client draws such an emitter with built-in vs_3_0 and ps_3_0 programs
(`Engine/Source/Model2/M2ParticleLayers*`, `Programs/ParticleLayers*.hlsl`, ported from WarcraftXL-Extensions'
wxl-modern-m2): the first texture as before, the second and third at stages 1 and 2, multiplied in as retail's
`particle_3colortex_3alphatex` does. Each particle's layers sit at its quad's corner times the layer's scale, offset by a
drift per second drawn from its seed. `modelParticleLayers 0` draws the first texture only. Each model's first such
emitter is logged to `Logs/M2Particles.log` with its numbers.

A retail ribbon of three or more textures and fewer materials is drawn the same way. The converter moves the ribbon
records to the end of the file with an `RBN1` block after them: each ribbon's retail texture count and its first three
textures. The client draws such a ribbon in one pass, its second and third textures at stages 1 and 2, the three
multiplied as retail's `gpuribbon` does (colour and alpha x4). `modelParticleLayers 0` draws its first texture alone.

Retail draws a ribbon as a curve between each two of its edges, where the client joins them with straight chords, so a
fast or turning trail showed its corners. The client now draws a retail model's ribbons as a curve too
(`Engine/Source/Services/RibbonCurve.h`, ported from wxl-modern-m2's `RibbonSpline.hpp`): each side a Hermite cubic
through the two edges, its tangents from the neighbouring edges over their ages, cut into 4 steps; the colour and
coordinates read linearly between the two edges. It passes through every edge the client keeps, so nothing the
emitter keeps changes. `modelRibbonCurve 0` draws the chords, `2` curves every model's ribbons. Each model's first
curved ribbon is logged to `Logs/M2Particles.log`.

A retail model's ribbon of an opaque material (blend 0) whose texture has an alpha channel is drawn additive (SrcAlpha
+ One) without writing depth (`Engine/Source/Services/RibbonBlend.h`). The client draws a ribbon's blend 0 opaque with
its alpha ignored, so such a ribbon was a solid band with black edges where its texture is clear.

Not confirmed, taken from upstream's reading of the fields' names (retail's code is not available):

- the scale is fixed point with 5 fraction bits; the scroll is fixed point 6.9 with a sign bit, a drift per second of
  mid + range * (-1..1) drawn per particle
- flag 0x40000000 makes the third texture colour too (colour factor x4) and 0x20000000 makes the alpha's factor x4
- a ribbon's three textures are combined colour x4 and alpha x4 (retail's `gpuribbon`, permutations 2 and 3, as upstream
  read it)
- a ribbon's three textures read its one coordinate set unchanged (retail scales and offsets each by a row of its own,
  made on the CPU)
- a ribbon's curve: retail makes its cubics and step count on its CPU; the tangents over the edges' ages and the 4
  steps are upstream's choice. The curve can reach slightly past the bounds the emitter keeps for culling
- an opaque ribbon with an alpha texture drawn additive: retail may blend it otherwise; it keeps the fog colour of
  blend 0 and is drawn among the opaque batches
- the second and third textures repeat past their edge: the client sets them to wrap, which stays on the texture, so
  another emitter drawing one of them as its own clamped texture would draw it wrapped

### Map objects (WMO)

A later client's map object (`retail/<FileDataID>.wmo`, or any `.wmo` that is not in the 3.3.5 layout) is rebuilt
when it loads (`WoW/Source/WorldClient/ModernWmo*`, ported from WarcraftXL-Extensions' wxl-modern-wmo), so the client's
own loader and renderer draw it unchanged:

- the root's tables are written in the client's order; textures, doodads and the skybox named by FileDataID become
  `retail/<id>.blp`, `.m2` (served and converted like any retail model) and so on; shaders past the client's seven
  draw with their stock family
- groups open by the root's GFID FileDataIDs; a group file that is not there, or one the client cannot draw (no BSP
  tree, more than 65,536 vertices, a face material past 255), is left empty rather than ending the client
- group faces (MPY2) and 32-bit indices (MOVX) are narrowed, batches naming their material by the wide id get it back
  with a box, per-vertex streams are cut or padded to the vertex count, flags whose chunk is missing are cleared, and a
  liquid that does not fit its chunk is left out

Files the client reads today read as its own and are left as they are: checked on stock files and on 125,000
in the local patch folders, where everything flagged was a LOD group (which 3.3.5 never opens) or a later client's
group copied in as is (MOBS, MDAL), which the loader now rebuilds. A group in the client's order is read whatever
size its MOGP gives itself, as the client reads it. A rebuilt root's groups open under the root's own name first
("_000.wmo" beside it in a patch), then by GFID.
`ModernWmoTests` checks this on real files: set `WOWDECOMP_WMO_CORPUS` to a folder of retail `.wmo` files
(`<FileDataID>.wmo`) and `WOWDECOMP_WMO_CLIENT_CORPUS` to a folder of 3.3.5 ones.

Not ported: retail LOD groups, occlusion and batch culling, custom shader programs and four-layer materials, map
lights, decals, and ground types a later face carries past its low byte (MPY2).

## Caches and performance

Both caches live in `<cache>/<product>-<build key>/` (`<product>-local` without a key), so each build has its own:

| Folder | Holds | Cap |
|---|---|---|
| `decoded/` | Original retail bytes, checksummed, so a warm read never opens the storage | `decoded_cache_mb` |
| `converted/` | Each converted model with all of its skins, compressed in 1 MB XPRESS Huffman blocks | `converted_cache_mb` |
| `sequences/` | Per model CSV of remapped animation ids, for reference | none |

- Entries are written to a temporary file and renamed, so a crash never leaves half an entry.
- A read goes memory, seed, decoded cache, storage. An entry of the seed that fails its checksum is a miss, so the
  decoded cache answers instead. `CascSource::ExportSeed` writes a seed from the originals of the displays it is given.
- Past a cap, the least recently used entries are trimmed to 90% of it on a worker thread. A hit counts as a use.
- Converted entries are keyed by the converter version (and the source hash); an entry of another key is deleted on
  read. Caches of the product's other builds are deleted at startup.
- Compression halved the converted cache: 1,376 models went from 6.6 GB to 3.3 GB with identical output.
- The display tables, animation fallbacks and storage open on worker threads at startup, instead of costing about
  1.5 s and 3 s on the main thread at first use. Only a local install's storage opens ahead: online, opening
  downloads the build's metadata, so it waits for the first file the seed and caches miss.
- Load-progress cache checks read only an entry's header: 0.02 ms instead of 61 ms for a 36 MB model.
- A model and its first skin from a warm converted cache: 61 to 2 ms, 356 to 16 ms and 937 to 5 ms for three sample
  models (before, each read converted again).
- A player's composed skin (about 15 ms; `Compose` is most of it, so its per-texel functions are `inline` and unscaled
  layers are not sampled) is made once, with the items it wears (`WearRetailItems`), and kept in memory until the
  character screens close. Changing a look (`SetRetailLook`) only marks the skin: a new race sets five parts, and each
  composed a skin of its own before.
- A worker composes the character list's other characters and reads their bodies ahead (`CascSource::PrefetchPlayers`), so
  a first click on one does not freeze the screen. Bodies nobody clicked are dropped on leaving the screen.
- On the creation screen the worker reads the bodies one click away (`PrepareOtherBodies`, `PrefetchPlayerBodies`): this
  race's other sex and this sex's other races, about 500 MB until the screen closes. Measured with idle frames of 34 ms,
  the longest frame of a click on a race went from 700-900 ms to 50-100 ms, on a class or a look from 100-200 ms to
  34 ms, and a list entry far from the current one from up to 756 ms to 34 ms.

A cold read still blocks the game while the file is fetched and converted. Use `RetailAssetProbe` to warm the cache
first.

## Limits and not yet

- NPCs with no bake (about 30 rows) keep their retail model and log one line: the missing-model cube for models on a
  skeleton, an untextured (white) model for the rest.
- Retail bodies are large (Goblin male 216,000 vertices); the converter keeps view 0 and collapses triangles to fit
  the 3.3.5 skin limits, so LOD skins are dropped and some detail is lost.
- Customization layers that need runtime composition (tattoos, scars, face paint drawn into the skin) are not drawn;
  the bake already carries most of them. Texture slots without a chosen material stay white.
- Some retail race helms have no file for every race (no borrowing from another race), so those NPCs go bareheaded.
- Model frames (`PlayerModel:SetCamera`) frame some retail bodies (Kul Tiran, Earthen) too close.
- A `PlayerModel` frame still draws an NPC on an installed body (a human Stormwind Guard, 111839) untextured: without the
  character component it has no bake or items. Use a `DressUpModel`.
- Hair styles and facial hair the installed bodies lack (about 10% of NPC rows) fall back to style 0 or the closest
  combination. Hair texture comes from the installed CharSections rows, not the retail Hair Color material.
- An item geoset the body lacks (retail boots name 506 to 510, the installed bodies stop at 505) draws the group's
  default mesh instead, the bare shin for boots, with one log line per model and mesh.
- Warped bakes can show thin slivers right at the hairline, where very thin installed triangles do not line up exactly
  with the bake's hairline.
- Game objects, spell visuals and hood models are not served. Map objects are served when something names them
  (`retail/<id>.wmo`); retail map tiles (ADT) that would place them are not yet.
- Players need a retail install or the CDN. A server pack is planned for players without either: an offline tool that
  converts the display ids a server uses into patch MPQs plus matching client and server DBC rows, so players need no
  CASC, network or runtime conversion. It does not exist yet.
- Retail files belong to Blizzard. Hosting converted files for players is the server admin's decision.
