-- The Build SQL page's item choices, as data: the 3.3.5 classes, types and slots a stock item exists for (the bases
-- BuildSql.cpp copies, BASE_ITEMS; a shape outside them fails the build), the presets, and RB.ItemShapeOptions, which
-- turns the page's picks into RetailBuildSql options (ItemChoices.h). No frames: Tools/Tests/Lua tests it offline.

local RB = RetailBrowser

local CLASS_WEAPON = 2
local CLASS_ARMOUR = 4

RB.ITEM_CLASSES = { { CLASS_WEAPON, "Weapon" }, { CLASS_ARMOUR, "Armour" } }

local ARMOUR_SLOTS = { 1, 3, 5, 20, 6, 7, 8, 9, 10 }
local MAIN_OR_OFF = { 13, 21, 22 }

-- Per class: { subclass, name, slots }.
RB.ITEM_TYPES = {
    [CLASS_WEAPON] = {
        { 0, "Axe", MAIN_OR_OFF }, { 1, "Axe (two-hand)", { 17 } }, { 4, "Mace", MAIN_OR_OFF }, { 5, "Mace (two-hand)", { 17 } },
        { 7, "Sword", MAIN_OR_OFF }, { 8, "Sword (two-hand)", { 17 } }, { 6, "Polearm", { 17 } }, { 10, "Staff", { 17 } },
        { 13, "Fist weapon", MAIN_OR_OFF }, { 15, "Dagger", MAIN_OR_OFF }, { 14, "Miscellaneous", { 13, 17 } },
        { 2, "Bow", { 15 } }, { 3, "Gun", { 26 } }, { 18, "Crossbow", { 26 } }, { 19, "Wand", { 26 } }, { 16, "Thrown", { 25 } },
    },
    [CLASS_ARMOUR] = {
        { 1, "Cloth", { 1, 3, 5, 20, 6, 7, 8, 9, 10, 16 } }, { 2, "Leather", ARMOUR_SLOTS }, { 3, "Mail", { 1, 3, 5, 6, 7, 8, 9, 10 } },
        { 4, "Plate", { 1, 3, 5, 6, 7, 8, 9, 10 } }, { 6, "Shield", { 14 } }, { 0, "Miscellaneous", { 2, 11, 12, 23, 4, 19 } },
        { 7, "Libram", { 28 } }, { 10, "Sigil", { 28 } },
    },
}

RB.ITEM_SLOTS = {
    [1] = "Head", [2] = "Neck", [3] = "Shoulder", [4] = "Shirt", [5] = "Chest", [6] = "Waist", [7] = "Legs", [8] = "Feet",
    [9] = "Wrist", [10] = "Hands", [11] = "Finger", [12] = "Trinket", [13] = "One-Hand", [14] = "Off Hand (shield)",
    [15] = "Ranged", [16] = "Back", [17] = "Two-Hand", [19] = "Tabard", [20] = "Chest (robe)", [21] = "Main Hand",
    [22] = "Off Hand", [23] = "Held In Off-hand", [25] = "Thrown", [26] = "Ranged (gun, wand)", [28] = "Relic",
}

RB.ITEM_QUALITIES = { { 0, "Poor" }, { 1, "Common" }, { 2, "Uncommon" }, { 3, "Rare" }, { 4, "Epic" }, { 5, "Legendary" },
    { 6, "Artifact" }, { 7, "Heirloom" } }
RB.ITEM_BINDINGS = { { 0, "None" }, { 1, "On pickup" }, { 2, "On equip" }, { 3, "On use" }, { 4, "Quest item" } }
RB.ITEM_STATS = { { "retail", "Retail" }, { "none", "None" } }
RB.ITEM_COMBATS = { { "retail", "Retail" }, { "base", "Base row" }, { "zero", "Zero" } }
RB.PLAYER_CLASSES = { { 1, "Warrior" }, { 2, "Paladin" }, { 3, "Hunter" }, { 4, "Rogue" }, { 5, "Priest" },
    { 6, "Death Knight" }, { 7, "Shaman" }, { 8, "Mage" }, { 9, "Warlock" }, { 11, "Druid" } }

-- A preset sets the quality, binding, item level ("retail": the retail item's own, else a number; none is
-- DEFAULT_ITEM_LEVEL), stats and combat, and the required level it names; the shape and classes stay.
RB.DEFAULT_ITEM_LEVEL = 1
RB.ITEM_PRESETS = {
    { key = "retail", name = "Retail copy", hint = "Retail quality, stats, armour and damage at the retail item level.",
        choices = { itemLevel = "retail", stats = "retail", combat = "retail" } },
    { key = "white", name = "Blank white", hint = "Common, no stats, armour and damage 0: a clean item to fill in later.",
        choices = { quality = 1, stats = "none", combat = "zero" } },
    { key = "transmog", name = "Transmog only", hint = "Poor, no stats, armour and damage 0: a look to wear.",
        choices = { quality = 0, stats = "none", combat = "zero" } },
    { key = "starter", name = "Starter gear", hint = "Uncommon, retail stats at item level 10, required level 1.",
        choices = { quality = 2, itemLevel = 10, stats = "retail", combat = "retail" }, requiredLevel = 1 },
}
local EDITED_HINT = "Edited: no preset matches these choices."
local PRESET_FIELDS = { "quality", "bonding", "itemLevel", "stats", "combat" }
-- The page opens on a blank item: no stats, armour or damage to strip by hand.
RB.DEFAULT_ITEM_PRESET = RB.ITEM_PRESETS[2]

local function Find(list, value)
    for _, entry in ipairs(list) do
        if entry[1] == value then
            return entry
        end
    end
end

-- The menu choices ({ value, text }) of a class's types and of a type's slots; empty for none.
function RB.TypesOf(classId)
    local types = {}
    for _, kind in ipairs(RB.ITEM_TYPES[classId] or {}) do
        types[#types + 1] = { kind[1], kind[2] }
    end
    return types
end

function RB.SlotsOf(classId, subclass)
    local kind = Find(RB.ITEM_TYPES[classId] or {}, subclass)
    local slots = {}
    for _, slot in ipairs(kind and kind[3] or {}) do
        slots[#slots + 1] = { slot, RB.ITEM_SLOTS[slot] }
    end
    return slots
end

function RB.ChoiceText(list, value)
    local entry = Find(list, value)
    return entry and entry[2]
end

-- A new class clears the type and slot; a new type keeps a slot it has, else takes its only one.
function RB.PickItemClass(choices, classId)
    if choices.classId ~= classId then
        choices.classId, choices.subclass, choices.inventoryType = classId, nil, nil
    end
end

function RB.PickItemType(choices, subclass)
    choices.subclass = subclass
    local slots = RB.SlotsOf(choices.classId, subclass)
    if not Find(slots, choices.inventoryType) then
        choices.inventoryType = #slots == 1 and slots[1][1] or nil
    end
end

function RB.ItemShapeComplete(choices)
    return choices.classId ~= nil and choices.subclass ~= nil and choices.inventoryType ~= nil
end

-- Some picked but not all three: the page asks for the rest and sends none.
function RB.ItemShapePartial(choices)
    return not RB.ItemShapeComplete(choices) and (choices.classId ~= nil or choices.subclass ~= nil or choices.inventoryType ~= nil)
end

-- The class mask of the checked classes ({ [classId] = true }); 0 for none, which the server writes as every class.
function RB.ClassMask(classes)
    local mask = 0
    for _, class in ipairs(RB.PLAYER_CLASSES) do
        if classes[class[1]] then
            mask = mask + 2 ^ (class[1] - 1)
        end
    end
    return mask
end

function RB.ClassesText(classes)
    local names = {}
    for _, class in ipairs(RB.PLAYER_CLASSES) do
        if classes[class[1]] then
            names[#names + 1] = class[2]
        end
    end
    if #names == 0 then
        return "Every class"
    end
    return #names <= 2 and table.concat(names, ", ") or (#names .. " classes")
end

-- Adds the choices to RetailBuildSql's options; the shape only when complete and the build is of a lone item.
function RB.ItemShapeOptions(choices, lone, options)
    options.quality = choices.quality
    options.bonding = choices.bonding
    options.stats = choices.stats or RB.DEFAULT_ITEM_PRESET.choices.stats
    options.combat = choices.combat or RB.DEFAULT_ITEM_PRESET.choices.combat
    options.allowableClass = RB.ClassMask(choices.classes or {})
    if lone and RB.ItemShapeComplete(choices) then
        options.classId, options.subclass, options.inventoryType = choices.classId, choices.subclass, choices.inventoryType
    end
    return options
end

-- The item level an entry is built at: the typed one, else the preset's, else DEFAULT_ITEM_LEVEL. Retail's is the
-- retail item's own level (nil for a set: the server takes each piece's own).
function RB.ItemLevelFor(choices, typed, d)
    if typed then
        return typed
    end
    if choices.itemLevel == "retail" then
        return d and d.kind == "item" and (d.sparseItemLevel or d.itemLevel) or nil
    end
    return choices.itemLevel or RB.DEFAULT_ITEM_LEVEL
end

-- What the empty Item level box shows; d is the lone item built, nil for many.
function RB.ItemLevelHint(choices, d)
    local level = RB.ItemLevelFor(choices, nil, d)
    return level and tostring(level) or "retail's"
end

function RB.ApplyItemPreset(choices, preset)
    for _, field in ipairs(PRESET_FIELDS) do
        choices[field] = preset.choices[field]
    end
end

-- The line under the preset buttons: what the picked preset makes (preset nil: the choices match none).
function RB.PresetHint(preset)
    return preset and preset.hint or EDITED_HINT
end

-- The preset the choices match, nil when edited past every preset.
function RB.ItemPresetOf(choices)
    for _, preset in ipairs(RB.ITEM_PRESETS) do
        local same = true
        for _, field in ipairs(PRESET_FIELDS) do
            same = same and choices[field] == preset.choices[field]
        end
        if same then
            return preset
        end
    end
end
