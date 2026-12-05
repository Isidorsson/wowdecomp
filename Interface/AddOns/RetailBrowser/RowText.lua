-- What a list row says, pure so Tests/ can run it: the two lines of a browse row (the name in its quality or rank
-- colour, one dim line of the type and the key detail, the id on the right), its icon (the item's retail icon, else a
-- stock 3.3.5 icon for the kind), and the column cells the CSV and TSV exports write (Columns.lua).

local RB = RetailBrowser
local T = RB.THEME

local RowText = {}
RB.RowText = RowText

local SEPARATOR = ", "
local ICONS = "Interface\\Icons\\"
local QUESTION_MARK = ICONS .. "INV_Misc_QuestionMark"

-- Stock icons by retail CreatureType (1 Beast .. 14 Wild Pet); types without one take the beast call.
local CREATURE_ICONS = {
    [1] = "Ability_Hunter_Pet_Wolf", [2] = "INV_Misc_Head_Dragon_01", [3] = "Spell_Shadow_SummonFelGuard",
    [4] = "Spell_Fire_Elemental_Totem", [6] = "INV_Misc_Bone_HumanSkull_01", [7] = "INV_Misc_Head_Human_01",
    [8] = "INV_Pet_BabyBlizzardBear", [9] = "INV_Misc_Gear_01", [11] = "Spell_Fire_Elemental_Totem",
    [12] = "INV_Pet_BabyBlizzardBear", [14] = "INV_Pet_BabyBlizzardBear",
}
local CREATURE_ICON = "Ability_Hunter_BeastCall"
local SET_ICON = "INV_Chest_Chain"
local MOUNT_ICON = "Ability_Mount_RidingHorse"
local CREATURE_MODEL_ICON, ITEM_MODEL_ICON = "INV_Misc_Statue_02", "INV_Chest_Plate04"

function RB.QualityColor(quality)
    local color = T.quality[quality or 1] or T.quality[1]
    return color[1], color[2], color[3]
end

function RB.RankColor(group)
    local color = T.rank[group or 0] or T.rank[0]
    return color[1], color[2], color[3]
end

-- The parts that have a value, joined.
local function Join(parts, count)
    local kept = {}
    for i = 1, count do
        local part = parts[i]
        if part and part ~= "" then
            kept[#kept + 1] = part
        end
    end
    return table.concat(kept, SEPARATOR)
end

-- "3 displays", "1 piece"; nil for none (or for one, when one is the rule).
local function Count(n, noun, fromTwo)
    if not n or n == 0 or (fromTwo and n == 1) then
        return nil
    end
    return n .. " " .. noun .. (n == 1 and "" or "s")
end

local function Positive(value, prefix)
    return value and value > 0 and (prefix .. value) or nil
end

local SECONDARY = {
    item = function(d)
        return Join({ RB.ChoiceText(RB.INVENTORY_TYPES, d.inventoryType), d.subclassName, Positive(d.itemLevel, "iLvl ") }, 3)
    end,
    creature = function(d)
        local group = RB.RankGroup(d.classification)
        return Join({ d.typeName, group > 0 and RB.ChoiceText(RB.CLASSIFICATIONS, group) or nil, Count(#(d.displays or {}), "display", true) }, 3)
    end,
    set = function(d)
        local source = d.source and (d.source == "itemset" and "Item set" or "Transmog") or nil
        return Join({ source, Count(#(d.pieces or {}), "piece"), RB.ChoiceText(RB.ARMOUR_TYPES, d.armour) }, 3)
    end,
    model = function(d)
        local kind = d.creature ~= nil and (d.creature and "Creature model" or "Item model") or nil
        return Join({ kind, Count(d.userCount, "user") }, 2)
    end,
    mount = function(d)
        return Join({ RB.ChoiceText(RB.MOUNT_TYPES, d.mountType), Positive(d.spellId, "spell ") }, 2)
    end,
}

local function NameColor(row, d)
    if row.kind == "item" then
        return T.quality[d.quality or row.quality or 1] or T.quality[1]
    elseif row.kind == "creature" then
        return T.rank[RB.RankGroup(d.classification)] or T.rank[0]
    end
    return T.text
end

-- A browse row (search row, its RetailDetails or nil): { name, color, secondary, id }.
function RowText.Of(row, d)
    d = d or {}
    local secondary = SECONDARY[row.kind]
    return {
        name = row.name or d.name or "",
        color = NameColor(row, d),
        secondary = secondary and secondary(d) or "",
        id = tostring(RB.PrimaryId(d) or row.id or ""),
    }
end

-- A Favourites or History row: the same, with its kind first (the saved lists mix kinds).
function RowText.SavedOf(row, d)
    local text = RowText.Of(row, d)
    text.secondary = Join({ RB.ChoiceText(RB.SAVED_KINDS, row.kind), text.secondary }, 2)
    return text
end

local function Retail(fdid)
    if fdid and fdid > 0 then
        return RB.RetailFile(fdid), fdid
    end
end

local ICON_OF = {
    item = function(row, d)
        local path, fdid = Retail(d.icon or row.icon)
        return path or QUESTION_MARK, fdid
    end,
    set = function(row, d, lookup)
        local piece = d.pieces and d.pieces[1]
        local path, fdid = Retail(piece and lookup.itemIcon and lookup.itemIcon(piece.itemId))
        return path or ICONS .. SET_ICON, fdid
    end,
    mount = function(row, d, lookup)
        local path = d.spellId and lookup.spellIcon and lookup.spellIcon(d.spellId)
        return path or ICONS .. MOUNT_ICON
    end,
    creature = function(row, d)
        return ICONS .. (CREATURE_ICONS[d.type or 0] or CREATURE_ICON)
    end,
    model = function(row, d)
        return ICONS .. (d.creature == false and ITEM_MODEL_ICON or CREATURE_MODEL_ICON)
    end,
}

-- The row's icon path, and the retail icon's FileDataID when it is one (the icon prefetch reads those). lookup:
-- { itemIcon = function(itemId) -> fdid, spellIcon = function(spellId) -> path }, either may be missing.
function RowText.Icon(row, d, lookup)
    local icon = ICON_OF[row.kind]
    if not icon then
        return QUESTION_MARK
    end
    return icon(row, d or {}, lookup or {})
end

-- Each row's icon path and retail FileDataID, worked out once (the grid paints from them), and the retail icons of the
-- page without repeats: the prefetch reads them off the main thread before the rows set them.
function RowText.PageIcons(rows, lookup)
    local fdids, seen = {}, {}
    for _, row in ipairs(rows) do
        row.iconPath, row.iconFdid = RowText.Icon(row, row.d, lookup)
        local fdid = row.iconFdid
        if fdid and not seen[fdid] then
            seen[fdid] = true
            fdids[#fdids + 1] = fdid
        end
    end
    return fdids
end

-- The cell texts and colours of a row for these columns, computed once (scrolling and exports reuse them).
function RB.CellsOf(row, columns)
    if row.cells and row.cellColumns == columns then
        return row.cells
    end
    local d, white = row.d or {}, T.text
    local cells = {}
    for i, column in ipairs(columns) do
        if column.cell then
            local text, r, g, b = column.cell(row, d)
            cells[i] = { text or "", r or white[1], g or white[2], b or white[3] }
        end
    end
    row.cells, row.cellColumns = cells, columns
    return cells
end

local function CsvField(text, separator)
    if separator == "," and text:find("[,\"]") then
        return "\"" .. text:gsub("\"", "\"\"") .. "\""
    end
    return text
end

-- Rows (their details attached) as text lines: a header of the columns that have cells, then a line a row, the cells
-- separated by separator ("\t", or "," with CSV quoting).
function RB.RowsText(columns, rows, separator)
    local header = {}
    for _, column in ipairs(columns) do
        if column.cell then header[#header + 1] = column.label or column.key end
    end
    local lines = { table.concat(header, separator) }
    for _, row in ipairs(rows) do
        local cells, values = RB.CellsOf(row, columns), {}
        for i, column in ipairs(columns) do
            if column.cell then
                values[#values + 1] = CsvField(tostring(cells[i] and cells[i][1] or ""), separator)
            end
        end
        lines[#lines + 1] = table.concat(values, separator)
    end
    return lines
end
