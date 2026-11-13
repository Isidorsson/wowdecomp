-- The columns of each kind's list: the label, the RetailSearch sort column (the Filters panel's sort menu), the filter
-- cell (search text, a range or exact number, or a choice; all go to RetailSearch, so they filter the whole index) and
-- the cell text of a row from its search row and its cached RetailDetails. The rows draw from RowText.lua; the cells
-- are what the CSV and TSV exports write.

local RB = RetailBrowser
local S = RB.SORT

local WHITE = RB.THEME.text
local DIM = RB.THEME.label
local GOLD = RB.THEME.title
local VALUE = RB.THEME.value

local function Text(value, color)
    color = color or WHITE
    return tostring(value or ""), color[1], color[2], color[3]
end

local function Number(value)
    if not value or value == 0 then
        return Text("", DIM)
    end
    return Text(value, VALUE)
end

local function Choice(list, value)
    local text = RB.ChoiceText(list, value)
    if text == "" and value and value ~= 0 then
        text = tostring(value)
    end
    return Text(text, DIM)
end

-- A badge cell: served, custom or 3.3.5 for the first display a list has an installed row of, else the first's.
local function BadgeCell(list, itemDisplay)
    if not list or #list == 0 then
        return Text("", DIM)
    end
    for _, entry in ipairs(list) do
        if entry.custom then
            local badge = RB.BadgeOf(true, entry.displayId, itemDisplay)
            return Text(badge, RB.THEME.badge[badge])
        end
    end
    return Text("served", RB.THEME.badge.served)
end

local function FirstExtraRace(d)
    for _, display in ipairs(d.displays or {}) do
        if display.extraId and display.extraId > 0 then
            return display.race
        end
    end
end

local function ClassText(mask)
    if not mask or mask == 0 then
        return "All"
    end
    local names = {}
    for _, class in ipairs(RB.CLASSES) do
        if bit.band(mask, bit.lshift(1, class[1] - 1)) ~= 0 then
            names[#names + 1] = class[2]
        end
    end
    return #names <= 2 and table.concat(names, ", ") or (#names .. " classes")
end

local function TypeChoices(info)
    local choices = {}
    for _, armour in ipairs(RB.ARMOUR_TYPES) do
        choices[#choices + 1] = { armour[1], armour[2], "armour" }
    end
    for _, weapon in ipairs(RB.NamedChoices(info.weaponSubclasses)) do
        choices[#choices + 1] = { weapon[1], weapon[2], "weaponSubclass" }
    end
    return choices
end

local function NameColumn(cell)
    return { key = "name", label = "Name", sort = S.name, filter = { type = "search" }, cell = cell }
end
local function IdColumn(label, value)
    return { key = "id", label = label, sort = S.id, filter = { type = "range", min = "minId", max = "maxId" },
        cell = function(row, d) return Text(value and value(row, d) or row.id, VALUE) end }
end
local function CountColumn(label, list)
    return { key = "count", label = label, sort = S.count, filter = { type = "range", min = "minCount", max = "maxCount" },
        cell = function(row, d)
            local count = #(d[list] or {})
            return Text(count, count > 1 and GOLD or VALUE)
        end }
end
local function DisplayColumn(label)
    return { key = "display", label = label or "Display", sort = S.display, filter = { type = "exact", key = "displayId" },
        cell = function(row) return Number(row.displayId) end }
end
local function ChoiceColumn(key, label, sort, filterKey, choices, cell)
    return { key = key, label = label, sort = sort, filter = { type = "choice", key = filterKey, choices = choices }, cell = cell }
end
local function SourceColumn(list, itemDisplay)
    return ChoiceColumn("source", "Source", S.installed, "installed", RB.INSTALLED, function(row, d) return BadgeCell(d[list], itemDisplay) end)
end

RB.COLUMNS = {}

RB.COLUMNS.item = {
    NameColumn(function(row) return row.name, RB.QualityColor(row.quality) end),
    { key = "ilvl", label = "iLvl", sort = S.itemLevel, filter = { type = "range", min = "minItemLevel", max = "maxItemLevel" },
        cell = function(row, d) return Number(d.itemLevel) end },
    ChoiceColumn("slot", "Slot", S.slot, "inventoryType", RB.INVENTORY_TYPES, function(row, d) return Choice(RB.INVENTORY_TYPES, d.inventoryType) end),
    ChoiceColumn("type", "Type", S.subclass, "armour", TypeChoices, function(row, d) return Text(d.subclassName, DIM) end),
    ChoiceColumn("quality", "Quality", S.quality, "quality", RB.QUALITIES, function(row)
        return RB.ChoiceText(RB.QUALITIES, row.quality), RB.QualityColor(row.quality)
    end),
    IdColumn("Item id"),
    DisplayColumn(),
    ChoiceColumn("exp", "Exp", S.expansion, "expansion", RB.EXPANSIONS, function(row, d) return Choice(RB.EXPANSIONS, d.expansion) end),
    SourceColumn("appearances", true),
}

RB.COLUMNS.creature = {
    NameColumn(function(row, d) return row.name, RB.RankColor(RB.RankGroup(d.classification)) end),
    IdColumn("Creature id"),
    CountColumn("Disp", "displays"),
    DisplayColumn("Display 1"),
    ChoiceColumn("type", "Type", S.type, "creatureType", function(info) return RB.NamedChoices(info.creatureTypes) end,
        function(row, d) return Text(d.typeName, DIM) end),
    ChoiceColumn("rank", "Rank", S.rank, "classification", RB.CLASSIFICATIONS, function(row, d)
        local group = RB.RankGroup(d.classification)
        return RB.ChoiceText(RB.CLASSIFICATIONS, group), RB.RankColor(group)
    end),
    ChoiceColumn("race", "Race", S.race, "race", RB.RACES, function(row, d) return Choice(RB.RACES, FirstExtraRace(d)) end),
    ChoiceColumn("family", "Family", S.family, "family", function(info) return RB.NamedChoices(info.families) end,
        function(row, d) return Text(d.familyName, DIM) end),
    ChoiceColumn("kind", "Kind", S.kind, "humanoid", RB.NPC_KINDS, function(row, d) return Text(FirstExtraRace(d) and "NPC" or "Model", DIM) end),
    SourceColumn("displays", false),
}

RB.COLUMNS.set = {
    NameColumn(function(row) return Text(row.name) end),
    IdColumn("Set id", function(row, d) return d.setId end),
    ChoiceColumn("setSource", "Source", S.kind, "setSource", RB.SET_SOURCES, function(row, d)
        return Text(d.source == "itemset" and "Item set" or "Transmog", DIM)
    end),
    CountColumn("Pieces", "pieces"),
    ChoiceColumn("armour", "Armour", S.subclass, "armour", RB.ARMOUR_TYPES, function(row, d) return Choice(RB.ARMOUR_TYPES, d.armour) end),
    ChoiceColumn("class", "Class", nil, "classId", RB.CLASSES, function(row, d) return Text(ClassText(d.classMask), DIM) end),
    ChoiceColumn("exp", "Exp", S.expansion, "expansion", RB.EXPANSIONS, function(row, d) return Choice(RB.EXPANSIONS, d.expansion) end),
    DisplayColumn("Display 1"),
    SourceColumn("pieces", true),
}

RB.COLUMNS.model = {
    NameColumn(function(row) return Text(row.name) end),
    IdColumn("Model fdid"),
    ChoiceColumn("modelKind", "Kind", S.kind, "modelKind", RB.MODEL_KINDS, function(row, d)
        return Text(d.creature and "Creature" or "Item", DIM)
    end),
    { key = "count", label = "Users", sort = S.count, filter = { type = "range", min = "minCount", max = "maxCount" },
        cell = function(row, d) return Text(d.userCount, (d.userCount or 0) > 1 and GOLD or VALUE) end },
    { key = "disp", label = "Disp", cell = function(row, d) return Text(d.displayCount, (d.displayCount or 0) > 1 and GOLD or VALUE) end },
    DisplayColumn("Display 1"),
}

RB.COLUMNS.mount = {
    NameColumn(function(row) return Text(row.name) end),
    IdColumn("Mount id"),
    { key = "spell", label = "Spell", cell = function(row, d) return Number(d.spellId) end },
    ChoiceColumn("mountType", "Type", S.kind, "mountType", RB.MOUNT_TYPES, function(row, d) return Choice(RB.MOUNT_TYPES, d.mountType) end),
    CountColumn("Disp", "displays"),
    DisplayColumn("Display 1"),
    SourceColumn("displays", false),
}

-- Favourites and History: every kind at once, filtered and sorted in Lua (the saved lists are small and complete), so
-- their sort is a row field.
RB.COLUMNS.saved = {
    { key = "name", label = "Name", sort = "name", filter = { type = "search" }, cell = function(row) return Text(row.name) end },
    { key = "kind", label = "Kind", sort = "kind", filter = { type = "choice", key = "kind", choices = RB.SAVED_KINDS },
        cell = function(row) return Text(RB.KindLabel(row.kind), DIM) end },
    { key = "id", label = "Id", sort = "id", filter = { type = "range", min = "minId", max = "maxId" },
        cell = function(row) return Text(row.id, VALUE) end },
}

-- The columns the list shows now.
function RB.ColumnsNow()
    if RB.state.source ~= "search" then
        return RB.COLUMNS.saved
    end
    return RB.COLUMNS[RB.state.kind]
end
